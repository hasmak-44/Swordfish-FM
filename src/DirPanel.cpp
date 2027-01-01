#include "config.h"
#include "i18n.h"

#include "AppLogger.h"
#include "Preview.h"
#include "RemoteDirectory.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <algorithm>
#include <vector>
#if defined(linux)
#include <mntent.h>
#endif

#include <fx.h>
#include <fxkeys.h>
#include <FXPNGIcon.h>
#include <glib.h>

#include "xfedefs.h"
#include "icons.h"
#include "xfeutils.h"
#include "startupnotification.h"
#include "File.h"
#include "Transfer.h"
#include "DirList.h"
#include "Places.h"
#include "Properties.h"
#include "BrowseInputDialog.h"
#include "ArchInputDialog.h"
#include "XFileExplorer.h"
#include "MessageBox.h"
#include "DialogBox.h"
#include "DirPanel.h"
#include "TabButtons.h"
#include "ArchiveDirectory.h"

// Frees cascaded context-menu panes after the pane that holds their cascade has been
// destroyed. A cascade's destructor clears its popup reference, so freeing the cascaded pane
// first would leave the still-live cascade pointing at freed memory (M-053).
class MenuPaneReaper
{
    std::vector<FXMenuPane*> panes;

public:
    MenuPaneReaper() = default;
    MenuPaneReaper(const MenuPaneReaper&) = delete;
    MenuPaneReaper& operator=(const MenuPaneReaper&) = delete;

    ~MenuPaneReaper()
    {
        for (FXMenuPane* pane : panes)
        {
            delete pane;
        }
    }

    void own(FXMenuPane* pane)
    {
        panes.push_back(pane);
    }
};

static FXbool confirmRemoveMissingBookmark(FXWindow* owner, const FXString& name, const FXString& path)
{
    DialogBox dialog(owner, _("Path not found"), DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE);
    FXVerticalFrame* contents = new FXVerticalFrame(&dialog, LAYOUT_FILL_X | LAYOUT_FILL_Y);
    FXString message;
    message.format(_("Path not found:\n%s\n\nRemove bookmark '%s'?"), path.text(), name.text());
    FXText* messageText = new FXText(contents, NULL, 0, TEXT_READONLY | TEXT_WORDWRAP | LAYOUT_FILL_X);
    messageText->setVisibleColumns(60);
    messageText->setVisibleRows(7);
    messageText->setText(message);
    DialogButtonBox* buttons = new DialogButtonBox(&dialog, LAYOUT_SIDE_BOTTOM | LAYOUT_FILL_X);
    new FXButton(buttons, _("Remove Bookmark"), NULL, &dialog, DialogBox::ID_ACCEPT, BUTTON_NORMAL | LAYOUT_RIGHT);
    new FXButton(buttons, _("Cancel"), NULL, &dialog, DialogBox::ID_CANCEL, BUTTON_NORMAL | LAYOUT_RIGHT);
    xf_windowcolors(&dialog);
    return dialog.execute(PLACEMENT_OWNER) != 0;
}



// Refresh interval for the directory size (ms)
#define DIRSIZE_REFRESH_INTERVAL      1000

// Duration (in ms) before we can stop refreshing the file list
// Used for file operations on a large list of files
#define STOP_LIST_REFRESH_INTERVAL    5000

// Number of files before stopping the file list refresh
#define STOP_LIST_REFRESH_NBMAX       100

// Clipboard
extern FXString clipboard;
extern FXuint clipboard_type;

// Global variables
extern FXMainWindow* mainWindow;
extern FXString execpath;

extern FXString xdgdatahome;

static FXbool safeDiscoveredHost(const FXString& host)
{
    if (host.empty() || host.length() > 253 || host[0] == '-' || host == "." || host == "..")
    {
        return false;
    }
    for (FXint i = 0; i < host.length(); ++i)
    {
        const FXchar c = host[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '.' || c == '-' || c == '_' || c == ':'))
        {
            return false;
        }
    }
    return true;
}

static FXString networkSourcesText(FXString sources)
{
    sources.substitute("ws-discovery", "WS-Discovery");
    sources.substitute("gvfs", "GVFS");
    sources.substitute("mdns", "Zeroconf");
    sources.substitute("ssdp", "UPnP");
    sources.substitute("jellyfin", "Jellyfin/Emby");
    sources.substitute("saved", _("previously found"));
    sources.substitute(",", ", ");
    return sources;
}

static FXString networkServerTip(const FXString& key, const FXString& host, const FXString& group,
                                 const FXString& sources)
{
    FXString tip = FXString(_("Address: ")) + host;
    if (key != host && safeDiscoveredHost(key))
    {
        tip += " (" + key + ")";
    }
    if (!group.empty())
    {
        tip += "\n" + (group.contains(':') ? group.before(':') + ": " + group.after(':') : group);
    }
    return tip + "\n" + _("Found by: ") + networkSourcesText(sources);
}

static FXString networkServiceLabel(const FXString& kind)
{
    if (kind == "ftp") return _("FTP");
    if (kind == "sftp") return _("SFTP");
    if (kind == "media") return _("media server");
    if (kind == "printer") return _("printer");
    return _("router / access point");
}

// Sidebar heading order of advertised devices: media, file servers, printers, routers
static FXint networkServiceRank(const FXString& kind)
{
    if (kind == "media") return 0;
    if (kind == "ftp" || kind == "sftp") return 1;
    if (kind == "printer") return 2;
    return 3;
}

static FXString networkServiceHeading(const FXString& kind)
{
    switch (networkServiceRank(kind))
    {
    case 0: return _("Media servers");
    case 1: return _("File servers (FTP/SFTP)");
    case 2: return _("Printers");
    default: return _("Routers / access points");
    }
}

static FXIcon* networkServiceIcon(const FXString& kind)
{
    if (kind == "ftp" || kind == "sftp") return mininetdriveicon;
    if (kind == "media") return minifoldermusicicon;
    if (kind == "printer") return miniprinticon;
    return miniservericon;
}

static FXString networkServiceTip(const FXString& kind, const FXString& address, const FXString& url,
                                  const FXString& sources)
{
    FXString tip = FXString(_("Address: ")) + address;
    if (kind == "media")
        tip += FXString("\n") + _("Browse music, videos and pictures (read-only)");
    else if (kind == "printer" || kind == "router")
        tip += FXString("\n") + _("Opens the settings page: ") + url;
    else
        tip += FXString("\n") + _("Connects to ") + url;
    return tip + "\n" + _("Found by: ") + networkSourcesText(sources);
}

static FXbool safeServiceUrl(const FXString& kind, const FXString& url)
{
    for (FXint i = 0; i < url.length(); ++i)
    {
        if (static_cast<FXuchar>(url[i]) <= 0x20 || url[i] == 0x7f) return false;
    }
    if (kind == "ftp") return url.left(6) == "ftp://";
    if (kind == "sftp") return url.left(7) == "sftp://";
    if (kind == "media") return !RemoteDirectory::mediaRoot(url).empty();
    return comparecase(url.left(7), "http://") == 0 || comparecase(url.left(8), "https://") == 0;
}

#if defined(linux)
extern FXStringDict* fsdevices;
extern FXStringDict* mtdevices;
#endif


// Dirty hack to change the KEY_up and KEY_down behaviour
// These keys are no more associated with the mouse click action
#define SELECT_MASK    (TREELIST_SINGLESELECT | TREELIST_BROWSESELECT)
FXbool fromKeyPress = false;
long FXTreeList::onKeyPress(FXObject*, FXSelector, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    FXTreeItem* item = currentitem;
    FXTreeItem* succ;
    int page;

    flags &= ~FLAG_TIP;
    if (!isEnabled())
    {
        return 0;
    }
    if (target && target->tryHandle(this, FXSEL(SEL_KEYPRESS, message), ptr))
    {
        return 1;
    }
    if (item == NULL)
    {
        item = firstitem;
    }
    switch (event->code)
    {
    case KEY_Control_L:
    case KEY_Control_R:
    case KEY_Shift_L:
    case KEY_Shift_R:
    case KEY_Alt_L:
    case KEY_Alt_R:
        if (flags & FLAG_DODRAG)
        {
            handle(this, FXSEL(SEL_DRAGGED, 0), ptr);
        }
        return 1;

    case KEY_Page_Up:
    case KEY_KP_Page_Up:
        for (succ = item, page = verticalScrollBar()->getPage(); succ && 0 < page; )
        {
            item = succ;
            page -= succ->getHeight(this);
            if (succ->prev)
            {
                succ = succ->prev;
                while (succ->last && ((options & TREELIST_AUTOSELECT) || succ->isExpanded()))
                {
                    succ = succ->last;
                }
            }
            else if (succ->parent)
            {
                succ = succ->parent;
            }
        }
        goto hop;

    case KEY_Page_Down:
    case KEY_KP_Page_Down:
        for (succ = item, page = verticalScrollBar()->getPage(); succ && 0 < page; )
        {
            item = succ;
            page -= succ->getHeight(this);
            if (succ->first && ((options & TREELIST_AUTOSELECT) || succ->isExpanded()))
            {
                succ = succ->first;
            }
            else
            {
                while (!succ->next && succ->parent)
                {
                    succ = succ->parent;
                }
                succ = succ->next;
            }
        }
        goto hop;

    case KEY_Up:                      // Move up
    case KEY_KP_Up:
        if (item)
        {
            if (item->prev)
            {
                item = item->prev;
                while (item->last && ((options & TREELIST_AUTOSELECT) || item->isExpanded()))
                {
                    item = item->last;
                }
            }
            else if (item->parent)
            {
                item = item->parent;
            }
        }
        goto hop;

    case KEY_Down:                    // Move down
    case KEY_KP_Down:
        if (item)
        {
            if (item->first && ((options & TREELIST_AUTOSELECT) || item->isExpanded()))
            {
                item = item->first;
            }
            else
            {
                while (!item->next && item->parent)
                {
                    item = item->parent;
                }
                item = item->next;
            }
        }
        goto hop;

    case KEY_Right:                   // Move right/down and open subtree
    case KEY_KP_Right:
        if (item)
        {
            if (!(options & TREELIST_AUTOSELECT) && !item->isExpanded() && (item->hasItems() || item->getFirst()))
            {
                expandTree(item, true);
            }
            else if (item->first)
            {
                item = item->first;
            }
            else
            {
                while (!item->next && item->parent)
                {
                    item = item->parent;
                }
                item = item->next;
            }
        }
        goto hop;

    case KEY_Left:                    // Move left/up and close subtree
    case KEY_KP_Left:
        if (item)
        {
            if (!(options & TREELIST_AUTOSELECT) && item->isExpanded() && (item->hasItems() || item->getFirst()))
            {
                collapseTree(item, true);
            }
            else if (item->parent)
            {
                item = item->parent;
            }
            else if (item->prev)
            {
                item = item->prev;
            }
        }
        goto hop;

    case KEY_Home:                    // Move to first
    case KEY_KP_Home:
        item = firstitem;
        goto hop;

    case KEY_End:                     // Move to last
    case KEY_KP_End:
        item = lastitem;
        while (item)
        {
            if (item->last && ((options & TREELIST_AUTOSELECT) || item->isExpanded()))
            {
                item = item->last;
            }
            else if (item->next)
            {
                item = item->next;
            }
            else
            {
                break;
            }
        }
hop:
        lookup = FXString::null;
        if (item)
        {
            setCurrentItem(item, true);
            makeItemVisible(item);
            if ((options & SELECT_MASK) == TREELIST_EXTENDEDSELECT)
            {
                if (item->isEnabled())
                {
                    if (event->state & SHIFTMASK)
                    {
                        if (anchoritem)
                        {
                            selectItem(anchoritem, true);
                            extendSelection(item, true);
                        }
                        else
                        {
                            selectItem(item, true);
                            setAnchorItem(item);
                        }
                    }
                    else if (!(event->state & CONTROLMASK))
                    {
                        killSelection(true);
                        selectItem(item, true);
                        setAnchorItem(item);
                    }
                }
            }
        }

        // !!!! Hack to change the KEY_up and KEY_down behaviour !!!
        fromKeyPress = true;
        // !!!! End of hack !!!
        handle(this, FXSEL(SEL_CLICKED, 0), (void*)currentitem);

        if (currentitem && currentitem->isEnabled())
        {
            handle(this, FXSEL(SEL_COMMAND, 0), (void*)currentitem);
        }
        fromKeyPress = false;
        return 1;

    case KEY_space:
    case KEY_KP_Space:
        lookup = FXString::null;
        if (item && item->isEnabled())
        {
            switch (options & SELECT_MASK)
            {
            case TREELIST_EXTENDEDSELECT:
                if (event->state & SHIFTMASK)
                {
                    if (anchoritem)
                    {
                        selectItem(anchoritem, true);
                        extendSelection(item, true);
                    }
                    else
                    {
                        selectItem(item, true);
                    }
                }
                else if (event->state & CONTROLMASK)
                {
                    toggleItem(item, true);
                }
                else
                {
                    killSelection(true);
                    selectItem(item, true);
                }
                break;

            case TREELIST_MULTIPLESELECT:
            case TREELIST_SINGLESELECT:
                toggleItem(item, true);
                break;
            }
            setAnchorItem(item);
        }
        handle(this, FXSEL(SEL_CLICKED, 0), (void*)currentitem);
        if (currentitem && currentitem->isEnabled())
        {
            handle(this, FXSEL(SEL_COMMAND, 0), (void*)currentitem);
        }
        return 1;

    case KEY_Return:
    case KEY_KP_Enter:
        lookup = FXString::null;
        handle(this, FXSEL(SEL_DOUBLECLICKED, 0), (void*)currentitem);
        if (currentitem && currentitem->isEnabled())
        {
            handle(this, FXSEL(SEL_COMMAND, 0), (void*)currentitem);
        }
        return 1;

    default:
        if ((FXuchar)event->text[0] < ' ')
        {
            return 0;
        }
        if (event->state & (CONTROLMASK | ALTMASK))
        {
            return 0;
        }
        if (!Ascii::isPrint(event->text[0]))
        {
            return 0;
        }
        lookup.append(event->text);
        getApp()->addTimeout(this, ID_LOOKUPTIMER, getApp()->getTypingSpeed());
        item = findItem(lookup, currentitem, SEARCH_FORWARD | SEARCH_WRAP | SEARCH_PREFIX);
        if (item)
        {
            setCurrentItem(item, true);
            makeItemVisible(item);
            if ((options & SELECT_MASK) == TREELIST_EXTENDEDSELECT)
            {
                if (item->isEnabled())
                {
                    killSelection(true);
                    selectItem(item, true);
                }
            }
            setAnchorItem(item);
        }
        handle(this, FXSEL(SEL_CLICKED, 0), (void*)currentitem);
        if (currentitem && currentitem->isEnabled())
        {
            handle(this, FXSEL(SEL_COMMAND, 0), (void*)currentitem);
        }
        return 1;
    }
    return 0;
}


// Map
FXDEFMAP(DirPanel) DirPanelMap[] =
{
    FXMAPFUNC(SEL_CLIPBOARD_LOST, 0, DirPanel::onClipboardLost),
    FXMAPFUNC(SEL_CLIPBOARD_GAINED, 0, DirPanel::onClipboardGained),
    FXMAPFUNC(SEL_CLIPBOARD_REQUEST, 0, DirPanel::onClipboardRequest),
    FXMAPFUNC(SEL_TIMEOUT, DirPanel::ID_STOP_LIST_REFRESH_TIMER, DirPanel::onCmdStopListRefreshTimer),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_EXPANDTREE, DirPanel::onExpandTree),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_COLLAPSETREE, DirPanel::onCollapseTree),
    FXMAPFUNCS(SEL_COMMAND, DirPanel::ID_TOGGLE_PLACES, DirPanel::ID_TOGGLE_NETWORK,
               DirPanel::onCmdToggleSection),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_REFRESH_NETWORK, DirPanel::onCmdRefreshNetwork),
    FXMAPFUNC(SEL_IO_READ, DirPanel::ID_NETWORK_READ, DirPanel::onReadNetwork),
    FXMAPFUNC(SEL_TIMEOUT, DirPanel::ID_NETWORK_TIMEOUT, DirPanel::onNetworkTimeout),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_CLOSE_PREVIEW, DirPanel::onCmdClosePreview),
    FXMAPFUNC(SEL_CONFIGURE, DirPanel::ID_PREVIEW_LAYOUT, DirPanel::onCmdPreviewLayout),
    FXMAPFUNC(SEL_CLICKED, DirPanel::ID_SIDEBAR, DirPanel::onSidebarActivate),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_SIDEBAR, DirPanel::onSidebarActivate),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_SIDEBAR_DEVICE_ACTION, DirPanel::onSidebarDeviceAction),
    FXMAPFUNC(SEL_DOUBLECLICKED, DirPanel::ID_SIDEBAR, DirPanel::onSidebarActivate),
    FXMAPFUNC(SEL_EXPANDED, DirPanel::ID_SIDEBAR, DirPanel::onSidebarExpand),
    FXMAPFUNC(SEL_COLLAPSED, DirPanel::ID_SIDEBAR, DirPanel::onSidebarExpand),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, DirPanel::ID_SIDEBAR, DirPanel::onSidebarPopup),
    FXMAPFUNC(SEL_FOCUSIN, DirPanel::ID_SIDEBAR, DirPanel::onCmdFocus),
    FXMAPFUNC(SEL_TIMEOUT, DirPanel::ID_SIDEBAR_REFRESH, DirPanel::onSidebarRefresh),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_SIDEBAR_OPEN_TAB, DirPanel::onSidebarAction),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_SIDEBAR_PROPERTIES, DirPanel::onSidebarAction),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_SIDEBAR_OPEN_GROUP, DirPanel::onSidebarTabGroup),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_SIDEBAR_OPEN_SERVICE, DirPanel::onCmdSidebarService),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_SIDEBAR_PRINTER_SETTINGS, DirPanel::onCmdSidebarService),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_SIDEBAR_RENAME_GROUP, DirPanel::onSidebarTabGroup),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_SIDEBAR_REMOVE_GROUP, DirPanel::onSidebarTabGroup),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_PROPERTIES, DirPanel::onCmdProperties),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_ARCHIVE, DirPanel::onCmdAddToArch),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, DirPanel::ID_FILELIST, DirPanel::onCmdPopupMenuDirList),
    FXMAPFUNC(SEL_CLICKED, DirPanel::ID_FILELIST, DirPanel::onCmdDirectory),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, DirPanel::ID_PLACES, DirPanel::onCmdPopupMenuPlaces),
    FXMAPFUNC(SEL_CLICKED, DirPanel::ID_PLACES, DirPanel::onCmdGotoPlace),
    FXMAPFUNC(SEL_FOCUSIN, DirPanel::ID_PLACES, DirPanel::onCmdFocus),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_OPEN_PLACE_NEW_TAB, DirPanel::onCmdOpenPlaceNewTab),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_OPEN_PLACE_NEW_WINDOW, DirPanel::onCmdOpenPlaceNewWindow),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_PLACE_PROPERTIES, DirPanel::onCmdPlaceProperties),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_PLACES, DirPanel::onUpdPlaces),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, DirPanel::ID_MOUNTS, DirPanel::onCmdPopupMenuMounts),
    FXMAPFUNC(SEL_CLICKED, DirPanel::ID_MOUNTS, DirPanel::onCmdGotoMount),
    FXMAPFUNC(SEL_FOCUSIN, DirPanel::ID_MOUNTS, DirPanel::onCmdFocus),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_OPEN_MOUNT_NEW_TAB, DirPanel::onCmdOpenMountNewTab),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_OPEN_MOUNT_NEW_WINDOW, DirPanel::onCmdOpenMountNewWindow),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_MOUNT_PROPERTIES, DirPanel::onCmdMountProperties),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_MOUNTS, DirPanel::onUpdMounts),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, DirPanel::ID_BOOKMARKS, DirPanel::onCmdPopupMenuBookmarks),
    FXMAPFUNC(SEL_CLICKED, DirPanel::ID_BOOKMARKS, DirPanel::onCmdGotoBookmark),
    FXMAPFUNC(SEL_FOCUSIN, DirPanel::ID_BOOKMARKS, DirPanel::onCmdFocus),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_ADD_BOOKMARK, DirPanel::onCmdAddBookmark),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_OPEN_BOOKMARK_NEW_TAB, DirPanel::onCmdOpenBookmarkNewTab),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_OPEN_BOOKMARK_NEW_WINDOW, DirPanel::onCmdOpenBookmarkNewWindow),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_BOOKMARK_PROPERTIES, DirPanel::onCmdBookmarkProperties),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_MODIFY_BOOKMARK, DirPanel::onCmdModifyBookmark),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_REMOVE_BOOKMARK, DirPanel::onCmdRemoveBookmark),
    FXMAPFUNCS(SEL_COMMAND, DirPanel::ID_TREE_ICON_SIZE_16, DirPanel::ID_TREE_ICON_SIZE_32,
               DirPanel::onCmdTreeIconSize),
    FXMAPFUNCS(SEL_UPDATE, DirPanel::ID_TREE_ICON_SIZE_16, DirPanel::ID_TREE_ICON_SIZE_32,
               DirPanel::onUpdTreeIconSize),
    FXMAPFUNCS(SEL_COMMAND, DirPanel::ID_TREE_ZOOM_OUT, DirPanel::ID_TREE_ZOOM_IN, DirPanel::onCmdTreeZoom),
    FXMAPFUNCS(SEL_UPDATE, DirPanel::ID_TREE_ZOOM_OUT, DirPanel::ID_TREE_ZOOM_IN, DirPanel::onUpdTreeZoom),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_MOVEUP_BOOKMARK, DirPanel::onCmdMoveUpBookmark),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_MOVEDOWN_BOOKMARK, DirPanel::onCmdMoveDownBookmark),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_MOVEUP_BOOKMARK, DirPanel::onUpdMoveUpBookmark),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_MOVEDOWN_BOOKMARK, DirPanel::onUpdMoveDownBookmark),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_BOOKMARKS, DirPanel::onUpdBookmarks),
    FXMAPFUNC(SEL_EXPANDED, DirPanel::ID_FILELIST, DirPanel::onExpand),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_COPY_CLIPBOARD, DirPanel::onCmdCopyCut),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_COPYNAME_CLIPBOARD, DirPanel::onCmdCopyName),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_CUT_CLIPBOARD, DirPanel::onCmdCopyCut),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_ADDCOPY_CLIPBOARD, DirPanel::onCmdCopyCut),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_ADDCUT_CLIPBOARD, DirPanel::onCmdCopyCut),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_PASTE_CLIPBOARD, DirPanel::onCmdPaste),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_DIR_COPY, DirPanel::onCmdDirMan),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_DIR_CUT, DirPanel::onCmdDirMan),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_DIR_COPYTO, DirPanel::onCmdDirMan),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_DIR_MOVETO, DirPanel::onCmdDirMan),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_DIR_RENAME, DirPanel::onCmdDirMan),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_DIR_SYMLINK, DirPanel::onCmdDirMan),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_DIR_DELETE, DirPanel::onCmdDirDelete),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_DIR_TRASH, DirPanel::onCmdDirTrash),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_DIR_RESTORE, DirPanel::onCmdDirRestore),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_NEW_DIR, DirPanel::onCmdNewDir),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_XTERM, DirPanel::onCmdXTerm),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_TOGGLE_HIDDEN, DirPanel::onCmdToggleHidden),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_TOGGLE_PANEL, DirPanel::onCmdTogglePanel),
    FXMAPFUNC(SEL_TIMEOUT, DirPanel::ID_DIRSIZE_REFRESH, DirPanel::onCmdDirsizeRefresh),
    FXMAPFUNC(SEL_FOCUSIN, DirPanel::ID_FILELIST, DirPanel::onCmdFocus),
#if defined(linux)
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_MOUNT, DirPanel::onCmdMount),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_UMOUNT, DirPanel::onCmdMount),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_MOUNT, DirPanel::onUpdMount),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_UMOUNT, DirPanel::onUpdUnmount),
    FXMAPFUNC(SEL_COMMAND, DirPanel::ID_EJECT, DirPanel::onCmdEject),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_EJECT, DirPanel::onUpdEject),
