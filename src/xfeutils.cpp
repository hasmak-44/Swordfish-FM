// Helper functions for various purposes
// Some helper functions are also added to get large files support
// Also supports a timeout on the stat and lstat function (this is the reason
// why some standard FOX function cannot be used and are rewritten here)


#include "config.h"
#include "i18n.h"


#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <libgen.h>
#include <stdlib.h>
#include <fcntl.h>
#include <signal.h>
#if defined(linux)
#include <sys/statfs.h>
#include <linux/magic.h>
#endif
#include <fstream>
#include <map>
#include <set>
#if defined(linux)
#include <mntent.h>
#endif

#include <fx.h>
#include <fxkeys.h>
#include <FXPNGIcon.h>

#include "xfedefs.h"
#include "icons.h"
#include "xfeutils.h"
#include "FileDict.h"
#include "AppLogger.h"
#include "MessageBox.h"
#include "ComboBox.h"
#include "IconList.h"
#include "SystemIcons.h"
#include "TextLabel.h"
#include "../st/x.h"

#include <X11/Xlib.h>
#include <X11/XKBlib.h>

extern FXString execpath;

namespace
{
FileRenameRecorder renameRecorder = NULL;
}

void xf_setRenameRecorder(FileRenameRecorder recorder)
{
    renameRecorder = recorder;
}

void xf_recordRename(const FXString& source, const FXString& target, FXbool overwritten)
{
    if (renameRecorder) renameRecorder(source, target, overwritten);
}

FXString xf_devicebusy(const FXString& mountpoint)
{
    FXString users;
#if defined(linux)
    auto usesMount = [&](const FXString& link)
    {
        char buffer[MAXPATHLEN];
        ssize_t size = readlink(link.text(), buffer, sizeof(buffer) - 1);
        if (size < 0) return false;
        FXString path(buffer, size);
        return path == mountpoint || path.left(mountpoint.length() + 1) == mountpoint + "/";
    };
    FXDir processes;
    if (processes.open("/proc"))
    {
        while (processes.next())
        {
            FXString pid = processes.name();
            if (pid.empty() || strspn(pid.text(), "0123456789") != static_cast<size_t>(pid.length()) ||
                pid == FXStringVal(getpid())) continue;
            FXString base = "/proc/" + pid;
            FXbool inUse = usesMount(base + "/cwd") || usesMount(base + "/exe");
            FXDir descriptors;
            if (!inUse && descriptors.open(base + "/fd"))
            {
                while (descriptors.next())
                {
                    if (usesMount(base + "/fd/" + descriptors.name())) { inUse = true; break; }
                }
                descriptors.close();
            }
            if (!inUse) continue;
            char name[256] = {0};
            FILE* comm = fopen((base + "/comm").text(), "r");
            if (comm)
            {
                if (!fgets(name, sizeof(name), comm)) name[0] = '\0';
                fclose(comm);
            }
            FXString label(name);
            label.trim();
            if (label.empty()) label = _("Unknown application");
            users += "\n  " + label + " (PID " + pid + ")";
        }
        processes.close();
    }
#endif
    FXString message;
    if (users.empty())
        message = _("Device is currently in use. Swordfish could not identify the application.");
    else
        message = _("Device is currently in use by:") + users;
    message += "\n\n";
    message += _("Please close all applications using the device and try again.");
    return mountpoint + "\n\n" + message;
}

// Keep a restored window size and position inside the screen, e.g. on 1024x600 netbooks
void xf_fitwindowtoscreen(FXint& width, FXint& height, FXint* xpos, FXint* ypos)
{
    FXRootWindow* root = FXApp::instance()->getRootWindow();
    FXint screenwidth = root->getDefaultWidth();
    FXint screenheight = root->getDefaultHeight();

    if (screenwidth > 0)
    {
        width = FXMIN(width, screenwidth);
        if (xpos)
        {
            *xpos = FXCLAMP(0, *xpos, screenwidth - width);
        }
    }
    if (screenheight > 0)
    {
        height = FXMIN(height, screenheight);
        if (ypos)
        {
            *ypos = FXCLAMP(0, *ypos, screenheight - height);
        }
    }
}


// A shown window as large as the screen is maximized so the window manager fits it to the work area
void xf_maximizeifscreensized(FXTopWindow* win)
{
    FXRootWindow* root = win->getApp()->getRootWindow();
    if (!win->isMinimized() &&
        ((win->getWidth() >= root->getDefaultWidth()) || (win->getHeight() >= root->getDefaultHeight())))
    {
        win->maximize();
    }
}


FXint xf_filesystemlocality(const FXString& filepath)
{
#if defined(linux)
    if (filepath.contains("mtp:host=")) return 0;

    struct statfs info;
    if (statfs(filepath.text(), &info) != 0) return -1;

    // Literal values: release builds use older kernel headers that lack some of these names
    switch ((unsigned long)(unsigned int)info.f_type)
    {
    case 0x6969UL:      // NFS
    case 0xFF534D42UL:  // CIFS
    case 0xFE534D42UL:  // SMB2
    case 0x517BUL:      // SMB
    case 0x73757245UL:  // Coda
    case 0x5346414FUL:  // AFS
    case 0x6B414653UL:  // kAFS
    case 0x564CUL:      // NCP
    case 0x01021997UL:  // 9P
    case 0x00C36400UL:  // Ceph
    case 0x65735546UL:  // FUSE, including GVFS and sshfs
    case 0x19830326UL:  // FhGFS/BeeGFS
    case 0x0BD00BD0UL:  // Lustre
    case 0x47504653UL:  // GPFS
        return 0;
    default:
        return 1;
    }
#else
    (void)filepath;
    return 0;
#endif
}


// Decode filename to get original again
FXString FXPath::dequote(const FXString& file)
{
    FXString result(file);

    if (0 < result.length())
    {
        int e = result.length();
        int b = 0;
        int r = 0;
        int q = 0;

        // Trim tail
        while (0 < e && Ascii::isSpace(result[e - 1]))
        {
            --e;
        }

        // Trim head
        while (b < e && Ascii::isSpace(result[b]))
        {
            ++b;
        }

        // Dequote the rest
        while (b < e)
        {
            if (result[b] == '\'')
            {
                q = !q;
                b++;
                continue;
            }
            if ((result[b] == '\\') && (result[b + 1] == '\'') && !q)
            {
                b++;
            }
            result[r++] = result[b++];
        }

        // Trunc to size
        result.trunc(r);
    }
    return result;
}


// Note : the original function from FXAccelTable is buggy!!
// Parse accelerator from string
FXHotKey xf_parseaccel(const FXString& string)
{
    FXuint code = 0, mods = 0;
    int pos = 0;

    // Parse leading space
    while (pos < string.length() && Ascii::isSpace(string[pos]))
    {
        pos++;
    }

    // Parse modifiers
    while (pos < string.length())
    {
        // Modifier
        if (comparecase(&string[pos], "ctl", 3) == 0)
        {
            mods |= CONTROLMASK;
            pos += 3;
        }
        else if (comparecase(&string[pos], "ctrl", 4) == 0)
        {
            mods |= CONTROLMASK;
            pos += 4;
        }
        else if (comparecase(&string[pos], "alt", 3) == 0)
        {
            mods |= ALTMASK;
            pos += 3;
        }
        else if (comparecase(&string[pos], "meta", 4) == 0)
        {
            mods |= METAMASK;
            pos += 4;
        }
        else if (comparecase(&string[pos], "shift", 5) == 0)
        {
            mods |= SHIFTMASK;
            pos += 5;
        }
        else
        {
            break;
        }

        // Separator
        if ((string[pos] == '+') || (string[pos] == '-') || Ascii::isSpace(string[pos]))
        {
            pos++;
        }
    }

    // Test for some special keys
    if (comparecase(&string[pos], "home", 4) == 0)
    {
        code = KEY_Home;
    }
    else if (comparecase(&string[pos], "end", 3) == 0)
    {
        code = KEY_End;
    }
    else if (comparecase(&string[pos], "pgup", 4) == 0)
    {
        code = KEY_Page_Up;
    }
    else if (comparecase(&string[pos], "pgdn", 4) == 0)
    {
        code = KEY_Page_Down;
    }
    else if (comparecase(&string[pos], "left", 4) == 0)
    {
        code = KEY_Left;
    }
    else if (comparecase(&string[pos], "right", 5) == 0)
    {
        code = KEY_Right;
    }
    else if (comparecase(&string[pos], "up", 2) == 0)
    {
        code = KEY_Up;
    }
    else if (comparecase(&string[pos], "down", 4) == 0)
    {
        code = KEY_Down;
    }
    else if (comparecase(&string[pos], "ins", 3) == 0)
    {
        code = KEY_Insert;
    }
    else if (comparecase(&string[pos], "del", 3) == 0)
    {
        code = KEY_Delete;
    }
    else if (comparecase(&string[pos], "esc", 3) == 0)
    {
        code = KEY_Escape;
    }
    else if (comparecase(&string[pos], "tab", 3) == 0)
    {
        code = KEY_Tab;
    }
    else if (comparecase(&string[pos], "return", 6) == 0)
    {
        code = KEY_Return;
    }
    else if (comparecase(&string[pos], "enter", 5) == 0)
    {
        code = KEY_Return;
    }
    else if (comparecase(&string[pos], "back", 4) == 0)
    {
        code = KEY_BackSpace;
    }
    else if (comparecase(&string[pos], "spc", 3) == 0)
    {
        code = KEY_space;
    }
    else if (comparecase(&string[pos], "space", 5) == 0)
    {
        code = KEY_space;
    }
    // Test for function keys
    else if ((Ascii::toLower(string[pos]) == 'f') && Ascii::isDigit(string[pos + 1]))
    {
        if (Ascii::isDigit(string[pos + 2]))
        {
            // !!!! Hack to fix a bug in FOX !!!!
            code = KEY_F1 + 10 * (string[pos + 1] - '0') + (string[pos + 2] - '0') - 1;
            // !!!! End of hack !!!!
        }
        else
        {
            code = KEY_F1 + string[pos + 1] - '1';
        }
    }
    // Test if hexadecimal code designator
    else if (string[pos] == '#')
    {
        code = strtoul(&string[pos + 1], NULL, 16);
    }
    // Test if its a single character accelerator
    else if (Ascii::isPrint(string[pos]))
    {
        if (mods & SHIFTMASK)
        {
            code = Ascii::toUpper(string[pos]) + KEY_space - ' ';

            // Shift with a digit or symbol sends the shifted key of the current layout (Shift-1 is
            // usually '!'), so match that key instead
            Display* dpy = FXApp::instance() ? (Display*)FXApp::instance()->getDisplay() : NULL;
            if (dpy && !Ascii::isLetter(string[pos]))
            {
                KeyCode keycode = XKeysymToKeycode(dpy, code);
                KeySym shifted = keycode ? XkbKeycodeToKeysym(dpy, keycode, 0, 1) : NoSymbol;
                if (shifted != NoSymbol)
                {
                    code = (FXuint)shifted;
                }
            }
        }
        else
        {
            code = Ascii::toLower(string[pos]) + KEY_space - ' ';
        }
    }
    return MKUINT(code, mods);
}


// In a portable bundle, give a child process the host library path, but keep the bundle
// tools (swordfish-open, ...) first on PATH, followed by the host PATH.
// Called in a forked child just before exec.
void xf_restorehostenv()
{
    const char* host_ld = getenv("SWORDFISH_HOST_LD_LIBRARY_PATH");
    if (host_ld)
    {
        if (*host_ld)
        {
            setenv("LD_LIBRARY_PATH", host_ld, 1);
        }
        else
        {
            unsetenv("LD_LIBRARY_PATH");
        }
    }

    const char* host_path = getenv("SWORDFISH_HOST_PATH");
    if (host_path && *host_path)
    {
        char exe[MAXPATHLEN];
        ssize_t len = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
        if (len > 0)
        {
            exe[len] = '\0';
            char* slash = strrchr(exe, '/');
            if (slash && slash != exe)
            {
                *slash = '\0';
                FXString path = FXString(exe) + ":" + host_path;
                setenv("PATH", path.text(), 1);
                return;
            }
        }
        setenv("PATH", host_path, 1);
    }
}


FXString xf_commandprogram(const FXString& command)
{
    FXString result;
    char quote = 0;
    FXbool escaped = false;
    for (FXint i = 0; i < command.length(); i++)
    {
        char ch = command[i];
        if (escaped)
        {
            result += ch;
            escaped = false;
        }
        else if (ch == '\\' && quote != '\'')
        {
            escaped = true;
        }
        else if (quote)
        {
            if (ch == quote)
            {
                quote = 0;
            }
            else
            {
                result += ch;
            }
        }
        else if (ch == '\'' || ch == '"')
        {
            quote = ch;
        }
        else if (Ascii::isSpace(ch))
        {
            if (!result.empty())
            {
                break;
            }
        }
        else
        {
            result += ch;
        }
    }
    return quote || escaped ? FXString::null : result;
}


// Find if the specified command exists
FXbool xf_existcommand(const FXString cmd)
{
    struct stat linfo;

    // Command file path
    FXString cmdpath = xf_commandprogram(cmd);
    if (cmdpath.empty())
    {
        return false;
    }

    // If first character is '/' then cmdpath is an absolute path
    if (cmdpath[0] == PATHSEPCHAR)
    {
        // Check if command file name exists and is not a directory
        if ((xf_stat(cmdpath.text(), &linfo) == 0) && S_ISREG(linfo.st_mode) && access(cmdpath.text(), X_OK) == 0)
        {
            return true;
        }
    }
    // If first character is '~' then cmdpath is a path relative to home directory
    else if (cmdpath[0] == '~')
    {
        // Form command absolute path
        cmdpath = FXSystem::getHomeDirectory() + cmdpath.after('~');

        // Check if command file name exists and is not a directory
        if ((xf_stat(cmdpath.text(), &linfo) == 0) && S_ISREG(linfo.st_mode) && access(cmdpath.text(), X_OK) == 0)
        {
            return true;
        }
    }
    // Simple command name or path relative to the exec path
    else
    {
        // Get exec path
        FXString execpath = FXSystem::getExecPath();
        const char* host_path = getenv("SWORDFISH_HOST_PATH");
        if (host_path && *host_path)
        {
            if (!execpath.empty())
            {
                execpath += ":";
            }
            execpath += host_path;
        }

        if (execpath != "")
        {
            // Number of delimiters
            int nbseps = execpath.contains(':');

            // Loop over path components
            for (int i = 0; i <= nbseps; i++)
            {
                // Obtain path component
                FXString path = execpath.section(':', i);

                // Form command absolute path
                path += PATHSEPSTRING + cmdpath;

                // Check if command file name exists and is not a directory
                if ((xf_stat(path.text(), &linfo) == 0) && S_ISREG(linfo.st_mode) && access(path.text(), X_OK) == 0)
                {
                    return true;
                }
            }
        }
    }

    return false;
}


// Get key binding string from user input
// Code adapted from FXAccelTable::unparseAccel() and modified to get strings like 'Ctrl-A' instead of 'ctrl+a'
FXString xf_getkeybinding(FXEvent* event)
{
    // Get modifiers and key
    int mods = event->state;
    int code = event->code;

    char buffer[64];
    FXString s;

    // Handle modifier keys
    if (mods & CONTROLMASK)
    {
        s += "Ctrl-";
    }
    if (mods & ALTMASK)
    {
        s += "Alt-";
    }
    if (mods & SHIFTMASK)
    {
        s += "Shift-";
    }
    if (mods & METAMASK)
    {
        s += "Meta-";
    }

    // Handle some special keys
    switch (code)
    {
    case KEY_Home:
        s += "Home";
        break;

    case KEY_End:
        s += "End";
        break;

    case KEY_Page_Up:
        s += "PgUp";
        break;

    case KEY_Page_Down:
        s += "PgDn";
        break;

    case KEY_Left:
        s += "Left";
        break;

    case KEY_Right:
        s += "Right";
        break;

    case KEY_Up:
        s += "Up";
        break;

    case KEY_Down:
        s += "Down";
        break;

    case KEY_Insert:
        s += "Ins";
        break;

    case KEY_Delete:
        s += "Del";
        break;

    case KEY_Escape:
        s += "Esc";
        break;

    case KEY_Tab:
        s += "Tab";
        break;

    case KEY_Return:
        s += "Return";
        break;

    case KEY_BackSpace:
        s += "Back";
        break;

    case KEY_space:
        s += "Space";
        break;

    case KEY_F1:
    case KEY_F2:
    case KEY_F3:
    case KEY_F4:
    case KEY_F5:
    case KEY_F6:
    case KEY_F7:
    case KEY_F8:
    case KEY_F9:
    case KEY_F10:
    case KEY_F11:
    case KEY_F12:
    case KEY_F13:
    case KEY_F14:
    case KEY_F15:
    case KEY_F16:
    case KEY_F17:
    case KEY_F18:
    case KEY_F19:
    case KEY_F20:
    case KEY_F21:
    case KEY_F22:
    case KEY_F23:
    case KEY_F24:
    case KEY_F25:
    case KEY_F26:
    case KEY_F27:
    case KEY_F28:
    case KEY_F29:
    case KEY_F30:
    case KEY_F31:
    case KEY_F32:
    case KEY_F33:
    case KEY_F34:
    case KEY_F35:
        snprintf(buffer, sizeof(buffer), "F%d", code - KEY_F1 + 1);
        s += buffer;
        break;

    default:
        if (Ascii::isPrint(code))
        {
            s += Ascii::toUpper(code);
        }
        else
        {
            s = ""; // Invalid case
        }
        break;
    }

    return s;
}


