#ifndef FILELIST_H
#define FILELIST_H

#include <set>
#include <map>
#include <string>
#include "xfedefs.h"
#include "StringList.h"
#include "IconList.h"


struct FileAssoc;
class FileDict;
class FileList;

// File List options
enum
{
    /* These options are already declared in FXFileList.h
    FILELIST_SHOWHIDDEN    = 0x04000000,          // Show hidden files or directories
    FILELIST_SHOWDIRS      = 0x08000000,          // Show only directories
    */
    FILELIST_SEARCH        = 0x10000000,          // File list is a search list (must be the same value as in IconList)
};

// File item
class FXAPI FileItem : public IconItem
{
    FXDECLARE(FileItem)
    friend class FileList;
protected:
    FileAssoc* assoc = NULL;                       // File association record
    FileItem* link = NULL;                         // Link to next item
    FileItem* parentitem = NULL;                   // Expanded parent folder item, if nested
    FXString itemPath;                             // Exact full pathname, independent of displayed columns
    FXString itemName;                             // Exact entry name, independent of displayed columns
    FXulong size = 0;                              // File size
    FXlong foldersort = -1;                        // Folder size sort key (-1 if unknown)
    FXTime date = 0;                               // File date (mtime)
    FXTime cdate = 0;                              // Changed date (ctime)
    FXTime deldate = 0;                            // Deletion date
    FXbool previewable = false;
    FXbool previewPending = false;                 // Preview queued or being generated
    FXulong remoteRevision = 0;
protected:
    FileItem()
    {
    }
protected:
    enum
    {
        FOLDER       = 64,                         // Directory item
        EXECUTABLE   = 128,                        // Executable item
        SYMLINK      = 256,                        // Symbolic linked item
        CHARDEV      = 512,                        // Character special item
        BLOCKDEV     = 1024,                       // Block special item
        FIFO         = 2048,                       // FIFO item
        SOCK         = 4096,                       // Socket item
        ARCHIVE      = 8192                        // Archive file shown as a folder
    };
public:
    // Constructor
    FileItem(FXApp* a, const FXString& text, FXIcon* bi = NULL, FXIcon* mi = NULL, void* ptr = NULL) :
        IconItem(a, text, bi, mi, ptr), assoc(NULL), link(NULL), size(0), date(0), cdate(0), deldate(0)
    {
    }

    // Return true if this is a file item
    FXbool isFile() const
    {
        return (state & (FOLDER | BLOCKDEV | CHARDEV | FIFO | SOCK)) == 0;
    }

    // Return true if this is a directory item
    FXbool isDirectory() const
    {
        return (state & FOLDER) != 0;
    }

    // Return true if this is an archive file shown as a folder
    FXbool isArchive() const
    {
        return (state & ARCHIVE) != 0;
    }

    // Folders and archive folders sort together
    FXbool isFolderLike() const
    {
        return (state & (FOLDER | ARCHIVE)) != 0;
    }

    // Return true if this is an executable item
    FXbool isExecutable() const
    {
        return (state & EXECUTABLE) != 0;
    }

    // Return true if this is a symbolic link item
    FXbool isSymlink() const
    {
        return (state & SYMLINK) != 0;
    }

    // Return true if this is a character device item
    FXbool isChardev() const
    {
        return (state & CHARDEV) != 0;
    }

    // Return true if this is a block device item
    FXbool isBlockdev() const
    {
        return (state & BLOCKDEV) != 0;
    }

    // Return true if this is an FIFO item
    FXbool isFifo() const
    {
        return (state & FIFO) != 0;
    }

    // Return true if this is a socket
    FXbool isSocket() const
    {
        return (state & SOCK) != 0;
    }

    // Return the file-association object for this item
    FileAssoc* getAssoc() const
    {
        return assoc;
    }

    // Return the file size for this item
    FXulong getSize() const
    {
        return size;
    }

    // Return the date for this item
    FXTime getDate() const
    {
        return date;
    }
};


