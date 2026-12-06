#include "config.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <fx.h>

#include "AppLogger.h"

static const char* logFilename(AppLogCategory category)
{
    switch (category)
    {
    case APP_LOG_APPLICATION:
        return "application.log";
    case APP_LOG_UI:
        return "ui.log";
    case APP_LOG_FILE_OPERATIONS:
        return "file-operations.log";
    case APP_LOG_SETTINGS:
        return "settings.log";
    case APP_LOG_ERRORS:
        return "errors.log";
    case APP_LOG_LISTING_DIAGNOSTIC:
        return "listing-diagnostic.log";
    }
    return "application.log";
}

static int currentLevel = -1;
static const off_t appLogFileLimit = 2 * 1024 * 1024;

static FXuint clampLevel(long level)
{
    if (level < APP_LOG_LEVEL_OFF)
    {
        return APP_LOG_LEVEL_OFF;
    }
    if (level > APP_LOG_LEVEL_DEBUG)
    {
        return APP_LOG_LEVEL_DEBUG;
    }
    return static_cast<FXuint>(level);
}

FXuint appLogLevel()
{
    if (currentLevel < 0)
    {
        // Companion programs inherit the level chosen by the main window
        const char* inherited = getenv("SWORDFISH_LOG_LEVEL");
        char* end = NULL;
        long level = inherited && *inherited ? strtol(inherited, &end, 10) : APP_LOG_LEVEL_NORMAL;
        currentLevel = (end && *end) ? APP_LOG_LEVEL_NORMAL : clampLevel(level);
    }

    // Kept for the published listing-diagnostic instructions
    const char* diagnostic = getenv("SWORDFISH_LISTING_DIAGNOSTIC");
    if (diagnostic && strcmp(diagnostic, "1") == 0)
    {
        return APP_LOG_LEVEL_DEBUG;
    }
    return static_cast<FXuint>(currentLevel);
}

void appLogSetLevel(FXuint level)
{
    currentLevel = clampLevel(level);
    setenv("SWORDFISH_LOG_LEVEL", FXStringVal(currentLevel).text(), 1);
}

static bool categoryEnabled(AppLogCategory category)
{
    const FXuint level = appLogLevel();
    switch (category)
    {
    case APP_LOG_ERRORS:
        return level >= APP_LOG_LEVEL_ERRORS;
    case APP_LOG_LISTING_DIAGNOSTIC:
        return level >= APP_LOG_LEVEL_DETAILED;
    default:
        return level >= APP_LOG_LEVEL_NORMAL;
    }
}

FXString appLogDirectory()
{
    const char* portableData = getenv("SWORDFISH_PORTABLE_DATA");
    if (portableData && *portableData)
    {
        return FXString(portableData) + "/logs";
    }

    const char* stateHome = getenv("XDG_STATE_HOME");
    if (stateHome && *stateHome)
    {
        return FXString(stateHome) + "/swordfish/logs";
    }

    const char* home = getenv("HOME");
    if (home && *home)
    {
        return FXString(home) + "/.local/state/swordfish/logs";
    }
    return "/tmp/swordfish-logs";
}

static bool ensureDirectory(const FXString& pathname)
{
    char* path = strdup(pathname.text());
    if (!path)
    {
        return false;
    }

    for (char* p = path + (path[0] == '/' ? 1 : 0); ; ++p)
    {
        if (*p != '/' && *p != '\0')
        {
            continue;
        }

        char separator = *p;
        *p = '\0';
        if (*path)
        {
            struct stat info;
            if (stat(path, &info) != 0)
            {
                if (errno != ENOENT ||
                    (mkdir(path, 0700) != 0 && (errno != EEXIST || stat(path, &info) != 0 || !S_ISDIR(info.st_mode))))
                {
                    free(path);
                    return false;
                }
            }
            else if (!S_ISDIR(info.st_mode))
            {
                errno = ENOTDIR;
                free(path);
                return false;
            }
        }
        *p = separator;

        if (separator == '\0')
        {
            break;
        }
    }

    free(path);
    return true;
}