// Create a directory with its path, like 'mkdir -p'
// Return 0 if success or -1 if fail
// Original author : Niall O'Higgins */
// http://niallohiggins.com/2009/01/08/mkpath-mkdir-p-alike-in-c-for-unix
int xf_mkpath(const char* s, mode_t mode)
{
    char* q, * r = NULL, * path = NULL, * up = NULL;
    int rv = -1;

    if ((strcmp(s, ".") == 0) || (strcmp(s, "/") == 0))
    {
        return 0;
    }

    if ((path = strdup(s)) == NULL)
    {
        exit(EXIT_FAILURE);
    }

    if ((q = strdup(s)) == NULL)
    {
        exit(EXIT_FAILURE);
    }

    if ((r = (char*)dirname(q)) == NULL)
    {
        goto out;
    }

    if ((up = strdup(r)) == NULL)
    {
        exit(EXIT_FAILURE);
    }

    if ((xf_mkpath(up, mode) == -1) && (errno != EEXIST))
    {
        goto out;
    }

    if ((mkdir(path, mode) == 0) || (errno == EEXIST))
    {
        rv = 0;
    }

out:
    if (up != NULL)
    {
        free(up);
    }
    free(q);
    free(path);
    return rv;
}


// Obtain a unique trash files path name based on the file path name
FXString xf_create_trashpathname(FXString pathname, FXString trashfileslocation)
{
    // Initial trash files path name
    const FXString base = FXPath::name(pathname);
    FXString trashpathname = trashfileslocation + PATHSEPSTRING + base;

    // Possibly modify the trash files path name by adding a suffix like '_1', '_2', etc.,
    // if the file already exists in the trash can files directory
    for (int i = 1; ; i++)
    {
        if (xf_existfile(trashpathname))
        {
            char suffix[32];
            snprintf(suffix, sizeof(suffix), "_%d", i);
            trashpathname = trashfileslocation + PATHSEPSTRING + base + suffix;
        }
        else
        {
            break;
        }
    }

    return trashpathname;
}


// Create trashinfo file based on the pathname and the trashpathname
int xf_create_trashinfo(FXString pathname, FXString trashpathname,
                       FXString trashfileslocation, FXString trashinfolocation, const FXString& topdir)
{
    // Create trash can files if it doesn't exist
    if (!xf_existfile(trashfileslocation))
    {
        int ret = xf_mkpath(trashfileslocation.text(), 0700);
        if (ret != 0) return ret;
    }

    // Create trash can info if it doesn't exist
    if (!xf_existfile(trashinfolocation))
    {
        int ret = xf_mkpath(trashinfolocation.text(), 0700);
        if (ret != 0) return ret;
    }

    // Deletion date
    struct timeval tv;
    gettimeofday(&tv, NULL);
    FXString deldate = FXSystem::time("%FT%T", tv.tv_sec);

    // Trash info path name
    FXString trashinfopathname = trashinfolocation + PATHSEPSTRING + FXPath::name(trashpathname) + ".trashinfo";

    // Create trash info file
    FILE* fp;
    int ret;
    if ((fp = fopen(trashinfopathname.text(), "w")) != NULL)
    {
        if (fprintf(fp, "[Trash Info]\n") < 0)
        {
            fclose(fp);
            unlink(trashinfopathname.text());
            return -1;
        }
        // Drive trash cans store the path relative to the drive, so restore works wherever it gets mounted
        FXString path = pathname;
        FXString top = topdir == "/" ? topdir : topdir + "/";
        if (!topdir.empty() && pathname.left(top.length()) == top)
        {
            path = pathname.right(pathname.length() - top.length());
        }
        if (fprintf(fp, "Path=%s\n", FXURL::encode(path).text()) < 0 ||
            fprintf(fp, "DeletionDate=%s\n", deldate.text()) < 0 ||
            fflush(fp) != 0 ||
            fsync(fileno(fp)) != 0)
        {
            fclose(fp);
            unlink(trashinfopathname.text());
            return -1;
        }
        if (fclose(fp) != 0)
        {
            unlink(trashinfopathname.text());
            return -1;
        }
        ret = 0;
    }
    else
    {
        ret = -1;
    }

    return ret;
}


// Return mime type of a file
// Makes use of the Unix file command, thus this function may be slow
FXString xf_mimetype(FXString pathname)
{
    FXString cmd = "/usr/bin/file -b -i " + xf_quote(pathname);

    // In a portable bundle, run the host tool with the host libraries
    const char* host_ld = getenv("SWORDFISH_HOST_LD_LIBRARY_PATH");
    if (host_ld)
    {
        cmd = (*host_ld ? "env LD_LIBRARY_PATH=" + xf_quote(host_ld) + " " : FXString("env -u LD_LIBRARY_PATH ")) + cmd;
    }
    FILE* filecmd = popen(cmd.text(), "r");

    if (!filecmd)
    {
        perror("popen");
        exit(EXIT_FAILURE);
    }
    char text[128] = { 0 };
    FXString buf;
    while (fgets(text, sizeof(text), filecmd))
    {
        buf += text;
    }
    pclose(filecmd);

    return buf.rbefore('\n');
}


// Return 1 if the file given by its pathname is a text file, else return 0
// If the file is a valid link, then the source of the link is tested
// If the file is a broken link, return -1
int xf_istextfile(FXString pathname)
{
    FXString filepath = pathname;
    FXString str;

    // Is file a link ?
    if (xf_islink(pathname))
    {
        // Loop to find the file towards the link (or chain of links) points
        while (1)
        {
            FXString linkpath = FXPath::absolute(FXPath::directory(filepath), FXFile::symlink(filepath.text()));

            if (xf_existfile(linkpath))
            {
                if (xf_islink(linkpath))
                {
                    filepath = linkpath;
                }
                else
                {
                    // File pointed by the link
                    str = xf_mimetype(linkpath);
                    break;
                }
            }
            else
            {
                // Broken link
                return -1;
            }
        }
    }
    // Regular file
    else
    {
        str = xf_mimetype(filepath);
    }

    // Text file?
    if (strstr(str.text(), "charset=binary"))
    {
        return 0;
    }

    return 1;
}


// Quote a filename against shell substitutions
// Thanks to Glynn Clements <glynnc@users.sourceforge.net>
FXString xf_quote(FXString str)
{
    FXString result = "'";
    const char* p;

    for (p = str.text(); *p; p++)
    {
        if (*p == '\'')
        {
            result += "'\\''";
        }
        else
        {
            result += *p;
        }
    }

    result += '\'';
    return result;
}


// Test if a string is encoded in UTF-8
// "length" is the number of bytes of the string to consider
// Taken from the weechat project. Original author FlashCode <flashcode@flashtux.org>
FXbool xf_isutf8(const char* string, FXuint length)
{
    FXuint n = 0;

    while (n < length)
    {
        // UTF-8, 2 bytes, should be: 110vvvvv 10vvvvvv
        if (((FXuchar)(string[0]) & 0xE0) == 0xC0)
        {
            if (!string[1] || (((FXuchar)(string[1]) & 0xC0) != 0x80))
            {
                return false;
            }
            string += 2;
            n += 2;
        }
        // UTF-8, 3 bytes, should be: 1110vvvv 10vvvvvv 10vvvvvv
        else if (((FXuchar)(string[0]) & 0xF0) == 0xE0)
        {
            if (!string[1] || !string[2] ||
                (((FXuchar)(string[1]) & 0xC0) != 0x80) ||
                (((FXuchar)(string[2]) & 0xC0) != 0x80))
            {
                return false;
            }
            string += 3;
            n += 3;
        }
        // UTF-8, 4 bytes, should be: 11110vvv 10vvvvvv 10vvvvvv 10vvvvvv
        else if (((FXuchar)(string[0]) & 0xF8) == 0xF0)
        {
            if (!string[1] || !string[2] || !string[3] ||
                (((FXuchar)(string[1]) & 0xC0) != 0x80) ||
                (((FXuchar)(string[2]) & 0xC0) != 0x80) ||
                (((FXuchar)(string[3]) & 0xC0) != 0x80))
            {
                return false;
            }
            string += 4;
            n += 4;
        }
        // UTF-8, 1 byte, should be: 0vvvvvvv
        else if ((FXuchar)(string[0]) >= 0x80)
        {
            return false;
        }
        // Next byte
        else
        {
            string++;
            n++;
        }
    }
    return true;
}


// Safe strcpy function (Public domain, by C.B. Falconer)
// The destination string is always null terminated
// Size sz must be equal to strlen(src)+1
size_t xf_strlcpy(char* dst, const char* src, size_t sz)
{
    const char* start = src;

    if (src && sz--)
    {
        while ((*dst++ = *src))
        {
            if (sz--)
            {
                src++;
            }
            else
            {
                *(--dst) = '\0';
                break;
            }
        }
    }
    if (src)
    {
        while (*src++)
        {
            continue;
        }
        return src - start - 1;
    }
    else if (sz)
    {
        *dst = '\0';
    }
    return 0;
}


// Safe strcat function (Public domain, by C.B. Falconer)
// The destination string is always null terminated
size_t xf_strlcat(char* dst, const char* src, size_t sz)
{
    char* start = dst;

    while (*dst++)  // assumes sz >= strlen(dst)
    {
        if (sz)
        {
            sz--; // i.e. well formed string
        }
    }
    dst--;
    return dst - start + xf_strlcpy(dst, src, sz);
}


// Obtain the non recursive size of a directory
FXulong xf_dirsize(const char* path)
{
    DIR* dp;
    struct dirent* dirp;
    struct stat statbuf;
    char buf[MAXPATHLEN];
    FXulong dsize = 0;
    int ret;

    if ((dp = opendir(path)) == NULL)
    {
        return 0;
    }

    while ((dirp = readdir(dp)))
    {
        if (xf_strequal(dirp->d_name, ".") || xf_strequal(dirp->d_name, ".."))
        {
            continue;
        }

        if (xf_strequal(path, ROOTDIR))
        {
            snprintf(buf, sizeof(buf), "%s%s", path, dirp->d_name);
        }
        else
        {
            snprintf(buf, sizeof(buf), "%s/%s", path, dirp->d_name);
        }

#if defined(linux)
        // Mount points are not processed to improve performances
        if (mtdevices->find(buf))
        {
            continue;
        }
#endif

        ret = xf_lstat(buf, &statbuf);
        if (ret == 0)
        {
            if (!S_ISDIR(statbuf.st_mode))
            {
                dsize += (FXulong)statbuf.st_size;
            }
        }
    }
    if (closedir(dp) < 0)
    {
        fprintf(stderr, _("Error: Can't close folder %s\n"), path);
    }
    return dsize;
}


// Obtain the recursive size of a directory
// The number of files and the number of sub directories is also stored in the nbfiles and nbsubdirs pointers
// Caution: this only works if nbfiles and nbsubdirs are initialized to 0 in the calling function
// After that, nbfiles contains the total number of files (including the count of sub directories),
// nbsubdirs contains the number of sub directories and totalsize the total directory size
// The pipes are used to write partial results, for inter process communication
FXulong xf_pathsize(const char* path, FXuint* nbfiles, FXuint* nbsubdirs, FXulong* totalsize, int pipes[2])
{
    struct stat statbuf;
    struct dirent* dirp;
    DIR* dp;
    FXulong dsize;
    int ret;

    ret = xf_lstat(path, &statbuf);
    if (ret < 0)
    {
        return 0;
    }
    dsize = (FXulong)statbuf.st_size;
    (*totalsize) += dsize;
    (*nbfiles)++;

    // Write to pipe, if requested
    if (pipes != NULL)
    {
        char buf[256];

#if __WORDSIZE == 64
        snprintf(buf, sizeof(buf), "%lu %u %u/", *totalsize, *nbfiles, *nbsubdirs);
#else
        snprintf(buf, sizeof(buf), "%llu %u %u/", *totalsize, *nbfiles, *nbsubdirs);
#endif

        if (write(pipes[1], buf, strlen(buf)) == -1)
        {
            perror("write");
            exit(EXIT_FAILURE);
        }
        ;
    }

    // Not a directory
    if (!S_ISDIR(statbuf.st_mode))
    {
        return dsize;
    }

    // Directory
    (*nbsubdirs)++;

    if ((dp = opendir(path)) == NULL)
    {
        return 0;
    }

    while ((dirp = readdir(dp)))
    {
        if (xf_strequal(dirp->d_name, ".") || xf_strequal(dirp->d_name, ".."))
        {
            continue;
        }

        // Build each child path in a dynamically sized string so a deeply
        // nested directory can never run past a caller's fixed buffer (H-31)
        FXString child(path);
        if (child.empty() || (child.right(1) != PATHSEPSTRING))
        {
            child += PATHSEPSTRING;
        }
        child += dirp->d_name;

        // Recursive call
        dsize += xf_pathsize(child.text(), nbfiles, nbsubdirs, totalsize, pipes);
    }

    if (closedir(dp) < 0)
    {
        fprintf(stderr, _("Error: Can't close folder %s\n"), path);
    }

    return dsize;
}


// Write the file size in human readable form (bytes, kBytes, MBytes, GBytes)
// We use a decimal basis for kB, MB, GB count
FXString xf_humansize(const char* size)
{
    int flag = 0;
    char suf[64];
    char buf[128];
    FXString hsize;

    FXulong lsize = strtoull(size, NULL, 10);
    float fsize = 0.0;

    if (lsize > 1e9)
    {
        fsize = lsize / 1e9;
        xf_strlcpy(suf, _("GB"), sizeof(suf));
        flag = 1;
    }
    else if (lsize > 1e6)
    {
        fsize = lsize / 1e6;
        xf_strlcpy(suf, _("MB"), sizeof(suf));
        flag = 1;
    }
    else if (lsize > 1e3)
    {
        fsize = lsize / 1e3;
        xf_strlcpy(suf, _("kB"), sizeof(suf));
        flag = 1;
    }
    else
    {
        xf_strlcpy(suf, _("bytes"), sizeof(suf));
    }

    if (flag)
    {
        if (fsize == (int)fsize)
        {
            snprintf(buf, sizeof(buf), "%.0f %s", fsize, suf);
        }
        else
        {
            snprintf(buf, sizeof(buf), "%.1f %s", fsize, suf);
        }
    }
    else
    {
#if __WORDSIZE == 64
        snprintf(buf, sizeof(buf), "%lu %s", lsize, suf);
#else
        snprintf(buf, sizeof(buf), "%llu %s", lsize, suf);
#endif
    }

    hsize = buf;
    return hsize;
}


// Remove terminating '/' on a path string to simplify a file or directory path
// Thus '/bla/bla////' becomes '/bla/bla'
// Special case : '/' stays to '/'
FXString xf_cleanpath(const FXString path)
{
    FXString in = path, out = path;

    while (1)
    {
        if ((in[in.length() - 1] == '/') && (in.length() != 1))
        {
            out = in.trunc(in.length() - 1);
            in = out;
        }
        else
        {
            break;
        }
    }
    return out;
}


// Return the absolute path, based on the current directory path
// Remove terminating '/' on a path string to simplify a file or directory path
// Thus '/bla/bla////' becomes '/bla/bla'
// Special case : '/' stays to '/'
FXString xf_filepath(const FXString path)
{
    FXString in = path, out = path;

    while (1)
    {
        if ((in[in.length() - 1] == '/') && (in.length() != 1))
        {
            out = in.trunc(in.length() - 1);
            in = out;
        }
        else
        {
            break;
        }
    }
    FXString dir = FXSystem::getCurrentDirectory();

    // If absolute path
    if (ISPATHSEP(out[0]))
    {
        return out;
    }
    else
    {
        return dir + PATHSEPSTRING + out;
    }
}