// File List object
class FXAPI FileList : public IconList
{
    FXDECLARE(FileList)
protected:
    FileItem* list = NULL;                              // File item list
    int prevIndex = 0;
    FXbool prevSelected = false;                        // Selection of the hovered drop folder before the hover
    FXString prevName;                                  // Name of the hovered drop folder
    FXString directory;                                 // Current directory
    FXString orgdirectory;                              // Original directory
    FXString dropdirectory;                             // Drop directory
    FXDragAction dropaction;                            // Drop action
    FXString dropActionDirectory;
    FXDragAction defaultDropAction = DRAG_COPY;
    FXString dragfiles;                                 // Dragged files
    FXDragType dragFileType = 0;
    FXDragType rightDragType = 0;
    FXbool rightButtonDown = false;
    FXbool rightDragStarted = false;
    enum DropMenuAction { DROP_MENU_NONE, DROP_MENU_ARCHIVE, DROP_MENU_EXTRACT };
    DropMenuAction dropMenuAction = DROP_MENU_NONE;
    FileDict* associations = NULL;                      // Association table
    FXString pattern;                                   // Pattern of file names
    FXuint matchmode = 0;                               // File wildcard match mode
    FXTime timestamp = 0;                               // Time when last refreshed
    FXuint counter = 0;                                 // Refresh counter
    int searchRefreshPos = 0;                           // Next item checked by the rolling search refresh
    FXbool searchSorting = false;
    FXulong searchSortRevision = 0;
    IconListSortFunc searchSortFunction = NULL;
    int searchSortGap = 0;
    int searchSortIndex = 0;
    void prepareSortColumns();
    void refreshSort();
    FXuint boostcount = 0;                              // Remaining seconds of full rescans after a mount or script
    std::set<std::string> expandedset;                  // Expanded sub folders (paths relative to the directory)
    std::map<std::string, std::set<std::string> > expandedmemory; // Expanded folders remembered per directory
    FXTime expandedstamp = 0;                           // Sum of the dates of the expanded folders
    std::set<std::string> knownnames;                   // Names present when a boosted refresh started
    FXString boostname;                                 // Name of the new item being tracked
    FXString boostdir;                                  // Directory watched for new items
    FXbool allowrefresh = false;                        // Allow or disallow periodic refresh
    FXbool displaythumbnails = false;                   // Display thumbnails
    FXbool keepFilesWithoutThumbnails = false;
    int thumbnailHidden = 0;                            // Files not shown by the Thumbnails view
    // Items the Thumbnails view hid: unlinked from the chain and owned by this list (S3-007, H-46)
    std::vector<FileItem*> hiddenItems;
    FXulong previewRevision = 0;
    FXbool remoteBusy = false;
    FXbool archiveFolders = false;                      // Show archive files as expandable folders
    FXbool remoteChangedPending = false;
    FXString remoteError;
    void updateRemoteBusy();
    void applyZoom();
    void scaleItemIcons(FileItem*);
    FXString trashfileslocation;                        // Location of the trash files directory
    FXString trashinfolocation;                         // Location of the trash info directory
    FXbool dirsfirst = false;                           // Sort directories first
    FXbool filter_folders = false;                      // Filter folders
    double scalefrac = 1.0;                             // Icon scaling factor
    FXuint deldate_size = 0;
    FXuint origpath_size = 0;
    std::map<FXuint, FXuint> normalColumnWidths;
    FXuint columnSizingMode = 0;
    FXuint trashSizingMode = 0;
    FXuint stretchColumnId = 0;                         // Column filling the spare width in manual sizing
    FXbool columnFitDirty = true;
    std::vector<FXint> columnFitWidths;
    FXWindow* focuswindow = NULL;                       // Window used to test focus
    int renameClickIndex = -1;                          // Item clicked again while selected (slow click rename)
    FXbool panelActive = true;                          // The panel showing the list is the active one
    FXString renameClickLabel;

