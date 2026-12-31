#ifndef DIRPANEL_H
#define DIRPANEL_H
#include "DirList.h"
#include "Places.h"
#include "Properties.h"
#include "InputDialog.h"
#include "ArchInputDialog.h"
#include "BookmarkDialog.h"
#include "BrowseInputDialog.h"

#include <sys/types.h>
#include <sys/wait.h>
#include <set>
#include <utility>
#include <vector>


class DirPanel : public FXVerticalFrame
{
    FXDECLARE(DirPanel)
protected:
    DirList* dirlist = NULL;
    // Outcome of the last Expand Tree walk, for the diagnostics accessors and the regression suite (H-41)
    FXint walkRows = 0;
    FXint walkRefusals = 0;
    FXbool walkStopped = false;
    PlacesList* placeslist = NULL;
    MountsList* mountslist = NULL;
    BookmarksList* bookmarkslist = NULL;
    FXPacker* statusbar = NULL;
    FXLabel* status = NULL;
    SidebarFrame* placesViewFrame = NULL;
    SidebarFrame* previewFrame = NULL;
    SidebarTree* sidebar = NULL;
    SidebarItem* sidebarRoots[4] = {};
    FXString sidebarSignatures[4];
    SidebarItem* sidebarContext = NULL;
    FXbool sidebarPopupOpen = false;
    void createPlaces(FXWindow*, FXComposite*, FXColor, FXColor, FXuint);
    void syncSidebar();
    void highlightLocation();
    FXString highlightedPath;
    FXbool highlightStale = true;
    std::vector<FXString> tabGroupNames();
    FXVerticalFrame* previewOverlay = NULL;
    FXLabel* previewImageLabel = NULL;
    FXLabel* previewNameLabel = NULL;
    FXText* previewText = NULL;
    FXString previewPath;
    FXString previewSelection;
    FXString dismissedPreview;
    FXTime previewStamp = 0;
    FXlong previewSize = -1;
    FXint previewLimit = 0;
    FXulong previewRevision = 0;
    FXIcon* previewImage = NULL;
    struct NetworkServer
    {
        FXString key;
        FXString host;
        FXString name;
        FXString group;
        FXString sources;
        FXbool local;
        FXbool stale = false;
    };
    // Advertised non-SMB devices: ftp, sftp, media (UPnP/DLNA), printer, router
    struct NetworkService
    {
        FXString kind;
        FXString key;
        FXString address;
        FXString name;
        FXString url;
        FXString sources;
        FXbool stale = false;
    };
    FXButton* networkRefresh = NULL;
    std::vector<NetworkServer> networkServers;
    std::vector<NetworkService> networkServices;
    // "name (address)" of each interface the current search covers
    std::vector<FXString> networkInterfaces;
    FXString networkInterfaceSignature;
    FXbool networkInterfacesKnown = false;
    FXbool networkChangePending = false;
    FXbool networkSearched = false;
    FXuint networkWatchTicks = 0;
    FXint freshNetworkServers() const;
    FXint freshNetworkServices() const;
    void dropStaleNetworkResults();
    FXString networkFoundText() const;
    void openNetworkService(const FXString& kind, const FXString& url, const FXString& name);
    FXLabel* networkStatus = NULL;
    int networkReadFd = -1;
    pid_t networkPid = -1;
    int networkExitStatus = 0;
    FXbool networkExited = false;
    FXString networkLineBuffer;
    FXString networkError;
    FXString networkWarning;
    FXbool networkDone = false;
    FXbool networkInvalidEntries = false;
    FXbool networkDiscardingLine = false;
    void appendNetworkResult(FXString line);
    void startNetworkDiscovery();
    void finishNetworkDiscovery();
    void stopNetworkDiscovery();
    FXButton* activeicon = NULL;
    FXFrame* activebar = NULL;
    FXString trashlocation;
    FXString trashfileslocation;
    FXString trashinfolocation;
    FXString startlocation;
    FXDragType urilistType = 0;                    // Standard uri-list type
    FXDragType xfelistType = 0;                    // Xfe, Gnome and XFCE list type
    FXDragType kdelistType = 0;                    // KDE list type
    FXDragType utf8Type = 0;                       // UTF-8 text type
    FXbool clipboard_locked = false;               // Clipboard locked to prevent changes when viewing it
    InputDialog* newdirdialog = NULL;
    ArchInputDialog* archdialog = NULL;
    BrowseInputDialog* operationdialog = NULL;
    InputDialog* operationdialogrename = NULL;
    BookmarkDialog* addbookmarkdialog = NULL;
    BookmarkDialog* modifybookmarkdialog = NULL;
    FXbool fromPaste = false;
    FXWindow* focuswindow = NULL;
    TextLabel* paneltitle = NULL;                  // Panel title
    FXTabBook* tabbook = NULL;                     // Tab book
    FXbool isactive = false;                       // Flag to indicate is panel has keyboard focus
    FXbool stopListRefresh = false;                // To stop refreshing in some cases
    time_t curr_mtime = 0;                         // Current directory mtime
    FXString curr_dirpath;                         // Current directory path
    FXbool allowDirsizeRefresh = true;             // Allow or avoid directory size refresh
    FXuint dirpanel_mode = 0;                      // Panel type: 0 => places and tree, 1 => places only, 2 => tree only