// Return the absolute path, based on the specified directory path
// Remove terminating '/' on a path string to simplify a file or directory path
// Thus '/bla/bla////' becomes '/bla/bla'
// Special case : '/' stays to '/'
FXString xf_filepath(const FXString path, const FXString dir)
{
    FXString in = path, out = path;

    while (1)
    {
        if ((in[in.length() - 1] == '/') && (in.length() != 1))
        {
            out = in.trunc(in.length() - 1);
            in = out;
        }
        else
        {
            break;
        }
    }
    // If absolute path
    if (ISPATHSEP(out[0]))
    {
        return out;
    }
    else
    {
        return dir + PATHSEPSTRING + out;
    }
}


// Obtain real pathname (remove ../ and ./ from absolute path)
FXString xf_realpath(const FXString path)
{
    char buf[MAXPATHLEN];
    FXString ret;
    
    // Get real pathname
    char* res = realpath(path.text(), buf);
    if (res != NULL)
    {
        ret = FXString(res);
    }
   
    // An error has occurred, return original pathname
    else
    {
        ret = path;
    }
    
    return ret;
}

static FXbool pathWithinPortableData(const FXString& path, const FXString& root)
{
    return path == root || (root == "/" ? path.left(1) == "/" :
                            path.left(root.length()) == root && path[root.length()] == '/');
}

static FXbool portableCanonicalPath(const FXString& path, FXString& result)
{
    FXString probe = FXPath::absolute(path), suffix;
    char buffer[MAXPATHLEN];
    while (true)
    {
        if (realpath(probe.text(), buffer))
        {
            result = FXPath::absolute(FXString(buffer) + suffix);
            return true;
        }
        if (errno != ENOENT && errno != ENOTDIR) return false;
        struct stat info;
        if (lstat(probe.text(), &info) == 0 || (errno != ENOENT && errno != ENOTDIR)) return false;
        FXString parent = FXPath::directory(probe);
        if (parent.empty() || parent == probe) return false;
        suffix = PATHSEPSTRING + FXPath::name(probe) + suffix;
        probe = parent;
    }
}

FXString xf_resolveportablepath(const FXString& path, FXbool rebaseExisting)
{
    const char* data = getenv("SWORDFISH_PORTABLE_DATA");
    if (!data || !*data || path.empty()) return path;
    FXString root;
    if (!portableCanonicalPath(data, root)) return path;
    const FXString prefix = "@portable/";
    FXString relative;
    FXbool reference = path.left(prefix.length()) == prefix;
    if (reference)
    {
        relative = path.mid(prefix.length(), path.length());
        if (relative.empty()) return root;
    }
    else if (FXPath::isAbsolute(path) && !pathWithinPortableData(xf_realpath(path), root))
    {
        if (!rebaseExisting && xf_existfile(path)) return path;
        const char* markers[] = { "/portable-data/", ".data/" };
        for (const char* marker : markers)
        {
            FXint offset = path.rfind(marker);
            if (offset >= 0)
            {
                relative = path.mid(offset + strlen(marker), path.length());
                break;
            }
        }
        if (relative.empty() && !xf_existfile(path) &&
            (path.right(14) == "/portable-data" || path.right(14) == ".AppImage.data"))
            return root;
    }
    if (relative.empty()) return path;
    FXString candidate = FXPath::absolute(root + PATHSEPSTRING + relative);
    FXString resolved;
    if (!portableCanonicalPath(candidate, resolved) || candidate == root || !pathWithinPortableData(candidate, root) ||
        !pathWithinPortableData(resolved, root)) return path;
    if (reference || xf_existfile(resolved)) return resolved;
    return path;
}

FXString xf_portablepathreference(const FXString& path, FXbool rebaseExisting)
{
    const char* data = getenv("SWORDFISH_PORTABLE_DATA");
    if (!data || !*data || path.empty() || !FXPath::isAbsolute(path)) return path;
    FXString root, resolved;
    if (!portableCanonicalPath(data, root) ||
        !portableCanonicalPath(xf_resolveportablepath(path, rebaseExisting), resolved) ||
        !pathWithinPortableData(resolved, root)) return path;
    if (resolved == root) return "@portable/";
    FXint offset = root == "/" ? 1 : root.length() + 1;
    return "@portable/" + resolved.mid(offset, resolved.length());
}


// Return the custom-script directory for the current run mode.
FXString xf_userdatahome()
{
    const char* portabledata = getenv("SWORDFISH_PORTABLE_DATA");
    if (portabledata && *portabledata)
    {
        return portabledata;
    }

    extern FXString xdgdatahome;
    return xdgdatahome + PATHSEPSTRING "swordfish";
}

FXString xf_scriptpath()
{
    const char* portabledata = getenv("SWORDFISH_PORTABLE_DATA");
    if (portabledata && *portabledata)
    {
        return FXString(portabledata) + PATHSEPSTRING "scripts";
    }

    extern FXString xdgconfighome;
    return xdgconfighome + PATHSEPSTRING XFECONFIGPATH PATHSEPSTRING SCRIPTPATH;
}


// File holding the language chosen in Preferences (empty or missing means system default)
FXString xf_languagefile()
{
    const char* config = getenv("XDG_CONFIG_HOME");
    FXString base = (config && *config) ? FXString(config) : FXSystem::getHomeDirectory() + "/.config";
    return base + "/swordfish/language";
}


// Language code chosen in Preferences, empty for the system default
FXString xf_readlanguage()
{
    FXString language;
    FILE* fp = fopen(xf_languagefile().text(), "r");
    if (fp)
    {
        char line[128];
        if (fgets(line, sizeof(line), fp))
        {
            language = FXString(line).trim();
        }
        fclose(fp);
    }
    for (FXint i = 0; i < language.length(); i++)
    {
        if (!isalnum((unsigned char)language[i]) && language[i] != '_' && language[i] != '-')
        {
            return FXString();
        }
    }
    return language;
}


// Save the language chosen in Preferences, empty for the system default
void xf_writelanguage(const FXString& language)
{
    FXString file = xf_languagefile();
    if (language.empty())
    {
        unlink(file.text());
        return;
    }
    FXString dir = FXPath::directory(file);
    mkdir(dir.text(), 0755);
    FILE* fp = fopen(file.text(), "w");
    if (fp)
    {
        fprintf(fp, "%s\n", language.text());
        fclose(fp);
    }
}


// Folder containing the translations
FXString xf_localedir()
{
    if (getenv("SWORDFISH_PORTABLE"))
    {
        char executable[MAXPATHLEN];
        int length = readlink("/proc/self/exe", executable, MAXPATHLEN);
        if (length > 0)
        {
            return FXPath::directory(FXString(executable, length)) + "/../share/locale";
        }
        return FXString();
    }
    return LOCALEDIR;
}


void xf_bindtextdomain(const FXchar* package, const FXchar* installedir)
{
    // Apply the language chosen in Preferences
    // The app restarts through exec, so remember the original LANGUAGE to undo a previous choice
    if (!getenv("SWORDFISH_ORIG_LANGUAGE"))
    {
        const char* orig = getenv("LANGUAGE");
        setenv("SWORDFISH_ORIG_LANGUAGE", orig ? orig : "", 1);
    }
    FXString language = xf_readlanguage();
    if (language.empty())
    {
        const char* orig = getenv("SWORDFISH_ORIG_LANGUAGE");
        if (orig && *orig)
        {
            setenv("LANGUAGE", orig, 1);
        }
        else
        {
            unsetenv("LANGUAGE");
        }
    }
    else
    {
        setenv("LANGUAGE", language.text(), 1);

        // LANGUAGE is ignored by gettext when the message locale is C, so borrow any installed locale
        const char* current = setlocale(LC_MESSAGES, NULL);
        if (!current || strncmp(current, "C", 1) == 0 || strcmp(current, "POSIX") == 0)
        {
            if (!setlocale(LC_MESSAGES, "en_US.UTF-8"))
            {
                setlocale(LC_MESSAGES, "en_US.utf8");
            }
        }
    }

    if (getenv("SWORDFISH_PORTABLE"))
    {
        FXString localedir = xf_localedir();
        if (localedir.empty())
        {
            fprintf(stderr, "Cannot locate portable Swordfish translations.\n");
            return;
        }
        bindtextdomain(package, localedir.text());
        return;
    }

    bindtextdomain(package, installedir);
}


// Return the absolute path of the application executable
// Exit application if error
// Source: https://www.linuxquestions.org/questions/programming-9/c-function-to-get-application-path-335442/
FXString xf_execpath(char* path)
{
    FXString execpath;
    char abs_exe_path[MAXPATHLEN] = "";
    int ret;

#if defined(linux)
    ret = readlink("/proc/self/exe", abs_exe_path, MAXPATHLEN);
    if (ret < 0)
    {
        goto err;
    }
    
#else
    char path_save[MAXPATHLEN];
    char *p1, *p2;

    if(!(p1 = strrchr(path, '/')))
    {
        p2 = getcwd(abs_exe_path, sizeof(abs_exe_path));
    }
    else
    {
        *p1 = '\0';
        p2 = getcwd(path_save, sizeof(path_save));
        if (p2 == NULL)
        {
            goto err;
        }

        ret = chdir(path);
        if (ret < 0)
        {
            goto err;
        }

        p2 = getcwd(abs_exe_path, sizeof(abs_exe_path));
        if (p2 == NULL)
        {
            goto err;
        }
    
        ret = chdir(path_save);
        if (ret < 0)
        {
            goto err;
        }
    }
    
#endif

    execpath = abs_exe_path;
    return execpath;

err:
        fprintf(stderr, _("Error: %s\n"), strerror(errno));
        exit(EXIT_FAILURE);
}


// Obtain file path from URI specified as file:///bla/bla/bla...
// If no 'file:' prefix is found, return the input string as is
FXString xf_filefromuri(FXString uri)
{
    if (comparecase("file:", uri, 5) == 0)
    {
        if ((uri[5] == PATHSEPCHAR) && (uri[6] == PATHSEPCHAR))
        {
            return uri.mid(7, uri.length() - 7);
        }
        return uri.mid(5, uri.length() - 5);
    }

    return uri;
}


// Return URI of filename
FXString xf_filetouri(const FXString& file)
{
    // Escape the path components exactly once so that characters such as '#'
    // and '?' are not read as URI fragment or query delimiters by the
    // receiving application (H-30).
    return "file://" + xf_encodeuripath(file);
}


// Serialize a URI list for the GNOME/xfelistType clipboard format
FXString xf_clipboardlist(const FXString& uris, const FXbool cut)
{
    if (uris.empty())
    {
        return uris;
    }
    // Already carries an operation header as its first line
    if ((uris.left(5) == "copy\n") || (uris.left(4) == "cut\n"))
    {
        return uris;
    }
    return FXString(cut ? "cut\n" : "copy\n") + uris;
}


// Decode a single file URI list entry into a local path
FXString xf_uritopath(const FXString& uri)
{
    FXString value = uri;
    if (!value.empty() && (value.right(1) == "\n"))
    {
        value.trunc(value.length() - 1);
    }
    if (!value.empty() && (value.right(1) == "\r"))
    {
        value.trunc(value.length() - 1);
    }
    return FXURL::decode(FXURL::fileFromURL(value));
}


FXDragAction xf_dragaction(FXApp* app, FXint rootx, FXint rooty, FXDragAction action)
{
    if (action == DRAG_MOVE && !app->findWindowAt(rootx, rooty))
    {
        return DRAG_COPY;
    }
    return action;
}

FXDragAction xf_defaultdropaction(const FXString& uris, const FXString& directory)
{
    const FXString destinationShare = xf_gvfsmount(FXPath::simplify(directory));
    struct stat destination;
    if (xf_stat(directory.text(), &destination) != 0)
    {
        appLog(APP_LOG_ERRORS, "drop-filesystem-check-failed", directory + ": " + strerror(errno));
        return DRAG_COPY;
    }
    FXbool found = false;
    for (FXint start = 0; start < uris.length();)
    {
        FXint end = uris.find('\n', start);
        if (end < 0) end = uris.length();
        FXString uri = uris.mid(start, end - start);
        if (uri.right(1) == "\r") uri.trunc(uri.length() - 1);
        start = end + 1;
        if (uri.empty() || uri[0] == '#') continue;
        FXString path = FXURL::decode(FXURL::fileFromURL(uri));
        // GVFS presents separate shares through one FUSE filesystem and device number.
        if (!path.empty() && xf_gvfsmount(FXPath::simplify(path)) != destinationShare) return DRAG_COPY;
        struct stat source;
        if (path.empty() || xf_lstat(path.text(), &source) != 0)
        {
            appLog(APP_LOG_ERRORS, "drop-filesystem-check-failed", uri);
            return DRAG_COPY;
        }
        found = true;
        if (source.st_dev != destination.st_dev) return DRAG_COPY;
    }
    if (!found) appLog(APP_LOG_ERRORS, "drop-filesystem-check-failed", "No source files");
    return found ? DRAG_MOVE : DRAG_COPY;
}

FXDragAction xf_defaultdropaction(FXWindow* target, const FXString& directory, FXString& cachedDirectory,
                                 FXDragAction& cachedAction)
{
    if (cachedDirectory != directory)
    {
        FXuchar* data = NULL;
        FXuint length = 0;
        if (target->getDNDData(FROM_DRAGNDROP, FXWindow::urilistType, data, length))
        {
            cachedAction = xf_defaultdropaction(FXString(reinterpret_cast<char*>(data), length), directory);
            FXFREE(&data);
        }
        else
        {
            appLog(APP_LOG_ERRORS, "drop-data-read-failed", directory);
            cachedAction = DRAG_COPY;
        }
        cachedDirectory = directory;
    }
    return cachedAction;
}


// Tiny off-screen window that stays mapped on every desktop
class DragGrabWindow : public FXShell
{
public:
    DragGrabWindow(FXApp* a) : FXShell(a, 0, -10, -10, 1, 1)
    {
    }
    virtual bool doesOverrideRedirect() const
    {
        return true;
    }
};


// X releases a pointer grab when its window becomes unviewable, so move the grab
// to a window that is never hidden; FOX keeps routing events to the source widget
void xf_keepdraggrab(FXWindow* source)
{
    static DragGrabWindow* grabwin = NULL;

    if (!source || !source->id() || !source->grabbed())
    {
        return;
    }
    FXApp* app = source->getApp();
    if (!grabwin)
    {
        grabwin = new DragGrabWindow(app);
        grabwin->create();
    }
    XMapRaised((Display*)app->getDisplay(), (Window)grabwin->id());
    FXCursor* cursor = source->getDragCursor();
    XGrabPointer((Display*)app->getDisplay(), (Window)grabwin->id(), False,
                 ButtonPressMask | ButtonReleaseMask | PointerMotionMask | EnterWindowMask | LeaveWindowMask,
                 GrabModeAsync, GrabModeAsync, None, cursor ? (Cursor)cursor->id() : None, CurrentTime);
}


// Drag type offered by XDND Direct Save sources
FXDragType xf_xdsdragtype(FXApp* app)
{
    static FXDragType xdsType = 0;

    if (!xdsType)
    {
        xdsType = app->registerDragType("XdndDirectSave0");
    }
    return xdsType;
}


// Percent-encode a local path for a file:// URI
FXString xf_encodeuripath(const FXString& path)
{
    static const char hex[] = "0123456789ABCDEF";
    FXString uri;

    for (int i = 0; i < path.length(); i++)
    {
        FXuchar c = (FXuchar)path[i];
        if (Ascii::isAlphaNumeric(c) || (c == '/') || (c == '-') || (c == '_') || (c == '.') || (c == '~'))
        {
            uri.append((FXchar)c);
        }
        else
        {
            uri.append('%');
            uri.append(hex[c >> 4]);
            uri.append(hex[c & 15]);
        }
    }
    return uri;
}


