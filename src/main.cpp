#include "config.h"
#include "i18n.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <limits.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <string.h>
#include <time.h>

#include <fx.h>
#include <fxkeys.h>
#include <FXPNGIcon.h>
#include <X11/Xatom.h>

#include "xfedefs.h"
#include "AppLogger.h"
#include "icons.h"
#include "xfeutils.h"
#include "ArchiveDirectory.h"
#include "startupnotification.h"
#include "MessageBox.h"
#include "FilePanel.h"
#include "XFileExplorer.h"
#include "Transfer.h"

// Add FOX hacks
#include "foxhacks.cpp"
#include "moderncontrols.cpp"

// Main window
FXMainWindow* mainWindow = NULL;

// Exec path
FXString execpath;

// Integer UI scaling factor
FXint scaleint = 1;


// Startup notification
#ifdef STARTUP_NOTIFICATION

static time_t startup_end = 0;
static int error_trap_depth = 0;

static int x_error_handler(Display* xdisplay, XErrorEvent* error)
{
    char buf[64];

    XGetErrorText(xdisplay, error->error_code, buf, 63);

    if (error_trap_depth == 0)
    {
        // XSetInputFocus can cause BadMatch errors
        // we ignore this in x_error_handler
        if (error->request_code == 42)
        {
            return 0;
        }

        fprintf(stderr, "Unexpected X error: %s serial %ld error_code %d request_code %d minor_code %d)\n",
                buf, error->serial, error->error_code, error->request_code, error->minor_code);
    }

    return 1; // Return value is meaningless
}


static void error_trap_push(SnDisplay* display, Display* xdisplay)
{
    ++error_trap_depth;
}


static void error_trap_pop(SnDisplay* display, Display* xdisplay)
{
    if (error_trap_depth == 0)
    {
        fprintf(stderr, "Error: Trap underflow\n");
        exit(EXIT_FAILURE);
    }

    XSync(xdisplay, False); // Get all errors out of the queue
    --error_trap_depth;
}


// Startup notification monitoring function
static void snmonitor(SnMonitorEvent* event, void* user_data)
{
    //SnMonitorContext *context;
    //SnStartupSequence *sequence;

    //context = sn_monitor_event_get_context (event);
    //sequence = sn_monitor_event_get_startup_sequence (event);
    sn_monitor_event_get_context(event);
    sn_monitor_event_get_startup_sequence(event);

    switch (sn_monitor_event_get_type(event))
    {
    case SN_MONITOR_EVENT_INITIATED:
    case SN_MONITOR_EVENT_CHANGED:

        // Startup timeout time
        time_t t;
        t = time(NULL);
        startup_end = t + STARTUP_TIMEOUT;

        if (mainWindow) xf_setwaitcursor(mainWindow->getApp(), BEGIN_CURSOR);

        /* For debugging purpose
         *
         * const char *s;
         *
         * if (sn_monitor_event_get_type (event) == SN_MONITOR_EVENT_INITIATED)
         *  fprintf(stderr,"Initiated sequence %s\n",sn_startup_sequence_get_id (sequence));
         * else
         *  fprintf(stderr,"Changed sequence %s\n",sn_startup_sequence_get_id (sequence));
         *
         * s = sn_startup_sequence_get_id (sequence);
         * fprintf(stderr," id %s\n", s ? s : "(unset)");
         *
         * s = sn_startup_sequence_get_name (sequence);
         * fprintf(stderr," name %s\n", s ? s : "(unset)");
         *
         * s = sn_startup_sequence_get_description (sequence);
         * fprintf(stderr," description %s\n", s ? s : "(unset)");
         *
         * fprintf(stderr," workspace %d\n", sn_startup_sequence_get_workspace (sequence));
         *
         * s = sn_startup_sequence_get_binary_name (sequence);
         * fprintf(stderr," binary name %s\n", s ? s : "(unset)");
         *
         * s = sn_startup_sequence_get_icon_name (sequence);
         * fprintf(stderr," icon name %s\n", s ? s : "(unset)");
         *
         * s = sn_startup_sequence_get_wmclass (sequence);
         * fprintf(stderr," wm class %s\n", s ? s : "(unset)");
         *
         */

        break;

    case SN_MONITOR_EVENT_COMPLETED:

        if (mainWindow) xf_setwaitcursor(mainWindow->getApp(), END_CURSOR);

        break;

    case SN_MONITOR_EVENT_CANCELED:

        if (mainWindow) xf_setwaitcursor(mainWindow->getApp(), END_CURSOR);

        break;
    }
}


