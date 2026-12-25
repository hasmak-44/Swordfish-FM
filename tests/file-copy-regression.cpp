#include "config.h"

#include <fx.h>
#include <X11/Xlib.h>
#include "AppLogger.h"
#include "i18n.h"
#include "xfedefs.h"
#include "File.h"
#include "MessageBox.h"
#include "xfeutils.h"

#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fstream>
#include <glib.h>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

static File* activeCopy = NULL;
static FXString watchedTarget;
static std::string expectedTarget;
static FXbool partSeen = false;
static FXbool directSeen = false;
static FXbool cancelAtPart = false;
static FXbool replaceAtPart = false;
static FXbool denyCleanupAtPart = false;
static FXString interceptedOutput;
static FXbool substituteFifo = false;
static FXbool failOutputStat = false;
static FXbool failTruncate = false;
static FXbool failOutputSync = false;
static FXbool failOutputClose = false;
static FXbool trackReadOutput = false;
static FXbool failReadOpen = false;
static FXbool spoofOutputType = false;
static FXbool spoofOutputIdentity = false;
static unsigned int outputSyncs = 0;
static FXString collisionSource;
static FXString collisionDestination;
static bool collisionObserved = false;
static bool failAncestorStep = false;
static FXString watchedDirectory;
static DIR* watchedStream = NULL;
static bool failDirectoryRead = false;
static bool failDirectoryClose = false;
static bool poisonDirectoryErrno = false;
static bool directoryEntrySeen = false;
static bool directoryFaultObserved = false;
static bool failDirectoryChmod = false;
static FXString watchedDirectoryChmod;
static int observedOutput = -1;
static int fifoReader = -1;

extern "C" int __real_open(const char*, int, ...);
extern "C" int __wrap_open(const char* path, int flags, ...)
{
    bool output = !interceptedOutput.empty() && interceptedOutput == path &&
                  ((flags & O_ACCMODE) == O_WRONLY ||
                   (trackReadOutput && (flags & O_ACCMODE) == O_RDONLY));
    if (output && failReadOpen && (flags & O_ACCMODE) == O_RDONLY)
    {
        failReadOpen = false;
        errno = EIO;
        return -1;
    }
    if (output && substituteFifo)
    {
        substituteFifo = false;
        assert(rename(path, (interceptedOutput + ".displaced").text()) == 0);
        assert(mkfifo(path, 0600) == 0);
        fifoReader = __real_open(path, O_RDONLY | O_NONBLOCK);
        assert(fifoReader >= 0);
    }
    bool hasMode = (flags & O_CREAT) != 0;
#ifdef O_TMPFILE
    hasMode = hasMode || (flags & O_TMPFILE) == O_TMPFILE;
#endif
    int result;
    if (hasMode)
    {
        va_list args;
        va_start(args, flags);
        mode_t mode = va_arg(args, int);
        va_end(args);
        result = __real_open(path, flags, mode);
    }
    else result = __real_open(path, flags);
    if (output && result >= 0) observedOutput = result;
    return result;
}

extern "C" int __real_ftruncate(int, off_t);
extern "C" int __real_fstat(int, struct stat*);
extern "C" int __wrap_fstat(int fd, struct stat* info)
{
    if (failOutputStat && fd == observedOutput)
    {
        failOutputStat = false;
        errno = EIO;
        return -1;
    }
    int result = __real_fstat(fd, info);
    if (result == 0 && fd == observedOutput)
    {
        if (spoofOutputType)
        {
            spoofOutputType = false;
            info->st_mode = (info->st_mode & ~S_IFMT) | S_IFIFO;
        }
        if (spoofOutputIdentity)
        {
            spoofOutputIdentity = false;
            info->st_ino ^= 1;
        }
    }
    return result;
}

extern "C" int __wrap_ftruncate(int fd, off_t length)
{
    if (failTruncate && fd == observedOutput)
    {
        failTruncate = false;
        errno = ENOSPC;
        return -1;
    }
    return __real_ftruncate(fd, length);
}

extern "C" int __real_fdatasync(int);
extern "C" int __wrap_fdatasync(int fd)
{
    if (fd == observedOutput)
    {
        ++outputSyncs;
        if (failOutputSync)
        {
            failOutputSync = false;
            errno = EIO;
            return -1;
        }
    }
    return __real_fdatasync(fd);
}

extern "C" int __real_close(int);
extern "C" int __wrap_close(int fd)
{
    int result = __real_close(fd);
    if (fd == observedOutput)
    {
        observedOutput = -1;
        if (failOutputClose && result == 0)
        {
            failOutputClose = false;
            errno = EIO;
            return -1;
        }
    }
    return result;
}

extern "C" int __real_lstat(const char*, struct stat*);
extern "C" int __wrap_lstat(const char* path, struct stat* info)
{
    int result = __real_lstat(path, info);
    if (result == 0 && !collisionSource.empty() && collisionSource == path)
    {
        struct stat destination;
        if (__real_lstat(collisionDestination.text(), &destination) == 0)
        {
            assert(info->st_dev != destination.st_dev);
            info->st_ino = destination.st_ino;
            collisionObserved = true;
        }
    }
    return result;
}

extern "C" int __real_openat(int, const char*, int, ...);
extern "C" int __wrap_openat(int dirfd, const char* path, int flags, ...)
{
    if (failAncestorStep && std::strcmp(path, "..") == 0)
    {
        failAncestorStep = false;
        errno = EACCES;
        return -1;
    }
    if (flags & O_CREAT)
    {
        va_list args;
        va_start(args, flags);
        mode_t mode = va_arg(args, int);
        va_end(args);
        return __real_openat(dirfd, path, flags, mode);
    }
    return __real_openat(dirfd, path, flags);
}

extern "C" DIR* __real_opendir(const char*);
extern "C" struct dirent* __real_readdir(DIR*);
extern "C" int __real_closedir(DIR*);
extern "C" DIR* __wrap_opendir(const char* path)
{
    DIR* stream = __real_opendir(path);
    if (stream && !watchedDirectory.empty() && watchedDirectory == path) watchedStream = stream;
    return stream;
}

extern "C" struct dirent* __wrap_readdir(DIR* stream)
{
    if (stream == watchedStream && failDirectoryRead && directoryEntrySeen)
    {
        failDirectoryRead = false;
        directoryFaultObserved = true;
        errno = EIO;
        return NULL;
    }
    struct dirent* entry = __real_readdir(stream);
    if (stream == watchedStream && entry)
    {
        if (std::strcmp(entry->d_name, ".") != 0 && std::strcmp(entry->d_name, "..") != 0)
            directoryEntrySeen = true;
        if (poisonDirectoryErrno) errno = EIO;
    }
    return entry;
}

extern "C" int __wrap_closedir(DIR* stream)
{
    bool watched = stream == watchedStream;
    if (watched) watchedStream = NULL;
    int result = __real_closedir(stream);
    if (watched && failDirectoryClose && result == 0)
    {
        failDirectoryClose = false;
        directoryFaultObserved = true;
        errno = EIO;
        return -1;
    }
    return result;
}

extern "C" int __real_chmod(const char*, mode_t);
extern "C" int __wrap_chmod(const char* path, mode_t mode)
{
    if (failDirectoryChmod && !watchedDirectoryChmod.empty() &&
        watchedDirectoryChmod == path)
    {
        failDirectoryChmod = false;
        errno = EIO;
        return -1;
    }
    return __real_chmod(path, mode);
}

class CleanupNotice : public FXObject
{
    FXApp& app;
    FXString expected, expectedExtra;
public:
    FXbool seen = false;
    CleanupNotice(FXApp& application, const FXString& text, const FXString& extra = FXString::null) :
        app(application), expected(text), expectedExtra(extra) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        MessageBox* dialog = dynamic_cast<MessageBox*>(app.getModalWindow());
        if (!dialog) { app.addTimeout(this, 1, 10); return 1; }
        // MessageBox inserts line breaks based on the length of the fixture path.
        FXString text = dialog->getText();
        text.substitute("\n", "");
        if (dialog->getTitle() != "Error" || !text.contains(expected) ||
            (!expectedExtra.empty() && !text.contains(expectedExtra)))
        {
            fprintf(stderr, "Expected Error containing '%s', got '%s': %s\n",
                    expected.text(), dialog->getTitle().text(), text.text());
            abort();
        }
        seen = true;
        dialog->handle(this, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        return 1;
    }
};

