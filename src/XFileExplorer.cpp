#include "config.h"
#include "config.h"
#include "i18n.h"

#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
#include <algorithm>
#include <cmath>

#include <fx.h>
#include <mntent.h>
#include <fxkeys.h>
#include <FXPNGIcon.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>

#include "AppLogger.h"
#include "BackgroundImage.h"
#include "Preview.h"
#include "RemoteDirectory.h"
#include "ArchiveDirectory.h"
#include "xfedefs.h"
#include "icons.h"
#include "xfeutils.h"
#include "startupnotification.h"
#include "File.h"
#include "FileList.h"
#include "FileDict.h"
#include "Preferences.h"
#include "FilePanel.h"
#include "InputDialog.h"
#include "HistInputDialog.h"
#include "DirPanel.h"
#include "MessageBox.h"
#include "TextWindow.h"
#include "CommandWindow.h"
#include "ExtractProgress.h"
#include "Properties.h"
#include "Places.h"
#include "FileDialog.h"
#include "help.h"
#include "DirHistBox.h"
#include "FileSearch.h"
#include "XFileExplorer.h"
#include "Theme.h"
#include "CustomActionsUI.h"
#include "Transfer.h"
#include "ProfileBackup.h"


// Number of toolbars
#define NB_TOOLBARS     5

// Address bar length

// Global variables
FXString clipboard = "";

// Run history
int RunNum = 0;
char RunHistory[RUN_HIST_SIZE][MAX_COMMAND_SIZE];

// Open history
char OpenHistory[OPEN_HIST_SIZE][MAX_COMMAND_SIZE];
int OpenNum = 0;

// Filter history
char FilterHistory[FILTER_HIST_SIZE][MAX_PATTERN_SIZE];
int FilterNum = 0;

// Search history
char FindHistory[FIND_HIST_SIZE][MAX_FIND_SIZE];
int FindNum = 0;

// Server history
char ServerHistory[SERVER_HIST_SIZE][MAX_SERVER_SIZE];
int ServerNum = 0;

// Share history
char ShareHistory[SHARE_HIST_SIZE][MAX_SHARE_SIZE];
int ShareNum = 0;

// Domain history
char DomainHistory[DOMAIN_HIST_SIZE][MAX_DOMAIN_SIZE];
int DomainNum = 0;

// User history
char UserHistory[USER_HIST_SIZE][MAX_USER_SIZE];
int UserNum = 0;


// External global variables
extern char** args;
extern FXString homedir;
extern FXString xdgdatahome;
extern FXString xdgconfighome;
extern FXString execpath;
extern char** environ;

// Main window
extern FXMainWindow* mainWindow;

#if defined(linux)
extern FXStringDict* fsdevices;
extern FXStringDict* updevices;
#endif


class MainToolBar : public ThemeToolBar
{
    FXDECLARE(MainToolBar)
    class ButtonTarget : public FXObject
    {
        MainToolBar* toolbar;
        FXObject* target;
    public:
        ButtonTarget(MainToolBar* bar, FXObject* original) : toolbar(bar), target(original) {}
        long handle(FXObject*, FXSelector, void*) override;
    };
    struct Entry
    {
        FXWindow* button;
        FXWindow* item;
        FXObject* target;
        ButtonTarget* eventTarget;
        FXIcon* originalIcon;
        FXIcon* scaledIcon;
        bool separator;
    };
    std::vector<Entry> entries;
    XFileExplorer* owner = NULL;
    FXToolBarGrip* grip = NULL;
    FXMenuPane* menu = NULL;
    FXMenuButton* overflow = NULL;
    FXint iconSize = 0;

    static FXint widthOf(FXWindow* widget)
    {
        return widget->getLayoutHints() & LAYOUT_FIX_WIDTH ? widget->getWidth() : widget->getDefaultWidth();
    }

    static FXint heightOf(FXWindow* widget)
    {
        return widget->getLayoutHints() & LAYOUT_FIX_HEIGHT ? widget->getHeight() : widget->getDefaultHeight();
    }

    bool horizontal() const
    {
        return getDockingSide() == LAYOUT_SIDE_TOP || getDockingSide() == LAYOUT_SIDE_BOTTOM;
    }

    FXint naturalWidth()
    {
        FXint width = getPadLeft() + getPadRight() + 2 * getBorderWidth();
        if (grip) width += widthOf(grip);
        for (const Entry& entry : entries) width += widthOf(entry.button) + getHSpacing();
        return width;
    }

    FXint minimumWidth()
    {
        return getPadLeft() + getPadRight() + 2 * getBorderWidth() +
               (grip ? widthOf(grip) + getHSpacing() : 0) + overflow->getDefaultWidth();
    }

protected:
    MainToolBar() {}

public:
    enum
    {
        ID_COMMAND = ThemeToolBar::ID_LAST,
        ID_SIZE_16 = ID_COMMAND + 256,
        ID_SIZE_24,
        ID_SIZE_32,
        ID_LAST
    };

    MainToolBar(FXComposite* parent, FXComposite* shell, FXuint opts) :
        ThemeToolBar(parent, shell, opts)
    {
        if (horizontal()) setLayoutHints(getLayoutHints() & ~LAYOUT_DOCK_NEXT);
    }

    ~MainToolBar()
    {
        for (Entry& entry : entries)
        {
            if (FXButton* button = dynamic_cast<FXButton*>(entry.button))
            {
                button->setTarget(entry.target);
                button->setIcon(entry.originalIcon);
            }
            if (FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(entry.item))
                if (command->getIcon()) command->setIcon(entry.originalIcon);
            delete entry.scaledIcon;
            delete entry.eventTarget;
        }
        delete overflow;
        delete menu;
    }

    void initialize(XFileExplorer* window, bool panelControls = false)
    {
        owner = window;
        menu = new FXMenuPane(this, POPUP_SHRINKWRAP);
        for (FXWindow* child = getFirst(); child; child = child->getNext())
        {
            if (FXToolBarGrip* handle = dynamic_cast<FXToolBarGrip*>(child))
            {
                grip = handle;
                continue;
            }
            FXButton* button = dynamic_cast<FXButton*>(child);
            FXArrowButton* arrow = dynamic_cast<FXArrowButton*>(child);
            FXObject* target = child->getTarget();
            FXWindow* item = NULL;
            if (button || arrow)
            {
                FXString text = button ? button->getTipText() : arrow->getTipText();
                text.substitute("&", "&&");
                FXSelector selector = ID_COMMAND + entries.size();
                const FXSelector command = child->getSelector();
                const bool radio = panelControls &&
                    (dynamic_cast<XFileExplorer*>(child->getTarget()) ||
                     command == FilePanel::ID_SHOW_BIG_ICONS || command == FilePanel::ID_SHOW_THUMBNAILS ||
                     command == FilePanel::ID_SHOW_DETAILS);
                item = radio ?
                    static_cast<FXWindow*>(new FXMenuRadio(menu, text, this, selector)) :
                    static_cast<FXWindow*>(new FXMenuCommand(menu, text, button ? button->getIcon() : NULL,
                                                           this, selector));
            }
            else if (dynamic_cast<FXVerticalSeparator*>(child))
                item = new FXMenuSeparator(menu);
            ButtonTarget* eventTarget = button || arrow ? new ButtonTarget(this, target) : NULL;
            if (button) button->setTarget(eventTarget);
            if (arrow) arrow->setTarget(eventTarget);
            entries.push_back({child, item, target, eventTarget, button ? button->getIcon() : NULL, NULL,
                               !button && !arrow});
        }
        overflow = new FXMenuButton(this, ">>\t" + FXString(_("More toolbar commands")), NULL, menu,
                                   MENUBUTTON_DOWN | BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y);
        overflow->hide();
    }

    void setIconSize(FXint size)
    {
        size = FXCLAMP(8, size, 64);
        for (Entry& entry : entries)
        {
            if (!entry.originalIcon) continue;
            FXIcon* scaled = xf_toolbaricon(getApp(), entry.originalIcon, size);
            FXIcon* icon = scaled ? scaled : entry.originalIcon;
            if (FXButton* button = dynamic_cast<FXButton*>(entry.button)) button->setIcon(icon);
            if (FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(entry.item))
                if (command->getIcon()) command->setIcon(icon);
            delete entry.scaledIcon;
            entry.scaledIcon = scaled;
        }
        // Dock sites retain old coordinates even after their toolbars shrink.
        if (iconSize && iconSize != size && isDocked())
        {
            if (horizontal()) move(0, getY());
            else move(getX(), 0);
        }
        iconSize = size;
        recalc();
        if (getParent()) getParent()->recalc();
    }

    FXint getDefaultWidth() override
    {
        if (!menu) return ThemeToolBar::getDefaultWidth();
        if (!horizontal())
        {
            FXint width = grip ? widthOf(grip) : 0;
            for (const Entry& entry : entries) width = FXMAX(width, widthOf(entry.button));
            return width + getPadLeft() + getPadRight() + 2 * getBorderWidth();
        }
        FXDockSite* dock = dynamic_cast<FXDockSite*>(getParent());
        if (!dock) return naturalWidth();

        FXWindow* first = this;
        while (first->getPrev() && !(first->getLayoutHints() & LAYOUT_DOCK_NEXT))
            first = first->getPrev();
        std::vector<FXWindow*> row;
        FXint required = 0;
        for (FXWindow* child = first; child; child = child->getNext())
        {
            if (!child->shown()) continue;
            if (!row.empty() && (child->getLayoutHints() & LAYOUT_DOCK_NEXT)) break;
            MainToolBar* bar = dynamic_cast<MainToolBar*>(child);
            if (!row.empty()) required += dock->getHSpacing();
            required += bar && bar->menu ? bar->naturalWidth() : widthOf(child);
            row.push_back(child);
        }
        FXint shortage = FXMAX(0, required - dock->getWidth() + dock->getPadLeft() +
                                  dock->getPadRight() + 2 * dock->getBorderWidth());
        // Keep the earlier toolbar groups intact before overflowing later groups.
        for (auto it = row.rbegin(); it != row.rend(); ++it)
        {
            MainToolBar* bar = dynamic_cast<MainToolBar*>(*it);
            if (!bar || !bar->menu) continue;
            FXint width = bar->naturalWidth();
            FXint reduction = FXMIN(shortage, FXMAX(0, width - bar->minimumWidth()));
            if (bar == this) return width - reduction;
            shortage -= reduction;
        }
        return naturalWidth();
    }

    FXint getDefaultHeight() override
    {
        if (!menu) return ThemeToolBar::getDefaultHeight();
        FXint height = grip ? heightOf(grip) : 0;
        if (horizontal())
        {
            height = FXMAX(height, overflow->getDefaultHeight());
            for (const Entry& entry : entries) height = FXMAX(height, heightOf(entry.button));
        }
        else
            for (const Entry& entry : entries) height += heightOf(entry.button) + getVSpacing();
        return height + getPadTop() + getPadBottom() + 2 * getBorderWidth();
    }

    void layout() override
    {
        if (!menu) { ThemeToolBar::layout(); return; }
        if (!horizontal())
        {
            for (const Entry& entry : entries) entry.button->show();
            overflow->hide();
            ThemeToolBar::layout();
            return;
        }
        const FXint top = getPadTop() + getBorderWidth();
        const FXint height = FXMAX(1, getHeight() - top - getPadBottom() - getBorderWidth());
        FXint x = getPadLeft() + getBorderWidth();
        if (grip)
        {
            grip->position(x, top, widthOf(grip), height);
            x += widthOf(grip) + getHSpacing();
        }
        const FXint right = getWidth() - getPadRight() - getBorderWidth();
        const bool more = naturalWidth() > getWidth();
        const FXint overflowX = FXMAX(x, right - overflow->getDefaultWidth());
        const FXint limit = more ? overflowX - getHSpacing() : right;
        unsigned visible = 0;
        FXint end = x;
        while (visible < entries.size() && end + widthOf(entries[visible].button) <= limit)
        {
            end += widthOf(entries[visible].button) + getHSpacing();
            ++visible;
        }
        while (visible && entries[visible - 1].separator) --visible;
        bool haveCommand = false;
        FXWindow* pendingSeparator = NULL;
        for (unsigned i = 0; i < entries.size(); ++i)
        {
            const Entry& entry = entries[i];
            if (entry.item) entry.item->hide();
            if (i < visible)
            {
                const bool fill = entry.button->getLayoutHints() & LAYOUT_FILL_Y;
                const FXint itemHeight = fill ? height : FXMIN(height, heightOf(entry.button));
                entry.button->show();
                entry.button->position(x, top + (height - itemHeight) / 2,
                                       widthOf(entry.button), itemHeight);
                x += widthOf(entry.button) + getHSpacing();
            }
            else
            {
                entry.button->hide();
                if (!entry.item) continue;
                if (entry.separator)
                {
                    if (haveCommand) pendingSeparator = entry.item;
                }
                else
                {
                    if (pendingSeparator) pendingSeparator->show();
                    pendingSeparator = NULL;
                    entry.item->show();
                    haveCommand = true;
                }
            }
        }
        menu->recalc();
        if (more)
        {
            overflow->show();
            overflow->position(overflowX, top, overflow->getDefaultWidth(), height);
        }
        else overflow->hide();
        flags &= ~FLAG_DIRTY;
    }

    long onCommand(FXObject* sender, FXSelector selector, void* pointer)
    {
        FXWindow* button = entries[FXSELID(selector) - ID_COMMAND].button;
        return button->getTarget()->handle(sender, FXSEL(SEL_COMMAND, button->getSelector()), pointer);
    }

    long onUpdate(FXObject* sender, FXSelector selector, void* pointer)
    {
        FXWindow* button = entries[FXSELID(selector) - ID_COMMAND].button;
        if (FXMenuRadio* item = dynamic_cast<FXMenuRadio*>(sender))
            item->setRadioColor(item->getBackColor());
        if (!button->getTarget()->tryHandle(sender, FXSEL(SEL_UPDATE, button->getSelector()), pointer))
            sender->handle(this, FXSEL(SEL_COMMAND, button->isEnabled() ? ID_ENABLE : ID_DISABLE), pointer);
        return 1;
    }

    long onMouseWheel(FXObject* sender, FXSelector selector, void* pointer)
    {
        FXEvent* event = static_cast<FXEvent*>(pointer);
        if (!(event->state & CONTROLMASK)) return 0;
        owner->zoomMainToolbars(event->code > 0 ? 1 : -1);
        return 1;
    }

    long onContextMenu(FXObject*, FXSelector, void* pointer)
    {
        const FXEvent* event = static_cast<const FXEvent*>(pointer);
        if (event->moved) return 1;

        FXMenuPane popup(owner);
        xf_dockmenuitems(&popup, this);
        new FXMenuSeparator(&popup);
        new FXMenuCaption(&popup, _("Icon Sizes"));
        new FXMenuRadio(&popup, _("16 px"), this, ID_SIZE_16);
        new FXMenuRadio(&popup, _("24 px"), this, ID_SIZE_24);
        new FXMenuRadio(&popup, _("32 px"), this, ID_SIZE_32);
        xf_windowcolors(&popup);
        popup.create();
        popup.popup(NULL, event->root_x, event->root_y);
        popup.forceRefresh();
        getApp()->runModalWhileShown(&popup);
        return 1;
    }

    long onCmdIconSize(FXObject*, FXSelector selector, void*)
    {
        const FXint size = 16 + (FXSELID(selector) - ID_SIZE_16) * 8;
        if (size != xf_toolbariconsize(getApp(), "maintoolbariconsize"))
        {
            getApp()->reg().writeIntEntry("SETTINGS", "maintoolbariconsize", size);
            owner->setMainToolbarIconSize(size);
            if (!getApp()->reg().write())
                MessageBox::error(owner, BOX_OK, _("Settings"),
                                  _("Your settings could not be saved. Check the settings folder permissions."));
        }
        return 1;
    }

    long onUpdIconSize(FXObject* sender, FXSelector selector, void*)
    {
        FXMenuRadio* radio = static_cast<FXMenuRadio*>(sender);
        radio->setRadioColor(radio->getBackColor());
        const FXint size = 16 + (FXSELID(selector) - ID_SIZE_16) * 8;
        radio->setCheck(size == xf_toolbariconsize(getApp(), "maintoolbariconsize"));
        return 1;
    }
};

long MainToolBar::ButtonTarget::handle(FXObject* sender, FXSelector selector, void* pointer)
{
    if (FXSELTYPE(selector) == SEL_MOUSEWHEEL)
        return toolbar->onMouseWheel(sender, selector, pointer);
    return target ? target->handle(sender, selector, pointer) : 0;
}

FXDEFMAP(MainToolBar) MainToolBarMap[] =
{
    FXMAPFUNCS(SEL_COMMAND, MainToolBar::ID_COMMAND, MainToolBar::ID_SIZE_16 - 1, MainToolBar::onCommand),
    FXMAPFUNCS(SEL_UPDATE, MainToolBar::ID_COMMAND, MainToolBar::ID_SIZE_16 - 1, MainToolBar::onUpdate),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, MainToolBar::ID_TOOLBARGRIP, MainToolBar::onContextMenu),
    FXMAPFUNC(SEL_MOUSEWHEEL, 0, MainToolBar::onMouseWheel),
    FXMAPFUNCS(SEL_COMMAND, MainToolBar::ID_SIZE_16, MainToolBar::ID_SIZE_32, MainToolBar::onCmdIconSize),
    FXMAPFUNCS(SEL_UPDATE, MainToolBar::ID_SIZE_16, MainToolBar::ID_SIZE_32, MainToolBar::onUpdIconSize)
};
FXIMPLEMENT(MainToolBar, ThemeToolBar, MainToolBarMap, ARRAYNUMBER(MainToolBarMap))


void XFileExplorer::setMainToolbarIconSize(FXint size)
{
    size = xf_zoomiconsize(size, getApp()->reg().readIntEntry("SETTINGS", "main_toolbar_zoom_step", 0));
    if (generaltoolbar) static_cast<MainToolBar*>(generaltoolbar)->setIconSize(size);
    if (toolstoolbar) static_cast<MainToolBar*>(toolstoolbar)->setIconSize(size);
    if (paneltoolbar) static_cast<MainToolBar*>(paneltoolbar)->setIconSize(size);
    if (topdock)
    {
        topdock->recalc();
        topdock->layout();
    }
    recalc();
    if (id()) layout();
}

void XFileExplorer::zoomMainToolbars(FXint delta)
{
    FXint step = FXCLAMP(-3, getApp()->reg().readIntEntry("SETTINGS", "main_toolbar_zoom_step", 0) + delta, 3);
    if (delta == 0) step = 0;
    getApp()->reg().writeIntEntry("SETTINGS", "main_toolbar_zoom_step", step);
    setMainToolbarIconSize(xf_toolbariconsize(getApp(), "maintoolbariconsize"));
}

long XFileExplorer::onCmdMainToolbarZoom(FXObject*, FXSelector sel, void*)
{
    const FXint delta = FXSELID(sel) == ID_MAIN_TOOLBAR_ZOOM_RESET ? 0 :
                        FXSELID(sel) == ID_MAIN_TOOLBAR_ZOOM_IN ? 1 : -1;
    zoomMainToolbars(delta);
    return 1;
}

long XFileExplorer::onUpdMainToolbarZoom(FXObject* sender, FXSelector sel, void*)
{
    const FXint step = FXCLAMP(-3, getApp()->reg().readIntEntry("SETTINGS", "main_toolbar_zoom_step", 0), 3);
    const FXint id = FXSELID(sel);
    const FXbool enabled = id == ID_MAIN_TOOLBAR_ZOOM_RESET ? step != 0 :
                           id == ID_MAIN_TOOLBAR_ZOOM_IN ? step < 3 : step > -3;
    sender->handle(this, FXSEL(SEL_COMMAND, enabled ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}

// Helper function to draw a toolbar separator
static void toolbarSeparator(FXToolBar* tb)
{
#define SEP_SPACE    1
    new FXFrame(tb, LAYOUT_CENTER_Y | LAYOUT_LEFT | LAYOUT_FIX_WIDTH | LAYOUT_FIX_HEIGHT, 0, 0, SEP_SPACE);
    new FXVerticalSeparator(tb, LAYOUT_SIDE_TOP | LAYOUT_CENTER_Y | SEPARATOR_GROOVE | LAYOUT_FILL_Y);
    new FXFrame(tb, LAYOUT_CENTER_Y | LAYOUT_LEFT | LAYOUT_FIX_WIDTH | LAYOUT_FIX_HEIGHT, 0, 0, SEP_SPACE);
}

class PortableSettingsConflictDialog : public DialogBox
{
    FXDECLARE(PortableSettingsConflictDialog)
protected:
    PortableSettingsConflictDialog() {}
public:
    enum { ID_QUIT_WITHOUT_SAVING = DialogBox::ID_LAST };

    PortableSettingsConflictDialog(FXWindow* owner, const FXString& problem) :
        DialogBox(owner, _("Portable settings changed"), DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE)
    {
        FXVerticalFrame* content = new FXVerticalFrame(this, LAYOUT_FILL_X | LAYOUT_FILL_Y);
        new FXLabel(content,
                    _("The portable settings changed outside this window or could not be checked.\n"
                      "Changes made in this window will not be saved, to protect the settings on disk.\n"
                      "Finish copying before restarting. Unsaved changes in this window will be lost.\n\n") + problem,
                    NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
        FXHorizontalFrame* buttons = new DialogButtonBox(content, LAYOUT_FILL_X | PACK_UNIFORM_WIDTH);
        new FXButton(buttons, _("&Restart Now"), NULL, this, ID_ACCEPT, BUTTON_NORMAL | LAYOUT_RIGHT);
        new FXButton(buttons, _("&Quit Without Saving"), NULL, this, ID_QUIT_WITHOUT_SAVING,
                     BUTTON_NORMAL | LAYOUT_RIGHT);
        new FXButton(buttons, _("&Keep Running"), NULL, this, ID_CANCEL,
                     BUTTON_NORMAL | BUTTON_DEFAULT | BUTTON_INITIAL | LAYOUT_RIGHT);
    }

    long onQuitWithoutSaving(FXObject*, FXSelector, void*)
    {
        getApp()->stopModal(this, 2);
        hide();
        return 1;
    }
};

FXDEFMAP(PortableSettingsConflictDialog) PortableSettingsConflictDialogMap[] =
{
    FXMAPFUNC(SEL_COMMAND, PortableSettingsConflictDialog::ID_QUIT_WITHOUT_SAVING,
              PortableSettingsConflictDialog::onQuitWithoutSaving)
};
FXIMPLEMENT(PortableSettingsConflictDialog, DialogBox, PortableSettingsConflictDialogMap,
            ARRAYNUMBER(PortableSettingsConflictDialogMap))

static bool restartWithPortableSettings(FXString& problem)
{
    if (execpath.empty() || !args || !args[0])
    {
        problem = _("The application launch command is unavailable.");
        return false;
    }
    const char* appimage = getenv("APPIMAGE");
    FXString executable = appimage && *appimage ? FXString(appimage) : execpath;
    std::vector<char> executableArgument(executable.text(), executable.text() + executable.length() + 1);
    std::vector<char*> arguments;
    arguments.push_back(executableArgument.data());
    for (char** item = args + 1; *item; ++item) { arguments.push_back(*item); }
    arguments.push_back(NULL);

    // Keep this window open until the replacement confirms it created its window.
    int channel[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, channel) != 0)
    {
        problem = strerror(errno);
        return false;
    }
    for (int i = 0; i < 2; ++i)
    {
        if (channel[i] > STDERR_FILENO) { continue; }
        int descriptor = fcntl(channel[i], F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
        if (descriptor < 0)
        {
            int failure = errno;
            close(channel[0]);
            close(channel[1]);
            problem = strerror(failure);
            return false;
        }
        close(channel[i]);
        channel[i] = descriptor;
    }
    FXString readyVariable = "SWORDFISH_PORTABLE_RESTART_FD=" + FXStringVal(channel[1]);
    std::vector<char> readyEnvironment(readyVariable.text(), readyVariable.text() + readyVariable.length() + 1);
    std::vector<char*> environment;
    const char resumePrefix[] = "SWORDFISH_RESUME_SESSION=";
    const char readyPrefix[] = "SWORDFISH_PORTABLE_RESTART_FD=";
    for (char** item = environ; *item; ++item)
    {
        if (strncmp(*item, resumePrefix, sizeof(resumePrefix) - 1) != 0 &&
            strncmp(*item, readyPrefix, sizeof(readyPrefix) - 1) != 0)
            environment.push_back(*item);
    }
    environment.push_back(readyEnvironment.data());
    environment.push_back(NULL);
    pid_t child = fork();
    if (child == 0)
    {
        close(channel[0]);
        if (fcntl(channel[1], F_SETFD, 0) == 0)
            execve(executable.text(), arguments.data(), environment.data());
        int failure = errno;
        size_t sent = 0;
        while (sent < sizeof(failure))
        {
            ssize_t count = send(channel[1], reinterpret_cast<const char*>(&failure) + sent,
                                 sizeof(failure) - sent, MSG_NOSIGNAL);
            if (count < 0 && errno == EINTR) { continue; }
            if (count <= 0) { break; }
            sent += count;
        }
        _exit(EXIT_FAILURE);
    }
    if (child < 0)
    {
        int failure = errno;
        close(channel[0]);
        close(channel[1]);
        problem = strerror(failure);
        return false;
    }
    close(channel[1]);

    int status = 0;
    size_t received = 0;
    FXlong deadline = FXThread::time() + 30000000000LL;
    while (received < sizeof(status))
    {
        FXlong remaining = deadline - FXThread::time();
        if (remaining <= 0)
        {
            problem = _("The replacement did not open a window in time. It may still be starting.");
            close(channel[0]);
            return false;
        }
        struct pollfd descriptor = {channel[0], POLLIN, 0};
        int ready = poll(&descriptor, 1, static_cast<int>((remaining + 999999) / 1000000));
        if (ready < 0 && errno == EINTR) { continue; }
        if (ready == 0) { continue; }
        if (ready < 0)
        {
            problem = strerror(errno);
            close(channel[0]);
            return false;
        }
        ssize_t count = read(channel[0], reinterpret_cast<char*>(&status) + received, sizeof(status) - received);
        if (count < 0 && errno == EINTR) { continue; }
        if (count < 0)
        {
            problem = strerror(errno);
            close(channel[0]);
            return false;
        }
        if (!count)
        {
            problem = _("The replacement did not open a window.");
            close(channel[0]);
            waitpid(child, NULL, WNOHANG);
            return false;
        }
        received += count;
    }
    close(channel[0]);
    if (status)
    {
        waitpid(child, NULL, WNOHANG);
        problem = strerror(status);
        return false;
    }
    return true;
}


// Custom MenuPane class that can detect if a menu is open

FXDEFMAP(MenuPane) MenuPaneMap[] =
{
  FXMAPFUNC(SEL_MAP,   0, MenuPane::onMap),
  FXMAPFUNC(SEL_UNMAP, 0, MenuPane::onUnmap),
};


FXIMPLEMENT(MenuPane, FXMenuPane,
            MenuPaneMap,
            ARRAYNUMBER(MenuPaneMap))


static void deleteScriptSubmenus(FXMenuPane* menu)
{
    for (FXWindow* child = menu->getFirst(); child; child = child->getNext())
    {
        FXMenuCascade* cascade = dynamic_cast<FXMenuCascade*>(child);
        if (!cascade) continue;
        FXMenuPane* submenu = dynamic_cast<FXMenuPane*>(cascade->getMenu());
        if (!submenu) continue;
        deleteScriptSubmenus(submenu);
        cascade->setMenu(NULL);
        delete submenu;
    }
}


void MenuPane::popup(FXWindow* grabto, FXint x, FXint y, FXint w, FXint h)
{
    // Delete menu items
    deleteScriptSubmenus(this);
    while (this->getFirst())
    {
        delete this->getFirst();
    }

    // Add fixed menu items
    FXMenuCommand* mc = new FXMenuCommand(this, _("&Go to Script Folder"), minigotodiricon,
                                          ((XFileExplorer*)mainWindow)->getLeftPanel()->getCurrent(),
                                          FilePanel::ID_GO_SCRIPTDIR);
    mc->create();
    FXMenuSeparator* ms = new FXMenuSeparator(this);
    ms-> create();

    // Add script menu items
    FXString scriptpath = xf_scriptpath();
    ((XFileExplorer*)mainWindow)->readScriptDir(((XFileExplorer*)mainWindow), this, scriptpath);
    xf_windowcolors(this);
    themeImproveMenuContrast(this);
    FXMenuPane::popup(grabto, x, y, w, h);
}

long MenuPane::onMap(FXObject*, FXSelector, void*)
{
    // Menu is open
    open = true;
    return FXMenuPane::onMap(this, 0, nullptr);
}

long MenuPane::onUnmap(FXObject*, FXSelector, void*)
{
    // Menu is closed
    open = false;

    return FXMenuPane::onUnmap(this, 0, nullptr);
}


// Map
FXDEFMAP(XFileExplorer) XFileExplorerMap[] =
{
    FXMAPFUNCS(SEL_COMMAND, XFileExplorer::ID_MAIN_TOOLBAR_ZOOM_OUT,
               XFileExplorer::ID_MAIN_TOOLBAR_ZOOM_IN, XFileExplorer::onCmdMainToolbarZoom),
    FXMAPFUNCS(SEL_UPDATE, XFileExplorer::ID_MAIN_TOOLBAR_ZOOM_OUT,
               XFileExplorer::ID_MAIN_TOOLBAR_ZOOM_IN, XFileExplorer::onUpdMainToolbarZoom),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_TOGGLE_STATUS, XFileExplorer::onCmdToggleStatus),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_RUN, XFileExplorer::onCmdRun),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_SU, XFileExplorer::onCmdSu),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_CONNECT_TO_SERVER, XFileExplorer::onCmdConnectToServer),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_COPY, XFileExplorer::onCmdFileCopyClp),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_COPYNAME, XFileExplorer::onCmdFileCopyName),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_CUT, XFileExplorer::onCmdFileCutClp),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_ADDCOPY, XFileExplorer::onCmdFileAddCopyClp),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_ADDCUT, XFileExplorer::onCmdFileAddCutClp),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_PASTE, XFileExplorer::onCmdFilePasteClp),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_RENAME, XFileExplorer::onCmdFileRename),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_COPYTO, XFileExplorer::onCmdFileCopyto),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_MOVETO, XFileExplorer::onCmdFileMoveto),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_SYMLINK, XFileExplorer::onCmdFileSymlink),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_PROPERTIES, XFileExplorer::onCmdFileProperties),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_DELETE, XFileExplorer::onCmdFileDelete),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_TRASH, XFileExplorer::onCmdFileTrash),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_RESTORE, XFileExplorer::onCmdFileRestore),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_QUIT, XFileExplorer::onQuit),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_HELP, XFileExplorer::onCmdHelp),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_ABOUT, XFileExplorer::onCmdAbout),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_PROJECT_WEBSITE, XFileExplorer::onCmdProjectWebsite),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_ASSOC, XFileExplorer::onCmdFileAssoc),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_REFRESH, XFileExplorer::onCmdRefresh),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_THEME_REQUEST, XFileExplorer::onThemeRequest),
    FXMAPFUNC(SEL_TIMEOUT, XFileExplorer::ID_PORTABLE_SETTINGS_CHECK, XFileExplorer::onPortableSettingsCheck),
    FXMAPFUNC(SEL_TIMEOUT, XFileExplorer::ID_BACKUP_CHECK, XFileExplorer::onBackupCheck),
    FXMAPFUNC(SEL_CHORE, XFileExplorer::ID_STARTUP_IDLE, XFileExplorer::onStartupIdle),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_EMPTY_TRASH, XFileExplorer::onCmdEmptyTrash),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_TRASH_SIZE, XFileExplorer::onCmdTrashSize),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_XTERM, XFileExplorer::onCmdXTerm),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_EDIT_ADDRESS, XFileExplorer::onCmdEditAddress),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_PREFS, XFileExplorer::onCmdPrefs),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_USER_MANUAL, XFileExplorer::onCmdUserManual),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_THEME_MANUAL, XFileExplorer::onCmdUserManual),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_INTEGRATION, XFileExplorer::onCmdIntegration),
    FXMAPFUNC(SEL_TIMEOUT, XFileExplorer::ID_WELCOME, XFileExplorer::onWelcome),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_HORZ_PANELS, XFileExplorer::onCmdHorzVertPanels),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_EQUAL_PANELS, XFileExplorer::onCmdEqualPanels),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_VERT_PANELS, XFileExplorer::onCmdHorzVertPanels),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_SHOW_ONE_PANEL, XFileExplorer::onCmdShowPanels),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_SHOW_TWO_PANELS, XFileExplorer::onCmdShowPanels),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_SHOW_FOLDERS_ONE_PANEL, XFileExplorer::onCmdShowPanels),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_SHOW_FOLDERS_TWO_PANELS, XFileExplorer::onCmdShowPanels),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_SYNCHRONIZE_PANELS, XFileExplorer::onCmdSynchronizePanels),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_SWITCH_PANELS, XFileExplorer::onCmdSwitchPanels),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_RESTART, XFileExplorer::onCmdRestart),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_NEW_WIN, XFileExplorer::onCmdNewWindow),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_ADD_BOOKMARK, XFileExplorer::onCmdAddBookmark),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_REMOVE_ALL_BOOKMARKS, XFileExplorer::onCmdRemoveAllBookmarks),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_BOOKMARK, XFileExplorer::onCmdGotoBookmark),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_REBUILD_BOOKMARKS_MENU, XFileExplorer::onCmdRebuildBookmarksMenu),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_MANAGE_BOOKMARKS, XFileExplorer::onUpdBookmarksMenu),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_BOOKMARK_SELECTED, XFileExplorer::onCmdBookmarkSelected),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_BOOKMARK_SELECTED, XFileExplorer::onUpdBookmarkSelected),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_ADD_TAB_GROUP, XFileExplorer::onCmdAddTabGroup),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_TAB_GROUP, XFileExplorer::onCmdOpenTabGroup),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_MANAGE_BOOKMARKS, XFileExplorer::onCmdManageBookmarks),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_DIR_UP, XFileExplorer::onCmdDirUp),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_DIR_BACK, XFileExplorer::onCmdDirBack),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_DIR_FORWARD, XFileExplorer::onCmdDirForward),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_DIR_BACK_HIST, XFileExplorer::onCmdDirBackHist),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_DIR_FORWARD_HIST, XFileExplorer::onCmdDirForwardHist),
    FXMAPFUNC(SEL_KEYPRESS, 0, XFileExplorer::onKeyPress),
    FXMAPFUNC(SEL_KEYRELEASE, 0, XFileExplorer::onKeyRelease),
    FXMAPFUNC(SEL_SIGNAL, XFileExplorer::ID_HARVEST, XFileExplorer::onSigHarvest),
    FXMAPFUNC(SEL_TIMEOUT, XFileExplorer::ID_NOTICE_TIMEOUT, XFileExplorer::onNoticeTimeout),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_NETWORK_UNMOUNTED, XFileExplorer::onNetworkUnmounted),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_PREPARE_UNMOUNT, XFileExplorer::onPrepareUnmount),
    FXMAPFUNC(SEL_SIGNAL, XFileExplorer::ID_QUIT, XFileExplorer::onQuit),
    FXMAPFUNC(SEL_CLOSE, 0, XFileExplorer::onQuit),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_SEARCH, XFileExplorer::onCmdFileSearch),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_UNDO, XFileExplorer::onCmdUndoFileOperation),
    FXMAPFUNC(SEL_COMMAND, XFileExplorer::ID_FILE_REDO, XFileExplorer::onCmdRedoFileOperation),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_UNDO, XFileExplorer::onUpdUndoRedoFileOperation),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_REDO, XFileExplorer::onUpdUndoRedoFileOperation),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_DIR_FORWARD_HIST, XFileExplorer::onUpdDirForwardHist),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_DIR_BACK_HIST, XFileExplorer::onUpdDirBackHist),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_DIR_BACK, XFileExplorer::onUpdDirBack),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_DIR_FORWARD, XFileExplorer::onUpdDirForward),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_TOGGLE_STATUS, XFileExplorer::onUpdToggleStatus),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_HORZ_PANELS, XFileExplorer::onUpdHorzVertPanels),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_EQUAL_PANELS, XFileExplorer::onUpdEqualPanels),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_VERT_PANELS, XFileExplorer::onUpdHorzVertPanels),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_SHOW_ONE_PANEL, XFileExplorer::onUpdShowPanels),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_SHOW_TWO_PANELS, XFileExplorer::onUpdShowPanels),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_SHOW_FOLDERS_ONE_PANEL, XFileExplorer::onUpdShowPanels),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_SHOW_FOLDERS_TWO_PANELS, XFileExplorer::onUpdShowPanels),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_EMPTY_TRASH, XFileExplorer::onUpdEmptyTrash),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_EMPTY_TRASH, XFileExplorer::onUpdTrashSize),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_DELETE, XFileExplorer::onUpdFileDelete),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_TRASH, XFileExplorer::onUpdFileTrash),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_RESTORE, XFileExplorer::onUpdFileRestore),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_RENAME, XFileExplorer::onUpdFileRename),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_PROPERTIES, XFileExplorer::onUpdFileMan),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_COPYTO, XFileExplorer::onUpdFileMan),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_MOVETO, XFileExplorer::onUpdFileMan),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_SYMLINK, XFileExplorer::onUpdFileMan),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_COPY, XFileExplorer::onUpdFileMan),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_COPYNAME, XFileExplorer::onUpdFileMan),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_CUT, XFileExplorer::onUpdFileMan),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_PASTE, XFileExplorer::onUpdFilePaste),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_SYNCHRONIZE_PANELS, XFileExplorer::onUpdSynchronizePanels),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_SWITCH_PANELS, XFileExplorer::onUpdSwitchPanels),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_SU, XFileExplorer::onUpdSu),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_QUIT, XFileExplorer::onUpdQuit),
    FXMAPFUNC(SEL_UPDATE, XFileExplorer::ID_FILE_SEARCH, XFileExplorer::onUpdFileSearch),
};