// Complete an XDND Direct Save drop: ask the drag source to save its data in directory
// The source (usually an archive manager) extracts the files itself and answers when it is done
int xf_xdsdrop(FXWindow* window, const FXString& directory, FXuint time)
{
    Display* display = (Display*)window->getApp()->getDisplay();
    Atom xdsAtom = XInternAtom(display, "XdndDirectSave0", False);
    Atom selectionAtom = XInternAtom(display, "XdndSelection", False);
    Atom replyAtom = XInternAtom(display, "SWORDFISH_XDS_REPLY", False);
    Window source = XGetSelectionOwner(display, selectionAtom);

    if (source == None)
    {
        appLog(APP_LOG_ERRORS, "Direct save drop failed", "No drag source owns XdndSelection");
        return XDS_DROP_ERROR;
    }

    // Name suggested by the source
    Atom type = None;
    int format = 0;
    unsigned long nitems = 0, after = 0;
    unsigned char* prop = NULL;
    if ((XGetWindowProperty(display, source, xdsAtom, 0, 1024, False, AnyPropertyType, &type, &format, &nitems,
                            &after, &prop) != Success) || (prop == NULL) || (format != 8) || (nitems == 0))
    {
        if (prop)
        {
            XFree(prop);
        }
        appLog(APP_LOG_ERRORS, "Direct save drop failed", "Drag source did not provide a file name");
        return XDS_DROP_ERROR;
    }
    FXString name = FXPath::name(FXString((const FXchar*)prop, (FXint)nitems));
    XFree(prop);
    if (name.empty() || (name == ".") || (name == ".."))
    {
        name = "xds.txt";
    }

    // Tell the source where to save, then request the transfer
    FXString uri = "file://" + xf_encodeuripath(FXPath::absolute(directory, name));
    XChangeProperty(display, source, xdsAtom, type, 8, PropModeReplace, (const unsigned char*)uri.text(),
                    uri.length());
    XDeleteProperty(display, window->id(), replyAtom);
    XConvertSelection(display, selectionAtom, xdsAtom, replyAtom, window->id(), time ? time : CurrentTime);
    XFlush(display);

    appLog(APP_LOG_FILE_OPERATIONS, "Direct save drop requested", uri);

    // The source only answers after extracting, so allow time for large archives
    XEvent ev;
    FXuint loops = 0;
    const FXuint maxloops = 6000; // 10 minutes with 100 ms sleeps
    window->getApp()->beginWaitCursor();
    while (!XCheckTypedWindowEvent(display, window->id(), SelectionNotify, &ev))
    {
        if (++loops > maxloops)
        {
            window->getApp()->endWaitCursor();
            appLog(APP_LOG_ERRORS, "Direct save drop timed out", uri);
            return XDS_DROP_TIMEOUT;
        }
        FXThread::sleep(100000000);
    }
    window->getApp()->endWaitCursor();

    if (ev.xselection.property == None)
    {
        appLog(APP_LOG_ERRORS, "Direct save drop failed", "Drag source refused the transfer");
        return XDS_DROP_ERROR;
    }

    // "S" means success, "E" means error, "F" asks for a fallback transfer that we don't support
    FXchar answer = 0;
    prop = NULL;
    if ((XGetWindowProperty(display, window->id(), ev.xselection.property, 0, 16, True, AnyPropertyType, &type,
                            &format, &nitems, &after, &prop) == Success) && prop && (nitems > 0))
    {
        answer = (FXchar)prop[0];
    }
    if (prop)
    {
        XFree(prop);
    }

    if (answer == 'S')
    {
        appLog(APP_LOG_FILE_OPERATIONS, "Direct save drop completed", uri);
        return XDS_DROP_SUCCESS;
    }

    appLog(APP_LOG_ERRORS, "Direct save drop failed", FXString("Drag source answered: ") + (answer ? FXString(answer, 1) : FXString("nothing")));
    return (answer == 'E') ? XDS_DROP_SOURCE_ERROR : XDS_DROP_ERROR;
}


// Construct a target name by adding a suffix that tells it's a copy of the original target file name
// This suffix can be added before the file extension (if any) and between parentheses (ex: test (copy).txt)
// or at the end of the file name (ex: test.txt.copy)
FXString xf_buildcopyname(const FXString& target, const FXbool isDir, FXString& suffix, const FXuint suffix_pos)
{
    FXString copytarget;
    FXString name = FXPath::name(target);
    FXString dir = FXPath::directory(target);

    // Copy suffix is added before file name extension (if any) and between parentheses
    if (suffix_pos == 0)
    {
        FXString copystr = " (" + suffix;

        // Get file extensions
        FXString ext1 = name.rafter('.', 1);
        FXString ext2 = name.rafter('.', 2);
        FXString ext3 = ext2.before('.');
        FXString ext4 = name.before('.');

        // Case of folder or dot file names (hidden files or folders)
        if (isDir || name.before('.') == "")
        {
            int pos = name.rfind(copystr);

            // First copy
            if (pos < 0)
            {
                copytarget = dir + PATHSEPSTRING + name + copystr + ")";
            }
            // Add a number to the suffix for next copies
            else
            {
                FXString strnum = name.mid(pos + copystr.length(), name.length() - pos - copystr.length());
                FXuint num = FXUIntVal(strnum);
                num = (num == 0 ? num + 2 : num + 1);
                copytarget = dir + PATHSEPSTRING + name.left(pos) + copystr + " " + FXStringVal(num) + ")";
            }
        }
        // Case of compressed tar archive names
        else if (ext3.lower() == "tar")
        {
            FXString basename = name.rbefore('.', 2);
            int pos = basename.rfind(copystr);

            if (pos < 0)
            {
                copytarget = dir + PATHSEPSTRING + basename + copystr + ")." + ext2;
            }
            else
            {
                // Add a number if it's not the first copy
                FXString strnum = name.mid(pos + copystr.length(),
                                           name.length() - pos - copystr.length() - ext2.length() - 1);
                FXuint num = FXUIntVal(strnum);
                num = (num == 0 ? num + 2 : num + 1);

                copytarget = dir + PATHSEPSTRING + name.left(pos) + copystr + " " + FXStringVal(num) + ")." + ext2;
            }
        }
        // Other cases
        else
        {
            // File name has no extension
            if (ext1 == name)
            {
                int pos = name.rfind(copystr);

                // First copy
                if (pos < 0)
                {
                    copytarget = dir + PATHSEPSTRING + name + copystr + ")";
                }
                // Add a number to the suffix for next copies
                else
                {
                    FXString strnum = name.mid(pos + copystr.length(), name.length() - pos - copystr.length());
                    FXuint num = FXUIntVal(strnum);
                    num = (num == 0 ? num + 2 : num + 1);
                    copytarget = dir + PATHSEPSTRING + name.left(pos) + copystr + " " + FXStringVal(num) + ")";
                }
            }
            // File name has an extension
            else
            {
                FXString basename = name.rbefore('.', 1);
                int pos = basename.rfind(copystr);

                // First copy
                if (pos < 0)
                {
                    copytarget = dir + PATHSEPSTRING + basename + copystr + ")." + ext1;
                }
                // Add a number to the suffix for next copies
                else
                {
                    FXString strnum = name.mid(pos + copystr.length(),
                                               name.length() - pos - copystr.length() - ext1.length() - 1);
                    FXuint num = FXUIntVal(strnum);
                    num = (num == 0 ? 2 : num + 1);
                    copytarget = dir + PATHSEPSTRING + name.left(pos) + copystr + " " + FXStringVal(num) + ")." + ext1;
                }
            }
        }
    }
    // Copy suffix is added at the end of the file name
    else
    {
        FXString copystr = "." + suffix;

        int pos = name.rfind(copystr);

        // First copy
        if (pos < 0)
        {
            copytarget = dir + PATHSEPSTRING + name + copystr;
        }
        // Add a number to the suffix for next copies
        else
        {
            FXString strnum = name.mid(pos + copystr.length(), name.length());
            FXuint num = FXUIntVal(strnum);
            num = (num == 0 ? 2 : num + 1);
            copytarget = dir + PATHSEPSTRING + name.left(pos) + copystr + FXStringVal(num);
        }
    }

    // Recursive call to avoid existing file names
    if (xf_existfile(copytarget))
    {
        copytarget = xf_buildcopyname(copytarget, isDir, suffix, suffix_pos);
    }

    return copytarget;
}


// Convert the deletion date to the number of seconds since the epoch
// The string representing the deletion date must be in the format YYYY-MM-DDThh:mm:ss
FXlong xf_deltime(FXString delstr)
{
    if (delstr.length() < 19)
    {
        return 0;
    }

    // Decompose the date into year, month, day, hour, minutes and seconds
    FXString year = delstr.mid(0, 4);
    FXString mon = delstr.mid(5, 2);
    FXString mday = delstr.mid(8, 2);
    FXString hour = delstr.mid(11, 2);
    FXString min = delstr.mid(14, 2);
    FXString sec = delstr.mid(17, 2);

    // Convert date using mktime()
    tm tmval;
    memset(&tmval, 0, sizeof(tmval));

    tmval.tm_sec = atoi(sec.text());
    tmval.tm_min = atoi(min.text());
    tmval.tm_hour = atoi(hour.text());
    tmval.tm_mday = atoi(mday.text());
    tmval.tm_mon = atoi(mon.text()) - 1;
    tmval.tm_year = atoi(year.text()) - 1900;
    tmval.tm_isdst = -1;
    FXlong t = (FXlong)mktime(&tmval);

    // If conversion failed, return 0
    if (t < 0)
    {
        t = 0;
    }

    return t;
}


// Test if a directory is empty
// Return -1 if not a directory, 1 if empty and 0 if not empty
int xf_isemptydir(const FXString directory)
{
    int ret = -1;
    DIR* dir;
    struct dirent* entry = NULL;
    int n = 0;

    if ((dir = opendir(directory.text())) != NULL)
    {
        // Skip . and .. and read the third entry
        while (n < 3)
        {
            entry = readdir(dir);
            n++;
        }
        if (entry == NULL)
        {
            ret = 1;
        }
        else
        {
            ret = 0;
        }
    }
    if (dir)
    {
        closedir(dir);
    }
    return ret;
}


// Test if a directory has sub-directories
// Return -1 if not a directory, 1 if has sub-directories, 0 if does not have
int xf_hassubdirs(const FXString directory)
{
    int ret = -1;
    DIR* dir;
    struct dirent* entry;

    if ((dir = opendir(directory.text())) != NULL)
    {
        ret = 0;

        // Process directory entries
        while (1)
        {
            entry = readdir(dir);

            // No more entries
            if (entry == NULL)
            {
                break;
            }
            // Entry is . or ..
            else if ((strcmp(entry->d_name, ".") == 0) || (strcmp(entry->d_name, "..") == 0))
            {
                continue;
            }
            // Regular entry
            // We don't use dirent.d_type anymore because of portability issues
            // (e.g. reiserfs don't know dirent.d_type)
            else
            {
                // Stat entry
                struct stat entrystat;
                FXString entrypath = directory + PATHSEPSTRING + entry->d_name;
                if (xf_stat(entrypath.text(), &entrystat) != 0)
                {
                    continue;
                }

                // If directory
                if (S_ISDIR(entrystat.st_mode))
                {
                    ret = 1;
                    break;
                }
            }
        }
    }
    if (dir)
    {
        closedir(dir);
    }
    return ret;
}


// Check if file or directory exists
FXbool xf_existfile(const FXString& file)
{
    struct stat linfo;

    return !file.empty() && (xf_lstat(file.text(), &linfo) == 0);
}


// Create a new empty file exclusively with 0666 filtered by the process umask.
// A name that already exists is never opened or truncated: errcode is EEXIST.
// The mode set by the kernel belongs to the created file itself, so no later
// permission change by pathname is needed (H-16).
FXbool xf_createnewfile(const FXString& path, int& errcode)
{
    errcode = 0;
    if (path.empty())
    {
        return false;
    }
    int fd = ::open(path.text(), O_RDWR | O_CREAT | O_EXCL, 0666);
    if (fd < 0)
    {
        errcode = errno ? errno : EIO;
        return false;
    }
    if (::close(fd) != 0)
    {
        errcode = errno ? errno : EIO;
        return false;
    }
    return true;
}


// Check if the file represents a directory
FXbool xf_isdirectory(const FXString& file)
{
    struct stat info;

    return !file.empty() && (xf_stat(file.text(), &info) == 0) && S_ISDIR(info.st_mode);
}


// Check if file represents a file
FXbool xf_isfile(const FXString& file)
{
    struct stat info;

    return !file.empty() && (xf_stat(file.text(), &info) == 0) && S_ISREG(info.st_mode);
}


// Check if current user is member of gid
// (thanks to Armin Buehler <abuehler@users.sourceforge.net>)
FXbool xf_isgroupmember(gid_t gid)
{
    static int ngroups = 0;
    static gid_t* gids = NULL;
    int i;
    int ret;

    // First call : initialization of the number of supplementary groups and the group list
    if (ngroups == 0)
    {
        ngroups = getgroups(0, gids);

        if (ngroups < 0)
        {
            goto err;
        }
        else
        {
            gids = new gid_t[ngroups];
            ret = getgroups(ngroups, gids);
            if (ret < 0)
            {
                goto err;
            }
        }
    }
    if (ngroups == 0)
    {
        return false;
    }

    // Check if the group id is contained within the group list
    i = ngroups;
    while (i--)
    {
        if (gid == gids[i])
        {
            return true;
        }
    }

err:
    int errcode = errno;
    if (errcode)
    {
        fprintf(stderr, _("Error: Can't read group list: %s"), strerror(errcode));
    }
    else
    {
        fprintf(stderr, _("Error: Can't read group list"));
    }

    return false;
}


// Check if the file or the link referred file is readable AND executable
// Function used to test if we can enter a directory
// Uses the access() system function
FXbool xf_isreadexecutable(const FXString& file)
{
    struct stat info;

    // File exists and can be stated
    if (!file.empty() && (xf_stat(file.text(), &info) == 0))
    {
        int ret = access(file.text(), R_OK | X_OK);
        if (ret == 0)
        {
            return true;
        }
        else
        {
            return false;
        }
    }
    // File doesn't exist
    else
    {
        return false;
    }
}


// Check if file is readable
FXbool xf_isreadable(const FXString& file)
{
    struct stat info;

    // File exists and can be stated
    if (!file.empty() && (xf_stat(file.text(), &info) == 0))
    {
        int ret = access(file.text(), R_OK);
        if (ret == 0)
        {
            return true;
        }
        else
        {
            return false;
        }
    }
    // File doesn't exist
    else
    {
        return false;
    }
}


// Check if file is writable
FXbool xf_iswritable(const FXString& file)
{
    struct stat info;

    // File exists and can be stated
    if (!file.empty() && (xf_stat(file.text(), &info) == 0))
    {
        int ret = access(file.text(), W_OK);
        if (ret == 0)
        {
            return true;
        }
        else
        {
            return false;
        }
    }
    // File doesn't exist
    else
    {
        return false;
    }
}


// Check if file represents a link
FXbool xf_islink(const FXString& file)
{
    struct stat linfo;

    return !file.empty() && (xf_lstat(file.text(), &linfo) == 0) && S_ISLNK(linfo.st_mode);
}


// Get file info (file or link referred file)
FXbool xf_info(const FXString& file, struct stat& inf)
{
    return !file.empty() && (xf_stat(file.text(), &inf) == 0);
}


// Return permissions string
// (the FOX function FXSystem::modeString() seems to use another format for the mode field)
FXString xf_permissions(FXuint mode)
{
    char result[11];

    result[0] =
        S_ISLNK(mode) ? 'l' : S_ISREG(mode) ? '-' : S_ISDIR(mode) ? 'd' : S_ISCHR(mode) ? 'c' : S_ISBLK(mode) ? 'b' :
        S_ISFIFO(mode) ? 'p' : S_ISSOCK(mode) ? 's' : '?';
    result[1] = (mode & S_IRUSR) ? 'r' : '-';
    result[2] = (mode & S_IWUSR) ? 'w' : '-';
    result[3] = (mode & S_ISUID) ? 's' : (mode & S_IXUSR) ? 'x' : '-';
    result[4] = (mode & S_IRGRP) ? 'r' : '-';
    result[5] = (mode & S_IWGRP) ? 'w' : '-';
    result[6] = (mode & S_ISGID) ? 's' : (mode & S_IXGRP) ? 'x' : '-';
    result[7] = (mode & S_IROTH) ? 'r' : '-';
    result[8] = (mode & S_IWOTH) ? 'w' : '-';
    result[9] = (mode & S_ISVTX) ? 't' : (mode & S_IXOTH) ? 'x' : '-';
    result[10] = 0;
    return result;
}


// Read symbolic link
FXString xf_readlink(const FXString& file)
{
    char lnk[MAXPATHLEN + 1];
    int len = readlink(file.text(), lnk, MAXPATHLEN);

    if (0 <= len)
    {
        return FXString(lnk, len);
    }
    else
    {
        return FXString::null;
    }
}


// Return true if files are identical
// Compare file names and inodes for case insensitive filesystems
FXbool xf_isidentical(const FXString& file1, const FXString& file2)
{
    if (file1 != file2)
    {
        struct stat linfo1, linfo2;
        return !::xf_lstat(file1.text(), &linfo1) && !::xf_lstat(file2.text(),
                           &linfo2) && linfo1.st_ino == linfo2.st_ino &&
                           linfo1.st_dev == linfo2.st_dev;
    }
    return true;
}


