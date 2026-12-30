#include "config.h"
#include "i18n.h"

#include <stdlib.h>
#include <sys/time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <errno.h>
#include <assert.h>
#include <map>

#include <fx.h>

#include "xfedefs.h"
#include "xfeutils.h"
#include "startupnotification.h"
#include "AppLogger.h"
#include "MessageBox.h"
#include "ArchiveDirectory.h"

// Commands started from an archive folder run in the real folder that holds the archive
static FXString launchFolder(const FXString& dir)
{
    return ArchiveDirectory::handles(dir) ? ArchiveDirectory::realFolder(dir) : dir;
}

// A launched command's standard error is captured through a pipe the GUI thread
// drains. Only the first MAX_LAUNCH_ERROR bytes are kept and the rest is
// discarded, so a noisy or long-running child cannot fill the temporary
// filesystem (H-45).
const FXint MAX_LAUNCH_ERROR = 8192;

class LaunchErrorLog : public FXObject
{
    FXDECLARE(LaunchErrorLog)
public:
    enum { ID_DRAIN = 1 };

    // Start draining a non-blocking read end; false when it cannot be registered
    FXbool attach(FXint handle)
    {
        if (handle < 0 || !FXApp::instance()) return false;
        fd = handle;
        FXApp::instance()->addInput(fd, INPUT_READ, this, ID_DRAIN);
        return true;
    }

    // Stop draining and close the pipe
    void detach()
    {
        if (fd < 0) return;
        if (FXApp::instance()) FXApp::instance()->removeInput(fd, INPUT_READ);
        ::close(fd);
        fd = -1;
    }

    // Read everything available now, keeping at most MAX_LAUNCH_ERROR bytes.
    // Returns true while the pipe may still deliver data.
    FXbool drain()
    {
        if (fd < 0) return false;
        char buffer[4096];
        for (;;)
        {
            const ssize_t count = read(fd, buffer, sizeof(buffer));
            if (count > 0)
            {
                const FXint room = MAX_LAUNCH_ERROR - text.length();
                if (room > 0) text.append(buffer, FXMIN((FXint)count, room));
                continue;
            }
            if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return true;
            return false;
        }
    }

    const FXString& getText() const { return text; }

    ~LaunchErrorLog() { detach(); }

    long onDrain(FXObject*, FXSelector, void*)
    {
        return drain() ? 1 : 0;
    }

private:
    FXint fd = -1;
    FXString text;
};

FXDEFMAP(LaunchErrorLog) LaunchErrorLogMap[] = {
    FXMAPFUNC(SEL_IO_READ, LaunchErrorLog::ID_DRAIN, LaunchErrorLog::onDrain),
};
FXIMPLEMENT(LaunchErrorLog, FXObject, LaunchErrorLogMap, ARRAYNUMBER(LaunchErrorLogMap))


struct LaunchedCommand
{
    FXString command;
    LaunchErrorLog* log = NULL;
};

static std::map<pid_t, LaunchedCommand> launchedCommands;

static FXbool bundledProgram(const FXString& program)
{
    const FXString name = FXPath::name(xf_commandprogram(program));
    return name == "swordfish" || name == "swordfish-open";
}