#endif
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_PASTE_CLIPBOARD, DirPanel::onUpdPaste),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_TOGGLE_HIDDEN, DirPanel::onUpdToggleHidden),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_TOGGLE_PANEL, DirPanel::onUpdTogglePanel),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_CUT_CLIPBOARD, DirPanel::onUpdMenu),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_ARCHIVE, DirPanel::onUpdMenu),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_DIR_MOVETO, DirPanel::onUpdMenu),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_DIR_RENAME, DirPanel::onUpdMenu),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_DIR_TRASH, DirPanel::onUpdDirTrash),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_DIR_RESTORE, DirPanel::onUpdDirRestore),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_DIR_DELETE, DirPanel::onUpdDirDelete),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_NEW_DIR, DirPanel::onUpdMenu),
    FXMAPFUNC(SEL_UPDATE, DirPanel::ID_TITLE, DirPanel::onUpdTitle),
    FXMAPFUNC(SEL_UPDATE, 0, DirPanel::onUpdDirsizeRefresh),
};

// Object implementation
FXIMPLEMENT(DirPanel, FXVerticalFrame, DirPanelMap, ARRAYNUMBER(DirPanelMap))

void DirPanel::createPlaces(FXWindow* owner, FXComposite* parent, FXColor back, FXColor fore, FXuint opts)
{
    placesViewFrame = new SidebarFrame(parent);
    sidebar = new SidebarTree(placesViewFrame, this, ID_SIDEBAR, opts);
    sidebar->deviceActionSelector = ID_SIDEBAR_DEVICE_ACTION;
    sidebar->setBackColor(back);
    sidebar->setTextColor(fore);
    sidebar->setSortFunc(FXTreeList::ascendingCase);
    placesViewFrame->tree = sidebar;

    // Reuse the existing bookmark persistence and device polling, not their list widgets.
    FXVerticalFrame* models = new FXVerticalFrame(placesViewFrame);
    models->hide();
    placeslist = new PlacesList(owner, models, this, ID_PLACES, back, fore);
    mountslist = new MountsList(owner, models, this, ID_MOUNTS, back, fore);
    bookmarkslist = new BookmarksList(owner, models, this, ID_BOOKMARKS, back, fore);
    sidebar->bookmarks = bookmarkslist;
    networkStatus = new FXLabel(models, _("Click Refresh to search for computers sharing files."));
    networkRefresh = new FXButton(models, _("Refresh"), NULL, this, ID_REFRESH_NETWORK);
    // Restoring an expanded Network root does not notify, so no search starts at startup.
    const char* titles[] = {_("Places"), _("Bookmarks"), _("Devices"), _("Network")};
    const char* keys[] = {"places", "bookmarks", "mounts", "network"};
    for (FXint i = 0; i < 4; ++i)
    {
        SidebarItem* root = new SidebarItem(titles[i], minifoldericon, SidebarItem::GROUP, "", keys[i]);
        root->loaded = true;
        root->setHasItems(true);
        sidebarRoots[i] = root;
        sidebar->appendItem(NULL, root);
        FXString setting = FXString(keys[i]) + "_collapsed";
        if (!getApp()->reg().readUnsignedEntry("SIDEBAR", setting.text(), 0))
        {
            sidebar->expandTree(root);
        }
    }
    syncSidebar();

    // Names of computers found earlier, for tabs restored before a new search
    FXStringDict* names = getApp()->reg().find("NETWORK NAMES");
    if (names)
    {
        for (FXint i = names->first(); i < names->size(); i = names->next(i))
        {
            RemoteDirectory::setHostName(names->key(i), names->data(i));
        }
    }
    // Media servers found earlier ("host:port = location<TAB>name"), for restored dlna:// tabs
    FXStringDict* media = getApp()->reg().find("NETWORK MEDIA");
    if (media)
    {
        for (FXint i = media->first(); i < media->size(); i = media->next(i))
        {
            const FXString value = media->data(i);
            RemoteDirectory::addMediaServer(value.before('\t'), value.after('\t'));
        }
    }
}

// Names of the tab groups saved from the Bookmarks menu ("groupN = name;id" in [TAB GROUPS])
std::vector<FXString> DirPanel::tabGroupNames()
{
    std::vector<FXString> names;
    for (int n = 0; ; n++)
    {
        const char* data = getApp()->reg().readStringEntry("TAB GROUPS", ("group" + FXStringVal(n)).text(), NULL);
        if (!data)
        {
            break;
        }
        names.push_back(FXString(data).rbefore(';'));
    }
    return names;
}

void DirPanel::syncSidebar()
{
    if (sidebarPopupOpen)
    {
        return;
    }
    FXList* sources[] = {placeslist, bookmarkslist, mountslist};
    for (FXint group = 0; group < 4; ++group)
    {
        if (!sidebarRoots[group])
        {
            continue;
        }
        FXString signature;
        if (group == 3)
        {
            signature = networkStatus->getText() + "\n" + networkRefresh->getText();
            for (const FXString& iface : networkInterfaces)
            {
                signature += "\ninterface\t" + iface;
            }
            for (const NetworkServer& server : networkServers)
            {
                signature += "\n" + server.key + "\t" + server.host + "\t" + server.name + "\t" +
                             server.group + "\t" + server.sources + (server.local ? "\t1" : "\t0") +
                             (server.stale ? "\tstale" : "");
            }
            for (const NetworkService& service : networkServices)
            {
                signature += "\nservice\t" + service.kind + "\t" + service.key + "\t" + service.address + "\t" +
                             service.name + "\t" + service.url + "\t" + service.sources +
                             (service.stale ? "\tstale" : "");
            }
        }
        else if (group == 2)
        {
            signature = mountslist->getUsbStatus() + "\n" +
                        (mountslist->hasPortableDevices() ? "portable-device-found" : "no-portable-device");
        }
        for (FXint i = 0; group < 3 && i < sources[group]->getNumItems(); ++i)
        {
            FXString name = sources[group]->getItemText(i);
            FXString path = group == 0 ? placeslist->getItemPathname(name) :
                            group == 1 ? bookmarkslist->getItemPathname(name) :
                            group == 2 ? mountslist->getItemPathname(name) : name;
            signature += "\n" + name + "\t" + path;
            if (group == 2) signature += mountslist->disconnected(path) ? "\tdisconnected" : "\tmounted";
            if (group == 1)
            {
                signature += "\t" + bookmarkslist->getItemIconPathname(name);
                signature += ArchiveDirectory::exists(path) ? "\tavailable" : "\tmissing";
            }
        }
        if (group == 1)
        {
            for (const FXString& name : tabGroupNames())
            {
                signature += "\ngroup\t" + name;
            }
        }
        if (signature == sidebarSignatures[group])
        {
            continue;
        }
        sidebarSignatures[group] = signature;
        highlightStale = true;
        SidebarItem* root = sidebarRoots[group];
        std::vector<FXString> removedMounts;
        if (group == 2)
        {
            for (FXTreeItem* child = root->getFirst(); child; child = child->getNext())
            {
                FXString oldPath = static_cast<SidebarItem*>(child)->path;
                if (xf_gvfsmount(oldPath).empty() ||
                    static_cast<SidebarItem*>(child)->deviceAction == SidebarItem::MOUNT_DEVICE) continue;
                FXbool present = false;
                for (FXint i = 0; i < mountslist->getNumItems(); ++i)
                    if (mountslist->getItemPathname(mountslist->getItemText(i)) == oldPath &&
                        !mountslist->disconnected(oldPath)) present = true;
                if (!present) removedMounts.push_back(oldPath);
            }
        }
        if (sidebarContext && sidebarContext != root)
        {
            for (FXTreeItem* ancestor = sidebarContext->getParent(); ancestor; ancestor = ancestor->getParent())
            {
                if (ancestor == root)
                {
                    sidebarContext = NULL;
                    break;
                }
            }
        }
        // The rows below are about to be replaced, and with them the custom icons a bookmark
        // owns, so the scaled copies cached for those source icons go with them (M-190).
        SidebarTree::clearIconCache();
        while (root->getFirst())
        {
            SidebarItem* removed = static_cast<SidebarItem*>(root->getFirst());
            sidebar->onCollapseItem(NULL, 0, removed);
            sidebar->removeItem(root->getFirst());
        }
        if (group == 3)
        {
            sidebar->appendItem(root, new SidebarItem(networkRefresh->getText(), minireloadicon,
                                                      SidebarItem::REFRESH));
            SidebarItem* notice = new SidebarItem(networkStatus->getText(), NULL, SidebarItem::NOTICE);
            if (!networkInterfaces.empty())
            {
                FXString searched;
                for (const FXString& iface : networkInterfaces)
                {
                    searched += (searched.empty() ? "" : ", ") + iface;
                }
                notice->tip = FXString(_("Searched: ")) + searched + "\n" +
                              _("Searches again automatically when the network connection changes.");
            }
            sidebar->appendItem(root, notice);
            const FXString staleTip = FXString("\n") + _("Not found by the latest search; it may be offline.");
            // Headings only when other devices are listed; a computers-only list looks as before
            if (!networkServices.empty() && !networkServers.empty())
            {
                sidebar->appendItem(root, new SidebarItem(_("Computers sharing files"), NULL, SidebarItem::NOTICE));
            }
            for (const NetworkServer& server : networkServers)
            {
                FXString label = server.local ? server.name + _(" (this computer)") : server.name;
                SidebarItem* item = new SidebarItem(label, miniservericon, SidebarItem::SERVER,
                                                    server.host, server.key);
                item->tip = networkServerTip(server.key, server.host, server.group, server.sources);
                if (server.stale)
                {
                    item->muted = true;
                    item->tip += staleTip;
                }
                item->setHasItems(false);
                sidebar->appendItem(root, item);
            }
            FXint heading = -1;
            for (const NetworkService& service : networkServices)
            {
                if (networkServiceRank(service.kind) != heading)
                {
                    heading = networkServiceRank(service.kind);
                    sidebar->appendItem(root, new SidebarItem(networkServiceHeading(service.kind), NULL,
                                                              SidebarItem::NOTICE));
                }
                SidebarItem* item = new SidebarItem(service.name + " (" + networkServiceLabel(service.kind) + ")",
                                                    networkServiceIcon(service.kind), SidebarItem::SERVICE,
                                                    service.url, service.kind);
                item->tip = networkServiceTip(service.kind, service.address, service.url, service.sources);
                if (service.stale)
                {
                    item->muted = true;
                    item->tip += staleTip;
                }
                item->setHasItems(false);
                sidebar->appendItem(root, item);
            }
            continue;
        }
        for (FXint i = 0; i < sources[group]->getNumItems(); ++i)
        {
            FXString name = sources[group]->getItemText(i);
            FXString path = group == 0 ? placeslist->getItemPathname(name) :
                            group == 1 ? bookmarkslist->getItemPathname(name) :
                                         mountslist->getItemPathname(name);
            SidebarItem::Kind kind = group == 0 ? SidebarItem::PLACE :
                                     group == 1 ? SidebarItem::BOOKMARK : SidebarItem::DEVICE;
            FXIcon* icon = group == 0 ? placeslist->getItemIcon(i) :
                           group == 1 ? minibookmarkicon : mountslist->getItemIcon(i);
            SidebarItem* item = new SidebarItem(name, icon, kind, path, name);
#if defined(linux)
            if (kind == SidebarItem::DEVICE && !xf_protectedmount(path))
            {
                FXString device = path.left(5) == "/dev/" ? path : xf_mountsource(path);
                item->deviceAction = path.left(5) == "/dev/" || mountslist->disconnected(path) ?
                                     SidebarItem::MOUNT_DEVICE : SidebarItem::UNMOUNT_DEVICE;
                item->canEject = xf_hotplugdevice(device) ||
                                (!xf_gvfsmounturi(path).empty() &&
                                 FXPath::name(path).before(':') != "mtp" &&
                                 FXPath::name(path).before(':') != "afc");
                if (item->deviceAction == SidebarItem::MOUNT_DEVICE)
                    item->setText(name + _(" (unmounted)"));
            }
#endif
            if (group == 1)
            {
                item->muted = !ArchiveDirectory::exists(path);
                if (item->muted) item->tip = _("Path not found: ") + path;
                FXString iconpath = bookmarkslist->getItemIconPathname(name);
                if (!iconpath.empty() && FXStat::isFile(iconpath))
                {
                    FXdouble scale = FXMAX(1.0, getApp()->reg().readUnsignedEntry("SETTINGS", "screenres", 100) / 100.0);
                    FXIcon* custom = xf_loadiconfile(getApp(), FXPath::directory(iconpath),
                                                     FXPath::name(iconpath), scale, sidebar->getBackColor());
                    if (custom)
                    {
                        custom->create();
                        item->setOpenIcon(custom, true);
                        item->setClosedIcon(custom);
                    }
                    else
                    {
                        appLog(APP_LOG_ERRORS, "bookmark-icon-unavailable", iconpath);
                    }
                }
            }
            item->setHasItems(kind != SidebarItem::DEVICE ||
                              (path.left(5) != "/dev/" && !mountslist->disconnected(path)));
            sidebar->appendItem(root, item);
        }
        if (group == 2)
        {
            SidebarItem* notice = NULL;
            if (!mountslist->getUsbStatus().empty())
            {
                notice = new SidebarItem(_("Phone discovery issue (hover for details)"), NULL,
                                         SidebarItem::NOTICE);
                notice->tip = mountslist->getUsbStatus();
            }
            if (notice) sidebar->appendItem(root, notice);
        }
        if (group == 1)
        {
            std::vector<FXString> groups = tabGroupNames();
            for (FXuint i = 0; i < groups.size(); ++i)
            {
                SidebarItem* item = new SidebarItem(groups[i] + " " + _("(group)"), mininewtabicon,
                                                    SidebarItem::TABGROUP, "", FXStringVal(i));
                item->tip = _("Open all tabs of this group");
                item->setHasItems(false);
                sidebar->appendItem(root, item);
            }
        }
        for (FXString& mountpoint : removedMounts)
            mainWindow->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_NETWORK_UNMOUNTED), &mountpoint);
    }
}

// Highlight the sidebar entry for the active tab's folder: an exact match, else the
// deepest visible entry containing it (a Network host for its smb:// locations)
void DirPanel::highlightLocation()
{
    FilePanel* panel = static_cast<XFileExplorer*>(mainWindow)->getCurrentPanel();
    if (!sidebar || !panel || sidebarPopupOpen || sidebar->grabbed())
    {
        return;
    }
    FXString path = panel->getDirectory();
    while (path.length() > 1 && path[path.length() - 1] == '/')
    {
        path.trunc(path.length() - 1);
    }
    if (path == highlightedPath && !highlightStale)
    {
        return;
    }
    auto scoreOf = [&path](SidebarItem* item) -> FXint
    {
        FXString location = item->path;
        if (item->kind == SidebarItem::SERVER)
        {
            FXString prefix = "smb://" + location;
            if (!location.empty() && comparecase(path.left(prefix.length()), prefix) == 0 &&
                (path.length() == prefix.length() || path[prefix.length()] == '/'))
            {
                return 2 * prefix.length() + (path.length() == prefix.length());
            }
            return 0;
        }
        if (item->kind == SidebarItem::SERVICE)
        {
            const FXString root = item->key == "media" ? RemoteDirectory::mediaRoot(location) : FXString::null;
            if (!root.empty() && comparecase(path.left(root.length()), root) == 0 &&
                (path.length() == root.length() || path[root.length()] == '/'))
            {
                return 2 * root.length() + (path.length() == root.length());
            }
            return 0;
        }
        if (item->kind == SidebarItem::GROUP || item->kind == SidebarItem::TABGROUP || location.empty() ||
            path[0] != '/')
        {
            return 0;
        }
        while (location.length() > 1 && location[location.length() - 1] == '/')
        {
            location.trunc(location.length() - 1);
        }
        if (path == location)
        {
            return 2 * location.length() + 1;
        }
        if (location == "/" || path.left(location.length() + 1) == location + "/")
        {
            return 2 * location.length();
        }
        return 0;
    };

    // An entry the user picked keeps the highlight over an equally good one
    SidebarItem* best = static_cast<SidebarItem*>(sidebar->getCurrentItem());
    FXint bestScore = (best && best->isSelected()) ? scoreOf(best) : 0;

    // Visible entries in display order, so ties keep the earlier one (Places before Bookmarks)
    for (FXTreeItem* node = sidebar->getFirstItem(); node; )
    {
        SidebarItem* item = static_cast<SidebarItem*>(node);
        if (node->isExpanded() && node->getFirst())
        {
            node = node->getFirst();
        }
        else
        {
            while (node && !node->getNext())
            {
                node = node->getParent();
            }
            node = node ? node->getNext() : NULL;
        }
        FXint score = scoreOf(item);
        if (score > bestScore)
        {
            best = item;
            bestScore = score;
        }
    }
    if (bestScore == 0)
    {
        best = NULL;
    }
    highlightedPath = path;
    highlightStale = false;
    if (best && best->isSelected() && sidebar->getCurrentItem() == best)
    {
        return;
    }
    sidebar->killSelection();
    if (best)
    {
        sidebar->selectItem(best);
        sidebar->setCurrentItem(best);
        sidebar->makeItemVisible(best);
    }
}

long DirPanel::onSidebarRefresh(FXObject*, FXSelector, void*)
{
    // Every 2 seconds: notice a new or changed network connection
    if (++networkWatchTicks % 8 == 0)
    {
        noteNetworkInterfaces(networkInterfaceSource());
    }
    syncSidebar();
    highlightLocation();
    getApp()->addTimeout(this, ID_SIDEBAR_REFRESH, 250);
    return 1;
}

long DirPanel::onSidebarExpand(FXObject*, FXSelector sel, void* ptr)
{
    SidebarItem* item = static_cast<SidebarItem*>(ptr);
    if (FXSELTYPE(sel) == SEL_EXPANDED)
    {
        sidebar->onExpandItem(NULL, sel, ptr);
    }
    else if (FXSELTYPE(sel) == SEL_COLLAPSED)
    {
        sidebar->onCollapseItem(NULL, sel, ptr);
    }
    highlightStale = true;
    if (item && item->kind == SidebarItem::GROUP)
    {
        FXString setting = item->key + "_collapsed";
        getApp()->reg().writeUnsignedEntry("SIDEBAR", setting.text(), FXSELTYPE(sel) == SEL_COLLAPSED);
    }
    if (item && item == sidebarRoots[3] && FXSELTYPE(sel) == SEL_EXPANDED)
    {
        startNetworkDiscovery();
        syncSidebar();
    }
    return 1;
}

long DirPanel::onSidebarDeviceAction(FXObject*, FXSelector, void* ptr)
{
#if defined(linux)
    SidebarDeviceRequest* request = static_cast<SidebarDeviceRequest*>(ptr);
    SidebarItem* item = request ? request->item : NULL;
    if (!item || item->kind != SidebarItem::DEVICE) return 1;
    if (xf_protectedmount(item->path))
    {
        MessageBox::warning(this, BOX_OK, _("Unmount"), _("Root and Home cannot be unmounted."));
        return 1;
    }
    const FXbool popupWasOpen = sidebarPopupOpen;
    sidebarPopupOpen = true;
    SidebarItem* previous = sidebarContext;
    sidebarContext = item;
    if (request->action == SidebarItem::EJECT_DEVICE)
        onCmdEject(NULL, 0, NULL);
    else
        onCmdMount(NULL, FXSEL(SEL_COMMAND, request->action == SidebarItem::MOUNT_DEVICE ? ID_MOUNT : ID_UMOUNT), NULL);
    sidebarContext = previous;
    if (mountslist) mountslist->invalidate();
    sidebarPopupOpen = popupWasOpen;
#endif
    return 1;
}

long DirPanel::onSidebarActivate(FXObject*, FXSelector sel, void* ptr)
{
    SidebarItem* item = static_cast<SidebarItem*>(ptr);
    if (!item || FXSELTYPE(sel) == SEL_CLICKED || fromKeyPress)
    {
        return 1;
    }
    if (FXSELTYPE(sel) == SEL_DOUBLECLICKED)
    {
        return 1;
    }
    if (item == sidebarRoots[3])
    {
        if (!item->isExpanded())
        {
            sidebar->expandTree(item, true);
        }
        else
        {
            startNetworkDiscovery();
            syncSidebar();
        }
    }
    else if (item->kind == SidebarItem::REFRESH)
    {
        onCmdRefreshNetwork(NULL, 0, NULL);
        syncSidebar();
    }
    else if (item->kind == SidebarItem::TABGROUP)
    {
        if (sidebar->grabbed()) sidebar->ungrab();
        getApp()->flush();
        static_cast<XFileExplorer*>(mainWindow)->openTabGroup(FXIntVal(item->key));
    }
    else if (item->kind == SidebarItem::SERVER)
    {
        XFileExplorer* window = static_cast<XFileExplorer*>(mainWindow);
        FXString host = item->path;
        if (sidebar->grabbed()) sidebar->ungrab();
        getApp()->flush();
        window->getCurrentPanel()->openServerShares(host);
    }
    else if (item->kind == SidebarItem::SERVICE)
    {
        const FXString kind = item->key, url = item->path;
        FXString name = item->getText();
        if (sidebar->grabbed()) sidebar->ungrab();
        getApp()->flush();
        if (name.rfind(" (") > 0) name.trunc(name.rfind(" ("));
        openNetworkService(kind, url, name);
    }
#if defined(linux)
    else if (item->kind == SidebarItem::DEVICE &&
             (item->path.left(5) == "/dev/" || mountslist->disconnected(item->path)))
    {
        if (sidebar->grabbed())
        {
            sidebar->ungrab();
        }
        getApp()->flush();
        openDevice(item->path);
    }
#endif
    else if (!item->path.empty())
    {
        if (sidebar->grabbed())
        {
            sidebar->ungrab();
        }
        getApp()->flush();
        if (item->kind == SidebarItem::BOOKMARK && !ArchiveDirectory::exists(item->path))
        {
            bookmarkslist->setCurrentItem(bookmarkslist->findItem(item->key));
            onCmdGotoBookmark(NULL, 0, NULL);
            syncSidebar();
            return 1;
        }
        static_cast<XFileExplorer*>(mainWindow)->getCurrentPanel()->navigatePane(item->path);
        if (item->kind == SidebarItem::BOOKMARK)
            bookmarkslist->restoreColumnSizing(item->key,
                static_cast<XFileExplorer*>(mainWindow)->getCurrentPanel()->getList());
    }
    return 1;
}

