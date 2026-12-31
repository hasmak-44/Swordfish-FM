// Progress window for extracting an archive with an external tool

#include "config.h"
#include "i18n.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <map>

#include <fx.h>
#include <fxkeys.h>

#include "xfedefs.h"
#include "icons.h"
#include "xfeutils.h"
#include "File.h"
#include "ExtractProgress.h"


namespace
{
std::map<pid_t, ExtractProgress*> running;

const FXuint POLL_DELAY = 100;
const FXuint COMPLETE_DELAY = 750;
const FXint MAX_OUTPUT = 32768;
const FXint KILL_POLLS = 20;

FXbool readProcFile(const FXString& path, FXString& text)
{
    int file = open(path.text(), O_RDONLY | O_CLOEXEC);
    if (file < 0) return false;
    char buffer[4096];
    ssize_t count;
    text.clear();
    while ((count = read(file, buffer, sizeof(buffer))) > 0) text.append(buffer, count);
    ::close(file);
    return count == 0;
}

FXColor contrastText(FXColor color)
{
    FXuint light = (FXuint)(0.3 * FXREDVAL(color) + 0.59 * FXGREENVAL(color) + 0.11 * FXBLUEVAL(color));
    return light < 150 ? FXRGB(255, 255, 255) : FXRGB(0, 0, 0);
}

}

// Name of the item an extractor is working on, from one line of its verbose output. Declared in
// ExtractProgress.h so the archive regression suite can pin the accepted output forms (L-004).
FXString itemName(FXString line)
{
    line.trim();
    static const char* const prefixes[] =
    {
        "inflating:", "extracting:", "creating:", "linking:", "Extracting from", "Extracting", "- ",
        "adding:", "updating:", "Adding", "Updating", "+ "
    };
    for (const char* prefix : prefixes)
    {
        FXint length = strlen(prefix);
        if (line.left(length) == prefix)
        {
            line.erase(0, length);
            line.trim();
            break;
        }
    }
    // The marker is three characters: " OK" as unrar prints it, or "\tOK" for a tool that separates it
    // with a tab. A name that merely ends in the letters OK keeps them (L-004).
    if (line.right(3) == " OK" || line.right(3) == "\tOK")
    {
        line.trunc(line.length() - 3);
        line.trim();
    }
    return line;
}


FXDEFMAP(ExtractProgress) ExtractProgressMap[] =
{
    FXMAPFUNC(SEL_COMMAND, ExtractProgress::ID_CANCEL_BUTTON, ExtractProgress::onCmdCancel),
    FXMAPFUNC(SEL_COMMAND, DialogBox::ID_CANCEL, ExtractProgress::onCmdCancel),
    FXMAPFUNC(SEL_IO_READ, ExtractProgress::ID_READ, ExtractProgress::onRead),
    FXMAPFUNC(SEL_TIMEOUT, ExtractProgress::ID_POLL, ExtractProgress::onPoll),
    FXMAPFUNC(SEL_TIMEOUT, ExtractProgress::ID_COMPLETE, ExtractProgress::onComplete),
};

FXIMPLEMENT(ExtractProgress, DialogBox, ExtractProgressMap, ARRAYNUMBER(ExtractProgressMap))


ExtractProgress::ExtractProgress(FXWindow* owner, const FXString& name, const FXString& dir, const FXString& cmd) :
    DialogBox(owner, _("Extract Archive"), DECOR_TITLE | DECOR_BORDER | DECOR_STRETCHABLE | DECOR_CLOSE),
    archive(name), directory(dir), command(cmd)
{
    build();
}


ExtractProgress::ExtractProgress(FXWindow* owner, const FXString& name, const FXString& dir, const FXString& cmd,
                                 FXuint items, const FXString& output) :
    DialogBox(owner, _("Add to Archive"), DECOR_TITLE | DECOR_BORDER | DECOR_STRETCHABLE | DECOR_CLOSE),
    archive(name), directory(dir), command(cmd), created(output.empty() ? name : output), creating(true),
    expectedItems(items)
{
    build();
}