// Object implementation
FXIMPLEMENT(XFileExplorer, FXMainWindow, XFileExplorerMap, ARRAYNUMBER(XFileExplorerMap))


// Construct
XFileExplorer::XFileExplorer(FXApp* app, vector_FXString URIs, const int pm, const FXbool iconic, const FXbool maximized,
                             const char* title, FXIcon* bigicon, FXIcon* miniicon) :
    FXMainWindow(app, title, bigicon, miniicon,
                 DECOR_TITLE | DECOR_MINIMIZE | DECOR_MAXIMIZE | DECOR_CLOSE | DECOR_BORDER | DECOR_RESIZE)
{
    // Panel mode
    panel_mode = pm;

    // The former Ctrl-F1..F4 and Ctrl-F8 defaults are taken by desktop workspace switching
    static const char* const movedkeys[][3] =
    {
        {"deselect_all", "Ctrl-Z", "Ctrl-Shift-A"},
        {"synchronize_panels", "Ctrl-Y", "Ctrl-Shift-Y"},
        {"one_panel", "Ctrl-F1", "Alt-Shift-1"},
        {"tree_panel", "Ctrl-F2", "Alt-Shift-2"},
        {"two_panels", "Ctrl-F3", "Alt-Shift-3"},
        {"tree_two_panels", "Ctrl-F4", "Alt-Shift-4"},
        {"go_to_trash", "Ctrl-F8", "Alt-Shift-T"},
    };
    for (FXuint i = 0; i < ARRAYNUMBER(movedkeys); i++)
    {
        if (getApp()->reg().readStringEntry("KEYBINDINGS", movedkeys[i][0], "") == FXString(movedkeys[i][1]))
        {
            getApp()->reg().writeStringEntry("KEYBINDINGS", movedkeys[i][0], movedkeys[i][2]);
        }
    }

    // Menu bar
    menubar = new FXMenuBar(this, LAYOUT_SIDE_TOP | LAYOUT_FILL_X | FRAME_NONE);
    new FXButton(menubar, "\tPreferences\tChange SwordFish settings", miniprefsicon, this, ID_PREFS,
                 BUTTON_TOOLBAR | LAYOUT_RIGHT | LAYOUT_CENTER_Y);
    
    // Position toolbars
    
    // Sites where to dock toolbars
    topdock = new FXDockSite(this, LAYOUT_SIDE_TOP | LAYOUT_FILL_X);
    bottomdock = new FXDockSite(this, LAYOUT_SIDE_BOTTOM | LAYOUT_FILL_X);
    leftdock = new FXDockSite(this, LAYOUT_SIDE_LEFT | LAYOUT_FILL_Y);
    rightdock = new FXDockSite(this, LAYOUT_SIDE_RIGHT | LAYOUT_FILL_Y);
    
    // Get toolbar shown status and galley placement from registry
    // shown (0 or 1); docking side (top, bottom, left or right) ; galley (same or next)

    FXString key;
    FXString keydef = FXString("1") + ";" + FXStringVal(LAYOUT_SIDE_TOP) + ";" + FXStringVal(LAYOUT_DOCK_SAME); // Same galley

    key = getApp()->reg().readStringEntry("OPTIONS", "generaltoolbar", keydef.text());
    FXbool general_shown = FXIntVal(key.section(';', 0));
    int general_galley = FXIntVal(key.section(';', 2));

    key = getApp()->reg().readStringEntry("OPTIONS", "toolstoolbar", keydef.text());
    FXbool tools_shown = FXIntVal(key.section(';', 0));
    int tools_galley = FXIntVal(key.section(';', 2));
    
    key = getApp()->reg().readStringEntry("OPTIONS", "paneltoolbar", keydef.text());
    FXbool panel_shown = FXIntVal(key.section(';', 0));
    int panel_galley = FXIntVal(key.section(';', 2));

    keydef = FXString("1") + ";" + FXStringVal(LAYOUT_SIDE_TOP) + ";" + FXStringVal(LAYOUT_DOCK_NEXT); // Next galley
    key = getApp()->reg().readStringEntry("OPTIONS", "addresstoolbar", keydef.text());
    FXbool address_shown = FXIntVal(key.section(';', 0));
    int address_galley = FXIntVal(key.section(';', 2));
  
    keydef = FXString("1") + ";" + FXStringVal(LAYOUT_SIDE_TOP) + ";" + FXStringVal(LAYOUT_DOCK_SAME); // Same galley
    key = getApp()->reg().readStringEntry("OPTIONS", "tabtoolbar", keydef.text());
    FXbool tab_shown = FXIntVal(key.section(';', 0));
    int tab_galley = FXIntVal(key.section(';', 2));
    
    // Read toolbar positions from registry

    std::vector<int> top, bottom, left, right;

    key = getApp()->reg().readStringEntry("OPTIONS", "top_toolbars", "0;1;2;3;4");
    for (int i = 0; i < NB_TOOLBARS; i++)
    {
       FXString str = key.section(';', i);
       
       if (str != "")
        {
            top.push_back(FXIntVal(str));
        }
        else
        {
            break;
        }
    }

    key = getApp()->reg().readStringEntry("OPTIONS", "bottom_toolbars", "");
    for (int i = 0; i < NB_TOOLBARS; i++)
    {
       FXString str = key.section(';', i);
       
       if (str != "")
        {
            bottom.push_back(FXIntVal(str));
        }
        else
        {
            break;
        }
    }

    key = getApp()->reg().readStringEntry("OPTIONS", "left_toolbars", "");
    for (int i = 0; i < NB_TOOLBARS; i++)
    {
       FXString str = key.section(';', i);
       
       if (str != "")
        {
            left.push_back(FXIntVal(str));
        }
        else
        {
            break;
        }
    }
    
    key = getApp()->reg().readStringEntry("OPTIONS", "right_toolbars", "");
    for (int i = 0; i < NB_TOOLBARS; i++)
    {
       FXString str = key.section(';', i);
       
       if (str != "")
        {
            right.push_back(FXIntVal(str));
        }
        else
        {
            break;
        }
    }

    // Construct toolbars at each docking side
    
    // Toolbars at top side
    for (FXuint i = 0; i < top.size(); i++)
    {
        // General toolbar
        if (top[i] == 0)
        {            
            FXToolBarShell* dragshell1 = new FXToolBarShell(this, FRAME_NONE);
            generaltoolbar = new MainToolBar(topdock, dragshell1, general_galley | FRAME_NONE | LAYOUT_SIDE_TOP);
            new FXToolBarGrip(generaltoolbar, generaltoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
            generaltoolbar->show();
        }
        
        // Tools toolbar
        if (top[i] == 1)
        {            
            FXToolBarShell* dragshell2 = new FXToolBarShell(this, FRAME_NONE);
            toolstoolbar = new MainToolBar(topdock, dragshell2, tools_galley | FRAME_NONE | LAYOUT_SIDE_TOP);
            new FXToolBarGrip(toolstoolbar, toolstoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
       
        // Panel toolbar
        if (top[i] == 2)
        {
            FXToolBarShell* dragshell3 = new FXToolBarShell(this, FRAME_NONE);
            paneltoolbar = new MainToolBar(topdock, dragshell3, panel_galley | FRAME_NONE | LAYOUT_SIDE_TOP);
            new FXToolBarGrip(paneltoolbar, paneltoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
        
        // Address toolbar
        if (top[i] == 3)
        {
            FXToolBarShell* dragshell4 = new FXToolBarShell(this, FRAME_NONE);
            addresstoolbar = new ThemeToolBar(topdock, dragshell4, address_galley | FRAME_NONE | LAYOUT_SIDE_TOP);
            new FXToolBarGrip(addresstoolbar, addresstoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }

        // Tab toolbar
        if (top[i] == 4)
        {
            FXToolBarShell* dragshell5 = new FXToolBarShell(this, FRAME_NONE);
            tabtoolbar = new ThemeToolBar(topdock, dragshell5, tab_galley | FRAME_NONE | LAYOUT_SIDE_TOP);
            new FXToolBarGrip(tabtoolbar, tabtoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
    }

    // Toolbars at bottom side
    for (FXuint i = 0; i < bottom.size(); i++)
    {
        // General toolbar
        if (bottom[i] == 0)
        {            
            FXToolBarShell* dragshell1 = new FXToolBarShell(this, FRAME_NONE);
            generaltoolbar = new MainToolBar(bottomdock, dragshell1, general_galley | FRAME_NONE | LAYOUT_SIDE_BOTTOM);
            new FXToolBarGrip(generaltoolbar, generaltoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
        
        // Tools toolbar
        if (bottom[i] == 1)
        {            
            FXToolBarShell* dragshell2 = new FXToolBarShell(this, FRAME_NONE);
            toolstoolbar = new MainToolBar(bottomdock, dragshell2, tools_galley | FRAME_NONE | LAYOUT_SIDE_BOTTOM);
            new FXToolBarGrip(toolstoolbar, toolstoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
        
        // Panel toolbar
        if (bottom[i] == 2)
        {
            FXToolBarShell* dragshell3 = new FXToolBarShell(this, FRAME_NONE);
            paneltoolbar = new MainToolBar(bottomdock, dragshell3, panel_galley | FRAME_NONE | LAYOUT_SIDE_BOTTOM);
            new FXToolBarGrip(paneltoolbar, paneltoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }

        // Address toolbar
        if (bottom[i] == 3)
        {
            FXToolBarShell* dragshell4 = new FXToolBarShell(this, FRAME_NONE);
            addresstoolbar = new ThemeToolBar(bottomdock, dragshell4, address_galley | FRAME_NONE | LAYOUT_SIDE_BOTTOM);
            new FXToolBarGrip(addresstoolbar, addresstoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
        
        // Tab toolbar
        if (bottom[i] == 4)
        {
            FXToolBarShell* dragshell5 = new FXToolBarShell(this, FRAME_NONE);
            tabtoolbar = new ThemeToolBar(bottomdock, dragshell5, tab_galley | FRAME_NONE | LAYOUT_SIDE_BOTTOM);
            new FXToolBarGrip(tabtoolbar, tabtoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
    }

    // Toolbars at left side
    for (FXuint i = 0; i < left.size(); i++)
    {
        // General toolbar
        if (left[i] == 0)
        {            
            FXToolBarShell* dragshell1 = new FXToolBarShell(this, FRAME_NONE);
            generaltoolbar = new MainToolBar(leftdock, dragshell1, general_galley | FRAME_NONE | LAYOUT_SIDE_LEFT);
            new FXToolBarGrip(generaltoolbar, generaltoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
        
        // Tools toolbar
        if (left[i] == 1)
        {            
            FXToolBarShell* dragshell2 = new FXToolBarShell(this, FRAME_NONE);
            toolstoolbar = new MainToolBar(leftdock, dragshell2, tools_galley | FRAME_NONE | LAYOUT_SIDE_LEFT);
            new FXToolBarGrip(toolstoolbar, toolstoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
       
        // Panel toolbar
        if (left[i] == 2)
        {
            FXToolBarShell* dragshell3 = new FXToolBarShell(this, FRAME_NONE);
            paneltoolbar = new MainToolBar(leftdock, dragshell3, panel_galley | FRAME_NONE | LAYOUT_SIDE_LEFT);
            new FXToolBarGrip(paneltoolbar, paneltoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
        
        // Address toolbar
        if (left[i] == 3)
        {
            FXToolBarShell* dragshell4 = new FXToolBarShell(this, FRAME_NONE);
            addresstoolbar = new ThemeToolBar(leftdock, dragshell4, address_galley | FRAME_NONE | LAYOUT_SIDE_LEFT);
            new FXToolBarGrip(addresstoolbar, addresstoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }

        // Tab toolbar
        if (left[i] == 4)
        {
            FXToolBarShell* dragshell5 = new FXToolBarShell(this, FRAME_NONE);
            tabtoolbar = new ThemeToolBar(leftdock, dragshell5, tab_galley | FRAME_NONE | LAYOUT_SIDE_LEFT);
            new FXToolBarGrip(tabtoolbar, tabtoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
    }

    // Toolbars at right side
    for (FXuint i = 0; i < right.size(); i++)
    {
        // General toolbar
        if (right[i] == 0)
        {            
            FXToolBarShell* dragshell1 = new FXToolBarShell(this, FRAME_NONE);
            generaltoolbar = new MainToolBar(rightdock, dragshell1, general_galley | FRAME_NONE | LAYOUT_SIDE_RIGHT);
            new FXToolBarGrip(generaltoolbar, generaltoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
        
        // Tools toolbar
        if (right[i] == 1)
        {            
            FXToolBarShell* dragshell2 = new FXToolBarShell(this, FRAME_NONE);
            toolstoolbar = new MainToolBar(rightdock, dragshell2, tools_galley | FRAME_NONE | LAYOUT_SIDE_RIGHT);
            new FXToolBarGrip(toolstoolbar, toolstoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
        
        // Panel toolbar
        if (right[i] == 2)
        {
            FXToolBarShell* dragshell3 = new FXToolBarShell(this, FRAME_NONE);
            paneltoolbar = new MainToolBar(rightdock, dragshell3, panel_galley | FRAME_NONE | LAYOUT_SIDE_RIGHT);
            new FXToolBarGrip(paneltoolbar, paneltoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }

        // Address toolbar
        if (right[i] == 3)
        {
            FXToolBarShell* dragshell4 = new FXToolBarShell(this, FRAME_NONE);
            addresstoolbar = new ThemeToolBar(rightdock, dragshell4, address_galley | FRAME_NONE | LAYOUT_SIDE_RIGHT);
            new FXToolBarGrip(addresstoolbar, addresstoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
        
        // Tab toolbar
        if (right[i] == 4)
        {
            FXToolBarShell* dragshell5 = new FXToolBarShell(this, FRAME_NONE);
            tabtoolbar = new ThemeToolBar(rightdock, dragshell5, tab_galley | FRAME_NONE | LAYOUT_SIDE_RIGHT);
            new FXToolBarGrip(tabtoolbar, tabtoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        }
    }

    // Show / hide toolbars (construct toolbars if they are not shown)
    
    // General toolbar
    if (!general_shown)
    {
        FXToolBarShell* dragshell1 = new FXToolBarShell(this, FRAME_NONE);
        generaltoolbar = new MainToolBar(topdock, dragshell1, general_galley | FRAME_NONE | LAYOUT_SIDE_TOP);
        new FXToolBarGrip(generaltoolbar, generaltoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);        
        
        generaltoolbar->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_HIDE), NULL);
    }
    else
    {
        generaltoolbar->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_SHOW), NULL);        
    }
        
    // Tools toolbar
    if (!tools_shown)
    {            
        FXToolBarShell* dragshell2 = new FXToolBarShell(this, FRAME_NONE);
        toolstoolbar = new MainToolBar(topdock, dragshell2, tools_galley | FRAME_NONE | LAYOUT_SIDE_TOP);
        new FXToolBarGrip(toolstoolbar, toolstoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        
        toolstoolbar->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_HIDE), NULL);
    }
    else
    {
        toolstoolbar->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_SHOW), NULL);        
    }
   
    // Panel toolbar
    if (!panel_shown)
    {
        FXToolBarShell* dragshell3 = new FXToolBarShell(this, FRAME_NONE);
        paneltoolbar = new MainToolBar(topdock, dragshell3, panel_galley | FRAME_NONE | LAYOUT_SIDE_TOP);
        new FXToolBarGrip(paneltoolbar, paneltoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        
        paneltoolbar->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_HIDE), NULL);
    }
    else
    {
        paneltoolbar->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_SHOW), NULL);        
    }
    
    // Address toolbar
    if (!address_shown)
    {
        FXToolBarShell* dragshell4 = new FXToolBarShell(this, FRAME_NONE);
        addresstoolbar = new ThemeToolBar(topdock, dragshell4, address_galley | FRAME_NONE | LAYOUT_SIDE_TOP);
        new FXToolBarGrip(addresstoolbar, addresstoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        
        addresstoolbar->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_HIDE), NULL);
    }
    else
    {
        // Empty slot kept for a future toolbar (the common address bar was removed)
        addresstoolbar->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_HIDE), NULL);
    }

    // Tab toolbar
    if (!tab_shown)
    {
        FXToolBarShell* dragshell5 = new FXToolBarShell(this, FRAME_NONE);
        tabtoolbar = new ThemeToolBar(topdock, dragshell5, tab_galley | FRAME_NONE | LAYOUT_SIDE_TOP);
        new FXToolBarGrip(tabtoolbar, tabtoolbar, FXToolBar::ID_TOOLBARGRIP, TOOLBARGRIP_DOUBLE);
        
        tabtoolbar->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_HIDE), NULL);
    }
    else
    {
        tabtoolbar->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_SHOW), NULL);        
    }


    // Main splitter
    FXHorizontalFrame* hframe = new FXHorizontalFrame(this, LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_NONE, 0, 0, 0, 0, 0,
                                                      0, 0, 0, 0, 0);
    FXSplitter* mainsplit = new FXSplitter(hframe, LAYOUT_SIDE_LEFT | LAYOUT_FILL_X | LAYOUT_FILL_Y |
                                           SPLITTER_TRACKING | FRAME_NONE);

    // File list background, foreground, highlight, progress bar and attention colors
    listbackcolor = getApp()->reg().readColorEntry("SETTINGS", "listbackcolor", FXRGB(197, 194, 197));
    listforecolor = getApp()->reg().readColorEntry("SETTINGS", "listforecolor", FXRGB(0, 0, 0));
    highlightcolor = getApp()->reg().readColorEntry("SETTINGS", "highlightcolor", FXRGB(238, 238, 238));
    pbarcolor = getApp()->reg().readColorEntry("SETTINGS", "pbarcolor", FXRGB(82, 129, 148));
    attentioncolor = getApp()->reg().readColorEntry("SETTINGS", "attentioncolor", FXRGB(255, 0, 0));
    scrollbarcolor = getApp()->reg().readColorEntry("SETTINGS", "scrollbarcolor", FXRGB(156, 186, 205));

    // Smooth scrolling
    smoothscroll = getApp()->reg().readUnsignedEntry("SETTINGS", "smooth_scroll", true);

    // Directory panel on the left (with minimum size)
    appStartupMark("toolbars-built");
    dirpanel = new DirPanel(this, mainsplit, listbackcolor, listforecolor, smoothscroll,
                            LAYOUT_SIDE_TOP | LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_NONE, 0, 0, 0, 0);
    appStartupMark("places-pane-built");

    // Splitter containing the two panels
    panelsplit = new FXSplitter(mainsplit, LAYOUT_SIDE_LEFT | LAYOUT_FILL_X | LAYOUT_FILL_Y |
                                SPLITTER_TRACKING | FRAME_NONE);
    FXuint panelres = getApp()->reg().readUnsignedEntry("SETTINGS", "screenres", 100);
    panelsplit->setBarSize(7 * FXMAX(1.0, panelres / 100.0));
    panelsplit->setBackColor(getApp()->getBorderColor());

    // Stack file panels horizontally or vertically (directory panel is always vertical)
    vertpanels = getApp()->reg().readUnsignedEntry("OPTIONS", "vert_panels", true);
    if (vertpanels)
    {
        panelsplit->setSplitterStyle(panelsplit->getSplitterStyle() & ~SPLITTER_VERTICAL);
    }
    else
    {
        panelsplit->setSplitterStyle(panelsplit->getSplitterStyle() | SPLITTER_VERTICAL);
    }

    // Single click navigation
    single_click = getApp()->reg().readUnsignedEntry("SETTINGS", "single_click", SINGLE_CLICK_NONE);

    std::vector<FXuint> columns = FileList::loadLegacyColumnLayout(getApp()->reg());
    nbCols = columns.size();
    for (FXuint i = 0; i < nbCols; ++i)
    {
        idCol[i] = columns[i];
        colShown[idCol[i]] = true;
    }

    // File panels on the right : remembers size of each field
    lpanel = new FilePanel(this, "LEFT PANEL", panelsplit, dirpanel, idCol, nbCols,
                           getApp()->reg().readUnsignedEntry("LEFT PANEL", "name_size", MIN_NAME_SIZE),
                           getApp()->reg().readUnsignedEntry("LEFT PANEL", "size_size", 60),
                           getApp()->reg().readUnsignedEntry("LEFT PANEL", "type_size", 100),
                           getApp()->reg().readUnsignedEntry("LEFT PANEL", "ext_size", 100),
                           getApp()->reg().readUnsignedEntry("LEFT PANEL", "date_size", 150),
                           getApp()->reg().readUnsignedEntry("LEFT PANEL", "user_size", 50),
                           getApp()->reg().readUnsignedEntry("LEFT PANEL", "group_size", 50),
                           getApp()->reg().readUnsignedEntry("LEFT PANEL", "perms_size", 100),
                           getApp()->reg().readUnsignedEntry("LEFT PANEL", "link_size", 100),
                           getApp()->reg().readUnsignedEntry("LEFT PANEL", "deldate_size", 150),
                           getApp()->reg().readUnsignedEntry("LEFT PANEL", "origpath_size", 200),
                           getApp()->reg().readUnsignedEntry("LEFT PANEL", "showthumbnails", 0),
                           listbackcolor, listforecolor, attentioncolor, smoothscroll,
                           LAYOUT_SIDE_TOP | LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_NONE, 0, 0, 0, 0);

    rpanel = new FilePanel(this, "RIGHT PANEL", panelsplit, dirpanel, idCol, nbCols,
                           getApp()->reg().readUnsignedEntry("RIGHT PANEL", "name_size", MIN_NAME_SIZE),
                           getApp()->reg().readUnsignedEntry("RIGHT PANEL", "size_size", 60),
                           getApp()->reg().readUnsignedEntry("RIGHT PANEL", "type_size", 100),
                           getApp()->reg().readUnsignedEntry("RIGHT PANEL", "ext_size", 100),
                           getApp()->reg().readUnsignedEntry("RIGHT PANEL", "date_size", 150),
                           getApp()->reg().readUnsignedEntry("RIGHT PANEL", "user_size", 50),
                           getApp()->reg().readUnsignedEntry("RIGHT PANEL", "group_size", 50),
                           getApp()->reg().readUnsignedEntry("RIGHT PANEL", "perms_size", 100),
                           getApp()->reg().readUnsignedEntry("RIGHT PANEL", "link_size", 100),
                           getApp()->reg().readUnsignedEntry("RIGHT PANEL", "deldate_size", 150),
                           getApp()->reg().readUnsignedEntry("RIGHT PANEL", "origpath_size", 200),
                           getApp()->reg().readUnsignedEntry("RIGHT PANEL", "showthumbnails", 0),
                           listbackcolor, listforecolor, attentioncolor, smoothscroll,
                           LAYOUT_SIDE_TOP | LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_NONE, 0, 0, 0, 0);

    appStartupMark("file-panels-built");
    lpanel->Next(rpanel);
    rpanel->Next(lpanel);
    lpanel->setActive();


    // Dir panel options
    FXString sort_func;
    sort_func = getApp()->reg().readStringEntry("DIR PANEL", "sort_func", "ascendingCase");
    if (sort_func == "ascendingCase")
    {
        dirpanel->setSortFunc(DirList::ascendingCase);
    }
    else if (sort_func == "descendingCase")
    {
        dirpanel->setSortFunc(DirList::descendingCase);
    }
    else if (sort_func == "ascending")
    {
        dirpanel->setSortFunc(DirList::ascending);
    }
    else if (sort_func == "descending")
    {
        dirpanel->setSortFunc(DirList::descending);
    }
    else
    {
        dirpanel->setSortFunc(DirList::ascendingCase);
    }

    // Left panel options
    sort_func = getApp()->reg().readStringEntry("LEFT PANEL", "sort_func", "ascendingCase");
    if (sort_func == "ascendingCase")
    {
        lpanel->setSortFunc(FileList::ascendingCase);
    }
    else if (sort_func == "ascendingCaseMix")
    {
        lpanel->setSortFunc(FileList::ascendingCaseMix);
    }
    else if (sort_func == "descendingCase")
    {
        lpanel->setSortFunc(FileList::descendingCase);
    }
    else if (sort_func == "descendingCaseMix")
    {
        lpanel->setSortFunc(FileList::descendingCaseMix);
    }
    else if (sort_func == "ascending")
    {
        lpanel->setSortFunc(FileList::ascending);
    }
    else if (sort_func == "ascendingMix")
    {
        lpanel->setSortFunc(FileList::ascendingMix);
    }
    else if (sort_func == "descending")
    {
        lpanel->setSortFunc(FileList::descending);
    }
    else if (sort_func == "descendingMix")
    {
        lpanel->setSortFunc(FileList::descendingMix);
    }
    else if (sort_func == "ascendingSize")
    {
        lpanel->setSortFunc(FileList::ascendingSize);
    }
    else if (sort_func == "ascendingSizeMix")
    {
        lpanel->setSortFunc(FileList::ascendingSizeMix);
    }
    else if (sort_func == "descendingSize")
    {
        lpanel->setSortFunc(FileList::descendingSize);
    }
    else if (sort_func == "descendingSizeMix")
    {
        lpanel->setSortFunc(FileList::descendingSizeMix);
    }
    else if (sort_func == "ascendingType")
    {
        lpanel->setSortFunc(FileList::ascendingType);
    }
    else if (sort_func == "ascendingTypeMix")
    {
        lpanel->setSortFunc(FileList::ascendingTypeMix);
    }
    else if (sort_func == "descendingType")
    {
        lpanel->setSortFunc(FileList::descendingType);
    }
    else if (sort_func == "descendingTypeMix")
    {
        lpanel->setSortFunc(FileList::descendingTypeMix);
    }
    else if (sort_func == "ascendingExt")
    {
        lpanel->setSortFunc(FileList::ascendingExt);
    }
    else if (sort_func == "ascendingExtMix")
    {
        lpanel->setSortFunc(FileList::ascendingExtMix);
    }
    else if (sort_func == "descendingExt")
    {
        lpanel->setSortFunc(FileList::descendingExt);
    }
    else if (sort_func == "descendingExtMix")
    {
        lpanel->setSortFunc(FileList::descendingExtMix);
    }
    else if (sort_func == "ascendingDate")
    {
        lpanel->setSortFunc(FileList::ascendingDate);
    }
    else if (sort_func == "ascendingDateMix")
    {
        lpanel->setSortFunc(FileList::ascendingDateMix);
    }
    else if (sort_func == "descendingDate")
    {
        lpanel->setSortFunc(FileList::descendingDate);
    }
    else if (sort_func == "descendingDateMix")
    {
        lpanel->setSortFunc(FileList::descendingDateMix);
    }
    else if (sort_func == "ascendingUser")
    {
        lpanel->setSortFunc(FileList::ascendingUser);
    }
    else if (sort_func == "ascendingUserMix")
    {
        lpanel->setSortFunc(FileList::ascendingUserMix);
    }
    else if (sort_func == "descendingUser")
    {
        lpanel->setSortFunc(FileList::descendingUser);
    }
    else if (sort_func == "descendingUserMix")
    {
        lpanel->setSortFunc(FileList::descendingUserMix);
    }
    else if (sort_func == "ascendingGroup")
    {
        lpanel->setSortFunc(FileList::ascendingGroup);
    }
    else if (sort_func == "ascendingGroupMix")
    {
        lpanel->setSortFunc(FileList::ascendingGroupMix);
    }
    else if (sort_func == "descendingGroup")
    {
        lpanel->setSortFunc(FileList::descendingGroup);
    }
    else if (sort_func == "descendingGroupMix")
    {
        lpanel->setSortFunc(FileList::descendingGroupMix);
    }
    else if (sort_func == "ascendingPerms")
    {
        lpanel->setSortFunc(FileList::ascendingPerms);
    }
    else if (sort_func == "ascendingPermsMix")
    {
        lpanel->setSortFunc(FileList::ascendingPermsMix);
    }
    else if (sort_func == "descendingPerms")
    {
        lpanel->setSortFunc(FileList::descendingPerms);
    }
    else if (sort_func == "descendingPermsMix")
    {
        lpanel->setSortFunc(FileList::descendingPermsMix);
    }
    else if (sort_func == "ascendingLink")
    {
        lpanel->setSortFunc(FileList::ascendingLink);
    }
    else if (sort_func == "ascendingLinkMix")
    {
        lpanel->setSortFunc(FileList::ascendingLinkMix);
    }
    else if (sort_func == "descendingLink")
    {
        lpanel->setSortFunc(FileList::descendingLink);
    }
    else if (sort_func == "descendingLinkMix")
    {
        lpanel->setSortFunc(FileList::descendingLinkMix);
    }
    else
    {
        lpanel->setSortFunc(FileList::ascendingCase);
    }
    FXuint ignore_case = getApp()->reg().readUnsignedEntry("LEFT PANEL", "ignore_case", 1);
    lpanel->setIgnoreCase(ignore_case);
    FXuint dirs_first = getApp()->reg().readUnsignedEntry("LEFT PANEL", "dirs_first", 1);
    lpanel->setDirsFirst(dirs_first);

    // Right panel options
    sort_func = getApp()->reg().readStringEntry("RIGHT PANEL", "sort_func", "ascendingCase");
    if (sort_func == "ascendingCase")
    {
        rpanel->setSortFunc(FileList::ascendingCase);
    }
    else if (sort_func == "ascendingCaseMix")
    {
        rpanel->setSortFunc(FileList::ascendingCaseMix);
    }
    else if (sort_func == "descendingCase")
    {
        rpanel->setSortFunc(FileList::descendingCase);
    }
    else if (sort_func == "descendingCaseMix")
    {
        rpanel->setSortFunc(FileList::descendingCaseMix);
    }
    else if (sort_func == "ascending")
    {
        rpanel->setSortFunc(FileList::ascending);
    }
    else if (sort_func == "ascendingMix")
    {
        rpanel->setSortFunc(FileList::ascendingMix);
    }
    else if (sort_func == "descending")
    {
        rpanel->setSortFunc(FileList::descending);
    }
    else if (sort_func == "descendingMix")
    {
        rpanel->setSortFunc(FileList::descendingMix);
    }
    else if (sort_func == "ascendingSize")
    {
        rpanel->setSortFunc(FileList::ascendingSize);
    }
    else if (sort_func == "ascendingSizeMix")
    {
        rpanel->setSortFunc(FileList::ascendingSizeMix);
    }
    else if (sort_func == "descendingSize")
    {
        rpanel->setSortFunc(FileList::descendingSize);
    }
    else if (sort_func == "descendingSizeMix")
    {
        rpanel->setSortFunc(FileList::descendingSizeMix);
    }
    else if (sort_func == "ascendingType")
    {
        rpanel->setSortFunc(FileList::ascendingType);
    }
    else if (sort_func == "ascendingTypeMix")
    {
        rpanel->setSortFunc(FileList::ascendingTypeMix);
    }
    else if (sort_func == "descendingType")
    {
        rpanel->setSortFunc(FileList::descendingType);
    }
    else if (sort_func == "descendingTypeMix")
    {
        rpanel->setSortFunc(FileList::descendingTypeMix);
    }
    else if (sort_func == "ascendingExt")
    {
        rpanel->setSortFunc(FileList::ascendingExt);
    }
    else if (sort_func == "ascendingExtMix")
    {
        rpanel->setSortFunc(FileList::ascendingExtMix);
    }
    else if (sort_func == "descendingExt")
    {
        rpanel->setSortFunc(FileList::descendingExt);
    }
    else if (sort_func == "descendingExtMix")
    {
        rpanel->setSortFunc(FileList::descendingExtMix);
    }
    else if (sort_func == "ascendingDate")
    {
        rpanel->setSortFunc(FileList::ascendingDate);
    }
    else if (sort_func == "ascendingDateMix")
    {
        rpanel->setSortFunc(FileList::ascendingDateMix);
    }
    else if (sort_func == "descendingDate")
    {
        rpanel->setSortFunc(FileList::descendingDate);
    }
    else if (sort_func == "descendingDateMix")
    {
        rpanel->setSortFunc(FileList::descendingDateMix);
    }
    else if (sort_func == "ascendingUser")
    {
        rpanel->setSortFunc(FileList::ascendingUser);
    }
    else if (sort_func == "ascendingUserMix")
    {
        rpanel->setSortFunc(FileList::ascendingUserMix);
    }
    else if (sort_func == "descendingUser")
    {
        rpanel->setSortFunc(FileList::descendingUser);
    }
    else if (sort_func == "descendingUserMix")
    {
        rpanel->setSortFunc(FileList::descendingUserMix);
    }
    else if (sort_func == "ascendingGroup")
    {
        rpanel->setSortFunc(FileList::ascendingGroup);
    }
    else if (sort_func == "ascendingGroupMix")
    {
        rpanel->setSortFunc(FileList::ascendingGroupMix);
    }
    else if (sort_func == "descendingGroup")
    {
        rpanel->setSortFunc(FileList::descendingGroup);
    }
    else if (sort_func == "descendingGroupMix")
    {
        rpanel->setSortFunc(FileList::descendingGroupMix);
    }
    else if (sort_func == "ascendingPerms")
    {
        rpanel->setSortFunc(FileList::ascendingPerms);
    }
    else if (sort_func == "ascendingPermsMix")
    {
        rpanel->setSortFunc(FileList::ascendingPermsMix);
    }
    else if (sort_func == "descendingPerms")
    {
        rpanel->setSortFunc(FileList::descendingPerms);
    }
    else if (sort_func == "descendingPermsMix")
    {
        rpanel->setSortFunc(FileList::descendingPermsMix);
    }
    else if (sort_func == "ascendingLink")
    {
        rpanel->setSortFunc(FileList::ascendingLink);
    }
    else if (sort_func == "ascendingLinkMix")
    {
        rpanel->setSortFunc(FileList::ascendingLinkMix);
    }
    else if (sort_func == "descendingLink")
    {
        rpanel->setSortFunc(FileList::descendingLink);
    }
    else if (sort_func == "descendingLinkMix")
    {
        rpanel->setSortFunc(FileList::descendingLinkMix);
    }
    else
    {
        rpanel->setSortFunc(FileList::ascendingCase);
    }
    ignore_case = getApp()->reg().readUnsignedEntry("RIGHT PANEL", "ignore_case", 1);
    rpanel->setIgnoreCase(ignore_case);
    dirs_first = getApp()->reg().readUnsignedEntry("RIGHT PANEL", "dirs_first", 1);
    rpanel->setDirsFirst(dirs_first);

    FXButton* btn = NULL;
    FXHotKey hotkey;

    // Tab buttons
    tabtoolbar->hide();

    // General toolbar
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "go_back", "Ctrl-Backspace");
    btn = new FXButton(generaltoolbar, TAB + _("Go to Previous Folder") + PARS(key), minidirbackicon, this,
                       XFileExplorer::ID_DIR_BACK, BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);
    hotkey = xf_parseaccel(key);
    btn->addHotKey(hotkey);

    btnbackhist = xf_historybutton(generaltoolbar, this, XFileExplorer::ID_DIR_BACK_HIST, _("Back History"));

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "go_forward", "Shift-Backspace");
    btn = new FXButton(generaltoolbar, TAB + _("Go to Next Folder") + PARS(key), minidirforwardicon, this,
                       XFileExplorer::ID_DIR_FORWARD, BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);
    hotkey = xf_parseaccel(key);
    btn->addHotKey(hotkey);

    btnforwardhist = xf_historybutton(generaltoolbar, this, XFileExplorer::ID_DIR_FORWARD_HIST, _("Forward History"));

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "go_up", "Backspace");
    btn = new FXButton(generaltoolbar, TAB + _("Go to Parent Folder") + PARS(key), minidirupicon, this,
                       XFileExplorer::ID_DIR_UP, BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);
    hotkey = xf_parseaccel(key);
    btn->addHotKey(hotkey);

    toolbarSeparator(generaltoolbar);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "go_home", "Ctrl-H");
    new FXButton(generaltoolbar, TAB + _("Go to Home Folder") + PARS(key), minihomeicon, lpanel, FilePanel::ID_GO_HOME,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "refresh", "Ctrl-R");
    new FXButton(generaltoolbar, TAB + _("Refresh Panels") + PARS(key), minireloadicon, this, XFileExplorer::ID_REFRESH,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);

    toolbarSeparator(generaltoolbar);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_file", "Ctrl-N");
    new FXButton(generaltoolbar, TAB + _("Create New File") + PARS(key), mininewfileicon, lpanel,
                 FilePanel::ID_NEW_FILE, BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_folder", "F7");
    new FXButton(generaltoolbar, TAB + _("Create New Folder") + PARS(key), minifoldernewicon, lpanel,
                 FilePanel::ID_NEW_DIR, BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_symlink", "Ctrl-J");
    new FXButton(generaltoolbar, TAB + _("Create New Symlink") + PARS(key), mininewlinkicon, lpanel,
                 FilePanel::ID_NEW_SYMLINK, BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);

    toolbarSeparator(generaltoolbar);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "undo", "Ctrl-Z");
    new FXButton(generaltoolbar, TAB + _("Undo") + PARS(key), miniundoicon, this, XFileExplorer::ID_FILE_UNDO,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "redo", "Ctrl-Y");
    new FXButton(generaltoolbar, TAB + _("Redo") + PARS(key), miniredoicon, this, XFileExplorer::ID_FILE_REDO,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);

    toolbarSeparator(generaltoolbar);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "copy", "Ctrl-C");
    new FXButton(generaltoolbar, TAB + _("Copy Selected Files to Clipboard") + PARS(key), minicopyicon, this,
                 XFileExplorer::ID_FILE_COPY,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);

    // Shift + copy key binding can be used to add files to the copy clipboard
    // but this feature is disabled if the key binding already uses the Shift key
    if (key.lower().find("shift") < 0)
    {
        key = "Shift-" + key;
        hotkey = xf_parseaccel(key);
        getAccelTable()->addAccel(hotkey, this, FXSEL(SEL_COMMAND, XFileExplorer::ID_FILE_ADDCOPY));
    }

    // Shift + cut key binding can be used to add files to the cut clipboard
    // but this feature is disabled if the key binding already uses the Shift key
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "cut", "Ctrl-X");
    new FXButton(generaltoolbar, TAB + _("Cut Selected Files to Clipboard") + PARS(key), minicuticon, this,
                 XFileExplorer::ID_FILE_CUT,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);

    if (key.lower().find("shift") < 0)
    {
        key = "Shift-" + key;
        hotkey = xf_parseaccel(key);
        getAccelTable()->addAccel(hotkey, this, FXSEL(SEL_COMMAND, XFileExplorer::ID_FILE_ADDCUT));
    }

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "paste", "Ctrl-V");
    new FXButton(generaltoolbar, TAB + _("Paste From Clipboard") + PARS(key), minipasteicon, this,
                 XFileExplorer::ID_FILE_PASTE,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "properties", "F9");
    new FXButton(generaltoolbar, TAB + _("Show Properties of Selected Files") + PARS(key), miniattribicon, this,
                 XFileExplorer::ID_FILE_PROPERTIES,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);

    toolbarSeparator(generaltoolbar);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "move_to_trash", "Del");
    new FXButton(generaltoolbar, TAB + _("Move Selected Files to Trash Can") + PARS(key), minideleteicon, this,
                 XFileExplorer::ID_FILE_TRASH,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "restore_from_trash", "Alt-Del");
    new FXButton(generaltoolbar, TAB + _("Restore Selected Files From Trash Can") + PARS(key), minirestoreicon, this,
                 XFileExplorer::ID_FILE_RESTORE,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "delete", "Shift-Del");
    new FXButton(generaltoolbar, TAB + _("Delete Selected Files") + PARS(key), minideletepermicon, this,
                 XFileExplorer::ID_FILE_DELETE,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_window", "F3");
    new FXButton(toolstoolbar, TAB + _("Launch Swordfish") + PARS(key), minixfeicon, this, XFileExplorer::ID_NEW_WIN,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_root_window", "Shift-F3");
    new FXButton(toolstoolbar, TAB + _("Launch Swordfish as root") + PARS(key), minixferooticon, this, XFileExplorer::ID_SU,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "execute_command", "Ctrl-E");
    new FXButton(toolstoolbar, TAB + _("Execute Command") + PARS(key), minirunicon, this, XFileExplorer::ID_RUN,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "terminal", "Ctrl-T");
    new FXButton(toolstoolbar, TAB + _("Launch Terminal") + PARS(key), minishellicon, this, XFileExplorer::ID_XTERM,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "search", "Ctrl-F");
    new FXButton(toolstoolbar, TAB + _("Search Files and Folders...") + PARS(key), minisearchicon, this,
                 XFileExplorer::ID_FILE_SEARCH,
                 BUTTON_TOOLBAR | ICON_BEFORE_TEXT | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);

#if defined(linux)
    toolbarSeparator(toolstoolbar);

    // Mount and unmount buttons
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "mount", "Ctrl-M");
    btn = new FXButton(toolstoolbar, TAB + _("Mount") + PARS(key), minidevicemounticon, lpanel, FilePanel::ID_MOUNT,
                       BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);
    hotkey = xf_parseaccel(key);
    btn->addHotKey(hotkey);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "unmount", "Ctrl-U");
    btn = new FXButton(toolstoolbar, TAB + _("Unmount") + PARS(key), minideviceunmounticon, lpanel, FilePanel::ID_UMOUNT,
                       BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);
    hotkey = xf_parseaccel(key);
    btn->addHotKey(hotkey);

    // Connect to network server
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "connect_to_server", "Shift-F5");
    btn = new FXButton(toolstoolbar, TAB + _("Connect to Server...") + PARS(key), miniservericon, this,
                       ID_CONNECT_TO_SERVER, BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT);
    hotkey = xf_parseaccel(key);
    btn->addHotKey(hotkey);
#endif

    // Panel toolbar

    // Show one file panel
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "one_panel", "Alt-Shift-1");
    btn = new FXButton(paneltoolbar, TAB + _("Show One File Panel") + PARS(key), minionepanelicon, this,
                       XFileExplorer::ID_SHOW_ONE_PANEL,
                       BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, this, FXSEL(SEL_COMMAND, XFileExplorer::ID_SHOW_ONE_PANEL));

    // Show folders panel and file panel
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "tree_panel", "Alt-Shift-2");
    btn = new FXButton(paneltoolbar, TAB + _("Show Folder Panel and File Panel") + PARS(key), minitreeonepanelicon,
                       this, XFileExplorer::ID_SHOW_FOLDERS_ONE_PANEL,
                       BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, this, FXSEL(SEL_COMMAND, XFileExplorer::ID_SHOW_FOLDERS_ONE_PANEL));

    // Show two file panels
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "two_panels", "Alt-Shift-3");
    btn = new FXButton(paneltoolbar, TAB + _("Show Two File Panels") + PARS(key), minitwopanelsicon, this,
                       XFileExplorer::ID_SHOW_TWO_PANELS,
                       BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, this, FXSEL(SEL_COMMAND, XFileExplorer::ID_SHOW_TWO_PANELS));

    // Show folders panel and two file panels
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "tree_two_panels", "Alt-Shift-4");
    btn = new FXButton(paneltoolbar, TAB + _("Show Folder Panel and Two File Panels") + PARS(key),
                       minitreetwopanelsicon, this, XFileExplorer::ID_SHOW_FOLDERS_TWO_PANELS,
                       BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, this, FXSEL(SEL_COMMAND, XFileExplorer::ID_SHOW_FOLDERS_TWO_PANELS));

    toolbarSeparator(paneltoolbar);

    // Vertical panels
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "vert_panels", "Ctrl-Shift-F1");
    btn = new FXButton(paneltoolbar, TAB + _("Vertical Panels") + PARS(key), minivertpanelsicon, this,
                       XFileExplorer::ID_VERT_PANELS,
                       BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);
    hotkey = xf_parseaccel(key);
    btn->addHotKey(hotkey);

    // Horizontal panels
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "horz_panels", "Ctrl-Shift-F2");
    btn = new FXButton(paneltoolbar, TAB + _("Horizontal Panels") + PARS(key), minihorzpanelsicon, this,
                       XFileExplorer::ID_HORZ_PANELS,
                       BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);
    hotkey = xf_parseaccel(key);
    btn->addHotKey(hotkey);

    new FXButton(paneltoolbar, TAB + FXString(_("Equal Size Panels")), miniequalpanelsicon, this,
                 XFileExplorer::ID_EQUAL_PANELS,
                 BUTTON_TOOLBAR | FRAME_NONE | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT);

    toolbarSeparator(paneltoolbar);

    // Switch display modes
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "big_icons", "F10");
    btn = new FXButton(paneltoolbar, TAB + _("Icons") + PARS(key), minibigiconsicon, lpanel,
                       FilePanel::ID_SHOW_BIG_ICONS,
                       BUTTON_TOOLBAR | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT | FRAME_NONE);
    hotkey = xf_parseaccel(key);
    btn->addHotKey(hotkey);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "small_icons", "F11");
    btn = new FXButton(paneltoolbar, TAB + _("Thumbnails") + PARS(key), minishowthumbicon, lpanel,
                       FilePanel::ID_SHOW_THUMBNAILS,
                       BUTTON_TOOLBAR | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT | FRAME_NONE);
    hotkey = xf_parseaccel(key);
    btn->addHotKey(hotkey);

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "detailed_file_list", "F12");
    btn = new FXButton(paneltoolbar, TAB + _("Details") + PARS(key), minidetailsicon, lpanel,
                       FilePanel::ID_SHOW_DETAILS,
                       BUTTON_TOOLBAR | LAYOUT_CENTER_Y | LAYOUT_LEFT | ICON_BEFORE_TEXT | FRAME_NONE);
    hotkey = xf_parseaccel(key);
    btn->addHotKey(hotkey);

    toolbarSeparator(paneltoolbar);
    new FXButton(paneltoolbar, TAB + _("Zoom Out"), minizoomouticon, lpanel, FilePanel::ID_ZOOM_OUT,
                 BUTTON_TOOLBAR | LAYOUT_CENTER_Y | LAYOUT_LEFT | FRAME_NONE);
    new FXButton(paneltoolbar, TAB + _("Reset Zoom"), minizoom100icon, lpanel, FilePanel::ID_ZOOM_RESET,
                 BUTTON_TOOLBAR | LAYOUT_CENTER_Y | LAYOUT_LEFT | FRAME_NONE);
    new FXButton(paneltoolbar, TAB + _("Zoom In"), minizoominicon, lpanel, FilePanel::ID_ZOOM_IN,
                 BUTTON_TOOLBAR | LAYOUT_CENTER_Y | LAYOUT_LEFT | FRAME_NONE);

    static_cast<MainToolBar*>(generaltoolbar)->initialize(this);
    static_cast<MainToolBar*>(toolstoolbar)->initialize(this);
    static_cast<MainToolBar*>(paneltoolbar)->initialize(this, true);
    setMainToolbarIconSize(xf_toolbariconsize(getApp(), "maintoolbariconsize"));

    // Edit the current panel's path
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "clear_address", "Ctrl-L");
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, this, FXSEL(SEL_COMMAND, ID_EDIT_ADDRESS));

    // Menus

    // File menu
    filemenu = new FXMenuPane(this);
    FXMenuCommand* mc = NULL;

    mc = new FXMenuCommand(filemenu, _("&New Tab"), mininewtabicon, lpanel, FilePanel::ID_NEW_TAB);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_tab", "Shift-F1");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));
    new FXMenuCommand(filemenu, _("Close Tab"), minicloseicon, lpanel, FilePanel::ID_CLOSE_TAB);
    new FXMenuCommand(filemenu, _("Close All Tabs in This Pane"), miniremovetabicon, lpanel, FilePanel::ID_REMOVE_ALL_TABS);
    new FXMenuSeparator(filemenu);
    mc = new FXMenuCommand(filemenu, _("New &Window"), minixfeicon, this, XFileExplorer::ID_NEW_WIN);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_window", "F3");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));
    new FXMenuSeparator(filemenu);
    mc = new FXMenuCommand(filemenu, _("New &Root Window"), minixferooticon, this, XFileExplorer::ID_SU);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_root_window", "Shift-F3");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));
    new FXMenuSeparator(filemenu);