static void captureProgressDialog(FXApp& app, File& progress)
{
    const char* path = getenv("SWORDFISH_TEST_DELETE_DIALOG_SCREENSHOT");
    if (!path) return;

    for (FXint i = 0; i < 10; ++i)
    {
        app.runOneEvent(false);
        usleep(10000);
    }
    app.repaint();
    app.flush();
    char window[32];
    snprintf(window, sizeof(window), "0x%lx", (unsigned long)progress.id());
    XSync(static_cast<Display*>(app.getDisplay()), False);
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0)
    {
        execlp("import", "import", "-window", window, path, static_cast<char*>(NULL));
        _exit(127);
    }
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static void writeFile(const FXString& path, const std::string& data)
{
    std::ofstream file(path.text(), std::ios::binary | std::ios::trunc);
    assert(file);
    file.write(data.data(), data.size());
    file.close();
    assert(file);
}

static std::string readFile(const FXString& path)
{
    std::ifstream file(path.text(), std::ios::binary);
    assert(file);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

static void assertTransferLockRemoved(const FXString& path)
{
    gchar* digest = g_compute_checksum_for_string(G_CHECKSUM_SHA256, path.text(), path.length());
    FXString lock;
    lock.format("/tmp/swordfish-transfer-%lu/%s", static_cast<unsigned long>(getuid()), digest);
    g_free(digest);
    assert(access(lock.text(), F_OK) != 0 && errno == ENOENT);
}

static void checkLogRotation(const FXString& root)
{
    const char* saved = getenv("SWORDFISH_PORTABLE_DATA");
    const bool hadProfile = saved != NULL;
    FXString previousProfile = hadProfile ? saved : "";
    FXString profile = root + "/log-profile";
    assert(setenv("SWORDFISH_PORTABLE_DATA", profile.text(), 1) == 0);
    FXuint previousLevel = appLogLevel();
    appLogSetLevel(APP_LOG_LEVEL_DETAILED);

    const FXString active = profile + "/logs/listing-diagnostic.log";
    const FXString archive = active + ".1";
    const off_t limit = 2 * 1024 * 1024;
    appLog(APP_LOG_LISTING_DIAGNOSTIC, "initial");
    const std::string previous(limit - 1, 'L');
    writeFile(active, previous);
    writeFile(archive, "older rotation");
    appLog(APP_LOG_LISTING_DIAGNOSTIC, "rotated", "keep the entire record");
    assert(readFile(archive) == previous);
    assert(readFile(active).find("event=rotated keep the entire record\n") != std::string::npos);

    const std::string almostFull(limit - 1, 'A');
    writeFile(active, almostFull);
    pid_t child = fork();
    assert(child >= 0);
    FXString details('B', limit / 3);
    for (int i = 0; i < 2; ++i)
        appLog(APP_LOG_LISTING_DIAGNOSTIC, child ? "parent-writer" : "child-writer", details);
    if (child == 0) _exit(0);
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::string current = readFile(active), rotated = readFile(archive);
    assert(current.size() <= static_cast<size_t>(limit) && rotated.size() <= static_cast<size_t>(limit));
    const std::string combined = rotated + current;
    for (const char* marker : {"event=parent-writer ", "event=child-writer "})
    {
        size_t first = combined.find(marker);
        size_t second = combined.find(marker, first + 1);
        assert(first != std::string::npos && second != std::string::npos &&
               combined.find(marker, second + 1) == std::string::npos);
    }

    const FXString startup = profile + "/logs/startup.log";
    appStartupBegin();
    appStartupFinish("test-ready");
    const std::string previousStartup(128 * 1024 - 1, 'S');
    writeFile(startup, previousStartup);
    appStartupMark("test-later-step");
    assert(readFile(startup + ".1") == previousStartup);
    assert(readFile(startup).find("test-later-step\n") != std::string::npos);
    assert(unlink(startup.text()) == 0 && unlink((startup + ".1").text()) == 0);
    assert(unlink(active.text()) == 0 && unlink(archive.text()) == 0);
    assert(rmdir((profile + "/logs").text()) == 0 && rmdir(profile.text()) == 0);
    if (hadProfile) assert(setenv("SWORDFISH_PORTABLE_DATA", previousProfile.text(), 1) == 0);
    else assert(unsetenv("SWORDFISH_PORTABLE_DATA") == 0);
    appLogSetLevel(previousLevel);
    puts("PASS: diagnostic logs rotate at 2 MiB with concurrent writers; startup logs rotate at 128 KiB");
}

static void observeCopy(void*, const FXString& changed)
{
    FXString part = watchedTarget + ".part";
    struct stat info;
    if ((changed != part && changed != watchedTarget) || lstat(changed.text(), &info) != 0) return;
    if (changed == part)
    {
        partSeen = true;
        if (!expectedTarget.empty()) assert(readFile(watchedTarget) == expectedTarget);
    }
    else directSeen = true;
    if (cancelAtPart && info.st_size > 0)
    {
        cancelAtPart = false;
        if (replaceAtPart)
        {
            replaceAtPart = false;
            assert(rename(changed.text(), (changed + ".displaced").text()) == 0);
            writeFile(changed, "unrelated replacement");
        }
        if (denyCleanupAtPart)
        {
            denyCleanupAtPart = false;
            assert(chmod(FXPath::directory(changed).text(), 0500) == 0);
        }
        activeCopy->onCmdCancel(NULL, 0, NULL);
    }
}

static int copyFile(FXApp* app, const FXString& source, const FXString& target,
                    FXulong size, FXbool cancel, FXbool moving = false)
{
    File transfer(app, moving ? _("Move regression") : _("Copy regression"), moving ? MOVE : COPY);
    transfer.create();
    activeCopy = &transfer;
    transfer.setChangeCallback(observeCopy, NULL);
    watchedTarget = target;
    partSeen = false;
    directSeen = false;
    cancelAtPart = cancel;
    return moving ? transfer.fmove(source, target, "", size, xf_getcurrenttime()) :
                    transfer.copy(source, target, "", size, xf_getcurrenttime(), false, false);
}

static void checkDirectorySymlinkReplacement(FXApp& app, const FXString& root, const char* selected)
{
    const char* second = getenv("SWORDFISH_TEST_SECOND_DIR");
    assert(second);
    FXuint previousConfirm = app.reg().readUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", false);
    bool matched = false;
    for (const char* route : {"copy", "merge", "move"})
    {
        FXbool moving = std::strcmp(route, "move") == 0;
        FXbool merging = std::strcmp(route, "merge") == 0;
        for (const char* mode : {"direct", "staged", "collision"})
        {
            FXbool staged = std::strcmp(mode, "staged") == 0;
            FXbool collision = std::strcmp(mode, "collision") == 0;
            if (merging && collision) continue;
            FXString name = FXString(route) + "-" + mode;
            if (selected && name != selected) continue;
            matched = true;
            FXString sourceDir = (moving ? FXString(second) : root) + "/source-" + name;
            FXString targetDir = root + "/destination-" + name;
            FXString referent = root + "/referent-" + name;
            assert(mkdir(sourceDir.text(), 0700) == 0);
            assert(mkdir(targetDir.text(), 0700) == 0);
            assert(mkdir(referent.text(), 0700) == 0);
            if (merging)
            {
                assert(mkdir((sourceDir + "/group").text(), 0700) == 0);
                assert(mkdir((targetDir + "/group").text(), 0700) == 0);
            }
            FXString source = sourceDir + (merging ? "/group/item" : "/item");
            FXString destination = targetDir + (merging ? "/group/item" : "/item");
            writeFile(source, "incoming");
            writeFile(referent + "/item", "untouched");
            assert(::symlink(referent.text(), destination.text()) == 0);
            if (collision) writeFile(destination + ".part", "unrelated");
            app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate",
                                         staged ? COPY_INTERMEDIATE_ALWAYS : COPY_INTERMEDIATE_NEVER);
            expectedTarget.clear();
            int result = copyFile(&app, merging ? sourceDir + "/group" : source,
                                  targetDir, 8, false, moving);
            struct stat info;
            assert(readFile(referent + "/item") == "untouched");
            assert(lstat(destination.text(), &info) == 0);
            if (collision)
            {
                assert(result != true && S_ISLNK(info.st_mode));
                assert(readFile(destination + ".part") == "unrelated");
                assert(unlink((destination + ".part").text()) == 0);
            }
            else
            {
                assert(result == true && S_ISREG(info.st_mode));
                assert(readFile(destination) == "incoming");
            }
            if (moving && !collision) assert(lstat(source.text(), &info) != 0 && errno == ENOENT);
            else assert(readFile(source) == "incoming" && unlink(source.text()) == 0);
            assert(unlink(destination.text()) == 0 && unlink((referent + "/item").text()) == 0);
            if (merging)
                assert(rmdir((sourceDir + "/group").text()) == 0 &&
                       rmdir((targetDir + "/group").text()) == 0);
            assert(rmdir(sourceDir.text()) == 0 && rmdir(targetDir.text()) == 0 && rmdir(referent.text()) == 0);
            printf("PASS: %s preserves the directory symlink's referent\n", name.text());
        }
    }
    assert(matched);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", previousConfirm);
}