    // Folder sizes and item counts, computed in the background
    struct FolderSizeInfo
    {
        time_t mtime = 0;
        FXulong size = 0;
        FXuint dirs = 0;
        FXuint files = 0;
        FXbool sized = false;
        FXbool ok = false;
        FXbool done = false;
    };
    std::map<std::string, FolderSizeInfo> foldersizes;
    struct FolderSizeWorker* foldersizeworker = NULL;
    FXuint foldersizepending = 0;
    FXString folderSizeLabel(const FXString&, time_t);
    FXString formatFolderSize(const FolderSizeInfo&) const;
    void resetFolderSizes();
    static FXlong folderSortKey(const FolderSizeInfo&);
    static int compareFolderSizes(const FileItem* a, const FileItem* b);

    // Static variables
    static int name_index;                              // Index of name column (always 0)
    static int size_index;                              // Index of size column
    static int type_index;                              // Index of type column
    static int ext_index;                               // Index of ext column
    static int date_index;                              // Index of date column
    static int user_index;                              // Index of user column
    static int group_index;                             // Index of group column
    static int perms_index;                             // Index of permissions column
    static int link_index;                              // Index of link column
    static int origpath_index;                          // Index of original path column (in trash)
    static int deldate_index;                           // Index of deletion column (in trash)
    static int dirname_index;                           // Index of directory path column (in search list)

public:
    enum ViewMode { VIEW_DETAILS, VIEW_ICONS, VIEW_THUMBNAILS };
    ViewMode getViewMode() const;
    void setViewMode(ViewMode mode);
    // The Thumbnails view baseline (owner's specification): the chosen size drives the cell and the request,
    // and the zoom scales it as a fraction. Independent of the icon size and the DPI setting.
    static int offeredThumbnailCount();
    static int offeredThumbnailSize(int index);
    int thumbnailSize() const;
    void setThumbnailSize(int size);
    void setListStyle(FXuint style);
    virtual void sortItems();
    int getZoomStep() const;
    long onCmdView(FXObject*, FXSelector, void*);
    long onUpdView(FXObject*, FXSelector, void*);
    long onCmdZoom(FXObject*, FXSelector, void*);
    long onMouseWheel(FXObject*, FXSelector, void*);
    long onUpdZoom(FXObject*, FXSelector, void*);
    StringList* backhist = NULL;                        // Back history
    StringList* forwardhist = NULL;                     // Forward history

protected:
    FileList()
    {
    }
    virtual IconItem* createItem(const FXString& text, FXIcon* big, FXIcon* mini, void* ptr);

    // Refresh items [first, first + count) of a search list (count < 0 means all)
    FXbool updateItems(FXbool force, int first = 0, int count = -1);
    void   listItems(FXbool);
    // Frees the items the Thumbnails view hid, which are owned by this list (S3-007, H-46)
    void   freeHiddenItems();
    void   clearDropHover();
    int    dropScrollStep(int y);

private:
    FileList(const FileList&);
    FileList& operator=(const FileList&);

public:
    // Stop all folder-size scans and wait (bounded) until none still has a folder open
    static FXbool stopFolderScans(FXuint timeoutms);
    // Append found paths to a search list; items get their details, icons and labels at once
    void setSearchResultPath(int index, const FXString& path);
    void appendSearchResults(const FXString* paths, int count);
    FXbool isSearchSorting() const { return searchSorting; }
    // Other background folder walks (e.g. file search) join the same abort mechanism:
    // stop when the generation changes, and count as active while a folder may be open
    static int folderScanGenerationNow();
    static void folderScanBegin();
    static void folderScanEnd();
    long onCmdRefresh(FXObject*, FXSelector, void*);
    long onCmdRefreshTimer(FXObject*, FXSelector, void*);
    long onSearchSortTimer(FXObject*, FXSelector, void*);
    long onRemoteChanged(FXObject*, FXSelector, void*);
    long onArchiveFailed(FXObject*, FXSelector, void*);
    long onLeftBtnPress(FXObject*, FXSelector, void*);
    long onLeftBtnRelease(FXObject*, FXSelector, void*);
    long onRightBtnPress(FXObject*, FXSelector, void*);
    long onRightBtnRelease(FXObject*, FXSelector, void*);
    long onRenameTimer(FXObject*, FXSelector, void*);
    FXbool beginInlineRename(int index);

