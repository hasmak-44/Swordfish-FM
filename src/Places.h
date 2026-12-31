#ifndef PLACES_H
#define PLACES_H

#include "xfeutils.h"
#include "icons.h"
#include "FileDict.h"
#include "BackgroundImage.h"
#include "FileList.h"
#include <map>
#include <set>
#include <vector>

class SidebarItem : public FXTreeItem
{
public:
    enum Kind { GROUP, PLACE, BOOKMARK, DEVICE, DIRECTORY, SERVER, REFRESH, NOTICE, TABGROUP, SERVICE };
    Kind kind;
    FXString path;
    FXString key;
    FXString tip;
    FXbool loaded = false;
    FXTime modified = 0;
    enum DeviceAction { NO_ACTION, UNMOUNT_DEVICE, MOUNT_DEVICE, EJECT_DEVICE };
    DeviceAction deviceAction = NO_ACTION;
    FXbool canEject = false;
    // Dimmed but still clickable, e.g. a network entry not confirmed by the latest search
    FXbool muted = false;
    virtual void draw(const FXTreeList* list, FXDC& dc, FXint x, FXint y, FXint w, FXint h) const;
    virtual FXint getWidth(const FXTreeList* list) const;
    virtual FXint getHeight(const FXTreeList* list) const;
    virtual FXint hitItem(const FXTreeList* list, FXint x, FXint y) const;
    FXbool deviceButtonsContainY(const FXTreeList* list, FXint y) const;
    SidebarItem(const FXString& text, FXIcon* icon, Kind type, const FXString& location = "",
                const FXString& name = "") :
        FXTreeItem(text, icon, icon), kind(type), path(location), key(name) {}
private:
    FXint textWidth(const FXTreeList* list) const;
    FXbool separateDeviceButtons(const FXTreeList* list) const;
    const std::vector<FXString>& wrappedLines(const FXTreeList* list) const;
    mutable FXint cachedWidth = -1;
    mutable FXint cachedFontHeight = -1;
    mutable FXint cachedTextWidth = -1;
    mutable const FXFont* cachedFont = NULL;
    mutable FXString cachedText;
    mutable std::vector<FXString> cachedLines;
};

struct SidebarDeviceRequest
{
    SidebarItem* item;
    SidebarItem::DeviceAction action;
};

class SidebarTree : public FXTreeList, public BackgroundImageOwner
{
    FXDECLARE(SidebarTree)
protected:
    SidebarTree() {}
    FXint clearance = 0;
    FXint wrapWidth = 0;
    FXint layoutWidth = 0;
    FXDragType tabType = 0;
    FXDragType uriType = 0;
    FXbool remoteBusy = false;
    FXString remoteError;
    FXString pressedDevice;
    SidebarItem::DeviceAction pressedAction = SidebarItem::NO_ACTION;
public:
    SidebarTree(FXComposite* parent, FXObject* target, FXSelector selector, FXuint opts);
    virtual FXint getContentHeight();
    virtual void layout();
    FXint getWrapWidth() const { return wrapWidth; }
    void setClearance(FXint value);
    long onExpandItem(FXObject*, FXSelector, void*);
    long onCollapseItem(FXObject*, FXSelector, void*);
    long onRemoteChanged(FXObject*, FXSelector, void*);
    long onQueryTip(FXObject*, FXSelector, void*);
    long onDevicePress(FXObject*, FXSelector, void*);
    long onDeviceRelease(FXObject*, FXSelector, void*);
    long onMouseWheel(FXObject*, FXSelector, void*);
    FXint deviceButtonLeft(FXbool eject = true) const;
    SidebarItem* deviceButtonAt(FXint x, FXint y) const;
    SidebarItem::DeviceAction deviceActionAt(FXint x, FXint y) const;
    FXSelector deviceActionSelector = 0;
    static void clearIconCache();

    // Diagnostics and regression use: how many scaled icon copies the sidebar shares
    static FXint scaledIconCacheSize();
    enum { ID_REMOTE_CHANGED = FXTreeList::ID_LAST };
    ~SidebarTree();
    long onDNDEnter(FXObject*, FXSelector, void*);
    long onDNDMotion(FXObject*, FXSelector, void*);
    long onDNDDrop(FXObject*, FXSelector, void*);
    class BookmarksList* bookmarks = NULL;
};

