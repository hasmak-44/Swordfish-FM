#include "config.h"

#include <fx.h>
#include "i18n.h"
#include "ArchiveDirectory.h"
#include "MessageBox.h"
#include "OverwriteBox.h"
#include "xfedefs.h"
#include "ExtractProgress.h"
#include "File.h"
#include "lib/FailureFixtures.h"
#include "lib/TestDeadline.h"

#include <archive.h>
#include <archive_entry.h>
#include <cassert>
#include <atomic>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>

static std::atomic<int> spaceMode{0};
static std::atomic<int> spaceChecks{0};
static std::atomic<int> blockMode{0};
static std::atomic<int> retryHeader{0};
static std::atomic<bool> readToEnd{false};
static std::atomic<bool> removeBeforeTimestamp{false};
static std::atomic<int> exclusiveRenameError{0};
static std::atomic<bool> createCompetitor{false};
enum class Publication { Normal, PauseAfterFirst, WaitingForCancel, Finish, Finished, CancelSent };
static std::atomic<Publication> publication{Publication::Normal};
static FXString openedSplitArchive;

static FXbool openSplitArchive(FXWindow*, const FXString& archive)
{
    openedSplitArchive = archive;
    return true;
}

extern "C" int __real_fstatvfs(int, struct statvfs*);
extern "C" int __wrap_fstatvfs(int file, struct statvfs* space)
{
    int result = __real_fstatvfs(file, space);
    const int mode = spaceMode;
    if (result == 0 && mode)
    {
        space->f_frsize = space->f_bsize = 1;
        space->f_bavail = 512ULL * 1024 * 1024 + (mode == 1 ? 4 : 5);
        if (mode == 3 && ++spaceChecks >= 3) space->f_bavail = 512ULL * 1024 * 1024 - 1;
    }
    return result;
}

extern "C" int __real_archive_read_data_block(struct archive*, const void**, size_t*, la_int64_t*);
extern "C" int __wrap_archive_read_data_block(struct archive* reader, const void** buffer, size_t* size,
                                              la_int64_t* offset)
{
    int result = __real_archive_read_data_block(reader, buffer, size, offset);
    const int mode = blockMode;
    if (result == ARCHIVE_OK && mode)
        *offset = 1LL * 1024 * 1024 * 1024 - (mode == 2 ? *size : 0);
    return result;
}

extern "C" int __real_archive_read_next_header(struct archive*, struct archive_entry**);
extern "C" int __wrap_archive_read_next_header(struct archive* reader, struct archive_entry** entry)
{
    if (retryHeader > 0 && --retryHeader == 0)
    {
        archive_set_error(reader, EAGAIN, "Archive header not ready");
        return ARCHIVE_RETRY;
    }
    int result = __real_archive_read_next_header(reader, entry);
    if (result == ARCHIVE_EOF) readToEnd = true;
    return result;
}

extern "C" int __real_utimensat(int, const char*, const struct timespec*, int);
extern "C" int __wrap_utimensat(int directory, const char* name, const struct timespec* times, int flags)
{
    if (removeBeforeTimestamp.exchange(false))
    {
        assert(directory >= 0 && !strchr(name, '/'));
        assert(unlinkat(directory, name, AT_REMOVEDIR) == 0);
    }
    return __real_utimensat(directory, name, times, flags);
}

extern "C" long __real_syscall(long, ...);
extern "C" long __wrap_syscall(long number, ...)
{
    assert(number == SYS_renameat2);
    va_list args;
    va_start(args, number);
    int fromDir = va_arg(args, int);
    const char* from = va_arg(args, const char*);
    int toDir = va_arg(args, int);
    const char* to = va_arg(args, const char*);
    unsigned flags = va_arg(args, unsigned);
    va_end(args);
    if (exclusiveRenameError && flags == RENAME_NOREPLACE)
    {
        errno = exclusiveRenameError;
        return -1;
    }
    long result = __real_syscall(number, fromDir, from, toDir, to, flags);
    if (result == 0 && publication == Publication::PauseAfterFirst)
    {
        struct OnExit
        {
            ~OnExit() { if (publication == Publication::Finish) publication = Publication::Finished; }
        };
        static thread_local OnExit workerExit;
        publication = Publication::WaitingForCancel;
        TestDeadline deadline(10000);
        while (publication == Publication::WaitingForCancel)
        {
            deadline.check("Cancel during archive publication");
            usleep(1000);
        }
    }
    return result;
}

// Another writer takes the name at the last instant before either fallback operation.
static void takeName(int directory, const char* name)
{
    if (!createCompetitor.exchange(false)) return;
    assert(directory >= 0 && !strcmp(name, "race.txt"));
    int file = openat(directory, name, O_CREAT | O_EXCL | O_WRONLY, 0600);
    assert(file >= 0 && write(file, "mine", 4) == 4 && close(file) == 0);
}

extern "C" int __real_renameat(int, const char*, int, const char*);
extern "C" int __wrap_renameat(int fromDir, const char* from, int toDir, const char* to)
{
    takeName(toDir, to);
    return __real_renameat(fromDir, from, toDir, to);
}

extern "C" int __real_linkat(int, const char*, int, const char*, int);
extern "C" int __wrap_linkat(int fromDir, const char* from, int toDir, const char* to, int flags)
{
    takeName(toDir, to);
    if (exclusiveRenameError && !strcmp(to, "no-link.txt"))
    {
        errno = EOPNOTSUPP;
        return -1;
    }
    return __real_linkat(fromDir, from, toDir, to, flags);
}

