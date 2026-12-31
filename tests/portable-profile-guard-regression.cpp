#include "config.h"
#include <fx.h>
#include "xfeutils.h"
#include "ProfileBackup.h"
#include "lib/FailureFixtures.h"
#include <cassert>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <string>
#include <linux/fs.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

extern FXString xdgconfighome;
extern FXString xdgdatahome;

static const std::string original = "[SETTINGS]\nchoice=original\n";
static const std::string copied = "[SETTINGS]\nchoice=external\n";
static const std::string secondCopy = "[SETTINGS]\nchoice=other-copy\n";
enum Injection
{
    NO_INJECTION, BEFORE_EXCHANGE, AFTER_EXCHANGE, BOTH,
    NO_EXCHANGE, NO_RENAMEAT2, NO_ATOMIC_PRIMITIVE, FALLBACK_BEFORE, FALLBACK_AFTER, FALLBACK_BOTH,
    EXCHANGE_SNAPSHOT_FAILURE, FALLBACK_SNAPSHOT_FAILURE
};
static Injection injection = NO_INJECTION;
static FXString raceTarget;
static int snapshotReads = 0;

static void put(const FXString& path, const std::string& value)
{
    std::ofstream file(path.text(), std::ios::binary | std::ios::trunc);
    assert(file);
    file << value;
    file.close();
    assert(file);
}