    FXSplitter* splitter = NULL;                   // Splitter for mounts and bookmarks list

    FXuint single_click = SINGLE_CLICK_NONE;
    long deleteDirectory(const FXString& pathname, FXbool confirmed);

public:
    FXString getDesktopDirectory() const
    {
        return placeslist->getDesktopDirectory();
    }
    DirPanel(FXWindow* owner, FXComposite* p, FXColor listbackcolor = FXRGB(255, 255, 255),
             FXColor listforecolor = FXRGB(0, 0, 0), FXbool smoothscroll = true,
             FXuint opts = 0, int x = 0, int y = 0, int w = 0, int h = 0);

    DirPanel()
    {
    }

    virtual void create();

    ~DirPanel();
    enum
    {
        ID_FILELIST=FXVerticalFrame::ID_LAST,
        ID_STOP_LIST_REFRESH_TIMER,
        ID_BOOKMARKS,
        ID_PLACES,
        ID_MOUNTS,
        ID_EXPANDTREE,
        ID_TOGGLE_HIDDEN,
        ID_COLLAPSEDIR,
        ID_COLLAPSETREE,
        ID_PROPERTIES,
        ID_ARCHIVE,
        ID_DIR_COPY,
        ID_DIR_CUT,
        ID_DIR_COPYTO,
        ID_DIR_MOVETO,
        ID_DIR_RENAME,
        ID_DIR_SYMLINK,
        ID_DIR_DELETE,
        ID_DIR_TRASH,
        ID_DIR_RESTORE,
        ID_NEW_DIR,
        ID_XTERM,
        ID_COPY_CLIPBOARD,
        ID_COPYNAME_CLIPBOARD,
        ID_CUT_CLIPBOARD,
        ID_ADDCOPY_CLIPBOARD,
        ID_ADDCUT_CLIPBOARD,
        ID_PASTE_CLIPBOARD,
        ID_TOGGLE_PANEL,
        ID_TITLE,
        ID_DIRSIZE_REFRESH,
        ID_POPUP_MENU_DIRLIST,
        ID_POPUP_MENU_PLACES,
        ID_OPEN_PLACE_NEW_TAB,
        ID_OPEN_PLACE_NEW_WINDOW,
        ID_PLACE_PROPERTIES,
        ID_POPUP_MENU_MOUNTS,
        ID_OPEN_MOUNT_NEW_TAB,
        ID_OPEN_MOUNT_NEW_WINDOW,
        ID_MOUNT_PROPERTIES,
        ID_POPUP_MENU_BOOKMARKS,
        ID_OPEN_BOOKMARK_NEW_TAB,
        ID_OPEN_BOOKMARK_NEW_WINDOW,
        ID_MODIFY_BOOKMARK,
        ID_REMOVE_BOOKMARK,
        ID_BOOKMARK_PROPERTIES,
        ID_ADD_BOOKMARK,
        ID_MOVEUP_BOOKMARK,
        ID_MOVEDOWN_BOOKMARK,
#if defined(linux)
        ID_MOUNT,
        ID_UMOUNT,
        ID_EJECT,
#endif
        ID_TOGGLE_PLACES,
        ID_TOGGLE_MOUNTS,
        ID_TOGGLE_BOOKMARKS,
        ID_TOGGLE_NETWORK,
        ID_REFRESH_NETWORK,
        ID_NETWORK_READ,
        ID_NETWORK_TIMEOUT,
        ID_CLOSE_PREVIEW,
        ID_PREVIEW_LAYOUT,
        ID_SIDEBAR,
        ID_SIDEBAR_DEVICE_ACTION,
        ID_SIDEBAR_REFRESH,
        ID_SIDEBAR_OPEN_TAB,
        ID_SIDEBAR_PROPERTIES,
        ID_SIDEBAR_OPEN_GROUP,
        ID_SIDEBAR_OPEN_SERVICE,
        ID_SIDEBAR_PRINTER_SETTINGS,
        ID_SIDEBAR_RENAME_GROUP,
        ID_SIDEBAR_REMOVE_GROUP,
        ID_TREE_ICON_SIZE_16,
        ID_TREE_ICON_SIZE_24,
        ID_TREE_ICON_SIZE_32,
        ID_TREE_ZOOM_OUT,
        ID_TREE_ZOOM_RESET,
        ID_TREE_ZOOM_IN,
        ID_LAST,
    };
    // One Expand Tree or Collapse Tree walk (H-41). The walk remembers the identity of every
    // directory it has expanded, so following a symlink or a bind mount back into a directory that
    // was already expanded cannot grow the tree without end. It also counts the rows it considered
    // and refused, and the time it spent, so that a tree too large to expand at once ends in a
    // reported bound instead of an unresponsive window.
    struct DirWalk
    {
        std::set<std::pair<FXulong, FXulong>> visited;      // Directory identities already expanded
        FXint rows = 0;                                     // Rows the walk has considered
        FXint refused = 0;                                  // Rows the walk did not expand
        FXlong started = 0;                                 // Walk start, as FXThread::time()
        FXbool stopped = false;                             // A bound was reached, so the walk ended early
    };
    FXbool exploreDirectory(DirItem* item, DirWalk& walk, const FXint depth);
    long exploreUp(DirItem* item, const DirItem* rootitem, const int task, DirWalk& walk, const FXint depth);
    long exploreDown(DirItem* item, const DirItem* rootitem, const int task, DirWalk& walk, const FXint depth);