static void checkSpecialDestinationReplacement(FXApp& app, const FXString& root, const char* selected)
{
    const char* second = getenv("SWORDFISH_TEST_SECOND_DIR");
    assert(second);
    FXuint previousConfirm = app.reg().readUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", false);
    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_NEVER);
    bool matched = false;
    for (const char* route : {"copy", "merge", "move"})
    {
        FXbool moving = std::strcmp(route, "move") == 0;
        FXbool merging = std::strcmp(route, "merge") == 0;
        for (const char* kind : {"fifo-reader", "fifo-no-reader", "fifo-collision", "socket"})
        {
            FXbool collision = std::strcmp(kind, "fifo-collision") == 0;
            if (merging && collision) continue;
            FXbool socketNode = std::strcmp(kind, "socket") == 0;
            FXString name = FXString(route) + "-" + kind;
            if (selected && name != selected) continue;
            matched = true;
            FXString sourceDir = (moving ? FXString(second) : root) + "/special-source-" + name;
            FXString targetDir = root + "/special-target-" + name;
            assert(mkdir(sourceDir.text(), 0700) == 0);
            assert(mkdir(targetDir.text(), 0700) == 0);
            if (merging)
            {
                assert(mkdir((sourceDir + "/group").text(), 0700) == 0);
                assert(mkdir((targetDir + "/group").text(), 0700) == 0);
            }
            FXString source = sourceDir + (merging ? "/group/item" : "/item");
            FXString destination = targetDir + (merging ? "/group/item" : "/item");
            writeFile(source, "incoming");
            int observer = -1;
            if (socketNode)
            {
                observer = ::socket(AF_UNIX, SOCK_STREAM, 0);
                assert(observer >= 0);
                struct sockaddr_un address = {};
                address.sun_family = AF_UNIX;
                assert(destination.length() < static_cast<FXint>(sizeof(address.sun_path)));
                std::strcpy(address.sun_path, destination.text());
                assert(bind(observer, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) == 0);
            }
            else
            {
                assert(mkfifo(destination.text(), 0600) == 0);
                if (std::strcmp(kind, "fifo-no-reader") != 0)
                {
                    observer = ::open(destination.text(), O_RDONLY | O_NONBLOCK);
                    assert(observer >= 0);
                }
            }
            if (collision) writeFile(destination + ".part", "unrelated");
            expectedTarget.clear();
            int result = copyFile(&app, merging ? sourceDir + "/group" : source,
                                  targetDir, 8, false, moving);
            if (!socketNode && observer >= 0)
            {
                char data[32];
                assert(read(observer, data, sizeof(data)) == 0);
            }
            if (observer >= 0) assert(close(observer) == 0);
            struct stat info;
            assert(lstat(destination.text(), &info) == 0);
            if (collision)
            {
                assert(result != true && S_ISFIFO(info.st_mode));
                assert(readFile(destination + ".part") == "unrelated");
                assert(unlink((destination + ".part").text()) == 0);
            }
            else
            {
                assert(result == true && S_ISREG(info.st_mode));
                assert(readFile(destination) == "incoming");
            }
            if (moving && !collision) assert(lstat(source.text(), &info) != 0 && errno == ENOENT);
            else assert(readFile(source) == "incoming" && unlink(source.text()) == 0);
            assert(unlink(destination.text()) == 0);
            if (merging)
                assert(rmdir((sourceDir + "/group").text()) == 0 &&
                       rmdir((targetDir + "/group").text()) == 0);
            assert(rmdir(sourceDir.text()) == 0 && rmdir(targetDir.text()) == 0);
            printf("PASS: %s never writes data into a special destination\n", name.text());
        }
    }
    assert(matched);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", previousConfirm);
}

static void checkOutputRaces(FXApp& app, const FXString& root, const char* selected)
{
    const char* second = getenv("SWORDFISH_TEST_SECOND_DIR");
    assert(second);
    FXuint previousConfirm = app.reg().readUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", false);
    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_NEVER);
    bool matched = false;
    for (const char* name : {"copy-fifo-race", "move-fifo-race", "stat-existing", "stat-new",
                             "truncate-existing", "truncate-new"})
    {
        if (selected && std::strcmp(selected, name) != 0) continue;
        matched = true;
        FXbool moving = std::strcmp(name, "move-fifo-race") == 0;
        FXbool fifoRace = std::strstr(name, "fifo-race") != NULL;
        FXbool statError = std::strncmp(name, "stat-", 5) == 0;
        FXbool existing = std::strcmp(name, "truncate-new") != 0 && std::strcmp(name, "stat-new") != 0;
        FXString sourceDir = (moving ? FXString(second) : root) + "/race-source-" + name;
        FXString targetDir = root + "/race-target-" + name;
        assert(mkdir(sourceDir.text(), 0700) == 0 && mkdir(targetDir.text(), 0700) == 0);
        FXString source = sourceDir + "/item";
        FXString destination = targetDir + "/item";
        writeFile(source, "incoming");
        if (existing) writeFile(destination, "original");
        interceptedOutput = destination;
        substituteFifo = fifoRace;
        failOutputStat = statError;
        failTruncate = !fifoRace && !statError;
        observedOutput = -1;
        fifoReader = -1;
        CleanupNotice notice(app, fifoRace ? "regular file" : statError ?
                             (existing ? "check" : "may have been left") : "prepare");
        app.addTimeout(&notice, 1, 10);
        expectedTarget.clear();
        int result = copyFile(&app, source, targetDir, 8, false, moving);
        app.removeTimeout(&notice, 1);
        interceptedOutput.clear();
        assert(result != true && notice.seen);
        assert(readFile(source) == "incoming");
        struct stat info;
        if (fifoRace)
        {
            assert(!substituteFifo && fifoReader >= 0);
            char data[32];
            assert(read(fifoReader, data, sizeof(data)) == 0 && close(fifoReader) == 0);
            assert(lstat(destination.text(), &info) == 0 && S_ISFIFO(info.st_mode));
            assert(readFile(destination + ".displaced") == "original");
            assert(unlink(destination.text()) == 0 && unlink((destination + ".displaced").text()) == 0);
        }
        else
        {
            assert(statError ? !failOutputStat : !failTruncate);
            if (existing)
            {
                assert(readFile(destination) == "original");
                assert(unlink(destination.text()) == 0);
            }
            else if (statError)
            {
                assert(readFile(destination).empty());
                assert(unlink(destination.text()) == 0);
            }
            else assert(lstat(destination.text(), &info) != 0 && errno == ENOENT);
        }
        assert(unlink(source.text()) == 0 && rmdir(sourceDir.text()) == 0 && rmdir(targetDir.text()) == 0);
        printf("PASS: %s fails safely without writing into the wrong file\n", name);
    }
    assert(matched);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", previousConfirm);
}

static void checkMtpSpecialDestination(FXApp& app, const FXString& root)
{
    FXString targetDir = root + "/mtp:host=special";
    FXString tools = root + "/special-tools";
    assert(mkdir(targetDir.text(), 0700) == 0 && mkdir(tools.text(), 0700) == 0);
    FXString source = root + "/item";
    FXString destination = targetDir + "/item";
    writeFile(source, "incoming");
    assert(mkfifo(destination.text(), 0600) == 0);
    int reader = ::open(destination.text(), O_RDONLY | O_NONBLOCK);
    assert(reader >= 0);
    writeFile(tools + "/gio", "#!/bin/sh\n"
        "case \"$1\" in\n"
        "copy) shift; [ \"$1\" != -T ] || shift; [ \"$1\" != -i ] || shift; /bin/cat \"$1\" > \"$2\" ;;\n"
        "move) shift; [ \"$1\" != -T ] || shift; /bin/mv -T \"$1\" \"$2\" ;;\n"
        "*) exit 64 ;;\n"
        "esac\n");
    assert(chmod((tools + "/gio").text(), 0700) == 0);
    const char* previous = getenv("SWORDFISH_HOST_PATH");
    FXString saved = previous ? previous : "";
    bool hadPrevious = previous != NULL;
    assert(setenv("SWORDFISH_HOST_PATH", (tools + ":/usr/bin:/bin").text(), 1) == 0);
    FXuint previousConfirm = app.reg().readUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", false);
    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_NEVER);
    expectedTarget.clear();
    int result = copyFile(&app, source, targetDir, 8, false);
    char data[32];
    assert(read(reader, data, sizeof(data)) == 0 && close(reader) == 0);
    struct stat info;
    assert(result == true && lstat(destination.text(), &info) == 0 && S_ISREG(info.st_mode));
    assert(readFile(destination) == "incoming" && readFile(source) == "incoming");
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", previousConfirm);
    if (hadPrevious) assert(setenv("SWORDFISH_HOST_PATH", saved.text(), 1) == 0);
    else assert(unsetenv("SWORDFISH_HOST_PATH") == 0);
    assert(unlink(source.text()) == 0 && unlink(destination.text()) == 0);
    assert(unlink((tools + "/gio").text()) == 0 && rmdir(tools.text()) == 0 && rmdir(targetDir.text()) == 0);
    puts("PASS: GIO stages a special destination without writing into it");
}