// A free-positioned overlay must not participate in the tree's layout.
class SidebarFrame : public FXPacker
{
    FXDECLARE(SidebarFrame)
protected:
    SidebarFrame() {}
public:
    SidebarTree* tree = NULL;
    class DirList* directoryTree = NULL;
    FXWindow* content = NULL;
    FXTabBook* tabs = NULL;
    FXVerticalFrame* overlay = NULL;
    SidebarFrame(FXComposite* parent);
    virtual FXint getDefaultWidth();
    virtual FXint getDefaultHeight();
    virtual void layout();
};


// Places list
class PlacesList : public FXList
{
    FXDECLARE(PlacesList)

protected:
    FXStringDict* places = NULL;        // String dictionary of places
    FXString desktopDirectory;

public:
    PlacesList(FXWindow*, FXComposite*, FXObject*, FXSelector, FXColor listbackcolor = FXRGB(255, 255, 255),
               FXColor listforecolor = FXRGB(0, 0, 0), FXuint opts = 0, int x = 0, int y = 0, int w = 0, int h = 0);
    PlacesList()
    {
    }
    virtual void create();
    ~PlacesList();
    FXString getDesktopDirectory() const
    {
        return desktopDirectory;
    }

    // Get current item name
    FXString getCurrentItem(void)
    {
        return getItemText(FXList::getCurrentItem());
    }

    // Get item path name
    FXString getItemPathname(FXString key)
    {
        return places->find(key.text());
    }

    // Deselect all items
    void deselectAll(void)
    {
        killSelection();
    }

    // Select item from key and set it current
    void setPlace(FXString&);

    // Display tooltip
    long onQueryTip(FXObject*, FXSelector, void*);
};


// Mount points list
class MountsList : public FXList
{
    FXDECLARE(MountsList)

protected:
    FXStringDict* mounts = NULL;          // String dictionary of mount points
    FXulong hash_prev = 0;
    FXString gvfsmounts_prev = "";
    FXString blocks_prev = "";
    vector_FXString previousVolumes;
    FXStringDict knownDevices;            // Block devices seen mounted on /media in this session
    std::map<FXString, FXString> knownRemotes;
    std::set<FXString> mountedRemotes;
    std::map<FXString, FXString> usbVolumes;
    std::map<FXString, FXString> pendingUsbVolumes;
    std::map<FXString, FXString> mountedUsbVolumes;         // URI -> GVFS local path (empty without FUSE)
    std::map<FXString, FXString> pendingMountedUsbVolumes;
    FXString usbStatus;
    FXString pendingUsbStatus;
    FXString usbBuffer;
    FXbool usbSnapshotInvalid = false;
    int usbFd = -1;
    pid_t usbPid = -1;

    void scan();
    void addMount(FXString, const FXString&, FXIcon*);
    static FXString gvfsMounts();
    static FXString blockDevices();
    void startUsbMonitor();
    void stopUsbMonitor();
    void setUsbStatus(const FXString&);

public:
    MountsList(FXWindow*, FXComposite*, FXObject*, FXSelector, FXColor listbackcolor = FXRGB(255, 255, 255),
               FXColor listforecolor = FXRGB(0, 0, 0), FXuint opts = 0, int x = 0, int y = 0, int w = 0, int h = 0);
    MountsList()
    {
    }
    virtual void create();
    ~MountsList();

    enum
    {
        ID_MOUNTS_REFRESH=FXList::ID_LAST,
        ID_USB_READ,
        ID_USB_RESTART,
        ID_USB_WATCHDOG,
        ID_LAST
    };

    // Get current item name
    FXString getCurrentItem(void)
    {
        return getItemText(FXList::getCurrentItem());
    }

    // Get item path name
    FXString getItemPathname(FXString key)
    {
        return mounts->find(key.text());
    }

    FXString getUsbStatus() const
    {
        return usbStatus;
    }

    FXbool hasPortableDevices() const
    {
        return !usbVolumes.empty();
    }

    // Deselect all items
    void deselectAll(void)
    {
        killSelection();
    }

    // Select item from key and set it current
    void setMount(FXString&);

    // Rescan on the next refresh
    void invalidate();
    FXbool disconnected(const FXString& path) const;
    void forgetRemote(const FXString& path);

