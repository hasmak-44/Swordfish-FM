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
#include <map>

#include <fx.h>

#include "xfedefs.h"
#include "xfeutils.h"
#include "AppLogger.h"
#include "ProfileBackup.h"

extern FXString xdgconfighome;
extern FXString xdgdatahome;

namespace
{
const char MARKER[] = ".swordfish-backup";
const char SETTINGSFILE[] = "xferc";            // the settings registry, named in foxhacks.cpp
const char PARTIAL[] = ".partial-";             // staging folder for a copy in progress
const char STAGING[] = ".restore-work";         // staging folder for a restore in progress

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

// Lock, save records and interrupted-save files belong to the running settings, not to a backup. They are
// matched at the top level only, and an xferc_ name counts only with a numeric suffix: the installed action
// scripts are named xferc_<name> and have to be copied and restored like any other settings file (S9-043,
// H-20).
FXbool skipped(const FXString& name, const FXString& relative)
{
    if (relative.find(PATHSEPSTRING[0]) >= 0) return false;      // nested files are never working files
    if (name == MARKER || name == "xferc.lock" || name == "xferc.saved") return true;
    if (startsWith(name, "xferc.saved-") || startsWith(name, "xferc.guard-")) return true;
    if (!startsWith(name, "xferc_") || !name[6]) return false;
    for (FXint i = 6; i < name.length(); ++i)
    {
        if (name[i] < '0' || name[i] > '9') return false;
    }
    return true;                                                 // xferc_<digits> is an interrupted save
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
        // An entry that vanished between listing and copying would leave an incomplete backup: fail
        // instead of publishing it (S9-042, H-19).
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
        errno = 0;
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
            errno = 0;
        }
        if (ok && errno != 0)
        {
            error = failure(_("Cannot read the folder"), source, errno);
            ok = false;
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

// Top-level names of the settings folder that are backed up and replaced. "missing" reports an absent
// folder separately from an empty one, so a first run is never confused with a vanished profile
// (S9-042, H-19).
FXbool entries(const Root& root, const FXString& folder, std::vector<FXString>& names, FXString& error,
               FXbool* missing = NULL)
{
    if (missing) *missing = false;
    DIR* dir = opendir(folder.text());
    if (!dir)
    {
        if (errno == ENOENT)
        {
            if (missing) *missing = true;
            return true;
        }
        error = failure(_("Cannot open the folder"), folder, errno);
        return false;
    }
    errno = 0;
    while (struct dirent* entry = readdir(dir))
    {
        FXString name = entry->d_name;
        if (name == "." || name == ".." || startsWith(name, STAGING) || skipped(name, name)) continue;
        if (std::find(root.excluded.begin(), root.excluded.end(), name) != root.excluded.end()) continue;
        names.push_back(name);
        errno = 0;
    }
    if (errno != 0)
    {
        error = failure(_("Cannot read the folder"), folder, errno);
        closedir(dir);
        return false;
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

// S9-041 (L-080) removed the sweep that deleted every ".partial-" entry before each backup: it treated a
// non-numeric suffix as stale and could delete unrelated content in the backups folder. The only staging
// this code creates now is removed by name when its own copy fails.

// True when the path is a regular file and not a link to something else
FXbool regularFile(const FXString& path)
{
    struct stat info;
    return lstat(path.text(), &info) == 0 && S_ISREG(info.st_mode);
}

// A folder this application made carries the marker
FXbool hasMarker(const FXString& path)
{
    return regularFile(path + PATHSEPSTRING + MARKER);
}

// A folder is a backup when it holds the settings file or our marker, so a copy made by hand appears in the
// list and can be restored. The checks use lstat and never open the entry, so a special file in the backups
// folder cannot block the GUI while the list is built (S9-044).
FXbool isBackup(const FXString& path)
{
    return regularFile(path + PATHSEPSTRING + SETTINGSFILE) || hasMarker(path);
}

// The number a backup name starts with, or zero for a name without one
FXuint backupNumber(const FXString& name)
{
    FXuint number = 0;
    FXint index = 0;
    while (index < name.length() && name[index] >= '0' && name[index] <= '9')
    {
        number = number * 10 + (FXuint)(name[index] - '0');
        ++index;
    }
    return (index > 0 && index < name.length() && name[index] == ' ') ? number : 0;
}

FXMutex mutex;
FXbool backupRunning = false;
FXuint nextRequest = 0;

// One result per request: whoever asked for a backup is the only consumer of its result, so a result can
// neither be inferred from "not busy" nor stolen by another timer (S9-046, S9-053).
struct Result
{
    ProfileBackup::Outcome outcome = ProfileBackup::Outcome::Failed;
    FXString name, error;
    FXbool done = false;
};

std::map<FXuint, Result> results;

FXbool claim()
{
    FXMutexLock lock(mutex);
    if (backupRunning) return false;
    backupRunning = true;
    return true;
}

void release()
{
    FXMutexLock lock(mutex);
    backupRunning = false;
}

// Delete the oldest backups beyond "keep". Only the folders this application made are counted and removed,
// so a copy made by hand is neither pruned nor does it use up a retention slot, the newest backup is never
// removed, and a failed removal is reported instead of disappearing (S9-039, S9-040, S9-052).
FXbool prune(const FXString& base, FXuint keep, FXString& error)
{
    std::vector<FXString> names = ProfileBackup::list();
    const FXuint retained = FXMAX(keep, 1u);
    FXuint ours = 0;
    FXString failures;
    for (size_t i = 0; i < names.size(); ++i)
    {
        FXString path = base + PATHSEPSTRING + names[i];
        if (!hasMarker(path)) continue;                     // a copy made by hand is kept
        if (++ours <= retained) continue;                   // the newest "keep" backups of ours stay
        FXString problem;
        if (!removeTree(path, problem))
        {
            if (!failures.empty()) failures += "\n";
            failures += problem;
        }
    }
    if (!failures.empty())
    {
        error = failures;
        return false;
    }
    return true;
}

ProfileBackup::Outcome createClaimed(FXuint keep, FXString& name, FXString& error, const FXString& label)
{
    const std::vector<Root> folders = roots();
    const Root& root = folders.front();
    FXString base = ProfileBackup::folder();
    FXString settings = root.path;
    FXString ignored;

    // A destination inside its own source would copy the backup into itself (S9-054)
    const FXString inside = settings + PATHSEPSTRING;
    if (base.left(inside.length()) == inside)
    {
        error = FXString(_("The backups folder is inside the settings folder, so no backup can be made:")) + " " +
                base;
        return ProfileBackup::Outcome::Failed;
    }
    if (!makeFolders(base, error)) return ProfileBackup::Outcome::Failed;

    std::vector<FXString> members;
    FXbool missing = false;
    if (!entries(root, settings, members, error, &missing)) return ProfileBackup::Outcome::Failed;
    if (missing || members.empty())
    {
        // Nothing to copy, and an empty snapshot is never published in place of a real backup (S9-042)
        return ProfileBackup::Outcome::NothingToBackUp;
    }

    // The next number after the highest in use, so manual and automatic backups form one sequence and the
    // newest backup is always the highest number (S9-039)
    FXuint number = 1;
    for (const FXString& existing : ProfileBackup::list())
    {
        const FXuint used = backupNumber(existing);
        if (used >= number) number = used + 1;
    }
    const FXString stamp = timestamp();
    const FXString suffix = label.empty() ? FXString::null : " " + label;
    name = FXStringVal(number) + " " + stamp + suffix;
    while (xf_existfile(base + PATHSEPSTRING + name)) name = FXStringVal(++number) + " " + stamp + suffix;

    FXString staging = base + PATHSEPSTRING + PARTIAL + name;
    removeTree(staging, ignored);                       // the leftovers of an interrupted run of our own
    if (mkdir(staging.text(), 0700) != 0)
    {
        error = failure(_("Cannot create the folder"), staging, errno);
        return ProfileBackup::Outcome::Failed;
    }
    if (!copyProfile(root, staging, error))
    {
        removeTree(staging, ignored);
        return ProfileBackup::Outcome::Failed;
    }

    // Verify the copy before it is published: the same top-level members as the source. Every copy error is
    // already a failure, so a partial read cannot reach this point (S9-042, H-19)
    std::vector<FXString> copied;
    if (!entries(root, staging, copied, error))
    {
        removeTree(staging, ignored);
        return ProfileBackup::Outcome::Failed;
    }
    std::sort(copied.begin(), copied.end());
    std::sort(members.begin(), members.end());
    if (copied != members)
    {
        error = FXString(_("The backup copy is incomplete, so it was not kept:")) + " " + name;
        removeTree(staging, ignored);
        return ProfileBackup::Outcome::Failed;
    }

    const FXString signature = "swordfish\n";
    int output = open((staging + PATHSEPSTRING + MARKER).text(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    FXbool ok = output >= 0 && write(output, signature.text(), signature.length()) == signature.length();
    if (output >= 0 && close(output) != 0) ok = false;
    if (!ok)
    {
        error = failure(_("Cannot write"), staging + PATHSEPSTRING + MARKER, errno);
        removeTree(staging, ignored);
        return ProfileBackup::Outcome::Failed;
    }
    chmod(staging.text(), 0755);
    if (rename(staging.text(), (base + PATHSEPSTRING + name).text()) != 0)
    {
        error = failure(_("Cannot complete the backup"), base + PATHSEPSTRING + name, errno);
        removeTree(staging, ignored);
        return ProfileBackup::Outcome::Failed;
    }

    // Only now that the new backup is in place, and with the count the settings hold: the spinner is a draft
    // until Preferences is accepted (S9-048, H-21). A failed prune is reported in the log and the backup
    // itself stands
    FXString problem;
    if (!prune(base, keep, problem)) appLog(APP_LOG_ERRORS, "profile-backup-prune-failed", problem);
    return ProfileBackup::Outcome::Created;
}

// Put the saved profile in place of the live one; the old one is kept until the new one is in place. Every
// step is checked, and a failed rollback keeps the recovery tree and names it rather than discarding files
// silently (S9-045, S9-052).
FXbool restoreRoot(const Root& root, const FXString& source, FXString& error)
{
    if (!makeFolders(root.path, error)) return false;
    FXString staging = root.path + PATHSEPSTRING + STAGING;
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
        // Put back what was moved and keep anything that cannot be put back, so a failed restore never
        // removes the only copy of a file (S9-045)
        const FXString recovery = error;
        FXbool recovered = true;
        for (const FXString& name : placed)
        {
            if (rename((root.path + PATHSEPSTRING + name).text(), (fresh + PATHSEPSTRING + name).text()) != 0)
                recovered = false;
        }
        for (const FXString& name : moved)
        {
            if (rename((old + PATHSEPSTRING + name).text(), (root.path + PATHSEPSTRING + name).text()) != 0)
                recovered = false;
        }
        if (recovered)
        {
            FXString ignored;
            removeTree(fresh, ignored);
            removeTree(staging, ignored);
            error = recovery;
        }
        else
        {
            error = recovery + "\n" + _("Some settings files could not be put back and are kept in:") + " " +
                    staging;
        }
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
    FXuint request = 0;

    FXint run() override
    {
        FXString name, error;
        const ProfileBackup::Outcome outcome = createClaimed(keep, name, error, FXString::null);
        FXMutexLock lock(mutex);
        Result& result = results[request];
        result.outcome = outcome;
        result.name = name;
        result.error = error;
        result.done = true;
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
        if (!isBackup(base + PATHSEPSTRING + name)) continue;
        names.push_back(name);
    }
    closedir(dir);
    // Numbered backups first, newest number first; a name without a number (an older backup or a copy made
    // by hand) is treated as older than every numbered one
    std::sort(names.begin(), names.end(), [](const FXString& a, const FXString& b)
    {
        const FXuint first = backupNumber(a);
        const FXuint second = backupNumber(b);
        if (first != second) return first > second;
        return compare(a, b) > 0;
    });
    return names;
}

ProfileBackup::Outcome ProfileBackup::create(FXuint keep, FXString& name, FXString& error, const FXString& label)
{
    if (!claim())
    {
        error = _("A backup is already being made. Try again when it has finished.");
        return Outcome::Failed;
    }
    const Outcome outcome = createClaimed(keep, name, error, label);
    release();
    return outcome;
}

FXbool ProfileBackup::restore(const FXString& name, FXString& error)
{
    FXString source = folder() + PATHSEPSTRING + name;
    if (!isBackup(source))
    {
        // A backup is a folder of settings files; where it was made does not matter (S9-040, H-19)
        error = FXString(_("This folder is not a Swordfish backup:")) + " " + source;
        return false;
    }
    if (!claim())
    {
        error = _("A backup is being made. Try again when it has finished.");
        return false;
    }
    // Hold the settings lock across the whole replacement so a save in another window cannot interleave
    // with it (S9-051)
    SettingsLock lock;
    FXbool ok = lock.acquire(error);
    const std::vector<Root> folders = roots();
    for (size_t i = 0; ok && i < folders.size(); ++i)
    {
        const Root& root = folders[i];
        FXString saved = root.sub.empty() ? source : source + PATHSEPSTRING + root.sub;
        if (!restoreRoot(root, saved, error)) ok = false;
    }
    release();
    return ok;
}

FXbool ProfileBackup::startBackground(FXuint keep, FXuint& request, FXString& error)
{
    if (!claim())
    {
        error = _("A backup is already being made. Try again when it has finished.");
        return false;
    }
    {
        FXMutexLock lock(mutex);
        request = ++nextRequest;
        results[request] = Result();
        while (results.size() > 8) results.erase(results.begin());
    }
    if (backgroundThread && backgroundThread->running()) backgroundThread->join();
    if (!backgroundThread) backgroundThread = new BackupThread;
    backgroundThread->keep = keep;
    backgroundThread->request = request;
    if (!backgroundThread->start())
    {
        // A worker that cannot start is not the same as "busy" (S9-053)
        FXMutexLock lock(mutex);
        results.erase(request);
        backupRunning = false;
        error = _("The backup could not be started.");
        return false;
    }
    return true;
}

FXbool ProfileBackup::finished(FXuint request, Outcome& outcome, FXString& name, FXString& error)
{
    FXMutexLock lock(mutex);
    std::map<FXuint, Result>::iterator found = results.find(request);
    if (found == results.end() || !found->second.done) return false;
    outcome = found->second.outcome;
    name = found->second.name;
    error = found->second.error;
    results.erase(found);
    return true;
}

FXbool ProfileBackup::busy()
{
    FXMutexLock lock(mutex);
    return backupRunning;
}

void ProfileBackup::waitForPending(FXuint milliseconds)
{
    const FXlong deadline = FXThread::time() + (FXlong)milliseconds * 1000000;
    while (busy() && FXThread::time() < deadline)
    {
        struct timespec pause = {0, 20000000};
        nanosleep(&pause, NULL);
    }
    if (backgroundThread && backgroundThread->running() && !busy()) backgroundThread->join();
}

FXuint ProfileBackup::keepCount(FXApp* app)
{
    return FXCLAMP(1u, app->reg().readUnsignedEntry("OPTIONS", "backup_keep", DEFAULT_KEEP), (FXuint)MAX_KEEP);
}