static void checkRealGioStagedCopy(FXApp& app, const FXString& root)
{
    FXString targetDir = root + "/mtp:host=real-gio";
    FXString source = root + "/gio-source";
    FXString destination = targetDir + "/gio-source";
    assert(mkdir(targetDir.text(), 0700) == 0);
    writeFile(source, "incoming");
    writeFile(destination, "previous");
    const char* previous = getenv("SWORDFISH_HOST_PATH");
    FXString saved = previous ? previous : "";
    bool hadPrevious = previous != NULL;
    const char* path = getenv("PATH");
    assert(path && *path && setenv("SWORDFISH_HOST_PATH", path, 1) == 0);
    FXuint previousConfirm = app.reg().readUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", false);
    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_ALWAYS);
    CleanupNotice notice(app, "Unknown option");
    app.addTimeout(&notice, 1, 10);
    expectedTarget.clear();
    int result = copyFile(&app, source, targetDir, 8, false);
    app.removeTimeout(&notice, 1);
    assert(result == true && !notice.seen);
    assert(readFile(source) == "incoming" && readFile(destination) == "incoming");
    struct stat info;
    assert(lstat((destination + ".part").text(), &info) != 0 && errno == ENOENT);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", previousConfirm);
    if (hadPrevious) assert(setenv("SWORDFISH_HOST_PATH", saved.text(), 1) == 0);
    else assert(unsetenv("SWORDFISH_HOST_PATH") == 0);
    assert(unlink(source.text()) == 0 && unlink(destination.text()) == 0 && rmdir(targetDir.text()) == 0);
    puts("PASS: real GIO publishes a staged replacement");
}

static void checkMtpNeverStagingRace(FXApp& app, const FXString& root)
{
    FXString tools = root + "/mtp-never-race-tools";
    assert(mkdir(tools.text(), 0700) == 0);
    writeFile(tools + "/gio",
        "#!/bin/sh\n"
        "operation=$1; shift\n"
        "[ \"$operation\" = copy ] || exit 64\n"
        "[ \"$1\" != -T ] || shift\n"
        "[ \"$1\" != -i ] || shift\n"
        "/bin/mv \"$2\" \"$2.displaced\" 2>/dev/null || true\n"
        "/bin/mkdir \"$2\" || exit 1\n"
        "/bin/cp \"$1\" \"$2\" || exit 1\n");
    assert(chmod((tools + "/gio").text(), 0700) == 0);
    const char* previous = getenv("SWORDFISH_HOST_PATH");
    FXString saved = previous ? previous : "";
    bool hadPrevious = previous != NULL;
    assert(setenv("SWORDFISH_HOST_PATH", (tools + ":/usr/bin:/bin").text(), 1) == 0);
    FXuint previousConfirm = app.reg().readUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", false);
    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_NEVER);

    FXString parent = root + "/mtp-never-race-source";
    FXString targetDir = root + "/mtp:host=never-race";
    FXString source = parent + "/item";
    FXString destination = targetDir + "/item";
    assert(mkdir(parent.text(), 0700) == 0 && mkdir(targetDir.text(), 0700) == 0);
    writeFile(source, "incoming");
    CleanupNotice notice(app, "finish copying");
    app.addTimeout(&notice, 1, 10);
    expectedTarget.clear();
    int result = copyFile(&app, source, targetDir, 8, false);
    app.removeTimeout(&notice, 1);
    assert(result != true && notice.seen);
    assert(readFile(source) == "incoming");
    struct stat info;
    assert(lstat((destination + ".part").text(), &info) == 0 && S_ISDIR(info.st_mode));
    assert(unlink((destination + ".part/item").text()) == 0);
    assert(rmdir((destination + ".part").text()) == 0);
    assert(unlink(source.text()) == 0 && rmdir(parent.text()) == 0 && rmdir(targetDir.text()) == 0);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", previousConfirm);
    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_NEVER);
    if (hadPrevious) assert(setenv("SWORDFISH_HOST_PATH", saved.text(), 1) == 0);
    else assert(unsetenv("SWORDFISH_HOST_PATH") == 0);
    assert(unlink((tools + "/gio").text()) == 0 && rmdir(tools.text()) == 0);
    puts("PASS: MTP Never staging refuses a substituted staged target");
}

static void checkGioDirectorySubstitution(FXApp& app, const FXString& root, const char* selected)
{
    FXString tools = root + "/gio-substitution-tools";
    assert(mkdir(tools.text(), 0700) == 0);
    writeFile(tools + "/gio", "#!/bin/sh\n"
        "operation=$1; shift\n"
        "[ \"$1\" != -f ] || shift\n"
        "exact=0; if [ \"$1\" = -T ]; then exact=1; shift; fi\n"
        "[ \"$1\" != -i ] || shift\n"
        "if [ \"$operation\" = \"$SWF_GIO_SUBSTITUTE\" ]; then\n"
        "  /bin/mv \"$2\" \"$2.displaced\" || exit 1\n"
        "  /bin/mkdir \"$2\" || exit 1\n"
        "  printf sentinel > \"$2/${1##*/}\"\n"
        "fi\n"
        "if [ \"$exact\" = 1 ] && [ -d \"$2\" ]; then echo 'target is a directory' >&2; exit 1; fi\n"
        "case \"$operation\" in\n"
        "copy) /bin/cp \"$1\" \"$2\" ;;\n"
        "move) /bin/mv \"$1\" \"$2\" ;;\n"
        "*) exit 64 ;;\n"
        "esac\n");
    assert(chmod((tools + "/gio").text(), 0700) == 0);
    const char* previous = getenv("SWORDFISH_HOST_PATH");
    FXString saved = previous ? previous : "";
    bool hadPrevious = previous != NULL;
    assert(setenv("SWORDFISH_HOST_PATH", (tools + ":/usr/bin:/bin").text(), 1) == 0);
    FXuint previousConfirm = app.reg().readUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", false);
    bool matched = false;
    for (const char* route : {"copy", "move"})
    {
        if (selected && std::strcmp(selected, route) != 0) continue;
        matched = true;
        FXbool publish = std::strcmp(route, "move") == 0;
        FXString parent = root + "/gio-substitution-source-" + route;
        FXString targetDir = root + "/mtp:host=substitution-" + route;
        FXString source = parent + "/item";
        FXString destination = targetDir + "/item";
        FXString child = destination + (publish ? "/item.part" : "/item");
        assert(mkdir(parent.text(), 0700) == 0 && mkdir(targetDir.text(), 0700) == 0);
        writeFile(source, "incoming");
        writeFile(destination, "previous");
        app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate",
                                     publish ? COPY_INTERMEDIATE_ALWAYS : COPY_INTERMEDIATE_NEVER);
        assert(setenv("SWF_GIO_SUBSTITUTE", route, 1) == 0);
        CleanupNotice notice(app, publish ? "finish copying" : "copy file");
        app.addTimeout(&notice, 1, 10);
        expectedTarget.clear();
        int result = copyFile(&app, source, targetDir, 8, false);
        app.removeTimeout(&notice, 1);
        assert(result != true && notice.seen);
        assert(readFile(source) == "incoming");
        struct stat info;
        if (!publish)
        {
            assert(readFile(destination) == "previous");
            assert(lstat((destination + ".part").text(), &info) != 0 && errno == ENOENT);
            assert(lstat((destination + ".displaced").text(), &info) != 0 && errno == ENOENT);
            assert(unlink(source.text()) == 0 && unlink(destination.text()) == 0 &&
                   rmdir(parent.text()) == 0 && rmdir(targetDir.text()) == 0);
        }
        else
        {
            assert(readFile(destination + ".displaced") == "previous");
            assert(readFile(child) == "sentinel");
            assert(lstat((destination + ".part").text(), &info) != 0 && errno == ENOENT);
            assert(unlink(source.text()) == 0 && unlink(child.text()) == 0 && rmdir(destination.text()) == 0 &&
                   unlink((destination + ".displaced").text()) == 0 && rmdir(parent.text()) == 0 &&
                   rmdir(targetDir.text()) == 0);
        }
        printf("PASS: GIO %s does not redirect into a substituted directory\n", route);
    }
    assert(matched && unsetenv("SWF_GIO_SUBSTITUTE") == 0);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", previousConfirm);
    if (hadPrevious) assert(setenv("SWORDFISH_HOST_PATH", saved.text(), 1) == 0);
    else assert(unsetenv("SWORDFISH_HOST_PATH") == 0);
    assert(unlink((tools + "/gio").text()) == 0 && rmdir(tools.text()) == 0);
}