static std::string contents(const FXString& path)
{
    std::ifstream file(path.text(), std::ios::binary);
    assert(file);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

extern "C" long __real_syscall(long, ...);
extern "C" long __wrap_syscall(long number, ...)
{
    assert(number == SYS_renameat2);
    va_list arguments;
    va_start(arguments, number);
    int fromDirectory = va_arg(arguments, int);
    const char* from = va_arg(arguments, const char*);
    int toDirectory = va_arg(arguments, int);
    const char* to = va_arg(arguments, const char*);
    unsigned flags = va_arg(arguments, unsigned);
    va_end(arguments);

    Injection active = injection;
    if (active == NO_RENAMEAT2 || active == NO_ATOMIC_PRIMITIVE)
    {
        errno = EOPNOTSUPP;
        return -1;
    }
    if (flags == RENAME_EXCHANGE &&
        (active == NO_EXCHANGE || active == FALLBACK_BEFORE || active == FALLBACK_AFTER || active == FALLBACK_BOTH ||
         active == FALLBACK_SNAPSHOT_FAILURE))
    {
        if (active == NO_EXCHANGE) { injection = NO_INJECTION; }
        errno = EOPNOTSUPP;
        return -1;
    }
    if (active == BEFORE_EXCHANGE || active == AFTER_EXCHANGE || active == BOTH) { injection = NO_INJECTION; }
    if (flags == RENAME_EXCHANGE && (active == BEFORE_EXCHANGE || active == BOTH)) { put(to, copied); }
    long result = __real_syscall(number, fromDirectory, from, toDirectory, to, flags);
    if (result == 0 && flags == RENAME_EXCHANGE && (active == AFTER_EXCHANGE || active == BOTH))
        put(to, secondCopy);
    return result;
}

extern "C" int __real_rename(const char*, const char*);
extern "C" int __wrap_rename(const char* from, const char* to)
{
    Injection active = injection;
    if (raceTarget == from && (active == FALLBACK_BEFORE || active == FALLBACK_AFTER || active == FALLBACK_BOTH))
    {
        injection = NO_INJECTION;
        if (active == FALLBACK_BEFORE || active == FALLBACK_BOTH) { put(from, copied); }
        int result = __real_rename(from, to);
        if (result == 0 && (active == FALLBACK_AFTER || active == FALLBACK_BOTH)) { put(from, secondCopy); }
        return result;
    }
    return __real_rename(from, to);
}

extern "C" int __real_link(const char*, const char*);
extern "C" int __wrap_link(const char* from, const char* to)
{
    if (injection == NO_ATOMIC_PRIMITIVE)
    {
        errno = EOPNOTSUPP;
        return -1;
    }
    return __real_link(from, to);
}

extern "C" int __real_open(const char*, int, ...);
extern "C" int __wrap_open(const char* path, int flags, ...)
{
    mode_t mode = 0;
    bool needsMode = (flags & O_CREAT) != 0;
#ifdef O_TMPFILE
    needsMode = needsMode || (flags & O_TMPFILE) == O_TMPFILE;
#endif
    if (needsMode)
    {
        va_list arguments;
        va_start(arguments, flags);
        mode = va_arg(arguments, int);
        va_end(arguments);
    }
    FXString temporary = raceTarget + "_" + FXStringVal((FXint)getpid());
    const char* name = strrchr(path, '/');
    bool backup = injection == FALLBACK_SNAPSHOT_FAILURE && strstr(path, ".guard-") &&
                  name && strcmp(name, "/previous") == 0;
    if ((backup || (injection == EXCHANGE_SNAPSHOT_FAILURE && temporary == path)) && ++snapshotReads == 2)
    {
        injection = NO_INJECTION;
        errno = EACCES;
        return -1;
    }
    return __real_open(path, flags, mode);
}

static FXString setup(const FXString& work, const char* name, bool portable = true)
{
    FXString root = work + "/" + name;
    assert(mkdir(root.text(), 0700) == 0);
    xdgconfighome = root + "/config";
    assert(mkdir(xdgconfighome.text(), 0700) == 0);
    assert(mkdir((xdgconfighome + "/swordfish").text(), 0700) == 0);
    if (portable)
    {
        assert(setenv("SWORDFISH_PORTABLE", "1", 1) == 0);
        assert(setenv("SWORDFISH_PORTABLE_DATA", root.text(), 1) == 0);
    }
    else
    {
        assert(unsetenv("SWORDFISH_PORTABLE") == 0);
        assert(unsetenv("SWORDFISH_PORTABLE_DATA") == 0);
    }
    return xdgconfighome + "/swordfish/xferc";
}

static void selfSaves(const FXString& work)
{
    FXString path = setup(work, "self");
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    FXString problem;
    for (int i = 0; i < 3; ++i)
    {
        settings.writeIntEntry("SETTINGS", "counter", i);
        assert(settings.write());
        assert(!xf_portablesettingschanged(problem));
    }
    FXRegistry other("other", "SwordFish");
    other.writeStringEntry("SETTINGS", "independent", "yes");
    assert(other.write());
    assert(!xf_portablesettingschanged(problem));

    FXRegistry second("xfe", "SwordFish");
    assert(second.read());
    second.writeStringEntry("SETTINGS", "choice", "second-window");
    assert(second.write());
    std::string saved = contents(path);
    assert(xf_portablesettingschanged(problem));
    assert(!settings.read());
    assert(FXString(settings.readStringEntry("SETTINGS", "choice", "")) == "original");
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    assert(!settings.write() && !settings.write() && contents(path) == saved);
}

static void inPlaceCopy(const FXString& work)
{
    FXString path = setup(work, "in-place");
    assert(original.size() == copied.size());
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    struct stat info;
    assert(stat(path.text(), &info) == 0);
    put(path, copied);
    struct timespec times[] = {info.st_atim, info.st_mtim};
    assert(utimensat(AT_FDCWD, path.text(), times, 0) == 0);
    FXString problem;
    assert(xf_portablesettingschanged(problem));
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    assert(!settings.write() && contents(path) == copied);
}

static void peerSavesWithoutDisplay(const FXString& work)
{
    FXString path = setup(work, "peer-without-display");
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    settings.writeStringEntry("SETTINGS", "local", "kept");
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0)
    {
        FXRegistry peer("xfe", "SwordFish");
        xf_watchportablesettings(&peer);
        assert(peer.read());
        peer.writeStringEntry("SETTINGS", "choice", "peer");
        assert(peer.write());
        _exit(0);
    }
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    FXString problem;
    assert(!xf_portablesettingschanged(problem));
    assert(FXString(settings.readStringEntry("SETTINGS", "choice", "")) == "peer");
    assert(settings.write());
    FXRegistry saved("xfe", "SwordFish");
    assert(saved.read());
    assert(FXString(saved.readStringEntry("SETTINGS", "choice", "")) == "peer");
    assert(FXString(saved.readStringEntry("SETTINGS", "local", "")) == "kept");
    // Copying a peer's save record must not authorize an externally replaced file.
    FXString replacement = path + ".replacement";
    put(replacement, copied);
    assert(rename(replacement.text(), path.text()) == 0);
    assert(xf_portablesettingschanged(problem));
    assert(!settings.write() && contents(path) == copied);
}