long DirPanel::onSidebarPopup(FXObject*, FXSelector, void* ptr)
{
    FXEvent* event = static_cast<FXEvent*>(ptr);
    sidebarContext = static_cast<SidebarItem*>(sidebar->getItemAt(event->win_x, event->win_y));
    if (!sidebarContext)
    {
        return 1;
    }
    sidebar->setCurrentItem(sidebarContext);
    if (sidebarContext->kind == SidebarItem::PLACE)
    {
        placeslist->setPlace(sidebarContext->key);
    }
    if (sidebarContext->kind == SidebarItem::BOOKMARK)
    {
        bookmarkslist->setBookmark(sidebarContext->key);
    }
    if (sidebarContext->kind == SidebarItem::DEVICE)
    {
        mountslist->setMount(sidebarContext->key);
    }
    MenuPaneReaper cascadedPanes;
    FXMenuPane menu(this);
    const FXbool unmountedDrive = sidebarContext->kind == SidebarItem::DEVICE &&
                                  (sidebarContext->path.left(5) == "/dev/" || mountslist->disconnected(sidebarContext->path));
    if (!sidebarContext->path.empty() && sidebarContext->kind != SidebarItem::SERVER &&
        sidebarContext->kind != SidebarItem::SERVICE && !unmountedDrive)
    {
        new FXMenuCommand(&menu, _("New &Tab"), mininewtabicon, this, ID_SIDEBAR_OPEN_TAB);
        if (sidebarContext->kind == SidebarItem::PLACE || sidebarContext->kind == SidebarItem::BOOKMARK ||
            sidebarContext->kind == SidebarItem::DEVICE)
        {
            FXSelector action = sidebarContext->kind == SidebarItem::PLACE ? ID_OPEN_PLACE_NEW_WINDOW :
                                sidebarContext->kind == SidebarItem::BOOKMARK ? ID_OPEN_BOOKMARK_NEW_WINDOW :
                                                                              ID_OPEN_MOUNT_NEW_WINDOW;
            new FXMenuCommand(&menu, _("New &Window"), minixfeicon, this, action);
        }
        new FXMenuCommand(&menu, _("&Properties"), miniattribicon, this, ID_SIDEBAR_PROPERTIES);
    }
    if ((sidebarContext->kind == SidebarItem::PLACE) && (sidebarContext->path == trashfileslocation))
    {
        new FXMenuSeparator(&menu);
        new FXMenuCommand(&menu, _("&Empty Trash"), minitrashfullicon, mainWindow, XFileExplorer::ID_EMPTY_TRASH);
    }
    if (sidebarContext->kind == SidebarItem::BOOKMARK)
    {
        new FXMenuCommand(&menu, _("&Modify..."), minibookmarkicon, this, ID_MODIFY_BOOKMARK);
        new FXMenuCommand(&menu, _("&Remove"), miniremovebookicon, this, ID_REMOVE_BOOKMARK);
        new FXMenuCommand(&menu, _("Move Up"), NULL, this, ID_MOVEUP_BOOKMARK);
        new FXMenuCommand(&menu, _("Move Down"), NULL, this, ID_MOVEDOWN_BOOKMARK);
    }
    if (sidebarContext->kind == SidebarItem::TABGROUP)
    {
        new FXMenuCommand(&menu, _("&Open Tab Group"), mininewtabicon, this, ID_SIDEBAR_OPEN_GROUP);
        new FXMenuCommand(&menu, _("Re&name..."), NULL, this, ID_SIDEBAR_RENAME_GROUP);
        new FXMenuCommand(&menu, _("&Remove"), miniremovebookicon, this, ID_SIDEBAR_REMOVE_GROUP);
    }
    if (sidebarContext == sidebarRoots[1] || sidebarContext->kind == SidebarItem::BOOKMARK ||
        sidebarContext->kind == SidebarItem::TABGROUP)
    {
        new FXMenuCommand(&menu, _("&Add Bookmark..."), miniaddbookicon, this, ID_ADD_BOOKMARK);
    }
#if defined(linux)
    if (sidebarContext->kind == SidebarItem::DEVICE)
    {
        new FXMenuCommand(&menu, _("M&ount"), minidevicemounticon, this, ID_MOUNT);
        new FXMenuCommand(&menu, _("&Unmount"), minideviceunmounticon, this, ID_UMOUNT);
        new FXMenuCommand(&menu, _("&Eject (Safely Remove)"), minideviceejecticon, this, ID_EJECT);
    }
#endif
    if (sidebarContext->kind == SidebarItem::SERVICE)
    {
        new FXMenuCommand(&menu, sidebarContext->key == "media" ? _("&Browse") :
                          sidebarContext->key == "ftp" || sidebarContext->key == "sftp" ? _("&Connect") :
                          _("Open &Settings Page"), NULL, this, ID_SIDEBAR_OPEN_SERVICE);
    }
    if (sidebarContext->kind == SidebarItem::SERVICE && sidebarContext->key == "printer")
    {
        new FXMenuCommand(&menu, _("&Printer Settings on This Computer"), miniprinticon, this,
                          ID_SIDEBAR_PRINTER_SETTINGS);
    }
    if (sidebarContext == sidebarRoots[3] || sidebarContext->kind == SidebarItem::SERVER ||
        sidebarContext->kind == SidebarItem::SERVICE || sidebarContext->kind == SidebarItem::REFRESH || sidebarContext->kind == SidebarItem::NOTICE)
    {
        new FXMenuCommand(&menu, networkRefresh->getText(), minireloadicon, this, ID_REFRESH_NETWORK);
    }
    cascadedPanes.own(appendTreeIconSizeMenu(&menu));
    xf_windowcolors(&menu);
    menu.create();
    sidebarPopupOpen = true;
    menu.popup(NULL, event->root_x, event->root_y);
    getApp()->runModalWhileShown(&menu);
    sidebarPopupOpen = false;
    sidebarContext = NULL;
    syncSidebar();
    return 1;
}

long DirPanel::onSidebarAction(FXObject*, FXSelector sel, void*)
{
    if (!sidebarContext || sidebarContext->path.empty())
    {
        return 1;
    }
    FXString path = sidebarContext->path;
    if (FXSELID(sel) == ID_SIDEBAR_OPEN_TAB)
    {
        static_cast<XFileExplorer*>(mainWindow)->getTabButtons()->addTab(path);
        if (sidebarContext->kind == SidebarItem::BOOKMARK)
            bookmarkslist->restoreColumnSizing(sidebarContext->key,
                static_cast<XFileExplorer*>(mainWindow)->getCurrentPanel()->getList());
    }
    else
    {
        PropertiesBox* dialog = new PropertiesBox(this, FXPath::name(path), FXPath::directory(path), true);
        dialog->create();
        dialog->show(PLACEMENT_OWNER);
    }
    return 1;
}

// Open, rename or remove the tab group under the sidebar context menu
long DirPanel::onSidebarTabGroup(FXObject*, FXSelector sel, void*)
{
    if (!sidebarContext || sidebarContext->kind != SidebarItem::TABGROUP)
    {
        return 1;
    }
    XFileExplorer* window = static_cast<XFileExplorer*>(mainWindow);
    int index = FXIntVal(sidebarContext->key);
    if (index < 0 || index >= window->getNumTabGroups())
    {
        return 1;
    }
    if (FXSELID(sel) == ID_SIDEBAR_OPEN_GROUP)
    {
        window->openTabGroup(index);
    }
    else if (FXSELID(sel) == ID_SIDEBAR_RENAME_GROUP)
    {
        window->renameTabGroup(index);
    }
    else if (BOX_CLICKED_OK == MessageBox::question(this, BOX_OK_CANCEL, _("Remove Tab Group"),
                                                    _("Remove tab group '%s' ?"),
                                                    window->getTabGroupName(index).text()))
    {
        window->removeTabGroup(index);
    }
    return 1;
}

// Construct Directory Panel
DirPanel::DirPanel(FXWindow* owner, FXComposite* p, FXColor listbackcolor, FXColor listforecolor, FXbool smoothscroll,
                   FXuint opts, int x, int y, int w, int h) :
    FXVerticalFrame(p, opts, x, y, w, h, 0, 0, 0, 0)
{
    setFrameStyle(FRAME_LINE);

    // Construct directory panel
    FXVerticalFrame* cont = new FXVerticalFrame(this, LAYOUT_FILL_Y | LAYOUT_FILL_X | FRAME_NONE, 0, 0, 0, 0, 0, 0, 0,
                                                -1);
    activebar = new FXFrame(cont, LAYOUT_FILL_X | LAYOUT_FIX_HEIGHT | FRAME_NONE, 0, 0, 0, 4);
    FXPacker* packer = new FXHorizontalFrame(cont, LAYOUT_LEFT | JUSTIFY_LEFT | LAYOUT_FILL_X | FRAME_NONE, 0, 0, 0, 0,
                                             0, 0, 1, 0);

    // The title row only duplicated the active-panel accent strip
    packer->hide();

    // Visually indicate if the panel is active
    activeicon = new FXButton(packer, "", minigreenbuttonicon, this, DirPanel::ID_FILELIST,
                              BUTTON_TOOLBAR | JUSTIFY_LEFT | LAYOUT_LEFT);

    // Panel title
    paneltitle = new TextLabel(packer, 0, this, ID_FILELIST, LAYOUT_FILL_X | LAYOUT_FILL_Y);
    paneltitle->setText(_("Folders"));
    paneltitle->setBackColor(getApp()->getBaseColor());

    // Options
    FXuint treeoptions = 0, placesoptions = 0;
    if (smoothscroll)
    {
        treeoptions = LAYOUT_FILL_X | LAYOUT_FILL_Y | TREELIST_BROWSESELECT | TREELIST_SHOWS_LINES |
                      TREELIST_SHOWS_BOXES | FRAME_NONE;
        placesoptions = LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_NONE;
    }
    else
    {
        treeoptions = LAYOUT_FILL_X | LAYOUT_FILL_Y | TREELIST_BROWSESELECT | TREELIST_SHOWS_LINES |
                      TREELIST_SHOWS_BOXES | SCROLLERS_DONT_TRACK;
        placesoptions = LAYOUT_FILL_X | LAYOUT_FILL_Y | SCROLLERS_DONT_TRACK | FRAME_NONE;
    }

    // Get panel view mode
    dirpanel_mode = getApp()->reg().readUnsignedEntry("OPTIONS", "dirpanel_mode", 0);
    previewFrame = new SidebarFrame(cont);
    FXVerticalFrame* body = new FXVerticalFrame(previewFrame, FRAME_NONE, 0, 0, 0, 0, 0, 0, 0, 0);
    previewFrame->content = body;

    // Places and tree mode
    if (dirpanel_mode == 0)
    {
        // Switcher
        tabbook = new FXTabBook(body, this, ID_FILELIST, LAYOUT_FILL_X | LAYOUT_FILL_Y | LAYOUT_RIGHT | FRAME_NONE, 0,
                                0, 0, 0, 0, 0, 0, 0);

        // First tab - Places hierarchy
        new DialogTabItem(tabbook, _("Places") + FXString("  "), miniplacesicon, TAB_TOP_NORMAL, 0, 0, 0, 0, 0, 0, 3, 5);
        createPlaces(owner, tabbook, listbackcolor, listforecolor, placesoptions);

        // Second tab - Directory list
        new DialogTabItem(tabbook, _("Tree") + FXString("  "), minitreeicon, TAB_TOP_NORMAL, 0, 0, 0, 0, 0, 0, 3, 5);
        FXVerticalFrame* frame = new FXVerticalFrame(tabbook, FRAME_NONE, 0, 0, 0, 0, 0, 0, 2, 0);
        dirlist = new DirList(owner, frame, this, ID_FILELIST, treeoptions);
        dirlist->setTextColor(listforecolor);
        dirlist->setBackColor(listbackcolor);

        // Add keyboard shortcuts to select first or second tab
        FXAccelTable* table = getShell()->getAccelTable();
        if (table)
        {
            FXString key;
            FXHotKey hotkey;

            key = getApp()->reg().readStringEntry("KEYBINDINGS", "dirpanel_first_tab", "Ctrl-F9");
            hotkey = xf_parseaccel(key);
            table->addAccel(hotkey, tabbook, FXSEL(SEL_COMMAND, FXTabBar::ID_OPEN_FIRST));

            key = getApp()->reg().readStringEntry("KEYBINDINGS", "dirpanel_second_tab", "Ctrl-F10");
            hotkey = xf_parseaccel(key);
            table->addAccel(hotkey, tabbook, FXSEL(SEL_COMMAND, FXTabBar::ID_OPEN_SECOND));
        }

        // Open preferred list at startup (0 => places, 1 => tree)
        FXbool dirpanel_list_startup = getApp()->reg().readUnsignedEntry("OPTIONS", "dirpanel_list_startup", 0);
        if (dirpanel_list_startup == 1)
        {
            tabbook->handle(this, FXSEL(SEL_COMMAND, FXTabBar::ID_OPEN_SECOND), NULL);
        }
    }
    // Places or tree mode
    else
    {
        createPlaces(owner, body, listbackcolor, listforecolor, placesoptions);

        FXVerticalFrame* treeframe = new FXVerticalFrame(body, LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_NONE, 0, 0, 0, 0,
                                                         0, 0, 2, 0);
        dirlist = new DirList(owner, treeframe, this, ID_FILELIST, treeoptions);
        dirlist->setTextColor(listforecolor);
        dirlist->setBackColor(listbackcolor);

        // Display places
        if (dirpanel_mode == 1)
        {
            treeframe->hide();
        }
        // Display tree
        else
        {
            placesViewFrame->hide();
        }
    }

    previewFrame->tree = sidebar;
    previewFrame->directoryTree = dirlist;
    previewFrame->tabs = tabbook;
    previewOverlay = new FXVerticalFrame(previewFrame, FRAME_RAISED, 0, 0, 220, 180, 3, 3, 3, 3);
    previewFrame->overlay = previewOverlay;
    FXHorizontalFrame* header = new FXHorizontalFrame(previewOverlay, LAYOUT_FILL_X | FRAME_NONE,
                                                      0, 0, 0, 0, 0, 0, 0, 0);
    previewNameLabel = new FXLabel(header, "", NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    new FXButton(header, "x", NULL, this, ID_CLOSE_PREVIEW, BUTTON_TOOLBAR | FRAME_NONE);
    previewImageLabel = new FXLabel(previewOverlay, "", NULL,
                                    JUSTIFY_CENTER_X | JUSTIFY_CENTER_Y | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    previewText = new FXText(previewOverlay, NULL, 0,
                             TEXT_READONLY | TEXT_WORDWRAP | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    previewText->setBackColor(listbackcolor);
    previewText->setTextColor(listforecolor);
    previewText->hide();
    previewOverlay->hide();

    // Status bar
    statusbar = new FXHorizontalFrame(cont, JUSTIFY_LEFT | LAYOUT_FILL_X | FRAME_NONE, 0, 0, 0, 0, 3, 3, 3, 3);

    FXString key = getApp()->reg().readStringEntry("KEYBINDINGS", "hidden_dirs", "Ctrl-F5");
    new FXToggleButton(statusbar, TAB + _("Show Hidden Folders") + PARS(key),
                       TAB + _("Hide hidden Folders") + PARS(key),
                       minishowhiddenicon, minihidehiddenicon, this, ID_TOGGLE_HIDDEN, BUTTON_TOOLBAR | LAYOUT_LEFT |
                       ICON_BEFORE_TEXT | FRAME_NONE, 0, 0, 0, 0, 0, 0, 0, 3);

    status = new FXLabel(statusbar, _("Free space:"), NULL, JUSTIFY_LEFT | LAYOUT_LEFT | LAYOUT_FILL_X | FRAME_NONE,
                         0, 0, 0, 0, 0, 0, 0, 4);
    status->setTarget(this);
    status->setSelector(FXSEL(SEL_UPDATE, DirPanel::ID_TITLE));
    xf_shadebar(statusbar, xf_barcolor(getApp(), 1));

    // Home and trahscan locations
    trashlocation = xf_trashdatahome() + PATHSEPSTRING TRASHPATH;
    trashfileslocation = xf_trashdatahome() + PATHSEPSTRING TRASHFILESPATH;
    trashinfolocation = xf_trashdatahome() + PATHSEPSTRING TRASHINFOPATH;

    // Start location (we return to the start location after each chdir)
    startlocation = FXSystem::getCurrentDirectory();

    // Single click navigation
    single_click = getApp()->reg().readUnsignedEntry("SETTINGS", "single_click", SINGLE_CLICK_NONE);
    if (single_click == SINGLE_CLICK_DIR_FILE)
    {
        dirlist->setDefaultCursor(getApp()->getDefaultCursor(DEF_HAND_CURSOR));
        placeslist->setDefaultCursor(getApp()->getDefaultCursor(DEF_HAND_CURSOR));
        mountslist->setDefaultCursor(getApp()->getDefaultCursor(DEF_HAND_CURSOR));
        bookmarkslist->setDefaultCursor(getApp()->getDefaultCursor(DEF_HAND_CURSOR));
    }

    // Initializations
    focuswindow = owner;
    curr_dirpath = "";
}


// Destructor
DirPanel::~DirPanel()
{
    getApp()->removeTimeout(this, ID_DIRSIZE_REFRESH);
    getApp()->removeTimeout(this, ID_SIDEBAR_REFRESH);
    stopNetworkDiscovery();
    delete dirlist;
    // The status bar owns its FOX children (the status label, the hidden-folders toggle and
    // its own frame), so deleting them again here would free them twice (M-051).
    delete statusbar;
    delete newdirdialog;
    delete archdialog;
    delete operationdialog;
    delete operationdialogrename;
    delete paneltitle;
    delete addbookmarkdialog;
    delete modifybookmarkdialog;
    delete placeslist;
    delete mountslist;
    delete bookmarkslist;
    delete splitter;
    if (previewImageLabel)
    {
        previewImageLabel->setIcon(NULL);
    }
    delete previewImage;
    delete tabbook;
}


// Create X window
void DirPanel::create()
{
    // Register standard uri-list type
    urilistType = getApp()->registerDragType("text/uri-list");

    // Register special uri-list type used for Gnome, XFCE and Xfe
    xfelistType = getApp()->registerDragType("x-special/gnome-copied-files");

    // Register special uri-list type used for KDE
    kdelistType = getApp()->registerDragType("application/x-kde-cutselection");

    // Register standard UTF-8 text type used for file dialogs
    utf8Type = getApp()->registerDragType("UTF8_STRING");

    getApp()->addTimeout(this, ID_DIRSIZE_REFRESH, DIRSIZE_REFRESH_INTERVAL);
    getApp()->addTimeout(this, ID_SIDEBAR_REFRESH, 250);

    FXVerticalFrame::create();
}


// Make DirPanel active
void DirPanel::setActive()
{
    // Set active icon
    activeicon->setIcon(minigreenbuttonicon);
    activeicon->setTipText(_("Panel is active"));
    activebar->setBackColor(getApp()->getSelbackColor());
    isactive = true;

    // Set focus on directory list, if displayed
    if ( (dirpanel_mode == 0 && tabbook->getCurrent() == 1) || (dirpanel_mode == 2) )
    {
        dirlist->setFocus();        
    }

    // Current panel must get an inactive icon (but not get the inactive status!)
    FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
    currentpanel->setInactive(false);
}


// Make DirPanel inactive
void DirPanel::setInactive()
{
    // Set active icon
    activeicon->setIcon(minigraybuttonicon);
    activeicon->setTipText(_("Activate panel"));
    activebar->setBackColor(activebar->getParent()->getBackColor());
    isactive = false;
}


// Focus on DirPanel when clicked (i.e. make panel active)
long DirPanel::onCmdFocus(FXObject* sender, FXSelector sel, void* ptr)
{
    setActive();
    return 1;
}


// To pass the expand message to DirList
long DirPanel::onExpand(FXObject*, FXSelector, void* ptr)
{
    dirlist->handle(this, FXSEL(SEL_EXPANDED, 0), (void*)ptr);
    return 1;
}


// Change the directory when clicking on the tree list
long DirPanel::onCmdDirectory(FXObject*, FXSelector, void* ptr)
{
    DirItem* item = (DirItem*)ptr;

    if (item)
    {
        if (dirlist->grabbed())
        {
            dirlist->ungrab();
        }
        getApp()->flush();
        xf_setwaitcursor(getApp(), BEGIN_CURSOR);
        FXString directory = dirlist->getItemPathname(item);
        if (!ArchiveDirectory::handles(directory) && !xf_isreadexecutable(directory))
        {
            xf_setwaitcursor(getApp(), END_CURSOR);
            MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _(" Permission to: %s denied."), directory.text());
            return 0;
        }
        FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
        currentpanel->setDirectory(directory, true);
        currentpanel->updatePath();
        xf_setwaitcursor(getApp(), END_CURSOR);
    }

    // Manage single click navigation
    if (item && (single_click != SINGLE_CLICK_NONE) && !fromKeyPress)
    {
        dirlist->handle(this, FXSEL(SEL_EXPANDED, 0), (void*)ptr);
    }
    fromKeyPress = false;

    return 1;
}


// Open place in new tab
long DirPanel::onCmdOpenPlaceNewTab(FXObject*, FXSelector, void*)
{
    FXString key = placeslist->getCurrentItem();
    FXString directory = placeslist->getItemPathname(key);

    TabButtons* tabbuttons = ((XFileExplorer*)mainWindow)->getTabButtons();

    tabbuttons->addTab(directory);

    return 1;
}


// Open a second window on a folder through the normal launch path: the folder is
// passed as a single argument, the running executable is used, and a failed start
// is reported (H-25).
static long openSwordfishWindow(FXWindow* owner, const FXString& directory, const FXString& bookmark,
                                 const FXString& startlocation)
{
    const FXString command = xf_newwindowcommand(execpath, directory, bookmark);

#ifdef STARTUP_NOTIFICATION
    const int result = runcmd(command, "swordfish", ROOTDIR, startlocation, false, "");
#else
    const int result = runcmd(command, ROOTDIR, startlocation);
#endif

    if (result < 0)
    {
        MessageBox::error(owner, BOX_OK, _("Error"), _("Can't execute command %s"), command.text());
        return 0;
    }

    return 1;
}


// Open place in new window
long DirPanel::onCmdOpenPlaceNewWindow(FXObject*, FXSelector, void*)
{
    FXString key = placeslist->getCurrentItem();
    FXString directory = placeslist->getItemPathname(key);

    return openSwordfishWindow(this, directory, FXString::null, startlocation);
}


// Go to the directory pointed by the selected place
long DirPanel::onCmdGotoPlace(FXObject*, FXSelector, void*)
{
    FXString key = placeslist->getCurrentItem();

    // Place location
    FXString directory = placeslist->getItemPathname(key);

    // The trash folders only exist after a first deletion; create them on demand like other file managers
    if ((directory == trashfileslocation) && !xf_existfile(directory))
    {
        xf_mkpath(trashfileslocation.text(), 0700);
        xf_mkpath(trashinfolocation.text(), 0700);
    }

    // Permission problem or does not exist
    if (!xf_existfile(directory))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Folder %s doesn't exist"), directory.text());
        return 0;
    }
    else if (!xf_isreadexecutable(directory))
    {
        MessageBox::error(this, BOX_OK_SU, _("Error"), _(" Permission to: %s denied."), directory.text());
        return 0;
    }

    FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
    currentpanel->setDirectory(directory, true);
    currentpanel->updatePath();
    setDirectory(directory, true);

    // Set place (select and set current)
    placeslist->setPlace(key);

    return 1;
}


// Properties of the folder pointed by the place
long DirPanel::onCmdPlaceProperties(FXObject*, FXSelector, void*)
{
    FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
    FXString pathname = currentpanel->getDirectory();

    // Properties dialog
    PropertiesBox* attrdlg = new PropertiesBox(this, FXPath::name(pathname), FXPath::directory(pathname), true);

    attrdlg->create();
    attrdlg->show(PLACEMENT_OWNER);

    return 1;
}


// Update places list selection
long DirPanel::onUpdPlaces(FXObject* sender, FXSelector, void*)
{
    FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
    FXString currentdir = currentpanel->getDirectory();

    placeslist->deselectAll();

    for (int i = 0; i < placeslist->getNumItems(); i++)
    {
        if (placeslist->getItemPathname(placeslist->getItemText(i)) == currentdir)
        {
            placeslist->selectItem(i);
            break;
        }
    }

    return 1;
}


// Open mount in new tab
long DirPanel::onCmdOpenMountNewTab(FXObject*, FXSelector, void*)
{
    FXString key = mountslist->getCurrentItem();
    FXString directory = mountslist->getItemPathname(key);

    TabButtons* tabbuttons = ((XFileExplorer*)mainWindow)->getTabButtons();

    tabbuttons->addTab(directory);

    return 1;
}


// Open mount in new window
long DirPanel::onCmdOpenMountNewWindow(FXObject*, FXSelector, void*)
{
    FXString key = mountslist->getCurrentItem();
    FXString directory = mountslist->getItemPathname(key);

    return openSwordfishWindow(this, directory, FXString::null, startlocation);
}


// Go to the directory pointed by the selected mount
long DirPanel::onCmdGotoMount(FXObject*, FXSelector, void*)
{
    if (mountslist->grabbed())
    {
        mountslist->ungrab();
    }
    getApp()->flush();
    xf_setwaitcursor(getApp(), BEGIN_CURSOR);
    FXString key = mountslist->getCurrentItem();

    // Mount location
    FXString directory = mountslist->getItemPathname(key);

    // Permission problem or does not exist
    if (!xf_existfile(directory))
    {
        xf_setwaitcursor(getApp(), END_CURSOR);
        MessageBox::error(this, BOX_OK, _("Error"), _("Folder %s doesn't exist"), directory.text());
        return 0;
    }
    else if (!xf_isreadexecutable(directory))
    {
        xf_setwaitcursor(getApp(), END_CURSOR);
        MessageBox::error(this, BOX_OK_SU, _("Error"), _(" Permission to: %s denied."), directory.text());
        return 0;
    }

    FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
    currentpanel->setDirectory(directory, true);
    currentpanel->updatePath();
    setDirectory(directory, true);

    // Set mount (select and set current)
    mountslist->setMount(key);

    xf_setwaitcursor(getApp(), END_CURSOR);
    return 1;
}


// Properties of the folder pointed by the mount
long DirPanel::onCmdMountProperties(FXObject*, FXSelector, void*)
{
    FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
    FXString pathname = currentpanel->getDirectory();

    // Properties dialog
    PropertiesBox* attrdlg = new PropertiesBox(this, FXPath::name(pathname), FXPath::directory(pathname), true);

    attrdlg->create();
    attrdlg->show(PLACEMENT_OWNER);

    return 1;
}


// Update mounts list selection
long DirPanel::onUpdMounts(FXObject* sender, FXSelector, void*)
{
    FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
    FXString currentdir = currentpanel->getDirectory();

    mountslist->deselectAll();

    for (int i = 0; i < mountslist->getNumItems(); i++)
    {
        if (mountslist->getItemPathname(mountslist->getItemText(i)) == currentdir)
        {
            mountslist->selectItem(i);
            break;
        }
    }

    return 1;
}


// Open bookmark in new tab
long DirPanel::onCmdOpenBookmarkNewTab(FXObject*, FXSelector, void*)
{
    FXString name = bookmarkslist->getCurrentItem();
    FXString directory = bookmarkslist->getItemPathname(name);

    TabButtons* tabbuttons = ((XFileExplorer*)mainWindow)->getTabButtons();

    tabbuttons->addTab(directory, true, ArchiveDirectory::exists(directory));
    bookmarkslist->restoreColumnSizing(name, ((XFileExplorer*)mainWindow)->getCurrentPanel()->getList());

    return 1;
}


// Open bookmark in new window
long DirPanel::onCmdOpenBookmarkNewWindow(FXObject*, FXSelector, void*)
{
    FXString name = bookmarkslist->getCurrentItem();
    FXString directory = bookmarkslist->getItemPathname(name);

    return openSwordfishWindow(this, directory, name, startlocation);
}

// Properties of the folder pointed by the bookmark
long DirPanel::onCmdBookmarkProperties(FXObject*, FXSelector, void*)
{
    FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
    FXString pathname = currentpanel->getDirectory();

    // Properties dialog
    PropertiesBox* attrdlg = new PropertiesBox(this, FXPath::name(pathname), FXPath::directory(pathname), true);

    attrdlg->create();
    attrdlg->show(PLACEMENT_OWNER);

    return 1;
}


// Modify bookmark
long DirPanel::onCmdModifyBookmark(FXObject*, FXSelector, void*)
{
    FXString oldname = bookmarkslist->getCurrentItem();
    FXString oldiconpathname = bookmarkslist->getItemIconPathname(oldname);
    FXString pathname = bookmarkslist->getItemPathname(oldname);

    // Bookmark dialog
    if (modifybookmarkdialog == NULL)
    {
        modifybookmarkdialog = new BookmarkDialog(this, "", "", _("Modify Bookmark"), _("Name:"),
                                                  _("Icon:"), bigeditbookicon);
    }
    modifybookmarkdialog->setName(oldname);
    modifybookmarkdialog->selectAll();
    if (oldiconpathname != "")
    {
        modifybookmarkdialog->setIconPathname(oldiconpathname);
    }
    else
    {
        modifybookmarkdialog->setIconPathname("minibookmark.png");
    }

    FXString msg = FXString(_("Location:")) + " " + pathname;
    modifybookmarkdialog->setMessage(msg);

    // Accept was pressed
    if (modifybookmarkdialog->execute(PLACEMENT_CURSOR))
    {
        // Rename bookmark
        FXString newname = modifybookmarkdialog->getName();
        FXString newiconpathname = modifybookmarkdialog->getIconPathname();
        int ret = bookmarkslist->modifyBookmark(oldname, newname, oldiconpathname, newiconpathname, pathname);
        if (ret == 0)
        {
            return 0;
        }

        // Rebuild bookmarks menu
        mainWindow->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_REBUILD_BOOKMARKS_MENU), NULL);
    }
    // Cancel was pressed
    else
    {
        return 0;
    }

    return 1;
}