static void checkGioStageCollision(FXApp& app, const FXString& root, const char* selected)
{
    gchar* realGio = g_find_program_in_path("gio");
    assert(realGio);
    FXString tools = root + "/gio-collision-tools";
    assert(mkdir(tools.text(), 0700) == 0);
    writeFile(tools + "/gio", "#!/bin/sh\n"
        "if [ \"$1\" = move ]; then shift; exec \"$SWF_REAL_GIO\" move \"$@\"; fi\n"
        "[ \"$1\" = copy ] || exit 64; shift\n"
        "[ \"$1\" != -T ] || shift\n"
        "interactive=0; if [ \"$1\" = -i ]; then interactive=1; shift; fi\n"
        "case \"$SWF_GIO_COLLISION\" in\n"
        "race) printf unrelated > \"$2\" ;;\n"
        "race-fifo) mkfifo \"$2\" ;;\n"
        "post-fifo) mkfifo \"$2\"; exit $? ;;\n"
        "esac\n"
        "if [ \"$SWF_GIO_COLLISION\" = output ]; then\n"
        "  \"$SWF_REAL_GIO\" copy -T -i \"$1\" \"$2\" || exit $?\n"
        "  echo 'unexpected output'; exit 0\n"
        "fi\n"
        "if [ \"$interactive\" = 1 ]; then exec \"$SWF_REAL_GIO\" copy -T -i \"$1\" \"$2\"; fi\n"
        "exec \"$SWF_REAL_GIO\" copy -T \"$1\" \"$2\"\n");
    assert(chmod((tools + "/gio").text(), 0700) == 0);
    const char* previous = getenv("SWORDFISH_HOST_PATH");
    FXString saved = previous ? previous : "";
    bool hadPrevious = previous != NULL;
    assert(setenv("SWORDFISH_HOST_PATH", (tools + ":/usr/bin:/bin").text(), 1) == 0);
    assert(setenv("SWF_REAL_GIO", realGio, 1) == 0);
    g_free(realGio);
    FXuint previousConfirm = app.reg().readUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", false);
    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_ALWAYS);
    bool matched = false;
    for (const char* route : {"preexisting", "race", "fifo", "race-fifo", "output", "post-fifo"})
    {
        if (selected && std::strcmp(selected, route) != 0) continue;
        matched = true;
        FXString parent = root + "/gio-collision-source-" + route;
        FXString targetDir = root + "/mtp:host=collision-" + route;
        FXString source = parent + "/item";
        FXString destination = targetDir + "/item";
        FXString partial = destination + ".part";
        assert(mkdir(parent.text(), 0700) == 0 && mkdir(targetDir.text(), 0700) == 0);
        writeFile(source, "incoming");
        writeFile(destination, "previous");
        FXbool fifo = std::strstr(route, "fifo") != NULL;
        if (std::strcmp(route, "preexisting") == 0) writeFile(partial, "unrelated");
        if (std::strcmp(route, "fifo") == 0) assert(mkfifo(partial.text(), 0600) == 0);
        assert(setenv("SWF_GIO_COLLISION", route, 1) == 0);
        CleanupNotice notice(app, std::strcmp(route, "post-fifo") == 0 ? "finish copying" : "left untouched");
        app.addTimeout(&notice, 1, 10);
        expectedTarget.clear();
        int result = copyFile(&app, source, targetDir, 8, false);
        app.removeTimeout(&notice, 1);
        if (fifo)
        {
            struct stat info;
            assert(lstat(partial.text(), &info) == 0 && S_ISFIFO(info.st_mode));
        }
        else assert(readFile(partial) == (std::strcmp(route, "output") == 0 ? "incoming" : "unrelated"));
        assert(result != true && notice.seen);
        assert(readFile(source) == "incoming" && readFile(destination) == "previous");
        assert(unlink(source.text()) == 0 && unlink(destination.text()) == 0 && unlink(partial.text()) == 0 &&
               rmdir(parent.text()) == 0 && rmdir(targetDir.text()) == 0);
        printf("PASS: GIO preserves a %s staged-name collision\n", route);
    }
    assert(matched && unsetenv("SWF_GIO_COLLISION") == 0 && unsetenv("SWF_REAL_GIO") == 0);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", previousConfirm);
    if (hadPrevious) assert(setenv("SWORDFISH_HOST_PATH", saved.text(), 1) == 0);
    else assert(unsetenv("SWORDFISH_HOST_PATH") == 0);
    assert(unlink((tools + "/gio").text()) == 0 && rmdir(tools.text()) == 0);
}

static void checkOutputFinalization(FXApp& app, const FXString& root, const char* selected)
{
    const char* second = getenv("SWORDFISH_TEST_SECOND_DIR");
    assert(second);
    FXuint previousConfirm = app.reg().readUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", false);
    bool matched = false;
    for (const char* name : {"copy-direct-close", "copy-staged-close", "move-direct-close",
                             "move-staged-close", "move-direct-sync", "copy-staged-sync", "move-staged-sync"})
    {
        if (selected && std::strcmp(selected, name) != 0) continue;
        matched = true;
        FXbool moving = std::strncmp(name, "move-", 5) == 0;
        FXbool staged = std::strstr(name, "-staged-") != NULL;
        FXbool syncError = std::strstr(name, "-sync") != NULL;
        FXString sourceDir = (moving ? FXString(second) : root) + "/finalize-source-" + name;
        FXString targetDir = root + "/finalize-target-" + name;
        assert(mkdir(sourceDir.text(), 0700) == 0 && mkdir(targetDir.text(), 0700) == 0);
        FXString source = sourceDir + "/item";
        FXString destination = targetDir + "/item";
        writeFile(source, "incoming");
        writeFile(destination, "previous");
        app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate",
                                     staged ? COPY_INTERMEDIATE_ALWAYS : COPY_INTERMEDIATE_NEVER);
        interceptedOutput = destination + (staged ? ".part" : "");
        observedOutput = -1;
        failOutputSync = syncError;
        failOutputClose = !syncError;
        CleanupNotice notice(app, syncError ? "Can't copy file" : "finish writing");
        app.addTimeout(&notice, 1, 10);
        expectedTarget.clear();
        int result = copyFile(&app, source, targetDir, 8, false, moving);
        app.removeTimeout(&notice, 1);
        interceptedOutput.clear();
        assert(result != true && notice.seen);
        assert(syncError ? !failOutputSync : !failOutputClose);
        assert(readFile(source) == "incoming");
        struct stat info;
        assert(lstat((destination + ".part").text(), &info) != 0 && errno == ENOENT);
        if (staged)
        {
            assert(readFile(destination) == "previous");
            assert(unlink(destination.text()) == 0);
        }
        else assert(lstat(destination.text(), &info) != 0 && errno == ENOENT);
        assert(unlink(source.text()) == 0 && rmdir(sourceDir.text()) == 0 && rmdir(targetDir.text()) == 0);
        printf("PASS: %s reports the output failure and preserves the source\n", name);
    }
    assert(matched);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", previousConfirm);
}