static void unchangedSettingsMetadata(const FXString& work)
{
    FXString path = setup(work, "unchanged-metadata");
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    assert(chmod(path.text(), 0600) == 0);
    FXString problem;
    assert(!xf_portablesettingschanged(problem));
    FXString replacement = path + ".replacement";
    put(replacement, original);
    assert(rename(replacement.text(), path.text()) == 0);
    assert(!xf_portablesettingschanged(problem));
    settings.writeStringEntry("SETTINGS", "local", "saved");
    assert(settings.write());
}

static void concurrentPeerSaves(const FXString& work)
{
    FXString path = setup(work, "concurrent-peers");
    put(path, original);
    int ready[2], start[2];
    assert(pipe(ready) == 0 && pipe(start) == 0);
    pid_t children[3];
    for (int i = 0; i < 3; ++i)
    {
        children[i] = fork();
        assert(children[i] >= 0);
        if (children[i] == 0)
        {
            close(ready[0]);
            close(start[1]);
            FXRegistry settings("xfe", "SwordFish");
            xf_watchportablesettings(&settings);
            assert(settings.read());
            FXString key = "peer" + FXStringVal(i);
            settings.writeStringEntry("SETTINGS", key.text(), "kept");
            char byte = 0;
            assert(write(ready[1], &byte, 1) == 1 && read(start[0], &byte, 1) == 1);
            assert(settings.write());
            _exit(0);
        }
    }
    close(ready[1]);
    close(start[0]);
    char byte = 0;
    for (int i = 0; i < 3; ++i) assert(read(ready[0], &byte, 1) == 1);
    for (int i = 0; i < 3; ++i) assert(write(start[1], &byte, 1) == 1);
    close(ready[0]);
    close(start[1]);
    for (pid_t child : children)
    {
        int status;
        assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }
    FXRegistry settings("xfe", "SwordFish");
    assert(settings.read());
    for (int i = 0; i < 3; ++i)
    {
        FXString key = "peer" + FXStringVal(i);
        assert(FXString(settings.readStringEntry("SETTINGS", key.text(), "")) == "kept");
    }
}

static void saveRecordFailure(const FXString& work)
{
    FXString path = setup(work, "save-record-failure");
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    assert(mkdir((path + ".saved").text(), 0700) == 0);
    settings.writeStringEntry("SETTINGS", "local", "saved");
    assert(!settings.write());
    FXString problem;
    assert(xf_portablesettingschanged(problem) && problem.contains("Cannot publish"));
    assert(contents(path).find("local=saved") != std::string::npos);
}

static void missingFile(const FXString& work)
{
    FXString path = setup(work, "missing");
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    settings.writeStringEntry("SETTINGS", "choice", "new");
    assert(settings.write());
    FXString problem;
    assert(!xf_portablesettingschanged(problem));
    assert(unlink(path.text()) == 0);
    assert(xf_portablesettingschanged(problem));
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    assert(!settings.write() && access(path.text(), F_OK) != 0);
}

static void externallyCreated(const FXString& work)
{
    FXString path = setup(work, "created");
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    put(path, copied);
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    FXString problem;
    assert(!settings.write() && xf_portablesettingschanged(problem) && contents(path) == copied);
}

static void blockedWrites(const FXString& work)
{
    using namespace FailureFixtures;
    FXSettings settings;
    settings.writeStringEntry("SETTINGS", "choice", "new");
    FXString full = work + "/full";
    create(full.text(), Obstacle::Full);
    assert(!settings.unparseFile(full));
    for (Obstacle type : {Obstacle::ReadOnly, Obstacle::Unsearchable})
    {
        FXString blocked = work + "/blocked";
        create(blocked.text(), type);
        assert(!settings.unparseFile(blocked + "/settings"));
        assert(rmdir(blocked.text()) == 0);
    }
}