// Remove bookmark
long DirPanel::onCmdRemoveBookmark(FXObject*, FXSelector, void*)
{
    FXString name = bookmarkslist->getCurrentItem();

    // Confirm dialog
    FXbool confirm_del = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_delete", true);

    if (confirm_del)
    {
        FXString message;
        message.format(_("Remove bookmark '%s' ?"), name.text());
        MessageBox box(this, _("Confirm Remove"), message + "     ", bigremovebookicon,
                       BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER | LAYOUT_FILL_X | LAYOUT_FILL_Y);
        if (box.execute(PLACEMENT_CURSOR) != BOX_CLICKED_OK)
        {
            return 0;
        }
    }

    // Remove bookmark
    bookmarkslist->removeItem(name);

    return 1;
}


// Add bookmark
long DirPanel::onCmdAddBookmark(FXObject*, FXSelector, void*)
{
    FXString dirpathname = dirlist->getDirectory();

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
        FXString name = addbookmarkdialog->getName();
        FXString iconpathname = addbookmarkdialog->getIconPathname();
        int ret = bookmarkslist->appendBookmark(name, dirpathname, iconpathname);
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


// Go to the directory pointed by the selected bookmark
long DirPanel::onCmdGotoBookmark(FXObject*, FXSelector, void*)
{
    FXString name = bookmarkslist->getCurrentItem();

    // Bookmark location
    FXString directory = bookmarkslist->getItemPathname(name);

    // Permission problem or does not exist
    if (!ArchiveDirectory::exists(directory))
    {
        if (confirmRemoveMissingBookmark(this, name, directory))
        {
            bookmarkslist->removeItem(name);
            mainWindow->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_REBUILD_BOOKMARKS_MENU), NULL);
        }
        return 0;
    }
    else if (!ArchiveDirectory::handles(directory) && !xf_isreadexecutable(directory))
    {
        MessageBox::error(this, BOX_OK_SU, _("Error"), _(" Permission to: %s denied."), directory.text());
        return 0;
    }


    FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
    currentpanel->setDirectory(directory, true);
    bookmarkslist->restoreColumnSizing(name, currentpanel->getList());
    currentpanel->updatePath();
    setDirectory(directory, true);

    // Set bookmark (select and set current)
    bookmarkslist->setBookmark(name);

    return 1;
}


// Move up bookmark
long DirPanel::onCmdMoveUpBookmark(FXObject*, FXSelector, void*)
{
    // Move current bookmark
    FXString name = bookmarkslist->getCurrentItem();

    bookmarkslist->moveUp(name);

    // Rebuild bookmarks menu
    mainWindow->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_REBUILD_BOOKMARKS_MENU), NULL);

    return 1;
}


// Move down bookmark
long DirPanel::onCmdMoveDownBookmark(FXObject*, FXSelector, void*)
{
    // Move current bookmark
    FXString name = bookmarkslist->getCurrentItem();

    bookmarkslist->moveDown(name);

    // Rebuild bookmarks menu
    mainWindow->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_REBUILD_BOOKMARKS_MENU), NULL);

    return 1;
}


// Update bookmarks move up menu
long DirPanel::onUpdMoveUpBookmark(FXObject* sender, FXSelector, void*)
{
    int index = bookmarkslist->FXList::getCurrentItem();

    (index == 0 ? sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), NULL) :
     sender->handle(this, FXSEL(SEL_COMMAND, ID_ENABLE), NULL));

    for (int i = 0; i < bookmarkslist->getNumItems(); i++)
    {
        // Bookmark directory no more exists
        if (!ArchiveDirectory::exists(bookmarkslist->getItemPathname(bookmarkslist->getItemText(i))))
        {
            bookmarkslist->disableItem(i);
        }
        else
        {
            bookmarkslist->enableItem(i);
        }
    }

    return 1;
}


// Update bookmarks move down menu
long DirPanel::onUpdMoveDownBookmark(FXObject* sender, FXSelector, void*)
{
    int index = bookmarkslist->FXList::getCurrentItem();

    (index == bookmarkslist->getNumItems() - 1 ? sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), NULL) :
     sender->handle(this, FXSEL(SEL_COMMAND, ID_ENABLE), NULL));

    for (int i = 0; i < bookmarkslist->getNumItems(); i++)
    {
        // Bookmark directory no more exists
        if (!ArchiveDirectory::exists(bookmarkslist->getItemPathname(bookmarkslist->getItemText(i))))
        {
            bookmarkslist->disableItem(i);
        }
        else
        {
            bookmarkslist->enableItem(i);
        }
    }

    return 1;
}


// Update bookmarks list selection
long DirPanel::onUpdBookmarks(FXObject* sender, FXSelector, void*)
{
    FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
    FXString currentdir = currentpanel->getDirectory();

    bookmarkslist->deselectAll();

    for (int i = 0; i < bookmarkslist->getNumItems(); i++)
    {
        // Bookmark directory no more exists
        if (!ArchiveDirectory::exists(bookmarkslist->getItemPathname(bookmarkslist->getItemText(i))))
        {
            bookmarkslist->disableItem(i);
        }
        else
        {
            bookmarkslist->enableItem(i);

            // Select bookmark if current directory
            if (bookmarkslist->getItemPathname(bookmarkslist->getItemText(i)) == currentdir)
            {
                bookmarkslist->selectItem(i);
                break;
            }
        }
    }

    return 1;
}


// Toggle hidden files
long DirPanel::onCmdToggleHidden(FXObject*, FXSelector, void*)
{
    dirlist->showHiddenFiles(!dirlist->shownHiddenFiles());
    appLog(APP_LOG_UI, "tree-hidden-files-toggled",
           FXString("enabled=") + (dirlist->shownHiddenFiles() ? "yes" : "no"));
    return 1;
}

// Toggle a sidebar section
long DirPanel::onCmdToggleSection(FXObject*, FXSelector sel, void*)
{
    FXint index = FXSELID(sel) == ID_TOGGLE_PLACES ? 0 :
                  FXSELID(sel) == ID_TOGGLE_BOOKMARKS ? 1 :
                  FXSELID(sel) == ID_TOGGLE_MOUNTS ? 2 : 3;
    SidebarItem* item = sidebarRoots[index];
    if (!item)
    {
        return 1;
    }
    if (item->isExpanded())
    {
        sidebar->collapseTree(item, true);
    }
    else
    {
        sidebar->expandTree(item, true);
    }
    return 1;
}

// A finished search removes entries it did not find again
void DirPanel::dropStaleNetworkResults()
{
    networkServers.erase(std::remove_if(networkServers.begin(), networkServers.end(),
                                        [](const NetworkServer& server) { return server.stale; }),
                         networkServers.end());
    networkServices.erase(std::remove_if(networkServices.begin(), networkServices.end(),
                                         [](const NetworkService& service) { return service.stale; }),
                          networkServices.end());
}

FXint DirPanel::freshNetworkServers() const
{
    return (FXint)std::count_if(networkServers.begin(), networkServers.end(),
                                [](const NetworkServer& server) { return !server.stale; });
}

FXint DirPanel::freshNetworkServices() const
{
    return (FXint)std::count_if(networkServices.begin(), networkServices.end(),
                                [](const NetworkService& service) { return !service.stale; });
}

// Same rule as swordfish-network: up with a link, multicast, not loopback, IPv4
FXString DirPanel::currentNetworkInterfaces()
{
    std::vector<FXString> lines;
    struct ifaddrs* list = NULL;
    if (getifaddrs(&list) != 0)
    {
        return "";
    }
    for (struct ifaddrs* item = list; item; item = item->ifa_next)
    {
        if (!item->ifa_addr || item->ifa_addr->sa_family != AF_INET || !(item->ifa_flags & IFF_UP) ||
            !(item->ifa_flags & IFF_RUNNING) || (item->ifa_flags & IFF_LOOPBACK) || !(item->ifa_flags & IFF_MULTICAST))
        {
            continue;
        }
        char text[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &reinterpret_cast<struct sockaddr_in*>(item->ifa_addr)->sin_addr, text, sizeof(text));
        lines.push_back(FXString(item->ifa_name) + " " + text);
    }
    freeifaddrs(list);
    std::sort(lines.begin(), lines.end(), [](const FXString& a, const FXString& b) { return compare(a, b) < 0; });
    FXString signature;
    for (const FXString& line : lines)
    {
        signature += line + "\n";
    }
    return signature;
}

FXString (*DirPanel::networkInterfaceSource)() = DirPanel::currentNetworkInterfaces;

void DirPanel::noteNetworkInterfaces(const FXString& signature)
{
    if (!networkInterfacesKnown || signature != networkInterfaceSignature)
    {
        // Wait one more check so DHCP and Wi-Fi roaming can settle
        networkChangePending = networkInterfacesKnown;
        networkInterfacesKnown = true;
        networkInterfaceSignature = signature;
        return;
    }
    if (!networkChangePending || networkPid > 0 || networkReadFd >= 0)
    {
        return;
    }
    networkChangePending = false;
    // Disconnected, never searched (nothing starts on its own) or collapsed (expanding searches anyway)
    if (signature.empty() || !networkSearched || !sidebarRoots[3] || !sidebarRoots[3]->isExpanded())
    {
        return;
    }
    FXString interfaces = signature;
    appLog(APP_LOG_UI, "network-discovery-network-changed", interfaces.substitute('\n', ';'));
    startNetworkDiscovery();
    if (networkPid > 0)
    {
        networkStatus->setText(_("Network connection changed. Searching again..."));
    }
}

// Start or stop SMB network discovery without blocking the interface
long DirPanel::onCmdRefreshNetwork(FXObject*, FXSelector, void*)
{
    if (networkPid > 0 || networkReadFd >= 0)
    {
        stopNetworkDiscovery();
        networkRefresh->setText(_("Refresh"));
        networkStatus->setText(_("Search stopped. Click Refresh to search again."));
        return 1;
    }
    startNetworkDiscovery();
    return 1;
}

void DirPanel::startNetworkDiscovery()
{
    if (networkPid > 0 || networkReadFd >= 0)
    {
        return;
    }

    int out[2];
    if (pipe(out) != 0)
    {
        networkStatus->setText(FXString(_("Unable to start network discovery: ")) + strerror(errno));
        return;
    }

    for (NetworkServer& server : networkServers) server.stale = true;
    for (NetworkService& service : networkServices) service.stale = true;
    networkInterfaces.clear();
    networkSearched = true;
    networkChangePending = false;
    networkLineBuffer.clear();
    networkError.clear();
    networkWarning.clear();
    networkDone = false;
    networkInvalidEntries = false;
    networkDiscardingLine = false;
    networkExited = false;
    networkExitStatus = 0;
    networkStatus->setText(_("Searching for computers sharing files..."));
    networkRefresh->setText(_("Stop"));

    char executable[4096];
    ssize_t length = readlink("/proc/self/exe", executable, sizeof(executable) - 1);
    FXString helper = "swordfish-network";
    if (length > 0)
    {
        executable[length] = '\0';
        helper = FXPath::directory(executable) + "/swordfish-network";
    }
    // Media servers found before are checked directly too, in case they stay silent this time
    FXString arguments = " --discover";
    FXStringDict* media = getApp()->reg().find("NETWORK MEDIA");
    for (FXint i = media ? media->first() : 0, count = 0; media && i < media->size() && count < 32;
         i = media->next(i), ++count)
    {
        const FXString location = FXString(media->data(i)).before('\t');
        if (safeServiceUrl("media", location)) arguments += " " + xf_quote(location);
    }
    const FXString command = FXString("exec ") + xf_hostcommand(xf_quote(helper) + arguments);
    networkPid = fork();
    if (networkPid < 0)
    {
        const FXString error = strerror(errno);
        ::close(out[0]);
        ::close(out[1]);
        networkPid = -1;
        networkRefresh->setText(_("Refresh"));
        networkStatus->setText(FXString(_("Unable to start network discovery: ")) + error);
        return;
    }
    if (networkPid == 0)
    {
        ::close(out[0]);
        if (dup2(out[1], STDOUT_FILENO) < 0 || dup2(out[1], STDERR_FILENO) < 0)
        {
            _exit(EXIT_FAILURE);
        }
        ::close(out[1]);
        execl("/bin/sh", "sh", "-c", command.text(), static_cast<char*>(NULL));
        _exit(127);
    }

    ::close(out[1]);
    xf_ownchild(networkPid);
    networkReadFd = out[0];
    getApp()->addInput(networkReadFd, INPUT_READ, this, ID_NETWORK_READ);
    getApp()->addTimeout(this, ID_NETWORK_TIMEOUT, 15000);
    appLog(APP_LOG_UI, "network-discovery-started", "protocol=smb");
}

// Parse one helper record: SERVER key host name group sources local | STATUS source message | DONE
void DirPanel::appendNetworkResult(FXString line)
{
    while (line.length() > 0 && (line[line.length() - 1] == '\r' || line[line.length() - 1] == '\n'))
    {
        line.trunc(line.length() - 1);
    }
    if (line.empty())
    {
        return;
    }
    const FXString record = line.section('\t', 0);
    if (record == "DONE" && line.contains('\t') == 0)
    {
        networkDone = true;
        return;
    }
    if (record == "STATUS" && line.contains('\t') >= 2)
    {
        const FXString message = line.section('\t', 1) + ": " + line.after('\t', 2);
        appLog(APP_LOG_ERRORS, "network-discovery-status", message);
        if (networkWarning.empty())
        {
            networkWarning = message.left(300);
        }
        return;
    }
    if (record == "INTERFACE")
    {
        const FXString name = line.section('\t', 1), address = line.section('\t', 2);
        if (line.contains('\t') == 2 && safeDiscoveredHost(name) && safeDiscoveredHost(address) &&
            networkInterfaces.size() < 32)
        {
            networkInterfaces.push_back(name + " (" + address + ")");
        }
        return;
    }
    if (record == "SERVICE")
    {
        NetworkService service;
        service.kind = line.section('\t', 1);
        service.key = line.section('\t', 2);
        service.address = line.section('\t', 3);
        service.name = line.section('\t', 4);
        service.url = line.section('\t', 5);
        service.sources = line.section('\t', 6);
        if (line.contains('\t') != 6 || service.key.empty() || !safeDiscoveredHost(service.address) ||
            (service.kind != "ftp" && service.kind != "sftp" && service.kind != "media" &&
             service.kind != "printer" && service.kind != "router") || !safeServiceUrl(service.kind, service.url))
        {
            appLog(APP_LOG_ERRORS, "network-discovery-invalid-record", line.left(300));
            networkInvalidEntries = true;
            return;
        }
        if (service.name.empty()) service.name = service.address;
        if (service.kind == "media")
        {
            const FXString root = RemoteDirectory::addMediaServer(service.url, service.name);
            const FXString authority = root.after('/', 2);
            const FXString saved = service.url + "\t" + service.name;
            if (getApp()->reg().readStringEntry("NETWORK MEDIA", authority.text(), "") != saved)
                getApp()->reg().writeStringEntry("NETWORK MEDIA", authority.text(), saved.text());
        }
        std::vector<NetworkService>::iterator existing = networkServices.begin();
        while (existing != networkServices.end() && existing->key != service.key) ++existing;
        if (existing != networkServices.end())
            *existing = service;
        else if (networkServices.size() < 256)
            networkServices.push_back(service);
        std::stable_sort(networkServices.begin(), networkServices.end(),
                         [](const NetworkService& a, const NetworkService& b) -> bool
        {
            const FXint rankA = networkServiceRank(a.kind), rankB = networkServiceRank(b.kind);
            if (rankA != rankB) return rankA < rankB;
            const FXint byName = comparecase(a.name, b.name);
            return byName != 0 ? byName < 0 : a.kind < b.kind;
        });
        return;
    }
    NetworkServer server;
    server.key = line.section('\t', 1);
    server.host = line.section('\t', 2);
    server.name = line.section('\t', 3);
    server.group = line.section('\t', 4);
    server.sources = line.section('\t', 5);
    const FXString local = line.section('\t', 6);
    if (record != "SERVER" || line.contains('\t') != 6 || server.key.empty() ||
        !safeDiscoveredHost(server.host) || (local != "0" && local != "1"))
    {
        appLog(APP_LOG_ERRORS, "network-discovery-invalid-record", line.left(300));
        networkInvalidEntries = true;
        return;
    }
    server.local = local == "1";
    if (server.name.empty())
    {
        server.name = server.host;
    }
    else if (comparecase(server.name, server.host) != 0 && !server.local)
    {
        RemoteDirectory::setHostName(server.host, server.name);
        if (getApp()->reg().readStringEntry("NETWORK NAMES", server.host.text(), "") != server.name)
        {
            getApp()->reg().writeStringEntry("NETWORK NAMES", server.host.text(), server.name.text());
        }
    }
    std::vector<NetworkServer>::iterator existing = networkServers.begin();
    while (existing != networkServers.end() && existing->key != server.key)
    {
        ++existing;
    }
    if (existing != networkServers.end())
    {
        *existing = server;
    }
    else if (networkServers.size() < 256)
    {
        networkServers.push_back(server);
    }
    std::stable_sort(networkServers.begin(), networkServers.end(),
                     [](const NetworkServer& a, const NetworkServer& b) -> bool
    {
        if (a.local != b.local)
        {
            return b.local;
        }
        return comparecase(a.name, b.name) < 0;
    });
}

long DirPanel::onReadNetwork(FXObject*, FXSelector, void*)
{
    if (networkReadFd < 0)
    {
        return 1;
    }
    char buffer[4096];
    const ssize_t bytes = read(networkReadFd, buffer, sizeof(buffer));
    if (bytes > 0)
    {
        networkLineBuffer.append(buffer, bytes);
        if (networkDiscardingLine)
        {
            const FXint end = networkLineBuffer.find('\n');
            if (end < 0)
            {
                networkLineBuffer.clear();
                return 1;
            }
            networkLineBuffer = networkLineBuffer.mid(end + 1, networkLineBuffer.length() - end - 1);
            networkDiscardingLine = false;
        }
        if (networkLineBuffer.length() > 4096 && networkLineBuffer.find('\n') < 0)
        {
            networkLineBuffer.clear();
            networkDiscardingLine = true;
            networkInvalidEntries = true;
            return 1;
        }
        FXint newline;
        while ((newline = networkLineBuffer.find('\n')) >= 0)
        {
            FXString line = networkLineBuffer.left(newline);
            networkLineBuffer = networkLineBuffer.mid(newline + 1,
                                                     networkLineBuffer.length() - newline - 1);
            appendNetworkResult(line);
        }
        return 1;
    }

    if (bytes < 0 && errno == EINTR)
    {
        return 1;
    }
    if (bytes < 0)
    {
        networkError = FXString(_("Unable to read network discovery results: ")) + strerror(errno);
    }

    if (!networkDiscardingLine && !networkLineBuffer.empty())
    {
        appendNetworkResult(networkLineBuffer);
    }
    networkLineBuffer.clear();
    getApp()->removeInput(networkReadFd, INPUT_READ);
    ::close(networkReadFd);
    networkReadFd = -1;
    finishNetworkDiscovery();
    return 1;
}

FXbool DirPanel::handleNetworkExit(pid_t child, int status)
{
    if (child != networkPid)
    {
        return false;
    }
    networkPid = -1;
    xf_disownchild(child);
    networkExitStatus = status;
    networkExited = true;
    finishNetworkDiscovery();
    return true;
}

void DirPanel::finishNetworkDiscovery()
{
    // Both events can arrive first: drain output and collect the exit status.
    if (!networkExited || networkReadFd >= 0)
    {
        return;
    }
    getApp()->removeTimeout(this, ID_NETWORK_TIMEOUT);
    networkRefresh->setText(_("Refresh"));
    if (networkError.empty() && networkDone && WIFEXITED(networkExitStatus) && WEXITSTATUS(networkExitStatus) == 0)
    {
        dropStaleNetworkResults();
    }
    if (!networkError.empty())
    {
        networkStatus->setText(networkError);
    }
    else if (WIFEXITED(networkExitStatus) && WEXITSTATUS(networkExitStatus) == 127)
    {
        networkStatus->setText(_("The swordfish-network helper is not available."));
    }
    else if (WIFEXITED(networkExitStatus) && WEXITSTATUS(networkExitStatus) != 0)
    {
        networkStatus->setText(FXString(_("SMB discovery failed (exit code ")) +
                               FXStringVal(WEXITSTATUS(networkExitStatus)) + ").");
    }
    else if (!WIFEXITED(networkExitStatus))
    {
        networkStatus->setText(_("SMB discovery ended unexpectedly."));
    }
    else if (freshNetworkServers() > 0 || freshNetworkServices() > 0)
    {
        networkStatus->setText(networkFoundText());
    }
    else if (!networkWarning.empty())
    {
        networkStatus->setText(FXString(_("No computers sharing files found. ")) + networkWarning);
    }
    else if (networkInvalidEntries || !networkDone)
    {
        networkStatus->setText(_("Network search returned no usable results."));
    }
    else
    {
        networkStatus->setText(_("No computers sharing files found."));
    }
    appLog(networkError.empty() && WIFEXITED(networkExitStatus) && WEXITSTATUS(networkExitStatus) == 0 ?
           APP_LOG_UI : APP_LOG_ERRORS, "network-discovery-finished", networkStatus->getText());
}