#if defined(linux)
    mc = new FXMenuCommand(filemenu, _("&Connect to Server..."), miniservericon, this, ID_CONNECT_TO_SERVER);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "connect_to_server", "Shift-F5");
    mc->setAccelText(key);
    new FXMenuSeparator(filemenu);
#endif

    mc = new FXMenuCommand(filemenu, _("New &File..."), mininewfileicon, lpanel, FilePanel::ID_NEW_FILE);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_file", "Ctrl-N");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(filemenu, _("New Fo&lder..."), minifoldernewicon, lpanel, FilePanel::ID_NEW_DIR);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_folder", "F7");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(filemenu, _("New S&ymlink..."), mininewlinkicon, lpanel, FilePanel::ID_NEW_SYMLINK);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_symlink", "Ctrl-J");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(filemenu, _("Go &Home"), minihomeicon, lpanel, FilePanel::ID_GO_HOME);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "go_home", "Ctrl-H");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(filemenu, _("&Refresh"), minireloadicon, this, XFileExplorer::ID_REFRESH);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "refresh", "Ctrl-R");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    new FXMenuSeparator(filemenu);

    mc = new FXMenuCommand(filemenu, _("&Open"), minifileopenicon, lpanel, FilePanel::ID_OPEN);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "open", "Ctrl-O");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(filemenu, _("Re&name..."), minirenameicon, this, XFileExplorer::ID_FILE_RENAME);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "rename", "F2");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(filemenu, _("&Copy to..."), minicopyicon, this, XFileExplorer::ID_FILE_COPYTO);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "copy_to", "F5");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(filemenu, _("&Move to..."), minimoveicon, this, XFileExplorer::ID_FILE_MOVETO);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "move_to", "F6");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(filemenu, _("&Symlink to..."), minilinkicon, this, XFileExplorer::ID_FILE_SYMLINK);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "symlink_to", "Ctrl-S");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(filemenu, _("Mo&ve to Trash"), minideleteicon, this, XFileExplorer::ID_FILE_TRASH);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "move_to_trash", "Del");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(filemenu, _("R&estore From Trash"), minirestoreicon, this, XFileExplorer::ID_FILE_RESTORE);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "restore_from_trash", "Alt-Del");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(filemenu, _("&Delete"), minideletepermicon, this, XFileExplorer::ID_FILE_DELETE);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "delete", "Shift-Del");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    copynamesmc = new FXMenuCommand(filemenu, _("Copy &Path"), minicopyicon, this, XFileExplorer::ID_FILE_COPYNAME);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "copy_names", "Ctrl-Shift-N");
    copynamesmc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, copynamesmc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(filemenu, _("&Properties"), miniattribicon, this, XFileExplorer::ID_FILE_PROPERTIES);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "properties", "F9");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    new FXMenuSeparator(filemenu);

    mc = new FXMenuCommand(filemenu, _("&Quit"), miniquiticon, this, XFileExplorer::ID_QUIT);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "quit", "Ctrl-Q");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    filemenutitle = new FXMenuTitle(menubar, _("&File"), NULL, filemenu);

    // Edit menu
    editmenu = new FXMenuPane(this);

    undoCommand = new FXMenuCommand(editmenu, _("&Undo"), miniundoicon, this, ID_FILE_UNDO);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "undo", "Ctrl-Z");
    undoCommand->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, undoCommand, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    redoCommand = new FXMenuCommand(editmenu, _("&Redo"), miniredoicon, this, ID_FILE_REDO);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "redo", "Ctrl-Y");
    redoCommand->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, redoCommand, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));
    new FXMenuSeparator(editmenu);

    mc = new FXMenuCommand(editmenu, _("&Copy"), minicopyicon, this, XFileExplorer::ID_FILE_COPY);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "copy", "Ctrl-C");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(editmenu, _("C&ut"), minicuticon, this, XFileExplorer::ID_FILE_CUT);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "cut", "Ctrl-X");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(editmenu, _("&Paste"), minipasteicon, this, XFileExplorer::ID_FILE_PASTE);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "paste", "Ctrl-V");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    new FXMenuSeparator(editmenu);

    mc = new FXMenuCommand(editmenu, _("&Select All"), miniselallicon, lpanel, FilePanel::ID_SELECT_ALL);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "select_all", "Ctrl-A");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(editmenu, _("&Deselect All"), miniunselicon, lpanel, FilePanel::ID_DESELECT_ALL);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "deselect_all", "Ctrl-Shift-A");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(editmenu, _("&Invert Selection"), miniinvselicon, lpanel, FilePanel::ID_SELECT_INVERSE);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "invert_selection", "Ctrl-I");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    new FXMenuSeparator(editmenu);
    new FXMenuCommand(editmenu, _("P&references"), miniprefsicon, this, XFileExplorer::ID_PREFS);

    editmenutitle = new FXMenuTitle(menubar, _("&Edit"), NULL, editmenu);

    // View menu
    viewmenu = new FXMenuPane(this);
    new FXMenuCheck(viewmenu, _("&General Toolbar"), generaltoolbar, FXWindow::ID_TOGGLESHOWN);
    new FXMenuCheck(viewmenu, _("&Tools Toolbar"), toolstoolbar, FXWindow::ID_TOGGLESHOWN);
    new FXMenuCheck(viewmenu, _("&Panel Toolbar"), paneltoolbar, FXWindow::ID_TOGGLESHOWN);
    // Targeted once the custom actions controller exists below
    FXMenuCheck* customtoolbarcheck = new FXMenuCheck(viewmenu, _("&Custom Toolbar"));
    // Address-bar placement is selected in Settings, not independently toggled.
    new FXMenuCheck(viewmenu, _("&Status Bar"), this, XFileExplorer::ID_TOGGLE_STATUS);

    new FXMenuSeparator(viewmenu);

    mc = new FXMenuRadio(viewmenu, _("&One Panel"), this, XFileExplorer::ID_SHOW_ONE_PANEL);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "one_panel", "Alt-Shift-1");
    mc->setAccelText(key);

    mc = new FXMenuRadio(viewmenu, _("Folde&rs and Panel"), this, XFileExplorer::ID_SHOW_FOLDERS_ONE_PANEL);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "tree_panel", "Alt-Shift-2");
    mc->setAccelText(key);

    mc = new FXMenuRadio(viewmenu, _("Two &Panels"), this, XFileExplorer::ID_SHOW_TWO_PANELS);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "two_panels", "Alt-Shift-3");
    mc->setAccelText(key);

    mc = new FXMenuRadio(viewmenu, _("Fold&ers and Two Panels"), this, XFileExplorer::ID_SHOW_FOLDERS_TWO_PANELS);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "tree_two_panels", "Alt-Shift-4");
    mc->setAccelText(key);

    new FXMenuSeparator(viewmenu);

    mc = new FXMenuRadio(viewmenu, _("&Vertical Panels"), this, XFileExplorer::ID_VERT_PANELS);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "vert_panels", "Ctrl-Shift-F1");
    mc->setAccelText(key);

    mc = new FXMenuRadio(viewmenu, _("&Horizontal Panels"), this, XFileExplorer::ID_HORZ_PANELS);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "horz_panels", "Ctrl-Shift-F2");
    mc->setAccelText(key);

    new FXMenuCommand(viewmenu, _("&Equal Size Panels"), miniequalpanelsicon, this, XFileExplorer::ID_EQUAL_PANELS);

    new FXMenuSeparator(viewmenu);
    new FXMenuRadio(viewmenu, _("&Details"), lpanel, FilePanel::ID_SHOW_DETAILS);
    new FXMenuRadio(viewmenu, _("&Icons"), lpanel, FilePanel::ID_SHOW_BIG_ICONS);
    new FXMenuRadio(viewmenu, _("&Thumbnails"), lpanel, FilePanel::ID_SHOW_THUMBNAILS);
    new FXMenuSeparator(viewmenu);

    // Icon sizes: the place first, then the choice, matching the Zoom cascade below.
    // The Custom Actions place is added after that object is created, further down (T-04)
    FXMenuPane* iconsizemenu = new FXMenuPane(this);
    FXMenuPane* fileIconSizeMenu = new FXMenuPane(this);
    new FXMenuRadio(fileIconSizeMenu, _("16 px"), lpanel, FilePanel::ID_FILE_ICON_SIZE_16);
    new FXMenuRadio(fileIconSizeMenu, _("24 px"), lpanel, FilePanel::ID_FILE_ICON_SIZE_24);
    new FXMenuRadio(fileIconSizeMenu, _("32 px"), lpanel, FilePanel::ID_FILE_ICON_SIZE_32);
    new FXMenuCascade(iconsizemenu, _("&File Panes"), NULL, fileIconSizeMenu);
    FXMenuPane* treeIconSizeMenu = new FXMenuPane(this);
    new FXMenuRadio(treeIconSizeMenu, _("16 px"), dirpanel, DirPanel::ID_TREE_ICON_SIZE_16);
    new FXMenuRadio(treeIconSizeMenu, _("24 px"), dirpanel, DirPanel::ID_TREE_ICON_SIZE_24);
    new FXMenuRadio(treeIconSizeMenu, _("32 px"), dirpanel, DirPanel::ID_TREE_ICON_SIZE_32);
    new FXMenuCascade(iconsizemenu, _("&Tree and Places"), NULL, treeIconSizeMenu);
    if (generaltoolbar)
    {
        MainToolBar* toolbar = static_cast<MainToolBar*>(generaltoolbar);
        FXMenuPane* mainToolbarIconSizeMenu = new FXMenuPane(this);
        new FXMenuRadio(mainToolbarIconSizeMenu, _("16 px"), toolbar, MainToolBar::ID_SIZE_16);
        new FXMenuRadio(mainToolbarIconSizeMenu, _("24 px"), toolbar, MainToolBar::ID_SIZE_24);
        new FXMenuRadio(mainToolbarIconSizeMenu, _("32 px"), toolbar, MainToolBar::ID_SIZE_32);
        new FXMenuCascade(iconsizemenu, _("&Main Toolbars"), NULL, mainToolbarIconSizeMenu);
    }
    new FXMenuCascade(viewmenu, _("&Icon Sizes"), NULL, iconsizemenu);

    // Thumbnail sizes apply to the file panes only, so the cascade goes straight to the
    // four offered sizes; the value is global and Preferences shows the same one (T-04)
    FXMenuPane* thumbnailsizemenu = new FXMenuPane(this);
    new FXMenuRadio(thumbnailsizemenu, _("96 px"), lpanel->getList(), FileList::ID_THUMB_SIZE_96);
    new FXMenuRadio(thumbnailsizemenu, _("128 px"), lpanel->getList(), FileList::ID_THUMB_SIZE_128);
    new FXMenuRadio(thumbnailsizemenu, _("192 px"), lpanel->getList(), FileList::ID_THUMB_SIZE_192);
    new FXMenuRadio(thumbnailsizemenu, _("256 px"), lpanel->getList(), FileList::ID_THUMB_SIZE_256);
    new FXMenuCascade(viewmenu, _("&Thumbnail Sizes"), NULL, thumbnailsizemenu);

    FXMenuPane* zoommenu = new FXMenuPane(this);
    FXMenuPane* fileZoomMenu = new FXMenuPane(this);
    new FXMenuCommand(fileZoomMenu, _("Zoom &Out"), minizoomouticon, lpanel, FilePanel::ID_ZOOM_OUT);
    new FXMenuCommand(fileZoomMenu, _("Zoom &In"), minizoominicon, lpanel, FilePanel::ID_ZOOM_IN);
    new FXMenuCommand(fileZoomMenu, _("&Reset Zoom"), minizoom100icon, lpanel, FilePanel::ID_ZOOM_RESET);
    new FXMenuCascade(zoommenu, _("&File Panes"), NULL, fileZoomMenu);
    FXMenuPane* treeZoomMenu = new FXMenuPane(this);
    new FXMenuCommand(treeZoomMenu, _("Zoom &Out"), minizoomouticon, dirpanel, DirPanel::ID_TREE_ZOOM_OUT);
    new FXMenuCommand(treeZoomMenu, _("Zoom &In"), minizoominicon, dirpanel, DirPanel::ID_TREE_ZOOM_IN);
    new FXMenuCommand(treeZoomMenu, _("&Reset Zoom"), minizoom100icon, dirpanel, DirPanel::ID_TREE_ZOOM_RESET);
    new FXMenuCascade(zoommenu, _("&Tree and Places"), NULL, treeZoomMenu);
    FXMenuPane* toolbarZoomMenu = new FXMenuPane(this);
    new FXMenuCommand(toolbarZoomMenu, _("Zoom &Out"), minizoomouticon, this, ID_MAIN_TOOLBAR_ZOOM_OUT);
    new FXMenuCommand(toolbarZoomMenu, _("Zoom &In"), minizoominicon, this, ID_MAIN_TOOLBAR_ZOOM_IN);
    new FXMenuCommand(toolbarZoomMenu, _("&Reset Zoom"), minizoom100icon, this, ID_MAIN_TOOLBAR_ZOOM_RESET);
    new FXMenuCascade(zoommenu, _("&Main Toolbars"), NULL, toolbarZoomMenu);
    new FXMenuCascade(viewmenu, _("&Zoom"), NULL, zoommenu);

    viewmenutitle = new FXMenuTitle(menubar, _("&View"), NULL, viewmenu);

    // Bookmarks menu
    bookmarksmenu = new FXMenuPane(this);
    mc = new FXMenuCommand(bookmarksmenu, _("&Bookmark Current Tab..."), miniaddbookicon, this, ID_ADD_BOOKMARK);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "add_bookmark", "Ctrl-B");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    new FXMenuCommand(bookmarksmenu, _("Bookmark &Selected Folders"), NULL, this, ID_BOOKMARK_SELECTED);
    new FXMenuCommand(bookmarksmenu, _("Bookmark All Tabs as &Group..."), NULL, this, ID_ADD_TAB_GROUP);
    tabgroupsmenu = new FXMenuPane(this);
    new FXMenuCascade(bookmarksmenu, _("&Tab Groups"), NULL, tabgroupsmenu);
    rebuildTabGroupsMenu();
    new FXMenuSeparator(bookmarksmenu);
    new FXMenuCommand(bookmarksmenu, _("&Manage Bookmarks..."), miniremovebookicon, this, ID_MANAGE_BOOKMARKS);
    bookmarkssep = new FXMenuSeparator(bookmarksmenu);

    for (int i = 0; i < dirpanel->getNumBookmarks(); i++)
    {
        // Escape ampersand character 
        FXString str = dirpanel->getBookmarkName(i);
        bookmarkmc.push_back(new FXMenuCommand(bookmarksmenu, str.substitute("&", "&&"), NULL, this, ID_BOOKMARK));
    }

    bookmarksmenutitle = new FXMenuTitle(menubar, _("&Bookmarks"), NULL, bookmarksmenu);

    // Left Panel Menu
    lpanelmenu = new FXMenuPane(this);
    new FXMenuCommand(lpanelmenu, _("&Filter..."), minifiltericon, lpanel, FilePanel::ID_FILTER);
    new FXMenuCheck(lpanelmenu, _("&Hidden Files"), lpanel->getList(), FileList::ID_TOGGLE_HIDDEN);
    new FXMenuSeparator(lpanelmenu);
    new FXMenuRadio(lpanelmenu, _("&Details"), lpanel->getList(), IconList::ID_SHOW_DETAILS);
    new FXMenuRadio(lpanelmenu, _("&Icons"), lpanel->getList(), IconList::ID_SHOW_BIG_ICONS);
    new FXMenuRadio(lpanelmenu, _("&Thumbnails"), lpanel->getList(), FileList::ID_TOGGLE_THUMBNAIL_VIEW);
    new FXMenuSeparator(lpanelmenu);
    new FXMenuCommand(lpanelmenu, _("Zoom &Out"), minizoomouticon, lpanel->getList(), FileList::ID_ZOOM_OUT);
    new FXMenuCommand(lpanelmenu, _("Zoom &In"), minizoominicon, lpanel->getList(), FileList::ID_ZOOM_IN);
    new FXMenuCommand(lpanelmenu, _("&Reset Zoom"), minizoom100icon, lpanel->getList(), FileList::ID_ZOOM_RESET);
    new FXMenuSeparator(lpanelmenu);
    new FXMenuRadio(lpanelmenu, _("&Name"), lpanel->getList(), FileList::ID_COL_NAME);
    new FXMenuRadio(lpanelmenu, _("Si&ze"), lpanel->getList(), FileList::ID_COL_SIZE);
    new FXMenuRadio(lpanelmenu, _("T&ype"), lpanel->getList(), FileList::ID_COL_TYPE);
    new FXMenuRadio(lpanelmenu, _("E&xtension"), lpanel->getList(), FileList::ID_COL_EXT);
    new FXMenuRadio(lpanelmenu, _("D&ate"), lpanel->getList(), FileList::ID_COL_DATE);
    new FXMenuRadio(lpanelmenu, _("Us&er"), lpanel->getList(), FileList::ID_COL_USER);
    new FXMenuRadio(lpanelmenu, _("Gr&oup"), lpanel->getList(), FileList::ID_COL_GROUP);
    new FXMenuRadio(lpanelmenu, _("&Permissions"), lpanel->getList(), FileList::ID_COL_PERMS);
    new FXMenuRadio(lpanelmenu, _("&Link"), lpanel->getList(), FileList::ID_COL_LINK);
    new FXMenuRadio(lpanelmenu, _("Deletion Date"), lpanel->getList(), FileList::ID_COL_DELDATE);
    new FXMenuRadio(lpanelmenu, _("Original Path"), lpanel->getList(), FileList::ID_COL_ORIGPATH);
    new FXMenuSeparator(lpanelmenu);
    new FXMenuCheck(lpanelmenu, _("I&gnore Case"), lpanel->getList(), FileList::ID_SORT_CASE);
    new FXMenuCheck(lpanelmenu, _("Fol&ders First"), lpanel->getList(), FileList::ID_DIRS_FIRST);
    new FXMenuCheck(lpanelmenu, _("Re&verse Order"), lpanel->getList(), FileList::ID_SORT_REVERSE);
    FileList::appendFolderSizeMenu(this, lpanelmenu, lpanel->getList());
    lpanelmenutitle = new FXMenuTitle(menubar, _("&Left/Top Panel"), NULL, lpanelmenu);

    // Right Panel Menu
    rpanelmenu = new FXMenuPane(this);
    new FXMenuCommand(rpanelmenu, _("&Filter"), minifiltericon, rpanel, FilePanel::ID_FILTER);
    new FXMenuCheck(rpanelmenu, _("&Hidden Files"), rpanel->getList(), FileList::ID_TOGGLE_HIDDEN);
    new FXMenuSeparator(rpanelmenu);
    new FXMenuRadio(rpanelmenu, _("&Details"), rpanel->getList(), IconList::ID_SHOW_DETAILS);
    new FXMenuRadio(rpanelmenu, _("&Icons"), rpanel->getList(), IconList::ID_SHOW_BIG_ICONS);
    new FXMenuRadio(rpanelmenu, _("&Thumbnails"), rpanel->getList(), FileList::ID_TOGGLE_THUMBNAIL_VIEW);
    new FXMenuSeparator(rpanelmenu);
    new FXMenuCommand(rpanelmenu, _("Zoom &Out"), minizoomouticon, rpanel->getList(), FileList::ID_ZOOM_OUT);
    new FXMenuCommand(rpanelmenu, _("Zoom &In"), minizoominicon, rpanel->getList(), FileList::ID_ZOOM_IN);
    new FXMenuCommand(rpanelmenu, _("&Reset Zoom"), minizoom100icon, rpanel->getList(), FileList::ID_ZOOM_RESET);
    new FXMenuSeparator(rpanelmenu);
    new FXMenuRadio(rpanelmenu, _("&Name"), rpanel->getList(), FileList::ID_COL_NAME);
    new FXMenuRadio(rpanelmenu, _("Si&ze"), rpanel->getList(), FileList::ID_COL_SIZE);
    new FXMenuRadio(rpanelmenu, _("T&ype"), rpanel->getList(), FileList::ID_COL_TYPE);
    new FXMenuRadio(rpanelmenu, _("E&xtension"), rpanel->getList(), FileList::ID_COL_EXT);
    new FXMenuRadio(rpanelmenu, _("D&ate"), rpanel->getList(), FileList::ID_COL_DATE);
    new FXMenuRadio(rpanelmenu, _("Us&er"), rpanel->getList(), FileList::ID_COL_USER);
    new FXMenuRadio(rpanelmenu, _("Gr&oup"), rpanel->getList(), FileList::ID_COL_GROUP);
    new FXMenuRadio(rpanelmenu, _("&Permissions"), rpanel->getList(), FileList::ID_COL_PERMS);
    new FXMenuRadio(rpanelmenu, _("&Link"), rpanel->getList(), FileList::ID_COL_LINK);
    new FXMenuRadio(rpanelmenu, _("Deletion Date"), rpanel->getList(), FileList::ID_COL_DELDATE);
    new FXMenuRadio(rpanelmenu, _("Original Path"), rpanel->getList(), FileList::ID_COL_ORIGPATH);
    new FXMenuSeparator(rpanelmenu);
    new FXMenuCheck(rpanelmenu, _("I&gnore Case"), rpanel->getList(), FileList::ID_SORT_CASE);
    new FXMenuCheck(rpanelmenu, _("&Folders First"), rpanel->getList(), FileList::ID_DIRS_FIRST);
    new FXMenuCheck(rpanelmenu, _("Re&verse Order"), rpanel->getList(), FileList::ID_SORT_REVERSE);
    FileList::appendFolderSizeMenu(this, rpanelmenu, rpanel->getList());
    rpanelmenutitle = new FXMenuTitle(menubar, _("&Right/Bottom Panel"), NULL, rpanelmenu);

    // Scripts menu (dynamic menu)
    scriptsmenu = new MenuPane(this);

    new FXMenuCommand(scriptsmenu, _("&Go to Script Folder"), minigotodiricon, lpanel->getCurrent(),
                      FilePanel::ID_GO_SCRIPTDIR);
    new FXMenuSeparator(scriptsmenu);
    scriptsmenutitle = new FXMenuTitle(menubar, _("&Scripts"), NULL, scriptsmenu);

    // Tools menu
    toolsmenu = new FXMenuPane(this);

    mc = new FXMenuCommand(toolsmenu, _("E&xecute Command..."), minirunicon, this, ID_RUN);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "execute_command", "Ctrl-E");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(toolsmenu, _("&Terminal"), minishellicon, this, XFileExplorer::ID_XTERM);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "terminal", "Ctrl-T");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(toolsmenu, _("&Synchronize Panels"), minisyncpanelsicon, this,
                           XFileExplorer::ID_SYNCHRONIZE_PANELS);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "synchronize_panels", "Ctrl-Shift-Y");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    mc = new FXMenuCommand(toolsmenu, _("Sw&itch Panels"), miniswitchpanelsicon, this, XFileExplorer::ID_SWITCH_PANELS);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "switch_panels", "Ctrl-K");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    new FXMenuCommand(toolsmenu, _("&Go to Script Folder"), minigotodiricon, lpanel, FilePanel::ID_GO_SCRIPTDIR);
    new FXMenuCommand(toolsmenu, _("&Bulk Rename..."), minirenameicon, lpanel, FilePanel::ID_CONTEXT_BULK_RENAME);

    mc = new FXMenuCommand(toolsmenu, _("Search &Files..."), minisearchicon, this, XFileExplorer::ID_FILE_SEARCH);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "search", "Ctrl-F");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