static void shortWrite(const FXString& work)
{
    FXString path = setup(work, "write-limit");
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    {
        FailureFixtures::FileSizeLimit limit(2);
        assert(!settings.write());
    }
    FXString problem;
    assert(xf_portablesettingschanged(problem) && problem.contains("Cannot write"));
    FXString temporary = path + "_" + FXStringVal((FXint)getpid());
    assert(access(temporary.text(), F_OK) != 0 && errno == ENOENT);
    assert(contents(path) == original);
}

template<FailureFixtures::Obstacle type>
static void writeFailure(const FXString& work)
{
    FXString path = setup(work, ("write-failure-" + FXStringVal((FXint)type)).text());
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    FXString temporary = path + "_" + FXStringVal((FXint)getpid());
    FailureFixtures::create(temporary.text(), type);
    struct stat before, after;
    assert(lstat(temporary.text(), &before) == 0);
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    FXString problem;
    assert(!settings.write() && xf_portablesettingschanged(problem));
    assert(problem.contains("Cannot write") && contents(path) == original);
    assert(lstat(temporary.text(), &after) == 0 && before.st_ino == after.st_ino && before.st_mode == after.st_mode);
}

static void temporaryCollision(const FXString& work)
{
    FXString path = setup(work, "temporary-collision");
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    FXString temporary = path + "_" + FXStringVal((FXint)getpid());
    put(temporary, copied);
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    FXString problem;
    assert(!settings.write() && xf_portablesettingschanged(problem));
    assert(problem.contains("Cannot write") && contents(path) == original && contents(temporary) == copied);
}

static void racedSave(const FXString& work, const char* name, Injection timing)
{
    FXString path = setup(work, name);
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    injection = timing;
    assert(!settings.write());
    FXString problem;
    assert(xf_portablesettingschanged(problem));
    FXString temporary = path + "_" + FXStringVal((FXint)getpid());
    if (timing == BEFORE_EXCHANGE)
    {
        assert(contents(path) == copied && access(temporary.text(), F_OK) != 0);
    }
    else if (timing == AFTER_EXCHANGE)
    {
        assert(contents(path) == secondCopy && access(temporary.text(), F_OK) != 0);
    }
    else if (timing == BOTH)
    {
        assert(contents(path) == secondCopy && contents(temporary) == copied);
        assert(problem.contains(temporary));
    }
}

static void beforeExchange(const FXString& work) { racedSave(work, "race-before", BEFORE_EXCHANGE); }
static void afterExchange(const FXString& work) { racedSave(work, "race-after", AFTER_EXCHANGE); }
static void bothExchanges(const FXString& work) { racedSave(work, "race-both", BOTH); }
static void fallbackSave(const FXString& work, const char* name, Injection mode)
{
    FXString path = setup(work, name);
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    settings.writeStringEntry("SETTINGS", "choice", "fallback-saved");
    injection = mode;
    FXString problem;
    assert(settings.write() && !xf_portablesettingschanged(problem));
    assert(contents(path).find("fallback-saved") != std::string::npos);
}

static void noExchange(const FXString& work) { fallbackSave(work, "no-exchange", NO_EXCHANGE); }
static void hardLinkFallback(const FXString& work) { fallbackSave(work, "hard-link", NO_RENAMEAT2); }

static void fallbackMissingFile(const FXString& work)
{
    FXString path = setup(work, "missing-no-renameat2");
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    injection = NO_RENAMEAT2;
    settings.writeStringEntry("SETTINGS", "choice", "first-save");
    assert(settings.write());
    settings.writeStringEntry("SETTINGS", "choice", "second-save");
    FXString problem;
    assert(settings.write() && !xf_portablesettingschanged(problem));
    assert(contents(path).find("second-save") != std::string::npos);
}

static FXString preservedBackup(const FXString& path)
{
    FXString parent = FXPath::directory(path);
    DIR* directory = opendir(parent.text());
    assert(directory);
    FXString backup;
    while (struct dirent* entry = readdir(directory))
    {
        if (FXString(entry->d_name).left(12) == "xferc.guard-")
        {
            assert(backup.empty());
            backup = parent + "/" + entry->d_name + "/previous";
        }
    }
    closedir(directory);
    assert(!backup.empty());
    return backup;
}