FXString DirPanel::networkFoundText() const
{
    const FXint servers = freshNetworkServers(), services = freshNetworkServices();
    if (services == 0)
        return FXStringVal(servers) +
               _(" computer(s) sharing files found. Click a computer to view its shares.");
    if (servers == 0)
        return FXStringVal(services) + _(" network device(s) found. Click one to open it.");
    return FXStringVal(servers) + _(" computer(s) sharing files and ") +
           FXStringVal(services) + _(" other device(s) found. Click one to open it.");
}

// Opens a web page with the desktop's browser (outside the portable bundle's environment).
static FXbool openHostUrl(FXWindow* owner, const FXString& url, const FXString& startlocation)
{
    const char* hostPath = getenv("SWORDFISH_HOST_PATH");
    FXString opener = FXPath::search(hostPath ? FXString(hostPath) : FXSystem::getExecPath(), "xdg-open");
    if (opener.empty() || !FXStat::isExecutable(opener))
    {
        MessageBox::error(owner, BOX_OK, _("Error"), _("Please install xdg-utils to open %s"), url.text());
        return false;
    }
    const FXString cmd = xf_hostcommand(xf_quote(opener) + " " + xf_quote(url));
#ifdef STARTUP_NOTIFICATION
    const int result = runcmd(cmd, "xdg-open", ROOTDIR, startlocation, false, "");
#else
    const int result = runcmd(cmd, ROOTDIR, startlocation);
#endif
    if (result < 0)
    {
        MessageBox::error(owner, BOX_OK, _("Error"), _("Unable to launch the browser for %s"), url.text());
        return false;
    }
    return true;
}

void DirPanel::openNetworkService(const FXString& kind, const FXString& url, const FXString& name)
{
    appLog(APP_LOG_UI, "network-service-open", "kind=" + kind + " url=\"" + url + "\"");
    FilePanel* panel = static_cast<XFileExplorer*>(mainWindow)->getCurrentPanel();
    if (kind == "media")
    {
        const FXString root = RemoteDirectory::addMediaServer(url, name);
        if (root.empty()) return;
        if (panel->getDirectory() == root)
        {
            RemoteDirectory::refresh(root);
            return;
        }
        panel->navigatePane(root);
    }
    else if (kind == "ftp" || kind == "sftp")
    {
        FXString mounted;
        if (panel->resolveNetworkPath(url, mounted) == 1)
        {
            panel->navigatePane(mounted);
        }
    }
    else
    {
        openHostUrl(this, url, startlocation);
    }
}

long DirPanel::onCmdSidebarService(FXObject*, FXSelector sel, void*)
{
    if (!sidebarContext || sidebarContext->kind != SidebarItem::SERVICE) return 1;
    const FXString kind = sidebarContext->key, url = sidebarContext->path;
    FXString name = sidebarContext->getText();
    if (name.rfind(" (") > 0) name.trunc(name.rfind(" ("));
    if (FXSELID(sel) == ID_SIDEBAR_OPEN_SERVICE)
    {
        openNetworkService(kind, url, name);
        return 1;
    }
    // Local print settings: the desktop's printer tool, else the CUPS web page
    const char* hostPath = getenv("SWORDFISH_HOST_PATH");
    const FXString tool = FXPath::search(hostPath ? FXString(hostPath) : FXSystem::getExecPath(),
                                         "system-config-printer");
    if (!tool.empty() && FXStat::isExecutable(tool))
    {
        const FXString cmd = xf_hostcommand(xf_quote(tool));
#ifdef STARTUP_NOTIFICATION
        if (runcmd(cmd, "system-config-printer", ROOTDIR, startlocation, false, "") >= 0) return 1;
#else
        if (runcmd(cmd, ROOTDIR, startlocation) >= 0) return 1;
#endif
    }
    openHostUrl(this, "http://localhost:631/printers/", startlocation);
    return 1;
}

void DirPanel::stopNetworkDiscovery()
{
    getApp()->removeTimeout(this, ID_NETWORK_TIMEOUT);
    if (networkPid > 0)
    {
        kill(networkPid, SIGKILL);
        // The application's SIGCHLD handler reaps this child.
        networkPid = -1;
    }
    if (networkReadFd >= 0)
    {
        getApp()->removeInput(networkReadFd, INPUT_READ);
        ::close(networkReadFd);
        networkReadFd = -1;
    }
}

long DirPanel::onNetworkTimeout(FXObject*, FXSelector, void*)
{
    stopNetworkDiscovery();
    networkRefresh->setText(_("Refresh"));
    networkStatus->setText(freshNetworkServers() == 0 && freshNetworkServices() == 0 ?
                           _("Search timed out. Click Refresh to try again.") :
                           freshNetworkServices() == 0 ? FXStringVal(freshNetworkServers()) +
                           _(" computer(s) sharing files found; the search timed out.") :
                           networkFoundText() + _(" (the search timed out)"));
    appLog(APP_LOG_UI, "network-discovery-timeout", "protocol=smb");
    return 1;
}

void DirPanel::showImagePreview(const FXString& pathname)
{
    if (pathname != dismissedPreview)
    {
        dismissedPreview.clear();
    }
    else if (!pathname.empty())
    {
        return;
    }
    if (pathname.empty())
    {
        previewSelection.clear();
        onCmdClosePreview(NULL, 0, NULL);
        return;
    }

    FXStat info;
    if (!FXStat::statFile(pathname, info) || !info.isFile())
    {
        previewSelection.clear();
        onCmdClosePreview(NULL, 0, NULL);
        return;
    }
    // The preview fills the area it is given, in both directions: the largest square that fits the image
    // label, falling back to the frame before the label has been laid out (owner's specification)
    FXint width = previewImageLabel->getWidth();
    FXint height = previewImageLabel->getHeight();
    if (width <= 0 || height <= 0)
    {
        width = previewFrame->getWidth() - 24;
        height = previewFrame->getHeight() / 2;
    }
    const FXint limit = FXCLAMP(48, FXMIN(width - 8, height - 8), 512);
    if (previewSelection == pathname && previewStamp == info.modified() && previewSize == info.size() &&
        previewLimit == limit && previewRevision == Preview::revision())
    {
        return;
    }
    previewSelection = pathname;
    previewStamp = info.modified();
    previewSize = info.size();
    previewLimit = limit;
    previewRevision = Preview::revision();
    previewImageLabel->setIcon(NULL);
    delete previewImage;
    previewImage = NULL;
    previewText->hide();
    previewImageLabel->hide();
    FXString sourcePath = xf_realpath(pathname);
    FXString mime = Preview::mimeType(sourcePath);
    FXbool textPreview = Preview::textType(mime);
    if (textPreview)
    {
        FXFile file;
        if (!file.open(pathname, FXIO::Reading))
        {
            appLog(APP_LOG_ERRORS, "preview-read-failed", pathname);
            onCmdClosePreview(NULL, 0, NULL);
            return;
        }
        FXchar buffer[8192];
        FXival count = file.readBlock(buffer, sizeof(buffer));
        if (count < 0)
        {
            appLog(APP_LOG_ERRORS, "preview-read-failed", pathname);
            onCmdClosePreview(NULL, 0, NULL);
            return;
        }
        FXString text(buffer, count);
        if (text.find('\0') >= 0)
        {
            onCmdClosePreview(NULL, 0, NULL);
            return;
        }
        previewText->setText(text);
        previewText->setTopLine(0);
        previewText->show();
    }
    else if (mime.left(6) == "image/" || mime.left(6) == "video/" || mime == "application/pdf")
    {
        // The worker renders in 64 px steps, so a resize reuses one cached render until the next step, while
        // the drawing itself follows the pane exactly
        const FXint fetched = FXCLAMP(64, ((limit + 63) / 64) * 64, 512);
        FXString cached = Preview::request(getApp(), sourcePath, fetched, true);
        if (cached.empty())
        {
            onCmdClosePreview(NULL, 0, NULL);
            return;
        }
        FXIconSource source(getApp());
        previewImage = source.loadScaledIconFile(cached, limit, 1);
        if (!previewImage)
        {
            appLog(APP_LOG_ERRORS, "preview-image-unavailable", pathname);
            onCmdClosePreview(NULL, 0, NULL);
            return;
        }
        previewImage->create();
        previewImageLabel->setIcon(previewImage);
        previewImageLabel->show();
    }
    else
    {
        onCmdClosePreview(NULL, 0, NULL);
        return;
    }
    previewPath = pathname;
    previewStamp = info.modified();
    previewNameLabel->setText(FXPath::name(pathname));
    previewNameLabel->setTipText(pathname);
    previewOverlay->show();
    previewFrame->recalc();
    previewFrame->layout();
}

long DirPanel::onCmdClosePreview(FXObject*, FXSelector sel, void*)
{
    if (FXSELID(sel) == ID_CLOSE_PREVIEW)
    {
        dismissedPreview = previewPath;
    }
    if (previewImageLabel)
    {
        previewImageLabel->setIcon(NULL);
        previewImageLabel->setText("");
    }
    delete previewImage;
    previewImage = NULL;
    previewPath.clear();
    previewOverlay->hide();
    sidebar->setClearance(0);
    dirlist->setPreviewClearance(0);
    previewFrame->recalc();
    return 1;
}

long DirPanel::onCmdPreviewLayout(FXObject*, FXSelector, void*)
{
    if (previewOverlay && previewOverlay->shown())
    {
        previewFrame->layout();
        // Follow the pane when it is resized: the image is re-fitted to the area it is given, and the guard
        // in showImagePreview stops this from repeating unless the size really changed
        if (!previewPath.empty()) showImagePreview(previewPath);
    }
    return 1;
}


// Update toggle hidden files widget
long DirPanel::onUpdToggleHidden(FXObject* sender, FXSelector, void*)
{
    if (dirlist->shownHiddenFiles())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_CHECK), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);
    }
    return 1;
}


// Show/hide panel
long DirPanel::onCmdTogglePanel(FXObject* sender, FXSelector sel, void* ptr)
{
    return this->handle(sender, FXSEL(SEL_COMMAND, FXWindow::ID_TOGGLESHOWN), ptr);
}


// Update menu button
long DirPanel::onUpdTogglePanel(FXObject* sender, FXSelector sel, void* ptr)
{
    if (this->shown())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_CHECK), ptr);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_UNCHECK), ptr);
    }
    return 1;
}


// Directory list context menu
long DirPanel::onCmdPopupMenuDirList(FXObject* sender, FXSelector sel, void* ptr)
{
    // Check if control key was pressed
    FXbool ctrlflag = false;

    if (ptr != NULL)
    {
        FXEvent* event = (FXEvent*)ptr;
        if (event->state & CONTROLMASK)
        {
            ctrlflag = true;
        }
    }

    // Current item becomes item under cursor
    int x, y, xitem, yitem;
    FXuint state;
    getRoot()->getCursorPosition(x, y, state);
    dirlist->getCursorPosition(xitem, yitem, state);
    DirItem* item = (DirItem*)dirlist->getItemAt(xitem, yitem);

    // If item, then set it current and set directory in DirList and FileList
    FXString dir;
    if (item)
    {
        dirlist->setCurrentItem(item, true);
        dir = dirlist->getItemPathname((DirItem*)item);
        dirlist->setDirectory(dir, true);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->setDirectory(dir, true);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->updatePath();
    }
    else
    {
        ctrlflag = true;
    }

    // Popup menu pane
    FXMenuPane* menu = new FXMenuPane(this);
    MenuPaneReaper cascadedPanes;

    // Menu

    // Control flag set
    if (ctrlflag)
    {
        // Reset control flag
        ctrlflag = false;

        // Panel menu items
        new FXMenuCommand(menu, _("New &Folder..."), minifoldernewicon, this, DirPanel::ID_NEW_DIR);
        new FXMenuCommand(menu, _("&Add Bookmark..."), miniaddbookicon, this, DirPanel::ID_ADD_BOOKMARK);

        new FXMenuSeparator(menu);
        new FXMenuCheck(menu, _("&Hidden Folders"), this, DirPanel::ID_TOGGLE_HIDDEN);
        new FXMenuCheck(menu, _("Ignore C&ase"), dirlist, DirList::ID_SORT_CASE);
        new FXMenuCheck(menu, _("&Reverse Order"), dirlist, DirList::ID_SORT_REVERSE);
        new FXMenuCommand(menu, _("E&xpand Tree"), miniexptreeicon, this, DirPanel::ID_EXPANDTREE);
        new FXMenuCommand(menu, _("Collap&se Tree"), minicolltreeicon, this, DirPanel::ID_COLLAPSETREE);
        cascadedPanes.own(appendTreeIconSizeMenu(menu));
    }
    else
    {
        // Panel submenu items
        FXMenuPane* submenu = new FXMenuPane(this);
        cascadedPanes.own(submenu);

        new FXMenuCommand(submenu, _("New &Folder..."), minifoldernewicon, this, DirPanel::ID_NEW_DIR);
        new FXMenuCommand(submenu, _("&Add Bookmark..."), miniaddbookicon, this, DirPanel::ID_ADD_BOOKMARK);

        new FXMenuSeparator(submenu);
        new FXMenuCheck(submenu, _("&Hidden Folders"), this, DirPanel::ID_TOGGLE_HIDDEN);
        new FXMenuCheck(submenu, _("Ignore C&ase"), dirlist, DirList::ID_SORT_CASE);
        new FXMenuCheck(submenu, _("&Reverse Order"), dirlist, DirList::ID_SORT_REVERSE);
        new FXMenuCommand(submenu, _("E&xpand Tree"), miniexptreeicon, this, DirPanel::ID_EXPANDTREE);
        new FXMenuCommand(submenu, _("Collap&se Tree"), minicolltreeicon, this, DirPanel::ID_COLLAPSETREE);
        cascadedPanes.own(appendTreeIconSizeMenu(submenu));

        new FXMenuCascade(menu, _("Pane&l"), NULL, submenu);
        new FXMenuSeparator(menu);

#if defined(linux)
        if (xf_islink(dir))
        {
            dir = xf_readlink(dir);
        }
        if (fsdevices->find(dir.text()) || mtdevices->find(dir.text()))
        {
            new FXMenuCommand(menu, _("M&ount"), minidevicemounticon, this, ID_MOUNT);
            new FXMenuCommand(menu, _("Unmoun&t"), minideviceunmounticon, this, ID_UMOUNT);
            new FXMenuSeparator(menu);
        }
#endif
        new FXMenuCommand(menu, _("&Add to Archive..."), miniarchaddicon, this, DirPanel::ID_ARCHIVE);
        new FXMenuSeparator(menu);
        new FXMenuCommand(menu, _("&Copy"), minicopyicon, this, DirPanel::ID_COPY_CLIPBOARD);
        new FXMenuCommand(menu, _("C&ut"), minicuticon, this, DirPanel::ID_CUT_CLIPBOARD);
        new FXMenuCommand(menu, _("&Paste"), minipasteicon, this, DirPanel::ID_PASTE_CLIPBOARD);
        new FXMenuCommand(menu, _("Copy &Path"), minicopyicon, this, DirPanel::ID_COPYNAME_CLIPBOARD);
        new FXMenuSeparator(menu);
        new FXMenuCommand(menu, _("Re&name..."), minirenameicon, this, DirPanel::ID_DIR_RENAME);
        new FXMenuCommand(menu, _("Cop&y to..."), minicopyicon, this, DirPanel::ID_DIR_COPYTO);
        new FXMenuCommand(menu, _("&Move to..."), minimoveicon, this, DirPanel::ID_DIR_MOVETO);
        new FXMenuCommand(menu, _("Symlin&k to..."), minilinktoicon, this, DirPanel::ID_DIR_SYMLINK);
        new FXMenuCommand(menu, _("Mo&ve to Trash"), minideleteicon, this, DirPanel::ID_DIR_TRASH);
        new FXMenuCommand(menu, _("R&estore From Trash"), minirestoreicon, this, DirPanel::ID_DIR_RESTORE);
        new FXMenuCommand(menu, _("&Delete"), minideletepermicon, this, DirPanel::ID_DIR_DELETE);
        new FXMenuSeparator(menu);
        new FXMenuCommand(menu, _("Prop&erties"), miniattribicon, this, DirPanel::ID_PROPERTIES);
    }

    xf_windowcolors(menu);
    menu->create();
    menu->popup(NULL, x, y);
    getApp()->runModalWhileShown(menu);
    delete menu;
    return 1;
}


// Places list context menu
long DirPanel::onCmdPopupMenuPlaces(FXObject* sender, FXSelector sel, void* ptr)
{
    // Current item becomes item under cursor
    int x, y, xitem, yitem;
    FXuint state;

    getRoot()->getCursorPosition(x, y, state);
    placeslist->getCursorPosition(xitem, yitem, state);

    int item = placeslist->getItemAt(xitem, yitem);
    if (item > -1)
    {
        FXString key = placeslist->getItemText(item);
        FXString directory = placeslist->getItemPathname(key);

        if ((directory == trashfileslocation) && !xf_existfile(directory))
        {
            xf_mkpath(trashfileslocation.text(), 0700);
            xf_mkpath(trashinfolocation.text(), 0700);
        }

        // Permission problem or does not exist
        if (!xf_existfile(directory))
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Folder %s doesn't exist"), directory.text());
            return 0;
        }
        else if (!xf_isreadexecutable(directory))
        {
            MessageBox::error(this, BOX_OK_SU, _("Error"), _(" Permission to: %s denied."), directory.text());
            return 0;
        }

        FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
        currentpanel->setDirectory(directory, true);
        currentpanel->updatePath();
        setDirectory(directory, true);
        placeslist->setPlace(key);
    }
    else
    {
        return 0;
    }

    // Popup menu pane
    FXMenuPane* menu = new FXMenuPane(this);

    // Menu
    new FXMenuCommand(menu, _("New &Tab"), mininewtabicon, this, DirPanel::ID_OPEN_PLACE_NEW_TAB);
    new FXMenuCommand(menu, _("New &Window"), minixfeicon, this, DirPanel::ID_OPEN_PLACE_NEW_WINDOW);
    new FXMenuSeparator(menu);
    new FXMenuCommand(menu, _("&Properties"), miniattribicon, this, DirPanel::ID_PLACE_PROPERTIES);

    xf_windowcolors(menu);
    menu->create();
    menu->popup(NULL, x, y);
    getApp()->runModalWhileShown(menu);
    delete menu;

    return 1;
}


// Mounts list context menu
long DirPanel::onCmdPopupMenuMounts(FXObject* sender, FXSelector sel, void* ptr)
{
    // Current item becomes item under cursor
    int x, y, xitem, yitem;
    FXuint state;

    getRoot()->getCursorPosition(x, y, state);
    mountslist->getCursorPosition(xitem, yitem, state);

    int item = mountslist->getItemAt(xitem, yitem);
    if (item > -1)
    {
        FXString key = mountslist->getItemText(item);
        FXString directory = mountslist->getItemPathname(key);

        // Permission problem or does not exist
        if (!xf_existfile(directory))
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Folder %s doesn't exist"), directory.text());
            return 0;
        }
        else if (!xf_isreadexecutable(directory))
        {
            MessageBox::error(this, BOX_OK_SU, _("Error"), _(" Permission to: %s denied."), directory.text());
            return 0;
        }

        FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
        currentpanel->setDirectory(directory, true);
        currentpanel->updatePath();
        setDirectory(directory, true);
        mountslist->setMount(key);
    }
    else
    {
        return 0;
    }

    // Popup menu pane
    FXMenuPane* menu = new FXMenuPane(this);

    // Menu
    new FXMenuCommand(menu, _("New &Tab"), mininewtabicon, this, DirPanel::ID_OPEN_MOUNT_NEW_TAB);
    new FXMenuCommand(menu, _("New &Window"), minixfeicon, this, DirPanel::ID_OPEN_MOUNT_NEW_WINDOW);
    new FXMenuSeparator(menu);
#if defined(linux)
    new FXMenuCommand(menu, _("M&ount"), minidevicemounticon, this, DirPanel::ID_MOUNT);
    new FXMenuCommand(menu, _("&Unmount"), minideviceunmounticon, this, DirPanel::ID_UMOUNT);
    new FXMenuCommand(menu, _("&Eject (Safely Remove)"), minideviceejecticon, this, DirPanel::ID_EJECT);
    new FXMenuSeparator(menu);
#endif
    new FXMenuCommand(menu, _("&Properties"), miniattribicon, this, DirPanel::ID_MOUNT_PROPERTIES);

    xf_windowcolors(menu);
    menu->create();
    menu->popup(NULL, x, y);
    getApp()->runModalWhileShown(menu);
    delete menu;

    return 1;
}


// Bookmarks list context menu
long DirPanel::onCmdPopupMenuBookmarks(FXObject* sender, FXSelector sel, void* ptr)
{
    // Check if control key was pressed
    FXbool ctrlflag = false;

    if (ptr != NULL)
    {
        FXEvent* event = (FXEvent*)ptr;
        if (event->state & CONTROLMASK)
        {
            ctrlflag = true;
        }
    }

    // Current item becomes item under cursor
    int x, y, xitem, yitem;
    FXuint state;

    getRoot()->getCursorPosition(x, y, state);
    bookmarkslist->getCursorPosition(xitem, yitem, state);

    int item = bookmarkslist->getItemAt(xitem, yitem);
    if (item > -1)
    {
        FXString key = bookmarkslist->getItemText(item);
        FXString directory = bookmarkslist->getItemPathname(key);

        // Permission problem or does not exist
        if (!ArchiveDirectory::exists(directory))
        {
            // Set item as current
            bookmarkslist->setBookmark(key);

            // Popup menu pane
            FXMenuPane* menu = new FXMenuPane(this);
            new FXMenuCommand(menu, _("&Remove"), miniremovebookicon, this, DirPanel::ID_REMOVE_BOOKMARK);

            xf_windowcolors(menu);
            menu->create();
            menu->popup(NULL, x, y);
            getApp()->runModalWhileShown(menu);
            delete menu;

            return 1;
        }
        
        if (!xf_isreadexecutable(directory))
        {
            MessageBox::error(this, BOX_OK_SU, _("Error"), _(" Permission to: %s denied."), directory.text());
            return 0;
        }

        FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
        currentpanel->setDirectory(directory, true);
        currentpanel->updatePath();
        setDirectory(directory, true);
        bookmarkslist->setBookmark(key);
    }
    else
    {
        ctrlflag = true;
    }

    // Popup menu pane
    FXMenuPane* menu = new FXMenuPane(this);

    // Menu

    // Control flag set
    if (ctrlflag)
    {
        // Reset control flag
        ctrlflag = false;

        new FXMenuCommand(menu, _("&Add Bookmark..."), miniaddbookicon, this, DirPanel::ID_ADD_BOOKMARK);
    }
    else
    {
        new FXMenuCommand(menu, _("New &Tab"), mininewtabicon, this, DirPanel::ID_OPEN_BOOKMARK_NEW_TAB);
        new FXMenuCommand(menu, _("New &Window"), minixfeicon, this, DirPanel::ID_OPEN_BOOKMARK_NEW_WINDOW);
        new FXMenuCommand(menu, _("&Modify..."), minieditbookicon, this, DirPanel::ID_MODIFY_BOOKMARK);
        new FXMenuCommand(menu, _("&Remove"), miniremovebookicon, this, DirPanel::ID_REMOVE_BOOKMARK);
        new FXMenuSeparator(menu);
        new FXMenuCommand(menu, _("Move &Up"), miniupicon, this, DirPanel::ID_MOVEUP_BOOKMARK);
        new FXMenuCommand(menu, _("Move &Down"), minidownicon, this, DirPanel::ID_MOVEDOWN_BOOKMARK);
        new FXMenuSeparator(menu);
        new FXMenuCommand(menu, _("&Properties"), miniattribicon, this, DirPanel::ID_BOOKMARK_PROPERTIES);
    }

    xf_windowcolors(menu);
    menu->create();
    menu->popup(NULL, x, y);
    getApp()->runModalWhileShown(menu);
    delete menu;

    return 1;
}


// Expand Tree walk bounds (H-41): a revisit of a directory identity is what a symlink cycle produces
// (a bind mount of an ancestor produces the same), the depth cap keeps a pathological hierarchy from
// taking the walk further than any user would want, and the work budget bounds a tree that is large
// but perfectly valid, so the walk always gives the event loop back.
#define EXPLORE_MAX_DEPTH         128
#define EXPLORE_MAX_ROWS          20000
#define EXPLORE_MAX_MILLISECONDS  3000