static void writeLogText(int directory, const char* filename, const FXString& text, off_t limit)
{
    struct stat info;
    bool existed = fstatat(directory, filename, &info, AT_SYMLINK_NOFOLLOW) == 0;
    if ((existed && !S_ISREG(info.st_mode)) || (!existed && errno != ENOENT))
    {
        fprintf(stderr, "Swordfish: cannot inspect log file %s: %s\n", filename,
                existed ? "not a regular file" : strerror(errno));
        return;
    }

    bool rotate = existed && info.st_size > limit - text.length();
    if (rotate && renameat(directory, filename, directory, (FXString(filename) + ".1").text()) != 0)
    {
        fprintf(stderr, "Swordfish: cannot rotate log file %s: %s\n", filename, strerror(errno));
        return;
    }
    int flags = O_WRONLY | O_APPEND | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK;
    if (!existed || rotate) flags |= O_CREAT | O_EXCL;
    int descriptor = openat(directory, filename, flags, 0600);
    if (descriptor < 0)
    {
        fprintf(stderr, "Swordfish: cannot open log file %s: %s\n", filename, strerror(errno));
        return;
    }

    // A root window rotating a shared log must not take ownership from the regular window.
    if (rotate && geteuid() == 0 && fchown(descriptor, info.st_uid, info.st_gid) != 0)
    {
        fprintf(stderr, "Swordfish: cannot preserve log owner for %s: %s\n", filename, strerror(errno));
        close(descriptor);
        return;
    }

    const char* next = text.text();
    FXint remaining = text.length();
    while (remaining > 0)
    {
        ssize_t written = write(descriptor, next, static_cast<size_t>(remaining));
        if (written < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            fprintf(stderr, "Swordfish: cannot write log file %s: %s\n", filename, strerror(errno));
            break;
        }
        if (written == 0)
        {
            fprintf(stderr, "Swordfish: zero-length write to log file %s\n", filename);
            break;
        }
        next += written;
        remaining -= static_cast<FXint>(written);
    }
    close(descriptor);
}