static void checkMtpMoveFinalization(FXApp& app, const FXString& root, const char* selected)
{
    const char* second = getenv("SWORDFISH_TEST_SECOND_DIR");
    assert(second);
    FXString tools = root + "/finalize-tools";
    assert(mkdir(tools.text(), 0700) == 0);
    writeFile(tools + "/gio", "#!/bin/sh\n"
        "case \"$1\" in\n"
        "copy) shift; [ \"$1\" != -T ] || shift; [ \"$1\" != -i ] || shift; "
        "[ ! -e \"$2\" ] || exit 1; /bin/cp \"$1\" \"$2\" ;;\n"
        "move) shift; [ \"$1\" != -T ] || shift; /bin/mv -T \"$1\" \"$2\" ;;\n"
        "*) exit 64 ;;\n"
        "esac\n");
    assert(chmod((tools + "/gio").text(), 0700) == 0);
    const char* previous = getenv("SWORDFISH_HOST_PATH");
    FXString saved = previous ? previous : "";
    bool hadPrevious = previous != NULL;
    assert(setenv("SWORDFISH_HOST_PATH", (tools + ":/usr/bin:/bin").text(), 1) == 0);
    FXuint previousConfirm = app.reg().readUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", false);
    bool matched = false;
    for (const char* mode : {"staged"})
    {
        for (const char* fault : {"open", "stat", "type", "identity", "sync", "close", "none"})
        {
            FXString name = FXString(mode) + "-" + fault;
            if (selected && name != selected) continue;
            matched = true;
            FXbool staged = std::strcmp(mode, "staged") == 0;
            FXString sourceDir = FXString(second) + "/mtp-finalize-source-" + name;
            FXString targetDir = root + "/mtp:host=finalize-" + name;
            assert(mkdir(sourceDir.text(), 0700) == 0 && mkdir(targetDir.text(), 0700) == 0);
            FXString source = sourceDir + "/item";
            FXString destination = targetDir + "/item";
            writeFile(source, "incoming");
            if (staged) writeFile(destination, "previous");
            app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate",
                                         staged ? COPY_INTERMEDIATE_ALWAYS : COPY_INTERMEDIATE_NEVER);
            interceptedOutput = destination + (staged ? ".part" : "");
            observedOutput = -1;
            outputSyncs = 0;
            trackReadOutput = true;
            failReadOpen = std::strcmp(fault, "open") == 0;
            failOutputStat = std::strcmp(fault, "stat") == 0;
            spoofOutputType = std::strcmp(fault, "type") == 0;
            spoofOutputIdentity = std::strcmp(fault, "identity") == 0;
            failOutputSync = std::strcmp(fault, "sync") == 0;
            failOutputClose = std::strcmp(fault, "close") == 0;
            CleanupNotice notice(app, "sync");
            app.addTimeout(&notice, 1, 10);
            expectedTarget.clear();
            int result = copyFile(&app, source, targetDir, 8, false, true);
            app.removeTimeout(&notice, 1);
            interceptedOutput.clear();
            trackReadOutput = false;
            if (std::strcmp(fault, "none") == 0)
            {
                struct stat info;
                assert(result == true && !notice.seen && outputSyncs > 0);
                assert(lstat(source.text(), &info) != 0 && errno == ENOENT);
                assert(readFile(destination) == "incoming");
                assert(unlink(destination.text()) == 0 && rmdir(sourceDir.text()) == 0 &&
                       rmdir(targetDir.text()) == 0);
                printf("PASS: GIO %s move syncs before removing the source\n", mode);
                continue;
            }
            assert(result != true && notice.seen);
            assert(!failReadOpen && !failOutputStat && !spoofOutputType && !spoofOutputIdentity &&
                   !failOutputSync && !failOutputClose);
            assert(readFile(source) == "incoming");
            struct stat info;
            assert(lstat((destination + ".part").text(), &info) != 0 && errno == ENOENT);
            if (staged)
            {
                assert(readFile(destination) == "previous");
                assert(unlink(destination.text()) == 0);
            }
            else assert(lstat(destination.text(), &info) != 0 && errno == ENOENT);
            assert(unlink(source.text()) == 0 && rmdir(sourceDir.text()) == 0 && rmdir(targetDir.text()) == 0);
            printf("PASS: GIO %s move reports the sync failure and preserves the source\n", name.text());
        }
    }
    assert(matched);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", previousConfirm);
    if (hadPrevious) assert(setenv("SWORDFISH_HOST_PATH", saved.text(), 1) == 0);
    else assert(unsetenv("SWORDFISH_HOST_PATH") == 0);
    assert(unlink((tools + "/gio").text()) == 0 && rmdir(tools.text()) == 0);
}

static void checkDirectoryIdentity(FXApp& app, const FXString& root, const char* selected)
{
    const char* second = getenv("SWORDFISH_TEST_SECOND_DIR");
    assert(second);
    bool matched = false;
    for (const char* direction : {"to-second", "from-second"})
    {
        if (selected && std::strcmp(selected, direction) != 0) continue;
        matched = true;
        FXbool toSecond = std::strcmp(direction, "to-second") == 0;
        FXString sourceParent = (toSecond ? root : FXString(second)) + "/identity-source-" + direction;
        FXString targetParent = (toSecond ? FXString(second) : root) + "/identity-target-" + direction;
        assert(mkdir(sourceParent.text(), 0700) == 0 && mkdir(targetParent.text(), 0700) == 0);
        FXString source = sourceParent + "/tree";
        assert(mkdir(source.text(), 0700) == 0 && mkdir((source + "/nested").text(), 0700) == 0);
        writeFile(source + "/nested/payload", "preserve subtree");
        collisionSource = source + "/nested";
        collisionDestination = targetParent + "/tree";
        collisionObserved = false;
        expectedTarget.clear();
        int result = copyFile(&app, source, targetParent, 16, false);
        collisionSource.clear();
        assert(collisionObserved && result == true);
        assert(readFile(collisionDestination + "/nested/payload") == "preserve subtree");
        assert(unlink((collisionDestination + "/nested/payload").text()) == 0);
        assert(rmdir((collisionDestination + "/nested").text()) == 0 &&
               rmdir(collisionDestination.text()) == 0);
        assert(unlink((source + "/nested/payload").text()) == 0);
        assert(rmdir((source + "/nested").text()) == 0 && rmdir(source.text()) == 0);
        assert(rmdir(sourceParent.text()) == 0 && rmdir(targetParent.text()) == 0);
        collisionDestination.clear();
        printf("PASS: %s preserves a subtree when different devices share an inode number\n", direction);
    }
    assert(matched);
}

static void checkAliasedSelfCopy(FXApp& app, const FXString& root, const char* selected)
{
    bool matched = false;
    for (const char* route : {"copy", "move", "copy-check-error", "move-check-error"})
    {
        if (selected && std::strcmp(selected, route) != 0) continue;
        matched = true;
        FXString parent = root + "/self-copy-" + route;
        FXString source = parent + "/tree";
        FXString alias = root + "/self-copy-alias-" + route;
        assert(mkdir(parent.text(), 0700) == 0 && mkdir(source.text(), 0700) == 0);
        assert(mkdir((source + "/inside").text(), 0700) == 0);
        writeFile(source + "/payload", "original");
        assert(::symlink((source + "/inside").text(), alias.text()) == 0);
        FXbool checkError = std::strstr(route, "check-error") != NULL;
        CleanupNotice notice(app, checkError ? "Can't check destination" : "sub-folder");
        app.addTimeout(&notice, 1, 10);
        expectedTarget.clear();
        failAncestorStep = checkError;
        int result = copyFile(&app, source, alias, 8, false, std::strncmp(route, "move", 4) == 0);
        app.removeTimeout(&notice, 1);
        assert(result != true && notice.seen);
        if (checkError) assert(!failAncestorStep);
        struct stat info;
        assert(lstat((source + "/inside/tree").text(), &info) != 0 && errno == ENOENT);
        assert(readFile(source + "/payload") == "original");
        assert(unlink(alias.text()) == 0 && unlink((source + "/payload").text()) == 0);
        assert(rmdir((source + "/inside").text()) == 0 && rmdir(source.text()) == 0 &&
               rmdir(parent.text()) == 0);
        printf("PASS: %s through an alias into the source is rejected\n", route);
    }
    assert(matched);
}

static void checkDirectoryModeRestoration(FXApp& app, const FXString& root)
{
    FXString parent = root + "/directory-mode-parent";
    FXString source = parent + "/tree";
    FXString targetParent = root + "/directory-mode-target";
    assert(mkdir(parent.text(), 0700) == 0 && mkdir(source.text(), 0700) == 0 &&
           mkdir(targetParent.text(), 0700) == 0);
    assert(mkdir((source + "/nested").text(), 0700) == 0);
    writeFile(source + "/nested/payload", "preserved");
    assert(chmod(source.text(), 0550) == 0);
    assert(chmod((source + "/nested").text(), 0550) == 0);

    assert(copyFile(&app, source, targetParent, 9, false) == true);
    FXString destination = targetParent + "/tree";
    struct stat sourceInfo, destinationInfo, nestedDestination;
    assert(stat(source.text(), &sourceInfo) == 0);
    assert(stat(destination.text(), &destinationInfo) == 0);
    assert(stat((destination + "/nested").text(), &nestedDestination) == 0);
    assert((destinationInfo.st_mode & 07777) == (sourceInfo.st_mode & 07777));
    assert((nestedDestination.st_mode & 07777) == 0550);

    assert(chmod(destination.text(), 0700) == 0);
    assert(chmod((destination + "/nested").text(), 0700) == 0);
    unlink((destination + "/nested/payload").text());
    rmdir((destination + "/nested").text());
    rmdir(destination.text());

    watchedDirectoryChmod = destination + "/nested";
    failDirectoryChmod = true;
    CleanupNotice notice(app, "Can't restore permissions");
    app.addTimeout(&notice, 1, 10);
    assert(copyFile(&app, source, targetParent, 9, false) != true);
    app.removeTimeout(&notice, 1);
    assert(notice.seen);
    watchedDirectoryChmod.clear();

    assert(chmod((source + "/nested").text(), 0700) == 0);
    assert(chmod(source.text(), 0700) == 0);
    assert(unlink((source + "/nested/payload").text()) == 0);
    rmdir((source + "/nested").text());
    rmdir(source.text());
    rmdir(parent.text());
    rmdir(targetParent.text());
    puts("PASS: directory copies restore source modes and report restoration failures");
}