// Helper function used to explore the directory tree and expand or collapse it
FXbool DirPanel::exploreDirectory(DirItem* item, DirWalk& walk, const FXint depth)
{
    if (item == NULL)
    {
        return false;
    }

    ++walk.rows;

    if (depth > EXPLORE_MAX_DEPTH ||
        walk.rows > EXPLORE_MAX_ROWS ||
        (FXThread::time() - walk.started) > (FXlong)EXPLORE_MAX_MILLISECONDS * 1000000LL)
    {
        walk.stopped = true;
        ++walk.refused;
        return false;
    }

    // Rows carry the identity of the directory they were listed from, so the walk never has to stat a
    // row path. A row that has gone, is unreadable, or belongs to a remote or backend listing has no
    // identity and is never refused for that reason: the depth cap and the work budget bound it.
    if (!item->hasIdentity())
    {
        return true;
    }

    // A directory already expanded in this walk is not expanded again. Following a symlink back into
    // a directory that was expanded earlier is exactly what grows the tree without end.
    if (!walk.visited.insert(std::pair<FXulong, FXulong>(item->getIdentityDev(), item->getIdentityIno())).second)
    {
        ++walk.refused;
        return false;
    }

    return true;
}


// Helper function used to explore the directory tree and expand or collapse it
long DirPanel::exploreUp(DirItem* item, const DirItem* rootitem, const int task, DirWalk& walk, const FXint depth)
{
    DirItem* parentitem = item;

    // The row the user asked to expand is always expanded; everything below it needs an identity
    // that has not been visited yet (H-41).
    const FXbool descend = (task == ID_EXPANDTREE) && (item == rootitem || exploreDirectory(item, walk, depth));

    if (task == ID_EXPANDTREE)
    {
        if (descend)
        {
            dirlist->expandTree(item, true);
        }
    }
    else
    {
        dirlist->collapseTree(item, true);
    }

    item = (DirItem*)item->getFirst();
    if (!item || !descend)
    {
        exploreDown(parentitem, rootitem, task, walk, depth);
    }
    else
    {
        exploreUp(item, rootitem, task, walk, depth + 1);
    }
    return 1;
}


// Helper function used to explore the directory tree and expand or collapse it
long DirPanel::exploreDown(DirItem* item, const DirItem* rootitem, const int task, DirWalk& walk, const FXint depth)
{
    if (item == rootitem)
    {
        return 1;
    }

    DirItem* parentitem = (DirItem*)item->getParent();

    const FXbool descend = (task == ID_EXPANDTREE) && exploreDirectory(item, walk, depth);

    if (task == ID_EXPANDTREE)
    {
        if (descend)
        {
            dirlist->expandTree(item, true);
        }
    }
    else
    {
        dirlist->collapseTree(item, true);
    }
    item = (DirItem*)item->getNext();

    if (!item)
    {
        exploreDown(parentitem, rootitem, task, walk, depth);
    }
    else
    {
        // The next sibling needs the same guard: a link back into a directory that this walk has
        // already expanded is left closed, so the walk cannot follow it downwards (H-41).
        const FXbool nextdescend = (task == ID_EXPANDTREE) && exploreDirectory(item, walk, depth);

        if (task == ID_EXPANDTREE)
        {
            if (nextdescend)
            {
                dirlist->expandTree(item, true);
            }
        }
        else
        {
            dirlist->collapseTree(item, true);
        }
        if (!nextdescend || dirlist->isItemLeaf(item))
        {
            exploreDown(item, rootitem, task, walk, depth);
        }
        else
        {
            exploreUp(item, rootitem, task, walk, depth + 1);
        }
    }
    return 1;
}


// Expand the directory tree under cursor
long DirPanel::onExpandTree(FXObject* sender, FXSelector sel, void*)
{
    DirItem* rootitem = (DirItem*)dirlist->getCurrentItem();

    // The row under the cursor counts as visited before the walk starts, so a link that points back
    // to the directory being expanded is not expanded again (H-41).
    DirWalk walk;
    walk.started = FXThread::time();
    exploreDirectory(rootitem, walk, 0);

    getApp()->beginWaitCursor();
    exploreUp(rootitem, rootitem, ID_EXPANDTREE, walk, 0);
    getApp()->endWaitCursor();

    walkRows = walk.rows;
    walkRefusals = walk.refused;
    walkStopped = walk.stopped;

    // A walk that reached one of its bounds says so, instead of leaving the user to wonder why part of
    // the tree stayed closed (H-41).
    if (walk.stopped && status)
    {
        status->setText(FXStringFormat(_("Tree expansion stopped early: the folder tree is too large to "
                                         "expand at once (%d folders)."), walk.rows));
    }

    return 1;
}


// Collapse the directory tree under cursor
long DirPanel::onCollapseTree(FXObject* sender, FXSelector sel, void*)
{
    DirItem* rootitem = (DirItem*)dirlist->getCurrentItem();

    // Collapsing only closes rows that are already there, so it needs no bounds; the diagnostics of
    // the last Expand Tree walk are cleared because this action is not an expansion (H-41).
    DirWalk walk;
    walk.started = FXThread::time();
    walkRows = 0;
    walkRefusals = 0;
    walkStopped = false;

    getApp()->beginWaitCursor();
    exploreUp(rootitem, rootitem, ID_COLLAPSETREE, walk, 0);
    getApp()->endWaitCursor();

    return 1;
}


// Directory properties
long DirPanel::onCmdProperties(FXObject* sender, FXSelector, void*)
{
    // Current item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();
    FXString pathname = dirlist->getItemPathname((DirItem*)item);

    // Properties dialog
    PropertiesBox* attrdlg = new PropertiesBox(this, FXPath::name(pathname), FXPath::directory(pathname));

    attrdlg->create();
    attrdlg->show(PLACEMENT_OWNER);
    dirlist->setDirectory(pathname, true);

    return 1;
}


// Add files or directory to an archive
long DirPanel::onCmdAddToArch(FXObject* sender, FXSelector, void*)
{
    int ret;
    FXString ext1, ext2, cmd, archive;
    File* f;

    // Name and path of the current item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();
    FXString name = dirlist->getItemText(item);
    FXString pathname = dirlist->getItemPathname((DirItem*)item);
    FXString parentdir = FXPath::directory(pathname);

    // Initial archive name with full path and default extension
    if (parentdir == PATHSEPSTRING)
    {
        if (name == PATHSEPSTRING) // Archive is root file system
        {
            archive = parentdir + "ROOT" + ".tar.gz";
        }
        else
        {
            archive = parentdir + name + ".tar.gz";
        }
    }
    else
    {
        archive = parentdir + PATHSEPSTRING + name + ".tar.gz";
    }

    ret = chdir(parentdir.text());
    if (ret < 0)
    {
        int errcode = errno;
        if (errcode)
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s: %s"), parentdir.text(),
                              strerror(errcode));
        }
        else
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s"), parentdir.text());
        }

        return 0;
    }

    // Archive dialog
    if (archdialog == NULL)
    {
        archdialog = new ArchInputDialog(this, "");
    }
    archdialog->setText(archive);
    archdialog->CursorEnd();

    if (archdialog->execute())
    {
        if (archdialog->getText() == "")
        {
            MessageBox::warning(this, BOX_OK, _("Warning"), _("File name is empty, operation cancelled"));
            return 0;
        }

        // Get string and preserve escape characters
        archive = xf_quote(archdialog->getText());

        // Get extensions of the archive name
        ext1 = archdialog->getText().rafter('.', 1).lower();
        ext2 = archdialog->getText().rafter('.', 2).lower();

        if ((ext1 == "gz" || ext1 == "bz2" || ext1 == "zst" || ext1 == "xz" || ext1 == "z") &&
            ext2 != "tar." + ext1)
        {
            MessageBox::warning(this, BOX_OK, _("Warning"),
                                _("A single-file compression format cannot archive a folder. Choose a tar archive instead."));
            if (chdir(startlocation.text()) < 0)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s: %s"),
                                  startlocation.text(), strerror(errno));
                return 0;
            }
            return 1;
        }

        // Handle different archive formats
        if ((ext2 == "tar.gz") || (ext2 == "tar.bz2") || (ext2 == "tar.xz") || (ext2 == "tar.zst") || (ext2 == "tar.z"))
        {
            cmd = "tar -acvf " + archive + " ";
        }
        else if ((ext1 == "tgz") || (ext1 == "tbz2") || (ext1 == "tbz") || (ext1 == "txz") || (ext1 == "taz") ||
                 (ext1 == "tzst"))
        {
            cmd = "tar -acvf " + archive + " ";
        }
        else if (ext1 == "tar")
        {
            cmd = "tar -cvf " + archive + " ";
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

        // Archive command name
        cmd = cmd + xf_quote(name);

        // File object
        f = new File(this, _("Create Archive"), ARCHIVE);
        f->create();

        // Create archive
        f->archive(archive, cmd, std::vector<FXString>(1, name));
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

        // Display parent directory in DirList and FileList
        dirlist->setDirectory(parentdir, true);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->setDirectory(parentdir);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->updatePath();
    }
    return 1;
}


// We now really do have the clipboard, keep clipboard content
long DirPanel::onClipboardGained(FXObject* sender, FXSelector sel, void* ptr)
{
    FXVerticalFrame::onClipboardGained(sender, sel, ptr);
    return 1;
}


// We lost the clipboard, free clipboard content
long DirPanel::onClipboardLost(FXObject* sender, FXSelector sel, void* ptr)
{
    FXVerticalFrame::onClipboardLost(sender, sel, ptr);

    // An external owner now holds the clipboard; forget the internal operation
    // so a stale Copy Path state cannot keep Paste disabled (M-025).
    clipboard_type = NO_CLIPBOARD;

    return 1;
}


// Somebody wants our clipboard content
long DirPanel::onClipboardRequest(FXObject* sender, FXSelector sel, void* ptr)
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
long DirPanel::onCmdCopyCut(FXObject*, FXSelector sel, void*)
{
    // Clear clipboard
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

    // Current item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();
    FXString pathname = dirlist->getItemPathname((DirItem*)item);
    clipboard += ::xf_filetouri(pathname);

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


// Copy the selected directory's full path as text.
long DirPanel::onCmdCopyName(FXObject*, FXSelector sel, void*)
{
    // Clear the clipboard; the type is set only after the clipboard is acquired (T-05)
    clipboard.clear();

    // Current item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();
    FXString pathname = dirlist->getItemPathname((DirItem*)item);
    clipboard = pathname;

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
long DirPanel::onCmdPaste(FXObject*, FXSelector sel, void*)
{
    FXuchar* data;
    FXuint len;
    int beg, end, pos;
    FXString url;
    int num = 0;
    FXbool from_kde = false;

    // Target directory
    TransferSelection selection;
    selection.directory = ((XFileExplorer*)mainWindow)->getCurrentPanel()->getDirectory();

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

            // Remove the trailing '\r' if any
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
            sel = FXSEL(SEL_COMMAND, DirPanel::ID_DIR_COPY);
            break;

        case CUT_CLIPBOARD:
            sel = FXSEL(SEL_COMMAND, DirPanel::ID_DIR_CUT);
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

            // Remove the trailing '\r' if any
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
            sel = FXSEL(SEL_COMMAND, DirPanel::ID_DIR_COPY);
            break;

        case CUT_CLIPBOARD:
            sel = FXSEL(SEL_COMMAND, DirPanel::ID_DIR_CUT);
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

            // Remove the trailing '\r' if any
            if ((pos = filepath.rfind('\r')) > 0)
            {
                filepath.erase(pos);
            }

            selection.sources.push_back(filepath);
            num++;
        }

        // Copy
        sel = FXSEL(SEL_COMMAND, DirPanel::ID_DIR_COPY);
        fromPaste = true;
        handle(this, sel, &selection);

        FXFREE(&data);
        return 1;
    }

    return 0;
}


// Set the flag that allows one to stop the file list refresh
long DirPanel::onCmdStopListRefreshTimer(FXObject*, FXSelector, void*)
{
    stopListRefresh = true;
    return 0;
}


// Copy/Move/Rename/Symlink directory
long DirPanel::onCmdDirMan(FXObject* sender, FXSelector sel, void* ptr)
{
    int num;
    FXString src, targetdir, target, name, source;
    std::vector<FXString> sourcePaths;

    // Confirmation dialog?
    FXbool ask_before_copy = getApp()->reg().readUnsignedEntry("OPTIONS", "ask_before_copy", true);

    // Copy suffix
    FXString copysuffix = getApp()->reg().readStringEntry("OPTIONS", "copysuffix", DEFAULT_COPY_SUFFIX);
    FXuint copysuffix_pos = getApp()->reg().readUnsignedEntry("OPTIONS", "copysuffix_pos", 0);

    // If we are called from the paste command, get the parameters from the pointer
    // Multiple sources are allowed
    if (fromPaste)
    {
        // Reset the flag
        fromPaste = false;

        const TransferSelection* selection = static_cast<const TransferSelection*>(ptr);
        if (!selection) return 0;
        targetdir = selection->directory;
        sourcePaths = selection->sources;
        num = sourcePaths.size();

        // If no item, return
        if (num <= 0)
        {
            return 0;
        }
        source = sourcePaths.front();
    }
    // Obtain the parameters from the dir panel (only one source)
    else
    {
        // Current item
        DirItem* item = (DirItem*)dirlist->getCurrentItem();

        // Number of items
        if (item)
        {
            num = 1;
        }
        else
        {
            return 0;
        }

        // Source directory
        source = dirlist->getItemPathname((DirItem*)item);
        sourcePaths.push_back(source);

        // Target directory
        targetdir = FXPath::directory(source);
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

    // Go to target directory
    //chdir(targetdir.text());

    // Name and directory of the first source file
    name = FXPath::name(source);
    FXString dir = FXPath::directory(source);

    // Initialise target name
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
    if (FXSELID(sel) == ID_DIR_COPY)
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
            FXString tgt = xf_cleanpath(target); // Remove trailing / if any
            if ((xf_isidentical(source, tgt)) ||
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
    if (FXSELID(sel) == ID_DIR_RENAME)
    {
        command = "rename";
        title = _("Rename");
        icon = bigrenameicon;
        if (num == 1)
        {
            message = _("Rename ");
            message += name;
            target = name;
            title = _("Rename");
        }
        else
        {
            return 0;
        }
    }
    if (FXSELID(sel) == ID_DIR_COPYTO)
    {
        command = "copy";
        title = _("Copy to");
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
    if (FXSELID(sel) == ID_DIR_MOVETO)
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
    if (FXSELID(sel) == ID_DIR_CUT)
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
    if (FXSELID(sel) == ID_DIR_SYMLINK)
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
    if (ask_before_copy || (source == target) || (FXSELID(sel) == ID_DIR_COPYTO) || (FXSELID(sel) == ID_DIR_MOVETO) ||
        (FXSELID(sel) == ID_DIR_RENAME) || (FXSELID(sel) == ID_DIR_SYMLINK))
    {
        if (FXSELID(sel) == ID_DIR_RENAME)
        {
            if (operationdialogrename == NULL)
            {
                operationdialogrename = new InputDialog(this, "", "", title, _("To:"), icon);
            }
            operationdialogrename->setTitle(title);
            operationdialogrename->setIcon(icon);
            operationdialogrename->setMessage(message);
            operationdialogrename->setText(target);
            operationdialogrename->selectAll();
            operationdialogrename->CursorEnd();
            int rc = operationdialogrename->execute(PLACEMENT_CURSOR);
            target = operationdialogrename->getText();

            // Target name contains '/'
            if (target.contains(PATHSEPCHAR))
            {
                MessageBox::error(this, BOX_OK, _("Error"),
                                  _("The / character is not allowed in folder names, operation cancelled"));
                return 0;
            }

            if (!rc)
            {
                return 0;
            }
        }
        else
        {
            if (operationdialog == NULL)
            {
                operationdialog = new BrowseInputDialog(this, "", "", title, _("To:"), icon, BROWSE_INPUT_FOLDER);
            }
            operationdialog->setTitle(title);
            operationdialog->setIcon(icon);
            operationdialog->setMessage(message);
            operationdialog->setText(target);
            operationdialog->CursorEnd();
            operationdialog->setDirectory(targetdir);
            int rc = operationdialog->execute(PLACEMENT_CURSOR);
            target = operationdialog->getText();
            if (!rc)
            {
                return 0;
            }
        }
    }

    // Update target and target parent directory
    target = xf_filepath(target, targetdir);
    if (xf_isdirectory(target))
    {
        targetdir = target;
    }
    else
    {
        targetdir = FXPath::directory(target);
    }

    // Target directory not writable
    if (!xf_iswritable(targetdir))
    {
        MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"), targetdir.text());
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

    // Target parent directory doesn't exist
    if (!xf_existfile(targetdir))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Folder %s doesn't exist"), targetdir.text());
        return 0;
    }

    // Target parent directory is not a directory
    if (!xf_isdirectory(targetdir))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("%s is not a folder"), targetdir.text());
        return 0;
    }

    if ((command == "copy" || command == "move") && xf_hasTransferStarter())
    {
        std::vector<TransferItem> items;
        for (const FXString& path : sourcePaths) items.push_back(TransferItem(path, target));
        return xf_startTransfer(this, command == "copy" ? COPY : MOVE, items) ? 1 : 0;
    }

    // Current and next panel
    FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
    FilePanel* nextpanel = ((XFileExplorer*)mainWindow)->getNextPanel();

    FXString hsourcesize;
    FXulong sourcesize = 0, tstart = 0;

    // One source
    File* f;
    int ret;
    f = NULL;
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
            f = new File(this, _("Copy Files"), COPY);
            f->create();

            // Get total source size and start time
            hsourcesize = f->sourcesize(source, &sourcesize);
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

            // An error has occurred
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
            f = new File(this, _("Rename Files"), RENAME);
            f->create();
            FXString renamed;
            ret = f->rename(source, target, &renamed);

            // If file is located at trash location, try to also remove or rename the corresponding trashinfo if it exists
            // Do it silently and don't report any error if it fails
            FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
            if (use_trash_can && !renamed.empty() && (source.left(trashfileslocation.length()) == trashfileslocation))
            {
                if (!xf_renametrashinfo(source, renamed))
                {
                    xf_cleanuptrashinfo(source);
                }
            }
        }
        else if (command == "move")
        {
            f = new File(this, _("Move Files"), MOVE);
            f->create();

            // Get total source size and start time
            hsourcesize = f->sourcesize(src, &sourcesize);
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

            // An error has occurred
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
            f = new File(this, _("Symlink"), SYMLINK);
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
    // Note : rename cannot be used in this case!
    else if (num > 1)
    {
        // Wait cursor
        getApp()->beginWaitCursor();

        // File object
        if (command == "copy")
        {
            f = new File(this, _("Copy Files"), COPY);
            f->create();

            // Get total source size and start time
            hsourcesize = f->sourcesize(src, &sourcesize);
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
            f = new File(this, _("Move Files"), MOVE);
            f->create();

            // Get total source size and start time
            hsourcesize = f->sourcesize(src, &sourcesize);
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
            f = new File(this, _("Symlink"), SYMLINK);
            f->create();
        }
        // Shouldn't happen
        else
        {
            exit(EXIT_FAILURE);
        }

        if (f == NULL)
        {
            fprintf(stderr, "%s::onCmdDirMan: NULL pointer specified.\n", getClassName());
            exit(EXIT_FAILURE);
        }

        // Initialize file list stop refresh timer and flag
        stopListRefresh = false;
        getApp()->addTimeout(this, ID_STOP_LIST_REFRESH_TIMER, STOP_LIST_REFRESH_INTERVAL);

        // Loop on the multiple files
        for (int i = 0; i < num; i++)
        {
            // Stop refreshing the file list and directory size if file operation is long and has many files
            // This avoids flickering and speeds up things a bit
            if (stopListRefresh && (i > STOP_LIST_REFRESH_NBMAX))
            {
                // Force a last refresh if current panel is destination
                if (currentpanel->getDirectory() == targetdir)
                {
                    currentpanel->getList()->onCmdRefresh(0, 0, 0);
                }

                // Force a last refresh if next panel is destination
                if (nextpanel->getDirectory() == targetdir)
                {
                    nextpanel->getList()->onCmdRefresh(0, 0, 0);
                }

                // Tell the file list to not refresh anymore
                currentpanel->setAllowRefresh(false);
                nextpanel->setAllowRefresh(false);

                // Avoid to refresh the dirsize
                setAllowDirsizeRefresh(false);

                // Don't need to stop again
                stopListRefresh = false;
            }

            // Individual source file
            //~ source = src.section('\n', i);

            // NB: src string is altered by strtok()
            char* token;
            (i == 0 ? token = strtok((char*)src.text(), "\n") : token = strtok(NULL, "\n"));
            source = FXString(token);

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

                    // An error has occurred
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
                        ret = f->fmove(source, trashtarget);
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

                    // An error has occurred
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

                    // An error has occurred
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
        currentpanel->setAllowRefresh(true);
        nextpanel->setAllowRefresh(true);
        setAllowDirsizeRefresh(true);

        getApp()->endWaitCursor();
        delete f;
    }

    // Refresh the path link and the directory list
    currentpanel->updatePath();
    dirlist->handle(this, FXSEL(SEL_COMMAND, DirList::ID_REFRESH), NULL);
    return 1;
}


// Delete directory
long DirPanel::onCmdDirDelete(FXObject*, FXSelector, void*)
{
    // Current item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();
    FXString pathname = dirlist->getItemPathname((DirItem*)item);
    return deleteDirectory(pathname, false);
}

long DirPanel::deleteDirectory(const FXString& pathname, FXbool confirmed)
{
    FXString parentdir = FXPath::directory(pathname);

    // If we don't have permission to write to the parent directory
    if (!xf_iswritable(parentdir))
    {
        MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"), parentdir.text());
        return 0;
    }

    FXbool confirm_del = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_delete", true);
    FXbool confirm_del_emptydir = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_delete_emptydir", true);

    if (confirm_del && !confirmed)
    {
        FXString message;
        message.format(_("Definitively delete folder %s ?"), pathname.text());
        MessageBox box(this, _("Confirm Delete"), message, bigdeletepermicon,
                       BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);
        if (box.execute(PLACEMENT_CURSOR) != BOX_CLICKED_OK)
        {
            return 0;
        }
    }

    // File object
    File* f = new File(this, _("Delete files"), DELETE);
    f->create();

    // Confirm empty directory deletion
    if (confirm_del & confirm_del_emptydir)
    {
        if ((xf_isemptydir(pathname) == 0) && !xf_islink(pathname))
        {
            // Dialog to confirm file deletion
            f->hideProgressDialog();
            FXString msg;
            msg.format(_("Folder %s is not empty, delete it anyway?"), pathname.text());
            MessageBox box(this, _("Confirm Delete"), msg, bigdeletepermicon,
                           BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);
            if (box.execute(PLACEMENT_CURSOR) == BOX_CLICKED_CANCEL)
            {
                goto end;
            }
            f->showProgressDialog();
        }
    }

    // If we don't have permission to write to the directory
    if (!xf_iswritable(pathname))
    {
        // Dialog to confirm directory deletion
        f->hideProgressDialog();
        FXString msg;
        msg.format(_("Folder %s is write-protected, definitively delete it anyway?"), pathname.text());
        MessageBox box(this, _("Confirm Delete"), msg, bigerroricon, BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);
        FXuint answer = box.execute(PLACEMENT_OWNER);
        if (answer == BOX_CLICKED_OK)
        {
            f->showProgressDialog();
            f->remove(pathname);

            // If action is cancelled in progress dialog
            if (f->isCancelled())
            {
                f->hideProgressDialog();
                MessageBox::warning(this, BOX_OK, _("Warning"), _("Delete folder operation cancelled!"));
            }

            // Return to parent directory in DirList and FileList
            dirlist->setDirectory(parentdir, true);
            ((XFileExplorer*)mainWindow)->getCurrentPanel()->setDirectory(parentdir);
            ((XFileExplorer*)mainWindow)->getCurrentPanel()->updatePath();
        }
    }
    // If we have permission to write
    else
    {
        f->remove(pathname);

        // If directory is located at trash location, try to also remove the trashinfo if it exists
        // Do it silently and don't report any error if it fails
        FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
        if (use_trash_can && (pathname.left(trashfileslocation.length()) == trashfileslocation))
        {
            xf_cleanuptrashinfo(pathname);
        }

        // If action is cancelled in progress dialog
        if (f->isCancelled())
        {
            f->hideProgressDialog();
            MessageBox::warning(this, BOX_OK, _("Warning"), _("Delete folder operation cancelled!"));
        }
        // Return to parent directory in DirList and FileList
        dirlist->setDirectory(parentdir, true);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->setDirectory(parentdir);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->updatePath();
    }

end:
    delete f;

    // Force DirPanel and FilePanel refresh
    setAllowDirsizeRefresh(true);
    dirlist->handle(this, FXSEL(SEL_COMMAND, DirList::ID_REFRESH), NULL);
    return 1;
}


// Move directory to trash can
long DirPanel::onCmdDirTrash(FXObject*, FXSelector, void*)
{
    // Current item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();
    FXString pathname = dirlist->getItemPathname((DirItem*)item);
    const vector_FXString paths = {pathname};
    TrashSelection selection = xf_trashselection(paths);
    if (selection != TrashSelection::Available)
    {
        if (xf_confirmtrashdelete(this, selection, paths))
            return deleteDirectory(pathname, true);
        return 0;
    }
    FXString parentdir = FXPath::directory(pathname);

    // If we don't have permission to write to the parent directory
    if (!xf_iswritable(parentdir))
    {
        MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't write to %s: Permission denied"), parentdir.text());
        return 0;
    }

    FXbool confirm_trash = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_trash", true);

    if (confirm_trash)
    {
        FXString message;
        message.format(_("Move folder %s to trash can?"), pathname.text());
        MessageBox box(this, _("Confirm Trash"), message, bigdeleteicon, BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);
        if (box.execute(PLACEMENT_CURSOR) != BOX_CLICKED_OK)
        {
            return 0;
        }
    }

    // File object
    File* f = new File(this, _("Move to Trash"), DELETE);
    f->create();

    // If we don't have permission to write to the directory
    if (!xf_iswritable(pathname))
    {
        // Dialog to confirm directory deletion
        f->hideProgressDialog();
        FXString str;
        str.format(_("Folder %s is write-protected, move it to trash can anyway?"), pathname.text());
        MessageBox box(this, _("Confirm Trash"), str, bigerroricon, BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);
        FXuint answer = box.execute(PLACEMENT_OWNER);
        if (answer == BOX_CLICKED_OK)
        {
            // Allow progress dialog
            f->showProgressDialog();

            // Trash files path name
            FXString itemtrashfiles, itemtrashinfo, itemtopdir;
            xf_trashfor(pathname, itemtrashfiles, itemtrashinfo, itemtopdir);
            FXString trashpathname = xf_create_trashpathname(pathname, itemtrashfiles);

            // Create trashinfo file
            if (xf_create_trashinfo(pathname, trashpathname, itemtrashfiles, itemtrashinfo, itemtopdir) != 0)
            {
                f->hideProgressDialog();
                MessageBox::error(this, BOX_OK, _("Error"),
                                  _("Cannot save restore information for %s"), pathname.text());
            }
            else
            {
                // Move file to trash files location
                int ret = f->fmove(pathname, trashpathname);

                // An error has occurred
                if (ret <= 0 || f->isCancelled())
                {
                    xf_cleanuptrashinfo(trashpathname);
                    if ((ret == 0) && !f->isCancelled())
                    {
                        f->hideProgressDialog();
                        MessageBox::error(this, BOX_OK, _("Error"),
                                          _("An error has occurred during the move to trash operation!"));
                    }
                }
            }

            // If action is cancelled in progress dialog
            if (f->isCancelled())
            {
                f->hideProgressDialog();
                MessageBox::warning(this, BOX_OK, _("Warning"), _("Move to trash folder operation cancelled!"));
            }

            // Return to parent directory in DirList and FileList
            dirlist->setDirectory(parentdir, true);
            ((XFileExplorer*)mainWindow)->getCurrentPanel()->setDirectory(parentdir);
            ((XFileExplorer*)mainWindow)->getCurrentPanel()->updatePath();
        }
    }
    // If we have permission to write
    else
    {
        // Trash files path name
        FXString itemtrashfiles, itemtrashinfo, itemtopdir;
        xf_trashfor(pathname, itemtrashfiles, itemtrashinfo, itemtopdir);
        FXString trashpathname = xf_create_trashpathname(pathname, itemtrashfiles);

        // Create trashinfo file
        if (xf_create_trashinfo(pathname, trashpathname, itemtrashfiles, itemtrashinfo, itemtopdir) != 0)
        {
            f->hideProgressDialog();
            MessageBox::error(this, BOX_OK, _("Error"), _("Cannot save restore information for %s"), pathname.text());
        }
        else
        {
            // Move file to trash files location
            int ret = f->fmove(pathname, trashpathname);

            // An error has occurred
            if (ret <= 0 || f->isCancelled())
            {
                xf_cleanuptrashinfo(trashpathname);
                if ((ret == 0) && !f->isCancelled())
                {
                    f->hideProgressDialog();
                    MessageBox::error(this, BOX_OK, _("Error"), _("An error has occurred during the move to trash operation!"));
                }
            }
        }

        // If action is cancelled in progress dialog
        if (f->isCancelled())
        {
            f->hideProgressDialog();
            MessageBox::warning(this, BOX_OK, _("Warning"), _("Move to trash folder operation cancelled!"));
        }
        // Return to parent directory in DirList and FileList
        dirlist->setDirectory(parentdir, true);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->setDirectory(parentdir);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->updatePath();
    }
    delete f;

    // Force DirPanel and FilePanel refresh
    setAllowDirsizeRefresh(true);
    dirlist->handle(this, FXSEL(SEL_COMMAND, DirList::ID_REFRESH), NULL);
    return 1;
}


// Restore directory from trash can
long DirPanel::onCmdDirRestore(FXObject*, FXSelector, void*)
{
    // Current item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();
    FXString pathname = dirlist->getItemPathname((DirItem*)item);
    FXString parentdir = FXPath::directory(pathname);
    FXbool confirm_trash = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_trash", true);

    // File object
    File* f = new File(this, _("Restore From Trash"), DELETE);

    f->create();

    TrashLocation trashLocation;
    FXString trashinfopathname, deleted;
    FXString origpathname = "";
    if (xf_trashlocation(pathname, trashLocation))
        xf_readtrashinfo(pathname, trashLocation, origpathname, deleted, trashinfopathname);

    // Confirm restore dialog
    if (confirm_trash)
    {
        FXString message;
        message.format(_("Restore folder %s to its original location %s ?"), FXPath::name(pathname).text(),
                       origpathname.text());
        f->hideProgressDialog();
        MessageBox box(this, _("Confirm Restore"), message, bigrestoreicon, BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);
        if (box.execute(PLACEMENT_CURSOR) != BOX_CLICKED_OK)
        {
            getApp()->endWaitCursor();
            delete f;
            return 0;
        }
        f->showProgressDialog();
    }

    // Bracket used because of a compilation problem with gotos
    {
        if (origpathname == "")
        {
            f->hideProgressDialog();
            MessageBox::error(this, BOX_OK, _("Error"), _("Restore information not available for %s"), pathname.text());
            goto end;
        }

        // If parent dir of the original location does not exist
        FXString origparentdir = FXPath::directory(origpathname);
        if (!xf_existfile(origparentdir))
        {
            // Ask the user if he wants to create it
            f->hideProgressDialog();
            FXString message;
            message.format(_("Parent folder %s does not exist, do you want to create it?"), origparentdir.text());
            MessageBox box(this, _("Confirm Restore"), message, bigrestoreicon,
                           BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);
            if (box.execute(PLACEMENT_CURSOR) != BOX_CLICKED_OK)
            {
                goto end;
            }
            else
            {
                f->showProgressDialog();
                errno = 0;
                int ret = xf_mkpath(origparentdir.text(), 0755);
                int errcode = errno;
                if (ret == -1)
                {
                    f->hideProgressDialog();
                    if (errcode)
                    {
                        MessageBox::error(this, BOX_OK, _("Error"), _("Can't create folder %s : %s"),
                                          origparentdir.text(), strerror(errcode));
                    }
                    else
                    {
                        MessageBox::error(this, BOX_OK, _("Error"), _("Can't create folder %s"), origparentdir.text());
                    }
                    goto end;
                }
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

        // If action is cancelled in progress dialog
        if (f->isCancelled())
        {
            f->hideProgressDialog();
            MessageBox::warning(this, BOX_OK, _("Warning"), _("Restore from trash file operation cancelled!"));
            goto end;
        }

        // Return to parent directory in DirList and FileList
        dirlist->setDirectory(parentdir, true);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->setDirectory(parentdir);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->updatePath();
    }

end:
    delete f;

    // Force DirPanel and FilePanel refresh
    setAllowDirsizeRefresh(true);
    dirlist->handle(this, FXSEL(SEL_COMMAND, DirList::ID_REFRESH), NULL);
    return 1;
}


// Create new directory
long DirPanel::onCmdNewDir(FXObject*, FXSelector, void*)
{
    // Current item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();

    FXString dirpath = dirlist->getItemPathname((DirItem*)item);

    if (dirpath != ROOTDIR)
    {
        dirpath += PATHSEPSTRING;
    }

    if (newdirdialog == NULL)
    {
        newdirdialog = new InputDialog(this, "", _("Create new folder:"), _("New Folder"), "", bigfoldernewicon);
    }
    newdirdialog->setText("");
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

        FXString dirname = dirpath + newdirdialog->getText();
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
                    MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't create folder %s : %s"),
                                      dirname.text(), strerror(errcode));
                }
                else
                {
                    MessageBox::error(getApp(), BOX_OK_SU, _("Error"), _("Can't create folder %s"), dirname.text());
                }
                return 0;
            }
        }
    }

    // Force dirpanel refresh
    dirlist->handle(this, FXSEL(SEL_COMMAND, DirList::ID_REFRESH), NULL);
    return 1;
}