#if defined(linux)
    new FXMenuSeparator(toolsmenu);

    mc = new FXMenuCommand(toolsmenu, _("&Mount"), minidevicemounticon, lpanel, FilePanel::ID_MOUNT);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "mount", "Ctrl-M");
    mc->setAccelText(key);

    mc = new FXMenuCommand(toolsmenu, _("&Unmount"), minideviceunmounticon, lpanel, FilePanel::ID_UMOUNT);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "unmount", "Ctrl-U");
    mc->setAccelText(key);

#endif
    appStartupMark("menus-built");
    customactions = new CustomActionsUI(this, topdock, toolsmenu, menubar);

    // The custom-actions icon size belongs in the View menu too. The object exists only
    // now, so its submenu is added here, and its children are created explicitly if the
    // View menu pane already has its window - the rebuildTabGroupsMenu pattern (T-04)
    {
        FXMenuPane* customActionsIconSizeMenu = new FXMenuPane(this);
        new FXMenuRadio(customActionsIconSizeMenu, _("16 px"), customactions, CustomActionsUI::ID_SIZE_16);
        new FXMenuRadio(customActionsIconSizeMenu, _("24 px"), customactions, CustomActionsUI::ID_SIZE_24);
        new FXMenuRadio(customActionsIconSizeMenu, _("32 px"), customactions, CustomActionsUI::ID_SIZE_32);
        FXMenuCascade* cascade =
            new FXMenuCascade(iconsizemenu, _("&Custom Actions"), NULL, customActionsIconSizeMenu);
        if (iconsizemenu->id()) cascade->create();
    }
    appStartupMark("custom-actions-built");
    customtoolbarcheck->setTarget(customactions);
    customtoolbarcheck->setSelector(CustomActionsUI::ID_TOGGLE);
    toolsmenutitle = new FXMenuTitle(menubar, _("&Tools"), NULL, toolsmenu);

    // Trash menu
    trashmenu = new FXMenuPane(this);

    mc = new FXMenuCommand(trashmenu, _("&Go to Trash"), minitotrashicon, lpanel, FilePanel::ID_GO_TRASH);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "go_to_trash", "Alt-Shift-T");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    new FXMenuCommand(trashmenu, _("&Trash Size"), minideleteicon, this, XFileExplorer::ID_TRASH_SIZE);

    mc = new FXMenuCommand(trashmenu, _("&Empty Trash"), minitrashfullicon, this, XFileExplorer::ID_EMPTY_TRASH);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "empty_trash_can", "Ctrl-Del");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    trashmenutitle = new FXMenuTitle(menubar, _("T&rash"), NULL, trashmenu);

    // Help menu
    helpmenu = new FXMenuPane(this);
    new FXMenuCommand(helpmenu, _("&User Manual"), minihelpicon, this, ID_USER_MANUAL);

    mc = new FXMenuCommand(helpmenu, _("&Help"), minihelpicon, this, ID_HELP);
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "help", "F1");
    mc->setAccelText(key);
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, mc, FXSEL(SEL_COMMAND, FXMenuCommand::ID_ACCEL));

    new FXMenuCommand(helpmenu, _("&About SwordFish"), NULL, this, ID_ABOUT);
    helpmenutitle = new FXMenuTitle(menubar, _("&Help"), NULL, helpmenu);

    // A red menu bar makes a root window easy to tell apart from a normal one
    if (getuid() == 0)
    {
        const FXColor rootcolor = FXRGB(178, 24, 24);
        menubar->setBackColor(rootcolor);
        for (FXWindow* child = menubar->getFirst(); child; child = child->getNext())
        {
            child->setBackColor(rootcolor);
            if (FXMenuCaption* caption = dynamic_cast<FXMenuCaption*>(child))
            {
                caption->setTextColor(FXRGB(255, 255, 255));
            }
            else if (FXLabel* label = dynamic_cast<FXLabel*>(child))
            {
                label->setTextColor(FXRGB(255, 255, 255));
            }
        }
    }

    // Other accelerators
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "edit", "F4");
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, lpanel, FXSEL(SEL_COMMAND, FilePanel::ID_EDIT));

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "view", "Shift-F4");
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, lpanel, FXSEL(SEL_COMMAND, FilePanel::ID_VIEW));

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "compare", "F8");
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, lpanel, FXSEL(SEL_COMMAND, FilePanel::ID_COMPARE));

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "hidden_dirs", "Ctrl-F5");
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, dirpanel, FXSEL(SEL_COMMAND, DirPanel::ID_TOGGLE_HIDDEN));

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "filter", "Ctrl-D");
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, lpanel, FXSEL(SEL_COMMAND, FilePanel::ID_FILTER_CURRENT));

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "hidden_files", "Ctrl-F6");
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, lpanel, FXSEL(SEL_COMMAND, FilePanel::ID_TOGGLE_HIDDEN));

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "thumbnails", "Ctrl-F7");
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, lpanel, FXSEL(SEL_COMMAND, FilePanel::ID_TOGGLE_THUMBNAILS));

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "close", "Ctrl-W");
    hotkey = xf_parseaccel(key);
    getAccelTable()->addAccel(hotkey, this, FXSEL(SEL_COMMAND, XFileExplorer::ID_QUIT));

    // Escape key
    getAccelTable()->addAccel(KEY_Escape, lpanel, FXSEL(SEL_COMMAND, FilePanel::ID_DESELECT_ALL));

    // Make a tool tip
    new FXToolTip(app, 0);

    // Initial focus is on (left) file panel
    panelfocus = FILEPANEL_FOCUS;

    // Trashcan locations
    trashfileslocation = xf_trashdatahome() + PATHSEPSTRING TRASHFILESPATH;
    trashinfolocation = xf_trashdatahome() + PATHSEPSTRING TRASHINFOPATH;

    // Start location (we return to the start location after each chdir)
    startlocation = FXSystem::getCurrentDirectory();

    // Other initializations
    starticonic = iconic;
    startmaximized = maximized;
    startdir1 = "";
    startdir2 = "";
    startURIs = URIs;

    // Read URIs to open on startup
    // Find if startdir1 and startdir2 are specified
    // Get the number of files to open, if any
    for (FXuint n = 0; n < startURIs.size(); n++)
    {
        if (xf_isdirectory(startURIs[n]) || ArchiveDirectory::handles(startURIs[n]))
        {
            if (startdir1 == "")
            {
                startdir1 = startURIs[n];
                continue;
            }
            if (startdir2 == "")
            {
                startdir2 = startURIs[n];
                continue;
            }
        }
        if (xf_isfile(startURIs[n]))
        {
            nbstartfiles++;
        }
    }

    // Flag used when restoring tabs
    if (startdir1 != "")
    {
        startdirs = true;
    }

    prev_width = getWidth();

    // Default programs identifiers
    progs["<txtviewer>"] = TXTVIEWER;
    progs["<txteditor>"] = TXTEDITOR;
    progs["<imgviewer>"] = IMGVIEWER;
    progs["<imgeditor>"] = IMGEDITOR;
    progs["<pdfviewer>"] = PDFVIEWER;
    progs["<audioplayer>"] = AUDIOPLAYER;
    progs["<videoplayer>"] = VIDEOPLAYER;
    progs["<archiver>"] = ARCHIVER;
    transfers = xf_createTransferManager(this);
}


template<typename Panel>
static void saveColumnWidths(FXRegistry& registry, Panel* panel, const char* section)
{
    const char* keys[] = {"name_size", "size_size", "type_size", "ext_size", "date_size",
                          "user_size", "group_size", "perms_size", "link_size"};
    for (FXuint column = 0; column < ARRAYNUMBER(keys); ++column)
    {
        FXint index = panel->getHeaderIndex(FileList::ID_COL_NAME + column);
        if (index >= 0)
            registry.writeUnsignedEntry(section, keys[column], panel->getHeaderSize(index));
    }
}