static void checkDirectoryCopyCompatibility(FXApp& app, const FXString& root)
{
    FXString parent = root + "/copy-compatibility";
    FXString source = parent + "/tree";
    assert(mkdir(parent.text(), 0700) == 0 && mkdir(source.text(), 0700) == 0);
    assert(mkdir((source + "/inside").text(), 0700) == 0);
    writeFile(source + "/payload", "original");

    FXString suffix = app.reg().readStringEntry("OPTIONS", "copysuffix", DEFAULT_COPY_SUFFIX);
    FXuint suffixPosition = app.reg().readUnsignedEntry("OPTIONS", "copysuffix_pos", 0);
    FXString duplicate = xf_buildcopyname(source, true, suffix, suffixPosition);
    assert(copyFile(&app, source, parent, 8, false) == true);
    assert(readFile(duplicate + "/payload") == "original");

    FXString alias = parent + "/alias";
    FXString copiedAlias = source + "/inside/alias";
    assert(::symlink(source.text(), alias.text()) == 0);
    assert(copyFile(&app, alias, source + "/inside", 0, false) == true);
    struct stat info;
    assert(lstat(copiedAlias.text(), &info) == 0 && S_ISLNK(info.st_mode));
    assert(xf_readlink(copiedAlias) == source);

    assert(unlink(copiedAlias.text()) == 0 && unlink(alias.text()) == 0);
    assert(unlink((duplicate + "/payload").text()) == 0 && rmdir((duplicate + "/inside").text()) == 0 &&
           rmdir(duplicate.text()) == 0);
    assert(unlink((source + "/payload").text()) == 0 && rmdir((source + "/inside").text()) == 0 &&
           rmdir(source.text()) == 0 && rmdir(parent.text()) == 0);
    puts("PASS: same-folder directory copies and symlink copies retain their behavior");
}

static void checkDirectoryEnumeration(FXApp& app, const FXString& root, const char* selected)
{
    const char* second = getenv("SWORDFISH_TEST_SECOND_DIR");
    assert(second);
    bool matched = false;
    for (const char* route : {"copy-read", "copy-close", "copy-both", "copy-errno",
                              "move-read", "move-close", "move-both", "move-errno"})
    {
        if (selected && std::strcmp(selected, route) != 0) continue;
        matched = true;
        FXbool moving = std::strncmp(route, "move", 4) == 0;
        FXbool bothFail = std::strstr(route, "-both") != NULL;
        FXbool readFailure = bothFail || std::strstr(route, "-read") != NULL;
        FXbool closeFailure = bothFail || std::strstr(route, "-close") != NULL;
        FXString parent = root + "/enumeration-source-" + route;
        FXString source = parent + "/tree";
        FXString targetParent = (moving ? FXString(second) : root) + "/enumeration-target-" + route;
        FXString destination = targetParent + "/tree";
        assert(mkdir(parent.text(), 0700) == 0 && mkdir(source.text(), 0700) == 0 &&
               mkdir(targetParent.text(), 0700) == 0);
        writeFile(source + "/first", "first");
        writeFile(source + "/second", "second");
        CleanupNotice notice(app, readFailure ? "read folder" : "close folder", bothFail ? "close folder" : "");
        if (readFailure || closeFailure) app.addTimeout(&notice, 1, 10);
        watchedDirectory = source;
        watchedStream = NULL;
        failDirectoryRead = readFailure;
        failDirectoryClose = closeFailure;
        poisonDirectoryErrno = !readFailure && !closeFailure;
        directoryEntrySeen = directoryFaultObserved = false;
        int result = copyFile(&app, source, targetParent, 0, false, moving);
        app.removeTimeout(&notice, 1);
        watchedDirectory.clear();
        poisonDirectoryErrno = false;
        assert(watchedStream == NULL && directoryEntrySeen && !failDirectoryRead && !failDirectoryClose);
        assert((readFailure || closeFailure) ? (directoryFaultObserved && result != true && notice.seen) :
                                               (result == true && !notice.seen));
        struct stat info;
        bool sourcePresent = lstat(source.text(), &info) == 0 && S_ISDIR(info.st_mode);
        assert(sourcePresent == (!moving || readFailure || closeFailure));
        unsigned int sourceFiles = 0, destinationFiles = 0;
        for (const char* name : {"first", "second"})
        {
            FXString src = source + "/" + name, dst = destination + "/" + name;
            bool srcPresent = lstat(src.text(), &info) == 0;
            bool dstPresent = lstat(dst.text(), &info) == 0;
            assert(srcPresent || dstPresent);
            if (srcPresent) { assert(readFile(src) == name); ++sourceFiles; assert(unlink(src.text()) == 0); }
            if (dstPresent) { assert(readFile(dst) == name); ++destinationFiles; assert(unlink(dst.text()) == 0); }
        }
        if (readFailure) assert(destinationFiles == 1 && sourceFiles == (moving ? 1U : 2U));
        else assert(destinationFiles == 2 && sourceFiles == (moving ? 0U : 2U));
        if (sourcePresent) assert(rmdir(source.text()) == 0);
        assert(rmdir(parent.text()) == 0 && rmdir(destination.text()) == 0 && rmdir(targetParent.text()) == 0);
        printf("PASS: %s handles directory enumeration correctly\n", route);
    }
    assert(matched);
}