    // Diagnostics and regression use: how the last Expand Tree walk ended (H-41)
    FXint lastExpandTreeRows() const
    {
        return walkRows;
    }

    FXint lastExpandTreeRefusals() const
    {
        return walkRefusals;
    }

    FXbool lastExpandTreeStopped() const
    {
        return walkStopped;
    }

public:
    long onClipboardGained(FXObject*, FXSelector, void*);
    long onClipboardLost(FXObject*, FXSelector, void*);
    long onClipboardRequest(FXObject*, FXSelector, void*);
    long onCmdToggleHidden(FXObject*, FXSelector, void*);
    long onCmdToggleSection(FXObject*, FXSelector, void*);
    long onCmdRefreshNetwork(FXObject*, FXSelector, void*);
    long onReadNetwork(FXObject*, FXSelector, void*);
    long onNetworkTimeout(FXObject*, FXSelector, void*);
    long onCmdClosePreview(FXObject*, FXSelector, void*);
    long onCmdPreviewLayout(FXObject*, FXSelector, void*);
    long onSidebarActivate(FXObject*, FXSelector, void*);
    long onSidebarDeviceAction(FXObject*, FXSelector, void*);
    long onSidebarExpand(FXObject*, FXSelector, void*);
    long onSidebarPopup(FXObject*, FXSelector, void*);
    long onSidebarRefresh(FXObject*, FXSelector, void*);
    long onSidebarAction(FXObject*, FXSelector, void*);
    long onCmdSidebarService(FXObject*, FXSelector, void*);
    long onSidebarTabGroup(FXObject*, FXSelector, void*);
    long onUpdToggleHidden(FXObject*, FXSelector, void*);
    long onCmdPopupMenuDirList(FXObject*, FXSelector, void*);
    FXMenuPane* appendTreeIconSizeMenu(FXMenuPane*);
    long onCmdTreeIconSize(FXObject*, FXSelector, void*);
    long onUpdTreeIconSize(FXObject*, FXSelector, void*);
    long onCmdTreeZoom(FXObject*, FXSelector, void*);
    long onUpdTreeZoom(FXObject*, FXSelector, void*);
    void zoomTreePanel(FXint delta);
    long onExpandTree(FXObject*, FXSelector, void*);
    long onCollapseTree(FXObject*, FXSelector, void*);
    long onCmdProperties(FXObject*, FXSelector, void*);
    long onCmdAddToArch(FXObject*, FXSelector, void*);