    // The slow click rename only works in the active panel
    void setPanelActive(FXbool active)
    {
        panelActive = active;
    }
    long onKeyPress(FXObject*, FXSelector, void*);
    void toggleExpand(int index, int forcestate = -1);
    std::set<std::string> getExpanded() const
    {
        return expandedset;
    }
    void setExpanded(const std::set<std::string>& e)
    {
        expandedset = e;
        expandedstamp = 0;
    }
    void boostRefresh(FXuint seconds = 30);
    long onOpenTimer(FXObject*, FXSelector, void*);
    long onDropScrollTimer(FXObject*, FXSelector, void*);
    long onDNDEnter(FXObject*, FXSelector, void*);
    long onDNDLeave(FXObject*, FXSelector, void*);
    long onDNDMotion(FXObject*, FXSelector, void*);
    long onDNDDrop(FXObject*, FXSelector, void*);
    long dropIntoDirectory(const FXString&, FXDragAction, void*);
    long onDNDRequest(FXObject*, FXSelector, void*);
    long onBeginDrag(FXObject*, FXSelector, void*);
    long onEndDrag(FXObject*, FXSelector, void*);
    long onDragged(FXObject*, FXSelector, void*);
    long onCmdDirectoryUp(FXObject*, FXSelector, void*);
    long onUpdDirectoryUp(FXObject*, FXSelector, void*);
    long onCmdSortByName(FXObject*, FXSelector, void*);
    long onCmdSortByDirName(FXObject*, FXSelector, void*);
    long onUpdSortByName(FXObject*, FXSelector, void*);
    long onUpdSortByDirName(FXObject*, FXSelector, void*);
    long onCmdSortByType(FXObject*, FXSelector, void*);
    long onUpdSortByType(FXObject*, FXSelector, void*);
    long onCmdSortBySize(FXObject*, FXSelector, void*);
    long onUpdSortBySize(FXObject*, FXSelector, void*);
    long onCmdSortByExt(FXObject*, FXSelector, void*);
    long onUpdSortByExt(FXObject*, FXSelector, void*);
    long onCmdSortByDate(FXObject*, FXSelector, void*);
    long onUpdSortByDate(FXObject*, FXSelector, void*);
    long onCmdSortByUser(FXObject*, FXSelector, void*);
    long onUpdSortByUser(FXObject*, FXSelector, void*);
    long onCmdSortByGroup(FXObject*, FXSelector, void*);
    long onUpdSortByGroup(FXObject*, FXSelector, void*);
    long onCmdSortByPerms(FXObject*, FXSelector, void*);
    long onUpdSortByPerms(FXObject*, FXSelector, void*);
    long onCmdSortByLink(FXObject*, FXSelector, void*);
    long onUpdSortByLink(FXObject*, FXSelector, void*);
    long onCmdSortByDeldate(FXObject*, FXSelector, void*);
    long onUpdSortByDeldate(FXObject*, FXSelector, void*);
    long onCmdSortByOrigpath(FXObject*, FXSelector, void*);
    long onUpdSortByOrigpath(FXObject*, FXSelector, void*);
    long onCmdSortReverse(FXObject*, FXSelector, void*);
    long onUpdSortReverse(FXObject*, FXSelector, void*);
    long onCmdSortCase(FXObject*, FXSelector, void*);
    long onUpdSortCase(FXObject*, FXSelector, void*);
    long onCmdSetPattern(FXObject*, FXSelector, void*);
    long onUpdSetPattern(FXObject*, FXSelector, void*);
    long onCmdToggleHidden(FXObject*, FXSelector, void*);
    long onUpdToggleHidden(FXObject*, FXSelector, void*);
    long onCmdShowHidden(FXObject*, FXSelector, void*);
    long onUpdShowHidden(FXObject*, FXSelector, void*);
    long onCmdHideHidden(FXObject*, FXSelector, void*);
    long onUpdHideHidden(FXObject*, FXSelector, void*);
    long onCmdHeader(FXObject*, FXSelector, void*);
    long onUpdHeader(FXObject*, FXSelector, void*);
    long onCmdToggleThumbnails(FXObject*, FXSelector, void*);
    long onUpdToggleThumbnails(FXObject*, FXSelector, void*);
    long onCmdToggleThumbnailView(FXObject*, FXSelector, void*);
    long onUpdToggleThumbnailView(FXObject*, FXSelector, void*);
    long onCmdThumbnailSize(FXObject*, FXSelector, void*);
    long onUpdThumbnailSize(FXObject*, FXSelector, void*);
    long onCmdDirsFirst(FXObject*, FXSelector, void*);
    long onUpdDirsFirst(FXObject*, FXSelector, void*);
    long onCmdDragCopy(FXObject*, FXSelector, void*);
    long onCmdDragMove(FXObject*, FXSelector, void*);
    long onCmdDragLink(FXObject*, FXSelector, void*);
    long onCmdDragReject(FXObject*, FXSelector, void*);
    long onCmdDragArchive(FXObject*, FXSelector, void*);
    long onCmdDragExtract(FXObject*, FXSelector, void*);
    long onUpdRefreshTimer(FXObject*, FXSelector, void*);
    long onCmdCloseFilter(FXObject*, FXSelector, void*);
    long onFolderSizeTimer(FXObject*, FXSelector, void*);
    long onCmdFolderSizeMode(FXObject*, FXSelector, void*);
    long onUpdFolderSizeMode(FXObject*, FXSelector, void*);