void ExtractProgress::build()
{
    setIcon(creating ? miniarchaddicon : miniarchexticon);
    DialogButtonBox* buttons = new DialogButtonBox(this, LAYOUT_SIDE_BOTTOM | LAYOUT_FILL_X, 0, 0, 0, 0, 10, 10, 5, 5);
    cancelButton = new FXButton(buttons, _("&Cancel"), NULL, this, ID_CANCEL_BUTTON,
                                FRAME_GROOVE | LAYOUT_RIGHT, 0, 0, 0, 0, 20, 20);
    cancelButton->setFocus();
    cancelButton->addHotKey(KEY_Escape);

    FXVerticalFrame* contents = new FXVerticalFrame(this, LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    statusLabel = new TransferPathLabel(contents, creating ? _("Adding to archive...") : _("Extracting..."));
    (new TransferPathLabel(contents, ""))->setValue(_("Archive: ") + archive);
    (new TransferPathLabel(contents, ""))->setValue((creating ? _("Folder: ") : _("Target: ")) + directory);
    progressbar = new FXProgressBar(contents, NULL, 0, LAYOUT_FILL_X | TEXTFIELD_NORMAL | PROGRESSBAR_PERCENTAGE,
                                    0, 0, 0, 0, 0, 0, 0, 0);
    FXColor bar = getApp()->reg().readColorEntry("SETTINGS", "pbarcolor", FXRGB(10, 36, 106));
    FXColor back = getApp()->reg().readColorEntry("SETTINGS", "backcolor", FXRGB(255, 255, 255));
    progressbar->setBarColor(bar);
    progressbar->setTextColor(contrastText(back));
    progressbar->setTextAltColor(contrastText(bar));
    progressbar->setTotal(100);
    // A blank value reserves the row so the dialog does not need a scrollbar later
    fileLabel = new TransferPathLabel(contents, " ");
}


ExtractProgress::~ExtractProgress()
{
    getApp()->removeTimeout(this, ID_POLL);
    getApp()->removeTimeout(this, ID_COMPLETE);
    closeChannel();
    if (child > 0)
    {
        running.erase(child);
        xf_disownchild(child);
        if (!exited)
        {
            kill(-child, SIGKILL);
            while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {}
        }
    }
}


FXbool ExtractProgress::harvest(int pid, int status)
{
    auto found = running.find(pid);
    if (found == running.end()) return false;
    found->second->exited = true;
    found->second->exitStatus = status;
    return true;
}


ExtractProgress::Result ExtractProgress::run()
{
    struct stat info;
    if (creating) createdExisted = lstat(created.text(), &info) == 0;
    else if (stat(archive.text(), &info) == 0)
    {
        archiveSize = info.st_size;
        archiveDevice = info.st_dev;
        archiveInode = info.st_ino;
    }
    int pipes[2];
    if (pipe(pipes) != 0)
    {
        output = strerror(errno);
        return EXTRACT_FAILED;
    }
    FXString shellCommand = "exec " + xf_hostcommand(command);
    child = fork();
    if (child == 0)
    {
        ::close(pipes[0]);
        int input = open("/dev/null", O_RDONLY);
        if (setpgid(0, 0) != 0 || chdir(directory.text()) != 0 || input < 0 ||
            dup2(input, STDIN_FILENO) < 0 || dup2(pipes[1], STDOUT_FILENO) < 0 || dup2(pipes[1], STDERR_FILENO) < 0)
        {
            dprintf(pipes[1], "%s: %s\n", directory.text(), strerror(errno));
            _exit(126);
        }
        xf_restorehostenv();
        execl("/bin/sh", "sh", "-c", shellCommand.text(), static_cast<char*>(NULL));
        _exit(127);
    }
    int failure = errno;
    ::close(pipes[1]);
    if (child < 0)
    {
        ::close(pipes[0]);
        output = strerror(failure);
        return EXTRACT_FAILED;
    }
    setpgid(child, child);
    running[child] = this;
    xf_ownchild(child);
    channel = pipes[0];
    fcntl(channel, F_SETFD, FD_CLOEXEC);
    fcntl(channel, F_SETFL, fcntl(channel, F_GETFL) | O_NONBLOCK);
    getApp()->addInput(channel, INPUT_READ, this, ID_READ);
    getApp()->addTimeout(this, ID_POLL, POLL_DELAY);

    create();
    FXint width = FXMIN(FXMAX(1, getRoot()->getWidth() - 20), 560);
    resize(width, getDefaultHeight());
    show(PLACEMENT_OWNER);
    getApp()->refresh();
    getApp()->runModalFor(this);
    return result;
}


void ExtractProgress::closeChannel()
{
    if (channel < 0) return;
    getApp()->removeInput(channel, INPUT_READ);
    ::close(channel);
    channel = -1;
}


void ExtractProgress::readOutput()
{
    char buffer[16384];
    FXString last;
    while (channel >= 0)
    {
        ssize_t count = read(channel, buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) continue;
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        if (count <= 0)
        {
            closeChannel();
            break;
        }
        output.append(buffer, count);
        if (output.length() > MAX_OUTPUT) output.erase(0, output.length() - MAX_OUTPUT);
        pending.append(buffer, count);
        FXint end;
        while ((end = pending.find('\n')) >= 0)
        {
            FXString name = itemName(pending.left(end));
            if (!name.empty())
            {
                last = name;
                seenItems++;
            }
            pending.erase(0, end + 1);
        }
        if (pending.length() > MAX_OUTPUT) pending.clear();
    }
    if (!last.empty() && !finished) fileLabel->setValue(last);
    if (creating && expectedItems && !finished)
    {
        FXint percent = (FXint)FXMIN((FXulong)99, (FXulong)seenItems * 100 / expectedItems);
        if (percent > (FXint)progressbar->getProgress()) progressbar->setProgress(percent);
    }
}


// Extractors read the archive mostly front to back, so its file offset tracks progress
void ExtractProgress::updateProgress()
{
    if (creating || archiveSize == 0 || child <= 0) return;
    FXulong position = 0;
    DIR* processes = opendir("/proc");
    if (!processes) return;
    while (struct dirent* entry = readdir(processes))
    {
        char* end;
        long pid = strtol(entry->d_name, &end, 10);
        if (*end || pid <= 0) continue;
        FXString base = FXString("/proc/") + entry->d_name;
        FXString status;
        if (!readProcFile(base + "/stat", status)) continue;
        FXint name = status.rfind(')');
        int group = 0;
        if (name < 0 || sscanf(status.text() + name + 1, " %*c %*d %d", &group) != 1 || group != child) continue;
        DIR* files = opendir((base + "/fd").text());
        if (!files) continue;
        while (struct dirent* descriptor = readdir(files))
        {
            if (descriptor->d_name[0] == '.') continue;
            struct stat info;
            if (::stat((base + "/fd/" + descriptor->d_name).text(), &info) != 0 ||
                info.st_dev != archiveDevice || info.st_ino != archiveInode)
                continue;
            FXString details;
            if (!readProcFile(base + "/fdinfo/" + descriptor->d_name, details)) continue;
            FXint at = details.find("pos:");
            if (at >= 0) position = FXMAX(position, (FXulong)strtoull(details.text() + at + 4, NULL, 10));
        }
        closedir(files);
    }
    closedir(processes);
    FXint percent = (FXint)FXMIN((FXulong)99, position * 100 / archiveSize);
    if (percent > (FXint)progressbar->getProgress()) progressbar->setProgress(percent);
}


void ExtractProgress::finish()
{
    finished = true;
    getApp()->removeTimeout(this, ID_POLL);
    readOutput();
    closeChannel();
    running.erase(child);
    const FXbool succeeded = !cancelled && WIFEXITED(exitStatus) && WEXITSTATUS(exitStatus) == 0;
    if (creating && !succeeded && !createdExisted) ::unlink(created.text());
    if (cancelled)
    {
        result = EXTRACT_CANCELLED;
        getApp()->stopModal(this, false);
        hide();
        return;
    }
    cancelButton->setText(_("&Close"));
    cancelButton->enable();
    if (succeeded)
    {
        result = EXTRACT_SUCCEEDED;
        progressbar->setProgress(100);
        statusLabel->setValue(creating ? _("Archive created") : _("Extraction complete"));
        getApp()->addTimeout(this, ID_COMPLETE, COMPLETE_DELAY);
    }
    else
    {
        result = EXTRACT_FAILED;
        getApp()->stopModal(this, false);
        hide();
        return;
    }
    getApp()->repaint();
}


long ExtractProgress::onRead(FXObject*, FXSelector, void*)
{
    readOutput();
    return 1;
}


long ExtractProgress::onPoll(FXObject*, FXSelector, void*)
{
    if (!exited)
    {
        int status;
        pid_t done = waitpid(child, &status, WNOHANG);
        if (done == child)
        {
            exited = true;
            exitStatus = status;
            xf_disownchild(child);
        }
        else if (done < 0 && errno == ECHILD)
        {
            // Reaped elsewhere without a status; the extractor output is the only remaining evidence
            xf_disownchild(child);
            exited = true;
            exitStatus = 0;
        }
    }
    if (exited)
    {
        finish();
        return 1;
    }
    if (!cancelled) updateProgress();
    else if (++cancelPolls == KILL_POLLS) kill(-child, SIGKILL);
    getApp()->addTimeout(this, ID_POLL, POLL_DELAY);
    return 1;
}


long ExtractProgress::onComplete(FXObject*, FXSelector, void*)
{
    getApp()->stopModal(this, true);
    hide();
    return 1;
}


long ExtractProgress::onCmdCancel(FXObject*, FXSelector, void*)
{
    if (finished)
    {
        getApp()->removeTimeout(this, ID_COMPLETE);
        getApp()->stopModal(this, result == EXTRACT_SUCCEEDED);
        hide();
        return 1;
    }
    if (!cancelled)
    {
        cancelled = true;
        statusLabel->setValue(_("Cancelling..."));
        cancelButton->disable();
        kill(-child, SIGTERM);
        kill(-child, SIGCONT);
    }
    return 1;
}