    long onCmdPopupMenuPlaces(FXObject*, FXSelector, void*);
    long onCmdGotoPlace(FXObject*, FXSelector, void*);
    long onCmdOpenPlaceNewTab(FXObject*, FXSelector, void*);
    long onCmdOpenPlaceNewWindow(FXObject*, FXSelector, void*);
    long onCmdPlaceProperties(FXObject*, FXSelector, void*);
    long onUpdPlaces(FXObject*, FXSelector, void*);

    long onCmdPopupMenuMounts(FXObject*, FXSelector, void*);
    long onCmdGotoMount(FXObject*, FXSelector, void*);
    long onCmdOpenMountNewTab(FXObject*, FXSelector, void*);
    long onCmdOpenMountNewWindow(FXObject*, FXSelector, void*);
    long onCmdMountProperties(FXObject*, FXSelector, void*);
    long onUpdMounts(FXObject*, FXSelector, void*);

    long onCmdPopupMenuBookmarks(FXObject*, FXSelector, void*);
    long onCmdAddBookmark(FXObject*, FXSelector, void*);
    long onCmdOpenBookmarkNewTab(FXObject*, FXSelector, void*);
    long onCmdOpenBookmarkNewWindow(FXObject*, FXSelector, void*);
    long onCmdBookmarkProperties(FXObject*, FXSelector, void*);
    long onCmdModifyBookmark(FXObject*, FXSelector, void*);
    long onCmdRemoveBookmark(FXObject*, FXSelector, void*);
    long onCmdGotoBookmark(FXObject*, FXSelector, void*);
    long onCmdMoveUpBookmark(FXObject*, FXSelector, void*);
    long onCmdMoveDownBookmark(FXObject*, FXSelector, void*);
    long onUpdMoveUpBookmark(FXObject*, FXSelector, void*);
    long onUpdMoveDownBookmark(FXObject*, FXSelector, void*);
    long onUpdBookmarks(FXObject*, FXSelector, void*);

    long onCmdDirMan(FXObject*, FXSelector, void*);
    long onCmdDirDelete(FXObject*, FXSelector, void*);
    long onCmdDirTrash(FXObject*, FXSelector, void*);
    long onCmdDirRestore(FXObject*, FXSelector, void*);
    long onCmdNewDir(FXObject*, FXSelector, void*);
    long onCmdXTerm(FXObject*, FXSelector, void*);
    long onCmdCopyCut(FXObject*, FXSelector, void*);
    long onCmdCopyName(FXObject*, FXSelector sel, void*);
    long onCmdPaste(FXObject*, FXSelector, void*);
    long onUpdPaste(FXObject*, FXSelector, void*);
    long onCmdDirectory(FXObject*, FXSelector, void*);
    long onCmdTogglePanel(FXObject*, FXSelector sel, void*);
    long onCmdDirsizeRefresh(FXObject*, FXSelector, void*);

    long onUpdTogglePanel(FXObject*, FXSelector, void*);
    long onUpdMount(FXObject*, FXSelector, void*);
    long onUpdUnmount(FXObject*, FXSelector, void*);
    long onUpdMenu(FXObject*, FXSelector, void*);
    long onUpdDirTrash(FXObject*, FXSelector, void*);
    long onUpdDirRestore(FXObject*, FXSelector, void*);
    long onUpdDirDelete(FXObject*, FXSelector, void*);
    long onUpdTitle(FXObject*, FXSelector, void*);
    long onUpdStatus(FXObject*, FXSelector, void*);
    long onExpand(FXObject*, FXSelector, void*);
    long onKeyPress(FXObject*, FXSelector, void*);
    long onCmdFocus(FXObject*, FXSelector, void*);
    long onCmdStopListRefreshTimer(FXObject*, FXSelector, void*);
    long onUpdDirsizeRefresh(FXObject*, FXSelector, void*);

#if defined(linux)
    long onCmdMount(FXObject*, FXSelector, void*);
    long onCmdEject(FXObject*, FXSelector, void*);
    long onUpdEject(FXObject*, FXSelector, void*);
#endif

public:

#if defined(linux)
    // Drives handled through the desktop disk service (udisks)
    void unmountedDevices(std::vector<FXString>& labels, std::vector<FXString>& devices);
    FXString focusedDevice() const;
    FXbool disconnectedDevice(const FXString& path) const;
    FXbool openDevice(const FXString& device);
    FXbool unmountRemovable(const FXString& mountpoint, FXbool eject);
#endif