    // Folder size details of a folder item: false if not known (yet)
    FXbool getFolderInfo(int index, FXulong& size, FXuint& dirs, FXuint& files, FXbool& sized);

    // Append the "Folder Sizes" cascade menu
    static void appendFolderSizeMenu(FXWindow* owner, FXMenuPane* parent, FileList* list);

    // Folder size display mode: 0 blank, 1 item count, 2 size on disk, 3 size and count
    static FXuint getFolderSizeMode(FXApp* app);
    static void setFolderSizeMode(FXApp* app, FXuint mode);
    static void setIconThumbnails(FXApp* app, FXbool show);
    static void refreshIconSizes(FXApp* app);

public:
    static FXbool compareParents(const IconItem*&, const IconItem*&, int&);
    static int compare(const IconItem*, const IconItem*, FXbool, FXbool, FXbool, FXuint);
    static int compareFlat(const IconItem*, const IconItem*, FXbool, FXbool, FXbool, FXuint);
    static int ascending(const IconItem*, const IconItem*);
    static int descending(const IconItem*, const IconItem*);
    static int ascendingCase(const IconItem*, const IconItem*);
    static int descendingCase(const IconItem*, const IconItem*);
    static int ascendingDir(const IconItem*, const IconItem*);
    static int descendingDir(const IconItem*, const IconItem*);
    static int ascendingDirCase(const IconItem*, const IconItem*);
    static int descendingDirCase(const IconItem*, const IconItem*);
    static int ascendingType(const IconItem*, const IconItem*);
    static int descendingType(const IconItem*, const IconItem*);
    static int ascendingSize(const IconItem*, const IconItem*);
    static int descendingSize(const IconItem*, const IconItem*);
    static int ascendingExt(const IconItem*, const IconItem*);
    static int descendingExt(const IconItem*, const IconItem*);
    static int ascendingDate(const IconItem*, const IconItem*);
    static int descendingDate(const IconItem*, const IconItem*);
    static int ascendingUser(const IconItem*, const IconItem*);
    static int descendingUser(const IconItem*, const IconItem*);
    static int ascendingGroup(const IconItem*, const IconItem*);
    static int descendingGroup(const IconItem*, const IconItem*);
    static int ascendingPerms(const IconItem*, const IconItem*);
    static int descendingPerms(const IconItem*, const IconItem*);
    static int ascendingLink(const IconItem*, const IconItem*);
    static int descendingLink(const IconItem*, const IconItem*);
    static int ascendingLinkCase(const IconItem*, const IconItem*);
    static int descendingLinkCase(const IconItem*, const IconItem*);
    static int ascendingDeldate(const IconItem*, const IconItem*);
    static int descendingDeldate(const IconItem*, const IconItem*);
    static int ascendingOrigpath(const IconItem*, const IconItem*);
    static int descendingOrigpath(const IconItem*, const IconItem*);
    static int ascendingOrigpathCase(const IconItem*, const IconItem*);
    static int descendingOrigpathCase(const IconItem*, const IconItem*);
    static int ascendingMix(const IconItem*, const IconItem*);
    static int descendingMix(const IconItem*, const IconItem*);
    static int ascendingCaseMix(const IconItem*, const IconItem*);
    static int descendingCaseMix(const IconItem*, const IconItem*);
    static int ascendingDirMix(const IconItem*, const IconItem*);
    static int descendingDirMix(const IconItem*, const IconItem*);
    static int ascendingDirCaseMix(const IconItem*, const IconItem*);
    static int descendingDirCaseMix(const IconItem*, const IconItem*);
    static int ascendingTypeMix(const IconItem*, const IconItem*);
    static int descendingTypeMix(const IconItem*, const IconItem*);
    static int ascendingSizeMix(const IconItem*, const IconItem*);
    static int descendingSizeMix(const IconItem*, const IconItem*);
    static int ascendingExtMix(const IconItem*, const IconItem*);
    static int descendingExtMix(const IconItem*, const IconItem*);
    static int ascendingDateMix(const IconItem*, const IconItem*);
    static int descendingDateMix(const IconItem*, const IconItem*);
    static int ascendingUserMix(const IconItem*, const IconItem*);
    static int descendingUserMix(const IconItem*, const IconItem*);
    static int ascendingGroupMix(const IconItem*, const IconItem*);
    static int descendingGroupMix(const IconItem*, const IconItem*);
    static int ascendingPermsMix(const IconItem*, const IconItem*);
    static int descendingPermsMix(const IconItem*, const IconItem*);
    static int ascendingLinkMix(const IconItem*, const IconItem*);
    static int descendingLinkMix(const IconItem*, const IconItem*);
    static int ascendingLinkCaseMix(const IconItem*, const IconItem*);
    static int descendingLinkCaseMix(const IconItem*, const IconItem*);
    static int ascendingDeldateMix(const IconItem*, const IconItem*);
    static int descendingDeldateMix(const IconItem*, const IconItem*);
    static int ascendingOrigpathMix(const IconItem*, const IconItem*);
    static int descendingOrigpathMix(const IconItem*, const IconItem*);
    static int ascendingOrigpathCaseMix(const IconItem*, const IconItem*);
    static int descendingOrigpathCaseMix(const IconItem*, const IconItem*);

