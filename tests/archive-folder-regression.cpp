#include "config.h"

#include <fx.h>
#include "i18n.h"
#include "ArchiveDirectory.h"
#include "MessageBox.h"

#include <archive.h>
#include <archive_entry.h>
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

// Answers message boxes shown by the archive code and remembers their text
class Answerer : public FXObject
{
    FXApp& app;
public:
    FXString seen;
    FXint answer = MessageBox::ID_CLICKED_OK;
    explicit Answerer(FXApp& application) : app(application) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        if (MessageBox* box = dynamic_cast<MessageBox*>(app.getModalWindow()))
        {
            seen += box->getText() + "\n";
            box->handle(this, FXSEL(SEL_COMMAND, answer), NULL);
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

static void writeArchive(const std::string& path, int (*format)(struct archive*), int (*filter)(struct archive*),
                         const std::vector<Item>& items, const char* passphrase = NULL)
{
    struct archive* writer = archive_write_new();
    assert(format(writer) == ARCHIVE_OK);
    if (filter) assert(filter(writer) == ARCHIVE_OK);
    if (passphrase)
    {
        assert(archive_write_set_options(writer, "zip:encryption=zipcrypt") == ARCHIVE_OK);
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

static FXObject watcher;

// Lists an archive folder, waiting for the background index
static std::vector<RemoteDirectory::Entry> list(FXApp& app, const std::string& path)
{
    ArchiveDirectory::entries(&app, path.c_str(), &watcher, 1);
    for (int i = 0; i < 1000 && ArchiveDirectory::loading(FXString(path.c_str())); ++i)
    {
        app.runOneEvent(false);
        usleep(5000);
        ArchiveDirectory::entries(&app, path.c_str(), &watcher, 1);
    }
    assert(!ArchiveDirectory::loading(FXString(path.c_str())));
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

    writeText(out + "/docs/readme.txt", "mine");
    assert(!ArchiveDirectory::extract(&owner, std::vector<FXString>(1, (tar + "/docs").c_str()), out.c_str()));
    assert(answerer.seen.contains("All items already exist") && readArchiveFile(out + "/docs/readme.txt") == "mine");
    answerer.seen = FXString::null;
    assert(ArchiveDirectory::extract(&owner, std::vector<FXString>(1, (tar + "/abs.txt").c_str()),
                                     (out + "/renamed.txt").c_str()));
    assert(readArchiveFile(out + "/renamed.txt") == "a" && !leftovers(out));
    printf("PASS: existing items are never overwritten and a new target name is honoured\n");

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

    // Encrypted members are listed but not copied
    writeArchive(work + "/secret.zip", archive_write_set_format_zip, NULL, {fileItem("secret.txt", "hidden")}, "pw");
    assert(row(list(app, work + "/secret.zip"), "secret.txt"));
    answerer.seen = FXString::null;
    assert(!ArchiveDirectory::extract(&owner, std::vector<FXString>(1, (work + "/secret.zip/secret.txt").c_str()),
                                      out.c_str()));
    assert(answerer.seen.contains("encrypted") && !exists(out + "/secret.txt") && !leftovers(out));
    printf("PASS: encrypted members report an error and leave nothing behind\n");

    ArchiveDirectory::setEnabled(false);
    assert(!ArchiveDirectory::handles(tar.c_str()) && !ArchiveDirectory::containsAny(("file://" + tar + "/docs\r\n").c_str()));
    printf("PASS: turning the preference off treats archives as files\n");

    std::string command = "rm -rf '" + root + "'";
    assert(system(command.c_str()) == 0);
    return 0;
}