// Run Terminal in the selected directory
long DirPanel::onCmdXTerm(FXObject*, FXSelector, void*)
{
    FXString terminal = xf_terminalprogram(getApp());
    if (terminal.empty() || !xf_existcommand(terminal))
    {
        MessageBox::warning(this, BOX_OK, _("Warning"),
                            _("Terminal unavailable. Please select a terminal in Preferences."));
        return 0;
    }
    DirItem* item = (DirItem*)dirlist->getCurrentItem();
    if (!item)
    {
        return 0;
    }
    FXString buf = dirlist->getItemPathname((DirItem*)item);
    FXString cmd = xf_terminalcommand(terminal, buf);
    getApp()->beginWaitCursor();
#ifdef STARTUP_NOTIFICATION
    int ret = runcmd(cmd, terminal.before(' '), buf, startlocation, false, "");
#else
    int ret = runcmd(cmd, buf, startlocation);
#endif
    getApp()->endWaitCursor();
    if (ret < 0)
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Can't execute command %s"), cmd.text());
        return 0;
    }

    return 1;
}


#if defined(linux)
// Mount/Unmount directory
long DirPanel::onCmdMount(FXObject*, FXSelector sel, void*)
{
    int ret;
    int mountResult;
    FXString cmd, msg, msgwait;
    FXuint op;
    File* f;

    // Current item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();
    FXString dir = dirlist->getItemPathname((DirItem*)item);
    if (sidebarContext && sidebarContext->kind == SidebarItem::DEVICE)
    {
        dir = sidebarContext->path;
    }

    if (FXSELID(sel) == ID_MOUNT && mountslist && mountslist->disconnected(dir))
    {
        return openDevice(dir);
    }

    if (FXSELID(sel) == ID_UMOUNT && xf_protectedmount(dir))
    {
        MessageBox::warning(this, BOX_OK, _("Unmount"), _("Root and Home cannot be unmounted."));
        return 1;
    }

    // Plugged-in drive that is not mounted, or a drive mounted by the desktop
    if (dir.left(5) == "/dev/")
    {
        return FXSELID(sel) == ID_MOUNT ? openDevice(dir) : 1;
    }
    if (FXSELID(sel) == ID_UMOUNT && xf_mountsource(dir).left(5) == "/dev/")
    {
        return unmountRemovable(dir, false);
    }

    // GVFS mount directory
    FXString gvfsdir = "/run/user/" + FXStringVal(FXSystem::user()) + "/gvfs";

    // GVFS mount name
    FXString gvfsname = FXPath::name(dir);

    if (FXPath::directory(dir) == gvfsdir)
    {
        // GVFS mount URI
        FXString mounturi = "";

        // Get mount type
        FXString mounttype = gvfsname.before(':');

        // Samba share
        if (mounttype == "smb-share")
        {
            FXString tmp;
            int pos = 0;

            // Domain name
            FXString domain;
            pos = gvfsname.find("domain=");
            if (pos < 0)
            {
                domain = "";
            }
            else
            {
                pos += 7;
                tmp = gvfsname.right(gvfsname.length() - pos);
                domain = tmp.before(',');
            }

            // User name
            FXString user;
            pos = gvfsname.find("user=");
            if (pos < 0)
            {
                user = "";
            }
            else
            {
                pos += 5;
                tmp = gvfsname.right(gvfsname.length() - pos);
                user = tmp.before(',');
            }

            // Server name
            FXString server;
            pos = gvfsname.find("server=");
            if (pos < 0)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't find server name"));
                return 0;
            }
            else
            {
                pos += 7;
                tmp = gvfsname.right(gvfsname.length() - pos);
                server = tmp.before(',');
            }

            // Share name
            FXString share;
            pos = gvfsname.find("share=");
            if (pos < 0)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't find share name"));
                return 0;
            }
            else
            {
                pos += 6;
                tmp = gvfsname.right(gvfsname.length() - pos);
                share = tmp.before(',');
            }

            // Build mount URI
            if (domain != "")
            {
                domain += ";";
            }
            if (user != "")
            {
                user += "@";
            }
            server += "/";
            share += "/";

            mounturi = "'smb://" + domain + user + server + share + "'";
        }

        // SSH mount
        if (mounttype == "sftp")
        {
            FXString tmp;
            int pos = 0;

            // Host name
            FXString host;
            pos = gvfsname.find("host=") + 5;
            if (pos < 0)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't find server name"));
                return 0;
            }
            else
            {
                tmp = gvfsname.right(gvfsname.length() - pos);
                host = tmp.before(',');
            }

            // Port
            FXString port = "";
            pos = gvfsname.find("port=") + 5;
            if (pos != -1)
            {
                tmp = gvfsname.right(gvfsname.length() - pos);
                port = tmp.before(',');
            }

            // User name
            FXString user;
            pos = gvfsname.find("user=") + 5;
            if (pos < 0)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't find user name"));
                return 0;
            }
            else
            {
                tmp = gvfsname.right(gvfsname.length() - pos);
                user = tmp.before(',');
            }

            // Build mount URI
            user += "@";
            if (port == "")
            {
                mounturi = "'sftp://" + user + host + "'";
            }
            else
            {
                mounturi = "'sftp://" + user + host + ":" + port + "'";
            }
        }

        // MTP device
        if (mounttype == "mtp" || mounttype == "afc")
        {
            mounturi = "'" + xf_gvfsmounturi(dir) + "'";
        }

        // Select command and set appropriate message
        if (FXSELID(sel) == ID_MOUNT)
        {
            op = MOUNT;
            msg = _("Mount file system...");
            msgwait = _("Volume busy, please wait while mounting folder:");
            cmd = "gio mount ";
        }
        else
        {
            op = UNMOUNT;
            msg = _("Unmount file system...");
            msgwait = _("Volume busy, please wait while unmounting folder:");
            cmd = "gio mount -u ";
        }
        cmd += mounturi;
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
        mountResult = f->mount(dir, msgwait, cmd);
        ret = chdir(startlocation.text());

        if (ret < 0)
        {
            int errcode = errno;
            if (errcode)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s: %s"),
                                  startlocation.text(), strerror(errcode));
            }
            else
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s"), startlocation.text());
            }

            delete f;
            getApp()->endWaitCursor();
            return 0;
        }

        getApp()->endWaitCursor();
        delete f;
    }
    // MTAB mount
    else
    {
        // If symbolic link
        if (xf_islink(dir))
        {
            dir = FXFile::symlink(dir);
        }

        // Select the command and set the appropriate message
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
        mountResult = f->mount(dir, msgwait, cmd);
        ret = chdir(startlocation.text());

        if (ret < 0)
        {
            int errcode = errno;
            if (errcode)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s: %s"),
                                  startlocation.text(), strerror(errcode));
            }
            else
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't enter folder %s"), startlocation.text());
            }

            delete f;
            getApp()->endWaitCursor();
            return 0;
        }

        getApp()->endWaitCursor();
        delete f;
    }

    if (mountResult < 0) return 0;

    // If unmount, return to start location
    if (FXSELID(sel) == ID_UMOUNT && xf_gvfsmount(dir).empty())
    {
        dirlist->setDirectory(startlocation, true);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->setDirectory(startlocation);
        ((XFileExplorer*)mainWindow)->getCurrentPanel()->updatePath();        
    }

    // Force dirpanel refresh
    dirlist->handle(this, FXSEL(SEL_COMMAND, DirList::ID_REFRESH), NULL);

    return 1;
}