// Start or stop wait cursor (start if type is BEGIN_CURSOR, stop if type is END_CURSOR)
// Do nothing if type is QUERY_CURSOR or anything different from BEGIN_CURSOR and END_CURSOR)
// Return wait cursor count (0 means wait cursor is not set)
int xf_setwaitcursor(FXApp* app, FXuint type)
{
    static int waitcount = 0;

    // Begin wait cursor
    if (type == BEGIN_CURSOR)
    {
        app->beginWaitCursor();
        waitcount++;
    }
    // End wait cursor
    else if (type == END_CURSOR)
    {
        app->endWaitCursor();
        if (waitcount >= 1)
        {
            waitcount--;
        }
        else
        {
            waitcount = 0;
        }
    }
    // Other cases : do nothing
    else
    {
    }

    return waitcount;
}


FXString xf_terminalprogram(FXApp* app)
{
    FXString terminal = app->reg().readStringEntry("PROGS", "xterm", "");
    if (!terminal.empty())
    {
        return terminal;
    }
    if (xf_existcommand("xdg-terminal-exec"))
    {
        return "xdg-terminal-exec";
    }
    const char* desktop = getenv("XDG_CURRENT_DESKTOP");
    if (desktop && FXString(desktop).lower().find("xfce") >= 0 && xf_existcommand("exo-open"))
    {
        return "exo-open --launch TerminalEmulator";
    }
    if (xf_existcommand("x-terminal-emulator"))
    {
        return "x-terminal-emulator";
    }
    return FXString::null;
}

FXString xf_hostcommand(const FXString& command)
{
    FXString environment = "env";
    const char* portable_names[] = {
        "SWORDFISH_PORTABLE", "SWORDFISH_PORTABLE_DATA", "SWORDFISH_PORTABLE_RESTART_FD",
        "SWORDFISH_PREVIEW_PIXBUF_MODULEDIR", "SWORDFISH_PREVIEW_PIXBUF_MODULE_FILE",
        "SWORDFISH_PREVIEW_DATA_DIRS", "SWORDFISH_HOST_PATH", "SWORDFISH_HOST_LD_LIBRARY_PATH",
        "SWORDFISH_HOST_XDG_CONFIG_HOME", "SWORDFISH_HOST_XDG_DATA_HOME",
        "SWORDFISH_HOST_XDG_CACHE_HOME", "SWORDFISH_HOST_XDG_STATE_HOME",
        "SWORDFISH_HOST_XDG_CONFIG_DIRS", "SWORDFISH_HOST_XDG_DATA_DIRS",
        "SWORDFISH_HOST_GIO_MODULE_DIR"
    };
    if (getenv("SWORDFISH_PORTABLE"))
    {
        for (FXuint i = 0; i < sizeof(portable_names) / sizeof(portable_names[0]); i++)
        {
            environment += FXString(" -u ") + portable_names[i];
        }
    }
    const char* names[] = {"PATH", "LD_LIBRARY_PATH", "XDG_CONFIG_HOME", "XDG_DATA_HOME",
                          "XDG_CACHE_HOME", "XDG_STATE_HOME", "XDG_CONFIG_DIRS",
                          "XDG_DATA_DIRS", "GIO_MODULE_DIR"};
    for (FXuint i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        FXString host = FXString("SWORDFISH_HOST_") + names[i];
        const char* value = getenv(host.text());
        if (value && !*value)
        {
            environment += FXString(" -u ") + names[i];
        }
    }
    for (FXuint i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        FXString host = FXString("SWORDFISH_HOST_") + names[i];
        const char* value = getenv(host.text());
        if (value && *value)
        {
            environment += FXString(" ") + names[i] + "=" + xf_quote(value);
        }
    }
    return environment + " " + command;
}

class MissingAssociationDialog : public FXDialogBox
{
public:
    MissingAssociationDialog(FXWindow* owner, const FXString& message) :
        FXDialogBox(owner, _("No application configured"), DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE)
    {
        FXVerticalFrame* frame = new FXVerticalFrame(this, LAYOUT_FILL_X | LAYOUT_FILL_Y);
        new FXLabel(frame, message, NULL, JUSTIFY_LEFT);
        FXHorizontalFrame* buttons = new DialogButtonBox(frame, LAYOUT_FILL_X | PACK_UNIFORM_WIDTH);
        new FXButton(buttons, _("&Open With..."), NULL, this, 1, BUTTON_NORMAL | LAYOUT_RIGHT);
        new FXButton(buttons, _("&Settings"), NULL, this, 2, BUTTON_NORMAL | LAYOUT_RIGHT);
        FXButton* cancel = new FXButton(buttons, _("&Cancel"), NULL, this, 3,
                                        BUTTON_NORMAL | BUTTON_INITIAL | BUTTON_DEFAULT | LAYOUT_RIGHT);
        cancel->setFocus();
        xf_scrollabledialog(this);
        xf_dialogcolors(this);
    }
    long handle(FXObject* sender, FXSelector selector, void* ptr)
    {
        if (FXSELTYPE(selector) == SEL_COMMAND && FXSELID(selector) >= 1 && FXSELID(selector) <= 3)
        {
            getApp()->stopModal(this, FXSELID(selector));
            hide();
            return 1;
        }
        return FXDialogBox::handle(sender, selector, ptr);
    }
};