int main(int argc, char* argv[])
{
    assert(argc == 2);
    FXString root(argv[1]);
    assert(mkdir(root.text(), 0700) == 0);
    FXApp app("SwordfishCopyRegression", "Swordfish");
    app.init(argc, argv);
    app.create();
    if (const char* selected = getenv("SWORDFISH_TEST_COPY_DESTINATION_ONLY"))
        { checkDirectorySymlinkReplacement(app, root, selected); return 0; }
    if (const char* selected = getenv("SWORDFISH_TEST_SPECIAL_DESTINATION_ONLY"))
        { checkSpecialDestinationReplacement(app, root, selected); return 0; }
    if (const char* selected = getenv("SWORDFISH_TEST_OUTPUT_RACE_ONLY"))
        { checkOutputRaces(app, root, selected); return 0; }
    if (getenv("SWORDFISH_TEST_MTP_SPECIAL_ONLY"))
        { checkMtpSpecialDestination(app, root); return 0; }
    if (getenv("SWORDFISH_TEST_REAL_GIO_STAGED_ONLY"))
        { checkRealGioStagedCopy(app, root); return 0; }
    if (getenv("SWORDFISH_TEST_MTP_NEVER_RACE_ONLY"))
        { checkMtpNeverStagingRace(app, root); return 0; }
    if (const char* selected = getenv("SWORDFISH_TEST_GIO_DIRECTORY_SUBSTITUTION_ONLY"))
        { checkGioDirectorySubstitution(app, root, selected); return 0; }
    if (const char* selected = getenv("SWORDFISH_TEST_GIO_STAGE_COLLISION_ONLY"))
        { checkGioStageCollision(app, root, selected); return 0; }
    if (const char* selected = getenv("SWORDFISH_TEST_OUTPUT_FINALIZATION_ONLY"))
        { checkOutputFinalization(app, root, selected); return 0; }
    if (const char* selected = getenv("SWORDFISH_TEST_MTP_FINALIZATION_ONLY"))
        { checkMtpMoveFinalization(app, root, selected); return 0; }
    if (const char* selected = getenv("SWORDFISH_TEST_DIRECTORY_IDENTITY_ONLY"))
        { checkDirectoryIdentity(app, root, selected); return 0; }
    if (const char* selected = getenv("SWORDFISH_TEST_ALIASED_SELF_COPY_ONLY"))
        { checkAliasedSelfCopy(app, root, selected); return 0; }
    if (const char* selected = getenv("SWORDFISH_TEST_DIRECTORY_ENUMERATION_ONLY"))
        { checkDirectoryEnumeration(app, root, selected); return 0; }
    if (getenv("SWORDFISH_TEST_DIRECTORY_MODE_ONLY"))
        { checkDirectoryModeRestoration(app, root); return 0; }
    checkDirectorySymlinkReplacement(app, root, NULL);
    checkSpecialDestinationReplacement(app, root, NULL);
    checkOutputRaces(app, root, NULL);
    checkMtpSpecialDestination(app, root);
    checkRealGioStagedCopy(app, root);
    checkMtpNeverStagingRace(app, root);
    checkGioDirectorySubstitution(app, root, NULL);
    checkGioStageCollision(app, root, NULL);
    checkOutputFinalization(app, root, NULL);
    checkMtpMoveFinalization(app, root, NULL);
    checkDirectoryIdentity(app, root, NULL);
    checkAliasedSelfCopy(app, root, NULL);
    checkDirectoryModeRestoration(app, root);
    checkDirectoryCopyCompatibility(app, root);
    checkDirectoryEnumeration(app, root, NULL);
    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_ALWAYS);

    FXMainWindow owner(&app, _("Copy regression"));
    owner.create();
    if (getenv("SWORDFISH_TEST_DELETE_DIALOG_SCREENSHOT")) owner.show(PLACEMENT_SCREEN);
    File progress(&owner, _("Move to Trash"), DELETE);
    progress.create();
    progress.onTimeout(NULL, 0, NULL);
    assert(progress.getWidth() >= FXMIN(500, FXMAX(1, progress.getRoot()->getWidth() - 20)));
    captureProgressDialog(app, progress);
    progress.hide();

    checkLogRotation(root);
    FXString source = root + "/source.bin";
    FXString target = root + "/destination.bin";
    FXString part = target + ".part";

    const std::string original = "keep this destination until the replacement is complete";
    const std::string replacement(4 * 1024 * 1024, 'R');
    writeFile(source, replacement);

    expectedTarget.clear();
    assert(copyFile(&app, source, target, replacement.size(), false) == true);
    assert(partSeen);
    assert(readFile(target) == replacement);
    assert(access(part.text(), F_OK) != 0);
    assertTransferLockRemoved(root);
    assertTransferLockRemoved(source);

    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_LOCAL);
    expectedTarget.clear();
    assert(copyFile(&app, source, target, replacement.size(), false) == true && partSeen);
    assert(readFile(target) == replacement && access(part.text(), F_OK) != 0);
    FXString phoneSource = root + "/mtp:host=source";
    assert(mkdir(phoneSource.text(), 0700) == 0);
    writeFile(phoneSource + "/phone.bin", replacement);
    assert(copyFile(&app, phoneSource + "/phone.bin", target, replacement.size(), false) == true && partSeen);
    puts("PASS: Local Only stages local destinations, including copies from a phone");

    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_NEVER);
    assert(copyFile(&app, source, target, replacement.size(), false) == true && directSeen && !partSeen);
    assert(copyFile(&app, source, target, replacement.size(), true) == false && directSeen && !partSeen);
    assert(access(target.text(), F_OK) != 0 && readFile(source) == replacement);
    puts("PASS: Never uses the final name but removes the unfinished copy on Cancel");

    for (FXuint mode : {COPY_INTERMEDIATE_NEVER, COPY_INTERMEDIATE_ALWAYS})
    {
        app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", mode);
        CleanupNotice notice(app, "replaced by another program");
        app.addTimeout(&notice, 1, 10);
        replaceAtPart = true;
        assert(copyFile(&app, source, target, replacement.size(), true) == false);
        app.removeTimeout(&notice, 1);
        assert(notice.seen);
        FXString output = mode == COPY_INTERMEDIATE_NEVER ? target : part;
        assert(readFile(output) == "unrelated replacement");
        assert(unlink(output.text()) == 0 && unlink((output + ".displaced").text()) == 0);
    }
    puts("PASS: cancellation preserves externally replaced direct/staged paths and reports the warning");

    if (geteuid() != 0)
    {
        app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_ALWAYS);
        CleanupNotice notice(app, "Can't remove incomplete file");
        app.addTimeout(&notice, 1, 10);
        denyCleanupAtPart = true;
        assert(copyFile(&app, source, target, replacement.size(), true) == false);
        app.removeTimeout(&notice, 1);
        assert(chmod(root.text(), 0700) == 0);
        assert(notice.seen && access(part.text(), F_OK) == 0);
        assert(unlink(part.text()) == 0);
        puts("PASS: a denied partial-file removal is explicitly reported");
    }

    for (FXuint mode : {COPY_INTERMEDIATE_LOCAL, COPY_INTERMEDIATE_ALWAYS})
    {
        app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", mode);
        assert(copyFile(&app, source, target, replacement.size(), true) == false && partSeen);
        assert(access(part.text(), F_OK) != 0 && access(target.text(), F_OK) != 0);
        assert(readFile(source) == replacement);
    }
    puts("PASS: cancellation removes new staged copies without removing their sources");
    writeFile(part, "unrelated partial");
    assert(copyFile(&app, source, target, replacement.size(), false) == false);
    assert(readFile(part) == "unrelated partial" && access(target.text(), F_OK) != 0);
    assert(unlink(part.text()) == 0);

    FXString remoteTarget = root + "/mtp:host=target";
    FXString tools = root + "/tools";
    assert(mkdir(remoteTarget.text(), 0700) == 0 && mkdir(tools.text(), 0700) == 0);
    writeFile(tools + "/gio", "#!/bin/sh\n"
        "case \"$1\" in\n"
        "copy) shift; [ \"$1\" != -T ] || shift; [ \"$1\" != -i ] || shift; "
        "[ ! -e \"$2\" ] || exit 1; /bin/cp \"$1\" \"$2\" || exit $?; /bin/sleep 0.2 ;;\n"
        "move) shift; [ \"$1\" != -T ] || shift; /bin/mv -T \"$1\" \"$2\" ;;\n"
        "*) exit 64 ;;\n"
        "esac\n");
    assert(chmod((tools + "/gio").text(), 0700) == 0);
    setenv("SWORDFISH_HOST_PATH", (tools + ":/usr/bin:/bin").text(), 1);
    for (FXuint mode : {COPY_INTERMEDIATE_NEVER, COPY_INTERMEDIATE_LOCAL, COPY_INTERMEDIATE_ALWAYS})
    {
        app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", mode);
        FXString phoneTarget = remoteTarget + "/copy.bin";
        assert(copyFile(&app, source, phoneTarget, replacement.size(), true) == false);
        assert(access(phoneTarget.text(), F_OK) != 0 && access((phoneTarget + ".part").text(), F_OK) != 0);
        assert(readFile(source) == replacement);
        assert(copyFile(&app, source, phoneTarget, replacement.size(), false) == true);
        assert(readFile(phoneTarget) == replacement && partSeen);
        assert(unlink(phoneTarget.text()) == 0);
    }
    puts("PASS: GIO copies honor all staging choices and remove cancelled partials");
    unsetenv("SWORDFISH_HOST_PATH");

    struct stat localInfo, secondInfo;
    const char* second = getenv("SWORDFISH_TEST_SECOND_DIR");
    assert(second && stat(root.text(), &localInfo) == 0 && stat(second, &secondInfo) == 0);
    FXString uris = "# selected files\r\n" + xf_filetouri(source) + "\r\n";
    assert(xf_defaultdropaction(uris, root) == DRAG_MOVE);
    assert(localInfo.st_dev != secondInfo.st_dev);
    {
        FXString movedTarget = FXString(second) + "/move.bin";
        for (FXuint mode : {COPY_INTERMEDIATE_NEVER, COPY_INTERMEDIATE_LOCAL, COPY_INTERMEDIATE_ALWAYS})
        {
            app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", mode);
            assert(copyFile(&app, source, movedTarget, replacement.size(), true, true) == false);
            assert(readFile(source) == replacement && access(movedTarget.text(), F_OK) != 0 &&
                   access((movedTarget + ".part").text(), F_OK) != 0);
        }
        assert(xf_defaultdropaction(uris, second) == DRAG_COPY);
        FXString link = root + "/other-volume-link";
        assert(symlink(second, link.text()) == 0);
        assert(xf_defaultdropaction(xf_filetouri(link), root) == DRAG_MOVE);
        assert(unlink(link.text()) == 0 && rmdir(second) == 0);
        puts("PASS: cross-device move cancellation keeps sources; default drops copy across devices and move within one");
    }

    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_ALWAYS);
    writeFile(target, original);
    expectedTarget = original;
    assert(copyFile(&app, source, target, replacement.size(), false) == true);
    assert(partSeen);
    assert(readFile(target) == replacement);
    assert(access(part.text(), F_OK) != 0);

    writeFile(target, original);
    expectedTarget = original;
    assert(copyFile(&app, source, target, replacement.size(), true) == false);
    assert(partSeen);
    assert(readFile(target) == original);
    assert(access(part.text(), F_OK) != 0);

    FXString oldTarget = root + "/old-target";
    writeFile(oldTarget, original);
    assert(unlink(target.text()) == 0);
    assert(symlink(oldTarget.text(), target.text()) == 0);
    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_NEVER);
    expectedTarget = original;
    assert(copyFile(&app, source, target, replacement.size(), true) == false);
    struct stat targetInfo;
    assert(partSeen && lstat(target.text(), &targetInfo) == 0 && S_ISLNK(targetInfo.st_mode));
    assert(readFile(target) == original);
    assert(access(part.text(), F_OK) != 0);

    unlink(source.text());
    unlink(target.text());
    unlink(oldTarget.text());
    unlink((phoneSource + "/phone.bin").text());
    rmdir(phoneSource.text());
    unlink((tools + "/gio").text());
    rmdir(tools.text());
    rmdir(remoteTarget.text());
    rmdir(root.text());
    return 0;
}