    int getHeaderIndex(FXuint);
    int getHeaderSize(FXuint);
    void setHeaderSize(FXuint, FXuint);

    FXString labels[NMAX_COLS + 3];

    void setItemLabels(FXuint*, FXuint*, FXbool, FXString, FXString, FXString,
                       FXString, FXString, FXString, FXString, FXString, FXString,
                       FXString, FXString, FXString, FXString, FXString*);

public:
    enum
    {
        // Note : the order of the 12 following column IDs must be kept
        ID_COL_NAME = IconList::ID_LAST,
        ID_COL_SIZE,
        ID_COL_TYPE,
        ID_COL_EXT,
        ID_COL_DATE,
        ID_COL_USER,
        ID_COL_GROUP,
        ID_COL_PERMS,
        ID_COL_LINK,
        ID_COL_ORIGPATH,
        ID_COL_DELDATE,
        ID_COL_DIRNAME,
        ID_SORT_REVERSE,
        ID_SORT_CASE,
        ID_DIRS_FIRST,
        ID_DIRECTORY_UP,
        ID_SET_PATTERN,
        ID_SET_DIRECTORY,
        ID_SHOW_HIDDEN,
        ID_HIDE_HIDDEN,
        ID_TOGGLE_HIDDEN,
        ID_TOGGLE_THUMBNAILS,
        ID_TOGGLE_THUMBNAIL_VIEW,
        ID_THUMB_SIZE_96,
        ID_THUMB_SIZE_128,
        ID_THUMB_SIZE_192,
        ID_THUMB_SIZE_256,
        ID_REFRESH_TIMER,
        ID_REFRESH,
        ID_OPEN_TIMER,
        ID_DRAG_COPY,
        ID_DRAG_MOVE,
        ID_DRAG_LINK,
        ID_DRAG_REJECT,
        ID_CLOSE_FILTER,
        ID_ZOOM_OUT,
        ID_ZOOM_IN,
        ID_ZOOM_RESET,
        ID_REMOTE_CHANGED,
        ID_FOLDERSIZE_TIMER,
        ID_FOLDERSIZE_NONE,
        ID_FOLDERSIZE_COUNT,
        ID_FOLDERSIZE_SIZE,
        ID_FOLDERSIZE_BOTH,
        ID_RENAME_TIMER,
        ID_DROP_SCROLL_TIMER,
        ID_COLUMN_TOGGLE,
        ID_COLUMN_TOGGLE_LAST = ID_COLUMN_TOGGLE + 11,
        ID_DRAG_ARCHIVE,
        ID_DRAG_EXTRACT,
        ID_SEARCH_SORT,
        ID_ARCHIVE_FAILED,
        ID_LAST
    };
public:

    // Construct a file list
    FileList(FXWindow*, FXComposite*, FXuint*, FXuint, FXObject* tgt = NULL, FXSelector sel = 0,
             FXbool showthumbs = false, FXuint = 0, FXuint = 0, FXuint opts = 0,
             int x = 0, int y = 0, int w = 0, int h = 0);

    // Create server-side resources
    virtual void create();

    // Scan the current directory and update the items if needed, or if force is true
    void scan(FXbool force = true);
    std::vector<FXuint> getColumnLayout() const;
    static std::vector<FXuint> loadLegacyColumnLayout(FXSettings& settings);
    void setColumnLayout(const std::vector<FXuint>&);
    void bindColumnSettings(const char* section, const char* legacyTabs);
    FXbool applyColumnWidths() override;
    void recalc() override;

    // In manual sizing, let the column with this id take the width left by the other columns
    void setStretchColumn(FXuint id)
    {
        stretchColumnId = id;
        recalc();
    }
    struct ColumnSizing
    {
        enum Mode { LEGACY, AUTO_FIT, MANUAL };
        FXuint mode = LEGACY;
        std::map<FXuint, FXuint> widths;
    };
    ColumnSizing getColumnSizing();
    ColumnSizing defaultColumnSizing() const;
    void setColumnSizing(const ColumnSizing&);
    static void saveColumnSizing(FXSettings&, const char*, const FXString&, const ColumnSizing&);
    static ColumnSizing loadColumnSizing(FXSettings&, const char*, const FXString&, const ColumnSizing&);
    // Trash defaults are shared by both panels and apply when a list enters Trash
    static ColumnSizing trashColumnSizing(FXSettings&);
    FXString columnSettingsSection;
    virtual long showColumnMenu(FXEvent*);
    virtual void moveColumn(FXint, FXint);
    long onToggleColumn(FXObject*, FXSelector, void*);

    // Set current file
    void setCurrentFile(const FXString& file);

    // Return current file
    FXString getCurrentFile() const;

    // Set current directory
    void setDirectory(const FXString& path, const FXbool histupdate = true, FXString prevpath = "");

    // Return current directory
    FXbool isInTrash() const { return inTrash; }

    FXString getDirectory() const
    {
        return directory;
    }

    // Change wildcard matching pattern
    void setPattern(const FXString& ptrn);

    // Return wildcard pattern
    FXString getPattern() const
    {
        return pattern;
    }