// Save configuration when quitting
void XFileExplorer::saveConfig(FXbool restarting)
{
    // Check if Xfe was restarted from Preferences dialog
    FXbool restarted = getApp()->reg().readUnsignedEntry("SETTINGS", "restarted", false);

    if (!restarted)
    {
        // Columns order and shown status
        FXuint i = FileList::ID_COL_NAME;
        getApp()->reg().writeUnsignedEntry("SETTINGS", "view_col_name", colShown[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "view_col_size", colShown[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "view_col_type", colShown[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "view_col_ext", colShown[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "view_col_date", colShown[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "view_col_user", colShown[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "view_col_group", colShown[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "view_col_perms", colShown[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "view_col_link", colShown[i++]);

        i = 0;
        getApp()->reg().writeUnsignedEntry("SETTINGS", "id_col_0", idCol[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "id_col_1", idCol[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "id_col_2", idCol[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "id_col_3", idCol[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "id_col_4", idCol[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "id_col_5", idCol[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "id_col_6", idCol[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "id_col_7", idCol[i++]);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "id_col_8", idCol[i++]);
    }

    // Get autosave flag
    FXbool auto_save_layout = getApp()->reg().readUnsignedEntry("OPTIONS", "auto_save_layout", true);

    if (auto_save_layout == true)
    {
        FXString sort_func;

        // Dir panel options
        if (dirpanel->getSortFunc() == DirList::ascendingCase)
        {
            sort_func = "ascendingCase";
        }
        else if (dirpanel->getSortFunc() == DirList::descendingCase)
        {
            sort_func = "descendingCase";
        }
        else if (dirpanel->getSortFunc() == DirList::ascending)
        {
            sort_func = "ascending";
        }
        else if (dirpanel->getSortFunc() == DirList::descending)
        {
            sort_func = "descending";
        }
        else
        {
            sort_func = "ascendingCase";
        }
        getApp()->reg().writeStringEntry("DIR PANEL", "sort_func", sort_func.text());
        getApp()->reg().writeUnsignedEntry("DIR PANEL", "hidden_dir", dirpanel->shownHiddenFiles());

        if (filesearch)
        {
            filesearch->saveSettings();
        }

        // Left panel options
        if (!restarted)
        {
            saveColumnWidths(getApp()->reg(), lpanel, "LEFT PANEL");
        }

        getApp()->reg().writeUnsignedEntry("LEFT PANEL", "deldate_size", lpanel->getDeldateSize());
        getApp()->reg().writeUnsignedEntry("LEFT PANEL", "origpath_size", lpanel->getOrigpathSize());
        getApp()->reg().writeUnsignedEntry("LEFT PANEL", "liststyle", lpanel->getListStyle());
        getApp()->reg().writeUnsignedEntry("LEFT PANEL", "hiddenfiles", lpanel->shownHiddenFiles());
        getApp()->reg().writeUnsignedEntry("LEFT PANEL", "showthumbnails", lpanel->shownThumbnails());

        // Get and write sort function for left panel
        if (lpanel->getSortFunc() == FileList::ascendingCase)
        {
            sort_func = "ascendingCase";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingCaseMix)
        {
            sort_func = "ascendingCaseMix";
        }
        else if (lpanel->getSortFunc() == FileList::descendingCase)
        {
            sort_func = "descendingCase";
        }
        else if (lpanel->getSortFunc() == FileList::descendingCaseMix)
        {
            sort_func = "descendingCaseMix";
        }
        else if (lpanel->getSortFunc() == FileList::ascending)
        {
            sort_func = "ascending";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingMix)
        {
            sort_func = "ascendingMix";
        }
        else if (lpanel->getSortFunc() == FileList::descending)
        {
            sort_func = "descending";
        }
        else if (lpanel->getSortFunc() == FileList::descendingMix)
        {
            sort_func = "descendingMix";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingSize)
        {
            sort_func = "ascendingSize";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingSizeMix)
        {
            sort_func = "ascendingSizeMix";
        }
        else if (lpanel->getSortFunc() == FileList::descendingSize)
        {
            sort_func = "descendingSize";
        }
        else if (lpanel->getSortFunc() == FileList::descendingSizeMix)
        {
            sort_func = "descendingSizeMix";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingType)
        {
            sort_func = "ascendingType";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingTypeMix)
        {
            sort_func = "ascendingTypeMix";
        }
        else if (lpanel->getSortFunc() == FileList::descendingType)
        {
            sort_func = "descendingType";
        }
        else if (lpanel->getSortFunc() == FileList::descendingTypeMix)
        {
            sort_func = "descendingTypeMix";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingExt)
        {
            sort_func = "ascendingExt";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingExtMix)
        {
            sort_func = "ascendingExtMix";
        }
        else if (lpanel->getSortFunc() == FileList::descendingExt)
        {
            sort_func = "descendingExt";
        }
        else if (lpanel->getSortFunc() == FileList::descendingExtMix)
        {
            sort_func = "descendingExtMix";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingDate)
        {
            sort_func = "ascendingDate";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingDateMix)
        {
            sort_func = "ascendingDateMix";
        }
        else if (lpanel->getSortFunc() == FileList::descendingDate)
        {
            sort_func = "descendingDate";
        }
        else if (lpanel->getSortFunc() == FileList::descendingDateMix)
        {
            sort_func = "descendingDateMix";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingUser)
        {
            sort_func = "ascendingUser";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingUserMix)
        {
            sort_func = "ascendingUserMix";
        }
        else if (lpanel->getSortFunc() == FileList::descendingUser)
        {
            sort_func = "descendingUser";
        }
        else if (lpanel->getSortFunc() == FileList::descendingUserMix)
        {
            sort_func = "descendingUserMix";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingGroup)
        {
            sort_func = "ascendingGroup";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingGroupMix)
        {
            sort_func = "ascendingGroupMix";
        }
        else if (lpanel->getSortFunc() == FileList::descendingGroup)
        {
            sort_func = "descendingGroup";
        }
        else if (lpanel->getSortFunc() == FileList::descendingGroupMix)
        {
            sort_func = "descendingGroupMix";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingPerms)
        {
            sort_func = "ascendingPerms";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingPermsMix)
        {
            sort_func = "ascendingPermsMix";
        }
        else if (lpanel->getSortFunc() == FileList::descendingPerms)
        {
            sort_func = "descendingPerms";
        }
        else if (lpanel->getSortFunc() == FileList::descendingPermsMix)
        {
            sort_func = "descendingPermsMix";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingLink)
        {
            sort_func = "ascendingLink";
        }
        else if (lpanel->getSortFunc() == FileList::ascendingLinkMix)
        {
            sort_func = "ascendingLinkMix";
        }
        else if (lpanel->getSortFunc() == FileList::descendingLink)
        {
            sort_func = "descendingLink";
        }
        else if (lpanel->getSortFunc() == FileList::descendingLinkMix)
        {
            sort_func = "descendingLinkMix";
        }
        else
        {
            sort_func = "ascendingCase";
        }
        getApp()->reg().writeStringEntry("LEFT PANEL", "sort_func", sort_func.text());
        getApp()->reg().writeUnsignedEntry("LEFT PANEL", "ignore_case", lpanel->getIgnoreCase());
        getApp()->reg().writeUnsignedEntry("LEFT PANEL", "dirs_first", lpanel->getDirsFirst());

        // Right panel options
        if (!restarted)
        {
            saveColumnWidths(getApp()->reg(), rpanel, "RIGHT PANEL");
        }

        getApp()->reg().writeUnsignedEntry("RIGHT PANEL", "deldate_size", rpanel->getDeldateSize());
        getApp()->reg().writeUnsignedEntry("RIGHT PANEL", "origpath_size", rpanel->getOrigpathSize());
        getApp()->reg().writeUnsignedEntry("RIGHT PANEL", "liststyle", rpanel->getListStyle());
        getApp()->reg().writeUnsignedEntry("RIGHT PANEL", "hiddenfiles", rpanel->shownHiddenFiles());
        getApp()->reg().writeUnsignedEntry("RIGHT PANEL", "showthumbnails", rpanel->shownThumbnails());

        // Get and write sort function for right panel
        if (rpanel->getSortFunc() == FileList::ascendingCase)
        {
            sort_func = "ascendingCase";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingCaseMix)
        {
            sort_func = "ascendingCaseMix";
        }
        else if (rpanel->getSortFunc() == FileList::descendingCase)
        {
            sort_func = "descendingCase";
        }
        else if (rpanel->getSortFunc() == FileList::descendingCaseMix)
        {
            sort_func = "descendingCaseMix";
        }
        else if (rpanel->getSortFunc() == FileList::ascending)
        {
            sort_func = "ascending";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingMix)
        {
            sort_func = "ascendingMix";
        }
        else if (rpanel->getSortFunc() == FileList::descending)
        {
            sort_func = "descending";
        }
        else if (rpanel->getSortFunc() == FileList::descendingMix)
        {
            sort_func = "descendingMix";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingSize)
        {
            sort_func = "ascendingSize";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingSizeMix)
        {
            sort_func = "ascendingSizeMix";
        }
        else if (rpanel->getSortFunc() == FileList::descendingSize)
        {
            sort_func = "descendingSize";
        }
        else if (rpanel->getSortFunc() == FileList::descendingSizeMix)
        {
            sort_func = "descendingSizeMix";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingType)
        {
            sort_func = "ascendingType";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingTypeMix)
        {
            sort_func = "ascendingTypeMix";
        }
        else if (rpanel->getSortFunc() == FileList::descendingType)
        {
            sort_func = "descendingType";
        }
        else if (rpanel->getSortFunc() == FileList::descendingTypeMix)
        {
            sort_func = "descendingTypeMix";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingExt)
        {
            sort_func = "ascendingExt";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingExtMix)
        {
            sort_func = "ascendingExtMix";
        }
        else if (rpanel->getSortFunc() == FileList::descendingExt)
        {
            sort_func = "descendingExt";
        }
        else if (rpanel->getSortFunc() == FileList::descendingExtMix)
        {
            sort_func = "descendingExtMix";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingDate)
        {
            sort_func = "ascendingDate";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingDateMix)
        {
            sort_func = "ascendingDateMix";
        }
        else if (rpanel->getSortFunc() == FileList::descendingDate)
        {
            sort_func = "descendingDate";
        }
        else if (rpanel->getSortFunc() == FileList::descendingDateMix)
        {
            sort_func = "descendingDateMix";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingUser)
        {
            sort_func = "ascendingUser";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingUserMix)
        {
            sort_func = "ascendingUserMix";
        }
        else if (rpanel->getSortFunc() == FileList::descendingUser)
        {
            sort_func = "descendingUser";
        }
        else if (rpanel->getSortFunc() == FileList::descendingUserMix)
        {
            sort_func = "descendingUserMix";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingGroup)
        {
            sort_func = "ascendingGroup";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingGroupMix)
        {
            sort_func = "ascendingGroupMix";
        }
        else if (rpanel->getSortFunc() == FileList::descendingGroup)
        {
            sort_func = "descendingGroup";
        }
        else if (rpanel->getSortFunc() == FileList::descendingGroupMix)
        {
            sort_func = "descendingGroupMix";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingPerms)
        {
            sort_func = "ascendingPerms";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingPermsMix)
        {
            sort_func = "ascendingPermsMix";
        }
        else if (rpanel->getSortFunc() == FileList::descendingPerms)
        {
            sort_func = "descendingPerms";
        }
        else if (rpanel->getSortFunc() == FileList::descendingPermsMix)
        {
            sort_func = "descendingPermsMix";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingLink)
        {
            sort_func = "ascendingLink";
        }
        else if (rpanel->getSortFunc() == FileList::ascendingLinkMix)
        {
            sort_func = "ascendingLinkMix";
        }
        else if (rpanel->getSortFunc() == FileList::descendingLink)
        {
            sort_func = "descendingLink";
        }
        else if (rpanel->getSortFunc() == FileList::descendingLinkMix)
        {
            sort_func = "descendingLinkMix";
        }
        else
        {
            sort_func = "ascendingCase";
        }
        getApp()->reg().writeStringEntry("RIGHT PANEL", "sort_func", sort_func.text());
        getApp()->reg().writeUnsignedEntry("RIGHT PANEL", "ignore_case", rpanel->getIgnoreCase());
        getApp()->reg().writeUnsignedEntry("RIGHT PANEL", "dirs_first", rpanel->getDirsFirst());

        // Global options
        getApp()->reg().writeUnsignedEntry("OPTIONS", "width", (FXuint)getWidth());
        getApp()->reg().writeUnsignedEntry("OPTIONS", "height", (FXuint)getHeight());

        // Window position
        if (save_win_pos)
        {
            getApp()->reg().writeIntEntry("OPTIONS", "xpos", getX());
            getApp()->reg().writeIntEntry("OPTIONS", "ypos", getY());
        }

        
        // Save toolbar positions
        
        // Vector of toolbar parameters
        std::vector<std::vector<int>> tb;

        FXString key;
        int galley = LAYOUT_DOCK_SAME;  // Default galley placement
        
        tb.push_back({generaltoolbar->shown(), (int)generaltoolbar->getDockingSide(), galley, generaltoolbar->getX(), generaltoolbar->getY(), generaltoolbar->getWidth(), generaltoolbar->getHeight()});
        tb.push_back({toolstoolbar->shown(), (int)toolstoolbar->getDockingSide(), galley, toolstoolbar->getX(), toolstoolbar->getY(), toolstoolbar->getWidth(), toolstoolbar->getHeight()});       
        tb.push_back({paneltoolbar->shown(), (int)paneltoolbar->getDockingSide(), galley, paneltoolbar->getX(), paneltoolbar->getY(), paneltoolbar->getWidth(), paneltoolbar->getHeight()});
        tb.push_back({addresstoolbar->shown(), (int)addresstoolbar->getDockingSide(), galley, addresstoolbar->getX(), addresstoolbar->getY(), addresstoolbar->getWidth(), addresstoolbar->getHeight()});
        tb.push_back({tabtoolbar->shown(), (int)tabtoolbar->getDockingSide(), galley, tabtoolbar->getX(), tabtoolbar->getY(), tabtoolbar->getWidth(), tabtoolbar->getHeight()});

        // Sort toolbars at each docking side
        
        // Screen dimensions
        int screen_width = getRoot()->getDefaultWidth();
        int screen_height = getRoot()->getDefaultHeight();

        // Vectors of toolbar positions at docking sides
        std::vector<std::pair<int, int>> top;
        std::vector<std::pair<int, int>> bottom;
        std::vector<std::pair<int, int>> left;
        std::vector<std::pair<int, int>> right;
        
        for (int i = 0; i < NB_TOOLBARS; i++)
        {
            FXbool shown = tb[i][0];
            FXuint dockingside = tb[i][1];
            
            if (shown)
            {
                int x = tb[i][3];
                int y = tb[i][4];
                int w = tb[i][5];
                int h = tb[i][6];

                if (dockingside == LAYOUT_SIDE_BOTTOM)
                {
                    int nl = (int)round((double)y / double(h));  // Line number
                    bottom.push_back(std::make_pair(nl * screen_width + x, i));                   
                }
                else if (dockingside == LAYOUT_SIDE_LEFT)
                {
                    int nc = (int)round((double)x / double(w));  // Column number
                    left.push_back(std::make_pair(nc * screen_height + y, i));                   
                }
                else if (dockingside == LAYOUT_SIDE_RIGHT)
                {
                    int nc = (int)round((double)x / double(w));  // Column number
                    right.push_back(std::make_pair(nc * screen_height + y, i));                   
                }
                else // LAYOUT_SIDE_TOP
                {
                    int nl = (int)round((double)y / double(h));  // Line number
                    top.push_back(std::make_pair(nl * screen_width + x, i));                   
                }
            }
        }
        
        // Sort positions
        sort(top.begin(), top.end());
        sort(bottom.begin(), bottom.end());
        sort(left.begin(), left.end());
        sort(right.begin(), right.end());

        // Find toolbars having next galley placement
        for (int i = 0; i < NB_TOOLBARS; i++)
        {
            FXbool shown = tb[i][0];
            FXuint dockingside = tb[i][1];

            if (shown)
            {                
                if (dockingside == LAYOUT_SIDE_BOTTOM)
                {
                    for (FXuint j = 0; j < bottom.size(); j++)
                    {
                        if (bottom[j].second == i)
                        {                            
                            // Next galley?
                            if (j < bottom.size() - 1)
                            {
                                int i_next = bottom[j + 1].second;
                                int y_next = tb[i_next][4];
                                int y = tb[i][4];
                                
                                if (y_next - y > tb[i][6] / 2)  // Compare to toolbar height / 2
                                {
                                    tb[i_next][2] = LAYOUT_DOCK_NEXT;
                                }
                            }
                        }
                    }
                }
                else if (dockingside == LAYOUT_SIDE_LEFT)
                {
                    for (FXuint j = 0; j < left.size(); j++)
                    {
                        if (left[j].second == i)
                        {
                            // Next galley?
                            if (j > 1)
                            {
                                int i_prev = left[j - 1].second;
                                int x_prev = tb[i_prev][3];
                                int x = tb[i][3];
                                
                                if (x - x_prev > tb[i][5] / 2)  // Compare to toolbar width / 2
                                {
                                    tb[i][2] = LAYOUT_DOCK_NEXT;
                                }
                            }
                        }
                    }
                }
                else if (dockingside == LAYOUT_SIDE_RIGHT)
                {
                    for (FXuint j = 0; j < right.size(); j++)
                    {
                        if (right[j].second == i)
                        {
                            // Next galley?
                            if (j < right.size() - 1)
                            {
                                int i_next = right[j + 1].second;                               
                                int x_next = tb[i_next][3];
                                int x = tb[i][3];
                                
                                if (x_next - x > tb[i][5] / 2)  // Compare to toolbar width / 2
                                {
                                    tb[i_next][2] = LAYOUT_DOCK_NEXT;
                                }
                            }
                        }
                    }
                }
                else // LAYOUT_SIDE_TOP
                {
                    for (FXuint j = 0; j < top.size(); j++)
                    {
                        if (top[j].second == i)
                        {
                            // Next galley?
                            if (j > 1)
                            {
                                int i_prev = top[j - 1].second;
                                int y_prev = tb[i_prev][4];
                                int y = tb[i][4];
                                
                                if (y - y_prev > tb[i][6] / 2)  // Compare to toolbar height / 2
                                {
                                    tb[i][2] = LAYOUT_DOCK_NEXT;
                                }
                            }
                        }
                    }
                }
            }
        }

        // Save toolbar parameters
        key = FXStringVal(tb[0][0]) + ";" + FXStringVal(tb[0][1]) + ";" + FXStringVal(tb[0][2]);
        getApp()->reg().writeStringEntry("OPTIONS", "generaltoolbar", key.text());
        
        key = FXStringVal(tb[1][0]) + ";" + FXStringVal(tb[1][1]) + ";" + FXStringVal(tb[1][2]);
        getApp()->reg().writeStringEntry("OPTIONS", "toolstoolbar", key.text());
       
        key = FXStringVal(tb[2][0]) + ";" + FXStringVal(tb[2][1]) + ";" + FXStringVal(tb[2][2]);
        getApp()->reg().writeStringEntry("OPTIONS", "paneltoolbar", key.text());

        key = FXStringVal(tb[3][0]) + ";" + FXStringVal(tb[3][1]) + ";" + FXStringVal(tb[3][2]);
        getApp()->reg().writeStringEntry("OPTIONS", "addresstoolbar", key.text());

        key = FXStringVal(tb[4][0]) + ";" + FXStringVal(tb[4][1]) + ";" + FXStringVal(tb[4][2]);
        getApp()->reg().writeStringEntry("OPTIONS", "tabtoolbar", key.text());

        // Save toolbar positions at docking sides
        key = "";
        for (FXuint i = 0; i < top.size(); i++)
        {
            key += FXStringVal(top[i].second) + ";";
        }
        getApp()->reg().writeStringEntry("OPTIONS", "top_toolbars", key.text());

        key = "";
        for (FXuint i = 0; i < bottom.size(); i++)
        {
            key += FXStringVal(bottom[i].second) + ";";
        }
        getApp()->reg().writeStringEntry("OPTIONS", "bottom_toolbars", key.text());

        key = "";
        for (FXuint i = 0; i < left.size(); i++)
        {
            key += FXStringVal(left[i].second) + ";";
        }
        getApp()->reg().writeStringEntry("OPTIONS", "left_toolbars", key.text());

        key = "";
        for (FXuint i = 0; i < right.size(); i++)
        {
            key += FXStringVal(right[i].second) + ";";
        }
        getApp()->reg().writeStringEntry("OPTIONS", "right_toolbars", key.text());


        // Status and panels
        getApp()->reg().writeUnsignedEntry("OPTIONS", "status", (FXuint)lpanel->statusbarShown());
        getApp()->reg().writeRealEntry("OPTIONS", "treepanel_tree_pct", (int)(treepanel_tree_pct * 1000) / 1000.0);
        getApp()->reg().writeRealEntry("OPTIONS", "twopanels_lpanel_pct", (int)(twopanels_lpanel_pct * 1000) / 1000.0);
        getApp()->reg().writeRealEntry("OPTIONS", "treetwopanels_tree_pct",
                                       (int)(treetwopanels_tree_pct * 1000) / 1000.0);
        getApp()->reg().writeRealEntry("OPTIONS", "treetwopanels_lpanel_pct",
                                       (int)(treetwopanels_lpanel_pct * 1000) / 1000.0);

        // Panel stacking
        getApp()->reg().writeUnsignedEntry("OPTIONS", "vert_panels", vertpanels);

        // Save panel view only if not given from command line
        if (panel_mode == -1)
        {
            getApp()->reg().writeUnsignedEntry("OPTIONS", "panel_view", (FXuint)panel_view);
        }

        FXString history = "";
        for (int i = 0; i < RunNum; i++)
        {
            // Avoid duplicates
            if ( (i == 1 && history.contains(FXString(RunHistory[i]) + ":") == 0) ||
                 (i != 1 && history.contains(FXString(":") + RunHistory[i] + ":") == 0) )
            {
                history += RunHistory[i];
                history += ":";
            }
        }
        getApp()->reg().writeStringEntry("HISTORY", "run", history.text());

        history = "";
        for (int i = 0; i < OpenNum; i++)
        {
            // Avoid duplicates
            if ( (i == 1 && history.contains(FXString(OpenHistory[i]) + ":") == 0) ||
                 (i != 1 && history.contains(FXString(":") + OpenHistory[i] + ":") == 0) )
            {
                history += OpenHistory[i];
                history += ":";
            }
        }
        getApp()->reg().writeStringEntry("HISTORY", "open", history.text());

        history = "";
        for (int i = 0; i < FilterNum; i++)
        {
            // Avoid duplicates
            if ( (i == 1 && history.contains(FXString(FilterHistory[i]) + ":") == 0) ||
                 (i != 1 && history.contains(FXString(":") + FilterHistory[i] + ":") == 0) )
            {
                history += FilterHistory[i];
                history += ":";
            }
        }
        getApp()->reg().writeStringEntry("HISTORY", "filter", history.text());

        history = "";
        for (int i = 0; i < FindNum; i++)
        {
            // Avoid duplicates
            if ( (i == 1 && history.contains(FXString(FindHistory[i]) + ":") == 0) ||
                 (i != 1 && history.contains(FXString(":") + FindHistory[i] + ":") == 0) )
            {
                history += FindHistory[i];
                history += ":";
            }
        }
        getApp()->reg().writeStringEntry("HISTORY", "find", history.text());

        history = "";
        for (int i = 0; i < ServerNum; i++)
        {
            // Avoid duplicates
            if ( (i == 1 && history.contains(FXString(ServerHistory[i]) + ":") == 0) ||
                 (i != 1 && history.contains(FXString(":") + ServerHistory[i] + ":") == 0) )
            {
                history += ServerHistory[i];
                history += ":";
            }
        }
        getApp()->reg().writeStringEntry("HISTORY", "server", history.text());

        history = "";
        for (int i = 0; i < ShareNum; i++)
        {
            // Avoid duplicates
            if ( (i == 1 && history.contains(FXString(ShareHistory[i]) + ":") == 0) ||
                 (i != 1 && history.contains(FXString(":") + ShareHistory[i] + ":") == 0) )
            {
                history += ShareHistory[i];
                history += ":";
            }
        }
        getApp()->reg().writeStringEntry("HISTORY", "share", history.text());

        history = "";
        for (int i = 0; i < DomainNum; i++)
        {
            // Avoid duplicates
            if ( (i == 1 && history.contains(FXString(DomainHistory[i]) + ":") == 0) ||
                 (i != 1 && history.contains(FXString(":") + DomainHistory[i] + ":") == 0) )
            {
                history += DomainHistory[i];
                history += ":";
            }
        }
        getApp()->reg().writeStringEntry("HISTORY", "domain", history.text());

        history = "";
        for (int i = 0; i < UserNum; i++)
        {
            // Avoid duplicates
            if ( (i == 1 && history.contains(FXString(UserHistory[i]) + ":") == 0) ||
                 (i != 1 && history.contains(FXString(":") + UserHistory[i] + ":") == 0) )
            {
                history += UserHistory[i];
                history += ":";
            }
        }
        getApp()->reg().writeStringEntry("HISTORY", "user", history.text());
            

        // Folders panel mounts list height
        getApp()->reg().writeUnsignedEntry("DIR PANEL", "mounts_height", dirpanel->getMountsHeight());
    }

    // Last visited directories
    getApp()->reg().writeStringEntry("LEFT PANEL", "lastdir", xf_portablepathreference(lpanel->getDirectory()).text());
    getApp()->reg().writeStringEntry("RIGHT PANEL", "lastdir", xf_portablepathreference(rpanel->getDirectory()).text());

    // Read registry file to get settings that could have been changed from another Xfe instance
    FXRegistry* reg = new FXRegistry(getApp()->getAppName(), getApp()->getVendorName());
    reg->read();

    // Preferences are written to disk on Accept, so the file holds the newest choice
    FXbool restore_tabs = reg->readUnsignedEntry("OPTIONS", "restore_tabs",
                                                 getApp()->reg().readUnsignedEntry("OPTIONS", "restore_tabs", false));
    getApp()->reg().writeUnsignedEntry("OPTIONS", "restore_tabs", restore_tabs);

    // Save tabs if required
    if (restore_tabs || restarting)
    {
        lpanel->getTabButtons()->saveTabs("LEFT TABS");
        rpanel->getTabButtons()->saveTabs("RIGHT TABS");
    }
    // Don't save tabs
    else
    {
        getApp()->reg().writeUnsignedEntry("OPTIONS", "current_tab", 0);
        getApp()->reg().deleteSection("LEFT TABS");
        getApp()->reg().deleteSection("RIGHT TABS");
    }
    if (restarting)
    {
        getApp()->reg().writeUnsignedEntry("SETTINGS", "restart_right_panel", getCurrentPanel() == rpanel);
    }
    getApp()->reg().deleteSection("TABS");

    if (reg->readStringEntry("BOOKMARKS", "bookmark0", NULL))
    {
        getApp()->reg().deleteSection("BOOKMARKS");

        FXuint i = 0;
        while (1)
        {
            FXString regkey = "bookmark" + FXStringVal(i);
            FXString data = reg->readStringEntry("BOOKMARKS", regkey.text(), NULL);

            if (data != "")
            {
                getApp()->reg().writeStringEntry("BOOKMARKS", regkey.text(),
                                                 BookmarksList::portableBookmarkData(data).text());
                i++;
            }
            else
            {
                break;
            }
        }
    }
    delete reg;

    FileDict::migrateAssociationIconPaths(getApp()->reg());

    // Reset restarted flag
    getApp()->reg().writeUnsignedEntry("SETTINGS", "restarted", false);

    // Update registry
    getApp()->reg().write();
}


// Make application
void XFileExplorer::create()
{
    // The restart child resumes this session without changing normal startup preferences.
    FXbool restoreSession = getenv("SWORDFISH_RESUME_SESSION") != NULL;
    unsetenv("SWORDFISH_RESUME_SESSION");

    // Shade the tool bars slightly so they stand apart from the menu bar and the file lists
    FXColor toolbarcolor = xf_barcolor(getApp(), 1);
    xf_shadebar(topdock, toolbarcolor);
    xf_shadebar(bottomdock, toolbarcolor);
    xf_shadebar(leftdock, toolbarcolor);
    xf_shadebar(rightdock, toolbarcolor);

    // Switch to two panels mode if startdir2 was specified
    // and no particular panel mode was selected
    if ((startdir2 != "") && (panel_mode == -1))
    {
        panel_mode = 2;
    }

    // Possibly select panel mode from the command line option
    // or revert to last saved panel view
    switch (panel_mode)
    {
    case 0:
        panel_view = TREE_PANEL;
        break;

    case 1:
        panel_view = ONE_PANEL;
        break;

    case 2:
        panel_view = TWO_PANELS;
        break;

    case 3:
        panel_view = TREE_TWO_PANELS;
        break;

    default:
        panel_view = getApp()->reg().readUnsignedEntry("OPTIONS", "panel_view", TREE_PANEL);
    }

    int width = getApp()->reg().readUnsignedEntry("OPTIONS", "width", DEFAULT_WINDOW_WIDTH);
    int height = getApp()->reg().readUnsignedEntry("OPTIONS", "height", DEFAULT_WINDOW_HEIGHT);
    save_win_pos = getApp()->reg().readUnsignedEntry("SETTINGS", "save_win_pos", false);
    if (save_win_pos)
    {
        int xpos = getApp()->reg().readIntEntry("OPTIONS", "xpos", DEFAULT_WINDOW_XPOS);
        int ypos = getApp()->reg().readIntEntry("OPTIONS", "ypos", DEFAULT_WINDOW_YPOS);
        xf_fitwindowtoscreen(width, height, &xpos, &ypos);
        position(xpos, ypos, width, height);
    }
    else
    {
        xf_fitwindowtoscreen(width, height);
        position(getX(), getY(), width, height);
    }

    FXMainWindow::create();
    appStartupMark("window-resources-created");

    twopanels_lpanel_pct = getApp()->reg().readRealEntry("OPTIONS", "twopanels_lpanel_pct", 0.50);
    treepanel_tree_pct = getApp()->reg().readRealEntry("OPTIONS", "treepanel_tree_pct", 0.20);
    treetwopanels_tree_pct = getApp()->reg().readRealEntry("OPTIONS", "treetwopanels_tree_pct", 0.20);
    treetwopanels_lpanel_pct = getApp()->reg().readRealEntry("OPTIONS", "treetwopanels_lpanel_pct", 0.40);

    // Complete scripts menu
    FXString scriptpath = xf_scriptpath();
    readScriptDir(this, scriptsmenu, scriptpath);

    // Window width and height
    int window_width = getWidth();
    int window_height = getHeight();

    switch (panel_view)
    {
    case ONE_PANEL:
        rpanel->hide();
        dirpanel->hide();

        // Handle drag corner
        rpanel->showCorner(false);
        lpanel->showCorner(true);

        // Handle active icon
        lpanel->showActiveIcon(false);
        lpanel->setWidth((int)round(1.0 * window_width));
        break;

    case TWO_PANELS:
        dirpanel->hide();
        if (vertpanels)
        {
            lpanel->setWidth((int)round(twopanels_lpanel_pct * window_width));
        }
        else
        {
            lpanel->setHeight((int)round(twopanels_lpanel_pct * window_height));
        }

        // Handle drag corner
        rpanel->showCorner(true);
        lpanel->showCorner(false);

        // Handle active icon
        lpanel->showActiveIcon(true);
        break;

    case TREE_PANEL:
        rpanel->hide();
        dirpanel->setWidth((int)round(treepanel_tree_pct * window_width));
        lpanel->setWidth((int)round((1.0 - treepanel_tree_pct) * window_width));

        // Handle drag corner
        rpanel->showCorner(false);
        lpanel->showCorner(true);

        // Handle active icon
        lpanel->showActiveIcon(true);
        break;

    case TREE_TWO_PANELS:
        dirpanel->setWidth((int)round(treetwopanels_tree_pct * window_width));
        if (vertpanels)
        {
            lpanel->setWidth((int)round(treetwopanels_lpanel_pct * window_width));
        }
        else
        {
            lpanel->setHeight((int)round(treetwopanels_lpanel_pct * window_height));
        }

        // Handle drag corner
        rpanel->showCorner(true);
        lpanel->showCorner(false);

        // Handle active icon
        lpanel->showActiveIcon(true);
        break;
    }

    if (!getApp()->reg().readUnsignedEntry("OPTIONS", "status", true))
    {
        handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_TOGGLE_STATUS), NULL);
    }

    file_tooltips = getApp()->reg().readUnsignedEntry("SETTINGS", "file_tooltips", true);
    relative_resize = getApp()->reg().readUnsignedEntry("SETTINGS", "relative_resize", true);
    always_show_tabbar = getApp()->reg().readUnsignedEntry("OPTIONS", "always_show_tabbar", true);

    // Wheel scrolling
    int wheellines = getApp()->reg().readUnsignedEntry("SETTINGS", "wheellines", 5);
    getApp()->setWheelLines(wheellines);

    // Scrollbar size
    int barsize = getApp()->reg().readUnsignedEntry("SETTINGS", "scrollbarsize", 12);
    getApp()->setScrollBarSize(barsize);

    // If there are only files to open, tell Xfe not to show its window
    winshow = true;
    if ((startdir1 == "") && (startdir2 == "") && (nbstartfiles > 0))
    {
        winshow = false;
    }

    // Set file panels list style
    liststyle = getApp()->reg().readUnsignedEntry("LEFT PANEL", "liststyle", ICONLIST_DETAILED | ICONLIST_AUTOSIZE);
    lpanel->setListStyle(liststyle);
    liststyle = getApp()->reg().readUnsignedEntry("RIGHT PANEL", "liststyle", ICONLIST_DETAILED | ICONLIST_AUTOSIZE);
    rpanel->setListStyle(liststyle);

    // Show or hide hidden files listed in panels
    FXbool hiddenfiles = getApp()->reg().readUnsignedEntry("LEFT PANEL", "hiddenfiles", 0);
    lpanel->showHiddenFiles(hiddenfiles);
    hiddenfiles = getApp()->reg().readUnsignedEntry("RIGHT PANEL", "hiddenfiles", 0);
    rpanel->showHiddenFiles(hiddenfiles);

    // Show or hide hidden directories listed in dirpanel
    FXbool hidden_dir = getApp()->reg().readUnsignedEntry("DIR PANEL", "hidden_dir", 0);
    dirpanel->showHiddenFiles(hidden_dir);

    // Read start directory mode
    FXuint startdirmode = getApp()->reg().readUnsignedEntry("OPTIONS", "startdir_mode", START_HOMEDIR);

    if (restoreSession)
    {
        startdir1 = xf_resolveportablepath(getApp()->reg().readStringEntry("LEFT PANEL", "lastdir", ROOTDIR));
        startdir2 = xf_resolveportablepath(getApp()->reg().readStringEntry("RIGHT PANEL", "lastdir", ROOTDIR));
    }

    // Open left and right panels in starting directories (if specified) or in home / current or last directory
    if (startdir1 == "")
    {
        switch (startdirmode)
        {
        case START_HOMEDIR:
            startdir1 = FXSystem::getHomeDirectory();
            break;

        case START_CURRENTDIR:
            startdir1 = FXSystem::getCurrentDirectory();
            break;

        case START_LASTDIR:
            startdir1 = xf_resolveportablepath(getApp()->reg().readStringEntry("LEFT PANEL", "lastdir", ROOTDIR));
            break;
        }
    }
    if (startdir2 == "")
    {
        switch (startdirmode)
        {
        case START_HOMEDIR:
            startdir2 = FXSystem::getHomeDirectory();
            break;

        case START_CURRENTDIR:
            startdir2 = FXSystem::getCurrentDirectory();
            break;

        case START_LASTDIR:
            startdir2 = xf_resolveportablepath(getApp()->reg().readStringEntry("RIGHT PANEL", "lastdir", ROOTDIR));
            break;
        }
    }

    lpanel->setDirectory(startdir1, true);
    lpanel->setPathLink(startdir1);
    lpanel->setPathText(startdir1);
    rpanel->setDirectory(startdir2, true);
    rpanel->setPathLink(startdir2);
    rpanel->setPathText(startdir2);
    dirpanel->setDirectory(startdir1, true);
    lpanel->getList()->bindColumnSettings("LEFT PANEL", "LEFT TABS");
    rpanel->getList()->bindColumnSettings("RIGHT PANEL", "RIGHT TABS");
    appStartupMark("start-folders-opened");

    // Open file on startup, if any
    if (nbstartfiles > 0)
    {
        openFiles(startURIs);
    }

    // History
    FXString history = getApp()->reg().readStringEntry("HISTORY", "run", "");
    FXString histent;
    RunNum = 0;
    if (history != "")
    {
        int i;
        for (i = 0; ; i++)
        {
            if (i < RUN_HIST_SIZE)
            {
                histent = history.section(':', i);
                if (xf_strequal(histent.text(), ""))
                {
                    break;
                }
                xf_strlcpy(RunHistory[i], histent.text(), MAX_COMMAND_SIZE);
            }
            else
            {
                break;
            }
        }
        RunNum = i;
    }

    history = getApp()->reg().readStringEntry("HISTORY", "open", "");
    histent = "";
    OpenNum = 0;
    if (history != "")
    {
        int i;
        for (i = 0; ; i++)
        {
            if (i < OPEN_HIST_SIZE)
            {
                histent = history.section(':', i);
                if (xf_strequal(histent.text(), ""))
                {
                    break;
                }
                xf_strlcpy(OpenHistory[i], histent.text(), MAX_COMMAND_SIZE);
            }
            else
            {
                break;
            }
        }
        OpenNum = i;
    }

    history = getApp()->reg().readStringEntry("HISTORY", "filter", "");
    histent = "";
    FilterNum = 0;
    if (history != "")
    {
        int i;
        for (i = 0; ; i++)
        {
            if (i < FILTER_HIST_SIZE)
            {
                histent = history.section(':', i);
                if (xf_strequal(histent.text(), ""))
                {
                    break;
                }
                xf_strlcpy(FilterHistory[i], histent.text(), MAX_PATTERN_SIZE);
            }
            else
            {
                break;
            }
        }
        FilterNum = i;
    }

    history = getApp()->reg().readStringEntry("HISTORY", "find", "");
    histent = "";
    FindNum = 0;
    if (history != "")
    {
        int i;
        for (i = 0; ; i++)
        {
            if (i < FIND_HIST_SIZE)
            {
                histent = history.section(':', i);
                if (xf_strequal(histent.text(), ""))
                {
                    break;
                }
                xf_strlcpy(FindHistory[i], histent.text(), MAX_FIND_SIZE);
            }
            else
            {
                break;
            }
        }
        FindNum = i;
    }

    history = getApp()->reg().readStringEntry("HISTORY", "server", "");
    histent = "";
    ServerNum = 0;
    if (history != "")
    {
        int i;
        for (i = 0; ; i++)
        {
            if (i < SERVER_HIST_SIZE)
            {
                histent = history.section(':', i);
                if (xf_strequal(histent.text(), ""))
                {
                    break;
                }
                xf_strlcpy(ServerHistory[i], histent.text(), MAX_SERVER_SIZE);
            }
            else
            {
                break;
            }
        }
        ServerNum = i;
    }

    history = getApp()->reg().readStringEntry("HISTORY", "share", "");
    histent = "";
    ShareNum = 0;
    if (history != "")
    {
        int i;
        for (i = 0; ; i++)
        {
            if (i < SHARE_HIST_SIZE)
            {
                histent = history.section(':', i);
                if (xf_strequal(histent.text(), ""))
                {
                    break;
                }
                xf_strlcpy(ShareHistory[i], histent.text(), MAX_SHARE_SIZE);
            }
            else
            {
                break;
            }
        }
        ShareNum = i;
    }

    history = getApp()->reg().readStringEntry("HISTORY", "domain", "");
    histent = "";
    DomainNum = 0;
    if (history != "")
    {
        int i;
        for (i = 0; ; i++)
        {
            if (i < DOMAIN_HIST_SIZE)
            {
                histent = history.section(':', i);
                if (xf_strequal(histent.text(), ""))
                {
                    break;
                }
                xf_strlcpy(DomainHistory[i], histent.text(), MAX_DOMAIN_SIZE);
            }
            else
            {
                break;
            }
        }
        DomainNum = i;
    }

    history = getApp()->reg().readStringEntry("HISTORY", "user", "");
    histent = "";
    UserNum = 0;
    if (history != "")
    {
        int i;
        for (i = 0; ; i++)
        {
            if (i < USER_HIST_SIZE)
            {
                histent = history.section(':', i);
                if (xf_strequal(histent.text(), ""))
                {
                    break;
                }
                xf_strlcpy(UserHistory[i], histent.text(), MAX_USER_SIZE);
            }
            else
            {
                break;
            }
        }
        UserNum = i;
    }

    getApp()->forceRefresh();

    // Running as root?
    FXbool root_warn = getApp()->reg().readUnsignedEntry("OPTIONS", "root_warn", true);
    if ((getuid() == 0) && root_warn)
    {
        MessageBox::information(this, BOX_OK, _("Warning"), _("Running Swordfish as root!"));
    }

    // Initial focus is always on the left panel
    lpanel->setFocusOnList();

#if defined(linux)
    // Warning message if a mount point is down
    FXbool mount_warn = getApp()->reg().readUnsignedEntry("OPTIONS", "mount_warn", true);
    if (mount_warn)
    {
        int d;
        for (d = updevices->first(); d < updevices->size(); d = updevices->next(d))
        {
            if (xf_strequal(updevices->data(d), "down"))
            {
                MessageBox::warning(this, BOX_OK, _("Warning"), _("Mount point %s is not responding..."),
                                    updevices->key(d));
            }
        }

        // Archives opened by older versions with archivemount stay writable and visible to other programs
        FXString archivemounts;
        FILE* mtab = setmntent("/proc/self/mounts", "r");
        if (mtab)
        {
            struct mntent* mnt;
            while ((mnt = getmntent(mtab)) != NULL)
            {
                if (strcmp(mnt->mnt_type, "fuse.archivemount") == 0 &&
                    xf_isdirectory(mnt->mnt_dir) && access(mnt->mnt_dir, R_OK) == 0)
                {
                    archivemounts += FXString("\n") + mnt->mnt_dir;
                }
            }
            endmntent(mtab);
        }
        if (!archivemounts.empty())
        {
            archivemounts = archivemounts.after('\n');
            FXString logged = archivemounts;
            appLog(APP_LOG_FILE_OPERATIONS, "legacy-archive-mounts",
                   "paths=\"" + logged.substitute('\n', ':') + "\"");
            MessageBox::warning(this, BOX_OK, _("Archive Mounts"),
                                _("These archives were opened as folders by an earlier version and are still mounted:\n%s\n\n"
                                  "Other programs can see and change their contents. To save any changes and close a mount, "
                                  "right-click the mount folder and choose Close Archive Mount."),
                                archivemounts.text());
        }
    }
#endif

    // If no Xfe local configuration exists (i.e. at first call or after a purge of the configuration files),
    // copy the global swordfishrc file to the local configuration directory, and read / write the registry
    int mask;
    FXString configlocation = xdgconfighome + PATHSEPSTRING XFECONFIGPATH;
    FXString configpath = configlocation + PATHSEPSTRING XFECONFIGNAME;

    if (!xf_existfile(configpath))
    {
        // Create ~/.config/swordfish directory if it doesn't exist
        if (!xf_existfile(configlocation))
        {
            // Create the ~/.config/swordfish directory according to the umask
            mask = umask(0);
            umask(mask);
            errno = 0;
            int ret = xf_mkpath(configlocation.text(), 511 & ~mask);
            int errcode = errno;
            if (ret == -1)
            {
                if (errcode)
                {
                    MessageBox::error(this, BOX_OK, _("Error"), _("Can.t create Swordfish config folder %s: %s"),
                                      configlocation.text(), strerror(errcode));
                }
                else
                {
                    MessageBox::error(this, BOX_OK, _("Error"), _("Can.t create Swordfish config folder %s"),
                                      configlocation.text());
                }
            }
        }

        // Copy the bundled defaults in portable mode, otherwise check standard install locations.
        if (getenv("SWORDFISH_PORTABLE"))
        {
            FXString bundledconfig = FXPath::directory(execpath) + "/../share/swordfish/swordfishrc";
            if (xf_existfile(bundledconfig))
            {
                FXFile::copy(bundledconfig, configpath, false);
            }
        }
        else if (xf_existfile("/usr/share/swordfish/swordfishrc"))
        {
            FXFile::copy("/usr/share/swordfish/swordfishrc", configpath, false);
        }
        else if (xf_existfile("/usr/local/share/swordfish/swordfishrc"))
        {
            FXFile::copy("/usr/local/share/swordfish/swordfishrc", configpath, false);
        }
        else if (xf_existfile("/opt/local/share/swordfish/swordfishrc"))
        {
            FXFile::copy("/opt/local/share/swordfish/swordfishrc", configpath, false);
        }
        // If nothing is found, display a file dialog to let the user choose the right place
        else
        {
            FileDialog browse(this, _("No global swordfishrc file found! Please select a configuration file..."));

            const char* patterns[] =
            {
                _("Swordfish configuration file"), "*swordfishrc*", NULL
            };
            browse.setFilename(ROOTDIR);
            browse.setPatternList(patterns);

            if (browse.execute())
            {
                FXString path = browse.getFilename();
                FXFile::copy(path, configpath, false);
            }
            else
            {
                MessageBox::error(this, BOX_OK, _("Error"),
                                  _("Swordfish cannot run without a global swordfishrc configuration file"));
                exit(EXIT_FAILURE);
            }
        }

        // Read and write the registry
        getApp()->reg().read();
        getApp()->reg().write();
    }

    // Create trash can files directory if it doesn't exist
    if (!xf_existfile(trashfileslocation))
    {
        // Create the trash can files directory according to the umask
        mask = umask(0);
        umask(mask);
        errno = 0;
        int ret = xf_mkpath(trashfileslocation.text(), 511 & ~mask);
        int errcode = errno;
        if (ret == -1)
        {
            if (errcode)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't create trash can 'files' folder %s: %s"),
                                  trashfileslocation.text(), strerror(errcode));
            }
            else
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't create trash can 'files' folder %s"),
                                  trashfileslocation.text());
            }
        }
    }

    // Create trash can info directory if it doesn't exist
    if (!xf_existfile(trashinfolocation))
    {
        // Create the trash can info directory according to the umask
        mask = umask(0);
        umask(mask);
        errno = 0;
        int ret = xf_mkpath(trashinfolocation.text(), 511 & ~mask);
        int errcode = errno;
        if (ret == -1)
        {
            if (errcode)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't create trash can 'info' folder %s: %s"),
                                  trashinfolocation.text(), strerror(errcode));
            }
            else
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't create trash can 'info' folder %s"),
                                  trashinfolocation.text());
            }
        }
    }

#ifdef STARTUP_NOTIFICATION
    startup_completed();
#endif

    // Restore tabs if required
    FXbool restore_tabs = getApp()->reg().readUnsignedEntry("OPTIONS", "restore_tabs", false);
    FilePanel* tabpanels[] = {lpanel, rpanel};
    const char* sections[] = {"LEFT TABS", "RIGHT TABS"};
    for (int pane = 0; pane < 2; pane++)
    {
        TabButtons* tabs = tabpanels[pane]->getTabButtons();
        FXbool restored = false;
        if (restoreSession || (restore_tabs && !startdirs))
        {
            const char* section = sections[pane];
            FXuint selected = getApp()->reg().readUnsignedEntry(section, "current_tab", 0);
            // Migrate the former shared tab list to the left pane.
            if (pane == 0 && !getApp()->reg().existingSection("LEFT TABS"))
            {
                section = "TABS";
                selected = getApp()->reg().readUnsignedEntry("OPTIONS", "current_tab", 0);
            }
            restored = tabs->restoreTabs(section, selected);
        }
        if (!restored && always_show_tabbar)
        {
            tabs->addTab(tabpanels[pane]->getDirectory(), false);
        }
    }

    if (restoreSession)
    {
        FilePanel* active = getApp()->reg().readUnsignedEntry("SETTINGS", "restart_right_panel", false) ?
                            rpanel : lpanel;
        active->setActive();
        dirpanel->setDirectory(active->getDirectory(), true);
    }

    appStartupMark("tabs-restored");

    // Show window
    if (winshow)
    {
        show();
    }
    appStartupMark("window-shown");

    // Tell Xfe to stop, if we didn't show its window
    if (!winshow)
    {
        stop = true;
    }

    // Possibly start iconic or maximized
    if (starticonic)
    {
        minimize();
    }
    if (startmaximized)
    {
        maximize();
    }
    else if (!starticonic)
    {
        xf_maximizeifscreensized(this);
    }

    applyTheme(Theme::current(getApp()));
    appStartupMark("theme-applied");
    getApp()->addChore(this, ID_STARTUP_IDLE);
    if (xf_portablesettingswatching())
        getApp()->addTimeout(this, ID_PORTABLE_SETTINGS_CHECK, 1000);

    // Restarts and root windows do not add backups of the same profile
    FXbool skipBackup = getenv("SWORDFISH_SKIP_BACKUP") != NULL;
    unsetenv("SWORDFISH_SKIP_BACKUP");
    if (!restoreSession && !skipBackup && getuid() != 0 &&
        getApp()->reg().readUnsignedEntry("OPTIONS", "backup_on_start", false))
    {
        // The result of this request is collected by onBackupCheck alone (S9-046, S9-053)
        FXString backupError;
        if (ProfileBackup::startBackground(ProfileBackup::keepCount(getApp()), backupRequest, backupError))
            getApp()->addTimeout(this, ID_BACKUP_CHECK, 500);
        else if (!backupError.empty())
            appLog(APP_LOG_ERRORS, "profile-backup-failed", backupError);
    }
}

// Runs once pending startup events are handled, i.e. when the window can respond to input
long XFileExplorer::onStartupIdle(FXObject*, FXSelector, void*)
{
    getApp()->flush(true);
    appStartupFinish("ready-for-input");
    startAutomounter();
    return 1;
}

// Checks run after the window is usable: udisksctl may take seconds to answer
void XFileExplorer::startAutomounter()
{
#if defined(linux) && defined(XFE_AUTOMOUNTER)

    // Non root user
    if (getuid())
    {        
        // Automount status 
        FXbool automount = getApp()->reg().readUnsignedEntry("OPTIONS", "automount", false);
        FXbool automountCheckFailed = false;

        // Query the host service, not localized column headings or bundled libraries.
        if (automount)
        {
            FXString output;

            if (!xf_hostcommandoutput("timeout -k 2 10 udisksctl status", output))
            {
                appLog(APP_LOG_ERRORS, "automount-service-check-failed", output);
                MessageBox::error(this, BOX_OK, _("Error"),
                                  _("Unable to query the system disk service using udisksctl.\n"
                                    "Automount is disabled for this session; your preference is unchanged.\n\n%s"),
                                  output.text());
                automount = false;
                automountCheckFailed = true;
            }            
        }
        
        // Check if the Swordfish automounter is running for the actual user
        FXString cmd = "pgrep -x -u "+ FXSystem::userName(FXSystem::user()) + " swf-automount";
        FXString pid = xf_getcommandoutput(cmd);

        // Restart flag
        FXbool restart_automount = getApp()->reg().readUnsignedEntry("OPTIONS", "restart_automount", false);
       
        // Stop automounter if running and (disabled or (enabled and restart))
        if (!automountCheckFailed && (pid != "") && (!automount || restart_automount))
        {
            cmd = "killall -q -u " + FXSystem::userName(FXSystem::user()) + " swf-automount";
            int ret = system(cmd.text());
            if (ret < 0)
            {
                fprintf(stderr, _("Error: Can't execute command %s"), cmd.text());
            }            
        }
        
        // Start automounter if enabled and (not running or (running and restart)
        if (automount && ( (pid == "") || ( (pid != "") && restart_automount) ) )
        {
            // Run  automounter
            cmd = "swf-automount &";
            int ret = system(cmd.text());
            if (ret < 0)
            {
                fprintf(stderr, _("Error: Can't execute command %s"), cmd.text());
            }            
        }

        // Reset restart flag
        getApp()->reg().writeUnsignedEntry("OPTIONS", "restart_automount", false);
    }
#endif
}

long XFileExplorer::onBackupCheck(FXObject*, FXSelector, void*)
{
    ProfileBackup::Outcome outcome = ProfileBackup::Outcome::Failed;
    FXString name, error;
    if (!ProfileBackup::finished(backupRequest, outcome, name, error))
    {
        // Preferences collects the result of a backup it started
        if (ProfileBackup::busy()) getApp()->addTimeout(this, ID_BACKUP_CHECK, 500);
        return 1;
    }
    if (outcome == ProfileBackup::Outcome::Created)
        appLog(APP_LOG_SETTINGS, "profile-backup-created", "name=\"" + name + "\"");
    else if (outcome == ProfileBackup::Outcome::NothingToBackUp)
        appLog(APP_LOG_SETTINGS, "profile-backup-skipped", "the settings folder is empty");
    else appLog(APP_LOG_ERRORS, "profile-backup-failed", error);
    return 1;
}

// Start a fresh window without saving this window's settings, then close this one
FXbool XFileExplorer::restartWithoutSaving(FXString& error)
{
    xf_blocksettingswrites();
    setenv("SWORDFISH_SKIP_BACKUP", "1", 1);
    FXbool started = restartWithPortableSettings(error);
    unsetenv("SWORDFISH_SKIP_BACKUP");
    if (!started) return false;
    Preview::shutdown();
    getApp()->exit(EXIT_SUCCESS);
    return true;
}

void XFileExplorer::applyTheme(const Theme& theme, FXWindow* subtree)
{
    if (!subtree)
    {
        getApp()->setBaseColor(theme.colorFor("main", "background"));
        getApp()->setBorderColor(theme.colorFor("main", "border"));
        getApp()->setBackColor(theme.colorFor("main", "field"));
        getApp()->setForeColor(theme.colorFor("main", "foreground"));
        getApp()->setSelbackColor(theme.colorFor("main", "selection_background"));
        getApp()->setSelforeColor(theme.colorFor("main", "selection_foreground"));
        getApp()->setHiliteColor(makeHiliteColor(getApp()->getBaseColor()));
        getApp()->setShadowColor(makeShadowColor(getApp()->getBaseColor()));
        xf_reblendicons(getApp()->getBaseColor(), getApp()->getBackColor());
        setMainToolbarIconSize(xf_toolbariconsize(getApp(), "maintoolbariconsize"));
        if (dirpanel) dirpanel->setIconSize(xf_toolbariconsize(getApp(), "treepaniconsize"));
        listbackcolor = theme.colorFor("list", "background");
        listforecolor = theme.colorFor("list", "foreground");
        highlightcolor = theme.colorFor("list", "alternate");
        pbarcolor = theme.color[9];
        attentioncolor = theme.color[10];
        scrollbarcolor = theme.colorFor("scrollbars", "background");
        FXString description = theme.property("main", "font");
        if (!description.empty() && description != getApp()->getNormalFont()->getFont())
        {
            FXFont* normal = getApp()->getNormalFont();
            normal->destroy();
            normal->setFont(description);
            normal->create();
        }
    }
    setWindowBackground(this, theme.property("main", "background_image"), theme.property("main", "image_mode"),
                        backgroundImageOpacity(theme.property("main", "image_opacity")), theme.assetRoot,
                        theme.property("main", "image_scope"), lpanel, rpanel, dirpanel);
    applyThemeWidgets(subtree ? subtree : this, theme, themeFonts);
    if (!getuid())
    {
        FXColor rootColor = FXRGB(180, 0, 0);
        menubar->setBackColor(rootColor);
        for (FXWindow* child = menubar->getFirst(); child; child = child->getNext())
        {
            child->setBackColor(rootColor);
            if (FXMenuCaption* caption = dynamic_cast<FXMenuCaption*>(child)) caption->setTextColor(FXRGB(255, 255, 255));
        }
    }
    if (!subtree && id())
    {
        Display* display = static_cast<Display*>(getApp()->getDisplay());
        Atom opacity = XInternAtom(display, "_NET_WM_WINDOW_OPACITY", False);
        FXint percent = theme.property("main", "opacity").empty() ? 100 : FXIntVal(theme.property("main", "opacity"));
        if (percent >= 100) XDeleteProperty(display, id(), opacity);
        else
        {
            unsigned long value = static_cast<unsigned long>(0xffffffffUL * (FXCLAMP(20, percent, 100) / 100.0));
            XChangeProperty(display, id(), opacity, XA_CARDINAL, 32, PropModeReplace,
                              reinterpret_cast<unsigned char*>(&value), 1);
        }
    }
    recalc();
    update();
}

long XFileExplorer::onThemeRequest(FXObject*, FXSelector, void* pointer)
{
    applyTheme(Theme::current(getApp()), static_cast<FXWindow*>(pointer));
    return 1;
}

// Destructor
XFileExplorer::~XFileExplorer()
{
    xf_destroyTransferManager(transfers);
    delete customactions;
    delete menubar;
    delete addresstoolbar;
    delete filemenu;
    delete toolsmenu;
    delete trashmenu;
    delete editmenu;
    delete viewmenu;
    delete lpanelmenu;
    delete rpanelmenu;
    delete scriptsmenu;
    delete helpmenu;
    delete filemenutitle;
    delete trashmenutitle;
    delete editmenutitle;
    delete viewmenutitle;
    delete lpanelmenutitle;
    delete rpanelmenutitle;
    delete scriptsmenutitle;
    delete helpmenutitle;
    delete generaltoolbar;
    delete paneltoolbar;
    delete tabtoolbar;
    delete toolstoolbar;
    delete dirpanel;
    delete lpanel;
    delete rpanel;
    delete btnbackhist;
    delete btnforwardhist;
    delete rundialog;
    delete prefsdialog;
    delete helpwindow;
    delete noticewindow;
    delete filesearch;
    delete bookmarkssep;
    delete bookmarksmenutitle;
    delete bookmarksmenu;
    delete addbookmarkdialog;
    delete connectdialog;
    for (FXFont* font : themeFonts) delete font;
}


// If Tab pressed, cycle through the panels
long XFileExplorer::onKeyPress(FXObject* sender, FXSelector sel, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    int current;

    // Tab was pressed : cycle through the panels from left to right
    if (event->code == KEY_Tab)
    {
        if (dirpanel->shown())
        {
            if (dirpanel->isActive())
            {
                lpanel->setFocusOnList();
                current = lpanel->getCurrentItem();
                if (current < 0)
                {
                    current = 0;
                }
                lpanel->setCurrentItem(current);
                lpanel->selectItem(current);
            }
            else if ((rpanel->shown()) && (lpanel->isActive()))
            {
                rpanel->setFocusOnList();
                current = rpanel->getCurrentItem();
                if (current < 0)
                {
                    current = 0;
                }
                rpanel->setCurrentItem(current);
                rpanel->selectItem(current);
            }
            else
            {
                dirpanel->setFocusOnList();
                current = lpanel->getCurrentItem();
                if (current < 0)
                {
                    current = 0;
                }
                lpanel->deselectItem(current);
            }
        }
        else if (rpanel->shown())
        {
            if (lpanel->getCurrent() == rpanel)
            {
                lpanel->setActive();
                current = lpanel->getCurrentItem();
                if (current < 0)
                {
                    current = 0;
                }
                lpanel->setCurrentItem(current);
                lpanel->selectItem(current);
            }
            else
            {
                rpanel->setActive();
                current = rpanel->getCurrentItem();
                if (current < 0)
                {
                    current = 0;
                }
                rpanel->setCurrentItem(current);
                rpanel->selectItem(current);
            }
        }
        return 1;
    }
    // Shift-Tab was pressed : cycle through the panels from right to left
    else if (((event->state & SHIFTMASK) && (event->code == KEY_Tab)) ||
             ((event->state & SHIFTMASK) && (event->code == KEY_ISO_Left_Tab)))
    {
        if (rpanel->shown())
        {
            if (rpanel->isActive())
            {
                lpanel->setFocusOnList();
                current = lpanel->getCurrentItem();
                if (current < 0)
                {
                    current = 0;
                }
                lpanel->setCurrentItem(current);
                lpanel->selectItem(current);
            }
            else if (dirpanel->shown() && dirpanel->isActive())
            {
                rpanel->setFocusOnList();
                current = rpanel->getCurrentItem();
                if (current < 0)
                {
                    current = 0;
                }
                rpanel->setCurrentItem(current);
                rpanel->selectItem(current);
            }
            else if (lpanel->isActive())
            {
                if (dirpanel->shown())
                {
                    dirpanel->setFocusOnList();
                    current = lpanel->getCurrentItem();
                    if (current < 0)
                    {
                        current = 0;
                    }
                    lpanel->deselectItem(current);
                }
                else
                {
                    rpanel->setFocusOnList();
                    current = rpanel->getCurrentItem();
                    if (current < 0)
                    {
                        current = 0;
                    }
                    rpanel->setCurrentItem(current);
                    rpanel->selectItem(current);
                }
            }
        }
        else
        {
            if (dirpanel->isActive() && dirpanel->shown())
            {
                lpanel->setFocusOnList();
                current = lpanel->getCurrentItem();
                if (current < 0)
                {
                    current = 0;
                }
                lpanel->setCurrentItem(current);
                lpanel->selectItem(current);
            }
            else if (dirpanel->shown())
            {
                dirpanel->setFocusOnList();
                current = lpanel->getCurrentItem();
                if (current < 0)
                {
                    current = 0;
                }
                lpanel->deselectItem(current);
            }
        }

        return 1;
    }
    // Ctrl-Shift-F10 or Menu was pressed : open popup menu
    else if ((event->state & SHIFTMASK && event->code == KEY_F10) || event->code == KEY_Menu)
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_POPUP_MENU), ptr);
        return 1;
    }
    // Any other key was pressed : handle the pressed key in the usual way
    else
    {
        if (FXTopWindow::onKeyPress(sender, sel, ptr))
        {
            return 1;
        }
    }

    return 0;
}


long XFileExplorer::onKeyRelease(FXObject* sender, FXSelector sel, void* ptr)
{
    if (FXTopWindow::onKeyRelease(sender, sel, ptr))
    {
        return 1;
    }

    return 0;
}


long XFileExplorer::onPrepareUnmount(FXObject*, FXSelector, void* data)
{
    UnmountTabRequest* request = static_cast<UnmountTabRequest*>(data);
    request->guard = new UnmountTabGuard(this, request->path);
    return 1;
}

long XFileExplorer::onNetworkUnmounted(FXObject*, FXSelector, void* data)
{
    const FXString& mountpoint = *(const FXString*)data;
    FXString destination = FXSystem::getHomeDirectory();
    FilePanel* panels[] = { lpanel, rpanel };
    for (FilePanel* panel : panels)
        if (panel) panel->getTabButtons()->closeMount(mountpoint);
    Preview::cancel(mountpoint);
    // A folder-size scan may still be reading the drive; the unmount would then fail as busy
    FileList::stopFolderScans(3000);
    FXString directory = dirpanel->getDirectory();
    if (directory == mountpoint || directory.left(mountpoint.length() + 1) == mountpoint + "/")
        dirpanel->setDirectory(destination, true);
    return 1;
}


// A small, self-closing, non-modal notice window (S20-001). FXTopWindow's window
// owner constructor is protected, so the notice is a subclass, like DragPreviewTip.
class NoticeWindow : public FXTopWindow
{
public:
    NoticeWindow(FXWindow* owner, const FXString& text, FXColor back, FXColor fore)
        : FXTopWindow(owner, _("Notice"), NULL, NULL, DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE,
                      0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
    {
        FXVerticalFrame* frame = new FXVerticalFrame(this, LAYOUT_FILL_X | LAYOUT_FILL_Y);
        frame->setBackColor(back);
        FXLabel* label = new FXLabel(frame, text, NULL, JUSTIFY_LEFT | LAYOUT_CENTER_Y,
                                     0, 0, 0, 0, 14, 14, 10, 10);
        label->setBackColor(back);
        label->setTextColor(fore);
    }
};


// A brief, non-modal notice shown after startup, for example when the configured
// icon theme is not available on this machine. It never blocks the event loop and
// closes itself, so a copied profile degrades gracefully instead of raising an error.
void XFileExplorer::showNotice(const FXString& text)
{
    if (noticewindow)
    {
        delete noticewindow;
        noticewindow = NULL;
    }
    // A small non-modal window: it never blocks the event loop and closes itself
    noticewindow = new NoticeWindow(this, text, getApp()->getBaseColor(), getApp()->getForeColor());
    noticewindow->create();
    const FXint width = FXMIN(noticewindow->getDefaultWidth() + 20, FXMAX(240, getWidth() - 60));
    noticewindow->resize(width, noticewindow->getDefaultHeight());
    noticewindow->move(getX() + (getWidth() - noticewindow->getWidth()) / 2,
                       getY() + getHeight() - noticewindow->getHeight() - 60);
    noticewindow->show();
    getApp()->addTimeout(this, ID_NOTICE_TIMEOUT, 6000);
}


long XFileExplorer::onNoticeTimeout(FXObject*, FXSelector, void*)
{
    if (noticewindow)
    {
        delete noticewindow;
        noticewindow = NULL;
    }
    return 1;
}


// Harvest the zombies
long XFileExplorer::onSigHarvest(FXObject*, FXSelector, void*)
{
    int status;
    pid_t child;
    // Reap only the children this application registered (M-043): a child another owner
    // waits for itself (popen/pclose, a direct waitpid) keeps its exit status.
    while ((child = xf_reapowned(&status)) > 0)
    {
        if (CommandWindow::harvest(child, status)) continue;
        if (ExtractProgress::harvest(child, status)) continue;
        if (PropertiesBox::harvest(child, status)) continue;
        if (Preview::harvest(child, status)) continue;
        if (RemoteDirectory::harvest(child, status)) continue;
        if (dirpanel && dirpanel->handleNetworkExit(child, status))
        {
            continue;
        }
        handleCommandExit(this, child, status);
    }
    return 1;
}


// Handle quitting
long XFileExplorer::onQuit(FXObject*, FXSelector, void*)
{
    if (!xf_portablesettingswatching())
    {
        Preview::shutdown();
        saveConfig();
        // A backup accepted at startup is allowed to finish before the process leaves; bounded so quitting
        // is never delayed for long (S9-053)
        ProfileBackup::waitForPending(2000);
        getApp()->exit(EXIT_SUCCESS);
        return 1;
    }
    FXString problem;
    if (xf_portablesettingschanged(problem)) { return handlePortableSettingsConflict(problem); }
    saveConfig();
    if (xf_portablesettingschanged(problem)) { return handlePortableSettingsConflict(problem); }

    Preview::shutdown();
    // A backup accepted at startup is allowed to finish before the process leaves; bounded so quitting is
    // never delayed for long (S9-053)
    ProfileBackup::waitForPending(2000);
    getApp()->exit(EXIT_SUCCESS);
    return 1;
}

long XFileExplorer::onPortableSettingsCheck(FXObject*, FXSelector, void*)
{
    const FXuint oldFolderSizeMode = FileList::getFolderSizeMode(getApp());
    const FXbool oldIconThumbnails = getApp()->reg().readUnsignedEntry("OPTIONS", "icon_thumbnails", true);
    const FXint oldToolbarIconSize = xf_toolbariconsize(getApp(), "customtoolbariconsize");
    const FXuint oldToolbarStyle = getApp()->reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 0);
    FXString problem;
    if (xf_portablesettingschanged(problem)) { return handlePortableSettingsConflict(problem); }
    if (xf_portablesettingssynchronized())
    {
        appLogSetLevel(getApp()->reg().readUnsignedEntry("OPTIONS", "log_level", APP_LOG_LEVEL_NORMAL));
        FXuint folderSizeMode = FXMIN(getApp()->reg().readUnsignedEntry("OPTIONS", "folder_size_mode", 3), 3);
        if (folderSizeMode != oldFolderSizeMode) FileList::setFolderSizeMode(getApp(), folderSizeMode);
        FXbool iconThumbnails = getApp()->reg().readUnsignedEntry("OPTIONS", "icon_thumbnails", true);
        if (iconThumbnails != oldIconThumbnails) FileList::setIconThumbnails(getApp(), iconThumbnails);
        FXint toolbarIconSize = xf_toolbariconsize(getApp(), "customtoolbariconsize");
        FXuint toolbarStyle = getApp()->reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 0);
        if (customactions && (toolbarIconSize != oldToolbarIconSize || toolbarStyle != oldToolbarStyle))
            customactions->refreshToolbarIcons();
        applyTheme(Theme::current(getApp()));
    }
    getApp()->addTimeout(this, ID_PORTABLE_SETTINGS_CHECK, 1000);
    return 1;
}