static void fallbackRace(const FXString& work, const char* name, Injection mode, bool symlinked = false)
{
    FXString path = setup(work, name);
    FXString originalPath = symlinked ? FXPath::directory(path) + "/actual" : path;
    put(originalPath, original);
    if (symlinked) { assert(symlink("actual", path.text()) == 0); }
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    raceTarget = path;
    injection = mode;
    FXString problem;
    assert(!settings.write() && xf_portablesettingschanged(problem));
    if (mode == FALLBACK_BEFORE)
    {
        assert(contents(path) == copied);
        if (symlinked)
        {
            struct stat info;
            assert(lstat(path.text(), &info) == 0 && S_ISLNK(info.st_mode));
        }
    }
    else if (mode == FALLBACK_AFTER) { assert(contents(path) == secondCopy); }
    else
    {
        FXString backup = preservedBackup(path);
        assert(contents(path) == secondCopy && contents(backup) == copied && problem.contains(backup));
    }
}

static void fallbackBefore(const FXString& work) { fallbackRace(work, "fallback-before", FALLBACK_BEFORE); }
static void fallbackAfter(const FXString& work) { fallbackRace(work, "fallback-after", FALLBACK_AFTER); }
static void fallbackBoth(const FXString& work) { fallbackRace(work, "fallback-both", FALLBACK_BOTH); }
static void fallbackSymlink(const FXString& work)
{
    fallbackRace(work, "fallback-symlink", FALLBACK_BEFORE, true);
}

static void exchangeSnapshotFailure(const FXString& work)
{
    FXString path = setup(work, "exchange-snapshot-failure");
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    raceTarget = path;
    injection = EXCHANGE_SNAPSHOT_FAILURE;
    FXString problem;
    assert(!settings.write() && xf_portablesettingschanged(problem));
    assert(problem.contains(strerror(EACCES)) && contents(path) == original);
}

static void fallbackSnapshotFailure(const FXString& work)
{
    FXString path = setup(work, "fallback-snapshot-failure");
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    injection = FALLBACK_SNAPSHOT_FAILURE;
    FXString problem;
    assert(!settings.write() && xf_portablesettingschanged(problem));
    FXString backup = preservedBackup(path);
    assert(problem.contains(strerror(EACCES)) && problem.contains(backup));
    assert(contents(backup) == original);
}

static void interruptedExchange(const FXString& work)
{
    FXString path = setup(work, "interrupted-exchange");
    FXString saved = path + "_12345";
    put(path, original);
    put(saved, copied);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    FXString problem;
    assert(xf_portablesettingschanged(problem) && problem.contains(saved));
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    assert(!settings.write() && contents(path) == original && contents(saved) == copied);
}

static void interruptedFallback(const FXString& work)
{
    FXString path = setup(work, "interrupted-fallback");
    FXString directory = path + ".guard-orphan";
    assert(mkdir(directory.text(), 0700) == 0);
    FXString saved = directory + "/previous";
    put(saved, copied);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    FXString problem;
    assert(xf_portablesettingschanged(problem) && problem.contains(saved));
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    assert(!settings.write() && access(path.text(), F_OK) != 0 && contents(saved) == copied);
}

static void unrelatedBackupNames(const FXString& work)
{
    FXString path = setup(work, "unrelated-names");
    put(path, original);
    put(path + "_notes", copied);
    FXString directory = path + ".guard-empty";
    assert(mkdir(directory.text(), 0700) == 0);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    FXString problem;
    assert(settings.read() && !xf_portablesettingschanged(problem));
    settings.writeStringEntry("SETTINGS", "choice", "saved");
    assert(settings.write() && !xf_portablesettingschanged(problem));
}

static void noSafePrimitive(const FXString& work)
{
    FXString path = setup(work, "no-safe-primitive");
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    injection = NO_ATOMIC_PRIMITIVE;
    FXString problem;
    assert(!settings.write() && xf_portablesettingschanged(problem));
    assert(problem.contains("cannot safely save") && contents(path) == original);
}

static void installedMode(const FXString& work)
{
    FXString path = setup(work, "installed", false);
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(!xf_portablesettingswatching() && settings.read());
    put(path, copied);
    settings.writeStringEntry("SETTINGS", "choice", "installed-save");
    assert(settings.write() && contents(path).find("installed-save") != std::string::npos);
}