static int launchCommand(const FXString& command, const FXString& program
#ifdef STARTUP_NOTIFICATION
                         , SnLauncherContext* context = NULL
#endif
                         )
{
    FXString launch = command;
    if (getenv("SWORDFISH_PORTABLE") && !bundledProgram(program))
    {
        launch = xf_hostcommand(command);
    }
    // Capture the child's diagnostics through a pipe the GUI thread drains. When
    // the channel cannot be prepared the child inherits stderr instead (explicit
    // fallback) and no diagnostics are captured (H-45).
    int channel[2] = { -1, -1 };
    FXbool capture = pipe(channel) == 0;
    if (capture)
    {
        int flags = fcntl(channel[0], F_GETFL);
        if (flags < 0 || fcntl(channel[0], F_SETFL, flags | O_NONBLOCK) < 0 ||
            fcntl(channel[0], F_SETFD, FD_CLOEXEC) < 0 || fcntl(channel[1], F_SETFD, FD_CLOEXEC) < 0)
        {
            perror("Cannot prepare the launch error channel");
            ::close(channel[0]);
            ::close(channel[1]);
            channel[0] = channel[1] = -1;
            capture = false;
        }
    }
    else
    {
        perror("Cannot create the launch error channel");
    }
    pid_t pid = fork();
    if (pid == 0)
    {
        if (capture)
        {
            if (dup2(channel[1], STDERR_FILENO) < 0)
            {
                perror("Cannot redirect launch errors");
                _exit(127);
            }
            ::close(channel[0]);
            ::close(channel[1]);
        }
        xf_restorehostenv();
#ifdef STARTUP_NOTIFICATION
        if (context)
        {
            sn_launcher_context_setup_child_process(context);
        }
#endif
        execl("/bin/sh", "sh", "-c", launch.text(), (char*)NULL);
        perror("Cannot start command");
        _exit(127);
    }
    if (pid < 0)
    {
        if (capture)
        {
            ::close(channel[0]);
            ::close(channel[1]);
        }
        perror("Cannot fork command");
        return -1;
    }
    LaunchedCommand launched;
    launched.command = command;
    if (capture)
    {
        ::close(channel[1]);
        launched.log = new LaunchErrorLog();
        if (!launched.log->attach(channel[0]))
        {
            delete launched.log;
            launched.log = NULL;
        }
    }
    launchedCommands[pid] = launched;
    return 0;
}

void handleCommandExit(FXWindow* owner, pid_t pid, int status)
{
    std::map<pid_t, LaunchedCommand>::iterator entry = launchedCommands.find(pid);
    if (entry == launchedCommands.end())
    {
        return;
    }
    LaunchedCommand launched = entry->second;
    launchedCommands.erase(entry);
    FXString details;
    if (launched.log)
    {
        // The child has exited: take what it wrote before its pipe closed
        launched.log->drain();
        details = launched.log->getText();
        delete launched.log;
    }
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
    {
        return;
    }
    if (WIFEXITED(status) && WEXITSTATUS(status) == 126 &&
        FXPath::name(xf_commandprogram(launched.command)) == "pkexec")
    {
        appLog(APP_LOG_UI, "administrator-launch-cancelled", launched.command);
        return;
    }
    FXString message;
    FXString reason;
    if (WIFEXITED(status))
    {
        reason.format(_("Exit status: %d"), WEXITSTATUS(status));
    }
    else if (WIFSIGNALED(status))
    {
        reason.format(_("Terminated by signal: %d"), WTERMSIG(status));
    }
    message.format(_("Application failed to run:\n%s\n\n%s\n%s"),
                   launched.command.text(), reason.text(), details.text());
    appLog(APP_LOG_ERRORS, "application-launch-failed", message);
    MessageBox::error(owner, BOX_OK, _("Application error"), "%s", message.text());
}


#ifdef STARTUP_NOTIFICATION  // Use startup notification


// Indicate that launchee has completed startup
void startup_completed(void)
{
    SnLauncheeContext* launchee;
    Display* xdisplay;
    SnDisplay* display;

    // Open display
    xdisplay = XOpenDisplay(NULL);
    if (xdisplay != NULL)
    {
        // Create startup notification context
        display = sn_display_new(xdisplay, NULL, NULL);
        launchee = sn_launchee_context_new_from_environment(display, DefaultScreen(xdisplay));

        // Indicate startup has completed and free resources
        if (launchee)
        {
            sn_launchee_context_complete(launchee);
            sn_launchee_context_unref(launchee);
        }
        sn_display_unref(display);
        XCloseDisplay(xdisplay);
    }
}


// Hack to obtain a timestamp for startup notification
// Create a fake window and set up a property change event
// Code snippet borrowed from the Internet
Time gettimestamp(Display* display)
{
    Window window;
    XEvent event;
    Atom atom_name, atom_type;

    window = XCreateWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, InputOnly, 0, 0, NULL);
    XSelectInput(display, window, PropertyChangeMask);
    atom_name = XInternAtom(display, "_NET_WM_USER_TIME_WINDOW", False);
    atom_type = XInternAtom(display, "WINDOW", true);
    XChangeProperty(display, window, atom_name, atom_type, 8, PropModeReplace, (const FXuchar*)&window, 1);
    XNextEvent(display, &event);
    assert(event.type == PropertyNotify);

    return ((XPropertyEvent*)&event)->time;
}