static void appendLogText(const char* filename, const FXString& text, off_t limit = appLogFileLimit)
{
    if (text.length() > limit)
    {
        fprintf(stderr, "Swordfish: record exceeds the size limit for %s\n", filename);
        return;
    }

    FXString directory = appLogDirectory();
    if (!ensureDirectory(directory))
    {
        fprintf(stderr, "Swordfish: cannot create log directory %s: %s\n", directory.text(), strerror(errno));
        return;
    }
    int descriptor = open(directory.text(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (descriptor < 0)
    {
        fprintf(stderr, "Swordfish: cannot open log directory %s: %s\n", directory.text(), strerror(errno));
        return;
    }

    // Lock the directory, not the file that rotation replaces.
    int locked;
    do
    {
        locked = flock(descriptor, LOCK_EX);
    }
    while (locked < 0 && errno == EINTR);
    if (locked < 0)
        fprintf(stderr, "Swordfish: cannot lock log directory %s: %s\n", directory.text(), strerror(errno));
    else
        writeLogText(descriptor, filename, text, limit);
    close(descriptor);
}

static void formatTimestamp(char* buffer, size_t size)
{
    time_t now = time(NULL);
    struct tm timestamp;
    if (!localtime_r(&now, &timestamp) || !strftime(buffer, size, "%Y-%m-%dT%H:%M:%S%z", &timestamp))
    {
        snprintf(buffer, size, "unknown-time");
    }
}

void appLog(AppLogCategory category, const FXString& event, const FXString& details)
{
    if (!categoryEnabled(category))
    {
        return;
    }

    char timeBuffer[32];
    formatTimestamp(timeBuffer, sizeof(timeBuffer));

    FXString safeEvent = event;
    FXString safeDetails = details;
    safeEvent.substitute('\n', ' ');
    safeEvent.substitute('\r', ' ');
    safeDetails.substitute('\n', ' ');
    safeDetails.substitute('\r', ' ');

    FXString line;
    line.format("%s pid=%ld event=", timeBuffer, static_cast<long>(getpid()));
    line += safeEvent + " " + safeDetails + "\n";
    appendLogText(logFilename(category), line);
}

// Startup timing: steps are kept in memory and written as one block once the main window is idle
static const char* const startupLogName = "startup.log";
static const off_t startupLogLimit = 128 * 1024;
static bool startupActive = false;
static bool startupWritten = false;
static long long startupOrigin = 0;
static long long startupPrevious = 0;
static FXString startupLines;

static long long realtimeNanoseconds()
{
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    return static_cast<long long>(now.tv_sec) * 1000000000LL + now.tv_nsec;
}

// Parses a `date +%s%N` value; rejects shells whose date lacks %N
static bool parseNanoseconds(const char* text, long long& value)
{
    if (!text || !*text)
    {
        return false;
    }
    char* end = NULL;
    errno = 0;
    value = strtoll(text, &end, 10);
    return errno == 0 && end && *end == '\0' && value > 1000000000000000000LL;
}

static void addStartupLine(long long when, const char* step)
{
    FXString line;
    line.format("%10.1f ms  %+9.1f ms  %s\n", (when - startupOrigin) / 1e6, (when - startupPrevious) / 1e6, step);
    startupLines += line;
    startupPrevious = when;
}

void appStartupBegin()
{
    long long now = realtimeNanoseconds();
    long long launcher = 0, pixbufStart = 0, pixbufEnd = 0;
    bool fromLauncher = parseNanoseconds(getenv("SWORDFISH_STARTUP_T0"), launcher) && launcher <= now &&
                        now - launcher < 60000000000LL;
    bool pixbuf = fromLauncher && parseNanoseconds(getenv("SWORDFISH_STARTUP_PIXBUF_START"), pixbufStart) &&
                  parseNanoseconds(getenv("SWORDFISH_STARTUP_PIXBUF_END"), pixbufEnd) &&
                  launcher <= pixbufStart && pixbufStart <= pixbufEnd && pixbufEnd <= now;
    // Child programs and restarted windows must not reuse this launch's times
    unsetenv("SWORDFISH_STARTUP_T0");
    unsetenv("SWORDFISH_STARTUP_PIXBUF_START");
    unsetenv("SWORDFISH_STARTUP_PIXBUF_END");

    startupActive = true;
    startupWritten = false;
    startupLines = "";
    startupOrigin = fromLauncher ? launcher : now;
    startupPrevious = startupOrigin;
    if (fromLauncher)
    {
        addStartupLine(launcher, "launcher-start");
        if (pixbuf)
        {
            addStartupLine(pixbufStart, "launcher-pixbuf-cache-start");
            addStartupLine(pixbufEnd, "launcher-pixbuf-cache-done");
        }
    }
    addStartupLine(now, "process-start");
}

void appStartupMark(const char* step)
{
    if (!startupActive)
    {
        return;
    }
    long long now = realtimeNanoseconds();
    if (!startupWritten)
    {
        addStartupLine(now, step);
        return;
    }

    // Later milestones, such as the first search window, are appended directly
    FXString line;
    line.format("%10.1f ms  %+9.1f ms  %s\n", (now - startupOrigin) / 1e6, (now - startupPrevious) / 1e6, step);
    startupPrevious = now;
    if (categoryEnabled(APP_LOG_APPLICATION))
    {
        appendLogText(startupLogName, line, startupLogLimit);
    }
}

void appStartupFinish(const char* step)
{
    if (!startupActive || startupWritten)
    {
        return;
    }
    appStartupMark(step);
    startupWritten = true;
    if (!categoryEnabled(APP_LOG_APPLICATION))
    {
        startupLines = "";
        return;
    }

    char timeBuffer[32];
    formatTimestamp(timeBuffer, sizeof(timeBuffer));
    FXString header;
    header.format("=== %s pid=%ld version=%s portable=%s origin=%s\n", timeBuffer, static_cast<long>(getpid()),
                  VERSION, getenv("SWORDFISH_PORTABLE") ? "yes" : "no",
                  startupLines.find("launcher-start") >= 0 ? "launcher" : "process");
    appendLogText(startupLogName, header + startupLines, startupLogLimit);
    startupLines = "";
}