static void makeTree(const FXString& path)
{
    assert(mkdir(path.text(), 0755) == 0 || errno == EEXIST);
}

static bool exists(const FXString& path)
{
    struct stat info;
    return lstat(path.text(), &info) == 0;
}

static void profileBackupRoundTrip(const FXString& work)
{
    FXString path = setup(work, "backup-portable");
    FXString data = work + "/backup-portable";
    FXString config = data + "/config/swordfish";
    put(path, original);
    FXRegistry settings("xfe", "SwordFish");
    xf_watchportablesettings(&settings);
    assert(settings.read());
    makeTree(config + "/sessions");
    put(config + "/sessions/tabs", "tabs");
    assert(symlink("tabs", (config + "/sessions/link").text()) == 0);
    makeTree(data + "/themes");
    put(data + "/themes/old.png", "old");

    FXString name, error;
    assert(ProfileBackup::create(5, name, error) == ProfileBackup::Outcome::Created && error.empty());
    // The name is a number, then the date and time, so manual and automatic backups share one sequence
    assert(name.find(' ') > 0 && atoi(name.left(name.find(' ')).text()) == 1);
    FXString saved = ProfileBackup::folder() + "/" + name;
    assert(ProfileBackup::folder() == data + "/Backup" && ProfileBackup::list().size() == 1);
    // The backup mirrors config/swordfish so it can be copied back by hand
    assert(contents(saved + "/xferc") == original && contents(saved + "/sessions/tabs") == "tabs");
    char link[32] = {};
    assert(readlink((saved + "/sessions/link").text(), link, sizeof(link) - 1) == 4);
    assert(exists(saved + "/.swordfish-backup") && !exists(saved + "/xferc.lock") && !exists(saved + "/themes"));

    settings.writeStringEntry("SETTINGS", "choice", "changed");
    assert(settings.write());
    assert(unlink((config + "/sessions/tabs").text()) == 0);
    put(config + "/added", "added");
    put(data + "/themes/new.png", "new");

    assert(ProfileBackup::restore(name, error));
    assert(contents(path) == original && contents(config + "/sessions/tabs") == "tabs");
    assert(!exists(config + "/added") && !exists(config + "/.swordfish-backup"));
    assert(exists(data + "/themes/old.png") && exists(data + "/themes/new.png"));
    assert(ProfileBackup::list().size() == 1);
    DIR* dir = opendir(config.text());
    while (struct dirent* entry = readdir(dir)) assert(strncmp(entry->d_name, ".restore-", 9) != 0);
    closedir(dir);

    // The closing window must not overwrite the restored settings
    xf_blocksettingswrites();
    settings.writeStringEntry("SETTINGS", "choice", "stale");
    assert(settings.write() && contents(path) == original);
}

static void profileBackupPruning(const FXString& work)
{
    const FXString path = setup(work, "backup-prune");
    put(path, original);
    FXString base = ProfileBackup::folder();
    makeTree(base);
    // Staging left behind by an interrupted run of our own, and a folder that is not a backup at all
    makeTree(base + "/.partial-4242-old");
    makeTree(base + "/not a backup");
    // A copy made by hand in the file manager: listed, restorable, and never pruned
    FXString handmade = base + "/my own copy";
    makeTree(handmade);
    put(handmade + "/xferc", original);

    FXString names[3], error;
    for (FXString& name : names) assert(ProfileBackup::create(2, name, error) == ProfileBackup::Outcome::Created);
    std::vector<FXString> kept = ProfileBackup::list();
    assert(kept.size() == 3 && kept[0] == names[2] && kept[1] == names[1] && kept[2] == "my own copy");
    // The oldest backup of ours is gone; the staging folder, the foreign folder and the hand-made copy stay
    // (S9-041, S9-040)
    assert(!exists(base + "/" + names[0]) && exists(base + "/.partial-4242-old"));
    assert(exists(base + "/not a backup") && exists(handmade));

    assert(!ProfileBackup::restore("not a backup", error) && !error.empty());
    assert(ProfileBackup::restore("my own copy", error));

    // The newest backup is never the one that is pruned, even with keep=1 inside the same second (S9-039)
    FXString newest, other;
    assert(ProfileBackup::create(1, newest, error) == ProfileBackup::Outcome::Created);
    assert(ProfileBackup::create(1, other, error) == ProfileBackup::Outcome::Created);
    assert(other != newest && exists(base + "/" + other) && !exists(base + "/" + newest));
}