    // Refresh mount points
    long onMountsRefresh(FXObject*, FXSelector, void*);
    long onUsbRead(FXObject*, FXSelector, void*);
    long onUsbRestart(FXObject*, FXSelector, void*);
    long onUsbWatchdog(FXObject*, FXSelector, void*);

    // Display tooltip
    long onQueryTip(FXObject*, FXSelector, void*);
};



// Bookmarks list
class BookmarksList : public FXList
{
    FXDECLARE(BookmarksList)

protected:
    FXuint nbBookmarks = 0;
    vector_FXString bookmarks;               // String vector of bookmarks
    double scalefrac = 1.0;                  // Icon scaling factor
    FileDict* associations = NULL;           // Association table
    FXDragType tabType = 0;                  // Tab dragged from a tab bar
    FXDragType uriType = 0;                  // Files dragged from a file list



public:
    BookmarksList(FXWindow*, FXComposite*, FXObject*, FXSelector, FXColor listbackcolor = FXRGB(255, 255, 255),
                  FXColor listforecolor = FXRGB(0, 0, 0), FXuint opts = 0, int x = 0, int y = 0, int w = 0, int h = 0);
    BookmarksList()
    {
    }
    virtual void create();
    ~BookmarksList();


    // Return bookmark name from index
    FXString getBookmarkName(FXuint index)
    {
        FXString data = bookmarks[index];

        return data.before(';', 1);
    }

    // Return bookmark pathname from index
    FXString getBookmarkPathname(FXuint index)
    {
        FXString data = bookmarks[index];

        FXString str = data.rbefore(';', 1);

        return xf_resolveportablepath(str.after(';', 1));
    }

    // Return bookmark icon path name from index
    FXString getBookmarkIconPathname(FXuint index)
    {
        FXString data = bookmarks[index];

        return xf_resolveportablepath(data.after(';', 2), true);
    }

    // Return bookmark name from data
    FXString getBookmarkName(FXString& data)
    {
        return data.before(';', 1);
    }

    // Return bookmark pathname from data
    FXString getBookmarkPathname(FXString& data)
    {
        FXString str = data.rbefore(';', 1);

        return xf_resolveportablepath(str.after(';', 1));
    }

    // Return bookmark icon pathname from data
    FXString getBookmarkIconPathname(FXString& data)
    {
        return xf_resolveportablepath(data.after(';', 2), true);
    }

    static FXString portableBookmarkData(const FXString&);

    // Append an item
    void appendItem(FXString&, FXString&, FXString&);

    // Remove an item
    void removeItem(const FXString&);

    // Remove all items
    void removeAllItems(void);

    // Get current item name
    FXString getCurrentItem(void)
    {
        return getItemText(FXList::getCurrentItem());
    }

    // Get item icon path name
    FXString getItemIconPathname(FXString name)
    {
        FXString iconpathname;

        for (FXuint i = 0; i < nbBookmarks; i++)
        {
            if (getBookmarkName(bookmarks[i]) == name)
            {
                iconpathname = getBookmarkIconPathname(bookmarks[i]);
                break;
            }
        }

        return iconpathname;
    }

    // Get item path name
    FXString getItemPathname(FXString name)
    {
        FXString pathname;

        for (FXuint i = 0; i < nbBookmarks; i++)
        {
            if (getBookmarkName(bookmarks[i]) == name)
            {
                pathname = getBookmarkPathname(bookmarks[i]);
                break;
            }
        }

        return pathname;
    }

    // Deselect all items
    void deselectAll(void)
    {
        killSelection();
    }

    // Select item from key and set it current
    void setBookmark(FXString&);

    // Modify bookmark
    int modifyBookmark(FXString&, FXString&, FXString&, FXString&, FXString&);

    // Append bookmark
    int appendBookmark(FXString&, FXString&, FXString&, const FileList::ColumnSizing* = NULL);

    // Move bookmark up
    void moveUp(FXString&);

    // Move bookmark down
    void moveDown(FXString&);

    // Display tooltip
    long onQueryTip(FXObject*, FXSelector, void*);

    // Bookmark tabs and folders dropped on the list
    long onDNDEnter(FXObject*, FXSelector, void*);
    long onDNDMotion(FXObject*, FXSelector, void*);
    long onDNDDrop(FXObject*, FXSelector, void*);
    int bookmarkFolder(const FXString&, const FileList::ColumnSizing* = NULL);
    void restoreColumnSizing(const FXString&, FileList*);
};

#endif