// Update the Mount menu item
long DirPanel::onUpdMount(FXObject* sender, FXSelector sel, void*)
{
    // Current item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();
    FXString dir = dirlist->getItemPathname((DirItem*)item);
    if (sidebarContext && sidebarContext->kind == SidebarItem::DEVICE)
    {
        dir = sidebarContext->path;
    }

    if ((fsdevices->find(dir.text()) && !mtdevices->find(dir.text())) || dir.left(5) == "/dev/" ||
        (mountslist && mountslist->disconnected(dir)))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Update the Unmount menu item
long DirPanel::onUpdUnmount(FXObject* sender, FXSelector sel, void*)
{
    // Current item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();
    FXString dir = dirlist->getItemPathname((DirItem*)item);
    if (sidebarContext && sidebarContext->kind == SidebarItem::DEVICE)
    {
        dir = sidebarContext->path;
    }

    // GVFS directory
    FXString gvfsdir = "/run/user/" + FXStringVal(FXSystem::user()) + "/gvfs";

    if (!xf_protectedmount(dir) && !(mountslist && mountslist->disconnected(dir)) &&
        ((FXPath::directory(dir) == gvfsdir) || mtdevices->find(dir.text())))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Drives listed in the sidebar that are plugged in but not mounted
FXString DirPanel::focusedDevice() const
{
    SidebarItem* item = static_cast<SidebarItem*>(sidebar->getCurrentItem());
    return item && item->isSelected() && item->kind == SidebarItem::DEVICE ? item->path : FXString::null;
}

FXbool DirPanel::disconnectedDevice(const FXString& path) const
{
    return mountslist && mountslist->disconnected(path);
}


FXMenuPane* DirPanel::appendTreeIconSizeMenu(FXMenuPane* parent)
{
    // The caller owns the returned pane: it must outlive the cascade created here and be freed
    // only after the pane that holds that cascade (M-053).
    FXMenuPane* sizes = new FXMenuPane(this);
    new FXMenuRadio(sizes, _("16 px"), this, ID_TREE_ICON_SIZE_16);
    new FXMenuRadio(sizes, _("24 px"), this, ID_TREE_ICON_SIZE_24);
    new FXMenuRadio(sizes, _("32 px"), this, ID_TREE_ICON_SIZE_32);
    new FXMenuCascade(parent, _("Tree and Places Icon Size"), minitreeicon, sizes);
    return sizes;
}


long DirPanel::onCmdTreeIconSize(FXObject*, FXSelector sel, void*)
{
    const FXint size = 16 + (FXSELID(sel) - ID_TREE_ICON_SIZE_16) * 8;
    getApp()->reg().writeIntEntry("SETTINGS", "treepaniconsize", size);
    setIconSize(size);
    return 1;
}


long DirPanel::onUpdTreeIconSize(FXObject* sender, FXSelector sel, void*)
{
    const FXint size = 16 + (FXSELID(sel) - ID_TREE_ICON_SIZE_16) * 8;
    const FXbool checked = xf_toolbariconsize(getApp(), "treepaniconsize") == size;
    sender->handle(this, FXSEL(SEL_COMMAND, checked ? ID_CHECK : ID_UNCHECK), NULL);
    return 1;
}

long DirPanel::onCmdTreeZoom(FXObject*, FXSelector sel, void*)
{
    const FXint delta = FXSELID(sel) == ID_TREE_ZOOM_RESET ? 0 :
                        FXSELID(sel) == ID_TREE_ZOOM_IN ? 1 : -1;
    zoomTreePanel(delta);
    return 1;
}

long DirPanel::onUpdTreeZoom(FXObject* sender, FXSelector sel, void*)
{
    const FXint step = FXCLAMP(-3, getApp()->reg().readIntEntry("SETTINGS", "tree_pan_zoom_step", 0), 3);
    const FXint id = FXSELID(sel);
    const FXbool enabled = id == ID_TREE_ZOOM_RESET ? step != 0 :
                           id == ID_TREE_ZOOM_IN ? step < 3 : step > -3;
    sender->handle(this, FXSEL(SEL_COMMAND, enabled ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}

void DirPanel::zoomTreePanel(FXint delta)
{
    FXint step = FXCLAMP(-3, getApp()->reg().readIntEntry("SETTINGS", "tree_pan_zoom_step", 0) + delta, 3);
    if (delta == 0) step = 0;
    getApp()->reg().writeIntEntry("SETTINGS", "tree_pan_zoom_step", step);
    setIconSize(xf_toolbariconsize(getApp(), "treepaniconsize"));
}


void DirPanel::setIconSize(FXint size)
{
    size = xf_zoomiconsize(size, getApp()->reg().readIntEntry("SETTINGS", "tree_pan_zoom_step", 0));
    if (dirlist) dirlist->setIconSize(size);
    SidebarTree::clearIconCache();
    if (sidebar)
    {
        sidebar->recalc();
        sidebar->update();
    }
    if (placesViewFrame) placesViewFrame->recalc();
}

void DirPanel::unmountedDevices(std::vector<FXString>& labels, std::vector<FXString>& devices)
{
    labels.clear();
    devices.clear();
    if (!mountslist)
    {
        return;
    }
    for (FXint i = 0; i < mountslist->getNumItems(); i++)
    {
        FXString name = mountslist->getItemText(i);
        FXString path = mountslist->getItemPathname(name);
        if (path.left(5) == "/dev/")
        {
            labels.push_back(name);
            devices.push_back(path);
        }
    }
}


// Run a udisksctl command with the progress dialog; returns its output and exit status
static int runDiskCommand(FXWindow* owner, FXuint op, const FXString& title, const FXString& device,
                          const FXString& args, FXString& output)
{
    // Long timeout: mounting an internal disk may wait for a password dialog
    FXString cmd = xf_hostcommand("timeout -k 2 120 udisksctl " + args + " </dev/null") + " 2>&1";
    int status = -1;
    File* f = new File(owner, title.text(), op);
    f->create();
    owner->getApp()->beginWaitCursor();
    f->mount(device, _("Please wait..."), cmd, &output, &status);
    owner->getApp()->endWaitCursor();
    delete f;
    output.trim();
    appLog(status == 0 ? APP_LOG_FILE_OPERATIONS : APP_LOG_ERRORS, "disk-command",
           "udisksctl " + args + " status=" + FXStringVal(status) + " " + output);
    return status;
}

#if defined(linux)
class PhoneMountDialog : public DialogBox
{
    FXDECLARE(PhoneMountDialog)
protected:
    PhoneMountDialog() {}
private:
    int channel = -1;
    FXLabel* status = NULL;
    FXButton* cancel = NULL;
    FXString buffer;
    FXString localpath;
    FXString problem;
    FXString lastWarning;
    FXbool cancelling = false;
    FXbool opening = false;
    FXbool cancelled = false;
    FXbool finished = false;

    void finish()
    {
        if (finished) return;
        finished = true;
        getApp()->removeTimeout(this, ID_CANCEL_TIMEOUT);
        if (channel >= 0)
        {
            getApp()->removeInput(channel, INPUT_READ);
            ::close(channel);
            channel = -1;
        }
        getApp()->stopModal(this, true);
        hide();
    }

    FXbool sendCommand(char command)
    {
        ssize_t result;
        do result = send(channel, &command, 1, MSG_NOSIGNAL);
        while (result < 0 && errno == EINTR);
        if (result == 1) return true;
        problem = cancelling ?
                  _("Cancellation could not be confirmed. The phone may still mount; check Devices.") :
                  FXString(_("The phone mount helper stopped unexpectedly: ")) + strerror(errno);
        finish();
        return false;
    }

public:
    enum { ID_READ = DialogBox::ID_LAST, ID_CANCEL_TIMEOUT, ID_LAST };
    PhoneMountDialog(FXWindow* owner, const FXString& device) :
        DialogBox(owner, _("Waiting for phone"), DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE)
    {
        FXVerticalFrame* content = new FXVerticalFrame(this, LAYOUT_FILL_X | LAYOUT_FILL_Y, 0, 0, 0, 0, 0, 0, 0, 0);
        FXHorizontalFrame* info = new FXHorizontalFrame(content, LAYOUT_FILL_X | LAYOUT_FILL_Y,
                                                        0, 0, 0, 0, 16, 16, 16, 12, 16, 0);
        new FXLabel(info, FXString::null, biginfoicon, LAYOUT_TOP | LAYOUT_LEFT);
        FXVerticalFrame* text = new FXVerticalFrame(info, LAYOUT_FILL_X | LAYOUT_FILL_Y, 0, 0, 0, 0, 0, 0, 0, 0, 0, 10);
        new FXLabel(text, _("Allow access on your phone to continue."), NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
        new FXLabel(text, _("1.  Unlock the phone.\n"
                            "2.  Allow access to its files when asked.\n"
                            "3.  On Android, choose USB \"File transfer\"."),
                    NULL, JUSTIFY_LEFT | LAYOUT_FILL_X, 0, 0, 0, 0, 12, 0, 0, 0);
        status = new FXLabel(text, FXString::null, NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
        new FXHorizontalSeparator(content, SEPARATOR_GROOVE | LAYOUT_FILL_X);
        FXHorizontalFrame* buttons = new DialogButtonBox(content, LAYOUT_FILL_X, 0, 0, 0, 0, 10, 10, 10, 10);
        cancel = new FXButton(buttons, _("&Cancel"), NULL, this, DialogBox::ID_CANCEL,
                              BUTTON_INITIAL | BUTTON_DEFAULT | FRAME_GROOVE | LAYOUT_RIGHT,
                              0, 0, 0, 0, 30, 30, 2, 2);

        int sockets[2];
        if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) != 0)
        {
            problem = strerror(errno);
            return;
        }
        for (int i = 0; i < 2; ++i)
        {
            if (sockets[i] > STDERR_FILENO) continue;
            int descriptor = fcntl(sockets[i], F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
            if (descriptor < 0)
            {
                problem = strerror(errno);
                ::close(sockets[0]);
                ::close(sockets[1]);
                return;
            }
            ::close(sockets[i]);
            sockets[i] = descriptor;
        }
        char executable[4096];
        ssize_t length = readlink("/proc/self/exe", executable, sizeof(executable) - 1);
        FXString helper = "swordfish-network";
        if (length > 0)
        {
            executable[length] = '\0';
            helper = FXPath::directory(executable) + "/swordfish-network";
        }
        FXString command = "exec " + xf_hostcommand(xf_quote(helper) + " --phone-mount " + xf_quote(device));
        pid_t child = fork();
        if (child == 0)
        {
            ::close(sockets[0]);
            if (dup2(sockets[1], STDIN_FILENO) < 0 || dup2(sockets[1], STDOUT_FILENO) < 0)
                _exit(126);
            ::close(sockets[1]);
            execl("/bin/sh", "sh", "-c", command.text(), static_cast<char*>(NULL));
            _exit(127);
        }
        int failure = errno;
        ::close(sockets[1]);
        if (child < 0)
        {
            ::close(sockets[0]);
            problem = strerror(failure);
            return;
        }
        channel = sockets[0];
        getApp()->addInput(channel, INPUT_READ, this, ID_READ);
    }

    ~PhoneMountDialog()
    {
        getApp()->removeTimeout(this, ID_CANCEL_TIMEOUT);
        if (channel >= 0)
        {
            getApp()->removeInput(channel, INPUT_READ);
            ::close(channel);
        }
    }

    FXbool run()
    {
        if (!problem.empty()) return false;
        // Size for the longest status so later updates never add scrollbars or hide Cancel.
        static const char* const statuses[] =
        {
            N_("Connecting to the phone..."),
            N_("Still waiting. Check the phone; details are in the application log."),
            N_("Phone connected. Waiting for its storage to become readable..."),
            N_("Opening phone..."),
            N_("Cancelling...")
        };
        create();
        FXint width = 0;
        for (const char* text : statuses)
        {
            status->setText(_(text));
            width = FXMAX(width, status->getDefaultWidth());
        }
        status->setText(_(statuses[0]));
        status->setLayoutHints(status->getLayoutHints() | LAYOUT_FIX_WIDTH);
        status->setWidth(width);
        resize(getDefaultWidth(), getDefaultHeight());
        execute(PLACEMENT_OWNER);
        return problem.empty() && !cancelled && opening;
    }

    // Growing is fine, but shrinking would bring back scrollbars that hide Cancel.
    virtual void create()
    {
        DialogBox::create();
        setDecorations(getDecorations() & ~DECOR_SHRINKABLE);
    }
    FXString path() const { return localpath; }
    FXString error() const { return problem; }
    FXbool wasCancelled() const { return cancelled; }

    long onCancel(FXObject*, FXSelector, void*)
    {
        if (cancelling || opening) return 1;
        cancelling = true;
        cancel->disable();
        status->setText(_("Cancelling..."));
        if (sendCommand('C')) getApp()->addTimeout(this, ID_CANCEL_TIMEOUT, 10000);
        return 1;
    }

    long onCancelTimeout(FXObject*, FXSelector, void*)
    {
        problem = _("Cancellation could not be confirmed. The phone may still mount; check Devices.");
        finish();
        return 1;
    }

    long onRead(FXObject*, FXSelector, void*)
    {
        if (finished) return 1;
        char bytes[4096];
        ssize_t count = read(channel, bytes, sizeof(bytes));
        if (count < 0 && errno == EINTR) return 1;
        if (count <= 0)
        {
            problem = cancelling ? _("Cancellation could not be confirmed. The phone may still mount; check Devices.") :
                                  _("The phone mount helper stopped unexpectedly.");
            finish();
            return 1;
        }
        buffer.append(bytes, count);
        if (buffer.length() > 65536)
        {
            problem = _("The phone mount helper returned invalid data.");
            finish();
            return 1;
        }
        FXint newline;
        while ((newline = buffer.find('\n')) >= 0)
        {
            FXString line = buffer.left(newline);
            buffer = buffer.mid(newline + 1, buffer.length() - newline - 1);
            FXString type = line.before('\t');
            FXString text;
            if (line.contains('\t') == 1)
            {
                gsize size = 0;
                guchar* decoded = g_base64_decode(line.after('\t').text(), &size);
                text = FXString(reinterpret_cast<char*>(decoded), size);
                g_free(decoded);
                if (strlen(text.text()) != size) type.clear();
            }
            if (type == "WAIT" && !text.empty())
            {
                if (text != lastWarning)
                {
                    appLog(APP_LOG_ERRORS, "phone-mount-wait", text);
                    lastWarning = text;
                }
                if (!cancelling && !opening)
                    status->setText(_("Still waiting. Check the phone; details are in the application log."));
            }
            else if (line == "STORAGE_WAIT")
            {
                if (!cancelling && !opening)
                    status->setText(_("Phone connected. Waiting for its storage to become readable..."));
            }
            else if (type == "READY" && !text.empty() && !cancelling && !opening)
            {
                if (xf_gvfsmount(text) != text)
                {
                    problem = _("The phone mount helper returned an invalid GVFS folder.");
                    finish();
                    return 1;
                }
                localpath = text;
                opening = true;
                cancel->disable();
                status->setText(_("Opening phone..."));
                if (!sendCommand('O')) return 1;
            }
            else if (type == "READY" && cancelling)
            {
                // The cancel request is already in transit.
            }
            else if (type == "OPEN" && opening && line == "OPEN")
            {
                finish();
                return 1;
            }
            else if (type == "CANCELLED" && cancelling && line == "CANCELLED")
            {
                cancelled = true;
                finish();
                return 1;
            }
            else if (type == "ERROR" && !text.empty())
            {
                problem = cancelling ?
                          FXString(_("Cancellation could not be confirmed. The phone may still mount or remain mounted:\n")) +
                          text : text;
                finish();
                return 1;
            }
            else
            {
                problem = _("The phone mount helper returned invalid data.");
                finish();
                return 1;
            }
        }
        return 1;
    }
};

FXDEFMAP(PhoneMountDialog) PhoneMountDialogMap[] =
{
    FXMAPFUNC(SEL_COMMAND, DialogBox::ID_CANCEL, PhoneMountDialog::onCancel),
    FXMAPFUNC(SEL_IO_READ, PhoneMountDialog::ID_READ, PhoneMountDialog::onRead),
    FXMAPFUNC(SEL_TIMEOUT, PhoneMountDialog::ID_CANCEL_TIMEOUT, PhoneMountDialog::onCancelTimeout)
};
FXIMPLEMENT(PhoneMountDialog, DialogBox, PhoneMountDialogMap, ARRAYNUMBER(PhoneMountDialogMap))
#endif


// Mount a plugged-in drive or reconnect a remembered share, then open it.
FXbool DirPanel::openDevice(const FXString& device)
{
#if defined(linux)
    if (device.left(6) == "mtp://" || device.left(6) == "afc://")
    {
        const FXString phone = device;
        PhoneMountDialog dialog(this, phone);
        if (!dialog.run())
        {
            if (!dialog.wasCancelled())
            {
                appLog(APP_LOG_ERRORS, "portable-device-mount-failed", phone + ": " + dialog.error());
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't open %s:\n\n%s"),
                                  phone.text(), dialog.error().text());
            }
            if (mountslist) mountslist->invalidate();
            return false;
        }
        FXString localpath = dialog.path();
        if (xf_gvfsmount(localpath) != localpath || !xf_isdirectory(localpath))
        {
            appLog(APP_LOG_ERRORS, "portable-device-mount-failed", phone + ": invalid GVFS path " + localpath);
            MessageBox::error(this, BOX_OK, _("Error"), _("The phone did not provide an accessible GVFS folder."));
            return false;
        }
        mountslist->invalidate();
        return static_cast<XFileExplorer*>(mainWindow)->getCurrentPanel()->navigatePane(localpath);
    }
#endif
    if (disconnectedDevice(device))
    {
        FilePanel* panel = static_cast<XFileExplorer*>(mainWindow)->getCurrentPanel();
        FXString localpath;
        if (panel->resolveNetworkPath(xf_gvfsmounturi(device), localpath) != 1) return false;
        mountslist->invalidate();
        return panel->navigatePane(localpath);
    }
    FXString mountpoint = xf_mountpointof(device);
    if (mountpoint.empty())
    {
        FXString output;
        int status = runDiskCommand(this, MOUNT, _("Mount file system..."), device,
                                    "mount -b " + xf_quote(device), output);
        mountpoint = xf_mountpointof(device);
        if (mountpoint.empty())
        {
            if (output.empty())
            {
                output.format(_("Command failed (exit status %d)."), status);
            }
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't mount %s:\n\n%s"), device.text(), output.text());
            return false;
        }
        if (mountslist)
        {
            mountslist->invalidate();
        }
    }
    return static_cast<XFileExplorer*>(mainWindow)->getCurrentPanel()->navigatePane(mountpoint);
}


// Unmount a desktop drive (and optionally power it off so it can be unplugged)
FXbool DirPanel::unmountRemovable(const FXString& location, FXbool eject)
{
    FXString mountedAt = location.left(5) == "/dev/" ? xf_mountpointof(location) : location;
    if (xf_protectedmount(location) || (!mountedAt.empty() && xf_protectedmount(mountedAt)))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Root and Home cannot be unmounted."));
        return false;
    }
    FXString device = location.left(5) == "/dev/" ? location : xf_mountsource(location);
    FXString mountpoint = location.left(5) == "/dev/" ? xf_mountpointof(location) : location;
    if (device.left(5) != "/dev/")
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Can't find the drive mounted at %s"), location.text());
        return false;
    }
    if (eject)
    {
        FXString ancestry;
        if (!xf_hotplugdevice(device) ||
            !xf_hostcommandoutput("timeout -k 1 5 lsblk -s -n -r -p -o NAME,TYPE " +
                                  xf_quote(device) + " </dev/null", ancestry))
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't identify a removable drive for %s"), device.text());
            return false;
        }
        FXString drive;
        for (FXint line = 0; line < ancestry.contains('\n') + 1; ++line)
        {
            FXString record = ancestry.section('\n', line).simplify();
            if (record.section(' ', 1) == "disk")
            {
                if (!drive.empty() && drive != record.section(' ', 0))
                {
                    MessageBox::error(this, BOX_OK, _("Error"), _("More than one physical drive backs %s"), device.text());
                    return false;
                }
                drive = record.section(' ', 0);
            }
        }
        FXString members;
        if (drive.left(5) != "/dev/" ||
            !xf_hostcommandoutput("timeout -k 1 5 lsblk -n -r -p -o NAME " + xf_quote(drive) + " </dev/null", members))
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't list the filesystems on %s"), device.text());
            return false;
        }
        std::set<FXString> nodes;
        for (FXint line = 0; line < members.contains('\n') + 1; ++line)
        {
            FXString node = members.section('\n', line).trim();
            if (node.left(5) == "/dev/") nodes.insert(node);
        }
        if (nodes.find(xf_realpath(device)) == nodes.end())
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("The drive inventory changed; try again."));
            return false;
        }
        std::vector<FXString> mountpoints;
        FILE* table = setmntent(MTAB_PATH, "r");
        if (!table)
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't read the mount table: %s"), strerror(errno));
            return false;
        }
        struct mntent* entry;
        while ((entry = getmntent(table)))
        {
            if (nodes.find(xf_realpath(entry->mnt_fsname)) != nodes.end()) mountpoints.push_back(entry->mnt_dir);
        }
        endmntent(table);
        for (const FXString& path : mountpoints)
        {
            if (xf_protectedmount(path))
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Root and Home cannot be unmounted."));
                return false;
            }
        }
        // Nested mounts must be released before their parents.
        std::sort(mountpoints.begin(), mountpoints.end(),
                  [](const FXString& a, const FXString& b) { return a.length() > b.length(); });
        for (const FXString& path : mountpoints)
        {
            if (!unmountRemovable(path, false)) return false;
        }
        FXString output;
        int status = runDiskCommand(this, UNMOUNT, _("Eject drive..."), drive,
                                    "power-off -b " + xf_quote(drive), output);
        if (mountslist) mountslist->invalidate();
        if (status != 0)
        {
            if (output.empty()) output.format(_("Command failed (exit status %d)."), status);
            MessageBox::error(this, BOX_OK, _("Error"),
                              _("%s could not be powered off:\n\n%s"), drive.text(), output.text());
            return false;
        }
        return true;
    }
    FXString output;
    UnmountTabGuard tabs(mainWindow, mountpoint);
    if (!mountpoint.empty())
    {
        // Swordfish's own tabs and working folder would keep the drive busy
        mainWindow->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_NETWORK_UNMOUNTED), (void*)&mountpoint);
        FXString cwd = FXSystem::getCurrentDirectory();
        if (cwd == mountpoint || cwd.left(mountpoint.length() + 1) == mountpoint + "/")
        {
            if (chdir(FXSystem::getHomeDirectory().text()) < 0)
            {
                appLog(APP_LOG_ERRORS, "unmount-chdir-failed", strerror(errno));
            }
        }
        int status = runDiskCommand(this, UNMOUNT, _("Unmount file system..."), mountpoint,
                                    "unmount -b " + xf_quote(device), output);
        if (status != 0 && !xf_mountpointof(device).empty() &&
            (output.find("DeviceBusy") >= 0 || output.find("target is busy") >= 0))
        {
            // Background readers just told to stop may need a moment to let go
            appLog(APP_LOG_FILE_OPERATIONS, "unmount-busy-retry", mountpoint);
            FXThread::sleep(1500000000);
            status = runDiskCommand(this, UNMOUNT, _("Unmount file system..."), mountpoint,
                                    "unmount -b " + xf_quote(device), output);
        }
        if (status != 0 || !xf_mountpointof(device).empty())
        {
            if (output.find("DeviceBusy") >= 0 || output.find("target is busy") >= 0)
            {
                FXString message = xf_devicebusy(mountpoint) + "\n\n" + output;
                MessageBox::error(this, BOX_OK, _("Error"), "%s", message.text());
            }
            else
            {
                if (output.empty())
                {
                    if (status == 0) output = _("The device is still mounted.");
                    else output.format(_("Command failed (exit status %d)."), status);
                }
                MessageBox::error(this, BOX_OK, _("Error"), _("Can't unmount %s:\n\n%s"), mountpoint.text(),
                                  output.text());
            }
            if (mountslist) mountslist->invalidate();
            return false;
        }
    }
    if (mountslist)
    {
        mountslist->invalidate();
    }
    tabs.commit();
    return true;
}


// Eject (unmount and power off) the drive under the context menu
long DirPanel::onCmdEject(FXObject*, FXSelector, void*)
{
    FXString path = sidebarContext && sidebarContext->kind == SidebarItem::DEVICE ?
                    sidebarContext->path : focusedDevice();
    if (path.empty()) path = dirlist->getItemPathname(static_cast<DirItem*>(dirlist->getCurrentItem()));
    FXString mountedUri = xf_gvfsmounturi(path);
    FXString mountedType = FXPath::name(xf_gvfsmount(path)).before(':');
    if (mountedType == "afc")
    {
        if (!mountslist->disconnected(path))
        {
            File operation(this, _("Unmount device..."), UNMOUNT);
            operation.create();
            if (operation.mount(path, _("Please wait..."), "") != 1) return 0;
        }
        if (mountslist) mountslist->invalidate();
        return 1;
    }
    if (!mountedUri.empty() && mountedType != "mtp")
    {
        if (!mountslist->disconnected(path))
        {
            File operation(this, _("Unmount file system..."), UNMOUNT);
            operation.create();
            if (operation.mount(path, _("Please wait..."), "") != 1) return 0;
        }
        // Forget only the sidebar connection, never credentials in the desktop keyring.
        sidebarContext = NULL;
        mountslist->forgetRemote(path);
        return 1;
    }
    FXString device = path.left(5) == "/dev/" ? path : xf_mountsource(path);
    if (!xf_hotplugdevice(device))
    {
        return 1;
    }
    return unmountRemovable(path, true);
}


// Eject is only for drives handled by the desktop disk service
long DirPanel::onUpdEject(FXObject* sender, FXSelector, void*)
{
    FXbool enable = false;
    FXString path = sidebarContext && sidebarContext->kind == SidebarItem::DEVICE ?
                    sidebarContext->path : focusedDevice();
    if (path.empty()) path = dirlist->getItemPathname(static_cast<DirItem*>(dirlist->getCurrentItem()));
    if (!xf_protectedmount(path))
    {
        FXString mountType = FXPath::name(xf_gvfsmount(path)).before(':');
        if (!xf_gvfsmounturi(path).empty() && mountType != "mtp" && mountType != "afc")
        {
            enable = true;
        }
        else if (path.left(5) == "/dev/")
        {
            enable = xf_hotplugdevice(path);
        }
        else if (xf_removablemount(path) == path)
        {
            enable = xf_hotplugdevice(xf_mountsource(path));
        }
    }
    sender->handle(this, FXSEL(SEL_COMMAND, enable ? FXWindow::ID_ENABLE : FXWindow::ID_DISABLE), NULL);
    return 1;
}

#endif


// Update the paste button
long DirPanel::onUpdPaste(FXObject* sender, FXSelector, void*)
{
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

        // Test if valid clipboard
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
long DirPanel::onUpdMenu(FXObject* sender, FXSelector, void*)
{
    // Name of the current selected item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();

    // There is no selected item
    if (item == NULL)
    {
        return 0;
    }

    // Path name of the selected item
    FXString dir = dirlist->getItemPathname(item);
    return 1;
}


// Update menu items and toolbar buttons that are related to file operations
long DirPanel::onUpdDirDelete(FXObject* sender, FXSelector, void*)
{
    // Name of the current selected item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();

    // There is no selected item
    if (item == NULL)
    {
        return 0;
    }

    // Path name of the selected item
    FXString dir = dirlist->getItemPathname(item);

    FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
    FXbool use_trash_bypass = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_bypass", false);
    if ((!use_trash_can) | use_trash_bypass)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Update menu items and toolbar buttons that are related to file operations
long DirPanel::onUpdDirTrash(FXObject* sender, FXSelector, void*)
{
    // Name of the current selected item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();

    // There is no selected item
    if (item == NULL)
    {
        return 0;
    }

    // Path name of the selected item
    FXString dir = dirlist->getItemPathname(item);

    // Disable move to trash menu if we are in trash can
    // or if the trash can directory is selected
    FXbool trashenable = true;
    FXString trashparentdir = trashlocation.rbefore('/');

    if (dir.left(trashlocation.length()) == trashlocation)
    {
        trashenable = false;
    }

    if (dir == trashparentdir)
    {
        trashenable = false;
    }

    FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
    if (use_trash_can && trashenable)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


long DirPanel::onUpdDirRestore(FXObject* sender, FXSelector, void*)
{
    // Name of the current selected item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();

    // There is no selected item
    if (item == NULL)
    {
        return 0;
    }

    // Path name of the selected item
    FXString dir = dirlist->getItemPathname(item);

    // Enable restore from trash menu if we are in trash can
    TrashLocation location;
    FXbool restoreenable = xf_trashlocation(dir, location) && dir != location.directory + "/files";

    FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
    if (use_trash_can && restoreenable)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Toggle dirsize refresh and force refresh if flag is true
void DirPanel::setAllowDirsizeRefresh(FXbool flag)
{
    allowDirsizeRefresh = flag;

    // Force refresh
    if (allowDirsizeRefresh)
    {
        curr_dirpath = "";
        onCmdDirsizeRefresh(0, 0, 0);
    }
}


// Refresh the directory size in the status bar
long DirPanel::onCmdDirsizeRefresh(FXObject* sender, FXSelector, void*)
{
    // Don't refresh if not allowed or window is minimized
    if (!allowDirsizeRefresh || ((FXTopWindow*)focuswindow)->isMinimized())
    {
        return 0;
    }

    FXulong dnsize = 0;
    char dsize[64];
    FXString hsize;

    // Name of the current selected item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();

    // There is no selected item
    if (item == NULL)
    {
        status->setText(_("Free space:"));
        return 0;
    }

    // Path name of the selected item (without trailing '/' except for the root path)
    FXString path = xf_filepath(dirlist->getItemPathname(item), "");

    // Compute free space only if something has changed in directory
    struct stat statbuf;
    if (xf_lstat(path.text(), &statbuf) == 0)
    {
        if (!((path == curr_dirpath) && (statbuf.st_mtime == curr_mtime)))
        {
            // Update curr directory mtime
            curr_mtime = statbuf.st_mtime;

            // Update curr directory path
            curr_dirpath = path;

            // Free space on file system
            struct statvfs info;

            if (::statvfs(path.text(), &info) != -1)
            {
                dnsize = info.f_bavail * info.f_frsize;

                // Size in human readable form
#if __WORDSIZE == 64
                snprintf(dsize, sizeof(dsize), "%lu", dnsize);
#else
                snprintf(dsize, sizeof(dsize), "%llu", dnsize);
#endif
                hsize = xf_humansize(dsize);
            }
            else
            {
                hsize = "";
            }

            // Refresh the status label
            FXString str = _("Free space:") + FXString(" ") + hsize;
            status->setText(str);
        }
    }

    // Reset timer again
    getApp()->addTimeout(this, ID_DIRSIZE_REFRESH, DIRSIZE_REFRESH_INTERVAL);

    // Important : returning 0 here avoids to continuously update the GUI!
    return 0;
}


// Update the path name in the Window title
long DirPanel::onUpdTitle(FXObject* sender, FXSelector, void*)
{
    // Name of the current selected item
    DirItem* item = (DirItem*)dirlist->getCurrentItem();

    // There is no selected item
    if (item == NULL)
    {
        mainWindow->setTitle("SwordFish - ");
        return 0;
    }

    // Path of the current directory in the file panel
    FilePanel* currentpanel = ((XFileExplorer*)mainWindow)->getCurrentPanel();
    FXString path = RemoteDirectory::titlePath(currentpanel->getDirectory());

    // Update the path in the window title
    if (getuid() == 0)
    {
        mainWindow->setTitle("SwordFish (root) - " + path);
    }
    else
    {
        mainWindow->setTitle("SwordFish - " + path);
    }

    return 1;
}


// Update dirsize refresh timer if the window gains focus
long DirPanel::onUpdDirsizeRefresh(FXObject*, FXSelector, void*)
{
    static FXbool prevMinimized = true;
    static FXbool minimized = true;

    prevMinimized = minimized;
    if (((FXTopWindow*)focuswindow)->isMinimized())
    {
        minimized = false;
    }
    else
    {
        minimized = true;
    }

    // Update timer if window is unminimized
    if ((prevMinimized == false) && (minimized == true))
    {
        onCmdDirsizeRefresh(0, 0, 0);
    }

    return 1;
}