static void profileBackupInstalled(const FXString& work)
{
    FXString path = setup(work, "backup-installed", false);
    xdgdatahome = work + "/backup-installed/data";
    makeTree(xdgdatahome);
    put(path, original);

    FXString name, error;
    assert(ProfileBackup::create(5, name, error) == ProfileBackup::Outcome::Created);
    FXString saved = xdgdatahome + "/swordfish/Backup/" + name;
    assert(contents(saved + "/xferc") == original);

    put(path, copied);
    assert(ProfileBackup::restore(name, error) && contents(path) == original);

    assert(setenv("SWORDFISH_PORTABLE_DATA", (work + "/backup-installed").text(), 1) == 0);
    makeTree(work + "/backup-installed/Backup");
    assert(rename(saved.text(), (work + "/backup-installed/Backup/" + name).text()) == 0);
    // A backup is a folder of settings files: being made in the other layout neither hides it from the list
    // nor refuses the restore (S9-040)
    std::vector<FXString> moved = ProfileBackup::list();
    assert(moved.size() == 1 && moved[0] == name);
    put(path, copied);
    assert(ProfileBackup::restore(name, error) && contents(path) == original);
}

// A missing or empty settings folder is not a backup: nothing is published, and the newest real backup stays
// in place (S9-042, H-19)
static void profileBackupNothingToBackUp(const FXString& work)
{
    const FXString path = setup(work, "backup-empty");
    const FXString config = work + "/backup-empty/config/swordfish";
    put(path, original);

    FXString good, name, error;
    assert(ProfileBackup::create(5, good, error) == ProfileBackup::Outcome::Created);

    // The settings folder disappears: no empty snapshot may take the place of the real backup
    assert(rename(config.text(), (config + "-away").text()) == 0);
    assert(ProfileBackup::create(5, name, error) == ProfileBackup::Outcome::NothingToBackUp && name.empty());
    std::vector<FXString> kept = ProfileBackup::list();
    assert(kept.size() == 1 && kept[0] == good);
    assert(contents(ProfileBackup::folder() + "/" + good + "/xferc") == original);

    // An empty settings folder is the same
    makeTree(config);
    assert(ProfileBackup::create(5, name, error) == ProfileBackup::Outcome::NothingToBackUp);
    assert(ProfileBackup::list().size() == 1);
}


// The installed action scripts live inside the settings folder and are named xferc_<name>: they are copied
// and restored like any other settings file (S9-043, H-20)
static void profileBackupKeepsScripts(const FXString& work)
{
    const FXString path = setup(work, "backup-scripts");
    const FXString config = work + "/backup-scripts/config/swordfish";
    put(path, original);
    makeTree(config + "/scripts");
    put(config + "/scripts/xferc_report", "report script");
    put(config + "/scripts/helper.sh", "helper");

    FXString name, error;
    assert(ProfileBackup::create(5, name, error) == ProfileBackup::Outcome::Created);
    const FXString saved = ProfileBackup::folder() + "/" + name;
    assert(contents(saved + "/scripts/xferc_report") == "report script");
    assert(contents(saved + "/scripts/helper.sh") == "helper");

    // The changed script comes back from the backup; the working file is not part of the settings, so the
    // restore leaves it where it is rather than deleting a live lock or save record
    put(config + "/scripts/xferc_report", "changed");
    put(config + "/xferc_7", "working file");
    assert(ProfileBackup::restore(name, error));
    assert(contents(config + "/scripts/xferc_report") == "report script");
    assert(exists(config + "/xferc_7"));
}


// Backups are numbered in one sequence that manual and automatic backups share, and the newest backup is the
// highest number (the owner's specification; S9-039)
static void profileBackupNumbering(const FXString& work)
{
    const FXString path = setup(work, "backup-numbering");
    put(path, original);
    FXString first, second, manual, error;
    assert(ProfileBackup::create(5, first, error) == ProfileBackup::Outcome::Created);
    assert(ProfileBackup::create(5, second, error) == ProfileBackup::Outcome::Created);
    assert(ProfileBackup::create(5, manual, error, "before restore") == ProfileBackup::Outcome::Created);
    assert(ProfileBackup::list()[0] == manual);
    assert(manual.find("before restore") > 0);
    const FXint number1 = atoi(first.left(first.find(' ')).text());
    const FXint number2 = atoi(second.left(second.find(' ')).text());
    const FXint number3 = atoi(manual.left(manual.find(' ')).text());
    assert(number1 == 1 && number2 == 2 && number3 == 3);
}


