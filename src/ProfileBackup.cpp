// Profile backups: copies of the user's settings and content, kept in a Backup folder

#include "config.h"
#include "i18n.h"

#include <errno.h>
#include <fcntl.h>
#include <dirent.h>
#include <limits.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <algorithm>

#include <fx.h>

#include "xfedefs.h"
#include "xfeutils.h"
#include "ProfileBackup.h"

extern FXString xdgconfighome;
extern FXString xdgdatahome;

namespace
{
const char MARKER[] = ".swordfish-backup";
const char PARTIAL[] = ".partial-";
const char STAGING[] = ".restore-";

struct Root
{
    FXString path;                      // Live profile folder
    FXString sub;                       // Folder inside a backup, empty for the backup itself
    std::vector<FXString> excluded;     // Top-level names that are neither backed up nor replaced
    FXString locked;                    // Top-level name holding the settings file, "*" for all
};

FXbool portableProfile()
{
    const char* data = getenv("SWORDFISH_PORTABLE_DATA");
    return data && *data;
}

// Only the settings folder is copied, so a backup can be restored by hand by copying it back over that folder.
// Themes, icons, images and custom actions are user content that would make every backup large.
std::vector<Root> roots()
{
    Root config = {xdgconfighome + PATHSEPSTRING XFECONFIGPATH, "", {}, "*"};
    return std::vector<Root>(1, config);
}

FXbool startsWith(const FXString& text, const char* prefix)
{
    return strncmp(text.text(), prefix, strlen(prefix)) == 0;
}

// Lock, save records and interrupted-save files belong to the running settings, not to a backup
FXbool skipped(const FXString& name, const FXString&)
{
    return name == MARKER || name == "xferc.lock" || name == "xferc.saved" || startsWith(name, "xferc.saved-") ||
           startsWith(name, "xferc_") || startsWith(name, "xferc.guard-");
}

FXString failure(const FXString& what, const FXString& path, int code)
{
    return what + " " + path + ": " + strerror(code);
}

FXbool makeFolders(const FXString& path, FXString& error)
{
    if (path.empty() || xf_isdirectory(path)) return true;
    if (!makeFolders(FXPath::directory(path), error)) return false;
    if (mkdir(path.text(), 0755) != 0 && errno != EEXIST)
    {
        error = failure(_("Cannot create the folder"), path, errno);
        return false;
    }
    return true;
}

FXbool removeTree(const FXString& path, FXString& error)
{
    struct stat info;
    if (lstat(path.text(), &info) != 0) return errno == ENOENT;
    if (S_ISDIR(info.st_mode))
    {
        // Read-only folders copied from a profile must still be removable
        chmod(path.text(), (info.st_mode & 07777) | S_IRWXU);
        DIR* dir = opendir(path.text());
        if (!dir)
        {
            error = failure(_("Cannot open the folder"), path, errno);
            return false;
        }
        FXbool ok = true;
        while (struct dirent* entry = readdir(dir))
        {
            if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
            if (!removeTree(path + PATHSEPSTRING + entry->d_name, error)) ok = false;
        }
        closedir(dir);
        if (ok && rmdir(path.text()) != 0)
        {
            error = failure(_("Cannot remove the folder"), path, errno);
            ok = false;
        }
        return ok;
    }
    if (unlink(path.text()) != 0 && errno != ENOENT)
    {
        error = failure(_("Cannot remove"), path, errno);
        return false;
    }
    return true;
}

FXbool copyFile(const FXString& source, const FXString& target, const struct stat& info, FXString& error)
{
    int input = open(source.text(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (input < 0)
    {
        error = failure(_("Cannot read"), source, errno);
        return false;
    }
    int output = open(target.text(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (output < 0)
    {
        error = failure(_("Cannot create"), target, errno);
        close(input);
        return false;
    }
    char buffer[65536];
    int code = 0;
    while (!code)
    {
        ssize_t count = read(input, buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) { code = errno; error = failure(_("Cannot read"), source, code); break; }
        if (!count) break;
        for (ssize_t written = 0; written < count && !code;)
        {
            ssize_t part = write(output, buffer + written, count - written);
            if (part < 0 && errno == EINTR) continue;
            if (part <= 0) { code = part < 0 ? errno : EIO; error = failure(_("Cannot write"), target, code); }
            else written += part;
        }
    }
    close(input);
    if (!code)
    {
        struct timespec times[2] = {info.st_atim, info.st_mtim};
        fchmod(output, info.st_mode & 07777);
        futimens(output, times);
    }
    if (close(output) != 0 && !code)
    {
        code = errno;
        error = failure(_("Cannot write"), target, code);
    }
    return !code;
}

FXbool copyTree(const FXString& source, const FXString& target, const FXString& relative, FXString& error)
{
    struct stat info;
    if (lstat(source.text(), &info) != 0)
    {
        if (errno == ENOENT) return true;
        error = failure(_("Cannot read"), source, errno);
        return false;
    }
    if (S_ISDIR(info.st_mode))
    {
        if (mkdir(target.text(), 0700) != 0)
        {
            error = failure(_("Cannot create the folder"), target, errno);
            return false;
        }
        DIR* dir = opendir(source.text());
        if (!dir)
        {
            error = failure(_("Cannot open the folder"), source, errno);
            return false;
        }
        FXbool ok = true;
        while (struct dirent* entry = readdir(dir))
        {
            FXString name = entry->d_name;
            if (name == "." || name == "..") continue;
            FXString path = relative + PATHSEPSTRING + name;
            if (skipped(name, path)) continue;
            if (!copyTree(source + PATHSEPSTRING + name, target + PATHSEPSTRING + name, path, error))
            {
                ok = false;
                break;
            }
        }
        closedir(dir);
        struct timespec times[2] = {info.st_atim, info.st_mtim};
        chmod(target.text(), info.st_mode & 07777);
        utimensat(AT_FDCWD, target.text(), times, AT_SYMLINK_NOFOLLOW);
        return ok;
    }
    if (S_ISLNK(info.st_mode))
    {
        std::vector<char> link(info.st_size > 0 ? info.st_size + 1 : PATH_MAX);
        ssize_t length = readlink(source.text(), link.data(), link.size() - 1);
        if (length < 0)
        {
            error = failure(_("Cannot read"), source, errno);
            return false;
        }
        link[length] = '\0';
        if (symlink(link.data(), target.text()) != 0)
        {
            error = failure(_("Cannot create"), target, errno);
            return false;
        }
        return true;
    }
    if (S_ISREG(info.st_mode)) return copyFile(source, target, info, error);
    // Sockets, pipes and devices are not part of a profile
    return true;
}

// Top-level names of a profile folder that are backed up and replaced
FXbool entries(const Root& root, const FXString& folder, std::vector<FXString>& names, FXString& error)
{
    DIR* dir = opendir(folder.text());
    if (!dir)
    {
        if (errno == ENOENT) return true;
        error = failure(_("Cannot open the folder"), folder, errno);
        return false;
    }
    while (struct dirent* entry = readdir(dir))
    {
        FXString name = entry->d_name;
        if (name == "." || name == ".." || startsWith(name, STAGING) || skipped(name, name)) continue;
        if (std::find(root.excluded.begin(), root.excluded.end(), name) != root.excluded.end()) continue;
        names.push_back(name);
    }
    closedir(dir);
    return true;
}

class SettingsLock
{
    int descriptor = -1;
public:
    FXbool acquire(FXString& error)
    {
        error.clear();
        descriptor = xf_locksettingsfile(error);
        return descriptor >= 0 || error.empty();
    }
    ~SettingsLock()
    {
        if (descriptor >= 0) close(descriptor);
    }
};

FXbool copyProfile(const Root& root, const FXString& target, FXString& error)
{
    std::vector<FXString> names;
    if (!entries(root, root.path, names, error)) return false;
    for (const FXString& name : names)
    {
        // Hold the settings lock so a save in another window is not copied half-written
        SettingsLock lock;
        if ((root.locked == "*" || root.locked == name) && !lock.acquire(error)) return false;
        if (!copyTree(root.path + PATHSEPSTRING + name, target + PATHSEPSTRING + name, name, error)) return false;
    }
    return true;
}

FXString timestamp()
{
    time_t now = time(NULL);
    struct tm local;
    char text[32];
    localtime_r(&now, &local);
    // Hyphens instead of colons keep the name valid on FAT and NTFS drives
    strftime(text, sizeof(text), "%Y-%m-%d %H-%M-%S", &local);
    return text;
}

void removeStalePartials(const FXString& base)
{
    DIR* dir = opendir(base.text());
    if (!dir) return;
    std::vector<FXString> stale;
    while (struct dirent* entry = readdir(dir))
    {
        FXString name = entry->d_name;
        if (!startsWith(name, PARTIAL)) continue;
        pid_t pid = (pid_t)strtol(name.text() + strlen(PARTIAL), NULL, 10);
        if (pid == getpid() || pid <= 0 || (kill(pid, 0) != 0 && errno == ESRCH))
            stale.push_back(base + PATHSEPSTRING + name);
    }
    closedir(dir);
    FXString ignored;
    for (const FXString& path : stale) removeTree(path, ignored);
}

FXString backupKind(const FXString& path)
{
    FXString kind;
    int input = open((path + PATHSEPSTRING + MARKER).text(), O_RDONLY | O_CLOEXEC);
    if (input < 0) return kind;
    char text[32];
    ssize_t count = read(input, text, sizeof(text) - 1);
    close(input);
    if (count > 0)
    {
        text[count] = '\0';
        kind = FXString(text).trim();
    }
    return kind;
}

FXString profileKind()
{
    return portableProfile() ? "portable" : "installed";
}

FXMutex mutex;
FXbool backupRunning = false, completed = false, succeeded = false;
FXString resultName, resultError;

FXbool claim()
{
    FXMutexLock lock(mutex);
    if (backupRunning) return false;
    backupRunning = true;
    completed = false;
    return true;
}

void release()
{
    FXMutexLock lock(mutex);
    backupRunning = false;
}

void prune(const FXString& base, FXuint keep)
{
    std::vector<FXString> names = ProfileBackup::list();
    FXString ignored;
    for (size_t i = FXMAX(keep, 1u); i < names.size(); ++i) removeTree(base + PATHSEPSTRING + names[i], ignored);
}

FXbool createClaimed(FXuint keep, FXString& name, FXString& error, const FXString& label)
{
    FXString base = ProfileBackup::folder();
    if (!makeFolders(base, error)) return false;
    removeStalePartials(base);

    FXString stamp = timestamp() + (label.empty() ? FXString::null : " " + label);
    name = stamp;
    for (int n = 2; xf_existfile(base + PATHSEPSTRING + name); ++n) name = stamp + " (" + FXStringVal(n) + ")";

    FXString partial = base + PATHSEPSTRING + PARTIAL + FXStringVal((FXint)getpid()) + "-" + name;
    if (mkdir(partial.text(), 0700) != 0)
    {
        error = failure(_("Cannot create the folder"), partial, errno);
        return false;
    }
    FXbool ok = true;
    for (const Root& root : roots())
    {
        FXString target = root.sub.empty() ? partial : partial + PATHSEPSTRING + root.sub;
        if ((!root.sub.empty() && mkdir(target.text(), 0700) != 0) || !copyProfile(root, target, error))
        {
            if (error.empty()) error = failure(_("Cannot create the folder"), target, errno);
            ok = false;
            break;
        }
    }
    if (ok)
    {
        FXString kind = profileKind() + "\n";
        int output = open((partial + PATHSEPSTRING + MARKER).text(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
        ok = output >= 0 && write(output, kind.text(), kind.length()) == kind.length();
        if (output >= 0 && close(output) != 0) ok = false;
        if (!ok) error = failure(_("Cannot write"), partial + PATHSEPSTRING + MARKER, errno);
    }
    chmod(partial.text(), 0755);
    if (ok && rename(partial.text(), (base + PATHSEPSTRING + name).text()) != 0)
    {
        error = failure(_("Cannot complete the backup"), base + PATHSEPSTRING + name, errno);
        ok = false;
    }
    if (!ok)
    {
        FXString ignored;
        removeTree(partial, ignored);
        return false;
    }
    prune(base, keep);
    return true;
}

// Put the saved profile in place of the live one; the old one is kept until the new one is in place
FXbool restoreRoot(const Root& root, const FXString& source, FXString& error)
{
    if (!makeFolders(root.path, error)) return false;
    FXString staging = root.path + PATHSEPSTRING + STAGING + FXStringVal((FXint)getpid());
    FXString fresh = staging + PATHSEPSTRING "new", old = staging + PATHSEPSTRING "old";
    if (!removeTree(staging, error)) return false;
    if (mkdir(staging.text(), 0700) != 0 || mkdir(fresh.text(), 0700) != 0 || mkdir(old.text(), 0700) != 0)
    {
        error = failure(_("Cannot create the folder"), staging, errno);
        return false;
    }

    std::vector<FXString> saved, live;
    FXbool ok = entries(root, source, saved, error);
    for (size_t i = 0; ok && i < saved.size(); ++i)
        ok = copyTree(source + PATHSEPSTRING + saved[i], fresh + PATHSEPSTRING + saved[i], saved[i], error);
    if (ok) ok = entries(root, root.path, live, error);
    if (!ok)
    {
        FXString ignored;
        removeTree(staging, ignored);
        return false;
    }

    std::vector<FXString> moved, placed;
    for (const FXString& name : live)
    {
        if (rename((root.path + PATHSEPSTRING + name).text(), (old + PATHSEPSTRING + name).text()) != 0)
        {
            error = failure(_("Cannot replace"), root.path + PATHSEPSTRING + name, errno);
            ok = false;
            break;
        }
        moved.push_back(name);
    }
    for (size_t i = 0; ok && i < saved.size(); ++i)
    {
        if (rename((fresh + PATHSEPSTRING + saved[i]).text(), (root.path + PATHSEPSTRING + saved[i]).text()) != 0)
        {
            error = failure(_("Cannot restore"), root.path + PATHSEPSTRING + saved[i], errno);
            ok = false;
            break;
        }
        placed.push_back(saved[i]);
    }
    if (!ok)
    {
        for (const FXString& name : placed)
            rename((root.path + PATHSEPSTRING + name).text(), (fresh + PATHSEPSTRING + name).text());
        for (const FXString& name : moved)
            rename((old + PATHSEPSTRING + name).text(), (root.path + PATHSEPSTRING + name).text());
        FXString ignored;
        removeTree(fresh, ignored);
        return false;
    }

    FXString ignored;
    removeTree(staging, ignored);
    return true;
}

class BackupThread : public FXThread
{
public:
    FXuint keep = ProfileBackup::DEFAULT_KEEP;

    FXint run()
    {
        FXString name, error;
        FXbool ok = createClaimed(keep, name, error, FXString::null);
        FXMutexLock lock(mutex);
        succeeded = ok;
        resultName = name;
        resultError = error;
        completed = true;
        backupRunning = false;
        return 0;
    }
};

BackupThread* backgroundThread = NULL;
}

FXString ProfileBackup::folder()
{
    if (portableProfile())
        return FXPath::absolute(getenv("SWORDFISH_PORTABLE_DATA")) + PATHSEPSTRING "Backup";
    return xdgdatahome + PATHSEPSTRING "swordfish" PATHSEPSTRING "Backup";
}

std::vector<FXString> ProfileBackup::list()
{
    std::vector<FXString> names;
    FXString base = folder();
    DIR* dir = opendir(base.text());
    if (!dir) return names;
    while (struct dirent* entry = readdir(dir))
    {
        FXString name = entry->d_name;
        if (name[0] == '.') continue;
        if (!backupKind(base + PATHSEPSTRING + name).empty()) names.push_back(name);
    }
    closedir(dir);
    std::sort(names.begin(), names.end(), [](const FXString& a, const FXString& b) { return compare(a, b) > 0; });
    return names;
}

FXbool ProfileBackup::create(FXuint keep, FXString& name, FXString& error, const FXString& label)
{
    if (!claim())
    {
        error = _("A backup is already being made. Try again when it has finished.");
        return false;
    }
    FXbool ok = createClaimed(keep, name, error, label);
    release();
    return ok;
}

FXbool ProfileBackup::restore(const FXString& name, FXString& error)
{
    FXString source = folder() + PATHSEPSTRING + name;
    FXString kind = backupKind(source);
    if (kind.empty())
    {
        error = _("This folder is not a Swordfish backup: ") + source;
        return false;
    }
    if (kind != profileKind())
    {
        error = kind == "portable" ? _("This backup was made by portable Swordfish and cannot be restored here.") :
                                     _("This backup was made by installed Swordfish and cannot be restored here.");
        return false;
    }
    if (!claim())
    {
        error = _("A backup is being made. Try again when it has finished.");
        return false;
    }
    FXbool ok = true;
    for (const Root& root : roots())
    {
        FXString saved = root.sub.empty() ? source : source + PATHSEPSTRING + root.sub;
        if (!restoreRoot(root, saved, error))
        {
            ok = false;
            break;
        }
    }
    release();
    return ok;
}

FXbool ProfileBackup::startBackground(FXuint keep)
{
    if (!claim()) return false;
    if (backgroundThread && backgroundThread->running()) backgroundThread->join();
    if (!backgroundThread) backgroundThread = new BackupThread;
    backgroundThread->keep = keep;
    if (!backgroundThread->start())
    {
        release();
        return false;
    }
    return true;
}

FXbool ProfileBackup::finished(FXbool& success, FXString& name, FXString& error)
{
    {
        FXMutexLock lock(mutex);
        if (!completed) return false;
        completed = false;
        success = succeeded;
        name = resultName;
        error = resultError;
    }
    if (backgroundThread) backgroundThread->join();
    return true;
}

FXbool ProfileBackup::busy()
{
    FXMutexLock lock(mutex);
    return backupRunning;
}

FXuint ProfileBackup::keepCount(FXApp* app)
{
    return FXCLAMP(1u, app->reg().readUnsignedEntry("OPTIONS", "backup_keep", DEFAULT_KEEP), (FXuint)MAX_KEEP);
}