    // Get filter folders
    FXbool getFilterFolders(void)
    {
        return filter_folders;
    }

    // Toggle filter folders
    void setFilterFolders(FXbool filt)
    {
        filter_folders = filt;
    }

    // Return true if item is a directory
    FXbool isItemDirectory(int index) const;
    FXbool isItemArchive(int index) const;
    // File panels browse archives as folders; file dialogs keep them as files
    void setArchiveFolders(FXbool value)
    {
        archiveFolders = value;
    }

    // Return true if item is a file
    FXbool isItemFile(int index) const;

    // Return true if item is executable
    FXbool isItemExecutable(int index) const;

    // Return true if item is a symbolic link
    FXbool isItemLink(int index) const;

    // Get number of selected items
    int getNumSelectedItems(void) const
    {
        int num = 0;

        for (int u = 0; u < getNumItems(); u++)
        {
            if (isItemSelected(u))
            {
                num++;
            }
        }
        return num;
    }

    // Get number of selected items and index of first selected item
    int getNumSelectedItems(int* index) const
    {
        int num = 0, itm = -1;

        for (int u = 0; u < getNumItems(); u++)
        {
            if (isItemSelected(u))
            {
                if (itm == -1)
                {
                    itm = u;
                }
                num++;
            }
        }
        (*index) = itm;
        return num;
    }

    // Return name of item at index
    FXString getItemFilename(int index) const;

    // Get pathname from item at index, relatively to the current directory
    FXString getItemPathname(int index) const;

    // Get full pathname from item at index, independent of the displayed columns
    FXString getItemFullPathname(int index) const;

    // Exact name of the item being edited in place (the displayed label omits tabs)
    FXString inlineItemName(int index) const;

    // Return file association of item
    FileAssoc* getItemAssoc(int index) const;

    // Return file size of the item
    FXulong getItemFileSize(int index) const;

    // Return wildcard matching mode
    FXuint getMatchMode() const
    {
        return matchmode;
    }

    // Return directory first state for file name sorting
    FXbool getDirsFirst() const
    {
        return dirsfirst;
    }

    // Set directory first state for file name sorting
    void setDirsFirst(const FXbool dfirst)
    {
        dirsfirst = dfirst;
    }

    // Allow or disallow periodic refresh
    void setAllowRefresh(const FXbool allow);

    // Change wildcard matching mode
    void setMatchMode(FXuint mode);

    // Return true if showing hidden files
    FXbool shownHiddenFiles() const;

    // Show or hide hidden files
    void showHiddenFiles(FXbool showing);

    // Return true if displaying thumbnails
    FXbool shownThumbnails() const;

    // True when file icons are replaced by previews (Thumbnails view, or Icons view if enabled)
    FXbool loadsPreviews() const;

    // Use the cached preview of a file as its icons; returns true when one was loaded
    FXbool loadPreviewIcons(FileItem* item, const FXString& pathname, FXbool isLink, FXbool isBrokenLink);

    // Show previews that finished since the last scan without relisting the folder
    void refreshPreviews();

    // Number of files the Thumbnails view leaves out because they have no preview
    int getThumbnailHiddenCount() const
    {
        return thumbnailHidden;
    }

    // Display or not thumbnails
    void showThumbnails(FXbool display, FXbool keepFilesWithoutPreview = false);

    // Return true if showing directories only
    FXbool showOnlyDirectories() const;

    // Show directories only
    void showOnlyDirectories(FXbool shown);

    // Change file associations
    void setAssociations(FileDict* assoc);

    // Return file associations
    FileDict* getAssociations() const
    {
        return associations;
    }

    // Return size of deletion date column
    FXuint getDeldateSize(void)
    {
        return deldate_size;
    }

    // Return size of original path column
    FXuint getOrigpathSize(void)
    {
        return origpath_size;
    }

#if defined(linux)
    // Force mtdevices list refresh
    void refreshMtdevices(void);

#endif

    // Destructor
    virtual ~FileList();
};

#endif