long XFileExplorer::handlePortableSettingsConflict(const FXString& problem)
{
    getApp()->removeTimeout(this, ID_PORTABLE_SETTINGS_CHECK);
    appLog(APP_LOG_ERRORS, "portable-settings-conflict", problem);
    FXWindow* owner = getApp()->getActiveWindow();
    PortableSettingsConflictDialog dialog(owner ? owner : this, problem);
    FXuint choice = dialog.execute(PLACEMENT_OWNER);
    if (choice == 1)
    {
        FXString error;
        if (!restartWithPortableSettings(error))
        {
            appLog(APP_LOG_ERRORS, "portable-settings-restart-failed", error);
            MessageBox::error(owner ? owner : this, BOX_OK, _("Restart failed"),
                              _("Unable to restart Swordfish. The current window remains open and settings "
                                "will not be saved.\n\n%s"), error.text());
            return 1;
        }
        Preview::shutdown();
        getApp()->exit(EXIT_SUCCESS);
    }
    else if (choice == 2)
    {
        Preview::shutdown();
        getApp()->exit(EXIT_SUCCESS);
    }
    return 1;
}


// Directory up
long XFileExplorer::onCmdDirUp(FXObject* sender, FXSelector, void*)
{
    lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_DIRECTORY_UP), NULL);

    // Set focus on dirpanel or filepanel
    if (panelfocus == DIRPANEL_FOCUS)
    {
        dirpanel->setFocusOnList();
    }
    else
    {
        lpanel->getCurrent()->setFocusOnList();
    }

    return 1;
}


// Directory back
long XFileExplorer::onCmdDirBack(FXObject*, FXSelector, void*)
{
    StringItem* item;
    FXString pathname;
    FilePanel* filepanel = lpanel->getCurrent();

    // Get the previous directory
    item = filepanel->backhistGetFirst();
    if (item)
    {
        pathname = filepanel->backhistGetString(item);
    }

    // Update the history
    filepanel->backhistRemoveFirstItem();
    filepanel->forwardhistInsertFirstItem(filepanel->getDirectory());

    // Go to the previous directory
    filepanel->setDirectory(pathname, false);
    filepanel->updatePath();
    dirpanel->setDirectory(pathname, false);

    // Set focus on dirpanel or filepanel
    if (panelfocus == DIRPANEL_FOCUS)
    {
        dirpanel->setFocusOnList();
    }
    else
    {
        filepanel->setFocusOnList();
    }

    return 1;
}


// Update directory back
long XFileExplorer::onUpdDirBack(FXObject* sender, FXSelector, void* ptr)
{
    FXString pathname;
    FilePanel* filepanel = lpanel->getCurrent();

    // Gray out the button if no item in history
    if (filepanel->backhistGetNumItems() == 0)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), ptr);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_ENABLE), ptr);
    }

    return 1;
}


// Directory forward
long XFileExplorer::onCmdDirForward(FXObject*, FXSelector, void*)
{
    StringItem* item;
    FXString pathname;
    FilePanel* filepanel = lpanel->getCurrent();

    // Get the next directory
    item = filepanel->forwardhistGetFirst();
    if (item)
    {
        pathname = filepanel->forwardhistGetString(item);
    }

    // Update the history
    filepanel->forwardhistRemoveFirstItem();
    filepanel->backhistInsertFirstItem(lpanel->getCurrent()->getDirectory());

    // Go to the next directory
    filepanel->setDirectory(pathname, false);
    filepanel->updatePath();
    dirpanel->setDirectory(pathname, true);

    // Set focus on dirpanel or filepanel
    if (panelfocus == DIRPANEL_FOCUS)
    {
        dirpanel->setFocusOnList();
    }
    else
    {
        filepanel->setFocusOnList();
    }

    return 1;
}


// Update directory forward
long XFileExplorer::onUpdDirForward(FXObject* sender, FXSelector, void* ptr)
{
    FXString pathname;
    FilePanel* filepanel = lpanel->getCurrent();

    // Gray out the button if no item in history
    if (filepanel->forwardhistGetNumItems() == 0)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), ptr);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_ENABLE), ptr);
    }

    return 1;
}


// Directory back history
long XFileExplorer::onCmdDirBackHist(FXObject* sender, FXSelector, void*)
{
    StringItem* item;
    FXString pathname;
    FilePanel* filepanel = lpanel->getCurrent();

    // Get all string items and display them in a list box
    int num = filepanel->backhistGetNumItems();

    if (num > 0)
    {
        FXString* dirs = new FXString[num];
        FXString strlist = "";

        // Get string items
        item = filepanel->backhistGetFirst();
        int nb = 0;
        for (int i = 0; i <= num - 1; i++)
        {
            if (item)
            {
                FXString str = filepanel->backhistGetString(item);
                FXbool flag = true;
                for (int j = 0; j <= nb - 1; j++)
                {
                    if (str == dirs[j])
                    {
                        flag = false;
                        break;
                    }
                }
                if (flag)
                {
                    dirs[nb] = str;
                    strlist = strlist + str + "\n";
                    nb++;
                }
                item = filepanel->backhistGetNext(item);
            }
        }

        // Display list box
        int x, y;
        FXWindow* anchor = dynamic_cast<FXWindow*>(sender);
        if (!anchor) anchor = btnbackhist;
        anchor->translateCoordinatesTo(x, y, getRoot(), 0, anchor->getHeight());
        int pos = DirHistBox::box(anchor, DECOR_NONE, strlist, x, y);

        // If an item was selected
        if (pos != -1)
        {
            // Update back history
            if (pos == num - 1)
            {
                filepanel->backhistRemoveAllItems();
            }
            else
            {
                item = filepanel->backhistGetItemAtPos(pos + 1);
                filepanel->backhistRemoveAllItemsBefore(item);
            }

            // Update forward history
            filepanel->forwardhistInsertFirstItem(filepanel->getDirectory());
            if (pos > 0)
            {
                for (int i = 0; i <= pos - 1; i++)
                {
                    filepanel->forwardhistInsertFirstItem(dirs[i]);
                }
            }

            // Go to to the selected directory
            pathname = dirs[pos];
            filepanel->setDirectory(pathname, false);
            filepanel->updatePath();
            dirpanel->setDirectory(pathname, true);
        }
        delete[]dirs;
    }

    return 1;
}


// Update directory back
long XFileExplorer::onUpdDirBackHist(FXObject* sender, FXSelector, void* ptr)
{
    FXString pathname;
    FilePanel* filepanel = lpanel->getCurrent();

    // Gray out the button if no item in history
    if (filepanel->backhistGetNumItems() == 0)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), ptr);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_ENABLE), ptr);
    }

    return 1;
}


// Directory forward history
long XFileExplorer::onCmdDirForwardHist(FXObject* sender, FXSelector, void*)
{
    StringItem* item;
    FXString pathname;
    FilePanel* filepanel = lpanel->getCurrent();

    // Get all string items and display them in a list box
    int num = filepanel->forwardhistGetNumItems();

    if (num > 0)
    {
        FXString* dirs = new FXString[num];
        FXString strlist = "";

        // Get string items
        item = filepanel->forwardhistGetFirst();
        int nb = 0;
        for (int i = 0; i <= num - 1; i++)
        {
            if (item)
            {
                FXString str = filepanel->forwardhistGetString(item);
                FXbool flag = true;
                for (int j = 0; j <= nb - 1; j++)
                {
                    if (str == dirs[j])
                    {
                        flag = false;
                        break;
                    }
                }
                if (flag)
                {
                    dirs[nb] = str;
                    strlist = strlist + str + "\n";
                    nb++;
                }
                item = filepanel->forwardhistGetNext(item);
            }
        }

        // Display list box
        int x, y;
        FXWindow* anchor = dynamic_cast<FXWindow*>(sender);
        if (!anchor) anchor = btnforwardhist;
        anchor->translateCoordinatesTo(x, y, getRoot(), 0, anchor->getHeight());
        int pos = DirHistBox::box(anchor, DECOR_NONE, strlist, x, y);

        // If an item was selected
        if (pos != -1)
        {
            // Update forward history
            if (pos == num - 1)
            {
                filepanel->forwardhistRemoveAllItems();
            }
            else
            {
                item = filepanel->forwardhistGetItemAtPos(pos + 1);
                filepanel->forwardhistRemoveAllItemsBefore(item);
            }

            // Update back history
            filepanel->backhistInsertFirstItem(filepanel->getDirectory());
            if (pos > 0)
            {
                for (int i = 0; i <= pos - 1; i++)
                {
                    filepanel->backhistInsertFirstItem(dirs[i]);
                }
            }

            // Go to to the selected directory
            pathname = dirs[pos];
            filepanel->setDirectory(pathname, false);
            filepanel->updatePath();
            dirpanel->setDirectory(pathname, true);
        }
        delete[]dirs;
    }

    return 1;
}


// Update directory forward
long XFileExplorer::onUpdDirForwardHist(FXObject* sender, FXSelector, void* ptr)
{
    FXString pathname;
    FilePanel* filepanel = lpanel->getCurrent();

    // Gray out the button if no item in history
    if (filepanel->forwardhistGetNumItems() == 0)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), ptr);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_ENABLE), ptr);
    }

    return 1;
}


// Add bookmark
long XFileExplorer::onCmdAddBookmark(FXObject*, FXSelector, void*)
{
    FXString dirpathname = lpanel->getCurrent()->getDirectory();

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


// Remove all bookmarks
long XFileExplorer::onCmdRemoveAllBookmarks(FXObject*, FXSelector, void*)
{
    if (BOX_CLICKED_CANCEL == MessageBox::question(FXApp::instance()->getActiveWindow(), BOX_OK_CANCEL,
                                                   _("Confirm Remove Bookmarks"),
                                                   _("Do you really want to remove all bookmarks?")))
    {
        return 0;
    }
    else
    {
        // Remove all menu items
        clearBookmarkItems();

        // Remove all list items
        dirpanel->getBookmarksList()->removeAllItems();
    }

    return 1;
}


// Update remove all bookmarks button and bookmarks menu items
long XFileExplorer::onUpdBookmarksMenu(FXObject* sender, FXSelector, void* ptr)
{
    // Separator above the bookmark items
    if (dirpanel->getNumBookmarks() > 0)
    {
        bookmarkssep->show();
    }
    else
    {
        bookmarkssep->hide();
    }

    // Update bookmarks menu items if the sizes don't match
    if ((FXint)bookmarkmc.size() != dirpanel->getNumBookmarks())
    {
        // Remove all menu items
        clearBookmarkItems();

        // Add items to the menu
        for (int i = 0; i < dirpanel->getNumBookmarks(); i++)
        {
            // Escape ampersand character 
            FXString key = dirpanel->getBookmarkName(i);
            bookmarkmc.push_back(new FXMenuCommand(bookmarksmenu, key.substitute("&", "&&"), NULL, this,
                                                   ID_BOOKMARK));
            bookmarkmc[i]->create();            
        }
    }

    // Update bookmark availability and appearance
    const Theme theme = Theme::current(getApp());
    for (int i = 0; i < dirpanel->getNumBookmarks(); i++)
    {        
        FXString path = dirpanel->getBookmarkLocation(dirpanel->getBookmarkName(i));
        if (!ArchiveDirectory::exists(path))
        {
            bookmarkmc[i]->enable();
            FXColor muted = themeBlend(bookmarkmc[i]->getBackColor(),
                                       theme.colorFor("menus", "foreground"), 0.65);
            if (themeContrast(muted, bookmarkmc[i]->getBackColor()) < 3.0)
                muted = theme.colorFor("menus", "foreground");
            bookmarkmc[i]->setTextColor(muted);
            FXString tip = _("Path not found: ") + path;
            bookmarkmc[i]->setTipText(tip);
            bookmarkmc[i]->setHelpText(tip);
        }
        else
        {
            bookmarkmc[i]->enable();
            bookmarkmc[i]->setTextColor(theme.colorFor("menus", "foreground"));
            bookmarkmc[i]->setTipText("");
            bookmarkmc[i]->setHelpText("");
        }
    }

    return 1;
}


// Rebuild bookmarks menu (called by DirPanel)
long XFileExplorer::onCmdRebuildBookmarksMenu(FXObject*, FXSelector, void*)
{
    // Remove all menu items
    clearBookmarkItems();

    // Add sorted items to the menu
    for (int i = 0; i < dirpanel->getNumBookmarks(); i++)
    {
        // Escape ampersand character 
        FXString str = dirpanel->getBookmarkName(i);
        bookmarkmc.push_back(new FXMenuCommand(bookmarksmenu, str.substitute("&", "&&"), NULL, this, ID_BOOKMARK));

        bookmarkmc[i]->create();
    }

    return 1;
}


// Goto bookmark location
long XFileExplorer::onCmdGotoBookmark(FXObject* sender, FXSelector, void*)
{
    FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(sender);
    if (!command) return 0;

    FXString key;
    for (size_t i = 0; i < bookmarkmc.size(); ++i)
    {
        if (bookmarkmc[i] == command)
        {
            key = dirpanel->getBookmarkName(i);
            break;
        }
    }
    if (key.empty()) return 0;

    // Bookmark location
    FXString pathname = dirpanel->getBookmarkLocation(key);

    // Permission problem or does not exist
    if (!ArchiveDirectory::exists(pathname))
    {
        dirpanel->getBookmarksList()->setBookmark(key);
        return dirpanel->onCmdGotoBookmark(command, 0, NULL);
    }
    else if (!ArchiveDirectory::handles(pathname) && !xf_isreadexecutable(pathname))
    {
        MessageBox::error(this, BOX_OK_SU, _("Error"), _(" Permission to: %s denied."), pathname.text());
        return 0;
    }

    // Go to bookmark location
    lpanel->getCurrent()->setDirectory(pathname);
    dirpanel->getBookmarksList()->restoreColumnSizing(key, lpanel->getCurrent()->getList());
    lpanel->getCurrent()->updatePath();
    dirpanel->setDirectory(pathname, true);

    // Set bookmark (select and set current)
    dirpanel->getBookmarksList()->setBookmark(key);

    // Set focus to the active panel
    lpanel->getCurrent()->setFocusOnList();

    return 1;
}


// Restart the application when required
long XFileExplorer::onCmdRestart(FXObject*, FXSelector, void*)
{
    FXString problem;
    if (xf_portablesettingschanged(problem)) { return handlePortableSettingsConflict(problem); }
    saveConfig(true);
    if (xf_portablesettingschanged(problem)) { return handlePortableSettingsConflict(problem); }

    pid_t child = fork();
    if (child == 0)
    {
        if (setenv("SWORDFISH_RESUME_SESSION", "1", 1) != 0)
        {
            fprintf(stderr, "Unable to preserve the Swordfish session: %s\n", strerror(errno));
            _exit(EXIT_FAILURE);
        }
        execv(execpath.text(), args);
        fprintf(stderr, "Unable to restart Swordfish from %s: %s\n", execpath.text(), strerror(errno));
        _exit(EXIT_FAILURE);
    }
    if (child < 0)
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Unable to restart Swordfish: %s"), strerror(errno));
        return 0;
    }

    exit(EXIT_SUCCESS);
    return 1;
}


// Start a new Xfe session
long XFileExplorer::onCmdNewWindow(FXObject*, FXSelector, void*)
{
    FXString startdir;

    // Read start directory mode
    FXuint startdirmode = getApp()->reg().readUnsignedEntry("OPTIONS", "startdir_mode", START_HOMEDIR);

    if (startdirmode == START_CURRENTDIR)
    {
        startdir = FXSystem::getCurrentDirectory();
    }
    else if (startdirmode == START_LASTDIR)
    {
        startdir = xf_resolveportablepath(getApp()->reg().readStringEntry("LEFT PANEL", "lastdir", ROOTDIR));
    }
    else
    {
        startdir = FXSystem::getHomeDirectory();
    }

    // Run through the normal launch path, with the running executable and the
    // folder as a single quoted argument (H-25)
    const FXString cmd = xf_newwindowcommand(execpath, startdir, FXString::null);

#ifdef STARTUP_NOTIFICATION
    const int ret = runcmd(cmd, "swordfish", ROOTDIR, startlocation, false, "");
#else
    const int ret = runcmd(cmd, ROOTDIR, startlocation);
#endif

    if (ret < 0)
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Can't execute command %s"), cmd.text());
        return 0;
    }

    return 1;
}


// Add a new tab
long XFileExplorer::onCmdNewTab(FXObject*, FXSelector, void*)
{
    // Current directory
    FXString dirpathname = lpanel->getCurrent()->getDirectory();
   
    // Add tab
    getTabButtons()->addTab(dirpathname);
    appLog(APP_LOG_UI, "tab-created", FXString("path=\"") + dirpathname + "\"");

    return 1;
}


// Run Terminal
long XFileExplorer::onCmdXTerm(FXObject*, FXSelector, void*)
{
    getApp()->beginWaitCursor();
    FXString xterm = xf_terminalprogram(getApp());

    if (xterm.empty() || !xf_existcommand(xterm))
    {
        getApp()->endWaitCursor();
        MessageBox::warning(this, BOX_OK, _("Warning"),
                            _("Terminal unavailable. Please select a terminal in Preferences."));
        return 0;
    }

    // By default use current directory as target directory
    FXString tgtdirectory = lpanel->getCurrent()->getDirectory();

    // If one item is selected and it is a directory, use it as target directory
    if (lpanel->getCurrent()->getNumSelectedItems() == 1)
    {
        int index = lpanel->getCurrent()->getCurrentItem();
        if (index > 0)
        {
            FXString pathname = lpanel->getCurrent()->getItemPathname(index);
            if (xf_isdirectory(pathname))
            {
                tgtdirectory = pathname;
            }
        }
    }

    FXString cmd = xf_terminalcommand(xterm, tgtdirectory);
    appLog(APP_LOG_UI, "terminal-launch",
           FXString("command=\"") + cmd + "\" directory=\"" + tgtdirectory + "\"");
#ifdef STARTUP_NOTIFICATION
    int ret = runcmd(cmd, xterm.before(' '), tgtdirectory, startlocation, false, "");
#else
    int ret = runcmd(cmd, tgtdirectory, startlocation);
#endif
    getApp()->endWaitCursor();
    if (ret < 0)
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Can't execute command %s"), xterm.text());
        return 0;
    }

    lpanel->getCurrent()->setFocusOnList();
    return 1;
}


// Help menu
namespace
{
const char* projectWebsite = "https://github.com/hasmak-44/Swordfish-FM";

FXString projectCredit()
{
    return _("Swordfish FM development and modifications by\n"
             "Hassanein Makhlouf (hasmak-44), with AI-assisted development.\n\n"
             "Based on Xfe by Roland Baudin and other contributors,\n"
             "itself based on X Win Commander by Maxim Baranov.\n"
             "Existing copyright notices and GPL licence terms remain applicable.\n\n"
             "Contact and bug reports: GitHub Issues\n"
             "https://github.com/hasmak-44/Swordfish-FM/issues\n");
}

// Plain-text references in About and Help that should open the project pages
void registerProjectLinks()
{
    static FXbool named = false;
    if (!named)
    {
        LinkText::addNamedLink("GitHub issues", FXString(projectWebsite) + "/issues");
        named = true;
    }
}

void addProjectLink(FXComposite* parent, XFileExplorer* owner)
{
    FXWindow* first = parent->getFirst();
    FXButton* link = new FXButton(parent, projectWebsite, NULL, owner, XFileExplorer::ID_PROJECT_WEBSITE,
                                  BUTTON_NORMAL | FRAME_NONE | LAYOUT_SIDE_TOP | LAYOUT_FILL_X);
    link->setTextColor(LinkText::linkColor(link->getBackColor()));
    link->setTipText(_("Open the Swordfish FM GitHub repository in your browser"));
    link->setDefaultCursor(parent->getApp()->getDefaultCursor(DEF_HAND_CURSOR));
    if (first) link->reparent(parent, first);
}
}

long XFileExplorer::onCmdProjectWebsite(FXObject*, FXSelector, void*)
{
    const char* hostPath = getenv("SWORDFISH_HOST_PATH");
    FXString opener = FXPath::search(hostPath ? FXString(hostPath) : FXSystem::getExecPath(), "xdg-open");
    if (opener.empty() || !FXStat::isExecutable(opener))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Please install xdg-utils to open the project website."));
        return 1;
    }
    FXString cmd = xf_hostcommand(xf_quote(opener) + " " + xf_quote(projectWebsite));
#ifdef STARTUP_NOTIFICATION
    int result = runcmd(cmd, "xdg-open", ROOTDIR, startlocation, false, "");
#else
    int result = runcmd(cmd, ROOTDIR, startlocation);
#endif
    if (result < 0)
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Unable to launch the browser for %s"), projectWebsite);
    }
    return 1;
}


long XFileExplorer::onCmdUserManual(FXObject*, FXSelector selector, void*)
{
    char executable[MAXPATHLEN];
    ssize_t size = readlink("/proc/self/exe", executable, sizeof(executable) - 1);
    FXString manual;
    if (size > 0)
    {
        FXString prefix = FXPath::directory(FXString(executable, size));
        manual = FXPath::simplify(prefix + "/../share/swordfish/manual/index.html");
        if (!FXStat::isFile(manual)) manual = prefix + "/../docs/manual/index.html";
    }
    if (manual.empty() || !FXStat::isFile(manual))
    {
        MessageBox::error(this, BOX_OK, _("User Manual"),
                          _("The local User Manual could not be found. Please check your SwordFish installation."));
        return 0;
    }
    const char* hostPath = getenv("SWORDFISH_HOST_PATH");
    FXString opener = FXPath::search(hostPath ? FXString(hostPath) : FXSystem::getExecPath(), "xdg-open");
    if (opener.empty() || !FXStat::isExecutable(opener))
    {
        MessageBox::error(this, BOX_OK, _("User Manual"),
                          _("A browser launcher (xdg-open) was not found. Open this file in your browser:\n%s"),
                          manual.text());
        return 0;
    }
    FXString uri = "file://" + xf_encodeuripath(manual);
    if (FXSELID(selector) == ID_THEME_MANUAL) uri += "#theme-editor";
    FXString command = xf_hostcommand(xf_quote(opener) + " " + xf_quote(uri));
#ifdef STARTUP_NOTIFICATION
    int result = runcmd(command, "xdg-open", ROOTDIR, startlocation, false, "");
#else
    int result = runcmd(command, ROOTDIR, startlocation);
#endif
    if (result < 0)
    {
        MessageBox::error(this, BOX_OK, _("User Manual"), _("Unable to open the User Manual:\n%s"), manual.text());
        return 0;
    }
    return 1;
}

long XFileExplorer::onWelcome(FXObject*, FXSelector, void*)
{
    DialogBox welcome(this, _("Welcome to SwordFish"), DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE);
    FXVerticalFrame* body = new FXVerticalFrame(&welcome, LAYOUT_FILL_X | LAYOUT_FILL_Y, 0, 0, 0, 0, 16, 16, 16, 16);
    new FXLabel(body, _("Thank you for choosing SwordFish!"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    new FXLabel(body, _("SwordFish helps you organise files and folders.\n"
                       "Please take some time to read the User Manual and get to know SwordFish.\n"
                       "It explains each step, even if you have never used a computer before."),
                NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    FXHorizontalFrame* buttons = new DialogButtonBox(body, LAYOUT_FILL_X);
    new FXButton(buttons, _("Read User Manual"), minihelpicon, this, ID_USER_MANUAL, BUTTON_NORMAL);
    new FXButton(buttons, _("Next"), NULL, &welcome, FXDialogBox::ID_ACCEPT, BUTTON_NORMAL | BUTTON_DEFAULT | LAYOUT_RIGHT);
    new FXButton(buttons, _("Start Using SwordFish"), NULL, &welcome, FXDialogBox::ID_CANCEL, BUTTON_NORMAL | LAYOUT_RIGHT);
    if (welcome.execute(PLACEMENT_OWNER))
    {
        DialogBox customize(this, _("Make SwordFish comfortable for you"), DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE);
        FXVerticalFrame* contents = new FXVerticalFrame(&customize, LAYOUT_FILL_X | LAYOUT_FILL_Y,
                                                       0, 0, 0, 0, 16, 16, 16, 16);
        new FXLabel(contents, _("Change how SwordFish looks and works, or keep the default settings.\n"
                               "System Integration can add optional shortcuts to your account.\n"
                               "All three integration choices start unchecked.\n"
                               "You can change these choices later in Preferences."),
                    NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
        FXHorizontalFrame* row = new DialogButtonBox(contents, LAYOUT_FILL_X);
        new FXButton(row, _("Customize..."), miniprefsicon, this, ID_PREFS, BUTTON_NORMAL);
        new FXButton(row, _("System Integration..."), NULL, this, ID_INTEGRATION, BUTTON_NORMAL);
        new FXButton(row, _("Start Using SwordFish"), NULL, &customize, FXDialogBox::ID_ACCEPT,
                     BUTTON_NORMAL | BUTTON_DEFAULT | LAYOUT_RIGHT);
        customize.execute(PLACEMENT_OWNER);
    }
    getApp()->reg().writeBoolEntry("OPTIONS", "welcome_completed", true);
    if (!getApp()->reg().write())
        MessageBox::error(this, BOX_OK, _("Settings"), _("Your settings could not be saved. Check the settings folder permissions."));
    return 1;
}

long XFileExplorer::onCmdHelp(FXObject*, FXSelector, void*)
{
    registerProjectLinks();
    // Display help window
    if (helpwindow == NULL)
    {
        helpwindow = new TextWindow(getApp(), _("Help"), 40, 120);
        addProjectLink(helpwindow, this);
    }
    helpwindow->setIcon(minihelpicon);

    // Set text font
    FXString fontspec;
    fontspec = getApp()->reg().readStringEntry("SETTINGS", "textfont", DEFAULT_TEXT_FONT);
    if (!fontspec.empty())
    {
        FXFont* font = new FXFont(getApp(), fontspec);
        font->create();
        helpwindow->setFont(font);
    }

    // NB: The HELP_TEXT macro is defined in help.h
    FXString str = projectCredit() + "\n" + COPYRIGHT + HELP_TEXT;
    helpwindow->setText(str.text());
    // Non modal window
    helpwindow->create();
    helpwindow->show(PLACEMENT_OWNER);
    lpanel->getCurrent()->setFocusOnList();
    return 1;
}


// About menu
long XFileExplorer::onCmdAbout(FXObject*, FXSelector, void*)
{
    registerProjectLinks();
    FXString msg;
    msg.format(_("SwordFish Version %s"), VERSION);

    FXString copyright = (FXString)"\n" + COPYRIGHT + "\n\n" +
                         _("X Win Commander by Maxim Baranov\n\n") +
                         _("FOX Toolkit by Jeroen van der Zijp\n");

    FXString translators =
        _("\nTranslators\n\
-------------\n\
Argentinian Spanish: Bruno Gilberto Luciani\n\
Brazilian Portuguese: Eduardo R.B.S., Jose Carlos Medeiros,\n\
Phantom X, Tomas Acauan Schertel\n\
Bosnian: Samir Ribi, Bajrami Emran, Balagija Jasmina,\n\
Bilalovi, Omar Cogo Emir\n\
Catalan: Pere Orga\n\
Chinese: Xin Li\n\
Chinese (Taïwan): Wei-Lun Chao\n\
Colombian Spanish: Vladimir Támara (Pasos de Jesús)\n\
Czech: David Vachulka\n\
Danish: Jonas Bardino, Vidar Jon Bauge\n\
Dutch: Hans Strijards\n\
Finnish: Kimmo Siira\n\
French: Claude Leo Mercier, Roland Baudin\n\
Georgian: Ekaterine Papava\n\
German: Bastian Kleineidam, Joachim Wiedorn, Tim Benke, Jens Körner\n\
Greek: Nikos Papadopoulos\n\
Hungarian: Attila Szervac, Sandor Sipos\n\
Italian: Claudio Fontana, Giorgio Moscardi\n\
Japanese: Karl Skewes\n\
Norwegian: Vidar Jon Bauge\n\
Polish: Jacek Dziura, Franciszek Janowski\n\
Portuguese: Miguel Santinho\n\
Russian: Dimitri Sertolov, Vad Vad\n\
Spanish: Felix Medrano Sanz, Lucas 'Basurero' Vieites,\n\
Martin Carr\n\
Swedish: Anders F. Bjorklund\n\
Turkish: erkaN\n\
");

    msg = msg + "\n\n" + projectCredit() + copyright + translators;
    MessageBox about(this, _("About SwordFish"), msg.text(), xfeicon, BOX_OK | DECOR_TITLE | DECOR_BORDER,
                     JUSTIFY_CENTER_X | ICON_BEFORE_TEXT | LAYOUT_CENTER_Y | LAYOUT_LEFT | LAYOUT_FILL_X |
                     LAYOUT_FILL_Y, 0, 0, true);
    addProjectLink(&about, this);
    about.execute(PLACEMENT_OWNER);
    lpanel->getCurrent()->setFocusOnList();
    return 1;
}


// Handle file association (called by Properties.cpp and FilePanel.cpp)
long XFileExplorer::onCmdFileAssoc(FXObject*, FXSelector, void* ptr)
{
    char** str = (char**)ptr;
    char* ext = str[0];
    char* cmd = str[1];

    // ext=extension, cmd=associated command
    // replace : to allow immediate association in Xfe
    FileDict* associations = lpanel->getAssociations();

    associations->replace(ext, cmd);
    associations = rpanel->getAssociations();
    associations->replace(ext, cmd);

    saveConfig();

    return 1;
}


// FilePanel and DirPanel refresh
long XFileExplorer::onCmdRefresh(FXObject*, FXSelector, void*)
{
    getApp()->beginWaitCursor();

#if defined(linux)
    dirpanel->forceDevicesRefresh();
#endif

    lpanel->onCmdRefresh(0, 0, 0);
    rpanel->onCmdRefresh(0, 0, 0);
    dirpanel->forceRefresh();
    getApp()->endWaitCursor();

    return 1;
}


// Edit the current panel's path (Ctrl-L)
long XFileExplorer::onCmdEditAddress(FXObject*, FXSelector, void*)
{
    return getCurrentPanel()->onCmdEditPath(this, FXSEL(SEL_COMMAND, FilePanel::ID_EDIT_PATH), NULL);
}


// Switch between vertical and horizontal panels
long XFileExplorer::onCmdHorzVertPanels(FXObject* sender, FXSelector sel, void*)
{
    FXuint width, height;

    switch (FXSELID(sel))
    {
    case ID_VERT_PANELS:

        width = lpanel->getWidth();
        height = getHeight();

        panelsplit->setSplitterStyle(panelsplit->getSplitterStyle() & ~SPLITTER_VERTICAL);

        lpanel->setWidth(width / 2);
        lpanel->setHeight(height);

        vertpanels = true;
        break;

    case ID_HORZ_PANELS:

        width = getWidth();
        height = lpanel->getHeight();

        panelsplit->setSplitterStyle(panelsplit->getSplitterStyle() | SPLITTER_VERTICAL);

        lpanel->setHeight(height / 2);
        lpanel->setWidth(width);

        vertpanels = false;
        break;
    }

    appLog(APP_LOG_UI, "panel-orientation-changed",
           vertpanels ? "orientation=vertical" : "orientation=horizontal");

    return 1;
}


// Switch between the four possible panel views
long XFileExplorer::onCmdShowPanels(FXObject* sender, FXSelector sel, void* ptr)
{
    // Get window width and height
    int window_width = getWidth();
    int window_height = getHeight();

    switch (FXSELID(sel))
    {
    case ID_SHOW_ONE_PANEL:
        panel_view = ONE_PANEL;
        if (dirpanel->shown())
        {
            dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_TOGGLE_PANEL), ptr);
        }
        if (rpanel->shown())
        {
            rpanel->handle(sender, FXSEL(SEL_COMMAND, FXWindow::ID_TOGGLESHOWN), ptr);
        }

        // Handle drag corner
        rpanel->showCorner(false);
        lpanel->showCorner(true);

        // Handle active icon
        lpanel->showActiveIcon(false);

        break;

    case ID_SHOW_TWO_PANELS:
        panel_view = TWO_PANELS;
        if (vertpanels)
        {
            lpanel->setWidth((int)round(twopanels_lpanel_pct * window_width));
        }
        else
        {
            lpanel->setHeight((int)round(twopanels_lpanel_pct * window_height));
        }
        if (dirpanel->shown())
        {
            dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_TOGGLE_PANEL), ptr);
        }
        if (!rpanel->shown())
        {
            rpanel->handle(sender, FXSEL(SEL_COMMAND, FXWindow::ID_TOGGLESHOWN), ptr);
        }

        // Handle drag corner
        rpanel->showCorner(true);
        lpanel->showCorner(false);

        // Handle active icon
        lpanel->showActiveIcon(true);
        break;

    case ID_SHOW_FOLDERS_ONE_PANEL:
        panel_view = TREE_PANEL;
        dirpanel->setWidth((int)round(treepanel_tree_pct * window_width));
        if (!dirpanel->shown())
        {
            dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_TOGGLE_PANEL), ptr);
        }
        if (rpanel->shown())
        {
            rpanel->handle(sender, FXSEL(SEL_COMMAND, FXWindow::ID_TOGGLESHOWN), ptr);
        }

        // Handle drag corner
        rpanel->showCorner(false);
        lpanel->showCorner(true);

        // Handle active icon
        lpanel->showActiveIcon(true);
        break;

    case ID_SHOW_FOLDERS_TWO_PANELS:
        panel_view = TREE_TWO_PANELS;
        dirpanel->setWidth((int)round(treetwopanels_tree_pct * window_width));
        if (vertpanels)
        {
            lpanel->setWidth((int)round(treetwopanels_lpanel_pct * window_width));
        }
        else
        {
            lpanel->setHeight((int)round(treetwopanels_lpanel_pct * window_height));
        }
        if (!dirpanel->shown())
        {
            dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_TOGGLE_PANEL), ptr);
        }
        if (!rpanel->shown())
        {
            rpanel->handle(sender, FXSEL(SEL_COMMAND, FXWindow::ID_TOGGLESHOWN), ptr);
        }

        // Handle drag corner
        lpanel->showCorner(false);
        rpanel->showCorner(true);

        // Handle active icon
        lpanel->showActiveIcon(true);
        break;
    }

    const char* layoutName = "unknown";
    switch (FXSELID(sel))
    {
    case ID_SHOW_ONE_PANEL:
        layoutName = "one-panel";
        break;
    case ID_SHOW_TWO_PANELS:
        layoutName = "two-panels";
        break;
    case ID_SHOW_FOLDERS_ONE_PANEL:
        layoutName = "tree-one-panel";
        break;
    case ID_SHOW_FOLDERS_TWO_PANELS:
        layoutName = "tree-two-panels";
        break;
    }
    FXString layoutDetails;
    layoutDetails.format("layout=%s tree_visible=%s right_panel_visible=%s orientation=%s",
                         layoutName, dirpanel->shown() ? "yes" : "no", rpanel->shown() ? "yes" : "no",
                         vertpanels ? "vertical" : "horizontal");
    appLog(APP_LOG_UI, "panel-layout-changed", layoutDetails);

    // Set focus on current panel
    lpanel->getCurrent()->setFocusOnList();

    return 1;
}