    void setActive();
    void setInactive();
    void showImagePreview(const FXString& pathname);
    FXbool handleNetworkExit(pid_t child, int status);
    // Sorted "name address" lines of the IPv4 interfaces discovery would search; searches again
    // once a change has been stable for one check, if the user already searched this session.
    void noteNetworkInterfaces(const FXString& signature);
    static FXString currentNetworkInterfaces();
    static FXString (*networkInterfaceSource)();

    // Toggle dirsize refresh and force refresh if flag is true
    void setAllowDirsizeRefresh(FXbool flag);

    // Change sort function
    void setSortFunc(FXTreeListSortFunc func)
    {
        dirlist->setSortFunc(func);
    }

    // Return sort function
    FXTreeListSortFunc getSortFunc() const
    {
        return dirlist->getSortFunc();
    }

    // Change default cursor
    void setDefaultCursor(FXCursor* cur)
    {
        dirlist->setDefaultCursor(cur);
        bookmarkslist->setDefaultCursor(cur);
    }

    // Set current directory
    void setDirectory(const FXString& pathname, FXbool notify = false)
    {
        if (pathname.left(6) == "smb://") return;
        dirlist->setDirectory(pathname, notify);
        sidebar->killSelection();
        for (FXTreeItem* node = sidebar->getFirstItem(); node; node = node->getBelow())
        {
            if (static_cast<SidebarItem*>(node)->path == pathname)
            {
                sidebar->setCurrentItem(node);
                sidebar->selectItem(node);
                break;
            }
        }
    }

    // Get current directory
    FXString getDirectory(void) const
    {
        return dirlist->getDirectory();
    }

    // Get current item
    DirItem* getCurrentItem(void) const
    {
        return (DirItem*)dirlist->getCurrentItem();
    }

    // Get current path name
    FXString getItemPathname(const DirItem* item) const
    {
        return dirlist->getItemPathname((DirItem*)item);
    }

    // Hidden files shown?
    FXbool shownHiddenFiles() const
    {
        return dirlist->shownHiddenFiles();
    }

    // Show hidden files
    void showHiddenFiles(FXbool shown)
    {
        dirlist->showHiddenFiles(shown);
    }

    // Set focus on list
    void setFocusOnList(void)
    {
        dirlist->setFocus();
    }

    // Is panel active?
    FXbool isActive(void)
    {
        return isactive;
    }

    // Force dir panel refresh
    void forceRefresh(void)
    {
        dirlist->onCmdRefresh(0, 0, 0);
    }

    DirList* getList(void)
    {
        return dirlist;
    }

    void setIconSize(FXint size);

#if defined(linux)
    // Force devices refresh
    void forceDevicesRefresh(void)
    {
        dirlist->onMtdevicesRefresh(0, 0, 0);
        dirlist->onUpdevicesRefresh(0, 0, 0);
    }

#endif

    // Toggle status bar
    void toggleStatusbar(void)
    {
        statusbar->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_TOGGLESHOWN), NULL);
    }

    // Get bookmarks list
    BookmarksList* getBookmarksList(void)
    {
        return bookmarkslist;
    }

    // Get number of bookmarks items
    int getNumBookmarks(void)
    {
        return bookmarkslist->getNumItems();
    }

    // Return bookmark item text at index
    FXString getBookmarkName(int index)
    {
        return bookmarkslist->getItemText(index);
    }

    // Return bookmark location
    FXString getBookmarkLocation(FXString key)
    {
        return bookmarkslist->getItemPathname(key);
    }

    // Return mounts list height
    FXuint getMountsHeight(void)
    {
        return mountslist ? mountslist->getHeight() : 200;
    }
};
#endif