// Answers message boxes shown by the archive code and remembers their text
class Answerer : public FXObject
{
    FXApp& app;
    static FXTextField* passwordField(FXWindow* window)
    {
        if (FXTextField* field = dynamic_cast<FXTextField*>(window)) return field;
        for (FXWindow* child = window->getFirst(); child; child = child->getNext())
            if (FXTextField* field = passwordField(child)) return field;
        return NULL;
    }
public:
    FXString seen;
    FXint answer = MessageBox::ID_CLICKED_OK;
    std::vector<FXString> passwords;
    size_t passwordIndex = 0;
    FXint archiverAnswer = DialogBox::ID_ACCEPT;
    std::string partialPath;
    std::vector<FXint> conflictAnswers;
    FXint conflictDefault = OverwriteBox::ID_CLICKED_SKIP;
    size_t conflictIndex = 0;
    FXString conflictText;
    std::string denyWrite;
    bool cancelAfterWorker = false;
    explicit Answerer(FXApp& application) : app(application) {}
    static void labels(FXWindow* window, FXString& text)
    {
        if (FXLabel* label = dynamic_cast<FXLabel*>(window)) text += label->getText() + "\n";
        if (FXTextField* field = dynamic_cast<FXTextField*>(window)) text += field->getText() + "\n";
        for (FXWindow* child = window->getFirst(); child; child = child->getNext()) labels(child, text);
    }
    long handle(FXObject*, FXSelector, void*) override
    {
        if (publication == Publication::WaitingForCancel && app.getModalWindow() && app.getModalWindow()->shown())
        {
            DialogBox* progress = dynamic_cast<DialogBox*>(app.getModalWindow());
            assert(progress && (progress->getTitle() == "Extract Archive" || progress->getTitle() == "Copy from Archive"));
            if (!denyWrite.empty()) assert(chmod(denyWrite.c_str(), 0500) == 0);
            if (cancelAfterWorker)
            {
                // Cancel in the GUI after the worker exits, before the next completion poll.
                publication = Publication::Finish;
                TestDeadline deadline(5000);
                while (publication != Publication::Finished)
                {
                    deadline.check("archive worker exit before Cancel");
                    usleep(1000);
                }
            }
            assert(progress->handle(this, FXSEL(SEL_COMMAND, DialogBox::ID_CANCEL), NULL));
            publication = Publication::CancelSent;
        }
        else if (OverwriteBox* box = dynamic_cast<OverwriteBox*>(app.getModalWindow()))
        {
            labels(box, conflictText);
            const FXint answer = conflictIndex < conflictAnswers.size() ? conflictAnswers[conflictIndex] : conflictDefault;
            ++conflictIndex;
            if (!denyWrite.empty()) assert(chmod(denyWrite.c_str(), 0500) == 0);
            box->handle(this, FXSEL(SEL_COMMAND, answer), NULL);
        }
        else if (MessageBox* box = dynamic_cast<MessageBox*>(app.getModalWindow()))
        {
            seen += box->getText() + "\n";
            if (!denyWrite.empty() && box->getTitle() == "Error")
            {
                assert(chmod(denyWrite.c_str(), 0700) == 0);
                denyWrite.clear();
            }
            box->handle(this, FXSEL(SEL_COMMAND, answer), NULL);
        }
        else if (DialogBox* box = dynamic_cast<DialogBox*>(app.getModalWindow()))
        {
            if (box->getTitle() == _("Multi-part archive"))
                box->handle(this, FXSEL(SEL_COMMAND, archiverAnswer), NULL);
            else if (box->getTitle() == _("Archive password") && passwordIndex < passwords.size())
            {
                FXTextField* field = passwordField(box);
                assert(field);
                if (passwordIndex == 1 && !partialPath.empty())
                {
                    struct stat info;
                    assert(lstat(partialPath.c_str(), &info) != 0);
                }
                field->setText(passwords[passwordIndex++]);
                box->handle(this, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            }
        }
        app.addTimeout(this, 1, 20);
        return 1;
    }
};

struct Item
{
    std::string name;
    mode_t type;
    mode_t mode;
    std::string data;
    std::string link;
    FXbool hardlink;
};

static Item fileItem(const std::string& name, const std::string& data, mode_t mode = 0644)
{
    return Item{name, AE_IFREG, mode, data, "", false};
}

static Item folderItem(const std::string& name)
{
    return Item{name, AE_IFDIR, 0755, "", "", false};
}

static Item linkItem(const std::string& name, const std::string& target)
{
    return Item{name, AE_IFLNK, 0777, "", target, false};
}

static Item hardlinkItem(const std::string& name, const std::string& target)
{
    return Item{name, AE_IFREG, 0644, "", target, true};
}

static FXbool writeArchive(const std::string& path, int (*format)(struct archive*), int (*filter)(struct archive*),
                           const std::vector<Item>& items, const char* passphrase = NULL,
                           const char* encryption = "zipcrypt")
{
    struct archive* writer = archive_write_new();
    assert(format(writer) == ARCHIVE_OK);
    if (filter) assert(filter(writer) == ARCHIVE_OK);
    if (passphrase)
    {
        std::string option = std::string("zip:encryption=") + encryption;
        if (archive_write_set_options(writer, option.c_str()) != ARCHIVE_OK)
        {
            archive_write_free(writer);
            return false;
        }
        assert(archive_write_set_passphrase(writer, passphrase) == ARCHIVE_OK);
    }
    assert(archive_write_open_filename(writer, path.c_str()) == ARCHIVE_OK);
    for (const Item& item : items)
    {
        struct archive_entry* entry = archive_entry_new();
        archive_entry_set_pathname(entry, item.name.c_str());
        archive_entry_set_filetype(entry, item.type);
        archive_entry_set_perm(entry, item.mode);
        archive_entry_set_mtime(entry, 1700000000, 0);
        if (item.hardlink) archive_entry_set_hardlink(entry, item.link.c_str());
        else if (item.type == AE_IFLNK) archive_entry_set_symlink(entry, item.link.c_str());
        archive_entry_set_size(entry, item.type == AE_IFREG && !item.hardlink ? item.data.size() : 0);
        assert(archive_write_header(writer, entry) == ARCHIVE_OK);
        if (!item.data.empty())
            assert(archive_write_data(writer, item.data.data(), item.data.size()) == (la_ssize_t)item.data.size());
        archive_entry_free(entry);
    }
    assert(archive_write_close(writer) == ARCHIVE_OK);
    archive_write_free(writer);
    return true;
}

static std::string readArchiveFile(const std::string& path)
{
    std::ifstream in(path.c_str(), std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

static void writeText(const std::string& path, const std::string& text)
{
    std::ofstream out(path.c_str(), std::ios::binary | std::ios::trunc);
    out << text;
}

static void setZipSizes(const std::string& path, unsigned int bytes)
{
    std::string data = readArchiveFile(path);
    size_t changed = 0;
    for (size_t i = 0; i + 28 <= data.size(); ++i)
    {
        size_t offset;
        if (data.compare(i, 4, "PK\003\004") == 0) offset = i + 22;
        else if (data.compare(i, 4, "PK\001\002") == 0) offset = i + 24;
        else continue;
        for (size_t b = 0; b < 4; ++b) data[offset + b] = (char)(bytes >> (b * 8));
        ++changed;
    }
    assert(changed > 0);
    writeText(path, data);
}

static FXObject watcher;

// Lists an archive folder, waiting for the background index
static std::vector<RemoteDirectory::Entry> list(FXApp& app, const std::string& path)
{
    ArchiveDirectory::entries(&app, path.c_str(), &watcher, 1);
    TestDeadline indexReady(30000);
    while (ArchiveDirectory::loading(FXString(path.c_str())))
    {
        indexReady.check(path.c_str());
        app.runOneEvent(false);
        usleep(5000);
        ArchiveDirectory::entries(&app, path.c_str(), &watcher, 1);
    }
    return ArchiveDirectory::entries(&app, path.c_str(), &watcher, 1);
}

static const RemoteDirectory::Entry* row(const std::vector<RemoteDirectory::Entry>& rows, const char* name)
{
    for (const RemoteDirectory::Entry& entry : rows)
        if (entry.name == name) return &entry;
    return NULL;
}

static mode_t modeOf(const std::string& path)
{
    struct stat info;
    assert(lstat(path.c_str(), &info) == 0);
    return info.st_mode;
}

static FXbool exists(const std::string& path)
{
    struct stat info;
    return lstat(path.c_str(), &info) == 0;
}

static FXbool leftovers(const std::string& path)
{
    DIR* dir = opendir(path.c_str());
    assert(dir);
    FXbool found = false;
    while (struct dirent* entry = readdir(dir))
        if (strncmp(entry->d_name, ".swordfish-extract-", 19) == 0) found = true;
    closedir(dir);
    return found;
}

static void checkIndexStart(FXApp& app, const std::string& work)
{
    const std::string inner = work + "/inner.tar", outer = work + "/outer.tar";
    writeArchive(inner, archive_write_set_format_pax_restricted, NULL, {fileItem("inside", "contents")});
    writeArchive(outer, archive_write_set_format_pax_restricted, NULL, {fileItem("inner.tar", readArchiveFile(inner))});
    struct Observer : FXObject
    {
        bool notified = false;
        long handle(FXObject*, FXSelector, void*) override { notified = true; return 1; }
    } observer;
    for (const std::string& path : {outer, outer + "/inner.tar"})
    {
        observer.notified = false;
        {
            FailureFixtures::NoNewProcesses limit;
            assert(ArchiveDirectory::entries(&app, path.c_str(), &observer, 1).empty());
            assert(!ArchiveDirectory::loading(&observer));
            assert(ArchiveDirectory::error(path.c_str()).contains(strerror(EAGAIN)));
        }
        TestDeadline failed(5000);
        while (!observer.notified)
        {
            failed.check("archive index failure notification");
            app.runOneEvent(false);
            usleep(1000);
        }
        ArchiveDirectory::release(&observer);
        if (path != outer)
        {
            const std::string cache = std::string(getenv("HOME")) + "/.cache/swordfish/archives/" + std::to_string(getpid());
            DIR* dir = opendir(cache.c_str());
            assert(dir);
            while (struct dirent* entry = readdir(dir)) assert(strncmp(entry->d_name, "nested-", 7) != 0);
            assert(closedir(dir) == 0);
        }
        ArchiveDirectory::refresh(path.c_str());
        assert(row(list(app, path), path == outer ? "inner.tar" : "inside"));
        assert(ArchiveDirectory::error(path.c_str()).empty());
    }
    puts("PASS: denied archive index threads notify watchers, discard nested cache files and recover on refresh");
}

static void checkExtractionStart(FXApp& app, FXWindow* owner, Answerer& answerer,
                                 const std::string& work, const std::string& out)
{
    const std::string archive = work + "/worker.tar";
    writeArchive(archive, archive_write_set_format_pax_restricted, NULL, {fileItem("worker.txt", "copied")});
    assert(row(list(app, archive), "worker.txt"));
    {
        FailureFixtures::NoNewProcesses limit;
        assert(!ArchiveDirectory::extractAll(owner, archive.c_str(), out.c_str()));
    }
    assert(answerer.seen.contains(strerror(EAGAIN)) && !exists(out + "/worker.txt") && !leftovers(out));
    answerer.seen.clear();
    assert(ArchiveDirectory::extractAll(owner, archive.c_str(), out.c_str()));
    assert(readArchiveFile(out + "/worker.txt") == "copied" && !leftovers(out));
    puts("PASS: denied extraction thread reports the failure, removes staging and allows another attempt");
}

static void checkArchiveRewrite(FXApp& app, FXWindow* owner, Answerer& answerer,
                                const std::string& work, const std::string& out, bool nested = false)
{
    const std::string outer = work + (nested ? "/rewrite-outer.tar" : "/rewrite.tar");
    const std::string path = nested ? outer + "/nested.tar" : outer;
    const std::string destination = nested ? out + "/nested" : out;
    if (nested) assert(mkdir(destination.c_str(), 0755) == 0);
    auto rewrite = [&](const Item& item)
    {
        const std::string source = nested ? work + "/nested.tar" : outer;
        writeArchive(source, archive_write_set_format_pax_restricted, NULL, {item});
        if (nested)
            writeArchive(outer, archive_write_set_format_pax_restricted, NULL,
                         {fileItem("nested.tar", readArchiveFile(source))});
    };
    rewrite(fileItem("old.txt", "old"));
    assert(row(list(app, path), "old.txt"));
    FXulong bytes = 0;
    assert(ArchiveDirectory::knownSize(path.c_str(), bytes) && bytes == 3);
    struct stat before, after;
    assert(stat(outer.c_str(), &before) == 0);
    rewrite(fileItem("new.txt", "revised"));
    struct timespec times[] = {before.st_atim, before.st_mtim};
    TestDeadline tick(3000);
    do
    {
        tick.check("distinct archive ctime");
        assert(utimensat(AT_FDCWD, outer.c_str(), times, 0) == 0 && stat(outer.c_str(), &after) == 0);
    } while (before.st_ctim.tv_sec == after.st_ctim.tv_sec && before.st_ctim.tv_nsec == after.st_ctim.tv_nsec);
    assert(before.st_dev == after.st_dev && before.st_ino == after.st_ino && before.st_size == after.st_size);
    assert(before.st_mtim.tv_sec == after.st_mtim.tv_sec && before.st_mtim.tv_nsec == after.st_mtim.tv_nsec);
    assert(!ArchiveDirectory::extract(owner, {(path + "/old.txt").c_str()}, destination.c_str()));
    assert(answerer.seen.contains("archive changed") && !exists(destination + "/old.txt") && !leftovers(destination));
    answerer.seen.clear();
    assert(!ArchiveDirectory::knownSize(path.c_str(), bytes));
    auto rows = list(app, path);
    assert(row(rows, "new.txt") && !row(rows, "old.txt"));
    assert(ArchiveDirectory::knownSize(path.c_str(), bytes) && bytes == 7);
    assert(ArchiveDirectory::extract(owner, {(path + "/new.txt").c_str()}, destination.c_str()));
    assert(readArchiveFile(destination + "/new.txt") == "revised");
    puts(nested ? "PASS: a rewritten outer archive invalidates the cached nested copy and totals" :
                  "PASS: a same-inode, same-size rewrite with restored mtime invalidates member ordinals and totals");
}

static void checkPendingIndex(FXApp& app, const std::string& work)
{
    const std::string path = work + "/pending.tar", replacement = work + "/replacement.tar";
    writeArchive(path, archive_write_set_format_pax_restricted, NULL, {fileItem("old", "old")});
    writeArchive(replacement, archive_write_set_format_pax_restricted, NULL, {fileItem("new", "revised")});
    readToEnd = false;
    ArchiveDirectory::entries(&app, path.c_str(), &watcher, 1);
    TestDeadline deadline(5000);
    // Hold the GUI poll until the old archive has been read and its path replaced.
    while (!readToEnd)
    {
        deadline.check("last header before archive replacement");
        usleep(1000);
    }
    assert(rename(replacement.c_str(), path.c_str()) == 0);
    FXulong bytes = 0;
    assert(list(app, path).empty() && !ArchiveDirectory::knownSize(path.c_str(), bytes));
    assert(ArchiveDirectory::error(path.c_str()).contains("archive changed"));
    ArchiveDirectory::refresh(path.c_str());
    assert(row(list(app, path), "new") && ArchiveDirectory::knownSize(path.c_str(), bytes) && bytes == 7);
    puts("PASS: an index awaiting GUI publication cannot claim a replacement archive's size or members");
}

static void checkHeaderRetry(FXApp& app, const std::string& work)
{
    const std::string path = work + "/retry.tar";
    writeArchive(path, archive_write_set_format_pax_restricted, NULL, {fileItem("one", "1"), fileItem("two", "2")});
    retryHeader = 2;
    auto rows = list(app, path);
    FXulong bytes = 0;
    assert(retryHeader == 0 && rows.empty() && !ArchiveDirectory::knownSize(path.c_str(), bytes));
    assert(ArchiveDirectory::error(path.c_str()).contains("Archive header not ready"));
    ArchiveDirectory::refresh(path.c_str());
    rows = list(app, path);
    assert(row(rows, "one") && row(rows, "two") && ArchiveDirectory::error(path.c_str()).empty());
    puts("PASS: a retry at the second archive header rejects the partial index and refresh reads both members");
}

static void checkDirectoryTimestamp(FXWindow* owner, Answerer& answerer, const std::string& work, const std::string& out)
{
    const std::string path = work + "/dates.tar";
    writeArchive(path, archive_write_set_format_pax_restricted, NULL,
                 {folderItem("dated"), fileItem("other", "complete")});
    removeBeforeTimestamp = true;
    assert(!ArchiveDirectory::extractAll(owner, path.c_str(), out.c_str()));
    assert(!removeBeforeTimestamp && answerer.seen.contains("dated:") && answerer.seen.contains(strerror(ENOENT)));
    assert(!exists(out + "/dated") && !leftovers(out));
    answerer.seen.clear();
    assert(ArchiveDirectory::extract(owner, {(path + "/dated").c_str()}, out.c_str()));
    struct stat info;
    assert(stat((out + "/dated").c_str(), &info) == 0 && info.st_mtime == 1700000000 && answerer.seen.empty());
    puts("PASS: a directory lost during date restoration is reported by its final name; normal dates survive");
}

static void checkPublicationFallback(FXWindow* owner, Answerer& answerer, const std::string& work, const std::string& out)
{
    const std::string path = work + "/fallback.tar", dest = out + "/fallback";
    assert(mkdir(dest.c_str(), 0700) == 0);
    writeArchive(path, archive_write_set_format_pax_restricted, NULL,
                 {fileItem("race.txt", "incoming"), fileItem("normal.txt", "new"), linkItem("link", "normal.txt"),
                  folderItem("folder"), fileItem("folder/child", "child"), fileItem("no-link.txt", "unsupported")});
    exclusiveRenameError = EINVAL;
    createCompetitor = true;
    answerer.conflictDefault = OverwriteBox::ID_CLICKED_RENAME;
    assert(ArchiveDirectory::extract(owner, {(path + "/race.txt").c_str()}, dest.c_str()));
    assert(!createCompetitor && readArchiveFile(dest + "/race.txt") == "mine");
    assert(answerer.conflictIndex == 1 && readArchiveFile(dest + "/race (1).txt") == "incoming" && !leftovers(dest));
    answerer.conflictIndex = 0;
    answerer.conflictText.clear();
    exclusiveRenameError = ENOSYS;
    assert(ArchiveDirectory::extract(owner, {(path + "/normal.txt").c_str(), (path + "/link").c_str()}, dest.c_str()));
    assert(readArchiveFile(dest + "/normal.txt") == "new" && S_ISLNK(modeOf(dest + "/link")));
    assert(readArchiveFile(dest + "/link") == "new" && answerer.seen.empty() && !leftovers(dest));
    exclusiveRenameError = EOPNOTSUPP;
    for (const char* name : {"folder", "no-link.txt"})
    {
        assert(!ArchiveDirectory::extract(owner, {(path + "/" + name).c_str()}, dest.c_str()));
        answerer.seen.substitute("\n", "");
        assert(!exists(dest + "/" + name) && !leftovers(dest) && answerer.seen.contains(name));
        if (!strcmp(name, "folder")) assert(answerer.seen.contains("Choose another destination"));
        else assert(answerer.seen.contains(strerror(EOPNOTSUPP)));
        answerer.seen.clear();
    }
    assert(mkdir((dest + "/folder").c_str(), 0700) == 0);
    writeText(dest + "/folder/existing", "keep");
    answerer.conflictDefault = OverwriteBox::ID_CLICKED_OVERWRITE;
    assert(ArchiveDirectory::extract(owner, {(path + "/folder").c_str()}, dest.c_str()));
    exclusiveRenameError = 0;
    assert(answerer.conflictIndex == 1 && readArchiveFile(dest + "/folder/child") == "child");
    assert(readArchiveFile(dest + "/folder/existing") == "keep" && answerer.seen.empty() && !leftovers(dest));
    answerer.conflictIndex = 0;
    answerer.conflictText.clear();
    answerer.conflictDefault = OverwriteBox::ID_CLICKED_SKIP;
    puts("PASS: publication fallback preserves a competing name, handles links and merges, and fails safely otherwise");
}

enum class CancelCase { Copy, All, Late, DeniedCleanup };

static void checkPublicationCancel(FXWindow* owner, Answerer& answerer, const std::string& work,
                                   const std::string& out, CancelCase scenario)
{
    const bool late = scenario == CancelCase::Late, all = scenario != CancelCase::Copy;
    const bool denied = scenario == CancelCase::DeniedCleanup;
    const std::string suffix = denied ? "/stop-denied" : late ? "/stop-late" : all ? "/stop-all" : "/stop-copy";
    const std::string dest = out + suffix, path = work + suffix + ".tar";
    assert(mkdir(dest.c_str(), 0700) == 0);
    writeText(dest + "/a", "mine");
    std::vector<Item> items = {fileItem("a", "conflict"), fileItem("b", "published")};
    if (!late) items.push_back(fileItem("c", "later"));
    writeArchive(path, archive_write_set_format_pax_restricted, NULL, items);
    answerer.cancelAfterWorker = late;
    if (denied) answerer.denyWrite = dest;
    publication = Publication::PauseAfterFirst;
    FXbool result = all ? ArchiveDirectory::extractAll(owner, path.c_str(), dest.c_str()) :
        ArchiveDirectory::extract(owner, {(path + "/a").c_str(), (path + "/b").c_str(), (path + "/c").c_str()},
                                  dest.c_str());
    assert(publication == Publication::CancelSent && !result);
    publication = Publication::Normal;
    answerer.cancelAfterWorker = false;
    assert(readArchiveFile(dest + "/a") == "mine" && readArchiveFile(dest + "/b") == "published");
    assert(!exists(dest + "/c") && answerer.conflictIndex == 0);
    answerer.seen.substitute("\n", "");
    if (denied)
    {
        assert(leftovers(dest) && answerer.denyWrite.empty());
        assert(answerer.seen.contains("Can't remove the temporary extraction folder") &&
               answerer.seen.contains((dest + "/.swordfish-extract-").c_str()));
    }
    else assert(!leftovers(dest));
    assert(answerer.seen.contains("cancelled") && answerer.seen.contains(dest.c_str()));
    answerer.seen.clear();
    if (denied) puts("PASS: denied staging cleanup on cancellation reports both the remaining folder and partial output");
    else if (late) puts("PASS: Cancel after worker exit still suppresses the pending overwrite and cleans staging");
    else puts(all ? "PASS: cancelling Extract as Archive stops publication and suppresses pending conflicts" :
                    "PASS: cancelling a member copy reports only partial output and suppresses pending conflicts");
}

static void checkConflictResult(FXWindow* owner, Answerer& answerer, const std::string& work,
                                const std::string& out, FXint action)
{
    const std::string name = "choice-" + std::to_string(action);
    const std::string path = work + "/" + name + ".tar", dest = out + "/" + name;
    assert(mkdir(dest.c_str(), 0700) == 0);
    writeText(dest + "/copy.txt", "mine");
    writeArchive(path, archive_write_set_format_pax_restricted, NULL, {fileItem("copy.txt", "incoming")});
    answerer.conflictDefault = action;
    for (bool all : {false, true})
    {
        if (action == OverwriteBox::ID_CLICKED_OVERWRITE) answerer.denyWrite = dest;
        FXbool result = all ? ArchiveDirectory::extractAll(owner, path.c_str(), dest.c_str()) :
            ArchiveDirectory::extract(owner, {(path + "/copy.txt").c_str()}, dest.c_str());
        assert(answerer.conflictIndex == 1 && readArchiveFile(dest + "/copy.txt") == "mine" && !leftovers(dest));
        if (action == OverwriteBox::ID_CLICKED_OVERWRITE)
            assert(answerer.denyWrite.empty() && answerer.seen.contains(strerror(EACCES)));
        assert(!result);
        answerer.conflictIndex = 0;
        answerer.conflictText.clear();
        answerer.seen.clear();
    }
    answerer.conflictDefault = OverwriteBox::ID_CLICKED_SKIP;
}

// M-201: a forked child that runs the application exit handlers (the internal terminal
// started by xf_runst) must not delete the live archive cache of its parent.
static void checkCacheOwnership(FXApp& app, const std::string& work)
{
    const std::string archive = work + "/owned.tar";
    writeArchive(archive, archive_write_set_format_pax_restricted, NULL, {fileItem("inside", "contents")});
    assert(row(list(app, archive), "inside"));
    const std::string cache = std::string(getenv("HOME")) + "/.cache/swordfish/archives/" + std::to_string(getpid());
    struct stat info;
    assert(stat(cache.c_str(), &info) == 0 && S_ISDIR(info.st_mode));

    fflush(stdout);
    const pid_t child = fork();
    assert(child >= 0);
    if (child == 0)
    {
        // What the terminal child does: the registered exit handlers run, then it exits
        exit(EXIT_SUCCESS);
    }
    int status = 0;
    assert(waitpid(child, &status, 0) == child);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    // The live cache survived its child and is still usable by the owner
    assert(stat(cache.c_str(), &info) == 0 && S_ISDIR(info.st_mode));
    assert(row(list(app, archive), "inside"));
    puts("PASS: a forked child exit handlers do not delete the parent live archive cache (M-201)");
}


// L-004: the extraction progress name parser. The suite pins the output forms the archive tools
// print, so a later change to the marker handling cannot silently leave "OK" in a displayed name or
// strip the last two letters of a name that merely ends in OK.
static void checkExtractionProgressNames()
{
    // unrar pads the name with spaces before the marker, and some tools separate it with a tab
    assert(itemName("Extracting  folder/file.txt                         OK") == "folder/file.txt");
    assert(itemName("Extracting  folder/file.txt\tOK") == "folder/file.txt");
    // The verb prefix is removed, with or without the marker
    assert(itemName("inflating: folder/file.txt") == "folder/file.txt");
    assert(itemName("creating: folder/") == "folder/");
    assert(itemName("+ folder/ok.txt") == "folder/ok.txt");
    // A name that ends in the letters OK keeps them: the marker needs a separating space or tab
    assert(itemName("inflating: folder/READMEOK") == "folder/READMEOK");
    assert(itemName("Extracting  folder/OK") == "folder/OK");
    puts("PASS: extraction progress names lose their verb prefix and only a separated OK marker (L-004)");
}

int main(int argc, char* argv[])
{
    umask(022);
    FXApp app("SwordfishArchiveRegression", "Swordfish");
    app.init(argc, argv);
    app.create();
    FXMainWindow owner(&app, "Archive regression");
    owner.create();
    Answerer answerer(app);
    app.addTimeout(&answerer, 1, 20);
    ArchiveDirectory::setEnabled(true);

    // The runner points TMPDIR at a folder it always removes, even after a failed assert
    const char* tmp = getenv("TMPDIR");
    std::string pattern = std::string(tmp && *tmp ? tmp : "/tmp") + "/swordfish-archive-XXXXXX";
    std::vector<char> directory(pattern.begin(), pattern.end());
    directory.push_back('\0');
    assert(mkdtemp(directory.data()));
    const std::string root = directory.data();
    const std::string work = root + "/work";
    const std::string out = work + "/out";
    assert(mkdir(work.c_str(), 0755) == 0 && mkdir(out.c_str(), 0755) == 0);

    const std::string unopened = work + "/unopened.zip";
    writeArchive(unopened, archive_write_set_format_zip, NULL, {fileItem("dropped.txt", "drop from another window")});
    assert(ArchiveDirectory::extract(&owner, {(unopened + "/dropped.txt").c_str()}, out.c_str()));
    assert(readArchiveFile(out + "/dropped.txt") == "drop from another window");
    printf("PASS: a receiving window can extract a dropped member before listing any archive\n");

    checkExtractionProgressNames();
    checkIndexStart(app, work);
    checkExtractionStart(app, &owner, answerer, work, out);
    checkArchiveRewrite(app, &owner, answerer, work, out);
    checkArchiveRewrite(app, &owner, answerer, work, out, true);
    checkPendingIndex(app, work);
    checkHeaderRetry(app, work);
    checkDirectoryTimestamp(&owner, answerer, work, out);
    checkPublicationFallback(&owner, answerer, work, out);
    for (CancelCase scenario : {CancelCase::Copy, CancelCase::All, CancelCase::Late, CancelCase::DeniedCleanup})
        checkPublicationCancel(&owner, answerer, work, out, scenario);
    for (FXint action : {OverwriteBox::ID_CLICKED_CANCEL, OverwriteBox::ID_CLICKED_SKIP, OverwriteBox::ID_CLICKED_OVERWRITE})
        checkConflictResult(&owner, answerer, work, out, action);
    puts("PASS: Skip, Cancel and a denied replacement do not count as a saved copy on either extraction route");

    const std::string sfxPayload = work + "/sfx-payload.zip";
    const std::string sfx = work + "/setup.exe";
    writeArchive(sfxPayload, archive_write_set_format_zip, NULL,
                 {folderItem("payload"), fileItem("payload/readme.txt", "safe to inspect")});
    writeText(sfx, std::string(4096, 'S') + readArchiveFile(sfxPayload));
    assert(ArchiveDirectory::forceArchive(sfx.c_str()));
    const std::string sfxOut = out + "/sfx";
    assert(mkdir(sfxOut.c_str(), 0755) == 0);
    assert(ArchiveDirectory::extractAll(&owner, sfx.c_str(), sfxOut.c_str()));
    assert(readArchiveFile(sfxOut + "/payload/readme.txt") == "safe to inspect");
    assert(row(list(app, sfx), "payload"));
    assert(!leftovers(sfxOut));
    printf("PASS: an unindexed self-extracting ZIP can be extracted and opened without running its stub\n");

    const std::string compressed = work + "/report.txt.GZ";
    writeArchive(compressed, archive_write_set_format_raw, archive_write_add_filter_gzip,
                 {fileItem("ignored", "compressed report\n")});
    auto compressedRows = list(app, compressed);
    const auto* report = row(compressedRows, "report.txt");
    assert(compressedRows.size() == 1 && report && report->info.st_size == 18);
    assert(ArchiveDirectory::error(compressed.c_str()).empty());
    assert(ArchiveDirectory::extract(&owner, {(compressed + "/report.txt").c_str()}, out.c_str()));
    assert(readArchiveFile(out + "/report.txt") == "compressed report\n");
    const std::string emptyCompressed = work + "/empty.txt.gz";
    writeArchive(emptyCompressed, archive_write_set_format_raw, archive_write_add_filter_gzip,
                 {fileItem("ignored", "")});
    auto emptyRows = list(app, emptyCompressed);
    const auto* empty = row(emptyRows, "empty.txt");
    assert(emptyRows.size() == 1 && empty && empty->info.st_size == 0);
    assert(ArchiveDirectory::extract(&owner, {(emptyCompressed + "/empty.txt").c_str()}, out.c_str()));
    assert(exists(out + "/empty.txt") && readArchiveFile(out + "/empty.txt").empty());
    const std::string fakeCompressed = work + "/fake.txt.gz";
    writeText(fakeCompressed, "not compressed");
    assert(list(app, fakeCompressed).empty() && !ArchiveDirectory::error(fakeCompressed.c_str()).empty());
    printf("PASS: a standalone compressed file shows one member with the suffix removed; plain text is rejected\n");

    const std::string damaged = work + "/truncated.tar";
    writeArchive(damaged, archive_write_set_format_pax_restricted, NULL,
                 {fileItem("complete.txt", "complete"), fileItem("incomplete.txt", std::string(4096, 'a'))});
    assert(truncate(damaged.c_str(), 1600) == 0);
    auto damagedRows = list(app, damaged);
    assert(row(damagedRows, "complete.txt") && !ArchiveDirectory::error(damaged.c_str()).empty());
    assert(!ArchiveDirectory::extract(&owner, {(damaged + "/incomplete.txt").c_str()}, out.c_str()));
    assert(!answerer.seen.empty() && !exists(out + "/incomplete.txt") && !leftovers(out));
    answerer.seen.clear();
    printf("PASS: truncated archives report damage and don't publish incomplete files\n");

    // Unsafe names, special modes and links
    const std::string tar = work + "/safe.tar";
    writeArchive(tar, archive_write_set_format_pax_restricted, NULL,
                 {folderItem("docs/"), fileItem("docs/readme.txt", "hello", 0666), fileItem("../evil.txt", "x"),
                  fileItem("/abs.txt", "a"), fileItem("docs/run.sh", "r", 06777), linkItem("docs/link", "readme.txt"),
                  linkItem("docs/escape", "../../outside"), hardlinkItem("docs/hard", "docs/readme.txt"),
                  fileItem("./dot/./x.txt", "d")});
    std::vector<RemoteDirectory::Entry> top = list(app, tar);
    assert(top.size() == 3 && row(top, "docs") && row(top, "dot") && row(top, "abs.txt") && !row(top, "evil.txt"));
    assert(ArchiveDirectory::error(tar.c_str()).empty());
    std::vector<RemoteDirectory::Entry> docs = list(app, tar + "/docs");
    assert(ArchiveDirectory::exists(tar.c_str()));
    assert(ArchiveDirectory::exists((tar + "/docs").c_str()));
    assert(!ArchiveDirectory::exists((tar + "/missing").c_str()));
    const std::string movedTar = work + "/moved.tar";
    assert(rename(tar.c_str(), movedTar.c_str()) == 0);
    assert(!ArchiveDirectory::exists((tar + "/docs").c_str()));
    assert(rename(movedTar.c_str(), tar.c_str()) == 0);
    ArchiveDirectory::refresh(tar.c_str());
    docs = list(app, tar + "/docs");
    assert(docs.size() == 5);
    assert(row(docs, "readme.txt")->info.st_size == 5);
    assert(row(docs, "hard")->info.st_size == 5);
    assert(row(docs, "link")->symlink && row(docs, "link")->info.st_size == 5);
    assert(row(docs, "escape")->symlink && S_ISLNK(row(docs, "escape")->info.st_mode));
    FXulong size = 0;
    assert(ArchiveDirectory::knownSize(tar.c_str(), size) && size == 8);
    FXuint dirs = 0, files = 0;
    assert(ArchiveDirectory::folderTotals((tar + "/docs").c_str(), size, dirs, files));
    assert(size == 6 && dirs == 0 && files == 5);
    assert(!ArchiveDirectory::folderTotals(tar.c_str(), size, dirs, files));
    assert(ArchiveDirectory::handles(tar.c_str()) && !ArchiveDirectory::contains(tar.c_str()));
    assert(ArchiveDirectory::contains((tar + "/docs").c_str()));
    assert(ArchiveDirectory::realFolder((tar + "/docs/readme.txt").c_str()) == work.c_str());
    assert(ArchiveDirectory::containsAny(("file://" + tar + "/docs/readme.txt\r\n").c_str()));
    assert(!ArchiveDirectory::containsAny(("file://" + tar + "\r\n").c_str()));
    printf("PASS: listing drops '..' names, strips leading slashes, resolves links and hardlinks and totals folders\n");

    assert(ArchiveDirectory::extract(&owner, std::vector<FXString>(1, (tar + "/docs").c_str()), out.c_str()));
    assert(readArchiveFile(out + "/docs/readme.txt") == "hello");
    assert((modeOf(out + "/docs/readme.txt") & 07777) == 0644);
    assert((modeOf(out + "/docs/run.sh") & 07777) == 0755);
    assert(readArchiveFile(out + "/docs/hard") == "hello");
    char target[64] = {0};
    assert(readlink((out + "/docs/escape").c_str(), target, sizeof(target) - 1) > 0 && std::string(target) == "../../outside");
    assert(!exists(root + "/outside") && !exists(root + "/evil.txt") && !exists(work + "/evil.txt"));
    assert(!leftovers(out) && answerer.seen.empty());
    printf("PASS: extraction applies the umask, drops set-id bits and keeps links inside the copy\n");

    const std::string safetyOut = out + "/safety";
    assert(mkdir(safetyOut.c_str(), 0755) == 0);
    const std::vector<FXString> safetySource(1, (tar + "/docs/readme.txt").c_str());
    spaceMode = 1;
    assert(!ArchiveDirectory::extract(&owner, safetySource, safetyOut.c_str()));
    assert(answerer.seen.contains("512 MiB") && !exists(safetyOut + "/readme.txt") && !leftovers(safetyOut));
    answerer.seen = FXString::null;
    spaceMode = 2;
    std::vector<FXString> linkedSources = safetySource;
    linkedSources.push_back((tar + "/docs/hard").c_str());
    assert(!ArchiveDirectory::extract(&owner, linkedSources, safetyOut.c_str()));
    assert(answerer.seen.contains("512 MiB") && !exists(safetyOut + "/hard") && !leftovers(safetyOut));
    answerer.seen = FXString::null;
    assert(ArchiveDirectory::extract(&owner, safetySource, safetyOut.c_str()));
    assert(readArchiveFile(safetyOut + "/readme.txt") == "hello");
    assert(unlink((safetyOut + "/readme.txt").c_str()) == 0);
    spaceMode = 3;
    spaceChecks = 0;
    assert(!ArchiveDirectory::extract(&owner, safetySource, safetyOut.c_str()));
    assert(answerer.seen.contains("512 MiB") && !exists(safetyOut + "/readme.txt") && !leftovers(safetyOut));
    spaceMode = 0;
    answerer.seen = FXString::null;
    blockMode = 1;
    assert(ArchiveDirectory::extract(&owner, safetySource, safetyOut.c_str()));
    blockMode = 0;
    struct stat beyond;
    assert(stat((safetyOut + "/readme.txt").c_str(), &beyond) == 0 && beyond.st_size > 1LL * 1024 * 1024 * 1024);
    assert(unlink((safetyOut + "/readme.txt").c_str()) == 0 && !leftovers(safetyOut) && answerer.seen.empty());
    printf("PASS: the 512 MiB reserve and 10%% margin are checked before and during extraction; members over 1 GiB copy\n");

    const std::string oversized = work + "/oversized.zip";
    writeArchive(oversized, archive_write_set_format_zip, NULL, {fileItem("x", "x")});
    const std::string zipPayload = readArchiveFile(oversized);
    assert(truncate(oversized.c_str(), 2LL * 1024 * 1024 * 1024) == 0);
    {
        std::fstream stream(oversized.c_str(), std::ios::in | std::ios::out | std::ios::binary);
        stream.seekp(2LL * 1024 * 1024 * 1024 - zipPayload.size());
        stream.write(zipPayload.data(), zipPayload.size());
        assert(stream.good());
    }
    assert(truncate(oversized.c_str(), 2LL * 1024 * 1024 * 1024 + 1) == 0);
    assert(row(list(app, oversized), "x") && ArchiveDirectory::error(oversized.c_str()).empty());
    const std::string hugeMember = work + "/huge-member.zip";
    writeArchive(hugeMember, archive_write_set_format_zip, NULL, {fileItem("x", "x")});
    setZipSizes(hugeMember, 1024U * 1024 * 1024 + 1);
    assert(row(list(app, hugeMember), "x")->info.st_size == 1LL * 1024 * 1024 * 1024 + 1);
    std::vector<Item> largeItems;
    for (int i = 0; i < 9; ++i) largeItems.push_back(fileItem("x" + std::to_string(i), "x"));
    const std::string hugeTotal = work + "/huge-total.zip";
    writeArchive(hugeTotal, archive_write_set_format_zip, NULL, largeItems);
    setZipSizes(hugeTotal, 1024U * 1024 * 1024);
    assert(list(app, hugeTotal).size() == 9);
    FXulong hugeSize = 0;
    assert(ArchiveDirectory::knownSize(hugeTotal.c_str(), hugeSize) && hugeSize == 9ULL * 1024 * 1024 * 1024);
    largeItems.clear();
    for (int i = 0; i < 100001; ++i) largeItems.push_back(folderItem("d" + std::to_string(i)));
    const std::string hugeIndex = work + "/huge-index.zip";
    writeArchive(hugeIndex, archive_write_set_format_zip, NULL, largeItems);
    assert(list(app, hugeIndex).size() == 100001 && ArchiveDirectory::error(hugeIndex.c_str()).empty());
    printf("PASS: archives over the former size and entry limits list normally\n");

    const std::string actualTotal = work + "/actual-total.zip";
    largeItems.clear();
    for (int i = 0; i < 8; ++i) largeItems.push_back(fileItem("sparse" + std::to_string(i), "x"));
    writeArchive(actualTotal, archive_write_set_format_zip, NULL, largeItems);
    assert(list(app, actualTotal).size() == 8);
    blockMode = 2;
    assert(ArchiveDirectory::extractAll(&owner, actualTotal.c_str(), safetyOut.c_str()));
    blockMode = 0;
    for (int i = 0; i < 8; ++i)
    {
        const std::string path = safetyOut + "/sparse" + std::to_string(i);
        struct stat info;
        assert(stat(path.c_str(), &info) == 0 && info.st_size == 1LL * 1024 * 1024 * 1024);
        assert(unlink(path.c_str()) == 0);
    }
    largeItems.push_back(fileItem("sparse8", "x"));
    writeArchive(actualTotal, archive_write_set_format_zip, NULL, largeItems);
    ArchiveDirectory::refresh(actualTotal.c_str());
    assert(list(app, actualTotal).size() == 9);
    blockMode = 2;
    assert(ArchiveDirectory::extractAll(&owner, actualTotal.c_str(), safetyOut.c_str()));
    blockMode = 0;
    assert(answerer.seen.empty() && !leftovers(safetyOut));
    for (int i = 0; i < 9; ++i) assert(unlink((safetyOut + "/sparse" + std::to_string(i)).c_str()) == 0);
    printf("PASS: underestimated output beyond the former 8 GiB total is written while free space lasts\n");

    const std::string split = work + "/book.part01.rar";
    writeArchive(split, archive_write_set_format_zip, NULL, {fileItem("x", "x")});
    assert(ArchiveDirectory::splitArchiveTarget((work + "/book.part02.rar").c_str()) == split.c_str());
    assert(list(app, split).empty());
    assert(ArchiveDirectory::error(split.c_str()).contains("Multi-part archives"));
    ArchiveDirectory::setExternalArchiveOpener(openSplitArchive);
    assert(ArchiveDirectory::offerSplitArchive(&owner, (work + "/book.part02.rar").c_str()));
    assert(openedSplitArchive == split.c_str());
    openedSplitArchive.clear();
    assert(!ArchiveDirectory::extractAll(&owner, split.c_str(), safetyOut.c_str()));
    assert(openedSplitArchive == split.c_str() && !exists(safetyOut + "/x"));
    openedSplitArchive.clear();
    answerer.archiverAnswer = DialogBox::ID_CANCEL;
    assert(ArchiveDirectory::offerSplitArchive(&owner, split.c_str()));
    assert(openedSplitArchive.empty());
    answerer.archiverAnswer = DialogBox::ID_ACCEPT;
    assert(ArchiveDirectory::offerSplitArchive(&owner, (work + "/missing.7z.002").c_str()));
    assert(openedSplitArchive.empty() && answerer.seen.contains("missing or unreadable"));
    answerer.seen.clear();
    ArchiveDirectory::setExternalArchiveOpener(NULL);
    assert(ArchiveDirectory::offerSplitArchive(&owner, split.c_str()));
    assert(answerer.seen.contains("external archive manager can't be opened"));
    answerer.seen.clear();
    assert(ArchiveDirectory::splitArchiveTarget((work + "/a.7z.002").c_str()) ==
           (work + "/a.7z.001").c_str());
    assert(ArchiveDirectory::splitArchiveTarget((work + "/a.TAR.GZ.003").c_str()) ==
           (work + "/a.TAR.GZ.001").c_str());
    writeText(work + "/old.RAR", "first");
    writeText(work + "/old.R00", "second");
    assert(ArchiveDirectory::splitArchiveTarget((work + "/old.R01").c_str()) == (work + "/old.RAR").c_str());
    assert(ArchiveDirectory::splitArchiveTarget((work + "/old.RAR").c_str()) == (work + "/old.RAR").c_str());
    writeText(work + "/span.zip", "entry");
    writeText(work + "/span.z01", "volume");
    assert(ArchiveDirectory::splitArchiveTarget((work + "/span.z02").c_str()) == (work + "/span.zip").c_str());
    assert(ArchiveDirectory::splitArchiveTarget((work + "/span.zip").c_str()) == (work + "/span.zip").c_str());
    assert(ArchiveDirectory::splitArchiveTarget((work + "/normal.zip").c_str()).empty());
    assert(ArchiveDirectory::splitArchiveTarget((work + "/notes.001").c_str()).empty());
    writeText(work + "/stray.r10", "data");
    assert(ArchiveDirectory::splitArchiveTarget((work + "/stray.r10").c_str()).empty());
    assert(!ArchiveDirectory::offerSplitArchive(&owner, (work + "/stray.r10").c_str()));
    assert(ArchiveDirectory::splitArchiveTarget((work + "/normal.zip.20261206").c_str()).empty());
    printf("PASS: split sets use external entry volumes; cancel, missing volumes and unavailable archivers are explicit\n");

    const std::vector<FXString> docsSource(1, (tar + "/docs").c_str());
    writeText(out + "/docs/readme.txt", "mine");
    answerer.conflictAnswers = {OverwriteBox::ID_CLICKED_CANCEL};
    assert(!ArchiveDirectory::extract(&owner, docsSource, out.c_str()));
    assert(answerer.conflictIndex == 1 && readArchiveFile(out + "/docs/readme.txt") == "mine" && !leftovers(out));
    assert(answerer.conflictText.contains(("\n" + tar + "\n").c_str()) && !answerer.conflictText.contains(".swordfish-extract"));
    answerer.conflictIndex = 0;
    answerer.conflictText.clear();
    answerer.conflictAnswers = {OverwriteBox::ID_CLICKED_OVERWRITE};
    answerer.conflictDefault = OverwriteBox::ID_CLICKED_SKIP;
    assert(ArchiveDirectory::extract(&owner, docsSource, out.c_str()));
    assert(answerer.conflictIndex > 1 && readArchiveFile(out + "/docs/readme.txt") == "mine" && !leftovers(out));
    assert(answerer.conflictText.contains(("\n" + tar + "/docs\n").c_str()));
    assert(!answerer.conflictText.contains(".swordfish-extract"));
    answerer.conflictIndex = 0;
    answerer.conflictDefault = OverwriteBox::ID_CLICKED_OVERWRITE;
    assert(ArchiveDirectory::extract(&owner, docsSource, out.c_str()));
    assert(readArchiveFile(out + "/docs/readme.txt") == "hello" && readArchiveFile(out + "/docs/hard") == "hello");
    assert(!leftovers(out));
    answerer.conflictIndex = 0;
    answerer.conflictAnswers.clear();
    answerer.conflictDefault = OverwriteBox::ID_CLICKED_RENAME;
    const std::vector<FXString> absSource(1, (tar + "/abs.txt").c_str());
    assert(ArchiveDirectory::extract(&owner, absSource, out.c_str()) && answerer.conflictIndex == 0);
    assert(ArchiveDirectory::extract(&owner, absSource, out.c_str()) && answerer.conflictIndex == 1);
    assert(readArchiveFile(out + "/abs (1).txt") == "a" && readArchiveFile(out + "/abs.txt") == "a" && !leftovers(out));
    answerer.conflictIndex = 0;
    answerer.conflictDefault = OverwriteBox::ID_CLICKED_SKIP;
    assert(answerer.seen.empty());
    assert(ArchiveDirectory::extract(&owner, std::vector<FXString>(1, (tar + "/abs.txt").c_str()),
                                     (out + "/renamed.txt").c_str()));
    assert(readArchiveFile(out + "/renamed.txt") == "a" && !leftovers(out));
    printf("PASS: name conflicts ask Cancel, Merge, Skip, Replace or Rename with the archive path; a new target name is honoured\n");

    // Plain text, including an mtree-like list, is not an archive
    writeText(work + "/notes.zip", "garbage\n");
    writeText(work + "/list.tar", "#mtree\n./x type=file size=1\n");
    assert(list(app, work + "/notes.zip").empty() && !ArchiveDirectory::error((work + "/notes.zip").c_str()).empty());
    assert(list(app, work + "/list.tar").empty() && !ArchiveDirectory::error((work + "/list.tar").c_str()).empty());
    printf("PASS: text files are rejected, mtree lists included\n");

    // 7z and a .deb with a nested compressed tar
    writeArchive(work + "/a.7z", archive_write_set_format_7zip, NULL, {fileItem("inner/data.txt", "seven")});
    assert(row(list(app, work + "/a.7z/inner"), "data.txt"));
    assert(ArchiveDirectory::extract(&owner, std::vector<FXString>(1, (work + "/a.7z/inner/data.txt").c_str()),
                                     out.c_str()));
    assert(readArchiveFile(out + "/data.txt") == "seven");
    writeArchive(root + "/data.tar.xz", archive_write_set_format_pax_restricted, archive_write_add_filter_xz,
                 {fileItem("usr/bin/tool", "#!/bin/sh\n", 0755)});
    writeArchive(work + "/pkg.deb", archive_write_set_format_ar_svr4, NULL,
                 {fileItem("debian-binary", "2.0\n"), fileItem("data.tar.xz", readArchiveFile(root + "/data.tar.xz"))});
    assert(row(list(app, work + "/pkg.deb"), "data.tar.xz"));
    assert(row(list(app, work + "/pkg.deb/data.tar.xz/usr/bin"), "tool"));
    assert(ArchiveDirectory::extract(&owner,
                                     std::vector<FXString>(1, (work + "/pkg.deb/data.tar.xz/usr/bin/tool").c_str()),
                                     out.c_str()));
    assert(readArchiveFile(out + "/tool") == "#!/bin/sh\n" && (modeOf(out + "/tool") & 07777) == 0755);
    printf("PASS: 7z archives and nested .deb data are listed and copied\n");

    // ZIP passwords stay in memory and wrong attempts can be retried without leaving partial output
    assert(writeArchive(work + "/secret.zip", archive_write_set_format_zip, NULL,
                        {fileItem("secret.txt", "hidden")}, "pw"));
    assert(row(list(app, work + "/secret.zip"), "secret.txt"));
    answerer.passwords = {"wrong", "pw"};
    answerer.passwordIndex = 0;
    answerer.partialPath = out + "/secret.txt";
    assert(ArchiveDirectory::extract(&owner, std::vector<FXString>(1, (work + "/secret.zip/secret.txt").c_str()),
                                     out.c_str()));
    assert(answerer.passwordIndex == 2 && readArchiveFile(out + "/secret.txt") == "hidden" &&
           !leftovers(out));
    printf("PASS: encrypted ZIP members prompt, retry passwords and leave no partial output\n");
    if (writeArchive(work + "/secret-aes.zip", archive_write_set_format_zip, NULL,
                     {fileItem("aes-secret.txt", "hidden AES")}, "pw", "aes256"))
    {
        assert(row(list(app, work + "/secret-aes.zip"), "aes-secret.txt"));
        answerer.passwords = {"pw"};
        answerer.passwordIndex = 0;
        assert(ArchiveDirectory::extract(
            &owner, std::vector<FXString>(1, (work + "/secret-aes.zip/aes-secret.txt").c_str()), out.c_str()));
        assert(answerer.passwordIndex == 1 && readArchiveFile(out + "/aes-secret.txt") == "hidden AES");
        printf("PASS: AES-encrypted ZIP members can be opened when libarchive crypto is available\n");
    }
    else
    {
        printf("SKIP: AES-encrypted ZIP fixture unavailable in this libarchive build\n");
        return 77;
    }

    ArchiveDirectory::setFormats(ArchiveDirectory::FORMAT_ALL & ~ArchiveDirectory::FORMAT_TAR);
    assert(!ArchiveDirectory::handles(tar.c_str()) && !ArchiveDirectory::isArchiveName("a.tar.gz"));
    assert(ArchiveDirectory::isArchiveName("a.zip") && ArchiveDirectory::isArchiveName("a.gz"));
    ArchiveDirectory::setFormats(ArchiveDirectory::FORMAT_ALL);
    assert(ArchiveDirectory::handles(tar.c_str()));
    printf("PASS: unticked format groups show as files; .tar.gz follows the tar group\n");

    {
        const std::string created = work + "/created.zip";
        assert(chdir(work.c_str()) == 0);
        writeText(work + "/first.txt", "1");
        writeText(work + "/second.txt", "2");
        File maker(&owner, "Create archive", ARCHIVE);
        maker.create();
        assert(maker.archive("'created.zip'", "zip -r 'created.zip' 'first.txt' ", {"first.txt"}));
        answerer.conflictIndex = 0;
        answerer.conflictDefault = OverwriteBox::ID_CLICKED_OVERWRITE;
        assert(maker.archive("'created.zip'", "zip -r 'created.zip' 'second.txt' ", {"second.txt"}));
        assert(answerer.conflictIndex == 1);
        auto createdRows = list(app, created);
        assert(createdRows.size() == 1 && row(createdRows, "second.txt"));
        answerer.conflictIndex = 0;
        assert(!maker.archive("'created.zip'", "zip -r 'created.zip' 'missing.txt' ", {"missing.txt"}));
        assert(answerer.conflictIndex == 1 && row(list(app, created), "second.txt"));
        answerer.conflictDefault = OverwriteBox::ID_CLICKED_SKIP;
        answerer.seen.clear();
        DIR* dir = opendir(work.c_str());
        while (struct dirent* entry = readdir(dir)) assert(!strstr(entry->d_name, ".swordfish-new-"));
        closedir(dir);
        printf("PASS: Add to Archive overwrite replaces the archive only when the new one is complete\n");
    }

    ArchiveDirectory::setEnabled(false);
    assert(!ArchiveDirectory::handles(tar.c_str()) && !ArchiveDirectory::containsAny(("file://" + tar + "/docs\r\n").c_str()));
    assert(ArchiveDirectory::forceArchive(sfx.c_str()) && ArchiveDirectory::handles(sfx.c_str()) &&
           ArchiveDirectory::contains((sfx + "/payload/readme.txt").c_str()) &&
           ArchiveDirectory::containsAny(("file://" + sfx + "/payload/readme.txt\r\n").c_str()));
    printf("PASS: preference disables implicit archives while explicit archive selection remains available\n");

    checkCacheOwnership(app, work);

    std::string command = "rm -rf '" + root + "'";
    assert(system(command.c_str()) == 0);
    return 0;
}
