#include "config.h"
#include "RemoteDirectory.h"
#include <set>
#include <algorithm>
#include <vector>
#include <utility>
#include <memory>
#include "i18n.h"

#include "AppLogger.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <sys/time.h>
#include <mntent.h>
#include <dirent.h>
#include <limits.h>

#include <fx.h>
#include <fxkeys.h>
#include <FXPNGIcon.h>

#include "xfedefs.h"
#include "icons.h"
#include "xfeutils.h"
#include "startupnotification.h"
#include "FileDialog.h"
#include "FileList.h"
#include "TabButtons.h"
#include "Places.h"
#include "Properties.h"
#include "Theme.h"
#include "XFileExplorer.h"
#include "CustomActionsUI.h"
#include <gio/gio.h>
#include "InputDialog.h"
#include "BrowseInputDialog.h"
#include "ArchInputDialog.h"
#include "HistInputDialog.h"
#include "RenameDialog.h"
#include "File.h"
#include "Transfer.h"
#include "MessageBox.h"
#include "OverwriteBox.h"
#include "CommandWindow.h"
#include "ExtractProgress.h"
#include "ExecuteBox.h"
#include "Execution.h"
#include "PathLinker.h"
#include "FilePanel.h"
#include "ArchiveDirectory.h"

extern FXMainWindow* mainWindow;

namespace
{
static FXbool removeStageTree(const FXString& path)
{
    struct stat info;
    if (lstat(path.text(), &info) != 0) return errno == ENOENT;
    if (!S_ISDIR(info.st_mode)) return unlink(path.text()) == 0 || errno == ENOENT;
    if (chmod(path.text(), 0700) != 0 && errno != EPERM) return false;
    DIR* directory = opendir(path.text());
    if (!directory) return false;
    int failure = 0;
    for (;;)
    {
        errno = 0;
        dirent* entry = readdir(directory);
        if (!entry)
        {
            if (errno && !failure) failure = errno;
            break;
        }
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        if (!removeStageTree(path + PATHSEPSTRING + entry->d_name) && !failure) failure = errno;
    }
    if (closedir(directory) != 0 && !failure) failure = errno;
    if (failure)
    {
        errno = failure;
        return false;
    }
    return rmdir(path.text()) == 0 || errno == ENOENT;
}

static FXbool finishExtractionStage(FXWindow* owner, const FXString& stage, FXbool result)
{
    if (removeStageTree(stage)) return result;
    const int failure = errno;
    appLog(APP_LOG_ERRORS, "archive-extraction-stage-cleanup-failed", stage + ": " + strerror(failure));
    // The staging folder is a temporary copy: failing to remove it leaves a folder behind, it does not
    // undo what was extracted, so the outcome of the extraction is reported unchanged (WP-04 spot check).
    MessageBox::warning(owner, BOX_OK, _("Warning"), _("The extraction staging folder %s could not be removed: %s"),
                        stage.text(), strerror(failure));
    return result;
}

#if defined(linux)
static void stopChildGroup(pid_t process, const char* event)
{
    int status;
    pid_t result;
    do { result = waitpid(process, &status, WNOHANG); } while (result < 0 && errno == EINTR);
    if (result == 0 && kill(-process, SIGKILL) != 0 && errno != ESRCH)
        appLog(APP_LOG_ERRORS, event, strerror(errno));
    else if (result < 0 && errno != ECHILD)
        appLog(APP_LOG_ERRORS, event, strerror(errno));
}

static FXbool startPackageLookup(const FXString& package, FXuint format, pid_t& process, int& fd)
{
    int resultPipe[2];
    if (pipe(resultPipe) != 0) return false;
    int flags = fcntl(resultPipe[0], F_GETFL);
    if (flags < 0 || fcntl(resultPipe[0], F_SETFL, flags | O_NONBLOCK) < 0 ||
        fcntl(resultPipe[0], F_SETFD, FD_CLOEXEC) < 0 || fcntl(resultPipe[1], F_SETFD, FD_CLOEXEC) < 0)
    {
        int error = errno;
        close(resultPipe[0]);
        close(resultPipe[1]);
        errno = error;
        return false;
    }
    process = fork();
    if (process < 0)
    {
        int error = errno;
        close(resultPipe[0]);
        close(resultPipe[1]);
        errno = error;
        return false;
    }
    if (!process)
    {
        close(resultPipe[0]);
        if (setpgid(0, 0) != 0) _exit(127);
        signal(SIGCHLD, SIG_DFL);
        int outputPipe[2];
        if (pipe(outputPipe) != 0) _exit(127);
        pid_t child = fork();
        if (child < 0) _exit(127);
        if (!child)
        {
            close(outputPipe[0]);
            if (dup2(outputPipe[1], STDOUT_FILENO) < 0) _exit(127);
            if (outputPipe[1] != STDOUT_FILENO) close(outputPipe[1]);
            if (format == RPM_PKG)
                execlp("rpm", "rpm", "-qp", "--qf", "%{NAME}", "--", package.text(), (char*)NULL);
            else
                execlp("dpkg-deb", "dpkg-deb", "-f", package.text(), "Package", (char*)NULL);
            _exit(127);
        }
        close(outputPipe[1]);
        char output[257], buffer[4096];
        size_t used = 0;
        FXbool tooLong = false;
        ssize_t count;
        do
        {
            count = read(outputPipe[0], buffer, sizeof(buffer));
            if (count > 0)
            {
                size_t room = sizeof(output) - used;
                size_t copy = FXMIN(room, (size_t)count);
                memcpy(output + used, buffer, copy);
                used += copy;
                if (copy < (size_t)count) tooLong = true;
            }
        } while (count > 0 || (count < 0 && errno == EINTR));
        close(outputPipe[0]);
        int status = 0;
        pid_t waited;
        do { waited = waitpid(child, &status, 0); } while (waited < 0 && errno == EINTR);
        char result = count == 0 && !tooLong && used <= 256 && waited == child &&
                      WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 'S' : 'F';
        if (write(resultPipe[1], &result, 1) == 1 && result == 'S' && used)
        {
            size_t written = 0;
            while (written < used)
            {
                ssize_t n = write(resultPipe[1], output + written, used - written);
                if (n > 0) written += n;
                else if (n < 0 && errno == EINTR) continue;
                else break;
            }
        }
        _exit(0);
    }
    if (setpgid(process, process) != 0 && errno != EACCES && errno != ESRCH)
    {
        int error = errno;
        kill(process, SIGKILL);
        close(resultPipe[0]);
        close(resultPipe[1]);
        errno = error;
        return false;
    }
    close(resultPipe[1]);
    fd = resultPipe[0];
    return true;
}
#endif

static FXbool extractExternalArchive(FXWindow* owner, const FXString& archive, const FXString& destination)
{
    if (!xf_isdirectory(destination) || !xf_iswritable(destination))
    {
        MessageBox::error(owner, BOX_OK, _("Error"), _("Can't write to %s"), destination.text());
        return false;
    }

    char stageTemplate[] = "/tmp/swordfish-extract-XXXXXX";
    char* stageName = mkdtemp(stageTemplate);
    if (!stageName)
    {
        MessageBox::error(owner, BOX_OK, _("Error"), _("Can't create extraction staging folder: %s"), strerror(errno));
        return false;
    }
    FXString stage(stageName);
    FXString name = FXPath::name(archive);
    FXString ext1 = FXPath::extension(name).lower();
    FXString ext2 = name.rafter('.', 2).lower();
    FXString command;

    if ((ext2 == "tar.gz") || (ext2 == "tar.bz2") || (ext2 == "tar.xz") || (ext2 == "tar.zst") ||
        (ext2 == "tar.z") || ext1 == "tgz" || ext1 == "tbz2" || ext1 == "tbz" || ext1 == "txz" ||
        ext1 == "taz" || ext1 == "tzst" || ext1 == "tar")
    {
        command = ext1 == "tar" ? "tar -xvf " : "tar -axvf ";
    }
    else if (ext1 == "zip")
    {
        command = "unzip -n ";
    }
    else if (ext1 == "7z")
    {
        command = "7z x -aos ";
    }
    else if (ext1 == "rar")
    {
        command = "unrar x -o- ";
    }
    else if (ext1 == "lzh")
    {
        command = "lha -xf ";
    }
    else if (ext1 == "ace")
    {
        command = "unace x ";
    }
    else if (ext1 == "arj")
    {
        command = "arj x -y ";
    }
    else if (ext1 == "gz" || ext1 == "bz2" || ext1 == "xz" || ext1 == "zst" || ext1 == "z")
    {
        FXString output = stage + PATHSEPSTRING + name.rbefore('.', 1);
        if (ext1 == "gz") command = "gzip -dc -- " + xf_quote(archive) + " > " + xf_quote(output);
        else if (ext1 == "bz2") command = "bzip2 -dc -- " + xf_quote(archive) + " > " + xf_quote(output);
        else if (ext1 == "xz") command = "xz -dc -- " + xf_quote(archive) + " > " + xf_quote(output);
        else if (ext1 == "zst") command = "zstd -q -d -c -- " + xf_quote(archive) + " > " + xf_quote(output);
        else command = "uncompress -c " + xf_quote(archive) + " > " + xf_quote(output);

        File extractor(owner, _("Extract Archive"), EXTRACT);
        extractor.create();
        FXbool success = extractor.extract(archive, stage, command) != 0;
        if (success)
        {
            struct stat info;
            if (stat(output.text(), &info) != 0) success = false;
            else
            {
                File publisher(owner, _("Extract Archive"), COPY);
                publisher.create();
                publisher.setSourceDisplay(stage, archive);
                success = publisher.copy(output, destination, "1 kB", (FXulong)info.st_size,
                                         xf_getcurrenttime()) != 0 && !publisher.hasSkipped() &&
                          !publisher.isCancelled();
            }
        }
        return finishExtractionStage(owner, stage, success);
    }
    else
    {
        finishExtractionStage(owner, stage, false);
        MessageBox::warning(owner, BOX_OK, _("Warning"), _("This archive format cannot be extracted here"));
        return false;
    }

    command += xf_quote(archive) + " ";
    File extractor(owner, _("Extract Archive"), EXTRACT);
    extractor.create();
    FXbool success = extractor.extract(archive, stage, command) != 0;
    if (success)
    {
        success = false;
        File publisher(owner, _("Extract Archive"), COPY);
        publisher.create();
        publisher.setSourceDisplay(stage, archive);
        DIR* directory = opendir(stage.text());
        if (directory)
        {
            FXbool copiedAny = false;
            FXbool allCopied = true;
            for (;;)
            {
                errno = 0;
                dirent* entry = readdir(directory);
                if (!entry)
                {
                    if (errno)
                    {
                        MessageBox::error(owner, BOX_OK, _("Error"), _("Can't read extraction staging folder %s: %s"),
                                          stage.text(), strerror(errno));
                        allCopied = false;
                    }
                    break;
                }
                if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
                FXString source = stage + PATHSEPSTRING + entry->d_name;
                struct stat info;
                if (lstat(source.text(), &info) != 0)
                {
                    MessageBox::error(owner, BOX_OK, _("Error"), _("Can't read extracted item %s: %s"),
                                      source.text(), strerror(errno));
                    allCopied = false;
                    break;
                }
                if (publisher.copy(source, destination, "1 kB", (FXulong)info.st_size, xf_getcurrenttime()) == 0)
                    allCopied = false;
                else copiedAny = true;
                if (publisher.isCancelled())
                {
                    allCopied = false;
                    break;
                }
            }
            if (closedir(directory) != 0)
            {
                MessageBox::error(owner, BOX_OK, _("Error"), _("Can't close extraction staging folder %s: %s"),
                                  stage.text(), strerror(errno));
                allCopied = false;
            }
            success = copiedAny && allCopied && !publisher.hasSkipped() && !publisher.isCancelled();
        }
        else
            MessageBox::error(owner, BOX_OK, _("Error"), _("Can't read extraction staging folder %s: %s"),
                              stage.text(), strerror(errno));
    }
    return finishExtractionStage(owner, stage, success);
}
}


// Duration (in ms) before we can stop refreshing the file list
// Used for file operations on a large list of files
#define STOP_LIST_REFRESH_INTERVAL    5000

// Number of files before stopping the file list refresh
#define STOP_LIST_REFRESH_NBMAX       100


// Clipboard notes :
// The uri-list type used for Xfe is the same as the Gnome uri-list type
// The standard uri-list type is used for KDE and non Gnome / XFCE file managers
// A special uri-list type that contains only "0" (for copy) or "1" (for cut) is used for KDE compatibility


// Global Variables
extern FXString homedir;
extern FXString xdgdatahome;

static FXbool openArchiveExternallyFromOwner(FXWindow* owner, const FXString& archive)
{
    FilePanel* panel = dynamic_cast<FilePanel*>(owner);
    if (!panel)
        if (FileList* list = dynamic_cast<FileList*>(owner)) panel = dynamic_cast<FilePanel*>(list->getTarget());
    if (!panel) return false;
    panel->openArchiveExternally(archive);
    return true;
}

// Clipboard
extern FXString clipboard;
FXuint clipboard_type = 0;

// Open history
extern char OpenHistory[OPEN_HIST_SIZE][MAX_COMMAND_SIZE];
extern int OpenNum;

// Filter history
extern char FilterHistory[FILTER_HIST_SIZE][MAX_PATTERN_SIZE];
extern int FilterNum;

#if defined(linux)
extern FXStringDict* fsdevices;
extern FXStringDict* mtdevices;
#endif

static void logFileOpen(const char* event, FXApp* app, const FXString& pathname, const FileAssoc* association,
                        const FXString& selectedProgram, const FXString& launchCommand, FXbool programExists)
{
    FXuint mode = app->reg().readUnsignedEntry("OPTIONS", "program_mode", PROGRAM_MODE_SYSTEM_DEFAULTS);
    FXString details;
    details.format("mode=%u file=\"%s\" original=\"%s\" association=\"%s\" selected=\"%s\" launch=\"%s\" executable_found=%s",
                   mode, pathname.text(),
            association ? association->originalCommand.text() : "",
            association ? association->command.text() : "", selectedProgram.text(),
            launchCommand.text(), programExists ? "yes" : "no");
    appLog(APP_LOG_FILE_OPERATIONS, FXString(event), details);
}


// Map
// In text mode the address bar is a permanently editable field;
// remote server addresses keep the read-only display
// Each panel may override the Preferences default with the address bar switch
static FXbool paneBreadcrumbs(FXApp* app, const FXString& panel)
{
    FXbool fallback = app->reg().readUnsignedEntry("SETTINGS", "show_pathlinker", false);
    return app->reg().readUnsignedEntry(panel.text(), "show_pathlinker", fallback);
}

static FXbool pathAlwaysEditable(FXApp* app, const FXString& panel, const FXString& directory)
{
    return !paneBreadcrumbs(app, panel) && !RemoteDirectory::isServer(directory);
}


FXDEFMAP(FilePanel) FilePanelMap[] =
{
    FXMAPFUNCS(SEL_COMMAND, FilePanel::ID_PANE_BACK, FilePanel::ID_PANE_HISTORY, FilePanel::onCmdPaneNavigation),
    FXMAPFUNCS(SEL_UPDATE, FilePanel::ID_PANE_BACK, FilePanel::ID_PANE_HISTORY, FilePanel::onUpdPaneNavigation),
    FXMAPFUNCS(SEL_COMMAND, FilePanel::ID_PANE_HISTORY_FIRST, FilePanel::ID_PANE_HISTORY_LAST, FilePanel::onCmdPaneNavigation),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_EDIT_PATH, FilePanel::onCmdEditPath),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_TOGGLE_PATH_MODE, FilePanel::onCmdTogglePathMode),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_TOGGLE_PATH_MODE, FilePanel::onUpdTogglePathMode),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_INLINE_RENAME, FilePanel::onCmdInlineRename),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_ENTER_PATH, FilePanel::onCmdEnterPath),
    FXMAPFUNC(SEL_KEYPRESS, FilePanel::ID_ENTER_PATH, FilePanel::onPathKeyPress),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, FilePanel::ID_ENTER_PATH, FilePanel::onPathPopup),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_PATH_PASTE_GO, FilePanel::onCmdPathPasteGo),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_NEW_TAB, FilePanel::onCmdTabs),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_OPEN_NEW_TAB, FilePanel::onCmdOpenNewTab),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_OPEN_NEW_TAB, FilePanel::onUpdOpenNewTab),
    FXMAPFUNCS(SEL_COMMAND, FilePanel::ID_COPY_OTHER_PANE, FilePanel::ID_LINK_OTHER_PANE, FilePanel::onCmdOtherPane),
    FXMAPFUNCS(SEL_UPDATE, FilePanel::ID_COPY_OTHER_PANE, FilePanel::ID_LINK_OTHER_PANE, FilePanel::onUpdOtherPane),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_REMOVE_ALL_TABS, FilePanel::onCmdTabs),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_CLOSE_TAB, FilePanel::onCmdTabs),
    FXMAPFUNC(SEL_CLIPBOARD_LOST, 0, FilePanel::onClipboardLost),
    FXMAPFUNC(SEL_CLIPBOARD_GAINED, 0, FilePanel::onClipboardGained),
    FXMAPFUNC(SEL_CLIPBOARD_REQUEST, 0, FilePanel::onClipboardRequest),
    FXMAPFUNC(SEL_TIMEOUT, FilePanel::ID_STOP_LIST_REFRESH_TIMER, FilePanel::onCmdStopListRefreshTimer),
#if defined(linux)
    FXMAPFUNC(SEL_TIMEOUT, FilePanel::ID_ARCHIVE_SAVE_TIMER, FilePanel::onArchiveSaveTimeout),
    FXMAPFUNC(SEL_TIMEOUT, FilePanel::ID_PACKAGE_LOOKUP_TIMER, FilePanel::onPackageLookupTimeout),
#endif
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_DIRECTORY_UP, FilePanel::onCmdDirectoryUp),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_FILTER, FilePanel::onCmdItemFilter),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_FILTER_CURRENT, FilePanel::onCmdItemFilter),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_GO_HOME, FilePanel::onCmdGoHome),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_GO_TRASH, FilePanel::onCmdGoTrash),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_TRASHBAR_RESTORE, FilePanel::onCmdTrashbarRestore),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_TRASHBAR_RESTORE, FilePanel::onUpdTrashbarRestore),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_TRASHBAR_EMPTY, FilePanel::onCmdTrashbarEmpty),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_VIEW, FilePanel::onCmdEdit),
    FXMAPFUNC(SEL_MIDDLEBUTTONPRESS, FilePanel::ID_FILELIST, FilePanel::onCmdEdit),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_EDIT, FilePanel::onCmdEdit),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_COMPARE, FilePanel::onCmdCompare),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_PROPERTIES, FilePanel::onCmdProperties),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_XTERM, FilePanel::onCmdXTerm),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_NEW_DIR, FilePanel::onCmdNewDir),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_NEW_FILE, FilePanel::onCmdNewFile),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_NEW_SYMLINK, FilePanel::onCmdNewSymlink),
    FXMAPFUNCS(SEL_UPDATE, FilePanel::ID_NEW_DIR, FilePanel::ID_NEW_SYMLINK, FilePanel::onUpdNewItem),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_ADD_BOOKMARK, FilePanel::onCmdAddBookmark),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_FILE_COPY, FilePanel::onCmdFileMan),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_FILE_CUT, FilePanel::onCmdFileMan),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_FILE_COPYTO, FilePanel::onCmdFileMan),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_FILE_MOVETO, FilePanel::onCmdFileMan),
    FXMAPFUNCS(SEL_COMMAND, FilePanel::ID_FILE_COPY_HOME, FilePanel::ID_FILE_MOVE_DESKTOP, FilePanel::onCmdFileToPlace),
    FXMAPFUNCS(SEL_UPDATE, FilePanel::ID_FILE_COPY_HOME, FilePanel::ID_FILE_MOVE_DESKTOP, FilePanel::onUpdMenu),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_FILE_RENAME, FilePanel::onCmdFileMan),
    FXMAPFUNCS(SEL_COMMAND, FilePanel::ID_CONTEXT_RENAME, FilePanel::ID_CONTEXT_BULK_RENAME, FilePanel::onCmdContextRename),
    FXMAPFUNCS(SEL_UPDATE, FilePanel::ID_CONTEXT_RENAME, FilePanel::ID_CONTEXT_BULK_RENAME, FilePanel::onUpdContextRename),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_FILE_SYMLINK, FilePanel::onCmdFileMan),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_COPY_CLIPBOARD, FilePanel::onCmdCopyCut),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_COPYNAME_CLIPBOARD, FilePanel::onCmdCopyName),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_CUT_CLIPBOARD, FilePanel::onCmdCopyCut),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_ADDCOPY_CLIPBOARD, FilePanel::onCmdCopyCut),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_ADDCUT_CLIPBOARD, FilePanel::onCmdCopyCut),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_PASTE_CLIPBOARD, FilePanel::onCmdPaste),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_FILE_TRASH, FilePanel::onCmdFileTrash),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_FILE_RESTORE, FilePanel::onCmdFileRestore),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_FILE_DELETE, FilePanel::onCmdFileDelete),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_OPEN_WITH, FilePanel::onCmdOpenWith),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_EDIT_WITH, FilePanel::onCmdOpenWith),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_OPEN, FilePanel::onCmdOpen),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_OPEN_DEFAULT_APP, FilePanel::onCmdOpenDefaultApp),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_EXECUTE, FilePanel::onCmdExecute),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_RUN_AS_ADMINISTRATOR, FilePanel::onCmdRunAsAdministrator),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_RUN_IN_TERMINAL, FilePanel::onCmdRunInTerminal),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_REFRESH, FilePanel::onCmdRefresh),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_MEDIA_DOWNLOAD, FilePanel::onCmdMediaDownload),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_MEDIA_PLAY, FilePanel::onCmdMediaPlay),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_MEDIA_PLAY_WITH, FilePanel::onCmdMediaPlayWith),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_MEDIA_COPY_ADDRESS, FilePanel::onCmdMediaCopyAddress),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_MEDIA_OPEN_WITH, FilePanel::onCmdMediaOpenWith),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_DROP_CREATE_ARCHIVE, FilePanel::onCmdCreateArchiveFromDrop),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_DROP_EXTRACT_ARCHIVE, FilePanel::onCmdExtractArchiveFromDrop),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_OPEN_AS_ARCHIVE, FilePanel::onCmdOpenAsArchive),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_EXTRACT_AS_ARCHIVE, FilePanel::onCmdExtractAsArchive),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_EDIT_ARCHIVE_COPY, FilePanel::onCmdEditArchiveCopy),
    FXMAPFUNC(SEL_CHORE, FilePanel::ID_FILELIST, FilePanel::onArchiveFailed),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_SHOW_BIG_ICONS, FilePanel::onCmdShow),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_SHOW_MINI_ICONS, FilePanel::onCmdShow),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_SHOW_DETAILS, FilePanel::onCmdShow),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_SHOW_THUMBNAILS, FilePanel::onCmdShow),
    FXMAPFUNCS(SEL_COMMAND, FilePanel::ID_ZOOM_OUT, FilePanel::ID_ZOOM_RESET, FilePanel::onCmdZoom),
    FXMAPFUNCS(SEL_UPDATE, FilePanel::ID_ZOOM_OUT, FilePanel::ID_ZOOM_RESET, FilePanel::onUpdZoom),
    FXMAPFUNCS(SEL_COMMAND, FilePanel::ID_FILE_ICON_SIZE_16, FilePanel::ID_FILE_ICON_SIZE_32,
               FilePanel::onCmdFileIconSize),
    FXMAPFUNCS(SEL_UPDATE, FilePanel::ID_FILE_ICON_SIZE_16, FilePanel::ID_FILE_ICON_SIZE_32,
               FilePanel::onUpdFileIconSize),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_TOGGLE_HIDDEN, FilePanel::onCmdToggleHidden),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_TOGGLE_THUMBNAILS, FilePanel::onCmdToggleThumbnails),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_SELECT_ALL, FilePanel::onCmdSelect),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_DESELECT_ALL, FilePanel::onCmdSelect),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_SELECT_INVERSE, FilePanel::onCmdSelect),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_ADD_TO_ARCH, FilePanel::onCmdAddToArch),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_EXTRACT, FilePanel::onCmdExtract),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_EXTRACT_TO_FOLDER, FilePanel::onCmdExtractToFolder),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_EXTRACT_HERE, FilePanel::onCmdExtractHere),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_RUN_SCRIPT, FilePanel::onCmdRunScript),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_RUN_SCRIPT, FilePanel::onUpdRunScript),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_GO_SCRIPTDIR, FilePanel::onCmdGoScriptDir),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_DIR_USAGE, FilePanel::onCmdDirUsage),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, FilePanel::ID_FILELIST, FilePanel::onCmdPopupMenu),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_POPUP_MENU, FilePanel::onCmdPopupMenu),
    FXMAPFUNC(SEL_DOUBLECLICKED, FilePanel::ID_FILELIST, FilePanel::onCmdItemDoubleClicked),
    FXMAPFUNC(SEL_DOUBLECLICKED, FilePanel::ID_KEY_RETURN, FilePanel::onCmdItemDoubleClicked),
    FXMAPFUNC(SEL_KEYPRESS, 0, FilePanel::onKeyPress),
    FXMAPFUNC(SEL_CLICKED, FilePanel::ID_FILELIST, FilePanel::onCmdItemClicked),
    FXMAPFUNC(SEL_SELECTED, FilePanel::ID_FILELIST, FilePanel::onCmdPreviewSelection),
    FXMAPFUNC(SEL_DESELECTED, FilePanel::ID_FILELIST, FilePanel::onCmdPreviewSelection),
    FXMAPFUNC(SEL_FOCUSIN, FilePanel::ID_FILELIST, FilePanel::onCmdFocus),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_STATUS, FilePanel::onUpdStatus),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_DIRECTORY_UP, FilePanel::onUpdUp),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_COPY_CLIPBOARD, FilePanel::onUpdMenu),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_CUT_CLIPBOARD, FilePanel::onUpdMenu),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_PASTE_CLIPBOARD, FilePanel::onUpdPaste),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_PROPERTIES, FilePanel::onUpdMenu),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_FILE_TRASH, FilePanel::onUpdFileTrash),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_FILE_RESTORE, FilePanel::onUpdFileRestore),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_GO_TRASH, FilePanel::onUpdGoTrash),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_FILE_DELETE, FilePanel::onUpdFileDelete),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_FILE_MOVETO, FilePanel::onUpdMenu),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_FILE_COPYTO, FilePanel::onUpdMenu),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_COMPARE, FilePanel::onUpdCompare),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_EDIT, FilePanel::onUpdOpen),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_EDIT_WITH, FilePanel::onUpdOpen),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_VIEW, FilePanel::onUpdOpen),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_OPEN, FilePanel::onUpdOpen),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_OPEN_DEFAULT_APP, FilePanel::onUpdOpen),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_EXECUTE, FilePanel::onUpdOpen),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_RUN_IN_TERMINAL, FilePanel::onUpdOpen),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_ADD_TO_ARCH, FilePanel::onUpdAddToArch),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_SHOW_BIG_ICONS, FilePanel::onUpdShow),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_SHOW_MINI_ICONS, FilePanel::onUpdShow),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_SHOW_DETAILS, FilePanel::onUpdShow),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_SHOW_THUMBNAILS, FilePanel::onUpdShow),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_TOGGLE_HIDDEN, FilePanel::onUpdToggleHidden),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_TOGGLE_THUMBNAILS, FilePanel::onUpdToggleThumbnails),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_DIR_USAGE, FilePanel::onUpdDirUsage),
#if defined(linux)
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_MOUNT, FilePanel::onCmdMount),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_UMOUNT, FilePanel::onCmdMount),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_ARCHIVE_CLOSE, FilePanel::onCmdArchiveClose),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_MOUNT, FilePanel::onUpdMount),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_UMOUNT, FilePanel::onUpdUnmount),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_PKG_QUERY, FilePanel::onCmdPkgQuery),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_PKG_INSTALL, FilePanel::onCmdPkgInstall),
    FXMAPFUNC(SEL_COMMAND, FilePanel::ID_PKG_UNINSTALL, FilePanel::onCmdPkgUninstall),
    FXMAPFUNC(SEL_UPDATE, FilePanel::ID_PKG_QUERY, FilePanel::onUpdPkgQuery),
#endif
};


// Object implementation
#if defined(linux)
// Archive formats that archivemount can open
static FXbool archiveMountable(const FXString& name)
{
    FXString ext1 = name.rafter('.', 1).lower();
    FXString ext2 = name.rafter('.', 2).lower();
    if (ext2.left(4) == "tar.")
    {
        return true;
    }
    static const char* exts[] = { "tar", "tgz", "tbz", "tbz2", "txz", "tzst", "taz", "zip", "7z", "rar", "iso",
                                  "cpio", "lzh", NULL };
    for (int i = 0; exts[i]; i++)
    {
        if (ext1 == exts[i])
        {
            return true;
        }
    }
    return false;
}


// Container format of an archive from its first bytes, or an empty string if unrecognized
static FXString archiveSignature(const FXString& path)
{
    unsigned char buf[512] = { 0 };
    int fd = open(path.text(), O_RDONLY);
    if (fd < 0)
    {
        return FXString::null;
    }
    ssize_t n = read(fd, buf, sizeof(buf));
    close(fd);
    if (n >= 3 && buf[0] == 0x1f && buf[1] == 0x8b)
    {
        return "gzip";
    }
    if (n >= 3 && memcmp(buf, "BZh", 3) == 0)
    {
        return "bzip2";
    }
    if (n >= 6 && memcmp(buf, "\xfd" "7zXZ\0", 6) == 0)
    {
        return "xz";
    }
    if (n >= 4 && memcmp(buf, "\x28\xb5\x2f\xfd", 4) == 0)
    {
        return "zstd";
    }
    if (n >= 4 && memcmp(buf, "LZIP", 4) == 0)
    {
        return "lzip";
    }
    if (n >= 2 && buf[0] == 0x1f && buf[1] == 0x9d)
    {
        return "compress";
    }
    if (n >= 3 && buf[0] == 0x5d && buf[1] == 0x00 && buf[2] == 0x00)
    {
        return "lzma";
    }
    if (n >= 263 && memcmp(buf + 257, "ustar", 5) == 0)
    {
        return "tar";
    }
    if (n >= 4 && memcmp(buf, "PK", 2) == 0)
    {
        return "zip";
    }
    return FXString::null;
}


// Look for a program in the host PATH (the portable launcher adds its own folder first)
static FXString archiveFindProgram(const char* program)
{
    const char* hostpath = getenv("SWORDFISH_HOST_PATH");
    const char* envpath = hostpath ? hostpath : getenv("PATH");
    FXString paths = envpath ? envpath : "/usr/bin:/bin";
    for (int i = 0; i < paths.contains(':') + 1; i++)
    {
        FXString file = paths.section(':', i) + "/" + program;
        if (!paths.section(':', i).empty() && xf_isreadexecutable(file) && !xf_isdirectory(file))
        {
            return file;
        }
    }
    return FXString::null;
}


// Candidate mount point folders for an archive (the script naming first, then the full-extension one)
static void archiveMountPoints(const FXString& archive, FXString& first, FXString& second)
{
    FXString ext2 = archive.rafter('.', 2).lower();
    first = archive.rbefore('.', 1) + "_archive";
    second = (ext2.left(4) == "tar.") ? archive.rbefore('.', 2) + "_archive" : first;
}


// Is this folder a mounted archive?
static FXbool archiveIsMount(const FXString& dir)
{
    FXbool found = false;
    FILE* mtab = setmntent(MTAB_PATH, "r");
    if (mtab)
    {
        struct mntent* mnt;
        while ((mnt = getmntent(mtab)))
        {
            if (strcmp(mnt->mnt_type, "fuse.archivemount") == 0 && dir == mnt->mnt_dir)
            {
                found = true;
                break;
            }
        }
        endmntent(mtab);
    }
    return found;
}


// Return the folder where this archive is currently mounted, or an empty string
static FXString archiveMountedAt(const FXString& archive)
{
    FXString first, second;
    archiveMountPoints(archive, first, second);
    if (archiveIsMount(first))
    {
        return first;
    }
    if (archiveIsMount(second))
    {
        return second;
    }
    return FXString::null;
}


// Prefix that lets host programs run without the portable bundle libraries
static FXString archiveHostEnv()
{
    if (!getenv("SWORDFISH_PORTABLE"))
    {
        return FXString::null;
    }
    const char* hostlib = getenv("SWORDFISH_HOST_LD_LIBRARY_PATH");
    if (hostlib && *hostlib)
    {
        return "env LD_LIBRARY_PATH=" + xf_quote(FXString(hostlib)) + " ";
    }
    return "env -u LD_LIBRARY_PATH ";
}


// archivemount process serving a mount folder and the archive it serves; returns 0 if not found
static pid_t archiveMountProcess(const FXString& mountpoint, FXString& archive)
{
    DIR* proc = opendir("/proc");
    if (!proc)
    {
        return 0;
    }
    pid_t found = 0;
    struct dirent* entry;
    while (!found && (entry = readdir(proc)))
    {
        if (!Ascii::isDigit(entry->d_name[0]))
        {
            continue;
        }
        FILE* fp = fopen((FXString("/proc/") + entry->d_name + "/cmdline").text(), "r");
        if (!fp)
        {
            continue;
        }
        std::vector<FXString> args;
        FXString arg;
        int c;
        while ((c = fgetc(fp)) != EOF)
        {
            if (c == 0)
            {
                args.push_back(arg);
                arg.clear();
            }
            else
            {
                arg += (FXchar)c;
            }
        }
        fclose(fp);
        if (args.size() < 3 || FXPath::name(args[0]) != "archivemount")
        {
            continue;
        }
        // Opened as: archivemount -o ... ARCHIVE MOUNTPOINT
        for (size_t i = 1; i < args.size(); i++)
        {
            if (args[i] == mountpoint && args[i - 1] != "-o")
            {
                archive = args[i - 1];
                found = (pid_t)strtol(entry->d_name, NULL, 10);
                break;
            }
        }
    }
    closedir(proc);
    return found;
}


// After archivemount saved changes, make sure the new archive is intact. Otherwise put
// the original back (archivemount keeps it as ARCHIVE.orig) and keep the rejected copy.
void FilePanel::archiveVerifySave(const FXString& archive, const struct stat& before, const FXString& signature)
{
    struct stat after;
    if (stat(archive.text(), &after) == 0 && after.st_ino == before.st_ino && after.st_size == before.st_size &&
        after.st_mtime == before.st_mtime)
    {
        return;  // Nothing was saved
    }

    FXString backup = archive + ".orig";
    struct stat orig;
    FXbool hasbackup = lstat(backup.text(), &orig) == 0 && S_ISREG(orig.st_mode) && orig.st_ino == before.st_ino &&
                       orig.st_dev == before.st_dev;

    FXString problem;
    if (stat(archive.text(), &after) != 0 || !S_ISREG(after.st_mode))
    {
        problem = _("the saved archive is missing");
    }
    else if (after.st_size == 0)
    {
        problem = _("the saved archive is empty");
    }
    else if (archiveSignature(archive) != signature)
    {
        problem = _("the archive was saved in a different format");
    }
    else
    {
        FXString tar = archiveFindProgram("tar");
        if (!tar.empty() && hasbackup)
        {
            int fds[2];
            if (pipe(fds) != 0)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't verify archive %s: %s"),
                                  archive.text(), strerror(errno));
                return;
            }
            int flags = fcntl(fds[0], F_GETFL);
            if (flags < 0 || fcntl(fds[0], F_SETFL, flags | O_NONBLOCK) < 0 ||
                fcntl(fds[0], F_SETFD, FD_CLOEXEC) < 0 || fcntl(fds[1], F_SETFD, FD_CLOEXEC) < 0)
            {
                int error = errno;
                ::close(fds[0]);
                ::close(fds[1]);
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't verify archive %s: %s"),
                                  archive.text(), strerror(error));
                return;
            }
            FXString check = xf_hostcommand(xf_quote(tar) + " -tf " + xf_quote(archive));
            FXString original = xf_hostcommand(xf_quote(tar) + " -tf " + xf_quote(backup));
            FXString command = "output=$(" + check + " 2>&1 >/dev/null); result=$?; "
                               "if [ \"$result\" -eq 0 ]; then printf S; elif " + original +
                               " >/dev/null 2>&1; then printf 'F%s' \"$output\"; else printf S; fi";
            pid_t child = fork();
            if (child < 0)
            {
                int error = errno;
                ::close(fds[0]);
                ::close(fds[1]);
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't verify archive %s: %s"),
                                  archive.text(), strerror(error));
                return;
            }
            if (!child)
            {
                ::close(fds[0]);
                if (setpgid(0, 0) != 0) _exit(127);
                if (fds[1] == STDOUT_FILENO)
                {
                    if (fcntl(fds[1], F_SETFD, 0) < 0) _exit(127);
                }
                else
                {
                    if (dup2(fds[1], STDOUT_FILENO) < 0) _exit(127);
                    ::close(fds[1]);
                }
                execl("/bin/sh", "sh", "-c", command.text(), (char*)NULL);
                _exit(127);
            }
            if (setpgid(child, child) != 0 && errno != EACCES && errno != ESRCH)
            {
                int error = errno;
                kill(child, SIGKILL);
                ::close(fds[0]);
                ::close(fds[1]);
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't verify archive %s: %s"),
                                  archive.text(), strerror(error));
                return;
            }
            ::close(fds[1]);
            ArchiveVerification verification = { archive, before, after, child, fds[0], FXString::null };
            archiveVerifications.push_back(verification);
        }
        return;
    }
    if (problem.empty())
    {
        return;
    }
    archiveVerifyProblem(archive, before, problem);
}

void FilePanel::archiveVerifyProblem(const FXString& archive, const struct stat& before, const FXString& problem)
{
    FXString backup = archive + ".orig";
    struct stat orig;
    FXbool hasbackup = lstat(backup.text(), &orig) == 0 && S_ISREG(orig.st_mode) && orig.st_ino == before.st_ino &&
                       orig.st_dev == before.st_dev;
    if (!hasbackup)
    {
        MessageBox::error(this, BOX_OK, _("Error"),
                          _("Changes to archive %s may not have been saved correctly: %s.\n\n"
                            "No backup of the original archive was found."),
                          archive.text(), problem.text());
        return;
    }

    FXString rejected = archive + ".failed";
    for (int i = 2; xf_existfile(rejected); i++)
    {
        rejected = archive + ".failed" + FXStringVal(i);
    }
    if ((xf_existfile(archive) && rename(archive.text(), rejected.text()) != 0) ||
        rename(backup.text(), archive.text()) != 0)
    {
        MessageBox::error(this, BOX_OK, _("Error"),
                          _("Changes to archive %s were not saved correctly: %s.\n\n"
                            "The original archive could not be restored automatically: %s\n"
                            "It is kept as %s."),
                          archive.text(), problem.text(), strerror(errno), backup.text());
        return;
    }
    refreshPanelsShowing(FXPath::directory(archive));
    MessageBox::error(this, BOX_OK, _("Error"),
                      _("Changes to archive %s were not saved correctly: %s.\n\n"
                        "The original archive was restored. The changed copy was kept as %s."),
                      archive.text(), problem.text(), rejected.text());
}
#endif


#if defined(linux)
// A network address typed in the address bar
struct NetworkAddress
{
    FXString scheme;
    FXString domain;
    FXString user;
    FXString password;
    FXString host;
    FXString share;
    FXString subpath;
};


static FXchar networkLastChar(const FXString& str)
{
    return str.empty() ? '\0' : str[str.length() - 1];
}


static FXString networkDecode(const FXString& str)
{
    FXString out;
    for (int i = 0; i < str.length(); i++)
    {
        if (str[i] == '%' && i + 2 < str.length() && Ascii::isHexDigit(str[i + 1]) && Ascii::isHexDigit(str[i + 2]))
        {
            out += (FXchar)((Ascii::digitValue(str[i + 1]) << 4) | Ascii::digitValue(str[i + 2]));
            i += 2;
        }
        else
        {
            out += str[i];
        }
    }
    return out;
}


static FXString networkEncode(const FXString& str, FXbool keepslash = false)
{
    const char* hex = "0123456789ABCDEF";
    FXString out;
    for (int i = 0; i < str.length(); i++)
    {
        FXuchar c = (FXuchar)str[i];
        if (Ascii::isAlphaNumeric(c) || c == '-' || c == '.' || c == '_' || c == '~' || (keepslash && c == '/'))
        {
            out += (FXchar)c;
        }
        else
        {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}


// Recognize smb://, the smb// typo, \\server\share and other GVFS schemes
static FXbool networkParseAddress(FXString text, NetworkAddress& addr)
{
    text.trim();
    FXString rest;
    if (text.left(2) == "\\\\")
    {
        addr.scheme = "smb";
        rest = text.mid(2, text.length() - 2);
        rest.substitute('\\', '/');
    }
    else
    {
        int pos = text.find("//");
        if (pos < 3)
        {
            return false;
        }
        FXString scheme = text.left(pos).lower();
        if (networkLastChar(scheme) == ':')
        {
            scheme.trunc(scheme.length() - 1);
        }
        if (scheme == "ssh")
        {
            scheme = "sftp";
        }
        if (scheme != "smb" && scheme != "sftp" && scheme != "ftp" && scheme != "ftps" &&
            scheme != "dav" && scheme != "davs" && scheme != "afp" && scheme != "nfs")
        {
            return false;
        }
        addr.scheme = scheme;
        rest = text.mid(pos + 2, text.length() - pos - 2);
    }

    FXString authority = rest.before('/');
    FXString path = rest.after('/');
    while (networkLastChar(path) == '/')
    {
        path.trunc(path.length() - 1);
    }
    if (authority.find('@') >= 0)
    {
        FXString userinfo = authority.rbefore('@');
        authority = authority.rafter('@');
        if (userinfo.find(':') >= 0)
        {
            addr.password = networkDecode(userinfo.after(':'));
            userinfo = userinfo.before(':');
        }
        if (userinfo.find(';') >= 0)
        {
            addr.domain = networkDecode(userinfo.before(';'));
            userinfo = userinfo.after(';');
        }
        addr.user = networkDecode(userinfo);
    }
    addr.host = authority;
    if (addr.scheme == "smb")
    {
        addr.share = networkDecode(path.before('/'));
        addr.subpath = networkDecode(path.after('/'));
    }
    else
    {
        addr.subpath = networkDecode(path);
    }
    return true;
}


// URI of the mount root (credentials included so GVFS doesn't ask for them on stdin)
static FXString networkMountUri(const NetworkAddress& addr, FXbool withuser)
{
    FXString uri = addr.scheme + "://";
    if (withuser && !addr.user.empty())
    {
        if (addr.scheme == "smb")
        {
            uri += networkEncode(addr.domain) + ";";
        }
        uri += networkEncode(addr.user) + "@";
    }
    uri += addr.host + "/";
    if (!addr.share.empty())
    {
        uri += networkEncode(addr.share) + "/";
    }
    return uri;
}


static FXString networkLastLine(FXString out)
{
    out.trim();
    if (out.find('\n') >= 0)
    {
        out = out.rafter('\n');
    }
    return out;
}


// Run a GVFS command with a time limit: gio keeps asking for credentials on a closed stdin,
// which would otherwise block the GUI forever
#define NETWORK_INFO_TIMEOUT  10
#define NETWORK_GUEST_TIMEOUT 10
#define NETWORK_MOUNT_TIMEOUT 20
// Run a network helper without a shell, so a credential never appears in a process
// argument (H-27). Its child is not registered with the harvester (M-043), so the
// exit status stays with xf_runargvoutput and no signal masking is needed.
static FXString networkRunArgv(const vector_FXString& argv, const FXString& input, int seconds)
{
    return xf_runargvoutput(argv, input, seconds);
}


// Local FUSE path of a mounted GVFS location, or an empty string when it isn't mounted
static FXString networkLocalPath(const FXString& gio, const NetworkAddress& addr)
{
    if (addr.scheme == "smb")
    {
        const char* runtime = getenv("XDG_RUNTIME_DIR");
        FXString base = runtime && *runtime ? FXString(runtime) : "/run/user/" + FXStringVal(getuid());
        base += "/gvfs";
        DIR* directory = opendir(base.text());
        if (directory)
        {
            FXString mounted;
            struct dirent* entry;
            while ((entry = readdir(directory)) != NULL)
            {
                FXString name = entry->d_name;
                if (name.left(10) != "smb-share:") continue;
                FXString path = base + "/" + name;
                // Decode GVFS attributes without depending on their order or the login URI.
                NetworkAddress existing;
                FXString port;
                FXString fields = name.after(':');
                while (!fields.empty())
                {
                    FXString field = fields.before(',');
                    FXString key = field.before('=');
                    FXString value = networkDecode(field.after('='));
                    if (key == "server") existing.host = value;
                    else if (key == "share") existing.share = value;
                    else if (key == "user") existing.user = value;
                    else if (key == "domain") existing.domain = value;
                    else if (key == "port") port = value;
                    if (fields.find(',') < 0) break;
                    fields = fields.after(',');
                }
                if (!port.empty() && port != "445") existing.host += ":" + port;
                if (comparecase(existing.host, addr.host) != 0 || comparecase(existing.share, addr.share) != 0)
                    continue;
                if (!addr.user.empty() && comparecase(existing.user, addr.user) != 0) continue;
                if (!addr.domain.empty() && comparecase(existing.domain, addr.domain) != 0) continue;
                if (xf_isdirectory(path))
                {
                    mounted = path;
                    break;
                }
            }
            closedir(directory);
            if (!mounted.empty()) return mounted;
        }
    }
    vector_FXString argv;
    argv.push_back("env");
    argv.push_back("LC_ALL=C");
    argv.push_back(gio);
    argv.push_back("info");
    argv.push_back("-a");
    argv.push_back("standard::name");
    argv.push_back(networkMountUri(addr, true));
    FXString out = networkRunArgv(argv, "", NETWORK_INFO_TIMEOUT);
    int pos = out.find("local path: ");
    if (pos < 0)
    {
        return FXString::null;
    }
    FXString path = out.mid(pos + 12, out.length()).before('\n');
    path.trim();
    return xf_isdirectory(path) ? path : FXString::null;
}


// Simple credentials prompt
static FXbool networkAskCredentials(FXWindow* owner, const NetworkAddress& addr, FXString& domain, FXString& user,
                                    FXString& password, FXbool& save, const FXString& error)
{
    DialogBox dialog(owner, _("Connect to Server"), DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE);
    FXVerticalFrame* contents = new FXVerticalFrame(&dialog, LAYOUT_FILL_X | LAYOUT_FILL_Y);
    FXString where = addr.scheme + "://" + addr.host + "/" + addr.share;
    new FXLabel(contents, FXString(_("Login required for ")) + where, NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    if (!error.empty())
    {
        new FXLabel(contents, error, NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    }
    FXMatrix* matrix = new FXMatrix(contents, 2, MATRIX_BY_COLUMNS | LAYOUT_FILL_X);
    FXTextField* domainfield = NULL;
    if (addr.scheme == "smb")
    {
        new FXLabel(matrix, _("Domain:"), NULL, JUSTIFY_LEFT);
        domainfield = new FXTextField(matrix, 30, NULL, 0, TEXTFIELD_NORMAL | LAYOUT_FILL_COLUMN | LAYOUT_FILL_X);
        domainfield->setText(domain);
    }
    new FXLabel(matrix, _("User name:"), NULL, JUSTIFY_LEFT);
    FXTextField* userfield = new FXTextField(matrix, 30, NULL, 0, TEXTFIELD_NORMAL | LAYOUT_FILL_COLUMN | LAYOUT_FILL_X);
    userfield->setText(user);
    new FXLabel(matrix, _("Password:"), NULL, JUSTIFY_LEFT);
    FXTextField* passfield = new FXTextField(matrix, 30, NULL, 0,
                                             TEXTFIELD_NORMAL | TEXTFIELD_PASSWD | LAYOUT_FILL_COLUMN | LAYOUT_FILL_X);
    new FXFrame(matrix, 0);
    FXCheckButton* savebtn = new FXCheckButton(matrix, _("Save password"));
    savebtn->setCheck(save);

    FXHorizontalFrame* buttons = new DialogButtonBox(contents, LAYOUT_SIDE_BOTTOM | LAYOUT_FILL_X, 0, 0, 0, 0, 10, 10, 5, 5);
    FXButton* accept = new FXButton(buttons, _("&Accept"), NULL, &dialog, DialogBox::ID_ACCEPT,
                                    FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    accept->addHotKey(KEY_Return);
    new FXButton(buttons, _("&Cancel"), NULL, &dialog, DialogBox::ID_CANCEL,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);

    dialog.create();
    if (user.empty())
    {
        userfield->setFocus();
    }
    else
    {
        passfield->setFocus();
    }
    if (!dialog.execute(PLACEMENT_OWNER))
    {
        return false;
    }
    if (domainfield)
    {
        domain = domainfield->getText();
    }
    user = userfield->getText();
    password = passfield->getText();
    save = savebtn->getCheck();
    return !user.empty();
}


#endif


// Mount a typed network address with GVFS and return its local folder.
// Returns 0 for a local path, 1 for a mounted share, 2 for a server tab, -1 on failure/cancel.
int FilePanel::resolveNetworkPath(const FXString& text, FXString& localpath, FXbool savepassword)
{
#if defined(linux)
    NetworkAddress addr;
    if (!networkParseAddress(text, addr))
    {
        return 0;
    }
    if (addr.host.empty())
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Please type a server name, for example %s://server/share"),
                          addr.scheme.text());
        return -1;
    }
    FXString gio = archiveFindProgram("gio");
    if (gio.empty())
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("gio command was not found on your system.\n\n\
Please install gio and gvfs to be able to connect to a server..."));
        return -1;
    }

    if (addr.scheme == "smb" && addr.share.empty())
    {
        openServerShares(addr.host);
        return 2;
    }
    getApp()->beginWaitCursor();

    // An unspecified login may reuse a session mount; an explicit login must match it.
    FXString mounted = networkLocalPath(gio, addr);
    if (!mounted.empty())
    {
        appLog(APP_LOG_FILE_OPERATIONS, "network-mount-reused", "path=\"" + mounted + "\"");
        getApp()->endWaitCursor();
        MessageBox::information(this, BOX_OK, _("Already mounted"),
                                _("Share is already mounted at %s\n\n"
                                  "Reusing the existing connection; it may use saved login credentials."),
                                mounted.text());
        localpath = mounted;
        if (!addr.subpath.empty()) localpath += PATHSEPSTRING + addr.subpath;
        return 1;
    }

    FXString error;
    if (mounted.empty() && addr.user.empty() && addr.password.empty())
    {
        // GVFS may also reuse credentials saved by the desktop session.
        vector_FXString argv;
        argv.push_back(gio);
        argv.push_back("mount");
        argv.push_back("-a");
        argv.push_back(networkMountUri(addr, false));
        FXString out = networkRunArgv(argv, "", NETWORK_GUEST_TIMEOUT);
        mounted = networkLocalPath(gio, addr);
        // A server that ignores an anonymous login usually ignores a guest login too
        FXbool stalled = out.find(_("The server did not respond in time.")) >= 0;
        if (mounted.empty() && addr.scheme == "smb" && !stalled)
        {
            // Some SMB servers accept an explicit guest login instead of anonymous access.
            NetworkAddress guest = addr;
            guest.domain = "WORKGROUP";
            guest.user = "guest";
            vector_FXString argv;
            argv.push_back(gio);
            argv.push_back("mount");
            argv.push_back(networkMountUri(guest, true));
            out = networkRunArgv(argv, "\n", NETWORK_GUEST_TIMEOUT);
            mounted = networkLocalPath(gio, addr);
        }
        if (mounted.empty())
        {
            error = networkLastLine(out);
        }
    }

    FXString domain = addr.domain;
    FXString user = addr.user;
    FXString password = addr.password;
    FXbool save = savepassword;
    if (mounted.empty() && password.empty() && !user.empty() && addr.scheme == "smb")
    {
        // Password saved by Connect to Server
        FXString secret = archiveFindProgram("secret-tool");
        if (!secret.empty())
        {
            vector_FXString argv;
            argv.push_back(secret);
            argv.push_back("search");
            argv.push_back("sharetype");
            argv.push_back("smb");
            argv.push_back("server");
            argv.push_back(addr.host);
            argv.push_back("share");
            argv.push_back(addr.share);
            argv.push_back("user");
            argv.push_back(user);
            FXString out = networkRunArgv(argv, "", NETWORK_INFO_TIMEOUT);
            int pos = out.find("secret = ");
            if (pos >= 0)
            {
                password = out.mid(pos + 9, out.length()).before('\n');
                if (domain.empty() && out.find("attribute.domain = ") >= 0)
                {
                    domain = out.mid(out.find("attribute.domain = ") + 19, out.length()).before('\n');
                }
            }
        }
    }

    for (int attempt = 0; mounted.empty(); attempt++)
    {
        NetworkAddress login = addr;
        login.user = user;
        login.domain = domain;
        mounted = networkLocalPath(gio, login);
        if (!mounted.empty()) break;
        if (password.empty() || attempt > 0)
        {
            getApp()->endWaitCursor();
            if (!networkAskCredentials(this, addr, domain, user, password, save, error))
            {
                return -1;
            }
            getApp()->beginWaitCursor();
        }
        // Another application or a session credential agent may have completed a mount
        // while the login dialog was open. Do not start a second login in that case.
        login.user = user;
        login.domain = domain;
        mounted = networkLocalPath(gio, login);
        if (!mounted.empty()) break;
        if (addr.scheme == "smb" && domain.empty())
        {
            // Avoid an extra stdin prompt before the password.
            login.domain = "WORKGROUP";
        }
        vector_FXString argv;
        argv.push_back(gio);
        argv.push_back("mount");
        argv.push_back(networkMountUri(login, true));
        FXString out = networkRunArgv(argv, password + "\n", NETWORK_MOUNT_TIMEOUT);
        mounted = networkLocalPath(gio, login);
        if (mounted.empty())
        {
            error = networkLastLine(out);
            if (error.empty())
            {
                error = _("Connection failed, please check your parameters...");
            }
            appLog(APP_LOG_ERRORS, "network-mount-failed",
                   "uri=\"" + networkMountUri(addr, false) + "\" error=\"" + error + "\"");
        }
        else if (save && addr.scheme == "smb")
        {
            FXString secret = archiveFindProgram("secret-tool");
            if (!secret.empty())
            {
                vector_FXString argv;
                argv.push_back(secret);
                argv.push_back("store");
                argv.push_back("--label=SMB Share");
                argv.push_back("sharetype");
                argv.push_back("smb");
                argv.push_back("server");
                argv.push_back(addr.host);
                argv.push_back("share");
                argv.push_back(addr.share);
                argv.push_back("domain");
                argv.push_back(domain);
                argv.push_back("user");
                argv.push_back(user);
                networkRunArgv(argv, password, NETWORK_INFO_TIMEOUT);
            }
        }
    }
    getApp()->endWaitCursor();

    localpath = mounted;
    if (!addr.subpath.empty())
    {
        localpath += PATHSEPSTRING + addr.subpath;
    }
    appLog(APP_LOG_FILE_OPERATIONS, "network-mounted",
           "uri=\"" + networkMountUri(addr, false) + "\" path=\"" + localpath + "\"");
    return 1;
#else
    return 0;
#endif
}


FXIMPLEMENT(FilePanel, FXVerticalFrame, FilePanelMap, ARRAYNUMBER(FilePanelMap))


// Construct
FilePanel::FilePanel(FXWindow* owner, const char* nm, FXComposite* p, DirPanel* dp, FXuint* ic, FXuint nc,
                     FXuint name_size, FXuint size_size, FXuint type_size, FXuint ext_size, FXuint date_size,
                     FXuint user_size, FXuint group_size, FXuint perms_size, FXuint link_size, FXuint deldate_size,
                     FXuint origpath_size, FXbool showthumbs, FXColor listbackcolor, FXColor listforecolor,
                     FXColor attentioncolor, FXbool smoothscroll, FXuint opts, int x, int y, int w, int h) :
    FXVerticalFrame(p, opts, x, y, w, h, 0, 0, 0, 0)
{
    ArchiveDirectory::setExternalArchiveOpener(openArchiveExternallyFromOwner);
    setFrameStyle(FRAME_LINE);
    nbCols = nc;
    name = nm;
    dirpanel = dp;
    attenclr = attentioncolor;

    // Global container
    FXVerticalFrame* cont = new FXVerticalFrame(this, LAYOUT_FILL_Y | LAYOUT_FILL_X | FRAME_NONE,
                                                0, 0, 0, 0, 0, 0, 0, 0, 0, 1);

    // Accent strip showing at a glance which panel is active
    activebar = new FXFrame(cont, LAYOUT_FILL_X | LAYOUT_FIX_HEIGHT | FRAME_NONE, 0, 0, 0, 4);

    // Container for the path linker
    FXHorizontalFrame* pathframe = new FXHorizontalFrame(cont, LAYOUT_LEFT | JUSTIFY_LEFT | LAYOUT_FILL_X | FRAME_LINE,
                                                         0, 0, 0, 0, 2, 2, 2, 2);
    addressbar = pathframe;

    tabbar = new FXHorizontalFrame(cont, FRAME_NONE | LAYOUT_FILL_X, 0, 0, 0, 0, 0, 0, 0, 0);
    FXScrollWindow* tabscroll = new FXScrollWindow(tabbar, LAYOUT_FILL_X | LAYOUT_FIX_HEIGHT | HSCROLLER_NEVER | VSCROLLER_NEVER);
    tabscroll->setHeight(getApp()->getNormalFont()->getFontHeight() + 12 +
                         tabscroll->horizontalScrollBar()->getDefaultHeight());
    tabbuttons = new TabButtons(tabscroll, this, dirpanel, FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y);

    // File list

    // Smooth scrolling
    FXuint options;
    if (smoothscroll)
    {
        options = LAYOUT_FILL_X | LAYOUT_FILL_Y | ICONLIST_MINI_ICONS;
    }
    else
    {
        options = LAYOUT_FILL_X | LAYOUT_FILL_Y | ICONLIST_MINI_ICONS | SCROLLERS_DONT_TRACK;
    }

    FXVerticalFrame* cont2 = new FXVerticalFrame(cont, LAYOUT_FILL_Y | LAYOUT_FILL_X | FRAME_NONE,
                                                 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);

    // Trash bar (like Caja/Nautilus), shown only while this panel displays the trash can
    trashbar = new FXHorizontalFrame(cont2, LAYOUT_FILL_X | FRAME_NONE, 0, 0, 0, 0, 6, 4, 3, 3);
    new FXLabel(trashbar, _("Trash"), NULL, JUSTIFY_LEFT | LAYOUT_LEFT | LAYOUT_CENTER_Y);
    new FXButton(trashbar, _("Empty Trash") + TAB + _("Permanently delete all items in the trash can"),
                 NULL, this, ID_TRASHBAR_EMPTY,
                 BUTTON_NORMAL | FRAME_RAISED | FRAME_THICK | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 8, 8, 2, 2);
    new FXButton(trashbar, _("Restore Selected Items") + TAB + _("Restore the selected items to their original location"),
                 NULL, this, ID_TRASHBAR_RESTORE,
                 BUTTON_NORMAL | FRAME_RAISED | FRAME_THICK | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 8, 8, 2, 2);
    trashbar->hide();

    list = new FileList(owner, cont2, ic, nc, this, ID_FILELIST, showthumbs, deldate_size, origpath_size,
                        options);
    list->setInlineEditTarget(this, ID_INLINE_RENAME);
    list->setArchiveFolders(true);

    // Set list headers size
    for (FXuint i = 0; i < nbCols; i++)
    {
        FXuint size = 0;

        FXuint id = list->getHeaderId(i);

        switch (id)
        {
        case FileList::ID_COL_NAME:
            size = name_size;
            break;

        case FileList::ID_COL_SIZE:
            size = size_size;
            break;

        case FileList::ID_COL_TYPE:
            size = type_size;
            break;

        case FileList::ID_COL_EXT:
            size = ext_size;
            break;

        case FileList::ID_COL_DATE:
            size = date_size;
            break;

        case FileList::ID_COL_USER:
            size = user_size;
            break;

        case FileList::ID_COL_GROUP:
            size = group_size;
            break;

        case FileList::ID_COL_PERMS:
            size = perms_size;
            break;

        case FileList::ID_COL_LINK:
            size = link_size;
            break;
        }

        list->setHeaderSize(i, size);
    }

    list->setTextColor(listforecolor);
    list->setBackColor(listbackcolor);

    // Visually indicate if the panel is active
    activeicon = new FXButton(pathframe, "", minigraybuttonicon, this, FilePanel::ID_FILELIST, BUTTON_TOOLBAR |
                              JUSTIFY_LEFT | LAYOUT_LEFT);

    new FXButton(pathframe, TAB + _("Go to Previous Folder"), minidirbackicon, this, ID_PANE_BACK,
                 BUTTON_TOOLBAR | LAYOUT_CENTER_Y);
    xf_historybutton(pathframe, this, ID_PANE_HISTORY, _("Folder History"));
    new FXButton(pathframe, TAB + _("Go to Next Folder"), minidirforwardicon, this, ID_PANE_FORWARD,
                 BUTTON_TOOLBAR | LAYOUT_CENTER_Y);
    new FXButton(pathframe, TAB + _("Go to Parent Folder"), minidirupicon, this, ID_PANE_UP,
                 BUTTON_TOOLBAR | LAYOUT_CENTER_Y);
    new FXVerticalSeparator(pathframe, SEPARATOR_GROOVE | LAYOUT_FILL_Y);
    new FXButton(pathframe, TAB + _("Switch to Breadcrumbs"), miniediticon, this, ID_TOGGLE_PATH_MODE,
                 BUTTON_NORMAL | FRAME_RAISED | LAYOUT_CENTER_Y);

    // Path text
    pathtext = new TextLabel(pathframe, 0, this, ID_FILELIST, LAYOUT_FILL_X | LAYOUT_FILL_Y);
    pathtext->setBackColor(getApp()->getBaseColor());

    // Path linker
    pathlink = new PathLinker(pathframe, list, dirpanel->getList(), JUSTIFY_LEFT | LAYOUT_LEFT | LAYOUT_FILL_X);
    pathlink->setEditTarget(this, ID_EDIT_PATH);
    pathedit = new FXTextField(pathframe, 1, this, ID_ENTER_PATH,
                               TEXTFIELD_ENTER_ONLY | FRAME_SUNKEN | FRAME_THICK | LAYOUT_FILL_X | LAYOUT_CENTER_Y);
    pathedit->hide();
    new FXVerticalSeparator(pathframe, SEPARATOR_GROOVE | LAYOUT_FILL_Y);
    new FXButton(pathframe, TAB + _("Go to Home Folder"), minihomeicon, this, ID_PANE_HOME,
                 BUTTON_TOOLBAR | LAYOUT_CENTER_Y);
    new FXButton(pathframe, TAB + _("Root Folder"), miniharddriveicon, this, ID_PANE_ROOT,
                 BUTTON_TOOLBAR | LAYOUT_CENTER_Y);
    new FXButton(pathframe, TAB + _("Desktop"), minidesktopicon, this, ID_PANE_DESKTOP,
                 BUTTON_TOOLBAR | LAYOUT_CENTER_Y);

    // Status bar
    statusbar = new FXHorizontalFrame(cont, LAYOUT_LEFT | JUSTIFY_LEFT | LAYOUT_FILL_X | FRAME_NONE, 0, 0, 0, 0, 3, 3,
                                      3, 3);

    statusbar->setTarget(this);
    statusbar->setSelector(FXSEL(SEL_UPDATE, FilePanel::ID_STATUS));

    FXString key = getApp()->reg().readStringEntry("KEYBINDINGS", "hidden_files", "Ctrl-F6");
    new FXToggleButton(statusbar, TAB + _("Show Hidden Files") + PARS(key), TAB + _("Hide Hidden Files") + PARS(key),
                       minishowhiddenicon, minihidehiddenicon, this->list,
                       FileList::ID_TOGGLE_HIDDEN, TOGGLEBUTTON_TOOLBAR | LAYOUT_LEFT | ICON_BEFORE_TEXT | FRAME_NONE);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "thumbnails", "Ctrl-F7");
    new FXToggleButton(statusbar, TAB + _("Show Thumbnails") + PARS(key), TAB + _("Hide Thumbnails") + PARS(key),
                       minishowthumbicon, minihidethumbicon, this->list,
                       FileList::ID_TOGGLE_THUMBNAILS,
                       TOGGLEBUTTON_TOOLBAR | LAYOUT_LEFT | ICON_BEFORE_TEXT | FRAME_NONE);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "filter", "Ctrl-D");
    new FXButton(statusbar, TAB + _("Filter") + PARS(key), minifiltericon, this,
                 FilePanel::ID_FILTER, BUTTON_TOOLBAR | LAYOUT_LEFT | ICON_BEFORE_TEXT | FRAME_NONE);

    FXHorizontalFrame* hframe = new FXHorizontalFrame(statusbar, LAYOUT_LEFT | JUSTIFY_LEFT | LAYOUT_FILL_X | FRAME_NONE,
                                                      0, 0, 0, 0, 0, 0, 0, 0);
    filterlabel = new FXLabel(hframe, "", NULL, JUSTIFY_LEFT | LAYOUT_LEFT);
    closefilter = new FXButton(hframe, TAB + _("Close Filter"), miniclosefiltericon, this->list,
                               FileList::ID_CLOSE_FILTER,
                               JUSTIFY_LEFT | LAYOUT_LEFT | BUTTON_TOOLBAR | ICON_BEFORE_TEXT | FRAME_NONE);

    statuslabel = new FXLabel(hframe, _("Status"), NULL, JUSTIFY_LEFT | LAYOUT_LEFT);

    freelabel = new FXLabel(statusbar, "", NULL, JUSTIFY_RIGHT | LAYOUT_RIGHT | LAYOUT_CENTER_Y);

    corner = new FXDragCorner(statusbar);

    // Panel separator
    panelsep = new FXHorizontalSeparator(cont, SEPARATOR_GROOVE | LAYOUT_FILL_X);

    // Initializations
    selmult = false;
    current = NULL;

    // Single click navigation
    single_click = getApp()->reg().readUnsignedEntry("SETTINGS", "single_click", SINGLE_CLICK_NONE);
    if (single_click == SINGLE_CLICK_DIR_FILE)
    {
        list->setDefaultCursor(getApp()->getDefaultCursor(DEF_HAND_CURSOR));
    }

    // Home and trahscan locations
    trashlocation = xf_trashdatahome() + PATHSEPSTRING TRASHPATH;
    trashfileslocation = xf_trashdatahome() + PATHSEPSTRING TRASHFILESPATH;
    trashinfolocation = xf_trashdatahome() + PATHSEPSTRING TRASHINFOPATH;

    // Start location (we return to the start location after each chdir)
    startlocation = FXSystem::getCurrentDirectory();

    // Initialize clipboard flags
    clipboard_locked = false;
    fromPaste = false;

    // Initialize control flag for right click popup menu
    ctrl = false;

    // Initialize the Shift-F10 flag
    shiftf10 = false;

    // Initialize the active panel flag
    isactive = false;

    // Default programs identifiers
    progs["<txtviewer>"] = TXTVIEWER;
    progs["<txteditor>"] = TXTEDITOR;
    progs["<imgviewer>"] = IMGVIEWER;
    progs["<imgeditor>"] = IMGEDITOR;
    progs["<pdfviewer>"] = PDFVIEWER;
    progs["<audioplayer>"] = AUDIOPLAYER;
    progs["<videoplayer>"] = VIDEOPLAYER;
    progs["<archiver>"] = ARCHIVER;

    // Shade the address, tab and status bars so they are distinct from the file list
    xf_shadebar(addressbar, xf_barcolor(getApp(), 1));
    xf_shadebar(tabbar, xf_barcolor(getApp(), 2));
    xf_shadebar(statusbar, xf_barcolor(getApp(), 1));
    xf_shadebar(trashbar, xf_barcolor(getApp(), 2));
}


// Create X window
void FilePanel::create()
{
    // Register standard uri-list type
    urilistType = getApp()->registerDragType("text/uri-list");

    // Register special uri-list type used for Gnome, XFCE and Xfe
    xfelistType = getApp()->registerDragType("x-special/gnome-copied-files");

    // Register special uri-list type used for KDE
    kdelistType = getApp()->registerDragType("application/x-kde-cutselection");

    // Register standard UTF-8 text type used for file dialogs
    utf8Type = getApp()->registerDragType("UTF8_STRING");

    // Display the path linker, the editable path or the read-only path
    FXbool show_pathlink = paneBreadcrumbs(getApp(), name);
    if (pathAlwaysEditable(getApp(), name, list->getDirectory()))
    {
        pathtext->hide();
        pathlink->hide();
        pathedit->show();
    }
    else if (show_pathlink)
    {
        pathtext->hide();
        pathlink->show();
    }
    else
    {
        pathtext->show();
        pathlink->hide();
    }

    FXVerticalFrame::create();
}


// Destructor
FilePanel::~FilePanel()
{
#if defined(linux)
    getApp()->removeTimeout(this, ID_ARCHIVE_SAVE_TIMER);
    for (const ArchiveVerification& verification : archiveVerifications)
    {
        stopChildGroup(verification.process, "archive-verification-stop-failed");
        ::close(verification.fd);
    }
    getApp()->removeTimeout(this, ID_PACKAGE_LOOKUP_TIMER);
    for (const PackageLookup& lookup : packageLookups)
    {
        stopChildGroup(lookup.process, "package-lookup-stop-failed");
        ::close(lookup.fd);
    }
#endif
    delete tabbuttons;
    delete list;
    delete statuslabel;
    delete filterlabel;
    delete closefilter;
    delete statusbar;
    delete panelsep;
    delete pathlink;
    delete newfiledialog;
    delete newlinkdialog;
    delete newdirdialog;
    delete opendialog;
    delete archdialog;
    delete filterdialog;
    delete comparedialog;
    delete addbookmarkdialog;
    delete operationdialogsingle;
    delete operationdialogrename;
    delete operationdialogmultiple;
    delete pathtext;
}


// Make panel active
void FilePanel::setActive()
{
    // Set active icon
    activeicon->setIcon(minigreenbuttonicon);
    activeicon->setTipText(_("Panel is active"));
    activebar->setBackColor(getApp()->getSelbackColor());

    pathlink->focus();
    current = this;

    // Make dirpanel point on the current directory,
    // but only if Filepanel and Dirpanel directories are different
    if (dirpanel->getDirectory() != current->list->getDirectory())
    {
        dirpanel->setDirectory(current->list->getDirectory(), true);
    }

    // Make dirpanel inactive
    dirpanel->setInactive();

    next->setInactive();
    list->setPanelActive(true);
    list->setFocus();

    isactive = true;
    onCmdPreviewSelection(NULL, 0, NULL);
}


// Make panel inactive
void FilePanel::setInactive(FXbool force)
{
    // Set active icon
    activeicon->setIcon(minigraybuttonicon);
    activeicon->setTipText(_("Activate panel"));
    activebar->setBackColor(activebar->getParent()->getBackColor());
    list->setPanelActive(false);

    // By default we set the panel inactive
    if (force)
    {
        current = next;
        list->handle(this, FXSEL(SEL_COMMAND, FileList::ID_DESELECT_ALL), NULL);

        isactive = false;
    }
}


// Make panel focus (i.e. active) when clicked
long FilePanel::onCmdFocus(FXObject* sender, FXSelector sel, void* ptr)
{
    setActive();
    return 1;
}


// Set Pointer to Another FilePanel
void FilePanel::Next(FilePanel* nxt)
{
    next = nxt;
}


// Show or hide drag corner
void FilePanel::showCorner(FXbool show)
{
    if (show)
    {
        corner->show();
    }
    else
    {
        corner->hide();
    }
}


// Show or hide active icon
void FilePanel::showActiveIcon(FXbool show)
{
    if (show)
    {
        activeicon->show();
        activebar->show();
    }
    else
    {
        activeicon->hide();
        activebar->hide();
    }
}


// Keep the current item visible after changing directory (home, up or double click)
void FilePanel::updateLocation()
{
    // Make current directory visible to avoid scrolling again
    list->makeItemVisible(list->getCurrentItem());
}


// We now really do have the clipboard, keep clipboard content
long FilePanel::onClipboardGained(FXObject* sender, FXSelector sel, void* ptr)
{
    FXVerticalFrame::onClipboardGained(sender, sel, ptr);
    return 1;
}


// We lost the clipboard
long FilePanel::onClipboardLost(FXObject* sender, FXSelector sel, void* ptr)
{
    FXVerticalFrame::onClipboardLost(sender, sel, ptr);

    // An external owner now holds the clipboard; forget the internal operation
    // so a stale Copy Path state cannot keep Paste disabled (M-025).
    clipboard_type = NO_CLIPBOARD;

    return 1;
}


// Somebody wants our clipboard content
long FilePanel::onClipboardRequest(FXObject* sender, FXSelector sel, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    FXuchar* data;
    FXuint len;

    // Perhaps the target wants to supply its own data for the clipboard
    if (FXVerticalFrame::onClipboardRequest(sender, sel, ptr))
    {
        return 1;
    }
    if (clipboard_type == COPYNAME_CLIPBOARD)
    {
        if (event->target != utf8Type) return 0;
        len = clipboard.length();
        FXMEMDUP(&data, clipboard.text(), FXuchar, len);
        setDNDData(FROM_CLIPBOARD, event->target, data, len);
        return 1;
    }

    // Clipboard target is xfelistType (Xfe, Gnome or XFCE)
    if (event->target == xfelistType)
    {
        // Serialize into a local buffer with the "copy\n"/"cut\n" header so the
        // stored list is never modified for the other formats (M-021, M-046)
        FXString payload = xf_clipboardlist(clipboard, clipboard_type == CUT_CLIPBOARD);
        if (!payload.empty())
        {
            len = payload.length();
            FXMEMDUP(&data, payload.text(), FXuchar, len);
            setDNDData(FROM_CLIPBOARD, event->target, data, len);

            // Return because xfelistType is not compatible with other types
            return 1;
        }
    }

    // Clipboard target is kdelisType (KDE)
    if (event->target == kdelistType)
    {
        // The only data to be passed in this case is "0" for copy and "1" for cut
        // The uri data are passed using the standard uri-list type
        FXString flag = (clipboard_type == CUT_CLIPBOARD) ? "1" : "0";
        FXMEMDUP(&data, flag.text(), FXuchar, 1);
        setDNDData(FROM_CLIPBOARD, event->target, data, 1);
        return 1;
    }

    // Clipboard target is urilistType (KDE apps ; non Gnome, non XFCE and non Xfe apps)
    if (event->target == urilistType)
    {
        if (!clipboard.empty())
        {
            len = clipboard.length();
            FXMEMDUP(&data, clipboard.text(), FXuchar, len);
            setDNDData(FROM_CLIPBOARD, event->target, data, len);

            return 1;
        }
    }

    // Clipboard target is utf8Type (to paste file pathes as text to other applications)
    if (event->target == utf8Type)
    {
        if (!clipboard.empty())
        {
            int beg = 0, end = 0;
            FXString str = "";
            FXString pathname, url;

            // Clipboard don't contain 'copy\n' or 'cut\n' as first line
            if ((clipboard.find("copy\n") < 0) && (clipboard.find("cut\n") < 0))
            {
                // Remove the 'file:' prefix for each file path
                while (1)
                {
                    end = clipboard.find('\n', end);
                    if (end < 0) // Last line
                    {
                        end = clipboard.length();
                        url = clipboard.mid(beg, end - beg + 1);
                        pathname = FXURL::decode(FXURL::fileFromURL(url));
                        str += pathname;
                        break;
                    }
                    url = clipboard.mid(beg, end - beg + 1);
                    pathname = FXURL::decode(FXURL::fileFromURL(url));
                    str += pathname;
                    end++;
                    beg = end;
                }
            }
            // Clipboard contains 'copy\n' or 'cut\n' as first line, thus skip it
            else
            {
                // Start after the 'copy\n' or 'cut\n' prefix
                end = clipboard.find('\n', 0);
                end++;
                beg = end;

                // Remove the 'file:' prefix for each file path
                while (1)
                {
                    end = clipboard.find('\n', end);
                    if (end < 0) // Last line
                    {
                        end = clipboard.length();
                        url = clipboard.mid(beg, end - beg + 1);
                        pathname = FXURL::decode(FXURL::fileFromURL(url));
                        str += pathname;
                        break;
                    }
                    url = clipboard.mid(beg, end - beg + 1);
                    pathname = FXURL::decode(FXURL::fileFromURL(url));
                    str += pathname;
                    end++;
                    beg = end;
                }
            }

            if (!str.empty())
            {
                len = str.length();
                FXMEMDUP(&data, str.text(), FXuchar, len);
                setDNDData(FROM_CLIPBOARD, event->target, data, len);

                return 1;
            }
        }
    }
    return 0;
}


// Copy or cut to clipboard (and add copy / add cut)
long FilePanel::onCmdCopyCut(FXObject*, FXSelector sel, void*)
{
    FileList* l = current->targetList();
    if (requiresMountedShare()) return 1;
    if (((FXSELID(sel) == ID_CUT_CLIPBOARD) || (FXSELID(sel) == ID_ADDCUT_CLIPBOARD)) && rejectInArchive()) return 1;

    // Clear clipboard if normal copy or cut
    if ((FXSELID(sel) == ID_COPY_CLIPBOARD) || (FXSELID(sel) == ID_CUT_CLIPBOARD))
    {
        clipboard.clear();
    }
    // Add an '\n' at the end if addcopy or addcut
    else
    {
        clipboard += '\n';
    }

    // The operation to establish, computed from the state before this call. Adding to an
    // established operation must not silently turn an earlier Copy into a destructive Move
    // (S17-014 / M-049), so an additive request keeps the previous type.
    const FXbool additive = (FXSELID(sel) == ID_ADDCUT_CLIPBOARD) || (FXSELID(sel) == ID_ADDCOPY_CLIPBOARD);
    const FXbool cut = (FXSELID(sel) == ID_CUT_CLIPBOARD) || (FXSELID(sel) == ID_ADDCUT_CLIPBOARD);
    const FXbool keepPrevious = additive && clipboard_type != NO_CLIPBOARD && clipboard_type != COPYNAME_CLIPBOARD;

    // Items number in the file list
    int num = l->getNumSelectedItems();

    if (num == 0)
    {
        return 0;
    }
    // If exist selected files, use them
    else if (num >= 1)
    {
        // Possibly deselect the '..' directory
        deselectParentItem(l);

        // Construct the uri list of files and fill the clipboard with it
        for (int u = 0; u < l->getNumItems(); u++)
        {
            if (l->isItemSelected(u))
            {
                clipboard += ::xf_filetouri(l->getItemPathname(u)) + "\n";
            }
        }
    }

    // Remove the last \n of the list, for compatibility with some file managers (e.g. nautilus, nemo)
    clipboard.erase(clipboard.length() - 1);

    // Acquire the clipboard. acquireClipboard() first calls onClipboardLost() on the window
    // that currently owns the clipboard - this same panel on a second copy - and that handler
    // clears the type (M-025), so set the type only after the call (T-05).
    FXDragType types[4];
    types[0] = xfelistType;
    types[1] = kdelistType;
    types[2] = urilistType;
    types[3] = utf8Type;
    if (acquireClipboard(types, 4))
    {
        if (!keepPrevious) clipboard_type = cut ? CUT_CLIPBOARD : COPY_CLIPBOARD;
        return 0;
    }

    return 1;
}


// Copy full paths as text, not file-transfer clipboard data.
long FilePanel::onCmdCopyName(FXObject*, FXSelector sel, void*)
{
    FileList* l = current->targetList();
    // Clear the clipboard; the type is set only after the clipboard is acquired (T-05)
    clipboard.clear();

    // Items number in the file list
    int num = l->getNumSelectedItems();

    if (num == 0)
    {
        return 0;
    }
    // If exist selected files, use them
    else if (num >= 1)
    {
        // Possibly deselect the '..' directory
        deselectParentItem(l);

        // Construct the uri list of files and fill the clipboard with it
        for (int u = 0; u < l->getNumItems(); u++)
        {
            if (l->isItemSelected(u))
            {
                clipboard += l->getItemPathname(u) + "\n";
            }
        }
    }

    // Remove the last \n of the list
    if (clipboard.empty()) return 0;
    clipboard.erase(clipboard.length() - 1);

    // Acquire the clipboard. acquireClipboard() first calls onClipboardLost() on the window
    // that currently owns the clipboard - this same panel on a second copy - and that handler
    // clears the type (M-025), so set the type only after the call (T-05).
    FXDragType types[] = {utf8Type};
    if (acquireClipboard(types, 1))
    {
        clipboard_type = COPYNAME_CLIPBOARD;
        return 0;
    }

    return 1;
}


// Paste file(s) from clipboard
long FilePanel::onCmdPaste(FXObject*, FXSelector sel, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive(false)) return 1;
    FXuchar* data;
    FXuint len;
    int beg, end, pos;
    FXString url;
    int num = 0;
    FXbool from_kde = false;
    TransferSelection selection;
    selection.directory = current->list->getDirectory();

    // If source is xfelistType (Gnome, XFCE, or Xfe app)
    if (getDNDData(FROM_CLIPBOARD, xfelistType, data, len))
    {
        FXRESIZE(&data, FXuchar, len + 1);
        data[len] = '\0';

        clipboard = (char*)data;

        // Resolve the operation from this payload only. A missing or invalid
        // header must not inherit the previous Cut/Copy state (H-11).
        FXuint operation = COPY_CLIPBOARD;

        // Loop over clipboard items
        for (beg = 0; beg < clipboard.length(); beg = end + 1)
        {
            if ((end = clipboard.find("\n", beg)) < 0)
            {
                end = clipboard.length();
            }

            // Obtain item url
            url = clipboard.mid(beg, end - beg);

            // Possibly remove the trailing '\r' if any
            if ((pos = url.rfind('\r')) > 0)
            {
                url.erase(pos);
            }

            // Process first item
            if (num == 0)
            {
                // First item should be "copy" or "cut"
                if (url == "copy")
                {
                    operation = COPY_CLIPBOARD;
                    num++;
                }
                else if (url == "cut")
                {
                    operation = CUT_CLIPBOARD;
                    num++;
                }
                // If first item is not "copy" nor "cut", process it as a normal url
                // and safely default to a copy operation
                else
                {
                    selection.sources.push_back(FXURL::decode(FXURL::fileFromURL(url)));

                    // Add one more because the first line "copy" or "cut" was not present
                    num += 2;
                }
            }
            // Process other items
            else
            {
                selection.sources.push_back(FXURL::decode(FXURL::fileFromURL(url)));
                num++;
            }
        }

        // Copy or cut operation resolved from the parsed payload
        clipboard_type = operation;
        switch (operation)
        {
        case COPY_CLIPBOARD:
            sel = FXSEL(SEL_COMMAND, FilePanel::ID_FILE_COPY);
            break;

        case CUT_CLIPBOARD:
            sel = FXSEL(SEL_COMMAND, FilePanel::ID_FILE_CUT);
            break;
        }
        fromPaste = true;
        long result = handle(this, sel, &selection);
        if (result && operation == CUT_CLIPBOARD) clipboard.clear();

        // Free data pointer
        FXFREE(&data);

        // Return here because xfelistType is not compatible with other types
        return 1;
    }

    // If source type is kdelistType (KDE)
    if (getDNDData(FROM_CLIPBOARD, kdelistType, data, len))
    {
        from_kde = true;

        FXRESIZE(&data, FXuchar, len + 1);
        data[len] = '\0';
        clipboard = (char*)data;

        // Obtain clipboard type (copy or cut)
        if (clipboard == "1")
        {
            clipboard_type = CUT_CLIPBOARD;
        }
        else
        {
            clipboard_type = COPY_CLIPBOARD;
        }

        FXFREE(&data);
    }

    // If source type is urilistType (KDE apps ; non Gnome, non XFCE and non Xfe apps)
    if (getDNDData(FROM_CLIPBOARD, urilistType, data, len))
    {
        // For non KDE apps, set action to copy
        if (!from_kde)
        {
            clipboard_type = COPY_CLIPBOARD;
        }

        FXRESIZE(&data, FXuchar, len + 1);
        data[len] = '\0';
        clipboard = (char*)data;

        // Loop over clipboard items
        for (beg = 0; beg < clipboard.length(); beg = end + 1)
        {
            if ((end = clipboard.find("\n", beg)) < 0)
            {
                end = clipboard.length();
            }

            // Obtain item url
            url = clipboard.mid(beg, end - beg);

            // Possibly remove the trailing '\r' if any
            if ((pos = url.rfind('\r')) > 0)
            {
                url.erase(pos);
            }

            selection.sources.push_back(FXURL::decode(FXURL::fileFromURL(url)));
            num++;
        }

        // Copy or cut operation depending on the clipboard type
        switch (clipboard_type)
        {
        case COPY_CLIPBOARD:
            sel = FXSEL(SEL_COMMAND, FilePanel::ID_FILE_COPY);
            break;

        case CUT_CLIPBOARD:
            sel = FXSEL(SEL_COMMAND, FilePanel::ID_FILE_CUT);
            break;
        }
        fromPaste = true;
        long result = handle(this, sel, &selection);
        if (result && clipboard_type == CUT_CLIPBOARD) clipboard.clear();

        FXFREE(&data);
        return 1;
    }

    // If source type is utf8Type (simple text)
    if (getDNDData(FROM_CLIPBOARD, utf8Type, data, len))
    {
        FXRESIZE(&data, FXuchar, len + 1);
        data[len] = '\0';
        clipboard = (char*)data;

        // Loop over clipboard items
        FXString filepath;
        for (beg = 0; beg < clipboard.length(); beg = end + 1)
        {
            if ((end = clipboard.find("\n", beg)) < 0)
            {
                end = clipboard.length();
            }

            // Obtain item file path
            filepath = clipboard.mid(beg, end - beg);

            // Possibly remove the trailing '\r' if any
            if ((pos = filepath.rfind('\r')) > 0)
            {
                filepath.erase(pos);
            }

            selection.sources.push_back(filepath);
            num++;
        }

        // Copy
        sel = FXSEL(SEL_COMMAND, FilePanel::ID_FILE_COPY);
        fromPaste = true;
        handle(this, sel, &selection);

        FXFREE(&data);
        return 1;
    }

    return 0;
}


// Run a file in a terminal
void FilePanel::runInTerminal(FXString filepath)
{
    if (!xf_executeFile(current, filepath, current->targetDirectory(), startlocation,
                        EXECUTION_EXPLICIT, true))
    {
        current->handle(this, FXSEL(SEL_COMMAND, ID_EDIT_WITH), NULL);
    }
}


// Execute file with an optional confirm dialog
void FilePanel::execFile(FXString filepath, FXbool explicitAction)
{
    if (!xf_executeFile(current, filepath, current->targetDirectory(), startlocation,
                        explicitAction ? EXECUTION_EXPLICIT : EXECUTION_OPEN))
    {
        current->handle(this, FXSEL(SEL_COMMAND, ID_EDIT_WITH), NULL);
    }
}

void FilePanel::openArchiveExternally(const FXString& pathname)
{
    FXString archiver = getApp()->reg().readStringEntry("PROGS", "archiver", DEFAULT_ARCHIVER);
    if (archiver.empty() || archiver == "swordfish-open") archiver = "xdg-open";
    if (!xf_prepareAssociation(current, archiver, pathname, ID_OPEN_WITH, mainWindow, XFileExplorer::ID_PREFS))
        return;
    FXString directory = ArchiveDirectory::realFolder(pathname);
    FXString command = archiver + " " + xf_quote(pathname);
    appLog(APP_LOG_FILE_OPERATIONS, "archive-open-external",
           FXString("file=\"") + pathname + "\" command=\"" + command + "\"");
#ifdef STARTUP_NOTIFICATION
    runcmd(command, archiver, directory, startlocation, true, "");
#else
    runcmd(command, directory, startlocation);
#endif
}


// Execute command from menu/shortcut
long FilePanel::onCmdExecute(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FileList* l = current->targetList();
    int num, itm;
    num = l->getNumSelectedItems(&itm);
    if (num == 0)
    {
        return 0;
    }

    for (int u = 0; u < l->getNumItems(); u++)
    {
        if (l->isItemSelected(u))
        {
            FXString pathname = l->getItemPathname(u);
            execFile(pathname, true);
        }
    }
    return 1;
}

long FilePanel::onCmdRunAsAdministrator(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FileList* l = current->targetList();
    int item;
    FXint selected = l->getNumSelectedItems(&item);
    FXString path = selected == 1 ? l->getItemPathname(item) : FXString::null;
    if (xf_administratorActionAvailable(selected, path))
    {
        if (!xf_executeFile(current, path, current->targetDirectory(), startlocation,
                            EXECUTION_ADMINISTRATOR))
        {
            current->handle(this, FXSEL(SEL_COMMAND, ID_EDIT_WITH), NULL);
        }
    }
    return 1;
}


// Run in terminal command from menu/shortcut
long FilePanel::onCmdRunInTerminal(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FileList* l = current->targetList();
    int num, itm;
    num = l->getNumSelectedItems(&itm);
    if (num == 0)
    {
        return 0;
    }

    for (int u = 0; u < l->getNumItems(); u++)
    {
        if (l->isItemSelected(u))
        {
            FXString pathname = l->getItemPathname(u);
            runInTerminal(pathname);
        }
    }
    return 1;
}


// Open with default app command from menu/shortcut
long FilePanel::onCmdOpenDefaultApp(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    FileList* l = current->targetList();
    int num, itm;
    num = l->getNumSelectedItems(&itm);
    if (num == 0)
    {
        return 0;
    }

    getApp()->beginWaitCursor();

    FXString txtviewer = getApp()->reg().readStringEntry("PROGS", "txtviewer", DEFAULT_TXTVIEWER);
    FXString txteditor = getApp()->reg().readStringEntry("PROGS", "txteditor", DEFAULT_TXTEDITOR);
    FXString imgviewer = getApp()->reg().readStringEntry("PROGS", "imgviewer", DEFAULT_IMGVIEWER);
    FXString imgeditor = getApp()->reg().readStringEntry("PROGS", "imgeditor", DEFAULT_IMGEDITOR);
    FXString pdfviewer = getApp()->reg().readStringEntry("PROGS", "pdfviewer", DEFAULT_PDFVIEWER);
    FXString audioplayer = getApp()->reg().readStringEntry("PROGS", "audioplayer", DEFAULT_AUDIOPLAYER);
    FXString videoplayer = getApp()->reg().readStringEntry("PROGS", "videoplayer", DEFAULT_VIDEOPLAYER);
    FXString archiver = getApp()->reg().readStringEntry("PROGS", "archiver", DEFAULT_ARCHIVER);

    FileDict* assocdict = new FileDict(getApp());

    for (int u = 0; u < l->getNumItems(); u++)
    {
        if (l->isItemSelected(u))
        {
            FXString pathname = l->getItemPathname(u);
            // Copies opened from an archive are never run
            const FXbool fromArchive = ArchiveDirectory::contains(pathname);
            if (fromArchive && l->isItemDirectory(u)) continue;
            pathname = openablePath(pathname);
            if (pathname.empty()) continue;
            FXString cmd;
            FileAssoc* association = NULL;
            if (xf_islink(pathname))
            {
                association = assocdict->findFileBinding(xf_readlink(pathname).text());
            }
            else
            {
                association = assocdict->findFileBinding(pathname.text());
            }

            if (!fromArchive && xf_executionKind(pathname) != EXECUTION_DOCUMENT &&
                (!association || !association->userCommand))
            {
                getApp()->endWaitCursor();
                execFile(pathname);
                getApp()->beginWaitCursor();
                continue;
            }
            if (association && !association->command.empty())
            {
                cmd = association->command.section(',', 0);
            }
            if (cmd.empty() || cmd == "swordfish-open")
            {
                cmd = "swordfish-open";
            }
            else
            {
                switch (progs[cmd])
                {
                case TXTVIEWER:
                    cmd = txtviewer;
                    break;
                case TXTEDITOR:
                    cmd = txteditor;
                    break;
                case IMGVIEWER:
                    cmd = imgviewer;
                    break;
                case IMGEDITOR:
                    cmd = imgeditor;
                    break;
                case PDFVIEWER:
                    cmd = pdfviewer;
                    break;
                case AUDIOPLAYER:
                    cmd = audioplayer;
                    break;
                case VIDEOPLAYER:
                    cmd = videoplayer;
                    break;
                case ARCHIVER:
                    cmd = archiver;
                    break;
                default:
                    break;
                }
            }
            if (!xf_prepareAssociation(current, cmd, pathname,
                                        ID_OPEN_WITH, mainWindow, XFileExplorer::ID_PREFS, true))
            {
                continue;
            }
            FXString fullcmd = cmd + " " + xf_quote(pathname);
#ifdef STARTUP_NOTIFICATION
            runcmd(fullcmd, cmd, current->targetDirectory(), startlocation, true, "");
#else
            runcmd(fullcmd, current->targetDirectory(), startlocation);
#endif
        }
    }
    delete assocdict;
    getApp()->endWaitCursor();
    return 1;
}


// Keyboard press
long FilePanel::onKeyPress(FXObject* sender, FXSelector sel, void* ptr)
{
    if (pathedit->hasFocus())
    {
        return FXVerticalFrame::onKeyPress(sender, sel, ptr);
    }
    if (list->isInlineEditing())
    {
        return list->onKeyPress(sender, sel, ptr);
    }

    FXEvent* event = (FXEvent*)ptr;

    int currentitem = current->list->getCurrentItem();

    switch (event->code)
    {
    case KEY_Escape:

        this->handle(sender, FXSEL(SEL_COMMAND, ID_DESELECT_ALL), ptr);
        return 1;

    case KEY_KP_Enter:
    case KEY_Return:

        // Call onCmdItemDoubleClicked()
        handle(this, FXSEL(SEL_DOUBLECLICKED, FilePanel::ID_KEY_RETURN), (void*)(FXival)(currentitem));
        return 1;

    default:

        // Pass key to IconList
        return current->list->onKeyPress(sender, sel, ptr);
    }

    return 0;
}


// Double Click on File Item
long FilePanel::onCmdItemDoubleClicked(FXObject* sender, FXSelector sel, void* ptr)
{
    if (RemoteDirectory::isMedia(list->getDirectory()))
    {
        const FXival item = reinterpret_cast<FXival>(ptr);
        if (item < 0 || item >= list->getNumItems()) return 1;
        setActive();
        openMediaItem(item);
        return 1;
    }
    if (RemoteDirectory::isServer(list->getDirectory()))
    {
        const FXival item = reinterpret_cast<FXival>(ptr);
        if (item < 0 || item >= list->getNumItems()) return 1;
        setActive();
        FXString mounted;
        if (resolveNetworkPath(list->getItemPathname(item), mounted) == 1)
            navigatePane(mounted);
        return 1;
    }
    // In single click mode, return if not called from return key
    if ( (FXSELID(sel) != FilePanel::ID_KEY_RETURN) && (single_click == SINGLE_CLICK_DIR_FILE))
    {
        int x, y;
        FXuint state;
        getCursorPosition(x, y, state);
        if ((!(list->getListStyle() & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS)) &&
             ((x - list->getXPosition()) < list->getHeaderSize(0)))
            || (list->getListStyle() & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS)))
        {
            return 1;
        }
    }

    // Make panel active
    setActive();

    // Wait cursor
    getApp()->beginWaitCursor();

    // At most one item selected
    if (current->list->getNumSelectedItems() <= 1)
    {
        FXString cmd, cmdname, filename, pathname;

        FXlong item = (FXlong)ptr;
        if (item > -1)
        {
#ifdef STARTUP_NOTIFICATION
            // Startup notification option and exceptions (if any)
            FXbool usesn = getApp()->reg().readUnsignedEntry("OPTIONS", "use_startup_notification", true);
            FXString snexcepts = getApp()->reg().readStringEntry("OPTIONS", "startup_notification_exceptions", "");
#endif
            // Default programs
            FXString txtviewer = getApp()->reg().readStringEntry("PROGS", "txtviewer", DEFAULT_TXTVIEWER);
            FXString txteditor = getApp()->reg().readStringEntry("PROGS", "txteditor", DEFAULT_TXTEDITOR);
            FXString imgviewer = getApp()->reg().readStringEntry("PROGS", "imgviewer", DEFAULT_IMGVIEWER);
            FXString imgeditor = getApp()->reg().readStringEntry("PROGS", "imgeditor", DEFAULT_IMGEDITOR);
            FXString pdfviewer = getApp()->reg().readStringEntry("PROGS", "pdfviewer", DEFAULT_PDFVIEWER);
            FXString audioplayer = getApp()->reg().readStringEntry("PROGS", "audioplayer", DEFAULT_AUDIOPLAYER);
            FXString videoplayer = getApp()->reg().readStringEntry("PROGS", "videoplayer", DEFAULT_VIDEOPLAYER);
            FXString archiver = getApp()->reg().readStringEntry("PROGS", "archiver", DEFAULT_ARCHIVER);

            // File name and path
            filename = list->getItemFilename(item);
            pathname = list->getItemPathname(item);

            // If directory or archive folder, open it
            if (list->isItemDirectory(item) || list->isItemArchive(item))
            {
                // Does not have access
                if (!RemoteDirectory::handles(pathname) && !xf_isreadexecutable(pathname))
                {
                    appLog(APP_LOG_ERRORS, "directory-open-denied", FXString("path=\"") + pathname + "\"");
                    MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _(" Permission to: %s denied."),
                                      pathname.text());
                    getApp()->endWaitCursor();
                    return 0;
                }
                if (filename == "..")
                {
                    list->handle(this, FXSEL(SEL_COMMAND, FileList::ID_DIRECTORY_UP), NULL);
                }
                else
                {
                    appLog(APP_LOG_FILE_OPERATIONS, "directory-opened",
                           FXString("path=\"") + pathname + "\"");
                    list->setDirectory(pathname);
                }

                // Change directory in tree list
                dirpanel->setDirectory(pathname, true);
                current->updatePath();

                // Update location history
                updateLocation();
            }
            else if (list->isItemFile(item))
            {
                // Copies opened from an archive are never run
                const FXbool fromArchive = ArchiveDirectory::contains(pathname);
                pathname = openablePath(pathname);
                if (pathname.empty())
                {
                    getApp()->endWaitCursor();
                    return 1;
                }

                // Update associations dictionary
                FileDict* assocdict = new FileDict(getApp());
                
                FileAssoc* association;
                if (xf_islink(pathname))
                {
                    association = assocdict->findFileBinding(xf_readlink(pathname).text());
                }
                else
                {
                    association = assocdict->findFileBinding(pathname.text());
                }

                // Executables must not be handed to the generic desktop opener.
                if (association && (association->userCommand || fromArchive ||
                                    xf_executionKind(pathname) == EXECUTION_DOCUMENT))
                {
                    // Use it to open the file
                    if (association->command.section(',', 0) != "")
                    {
                        cmdname = association->command.section(',', 0);

                        // Use a default program if possible
                        switch (progs[cmdname])
                        {
                        case TXTVIEWER:
                            cmdname = txtviewer;
                            break;

                        case TXTEDITOR:
                            cmdname = txteditor;
                            break;

                        case IMGVIEWER:
                            cmdname = imgviewer;
                            break;

                        case IMGEDITOR:
                            cmdname = imgeditor;
                            break;

                        case PDFVIEWER:
                            cmdname = pdfviewer;
                            break;

                        case AUDIOPLAYER:
                            cmdname = audioplayer;
                            break;

                        case VIDEOPLAYER:
                            cmdname = videoplayer;
                            break;

                        case ARCHIVER:
                            cmdname = archiver;
                            break;

                        case NONE: // No program found
                            ;
                            break;
                        }

                        // If command exists, run it
                        FXbool commandExists = xf_prepareAssociation(current, cmdname, pathname,
                                               ID_OPEN_WITH, mainWindow, XFileExplorer::ID_PREFS, true);
                        cmd = cmdname + " " + xf_quote(pathname);
                        logFileOpen("double-click-associated", getApp(), pathname, association, cmdname, cmd,
                                    commandExists);
                        if (commandExists)
                        {
#ifdef STARTUP_NOTIFICATION
                            runcmd(cmd, cmdname, current->list->getDirectory(), startlocation, usesn, snexcepts);
#else
                            runcmd(cmd, current->list->getDirectory(), startlocation);
#endif
                        }
                    }
                    // Or execute the file
                    else if (!fromArchive && xf_executionKind(pathname) != EXECUTION_DOCUMENT)
                    {
                        logFileOpen("double-click-executable", getApp(), pathname, NULL, pathname,
                                    xf_quote(pathname), true);
                        getApp()->endWaitCursor();
                        execFile(pathname);
                        getApp()->beginWaitCursor();
                    }
                    // Or call the "Open with..." dialog
                    else
                    {
                        logFileOpen("double-click-open-with", getApp(), pathname, NULL, "", "", false);
                        getApp()->endWaitCursor();
                        current->handle(this, FXSEL(SEL_COMMAND, ID_OPEN_WITH), NULL);
                        getApp()->beginWaitCursor();
                    }
                }
                // If no association but executable
                else if (!fromArchive && xf_executionKind(pathname) != EXECUTION_DOCUMENT)
                {
                    logFileOpen("double-click-executable", getApp(), pathname, NULL, pathname,
                                xf_quote(pathname), true);
                    getApp()->endWaitCursor();
                    execFile(pathname);
                    getApp()->beginWaitCursor();
                }
                // Other cases
                else
                {
                    logFileOpen("double-click-open-with", getApp(), pathname, NULL, "", "", false);
                    getApp()->endWaitCursor();
                    current->handle(this, FXSEL(SEL_COMMAND, ID_OPEN_WITH), NULL);
                    getApp()->beginWaitCursor();
                }

                delete assocdict;
            }
        }
    }
    // More than one selected files
    else
    {
        current->handle(this, FXSEL(SEL_COMMAND, ID_OPEN), NULL);
    }

    getApp()->endWaitCursor();

    return 1;
}


// Single click on File Item
long FilePanel::onCmdItemClicked(FXObject* sender, FXSelector sel, void* ptr)
{
    // Make panel active
    setActive();
    if (RemoteDirectory::isServer(list->getDirectory())) return 1;
    onCmdPreviewSelection(sender, sel, ptr);

    if (single_click != SINGLE_CLICK_NONE)
    {
        // Single click with control or shift
        int x, y;
        FXuint state;
        getCursorPosition(x, y, state);
        if (state & (CONTROLMASK | SHIFTMASK))
        {
            return 1;
        }

        // In detailed mode, avoid single click when mouse cursor is not over the first column
        FXbool allow = true;
        if (!(list->getListStyle() & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS)) &&
            ((x - list->getXPosition()) > list->getHeaderSize(0)))
        {
            allow = false;
        }

        // Wait cursor
        getApp()->beginWaitCursor();

        // At most one item selected
        if (current->list->getNumSelectedItems() <= 1)
        {
            // Default programs
            FXString txtviewer = getApp()->reg().readStringEntry("PROGS", "txtviewer", DEFAULT_TXTVIEWER);
            FXString txteditor = getApp()->reg().readStringEntry("PROGS", "txteditor", DEFAULT_TXTEDITOR);
            FXString imgviewer = getApp()->reg().readStringEntry("PROGS", "imgviewer", DEFAULT_IMGVIEWER);
            FXString imgeditor = getApp()->reg().readStringEntry("PROGS", "imgeditor", DEFAULT_IMGEDITOR);
            FXString pdfviewer = getApp()->reg().readStringEntry("PROGS", "pdfviewer", DEFAULT_PDFVIEWER);
            FXString audioplayer = getApp()->reg().readStringEntry("PROGS", "audioplayer", DEFAULT_AUDIOPLAYER);
            FXString videoplayer = getApp()->reg().readStringEntry("PROGS", "videoplayer", DEFAULT_VIDEOPLAYER);
            FXString archiver = getApp()->reg().readStringEntry("PROGS", "archiver", DEFAULT_ARCHIVER);

            FXString cmd, cmdname, filename, pathname;

#ifdef STARTUP_NOTIFICATION
            // Startup notification option and exceptions (if any)
            FXbool usesn = getApp()->reg().readUnsignedEntry("OPTIONS", "use_startup_notification", true);
            FXString snexcepts = getApp()->reg().readStringEntry("OPTIONS", "startup_notification_exceptions", "");
#endif

            FXlong item = (FXlong)ptr;
            if (item > -1)
            {
                // File name and path
                filename = list->getItemFilename(item);
                pathname = list->getItemPathname(item);

                // If directory, open the directory
                if ((single_click != SINGLE_CLICK_NONE) && list->isItemDirectory(item) && allow)
                {
                    // Does not have access
                    if (!xf_isreadexecutable(pathname))
                    {
                        MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _(" Permission to: %s denied."),
                                          pathname.text());
                        getApp()->endWaitCursor();
                        return 0;
                    }
                    if (filename == "..")
                    {
                        list->handle(this, FXSEL(SEL_COMMAND, FileList::ID_DIRECTORY_UP), NULL);
                    }
                    else
                    {
                        list->setDirectory(pathname);
                    }

                    // Change directory in tree list
                    dirpanel->setDirectory(pathname, true);
                    current->updatePath();

                    // Update location history
                    updateLocation();
                }
                // If file, use the association if any
                else if ((single_click == SINGLE_CLICK_DIR_FILE) && list->isItemFile(item) && allow)
                {
                    // Update associations dictionary
                    FileDict* assocdict = new FileDict(getApp());

                    FileAssoc* association;
                    if (xf_islink(pathname))
                    {
                        association = assocdict->findFileBinding(xf_readlink(pathname).text());
                    }
                    else
                    {
                        association = assocdict->findFileBinding(pathname.text());
                    }

                    // If there is an association
                    if (association && (association->userCommand || xf_executionKind(pathname) == EXECUTION_DOCUMENT))
                    {
                        // Use it to open the file
                        if (association->command.section(',', 0) != "")
                        {
                            cmdname = association->command.section(',', 0);

                            // Use a default program if possible
                            switch (progs[cmdname])
                            {
                            case TXTVIEWER:
                                cmdname = txtviewer;
                                break;

                            case TXTEDITOR:
                                cmdname = txteditor;
                                break;

                            case IMGVIEWER:
                                cmdname = imgviewer;
                                break;

                            case IMGEDITOR:
                                cmdname = imgeditor;
                                break;

                            case PDFVIEWER:
                                cmdname = pdfviewer;
                                break;

                            case AUDIOPLAYER:
                                cmdname = audioplayer;
                                break;

                            case VIDEOPLAYER:
                                cmdname = videoplayer;
                                break;

                            case ARCHIVER:
                                cmdname = archiver;
                                break;

                            case NONE: // No program found
                                ;
                                break;
                            }

                            // If command exists, run it
                            if (xf_prepareAssociation(current, cmdname, pathname,
                                                      ID_OPEN_WITH, mainWindow, XFileExplorer::ID_PREFS, true))
                            {
                                cmd = cmdname + " " + xf_quote(pathname);
#ifdef STARTUP_NOTIFICATION
                                runcmd(cmd, cmdname, current->list->getDirectory(), startlocation, usesn, snexcepts);
#else
                                runcmd(cmd, current->list->getDirectory(), startlocation);
#endif
                            }
                        }
                        // Or execute the file
                        else if (xf_executionKind(pathname) != EXECUTION_DOCUMENT)
                        {
                            getApp()->endWaitCursor();
                            execFile(pathname);
                            getApp()->beginWaitCursor();
                        }
                        // Or call the "Open with..." dialog
                        else
                        {
                            getApp()->endWaitCursor();
                            current->handle(this, FXSEL(SEL_COMMAND, ID_OPEN_WITH), NULL);
                            getApp()->beginWaitCursor();
                        }
                    }
                    // If no association but executable
                    else if (xf_executionKind(pathname) != EXECUTION_DOCUMENT)
                    {
                        getApp()->endWaitCursor();
                        execFile(pathname);
                        getApp()->beginWaitCursor();
                    }
                    // Other cases
                    else
                    {
                        getApp()->endWaitCursor();
                        current->handle(this, FXSEL(SEL_COMMAND, ID_OPEN_WITH), NULL);
                        getApp()->beginWaitCursor();
                    }

                    delete assocdict;
                }
            }
        }
        // More than one selected files
        else if ((single_click == SINGLE_CLICK_DIR_FILE) && allow)
        {
            current->handle(this, FXSEL(SEL_COMMAND, ID_OPEN), NULL);
        }

        getApp()->endWaitCursor();
    }
    return 1;
}

long FilePanel::onCmdPreviewSelection(FXObject*, FXSelector, void*)
{
    if (current != this || !mainWindow)
    {
        return 1;
    }
    XFileExplorer* window = (XFileExplorer*)mainWindow;
    int index = -1;
    if (current->list->getNumSelectedItems(&index) == 1 && index >= 0 &&
        !current->list->isItemDirectory(index))
    {
        window->showImagePreview(current->list->getItemPathname(index));
    }
    else
    {
        window->showImagePreview("");
    }
    return 1;
}


// Go to parent directory
long FilePanel::onCmdDirectoryUp(FXObject* sender, FXSelector sel, void* ptr)
{
    if (RemoteDirectory::isServer(current->list->getDirectory()))
    {
        const FXString parent = RemoteDirectory::mediaParent(current->list->getDirectory());
        if (!parent.empty()) current->navigatePane(parent);
        return 1;
    }
    current->list->handle(this, FXSEL(SEL_COMMAND, FileList::ID_DIRECTORY_UP), NULL);
    current->list->setFocus();
    dirpanel->setDirectory(current->list->getDirectory(), true);
    current->updatePath();
    updateLocation();
    appLog(APP_LOG_FILE_OPERATIONS, "directory-up", current->list->getDirectory());
    return 1;
}


// Go to home directory
long FilePanel::onUpdOpenNewTab(FXObject* sender, FXSelector, void*)
{
    const FXint index = current->list->getCurrentItem();
    const FXbool enabled = index >= 0 && current->list->getNumSelectedItems() == 1 &&
                          current->list->isItemSelected(index) &&
                          (current->list->isItemDirectory(index) || current->list->isItemArchive(index)) &&
                          current->list->getItemFilename(index) != ".." &&
                          current->tabbuttons->getNumActiveTabs() < NMAX_TABS;
    sender->handle(this, FXSEL(SEL_COMMAND, enabled ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}

long FilePanel::onCmdOpenNewTab(FXObject*, FXSelector, void*)
{
    const FXint index = current->list->getCurrentItem();
    if (index < 0 || current->list->getNumSelectedItems() != 1 ||
        !current->list->isItemSelected(index) ||
        !(current->list->isItemDirectory(index) || current->list->isItemArchive(index)) ||
        current->list->getItemFilename(index) == ".." ||
        current->tabbuttons->getNumActiveTabs() >= NMAX_TABS)
        return 0;
    current->tabbuttons->addTab(current->list->getItemPathname(index));
    return 1;
}

long FilePanel::onUpdOtherPane(FXObject* sender, FXSelector sel, void*)
{
    if (FXSELID(sel) != ID_COPY_OTHER_PANE && dimInArchive(sender)) return 1;
    const FXbool enabled = current->next->shown() && current->list->getNumSelectedItems() > 0;
    sender->handle(this, FXSEL(SEL_COMMAND, enabled ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}

long FilePanel::onCmdOtherPane(FXObject* sender, FXSelector sel, void* ptr)
{
    if (!current->next->shown() || current->list->getNumSelectedItems() == 0) return 0;
    if (FXSELID(sel) == ID_COPY_OTHER_PANE) sel = FXSEL(SEL_COMMAND, ID_FILE_COPY);
    else if (FXSELID(sel) == ID_MOVE_OTHER_PANE) sel = FXSEL(SEL_COMMAND, ID_FILE_CUT);
    return onCmdFileMan(sender, sel, ptr);
}

long FilePanel::onCmdTabs(FXObject* sender, FXSelector sel, void* ptr)
{
    TabButtons* tabs = current->getTabButtons();
    if (FXSELID(sel) == ID_NEW_TAB)
    {
        return tabs->onCmdNewTab(sender, FXSEL(SEL_COMMAND, TabButtons::ID_NEW_TAB), ptr);
    }
    if (FXSELID(sel) == ID_CLOSE_TAB)
    {
        return tabs->onCmdCloseButton(sender, FXSEL(SEL_COMMAND, TabButtons::ID_START_CLOSE + tabs->getCurrentTab()), ptr);
    }
    return tabs->onCmdRemoveAllTabs(sender, FXSEL(SEL_COMMAND, TabButtons::ID_REMOVE_ALL_TABS), ptr);
}


void FilePanel::openServerShares(const FXString& host)
{
    const FXString uri = "smb://" + host;
    if (!RemoteDirectory::isServer(uri))
    {
        appLog(APP_LOG_ERRORS, "invalid-share-server", host);
        MessageBox::error(this, BOX_OK, _("Error"), _("Invalid server address."));
        return;
    }
    // Browse the server in the active tab, like opening a folder
    if (list->getDirectory() == uri)
    {
        setActive();
        finishPathEditing();
        RemoteDirectory::refresh(uri);
        list->setFocus();
        return;
    }
    navigatePane(uri);
}

FXbool FilePanel::requiresMountedShare()
{
    FileList* l = current->targetList();
    if ((l->getListType() & FILELIST_SEARCH) || !RemoteDirectory::isServer(l->getDirectory())) return false;
    appLog(APP_LOG_UI, "share-browser-operation-unavailable", l->getDirectory());
    if (RemoteDirectory::isMedia(l->getDirectory()))
    {
        MessageBox::warning(this, BOX_OK, _("Media server"),
                            _("Media servers are read-only. Use Download to save a copy of a file."));
        return true;
    }
    MessageBox::warning(this, BOX_OK, _("Shared folders"),
                        _("Open a shared folder before performing file operations."));
    return true;
}

// Archive folders are read-only and hold no real files; returns true after telling the user
FXbool FilePanel::rejectInArchive(FXbool selection)
{
    FileList* l = current->targetList();
    FXString path;
    if (!(l->getListType() & FILELIST_SEARCH) && ArchiveDirectory::handles(l->getDirectory()))
        path = l->getDirectory();
    for (int i = 0; selection && path.empty() && i < l->getNumItems(); i++)
        if (l->isItemSelected(i) && ArchiveDirectory::contains(l->getItemPathname(i))) path = l->getItemPathname(i);
    if (path.empty()) return false;
    appLog(APP_LOG_UI, "archive-operation-unavailable", path);
    MessageBox::warning(this, BOX_OK, _("Archive folder"),
                        _("Archive folders are read-only. Copy the items to a folder to change or use them."));
    return true;
}

// Dims a command that would change or run files when the panel shows an archive or the
// current item is inside one; the command handlers still check the whole selection
FXbool FilePanel::dimInArchive(FXObject* sender)
{
    FileList* l = current->targetList();
    const FXint index = l->getCurrentItem();
    if ((!(l->getListType() & FILELIST_SEARCH) && ArchiveDirectory::handles(l->getDirectory())) ||
        (index >= 0 && ArchiveDirectory::contains(l->getItemPathname(index))))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), NULL);
        return true;
    }
    return false;
}

// Keeps New File / Folder / Symlink unavailable inside archive folders
long FilePanel::onUpdNewItem(FXObject* sender, FXSelector, void*)
{
    if (!dimInArchive(sender)) sender->handle(this, FXSEL(SEL_COMMAND, ID_ENABLE), NULL);
    return 1;
}

// Files inside an archive open from a private read-only copy; returns "" when that fails
FXString FilePanel::openablePath(const FXString& path)
{
    if (!ArchiveDirectory::contains(path))
    {
        if (ArchiveDirectory::offerSplitArchive(dialogOwner(), path)) return FXString::null;
        return path;
    }
    static FXbool warnedArchiveCopy = false;
    getApp()->endWaitCursor();
    if (!warnedArchiveCopy)
    {
        warnedArchiveCopy = true;
        MessageBox::warning(dialogOwner(), BOX_OK, _("Archive folder"),
                            _("Files inside archive folders open as temporary copies. Changes won't be saved to the archive. "
                              "Use Edit a Copy... to save a writable copy before editing."));
    }
    FXString copy = ArchiveDirectory::cacheCopy(dialogOwner(), path);
    getApp()->beginWaitCursor();
    appLog(APP_LOG_FILE_OPERATIONS, copy.empty() ? "archive-open-failed" : "archive-open-copy", path);
    return copy;
}

long FilePanel::handleOnList(FileList* l, FXObject* sender, FXSelector sel, void* ptr)
{
    FilePanel* panel = current ? current : this;
    FileList* old = panel->actionlist;
    panel->actionlist = l;
    long ret = panel->handle(sender, sel, ptr);
    panel->actionlist = old;
    return ret;
}


// Working folder for commands: search results have no folder of their own, so use the selected item's
FXString FilePanel::targetDirectory() const
{
    FileList* l = targetList();
    if (!(l->getListType() & FILELIST_SEARCH))
    {
        return l->getDirectory();
    }
    int item = l->getCurrentItem();
    if ((item < 0) || (item >= l->getNumItems()) || !l->isItemSelected(item))
    {
        for (item = 0; item < l->getNumItems(); item++)
        {
            if (l->isItemSelected(item))
            {
                break;
            }
        }
    }
    if (item < l->getNumItems())
    {
        return FXPath::directory(l->getItemPathname(item));
    }
    return startlocation;
}


// The '..' item is never part of a file operation
void FilePanel::deselectParentItem(FileList* l)
{
    if ((l->getNumItems() > 0) && l->isItemSelected(0) && (l->getItemFilename(0) == ".."))
    {
        l->deselectItem(0);
    }
}


// Items are removed from their own folder, which must be writable
FXbool FilePanel::checkTargetParents(FileList* l)
{
    std::set<std::string> checked;
    for (int u = 0; u < l->getNumItems(); u++)
    {
        if (!l->isItemSelected(u) || (l->getItemFilename(u) == ".."))
        {
            continue;
        }
        FXString dir = FXPath::directory(l->getItemPathname(u));
        if (!checked.insert(dir.text()).second)
        {
            continue;
        }
        if (!xf_iswritable(dir))
        {
            MessageBox::error(dialogOwner(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"),
                              dir.text());
            return false;
        }
    }
    return true;
}

vector_FXString FilePanel::selectedRemovalPaths(FileList* l) const
{
    vector_FXString paths;
    for (FXint i = 0; i < l->getNumItems(); ++i)
        if (l->isItemSelected(i) && l->getItemFilename(i) != "..")
            paths.push_back(l->getItemPathname(i));
    return paths;
}


// Show the result of a file operation; search results that are gone are dropped and the panels
// notice the change on their own refresh, so their selection is kept
void FilePanel::refreshAfterAction(FileList* l)
{
    if (!(l->getListType() & FILELIST_SEARCH))
    {
        onCmdRefresh(0, 0, 0);
        return;
    }
    for (int u = l->getNumItems() - 1; u >= 0; u--)
    {
        if (l->isItemSelected(u) && !xf_existfile(l->getItemPathname(u)))
        {
            l->removeItem(u);
        }
    }
}

static FXString mediaMimeType(const FXString& name)
{
    gchar* type = g_content_type_guess(name.text(), NULL, 0, NULL);
    gchar* mime = type ? g_content_type_get_mime_type(type) : NULL;
    const FXString result = mime ? mime : "";
    g_free(mime);
    g_free(type);
    return result;
}

static FXbool hasCategory(const DesktopApplication& app, const char* category)
{
    return (";" + app.categories + ";").find(FXString(";") + category + ";") >= 0;
}

// Players that declare the file's type and take a stream address, the desktop's default first.
// Editors and converters also declare media types but only open local files.
static std::vector<DesktopApplication> mediaApplications(const FXString& name, FXbool& hasDefault)
{
    hasDefault = false;
    std::vector<DesktopApplication> result;
    const FXString mime = mediaMimeType(name);
    if (mime.empty() || mime == "application/octet-stream") return result;
    FXString error;
    const std::map<FXString, FXString> defaults = xf_defaultApplications(error);
    const auto found = defaults.find(mime);
    const FXString defaultId = found != defaults.end() ? found->second : FXString::null;
    for (const DesktopApplication& app : xf_installedApplications())
    {
        if ((";" + app.mimetypes + ";").find(";" + mime + ";") < 0) continue;
        const FXbool player = app.acceptsUrls && !hasCategory(app, "WebBrowser") &&
                              (hasCategory(app, "Player") || hasCategory(app, "TV") || hasCategory(app, "Viewer"));
        if (!defaultId.empty() && app.id == defaultId)
        {
            result.insert(result.begin(), app);
            hasDefault = true;
        }
        else if (player)
        {
            result.push_back(app);
        }
    }
    return result;
}

// Programs shipped inside the portable bundle run there; others run with the host environment
static FXbool hostProgram(const FXString& command)
{
    const FXString program = FXPath::name(xf_commandprogram(command));
    return program != "swordfish-open";
}

// Media folders open in place; media files stream to a player or the browser.
void FilePanel::openMediaItem(FXint index)
{
    const FXString pathname = list->getItemPathname(index);
    if (list->isItemDirectory(index))
    {
        navigatePane(pathname);
        return;
    }
    const FXString url = RemoteDirectory::mediaLink(pathname);
    if (url.empty())
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("This item has no stream address. Refresh the folder and try again."));
        return;
    }
    playMediaStream(list->getItemFilename(index), url);
}

// Order: the player set in Swordfish, the desktop's default application for the type, the browser
void FilePanel::playMediaStream(const FXString& name, const FXString& url)
{
    FXString command;
    FileDict* assocdict = new FileDict(getApp());
    FileAssoc* association = assocdict->findFileBinding(name.text());
    if (association)
    {
        // A <placeholder> names a Preferences program; anything else was chosen with "Remember" in Open With
        FXString cmd = association->command.section(',', 0);
        if (progs[cmd] == AUDIOPLAYER)
            cmd = getApp()->reg().readStringEntry("PROGS", "audioplayer", DEFAULT_AUDIOPLAYER);
        else if (progs[cmd] == VIDEOPLAYER)
            cmd = getApp()->reg().readStringEntry("PROGS", "videoplayer", DEFAULT_VIDEOPLAYER);
        else if (cmd.left(1) == "<")
            cmd.clear();
        // Players such as VLC, mpv or Audacious play an http address directly
        if (!cmd.empty() && FXPath::name(cmd.before(' ')) != "swordfish-open" && xf_existcommand(cmd))
            command = cmd;
    }
    delete assocdict;
    if (!command.empty())
    {
        launchMediaStream(url, command, hostProgram(command));
        return;
    }
    FXbool hasDefault;
    const std::vector<DesktopApplication> apps = mediaApplications(name, hasDefault);
    launchMediaStream(url, hasDefault ? apps[0].command : FXString::null, true);
}

// An empty command opens the address in the web browser
void FilePanel::launchMediaStream(const FXString& url, const FXString& command, FXbool hostApplication)
{
    FXString program = command, launch;
    if (!command.empty())
    {
        launch = command + " " + xf_quote(url);
        if (hostApplication) launch = xf_hostcommand(launch);
    }
    else
    {
        const char* hostPath = getenv("SWORDFISH_HOST_PATH");
        FXString opener = FXPath::search(hostPath ? FXString(hostPath) : FXSystem::getExecPath(), "xdg-open");
        if (opener.empty() || !FXStat::isExecutable(opener))
        {
            MessageBox::error(this, BOX_OK, _("Error"),
                              _("No player was found for this file and xdg-open is not installed.\n\n"
                                "Set a player in Preferences, or install xdg-utils to play media in the browser."));
            return;
        }
        program = "xdg-open";
        launch = xf_hostcommand(xf_quote(opener) + " " + xf_quote(url));
    }
    appLog(APP_LOG_FILE_OPERATIONS, "media-stream-open", "program=\"" + program + "\" url=\"" + url + "\"");
#ifdef STARTUP_NOTIFICATION
    // xdg-open exits at once and never completes a startup notification
    const FXbool notify = program != "xdg-open" &&
                          getApp()->reg().readUnsignedEntry("OPTIONS", "use_startup_notification", true);
    const int result = runcmd(launch, program, FXSystem::getHomeDirectory(), startlocation, notify,
                              getApp()->reg().readStringEntry("OPTIONS", "startup_notification_exceptions", ""));
#else
    const int result = runcmd(launch, FXSystem::getHomeDirectory(), startlocation);
#endif
    if (result < 0)
        MessageBox::error(this, BOX_OK, _("Error"), _("Unable to start %s"), program.text());
}

long FilePanel::onCmdMediaPlay(FXObject*, FXSelector, void*)
{
    if (!mediaPopupUrl.empty()) playMediaStream(mediaPopupName, mediaPopupUrl);
    return 1;
}

long FilePanel::onCmdMediaPlayWith(FXObject* sender, FXSelector, void*)
{
    const FXival choice = reinterpret_cast<FXival>(static_cast<FXMenuCommand*>(sender)->getUserData());
    if (mediaPopupUrl.empty() || choice < 0 || choice >= (FXival)mediaPopupCommands.size()) return 1;
    launchMediaStream(mediaPopupUrl, mediaPopupCommands[choice], true);
    return 1;
}

// The regular Open With dialog, with the type taken from the media server's file name
long FilePanel::onCmdMediaOpenWith(FXObject*, FXSelector, void*)
{
    if (mediaPopupUrl.empty()) return 1;
    const FXString name = mediaPopupName, url = mediaPopupUrl;
    if (opendialog == NULL)
    {
        opendialog = new HistInputDialog(this, "", _("Open selected file(s) with:"), _("Open With"), "",
                                         bigfileopenicon, false, true, HIST_INPUT_EXECUTABLE_FILE, true, _("A&ssociate"));
    }
    const FXString extension = FileDict::associationExtension(name);
    opendialog->setText("");
    opendialog->setTitle(_("Open With"));
    opendialog->setAssociationOption(extension, false);
    opendialog->setOpenWithContext(name, 1, mediaMimeType(name));
    opendialog->CursorEnd();
    opendialog->selectAll();
    opendialog->clearItems();
    for (int i = 0; i < OpenNum; i++) opendialog->appendItem(OpenHistory[i]);
    opendialog->setDirectory(ROOTDIR);
    opendialog->sortItems();
    opendialog->appendInstalledApplications();
    if (!opendialog->execute()) return 1;
    const FXString command = opendialog->getText().trim();
    if (command.empty()) return 1;
    if (!xf_existcommand(xf_commandprogram(command)))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Command not found: %s"), command.text());
        return 1;
    }
    if (opendialog->getOption() && !extension.empty())
        FileDict::setUserCommand(getApp()->reg(), extension, command);
    launchMediaStream(url, command, hostProgram(command));
    return 1;
}

// Lets the address be pasted into another player or a browser
long FilePanel::onCmdMediaCopyAddress(FXObject*, FXSelector, void*)
{
    if (mediaPopupUrl.empty()) return 1;
    clipboard = mediaPopupUrl;
    FXDragType types[] = {utf8Type};
    // Set the type after acquiring: acquireClipboard() clears it through onClipboardLost()
    // when this panel already owns the clipboard (M-025, T-05)
    if (acquireClipboard(types, 1)) clipboard_type = COPYNAME_CLIPBOARD;
    return 1;
}

// Save copies of the selected media files into a local folder.
long FilePanel::onCmdMediaDownload(FXObject*, FXSelector, void*)
{
    if (!RemoteDirectory::isMedia(current->list->getDirectory())) return 0;
    // Snapshot the selected files as stable name/path pairs: the media listing can
    // be rebuilt while the destination dialog is open, so a saved row number may no
    // longer name the file the user chose (H-18).
    std::vector<std::pair<FXString, FXString> > items;
    for (FXint i = 0; i < current->list->getNumItems(); ++i)
        if (current->list->isItemSelected(i) && !current->list->isItemDirectory(i))
            items.push_back(std::make_pair(current->list->getItemFilename(i),
                                           current->list->getItemPathname(i)));
    if (items.empty())
    {
        MessageBox::information(this, BOX_OK, _("Download"), _("Select one or more files to download (not folders)."));
        return 1;
    }
    FXString target = FXSystem::getHomeDirectory() + PATHSEPSTRING + "Downloads";
    if (current->next->shown() && !RemoteDirectory::handles(current->next->list->getDirectory()) &&
        xf_iswritable(current->next->list->getDirectory()))
        target = current->next->list->getDirectory();
    else if (!xf_isdirectory(target))
        target = FXSystem::getHomeDirectory();
    if (operationdialogmultiple == NULL)
        operationdialogmultiple = new BrowseInputDialog(this, "", "", _("Download"), _("To folder:"), bigcopyicon,
                                                        BROWSE_INPUT_FOLDER);
    operationdialogmultiple->setTitle(_("Download"));
    operationdialogmultiple->setIcon(bigcopyicon);
    operationdialogmultiple->setMessage(FXStringVal((FXint)items.size()) + _(" file(s) from the media server"));
    operationdialogmultiple->setText(target);
    operationdialogmultiple->CursorEnd();
    operationdialogmultiple->setDirectory(target);
    if (!operationdialogmultiple->execute(PLACEMENT_CURSOR)) return 1;
    target = xf_cleanpath(operationdialogmultiple->getText());
    if (target.find("~/") == 0 || target == "~") target.replace(0, 1, FXSystem::getHomeDirectory());
    if (!xf_isdirectory(target) || !xf_iswritable(target))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Cannot save into %s"), target.text());
        return 1;
    }
    FXString skipped;
    FXint queued = 0;
    for (const std::pair<FXString, FXString>& item : items)
    {
        const FXString& name = item.first;
        // Resolve the stream address from the current listing: a file that vanished
        // while the dialog was open returns no link and is skipped (H-18).
        const FXString url = RemoteDirectory::mediaLink(item.second);
        const FXString destination = target + PATHSEPSTRING + name;
        if (url.empty() || xf_existfile(destination) || xf_existfile(destination + ".part"))
        {
            skipped += "  " + name + "\n";
            continue;
        }
        RemoteDirectory::download(this, url, destination);
        ++queued;
    }
    appLog(APP_LOG_FILE_OPERATIONS, "media-download-queued",
           "count=" + FXStringVal(queued) + " folder=\"" + target + "\"");
    if (!skipped.empty())
        MessageBox::warning(this, BOX_OK, _("Download"), _("These files were skipped because they already exist in %s or are no longer listed:\n\n%s"),
                            target.text(), skipped.text());
    return 1;
}

FXbool FilePanel::navigatePane(const FXString& pathname)
{
    // Deliver any pending pointer ungrab before checking a possibly unresponsive mount
    getApp()->flush(true);
    xf_setwaitcursor(getApp(), BEGIN_CURSOR);
    // The trash folders only exist after a first deletion; create them on demand like other file managers
    if ((pathname == trashfileslocation) && !xf_existfile(pathname))
    {
        xf_mkpath(trashfileslocation.text(), 0700);
        xf_mkpath(trashinfolocation.text(), 0700);
    }
    if (!RemoteDirectory::handles(pathname) && !xf_isdirectory(pathname))
    {
        xf_setwaitcursor(getApp(), END_CURSOR);
        MessageBox::error(this, BOX_OK, _("Error"), _("Folder %s doesn't exist"), pathname.text());
        return false;
    }
    if (!RemoteDirectory::handles(pathname) && !xf_isreadexecutable(pathname))
    {
        xf_setwaitcursor(getApp(), END_CURSOR);
        MessageBox::error(this, BOX_OK_SU, _("Error"), _(" Permission to: %s denied."), pathname.text());
        return false;
    }
    setActive();
    list->setDirectory(pathname);
    updatePath();
    updateLocation();
    dirpanel->setDirectory(list->getDirectory(), true);
    finishPathEditing();
    list->setFocus();
    xf_setwaitcursor(getApp(), END_CURSOR);
    return true;
}


long FilePanel::onCmdPaneNavigation(FXObject* sender, FXSelector sel, void* ptr)
{
    FXuint id = FXSELID(sel);
    if (id == ID_PANE_HISTORY)
    {
        FXMenuPane menu(this);
        int count = 0;
        if (list->backhist)
        {
            for (StringItem* item = list->backhist->getFirst(); item && count < 64;
                 item = list->backhist->getNext(item), count++)
            {
                FXString path = list->backhist->getString(item);
                new FXMenuCommand(&menu, path.substitute("&", "&&"), NULL, this, ID_PANE_HISTORY_FIRST + count);
            }
        }
        if (count)
        {
            setActive();
            xf_windowcolors(&menu);
            menu.create();
            int x, y;
            FXuint state;
            getRoot()->getCursorPosition(x, y, state);
            FXWindow* button = dynamic_cast<FXWindow*>(sender);
            if (button)
            {
                button->translateCoordinatesTo(x, y, getRoot(), 0, button->getHeight());
                x = FXCLAMP(0, x, FXMAX(0, getRoot()->getWidth() - menu.getDefaultWidth()));
            }
            menu.popup(NULL, x, y);
            getApp()->runModalWhileShown(&menu);
        }
        return 1;
    }
    if (id == ID_PANE_BACK || id == ID_PANE_FORWARD ||
        (id >= ID_PANE_HISTORY_FIRST && id <= ID_PANE_HISTORY_LAST))
    {
        FXbool forward = id == ID_PANE_FORWARD;
        StringList* history = forward ? list->forwardhist : list->backhist;
        int steps = (id >= ID_PANE_HISTORY_FIRST) ? id - ID_PANE_HISTORY_FIRST + 1 : 1;
        if (history && history->getNumItems() >= steps)
        {
            setActive();
            finishPathEditing();
            XFileExplorer* window = (XFileExplorer*)mainWindow;
            for (int i = 0; i < steps; i++)
            {
                if (forward)
                {
                    window->onCmdDirForward(sender, sel, ptr);
                }
                else
                {
                    window->onCmdDirBack(sender, sel, ptr);
                }
            }
        }
        return 1;
    }
    FXString path;
    switch (id)
    {
    case ID_PANE_UP:
        if (RemoteDirectory::isServer(list->getDirectory()))
        {
            path = RemoteDirectory::mediaParent(list->getDirectory());
            if (path.empty()) return 1;
            break;
        }
        path = FXPath::upLevel(list->getDirectory());
        break;
    case ID_PANE_HOME:
        path = FXSystem::getHomeDirectory();
        break;
    case ID_PANE_ROOT:
        path = ROOTDIR;
        break;
    case ID_PANE_DESKTOP:
        path = dirpanel->getDesktopDirectory();
        break;
    default:
        return 0;
    }
    navigatePane(path);
    return 1;
}


long FilePanel::onUpdPaneNavigation(FXObject* sender, FXSelector sel, void* ptr)
{
    FXbool enabled = true;
    switch (FXSELID(sel))
    {
    case ID_PANE_BACK:
    case ID_PANE_HISTORY:
        enabled = backhistGetNumItems() > 0;
        break;
    case ID_PANE_FORWARD:
        enabled = forwardhistGetNumItems() > 0;
        break;
    case ID_PANE_UP:
        enabled = RemoteDirectory::isServer(list->getDirectory()) ?
                  !RemoteDirectory::mediaParent(list->getDirectory()).empty() : list->getDirectory() != ROOTDIR;
        break;
    }
    sender->handle(this, FXSEL(SEL_COMMAND, enabled ? ID_ENABLE : ID_DISABLE), ptr);
    return 1;
}


void FilePanel::finishPathEditing()
{
    editingPath = false;
    if (pathAlwaysEditable(getApp(), name, list->getDirectory()))
    {
        pathedit->setText(list->getDirectory());
        pathedit->show();
        pathtext->hide();
        pathlink->hide();
    }
    else if (!RemoteDirectory::isServer(list->getDirectory()) &&
             paneBreadcrumbs(getApp(), name))
    {
        pathedit->hide();
        pathlink->show();
        pathtext->hide();
    }
    else
    {
        pathedit->hide();
        pathtext->show();
        pathlink->hide();
    }
    pathedit->getParent()->recalc();
}


long FilePanel::onCmdEditPath(FXObject* sender, FXSelector, void*)
{
    if (editingPath && sender != mainWindow)
    {
        finishPathEditing();
        list->setFocus();
        return 1;
    }
    setActive();
    editingPath = true;
    pathlink->hide();
    pathtext->hide();
    pathedit->setText(list->getDirectory());
    pathedit->show();
    // show() does not dirty the path row, so recalc it directly to lay out the editor
    pathedit->getParent()->recalc();
    pathedit->setFocus();
    pathedit->selectAll();
    return 1;
}


// Switch this panel's address bar between editable text and breadcrumbs
long FilePanel::onCmdTogglePathMode(FXObject*, FXSelector, void*)
{
    FXbool breadcrumbs = !paneBreadcrumbs(getApp(), name);
    getApp()->reg().writeUnsignedEntry(name.text(), "show_pathlinker", breadcrumbs);
    getApp()->reg().write();
    finishPathEditing();
    list->setFocus();
    return 1;
}


long FilePanel::onUpdTogglePathMode(FXObject* sender, FXSelector, void*)
{
    FXbool breadcrumbs = paneBreadcrumbs(getApp(), name);
    FXString tip = breadcrumbs ? _("Switch to Text Address") : _("Switch to Breadcrumbs");
    FXButton* button = dynamic_cast<FXButton*>(sender);
    if (button && button->getTipText() != tip)
    {
        button->setTipText(tip);
    }
    return 1;
}


long FilePanel::onCmdEnterPath(FXObject*, FXSelector, void*)
{
    FXString path = pathedit->getText();
    if (path.empty())
    {
        MessageBox::warning(this, BOX_OK, _("Warning"), _("File name is empty, operation cancelled"));
        pathedit->setFocus();
        return 1;
    }
    if (comparecase(path.left(7), "dlna://") == 0)
    {
        while (path.length() > 9 && path[path.length() - 1] == '/') path.trunc(path.length() - 1);
        if (!RemoteDirectory::isMedia(path))
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Invalid media server address."));
            pathedit->setFocus();
        }
        else if (!navigatePane(path))
        {
            pathedit->setFocus();
        }
        return 1;
    }
    FXString netpath;
    int network = resolveNetworkPath(path, netpath);
    if (network == 2)
    {
        finishPathEditing();
        return 1;
    }
    if (network < 0)
    {
        pathedit->setFocus();
        return 1;
    }
    path = (network > 0) ? netpath : xf_filefromuri(path);
    if (path == "~")
    {
        path = FXSystem::getHomeDirectory();
    }
    else if (path.find("~/") == 0)
    {
        path.replace(0, 1, FXSystem::getHomeDirectory());
    }
    if (!navigatePane(FXPath::absolute(list->getDirectory(), path)))
    {
        pathedit->setFocus();
    }
    return 1;
}


// Right-click menu of the path editor
long FilePanel::onPathPopup(FXObject*, FXSelector, void*)
{
    if (!pathedit->shown())
    {
        return 0;
    }
    FXMenuPane menu(this);
    new FXMenuCommand(&menu, _("C&ut"), minicuticon, pathedit, FXTextField::ID_CUT_SEL);
    new FXMenuCommand(&menu, _("&Copy"), minicopyicon, pathedit, FXTextField::ID_COPY_SEL);
    new FXMenuCommand(&menu, _("&Paste"), minipasteicon, pathedit, FXTextField::ID_PASTE_SEL);
    new FXMenuCommand(&menu, _("Paste and &Go"), minigotodiricon, this, ID_PATH_PASTE_GO);
    new FXMenuSeparator(&menu);
    new FXMenuCommand(&menu, _("Select &All"), NULL, pathedit, FXTextField::ID_SELECT_ALL);
    xf_windowcolors(&menu);
    menu.create();
    int x, y;
    FXuint state;
    getRoot()->getCursorPosition(x, y, state);
    menu.popup(NULL, x, y);
    getApp()->runModalWhileShown(&menu);
    pathedit->setFocus();
    return 1;
}


// Replace the path with the clipboard text and open it
long FilePanel::onCmdPathPasteGo(FXObject*, FXSelector, void*)
{
    pathedit->selectAll();
    pathedit->handle(this, FXSEL(SEL_COMMAND, FXTextField::ID_PASTE_SEL), NULL);
    return onCmdEnterPath(this, FXSEL(SEL_COMMAND, ID_ENTER_PATH), NULL);
}


long FilePanel::onPathKeyPress(FXObject*, FXSelector, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    if (event->code == KEY_Escape)
    {
        finishPathEditing();
        list->setFocus();
        return 1;
    }
    return 0;
}


long FilePanel::onCmdGoHome(FXObject* sender, FXSelector sel, void* ptr)
{
    current->list->setDirectory(homedir);
    current->list->setFocus();
    dirpanel->setDirectory(homedir, true);
    current->updatePath();
    updateLocation();
    appLog(APP_LOG_FILE_OPERATIONS, "directory-home", homedir);
    return 1;
}


// Go to trash directory
long FilePanel::onCmdGoTrash(FXObject* sender, FXSelector sel, void* ptr)
{
    current->list->setDirectory(trashfileslocation);
    current->list->setFocus();
    dirpanel->setDirectory(trashfileslocation, true);
    current->updatePath();
    updateLocation();
    appLog(APP_LOG_FILE_OPERATIONS, "directory-trash", trashfileslocation);
    return 1;
}


// Set the flag that allows one to stop the file list refresh
long FilePanel::onCmdStopListRefreshTimer(FXObject*, FXSelector, void*)
{
    stopListRefresh = true;

    return 0;
}


// Index of the only selected item when it is a folder that can be bulk renamed, -1 otherwise
int FilePanel::bulkRenameFolderItem() const
{
    if (list->getNumSelectedItems() != 1)
    {
        return -1;
    }
    for (int u = 0; u < list->getNumItems(); u++)
    {
        if (list->isItemSelected(u))
        {
            FXString name = list->getItemFilename(u);
            return (list->isItemDirectory(u) && name != ".." && name != ".") ? u : -1;
        }
    }
    return -1;
}

long FilePanel::onCmdContextRename(FXObject* sender, FXSelector sel, void* ptr)
{
    // Commands from the main window menus are sent to the left panel; use the active one
    if (current && current != this)
    {
        return current->handle(sender, sel, ptr);
    }
    const int count = list->getNumSelectedItems();
    if ((FXSELID(sel) == ID_CONTEXT_BULK_RENAME) && (count == 1))
    {
        // A single selected folder: bulk rename the items directly inside it
        int item = bulkRenameFolderItem();
        if (item < 0 || requiresMountedShare() || rejectInArchive())
        {
            return 1;
        }
        FXString folder = list->getItemPathname(item);
        if (!xf_iswritable(folder))
        {
            MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"), folder.text());
            return 1;
        }
        std::vector<FXString> names;
        FXbool hidden = list->shownHiddenFiles();
        DIR* dir = opendir(folder.text());
        if (dir)
        {
            struct dirent* entry;
            while ((entry = readdir(dir)) != NULL)
            {
                FXString name = entry->d_name;
                if (name == "." || name == ".." || (!hidden && name[0] == '.'))
                {
                    continue;
                }
                names.push_back(name);
            }
            closedir(dir);
        }
        if (names.empty())
        {
            MessageBox::information(this, BOX_OK, _("Bulk Rename"), _("Folder %s is empty"), folder.text());
            return 1;
        }
        std::sort(names.begin(), names.end(), [](const FXString& a, const FXString& b)
        {
            return xf_comparenat(a.text(), b.text(), true) < 0;
        });
        for (FXString& name : names)
        {
            name = folder + PATHSEPSTRING + name;
        }
        return bulkRename(sender, _("Rename"), names);
    }
    if ((FXSELID(sel) == ID_CONTEXT_RENAME) ? count == 1 : count > 1)
    {
        return onCmdFileMan(sender, FXSEL(SEL_COMMAND, ID_FILE_RENAME), ptr);
    }
    return 1;
}

long FilePanel::onUpdContextRename(FXObject* sender, FXSelector sel, void* ptr)
{
    if (current && current != this)
    {
        return current->handle(sender, sel, ptr);
    }
    if (dimInArchive(sender)) return 1;
    const int count = list->getNumSelectedItems();
    const FXbool enabled = (FXSELID(sel) == ID_CONTEXT_RENAME) ? count == 1 :
                           (count > 1 || bulkRenameFolderItem() >= 0);
    sender->handle(this, FXSEL(SEL_COMMAND, enabled ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}

// Rename several items with the bulk Rename dialog
long FilePanel::bulkRename(FXObject* sender, const FXString& title, const std::vector<FXString>& src)
{
    FileList* l = current->targetList();
    FXString source, target;
    File* f = NULL;
    int ret;
    const int num = src.size();

    // Read Rename Dialog geometry
    FXuint width = getApp()->reg().readUnsignedEntry("OPTIONS", "rename_width", 800);
    FXuint height = getApp()->reg().readUnsignedEntry("OPTIONS", "rename_height", 600);

    // Rename dialog
    RenameDialog* renamedialog = new RenameDialog(dialogOwner(), title, src, actionlist != NULL, width, height);
    renamedialog->execute(PLACEMENT_OWNER);

    // Rename files
    const std::vector<FXString>& tgt = renamedialog->getTargets();
    if (!tgt.empty())
    {
        getApp()->beginWaitCursor();

        f = new File(dialogOwner(), _("Rename Files"), RENAME, num);
        f->create();

        XFileExplorer* explorer = static_cast<XFileExplorer*>(mainWindow);
        explorer->beginFileOperationBatch(_("Rename"));

        // Loop on the multiple files
        for (int i = 0; i < num; i++)
        {
            // Individual source and target files
            source = src[i];
            target = tgt[i];

            if (target != "" && target != source)
            {
                FXString renamed;
                ret = f->rename(source, target, &renamed);

                // If source file is located at trash location, try to also remove the corresponding trashinfo file if it exists
                // Do it silently and don't report any error if it fails
                FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
                if (use_trash_can && !renamed.empty() && (source.left(trashfileslocation.length()) == trashfileslocation))
                {
                    xf_cleanuptrashinfo(source);
                }

                // If action is cancelled in progress dialog
                if (f->isCancelled())
                {
                    MessageBox::warning(dialogOwner(), BOX_OK, _("Warning"), _("Rename file operation cancelled!"));
                    break;
                }
                // An known error has occurred
                if (ret == -1)
                {
                    break;
                }

                // An unknown error has occurred
                if (ret == 0)
                {
                    MessageBox::error(dialogOwner(), BOX_OK, _("Error"),
                                      _("An error has occurred during the rename file operation!"));
                    break;
                }
            }
        }
        explorer->endFileOperationBatch();

        if (actionlist) current->refreshAfterAction(l);
        l->handle(sender, FXSEL(SEL_COMMAND, FileList::ID_DESELECT_ALL), NULL);

        getApp()->endWaitCursor();
        delete f;
    }

    // Write Rename Dialog geometry
    getApp()->reg().writeUnsignedEntry("OPTIONS", "rename_width", (FXuint)renamedialog->getWidth());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "rename_height", (FXuint)renamedialog->getHeight());
    getApp()->reg().write();

    delete renamedialog;
    return 1;
}

long FilePanel::onCmdFileToPlace(FXObject* sender, FXSelector sel, void* ptr)
{
    const FXuint id = FXSELID(sel);
    FilePanel* panel = current ? current : this;
    FXString target = (id == ID_FILE_COPY_HOME || id == ID_FILE_MOVE_HOME) ?
                      FXSystem::getHomeDirectory() : dirpanel->getDesktopDirectory();
    if (target.empty())
    {
        MessageBox::error(panel, BOX_OK, _("Error"), _("Unable to determine the destination folder."));
        return 1;
    }
    if (!xf_existfile(target))
    {
        MessageBox::error(panel, BOX_OK, _("Error"), _("Folder %s doesn't exist"), target.text());
        return 1;
    }
    if (!xf_isdirectory(target))
    {
        MessageBox::error(panel, BOX_OK, _("Error"), _("%s is not a folder"), target.text());
        return 1;
    }
    panel->placeTargetDir = target;
    const FXuint command = (id == ID_FILE_COPY_HOME || id == ID_FILE_COPY_DESKTOP) ? ID_FILE_COPY : ID_FILE_CUT;
    return panel->onCmdFileMan(sender, FXSEL(SEL_COMMAND, command), ptr);
}


// Copy/Move/Rename/Symlink file(s)
long FilePanel::onCmdFileMan(FXObject* sender, FXSelector sel, void* ptr)
{
    const FXString forcedTargetDir = placeTargetDir;
    placeTargetDir.clear();
    const FXbool pasting = fromPaste;
    fromPaste = false;
    if (requiresMountedShare()) return 0;
    FileList* l = current->targetList();
    int num;
    FXString src, targetdir, target, name, source;
    std::vector<FXString> sourcePaths;
    int firstitem = -1, lastitem = 0;

    l->setFocus();

    // Rename a single item in place
    if ((FXSELID(sel) == ID_FILE_RENAME) && !pasting && (l->getNumSelectedItems() == 1))
    {
        int index = l->getCurrentItem();
        if ((index < 0) || !l->isItemSelected(index))
        {
            for (index = 0; index < l->getNumItems(); index++)
            {
                if (l->isItemSelected(index))
                {
                    break;
                }
            }
        }
        if ((index < l->getNumItems()) && l->beginInlineRename(index))
        {
            return 1;
        }
    }

    // Confirmation dialog?
    FXbool ask_before_copy = getApp()->reg().readUnsignedEntry("OPTIONS", "ask_before_copy", true);

    // Copy suffix
    FXString copysuffix = getApp()->reg().readStringEntry("OPTIONS", "copysuffix", DEFAULT_COPY_SUFFIX);
    FXuint copysuffix_pos = getApp()->reg().readUnsignedEntry("OPTIONS", "copysuffix_pos", 0);

    // If we are we called from the paste command, get the parameters from the pointer
    if (pasting)
    {
        const TransferSelection* selection = static_cast<const TransferSelection*>(ptr);
        if (!selection) return 0;
        targetdir = selection->directory;
        sourcePaths = selection->sources;
        num = sourcePaths.size();

        // If no item in clipboard, return
        if (num <= 0)
        {
            return 0;
        }

        // If there is a selected directory in file panel, use it as target directory
        if (l->getNumSelectedItems() == 1)
        {
            int item = l->getCurrentItem();
            if (l->isItemDirectory(item))
            {
                targetdir = l->getItemPathname(item);
            }
        }
    }
    // Obtain the parameters from the file panel
    else
    {
        // Number of selected items
        num = l->getNumSelectedItems();

        // If no item, return
        if (num <= 0)
        {
            return 0;
        }

        // Possibly deselect the '..' directory
        deselectParentItem(l);

        // Obtain the list of source files and the target directory
        for (int u = 0; u < l->getNumItems(); u++)
        {
            if (l->isItemSelected(u))
            {
                if (firstitem < 0)
                {
                    firstitem = u;
                }
                lastitem = u;
                sourcePaths.push_back(l->getItemPathname(u));
            }
        }
        num = sourcePaths.size();
        if (!num) return 0;
        targetdir = current->next->list->getDirectory();

        if (!current->next->shown() || (FXSELID(sel) == ID_FILE_RENAME))
        {
            targetdir = current->targetDirectory();
        }
        if (!forcedTargetDir.empty())
        {
            targetdir = forcedTargetDir;
        }
    }

    for (const FXString& path : sourcePaths)
    {
        if (path.empty())
        {
            MessageBox::warning(this, BOX_OK, _("Warning"), _("The clipboard contains an invalid file path."));
            return 0;
        }
        src += path + "\n";
    }
    // Only copies leave an archive folder; nothing goes into one
    if (FXSELID(sel) != ID_FILE_COPY && FXSELID(sel) != ID_FILE_COPYTO && !pasting && rejectInArchive()) return 0;
    if (FXSELID(sel) == ID_FILE_RENAME && num > 1)
    {
        return bulkRename(sender, _("Rename"), sourcePaths);
    }

    // Number of items in the FileList
    int numitems = l->getNumItems();

    // Name and directory of the first source file
    source = sourcePaths.front();
    name = FXPath::name(source);
    FXString dir = FXPath::directory(source);

    // Initialize target name
    if (targetdir != ROOTDIR)
    {
        target = targetdir + PATHSEPSTRING;
    }
    else
    {
        target = targetdir;
    }

    // Configure the command, title, message, etc.
    FXIcon* icon = NULL;
    FXString command, title, message;
    if (FXSELID(sel) == ID_FILE_COPY)
    {
        command = "copy";
        title = _("Copy");
        icon = bigcopyicon;
        if (num == 1)
        {
            message = _("Copy ");
            message += source;
            if (xf_isfile(source))
            {
                target += name;
            }

            // Source and target are identical => add a suffix to the name
            FXString tgt = xf_cleanpath(target);                                                 // Remove trailing / if any
            if ((xf_isidentical(source, tgt) && (tgt != current->targetDirectory())) ||            // Check we are not within target
                (xf_isdirectory(source) && (source == tgt + PATHSEPSTRING + FXPath::name(source))))
            {
                target = xf_buildcopyname(source, xf_isdirectory(source), copysuffix, copysuffix_pos);
            }
        }
        else
        {
            message.format(_("Copy %s items from: %s"), FXStringVal(num).text(), dir.text());
        }
    }
    if (FXSELID(sel) == ID_FILE_RENAME)
    {
        command = "rename";
        title = _("Rename");
        icon = bigrenameicon;
        if (num == 1)
        {
            message = _("Rename ");
            message += name;
            target = name;
        }
    }
    if (FXSELID(sel) == ID_FILE_COPYTO)
    {
        command = "copy";
        title = _("Copy");
        icon = bigcopyicon;
        if (num == 1)
        {
            message = _("Copy ");
            message += source;
        }
        else
        {
            message.format(_("Copy %s items from: %s"), FXStringVal(num).text(), dir.text());
        }
    }
    if (FXSELID(sel) == ID_FILE_MOVETO)
    {
        command = "move";
        title = _("Move");
        icon = bigmoveicon;
        if (num == 1)
        {
            message = _("Move ");
            message += source;
            title = _("Move");
        }
        else
        {
            message.format(_("Move %s items from: %s"), FXStringVal(num).text(), dir.text());
        }
    }
    if (FXSELID(sel) == ID_FILE_CUT)
    {
        command = "move";
        title = _("Move");
        icon = bigmoveicon;
        if (num == 1)
        {
            message = _("Move ");
            message += source;
            if (xf_isfile(source))
            {
                target += name;
            }
            title = _("Move");
        }
        else
        {
            message.format(_("Move %s items from: %s"), FXStringVal(num).text(), dir.text());
        }
    }
    if (FXSELID(sel) == ID_FILE_SYMLINK || FXSELID(sel) == ID_LINK_OTHER_PANE)
    {
        command = "symlink";
        title = _("Symlink");
        icon = biglinktoicon;
        if (num == 1)
        {
            message = _("Symlink ");
            message += source;
            target += name;
        }
        else
        {
            message.format(_("Symlink %s items from: %s"), FXStringVal(num).text(), dir.text());
        }
    }

    // File operation dialog, if needed
    if (ask_before_copy || (source == target) || (FXSELID(sel) == ID_FILE_COPYTO) || (FXSELID(sel) == ID_FILE_MOVETO) ||
        (FXSELID(sel) == ID_FILE_RENAME) || (FXSELID(sel) == ID_FILE_SYMLINK))
    {
        if (num == 1) // One source
        {
            if (FXSELID(sel) == ID_FILE_RENAME)
            {
                if (operationdialogrename == NULL)
                {
                    operationdialogrename = new InputDialog(this, "", "", title, _("To:"), icon);
                }
                operationdialogrename->setTitle(title);
                operationdialogrename->setIcon(icon);
                operationdialogrename->setMessage(message);
                operationdialogrename->setText(target);

                if (xf_isdirectory(source)) // directory
                {
                    operationdialogrename->selectAll();
                }
                else
                {
                    int pos = target.rfind('.');
                    if (pos <= 0)
                    {
                        operationdialogrename->selectAll(); // no extension or dot file
                    }
                    else
                    {
                        operationdialogrename->setSelection(0, pos);
                    }
                }

                int rc = operationdialogrename->execute(PLACEMENT_CURSOR);
                target = operationdialogrename->getText();

                // Target name contains '/'
                if (target.contains(PATHSEPCHAR))
                {
                    MessageBox::warning(this, BOX_OK, _("Warning"),
                    _("The / character is not allowed in file or folder names, operation cancelled"));
                    return 0;
                }

                if (!rc)
                {
                    return 0;
                }
            }
            else
            {
                std::unique_ptr<BrowseInputDialog> ownedDialog;
                BrowseInputDialog* dlg = operationdialogsingle;
                if (actionlist)
                {
                    ownedDialog.reset(new BrowseInputDialog(dialogOwner(), "", "", title, _("To:"), icon,
                                                            BROWSE_INPUT_MIXED));
                    dlg = ownedDialog.get();
                }
                else if (operationdialogsingle == NULL)
                {
                    operationdialogsingle = dlg = new BrowseInputDialog(this, "", "", title, _("To:"), icon,
                                                                        BROWSE_INPUT_MIXED);
                }
                dlg->setTitle(title);
                dlg->setIcon(icon);
                dlg->setMessage(message);
                dlg->setText(target);

                // Select file name without path
                if (FXSELID(sel) == ID_FILE_SYMLINK)
                {
                    int pos = target.rfind(PATHSEPSTRING);
                    if (pos >= 0)
                    {
                        dlg->setSelection(pos + 1, target.length());
                    }
                }

                dlg->setDirectory(targetdir);
                int rc = dlg->execute(PLACEMENT_CURSOR);
                target = dlg->getText();
                if (!rc)
                {
                    return 0;
                }
            }
        }
        else // Multiple sources
        {
            if (FXSELID(sel) != ID_FILE_RENAME) // No such dialog for multiple rename
            {
                std::unique_ptr<BrowseInputDialog> ownedDialog;
                BrowseInputDialog* dlg = operationdialogmultiple;
                if (actionlist)
                {
                    ownedDialog.reset(new BrowseInputDialog(dialogOwner(), "", "", title, _("To folder:"), icon,
                                                            BROWSE_INPUT_FOLDER));
                    dlg = ownedDialog.get();
                }
                else if (operationdialogmultiple == NULL)
                {
                    operationdialogmultiple = dlg = new BrowseInputDialog(this, "", "", title, _("To folder:"), icon,
                                                                          BROWSE_INPUT_FOLDER);
                }
                dlg->setTitle(title);
                dlg->setIcon(icon);
                dlg->setMessage(message);
                dlg->setText(target);
                dlg->CursorEnd();
                dlg->setDirectory(targetdir);
                int rc = dlg->execute(PLACEMENT_CURSOR);
                target = dlg->getText();
                if (!rc)
                {
                    return 0;
                }
            }
        }
    }

    // Nothing entered
    if (target == "")
    {
        MessageBox::warning(this, BOX_OK, _("Warning"), _("File name is empty, operation cancelled"));
        return 0;
    }

    // Update target and target parent directory
    target = xf_filepath(target, FXSELID(sel) == ID_FILE_RENAME ? dir : current->targetDirectory());
    if (xf_isdirectory(target))
    {
        targetdir = target;
    }
    else
    {
        targetdir = FXPath::directory(target);
    }

    // Archive folders are read-only: their items can only be copied out
    if (ArchiveDirectory::handles(target) || ArchiveDirectory::handles(targetdir))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Archive folders are read-only."));
        return 0;
    }
    if (command != "copy")
    {
        for (const FXString& path : sourcePaths)
            if (ArchiveDirectory::contains(path))
            {
                MessageBox::error(this, BOX_OK, _("Error"),
                                  _("Archive folders are read-only. Their items can only be copied."));
                return 0;
            }
    }

    FXString operationDetails, loggedsrc = src;
    loggedsrc.trimEnd();
    operationDetails.format("operation=%s item_count=%d source=\"%s\" target=\"%s\"",
                            command.text(), num, loggedsrc.text(), target.text());
    appLog(APP_LOG_FILE_OPERATIONS, "operation-requested", operationDetails);

    // Target parent directory doesn't exist
    if (!xf_existfile(targetdir))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Folder %s doesn't exist"), targetdir.text());
        return 0;
    }

    // Target parent directory not writable
    if (!xf_iswritable(targetdir))
    {
        MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"), targetdir.text());
        return 0;
    }

    // Target parent directory is not a directory
    if (!xf_isdirectory(targetdir))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("%s is not a folder"), targetdir.text());
        return 0;
    }

    // Multiple sources and non existent destination
    if ((num > 1) && !xf_existfile(target))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Folder %s doesn't exist"), target.text());
        return 0;
    }

    // Multiple sources and target is a file
    if ((num > 1) && xf_isfile(target))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("%s is not a folder"), target.text());
        return 0;
    }

    // Target is a directory and is not writable
    if (xf_isdirectory(target) && !xf_iswritable(target))
    {
        MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"), target.text());
        return 0;
    }

    // Target is a file and its parent directory is not writable
    if (xf_isfile(target) && !xf_iswritable(targetdir))
    {
        MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"), targetdir.text());
        return 0;
    }

    if ((command == "copy" || command == "move") && xf_hasTransferStarter())
    {
        std::vector<TransferItem> items;
        for (const FXString& path : sourcePaths) items.push_back(TransferItem(path, target));
        return xf_startTransfer(dialogOwner(), command == "copy" ? COPY : MOVE, items) ? 1 : 0;
    }

    FXString hsourcesize;
    FXulong sourcesize = 0, tstart = 0;

    // One source
    File* f = NULL;
    int ret;
    if (num == 1)
    {
        // An empty source file name corresponds to the ".." file
        // Don't perform any file operation on it!
        if (source == "")
        {
            return 0;
        }

        // Wait cursor
        getApp()->beginWaitCursor();

        // File object
        if (command == "copy")
        {
            f = new File(this, _("Copy files"), COPY, num);
            f->create();

            // Get total source size and start time
            hsourcesize = f->sourcesize(sourcePaths, &sourcesize);
            tstart = xf_getcurrenttime();

            // If action is cancelled in progress dialog
            if (f->isCancelled())
            {
                f->hideProgressDialog();
                MessageBox::warning(this, BOX_OK, _("Warning"), _("Copy file operation cancelled!"));
                goto out;
            }

            // If target file is located at trash location, also create the corresponding trashinfo file
            // Do it silently and don't report any error if it fails
            FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
            if (use_trash_can && (target == trashfileslocation))
            {
                // Trash files path name
                FXString trashpathname = xf_create_trashpathname(source, trashfileslocation);

                // Adjust target name to get the _N suffix if any
                FXString trashtarget = target + PATHSEPSTRING + FXPath::name(trashpathname);

                // Create trashinfo file
                xf_create_trashinfo(source, trashpathname, trashfileslocation, trashinfolocation);

                // Copy source to trash target
                ret = f->copy(source, trashtarget, hsourcesize, sourcesize, tstart);
            }
            // Copy source to target
            else
            {
                ret = f->copy(source, target, hsourcesize, sourcesize, tstart);
            }

            // An unknown error has occurred
            if ((ret == 0) && !f->isCancelled())
            {
                f->hideProgressDialog();
                MessageBox::error(this, BOX_OK, _("Error"), _("An error has occurred during the copy file operation!"));
                goto out;
            }

            // If action is cancelled in progress dialog
            if (f->isCancelled())
            {
                f->hideProgressDialog();
                MessageBox::warning(this, BOX_OK, _("Warning"), _("Copy file operation cancelled!"));
                goto out;
            }
        }
        else if (command == "rename")
        {
            f = new File(this, _("Rename Files"), RENAME, num);
            f->create();
            FXString renamed;
            ret = f->rename(source, target, &renamed);

            // If source file is located at trash location, try to also remove the corresponding trashinfo file if it exists
            // Do it silently and don't report any error if it fails
            FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
            if (use_trash_can && !renamed.empty() && (source.left(trashfileslocation.length()) == trashfileslocation))
            {
                xf_cleanuptrashinfo(source);
            }
        }
        else if (command == "move")
        {
            f = new File(this, _("Move Files"), MOVE, num);
            f->create();

            // Get total source size and start time
            hsourcesize = f->sourcesize(sourcePaths, &sourcesize);
            tstart = xf_getcurrenttime();

            // If action is cancelled in progress dialog
            if (f->isCancelled())
            {
                f->hideProgressDialog();
                MessageBox::warning(this, BOX_OK, _("Warning"), _("Move file operation cancelled!"));
                goto out;
            }

            // If target file is located at trash location, also create the corresponding trashinfo file
            // Do it silently and don't report any error if it fails
            FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
            if (use_trash_can && (target == trashfileslocation))
            {
                // Trash files path name
                FXString trashpathname = xf_create_trashpathname(source, trashfileslocation);

                // Adjust target name to get the _N suffix if any
                FXString trashtarget = target + PATHSEPSTRING + FXPath::name(trashpathname);

                // Create trashinfo file
                xf_create_trashinfo(source, trashpathname, trashfileslocation, trashinfolocation);

                // Move source to trash target
                ret = f->fmove(source, trashtarget, hsourcesize, sourcesize, tstart);
            }
            // Move source to target
            else
            {
                ret = f->fmove(source, target, hsourcesize, sourcesize, tstart);
            }

            // If source file is located at trash location, try to also remove the corresponding trashinfo file if it exists
            // Do it silently and don't report any error if it fails
            if (use_trash_can && ret && (source.left(trashfileslocation.length()) == trashfileslocation))
            {
                xf_cleanuptrashinfo(source);
            }

            // An unknown error has occurred
            if ((ret == 0) && !f->isCancelled())
            {
                f->hideProgressDialog();
                MessageBox::error(this, BOX_OK, _("Error"), _("An error has occurred during the move file operation!"));
                goto out;
            }

            // If action is cancelled in progress dialog
            if (f->isCancelled())
            {
                f->hideProgressDialog();
                MessageBox::warning(this, BOX_OK, _("Warning"), _("Move file operation cancelled!"));
                goto out;
            }
        }
        else if (command == "symlink")
        {
            f = new File(this, _("Symlink"), SYMLINK, num);
            f->create();
            f->symlink(source, target);
        }
        // Shouldn't happen
        else
        {
            exit(EXIT_FAILURE);
        }

        getApp()->endWaitCursor();
        delete f;
    }
    // Multiple sources
    else if (num > 1)
    {
        // Wait cursor
        getApp()->beginWaitCursor();

        // File object
        if (command == "copy")
        {
            f = new File(this, _("Copy Files"), COPY, num);
            f->create();

            // Get total source size and start time
            hsourcesize = f->sourcesize(sourcePaths, &sourcesize);
            tstart = xf_getcurrenttime();

            // If action is cancelled in progress dialog
            if (f->isCancelled())
            {
                f->hideProgressDialog();
                MessageBox::warning(this, BOX_OK, _("Warning"), _("Copy file operation cancelled!"));
                goto out;
            }
        }
        else if (command == "move")
        {
            f = new File(this, _("Move Files"), MOVE, num);
            f->create();

            // Get total source size
            hsourcesize = f->sourcesize(sourcePaths, &sourcesize);
            tstart = xf_getcurrenttime();

            // If action is cancelled in progress dialog
            if (f->isCancelled())
            {
                f->hideProgressDialog();
                MessageBox::warning(this, BOX_OK, _("Warning"), _("Move file operation cancelled!"));
                goto out;
            }
        }
        else if (command == "symlink")
        {
            f = new File(this, _("Symlink"), SYMLINK, num);
            f->create();
        }
        // Shouldn't happen
        else
        {
            exit(EXIT_FAILURE);
        }

        // Initialize file list stop refresh timer and flag
        stopListRefresh = false;
        getApp()->addTimeout(this, ID_STOP_LIST_REFRESH_TIMER, STOP_LIST_REFRESH_INTERVAL);

        // Loop on the multiple files
        for (int i = 0; i < num; i++)
        {
            // Stop refreshing the file list if file operation is long and has many files
            // This avoids flickering and speeds up things a bit
            if (stopListRefresh && (i > STOP_LIST_REFRESH_NBMAX))
            {
                // Force a last refresh if current panel is destination
                if (current->getDirectory() == targetdir)
                {
                    current->list->onCmdRefresh(0, 0, 0);
                }

                // Force a last refresh if next panel is destination
                if (next->getDirectory() == targetdir)
                {
                    next->list->onCmdRefresh(0, 0, 0);
                }

                // Tell the dir and file list to not refresh anymore
                setAllowRefresh(false);
                next->setAllowRefresh(false);
                dirpanel->setAllowDirsizeRefresh(false);

                // Don't need to stop again
                stopListRefresh = false;
            }

            source = sourcePaths[i];

            // File could have already been moved above in the tree
            if (!xf_existfile(source))
            {
                continue;
            }

            // An empty file name corresponds to the ".." file (why?)
            // Don't perform any file operation on it!
            if (source != "")
            {
                if (command == "copy")
                {
                    // If target file is located at trash location, also create the corresponding trashinfo file
                    // Do it silently and don't report any error if it fails
                    FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
                    if (use_trash_can && (target == trashfileslocation))
                    {
                        // Trash files path name
                        FXString trashpathname = xf_create_trashpathname(source, trashfileslocation);

                        // Adjust target name to get the _N suffix if any
                        FXString trashtarget = target + PATHSEPSTRING + FXPath::name(trashpathname);

                        // Create trashinfo file
                        xf_create_trashinfo(source, trashpathname, trashfileslocation, trashinfolocation);

                        // Copy source to trash target
                        ret = f->copy(source, trashtarget, hsourcesize, sourcesize, tstart);
                    }
                    // Copy source to target
                    else
                    {
                        ret = f->copy(source, target, hsourcesize, sourcesize, tstart);
                    }

                    // An known error has occurred
                    if (ret == -1)
                    {
                        f->hideProgressDialog();
                        break;
                    }

                    // An unknown error has occurred
                    if ((ret == 0) && !f->isCancelled())
                    {
                        f->hideProgressDialog();
                        MessageBox::error(this, BOX_OK, _("Error"),
                                          _("An error has occurred during the copy file operation!"));
                        break;
                    }

                    // If action is cancelled in progress dialog
                    if (f->isCancelled())
                    {
                        f->hideProgressDialog();
                        MessageBox::warning(this, BOX_OK, _("Warning"), _("Copy file operation cancelled!"));
                        break;
                    }
                }
                else if (command == "move")
                {
                    // If target file is located at trash location, also create the corresponding trashinfo file
                    // Do it silently and don't report any error if it fails
                    FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
                    if (use_trash_can && (target == trashfileslocation))
                    {
                        // Trash files path name
                        FXString trashpathname = xf_create_trashpathname(source, trashfileslocation);

                        // Adjust target name to get the _N suffix if any
                        FXString trashtarget = target + PATHSEPSTRING + FXPath::name(trashpathname);

                        // Create trashinfo file
                        xf_create_trashinfo(source, trashpathname, trashfileslocation, trashinfolocation);

                        // Move source to trash target
                        ret = f->fmove(source, trashtarget, hsourcesize, sourcesize, tstart);
                    }
                    // Move source to target
                    else
                    {
                        ret = f->fmove(source, target, hsourcesize, sourcesize, tstart);
                    }

                    // If source file is located at trash location, try to also remove the corresponding trashinfo file if it exists
                    // Do it silently and don't report any error if it fails
                    if (use_trash_can && ret && (source.left(trashfileslocation.length()) == trashfileslocation))
                    {
                        xf_cleanuptrashinfo(source);
                    }

                    // An known error has occurred
                    if (ret == -1)
                    {
                        f->hideProgressDialog();
                        break;
                    }

                    // An unknown error has occurred
                    if ((ret == 0) && !f->isCancelled())
                    {
                        f->hideProgressDialog();
                        MessageBox::error(this, BOX_OK, _("Error"),
                                          _("An error has occurred during the move file operation!"));
                        break;
                    }

                    // If action is cancelled in progress dialog
                    if (f->isCancelled())
                    {
                        f->hideProgressDialog();
                        MessageBox::warning(this, BOX_OK, _("Warning"), _("Move file operation cancelled!"));
                        break;
                    }
                }
                else if (command == "symlink")
                {
                    ret = f->symlink(source, target);

                    // An known error has occurred
                    if (ret == -1)
                    {
                        f->hideProgressDialog();
                        break;
                    }

                    // An unknown error has occurred
                    if ((ret == 0) && !f->isCancelled())
                    {
                        f->hideProgressDialog();
                        MessageBox::error(this, BOX_OK, _("Error"),
                                          _("An error has occurred during the symlink operation!"));
                        break;
                    }

                    // If action is cancelled in progress dialog
                    if (f->isCancelled())
                    {
                        f->hideProgressDialog();
                        MessageBox::warning(this, BOX_OK, _("Warning"), _("Symlink operation cancelled!"));
                        break;
                    }
                }
                // Shouldn't happen
                else
                {
                    exit(EXIT_FAILURE);
                }
            }
        }

        // Reinit timer and refresh flags
out:
        getApp()->removeTimeout(this, ID_STOP_LIST_REFRESH_TIMER);
        current->setAllowRefresh(true);
        next->setAllowRefresh(true);
        dirpanel->setAllowDirsizeRefresh(true);

        getApp()->endWaitCursor();
        delete f;
    }

    if (actionlist)
    {
        current->refreshAfterAction(l);
    }
    else
    {
        next->onCmdRefresh(0, 0, 0);
        current->onCmdRefresh(0, 0, 0);
    }

    // Enable previous or last selected item for keyboard navigation
    if (((FXSELID(sel) == ID_FILE_MOVETO) || (FXSELID(sel) == ID_FILE_RENAME)) &&
        (l->getNumItems() < numitems))
    {
        firstitem = (firstitem < 1) ? 0 : firstitem - 1;
        if (l->getNumItems() > 0)
        {
            firstitem = FXMIN(firstitem, l->getNumItems() - 1);
            l->enableItem(firstitem);
            l->setCurrentItem(firstitem);
        }
    }
    else if (l->getNumItems() > 0)
    {
        lastitem = FXMIN(lastitem, l->getNumItems() - 1);
        l->enableItem(lastitem);
        l->setCurrentItem(lastitem);
    }

    return 1;
}


// Rename the item edited in place in the file list
long FilePanel::onCmdInlineRename(FXObject*, FXSelector, void* ptr)
{
    // The edited list is this panel's own, unless the rename comes from another list through handleOnList()
    FileList* l = targetList();
    if (!ptr || requiresMountedShare() || rejectInArchive())
    {
        return 1;
    }
    FXString name = *((FXString*)ptr);
    FXString item = l->getInlineEditItem();
    if (item.empty())
    {
        return 1;
    }
    FXString source = FXPath::absolute(l->getDirectory(), item);
    const int index = l->getInlineEditIndex();
    const FXbool search = (l->getListType() & FILELIST_SEARCH) != 0;
    const FXbool intrash = l->isInTrash();
    if (search || intrash)
    {
        if ((index < 0) || (index >= l->getNumItems()) || (l->getItemFilename(index) != item))
        {
            return 1;
        }
        source = l->getItemPathname(index);
    }
    if (name.empty() || (name == FXPath::name(source)))
    {
        return 1;
    }
    if ((name == ".") || (name == "..") || (name.find(PATHSEPCHAR) >= 0))
    {
        MessageBox::error(dialogOwner(), BOX_OK, _("Error"), _("Invalid file name: %s"), name.text());
        return 1;
    }
    FXString targetdir = FXPath::directory(source);
    FXString target = FXPath::absolute(targetdir, name);

    FXString operationDetails;
    operationDetails.format("operation=rename item_count=1 source=\"%s\" target=\"%s\"", source.text(),
                            target.text());
    appLog(APP_LOG_FILE_OPERATIONS, "operation-requested", operationDetails);

    if (!xf_iswritable(targetdir))
    {
        MessageBox::error(dialogOwner(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"),
                          targetdir.text());
        return 1;
    }

    File* f = new File(dialogOwner(), _("Rename Files"), RENAME, 1);
    f->create();
    FXString renamed;
    const int ret = f->rename(source, target, &renamed);
    // Skip, cancel and error leave the row pointing at the original file (H-15)
    const FXbool renamedDone = (ret == true) && !renamed.empty();

    // Also remove the corresponding trashinfo file, silently
    FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
    if (use_trash_can && renamedDone && (source.left(trashfileslocation.length()) == trashfileslocation))
    {
        if (!xf_renametrashinfo(source, renamed))
        {
            xf_cleanuptrashinfo(source);
        }
    }
    delete f;

    if (search)
    {
        if (renamedDone)
        {
            l->setSearchResultPath(index, renamed);
        }
    }
    else
    {
        next->onCmdRefresh(0, 0, 0);
        onCmdRefresh(0, 0, 0);
    }

    // Keep the renamed item selected
    FXString selected = renamedDone ? renamed : source;
    for (int u = 0; u < l->getNumItems(); u++)
    {
        if (l->getItemPathname(u) == selected)
        {
            l->killSelection();
            l->selectItem(u);
            l->setCurrentItem(u);
            l->setAnchorItem(u);
            l->makeItemVisible(u);
            break;
        }
    }
    return 1;
}


// Trash files from the file list or the tree list
long FilePanel::onCmdFileTrash(FXObject*, FXSelector, void*)
{
    FileList* l = current->targetList();
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    int firstitem = 0;
    File* f = NULL;

    l->setFocus();
    FXString dir = current->targetDirectory();

    deselectParentItem(l);
    vector_FXString paths = selectedRemovalPaths(l);
    if (paths.empty()) return 0;
    TrashSelection selection = xf_trashselection(paths);
    if (selection != TrashSelection::Available)
    {
        if (xf_confirmtrashdelete(dialogOwner(), selection, paths))
            return deleteSelectedFiles(&paths);
        return 0;
    }

    FXbool confirm_trash = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_trash", true);

    // If we don't have permission to write to the parent folders
    if (!checkTargetParents(l))
    {
        return 0;
    }

    // If we don't have permission to write to the trash directory
    if (!xf_iswritable(trashfileslocation))
    {
        MessageBox::error(dialogOwner(), BOX_OK_SU, _("Error"),
                          _("Can't write to trash location %s: Permission denied"), trashfileslocation.text());
        return 0;
    }

    // Items number in the file list
    int num = l->getNumSelectedItems();

    // If nothing selected, return
    if (num == 0)
    {
        return 0;
    }
    FXString trashDetails;
    trashDetails.format("item_count=%d directory=\"%s\"", num, dir.text());
    appLog(APP_LOG_FILE_OPERATIONS, "trash-requested", trashDetails);
    for (int u = 0; u < l->getNumItems(); u++)
    {
        if (l->isItemSelected(u))
        {
            appLog(APP_LOG_FILE_OPERATIONS, "trash-item", l->getItemPathname(u));
        }
    }
    // If exist selected files, use them
    if (num >= 1)
    {
        if (confirm_trash)
        {
            FXString message;
            if (num == 1)
            {
                FXString pathname;
                for (int u = 0; u < l->getNumItems(); u++)
                {
                    if (l->isItemSelected(u))
                    {
                        pathname = l->getItemPathname(u);
                    }
                }
                if (xf_isdirectory(pathname))
                {
                    message.format(_("Move folder %s to trash can?"), pathname.text());
                }
                else
                {
                    message.format(_("Move file %s to trash can?"), pathname.text());
                }
            }
            else
            {
                message.format(_("Move %s selected items to trash can?"), FXStringVal(num).text());
            }

            MessageBox box(dialogOwner(), _("Confirm Trash"), message, bigdeleteicon,
                           BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);
            if (box.execute(PLACEMENT_CURSOR) != BOX_CLICKED_OK)
            {
                return 0;
            }
        }

        // Wait cursor
        getApp()->beginWaitCursor();

        // File object
        f = new File(dialogOwner(), _("Move to Trash"), DELETE, num);
        f->create();
        l->setAllowRefresh(false);

        // Overwrite initialisations
        FXbool overwrite = false;
        FXbool overwrite_all = false;
        FXbool skip_all = false;

        // Delete selected files
        FXString filename, pathname;
        int i = 0;
        stopListRefresh = false;
        for (int u = 0; u < l->getNumItems(); u++)
        {
            if (l->isItemSelected(u))
            {
                // Get index of first selected item
                if (firstitem == 0)
                {
                    firstitem = u;
                }

                // Stop refreshing the dirsize in dirpanel
                // when there are many files to delete
                i++;
                if (!stopListRefresh && (i > STOP_LIST_REFRESH_NBMAX))
                {
                    dirpanel->setAllowDirsizeRefresh(false);
                    stopListRefresh = true;
                }

                // Get file name and path
                filename = l->getItemFilename(u);
                pathname = l->getItemPathname(u);

                // If we don't have permission to write to the file
                if (!xf_iswritable(pathname))
                {
                    // Overwrite dialog if necessary
                    if (!(overwrite_all | skip_all))
                    {
                        f->hideProgressDialog();
                        FXString msg;
                        msg.format(_("File %s is write-protected, move it anyway to trash can?"), pathname.text());

                        if (num == 1)
                        {
                            OverwriteBox* dlg = new OverwriteBox(dialogOwner(), _("Confirm Trash"), msg,
                                                                 OVWBOX_SINGLE_FILE);
                            FXuint answer = dlg->execute(PLACEMENT_OWNER);
                            delete dlg;
                            if (answer == 1)
                            {
                                overwrite = true;
                            }
                            else
                            {
                                goto end;
                            }
                        }
                        else
                        {
                            OverwriteBox* dlg = new OverwriteBox(dialogOwner(), _("Confirm Trash"), msg);
                            FXuint answer = dlg->execute(PLACEMENT_OWNER);
                            delete dlg;
                            switch (answer)
                            {
                            // Cancel
                            case 0:
                                goto end;
                                break;

                            // Overwrite
                            case 1:
                                overwrite = true;
                                break;

                            // Overwrite all
                            case 2:
                                overwrite_all = true;
                                break;

                            // Skip
                            case 3:
                                overwrite = false;
                                break;

                            // Skip all
                            case 4:
                                skip_all = true;
                                break;
                            }
                        }
                    }
                    if ((overwrite | overwrite_all) && !skip_all)
                    {
                        // Caution!! Don't delete parent directory!!
                        if (filename != "..")
                        {
                            // Trash files path name
                            FXString itemtrashfiles, itemtrashinfo, itemtopdir;
                            xf_trashfor(pathname, itemtrashfiles, itemtrashinfo, itemtopdir);
                            FXString trashpathname = xf_create_trashpathname(pathname, itemtrashfiles);

                            // Create trashinfo file
                            if (xf_create_trashinfo(pathname, trashpathname, itemtrashfiles, itemtrashinfo, itemtopdir) != 0)
                            {
                                f->hideProgressDialog();
                                MessageBox::error(dialogOwner(), BOX_OK, _("Error"),
                                                  _("Cannot save restore information for %s"), pathname.text());
                                break;
                            }

                            // Move file to trash files location
                            int ret = f->fmove(pathname, trashpathname);

                            // An error has occurred
                            if (ret <= 0 || f->isCancelled())
                            {
                                xf_cleanuptrashinfo(trashpathname);
                                if ((ret == 0) && !f->isCancelled())
                                {
                                    f->hideProgressDialog();
                                    MessageBox::error(dialogOwner(), BOX_OK, _("Error"),
                                                      _("An error has occurred during the move to trash operation!"));
                                    break;
                                }
                            }
                        }
                    }
                    f->showProgressDialog();
                }
                // If we have permission to write
                else
                {
                    // Caution!! Don't delete parent directory!!
                    if (filename != "..")
                    {
                        // Trash files path name
                        FXString itemtrashfiles, itemtrashinfo, itemtopdir;
                        xf_trashfor(pathname, itemtrashfiles, itemtrashinfo, itemtopdir);
                        FXString trashpathname = xf_create_trashpathname(pathname, itemtrashfiles);

                        // Create trashinfo file
                        if (xf_create_trashinfo(pathname, trashpathname, itemtrashfiles, itemtrashinfo, itemtopdir) != 0)
                        {
                            f->hideProgressDialog();
                            MessageBox::error(dialogOwner(), BOX_OK, _("Error"),
                                              _("Cannot save restore information for %s"), pathname.text());
                            break;
                        }

                        // Move file to trash files location
                        int ret = f->fmove(pathname, trashpathname);

                        // An error has occurred
                        if (ret <= 0 || f->isCancelled())
                        {
                            xf_cleanuptrashinfo(trashpathname);
                            if ((ret == 0) && !f->isCancelled())
                            {
                                f->hideProgressDialog();
                                MessageBox::error(dialogOwner(), BOX_OK, _("Error"),
                                                  _("An error has occurred during the move to trash operation!"));
                                break;
                            }
                        }
                    }
                    // If action is cancelled in progress dialog
                    if (f->isCancelled())
                    {
                        f->hideProgressDialog();
                        MessageBox::warning(dialogOwner(), BOX_OK, _("Warning"),
                                            _("Move to trash file operation cancelled!"));
                        break;
                    }
                }
            }
        }
end:
        getApp()->endWaitCursor();
        delete f;
    }
    // Force FilePanel and DirPanel refresh
    l->setAllowRefresh(true);
    stopListRefresh = false;
    dirpanel->setAllowDirsizeRefresh(true);
    refreshAfterAction(l);

    // Enable last item before the first selected item (for keyboard navigation)
    if (l->getNumItems() > 0)
    {
        firstitem = FXCLAMP(0, firstitem - 1, l->getNumItems() - 1);
        l->enableItem(firstitem);
        l->setCurrentItem(firstitem);
    }

    return 1;
}


// Restore files from trash can
long FilePanel::onCmdFileRestore(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    int firstitem = 0;
    File* f = NULL;

    current->list->setFocus();
    FXString dir = current->list->getDirectory();
    FXbool confirm_trash = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_trash", true);

    // Items number in the file list
    int num = current->list->getNumSelectedItems();

    // If nothing selected, return
    if (num == 0)
    {
        return 0;
    }
    // If exist selected files, use them
    else if (num >= 1)
    {
        // Possibly deselect the '..' directory
        if (current->list->isItemSelected(0))
        {
            current->list->deselectItem(0);
        }

        // Wait cursor
        getApp()->beginWaitCursor();

        // File object
        f = new File(this, _("Restore From Trash"), DELETE, num);
        f->create();
        list->setAllowRefresh(false);

        // Restore (i.e. move to their original location) selected files
        FXString filename, pathname;
        int i = 0;
        stopListRefresh = false;
        for (int u = 0; u < current->list->getNumItems(); u++)
        {
            if (current->list->isItemSelected(u))
            {
                // Get index of first selected item
                if (firstitem == 0)
                {
                    firstitem = u;
                }

                // Stop refreshing the dirsize in dirpanel
                // when there are many files to delete
                i++;
                if (!stopListRefresh && (i > STOP_LIST_REFRESH_NBMAX))
                {
                    dirpanel->setAllowDirsizeRefresh(false);
                    stopListRefresh = true;
                }

                // Get file name and path
                filename = current->list->getItemFilename(u);
                pathname = current->list->getItemPathname(u);

                // Don't restore '..' directory
                if (filename != "..")
                {
                    TrashLocation location;
                    FXString origpathname = "";
                    FXString deleted, trashinfopathname;
                    if (xf_trashlocation(pathname, location))
                        xf_readtrashinfo(pathname, location, origpathname, deleted, trashinfopathname);

                    // Confirm restore dialog
                    if (confirm_trash && (u == firstitem))
                    {
                        FXString message;
                        if (num == 1)
                        {
                            if (xf_isdirectory(pathname))
                            {
                                message.format(_("Restore folder %s to its original location %s ?"), filename.text(),
                                               origpathname.text());
                            }
                            else
                            {
                                message.format(_("Restore file %s to its original location %s ?"), filename.text(),
                                               origpathname.text());
                            }
                        }
                        else
                        {
                            message.format(_("Restore %s selected items to their original locations?"),
                                           FXStringVal(num).text());
                        }
                        f->hideProgressDialog();
                        MessageBox box(this, _("Confirm Restore"), message, bigrestoreicon,
                                       BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);
                        if (box.execute(PLACEMENT_CURSOR) != BOX_CLICKED_OK)
                        {
                            getApp()->endWaitCursor();
                            delete f;
                            list->setAllowRefresh(true);
                            return 0;
                        }
                        f->showProgressDialog();
                    }

                    if (origpathname == "")
                    {
                        f->hideProgressDialog();
                        MessageBox::error(this, BOX_OK, _("Error"), _("Restore information not available for %s"),
                                          pathname.text());
                        goto end;
                    }

                    // If parent dir of the original location does not exist
                    FXString origparentdir = FXPath::directory(origpathname);
                    if (!xf_existfile(origparentdir))
                    {
                        // Ask the user if he wants to create it
                        f->hideProgressDialog();
                        FXString message;
                        message.format(_("Parent folder %s does not exist, do you want to create it?"),
                                       origparentdir.text());
                        MessageBox box(this, _("Confirm Restore"), message, bigrestoreicon,
                                       BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);
                        if (box.execute(PLACEMENT_CURSOR) != BOX_CLICKED_OK)
                        {
                            goto end;
                        }
                        else
                        {
                            errno = 0;
                            int ret = xf_mkpath(origparentdir.text(), 0755);
                            int errcode = errno;
                            if (ret == -1)
                            {
                                f->hideProgressDialog();
                                if (errcode)
                                {
                                    MessageBox::error(this, BOX_OK, _("Error"), _("Can't create folder %s: %s"),
                                                      origparentdir.text(), strerror(errcode));
                                }
                                else
                                {
                                    MessageBox::error(this, BOX_OK, _("Error"), _("Can't create folder %s"),
                                                      origparentdir.text());
                                }
                                goto end;
                            }
                            f->showProgressDialog();
                        }
                    }

                    // Move file to original location (with restore option)
                    int ret = f->frestore(pathname, origpathname);

                    // An error has occurred
                    if ((ret == 0) && !f->isCancelled())
                    {
                        f->hideProgressDialog();
                        MessageBox::error(this, BOX_OK, _("Error"),
                                          _("An error has occurred during the restore from trash operation!"));
                        goto end;
                    }

                    xf_cleanuptrashinfo(pathname);
                }
                // If action is cancelled in progress dialog
                if (f->isCancelled())
                {
                    f->hideProgressDialog();
                    MessageBox::warning(this, BOX_OK, _("Warning"), _("Restore from trash file operation cancelled!"));
                    goto end;
                }
            }
        }
end:
        getApp()->endWaitCursor();
        delete f;
    }
    // Force FilePanel and DirPanel refresh
    list->setAllowRefresh(true);
    stopListRefresh = false;
    dirpanel->setAllowDirsizeRefresh(true);
    onCmdRefresh(0, 0, 0);

    // Enable last item before the first selected item (for keyboard navigation)
    firstitem = (firstitem < 1) ? 0 : firstitem - 1;
    current->list->enableItem(firstitem);
    current->list->setCurrentItem(firstitem);

    return 1;
}


// Definitively delete files from the file list or the tree list (no trash can)
long FilePanel::onCmdFileDelete(FXObject*, FXSelector, void*)
{
    return deleteSelectedFiles();
}

long FilePanel::deleteSelectedFiles(const vector_FXString* confirmedPaths)
{
    FileList* l = current->targetList();
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    if (confirmedPaths && selectedRemovalPaths(l) != *confirmedPaths)
    {
        appLog(APP_LOG_ERRORS, "permanent-delete-selection-changed");
        MessageBox::warning(dialogOwner(), BOX_OK, _("Warning"), _("The selection changed. No items were deleted."));
        return 0;
    }
    int firstitem = 0;
    File* f = NULL;

    l->setFocus();
    FXString dir = current->targetDirectory();

    FXbool confirm_del = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_delete", true);
    FXbool confirm_del_emptydir = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_delete_emptydir", true);

    // If we don't have permission to write to the parent folders
    if (!checkTargetParents(l))
    {
        return 0;
    }

    // Items number in the file list
    int num = l->getNumSelectedItems();

    // If nothing selected, return
    if (num == 0)
    {
        return 0;
    }
    FXString deleteDetails;
    deleteDetails.format("item_count=%d directory=\"%s\"", num, dir.text());
    appLog(APP_LOG_FILE_OPERATIONS, "permanent-delete-requested", deleteDetails);
    for (int u = 0; u < l->getNumItems(); u++)
    {
        if (l->isItemSelected(u))
        {
            appLog(APP_LOG_FILE_OPERATIONS, "permanent-delete-item", l->getItemPathname(u));
        }
    }
    // If exist selected files, use them
    if (num >= 1)
    {
        // Possibly deselect the '..' directory
        deselectParentItem(l);

        if (confirm_del && !confirmedPaths)
        {
            FXString message;
            if (num == 1)
            {
                FXString pathname;
                for (int u = 0; u < l->getNumItems(); u++)
                {
                    if (l->isItemSelected(u))
                    {
                        pathname = l->getItemPathname(u);
                    }
                }
                if (xf_isdirectory(pathname))
                {
                    message.format(_("Definitively delete folder %s ?"), pathname.text());
                }
                else
                {
                    message.format(_("Definitively delete file %s ?"), pathname.text());
                }
            }
            else
            {
                message.format(_("Definitively delete %s selected items?"), FXStringVal(num).text());
            }
            MessageBox box(dialogOwner(), _("Confirm Delete"), message, bigdeletepermicon,
                           BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);
            if (box.execute(PLACEMENT_CURSOR) != BOX_CLICKED_OK)
            {
                return 0;
            }
        }
        // Wait cursor
        getApp()->beginWaitCursor();

        // File object
        f = new File(dialogOwner(), _("Delete Files"), DELETE, num);
        f->create();
        l->setAllowRefresh(false);

        // Overwrite initialisations
        FXbool overwrite = false;
        FXbool overwrite_all = false;
        FXbool skip_all = false;
        FXbool ask_del_empty = true;
        FXbool skip_all_del_emptydir = false;

        // Delete selected files
        FXString filename, pathname;
        int i = 0;
        stopListRefresh = false;
        for (int u = 0; u < l->getNumItems(); u++)
        {
            if (l->isItemSelected(u))
            {
                // Get index of first selected item
                if (firstitem == 0)
                {
                    firstitem = u;
                }

                // Stop refreshing the dirsize in dirpanel
                // when there are many files to delete
                i++;
                if (!stopListRefresh && (i > STOP_LIST_REFRESH_NBMAX))
                {
                    dirpanel->setAllowDirsizeRefresh(false);
                    stopListRefresh = true;
                }

                // Get file name and path
                filename = l->getItemFilename(u);
                pathname = l->getItemPathname(u);

                // Confirm empty directory deletion
                if (confirm_del & confirm_del_emptydir & ask_del_empty)
                {
                    if ((xf_isemptydir(pathname) == 0) && !xf_islink(pathname))
                    {
                        if (skip_all_del_emptydir)
                        {
                            continue;
                        }

                        f->hideProgressDialog();
                        FXString msg;
                        msg.format(_("Folder %s is not empty, delete it anyway?"), pathname.text());

                        if (num == 1)
                        {
                            OverwriteBox* dlg = new OverwriteBox(dialogOwner(), _("Confirm Delete"), msg,
                                                                 OVWBOX_SINGLE_FILE);
                            FXuint answer = dlg->execute(PLACEMENT_OWNER);
                            delete dlg;

                            if (answer == 0)
                            {
                                goto end;
                            }
                        }
                        else
                        {
                            OverwriteBox* dlg = new OverwriteBox(dialogOwner(), _("Confirm Delete"), msg);
                            FXuint answer = dlg->execute(PLACEMENT_OWNER);
                            delete dlg;
                            switch (answer)
                            {
                            // Cancel
                            case 0:
                                goto end;
                                break;

                            // Yes
                            case 1:
                                break;

                            // Yes for all
                            case 2:
                                ask_del_empty = false;
                                break;

                            // Skip
                            case 3:
                                continue;
                                break;

                            // Skip all
                            case 4:
                                skip_all_del_emptydir = true;
                                continue;
                                break;
                            }
                        }
                        f->showProgressDialog();
                    }
                }

                // If we don't have permission to write to the file
                if (!xf_iswritable(pathname))
                {
                    // Overwrite dialog if necessary
                    if (!(overwrite_all | skip_all))
                    {
                        f->hideProgressDialog();
                        FXString msg;
                        msg.format(_("File %s is write-protected, delete it anyway?"), pathname.text());

                        if (num == 1)
                        {
                            OverwriteBox* dlg = new OverwriteBox(dialogOwner(), _("Confirm Delete"), msg,
                                                                 OVWBOX_SINGLE_FILE);
                            FXuint answer = dlg->execute(PLACEMENT_OWNER);
                            delete dlg;
                            if (answer == 1)
                            {
                                overwrite = true;
                            }
                            else
                            {
                                goto end;
                            }
                        }
                        else
                        {
                            OverwriteBox* dlg = new OverwriteBox(dialogOwner(), _("Confirm Delete"), msg);
                            FXuint answer = dlg->execute(PLACEMENT_OWNER);
                            delete dlg;
                            switch (answer)
                            {
                            // Cancel
                            case 0:
                                goto end;
                                break;

                            // Yes
                            case 1:
                                overwrite = true;
                                break;

                            // Yes for all
                            case 2:
                                overwrite_all = true;
                                break;

                            // Skip
                            case 3:
                                overwrite = false;
                                break;

                            // Skip all
                            case 4:
                                skip_all = true;
                                break;
                            }
                        }
                    }
                    if ((overwrite | overwrite_all) && !skip_all)
                    {
                        // Caution!! Don't delete parent directory!!
                        if (filename != "..")
                        {
                            // Definitively remove file or folder
                            f->remove(pathname);
                        }
                    }
                    f->showProgressDialog();
                }
                // If we have permission to write
                else
                {
                    // Caution!! Don't delete parent directory!!
                    if (filename != "..")
                    {
                        // Definitively remove file or folder
                        f->remove(pathname);

                        xf_cleanuptrashinfo(pathname);
                    }
                    // If action is cancelled in progress dialog
                    if (f->isCancelled())
                    {
                        f->hideProgressDialog();
                        MessageBox::warning(dialogOwner(), BOX_OK, _("Warning"), _("Delete file operation cancelled!"));
                        break;
                    }
                }
            }
        }
end:
        getApp()->endWaitCursor();
        delete f;
    }
    // Force FilePanel and DirPanel refresh
    l->setAllowRefresh(true);
    stopListRefresh = false;
    dirpanel->setAllowDirsizeRefresh(true);
    refreshAfterAction(l);

    // A remote refresh can temporarily leave only the parent row.
    if (l->getNumItems() > 0)
    {
        firstitem = FXCLAMP(0, firstitem - 1, l->getNumItems() - 1);
        l->enableItem(firstitem);
        l->setCurrentItem(firstitem);
    }

    return 1;
}


// View/Edit files
long FilePanel::onCmdEdit(FXObject*, FXSelector sel, void*)
{
    if (requiresMountedShare()) return 1;
    FileList* l = current->targetList();
    if (FXSELID(sel) == ID_EDIT && rejectInArchive()) return 1;
    if (FXSELID(sel) == ID_EDIT)
    {
        vector_FXString paths;
        for (int i = 0; i < l->getNumItems(); i++)
        {
            if (l->isItemSelected(i) && xf_isfile(l->getItemPathname(i)))
            {
                paths.push_back(l->getItemPathname(i));
            }
        }
        if (!xf_editFiles(current, paths, current->targetDirectory(), startlocation,
                          ID_EDIT_WITH, mainWindow, XFileExplorer::ID_PREFS))
        {
            current->handle(this, FXSEL(SEL_COMMAND, ID_EDIT_WITH), NULL);
        }
        return 1;
    }
    // Wait cursor
    getApp()->beginWaitCursor();

    FXString pathname, samecmd, cmd, cmdname, itemslist = " ";
    FileAssoc* association;
    FXbool same = true;
    FXbool first = true;

    l->setFocus();

    FXString txtviewer = getApp()->reg().readStringEntry("PROGS", "txtviewer", DEFAULT_TXTVIEWER);
    FXString txteditor = getApp()->reg().readStringEntry("PROGS", "txteditor", DEFAULT_TXTEDITOR);
    FXString imgviewer = getApp()->reg().readStringEntry("PROGS", "imgviewer", DEFAULT_IMGVIEWER);
    FXString imgeditor = getApp()->reg().readStringEntry("PROGS", "imgeditor", DEFAULT_IMGEDITOR);
    FXString pdfviewer = getApp()->reg().readStringEntry("PROGS", "pdfviewer", DEFAULT_PDFVIEWER);
    FXString audioplayer = getApp()->reg().readStringEntry("PROGS", "audioplayer", DEFAULT_AUDIOPLAYER);
    FXString videoplayer = getApp()->reg().readStringEntry("PROGS", "videoplayer", DEFAULT_VIDEOPLAYER);
    FXString archiver = getApp()->reg().readStringEntry("PROGS", "archiver", DEFAULT_ARCHIVER);

    // Update associations dictionary
    FileDict* assocdict = new FileDict(getApp());

    // Check if all files have the same association
    for (int u = 0; u < l->getNumItems(); u++)
    {
        if (l->isItemSelected(u))
        {
            if (l->isItemDirectory(u) && ArchiveDirectory::contains(l->getItemPathname(u)))
            {
                continue;
            }
            // Increment number of selected items
            pathname = openablePath(l->getItemPathname(u));
            if (pathname.empty())
            {
                continue;
            }
            if (xf_islink(pathname))
            {
                association = assocdict->findFileBinding(xf_readlink(pathname).text());
            }
            else
            {
                association = assocdict->findFileBinding(pathname.text());
            }

            // If there is an association
            if (association)
            {
                // Use it to edit/view the files
                if (FXSELID(sel) == ID_EDIT) // Edit
                {
                    cmd = association->command.section(',', 2);

                    // Use a default editor if possible
                    switch (progs[cmd])
                    {
                    case TXTEDITOR:
                        cmd = txteditor;
                        break;

                    case IMGEDITOR:
                        cmd = imgeditor;
                        break;

                    case ARCHIVER:
                        cmd = archiver;
                        break;

                    case NONE: // No default editor found
                        ;
                        break;
                    }

                    if (cmd.length() == 0)
                    {
                        cmd = txteditor;
                    }
                }
                else // Any other is View
                {
                    cmd = association->command.section(',', 1);

                    // Use a default viewer if possible
                    switch (progs[cmd])
                    {
                    case TXTVIEWER:
                        cmd = txtviewer;
                        break;

                    case IMGVIEWER:
                        cmd = imgviewer;
                        break;

                    case PDFVIEWER:
                        cmd = pdfviewer;
                        break;

                    case AUDIOPLAYER:
                        cmd = audioplayer;
                        break;

                    case VIDEOPLAYER:
                        cmd = videoplayer;
                        break;

                    case ARCHIVER:
                        cmd = archiver;
                        break;

                    case NONE: // No default viewer found
                        ;
                        break;
                    }

                    if (cmd.length() == 0)
                    {
                        cmd = txtviewer;
                    }
                }
                if (cmd.text() != NULL)
                {
                    // First selected item
                    if (first)
                    {
                        samecmd = cmd;
                        first = false;
                    }

                    if (samecmd != cmd)
                    {
                        same = false;
                        break;
                    }

                    // List of selected items
                    itemslist += xf_quote(pathname) + " ";
                }
                else
                {
                    same = false;
                    break;
                }
            }
            // Text file
            else if (xf_istextfile(pathname) == 1)
            {
                if (FXSELID(sel) == ID_EDIT) // Edit
                {
                    cmd = txteditor;
                }
                else
                {
                    cmd = txtviewer;
                }

                // First selected item
                if (first)
                {
                    samecmd = cmd;
                    first = false;
                }

                if (samecmd != cmd)
                {
                    same = false;
                    break;
                }

                // List of selected items
                itemslist += xf_quote(pathname) + " ";
            }
            // Broken link
            else if (xf_istextfile(pathname) == -1)
            {
                delete assocdict;
                getApp()->endWaitCursor();
                return 1;
            }
            // No association
            else
            {
                same = false;
                break;
            }
        }
    }

#ifdef STARTUP_NOTIFICATION
    // Startup notification option and exceptions (if any)
    FXbool usesn = getApp()->reg().readUnsignedEntry("OPTIONS", "use_startup_notification", true);
    FXString snexcepts = getApp()->reg().readStringEntry("OPTIONS", "startup_notification_exceptions", "");
#endif

    // Same association for all files : execute the associated or default editor or viewer
    if (same)
    {
        cmdname = samecmd;

        // If command exists, run it
        if (xf_existcommand(cmdname))
        {
            cmd = cmdname + itemslist;
#ifdef STARTUP_NOTIFICATION
            runcmd(cmd, cmdname, current->targetDirectory(), startlocation, usesn, snexcepts);
#else
            runcmd(cmd, current->targetDirectory(), startlocation);
#endif
        }
        // If command does not exist, call the "Open with..." dialog
        else
        {
            getApp()->endWaitCursor();
            MessageBox::warning(dialogOwner(), BOX_OK, _("Warning"), _("Program %s not found"), cmdname.text());
            current->handle(this, FXSEL(SEL_COMMAND, ID_OPEN_WITH), NULL);
        }
    }
    // Files have different associations : handle them separately
    else
    {
        for (int u = 0; u < l->getNumItems(); u++)
        {
            if (l->isItemSelected(u))
            {
                pathname = l->getItemPathname(u);

                // Only View / Edit regular files (not directories)
                if (xf_isfile(pathname))
                {
                    if (xf_islink(pathname))
                    {
                        association = assocdict->findFileBinding(xf_readlink(pathname).text());
                    }
                    else
                    {
                        association = assocdict->findFileBinding(pathname.text());
                    }

                    // If there is an association
                    if (association)
                    {
                        // Use it to edit/view the file
                        if (FXSELID(sel) == ID_EDIT) // Edit
                        {
                            cmd = association->command.section(',', 2);

                            // Use a default editor if possible
                            switch (progs[cmd])
                            {
                            case TXTEDITOR:
                                cmd = txteditor;
                                break;

                            case IMGEDITOR:
                                cmd = imgeditor;
                                break;

                            case ARCHIVER:
                                cmd = archiver;
                                break;
                            }

                            if (cmd.length() == 0)
                            {
                                cmd = txteditor;
                            }
                        }
                        else // Any other is View
                        {
                            cmd = association->command.section(',', 1);

                            // Use a default viewer if possible
                            switch (progs[cmd])
                            {
                            case TXTVIEWER:
                                cmd = txtviewer;
                                break;

                            case IMGVIEWER:
                                cmd = imgviewer;
                                break;

                            case PDFVIEWER:
                                cmd = pdfviewer;
                                break;

                            case AUDIOPLAYER:
                                cmd = audioplayer;
                                break;

                            case VIDEOPLAYER:
                                cmd = videoplayer;
                                break;

                            case ARCHIVER:
                                cmd = archiver;
                                break;

                            case NONE: // No default viewer found
                                ;
                                break;
                            }

                            if (cmd.length() == 0)
                            {
                                cmd = txtviewer;
                            }
                        }

                        if (cmd.text() != NULL)
                        {
                            cmdname = cmd;

                            // If command exists, run it
                            if (xf_existcommand(cmdname))
                            {
                                cmd = cmdname + " " + xf_quote(pathname);
#ifdef STARTUP_NOTIFICATION
                                runcmd(cmd, cmdname, current->targetDirectory(), startlocation, usesn, snexcepts);
#else
                                runcmd(cmd, current->targetDirectory(), startlocation);
#endif
                            }
                            // If command does not exist, call the "Open with..." dialog
                            else
                            {
                                getApp()->endWaitCursor();
                                MessageBox::warning(dialogOwner(), BOX_OK, _("Warning"), _("Program %s not found"),
                                                    cmdname.text());
                                current->handle(this, FXSEL(SEL_COMMAND, ID_OPEN_WITH), NULL);
                            }
                        }
                    }
                    // No association
                    else
                    {
                        if (FXSELID(sel) == ID_EDIT)
                        {
                            cmd = txteditor;
                        }
                        else
                        {
                            cmd = txtviewer;
                        }

                        cmdname = cmd;

                        // If command exists, run it
                        if (xf_existcommand(cmdname))
                        {
                            cmd = cmdname + " " + xf_quote(pathname);
#ifdef STARTUP_NOTIFICATION
                            runcmd(cmd, cmdname, current->targetDirectory(), startlocation, usesn, snexcepts);
#else
                            runcmd(cmd, current->targetDirectory(), startlocation);
#endif
                        }
                        // If command does not exist, call the "Open with..." dialog
                        else
                        {
                            getApp()->endWaitCursor();
                            MessageBox::warning(dialogOwner(), BOX_OK, _("Warning"), _("Program %s not found"),
                                                cmdname.text());
                            current->handle(this, FXSEL(SEL_COMMAND, ID_OPEN_WITH), NULL);
                        }
                    }
                }
            }
        }
    }

    delete assocdict;
    getApp()->endWaitCursor();

    return 1;
}


// Compare two files
long FilePanel::onCmdCompare(FXObject*, FXSelector sel, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FileList* l = current->targetList();
    l->setFocus();
    int num = l->getNumSelectedItems();

    // Only one or two selected items can be handled
    if ((num != 1) && (num != 2))
    {
        return 0;
    }

#ifdef STARTUP_NOTIFICATION
    // Startup notification option and exceptions (if any)
    FXbool usesn = getApp()->reg().readUnsignedEntry("OPTIONS", "use_startup_notification", true);
    FXString snexcepts = getApp()->reg().readStringEntry("OPTIONS", "startup_notification_exceptions", "");
#endif

    FXString filecomparator = getApp()->reg().readStringEntry("PROGS", "filecomparator", DEFAULT_FILECOMPARATOR);
    FXString pathname, cmd, cmdname, itemslist = " ";

    // One selected item
    if (num == 1)
    {
        // Get the selected item
        for (int u = 0; u < l->getNumItems(); u++)
        {
            if (l->isItemSelected(u))
            {
                pathname = l->getItemPathname(u);
                itemslist += xf_quote(pathname) + " ";
            }
        }

        // Open a dialog to select the other item to be compared
        std::unique_ptr<BrowseInputDialog> ownedDialog;
        BrowseInputDialog* dlg = comparedialog;
        if (actionlist)
        {
            ownedDialog.reset(new BrowseInputDialog(dialogOwner(), "", "", _("Compare"), _("With:"),
                                                    bigcompareicon, BROWSE_INPUT_FILE));
            dlg = ownedDialog.get();
        }
        else if (comparedialog == NULL)
        {
            comparedialog = dlg = new BrowseInputDialog(this, "", "", _("Compare"), _("With:"),
                                                        bigcompareicon, BROWSE_INPUT_FILE);
        }
        dlg->setIcon(bigcompareicon);
        dlg->setMessage(pathname);
        dlg->setText("");
        dlg->setDirectory(current->targetDirectory());
        
        // Select browse input type
        if (xf_isdirectory(pathname))
        {
            dlg->setBrowseType(BROWSE_INPUT_FOLDER);
        }
        else
        {
            dlg->setBrowseType(BROWSE_INPUT_FILE);
        }
        
        int rc = dlg->execute(PLACEMENT_CURSOR);

        // Get item path and add it to the list
        FXString str = dlg->getText();
        itemslist += xf_quote(str);
        if (!rc || (str == ""))
        {
            return 0;
        }
    }
    // Two selected items
    else if (num == 2)
    {
        // Get the two selected items
        for (int u = 0; u < l->getNumItems(); u++)
        {
            if (l->isItemSelected(u))
            {
                pathname = l->getItemPathname(u);
                itemslist += xf_quote(pathname) + " ";
            }
        }
    }

    // If command exists, run it
    cmdname = filecomparator;
    if (xf_existcommand(cmdname))
    {
        getApp()->beginWaitCursor();
        cmd = cmdname + itemslist;
#ifdef STARTUP_NOTIFICATION
        runcmd(cmd, cmdname, current->targetDirectory(), startlocation, usesn, snexcepts);
#else
        runcmd(cmd, current->targetDirectory(), startlocation);
#endif
        getApp()->endWaitCursor();
    }
    // If command does not exist, issue an error message
    else
    {
        MessageBox::error(dialogOwner(), BOX_OK, _("Error"),
                          _("Program %s not found. Please define a file / folder comparator program in the Preferences dialog!"),
                          cmdname.text());
    }

    return 1;
}


// File or directory properties
long FilePanel::onCmdProperties(FXObject* sender, FXSelector, void*)
{
    FileList* l = current->targetList();
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    int ret;
    int num, itm;

    l->setFocus();

    // If no selected files in the file list, use the selected folder from the tree list (if any)
    num = l->getNumSelectedItems(&itm);
    if (num == 0)
    {
        return 0;
    }
    // There is one selected file in the file list
    else if (num == 1)
    {
        // Possibly deselect the '..' directory
        deselectParentItem(l);

        FXString pathname = l->getItemPathname(itm);
        FXString path = FXPath::directory(pathname);
        FXString filename = FXPath::name(pathname);
        PropertiesBox* attrdlg = new PropertiesBox(dialogOwner(), filename, path);
        attrdlg->create();
        attrdlg->show(PLACEMENT_OWNER);
    }
    // There are multiple selected files in the file list
    else if (num > 1)
    {
        ret = chdir(current->targetDirectory().text());
        if (ret < 0)
        {
            int errcode = errno;
            if (errcode)
            {
                MessageBox::error(dialogOwner(), BOX_OK, _("Error"), _("Can't enter folder %s: %s"),
                                  current->targetDirectory().text(), strerror(errcode));
            }
            else
            {
                MessageBox::error(dialogOwner(), BOX_OK, _("Error"), _("Can't enter folder %s"),
                                  current->targetDirectory().text());
            }

            return 0;
        }

        FXString* files = new FXString[num];
        FXString* paths = new FXString[num];

        // Possibly deselect the '..' directory
        deselectParentItem(l);

        int i = 0;
        for (int u = 0; u < l->getNumItems(); u++)
        {
            if (l->isItemSelected(u))
            {
                FXString pathname = l->getItemPathname(u);
                files[i] = FXPath::name(pathname);
                paths[i] = FXPath::directory(pathname);
                i++;
            }
        }

        PropertiesBox* attrdlg = new PropertiesBox(dialogOwner(), files, num, paths);
        attrdlg->create();
        attrdlg->show(PLACEMENT_OWNER);

        ret = chdir(startlocation.text());
        if (ret < 0)
        {
            int errcode = errno;
            if (errcode)
            {
                MessageBox::error(dialogOwner(), BOX_OK, _("Error"), _("Can't enter folder %s: %s"),
                                  startlocation.text(), strerror(errcode));
            }
            else
            {
                MessageBox::error(dialogOwner(), BOX_OK, _("Error"), _("Can't enter folder %s"), startlocation.text());
            }

            return 0;
        }
    }

    // Force panel refresh
    return 1;
}


// Create new directory
long FilePanel::onCmdNewDir(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FXString dirname = "";

    // Focus on current panel list
    current->list->setFocus();

    FXString dirpath = current->list->getDirectory();
    if (dirpath != ROOTDIR)
    {
        dirpath += PATHSEPSTRING;
    }

    if (newdirdialog == NULL)
    {
        newdirdialog = new InputDialog(this, "", _("Create new folder:"), _("New Folder"), "", bigfoldernewicon);
    }
    newdirdialog->setText("");

    // Accept was pressed
    if (newdirdialog->execute(PLACEMENT_CURSOR))
    {
        if (newdirdialog->getText() == "")
        {
            MessageBox::warning(this, BOX_OK, _("Warning"), _("Folder name is empty, operation cancelled"));
            return 0;
        }

        // Directory name contains '/'
        if (newdirdialog->getText().contains(PATHSEPCHAR))
        {
            MessageBox::warning(this, BOX_OK, _("Warning"),
                                _("The / character is not allowed in folder names, operation cancelled"));
            return 0;
        }

        dirname = dirpath + newdirdialog->getText();
        if (dirname != dirpath)
        {
            // Check if file or folder already exists
            if (xf_existfile(dirname))
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("File or folder %s already exists"), dirname.text());
                return 0;
            }

            // Create the new dir according to the current umask
            int mask;
            mask = umask(0);
            umask(mask);

            // Note that the umask value is in decimal (511 means octal 0777)
            errno = 0;
            int ret = ::mkdir(dirname.text(), 511 & ~mask);
            int errcode = errno;
            if (ret == -1)
            {
                if (errcode)
                {
                    MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't create folder %s: %s"), dirname.text(),
                                      strerror(errcode));
                }
                else
                {
                    MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't create folder %s"), dirname.text());
                }
                return 0;
            }
        }
    }
    // Cancel was pressed
    else
    {
        return 0;
    }

    // Force panel refresh
    onCmdRefresh(0, 0, 0);

    // Enable created item, if any (for keyboard navigation)
    FXString name;
    for (int u = 0; u < current->list->getNumItems(); u++)
    {
        name = current->list->getItemPathname(u);
        if (name == dirname)
        {
            current->list->enableItem(u);
            current->list->setCurrentItem(u);
            break;
        }
    }

    return 1;
}


// Create new file
long FilePanel::onCmdNewFile(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FXString filename = "";

    // Focus on current panel list
    current->list->setFocus();

    FXString pathname = current->list->getDirectory();
    if (pathname != ROOTDIR)
    {
        pathname += PATHSEPSTRING;
    }

    if (newfiledialog == NULL)
    {
        newfiledialog = new InputDialog(this, "", _("Create new file:"), _("New File"), "", bignewfileicon, false);
    }
    newfiledialog->setText("");

    // Accept was pressed
    if (newfiledialog->execute(PLACEMENT_CURSOR))
    {
        if (newfiledialog->getText() == "")
        {
            MessageBox::warning(this, BOX_OK, _("Warning"), _("File name is empty, operation cancelled"));
            return 0;
        }

        // File name contains '/'
        if (newfiledialog->getText().contains(PATHSEPCHAR))
        {
            MessageBox::warning(this, BOX_OK, _("Warning"),
                                _("The / character is not allowed in file names, operation cancelled"));
            return 0;
        }

        filename = pathname + newfiledialog->getText();
        if (filename != pathname)
        {
            // Create the new file exclusively, so a concurrent creator is never truncated (H-16)
            int errcode = 0;
            if (!xf_createnewfile(filename, errcode))
            {
                if (errcode == EEXIST)
                {
                    MessageBox::error(this, BOX_OK, _("Error"), _("File or folder %s already exists"), filename.text());
                }
                else if (errcode)
                {
                    MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't create file %s: %s"), filename.text(),
                                      strerror(errcode));
                }
                else
                {
                    MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't create file %s"), filename.text());
                }
                return 0;
            }
        }
    }
    // Cancel was pressed
    else
    {
        return 0;
    }

    // Force panel refresh
    onCmdRefresh(0, 0, 0);

    // Enable created item, if any (for keyboard navigation)
    FXString name;
    for (int u = 0; u < current->list->getNumItems(); u++)
    {
        name = current->list->getItemPathname(u);
        if (name == filename)
        {
            current->list->enableItem(u);
            current->list->setCurrentItem(u);
            break;
        }
    }

    return 1;
}


// Create new symbolic link
long FilePanel::onCmdNewSymlink(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FXString linkname = "";

    // Focus on current panel list
    current->list->setFocus();

    FXString linkpath = current->list->getDirectory();
    if (linkpath != ROOTDIR)
    {
        linkpath += PATHSEPSTRING;
    }

    if (newlinkdialog == NULL)
    {
        newlinkdialog = new InputDialog(this, "", _("Create new symbolic link:"), _("New Symlink"), "", bignewlinkicon,
                                        false);
    }
    newlinkdialog->setText("");

    // Accept was pressed
    if (newlinkdialog->execute(PLACEMENT_CURSOR))
    {
        if (newlinkdialog->getText() == "")
        {
            MessageBox::warning(this, BOX_OK, _("Warning"), _("File name is empty, operation cancelled"));
            return 0;
        }
        linkname = linkpath + newlinkdialog->getText();
        File* f;
        if (linkname != linkpath)
        {
            // Test some error conditions
            if (xf_existfile(linkname))
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("File or folder %s already exists"), linkname.text());
                return 0;
            }

            // Select target
            FileDialog browse(this, _("Select the symlink referred file or folder"));
            browse.setDirectory(linkpath);
            browse.setSelectMode(SELECT_FILE_MIXED);
            if (browse.execute())
            {
                FXString linksource = browse.getFilename();

                // Source does not exist
                if (!xf_existfile(linksource))
                {
                    MessageBox::error(this, BOX_OK, _("Error"), _("Symlink source %s does not exist"),
                                      linksource.text());
                    return 0;
                }

                f = new File(this, _("Symlink"), SYMLINK);
                f->create();
                f->symlink(linksource, linkname);
                delete f;
            }
            //else
            //return 0;
        }
    }
    // Cancel was pressed
    else
    {
        return 0;
    }

    // Force panel refresh
    onCmdRefresh(0, 0, 0);

    // Enable created item, if any (for keyboard navigation)
    FXString name;
    for (int u = 0; u < current->list->getNumItems(); u++)
    {
        name = current->list->getItemPathname(u);
        if (name == linkname)
        {
            current->list->enableItem(u);
            current->list->setCurrentItem(u);
            break;
        }
    }

    return 1;
}


// Add bookmark
long FilePanel::onCmdAddBookmark(FXObject*, FXSelector, void*)
{
    FXString dirpathname = current->list->getDirectory();

    // Bookmark dialog
    if (addbookmarkdialog == NULL)
    {
        addbookmarkdialog = new BookmarkDialog(this, "", "", _("Add Bookmark"), _("Name:"),
                                               _("Icon:"), bigaddbookicon);
    }
    addbookmarkdialog->setName(FXPath::name(dirpathname));
    addbookmarkdialog->selectAll();

    FXString msg = FXString(_("Location:")) + " " + dirpathname;
    addbookmarkdialog->setMessage(msg);

    // Accept was pressed
    if (addbookmarkdialog->execute(PLACEMENT_CURSOR))
    {
        // Append bookmark
        FXString bookname = addbookmarkdialog->getName();
        FXString iconpathname = addbookmarkdialog->getIconPathname();
        int ret = dirpanel->getBookmarksList()->appendBookmark(bookname, dirpathname, iconpathname);
        if (ret == 0)
        {
            return 0;
        }
    }
    // Cancel was pressed
    else
    {
        return 0;
    }

    return 1;
}


// Open single or multiple files
long FilePanel::onCmdOpen(FXObject*, FXSelector, void*)
{
    FileList* l = current->targetList();
    if (RemoteDirectory::isServer(l->getDirectory()))
        return current->onCmdItemDoubleClicked(this, FXSEL(SEL_COMMAND, ID_OPEN),
            reinterpret_cast<void*>(static_cast<FXival>(l->getCurrentItem())));
    // Wait cursor
    getApp()->beginWaitCursor();

    FileAssoc* association;

    l->setFocus();
    if (l->getNumSelectedItems() == 0)
    {
        getApp()->endWaitCursor();
        return 0;
    }

    // Default programs
    FXString txtviewer = getApp()->reg().readStringEntry("PROGS", "txtviewer", DEFAULT_TXTVIEWER);
    FXString txteditor = getApp()->reg().readStringEntry("PROGS", "txteditor", DEFAULT_TXTEDITOR);
    FXString imgviewer = getApp()->reg().readStringEntry("PROGS", "imgviewer", DEFAULT_IMGVIEWER);
    FXString imgeditor = getApp()->reg().readStringEntry("PROGS", "imgeditor", DEFAULT_IMGEDITOR);
    FXString pdfviewer = getApp()->reg().readStringEntry("PROGS", "pdfviewer", DEFAULT_PDFVIEWER);
    FXString audioplayer = getApp()->reg().readStringEntry("PROGS", "audioplayer", DEFAULT_AUDIOPLAYER);
    FXString videoplayer = getApp()->reg().readStringEntry("PROGS", "videoplayer", DEFAULT_VIDEOPLAYER);
    FXString archiver = getApp()->reg().readStringEntry("PROGS", "archiver", DEFAULT_ARCHIVER);

    // Update associations dictionary
    FileDict* assocdict = new FileDict(getApp());

    // Lists of command and items
    vector_FXString cmdlist;
    vector_FXString itemslist;

    // Ignored items
    FXString ignoreditems = "";

    for (int u = 0; u < l->getNumItems(); u++)
    {
        if (l->isItemSelected(u))
        {
            FXString pathname = l->getItemPathname(u);

            // If directory, skip it
            if (xf_isdirectory(pathname) || l->isItemDirectory(u))
            {
                continue;
            }

            // Copies opened from an archive are never run
            const FXbool fromArchive = ArchiveDirectory::contains(pathname);
            pathname = openablePath(pathname);
            if (pathname.empty())
            {
                continue;
            }

            // If association found
            if (xf_islink(pathname))
            {
                association = assocdict->findFileBinding(xf_readlink(pathname).text());
            }
            else
            {
                association = assocdict->findFileBinding(pathname.text());
            }

            if (association && (association->userCommand || fromArchive ||
                                 xf_executionKind(pathname) == EXECUTION_DOCUMENT))
            {
                FXString cmd = association->command.section(',', 0);

                // Use a default program if possible
                switch (progs[cmd])
                {
                case TXTVIEWER:
                    cmd = txtviewer;
                    break;

                case TXTEDITOR:
                    cmd = txteditor;
                    break;

                case IMGVIEWER:
                    cmd = imgviewer;
                    break;

                case IMGEDITOR:
                    cmd = imgeditor;
                    break;

                case PDFVIEWER:
                    cmd = pdfviewer;
                    break;

                case AUDIOPLAYER:
                    cmd = audioplayer;
                    break;

                case VIDEOPLAYER:
                    cmd = videoplayer;
                    break;

                case ARCHIVER:
                    cmd = archiver;
                    break;

                case NONE: // No program found
                    ;
                    break;
                }

                // A command exists
                if (cmd != "")
                {
                    if (!xf_prepareAssociation(current, cmd, pathname,
                                                ID_OPEN_WITH, mainWindow, XFileExplorer::ID_PREFS, true))
                    {
                        continue;
                    }
                    FXString launchCommand = cmd + " " + xf_quote(pathname);
                    logFileOpen("open-menu-associated", getApp(), pathname, association, cmd, launchCommand,
                                xf_existcommand(cmd));

                    // Check if the command is already in the list
                    FXuint j;
                    FXbool found = false;
                    for (FXuint i = 0; i < cmdlist.size(); i++)
                    {
                        if (cmdlist[i] == cmd)
                        {
                            found = true;
                            j = i;
                            break;
                        }
                    }

                    // Command not in list, then add the command to the list and add the path name to the items list
                    if (!found)
                    {
                        cmdlist.push_back(cmd);
                        itemslist.push_back(xf_quote(pathname));
                    }
                    // Command already in list, then update the items list for that command
                    else
                    {
                        itemslist[j] = itemslist[j] + " " + xf_quote(pathname);
                    }
                }
            }
            // Or execute the file
            else if (!fromArchive && xf_executionKind(pathname) != EXECUTION_DOCUMENT)
            {
                logFileOpen("open-menu-executable", getApp(), pathname, NULL, pathname, xf_quote(pathname), true);
                getApp()->endWaitCursor();
                execFile(pathname);
                getApp()->beginWaitCursor();
            }
            // Or call the "Open with..." dialog
            else
            {
                logFileOpen("open-menu-open-with", getApp(), pathname, NULL, "", "", false);
                // One item, call the "Open with..." dialog
                if (l->getNumSelectedItems() == 1)
                {
                    getApp()->endWaitCursor();
                    current->handle(this, FXSEL(SEL_COMMAND, ID_OPEN_WITH), NULL);
                    getApp()->beginWaitCursor();
                }
                // More than one item, add items to the ignored list
                else
                {
                    ignoreditems += " " + FXPath::name(pathname) + "\n";
                }
            }
        }
    }


#ifdef STARTUP_NOTIFICATION
    // Startup notification option and exceptions (if any)
    FXbool usesn = getApp()->reg().readUnsignedEntry("OPTIONS", "use_startup_notification", true);
    FXString snexcepts = getApp()->reg().readStringEntry("OPTIONS", "startup_notification_exceptions", "");
#endif

    // Open files using the associated commands
    for (FXuint i = 0; i < cmdlist.size(); i++)
    {
        FXString cmdname = cmdlist[i];

        // If command exists, run it
        if (xf_existcommand(cmdname))
        {
            FXString cmd = cmdname + " " + itemslist[i];
#ifdef STARTUP_NOTIFICATION
            runcmd(cmd, cmdname, current->targetDirectory(), startlocation, usesn, snexcepts);
#else
            runcmd(cmd, current->targetDirectory(), startlocation);
#endif
        }
    }

    // If there are ignored items, display a warning message
    if (ignoreditems.length() != 0)
    {
        FXString message;
        message.format(_("The following files have no association and were ignored:\n\n%s"), ignoreditems.text());
        MessageBox::warning(dialogOwner(), BOX_OK, _("Warning"), "%s", message.text());
    }

    delete assocdict;
    getApp()->endWaitCursor();

    return 1;
}


// Open with
long FilePanel::onCmdOpenWith(FXObject*, FXSelector sel, void*)
{
    FileList* l = current->targetList();
    if (requiresMountedShare()) return 1;
    FXbool editing = FXSELID(sel) == ID_EDIT_WITH;
    if (editing && rejectInArchive()) return 1;
    l->setFocus();

    if (l->getNumSelectedItems() == 0)
    {
        return 0;
    }

    FXString cmd = "", cmdname;
    // Actions from another window get their own dialog, so it belongs to that window
    std::unique_ptr<HistInputDialog> ownedDialog;
    HistInputDialog* dlg = opendialog;
    if (actionlist)
    {
        ownedDialog.reset(new HistInputDialog(dialogOwner(), "", _("Open selected file(s) with:"), _("Open With"), "",
                                              bigfileopenicon, false, true, HIST_INPUT_EXECUTABLE_FILE, true,
                                              _("A&ssociate")));
        dlg = ownedDialog.get();
    }
    else if (opendialog == NULL)
    {
        opendialog = dlg = new HistInputDialog(this, "", _("Open selected file(s) with:"), _("Open With"), "",
                                               bigfileopenicon, false, true, HIST_INPUT_EXECUTABLE_FILE, true,
                                               _("A&ssociate"));
    }
    dlg->setText(cmd);
    dlg->setTitle(editing ? _("Edit With") : _("Open With"));
    dlg->setMessage(editing ? _("Choose an installed application to edit the selected file(s):") :
                                    _("Open selected file(s) with:"));
    FXString associationExtension;
    FXString firstPath;
    FXbool firstExtension = true;
    for (int u = 0; u < l->getNumItems(); ++u)
    {
        if (l->isItemSelected(u))
        {
            if (firstPath.empty())
            {
                firstPath = l->getItemPathname(u);
            }
            FXString ext = FileDict::associationExtension(l->getItemFilename(u));
            if (firstExtension)
            {
                associationExtension = ext;
                firstExtension = false;
            }
            if (ext.empty() || ext != associationExtension)
            {
                associationExtension.clear();
                break;
            }
        }
    }
    dlg->setAssociationOption(associationExtension, editing);
    dlg->setOpenWithContext(firstPath, l->getNumSelectedItems());

    // Dialog with history list and associate checkbox
    dlg->CursorEnd();
    dlg->selectAll();
    dlg->clearItems();
    for (int i = 0; i < OpenNum; i++)
    {
        dlg->appendItem(OpenHistory[i]);
    }
    dlg->setDirectory(ROOTDIR);
    dlg->sortItems();
    dlg->appendInstalledApplications();
    if (dlg->execute())
    {
        FXString basecmd = dlg->getText().trim();
        if (basecmd == "")
        {
            MessageBox::warning(dialogOwner(), BOX_OK, _("Warning"), _("File name is empty, operation cancelled"));
            return 0;
        }

        FXString cmdname = xf_commandprogram(basecmd);

        FXString fullcmd = basecmd;

        for (int u = 0; u < l->getNumItems(); u++)
        {
            if (l->isItemSelected(u))
            {
                FXString pathname = openablePath(l->getItemPathname(u));
                if (pathname.empty()) return 1;
                fullcmd += " " + xf_quote(pathname);
            }
        }

        // Run command if it exists
        getApp()->beginWaitCursor();

#ifdef STARTUP_NOTIFICATION
        // Startup notification option and exceptions (if any)
        FXbool usesn = getApp()->reg().readUnsignedEntry("OPTIONS", "use_startup_notification", true);
        FXString snexcepts = getApp()->reg().readStringEntry("OPTIONS", "startup_notification_exceptions", "");
#endif

        // If command exists, run it
        if (xf_existcommand(cmdname))
        {
            if (dlg->getOption() && !associationExtension.empty())
            {
                if (editing)
                {
                    getApp()->reg().writeStringEntry("EDIT_ASSOCIATIONS", associationExtension.text(), basecmd.text());
                }
                else
                {
                    FileDict::setUserCommand(getApp()->reg(), associationExtension, basecmd);
                }
            }
            if (editing && FXPath::name(cmdname) != "swordfish-open")
            {
                fullcmd = xf_hostcommand(fullcmd);
            }
#ifdef STARTUP_NOTIFICATION
            runcmd(fullcmd, cmdname, current->targetDirectory(), startlocation, usesn, snexcepts);
#else
            runcmd(fullcmd, current->targetDirectory(), startlocation);
#endif
        }
        // If command does not exist, call the "Open with..." dialog
        else
        {
            getApp()->endWaitCursor();
            MessageBox::warning(dialogOwner(), BOX_OK, _("Warning"), _("Program %s not found"), cmdname.text());
            current->handle(this, FXSEL(SEL_COMMAND, editing ? ID_EDIT_WITH : ID_OPEN_WITH), NULL);
            return 1;
        }

        // Update history list
        OpenNum = dlg->getHistorySize();
        cmd = dlg->getText();

        // Check if cmd is a new string, i.e. is not already in history
        FXbool newstr = true;
        for (int i = 0; i < OpenNum - 1; i++)
        {
            if (xf_strequal(OpenHistory[i], cmd.text()))
            {
                newstr = false;
                break;
            }
        }

        // History limit reached
        if (OpenNum > OPEN_HIST_SIZE)
        {
            OpenNum--;
        }

        // Restore original history order
        dlg->clearItems();
        for (int i = 0; i < OpenNum; i++)
        {
            dlg->appendItem(OpenHistory[i]);
        }

        // New string
        if (newstr)
        {
            // FIFO
            xf_strlcpy(OpenHistory[0], cmd.text(), MAX_COMMAND_SIZE);
            for (int i = 1; i < OpenNum; i++)
            {
                xf_strlcpy(OpenHistory[i], dlg->getHistoryItem(i - 1).text(),
                         dlg->getHistoryItem(i - 1).length() + 1);
            }
        }

        getApp()->endWaitCursor();
    }

    // If list has been cleared, set history size to zero
    if (dlg->getHistorySize() == 0)
    {
        OpenNum = 0;
    }

    return 1;
}


long FilePanel::onCmdItemFilter(FXObject* sender, FXSelector sel, void*)
{
    if (FilterNum == 0)
    {
        xf_strlcpy(FilterHistory[FilterNum], "*", 2);
        FilterNum++;
    }

    int i;
    FXString pat = list->getPattern();

    if (filterdialog == NULL)
    {
        filterdialog = new HistInputDialog(this, pat, _("Show:"), _("Filter"), "", bigfiltericon, false, true,
                                           HIST_INPUT_FILE, true, _("Also apply to folders"));
    }

    filterdialog->clearItems();
    filterdialog->CursorEnd();
    
    for (int i = 0; i < FilterNum; i++)
    {
        filterdialog->appendItem(FilterHistory[i]);
    }

    filterdialog->sortItems();
    filterdialog->setText(pat);

    // Set filter type
    if (filterdialog->execute() && ((pat = filterdialog->getText()) != ""))
    {
        // Set filter folders option
        list->setFilterFolders(filterdialog->getOption());

        // Change file list pattern
        if (FXSELID(sel) == ID_FILTER_CURRENT)
        {
            current->list->setPattern(pat);
        }
        else
        {
            list->setPattern(pat);
        }

        FXbool newstr = true;
        for (i = 0; i < FilterNum; i++)
        {
            if (xf_strequal(FilterHistory[i], pat.text()))
            {
                newstr = false;
                break;
            }
        }
        // Append new string to the list bottom
        if (newstr && (FilterNum < FILTER_HIST_SIZE))
        {
            xf_strlcpy(FilterHistory[FilterNum], pat.text(), MAX_PATTERN_SIZE);
            FilterNum++;
        }
    }

    list->onCmdRefresh(0, 0, 0);
    list->setFocus();

    // If list has been cleared, set history size to zero
    if (filterdialog->getHistorySize() == 0)
    {
        FilterNum = 0;
    }

    return 1;
}


class FileContextMenuPane : public FXMenuPane
{
    FXMenuPane* parentMenu;
    FXbool openedLeft = false;

public:
    FileContextMenuPane(FXWindow* owner, FXMenuPane* parent) : FXMenuPane(owner), parentMenu(parent) {}

    virtual void popup(FXWindow* grabto, FXint x, FXint y, FXint w = 0, FXint h = 0)
    {
        const FXint width = ((options & POPUP_SHRINKWRAP) || w <= 1) ? getDefaultWidth() : w;
        FXint parentX, parentY;
        parentMenu->translateCoordinatesTo(parentX, parentY, getRoot(), 0, 0);
        FileContextMenuPane* parent = dynamic_cast<FileContextMenuPane*>(parentMenu);
        const FXint left = parentX - width;
        if (((parent && parent->openedLeft) || x + width > getRoot()->getX() + getRoot()->getWidth()) &&
            left >= getRoot()->getX())
        {
            x = left;
        }
        openedLeft = x < parentX;
        FXMenuPane::popup(grabto, x, y, w, h);
    }
};


static FXString cascadeLabel(const FXString& translated)
{
    FXString label = translated;
    label.trim();
    if (label.right(3) == "...")
    {
        label = label.left(label.length() - 3);
        label.trim();
    }
    return label;
}

FilePanel::ArchiveMenuKind FilePanel::archiveMenuKind(const FXString& name)
{
    const FXString ext1 = name.rafter('.', 1).lower();
    const FXString ext2 = name.rafter('.', 2).lower();
    if ((ext2 == "tar.gz") || (ext2 == "tar.bz2") || (ext2 == "tar.xz") || (ext2 == "tar.zst") ||
        (ext2 == "tar.z") || (ext1 == "tar") || (ext1 == "tgz") || (ext1 == "tbz2") || (ext1 == "tbz") ||
        (ext1 == "tzst") || (ext1 == "taz") || (ext1 == "txz") || (ext1 == "zip") || (ext1 == "7z") ||
        (ext1 == "lzh") || (ext1 == "rar") || (ext1 == "ace") || (ext1 == "arj"))
    {
        return MENU_ARCHIVE;
    }
    if ((ext1 == "gz") || (ext1 == "bz2") || (ext1 == "zst") || (ext1 == "xz") || (ext1 == "z"))
    {
        return MENU_COMPRESSED;
    }
#if defined(linux)
    if ((ext1 == "rpm") || (ext1 == "deb")) return MENU_PACKAGE;
#endif
    return MENU_NOT_ARCHIVE;
}


static FXMenuPane* appendFileSortMenu(FXWindow* owner, FXMenuPane* parent, FileList* list)
{
    FXMenuPane* menu = new FileContextMenuPane(owner, parent);
    new FXMenuCascade(parent, _("&Sort"), NULL, menu);
    new FXMenuRadio(menu, _("&Name"), list, FileList::ID_COL_NAME);
    new FXMenuRadio(menu, _("Si&ze"), list, FileList::ID_COL_SIZE);
    new FXMenuRadio(menu, _("&Type"), list, FileList::ID_COL_TYPE);
    new FXMenuRadio(menu, _("E&xtension"), list, FileList::ID_COL_EXT);
    new FXMenuRadio(menu, _("&Date"), list, FileList::ID_COL_DATE);
    new FXMenuRadio(menu, _("&User"), list, FileList::ID_COL_USER);
    new FXMenuRadio(menu, _("&Group"), list, FileList::ID_COL_GROUP);
    new FXMenuRadio(menu, _("Per&missions"), list, FileList::ID_COL_PERMS);
    new FXMenuRadio(menu, _("&Link"), list, FileList::ID_COL_LINK);
    new FXMenuRadio(menu, _("&Deletion Date"), list, FileList::ID_COL_DELDATE);
    new FXMenuSeparator(menu);
    new FXMenuCheck(menu, _("Ignore C&ase"), list, FileList::ID_SORT_CASE);
    new FXMenuCheck(menu, _("Fold&ers First"), list, FileList::ID_DIRS_FIRST);
    new FXMenuCheck(menu, _("Re&verse Order"), list, FileList::ID_SORT_REVERSE);
    return menu;
}


// Panel context menu
long FilePanel::onCmdPopupMenu(FXObject* sender, FXSelector sel, void* ptr)
{
    if (RemoteDirectory::isServer(list->getDirectory()))
    {
        setActive();
        FXEvent* event = static_cast<FXEvent*>(ptr);
        FXMenuPane playWith(this);
        FXMenuPane menu(this);
        mediaPopupName = mediaPopupUrl = FXString::null;
        mediaPopupCommands.clear();
        FXint file = -1;
        if (RemoteDirectory::isMedia(list->getDirectory()) && list->getNumSelectedItems() == 1)
            for (FXint i = 0; i < list->getNumItems(); ++i)
                if (list->isItemSelected(i) && !list->isItemDirectory(i)) file = i;
        if (file >= 0) mediaPopupUrl = RemoteDirectory::mediaLink(list->getItemPathname(file));
        if (!mediaPopupUrl.empty())
        {
            mediaPopupName = list->getItemFilename(file);
            new FXMenuCommand(&menu, _("Play"), minirunicon, this, ID_MEDIA_PLAY);
            FXbool hasDefault;
            for (const DesktopApplication& app : mediaApplications(mediaPopupName, hasDefault))
            {
                FXMenuCommand* item = new FXMenuCommand(&playWith, app.name, NULL, this, ID_MEDIA_PLAY_WITH);
                item->setUserData(reinterpret_cast<void*>((FXival)mediaPopupCommands.size()));
                mediaPopupCommands.push_back(app.command);
            }
            FXMenuCommand* browser = new FXMenuCommand(&playWith, _("Web Browser"), NULL, this, ID_MEDIA_PLAY_WITH);
            browser->setUserData(reinterpret_cast<void*>((FXival)mediaPopupCommands.size()));
            mediaPopupCommands.push_back(FXString::null);
            new FXMenuSeparator(&playWith);
            new FXMenuCommand(&playWith, _("Other Application..."), NULL, this, ID_MEDIA_OPEN_WITH);
            new FXMenuCascade(&menu, _("Play With"), NULL, &playWith);
            new FXMenuCommand(&menu, _("Copy Stream Address"), minicopyicon, this, ID_MEDIA_COPY_ADDRESS);
        }
        else
        {
            new FXMenuCommand(&menu, _("Open"), minifoldericon, this, ID_OPEN);
        }
        if (RemoteDirectory::isMedia(list->getDirectory()))
            new FXMenuCommand(&menu, _("Download..."), minicopyicon, this, ID_MEDIA_DOWNLOAD);
        new FXMenuCommand(&menu, _("Refresh"), minireloadicon, this, ID_REFRESH);
        xf_windowcolors(&menu);
        menu.create();
        menu.popup(NULL, event->root_x, event->root_y);
        getApp()->runModalWhileShown(&menu);
        return 1;
    }
    // Activating an inactive pane can refresh its list through directory-tree synchronization.
    // Keep an existing multi-selection intact for the context menu.
    std::set<FXString> popupSelection;
    FXString popupDirectory = list->getDirectory();
    if (list->getNumSelectedItems() > 1)
    {
        for (int i = 0; i < list->getNumItems(); ++i)
        {
            if (list->isItemSelected(i)) { popupSelection.insert(list->getItemPathname(i)); }
        }
    }

    // Make panel active
    setActive();
    if (!popupSelection.empty() && list->getDirectory() == popupDirectory)
    {
        list->killSelection();
        for (int i = 0; i < list->getNumItems(); ++i)
        {
            if (popupSelection.count(list->getItemPathname(i))) { list->selectItem(i); }
        }
    }

    // Check if control key or Shift-F10 or menu was pressed
    if (ptr != NULL)
    {
        FXEvent* event = (FXEvent*)ptr;
        if (event->state & CONTROLMASK)
        {
            ctrl = true;
        }
        if ((event->state & SHIFTMASK && event->code == KEY_F10) || event->code == KEY_Menu)
        {
            shiftf10 = true;
        }
    }

    // Use to select the item under cursor when right clicking
    // Only when Shift-F10 was not pressed
    if (!shiftf10 && (list->getNumSelectedItems() <= 1))
    {
        int x, y;
        FXuint state;
        list->getCursorPosition(x, y, state);

        int item = list->getItemAt(x, y);

        if (list->getCurrentItem() >= 0)
        {
            list->deselectItem(list->getCurrentItem());
        }
        if (item >= 0)
        {
            list->setCurrentItem(item);
            list->selectItem(item);
        }
    }

    // If first item (i.e. the '..' item)
    if ((list->getNumSelectedItems() == 1) && list->isItemSelected(0))
    {
        ctrl = true;
    }

    // If control flag is set, deselect all items
    if (ctrl)
    {
        list->handle(sender, FXSEL(SEL_COMMAND, FileList::ID_DESELECT_ALL), ptr);
    }

    // Popup menu pane
    FXMenuPane* menu = new FXMenuPane(this);
    std::vector<FXMenuPane*> ownedPanes;
    CustomActionMenu* customMenu = NULL;
    XFileExplorer* explorer = dynamic_cast<XFileExplorer*>(mainWindow);
    int x, y;
    FXuint state;
    getRoot()->getCursorPosition(x, y, state);

    int num, itm;
    num = current->list->getNumSelectedItems(&itm);

    auto appendScriptsMenu = [&](FXMenuPane* toolsmenu)
    {
        FXMenuPane* scriptsmenu = new FileContextMenuPane(this, toolsmenu);
        ownedPanes.push_back(scriptsmenu);
        new FXMenuCascade(toolsmenu, _("Scripts"), minirunicon, scriptsmenu);
        readScriptDir(this, scriptsmenu, xf_scriptpath(), ownedPanes);
        new FXMenuSeparator(scriptsmenu);
        new FXMenuCommand(scriptsmenu, _("&Go to Script Folder"), minigotodiricon, this, FilePanel::ID_GO_SCRIPTDIR);
    };

    auto appendFileIconSizeMenu = [&](FXMenuPane* parent)
    {
        FXMenuPane* sizes = new FXMenuPane(this);
        ownedPanes.push_back(sizes);
        new FXMenuRadio(sizes, _("16 px"), current, ID_FILE_ICON_SIZE_16);
        new FXMenuRadio(sizes, _("24 px"), current, ID_FILE_ICON_SIZE_24);
        new FXMenuRadio(sizes, _("32 px"), current, ID_FILE_ICON_SIZE_32);
        new FXMenuCascade(parent, _("File Pane Icon Size"), minibigiconsicon, sizes);
    };

    // The thumbnail baseline is one global value, so it is offered here without a
    // per-pane state: setting it while the pane shows a list is still meaningful,
    // because the other pane may be showing thumbnails (T-04)
    auto appendThumbnailSizeMenu = [&](FXMenuPane* parent)
    {
        FXMenuPane* sizes = new FXMenuPane(this);
        ownedPanes.push_back(sizes);
        new FXMenuRadio(sizes, _("96 px"), current->list, FileList::ID_THUMB_SIZE_96);
        new FXMenuRadio(sizes, _("128 px"), current->list, FileList::ID_THUMB_SIZE_128);
        new FXMenuRadio(sizes, _("192 px"), current->list, FileList::ID_THUMB_SIZE_192);
        new FXMenuRadio(sizes, _("256 px"), current->list, FileList::ID_THUMB_SIZE_256);
        new FXMenuCascade(parent, _("Thumbnail Size"), minibigiconsicon, sizes);
    };

    // Find if both selected items have the same file type
    // This is used to enable / disable compare menu item
    if (num == 2)
    {
        int u1 = 0;
        FXbool isfile1 = true, isfile2 = true;
        for (int u = 0; u < current->list->getNumItems(); u++)
        {
            if (current->list->isItemSelected(u))
            {
                FXString pathname = current->list->getItemPathname(u);
               
                if (u1 == 0)
                {
                    u1 = u;
                    isfile1 = xf_isfile(pathname);
                }
                else
                {
                    isfile2 = xf_isfile(pathname);                    
                }
            }
        }
        // Indicates that both selected items have the same file type (files or directories)
        sameFileType = (isfile1 == isfile2 ? true : false);
    }

    // No selection or control flag set
    if ((num == 0) || current->ctrl)
    {
        // Menu items
        new FXMenuCommand(menu, _("New& File..."), mininewfileicon, current, FilePanel::ID_NEW_FILE);
        new FXMenuCommand(menu, _("New F&older..."), minifoldernewicon, current, FilePanel::ID_NEW_DIR);
        new FXMenuCommand(menu, _("New S&ymlink..."), mininewlinkicon, current, FilePanel::ID_NEW_SYMLINK);
        new FXMenuCommand(menu, _("&Add Bookmark..."), miniaddbookicon, this, FilePanel::ID_ADD_BOOKMARK);
        new FXMenuCommand(menu, _("Fi&lter..."), minifiltericon, current, FilePanel::ID_FILTER);
        new FXMenuSeparator(menu);
        new FXMenuCommand(menu, _("&Paste"), minipasteicon, current, FilePanel::ID_PASTE_CLIPBOARD);
        new FXMenuSeparator(menu);
        new FXMenuCheck(menu, _("&Hidden Files"), current->list, FileList::ID_TOGGLE_HIDDEN);
        new FXMenuSeparator(menu);
        new FXMenuRadio(menu, _("&Details"), current->list, IconList::ID_SHOW_DETAILS);
        new FXMenuRadio(menu, _("&Icons"), current->list, IconList::ID_SHOW_BIG_ICONS);
        new FXMenuRadio(menu, _("&Thumbnails"), current->list, FileList::ID_TOGGLE_THUMBNAIL_VIEW);
        new FXMenuSeparator(menu);
        new FXMenuCommand(menu, _("Zoom &Out"), minizoomouticon, current->list, FileList::ID_ZOOM_OUT);
        new FXMenuCommand(menu, _("Zoom &In"), minizoominicon, current->list, FileList::ID_ZOOM_IN);
        new FXMenuCommand(menu, _("&Reset Zoom"), minizoom100icon, current->list, FileList::ID_ZOOM_RESET);
        appendFileIconSizeMenu(menu);
        appendThumbnailSizeMenu(menu);
        new FXMenuSeparator(menu);
        ownedPanes.push_back(appendFileSortMenu(this, menu, current->list));
        FileList::appendFolderSizeMenu(this, menu, current->list);
        FXMenuPane* toolsmenu = new FileContextMenuPane(this, menu);
        ownedPanes.push_back(toolsmenu);
        new FXMenuCascade(menu, _("T&ools"), minicompareicon, toolsmenu);
        appendScriptsMenu(toolsmenu);
    }
    // Non empty selection
    else
    {
        // Deselect the '..' item
        if (current->list->isItemSelected(0))
        {
            current->list->deselectItem(0);
        }

        // Panel submenu items
        FXMenuPane* submenu = new FileContextMenuPane(this, menu);
        ownedPanes.push_back(submenu);
        new FXMenuCommand(submenu, _("Ne&w File..."), mininewfileicon, current, FilePanel::ID_NEW_FILE);
        new FXMenuCommand(submenu, _("New F&older..."), minifoldernewicon, current, FilePanel::ID_NEW_DIR);
        new FXMenuCommand(submenu, _("New S&ymlink..."), mininewlinkicon, current, FilePanel::ID_NEW_SYMLINK);
        new FXMenuCommand(submenu, _("&Add Bookmark..."), miniaddbookicon, this, FilePanel::ID_ADD_BOOKMARK);
        new FXMenuCommand(submenu, _("Fi&lter..."), minifiltericon, current, FilePanel::ID_FILTER);
        new FXMenuSeparator(submenu);
        new FXMenuCommand(submenu, _("&Paste"), minipasteicon, current, FilePanel::ID_PASTE_CLIPBOARD);
        new FXMenuSeparator(submenu);
        new FXMenuCheck(submenu, _("&Hidden Files"), current->list, FileList::ID_TOGGLE_HIDDEN);
        new FXMenuSeparator(submenu);
        new FXMenuRadio(submenu, _("&Details"), current->list, IconList::ID_SHOW_DETAILS);
        new FXMenuRadio(submenu, _("&Icons"), current->list, IconList::ID_SHOW_BIG_ICONS);
        new FXMenuRadio(submenu, _("&Thumbnails"), current->list, FileList::ID_TOGGLE_THUMBNAIL_VIEW);
        new FXMenuSeparator(submenu);
        new FXMenuCommand(submenu, _("Zoom &Out"), minizoomouticon, current->list, FileList::ID_ZOOM_OUT);
        new FXMenuCommand(submenu, _("Zoom &In"), minizoominicon, current->list, FileList::ID_ZOOM_IN);
        new FXMenuCommand(submenu, _("&Reset Zoom"), minizoom100icon, current->list, FileList::ID_ZOOM_RESET);
        appendFileIconSizeMenu(submenu);
        appendThumbnailSizeMenu(submenu);
        new FXMenuSeparator(submenu);
        ownedPanes.push_back(appendFileSortMenu(this, submenu, current->list));
        FileList::appendFolderSizeMenu(this, submenu, current->list);

#if defined(linux)
        FXString name = current->list->getItemPathname(itm);
        if ((num == 1) && archiveIsMount(name))
        {
            new FXMenuCommand(menu, _("Close Archive Mount"), miniunmounticon, current,
                              FilePanel::ID_ARCHIVE_CLOSE);
            new FXMenuSeparator(menu);
        }
        else if ((num == 1) && (fsdevices->find(name.text()) || mtdevices->find(name.text())))
        {
            new FXMenuCommand(menu, _("&Mount"), minidevicemounticon, current, FilePanel::ID_MOUNT);
            new FXMenuCommand(menu, _("Unmount"), minideviceunmounticon, current, FilePanel::ID_UMOUNT);
            new FXMenuSeparator(menu);
        }
#endif

        // Open: how to open or run the selection
        const FXbool isfile = current->list->getItem(itm) && current->list->isItemFile(itm);
        FXString itemname = isfile ? current->list->getItemFilename(itm) : FXString::null;
        FXString ext2 = itemname.rafter('.', 2).lower();
        FXbool tar2 = (ext2 == "tar.gz") || (ext2 == "tar.bz2") || (ext2 == "tar.xz") || (ext2 == "tar.zst") ||
                      (ext2 == "tar.z");
        ArchiveMenuKind archiveKind = isfile && num == 1 ? archiveMenuKind(itemname) : MENU_NOT_ARCHIVE;
        const FXbool ar = archiveKind != MENU_NOT_ARCHIVE;
        // Running, moving and linking are unavailable inside archive folders
        const FXbool archiveSelection = ArchiveDirectory::handles(current->list->getDirectory()) ||
                                        ArchiveDirectory::contains(current->list->getItemPathname(itm));

        if (num == 1 && (current->list->isItemDirectory(itm) || current->list->isItemArchive(itm)))
        {
            new FXMenuCommand(menu, _("Open in New &Tab"), minifolderopenicon, current,
                              FilePanel::ID_OPEN_NEW_TAB);
        }
        if (isfile)
        {
            new FXMenuCommand(menu, _("Open with &Default App"), minifileopenicon, current, FilePanel::ID_OPEN_DEFAULT_APP);
            new FXMenuCommand(menu, _("Open &With..."), minifileopenicon, current, FilePanel::ID_OPEN_WITH);
            if (archiveKind == MENU_PACKAGE)
            {
                new FXMenuCommand(menu, _("&View"), minipackageicon, current, FilePanel::ID_VIEW);
            }
            else if (!ar)
            {
                new FXMenuCommand(menu, _("&View"), miniviewicon, current, FilePanel::ID_VIEW);
                new FXMenuCommand(menu, _("&Edit"), miniediticon, current, FilePanel::ID_EDIT);
                new FXMenuCommand(menu, _("Edit With..."), miniediticon, current, FilePanel::ID_EDIT_WITH);
            }
            if (!current->list->isItemLink(itm) &&
                ArchiveDirectory::contains(current->list->getItemPathname(itm)))
            {
                new FXMenuCommand(menu, _("Edit a Copy..."), miniediticon, current,
                                  FilePanel::ID_EDIT_ARCHIVE_COPY);
            }
            FXMenuPane* runmenu = new FileContextMenuPane(this, menu);
            ownedPanes.push_back(runmenu);
            FXMenuCascade* runcascade = new FXMenuCascade(menu, _("R&un"), miniexecicon, runmenu);
            if (archiveSelection) runcascade->disable();
            new FXMenuCommand(runmenu, _("E&xecute"), miniexecicon, current, FilePanel::ID_EXECUTE);
            new FXMenuCommand(runmenu, _("Run from &Terminal"), minishellicon, current, FilePanel::ID_RUN_IN_TERMINAL);
            if (xf_administratorActionAvailable(num, current->list->getItemPathname(itm)))
            {
                new FXMenuCommand(runmenu, _("Run as Administrator..."), miniexecicon, current,
                                  FilePanel::ID_RUN_AS_ADMINISTRATOR);
            }
        }

        // Organize: clipboard, copy, move, rename and link
        new FXMenuSeparator(menu);
        new FXMenuCommand(menu, _("&Copy"), minicopyicon, current, FilePanel::ID_COPY_CLIPBOARD);
        FXMenuPane* copymenu = new FileContextMenuPane(this, menu);
        ownedPanes.push_back(copymenu);
        new FXMenuCascade(menu, cascadeLabel(_("Cop&y to...")), minicopyicon, copymenu);
        new FXMenuCommand(copymenu, _("Other Pane"), minicopyicon, current, ID_COPY_OTHER_PANE);
        new FXMenuCommand(copymenu, _("Home"), minihomeicon, current, ID_FILE_COPY_HOME);
        new FXMenuCommand(copymenu, _("Desktop"), minidesktopicon, current, ID_FILE_COPY_DESKTOP);
        new FXMenuSeparator(copymenu);
        new FXMenuCommand(copymenu, _("Choose Folder..."), minifoldericon, current, FilePanel::ID_FILE_COPYTO);
        new FXMenuCommand(menu, _("Copy &Path"), minicopyicon, current, FilePanel::ID_COPYNAME_CLIPBOARD);
        FXMenuPane* movemenu = new FileContextMenuPane(this, menu);
        ownedPanes.push_back(movemenu);
        FXMenuCascade* movecascade = new FXMenuCascade(menu, cascadeLabel(_("&Move to...")), minimoveicon, movemenu);
        if (archiveSelection) movecascade->disable();
        new FXMenuCommand(movemenu, _("Other Pane"), minimoveicon, current, ID_MOVE_OTHER_PANE);
        new FXMenuCommand(movemenu, _("Home"), minihomeicon, current, ID_FILE_MOVE_HOME);
        new FXMenuCommand(movemenu, _("Desktop"), minidesktopicon, current, ID_FILE_MOVE_DESKTOP);
        new FXMenuSeparator(movemenu);
        new FXMenuCommand(movemenu, _("Choose Folder..."), minifoldericon, current, FilePanel::ID_FILE_MOVETO);
        new FXMenuCommand(menu, _("C&ut"), minicuticon, current, FilePanel::ID_CUT_CLIPBOARD);
        new FXMenuCommand(menu, _("&Paste"), minipasteicon, current, FilePanel::ID_PASTE_CLIPBOARD);
        if (num == 1)
        {
            new FXMenuCommand(menu, cascadeLabel(_("Re&name...")), minirenameicon, current,
                              FilePanel::ID_CONTEXT_RENAME);
        }
        if ((num > 1) || (current->bulkRenameFolderItem() >= 0))
        {
            new FXMenuCommand(menu, _("&Bulk Rename..."), minirenameicon, current, FilePanel::ID_CONTEXT_BULK_RENAME);
        }
        FXMenuPane* linkmenu = new FileContextMenuPane(this, menu);
        ownedPanes.push_back(linkmenu);
        FXMenuCascade* linkcascade = new FXMenuCascade(menu, _("&Link"), minilinktoicon, linkmenu);
        if (archiveSelection) linkcascade->disable();
        new FXMenuCommand(linkmenu, _("Other Pane"), minilinktoicon, current, ID_LINK_OTHER_PANE);
        new FXMenuSeparator(linkmenu);
        new FXMenuCommand(linkmenu, _("Choose Folder..."), minifoldericon, current, FilePanel::ID_FILE_SYMLINK);
        // Archive and analysis tools
        new FXMenuSeparator(menu);
        if (archiveKind == MENU_ARCHIVE)
        {
            FXString folder = tar2 ? itemname.rbefore('.', 2) : itemname.rbefore('.', 1);
            new FXMenuCommand(menu, _("&Extract Here"), miniarchexticon, current, FilePanel::ID_EXTRACT_HERE);
            new FXMenuCommand(menu, _("Extr&act to Folder ") + folder, miniarchexticon, current,
                              FilePanel::ID_EXTRACT_TO_FOLDER);
            new FXMenuCommand(menu, _("E&xtract to..."), miniarchexticon, current, FilePanel::ID_EXTRACT);
        }
        else if (archiveKind == MENU_COMPRESSED)
        {
            new FXMenuCommand(menu, _("&Extract here"), miniarchexticon, current, FilePanel::ID_EXTRACT_HERE);
        }
#if defined(linux)
        else if (archiveKind == MENU_PACKAGE)
        {
            new FXMenuCommand(menu, _("Install / Up&grade"), minipackageicon, current, ID_PKG_INSTALL);
            new FXMenuCommand(menu, _("Un&install"), minipackageicon, current, ID_PKG_UNINSTALL);
        }
        // Archives mounted by older versions with archivemount can still be closed
        if (isfile && (num == 1) && archiveMountable(itemname))
        {
            if (!archiveMountedAt(current->list->getItemPathname(itm)).empty())
            {
                new FXMenuCommand(menu, _("Close Archive Mount"), miniunmounticon, current,
                                  FilePanel::ID_ARCHIVE_CLOSE);
            }
        }
#endif
        if (num == 1 && isfile && !ar && !archiveSelection)
        {
            new FXMenuCommand(menu, _("Open as Archive"), miniarchexticon, current, FilePanel::ID_OPEN_AS_ARCHIVE);
            new FXMenuCommand(menu, _("Extract as Archive..."), miniarchexticon, current,
                              FilePanel::ID_EXTRACT_AS_ARCHIVE);
        }
        if (!ar)
        {
            new FXMenuCommand(menu, _("&Add to Archive..."), miniarchaddicon, current, FilePanel::ID_ADD_TO_ARCH);
        }
        FXMenuPane* toolsmenu = new FileContextMenuPane(this, menu);
        ownedPanes.push_back(toolsmenu);
        new FXMenuCascade(menu, _("T&ools"), minicompareicon, toolsmenu);
        if (!ar)
        {
            new FXMenuCommand(toolsmenu, num == 1 ? _("Com&pare...") : _("Com&pare"), minicompareicon, current,
                              FilePanel::ID_COMPARE);
        }
        if (num > 1)
        {
            new FXMenuCommand(toolsmenu, _("Compare &Sizes"), minicharticon, current, FilePanel::ID_DIR_USAGE);
        }
#if defined(linux)
        if ((num == 1) && !ar && isfile)
        {
            new FXMenuCommand(toolsmenu, _("Packages &Query "), minipackageicon, current, FilePanel::ID_PKG_QUERY);
        }
#endif
        appendScriptsMenu(toolsmenu);

        // Remove
        new FXMenuSeparator(menu);
        new FXMenuCommand(menu, _("M&ove to Trash"), minideleteicon, current, FilePanel::ID_FILE_TRASH);
        if (current->list->isInTrash())
        {
            new FXMenuCommand(menu, _("Restore &From Trash"), minirestoreicon, current, FilePanel::ID_FILE_RESTORE);
        }
        new FXMenuCommand(menu, _("&Delete"), minideletepermicon, current, FilePanel::ID_FILE_DELETE);

        // Extensions, pane options and properties (Custom Actions adds its own separator)
        if (explorer && explorer->getCustomActions())
        {
            customMenu = explorer->getCustomActions()->appendContextMenu(menu, this);
        }
        else
        {
            new FXMenuSeparator(menu);
        }
        new FXMenuCascade(menu, _("Pane&l"), NULL, submenu);
        new FXMenuCommand(menu, _("P&roperties"), miniattribicon, current, FilePanel::ID_PROPERTIES);
    }
    if (!customMenu && explorer && explorer->getCustomActions())
    {
        customMenu = explorer->getCustomActions()->appendContextMenu(menu, this);
    }
    xf_windowcolors(menu);
    themeImproveMenuContrast(menu);
    menu->create();

    // Reset flags
    ctrl = false;
    shiftf10 = false;

    menu->popup(NULL, x, y);
    getApp()->runModalWhileShown(menu);
    delete menu;
    for (auto pane = ownedPanes.rbegin(); pane != ownedPanes.rend(); ++pane)
    {
        delete *pane;
    }
    delete customMenu;

    return 1;
}


// Read all executable file names that are located into the script directory
// Sort entries alphabetically, directories first
int FilePanel::readScriptDir(FXWindow* owner, FXMenuPane* scriptsmenu, FXString dir,
                             std::vector<FXMenuPane*>& ownedPanes, FXObject* target, FXSelector selector)
{
    DIR* dp;
    struct dirent** namelist;
    if (!target)
    {
        target = this;
        selector = ID_RUN_SCRIPT;
    }

    // Open directory
    if ((dp = opendir(dir.text())) == NULL)
    {
        return 0;
    }

    // Possibly add a / at the end of the directory name
    if (dir[dir.length() - 1] != '/')
    {
        dir = dir + "/";
    }

    // First, read only directory entries and sort them alphabetically
    int n;
    n = scandir(dir.text(), &namelist, NULL, alphasort);
    if (n < 0)
    {
        perror("scandir");
    }
    else
    {
        for (int k = 0; k < n; k++)
        {
            // Avoid hidden directories and '.' and '..'
            if (namelist[k]->d_name[0] != '.')
            {
                FXString pathname = dir + namelist[k]->d_name;

                // Recurse if non empty directory
                if (xf_isdirectory(pathname))
                {
                    if (!xf_isemptydir(pathname))
                    {
                        FXMenuPane* submenu = new FileContextMenuPane(owner, scriptsmenu);
                        ownedPanes.push_back(submenu);
                        new FXMenuCascade(scriptsmenu, namelist[k]->d_name, NULL, submenu);
                        readScriptDir(owner, submenu, pathname, ownedPanes, target, selector);
                    }
                }
            }
            free(namelist[k]);
        }
        free(namelist);
    }

    // Then, read only executable files and sort them alphabetically
    n = scandir(dir.text(), &namelist, NULL, alphasort);
    if (n < 0)
    {
        perror("scandir");
    }
    else
    {
        for (int k = 0; k < n; k++)
        {
            // Add only executable files to the list
            FXString pathname = dir + namelist[k]->d_name;
            if (!xf_isdirectory(pathname) && xf_isreadexecutable(pathname))
            {
                FXMenuCommand* command = new FXMenuCommand(
                    scriptsmenu, namelist[k]->d_name + FXString("\t\t") + pathname, miniexecicon, target,
                    selector);
                command->setHelpText(pathname);
            }
            free(namelist[k]);
        }
        free(namelist);
    }

    // Close directory
    (void)closedir(dp);

    return 1;
}


// Run Terminal in the selected directory
long FilePanel::onCmdXTerm(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FXString terminal = xf_terminalprogram(getApp());
    if (terminal.empty() || !xf_existcommand(terminal))
    {
        MessageBox::warning(this, BOX_OK, _("Warning"),
                            _("Terminal unavailable. Please select a terminal in Preferences."));
        return 0;
    }
    FXString directory = current->list->getDirectory();
    FXString cmd = xf_terminalcommand(terminal, directory);
    getApp()->beginWaitCursor();
#ifdef STARTUP_NOTIFICATION
    int ret = runcmd(cmd, terminal.before(' '), directory, startlocation, false, "");
#else
    int ret = runcmd(cmd, directory, startlocation);
#endif
    getApp()->endWaitCursor();
    if (ret < 0)
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Can't execute command %s"), cmd.text());
        return 0;
    }
    current->list->setFocus();
    return 1;
}


long FilePanel::onCmdCreateArchiveFromDrop(FXObject*, FXSelector, void* ptr)
{
    if (!ptr)
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("No dropped items were provided"));
        return 0;
    }
    const FileDropRequest* request = static_cast<const FileDropRequest*>(ptr);
    createArchiveFromDrop(request->targetDirectory, request->sources);
    return 1;
}


// An archive that can't be read leaves the pane on the folder holding it
long FilePanel::onArchiveFailed(FXObject*, FXSelector, void*)
{
    const FXString directory = list->getDirectory();
    if (!ArchiveDirectory::handles(directory) || RemoteDirectory::error(directory).empty()) return 1;
    const FXString parent = ArchiveDirectory::realFolder(directory);
    ArchiveDirectory::forgetForcedArchive(ArchiveDirectory::outerArchiveFile(directory));
    list->setDirectory(parent);
    updatePath();
    updateLocation();
    if (current == this) dirpanel->setDirectory(list->getDirectory(), true);
    return 1;
}


long FilePanel::onCmdExtractArchiveFromDrop(FXObject*, FXSelector, void* ptr)
{
    if (!ptr)
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("No dropped archive was provided"));
        return 0;
    }
    const FileDropRequest* request = static_cast<const FileDropRequest*>(ptr);
    if (request->sources.size() != 1)
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Only one archive can be extracted at a time"));
        return 0;
    }
    extractArchiveFromDrop(request->targetDirectory, request->sources.front());
    return 1;
}


void FilePanel::createArchiveFromDrop(const FXString& targetdir, const std::vector<FXString>& sources)
{
    if (requiresMountedShare()) return;
    if (rejectInArchive()) return;
    if (sources.empty())
    {
        MessageBox::warning(this, BOX_OK, _("Warning"), _("No files were selected to add to the archive"));
        return;
    }
    if (!xf_isdirectory(targetdir))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("%s is not a folder"), targetdir.text());
        return;
    }
    if (!xf_iswritable(targetdir))
    {
        MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"), targetdir.text());
        return;
    }

    FXString archiveName = sources.size() == 1 ? FXPath::name(sources.front()) : FXString("archive");
    FXString archive = targetdir + PATHSEPSTRING + archiveName + ".tar.gz";
    if (archdialog == NULL)
    {
        archdialog = new ArchInputDialog(this, "");
    }
    archdialog->setText(archive);
    archdialog->CursorEnd();
    if (!archdialog->execute()) return;
    archive = archdialog->getText();
    if (archive.empty())
    {
        MessageBox::warning(this, BOX_OK, _("Warning"), _("File name is empty, operation cancelled"));
        return;
    }
    archive = xf_filepath(archive, targetdir);

    FXString ext1 = FXPath::extension(archive).lower();
    FXString ext2 = archive.rafter('.', 2).lower();
    FXString command;
    if ((ext2 == "tar.gz") || (ext2 == "tar.bz2") || (ext2 == "tar.xz") || (ext2 == "tar.zst") ||
        (ext1 == "tgz") || (ext1 == "tbz") || (ext1 == "tbz2") || (ext1 == "txz") ||
        (ext1 == "tzst") || (ext1 == "taz"))
    {
        command = "tar -acvf ";
    }
    else if (ext1 == "tar")
    {
        command = "tar -cvf ";
    }
    else if (ext1 == "zip")
    {
        command = "zip -r ";
    }
    else if (ext1 == "7z")
    {
        command = "7z a -bb1 ";
    }
    else if (ext1 == "rar")
    {
        command = "rar a ";
    }
    else
    {
        MessageBox::warning(this, BOX_OK, _("Warning"),
                            _("Choose a tar, zip, 7z, or rar archive name"));
        return;
    }
    FXString archiveDirectory = FXPath::directory(archive);
    if (!xf_isdirectory(archiveDirectory))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("%s is not a folder"), archiveDirectory.text());
        return;
    }
    if (!xf_iswritable(archiveDirectory))
    {
        MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"),
                          archiveDirectory.text());
        return;
    }

    command += xf_quote(archive) + " ";
    for (const FXString& source : sources)
    {
        if (!xf_existfile(source))
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Dropped file %s no longer exists"), source.text());
            return;
        }
        command += xf_quote(source) + " ";
    }

    File* file = new File(this, _("Create archive"), ARCHIVE);
    file->create();
    file->archive(xf_quote(archive), command, sources);
    delete file;
    if (current->list->getDirectory() == targetdir) onCmdRefresh(0, 0, 0);
}


void FilePanel::extractArchiveFromDrop(const FXString& targetdir, const FXString& archive)
{
    if (requiresMountedShare()) return;
    if (rejectInArchive()) return;
    if (!xf_isdirectory(targetdir))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("%s is not a folder"), targetdir.text());
        return;
    }
    if (!xf_iswritable(targetdir))
    {
        MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"), targetdir.text());
        return;
    }
    if (!xf_isfile(archive))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Archive %s no longer exists"), archive.text());
        return;
    }

    extractExternalArchive(this, archive, targetdir);
    refreshPanelsShowing(targetdir);
}


// The target may be shown by either panel, or by a tab that is not the current panel
void FilePanel::refreshPanelsShowing(const FXString& dir)
{
    for (FilePanel* panel : {this, next})
    {
        if (panel && panel->list->getDirectory() == dir) panel->list->scan(true);
    }
}


// Add files or directory to an archive
long FilePanel::onCmdAddToArch(FXObject*, FXSelector, void* ptr)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FileList* l = current->targetList();
    const FXString workdir = (actionlist && ptr) ? *static_cast<const FXString*>(ptr) : current->targetDirectory();
    int ret;
    FXString name, ext1, ext2, cmd, archive = "";
    std::vector<FXString> items;
    File* f;

    // Possibly deselect the '..' directory
    deselectParentItem(l);

    // Return if nothing is selected
    if (l->getNumSelectedItems() == 0)
    {
        return 0;
    }

    // If only one item is selected, use its name as a starting guess for the archive name
    if (l->getNumSelectedItems() == 1)
    {
        for (int u = 0; u < l->getNumItems(); u++)
        {
            if (l->isItemSelected(u))
            {
                name = l->getItemFilename(u);
                break;
            }
        }
        archive = FXPath::name(name);
    }

    // Initial archive name with full path and default extension
    FXString archpath = workdir;
    if (archpath == PATHSEPSTRING)
    {
        archive = archpath + archive + ".tar.gz";
    }
    else
    {
        archive = archpath + PATHSEPSTRING + archive + ".tar.gz";
    }

    // Archive dialog
    std::unique_ptr<ArchInputDialog> ownedDialog;
    ArchInputDialog* dlg = archdialog;
    if (actionlist)
    {
        ownedDialog.reset(new ArchInputDialog(dialogOwner(), ""));
        dlg = ownedDialog.get();
    }
    else if (archdialog == NULL)
    {
        archdialog = dlg = new ArchInputDialog(this, "");
    }
    dlg->setText(archive);
    dlg->CursorEnd();

    if (dlg->execute())
    {
        if (dlg->getText() == "")
        {
            MessageBox::warning(dialogOwner(), BOX_OK, _("Warning"), _("File name is empty, operation cancelled"));
            return 0;
        }

        // Get string and preserve escape characters
        archive = xf_quote(dlg->getText());

        // Get extensions of the archive name
        ext1 = dlg->getText().rafter('.', 1).lower();
        ext2 = dlg->getText().rafter('.', 2).lower();

        // Handle different archive formats
        FXbool singleStream = (ext1 == "gz" || ext1 == "bz2" || ext1 == "xz" || ext1 == "zst") &&
                              ext2 != "tar.gz" && ext2 != "tar.bz2" && ext2 != "tar.xz" && ext2 != "tar.zst";
        if (singleStream)
        {
            if (l->getNumSelectedItems() != 1)
            {
                MessageBox::warning(dialogOwner(), BOX_OK, _("Warning"),
                                    _("A single-stream archive needs exactly one selected file."));
                return 0;
            }
            for (int u = 0; u < l->getNumItems(); u++)
            {
                if (l->isItemSelected(u))
                {
                    name = l->getItemFilename(u);
                    if (actionlist) name = FXPath::relative(workdir, l->getItemPathname(u));
                    else if (l->isInTrash()) name = l->getItemPathname(u);
                    break;
                }
            }
            if (!name.empty() && name[0] == '-') name.prepend("./");
            items.push_back(name);
            archive = xf_quote(dlg->getText());
            if (ext1 == "gz") cmd = "gzip -c -- " + xf_quote(name) + " > " + archive;
            else if (ext1 == "bz2") cmd = "bzip2 -c -- " + xf_quote(name) + " > " + archive;
            else if (ext1 == "xz") cmd = "xz -c -- " + xf_quote(name) + " > " + archive;
            else cmd = "zstd -q -c -- " + xf_quote(name) + " > " + archive;
        }
        else if ((ext2 == "tar.gz") || (ext2 == "tar.bz2") || (ext2 == "tar.xz") || (ext2 == "tar.zst"))
        {
            cmd = "tar -acvf " + archive + " ";
        }
        else if ((ext1 == "tgz") || (ext1 == "tbz2") || (ext1 == "tbz") || (ext1 == "txz") || (ext1 == "tzst"))
        {
            cmd = "tar -acvf " + archive + " ";
        }
        else if (ext1 == "tar")
        {
            cmd = "tar -cvf " + archive + " ";
        }
        else if (ext1 == "gz")
        {
            cmd = "gzip -v ";
        }
        else if (ext1 == "bz2")
        {
            cmd = "bzip2 -v ";
        }
        else if (ext1 == "zst")
        {
            cmd = "zstd ";
        }
        else if (ext1 == "xz")
        {
            cmd = "xz -v ";
        }
        else if (ext1 == "zip")
        {
            cmd = "zip -r " + archive + " ";
        }
        else if (ext1 == "7z")
        {
            cmd = "7z a -bb1 " + archive + " ";
        }
        else if (ext1 == "rar")
        {
            cmd = "rar a " + archive + " ";
        }
        // Default archive format
        else
        {
            archive += ".tar.gz";
            cmd = "tar -acvf " + archive + " ";
        }

        if (!singleStream)
        {
            for (int u = 0; u < l->getNumItems(); u++)
            {
                if (l->isItemSelected(u))
                {
                    // Don't include '..' in the list
                    name = l->getItemFilename(u);
                    if (name != "..")
                    {
                        if (actionlist) name = FXPath::relative(workdir, l->getItemPathname(u));
                        else if (l->isInTrash()) name = l->getItemPathname(u);
                        if (!name.empty() && name[0] == '-') name.prepend("./");
                        items.push_back(name);
                        cmd += " ";
                        cmd = cmd + xf_quote(name);
                        cmd += " ";
                    }
                }
            }
        }

        ret = chdir(workdir.text());
        if (ret < 0)
        {
            MessageBox::error(dialogOwner(), BOX_OK, _("Error"), _("Can't enter folder %s: %s"),
                              workdir.text(), strerror(errno));
            return 0;
        }

        // File object
        f = new File(dialogOwner(), _("Create archive"), ARCHIVE);
        f->create();

        // Create archive
        f->archive(archive, cmd, items);
        ret = chdir(startlocation.text());
        if (ret < 0)
        {
            int errcode = errno;
            if (errcode)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s: %s"), startlocation.text(),
                                  strerror(errcode));
            }
            else
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s"), startlocation.text());
            }

            delete f;
            return 0;
        }

        delete f;

        // Force panel refresh
        if (!actionlist) onCmdRefresh(0, 0, 0);
    }
    return 1;
}

long FilePanel::onCmdOpenAsArchive(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare() || rejectInArchive()) return 1;
    FileList* l = current->targetList();
    int item;
    if (l->getNumSelectedItems(&item) != 1 || !l->isItemFile(item))
    {
        MessageBox::error(dialogOwner(), BOX_OK, _("Open as Archive"), "%s",
                          _("Select one regular file to open as an archive."));
        return 1;
    }
    const FXString path = l->getItemPathname(item);
    if (ArchiveDirectory::offerSplitArchive(dialogOwner(), path)) return 1;
    if (!ArchiveDirectory::forceArchive(path))
    {
        MessageBox::error(dialogOwner(), BOX_OK, _("Open as Archive"), "%s",
                          _("The selected file can't be opened as an archive."));
        return 1;
    }
    current->navigatePane(path);
    return 1;
}

long FilePanel::onCmdEditArchiveCopy(FXObject*, FXSelector, void*)
{
    FileList* l = current->targetList();
    int item;
    if (l->getNumSelectedItems(&item) != 1 || !l->isItemFile(item) || l->isItemLink(item) ||
        !ArchiveDirectory::contains(l->getItemPathname(item)))
    {
        MessageBox::error(dialogOwner(), BOX_OK, _("Edit a Copy"), "%s",
                          _("Select one regular file inside an archive folder."));
        return 1;
    }

    const FXString source = l->getItemPathname(item);
    const FXString folder = ArchiveDirectory::realFolder(source);
    const FXString suggested = folder + PATHSEPSTRING + FXPath::name(source);
    FileDialog browse(dialogOwner(), _("Save a Copy to Edit"));
    const char* patterns[] =
    {
        _("All Files"), "*", NULL
    };
    browse.setDirectory(folder);
    browse.setFilename(suggested);
    browse.setPatternList(patterns);
    browse.setSelectMode(SELECT_FILE_ANY);
    if (!browse.execute()) return 1;

    const FXString chosen = browse.getFilename();
    FXString target;
    FXbool saved = ArchiveDirectory::extract(dialogOwner(), {source}, chosen, &target);
    refreshPanelsShowing(FXPath::directory(chosen));
    if (!saved) return 1;

    vector_FXString paths;
    paths.push_back(target);
    if (!xf_editFiles(dialogOwner(), paths, FXPath::directory(target), startlocation,
                      ID_EDIT_WITH, mainWindow, XFileExplorer::ID_PREFS))
    {
        MessageBox::warning(dialogOwner(), BOX_OK, _("Edit a Copy"),
                            _("The copy was saved to %s, but no editor could be selected. Open it from that location."),
                            target.text());
    }
    return 1;
}


// Extract archive to selected folder
long FilePanel::onCmdExtract(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FileList* l = current->targetList();
    FXString dir, archive;

    // File selection dialog
    FileDialog browse(dialogOwner(), _("Select a Destination Folder"));
    const char* patterns[] =
    {
        _("All Files"), "*", NULL
    };
    browse.setDirectory(homedir);
    browse.setPatternList(patterns);
    browse.setSelectMode(SELECT_FILE_DIRECTORY);

    int item;
    l->getNumSelectedItems(&item);
    if (l->getItem(item))
    {
        archive = l->getItemPathname(item);
        // Extract archive
        if (browse.execute())
        {
            dir = browse.getFilename();

            if (xf_iswritable(dir))
            {
                extractExternalArchive(dialogOwner(), archive, dir);
                refreshPanelsShowing(dir);
            }
            else
            {
                MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"),
                                  dir.text());
            }
        }
    }

    // Force panel refresh
    if (!actionlist) onCmdRefresh(0, 0, 0);

    return 1;
}

long FilePanel::onCmdExtractAsArchive(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare() || rejectInArchive()) return 1;
    FileList* l = current->targetList();
    int item;
    if (l->getNumSelectedItems(&item) != 1 || !l->isItemFile(item))
    {
        MessageBox::error(dialogOwner(), BOX_OK, _("Extract as Archive"), "%s",
                          _("Select one regular file to extract as an archive."));
        return 1;
    }
    const FXString archive = l->getItemPathname(item);
    if (ArchiveDirectory::offerSplitArchive(dialogOwner(), archive)) return 1;
    FileDialog browse(dialogOwner(), _("Select a Destination Folder"));
    const char* patterns[] =
    {
        _("All Files"), "*", NULL
    };
    browse.setDirectory(current->targetDirectory());
    browse.setPatternList(patterns);
    browse.setSelectMode(SELECT_FILE_DIRECTORY);
    if (!browse.execute()) return 1;
    const FXString target = browse.getFilename();
    ArchiveDirectory::extractAll(dialogOwner(), archive, target);
    refreshPanelsShowing(target);
    return 1;
}


// Extract archive to a folder name based on the archive name
long FilePanel::onCmdExtractToFolder(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FileList* l = current->targetList();
    FXString name, ext1, ext2, dirname, dirpath, cdir;

    int item;
    l->getNumSelectedItems(&item);
    if (l->getItem(item))
    {
        cdir = (l->getListType() & FILELIST_SEARCH) ? FXPath::directory(l->getItemPathname(item)) : l->getDirectory();
        // Archive name and extensions
        name = l->getItemFilename(item);
        ext1 = name.rafter('.', 1).lower();
        ext2 = name.rafter('.', 2).lower();

        // Destination folder name
        if ((ext2 == "tar.gz") || (ext2 == "tar.bz2") || (ext2 == "tar.xz") || (ext2 == "tar.zst") || (ext2 == "tar.z"))
        {
            dirname = name.rbefore('.', 2);
        }
        else
        {
            dirname = name.rbefore('.', 1);
        }

        // Create the new dir according to the current umask
        // Don't complain if directory already exists
        int mask = umask(0);
        umask(mask);
        dirpath = cdir + PATHSEPSTRING + dirname;
        errno = 0;
        int ret = ::mkdir(dirpath.text(), 511 & ~mask);
        int errcode = errno;
        if ((ret == -1) && (errcode != EEXIST))
        {
            if (errcode)
            {
                MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't create folder %s: %s"), dirpath.text(),
                                  strerror(errcode));
            }
            else
            {
                MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't create folder %s"), dirpath.text());
            }
            return 0;
        }

        FXString archive = l->getItemPathname(item);
        extractExternalArchive(dialogOwner(), archive, dirpath);
        refreshPanelsShowing(dirpath);
    }

    // Force panel refresh
    if (!actionlist) onCmdRefresh(0, 0, 0);

    return 1;
}


// Extract archive in the current directory
long FilePanel::onCmdExtractHere(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FileList* l = current->targetList();
    FXString cdir;

    int item;
    l->getNumSelectedItems(&item);
    if (l->getItem(item))
    {
        cdir = (l->getListType() & FILELIST_SEARCH) ? FXPath::directory(l->getItemPathname(item)) : l->getDirectory();
        if (xf_iswritable(cdir))
        {
            FXString archive = l->getItemPathname(item);
            extractExternalArchive(dialogOwner(), archive, cdir);
            refreshPanelsShowing(cdir);
        }
        else
        {
            MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"), cdir.text());
        }
    }

    // Force panel refresh
    if (!actionlist) onCmdRefresh(0, 0, 0);

    return 1;
}


#if defined(linux)
class ArchiveSaveWarning : public MessageBox
{
    FilePanel* watcher;
public:
    ArchiveSaveWarning(FilePanel* owner, const FXString& archive) :
        MessageBox(owner, _("Warning"),
                   FXStringFormat(_("Archive %s is still being saved. Don't move or delete it until saving has finished."),
                                  archive.text()), bigwarningicon, BOX_OK), watcher(owner)
    {
    }

    void dismiss()
    {
        watcher->forgetArchiveSaveWarning(this);
        delete this;
    }

    long handle(FXObject* sender, FXSelector selector, void* data) override
    {
        if (FXSELTYPE(selector) == SEL_CLOSE ||
            (FXSELTYPE(selector) == SEL_COMMAND &&
             (FXSELID(selector) == ID_CLICKED_OK || FXSELID(selector) == ID_CANCEL)))
        {
            dismiss();
            return 1;
        }
        return MessageBox::handle(sender, selector, data);
    }
};

void FilePanel::watchArchiveSave(pid_t process, const FXString& archive, const struct stat& before,
                                 const FXString& signature, FXbool verify, FXuint warningMs)
{
    ArchiveSave save = { process, archive, before, signature,
                         FXThread::time() + (FXTime)warningMs * 1000000LL, verify, false, NULL };
    archiveSaves.push_back(save);
    if (archiveSaves.size() == 1) getApp()->addTimeout(this, ID_ARCHIVE_SAVE_TIMER, 100);
}

void FilePanel::forgetArchiveSaveWarning(ArchiveSaveWarning* warning)
{
    for (ArchiveSave& save : archiveSaves)
        if (save.warning == warning) save.warning = NULL;
}

long FilePanel::onArchiveSaveTimeout(FXObject*, FXSelector, void*)
{
    for (size_t i = 0; i < archiveSaves.size(); ++i)
    {
        if (!archiveSaves[i].process) continue;
        errno = 0;
        int result = kill(archiveSaves[i].process, 0);
        int error = errno;
        if (result != 0 && error == ESRCH)
            archiveSaves[i].process = 0;
        else if (result != 0 && error != EPERM)
            appLog(APP_LOG_ERRORS, "archive-save-process-check-failed", strerror(error));
    }
    for (size_t i = 0; i < archiveSaves.size(); ++i)
    {
        ArchiveSave save = archiveSaves[i];
        if (!save.process)
        {
            FXbool stillSaving = false;
            for (const ArchiveSave& other : archiveSaves)
            {
                if (other.archive != save.archive) continue;
                if (other.process) stillSaving = true;
                if (!save.verify && other.verify) save = other;
            }
            if (stillSaving) continue;
            for (ArchiveSave& other : archiveSaves)
                if (other.archive == save.archive && other.warning) other.warning->dismiss();
            archiveSaves.erase(std::remove_if(archiveSaves.begin(), archiveSaves.end(),
                                             [&](const ArchiveSave& other) { return other.archive == save.archive; }),
                               archiveSaves.end());
            refreshPanelsShowing(FXPath::directory(save.archive));
            if (save.verify) archiveVerifySave(save.archive, save.before, save.signature);
            if (!archiveSaves.empty() || !archiveVerifications.empty())
                getApp()->addTimeout(this, ID_ARCHIVE_SAVE_TIMER, 100);
            return 1;
        }
    }
    for (size_t i = 0; i < archiveSaves.size(); ++i)
    {
        ArchiveSave save = archiveSaves[i];
        if (!save.process) continue;
        if (!save.warned && FXThread::time() >= save.deadline)
        {
            archiveSaves[i].warned = true;
            ArchiveSaveWarning* warning = new ArchiveSaveWarning(this, save.archive);
            archiveSaves[i].warning = warning;
            warning->create();
            warning->show(PLACEMENT_OWNER);
            if (!archiveSaves.empty() || !archiveVerifications.empty())
                getApp()->addTimeout(this, ID_ARCHIVE_SAVE_TIMER, 100);
            return 1;
        }
    }
    for (size_t i = 0; i < archiveVerifications.size(); ++i)
    {
        ArchiveVerification& verification = archiveVerifications[i];
        char buffer[4096];
        ssize_t count = -1;
        int error = 0;
        for (int n = 0; n < 8; ++n)
        {
            count = ::read(verification.fd, buffer, sizeof(buffer));
            if (count > 0)
            {
                if (verification.output.length() < 16384)
                    verification.output.append(buffer, FXMIN((FXint)count, 16384 - verification.output.length()));
            }
            else if (count < 0 && errno == EINTR) continue;
            else
            {
                if (count < 0 && errno != EAGAIN && errno != EWOULDBLOCK) error = errno;
                break;
            }
        }
        if (count != 0 && !error) continue;
        FXbool stillSaving = false;
        for (const ArchiveSave& save : archiveSaves)
            if (save.archive == verification.archive) stillSaving = true;
        if (stillSaving && !error) continue;
        ArchiveVerification completed = verification;
        ::close(completed.fd);
        archiveVerifications.erase(archiveVerifications.begin() + i);
        struct stat current;
        if (error || completed.output.empty() ||
            (completed.output[0] != 'S' && completed.output[0] != 'F'))
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't verify archive %s: %s"),
                              completed.archive.text(), error ? strerror(error) : _("verification did not complete"));
        }
        else if (stat(completed.archive.text(), &current) != 0 ||
                 current.st_dev != completed.checked.st_dev || current.st_ino != completed.checked.st_ino ||
                 current.st_size != completed.checked.st_size ||
                 current.st_mtim.tv_sec != completed.checked.st_mtim.tv_sec ||
                 current.st_mtim.tv_nsec != completed.checked.st_mtim.tv_nsec ||
                 current.st_ctim.tv_sec != completed.checked.st_ctim.tv_sec ||
                 current.st_ctim.tv_nsec != completed.checked.st_ctim.tv_nsec)
        {
            MessageBox::error(this, BOX_OK, _("Error"),
                              _("Archive %s changed while it was being verified. No automatic recovery was attempted."),
                              completed.archive.text());
        }
        else if (completed.output[0] == 'F')
        {
            FXString problem = completed.output.mid(1, completed.output.length() - 1).trim();
            archiveVerifyProblem(completed.archive, completed.before,
                                 problem.empty() ? FXString(_("the saved archive can't be read")) : problem);
        }
        if (!archiveSaves.empty() || !archiveVerifications.empty())
            getApp()->addTimeout(this, ID_ARCHIVE_SAVE_TIMER, 100);
        return 1;
    }
    if (!archiveSaves.empty() || !archiveVerifications.empty())
        getApp()->addTimeout(this, ID_ARCHIVE_SAVE_TIMER, 100);
    return 1;
}

// Install/Upgrade package
long FilePanel::onCmdPkgInstall(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FXString name, path, cmd, dir;
    File* f;

    int itm;
    current->list->getNumSelectedItems(&itm);
    if (current->list->getItem(itm))
    {
        name = current->list->getItemFilename(itm);
        path = xf_quote(current->list->getItemPathname(itm));

        // Command to perform
        FXString ext = FXPath::extension(name);
        if (comparecase(ext, "rpm") == 0)
        {
            cmd = "rpm -Uvh " + path;
        }
        else if (comparecase(ext, "deb") == 0)
        {
            cmd = "dpkg -i " + path;
        }

        // Wait cursor
        getApp()->beginWaitCursor();

        // File object
        f = new File(this, _("Package Install / Upgrade"), PKG_INSTALL);
        f->create();

        // Install/Upgrade package
        f->pkgInstall(name, cmd);

        getApp()->endWaitCursor();
        delete f;
    }

    // Force panel refresh
    onCmdRefresh(0, 0, 0);

    return 1;
}


FXbool FilePanel::lookupPackageIdentity(const FXString& path, FXuint format, FXuint timeoutMs)
{
    pid_t process;
    int fd;
    if (!startPackageLookup(path, format, process, fd))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Can't read package identity from %s: %s"),
                          path.text(), strerror(errno));
        return false;
    }
    PackageLookup lookup = { path, format, process, fd, FXThread::time() + (FXTime)timeoutMs * 1000000LL,
                             FXString::null };
    packageLookups.push_back(lookup);
    if (packageLookups.size() == 1) getApp()->addTimeout(this, ID_PACKAGE_LOOKUP_TIMER, 100);
    return true;
}


long FilePanel::onPackageLookupTimeout(FXObject*, FXSelector, void*)
{
    for (size_t i = 0; i < packageLookups.size(); ++i)
    {
        PackageLookup& lookup = packageLookups[i];
        char buffer[258];
        ssize_t count;
        int error = 0;
        do
        {
            count = read(lookup.fd, buffer, sizeof(buffer));
            if (count > 0) lookup.output.append(buffer, count);
            else if (count < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) error = errno;
        } while (count > 0);
        FXbool timedOut = count != 0 && FXThread::time() >= lookup.deadline;
        if (count < 0 && !error && !timedOut) continue;

        PackageLookup completed = lookup;
        packageLookups.erase(packageLookups.begin() + i);
        if (timedOut || error) stopChildGroup(completed.process, "package-lookup-stop-failed");
        ::close(completed.fd);
        if (!packageLookups.empty()) getApp()->addTimeout(this, ID_PACKAGE_LOOKUP_TIMER, 100);

        FXString identity = completed.output.empty() ? FXString::null :
                            completed.output.mid(1, completed.output.length() - 1).trim();
        FXbool valid = !timedOut && !error && completed.output.length() <= 257 &&
                       !completed.output.empty() && completed.output[0] == 'S' &&
                       !identity.empty() && identity[0] != '-';
        for (FXint j = 0; valid && j < identity.length(); ++j)
        {
            char c = identity[j];
            valid = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '+';
        }
        if (!valid)
        {
            if (timedOut)
                MessageBox::error(this, BOX_OK, _("Error"), _("Reading the package identity timed out: %s"),
                                  completed.path.text());
            else if (error)
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't read package identity from %s: %s"),
                                  completed.path.text(), strerror(error));
            else
                MessageBox::error(this, BOX_OK, _("Error"),
                                  _("The package identity could not be read from %s"), completed.path.text());
            return 1;
        }
        if (MessageBox::question(this, BOX_OK_CANCEL, _("Confirm Package Removal"),
                                 _("Uninstall package %s?"), identity.text()) != BOX_CLICKED_OK)
            return 1;
        getApp()->beginWaitCursor();
        File* f = new File(this, _("Package Uninstall"), PKG_UNINSTALL);
        f->create();
        f->pkgUninstall(identity, completed.format);
        getApp()->endWaitCursor();
        delete f;
        onCmdRefresh(0, 0, 0);
        return 1;
    }
    if (!packageLookups.empty()) getApp()->addTimeout(this, ID_PACKAGE_LOOKUP_TIMER, 100);
    return 1;
}


// Uninstall package based on its name (package version is ignored)
long FilePanel::onCmdPkgUninstall(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    int itm;
    current->list->getNumSelectedItems(&itm);
    if (current->list->getItem(itm))
    {
        FXString path = current->list->getItemPathname(itm);
        FXString extension = FXPath::extension(path).lower();
        FXuint format;
        if (extension == "rpm") format = RPM_PKG;
        else if (extension == "deb") format = DEB_PKG;
        else
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Unsupported package format: %s"), extension.text());
            return 1;
        }
        lookupPackageIdentity(path, format);
    }
    return 1;
}


#endif


// Force FilePanel and DirPanel refresh
long FilePanel::onCmdRefresh(FXObject*, FXSelector, void*)
{
    // Refresh panel
    FXString dir = list->getDirectory();

    list->setDirectory(ROOTDIR, false);
    list->setDirectory(dir, false);
    updatePath();

    // Focus on current panel
    current->list->setFocus();

    return 1;
}


// Handle item selection
long FilePanel::onCmdSelect(FXObject* sender, FXSelector sel, void* ptr)
{
    current->list->setFocus();
    switch (FXSELID(sel))
    {
    case ID_SELECT_ALL:
        current->list->handle(sender, FXSEL(SEL_COMMAND, FileList::ID_SELECT_ALL), ptr);
        return 1;

    case ID_DESELECT_ALL:
        current->list->handle(sender, FXSEL(SEL_COMMAND, FileList::ID_DESELECT_ALL), ptr);
        return 1;

    case ID_SELECT_INVERSE:
        current->list->handle(sender, FXSEL(SEL_COMMAND, FileList::ID_SELECT_INVERSE), ptr);
        return 1;
    }
    return 1;
}


// Handle show commands
long FilePanel::onCmdShow(FXObject* sender, FXSelector sel, void* ptr)
{
    switch (FXSELID(sel))
    {
    case ID_SHOW_BIG_ICONS:
        current->list->handle(sender, FXSEL(SEL_COMMAND, FileList::ID_SHOW_BIG_ICONS), ptr);
        break;

    case ID_SHOW_MINI_ICONS:
        current->list->handle(sender, FXSEL(SEL_COMMAND, FileList::ID_SHOW_MINI_ICONS), ptr);
        break;

    case ID_SHOW_DETAILS:
        current->list->handle(sender, FXSEL(SEL_COMMAND, FileList::ID_SHOW_DETAILS), ptr);
        break;
    case ID_SHOW_THUMBNAILS:
        current->list->setViewMode(FileList::VIEW_THUMBNAILS);
        break;
    }

    // Set focus on current panel list
    current->list->setFocus();

    return 1;
}


// Update show commands
long FilePanel::onUpdShow(FXObject* sender, FXSelector sel, void* ptr)
{
    FXuint msg = FXWindow::ID_UNCHECK;
    FXuint style = current->list->getListStyle();

    switch (FXSELID(sel))
    {
    case ID_SHOW_BIG_ICONS:
        if (current->list->getViewMode() == FileList::VIEW_ICONS)
        {
            msg = FXWindow::ID_CHECK;
        }
        break;

    case ID_SHOW_MINI_ICONS:
        if (current->list->getViewMode() == FileList::VIEW_ICONS)
        {
            msg = FXWindow::ID_CHECK;
        }
        break;

    case ID_SHOW_DETAILS:
        if (!(style & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)))
        {
            msg = FXWindow::ID_CHECK;
        }
        break;
    case ID_SHOW_THUMBNAILS:
        if (current->list->getViewMode() == FileList::VIEW_THUMBNAILS)
        {
            msg = FXWindow::ID_CHECK;
        }
        break;
    }
    sender->handle(this, FXSEL(SEL_COMMAND, msg), ptr);

    return 1;
}


long FilePanel::onCmdZoom(FXObject* sender, FXSelector sel, void* ptr)
{
    FXuint command = FileList::ID_ZOOM_OUT + FXSELID(sel) - ID_ZOOM_OUT;
    return current->list->handle(sender, FXSEL(SEL_COMMAND, command), ptr);
}

long FilePanel::onUpdZoom(FXObject* sender, FXSelector sel, void* ptr)
{
    FXuint command = FileList::ID_ZOOM_OUT + FXSELID(sel) - ID_ZOOM_OUT;
    return current->list->handle(sender, FXSEL(SEL_UPDATE, command), ptr);
}

long FilePanel::onCmdFileIconSize(FXObject*, FXSelector sel, void*)
{
    const FXint size = 16 + (FXSELID(sel) - ID_FILE_ICON_SIZE_16) * 8;
    getApp()->reg().writeIntEntry("SETTINGS", "filepaneliconsize", size);
    getApp()->reg().writeIntEntry("SETTINGS", "filepaneldetailiconsize", size);
    FileList::refreshIconSizes(getApp());
    return 1;
}

long FilePanel::onUpdFileIconSize(FXObject* sender, FXSelector sel, void*)
{
    const FXint size = 16 + (FXSELID(sel) - ID_FILE_ICON_SIZE_16) * 8;
    const FXbool checked = xf_toolbariconsize(getApp(), "filepaneliconsize") == size;
    sender->handle(this, FXSEL(SEL_COMMAND, checked ? ID_CHECK : ID_UNCHECK), NULL);
    return 1;
}

// Handle toggle hidden command
long FilePanel::onCmdToggleHidden(FXObject* sender, FXSelector sel, void* ptr)
{
    current->list->handle(sender, FXSEL(SEL_COMMAND, FileList::ID_TOGGLE_HIDDEN), ptr);
    return 1;
}


// Update toggle hidden command
long FilePanel::onUpdToggleHidden(FXObject* sender, FXSelector sel, void* ptr)
{
    FXuint msg = FXWindow::ID_UNCHECK;
    FXbool hidden = current->list->shownHiddenFiles();

    if (hidden == false)
    {
        msg = FXWindow::ID_CHECK;
    }
    sender->handle(this, FXSEL(SEL_COMMAND, msg), ptr);
    return 1;
}


// Handle toggle thumbnails command
long FilePanel::onCmdToggleThumbnails(FXObject* sender, FXSelector sel, void* ptr)
{
    current->list->handle(sender, FXSEL(SEL_COMMAND, FileList::ID_TOGGLE_THUMBNAILS), ptr);
    return 1;
}


// Update toggle hidden command
long FilePanel::onUpdToggleThumbnails(FXObject* sender, FXSelector sel, void* ptr)
{
    FXuint msg = FXWindow::ID_UNCHECK;
    FXbool showthumb = current->list->shownThumbnails();

    if (showthumb == false)
    {
        msg = FXWindow::ID_CHECK;
    }
    sender->handle(this, FXSEL(SEL_COMMAND, msg), ptr);
    return 1;
}


// Run script
long FilePanel::onCmdRunScript(FXObject* sender, FXSelector, void* ptr)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FileList* l = current->targetList();
    FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(sender);
    if (!command || command->getHelpText().empty())
    {
        MessageBox::error(dialogOwner(), BOX_OK, _("Error"), _("No script was provided"));
        return 1;
    }
    // Wait cursor
    getApp()->beginWaitCursor();

    FXString pathname, cmd, itemslist = " ";
    FXString scriptpath = command->getHelpText();

    // Construct selected files list
    l->setFocus();
    for (int u = 0; u < l->getNumItems(); u++)
    {
        if (l->isItemSelected(u) && l->getItemFilename(u) != "..")
        {
            pathname = l->getItemPathname(u);

            // List of selected items
            itemslist += xf_quote(pathname) + " ";
        }
    }

    // Construct command line
    cmd = xf_quote(scriptpath) + itemslist + " &";
    cmd = xf_hostcommand(cmd);

    // Search scripts use the search root, even when selected results are nested
    FXString workdir = (actionlist && ptr) ? *static_cast<const FXString*>(ptr) : current->targetDirectory();
    int ret = chdir(workdir.text());
    if (ret < 0)
    {
        int errcode = errno;
        if (errcode)
        {
            MessageBox::error(dialogOwner(), BOX_OK, _("Error"), _("Can't enter folder %s: %s"),
                              workdir.text(), strerror(errcode));
        }
        else
        {
            MessageBox::error(dialogOwner(), BOX_OK, _("Error"), _("Can't enter folder %s"),
                              workdir.text());
        }
        getApp()->endWaitCursor();
        return 1;
    }

    // Execute command
    static pid_t child_pid = 0;
    switch ((child_pid = fork()))
    {
    case -1:
        fprintf(stderr, _("Error: Fork failed: %s\n"), strerror(errno));
        break;

    case 0:
        execl("/bin/sh", "sh", "-c", cmd.text(), (char*)NULL);
        _exit(EXIT_SUCCESS);
        break;
    }

    // Scripts may mount or create folders asynchronously, so refresh fully for a while
    current->list->boostRefresh();

    // Return to the starting directory
    ret = chdir(startlocation.text());
    if (ret < 0)
    {
        int errcode = errno;
        if (errcode)
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s: %s"), startlocation.text(),
                              strerror(errcode));
        }
        else
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s"), startlocation.text());
        }
    }

    getApp()->endWaitCursor();

    return 1;
}


// Go to scripts directory
long FilePanel::onCmdGoScriptDir(FXObject* sender, FXSelector sel, void*)
{
    FXString scriptpath = xf_scriptpath();

    if (!xf_existfile(scriptpath))
    {
        // Create the script directory according to the umask
        int mask = umask(0);
        umask(mask);
        errno = 0;
        int ret = xf_mkpath(scriptpath.text(), 511 & ~mask);
        int errcode = errno;
        if (ret == -1)
        {
            if (errcode)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't create script folder %s: %s"), scriptpath.text(),
                                  strerror(errcode));
            }
            else
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't create script folder %s"), scriptpath.text());
            }

            return 0;
        }
    }

    // Go to scripts directory
    current->list->setDirectory(scriptpath);
    current->list->setFocus();
    dirpanel->setDirectory(scriptpath, true);
    current->updatePath();
    updateLocation();

    return 1;
}


#if defined(linux)
// Only an explicit device or exact mount selection is a toolbar target.
FXString FilePanel::mountTarget()
{
    if (dirpanel)
    {
        FXString device = dirpanel->focusedDevice();
        if (!device.empty()) return device;
    }
    if (current->list->getNumSelectedItems() != 1) return FXString::null;
    for (int i = 0; i < current->list->getNumItems(); ++i)
    {
        if (current->list->isItemSelected(i) && current->list->getItemFilename(i) != "..")
            return current->list->getItemPathname(i);
    }
    return FXString::null;
}


long FilePanel::onCmdMount(FXObject*, FXSelector sel, void*)
{
    int ret;
    FXString cmd, msg, msgwait;
    FXuint op;
    File* f;
    FXString dir = mountTarget();
    if (dir.empty() || xf_protectedmount(dir))
    {
        MessageBox::warning(this, BOX_OK, _("Unmount / Mount"),
                            _("Select a device or mount point first. Root and Home cannot be unmounted."));
        return 1;
    }
    if (RemoteDirectory::isServer(dir) && requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;

    current->list->setFocus();
    if (FXSELID(sel) == ID_UMOUNT && dir == ROOTDIR)
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("The root file system cannot be unmounted."));
        return 1;
    }

    // If symbolic link, read the linked directory
    // Do not follow a selected symlink into an unrelated mount.

#if defined(linux)
    if (dirpanel && dirpanel->disconnectedDevice(dir))
    {
        return FXSELID(sel) == ID_MOUNT ? dirpanel->openDevice(dir) : 1;
    }
    if (dir.left(5) == "/dev/" && FXSELID(sel) == ID_MOUNT)
    {
        return dirpanel->openDevice(dir);
    }
    if (dirpanel && FXSELID(sel) == ID_UMOUNT && !xf_removablemount(dir).empty())
    {
        dirpanel->unmountRemovable(xf_removablemount(dir), false);
        onCmdRefresh(0, 0, 0);
        return 1;
    }
    if (!fsdevices->find(dir.text()) && !mtdevices->find(dir.text()) &&
        xf_gvfsmount(dir) != dir)
    {
        MessageBox::warning(this, BOX_OK, _("Mount / Unmount"), _("Select an exact mount point or device."));
        return 1;
    }
#endif

    if (FXSELID(sel) == ID_MOUNT)
    {
        op = MOUNT;
        msg = _("Mount file system...");
        msgwait = _("Volume busy, please wait while mounting folder:");
        cmd = getApp()->reg().readStringEntry("PROGS", "mount", DEFAULT_MOUNTCMD) + FXString(" ");
    }
    else
    {
        op = UNMOUNT;
        msg = _("Unmount file system...");
        msgwait = _("Volume busy, please wait while unmounting folder:");
        cmd = getApp()->reg().readStringEntry("PROGS", "unmount", DEFAULT_UMOUNTCMD) + FXString(" ");
    }
    cmd += xf_quote(dir);
    cmd += " 2>&1";
    ret = chdir(ROOTDIR);
    if (ret < 0)
    {
        int errcode = errno;
        if (errcode)
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s: %s"), ROOTDIR, strerror(errcode));
        }
        else
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s"), ROOTDIR);
        }

        return 0;
    }

    // Wait cursor
    getApp()->beginWaitCursor();

    // File object
    f = new File(this, msg.text(), op);
    f->create();

    // Mount/unmount file system
    int mountResult = f->mount(dir, msgwait, cmd);
    current->list->boostRefresh();

    ret = chdir(startlocation.text());
    if (ret < 0)
    {
        int errcode = errno;
        if (errcode)
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s: %s"), startlocation.text(),
                              strerror(errcode));
        }
        else
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s"), startlocation.text());
        }

        delete f;
        getApp()->endWaitCursor();
        return 0;
    }

    delete f;
    getApp()->endWaitCursor();

    if (mountResult < 0) return 0;

    // If unmount, return to start location
    if (FXSELID(sel) == ID_UMOUNT && xf_gvfsmount(dir).empty())
    {
        dirpanel->setDirectory(startlocation, true);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->setDirectory(startlocation);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->updatePath();        
    }

    // Force panel refresh
    onCmdRefresh(0, 0, 0);

    return 1;
}


// Close a legacy archivemount folder; archivemount saves any changes to the archive
long FilePanel::onCmdArchiveClose(FXObject*, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    current->list->setFocus();

    FXString target;
    for (int u = 0; u < current->list->getNumItems(); u++)
    {
        if (current->list->isItemSelected(u))
        {
            target = current->list->getItemPathname(u);
        }
    }
    if (target.empty())
    {
        return 0;
    }

    FXString mountpoint = archiveIsMount(target) ? target : archiveMountedAt(target);
    if (mountpoint.empty())
    {
        return 0;
    }

    FXString program = archiveFindProgram("fusermount");
    if (program.empty())
    {
        program = archiveFindProgram("fusermount3");
    }
    if (program.empty())
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("The fusermount program is not installed"));
        return 0;
    }
    FXString cmd = archiveHostEnv() + xf_quote(program) + " -u " + xf_quote(mountpoint) + " 2>&1";

    // archivemount saves changes after the folder is unmounted; remember the archive to check it afterwards
    FXString mountedArchive;
    pid_t mountpid = archiveMountProcess(mountpoint, mountedArchive);
    struct stat before = {};
    FXbool verify = mountpid > 0 && stat(mountedArchive.text(), &before) == 0;
    FXString signature = verify ? archiveSignature(mountedArchive) : FXString::null;

    char cwd[PATH_MAX], resolvedMount[PATH_MAX];
    if (!getcwd(cwd, sizeof(cwd)) || !realpath(mountpoint.text(), resolvedMount))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Can't determine the current folder: %s"), strerror(errno));
        return 0;
    }
    FXString cwdPath(cwd), mountPath(resolvedMount);
    if (cwdPath == mountPath || cwdPath.left(mountPath.length() + 1) == mountPath + "/")
    {
        MessageBox::error(this, BOX_OK, _("Error"),
                          _("Can't close archive mount %s while the current working folder is inside it."),
                          mountpoint.text());
        return 0;
    }

    // Move every view out of the folder, otherwise it is busy and can't be unmounted
    FXString parent = FXPath::directory(mountpoint);
    FXString prefix = mountpoint + "/";
    XFileExplorer* explorer = (XFileExplorer*)mainWindow;
    FilePanel* panels[2] = { explorer->getLeftPanel(), explorer->getRightPanel() };
    for (int i = 0; i < 2; i++)
    {
        if (panels[i])
        {
            FXString dir = panels[i]->list->getDirectory();
            if (dir == mountpoint || dir.left(prefix.length()) == prefix)
            {
                panels[i]->setDirectory(parent);
                panels[i]->updatePath();
            }
        }
    }
    FXString dirpaneldir = dirpanel->getDirectory();
    if (dirpaneldir == mountpoint || dirpaneldir.left(prefix.length()) == prefix)
    {
        dirpanel->setDirectory(parent, true);
    }

    getApp()->beginWaitCursor();
    File* f = new File(this, _("Close archive mount..."), UNMOUNT);
    f->create();

    FXString output;
    int status = -1;
    f->mount(mountpoint, _("Closing archive mount, please wait:"), cmd, &output, &status);
    delete f;

    getApp()->endWaitCursor();

    if (status == 0 && mountpid > 0)
    {
        explorer->getLeftPanel()->watchArchiveSave(mountpid, mountedArchive, before, signature, verify);
    }

    if (status != 0)
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Can't close archive mount %s: %s"), mountpoint.text(),
                          output.empty() ? _("unknown error") : output.trim().text());
    }
    else if (mountpoint.right(8) == "_archive")
    {
        // Remove the empty mount folder created when the archive was opened
        rmdir(mountpoint.text());
    }

    current->list->boostRefresh(5);
    onCmdRefresh(0, 0, 0);
    refreshPanelsShowing(parent);
    return 1;
}


// Update the Mount button
long FilePanel::onUpdMount(FXObject* sender, FXSelector sel, void*)
{
    if (dimInArchive(sender)) return 1;
    FXString dir = mountTarget();

    FXbool enable = !dir.empty() && !xf_protectedmount(dir) &&
                    ((fsdevices->find(dir.text()) && !mtdevices->find(dir.text())) || dir.left(5) == "/dev/" ||
                     (dirpanel && dirpanel->disconnectedDevice(dir)));
    if (enable)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Update the Unmount button
long FilePanel::onUpdUnmount(FXObject* sender, FXSelector sel, void*)
{
    if (dimInArchive(sender)) return 1;
    FXString dir = mountTarget();

    FXbool enable = !dir.empty() && !xf_protectedmount(dir) &&
                    !(dirpanel && dirpanel->disconnectedDevice(dir)) &&
                    (mtdevices->find(dir.text()) || xf_gvfsmount(dir) == dir);
    if (enable)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Query packages data base
long FilePanel::onCmdPkgQuery(FXObject* sender, FXSelector sel, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FileList* l = current->targetList();
    FXString cmd;

    // Name of the current selected file
    int item;
    if (l->getNumSelectedItems(&item) != 1) return 0;
    FXString file = l->getItemPathname(item);

    // Read package format
    FXuint pkg_format = getApp()->reg().readUnsignedEntry("SETTINGS", "package_format", DEB_PKG);

    // Command to perform
    if (pkg_format == DEB_PKG)
    {
        cmd = "dpkg -S " + xf_quote(file);
    }
    else if (pkg_format == RPM_PKG)
    {
        cmd = "rpm -qf " + xf_quote(file);
    }
    else
    {
        MessageBox::error(dialogOwner(), BOX_OK, _("Error"), _("No compatible package manager (rpm or dpkg) found!"));
        return 0;
    }

    // Query command
    cmd += " 2>&1";

    // Wait cursor
    getApp()->beginWaitCursor();

    // Perform the command
    FILE* pcmd = popen(cmd.text(), "r");
    if (!pcmd)
    {
        getApp()->endWaitCursor();
        MessageBox::error(dialogOwner(), BOX_OK, _("Error"), _("Failed command: %s"), cmd.text());
        return 0;
    }

    // Get command output
    char text[10000] = { 0 };
    FXString buf;
    while (fgets(text, sizeof(text), pcmd))
    {
        buf += text;
    }
    snprintf(text, sizeof(text), "%s", buf.text());

    // Close the stream and display error message if any
    if ((pclose(pcmd) == -1) && (errno != ECHILD)) // ECHILD can be set if the child was caught by sigHarvest
    {
        getApp()->endWaitCursor();
        MessageBox::error(dialogOwner(), BOX_OK, _("Error"), "%s", text);
        return 0;
    }
    getApp()->endWaitCursor();

    // Get package name, or detect when the file isn't in a package
    FXString str = text;
    if (pkg_format == DEB_PKG)                                  // DEB based distribution
    {
        int idx = str.find(" ");                                // Split output at first whitespace
        FXString pkgname = str.left(idx - 1);                   // Remove trailing colon
        FXString fname = str.right(str.length() - idx);
        fname.trim();                                           // Remove leading space and trailing newline
        if (xf_strequal(fname.text(), file.text()))             // No other word than the file name
        {
            str = pkgname.text();
        }
        else
        {
            str = "";
        }
    }
    if (pkg_format == RPM_PKG)                  // RPM based distribution
    {
        if (str.find(' ') != -1)                // Space character exists in the string
        {
            str = "";
        }
    }

    // Display the related output message
    FXString message;
    if (str == "")
    {
        message.format(_("File %s does not belong to any package."), file.text());
        MessageBox::information(dialogOwner(), BOX_OK, _("Information"), "%s", message.text());
    }
    else
    {
        message.format(_("File %s belongs to the package: %s"), file.text(), str.text());
        MessageBox::information(dialogOwner(), BOX_OK, _("Information"), "%s", message.text());
    }

    return 1;
}


// Update the package query menu
long FilePanel::onUpdPkgQuery(FXObject* sender, FXSelector sel, void*)
{
    if (dimInArchive(sender)) return 1;
    // Menu item is disabled when nothing is selected or multiple selection
    // or when unique selection and the selected item is a directory

    int num;

    num = current->list->getNumSelectedItems();

    if ((num == 0) || (num > 1))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    else // num=1
    {
        int item = current->list->getCurrentItem();
        if ((item >= 0) && current->list->isItemDirectory(item))
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
        }
    }

    return 1;
}


#endif // End #if defined(linux)


// Directory usage on file selection
long FilePanel::onCmdDirUsage(FXObject* sender, FXSelector, void*)
{
    if (requiresMountedShare()) return 1;
    if (rejectInArchive()) return 1;
    FileList* l = current->targetList();
    FXString name, command, itemslist = " ";
    FXString cmd1 = "/usr/bin/du --apparent-size -k -s -0 -- ";
    FXString cmd2 =
        " 2> /dev/null | /usr/bin/sort -zrn | /usr/bin/cut -z -f2- | /usr/bin/xargs -0 -r "
        "/usr/bin/du --apparent-size --total --si -s -- 2> /dev/null";

    deselectParentItem(l);
    if (l->getNumSelectedItems() == 0) return 0;

    // Enter current directory
    int ret = actionlist ? 0 : chdir(current->getDirectory().text());

    if (ret < 0)
    {
        int errcode = errno;
        if (errcode)
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s: %s"), current->getDirectory().text(),
                              strerror(errcode));
        }
        else
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s"), current->getDirectory().text());
        }

        return 0;
    }

    // Construct selected files list
    l->setFocus();
    for (int u = 0; u < l->getNumItems(); u++)
    {
        if (l->isItemSelected(u))
        {
            name = l->getItemFilename(u);

            // List of selected items
            itemslist += xf_quote(actionlist || l->isInTrash() ? l->getItemPathname(u) : name) + " ";
        }
    }

    // Command to be executed
    command = cmd1 + itemslist + cmd2;

    // Make and show command window
    CommandWindow* cmdwin = new CommandWindow(getApp(), _("Sizes of Selected Items"), command, 25, 50);
    cmdwin->create();
    cmdwin->setIcon(minicharticon);

    // The CommandWindow object will delete itself when closed!

    // Return to start location
    ret = actionlist ? 0 : chdir(startlocation.text());
    if (ret < 0)
    {
        int errcode = errno;
        if (errcode)
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s: %s"), startlocation.text(),
                              strerror(errcode));
        }
        else
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s"), startlocation.text());
        }
    }

    return 1;
}


// Update the status bar and the path linker
long FilePanel::onUpdStatus(FXObject* sender, FXSelector, void*)
{
    if (current == this)
    {
        onCmdPreviewSelection(NULL, 0, NULL);
    }

    FXbool intrash = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true) && list->isInTrash();
    if (intrash != (FXbool)trashbar->shown())
    {
        intrash ? trashbar->show() : trashbar->hide();
        trashbar->getParent()->recalc();
    }

    if (RemoteDirectory::isServer(list->getDirectory()))
    {
        const FXbool media = RemoteDirectory::isMedia(list->getDirectory());
        FXString text = RemoteDirectory::loading(list->getDirectory()) ?
            (media ? _("Loading media...") : _("Loading shared folders...")) : RemoteDirectory::error(list->getDirectory());
        if (text.empty() && media)
            text = FXStringVal(list->getNumItems()) +
                   _(" item(s). Double-click to play; right-click to download. Media servers are read-only.");
        if (text.empty())
            text = FXStringVal(list->getNumItems()) + _(" shared folder(s). Double-click a share to connect.");
        statuslabel->setText(text);
        freelabel->setText("");
        freedir = "";
        return 1;
    }
    // Update the status bar
    int item = -1;
    FXString status, linkto;
    char usize[64];
    FXulong size = 0;
    FXString hsize = _("0 bytes");

    int num = list->getNumSelectedItems();

    // To handle the update rename (ugly, I know)
    if (current == this)
    {
        if (num <= 1)
        {
            selmult = false;
        }
        else if (num > 1)
        {
            selmult = true;
        }
    }

    item = list->getCurrentItem();

    // Several items selected
    if (num > 1)
    {
        int nbdirs = 0;

        // Folders whose computed size is known: their selected sub-items are already included
        std::vector<FXString> sizeddirs;
        for (int u = 0; u < list->getNumItems(); u++)
        {
            FXulong fsize;
            FXuint fdirs, ffiles;
            FXbool fsized;
            if (list->isItemSelected(u) && list->isItemDirectory(u) && (list->getItemText(u) != "..") &&
                list->getFolderInfo(u, fsize, fdirs, ffiles, fsized) && fsized)
            {
                sizeddirs.push_back(list->getItemFullPathname(u) + PATHSEPSTRING);
            }
        }

        for (int u = 0; u < list->getNumItems(); u++)
        {
            if (!list->isItemSelected(u))
            {
                continue;
            }
            FXbool inside = false;
            if (!sizeddirs.empty())
            {
                FXString path = list->getItemFullPathname(u);
                for (size_t d = 0; d < sizeddirs.size() && !inside; d++)
                {
                    inside = (path.left(sizeddirs[d].length()) == sizeddirs[d]);
                }
            }

            if (!list->isItemDirectory(u) && !inside)
            {
                size += list->getItemFileSize(u);
#if __WORDSIZE == 64
                snprintf(usize, sizeof(usize), "%lu", size);
#else
                snprintf(usize, sizeof(usize), "%llu", size);
#endif
                hsize = xf_humansize(usize);
            }

            if (list->isItemDirectory(u) && (list->getItemText(u) != ".."))
            {
                nbdirs++;

                // Include the computed folder size, if known
                FXulong fsize;
                FXuint fdirs, ffiles;
                FXbool fsized;
                if (!inside && list->getFolderInfo(u, fsize, fdirs, ffiles, fsized) && fsized)
                {
                    size += fsize;
#if __WORDSIZE == 64
                    snprintf(usize, sizeof(usize), "%lu", size);
#else
                    snprintf(usize, sizeof(usize), "%llu", size);
#endif
                    hsize = xf_humansize(usize);
                }
            }
        }

        int nbfiles = num - nbdirs;
        if (nbdirs <= 1 && nbfiles <= 1)
        {
            status.format(_("%s in %s selected items (%s folder, %s file)"), hsize.text(), FXStringVal(num).text(),
                          FXStringVal(nbdirs).text(), FXStringVal(nbfiles).text());
        }
        else if (nbdirs <= 1 && nbfiles > 1)
        {
            status.format(_("%s in %s selected items (%s folder, %s files)"), hsize.text(), FXStringVal(num).text(),
                          FXStringVal(nbdirs).text(), FXStringVal(nbfiles).text());
        }
        else if (nbdirs > 1 && nbfiles <= 1)
        {
            status.format(_("%s in %s selected items (%s folders, %s file)"), hsize.text(), FXStringVal(num).text(),
                          FXStringVal(nbdirs).text(), FXStringVal(nbfiles).text());
        }
        else
        {
            status.format(_("%s in %s selected items (%s folders, %s files)"), hsize.text(), FXStringVal(num).text(),
                          FXStringVal(nbdirs).text(), FXStringVal(nbfiles).text());
        }
    }
    else
    {
        // Nothing selected
        if ((num == 0) || (item < 0))
        {
            num = list->getNumItems();
            if (num == 1)
            {
                status = _("1 item (1 folder)");
            }
            else
            {
                int nbdirs = 0;
                for (int u = 0; u < num; u++)
                {
                    if (list->isItemDirectory(u))
                    {
                        nbdirs++;
                    }
                    else
                    {
                        size += list->getItemFileSize(u);
#if __WORDSIZE == 64
                        snprintf(usize, sizeof(usize), "%lu", size);
#else
                        snprintf(usize, sizeof(usize), "%llu", size);
#endif
                        hsize = xf_humansize(usize);
                    }
                }

                int nbfiles = num - nbdirs;
                status.format(_("%s items (%s folders, %s files, %s)"), FXStringVal(num).text(),
                              FXStringVal(nbdirs).text(),
                              FXStringVal(nbfiles).text(), hsize.text());
                if (nbdirs <= 1 && nbfiles <= 1)
                {
                    status.format(_("%s items (%s folder, %s file, %s)"), FXStringVal(num).text(),
                                  FXStringVal(nbdirs).text(),
                                  FXStringVal(nbfiles).text(), hsize.text());
                }
                else if (nbdirs <= 1 && nbfiles > 1)
                {
                    status.format(_("%s items (%s folder, %s files, %s)"), FXStringVal(num).text(),
                                  FXStringVal(nbdirs).text(),
                                  FXStringVal(nbfiles).text(), hsize.text());
                }
                else if (nbdirs > 1 && nbfiles <= 1)
                {
                    status.format(_("%s items (%s folders, %s file, %s)"), FXStringVal(num).text(),
                                  FXStringVal(nbdirs).text(),
                                  FXStringVal(nbfiles).text(), hsize.text());
                }
                else
                {
                    status.format(_("%s items (%s folders, %s files, %s)"), FXStringVal(num).text(),
                                  FXStringVal(nbdirs).text(),
                                  FXStringVal(nbfiles).text(), hsize.text());
                }
            }
            if (list->getThumbnailHiddenCount() > 0)
            {
                FXString hidden;
                if (list->getThumbnailHiddenCount() == 1)
                {
                    hidden = _(" - 1 file without preview is hidden");
                }
                else
                {
                    hidden.format(_(" - %d files without preview are hidden"), list->getThumbnailHiddenCount());
                }
                status += hidden;
            }
        }

        // One item selected
        else
        {
            // Item text
            FXString str = list->getItemText(item);

            // Are we in trash?
            FXbool inTrash = list->isInTrash();

            // Actual number of columns
            FXuint nbHeaders;
            FXuint beg;

            if (inTrash)
            {
                nbHeaders = nbCols + 2;
                beg = 3; // Skip name, original path and deletion date
            }
            else
            {
                nbHeaders = nbCols;
                beg = 1; // Skip name
            }

            // Folder details replace the size column text
            int sizecol = -1;
            FXString folderdetails;
            FXulong fsize;
            FXuint fdirs, ffiles;
            FXbool fsized;
            if (list->isItemDirectory(item) && list->getFolderInfo(item, fsize, fdirs, ffiles, fsized))
            {
                sizecol = list->getHeaderIndex(FileList::ID_COL_SIZE);
                if (fsized)
                {
                    snprintf(usize, sizeof(usize), "%llu", (unsigned long long)fsize);
                    folderdetails = xf_humansize(usize) + ", ";
                }
                folderdetails += (fdirs == 1) ? FXString(_("1 sub-folder")) : FXStringVal(fdirs) + _(" sub-folders");
                folderdetails += ", ";
                folderdetails += (ffiles == 1) ? FXString(_("1 file")) : FXStringVal(ffiles) + _(" files");
            }

            // Status text
            for (FXuint i = beg; i < nbHeaders - 1; i++)
            {
                FXString txt = ((int)i == sizecol) ? folderdetails : str.section('\t', i);
                if (txt.length() != 0)
                {
                    status += txt + " | ";
                }
            }
            status += str.section('\t', nbHeaders - 1);
        }
    }

    // Set status label
    statuslabel->setText(status);

    // Free space of the current file system, refreshed every few seconds
    time_t now = time(NULL);
    if ((freedir != list->getDirectory()) || (now - freestamp >= 3))
    {
        freedir = list->getDirectory();
        freestamp = now;
        FXString freetext;
        struct statvfs vfs;
        if (!RemoteDirectory::handles(freedir) && (::statvfs(freedir.text(), &vfs) == 0) && (vfs.f_blocks > 0))
        {
            char bfree[64], btotal[64];
            snprintf(bfree, sizeof(bfree), "%llu", (unsigned long long)vfs.f_bavail * vfs.f_frsize);
            snprintf(btotal, sizeof(btotal), "%llu", (unsigned long long)vfs.f_blocks * vfs.f_frsize);
            freetext.format(_("%s free of %s"), xf_humansize(bfree).text(), xf_humansize(btotal).text());
        }
        freelabel->setText(freetext);
    }

    // Prepend the filter pattern if any
    if ((list->getPattern() != "*") && (list->getPattern() != "*.*"))
    {
        closefilter->show();

        if (list->getFilterFolders())
        {
            status.format(_("Filter: %s (files and folders)"), list->getPattern().text());
        }
        else
        {
            status.format(_("Filter: %s (files)"), list->getPattern().text());
        }
        filterlabel->setText(status);
        filterlabel->setTextColor(attenclr);
    }
    else
    {
        closefilter->hide();
        filterlabel->setText("");
    }

    return 1;
}


// Update the path text and the path link
void FilePanel::updatePath(FXbool resetEditor)
{
    tabbuttons->onUpdCurrentTab(this, 0, NULL);
    if (!RemoteDirectory::isServer(list->getDirectory()))
        pathlink->setPath(list->getDirectory());
    if (!editingPath && pathAlwaysEditable(getApp(), name, list->getDirectory()))
    {
        pathlink->hide();
        pathtext->hide();
        if (!pathedit->shown())
        {
            pathedit->show();
            pathedit->getParent()->recalc();
        }
    }
    else if (!editingPath && (RemoteDirectory::isServer(list->getDirectory()) ||
             !paneBreadcrumbs(getApp(), name)))
    {
        if (pathedit->shown())
        {
            pathedit->hide();
            pathedit->getParent()->recalc();
        }
        pathlink->hide();
        pathtext->show();
    }
    else if (!editingPath)
    {
        if (pathedit->shown())
        {
            pathedit->hide();
            pathedit->getParent()->recalc();
        }
        pathlink->show();
        pathtext->hide();
    }
    pathtext->setText(RemoteDirectory::displayPath(list->getDirectory()));
    // Don't overwrite a path the user is typing in the always-editable field
    if ((!editingPath && !pathedit->hasFocus()) || resetEditor)
    {
        pathedit->setText(list->getDirectory());
    }
}


// Update the go to parent directory command
long FilePanel::onUpdUp(FXObject* sender, FXSelector, void*)
{
    FXButton* button = (FXButton*)sender;
    int style = button->getButtonStyle();

    if (style & TOGGLEBUTTON_TOOLBAR)
    {
        if (current->list->getDirectory() != ROOTDIR)
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    return 1;
}


// Update the paste button
long FilePanel::onUpdPaste(FXObject* sender, FXSelector, void*)
{
    if (dimInArchive(sender)) return 1;
    if (RemoteDirectory::isServer(current->list->getDirectory()))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), NULL);
        return 1;
    }
    FXuchar* data;
    FXuint len;
    FXString buf;
    FXbool clipboard_empty = true;

    // Lock clipboard to prevent changes in method onCmdRequestClipboard()
    clipboard_locked = true;

    // If source is xfelistType (Gnome, XFCE, or Xfe app)
    if (getDNDData(FROM_CLIPBOARD, xfelistType, data, len))
    {
        FXRESIZE(&data, FXuchar, len + 1);
        data[len] = '\0';
        buf = (char*)data;

        // Check if valid clipboard
        if (buf.find("file:/") >= 0)
        {
            clipboard_empty = false;
        }

        // Free data pointer
        FXFREE(&data);
    }
    // If source type is urilistType (KDE apps ; non Gnome, non XFCE and non Xfe apps)
    else if (getDNDData(FROM_CLIPBOARD, urilistType, data, len))
    {
        FXRESIZE(&data, FXuchar, len + 1);
        data[len] = '\0';
        buf = (char*)data;

        // Check if valid clipboard
        if (buf.find("file:/") >= 0)
        {
            clipboard_empty = false;
        }

        // Free data pointer
        FXFREE(&data);
    }
    // If source is utf8Type (simple text)
    else if (getDNDData(FROM_CLIPBOARD, utf8Type, data, len))
    {
        FXRESIZE(&data, FXuchar, len + 1);
        data[len] = '\0';
        buf = (char*)data;

        // Check if valid clipboard
        int beg, end;
        FXString filepath;
        FXbool clipboard_valid = true;
        for (beg = 0; beg < buf.length(); beg = end + 1)
        {
            if ((end = buf.find("\n", beg)) < 0)
            {
                end = buf.length();
            }

            // Obtain item file path
            filepath = buf.mid(beg, end - beg);

            // File path does not begin with '/'
            if (filepath[0] != PATHSEPCHAR)
            {
                clipboard_valid = false;
                break;
            }
            // File path is not an existing file or directory
            else
            {
                if (!xf_existfile(filepath))
                {
                    clipboard_valid = false;
                    break;
                }
            }
        }

        // Clipboard not empty
        if (clipboard_valid)
        {
            clipboard_empty = false;
        }

        // Free data pointer
        FXFREE(&data);
    }

    // Gray out the paste button, if necessary
    if (clipboard_empty || clipboard_type == COPYNAME_CLIPBOARD)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }

    // Unlock clipboard
    clipboard_locked = false;

    return 1;
}


// Update menu items and toolbar buttons that are related to file operations
long FilePanel::onUpdMenu(FXObject* sender, FXSelector sel, void*)
{
    if (FXSELID(sel) != ID_COPY_CLIPBOARD && FXSELID(sel) != ID_FILE_COPYTO && FXSELID(sel) != ID_FILE_COPY_HOME &&
        FXSELID(sel) != ID_FILE_COPY_DESKTOP && dimInArchive(sender))
    {
        return 1;
    }
    if (RemoteDirectory::isServer(current->list->getDirectory()))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), NULL);
        return 1;
    }
    // Menu item is disabled when nothing or only ".." is selected
    int num;

    num = current->list->getNumSelectedItems();
    DirItem* item = (DirItem*)dirpanel->getCurrentItem();

    if ((dirpanel->shown() && item))
    {
        if (num == 0)
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
        }
        else if ((num == 1) && current->list->isItemSelected(0))
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
        }
    }
    else
    {
        if (num == 0)
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else if ((num == 1) && current->list->isItemSelected(0))
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
        }
    }

    return 1;
}


// Update file delete menu item and toolbar button
long FilePanel::onUpdFileDelete(FXObject* sender, FXSelector sel, void*)
{
    if (dimInArchive(sender)) return 1;
    if (RemoteDirectory::isServer(current->list->getDirectory()))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), NULL);
        return 1;
    }
    FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
    FXbool use_trash_bypass = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_bypass", false);

    if ((!use_trash_can) | use_trash_bypass)
    {
        int num = current->list->getNumSelectedItems();
        if (num == 0)
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else if ((num == 1) && current->list->isItemSelected(0))
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
        }
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Update move to trash menu item and toolbar button
long FilePanel::onUpdFileTrash(FXObject* sender, FXSelector sel, void*)
{
    if (dimInArchive(sender)) return 1;
    if (RemoteDirectory::isServer(current->list->getDirectory()))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), NULL);
        return 1;
    }
    // Disable move to trash menu if we are in trash can
    // or if the trash can directory is selected

    FXbool trashenable = true;
    FXString trashparentdir = trashlocation.rbefore('/');
    FXString curdir = current->list->getDirectory();

    if (curdir.left(trashlocation.length()) == trashlocation)
    {
        trashenable = false;
    }

    if (curdir == trashparentdir)
    {
        FXString pathname;
        for (int u = 0; u < current->list->getNumItems(); u++)
        {
            if (current->list->isItemSelected(u))
            {
                pathname = current->list->getItemPathname(u);
                if (pathname == trashlocation)
                {
                    trashenable = false;
                }
            }
        }
    }

    FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
    if (use_trash_can && trashenable)
    {
        int num = current->list->getNumSelectedItems();
        if (num == 0)
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else if ((num == 1) && current->list->isItemSelected(0))
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
        }
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Update restore from trash menu item and toolbar button
long FilePanel::onUpdFileRestore(FXObject* sender, FXSelector sel, void*)
{
    if (dimInArchive(sender)) return 1;
    if (RemoteDirectory::isServer(current->list->getDirectory()))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), NULL);
        return 1;
    }
    // Enable restore from trash menu if we are in trash can

    FXbool restoreenable = false;
    restoreenable = current->list->isInTrash();

    FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
    if (use_trash_can && restoreenable)
    {
        int num = current->list->getNumSelectedItems();
        if (num == 0)
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else if ((num == 1) && current->list->isItemSelected(0))
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
        }
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Restore from the trash bar: act on this panel even if the other one was active
long FilePanel::onCmdTrashbarRestore(FXObject* sender, FXSelector, void* ptr)
{
    if (current != this)
    {
        setActive();
    }
    return onCmdFileRestore(sender, FXSEL(SEL_COMMAND, ID_FILE_RESTORE), ptr);
}


long FilePanel::onUpdTrashbarRestore(FXObject* sender, FXSelector, void*)
{
    int num = list->getNumSelectedItems();
    FXbool enable = (num > 1) || ((num == 1) && !list->isItemSelected(0));

    sender->handle(this, FXSEL(SEL_COMMAND, enable ? FXWindow::ID_ENABLE : FXWindow::ID_DISABLE), NULL);
    return 1;
}


// The main window does not exist yet when panels are built, so resolve it on click
long FilePanel::onCmdTrashbarEmpty(FXObject*, FXSelector, void*)
{
    return mainWindow ? mainWindow->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_EMPTY_TRASH), NULL) : 0;
}


// Update go trash menu item and toolbar button
long FilePanel::onUpdGoTrash(FXObject* sender, FXSelector sel, void*)
{
    FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);

    if (use_trash_can)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Update file open menu
long FilePanel::onUpdOpen(FXObject* sender, FXSelector sel, void*)
{
    if ((FXSELID(sel) == ID_EDIT || FXSELID(sel) == ID_EDIT_WITH || FXSELID(sel) == ID_EXECUTE ||
         FXSELID(sel) == ID_RUN_IN_TERMINAL) &&
        dimInArchive(sender))
    {
        return 1;
    }
    if (RemoteDirectory::isServer(current->list->getDirectory()))
    {
        const bool enabled = FXSELID(sel) == ID_OPEN && current->list->getNumSelectedItems() == 1;
        sender->handle(this, FXSEL(SEL_COMMAND, enabled ? ID_ENABLE : ID_DISABLE), NULL);
        return 1;
    }
    // Menu item is disabled when nothing or a directory (including "..") is selected
    int num, item;

    num = current->list->getNumSelectedItems(&item);

    if (num == 0)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    else
    {
        if (current->list->getItem(item) && current->list->isItemFile(item))
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
    }
    return 1;
}


// Update the status of the menu items that should be disabled when selecting multiple files
long FilePanel::onUpdSelMult(FXObject* sender, FXSelector sel, void*)
{
    if (RemoteDirectory::isServer(current->list->getDirectory()))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), NULL);
        return 1;
    }
    // Menu item is disabled when nothing is selected or multiple selection or ".." is only selected
    int num;

    num = current->list->getNumSelectedItems();
    DirItem* item = (DirItem*)dirpanel->getCurrentItem();

    if (num == 0)
    {
        if (!item || !dirpanel->shown())
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
        }
    }
    else if (current->selmult || ((num == 1) && current->list->isItemSelected(0)))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }

    return 1;
}


// Update the file compare menu item
long FilePanel::onUpdCompare(FXObject* sender, FXSelector sel, void*)
{
    if (dimInArchive(sender)) return 1;
    // Menu item is enabled only when one file or folder is selected
    // or when two files or two folders are selected
    int num;

    num = current->list->getNumSelectedItems();

    if (num == 1)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else if (num == 2)
    {
        if (sameFileType)  // Selected items are both files or directories
        {
             sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);                       
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Update Add to archive menu
long FilePanel::onUpdAddToArch(FXObject* sender, FXSelector, void*)
{
    if (dimInArchive(sender)) return 1;
    // Menu item is disabled when nothing or ".." is selected
    int num, item;

    num = current->list->getNumSelectedItems(&item);
    if (num == 0)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    else if ((num == 1) && current->list->isItemSelected(0))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    return 1;
}


// Update scripts menu item
long FilePanel::onUpdRunScript(FXObject* sender, FXSelector, void*)
{
    if (dimInArchive(sender)) return 1;
    // Scripts can be run with no selected files.
    sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    return 1;
}


// Update directory usage menu item
long FilePanel::onUpdDirUsage(FXObject* sender, FXSelector, void*)
{
    if (dimInArchive(sender)) return 1;
    // Menu item is enabled only when at least two items are selected
    int num, item;

    num = current->list->getNumSelectedItems(&item);
    if (num > 1)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    return 1;
}