// Launch a command and initiate a startup notification
int runcmd(FXString cmd, FXString cmdname, FXString dir, FXString startdir, FXbool usesn = true,
           FXString snexcepts = "")
{
    // Change to current directory
    int ret = chdir(launchFolder(dir).text());
    if (ret < 0)
    {
        int errcode = errno;
        if (errcode)
        {
            fprintf(stderr, _("Error: Can't enter folder %s: %s"), dir.text(), strerror(errcode));
        }
        else
        {
            fprintf(stderr, _("Error: Can't enter folder %s"), dir.text());
        }

        return -1;
    }

    // Get rid of possible command options
    cmdname = cmdname.before(' ');

    // Check if command is in the startup notification exception list
    FXbool startup_notify = true;
    if (snexcepts != "")
    {
        FXString entry;
        for (int i = 0; ; i++)
        {
            entry = snexcepts.section(':', i);
            if (xf_strequal(entry.text(), ""))
            {
                break;
            }
            if (xf_strequal(entry.text(), cmdname.text()))
            {
                startup_notify = false;
                break;
            }
        }
    }

    // Run command with startup notification
    if (usesn && startup_notify)
    {
        Display* xdisplay;
        SnDisplay* display;
        SnLauncherContext* context;
        Time timestamp;

        // Open display
        xdisplay = XOpenDisplay(NULL);
        if (xdisplay == NULL)
        {
            fprintf(stderr, _("Error: Can't open display\n"));
            int ret = chdir(startdir.text());
            if (ret < 0)
            {
                int errcode = errno;
                if (errcode)
                {
                    fprintf(stderr, _("Error: Can't enter folder %s: %s"), startdir.text(), strerror(errcode));
                }
                else
                {
                    fprintf(stderr, _("Error: Can't enter folder %s"), startdir.text());
                }
            }
            return -1;
        }

        // Message displayed in the task bar (if any)
        FXString message;
        message.format(_("Start of %s"), cmdname.text());

        // Initiate launcher context
        display = sn_display_new(xdisplay, NULL, NULL);
        context = sn_launcher_context_new(display, DefaultScreen(xdisplay));
        sn_launcher_context_set_name(context, message.text());
        sn_launcher_context_set_binary_name(context, cmdname.text());
        sn_launcher_context_set_description(context, message.text());
        sn_launcher_context_set_icon_name(context, cmdname.text());
        timestamp = gettimestamp(xdisplay);
        sn_launcher_context_initiate(context, "SwordFish", cmd.text(), timestamp);

        ret = launchCommand(cmd, cmdname, context);
        sn_launcher_context_unref(context);
        sn_display_unref(display);
        XCloseDisplay(xdisplay);
    }
    // Run command without startup notification
    else
    {
        ret = launchCommand(cmd, cmdname);
    }

    int launchResult = ret;
    // Go back to startup directory
    ret = chdir(startdir.text());
    if (ret < 0)
    {
        int errcode = errno;
        if (errcode)
        {
            fprintf(stderr, _("Error: Can't enter folder %s: %s"), startdir.text(), strerror(errcode));
        }
        else
        {
            fprintf(stderr, _("Error: Can't enter folder %s"), startdir.text());
        }

        return -1;
    }

    return launchResult;
}


#else  // Don't use startup notification

// Run a command and simulate a startup time
int runcmd(FXString cmd, FXString dir, FXString startdir)
{
    // Change to current directory
    int ret = chdir(launchFolder(dir).text());
    if (ret < 0)
    {
        int errcode = errno;
        if (errcode)
        {
            fprintf(stderr, _("Error: Can't enter folder %s: %s"), dir.text(), strerror(errcode));
        }
        else
        {
            fprintf(stderr, _("Error: Can't enter folder %s"), dir.text());
        }

        return -1;
    }

    int launchResult = launchCommand(cmd, xf_commandprogram(cmd));

    // Go back to startup directory
    ret = chdir(startdir.text());
    if (ret < 0)
    {
        int errcode = errno;
        if (errcode)
        {
            fprintf(stderr, _("Error: Can't enter folder %s: %s"), startdir.text(), strerror(errcode));
        }
        else
        {
            fprintf(stderr, _("Error: Can't enter folder %s"), startdir.text());
        }

        return -1;
    }

    return launchResult;
}

#endif