// Perform one event dispatch with startup notification
bool FXApp::runOneEvent(bool blocking)
{
    FXRawEvent ev;

    // We have to select for property events on at least one
    // root window (but not all as INITIATE messages go to
    // all root windows)

    static FXbool firstcall = true;
    static SnDisplay* sndisplay;

    //static SnMonitorContext *context;
    if (firstcall)
    {
        XSetErrorHandler(x_error_handler);
        XSelectInput((Display*)display, DefaultRootWindow((Display*)display), PropertyChangeMask);
        sndisplay = sn_display_new((Display*)display, error_trap_push, error_trap_pop);
        //context = sn_monitor_context_new (sndisplay, DefaultScreen ((Display*)display),snmonitor,NULL, NULL);
        sn_monitor_context_new(sndisplay, DefaultScreen((Display*)display), snmonitor, NULL, NULL);
        firstcall = false;
    }

    if (getNextEvent(ev, blocking))
    {
        // Check if startup timeout expired
        time_t t;
        t = time(NULL);
        if ((startup_end != 0) && (startup_end - t < 0))
        {
            if (mainWindow) xf_setwaitcursor(mainWindow->getApp(), END_CURSOR);
            startup_end = 0;
        }

        sn_display_process_event(sndisplay, &ev);

        dispatchEvent(ev);
        return true;
    }

    return false;
}


#endif


// Global variables
char** args;


// Base directories (according to the Freedesktop specification version 0.7)
FXString homedir;
FXString xdgdatahome;
FXString xdgconfighome;