FXbool xf_hostcommandoutput(const FXString& command, FXString& output)
{
    output.clear();
    FXString query = xf_hostcommand(command) + " 2>&1";
    FILE* pipe = popen(query.text(), "r");
    if (!pipe)
    {
        output = strerror(errno);
        return false;
    }
    char buffer[1024];
    while (fgets(buffer, sizeof(buffer), pipe))
    {
        output += buffer;
    }
    int status = pclose(pipe);
    output.trim();
    return status >= 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

// Device (first mtab field) mounted exactly at dir, or empty
FXString xf_mountsource(const FXString& dir)
{
    FXString source;
#if defined(linux)
    FILE* mtab = setmntent(MTAB_PATH, "r");
    if (mtab)
    {
        struct mntent* mnt;
        while ((mnt = getmntent(mtab)))
        {
            if (dir == mnt->mnt_dir)
            {
                source = mnt->mnt_fsname;
            }
        }
        endmntent(mtab);
    }
#endif
    return source;
}

// Never disconnect root, Home, or a filesystem containing Home.
FXbool xf_protectedmount(const FXString& path)
{
    if (path.empty()) return true;
    FXString root = FXPath::simplify(path);
    FXString home = FXPath::simplify(FXSystem::getHomeDirectory());
    return root == ROOTDIR || root == home || home.left(root.length() + 1) == root + "/";
}

// Longest non-system, non-root mount containing a path.
FXString xf_mountroot(const FXString& path)
{
    FXString best;
#if defined(linux)
    FILE* mtab = setmntent(MTAB_PATH, "r");
    if (mtab)
    {
        struct mntent* mnt;
        while ((mnt = getmntent(mtab)))
        {
            FXString dir = mnt->mnt_dir;
            if (dir == ROOTDIR || !xf_keepmount(dir, mnt->mnt_fsname)) continue;
            if ((path == dir || path.left(dir.length() + 1) == dir + "/") && dir.length() > best.length())
                best = dir;
        }
        endmntent(mtab);
    }
#endif
    return best;
}

// First mount point of a block device, or empty
FXString xf_mountpointof(const FXString& device)
{
    FXString mountpoint;
#if defined(linux)
    FILE* mtab = setmntent(MTAB_PATH, "r");
    if (mtab)
    {
        struct mntent* mnt;
        while ((mnt = getmntent(mtab)))
        {
            if (device == mnt->mnt_fsname)
            {
                mountpoint = mnt->mnt_dir;
                break;
            }
        }
        endmntent(mtab);
    }
#endif
    return mountpoint;
}

// Root of the desktop (udisks) mount containing path, or empty.
// These are the drives a file manager mounts, unmounts and ejects itself.
FXString xf_removablemount(const FXString& path)
{
#if defined(linux)
    FXString best;
    FILE* mtab = setmntent(MTAB_PATH, "r");
    if (mtab)
    {
        struct mntent* mnt;
        while ((mnt = getmntent(mtab)))
        {
            FXString dir = mnt->mnt_dir;
            if ((dir.left(7) != "/media/" && dir.left(11) != "/run/media/") ||
                strncmp(mnt->mnt_fsname, "/dev/", 5) != 0)
            {
                continue;
            }
            if ((path == dir || path.left(dir.length() + 1) == dir + "/") && dir.length() > best.length())
            {
                best = dir;
            }
        }
        endmntent(mtab);
    }
    return best;
#else
    return FXString::null;
#endif
}

// Decode the \xNN escapes used by lsblk --pairs
static FXString lsblkvalue(const FXString& line, const FXString& key)
{
    FXString pattern = key + "=\"";
    FXint pos = line.find(pattern);
    while (pos > 0 && line[pos - 1] != ' ')
    {
        pos = line.find(pattern, pos + 1);
    }
    if (pos < 0)
    {
        return FXString::null;
    }
    FXString value;
    for (FXint i = pos + pattern.length(); i < line.length() && line[i] != '"'; i++)
    {
        if (line[i] == '\\' && i + 3 < line.length() && line[i + 1] == 'x')
        {
            value.append((FXchar)strtol(line.mid(i + 2, 2).text(), NULL, 16));
            i += 3;
        }
        else
        {
            value.append(line[i]);
        }
    }
    return value;
}

#if defined(linux)
// Don't treat a failed inventory query as an internal disk.
static FXbool xf_devicehotplugstatus(const FXString& device, FXbool& hotplug)
{
    static FXString lastdevice;
    static FXbool lastresult = false;
    static FXlong lasttime = 0;
    FXlong now = FXThread::time();
    if (device == lastdevice && now - lasttime < 5000000000LL)
    {
        hotplug = lastresult;
        return true;
    }
    FXString output;
    FXbool ok = xf_hostcommandoutput("timeout -k 1 5 lsblk -n -d -o HOTPLUG " + xf_quote(device) + " </dev/null",
                                     output);
    FXString value = output.trim();
    if (!ok || (value != "0" && value != "1"))
    {
        appLog(APP_LOG_ERRORS, "device-hotplug-check-failed", device + ": " +
               (value.empty() ? FXString("No hotplug status returned") : value));
        return false;
    }
    hotplug = lastresult = value == "1";
    lastdevice = device;
    lasttime = now;
    return true;
}
#endif

// True for USB and other plug-in drives (internal disks must never be powered off).
FXbool xf_hotplugdevice(const FXString& device)
{
#if defined(linux)
    FXbool hotplug;
    return device.left(5) == "/dev/" && xf_devicehotplugstatus(device, hotplug) && hotplug;
#else
    return false;
#endif
}


// Unmounted block devices as "path\tlabel\thotplug\tfstype".
// Keep unknown types for volumes already seen mounted (unprivileged lsblk may omit FSTYPE).
FXbool xf_unmountedvolumes(vector_FXString& volumes)
{
    volumes.clear();
#if defined(linux)
    FXString output;
    if (!xf_hostcommandoutput("timeout -k 1 5 lsblk -P -n -o PATH,LABEL,FSTYPE,MOUNTPOINT,HOTPLUG,TYPE </dev/null",
                              output))
    {
        appLog(APP_LOG_ERRORS, "device-inventory-failed", output);
        return false;
    }
    for (FXint n = 0; n < output.contains('\n') + 1; n++)
    {
        FXString line = output.section('\n', n);
        FXString path = lsblkvalue(line, "PATH");
        FXString fstype = lsblkvalue(line, "FSTYPE");
        FXString type = lsblkvalue(line, "TYPE");
        if (path.left(5) != "/dev/" || fstype == "swap" || fstype.right(7) == "_member" ||
            fstype == "crypto_LUKS" || !lsblkvalue(line, "MOUNTPOINT").empty() ||
            (type != "part" && type != "disk" && type != "rom"))
        {
            continue;
        }
        volumes.push_back(path + "\t" + lsblkvalue(line, "LABEL") + "\t" + lsblkvalue(line, "HOTPLUG") + "\t" + fstype);
    }
    return true;
#else
    return false;
#endif
}

FXbool xf_filemimetype(FXWindow* owner, const FXString& pathname, FXString& mimetype)
{
    mimetype.clear();
    if (!xf_hostcommandoutput("xdg-mime query filetype " + xf_quote(pathname), mimetype) ||
        mimetype.empty() || mimetype.find('\n') >= 0 || mimetype.find('/') < 0)
    {
        appLog(APP_LOG_ERRORS, "mime-query-failed", pathname + ": " + mimetype);
        MessageBox::error(owner, BOX_OK, _("Unable to determine file type"),
                          _("Could not query the system file type for %s.\n\n%s"),
                          pathname.text(), mimetype.text());
        return false;
    }
    return true;
}

FXuint xf_missingassociation(FXWindow* owner, const FXString& pathname)
{
    if (!xf_existcommand("xdg-mime"))
    {
        appLog(APP_LOG_ERRORS, "association-query-unavailable", pathname);
        MessageBox::warning(owner, BOX_OK, _("Warning"),
                            _("Cannot read system file associations. Please install xdg-utils or use Open With."));
        return 3;
    }
    FXString type;
    if (!xf_hostcommandoutput("xdg-mime query filetype " + xf_quote(pathname), type) ||
        type.empty() || type.find('/') <= 0 || type.find('\n') >= 0)
    {
        appLog(APP_LOG_ERRORS, "association-query-failed", FXString("file=\"") + pathname + "\" error=\"" + type + "\"");
        MessageBox::warning(owner, BOX_OK, _("Warning"), _("Cannot determine the file type:\n%s\n\nUse Open With to choose an application."),
                            type.text());
        return 3;
    }
    FXString desktop;
    if (!xf_hostcommandoutput("xdg-mime query default " + xf_quote(type), desktop))
    {
        appLog(APP_LOG_ERRORS, "association-query-failed", desktop);
        MessageBox::warning(owner, BOX_OK, _("Warning"), _("Cannot read the system's default application:\n%s"), desktop.text());
        return 3;
    }
    if (!desktop.empty() && desktop.find('\n') < 0 && desktop.right(8) == ".desktop")
    {
        return 0;
    }
    appLog(APP_LOG_ERRORS, "association-not-configured", FXString("file=\"") + pathname + "\" type=\"" + type + "\"");
    FXString extension = FileDict::associationExtension(pathname);
    FXString message;
    if (extension.empty())
    {
        message = _("No application is configured for this file.\nUse Open With to choose an application, or configure one in Settings.");
    }
    else
    {
        message.format(_("No application is configured for .%s files.\nUse Open With to choose an application, or configure one in Settings."),
                       extension.text());
    }
    MissingAssociationDialog dialog(owner, message);
    FXuint answer = dialog.execute(PLACEMENT_OWNER);
    return answer ? answer : 3;
}


FXString xf_terminalcommand(const FXString& terminal, const FXString& directory, const FXString& command)
{
    FXString result = terminal;
    FXString program = FXPath::name(xf_commandprogram(terminal));
    FXbool desktopLauncher = program == "xdg-terminal-exec" || program == "exo-open";
    if (desktopLauncher)
    {
        result = xf_hostcommand(result);
    }
    if (program == "xfce4-terminal" || program == "exo-open" ||
        program == "gnome-terminal" || program == "mate-terminal")
    {
        result += " --working-directory=" + xf_quote(directory);
    }
    else if (program == "xdg-terminal-exec")
    {
        result += " --dir=" + xf_quote(directory);
    }
    if (!command.empty())
    {
        if (program == "exo-open")
        {
            result += " " + xf_quote("/bin/sh -c " + xf_quote(command));
        }
        else
        {
            if (program == "xfce4-terminal")
            {
                result += " -x";
            }
            else if (program == "xdg-terminal-exec" || program == "gnome-terminal" ||
                     program == "mate-terminal" || program == "tilix")
            {
                result += " --";
            }
            else
            {
                result += " -e";
            }
            result += " /bin/sh -c " + xf_quote("cd " + xf_quote(directory) + " && " + command);
        }
    }
    return result;
}


// Command line for a second Swordfish window on a folder, built for /bin/sh with
// each argument quoted exactly once (H-25).
FXString xf_newwindowcommand(const FXString& program, const FXString& directory, const FXString& bookmark)
{
    FXString command = xf_quote(program);
    if (!bookmark.empty())
    {
        command += " --bookmark " + xf_quote(bookmark);
    }
    return command + " " + xf_quote(directory);
}


// Run a command in an internal st terminal
// Return 0 if success, -1 else
// N.B.: zombie process should be dealt with in the main application class
int xf_runst(FXString cmd)
{
    FXString str1, str2;
    int nbargs, i, j;

    // First pass to find the number of commmand arguments
    nbargs = 0;
    i = 0;
    j = 1;
    while (1)
    {
        str1 = cmd.section(' ', i);
        if (str1[0] == '\'') // If a ' is found, ignore the spaces till the next '
        {
            str2 = cmd.section('\'', j);
            j += 2;
            i += str2.contains(' ');
            nbargs++;
        }
        else
        {
            nbargs++;
        }

        if (xf_strequal(str1.text(), ""))
        {
            break;
        }

        i++;
    }
    nbargs--;

    // Second pass to allocate the argument strings
    char** args = (char**)malloc((nbargs + 1) * sizeof(char*));
    nbargs = 0;
    i = 0;
    j = 1;
    while (1)
    {
        str1 = cmd.section(' ', i);
        if (str1[0] == '\'')
        {
            str2 = cmd.section('\'', j);
            j += 2;
            i += str2.contains(' ');
            args[nbargs] = (char*)malloc(str2.length() + 1);
            xf_strlcpy(args[nbargs], str2.text(), str2.length() + 1);
            nbargs++;
        }
        else
        {
            args[nbargs] = (char*)malloc(str1.length() + 1);
            xf_strlcpy(args[nbargs], str1.text(), str1.length() + 1);
            nbargs++;
        }

        if (xf_strequal(str1.text(), ""))
        {
            break;
        }

        i++;
    }
    nbargs--;
    args[nbargs] = NULL;

    // Launch the command in an internal st terminal
    int res;
    static pid_t childpid = 0;
    childpid = fork();

    // Fork succeeded
    if (childpid >= 0)
    {
        if (childpid == 0) // Child
        {
            xf_restorehostenv();
            st(nbargs, args);
            // _exit, not exit: this child must not run the application exit handlers,
            // which would delete the parent live archive cache (M-201).
            _exit(EXIT_SUCCESS);
        }
        else // Parent
        {
            // Non blocking wait for child
            if (waitpid(childpid, NULL, WNOHANG) < 0)
            {
                res = -1;
            }
            else
            {
                res = 0;
            }
        }
    }
    // Fork failed
    else
    {
        fprintf(stderr, _("Error: Fork failed: %s\n"), strerror(errno));
        res = -1;
    }

    // Free allocated strings
    for (int i = 0; i < nbargs; i++)
    {
        free(args[i]);
    }
    free(args);

    return res;
}


// Get the output of a Unix command
// Return the command output or the error message if any
FXString xf_gvfsmount(const FXString& path)
{
#if defined(linux)
    FXString base = "/run/user/" + FXStringVal(getuid()) + "/gvfs/";
    if (path.left(base.length()) == base)
    {
        FXString name = path.mid(base.length(), path.length()).before('/');
        if (!name.empty()) return base + name;
    }
#endif
    return FXString::null;
}


FXString xf_gvfsmounturi(const FXString& path)
{
    FXString root = xf_gvfsmount(path);
    if (root.empty()) return FXString::null;
    FXString name = FXPath::name(root);
    FXString type = name.before(':');
    FXString server, share, user, domain, port;
    FXString attributes = name.after(':');
    while (!attributes.empty())
    {
        FXString field = attributes.before(',');
        FXString key = field.before('=');
        FXString value = field.after('=');
        if (key == "server" || key == "host") server = value;
        else if (key == "share") share = value;
        else if (key == "user") user = value;
        else if (key == "domain") domain = value;
        else if (key == "port") port = value;
        if (attributes.find(',') < 0) break;
        attributes = attributes.after(',');
    }
    if (type == "smb-share" && !server.empty() && !share.empty())
    {
        FXString login;
        if (!user.empty()) login = (domain.empty() ? FXString::null : domain + ";") + user + "@";
        return "smb://" + login + server + "/" + share + "/";
    }
    if ((type == "sftp" || type == "ftp") && !server.empty())
    {
        return type + "://" + (user.empty() ? FXString::null : user + "@") + server +
               (port.empty() ? FXString::null : ":" + port) + "/";
    }
    if (type == "mtp" && !attributes.empty()) return "mtp://" + attributes.after('=') + "/";
    if (type == "afc" && !server.empty())
        return "afc://" + server + (port.empty() ? FXString::null : ":" + port) + "/";
    return FXString::null;
}


FXString xf_getcommandoutput(FXString cmd)
{
    FXString data;
    FILE* stream;

    const int max_buffer = 1024;
    char buffer[max_buffer];

    cmd += " 2>&1";

    stream = popen(cmd.text(), "r");
    if (stream)
    {
        while (!feof(stream))
        {
            if (fgets(buffer, max_buffer, stream) != NULL)
            {
                data += buffer;
            }
        }
        pclose(stream);
    }
    return data;
}


// The environment a shell child gets from xf_hostcommand(), as an argument list for
// env(1): a host tool must not receive the bundle's own SWORDFISH_* or XDG_* settings,
// and the host values recorded by the launcher must win (H-27).
static vector_FXString xf_hostenvironment()
{
    vector_FXString environment;
    environment.push_back("env");
    const char* portable_names[] = {
        "SWORDFISH_PORTABLE", "SWORDFISH_PORTABLE_DATA", "SWORDFISH_PORTABLE_RESTART_FD",
        "SWORDFISH_PREVIEW_PIXBUF_MODULEDIR", "SWORDFISH_PREVIEW_PIXBUF_MODULE_FILE",
        "SWORDFISH_PREVIEW_DATA_DIRS", "SWORDFISH_HOST_PATH", "SWORDFISH_HOST_LD_LIBRARY_PATH",
        "SWORDFISH_HOST_XDG_CONFIG_HOME", "SWORDFISH_HOST_XDG_DATA_HOME",
        "SWORDFISH_HOST_XDG_CACHE_HOME", "SWORDFISH_HOST_XDG_STATE_HOME",
        "SWORDFISH_HOST_XDG_CONFIG_DIRS", "SWORDFISH_HOST_XDG_DATA_DIRS",
        "SWORDFISH_HOST_GIO_MODULE_DIR"
    };
    if (getenv("SWORDFISH_PORTABLE"))
    {
        for (FXuint i = 0; i < sizeof(portable_names) / sizeof(portable_names[0]); i++)
        {
            environment.push_back("-u");
            environment.push_back(portable_names[i]);
        }
    }
    const char* names[] = {"PATH", "LD_LIBRARY_PATH", "XDG_CONFIG_HOME", "XDG_DATA_HOME",
                           "XDG_CACHE_HOME", "XDG_STATE_HOME", "XDG_CONFIG_DIRS",
                           "XDG_DATA_DIRS", "GIO_MODULE_DIR"};
    for (FXuint i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        FXString host = FXString("SWORDFISH_HOST_") + names[i];
        const char* value = getenv(host.text());
        if (value && !*value)
        {
            environment.push_back("-u");
            environment.push_back(names[i]);
        }
    }
    for (FXuint i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        FXString host = FXString("SWORDFISH_HOST_") + names[i];
        const char* value = getenv(host.text());
        if (value && *value)
        {
            environment.push_back(FXString(names[i]) + "=" + value);
        }
    }
    return environment;
}


// Run a program with explicit arguments and optional standard input, without a
// shell, under a time limit, and return its combined output. A secret written to
// input never appears in a process argument (H-27).
FXString xf_runargvoutput(const vector_FXString& argv, const FXString& input, int seconds)
{
    FXString output;
    if (argv.empty()) return output;
    int inpipe[2] = { -1, -1 };
    int outpipe[2] = { -1, -1 };
    if (pipe(inpipe) != 0) return output;
    if (pipe(outpipe) != 0)
    {
        ::close(inpipe[0]);
        ::close(inpipe[1]);
        return output;
    }

    // Host tools get the environment a shell child used to get from xf_hostcommand(),
    // and the time limit still uses the standard tool
    vector_FXString command = xf_hostenvironment();
    command.push_back("timeout");
    command.push_back("-k");
    command.push_back("2");
    command.push_back(FXStringVal(seconds));
    command.insert(command.end(), argv.begin(), argv.end());

    pid_t child = fork();
    if (child == 0)
    {
        ::close(inpipe[1]);
        ::close(outpipe[0]);
        if (dup2(inpipe[0], STDIN_FILENO) < 0 || dup2(outpipe[1], STDOUT_FILENO) < 0 ||
            dup2(outpipe[1], STDERR_FILENO) < 0)
        {
            _exit(127);
        }
        ::close(inpipe[0]);
        ::close(outpipe[1]);
        setpgid(0, 0);
        std::vector<char*> arguments;
        for (const FXString& argument : command) arguments.push_back(const_cast<char*>(argument.text()));
        arguments.push_back(NULL);
        execvp(arguments[0], arguments.data());
        dprintf(STDERR_FILENO, "%s: %s\n", arguments[0], strerror(errno));
        _exit(127);
    }
    int failure = errno;
    ::close(inpipe[0]);
    ::close(outpipe[1]);
    if (child < 0)
    {
        ::close(inpipe[1]);
        ::close(outpipe[0]);
        errno = failure;
        return output;
    }
    setpgid(child, child);

    // Feed the input, then close the write end so the child sees end of file. A helper
    // that exits without reading closes the pipe: that write must not raise SIGPIPE,
    // which would terminate the application.
    sigset_t pipeblocked, pipeprevious;
    sigemptyset(&pipeblocked);
    sigaddset(&pipeblocked, SIGPIPE);
    sigprocmask(SIG_BLOCK, &pipeblocked, &pipeprevious);
    size_t written = 0;
    while (written < (size_t)input.length())
    {
        const ssize_t count = write(inpipe[1], input.text() + written, input.length() - written);
        if (count > 0)
        {
            written += count;
            continue;
        }
        if (count < 0 && errno == EINTR) continue;
        break;
    }
    ::close(inpipe[1]);
    sigset_t pending;
    sigpending(&pending);
    if (sigismember(&pending, SIGPIPE))
    {
        const struct timespec immediate = {0, 0};
        sigtimedwait(&pipeblocked, NULL, &immediate);
    }
    sigprocmask(SIG_SETMASK, &pipeprevious, NULL);

    const int flags = fcntl(outpipe[0], F_GETFL);
    if (flags >= 0) fcntl(outpipe[0], F_SETFL, flags | O_NONBLOCK);
    int status = 0;
    const FXlong deadline = FXThread::time() + (FXlong)(seconds + 5) * 1000000000LL;
    for (;;)
    {
        char buffer[4096];
        const ssize_t count = read(outpipe[0], buffer, sizeof(buffer));
        if (count > 0)
        {
            output.append(buffer, (FXint)count);
            continue;
        }
        if (count == 0) break;
        if (count < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) break;
        if (FXThread::time() >= deadline)
        {
            kill(-child, SIGKILL);
            break;
        }
        waitpid(child, &status, WNOHANG);
        usleep(20000);
    }
    ::close(outpipe[0]);
    pid_t reaped;
    do
    {
        reaped = waitpid(child, &status, 0);
    }
    while (reaped < 0 && errno == EINTR);
    if (reaped < 0) status = 0;
    if (WIFEXITED(status) && (WEXITSTATUS(status) == 124 || WEXITSTATUS(status) == 137))
    {
        output += "\n" + FXString(_("The server did not respond in time."));
    }
    return output;
}


// Load a PNG icon from a file in the icon path
FXIcon* xf_loadiconfile(FXApp* app, const FXString iconpath, const FXString iconname,
                        const double scalefrac, const FXColor blendcolor, const FXbool blend, const FXbool upscale)
{
    // Icon name is empty
    if (iconname.length() == 0)
    {
        return NULL;
    }

    FXString loadpath = iconpath;
    if (isFreedesktopIconTheme(iconpath))
    {
        const FXString defaultpath = xf_realpath(FXPath::directory(execpath) +
                                                 "/../share/swordfish/icons/default-theme");
        FXString fallbackfile = FXPath::search(defaultpath, iconname.text());
        FXint targetSize = 16;
        FXIconSource source(app);
        FXIcon* fallback = fallbackfile.empty() ? NULL : source.loadIconFile(fallbackfile);
        if (fallback)
        {
            targetSize = FXMAX(fallback->getWidth(), fallback->getHeight()) * scalefrac;
            delete fallback;
        }
        const FXString mapfile = xf_realpath(FXPath::directory(execpath) +
                             "/../share/swordfish/icons/system-icon-map.txt");
        FXString themedfile = resolveMappedFreedesktopIcon(iconpath, iconname, targetSize, mapfile);
        if (!themedfile.empty())
        {
            // Rendered SVGs are cached by path, size and modification time to avoid rsvg-convert at every launch
            FXIcon* themed = loadCustomActionIcon(app, themedfile, targetSize, true, upscale);
            if (themed)
            {
                if (blend)
                {
                    xf_rememberblend(themed, blendcolor);
                    themed->blend(blendcolor);
                    themed->render();
                }
                return themed;
            }
        }
        loadpath = defaultpath;
    }

    // New PNG icon
    FXIcon* icon = NULL;
    icon = new FXPNGIcon(app);

    if (icon)
    {
        // Find icon in the icon directory
        FXString iconfile = FXPath::search(loadpath, iconname.text());

        if (!iconfile.empty())
        {
            FXFileStream str;

            // Try open the file
            if (str.open(iconfile, FXStreamLoad))
            {
                // Load it
                icon->loadPixels(str);

                // Use IMAGE_KEEP for blending
                icon->setOptions(IMAGE_KEEP);

                // Scale it
                icon->scale(scalefrac * icon->getWidth(), scalefrac * icon->getHeight());

                if (blend)
                {
                    // Blend it
                    xf_rememberblend(icon, blendcolor);
                    icon->blend(blendcolor);
                }

                // Create it
                icon->create();

                // Done
                str.close();

                return icon;
            }
        }

        // Failed, delete the icon
        delete icon;
    }
    return NULL;
}


// Truncate a string to the specified number of UTF-8 characters
// and adds "..." to the end
FXString xf_truncline(FXString str, FXuint maxlinesize)
{
    if (str.count() <= (int)maxlinesize)
    {
        return str;
    }

    return str.trunc(str.validate(maxlinesize)) + "...";
}


// Insert line breaks as needed to allow displaying string using lines
// of specified maximum number of UTF-8 characters
// Don't insert line breaks in a middle of a word
FXString xf_multilines(FXString str, FXuint maxlinesize)
{
    int pos1 = 0;
    int pos2;

    while (1)
    {
        // No more line breaks found
        pos2 = str.find('\n', pos1);
        if (pos2 < 0)
        {
            int nbc = str.count(pos1, str.length());
            if (nbc > (int)maxlinesize)
            {
                int nbl = nbc / maxlinesize;
                for (int n = 1; n <= nbl; n++)
                {
                    // Don't insert line break in a middle of a word
                    int pos3 = str.find(' ', pos1 + n * maxlinesize);
                    if (pos3 < 0)
                    {
                        str.insert(str.validate(pos1 + n * maxlinesize), '\n'); // Use a valid UTF-8 position
                    }
                    else
                    {
                        // Don't insert line break before '?' or '!' 
                        if ( (str.find('?', pos3 + 1) < 0) && (str.find('!', pos3 + 1) < 0) )
                        {
                            str.insert(str.validate(pos3 + 1), '\n'); // Use a valid UTF-8 position
                        } 
                    }
                }
            }

            break;
        }
        // Line break found
        else
        {
            int nbc = str.count(pos1, pos2);
            if (nbc > (int)maxlinesize)
            {
                int nbl = nbc / maxlinesize;
                for (int n = 1; n <= nbl; n++)
                {
                    // Don't insert line break in a middle of a word
                    int pos3 = str.find(' ', pos1 + n * maxlinesize);
                    if (pos3 < 0)
                    {
                        str.insert(str.validate(pos1 + n * maxlinesize), '\n'); // Use a valid UTF-8 position
                    }
                    else
                    {
                        // Don't insert line break before '?' or '!' 
                        if ( (str.find('?', pos3 + 1) < 0) && (str.find('!', pos3 + 1) < 0) )
                        {
                            str.insert(str.validate(pos3 + 1), '\n'); // Use a valid UTF-8 position
                        } 
                    }
  
                    pos2++;
                }
            }
            pos1 = pos2 + 1;
        }
    }

    return str;
}


// Helper function to filter out some file systems from the mounts check
FXbool xf_keepmount(FXString mntdir, FXString mntname)
{
    FXbool ret = false;

    if ((mntdir.left(4) != "/sys") &&
        (mntdir.left(4) != "/dev") &&
        (mntdir.left(5) != "/proc") &&
        ((mntdir.left(4) != "/run") || (mntdir.left(11) == "/run/media/")) &&
        (mntname.left(5) != "gvfsd") &&         // gvfsd mounts
        (mntname.left(6) != "portal"))          // Some fuse mounts
    {
        ret = true;
    }

    return ret;
}


// Return current time in seconds
FXulong xf_getcurrenttime(void)
{
    struct timeval tv;

    gettimeofday(&tv, NULL);

    return (FXulong)tv.tv_sec;
}


// Convert duration in seconds tu human readable format
FXString xf_secondstotimestring(FXuint seconds)
{
    FXuint hour = seconds / 3600;
    FXuint min = (seconds % 3600) / 60;
    FXuint sec = seconds % 60;

    char str[64];

    if (hour > 0)
    {
        snprintf(str, sizeof(str), _("%u h %u min %u s"), hour, min, sec);
    }
    else if (min > 0)
    {
        snprintf(str, sizeof(str), _("%u min %u s"), min, sec);
    }
    else
    {
        snprintf(str, sizeof(str), _("%u s"), sec);
    }

    return FXString(str);
}


// Substitute one string by another, case insensitive
FXString xf_substitutecase(const FXString& str, const FXString& org, const FXString& rep, bool all)
{
    const FXint olen = org.length();

    if (olen <= 0)
    {
        return str;
    }

    // Build the result in a growable string: a replacement longer than the
    // match must never write past the source string's storage (H-32)
    const FXint slen = str.length();
    FXString result;
    FXint pos = 0;

    while (pos <= slen - olen)
    {
        if (::comparecase(str.text() + pos, org.text(), olen) == 0) // Function from FXString
        {
            result += rep;
            pos += olen;

            if (!all)
            {
                break;
            }
        }
        else
        {
            result += str[pos];
            pos++;
        }
    }

    result += str.mid(pos, slen - pos);
    return result;
}


// Function to calculate a simple hash of the file contents
// Can be used to check if a file has been changed since last check
// Return 0 if file can't be read
FXulong xf_hashfile(const FXchar* filename)
{
    FXulong hash = 7873;
    int c;
    FILE* file = fopen(filename, "r");

    if (!file)
    {
        perror("fopen");
        return 0;
    }

    while ((c = fgetc(file)) != EOF)
    {
        hash = ((hash << 5) + hash) + c; // hash * 33 + c
    }

    fclose(file);

    return hash;
}


FXString xf_trashdatahome(void)
{
    // The portable launcher redirects XDG_DATA_HOME into the bundle; the trash
    // must stay the desktop's shared trash:/// so other file managers see it
    const char* names[] = { "SWORDFISH_HOST_XDG_DATA_HOME", "XDG_DATA_HOME" };
    for (const char* name : names)
    {
        const char* value = getenv(name);
        if (value && value[0] == '/')
        {
            return value;
        }
    }
    return FXSystem::getHomeDirectory() + PATHSEPSTRING DATAPATH;
}

#if defined(linux)
// Probing a stalled network or user-space mount can block indefinitely, so these never hold a drive Trash
static FXbool xf_remotetrashmount(const struct mntent* mount)
{
    static const char* const remote[] = {"cifs", "smb3", "smbfs", "nfs", "nfs4", "ncpfs", "9p", "ceph",
                                         "afs", "coda", "glusterfs", "autofs", "davfs", "fuse.gvfsd-fuse",
                                         "fuse.sshfs", "fuse.rclone", "fuse.portal"};
    for (const char* type : remote)
        if (strcmp(mount->mnt_type, type) == 0) return true;
    return false;
}
#endif


TrashSelection xf_trashselection(const vector_FXString& paths)
{
#if defined(linux)
    struct Mount
    {
        FXString source;
        FXbool remote;
    };
    std::map<FXString, Mount> entries;
    FILE* mounts = setmntent(MTAB_PATH, "r");
    if (!mounts)
    {
        appLog(APP_LOG_ERRORS, "trash-mounts", strerror(errno));
        return TrashSelection::Unknown;
    }
    struct mntent* mount;
    while ((mount = getmntent(mounts)))
        entries[FXPath::simplify(mount->mnt_dir)] = {mount->mnt_fsname, xf_remotetrashmount(mount)};
    endmntent(mounts);

    std::map<FXString, FXString> parents;
    std::map<FXString, FXbool> hotplugDevices;
    FXbool canTrash = false, cannotTrash = false;
    for (const FXString& pathname : paths)
    {
        const FXString name = FXPath::name(pathname);
        if (pathname == ROOTDIR) return TrashSelection::MountPoint;
        if (!FXPath::isAbsolute(pathname) || name.empty() || name == "." || name == "..")
        {
            appLog(APP_LOG_ERRORS, "trash-invalid-path", pathname);
            return TrashSelection::Unknown;
        }
        // Resolve only the parent: deleting a symlink removes the link itself.
        const FXString parent = FXPath::directory(pathname);
        auto saved = parents.emplace(parent, FXString::null);
        if (saved.second)
        {
            char resolved[MAXPATHLEN];
            if (!realpath(parent.text(), resolved))
            {
                appLog(APP_LOG_ERRORS, "trash-parent-resolution", parent + ": " + strerror(errno));
                return TrashSelection::Unknown;
            }
            saved.first->second = resolved;
        }
        const FXString path = FXPath::simplify(saved.first->second + "/" + name);
        const FXString share = xf_gvfsmount(path);

        const FXString prefix = path + "/";
        auto nested = entries.lower_bound(prefix);
        if (path == share || entries.count(path) ||
            (nested != entries.end() && nested->first.left(prefix.length()) == prefix))
            return TrashSelection::MountPoint;

        FXbool unavailable = !share.empty();
        if (!unavailable)
        {
            FXString ancestor = saved.first->second;
            auto entry = entries.find(ancestor);
            while (entry == entries.end() && !ancestor.empty() && ancestor != ROOTDIR)
            {
                ancestor = FXPath::directory(ancestor);
                entry = entries.find(ancestor);
            }
            if (entry == entries.end())
            {
                appLog(APP_LOG_ERRORS, "trash-mounts", "No mount found for " + path);
                return TrashSelection::Unknown;
            }
            const Mount& volume = entry->second;
            unavailable = volume.remote;
            if (!unavailable && ancestor != ROOTDIR && volume.source.left(5) == "/dev/")
            {
                auto device = hotplugDevices.emplace(volume.source, false);
                if (device.second && !xf_devicehotplugstatus(volume.source, device.first->second))
                    return TrashSelection::Unknown;
                unavailable = device.first->second;
            }
        }
        cannotTrash |= unavailable;
        canTrash |= !unavailable;
    }
    if (cannotTrash) return canTrash ? TrashSelection::Mixed : TrashSelection::Unavailable;
#endif
    return TrashSelection::Available;
}


FXbool xf_confirmtrashdelete(FXWindow* owner, TrashSelection selection, const vector_FXString& paths)
{
    if (selection != TrashSelection::Unavailable)
    {
        const char* reason = (selection == TrashSelection::Mixed) ?
            _("Some selected items cannot be moved to the Trash. Select them separately.") :
            (selection == TrashSelection::MountPoint) ?
            _("The selection includes or contains a mount point. Unmount it before trying again.") :
            _("Could not determine whether the selection can be moved to the Trash.");
        MessageBox::warning(owner, BOX_OK, _("Trash Unavailable"), "%s", reason);
        return false;
    }

    std::vector<struct stat> originals(paths.size());
    for (size_t i = 0; i < paths.size(); ++i)
    {
        if (lstat(paths[i].text(), &originals[i]) != 0)
        {
            appLog(APP_LOG_ERRORS, "permanent-delete-stat", paths[i] + ": " + strerror(errno));
            MessageBox::warning(owner, BOX_OK, _("Trash Unavailable"),
                                _("Could not verify the selected items. No items were deleted."));
            return false;
        }
    }

    if (MessageBox::warning(owner, BOX_DELETE_CANCEL, _("Trash Unavailable"),
        _("Network shares and removable devices do not use the Trash.\nPermanently delete the selected items?")) !=
        BOX_CLICKED_OK)
        return false;

    FXbool unchanged = xf_trashselection(paths) == TrashSelection::Unavailable;
    for (size_t i = 0; unchanged && i < paths.size(); ++i)
    {
        struct stat current;
        unchanged = lstat(paths[i].text(), &current) == 0 &&
                    current.st_dev == originals[i].st_dev && current.st_ino == originals[i].st_ino;
    }
    if (!unchanged)
    {
        appLog(APP_LOG_ERRORS, "permanent-delete-path-changed");
        MessageBox::warning(owner, BOX_OK, _("Warning"),
                            _("The selected items or their mounts changed. No items were deleted."));
    }
    return unchanged;
}


std::vector<TrashLocation> xf_trashlocations()
{
    std::vector<TrashLocation> locations;
    locations.push_back({xf_trashdatahome() + "/Trash", FXString::null});
#if defined(linux)
    std::set<std::pair<dev_t, ino_t> > seen;
    struct stat info;
    if (lstat(locations[0].directory.text(), &info) == 0)
        seen.insert(std::make_pair(info.st_dev, info.st_ino));
    FILE* mounts = setmntent(MTAB_PATH, "r");
    if (!mounts)
    {
        appLog(APP_LOG_ERRORS, "trash-mounts", strerror(errno));
        return locations;
    }
    struct mntent* mount;
    while ((mount = getmntent(mounts)))
    {
        if (xf_remotetrashmount(mount)) continue;
        FXString top = FXPath::simplify(mount->mnt_dir);
        FXString prefix = top == "/" ? FXString::null : top;
        FXString shared = prefix + "/.Trash";
        const FXbool sharedSafe = lstat(shared.text(), &info) == 0 &&
                                  S_ISDIR(info.st_mode) && (info.st_mode & S_ISVTX);
        FXString uid = FXStringVal((FXuint)getuid());
        FXString candidates[] = {shared + "/" + uid, prefix + "/.Trash-" + uid};
        for (int i = 0; i < 2; ++i)
        {
            if (i == 0 && !sharedSafe) continue;
            if (lstat(candidates[i].text(), &info) != 0)
            {
                // Unreadable system mounts (/sys, /run/credentials) cannot hold this user's trash
                if (errno != ENOENT && errno != ENOTDIR && errno != EACCES && errno != EPERM)
                    appLog(APP_LOG_ERRORS, "trash-discovery", candidates[i] + ": " + strerror(errno));
                continue;
            }
            if (!S_ISDIR(info.st_mode) || info.st_uid != getuid()) continue;
            if (seen.insert(std::make_pair(info.st_dev, info.st_ino)).second)
                locations.push_back({candidates[i], top});
        }
    }
    endmntent(mounts);
#endif
    return locations;
}


// Trash folder on a drive, created if needed; it must be a real folder we own on that drive
static FXbool xf_drivetrash(const FXString& directory, dev_t device, FXbool create)
{
    struct stat info;
    if (create && lstat(directory.text(), &info) != 0 && errno == ENOENT)
    {
        if (mkdir(directory.text(), 0700) != 0 && errno != EEXIST) return false;
    }
    if (lstat(directory.text(), &info) != 0 || !S_ISDIR(info.st_mode) ||
        info.st_uid != getuid() || info.st_dev != device) return false;
    const char* subdirs[] = { "/files", "/info" };
    for (const char* subdir : subdirs)
    {
        FXString path = directory + subdir;
        if (lstat(path.text(), &info) != 0 && errno == ENOENT && mkdir(path.text(), 0700) != 0 && errno != EEXIST)
            return false;
        if (lstat(path.text(), &info) != 0 || !S_ISDIR(info.st_mode) || info.st_uid != getuid() ||
            info.st_dev != device) return false;
    }
    return true;
}


void xf_trashfor(const FXString& pathname, FXString& files, FXString& info, FXString& topdir)
{
    FXString home = xf_trashdatahome();
    files = home + PATHSEPSTRING TRASHFILESPATH;
    info = home + PATHSEPSTRING TRASHINFOPATH;
    topdir.clear();
#if defined(linux)
    // The item's folder tells which drive the item lives on (a mounted folder itself can't be renamed)
    struct stat item, homeinfo;
    if (lstat(FXPath::directory(pathname).text(), &item) != 0) return;
    FXString homeTrash = home + "/Trash";
    if (lstat(homeTrash.text(), &homeinfo) != 0 && lstat(home.text(), &homeinfo) != 0) return;
    if (item.st_dev == homeinfo.st_dev) return;

    // Deepest mount folder holding the item and on the same drive
    FXString top;
    FILE* mounts = setmntent(MTAB_PATH, "r");
    if (!mounts) return;
    struct mntent* mount;
    struct stat mountinfo;
    while ((mount = getmntent(mounts)))
    {
        FXString dir = FXPath::simplify(mount->mnt_dir);
        FXString prefix = dir == "/" ? dir : dir + "/";
        if (pathname.left(prefix.length()) != prefix || dir.length() <= top.length()) continue;
        if (hasmntopt(mount, "ro") || xf_remotetrashmount(mount)) continue;
        if (stat(dir.text(), &mountinfo) == 0 && mountinfo.st_dev == item.st_dev) top = dir;
    }
    endmntent(mounts);
    if (top.empty()) return;

    FXString uid = FXStringVal((FXuint)getuid());
    FXString prefix = top == "/" ? FXString::null : top;
    FXString trash;
    struct stat shared;
    FXString sharedpath = prefix + "/.Trash";
    if (lstat(sharedpath.text(), &shared) == 0 && S_ISDIR(shared.st_mode) && (shared.st_mode & S_ISVTX) &&
        xf_drivetrash(sharedpath + "/" + uid, item.st_dev, true))
    {
        trash = sharedpath + "/" + uid;
    }
    else if (xf_drivetrash(prefix + "/.Trash-" + uid, item.st_dev, true))
    {
        trash = prefix + "/.Trash-" + uid;
    }
    else
    {
        appLog(APP_LOG_FILE_OPERATIONS, "trash-drive-fallback", "Using Home Trash for " + pathname);
        return;
    }
    files = trash + "/files";
    info = trash + "/info";
    topdir = top;
#endif
}


FXbool xf_trashlocation(const FXString& pathname, TrashLocation& location)
{
    FXString home = xf_trashdatahome() + "/Trash/files";
    if (pathname != home && pathname.left(home.length() + 1) != home + "/" &&
        pathname.find("/.Trash") < 0) return false;
    for (const TrashLocation& candidate : xf_trashlocations())
    {
        FXString files = candidate.directory + "/files";
        if (pathname == files || pathname.left(files.length() + 1) == files + "/")
        {
            location = candidate;
            return true;
        }
    }
    return false;
}


FXbool xf_readtrashinfo(const FXString& pathname, const TrashLocation& location,
                       FXString& original, FXString& deleted, FXString& infofile)
{
    original.clear();
    deleted.clear();
    infofile.clear();
    FXString prefix = location.directory + "/files/";
    if (pathname.left(prefix.length()) != prefix) return false;
    FXString relative = pathname.right(pathname.length() - prefix.length());
    FXString basename = relative.before('/');
    if (basename.empty() || basename == "." || basename == "..") return false;
    infofile = location.directory + "/info/" + basename + ".trashinfo";
    struct stat info;
    if (lstat((location.directory + "/info").text(), &info) != 0 ||
        !S_ISDIR(info.st_mode) || info.st_uid != getuid())
    {
        appLog(APP_LOG_ERRORS, "trash-info", "Missing or unsafe information folder: " + location.directory + "/info");
        return false;
    }
    if (lstat(infofile.text(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != getuid())
    {
        appLog(APP_LOG_ERRORS, "trash-info", "Missing or unsafe restore information: " + infofile);
        return false;
    }
    std::ifstream input(infofile.text());
    std::string line;
    FXbool section = false;
    while (std::getline(input, line))
    {
        if (line.find('\0') != std::string::npos || line.size() > 3 * MAXPATHLEN + 64)
        {
            appLog(APP_LOG_ERRORS, "trash-info", "Invalid restore information: " + infofile);
            original.clear();
            return false;
        }
        FXString value(line.c_str());
        if (!value.empty() && value[value.length() - 1] == '\r') value.trunc(value.length() - 1);
        if (value[0] == '[') section = value == "[Trash Info]";
        else if (section && value.left(5) == "Path=") original = FXURL::decode(value.right(value.length() - 5));
        else if (section && value.left(13) == "DeletionDate=") deleted = value.right(value.length() - 13);
    }
    if (input.bad() || original.empty() || original.find('\0') >= 0)
    {
        appLog(APP_LOG_ERRORS, "trash-info", "Invalid restore information: " + infofile);
        original.clear();
        return false;
    }
    if (original[0] != '/')
    {
        if (location.mountpoint.empty())
        {
            appLog(APP_LOG_ERRORS, "trash-info", "Relative Home Trash restore path: " + infofile);
            original.clear();
            return false;
        }
        FXString resolved = FXPath::simplify(location.mountpoint + "/" + original);
        FXString top = location.mountpoint == "/" ? FXString("/") : location.mountpoint + "/";
        if (resolved.left(top.length()) != top)
        {
            appLog(APP_LOG_ERRORS, "trash-info", "Restore path escapes its volume: " + infofile);
            original.clear();
            return false;
        }
        original = resolved;
    }
    original += relative.right(relative.length() - basename.length());
    return true;
}

void xf_cleanuptrashinfo(const FXString& pathname)
{
    FXString home = xf_trashdatahome() + "/Trash/files/";
    if (pathname.left(home.length()) != home && pathname.find("/.Trash") < 0) return;
    // Only direct children of a trash files folder have restore information; checking this first
    // avoids reading the mount table for every file inside a trashed folder
    if (FXPath::name(FXPath::directory(pathname)) != "files") return;
    struct stat info;
    if (lstat(pathname.text(), &info) == 0 || errno != ENOENT) return;
    TrashLocation location;
    if (!xf_trashlocation(pathname, location) ||
        FXPath::directory(pathname) != location.directory + "/files") return;
    FXString infofile = location.directory + "/info/" + FXPath::name(pathname) + ".trashinfo";
    if (lstat((location.directory + "/info").text(), &info) != 0 ||
        !S_ISDIR(info.st_mode) || info.st_uid != getuid())
    {
        appLog(APP_LOG_ERRORS, "trash-info-remove", "Missing or unsafe information folder: " + location.directory + "/info");
        return;
    }
    if (lstat(infofile.text(), &info) != 0)
    {
        if (errno != ENOENT) appLog(APP_LOG_ERRORS, "trash-info-remove", infofile + ": " + strerror(errno));
        return;
    }
    if (!S_ISREG(info.st_mode) || info.st_uid != getuid() || unlink(infofile.text()) != 0)
        appLog(APP_LOG_ERRORS, "trash-info-remove", "Cannot remove restore information: " + infofile);
}

FXbool xf_renametrashinfo(const FXString& source, const FXString& destination)
{
    TrashLocation srcLoc, dstLoc;
    if (!xf_trashlocation(source, srcLoc) || !xf_trashlocation(destination, dstLoc)) return false;
    if (srcLoc.directory != dstLoc.directory) return false;
    if (FXPath::directory(source) != srcLoc.directory + "/files" ||
        FXPath::directory(destination) != dstLoc.directory + "/files") return false;

    FXString srcInfo = srcLoc.directory + "/info/" + FXPath::name(source) + ".trashinfo";
    FXString dstInfo = dstLoc.directory + "/info/" + FXPath::name(destination) + ".trashinfo";

    struct stat info;
    if (lstat(srcInfo.text(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != getuid())
    {
        return false;
    }
    if (::rename(srcInfo.text(), dstInfo.text()) != 0)
    {
        appLog(APP_LOG_ERRORS, "trash-info-rename", "Cannot rename restore information: " + srcInfo + " -> " + dstInfo + ": " + strerror(errno));
        return false;
    }
    return true;
}


FXArrowButton* xf_historybutton(FXComposite* parent, FXObject* target, FXSelector selector, const FXString& tip)
{
    FXuint resolution = FXCLAMP(100U, parent->getApp()->reg().readUnsignedEntry("SETTINGS", "screenres", 100), 800U);
    FXint padding = (FXint)(4.0 * resolution / 100.0);
    FXArrowButton* button = new FXArrowButton(parent, target, selector,
                                               ARROW_DOWN | FRAME_RAISED | FRAME_THICK | LAYOUT_FILL_Y,
                                               0, 0, 0, 0, padding, padding, 2, 2);
    button->setArrowSize((FXint)(10.0 * resolution / 100.0));
    button->setTipText(tip);
    return button;
}

void xf_dockmenuitems(FXMenuPane* menu, FXDockBar* bar)
{
    new FXMenuCaption(menu, _("Docking"));
    new FXMenuSeparator(menu);
    new FXMenuCommand(menu, _("Top"), docktopicon, bar, FXDockBar::ID_DOCK_TOP);
    new FXMenuCommand(menu, _("Bottom"), dockbottomicon, bar, FXDockBar::ID_DOCK_BOTTOM);
    new FXMenuCommand(menu, _("Left"), docklefticon, bar, FXDockBar::ID_DOCK_LEFT);
    new FXMenuCommand(menu, _("Right"), dockrighticon, bar, FXDockBar::ID_DOCK_RIGHT);
    new FXMenuCommand(menu, _("Float"), dockfreeicon, bar, FXDockBar::ID_DOCK_FLOAT);
    new FXMenuCommand(menu, _("Flip"), dockflipicon, bar, FXDockBar::ID_DOCK_FLIP);
}


// Background color of a bar, shaded from the base color (level 0 = base color)
// The shading percentage per level is read from SETTINGS/bar_shading (0 disables shading)
FXColor xf_barcolor(FXApp* app, int level)
{
    FXColor base = app->getBaseColor();
    int percent = FXCLAMP(0, (int)app->reg().readUnsignedEntry("SETTINGS", "bar_shading", 7), 20);

    if ((level <= 0) || (percent == 0))
    {
        return base;
    }

    int amount = FXMIN(percent * level, 60);
    int r = FXREDVAL(base);
    int g = FXGREENVAL(base);
    int b = FXBLUEVAL(base);

    // Darken light themes, lighten dark themes
    if ((r * 299 + g * 587 + b * 114) / 1000 >= 96)
    {
        r = r * (100 - amount) / 100;
        g = g * (100 - amount) / 100;
        b = b * (100 - amount) / 100;
    }
    else
    {
        r = r + (255 - r) * amount / 100;
        g = g + (255 - g) * amount / 100;
        b = b + (255 - b) * amount / 100;
    }

    return FXRGBA(r, g, b, FXALPHAVAL(base));
}


void xf_widgetcolors(FXWindow* window, FXColor base, FXColor field, FXColor text, FXColor border,
                     FXColor selection, FXColor selectedText)
{
    const FXbool entry = dynamic_cast<FXTextField*>(window) || dynamic_cast<FXText*>(window) ||
        dynamic_cast<FXScrollArea*>(window) || dynamic_cast<FXListBox*>(window) ||
        dynamic_cast<FXComboBox*>(window) || dynamic_cast<ComboBox*>(window);
    window->setBackColor(entry ? field : base);
    if (FXFrame* frame = dynamic_cast<FXFrame*>(window))
    {
        frame->setBaseColor(base);
        frame->setBorderColor(border);
        frame->setHiliteColor(makeHiliteColor(base));
        frame->setShadowColor(makeShadowColor(base));
    }
    if (FXPacker* frame = dynamic_cast<FXPacker*>(window))
    {
        frame->setBaseColor(base);
        frame->setBorderColor(border);
        frame->setHiliteColor(makeHiliteColor(base));
        frame->setShadowColor(makeShadowColor(base));
    }
    if (FXGroupBox* group = dynamic_cast<FXGroupBox*>(window)) group->setTextColor(text);
    if (FXLabel* label = dynamic_cast<FXLabel*>(window)) label->setTextColor(text);
    if (FXTextField* edit = dynamic_cast<FXTextField*>(window))
    {
        edit->setTextColor(text);
        edit->setSelBackColor(selection);
        edit->setSelTextColor(selectedText);
        edit->setCursorColor(text);
    }
    if (FXText* edit = dynamic_cast<FXText*>(window))
    {
        edit->setTextColor(text);
        edit->setSelBackColor(selection);
        edit->setSelTextColor(selectedText);
        edit->setCursorColor(text);
        edit->setHiliteBackColor(selection);
        edit->setHiliteTextColor(selectedText);
        edit->setActiveBackColor(field);
        edit->setBarColor(base);
        edit->setNumberColor(text);
    }
    if (TextLabel* label = dynamic_cast<TextLabel*>(window))
    {
        label->setTextColor(text);
        label->setSelBackColor(selection);
        label->setSelTextColor(selectedText);
        label->setCursorColor(text);
    }
    if (FXList* list = dynamic_cast<FXList*>(window))
    {
        list->setTextColor(text);
        list->setSelBackColor(selection);
        list->setSelTextColor(selectedText);
    }
    if (FXTreeList* list = dynamic_cast<FXTreeList*>(window))
    {
        list->setTextColor(text);
        list->setSelBackColor(selection);
        list->setSelTextColor(selectedText);
        list->setLineColor(border);
    }
    if (FXIconList* list = dynamic_cast<FXIconList*>(window))
    {
        list->setTextColor(text);
        list->setSelBackColor(selection);
        list->setSelTextColor(selectedText);
    }
    if (IconList* list = dynamic_cast<IconList*>(window))
    {
        list->setTextColor(text);
        list->setSelBackColor(selection);
        list->setSelTextColor(selectedText);
    }
    if (FXListBox* list = dynamic_cast<FXListBox*>(window))
    {
        list->setTextColor(text);
        list->setSelBackColor(selection);
        list->setSelTextColor(selectedText);
    }
    if (FXComboBox* list = dynamic_cast<FXComboBox*>(window))
    {
        list->setTextColor(text);
        list->setSelBackColor(selection);
        list->setSelTextColor(selectedText);
    }
    if (ComboBox* list = dynamic_cast<ComboBox*>(window))
    {
        list->setTextColor(text);
        list->setSelBackColor(selection);
        list->setSelTextColor(selectedText);
    }
    if (FXHeader* header = dynamic_cast<FXHeader*>(window)) header->setTextColor(text);
    if (FXOption* option = dynamic_cast<FXOption*>(window))
    {
        option->setSelBackColor(selection);
        option->setSelTextColor(selectedText);
    }
    if (FXMenuCaption* menu = dynamic_cast<FXMenuCaption*>(window))
    {
        menu->setTextColor(text);
        menu->setSelBackColor(selection);
        menu->setSelTextColor(selectedText);
        menu->setHiliteColor(border);
        menu->setShadowColor(makeShadowColor(base));
    }
    // FOX draws check and radio marks in the text colour, so their boxes must follow the theme too
    if (FXMenuCheck* check = dynamic_cast<FXMenuCheck*>(window)) check->setBoxColor(field);
    if (FXMenuRadio* radio = dynamic_cast<FXMenuRadio*>(window)) radio->setRadioColor(field);
    if (FXScrollBar* bar = dynamic_cast<FXScrollBar*>(window))
    {
        bar->setBorderColor(border);
        bar->setHiliteColor(makeHiliteColor(base));
        bar->setShadowColor(makeShadowColor(base));
        bar->setArrowColor(text);
    }
    if (FXProgressBar* bar = dynamic_cast<FXProgressBar*>(window))
    {
        bar->setBarBGColor(field);
        bar->setBarColor(selection);
        bar->setTextColor(text);
        bar->setTextAltColor(selectedText);
    }
    if (FXStatusLine* line = dynamic_cast<FXStatusLine*>(window))
    {
        line->setTextColor(text);
        line->setTextHighlightColor(text);
    }
}

// Give sibling text buttons, and sibling check and radio buttons, one common width so related controls
// line up. Padding is adjusted instead of fixing the width, so a label that grows later is never clipped.
static void xf_equalizecontrols(FXWindow* parent)
{
    if (dynamic_cast<DialogButtonBox*>(parent)) return;
    FXPacker* packer = dynamic_cast<FXPacker*>(parent);
    if (packer && (packer->getPackingHints() & PACK_UNIFORM_WIDTH))
    {
        return;
    }
    std::vector<FXLabel*> buttons, toggles;
    for (FXWindow* child = parent->getFirst(); child; child = child->getNext())
    {
        FXLabel* control = dynamic_cast<FXLabel*>(child);
        if (!control || control->getText().empty() || (child->getLayoutHints() & (LAYOUT_FILL_X | LAYOUT_FIX_WIDTH)))
        {
            continue;
        }
        if (FXButton* button = dynamic_cast<FXButton*>(child))
        {
            if (!(button->getButtonStyle() & BUTTON_TOOLBAR))
            {
                buttons.push_back(control);
            }
        }
        else if ((dynamic_cast<FXCheckButton*>(child) || dynamic_cast<FXRadioButton*>(child)) &&
                 xf_fixedpalette(child))
        {
            toggles.push_back(control);
        }
    }
    const FXint buttonPad = 10, togglePad = 1;
    for (int pass = 0; pass < 2; pass++)
    {
        std::vector<FXLabel*>& group = pass ? toggles : buttons;
        if (group.size() < 2)
        {
            continue;
        }
        std::vector<FXint> natural;
        FXint widest = 0;
        for (FXLabel* control : group)
        {
            natural.push_back(control->getDefaultWidth() - control->getPadLeft() - control->getPadRight());
            widest = FXMAX(widest, natural.back());
        }
        for (size_t i = 0; i < group.size(); i++)
        {
            FXint left = pass ? togglePad : buttonPad + (widest - natural[i]) / 2;
            FXint right = pass ? togglePad + widest - natural[i] : 2 * buttonPad + widest - natural[i] - left;
            if (group[i]->getPadLeft() != left || group[i]->getPadRight() != right)
            {
                group[i]->setPadLeft(left);
                group[i]->setPadRight(right);
            }
        }
    }
}


void xf_dialogcolors(FXWindow* window)
{
    xf_widgetcolors(window, DialogColors::background, DialogColors::field, DialogColors::text,
                    DialogColors::outline, DialogColors::accent, DialogColors::text);
    // Clickable controls use the field colour so they stand out from the dialog background
    if (dynamic_cast<FXButton*>(window) || dynamic_cast<FXToggleButton*>(window) ||
        dynamic_cast<FXMenuButton*>(window) || dynamic_cast<FXArrowButton*>(window))
    {
        window->setBackColor(DialogColors::field);
    }
    if (IconList* list = dynamic_cast<IconList*>(window))
    {
        list->setBackgroundEffect("");
        list->setHighlightColor(DialogColors::field);
    }
    if (FXScrollBar* bar = dynamic_cast<FXScrollBar*>(window))
    {
        bar->setUserData(xf_dialogscrollbartag());
    }
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
    {
        xf_dialogcolors(child);
    }
    xf_equalizecontrols(window);
    FXPopup* popup = NULL;
    // FXOptionMenu copies the selected option's text colour when the selection changes.
    if (FXOptionMenu* options = dynamic_cast<FXOptionMenu*>(window)) popup = options->getMenu();
    if (FXMenuButton* button = dynamic_cast<FXMenuButton*>(window)) popup = button->getMenu();
    if (FXMenuTitle* title = dynamic_cast<FXMenuTitle*>(window)) popup = title->getMenu();
    if (FXMenuCascade* cascade = dynamic_cast<FXMenuCascade*>(window)) popup = cascade->getMenu();
    if (popup) xf_dialogcolors(popup);
}


// Apply a bar color to a bar and its children that use the base color
// Text fields, lists, breadcrumbs and tabs keep their own colors
void xf_shadebar(FXWindow* w, FXColor color)
{
    if (!w)
    {
        return;
    }

    FXColor base = w->getApp()->getBaseColor();
    if (w->getBackColor() == base)
    {
        w->setBackColor(color);
    }

    if (w->isMemberOf(FXMETACLASS(FXTextField)) || w->isMemberOf(FXMETACLASS(FXComboBox)) ||
        w->isMemberOf(FXMETACLASS(FXScrollArea)) || w->isMemberOf(FXMETACLASS(FXMenuPane)))
    {
        return;
    }

    FXString classname = w->getClassName();
    if ((classname == "PathLinker") || (classname == "TabButtons") || (classname == "ComboBox"))
    {
        return;
    }

    for (FXWindow* child = w->getFirst(); child; child = child->getNext())
    {
        xf_shadebar(child, color);
    }
}


// Clamp a stored screen resolution to the supported range (S8-019, H-38). A hand-edited or older
// profile can hold a value the Preferences spinner never offers.
FXint xf_repairedscreenres(FXint stored)
{
    return FXCLAMP(SCALEMIN, stored, SCALEMAX);
}


// Integer interface scale for a screen resolution, never zero: the menu painters divide by it
FXint xf_integerscale(FXint resolution)
{
    return FXMAX(1, (FXint)round(xf_repairedscreenres(resolution) / 100.0));
}