static void run(const FXString& root, const char* name, void (*test)(const FXString&))
{
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0)
    {
        test(root);
        _exit(0);
    }
    int status;
    assert(waitpid(child, &status, 0) == child);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
    {
        if (WIFSIGNALED(status)) fprintf(stderr, "FAIL: %s (killed by signal %d)\n", name, WTERMSIG(status));
        else fprintf(stderr, "FAIL: %s (exit %d)\n", name, WEXITSTATUS(status));
        exit(EXIT_FAILURE);
    }
    printf("PASS: %s\n", name);
}

int main(int argc, char** argv)
{
    assert(argc == 2);
    FXString root = argv[1];
    run(root, "self-saves, another window and blocked rereads", selfSaves);
    run(root, "in-place changes with preserved timestamps", inPlaceCopy);
    run(root, "peer saves merge without an X display; external replacement is still protected", peerSavesWithoutDisplay);
    run(root, "unchanged settings content does not conflict after metadata or inode changes", unchangedSettingsMetadata);
    run(root, "three simultaneous processes retain each other's settings", concurrentPeerSaves);
    run(root, "save-record failure is reported after preserving the written settings", saveRecordFailure);
    run(root, "first save and external deletion", missingFile);
    run(root, "external creation before first save", externallyCreated);
    using FailureFixtures::Obstacle;
    run(root, "full device and inaccessible directories reject settings writes", blockedWrites);
    run(root, "short temporary writes leave the original intact", shortWrite);
    run(root, "temporary directory collision is reported", writeFailure<Obstacle::Directory>);
    run(root, "temporary FIFO collision is reported without blocking", writeFailure<Obstacle::Fifo>);
    run(root, "temporary symlink loop is preserved", writeFailure<Obstacle::Loop>);
    run(root, "existing temporary settings are not overwritten or removed", temporaryCollision);
    run(root, "copy races just before replacement", beforeExchange);
    run(root, "copy races just after replacement", afterExchange);
    run(root, "two racing copies are both preserved", bothExchanges);
    run(root, "no-exchange fallback uses no-replace rename", noExchange);
    run(root, "older kernels fall back to hard links", hardLinkFallback);
    run(root, "first and subsequent saves without renameat2", fallbackMissingFile);
    run(root, "fallback preserves a copy before moving the old file", fallbackBefore);
    run(root, "fallback preserves a copy created during saving", fallbackAfter);
    run(root, "fallback preserves both racing copies", fallbackBoth);
    run(root, "fallback restores relative settings symlinks", fallbackSymlink);
    run(root, "exchange snapshot failure reports its cause and restores settings", exchangeSnapshotFailure);
    run(root, "fallback snapshot failure reports its cause and preserves the backup", fallbackSnapshotFailure);
    run(root, "interrupted exchange leaves settings versions protected", interruptedExchange);
    run(root, "interrupted fallback protects its saved settings", interruptedFallback);
    run(root, "unrelated settings filenames do not block saving", unrelatedBackupNames);
    run(root, "unsupported atomic primitives are reported without data loss", noSafePrimitive);
    run(root, "installed-mode settings behavior is unchanged", installedMode);
    run(root, "settings backup mirrors config/swordfish and restore replaces only it", profileBackupRoundTrip);
    run(root, "backups prune the oldest of ours and keep hand-made copies and abandoned staging", profileBackupPruning);
    run(root, "installed backup restores; a copy from the other layout still restores", profileBackupInstalled);
    run(root, "a missing or empty settings folder is never published as a backup", profileBackupNothingToBackUp);
    run(root, "installed action scripts survive backup and restore", profileBackupKeepsScripts);
    run(root, "backups are numbered in one sequence for manual and automatic copies", profileBackupNumbering);
    return 0;
}