// Hand cursor replacement (integer scaling factor = 1)
#define hand1_width     32
#define hand1_height    32
#define hand1_x_hot     6
#define hand1_y_hot     1
static const FXuchar hand1_bits[] =
{
    0x00, 0x00, 0x00, 0x00, 0x70, 0x00, 0x00, 0x00, 0x90, 0x00, 0x00, 0x00,
    0x90, 0x00, 0x00, 0x00, 0x90, 0x00, 0x00, 0x00, 0x90, 0x03, 0x00, 0x00,
    0x90, 0x1c, 0x00, 0x00, 0x10, 0xe4, 0x00, 0x00, 0x1c, 0x20, 0x01, 0x00,
    0x12, 0x00, 0x01, 0x00, 0x12, 0x00, 0x01, 0x00, 0x92, 0x24, 0x01, 0x00,
    0x82, 0x24, 0x01, 0x00, 0x02, 0x00, 0x01, 0x00, 0x02, 0x00, 0x01, 0x00,
    0x02, 0x00, 0x01, 0x00, 0xfc, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const FXuchar hand1_mask_bits[] =
{
    0x00, 0x00, 0x00, 0x00, 0x70, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x00,
    0xf0, 0x00, 0x00, 0x00, 0xf0, 0x00, 0x00, 0x00, 0xf0, 0x03, 0x00, 0x00,
    0xf0, 0x1f, 0x00, 0x00, 0xf0, 0xff, 0x00, 0x00, 0xfc, 0xff, 0x01, 0x00,
    0xfe, 0xff, 0x01, 0x00, 0xfe, 0xff, 0x01, 0x00, 0xfe, 0xff, 0x01, 0x00,
    0xfe, 0xff, 0x01, 0x00, 0xfe, 0xff, 0x01, 0x00, 0xfe, 0xff, 0x01, 0x00,
    0xfe, 0xff, 0x01, 0x00, 0xfc, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};


// Hand cursor replacement (integer scaling factor = 2)
#define hand2_width     32
#define hand2_height    32
#define hand2_x_hot     6
#define hand2_y_hot     1
static const FXuchar hand2_bits[] =
{
    0x00, 0x00, 0x00, 0x00, 0xc0, 0x03, 0x00, 0x00, 0x60, 0x06, 0x00, 0x00,
    0x60, 0x06, 0x00, 0x00, 0x20, 0x06, 0x00, 0x00, 0x60, 0x06, 0x00, 0x00,
    0x20, 0x1e, 0x00, 0x00, 0x60, 0x3e, 0x00, 0x00, 0x20, 0xe2, 0x03, 0x00,
    0x60, 0x62, 0x1e, 0x00, 0x38, 0x00, 0x74, 0x00, 0x7c, 0x00, 0x60, 0x00,
    0x24, 0x00, 0x40, 0x00, 0x64, 0x00, 0x60, 0x00, 0x26, 0x00, 0x40, 0x00,
    0x26, 0x22, 0x62, 0x00, 0x06, 0x22, 0x42, 0x00, 0x06, 0x00, 0x60, 0x00,
    0x06, 0x00, 0x40, 0x00, 0x06, 0x00, 0x60, 0x00, 0x04, 0x00, 0x60, 0x00,
    0xfc, 0xff, 0x3f, 0x00, 0xf0, 0xff, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const FXuchar hand2_mask_bits[] =
{
    0x00, 0x00, 0x00, 0x00, 0xc0, 0x03, 0x00, 0x00, 0xe0, 0x07, 0x00, 0x00,
    0xe0, 0x07, 0x00, 0x00, 0xe0, 0x07, 0x00, 0x00, 0xe0, 0x07, 0x00, 0x00,
    0xe0, 0x1f, 0x00, 0x00, 0xe0, 0x3f, 0x00, 0x00, 0xe0, 0xff, 0x03, 0x00,
    0xe0, 0xff, 0x1f, 0x00, 0xf8, 0xff, 0x7f, 0x00, 0xfc, 0xff, 0x7f, 0x00,
    0xfc, 0xff, 0x7f, 0x00, 0xfc, 0xff, 0x7f, 0x00, 0xfe, 0xff, 0x7f, 0x00,
    0xfe, 0xff, 0x7f, 0x00, 0xfe, 0xff, 0x7f, 0x00, 0xfe, 0xff, 0x7f, 0x00,
    0xfe, 0xff, 0x7f, 0x00, 0xfe, 0xff, 0x7f, 0x00, 0xfc, 0xff, 0x7f, 0x00,
    0xfc, 0xff, 0x3f, 0x00, 0xf0, 0xff, 0x1f, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};


// Hand cursor replacement (integer scaling factor = 3 or more)
#define hand3_width     32
#define hand3_height    32
#define hand3_x_hot     6
#define hand3_y_hot     1
static const FXuchar hand3_bits[] =
{
    0x80, 0x1f, 0x00, 0x00, 0xc0, 0x3f, 0x00, 0x00, 0xc0, 0x30, 0x00, 0x00,
    0xc0, 0x30, 0x00, 0x00, 0xc0, 0x30, 0x00, 0x00, 0xc0, 0x30, 0x00, 0x00,
    0xc0, 0x30, 0x00, 0x00, 0xc0, 0x30, 0x00, 0x00, 0xc0, 0xf0, 0x03, 0x00,
    0xc0, 0xf0, 0x07, 0x00, 0xc0, 0x30, 0xfe, 0x00, 0xc0, 0x10, 0xfe, 0x01,
    0xc0, 0x10, 0x8c, 0x3f, 0xc0, 0x10, 0x04, 0x7f, 0xfc, 0x00, 0x04, 0xe1,
    0xfe, 0x00, 0x04, 0xc1, 0xc6, 0x00, 0x04, 0xc0, 0xc6, 0x00, 0x00, 0xc0,
    0xc6, 0x00, 0x00, 0xc0, 0xc3, 0x00, 0x00, 0xc0, 0xc3, 0x00, 0x00, 0xc0,
    0xc3, 0x10, 0x04, 0xc1, 0x03, 0x10, 0x04, 0xc1, 0x03, 0x10, 0x04, 0xc1,
    0x03, 0x00, 0x00, 0xc0, 0x03, 0x00, 0x00, 0xc0, 0x03, 0x00, 0x00, 0xc0,
    0x03, 0x00, 0x00, 0xc0, 0x03, 0x00, 0x00, 0xc0, 0x07, 0x00, 0x00, 0xe0,
    0xfe, 0xff, 0xff, 0x7f, 0xfc, 0xff, 0xff, 0x3f
};

static const FXuchar hand3_mask_bits[] =
{
    0x80, 0x1f, 0x00, 0x00, 0xc0, 0x3f, 0x00, 0x00, 0xc0, 0x3f, 0x00, 0x00,
    0xc0, 0x3f, 0x00, 0x00, 0xc0, 0x3f, 0x00, 0x00, 0xc0, 0x3f, 0x00, 0x00,
    0xc0, 0x3f, 0x00, 0x00, 0xc0, 0x3f, 0x00, 0x00, 0xc0, 0xff, 0x03, 0x00,
    0xc0, 0xff, 0x07, 0x00, 0xc0, 0xff, 0xff, 0x00, 0xc0, 0xff, 0xff, 0x01,
    0xc0, 0xff, 0xff, 0x3f, 0xc0, 0xff, 0xff, 0x7f, 0xfc, 0xff, 0xff, 0xff,
    0xfe, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff,
    0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xfe, 0xff, 0xff, 0x7f, 0xfc, 0xff, 0xff, 0x3f
};



// Usage message
#define USAGE_MSG    _( \
            "\
\nUsage: swordfish [options...] [FOLDER|FILE...]\n\
\n\
    [options...] are the following:\n\
\n\
        -h,   --help         Print (this) help screen and exit.\n\
        -v,   --version      Print version information and exit.\n\
        -i,   --iconic       Start iconified.\n\
        -m,   --maximized    Start maximized.\n\
              --bookmark name Open a bookmark with its saved column sizing.\n\
        -p n, --panel n      Force panel view mode to n (n=0 => Tree and one panel,\n\
                             n=1 => One panel, n=2 => Two panels, n=3 => Tree and two panels).\n\
\n\
    [FOLDER|FILE...] is a list of folders or files to open on startup.\n\
    The first two folders are displayed in the file panels, the others are ignored.\n\
    The number of files to open is not limited.\n\
\n")



static int portableRestartChannel()
{
    const char* value = getenv("SWORDFISH_PORTABLE_RESTART_FD");
    if (!value) { return -1; }
    char* end = NULL;
    errno = 0;
    long parsed = strtol(value, &end, 10);
    bool valid = !errno && end != value && !*end && parsed > 2 && parsed <= INT_MAX;
    unsetenv("SWORDFISH_PORTABLE_RESTART_FD");
    if (!valid)
    {
        fprintf(stderr, "Invalid portable restart notification descriptor\n");
        return -1;
    }
    int descriptor = static_cast<int>(parsed);
    int flags = fcntl(descriptor, F_GETFD);
    int type = 0;
    socklen_t length = sizeof(type);
    if (flags < 0 || getsockopt(descriptor, SOL_SOCKET, SO_TYPE, &type, &length) != 0 ||
        fcntl(descriptor, F_SETFD, flags | FD_CLOEXEC) != 0)
    {
        fprintf(stderr, "Cannot use portable restart notification descriptor: %s\n", strerror(errno));
        return -1;
    }
    if (type != SOCK_STREAM)
    {
        fprintf(stderr, "Portable restart notification descriptor is not a stream socket\n");
        return -1;
    }
    return descriptor;
}

int main(int argc, char* argv[])
{
    FXbool transferWorker = argc == 2 && strcmp(argv[1], "--internal-transfer-worker") == 0;
    int restartChannel = transferWorker ? -1 : portableRestartChannel();
    const char* title = "SwordFish";
    const char* appname = "xfe";
    const char* vdrname = "SwordFish";
    int i;
    FXbool loadicons;
    FXString startfiledir1 = "";
    FXString startdir2 = "";
    FXbool iconic = false;
    FXbool maximized = false;
    int panel_mode = -1;
    FXString xmodifiers;
    FXString cmd;
    FXString startupBookmark;

    // Vector of URIs to open on startup
    vector_FXString startURIs;

    // Get environment variables $HOME, $XDG_DATA_HOME and $XDG_CONFIG_HOME
    homedir = FXSystem::getHomeDirectory();
    if (homedir == "")
    {
        homedir = ROOTDIR;
    }
    xdgdatahome = getenv("XDG_DATA_HOME");
    if (xdgdatahome == "")
    {
        xdgdatahome = homedir + PATHSEPSTRING DATAPATH;
    }
    xdgconfighome = getenv("XDG_CONFIG_HOME");
    if (xdgconfighome == "")
    {
        xdgconfighome = homedir + PATHSEPSTRING CONFIGPATH;
    }

#ifdef HAVE_SETLOCALE
    // Set locale via LC_ALL.
    setlocale(LC_ALL, "");
#endif

#if ENABLE_NLS
    // Set the text message domain.
    xf_bindtextdomain(PACKAGE, LOCALEDIR);
    bind_textdomain_codeset(PACKAGE, "utf-8");
    textdomain(PACKAGE);
#endif

    if (transferWorker) return xf_runTransferWorker(3, 4, argv[0]);
    appStartupBegin();

#if defined(__FreeBSD__)
    FXuint pkg_format;
    pkg_format = OTHER_PKG;
#endif

#if defined(linux)
    // For package query on Linux systems, try to guess if the default package format is deb or rpm:
    //   - if dpkg exists then the system uses deb packages
    //   - else if rpm exists, then the system uses rpm packages
    //   - else another (unsupported) package manager is used

    cmd = "dpkg --version";
    FXString str = xf_getcommandoutput(cmd);

    FXuint pkg_format;
    if (str.find("Debian") != -1)
    {
        pkg_format = DEB_PKG; // deb based system
    }
    else
    {
        cmd = "rpm --version";
        str = xf_getcommandoutput(cmd);

        if (str.find("RPM") != -1)
        {
            pkg_format = RPM_PKG; // rpm based system
        }
        else
        {
            pkg_format = OTHER_PKG; // other (unsupported) package system
        }
    }
#endif
    appStartupMark("package-format-checked");

    // Parse basic arguments
    for (i = 1; i < argc; ++i)
    {
        if ((compare(argv[i], "-v") == 0) || (compare(argv[i], "--version") == 0))
        {
            fprintf(stdout, "%s version %s\n", PACKAGE, VERSION);
            exit(EXIT_SUCCESS);
        }
        else if ((compare(argv[i], "-h") == 0) || (compare(argv[i], "--help") == 0))
        {
            fprintf(stdout, USAGE_MSG);
            exit(EXIT_SUCCESS);
        }
        else if ((compare(argv[i], "-i") == 0) || (compare(argv[i], "--iconic") == 0))
        {
            iconic = true;
        }
        else if ((compare(argv[i], "-m") == 0) || (compare(argv[i], "--maximized") == 0))
        {
            maximized = true;
        }
        else if (compare(argv[i], "--bookmark") == 0)
        {
            if (++i >= argc || !argv[i][0])
            {
                fprintf(stderr, _("Error: --bookmark requires a bookmark name\n"));
                return EXIT_FAILURE;
            }
            startupBookmark = argv[i];
        }
        else if ((compare(argv[i], "-p") == 0) || (compare(argv[i], "--panel") == 0) ||
                 (compare(argv[i], "--panels") == 0))
        {
            if (++i < argc)
            {
                panel_mode = atoi(argv[i]);
            }
            if ((panel_mode < 0) || (panel_mode > 3))
            {
                fprintf(stderr, _("Warning: Unknown panel mode, revert to last saved panel mode\n"));
                panel_mode = -1;
            }
        }
        else if (compare(argv[i], "-p0") == 0)
        {
            panel_mode = 0;
        }
        else if (compare(argv[i], "-p1") == 0)
        {
            panel_mode = 1;
        }
        else if (compare(argv[i], "-p2") == 0)
        {
            panel_mode = 2;
        }
        else if (compare(argv[i], "-p3") == 0)
        {
            panel_mode = 3;
        }
        else
        {
            // Starting URIs, if any
            startURIs.push_back(xf_filepath(::xf_filefromuri(argv[i])));
        }
    }

    // Global variable (used to properly restart Xfe)
    args = argv;

    // Application creation
    FXApp* application = new XFApp(appname, vdrname);
    // FXApp::init() may read the registry, so establish the snapshot first.
    xf_watchportablesettings(&application->reg());
    application->init(argc, argv);
    appStartupMark("display-opened");

    FXbool firstRun = true;
    FXString settingsError;
    for (const FXString& name : {FXString(XFECONFIGNAME), FXString(appname) + "rc"})
    {
        FXString path = xdgconfighome + PATHSEPSTRING XFECONFIGPATH PATHSEPSTRING + name;
        struct stat info;
        if (lstat(path.text(), &info) == 0)
        {
            firstRun = false;
            if (access(path.text(), R_OK) != 0) settingsError = path + ": " + strerror(errno);
        }
        else if (errno != ENOENT)
        {
            firstRun = false;
            settingsError = path + ": " + strerror(errno);
        }
    }
    // Read registry thru foxhacks
    application->reg().read();
    if (firstRun)
    {
        application->reg().writeIntEntry("SETTINGS", "maintoolbariconsize", 24);
        application->reg().writeIntEntry("SETTINGS", "filepaneliconsize", 24);
        application->reg().writeIntEntry("SETTINGS", "treepaniconsize", 24);
    }
    appLogSetLevel(application->reg().readUnsignedEntry("OPTIONS", "log_level", APP_LOG_LEVEL_NORMAL));
    appStartupMark("settings-read");

    // Write package format
    application->reg().writeUnsignedEntry("SETTINGS", "package_format", pkg_format);

    // Integer scaling factor depending on the monitor resolution. A value stored outside the range the
    // Preferences spinner offers (SCALEMIN..SCALEMAX) can come from a hand-edited or older profile;
    // anything below 50 rounds to a zero scale, and FXMenuRadio/FXMenuCheck divide by that scale
    // (5 / scaleint) on the next menu paint, which terminated the process (S8-019, H-38). Repair it once.
    FXint res = (FXint)application->reg().readUnsignedEntry("SETTINGS", "screenres", 100);
    FXint valid = xf_repairedscreenres(res);
    if (valid != res)
    {
        application->reg().writeUnsignedEntry("SETTINGS", "screenres", (FXuint)valid);
        appLog(APP_LOG_ERRORS, "screen-resolution-repaired",
               "stored=" + FXStringVal(res) + " used=" + FXStringVal(valid));
    }
    scaleint = xf_integerscale(valid);

    // Redefine the default hand cursor depending on the integer scaling factor
    FXCursor* hand;
    if (scaleint == 1)
    {
        hand = new FXCursor(application, hand1_bits, hand1_mask_bits, hand1_width, hand1_height, hand1_x_hot,
                            hand1_y_hot);
    }
    else if (scaleint == 2)
    {
        hand = new FXCursor(application, hand2_bits, hand2_mask_bits, hand2_width, hand2_height, hand2_x_hot,
                            hand2_y_hot);
    }
    else
    {
        hand = new FXCursor(application, hand3_bits, hand3_mask_bits, hand3_width, hand3_height, hand3_x_hot,
                            hand3_y_hot);
    }
    application->setDefaultCursor(DEF_HAND_CURSOR, hand);

    // Set base and border colors (to change the default colors at first run)
    FXColor basecolor = application->reg().readColorEntry("SETTINGS", "basecolor", FXRGB(15, 46, 54));
    FXColor bordercolor = application->reg().readColorEntry("SETTINGS", "bordercolor", FXRGB(7, 21, 25));
    application->setBaseColor(basecolor);
    application->setBorderColor(bordercolor);
    application->setBackColor(application->reg().readColorEntry("SETTINGS", "backcolor", FXRGB(12, 37, 44)));
    application->setForeColor(application->reg().readColorEntry("SETTINGS", "forecolor", FXRGB(226, 244, 246)));
    application->setSelbackColor(application->reg().readColorEntry("SETTINGS", "selbackcolor", FXRGB(191, 67, 42)));
    application->setSelforeColor(application->reg().readColorEntry("SETTINGS", "selforecolor", FXRGB(255, 255, 255)));

    // Load all application icons
    FXuint iconpathstatus;
    execpath = xf_execpath(argv[0]);
    FXString startupDetails;
    startupDetails.format("executable=\"%s\" program_mode=%u requested_panel_mode=%d portable=%s",
                          execpath.text(),
                          application->reg().readUnsignedEntry("OPTIONS", "program_mode",
                                                               PROGRAM_MODE_SYSTEM_DEFAULTS),
                          panel_mode, getenv("SWORDFISH_PORTABLE") ? "yes" : "no");
    appLog(APP_LOG_APPLICATION, "started", startupDetails);
    // Read the configured theme before loadAppIcons replaces an unavailable one, so
    // the notice can name the theme the user had selected (S20-001)
    const FXString configuredtheme = application->reg().readStringEntry("SETTINGS", "iconpath", "");
    loadicons = loadAppIcons(application, &iconpathstatus);
    appStartupMark("icons-loaded");

    // Set normal font
    FXString fontspec;
    fontspec = application->reg().readStringEntry("SETTINGS", "font", DEFAULT_NORMAL_FONT);
    if (!fontspec.empty())
    {
        FXFont* normalFont = new FXFont(application, fontspec);
        application->setNormalFont(normalFont);
    }

    // If root
    if (getuid() == 0)
    {
        title = "SwordFish (root)";
    }

    // Create and run application
    mainWindow = new XFileExplorer(application, startURIs, panel_mode, iconic, maximized, title, xfedockicon,
                                   minixfeicon);
    appStartupMark("main-window-built");

    // Catch SIGCHLD to harvest zombie child processes
    application->addSignal(SIGCHLD, mainWindow, XFileExplorer::ID_HARVEST);

    // Also catch interrupt so we can gracefully terminate
    application->addSignal(SIGINT, mainWindow, XFileExplorer::ID_QUIT);

    application->create();
    appStartupMark("main-window-created");
    if (!startupBookmark.empty())
    {
        XFileExplorer* explorer = static_cast<XFileExplorer*>(mainWindow);
        BookmarksList* bookmarks = explorer->getDirPanel()->getBookmarksList();
        FXString path = bookmarks->getItemPathname(startupBookmark);
        if (path.empty() || !ArchiveDirectory::exists(path) ||
            (!ArchiveDirectory::handles(path) && (!xf_isdirectory(path) || !xf_isreadexecutable(path))))
        {
            fprintf(stderr, _("Error: Bookmark %s is missing or its folder is unavailable\n"), startupBookmark.text());
            return EXIT_FAILURE;
        }
        explorer->getCurrentPanel()->navigatePane(path);
        bookmarks->restoreColumnSizing(startupBookmark, explorer->getCurrentPanel()->getList());
        bookmarks->setBookmark(startupBookmark);
    }
    setNetWmIcon(mainWindow, xfedockicon);
    if (restartChannel >= 0)
    {
        application->flush(true);
        if (mainWindow->shown())
        {
            int status = 0;
            size_t sent = 0;
            while (sent < sizeof(status))
            {
                ssize_t count = send(restartChannel, reinterpret_cast<const char*>(&status) + sent,
                                     sizeof(status) - sent, MSG_NOSIGNAL);
                if (count < 0 && errno == EINTR) { continue; }
                if (count <= 0) { break; }
                sent += count;
            }
            if (sent != sizeof(status))
                fprintf(stderr, "Cannot notify the previous Swordfish window that restart succeeded\n");
        }
        close(restartChannel);
    }

    // Tooltips setup time and duration
    application->setTooltipPause(TOOLTIP_PAUSE);
    application->setTooltipTime(TOOLTIP_TIME);

    // The configured icon theme is not available on this machine: adopt the default
    // icons and say so briefly. The saved selection is kept, so the user's choice
    // returns if the theme becomes available again (S20-001).
    if (iconpathstatus == ICONPATH_NOT_FOUND)
    {
        FXString themename = FXPath::name(configuredtheme);
        if (themename.empty()) themename = configuredtheme;
        FXString notice;
        if (themename.empty())
        {
            notice = _("The selected icon theme is not available here; the default icon theme is in use.");
        }
        else
        {
            notice.format(_("Icon theme '%s' is not available here; the default icon theme is in use. "
                            "Your selection is kept."), themename.text());
        }
        appLog(APP_LOG_SETTINGS, "icon-theme-unavailable", notice);
        static_cast<XFileExplorer*>(mainWindow)->showNotice(notice);
    }

    // Some icons not found
    if (!loadicons && iconpathstatus == ICONPATH_MISSING_ICONS)
    {
        MessageBox::error(application->getRootWindow(), BOX_OK, _("Error loading icons"),
                          _("Unable to load some icons, default icon theme was selected.\
\n\nFrom Swordfish, please check your icon theme in Edit / Preferences / Appearance..."));
    }

    // Default icon path doesn't exist
    if (iconpathstatus == DEFAULTICONPATH_NOT_FOUND)
    {
        MessageBox::error(application->getRootWindow(), BOX_OK, _("Error loading icons"),
                          _("Unable to load default icons, no icons can be shown.\
\n\nPlease check your Swordfish installation..."));
    }

    if (!settingsError.empty())
        MessageBox::error(mainWindow, BOX_OK, _("Settings could not be read"), "%s", settingsError.text());
    if (firstRun && !application->reg().readBoolEntry("OPTIONS", "welcome_completed", false))
        application->addTimeout(mainWindow, XFileExplorer::ID_WELCOME, 100);
    FXint exitCode = application->run();
    appLog(APP_LOG_APPLICATION, "stopped", FXString("exit_code=") + FXStringVal(exitCode));
    return exitCode;
}