// Update the horizontal / vertical panel radio menus
long XFileExplorer::onUpdHorzVertPanels(FXObject* sender, FXSelector sel, void* ptr)
{
    if (rpanel->shown())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), ptr);

        if (vertpanels)
        {
            lpanel->hidePanelSeparator();
            rpanel->hidePanelSeparator();

            if (FXSELID(sel) == ID_HORZ_PANELS)
            {
                sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_UNCHECK), ptr);
            }
            else
            {
                sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_CHECK), ptr);
            }
        }
        else
        {
            lpanel->showPanelSeparator();
            rpanel->hidePanelSeparator();

            if (FXSELID(sel) == ID_VERT_PANELS)
            {
                sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_UNCHECK), ptr);
            }
            else
            {
                sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_CHECK), ptr);
            }
        }
    }
    else
    {
        lpanel->hidePanelSeparator();
        rpanel->hidePanelSeparator();

        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), ptr);
    }

    return 1;
}

void XFileExplorer::recordFileMoves(const std::vector<FileMoveRecord>& records, FXbool blocked)
{
    if (applyingFileOperation || (records.empty() && !blocked)) return;
    if (fileOperationCursor < fileOperations.size())
        fileOperations.erase(fileOperations.begin() + fileOperationCursor, fileOperations.end());

    FileOperation operation;
    operation.label = _("Move");
    operation.records = records;
    operation.undone.assign(records.size(), false);
    operation.blocked = blocked;
    fileOperations.push_back(operation);
    fileOperationCursor = fileOperations.size();
    onUpdUndoRedoFileOperation(NULL, FXSEL(SEL_UPDATE, ID_FILE_UNDO), NULL);
}

void XFileExplorer::beginFileOperationBatch(const FXString& label)
{
    if (fileOperationBatchDepth++ != 0) return;
    pendingFileOperation = FileOperation();
    pendingFileOperation.label = label;
}

void XFileExplorer::endFileOperationBatch()
{
    if (fileOperationBatchDepth == 0 || --fileOperationBatchDepth != 0) return;
    if (pendingFileOperation.records.empty() && !pendingFileOperation.blocked) return;
    if (fileOperationCursor < fileOperations.size())
        fileOperations.erase(fileOperations.begin() + fileOperationCursor, fileOperations.end());
    fileOperations.push_back(pendingFileOperation);
    fileOperationCursor = fileOperations.size();
    pendingFileOperation = FileOperation();
    onUpdUndoRedoFileOperation(NULL, FXSEL(SEL_UPDATE, ID_FILE_UNDO), NULL);
}

void XFileExplorer::recordFileRename(const FXString& source, const FXString& target, FXbool overwritten)
{
    if (applyingFileOperation) return;
    auto inTrash = [&](const FXString& path)
    {
        return !trashfileslocation.empty() &&
               (path == trashfileslocation || path.left(trashfileslocation.length() + 1) ==
                trashfileslocation + PATHSEPSTRING);
    };
    if (inTrash(source) || inTrash(target)) return;

    FileMoveRecord record;
    record.source = source;
    record.target = target;
    record.rename = true;
    struct stat info;
    FXbool haveIdentity = lstat(target.text(), &info) == 0;
    record.device = haveIdentity ? static_cast<uint64_t>(info.st_dev) : 0;
    record.inode = haveIdentity ? static_cast<uint64_t>(info.st_ino) : 0;
    record.type = haveIdentity ? static_cast<uint32_t>(info.st_mode & S_IFMT) : 0;

    if (fileOperationBatchDepth)
    {
        pendingFileOperation.records.push_back(record);
        pendingFileOperation.undone.push_back(false);
        pendingFileOperation.blocked |= overwritten || !haveIdentity;
        return;
    }

    if (fileOperationCursor < fileOperations.size())
        fileOperations.erase(fileOperations.begin() + fileOperationCursor, fileOperations.end());
    FileOperation operation;
    operation.label = _("Rename");
    operation.records.push_back(record);
    operation.undone.push_back(false);
    operation.blocked = overwritten || !haveIdentity;
    fileOperations.push_back(operation);
    fileOperationCursor = fileOperations.size();
    onUpdUndoRedoFileOperation(NULL, FXSEL(SEL_UPDATE, ID_FILE_UNDO), NULL);
}

FXbool XFileExplorer::applyFileOperation(FXbool redo)
{
    if (redo ? fileOperationCursor >= fileOperations.size() : fileOperationCursor == 0) return false;
    const size_t index = redo ? fileOperationCursor : fileOperationCursor - 1;
    FileOperation& operation = fileOperations[index];
    if (operation.blocked)
    {
        MessageBox::warning(this, BOX_OK, _("Not undoable"),
                            _("This operation overwrote an existing item or could not be safely recorded."));
        return true;
    }

    applyingFileOperation = true;
    const FXint first = redo ? 0 : static_cast<FXint>(operation.records.size()) - 1;
    const FXint end = redo ? operation.records.size() : -1;
    const FXint step = redo ? 1 : -1;
    for (FXint i = first; i != end; i += step)
    {
        FileMoveRecord& record = operation.records[i];
        if (redo ? !operation.undone[i] : operation.undone[i]) continue;
        const FXString& source = redo ? record.source : record.target;
        const FXString& target = redo ? record.target : record.source;
        struct stat current, destination;
        if (lstat(source.text(), &current) != 0 ||
            static_cast<uint64_t>(current.st_dev) != record.device ||
            static_cast<uint64_t>(current.st_ino) != record.inode ||
            static_cast<uint32_t>(current.st_mode & S_IFMT) != record.type)
        {
            applyingFileOperation = false;
            MessageBox::warning(this, BOX_OK, _("Undo/Redo conflict"),
                                _("The item changed or is no longer at the expected location:\n%s"), source.text());
            return true;
        }
        if (lstat(target.text(), &destination) == 0 || errno != ENOENT)
        {
            applyingFileOperation = false;
            MessageBox::warning(this, BOX_OK, _("Undo/Redo conflict"),
                                _("The destination already exists or cannot be checked:\n%s"), target.text());
            return true;
        }

        int result = -1;
        if (record.rename)
        {
            File mover(this, _("Rename Files"), RENAME, 1);
            mover.create();
            result = mover.rename(source, target);
        }
        else
        {
            File mover(this, _("Move Files"), MOVE, 1);
            mover.create();
            FXulong size = 0;
            FXString humanSize = mover.sourcesize(source, &size);
            if (!mover.isCancelled())
                result = mover.fmove(source, target, humanSize, size, xf_getcurrenttime());
        }
        if (result != true || lstat(target.text(), &current) != 0 ||
            lstat(source.text(), &destination) == 0 || errno != ENOENT)
        {
            applyingFileOperation = false;
            if (result == true)
                MessageBox::warning(this, BOX_OK, _("Undo/Redo conflict"),
                                    _("The operation did not complete at the expected paths."));
            return true;
        }
        record.device = static_cast<uint64_t>(current.st_dev);
        record.inode = static_cast<uint64_t>(current.st_ino);
        record.type = static_cast<uint32_t>(current.st_mode & S_IFMT);
        operation.undone[i] = redo ? false : true;
    }
    if (redo) ++fileOperationCursor;
    else --fileOperationCursor;
    applyingFileOperation = false;
    onCmdRefresh(NULL, 0, NULL);
    onUpdUndoRedoFileOperation(NULL, FXSEL(SEL_UPDATE, ID_FILE_UNDO), NULL);
    return true;
}

long XFileExplorer::onCmdUndoFileOperation(FXObject*, FXSelector, void*)
{
    return applyFileOperation(false);
}

long XFileExplorer::onCmdRedoFileOperation(FXObject*, FXSelector, void*)
{
    return applyFileOperation(true);
}

long XFileExplorer::onUpdUndoRedoFileOperation(FXObject* sender, FXSelector sel, void*)
{
    if (!undoCommand || !redoCommand) return 1;
    FXbool partialRedo = false;
    if (fileOperationCursor < fileOperations.size())
    {
        FXbool hasUndone = false, hasNotUndone = false;
        for (FXbool undone : fileOperations[fileOperationCursor].undone)
        {
            hasUndone |= undone;
            hasNotUndone |= !undone;
        }
        partialRedo = hasUndone && hasNotUndone;
    }
    if (fileOperationCursor > 0 && !partialRedo)
    {
        const FileOperation& operation = fileOperations[fileOperationCursor - 1];
        undoCommand->setText(operation.blocked ? _("Undo unavailable") : _("Undo ") + operation.label);
        undoCommand->enable();
    }
    else
    {
        undoCommand->setText(_("Undo"));
        undoCommand->disable();
    }
    if (fileOperationCursor < fileOperations.size())
    {
        const FileOperation& operation = fileOperations[fileOperationCursor];
        redoCommand->setText(_("Redo ") + operation.label);
        FXbool available = !operation.blocked;
        FXbool hasUndone = false;
        for (FXbool undone : operation.undone) hasUndone |= undone;
        available = available && hasUndone;
        if (available) redoCommand->enable();
        else redoCommand->disable();
    }
    else
    {
        redoCommand->setText(_("Redo"));
        redoCommand->disable();
    }
    // Toolbar buttons mirror the matching menu command
    if (sender && sender != undoCommand && sender != redoCommand)
    {
        FXMenuCommand* command = FXSELID(sel) == ID_FILE_UNDO ? undoCommand : redoCommand;
        sender->handle(this, FXSEL(SEL_COMMAND, command->isEnabled() ? ID_ENABLE : ID_DISABLE), NULL);
    }
    return 1;
}


// Update the panels
// Give the two file panels the same size; the folder panel keeps its width
long XFileExplorer::onCmdEqualPanels(FXObject*, FXSelector, void*)
{
    if (!rpanel->shown()) return 1;
    if (vertpanels) lpanel->setWidth((lpanel->getWidth() + rpanel->getWidth()) / 2);
    else lpanel->setHeight((lpanel->getHeight() + rpanel->getHeight()) / 2);
    return 1;
}


long XFileExplorer::onUpdEqualPanels(FXObject* sender, FXSelector, void*)
{
    sender->handle(this, FXSEL(SEL_COMMAND, rpanel->shown() ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}


long XFileExplorer::onUpdShowPanels(FXObject* sender, FXSelector sel, void* ptr)
{
    // Keep the panel sizes relative to the window width or height (if option enabled)

    int width;
    int height;

    // Get the current window width and height
    width = getWidth();
    height = getHeight();

    // If width has changed and relative resizing option is enabled
    if (relative_resize && prev_width != width)
    {
        // One file panel mode is not relevant

        // Two file panels mode
        if (!dirpanel->shown() && rpanel->shown())
        {
            // Set left panel width / height to the new value
            if (vertpanels)
            {
                lpanel->setWidth((int)round(twopanels_lpanel_pct * width));
            }
            else
            {
                lpanel->setHeight((int)round(twopanels_lpanel_pct * height));
            }
        }
        // Folder panel mode
        else if (dirpanel->shown() && !rpanel->shown())
        {
            // Set dirpanel width to the new value
            dirpanel->setWidth((int)round(treepanel_tree_pct * width));
        }
        // Folder panel and two file panels mode
        else if (dirpanel->shown() && rpanel->shown())
        {
            // Set dirpanel width to the new value
            dirpanel->setWidth((int)round(treetwopanels_tree_pct * width));

            // Set left panel width / height to the new value
            if (vertpanels)
            {
                lpanel->setWidth((int)round(treetwopanels_lpanel_pct * width));
            }
            else
            {
                lpanel->setHeight((int)round(treetwopanels_lpanel_pct * height));
            }
        }
    }

    // Update previous window width
    prev_width = width;

    // Update the panel menus and the panel display
    FXuint msg = FXWindow::ID_UNCHECK;
    switch (FXSELID(sel))
    {
    case ID_SHOW_ONE_PANEL:
        if (!dirpanel->shown() && !rpanel->shown())
        {
            msg = FXWindow::ID_CHECK;
            if (rpanelmenutitle->shown())
            {
                rpanelmenutitle->hide();
                rpanelmenutitle->disable();
                lpanelmenutitle->setText(_("&Panel"));
                lpanel->show();
                //lpanel->repaint();
                lpanel->setActive();
            }
        }
        break;

    case ID_SHOW_TWO_PANELS:
        if (!dirpanel->shown() && rpanel->shown())
        {
            // Update the left panel relative size (only if the window size is sufficient)
            if (vertpanels)
            {
                if (getWidth() > 10)
                {
                    twopanels_lpanel_pct = (double)(lpanel->getWidth()) / (double)(getWidth());
                }
            }
            else
            {
                if (getHeight() > 10)
                {
                    twopanels_lpanel_pct = (double)(lpanel->getHeight()) / (double)(getHeight());
                }
            }

            msg = FXWindow::ID_CHECK;
            if (!rpanelmenutitle->shown())
            {
                rpanelmenutitle->enable();
                rpanelmenutitle->show();
                rpanelmenutitle->setText(_("&Right/Bottom Panel"));
                lpanelmenutitle->setText(_("&Left/Top Panel"));
                //lpanel->repaint();
                lpanel->setActive();
            }
        }
        break;

    case ID_SHOW_FOLDERS_ONE_PANEL:
        if (dirpanel->shown() && !rpanel->shown())
        {
            // Update the folders panel relative size (only if the window size is sufficient)
            if (getWidth() > 10)
            {
                treepanel_tree_pct = (double)(dirpanel->getWidth()) / (double)(getWidth());
            }

            msg = FXWindow::ID_CHECK;
            if (rpanelmenutitle->shown())
            {
                rpanelmenutitle->hide();
                rpanelmenutitle->disable();
                lpanelmenutitle->setText(_("&Panel"));
                //lpanel->repaint();
                lpanel->setActive();
            }
        }
        break;

    case ID_SHOW_FOLDERS_TWO_PANELS:
        if (dirpanel->shown() && rpanel->shown())
        {
            // Update the folders panel relative size (only if the window size is sufficient)
            if (getWidth() > 10)
            {
                treetwopanels_tree_pct = (double)(dirpanel->getWidth()) / (double)(getWidth());
            }

            // Update the left file panel relative size (only if the window size is sufficient)
            if (vertpanels)
            {
                if (getWidth() > 10)
                {
                    treetwopanels_lpanel_pct = (double)(lpanel->getWidth()) / (double)(getWidth());
                }
            }
            else
            {
                if (getHeight() > 10)
                {
                    treetwopanels_lpanel_pct = (double)(lpanel->getHeight()) / (double)(getHeight());
                }
            }

            msg = FXWindow::ID_CHECK;
            if (!rpanelmenutitle->shown())
            {
                rpanelmenutitle->enable();
                rpanelmenutitle->show();
                rpanelmenutitle->setText(_("&Right/Bottom Panel"));
                lpanelmenutitle->setText(_("&Left/Top Panel"));
                //lpanel->repaint();
                lpanel->setActive();
            }
        }
        break;
    }
    sender->handle(this, FXSEL(SEL_COMMAND, msg), ptr);

    return 1;
}


// Synchronize the panels to the same directory
long XFileExplorer::onCmdSynchronizePanels(FXObject* sender, FXSelector, void*)
{
    FXString dir;

    // Left panel is active
    if (lpanel->getCurrent() == lpanel)
    {
        dir = lpanel->getDirectory();
        rpanel->setDirectory(dir);
        rpanel->updatePath();
    }
    // Right panel is active
    else
    {
        dir = rpanel->getDirectory();
        lpanel->setDirectory(dir);
        lpanel->updatePath();
    }
    appLog(APP_LOG_UI, "panels-synchronized", FXString("directory=\"") + dir + "\"");
    return 1;
}


// Update the synchronize panels menu item
long XFileExplorer::onUpdSynchronizePanels(FXObject* sender, FXSelector, void*)
{
    if (rpanel->shown())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Switch the panels
long XFileExplorer::onCmdSwitchPanels(FXObject* sender, FXSelector, void*)
{
    FXString leftdir, rightdir;

    leftdir = lpanel->getDirectory();
    rightdir = rpanel->getDirectory();
    lpanel->setDirectory(rightdir);
    lpanel->updatePath();
    rpanel->setDirectory(leftdir);
    rpanel->updatePath();

    appLog(APP_LOG_UI, "panels-switched",
           FXString("left=\"") + rightdir + "\" right=\"" + leftdir + "\"");
    return 1;
}


// Update the switch panels menu item
long XFileExplorer::onUpdSwitchPanels(FXObject* sender, FXSelector, void*)
{
    if (rpanel->shown())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Preferences
long XFileExplorer::onCmdIntegration(FXObject*, FXSelector, void*)
{
    if (prefsdialog == NULL)
        prefsdialog = new PreferencesBox(this, listbackcolor, listforecolor, highlightcolor, pbarcolor, attentioncolor,
                                         scrollbarcolor);
    prefsdialog->selectIntegrationPage();
    prefsdialog->execute(PLACEMENT_OWNER);
    return 1;
}

long XFileExplorer::onCmdPrefs(FXObject*, FXSelector, void*)
{
    if (prefsdialog == NULL)
    {
        prefsdialog = new PreferencesBox(this, listbackcolor, listforecolor, highlightcolor, pbarcolor, attentioncolor,
                                         scrollbarcolor);
    }
    prefsdialog->execute(PLACEMENT_OWNER);
    lpanel->getCurrent()->setFocusOnList();
    return 1;
}


// Toggle status bar
long XFileExplorer::onCmdToggleStatus(FXObject*, FXSelector, void*)
{
    dirpanel->toggleStatusbar();
    lpanel->toggleStatusbar();
    rpanel->toggleStatusbar();
    appLog(APP_LOG_UI, "status-bars-toggled");
    return 1;
}


// Update toggle status bar
long XFileExplorer::onUpdToggleStatus(FXObject* sender, FXSelector, void*)
{
    FXMenuCheck* cmd = (FXMenuCheck*)sender;

    if (lpanel->statusbarShown())
    {
        cmd->setCheck(true);
    }
    else
    {
        cmd->setCheck(false);
    }

    return 1;
}


// Run shell command or X program
long XFileExplorer::onCmdRun(FXObject*, FXSelector, void*)
{
    int ret;

    ret = chdir(lpanel->getCurrent()->getDirectory().text());
    if (ret < 0)
    {
        int errcode = errno;
        if (errcode)
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s: %s"),
                              lpanel->getCurrent()->getDirectory().text(), strerror(errcode));
        }
        else
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s"),
                              lpanel->getCurrent()->getDirectory().text());
        }

        return 0;
    }

    FXString command = " ";
    if (rundialog == NULL)
    {
        rundialog = new HistInputDialog(this, "", _("Execute the command:"), _("Execute command"), "", bigrunicon,
                                        false, true, HIST_INPUT_EXECUTABLE_FILE, true, _("Console mode"));
    }
    rundialog->create();
    rundialog->setText(command);
    rundialog->CursorEnd();
    rundialog->selectAll();
    rundialog->clearItems();
    for (int i = 0; i < RunNum; i++)
    {
        rundialog->appendItem(RunHistory[i]);
    }
    rundialog->sortItems();

    rundialog->setDirectory(ROOTDIR);

    if (rundialog->execute())
    {
        command = rundialog->getText();
        if (command != " ")
        {
            // Execute command in command window
            if (rundialog->getOption())
            {
                // Make and show command window
                CommandWindow* cmdwin = new CommandWindow(getApp(), _("Command log"), command, 30, 80);
                cmdwin->create();
                cmdwin->setIcon(minirunicon);

                // The CommandWindow object will delete itself when closed!
            }
            // Execute silently in background
            else
            {
                command = xf_hostcommand(command);
                command += " &";
                ret = system(command.text());
                if (ret < 0)
                {
                    MessageBox::error(this, BOX_OK, _("Error"), _("Can't execute command %s"), command.text());
                    return 0;
                }
            }
        }

        // Update history list
        RunNum = rundialog->getHistorySize();
        command = rundialog->getText();

        // Check if cmd is a new string, i.e. is not already in history
        FXbool newstr = true;
        for (int i = 0; i < RunNum - 1; i++)
        {
            if (xf_strequal(RunHistory[i], command.text()))
            {
                newstr = false;
                break;
            }
        }

        // No new string or history limit reached
        if (!newstr || RunNum > RUN_HIST_SIZE)
        {
            RunNum--;
        }

        // Restore original history order
        rundialog->clearItems();
        for (int i = 0; i < RunNum; i++)
        {
            rundialog->appendItem(RunHistory[i]);
        }

        // New string
        if (newstr)
        {
            // FIFO
            xf_strlcpy(RunHistory[0], command.text(), MAX_COMMAND_SIZE);
            for (int i = 1; i < RunNum; i++)
            {
                xf_strlcpy(RunHistory[i], rundialog->getHistoryItem(i - 1).text(),
                         MAX_COMMAND_SIZE);
            }
        }
    }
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

        return 0;
    }

    lpanel->getCurrent()->setFocusOnList();

    // If list has been cleared, make sure history size is zero
    if (rundialog->getHistorySize() == 0)
    {
        RunNum = 0;
    }

    return 1;
}


// Run an Xfe as root
long XFileExplorer::onCmdSu(FXObject*, FXSelector, void*)
{
    int ret, status;

    // Wait cursor
    getApp()->beginWaitCursor();

    // Obtain preferred root authentication mode
    FXuint root_auth = getApp()->reg().readUnsignedEntry("OPTIONS", "root_auth", 0);

    // Current directory
    FXString currdir = lpanel->getCurrent()->getDirectory();

    // Select pkexec, sudo or su to launch xfe as root

    FXString title, cmd, command;

    // Use pkexec
    if (root_auth == 0)
    {
        // Check if pkexec exists
        if (!xf_existcommand("pkexec"))
        {
            MessageBox::error(this, BOX_OK, _("Error"),
            _("Command pkexec not found!\n\nPlease check that the pkexec package is installed (else use sudo or su root mode)"));
            getApp()->endWaitCursor();
            return 0;
        }

        // Build command from current directory
        FXString pkexec_cmd = getApp()->reg().readStringEntry("OPTIONS", "pkexec_cmd", DEFAULT_PKEXEC_CMD);
        if (getenv("SWORDFISH_PORTABLE") && pkexec_cmd == DEFAULT_PKEXEC_CMD)
        {
            FXString app_run = FXPath::directory(FXPath::directory(execpath)) + "/../AppRun";
            const char* display = getenv("DISPLAY");
            const char* xauthority = getenv("XAUTHORITY");
            FXString xauthority_path = (xauthority && *xauthority)
                                           ? xauthority
                                           : FXSystem::getHomeDirectory() + "/.Xauthority";
            cmd = "pkexec env DISPLAY=" + xf_quote(display ? display : "") +
                  " XAUTHORITY=" + xf_quote(xauthority_path) + " SWORDFISH_PORTABLE=1 " + xf_quote(app_run);
        }
        else
        {
            cmd = pkexec_cmd;
        }
        cmd += " " + xf_quote(currdir);

#ifdef STARTUP_NOTIFICATION
        status = runcmd(cmd, "pkexec", currdir, startlocation, false, "");
#else
        status = runcmd(cmd, currdir, startlocation);
#endif
    }
    
    // Use sudo or su
    else
    {
        // Enter current directory
        ret = chdir(currdir.text());
        if (ret < 0)
        {
            int errcode = errno;
            if (errcode)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s: %s"), currdir.text(),
                                  strerror(errcode));
            }
            else
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s"), currdir.text());
            }

            return 0;
        }

        // sudo
        if (root_auth == 1)
        {
            title = _("Enter the user password:");
            FXString sudo_cmd = getApp()->reg().readStringEntry("OPTIONS", "sudo_cmd", DEFAULT_SUDO_CMD);
            if (getenv("SWORDFISH_PORTABLE") && sudo_cmd == DEFAULT_SUDO_CMD)
            {
                FXString app_run = FXPath::directory(FXPath::directory(execpath)) + "/../AppRun";
                sudo_cmd = "sudo env SWORDFISH_PORTABLE=1 " + xf_quote(app_run);
            }
            cmd = " -g 60x4 -e " + sudo_cmd;
        }
        // su
        else if (root_auth == 2)
        {
            title = _("Enter the root password:");
            FXString su_cmd = getApp()->reg().readStringEntry("OPTIONS", "su_cmd", DEFAULT_SU_CMD);
            cmd = " -g 60x4 -e " + su_cmd;
        }
        else
        {
            // Should not happen
        }

        // Get text font
        FXString fontspec = getApp()->reg().readStringEntry("SETTINGS", "textfont", DEFAULT_TEXT_FONT);
        if (fontspec.empty())
        {
            command = "st -t " + xf_quote(title) + cmd;
        }
        else
        {
            FXchar fontsize[32];
            FXFont* font = new FXFont(getApp(), fontspec);
            font->create();
            snprintf(fontsize, sizeof(fontsize), "%d", (int)(font->getSize() / 10)); // Size is in deci-points, thus divide by 10
            command = "st -t " + xf_quote(title) + " -f '" + (font->getFamily()).text() + ":pixelsize=" + fontsize +
                      "'" + cmd;
            delete font;
        }

        // Execute su or sudo command in an internal st terminal
        status = xf_runst(command);
    }

    // If error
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

        getApp()->beginWaitCursor();
        return 0;
    }

    if (status < 0)
    {
        MessageBox::error(getApp(), BOX_OK, _("Error"), _("An error has occurred!"));
        getApp()->endWaitCursor();
        return 0;
    }

    // Wait cursor
    getApp()->endWaitCursor();
    return 1;
}


// Connect to a server
long XFileExplorer::onCmdConnectToServer(FXObject*, FXSelector, void*)
{
    // Connect dialog
    if (connectdialog == NULL)
    {
        connectdialog = new ConnectDialog(this, _("Connect to Server"), lpanel, dirpanel);
    }
    
    connectdialog->execute(PLACEMENT_OWNER);

    return 1;
}


// File search dialog
long XFileExplorer::onCmdFileSearch(FXObject*, FXSelector, void*)
{
    // Display search box
    if (filesearch == NULL)
    {
        filesearch = new FileSearch(getApp(), _("Search Files and Folders"));
    }

    // Non modal window
    filesearch->create();
    filesearch->show(PLACEMENT_DEFAULT);

    // Set search path in search window
    filesearch->setSearchPath(lpanel->getCurrent()->getDirectory());
    static FXbool searchTimed = false;
    if (!searchTimed)
    {
        searchTimed = true;
        appStartupMark("first-search-window-shown");
    }

    return 1;
}


// Update file search button
long XFileExplorer::onUpdFileSearch(FXObject* sender, FXSelector, void*)
{
    if (filesearch != NULL && filesearch->shown())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }

    return 1;
}


static FXbool trashTotals(const std::vector<TrashLocation>& locations, FXulong& bytes,
                         FXuint& files, FXuint& folders, FXTime& modified, FXString& error)
{
    bytes = files = folders = modified = 0;
    for (const TrashLocation& location : locations)
    {
        FXString path = location.directory + "/files";
        struct stat info;
        if (lstat(path.text(), &info) != 0)
        {
            if (errno == ENOENT) continue;
            error = path + ": " + strerror(errno);
            return false;
        }
        if (!S_ISDIR(info.st_mode) || info.st_uid != getuid())
        {
            error = _("Unsafe Trash folder: ") + path;
            return false;
        }
        char buffer[MAXPATHLEN + 1];
        xf_strlcpy(buffer, path.text(), sizeof(buffer));
        FXuint entries = 0, directories = 0;
        FXulong total = 0;
        bytes += xf_pathsize(buffer, &entries, &directories, &total);
        files += entries >= directories ? entries - directories : 0;
        folders += directories > 0 ? directories - 1 : 0;
        modified = FXMAX(modified, (FXTime)info.st_mtime);
    }
    return true;
}


// Empty Home Trash and the mounted volumes represented in the combined view
long XFileExplorer::onCmdEmptyTrash(FXObject*, FXSelector, void*)
{
    const std::vector<TrashLocation> locations = xf_trashlocations();
    FXulong bytes;
    FXuint files, folders;
    FXTime modified;
    FXString error;
    getApp()->beginWaitCursor();
    FXbool readable = trashTotals(locations, bytes, files, folders, modified, error);
    getApp()->endWaitCursor();
    if (!readable)
    {
        MessageBox::error(this, BOX_OK, _("Error"), "%s", error.text());
        return 0;
    }
    FXString hsize = xf_humansize(FXStringVal(bytes).text());
    FXString counts;
    counts.format(_("%u files, %u subfolders"), files, folders);

    FXString message = _("Do you really want to empty the trash can?") + FXString(" (") + hsize + _(" in ") +
                       counts + FXString(")") +
                       _("\n\nThis includes Home Trash and Trash on mounted drives.")
                       + _("\n\nAll items will be definitively lost!");

    MessageBox box(this, _("Empty trash can"), message, bigtrashfullicon, BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);
    if (box.execute(PLACEMENT_CURSOR) != BOX_CLICKED_OK)
    {
        return 0;
    }

    getApp()->beginWaitCursor();
    FXbool success = true;
    for (const TrashLocation& location : locations)
    {
        TrashLocation currentLocation;
        if (!xf_trashlocation(location.directory + "/files", currentLocation))
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Trash location is no longer available: %s"),
                              location.directory.text());
            success = false;
            break;
        }
        // Keep metadata if deleting the files fails or is cancelled.
        for (const char* part : {"files", "info"})
        {
            FXString path = location.directory + "/" + part;
            struct stat info;
            const int status = lstat(path.text(), &info);
            if (status != 0 && errno == ENOENT) continue;
            if (status != 0 || !S_ISDIR(info.st_mode) || info.st_uid != getuid())
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Unsafe or unreadable Trash folder: %s"), path.text());
                success = false;
                break;
            }
            File* operation = new File(this, _("Delete Files"), DELETE);
            operation->create();
            int result = operation->remove(path);
            delete operation;
            if (result != 1)
            {
                success = false;
                break;
            }
            if (xf_mkpath(path.text(), 0700) != 0)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't create folder %s: %s"),
                                  path.text(), strerror(errno));
                success = false;
                break;
            }
        }
        if (!success) break;
    }
    getApp()->endWaitCursor();
    onCmdRefresh(0, 0, 0);
    return success;
}


// Display trash size
long XFileExplorer::onCmdTrashSize(FXObject*, FXSelector, void*)
{
    FXulong bytes;
    FXuint files, folders;
    FXTime modified;
    FXString error;
    if (trashTotals(xf_trashlocations(), bytes, files, folders, modified, error))
    {
        // Read time format
        FXString timeformat = getApp()->reg().readStringEntry("SETTINGS", "time_format", DEFAULT_TIME_FORMAT);

        // Trash files size
        FXString trashmtime = FXSystem::time(timeformat.text(), modified);
        FXString trashsize = xf_humansize(FXStringVal(bytes).text());

        // Dialog box
        FXString msg;
        msg.format(_("Trash size: %s (%s files, %s subfolders)\n\nModified date: %s"),
                   trashsize.text(), FXStringVal(files).text(), FXStringVal(folders).text(), trashmtime.text());
        MessageBox dialog(this, _("Trash size"), msg.text(), bigdeleteicon, BOX_OK | DECOR_TITLE | DECOR_BORDER,
                          JUSTIFY_LEFT | ICON_BEFORE_TEXT | LAYOUT_CENTER_Y | LAYOUT_LEFT | LAYOUT_FILL_X |
                          LAYOUT_FILL_Y);
        dialog.execute(PLACEMENT_CURSOR);
    }
    else
    {
        // Error
        MessageBox::error(this, BOX_OK, _("Error"), "%s", error.text());
        return 0;
    }

    return 1;
}


// File copy to clipboard
long XFileExplorer::onCmdFileCopyClp(FXObject* sender, FXSelector, void*)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_COPY_CLIPBOARD), NULL);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_COPY_CLIPBOARD), NULL);
    }

    return 1;
}


// File name copy to clipboard
long XFileExplorer::onCmdFileCopyName(FXObject* sender, FXSelector, void*)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_COPYNAME_CLIPBOARD), NULL);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_COPYNAME_CLIPBOARD), NULL);
    }

    return 1;
}


// File cut to clipboard
long XFileExplorer::onCmdFileCutClp(FXObject* sender, FXSelector, void*)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_CUT_CLIPBOARD), NULL);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_CUT_CLIPBOARD), NULL);
    }

    return 1;
}


// File add copy to clipboard
long XFileExplorer::onCmdFileAddCopyClp(FXObject* sender, FXSelector, void*)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_ADDCOPY_CLIPBOARD), NULL);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_ADDCOPY_CLIPBOARD), NULL);
    }

    return 1;
}


// File add cut to clipboard
long XFileExplorer::onCmdFileAddCutClp(FXObject* sender, FXSelector, void*)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_ADDCUT_CLIPBOARD), NULL);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_ADDCUT_CLIPBOARD), NULL);
    }

    return 1;
}


// File paste from clipboard
long XFileExplorer::onCmdFilePasteClp(FXObject* sender, FXSelector, void* ptr)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_PASTE_CLIPBOARD), NULL);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_PASTE_CLIPBOARD), NULL);
    }

    return 1;
}


// File rename
long XFileExplorer::onCmdFileRename(FXObject* sender, FXSelector, void* ptr)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_DIR_RENAME), ptr);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_RENAME), NULL);
    }

    return 1;
}


// File move
long XFileExplorer::onCmdFileMoveto(FXObject* sender, FXSelector, void* ptr)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_DIR_MOVETO), ptr);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_MOVETO), NULL);
    }

    return 1;
}


// File copy to
long XFileExplorer::onCmdFileCopyto(FXObject* sender, FXSelector, void* ptr)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_DIR_COPYTO), ptr);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_COPYTO), NULL);
    }

    return 1;
}


// File symlink
long XFileExplorer::onCmdFileSymlink(FXObject* sender, FXSelector, void* ptr)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_DIR_SYMLINK), ptr);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_SYMLINK), NULL);
    }

    return 1;
}


// File trash
long XFileExplorer::onCmdFileTrash(FXObject* sender, FXSelector, void* ptr)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_DIR_TRASH), ptr);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_TRASH), ptr);
    }

    return 1;
}


// File restore
long XFileExplorer::onCmdFileRestore(FXObject* sender, FXSelector, void* ptr)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_DIR_RESTORE), ptr);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_RESTORE), ptr);
    }

    return 1;
}


// File delete
long XFileExplorer::onCmdFileDelete(FXObject* sender, FXSelector, void* ptr)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_DIR_DELETE), ptr);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_DELETE), ptr);
    }

    return 1;
}


// File properties
long XFileExplorer::onCmdFileProperties(FXObject* sender, FXSelector, void*)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_COMMAND, DirPanel::ID_PROPERTIES), NULL);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_COMMAND, FilePanel::ID_PROPERTIES), NULL);
    }

    return 1;
}


// Update the empty trash can and trash menus
long XFileExplorer::onUpdEmptyTrash(FXObject* sender, FXSelector, void*)
{
    FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);

    if (use_trash_can)
    {
        // Update the empty trash can menu
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);

        // Update the trash menu title
        helpmenutitle->setText("");
        trashmenutitle->setText(_("T&rash"));
        trashmenutitle->enable();
        trashmenutitle->show();
        helpmenutitle->setText(_("&Help"));
    }
    else
    {
        // Update the empty trash can menu
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);

        // Update the trash menu title
        trashmenutitle->hide();
        trashmenutitle->disable();
        helpmenutitle->setText("");
        helpmenutitle->setText(_("&Help"));
    }

    return 1;
}


// Update the trash size menu
long XFileExplorer::onUpdTrashSize(FXObject* sender, FXSelector, void*)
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


// Update the file delete menu item
long XFileExplorer::onUpdFileDelete(FXObject* sender, FXSelector, void* ptr)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_UPDATE, DirPanel::ID_DIR_DELETE), ptr);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_UPDATE, FilePanel::ID_FILE_DELETE), ptr);
    }

    return 1;
}


// Update the move to trash menu item
long XFileExplorer::onUpdFileTrash(FXObject* sender, FXSelector, void* ptr)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_UPDATE, DirPanel::ID_DIR_TRASH), ptr);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_UPDATE, FilePanel::ID_FILE_TRASH), ptr);
    }

    return 1;
}


// Update the restore from trash menu item
long XFileExplorer::onUpdFileRestore(FXObject* sender, FXSelector, void* ptr)
{
    if (dirpanel->isActive())
    {
        dirpanel->handle(sender, FXSEL(SEL_UPDATE, DirPanel::ID_DIR_RESTORE), ptr);
    }
    else
    {
        lpanel->getCurrent()->handle(sender, FXSEL(SEL_UPDATE, FilePanel::ID_FILE_RESTORE), ptr);
    }

    return 1;
}


// Update file operation menu items
long XFileExplorer::onUpdFileMan(FXObject* sender, FXSelector sel, void*)
{
    // Update show tab bar
    tabtoolbar->hide();
    FilePanel* tabpanels[] = {lpanel, rpanel};
    for (int pane = 0; pane < 2; pane++)
    {
        TabButtons* tabs = tabpanels[pane]->getTabButtons();
        if (!always_show_tabbar && tabs->getNumActiveTabs() == 0)
        {
            tabpanels[pane]->showTabbar(false);
        }
        else
        {
            tabpanels[pane]->showTabbar(true);
        }
    }
    
    // Update the panelfocus variable
    if (lpanel->getCurrent()->isActive())
    {
        panelfocus = FILEPANEL_FOCUS;
    }
    if (dirpanel->isActive())
    {
        panelfocus = DIRPANEL_FOCUS;
    }

    // Update the file operation menu items
    if (dirpanel->isActive())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);

        // Update copy names menu label when a directory is selected
        copynamesmc->setText(_("Copy &Path"));
    }
    else
    {
        // Set default copy names menu label
        copynamesmc->setText(_("Copy &Path"));

        // Archive folders are read-only
        const FXuint id = FXSELID(sel);
        if ((id == ID_FILE_PROPERTIES || id == ID_FILE_MOVETO || id == ID_FILE_SYMLINK || id == ID_FILE_CUT) &&
            lpanel->getCurrent()->dimInArchive(sender))
        {
            return 1;
        }

        int num = lpanel->getCurrent()->getNumSelectedItems();
        if (num == 0)
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else if (num == 1)
        {
            if (lpanel->getCurrent()->isItemSelected(0))
            {
                sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
            }
            else
            {
                sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);

                // Update copy names menu label when only one file is selected
                copynamesmc->setText(_("Copy &Path"));
            }
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
        }
    }

    return 1;
}


// Update the file rename menu items
long XFileExplorer::onUpdFileRename(FXObject* sender, FXSelector, void*)
{
    if (!dirpanel->isActive() && lpanel->getCurrent()->dimInArchive(sender))
    {
        return 1;
    }
    int num = lpanel->getCurrent()->getNumSelectedItems();

    if (num == 1)
    {
        if (lpanel->getCurrent()->isItemSelected(0))
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
        }
    }
    else if (num > 1)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        if (dirpanel->isActive())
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


// Update the paste menu and button
long XFileExplorer::onUpdFilePaste(FXObject* sender, FXSelector, void*)
{
    lpanel->getCurrent()->handle(sender, FXSEL(SEL_UPDATE, FilePanel::ID_PASTE_CLIPBOARD), NULL);
    return 1;
}


// Update the root menu items
long XFileExplorer::onUpdSu(FXObject* sender, FXSelector, void*)
{
    FXbool root_mode = getApp()->reg().readUnsignedEntry("OPTIONS", "root_mode", true);

    if (!root_mode || getuid() == 0)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }

    return 1;
}



// Open files URIS
void XFileExplorer::openFiles(vector_FXString startURIs)
{
    FXString pathname, samecmd, cmd, cmdname, itemslist = " ";
    FileAssoc* association;
    FXbool same = true;
    FXbool first = true;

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

    // Check if all files have the same association
    for (FXuint u = 0; u < startURIs.size(); u++)
    {
        if (xf_isfile(startURIs[u]))
        {
            // Increment number of selected items
            pathname = startURIs[u];
            association = assocdict->findFileBinding(pathname.text());

            if (association)
            {
                cmd = association->command.section(',', 0);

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

                if (cmd != "")
                {
                    // First item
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

                    // List of items
                    itemslist += xf_quote(pathname) + " ";
                }
                else
                {
                    same = false;
                    break;
                }
            }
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

    // Same command for all files: open them
    if (same)
    {
        cmdname = samecmd;

        // If command exists, run it
        if (xf_existcommand(cmdname))
        {
            cmd = samecmd + itemslist;
#ifdef STARTUP_NOTIFICATION
            runcmd(cmd, cmdname, lpanel->getDirectory(), startlocation, usesn, snexcepts);
#else
            runcmd(cmd, lpanel->getDirectory(), startlocation);
#endif
        }
        // Command does not exist
        else
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Command not found: %s"), cmd.text());
        }
    }
    // Files have different commands: handle them separately
    else
    {
        for (FXuint u = 0; u < startURIs.size(); u++)
        {
            if (xf_isfile(startURIs[u]))
            {
                pathname = startURIs[u];
                association = assocdict->findFileBinding(pathname.text());
                if (association)
                {
                    // Use it to open the file
                    cmd = association->command.section(',', 0);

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

                    if (cmd != "")
                    {
                        cmdname = cmd;

                        // If command exists, run it
                        if (xf_existcommand(cmdname))
                        {
                            cmd = cmdname + " " + xf_quote(pathname);
#ifdef STARTUP_NOTIFICATION
                            runcmd(cmd, cmdname, lpanel->getDirectory(), startlocation, usesn, snexcepts);
#else
                            runcmd(cmd, lpanel->getDirectory(), startlocation);
#endif
                        }
                        // Command does not exist
                        else
                        {
                            MessageBox::error(this, BOX_OK, _("Error"), _("Command not found: %s"), cmdname.text());
                        }
                    }
                    // Command string is void
                    else
                    {
                        MessageBox::error(this, BOX_OK, _("Error"), _("Invalid file association: %s"),
                                          FXPath::extension(pathname).text());
                    }
                }
                // Other cases
                else
                {
                    MessageBox::error(this, BOX_OK, _("Error"), _("File association not found: %s"),
                                      FXPath::extension(pathname).text());
                }
            }
        }
    }
    delete assocdict;
}


// Quit immediately and properly, if asked
long XFileExplorer::onUpdQuit(FXObject* sender, FXSelector, void*)
{
    if (stop)
    {
        onQuit(0, 0, 0);
    }

    return 1;
}


// Read all executable file names that are located into the script directory
// Sort entries alphabetically, directories first
int XFileExplorer::readScriptDir(FXWindow* owner, FXMenuPane* scriptsmenu, FXString dir)
{
    DIR* dp;
    struct dirent** namelist;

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
                        FXMenuPane* submenu = new FXMenuPane(owner);
                        FXMenuCascade* mc = new FXMenuCascade(scriptsmenu, namelist[k]->d_name, NULL, submenu);
                        mc->create();
                        readScriptDir(this, submenu, pathname);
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
                    scriptsmenu, namelist[k]->d_name + FXString("\t\t") + pathname, miniexecicon, getCurrentPanel(),
                    FilePanel::ID_RUN_SCRIPT);
                command->setHelpText(pathname);
                command->create();
            }
            free(namelist[k]);
        }
        free(namelist);
    }

    // Close directory
    (void)closedir(dp);

    return 1;
}


// Delete the bookmark items of the Bookmarks menu
void XFileExplorer::clearBookmarkItems(void)
{
    for (size_t i = 0; i < bookmarkmc.size(); i++)
    {
        delete bookmarkmc[i];
    }
    bookmarkmc.clear();
}


// Bookmark the folders selected in the current pane
long XFileExplorer::onCmdBookmarkSelected(FXObject*, FXSelector, void*)
{
    FilePanel* panel = getCurrentPanel();
    FileList* list = panel->getList();
    for (int i = 0; i < list->getNumItems(); i++)
    {
        if (list->isItemSelected(i) && list->isItemDirectory(i) && list->getItemFilename(i) != "..")
        {
            dirpanel->getBookmarksList()->bookmarkFolder(list->getItemFullPathname(i));
        }
    }
    return 1;
}


long XFileExplorer::onUpdBookmarkSelected(FXObject* sender, FXSelector, void*)
{
    FileList* list = getCurrentPanel()->getList();
    FXbool found = false;
    for (int i = 0; i < list->getNumItems() && !found; i++)
    {
        found = list->isItemSelected(i) && list->isItemDirectory(i) && list->getItemFilename(i) != "..";
    }
    sender->handle(this, FXSEL(SEL_COMMAND, found ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}


// Tab groups are listed in [TAB GROUPS] as "groupN = name;id". Layout metadata
// and each pane's tabs are stored in [TAB GROUP id] and its LEFT/RIGHT sections.
int XFileExplorer::getNumTabGroups(void)
{
    int n = 0;
    while (getApp()->reg().readStringEntry("TAB GROUPS", ("group" + FXStringVal(n)).text(), NULL))
    {
        n++;
    }
    return n;
}


FXString XFileExplorer::getTabGroupName(int index)
{
    FXString data = getApp()->reg().readStringEntry("TAB GROUPS", ("group" + FXStringVal(index)).text(), "");
    return data.rbefore(';');
}


static FXString tabGroupId(FXApp* app, int index)
{
    FXString data = app->reg().readStringEntry("TAB GROUPS", ("group" + FXStringVal(index)).text(), "");
    return data.rafter(';');
}


void XFileExplorer::rebuildTabGroupsMenu(void)
{
    for (size_t i = 0; i < tabgroupmc.size(); i++)
    {
        delete tabgroupmc[i];
    }
    tabgroupmc.clear();
    int n = getNumTabGroups();
    for (int i = 0; i < n; i++)
    {
        FXString name = getTabGroupName(i);
        tabgroupmc.push_back(new FXMenuCommand(tabgroupsmenu, name.substitute("&", "&&"), NULL, this, ID_TAB_GROUP));
    }
    if (n == 0)
    {
        FXMenuCommand* mc = new FXMenuCommand(tabgroupsmenu, _("No tab groups yet"));
        mc->disable();
        tabgroupmc.push_back(mc);
    }
    if (tabgroupsmenu->id())
    {
        for (size_t i = 0; i < tabgroupmc.size(); i++)
        {
            tabgroupmc[i]->create();
        }
    }
}


// Save the tabs of both panes under a name
long XFileExplorer::onCmdAddTabGroup(FXObject*, FXSelector, void*)
{
    InputDialog dialog(this, "", _("Name of the tab group:"), _("Bookmark All Tabs as Group"), _("Name:"),
                       bigaddbookicon);
    dialog.setText(FXPath::name(getCurrentPanel()->getDirectory()));
    dialog.selectAll();
    if (!dialog.execute(PLACEMENT_CURSOR))
    {
        return 0;
    }
    FXString name = dialog.getText();
    name.trim();
    name.substitute(';', ',');
    if (name.empty())
    {
        return 0;
    }

    // Replace a group with the same name
    int n = getNumTabGroups();
    int index = n;
    for (int i = 0; i < n; i++)
    {
        if (getTabGroupName(i) == name)
        {
            if (BOX_CLICKED_CANCEL == MessageBox::question(this, BOX_OK_CANCEL, _("Confirm Replace"),
                                                           _("Tab group %s already exists. Replace it?"), name.text()))
            {
                return 0;
            }
            index = i;
        }
    }
    FXString id = (index < n) ? tabGroupId(getApp(), index) : FXStringVal((FXlong)FXThread::time());

    FilePanel* panels[] = {lpanel, rpanel};
    const char* sides[] = {"LEFT", "RIGHT"};
    for (int pane = 0; pane < 2; pane++)
    {
        FXString section = "TAB GROUP " + id + " " + sides[pane];
        panels[pane]->getTabButtons()->saveTabs(section.text());
        getApp()->reg().writeStringEntry(section.text(), "dir",
                                         xf_portablepathreference(panels[pane]->getDirectory()).text());
        getApp()->reg().writeUnsignedEntry(section.text(), "active", getCurrentPanel() == panels[pane]);
    }
    FXString layoutSection = "TAB GROUP " + id;
    getApp()->reg().writeUnsignedEntry(layoutSection.text(), "panel_view", panel_view);
    getApp()->reg().writeUnsignedEntry(layoutSection.text(), "vert_panels", vertpanels);
    getApp()->reg().writeRealEntry(layoutSection.text(), "twopanels_lpanel_pct", twopanels_lpanel_pct);
    getApp()->reg().writeRealEntry(layoutSection.text(), "treepanel_tree_pct", treepanel_tree_pct);
    getApp()->reg().writeRealEntry(layoutSection.text(), "treetwopanels_tree_pct", treetwopanels_tree_pct);
    getApp()->reg().writeRealEntry(layoutSection.text(), "treetwopanels_lpanel_pct", treetwopanels_lpanel_pct);
    getApp()->reg().writeStringEntry("TAB GROUPS", ("group" + FXStringVal(index)).text(), (name + ";" + id).text());
    getApp()->reg().write();
    rebuildTabGroupsMenu();
    appLog(APP_LOG_UI, "tab-group-saved", "name=\"" + name + "\"");
    return 1;
}


// Replace the tabs of both panes with a saved group
FXbool XFileExplorer::openTabGroup(int index)
{
    if (index < 0 || index >= getNumTabGroups())
    {
        return false;
    }
    FXString id = tabGroupId(getApp(), index);
    FXString layoutSection = "TAB GROUP " + id;
    FXRegistry& registry = getApp()->reg();
    if (registry.existingEntry(layoutSection.text(), "panel_view"))
    {
        FXuint savedView = registry.readUnsignedEntry(layoutSection.text(), "panel_view", panel_view);
        if (savedView <= TREE_TWO_PANELS)
        {
            auto restoreRatio = [&](const char* key, FXdouble& current)
            {
                if (!registry.existingEntry(layoutSection.text(), key)) return;
                FXdouble saved = registry.readRealEntry(layoutSection.text(), key, current);
                if (!std::isfinite(saved) || saved <= 0.0 || saved >= 1.0)
                {
                    appLog(APP_LOG_ERRORS, "tab-group-layout-invalid", FXString("key=") + key);
                    return;
                }
                current = saved;
            };
            restoreRatio("twopanels_lpanel_pct", twopanels_lpanel_pct);
            restoreRatio("treepanel_tree_pct", treepanel_tree_pct);
            restoreRatio("treetwopanels_tree_pct", treetwopanels_tree_pct);
            restoreRatio("treetwopanels_lpanel_pct", treetwopanels_lpanel_pct);

            FXuint savedOrientation = registry.readUnsignedEntry(layoutSection.text(), "vert_panels", vertpanels);
            if (savedOrientation > 1)
            {
                appLog(APP_LOG_ERRORS, "tab-group-layout-invalid", "vert_panels is not a boolean");
            }
            else if (static_cast<FXbool>(savedOrientation) != vertpanels)
            {
                onCmdHorzVertPanels(this, FXSEL(SEL_COMMAND, savedOrientation ? ID_VERT_PANELS : ID_HORZ_PANELS),
                                    NULL);
            }
            FXuint command = ID_SHOW_FOLDERS_ONE_PANEL;
            switch (savedView)
            {
            case ONE_PANEL: command = ID_SHOW_ONE_PANEL; break;
            case TWO_PANELS: command = ID_SHOW_TWO_PANELS; break;
            case TREE_TWO_PANELS: command = ID_SHOW_FOLDERS_TWO_PANELS; break;
            }
            onCmdShowPanels(this, FXSEL(SEL_COMMAND, command), NULL);
        }
        else
        {
            appLog(APP_LOG_ERRORS, "tab-group-layout-invalid",
                   FXString("panel_view=") + FXStringVal(savedView) + " group=\"" + getTabGroupName(index) + "\"");
        }
    }

    FilePanel* panels[] = {lpanel, rpanel};
    const char* sides[] = {"LEFT", "RIGHT"};
    FilePanel* active = NULL;
    for (int pane = 0; pane < 2; pane++)
    {
        FXString section = "TAB GROUP " + id + " " + sides[pane];
        TabButtons* tabs = panels[pane]->getTabButtons();
        tabs->clearTabs();
        FXuint selected = getApp()->reg().readUnsignedEntry(section.text(), "current_tab", 0);
        FXString saved = getApp()->reg().readStringEntry(section.text(), "dir", "");
        FXString dir = xf_resolveportablepath(saved);
        FXbool validDir = xf_isdirectory(dir);
        if (validDir)
        {
            FXString reference = xf_portablepathreference(dir);
            if (reference != saved)
                getApp()->reg().writeStringEntry(section.text(), "dir", reference.text());
        }
        if (!tabs->restoreTabs(section.text(), selected))
        {
            if (!validDir)
            {
                dir = panels[pane]->getDirectory();
            }
            if (always_show_tabbar)
            {
                tabs->addTab(dir, false);
            }
            else
            {
                panels[pane]->setDirectory(dir);
                panels[pane]->updatePath();
            }
        }
        if (getApp()->reg().readUnsignedEntry(section.text(), "active", pane == 0))
        {
            active = panels[pane];
        }
    }
    if (active)
    {
        if (!active->shown()) active = lpanel;
        active->setActive();
        dirpanel->setDirectory(active->getDirectory(), true);
    }
    appLog(APP_LOG_UI, "tab-group-opened", "name=\"" + getTabGroupName(index) + "\"");
    return true;
}


long XFileExplorer::onCmdOpenTabGroup(FXObject* sender, FXSelector, void*)
{
    for (size_t i = 0; i < tabgroupmc.size(); i++)
    {
        if (tabgroupmc[i] == sender)
        {
            openTabGroup(i);
        }
    }
    return 1;
}


void XFileExplorer::renameTabGroup(int index)
{
    InputDialog dialog(this, getTabGroupName(index), _("New name of the tab group:"), _("Rename Tab Group"),
                       _("Name:"), bigaddbookicon);
    dialog.selectAll();
    if (!dialog.execute(PLACEMENT_CURSOR))
    {
        return;
    }
    FXString name = dialog.getText();
    name.trim();
    name.substitute(';', ',');
    if (name.empty())
    {
        return;
    }
    getApp()->reg().writeStringEntry("TAB GROUPS", ("group" + FXStringVal(index)).text(),
                                     (name + ";" + tabGroupId(getApp(), index)).text());
    getApp()->reg().write();
    rebuildTabGroupsMenu();
}


void XFileExplorer::removeTabGroup(int index)
{
    int n = getNumTabGroups();
    if (index < 0 || index >= n)
    {
        return;
    }
    FXString id = tabGroupId(getApp(), index);
    getApp()->reg().deleteSection(("TAB GROUP " + id + " LEFT").text());
    getApp()->reg().deleteSection(("TAB GROUP " + id + " RIGHT").text());
    for (int i = index; i < n - 1; i++)
    {
        FXString next = getApp()->reg().readStringEntry("TAB GROUPS", ("group" + FXStringVal(i + 1)).text(), "");
        getApp()->reg().writeStringEntry("TAB GROUPS", ("group" + FXStringVal(i)).text(), next.text());
    }
    getApp()->reg().deleteEntry("TAB GROUPS", ("group" + FXStringVal(n - 1)).text());
    getApp()->reg().write();
    rebuildTabGroupsMenu();
}


// Dialog to open, edit, reorder and remove bookmarks and tab groups
class BookmarksManager : public DialogBox
{
    FXDECLARE(BookmarksManager)

protected:
    XFileExplorer* window = NULL;
    DirPanel* dirpanel = NULL;
    FXList* marks = NULL;
    FXList* groups = NULL;
    vector_FXString marknames;

    BookmarksManager()
    {
    }

    void fill(const FXString& selectmark = "", int selectgroup = -1)
    {
        BookmarksList* list = dirpanel->getBookmarksList();
        marks->clearItems();
        marknames.clear();
        for (int i = 0; i < list->getNumItems(); i++)
        {
            FXString name = list->getItemText(i);
            marknames.push_back(name);
            marks->appendItem(name + "   \u2014   " + dirpanel->getBookmarkLocation(name), list->getItemIcon(i));
            if (name == selectmark)
            {
                marks->setCurrentItem(i);
                marks->selectItem(i);
            }
        }
        groups->clearItems();
        for (int i = 0; i < window->getNumTabGroups(); i++)
        {
            groups->appendItem(window->getTabGroupName(i), mininewtabicon);
        }
        if (selectgroup >= 0 && selectgroup < groups->getNumItems())
        {
            groups->setCurrentItem(selectgroup);
            groups->selectItem(selectgroup);
        }
    }

    FXString currentMark()
    {
        int i = marks->getCurrentItem();
        return (i >= 0 && i < (int)marknames.size() && marks->isItemSelected(i)) ? marknames[i] : FXString::null;
    }

    int currentGroup()
    {
        int i = groups->getCurrentItem();
        return (i >= 0 && groups->isItemSelected(i)) ? i : -1;
    }

    // Run a bookmark command of the Places pane on the selected bookmark
    void bookmarkCommand(FXuint id)
    {
        FXString name = currentMark();
        dirpanel->getBookmarksList()->setBookmark(name);
        dirpanel->handle(this, FXSEL(SEL_COMMAND, id), NULL);
        window->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_REBUILD_BOOKMARKS_MENU), NULL);
        FXString current = dirpanel->getBookmarksList()->getCurrentItem();
        fill(dirpanel->getBookmarkLocation(current).empty() ? FXString::null : current);
    }

public:
    enum
    {
        ID_OPEN = DialogBox::ID_LAST,
        ID_EDIT,
        ID_UP,
        ID_DOWN,
        ID_REMOVE,
        ID_REMOVE_ALL,
        ID_GROUP_OPEN,
        ID_GROUP_RENAME,
        ID_GROUP_REMOVE,
        ID_MARKS,
        ID_GROUPS,
        ID_LAST
    };

    BookmarksManager(XFileExplorer* win, DirPanel* dpanel) :
        DialogBox(win, _("Manage Bookmarks"), DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE | DECOR_STRETCHABLE,
                  0, 0, 560, 440)
    {
        window = win;
        dirpanel = dpanel;
        FXVerticalFrame* contents = new FXVerticalFrame(this, LAYOUT_FILL_X | LAYOUT_FILL_Y);

        FXGroupBox* markbox = new FXGroupBox(contents, _("Bookmarks"),
                                             GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
        FXHorizontalFrame* markrow = new FXHorizontalFrame(markbox, LAYOUT_FILL_X | LAYOUT_FILL_Y);
        FXPacker* markframe = new FXPacker(markrow, FRAME_SUNKEN | LAYOUT_FILL_X | LAYOUT_FILL_Y, 0, 0, 0, 0,
                                           0, 0, 0, 0);
        marks = new FXList(markframe, this, ID_MARKS, LIST_BROWSESELECT | LAYOUT_FILL_X | LAYOUT_FILL_Y);
        FXVerticalFrame* markbuttons = new FXVerticalFrame(markrow, LAYOUT_FILL_Y | PACK_UNIFORM_WIDTH);
        new FXButton(markbuttons, _("&Open"), NULL, this, ID_OPEN, FRAME_GROOVE | LAYOUT_FILL_X);
        new FXButton(markbuttons, _("&Edit..."), NULL, this, ID_EDIT, FRAME_GROOVE | LAYOUT_FILL_X);
        new FXButton(markbuttons, _("Move &Up"), NULL, this, ID_UP, FRAME_GROOVE | LAYOUT_FILL_X);
        new FXButton(markbuttons, _("Move &Down"), NULL, this, ID_DOWN, FRAME_GROOVE | LAYOUT_FILL_X);
        new FXButton(markbuttons, _("&Remove"), NULL, this, ID_REMOVE, FRAME_GROOVE | LAYOUT_FILL_X);
        new FXButton(markbuttons, _("Remove &All"), NULL, this, ID_REMOVE_ALL, FRAME_GROOVE | LAYOUT_FILL_X);

        FXGroupBox* groupbox = new FXGroupBox(contents, _("Tab Groups"),
                                              GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
        FXHorizontalFrame* grouprow = new FXHorizontalFrame(groupbox, LAYOUT_FILL_X | LAYOUT_FILL_Y);
        FXPacker* groupframe = new FXPacker(grouprow, FRAME_SUNKEN | LAYOUT_FILL_X | LAYOUT_FILL_Y, 0, 0, 0, 0,
                                            0, 0, 0, 0);
        groups = new FXList(groupframe, this, ID_GROUPS, LIST_BROWSESELECT | LAYOUT_FILL_X | LAYOUT_FILL_Y);
        groups->setNumVisible(4);
        FXVerticalFrame* groupbuttons = new FXVerticalFrame(grouprow, LAYOUT_FILL_Y | PACK_UNIFORM_WIDTH);
        new FXButton(groupbuttons, _("O&pen Group"), NULL, this, ID_GROUP_OPEN, FRAME_GROOVE | LAYOUT_FILL_X);
        new FXButton(groupbuttons, _("Re&name..."), NULL, this, ID_GROUP_RENAME, FRAME_GROOVE | LAYOUT_FILL_X);
        new FXButton(groupbuttons, _("Remo&ve Group"), NULL, this, ID_GROUP_REMOVE, FRAME_GROOVE | LAYOUT_FILL_X);

        new FXLabel(contents, _("Tip: drag a tab or a folder onto the Bookmarks list of the Places pane to bookmark it."),
                    NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
        FXHorizontalFrame* buttons = new DialogButtonBox(contents, LAYOUT_SIDE_BOTTOM | LAYOUT_FILL_X,
                                                           0, 0, 0, 0, 10, 10, 5, 5);
        FXButton* close = new FXButton(buttons, _("&Close"), NULL, this, DialogBox::ID_CANCEL,
                                       FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
        close->addHotKey(KEY_Escape);
        fill();
    }

    long onCmdOpen(FXObject*, FXSelector, void*)
    {
        FXString name = currentMark();
        FXString path = dirpanel->getBookmarkLocation(name);
        if (window->getCurrentPanel()->navigatePane(path))
        {
            dirpanel->getBookmarksList()->setBookmark(name);
            handle(this, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        }
        return 1;
    }

    long onCmdEdit(FXObject*, FXSelector, void*)
    {
        bookmarkCommand(DirPanel::ID_MODIFY_BOOKMARK);
        return 1;
    }

    long onCmdUp(FXObject*, FXSelector, void*)
    {
        bookmarkCommand(DirPanel::ID_MOVEUP_BOOKMARK);
        return 1;
    }

    long onCmdDown(FXObject*, FXSelector, void*)
    {
        bookmarkCommand(DirPanel::ID_MOVEDOWN_BOOKMARK);
        return 1;
    }

    long onCmdRemove(FXObject*, FXSelector, void*)
    {
        bookmarkCommand(DirPanel::ID_REMOVE_BOOKMARK);
        return 1;
    }

    long onCmdRemoveAll(FXObject*, FXSelector, void*)
    {
        window->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_REMOVE_ALL_BOOKMARKS), NULL);
        fill();
        return 1;
    }

    long onUpdMark(FXObject* sender, FXSelector sel, void*)
    {
        FXbool enable = !currentMark().empty();
        int i = marks->getCurrentItem();
        if (FXSELID(sel) == ID_UP)
        {
            enable = enable && i > 0;
        }
        if (FXSELID(sel) == ID_DOWN)
        {
            enable = enable && i < marks->getNumItems() - 1;
        }
        if (FXSELID(sel) == ID_REMOVE_ALL)
        {
            enable = marks->getNumItems() > 0;
        }
        sender->handle(this, FXSEL(SEL_COMMAND, enable ? ID_ENABLE : ID_DISABLE), NULL);
        return 1;
    }

    long onCmdGroupOpen(FXObject*, FXSelector, void*)
    {
        if (window->openTabGroup(currentGroup()))
        {
            handle(this, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        }
        return 1;
    }

    long onCmdGroupRename(FXObject*, FXSelector, void*)
    {
        int i = currentGroup();
        window->renameTabGroup(i);
        fill(FXString::null, i);
        return 1;
    }

    long onCmdGroupRemove(FXObject*, FXSelector, void*)
    {
        int i = currentGroup();
        if (BOX_CLICKED_OK == MessageBox::question(this, BOX_OK_CANCEL, _("Confirm Remove"),
                                                   _("Remove tab group '%s' ?"), window->getTabGroupName(i).text()))
        {
            window->removeTabGroup(i);
            fill(FXString::null, FXMIN(i, window->getNumTabGroups() - 1));
        }
        return 1;
    }

    long onUpdGroup(FXObject* sender, FXSelector, void*)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, currentGroup() >= 0 ? ID_ENABLE : ID_DISABLE), NULL);
        return 1;
    }
};

FXDEFMAP(BookmarksManager) BookmarksManagerMap[] =
{
    FXMAPFUNC(SEL_COMMAND, BookmarksManager::ID_OPEN, BookmarksManager::onCmdOpen),
    FXMAPFUNC(SEL_DOUBLECLICKED, BookmarksManager::ID_MARKS, BookmarksManager::onCmdOpen),
    FXMAPFUNC(SEL_COMMAND, BookmarksManager::ID_EDIT, BookmarksManager::onCmdEdit),
    FXMAPFUNC(SEL_COMMAND, BookmarksManager::ID_UP, BookmarksManager::onCmdUp),
    FXMAPFUNC(SEL_COMMAND, BookmarksManager::ID_DOWN, BookmarksManager::onCmdDown),
    FXMAPFUNC(SEL_COMMAND, BookmarksManager::ID_REMOVE, BookmarksManager::onCmdRemove),
    FXMAPFUNC(SEL_COMMAND, BookmarksManager::ID_REMOVE_ALL, BookmarksManager::onCmdRemoveAll),
    FXMAPFUNCS(SEL_UPDATE, BookmarksManager::ID_OPEN, BookmarksManager::ID_REMOVE_ALL, BookmarksManager::onUpdMark),
    FXMAPFUNC(SEL_COMMAND, BookmarksManager::ID_GROUP_OPEN, BookmarksManager::onCmdGroupOpen),
    FXMAPFUNC(SEL_DOUBLECLICKED, BookmarksManager::ID_GROUPS, BookmarksManager::onCmdGroupOpen),
    FXMAPFUNC(SEL_COMMAND, BookmarksManager::ID_GROUP_RENAME, BookmarksManager::onCmdGroupRename),
    FXMAPFUNC(SEL_COMMAND, BookmarksManager::ID_GROUP_REMOVE, BookmarksManager::onCmdGroupRemove),
    FXMAPFUNCS(SEL_UPDATE, BookmarksManager::ID_GROUP_OPEN, BookmarksManager::ID_GROUP_REMOVE,
               BookmarksManager::onUpdGroup),
};

FXIMPLEMENT(BookmarksManager, DialogBox, BookmarksManagerMap, ARRAYNUMBER(BookmarksManagerMap))


long XFileExplorer::onCmdManageBookmarks(FXObject*, FXSelector, void*)
{
    BookmarksManager dialog(this, dirpanel);
    dialog.create();
    dialog.execute(PLACEMENT_OWNER);
    return 1;
}
