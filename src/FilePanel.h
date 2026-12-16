#ifndef FILEPANEL_H
#define FILEPANEL_H

#include <map>
#include <sys/stat.h>
#include <sys/types.h>
#include <vector>

#include "Properties.h"
#include "FileList.h"
#include "PathLinker.h"
#include "InputDialog.h"
#include "BookmarkDialog.h"
#include "BrowseInputDialog.h"
#include "HistInputDialog.h"
#include "ArchInputDialog.h"
#include "DirPanel.h"
#include "BackgroundImage.h"


// Typedef for the map between program string identifiers and integer indexes
typedef std::map<FXString, int>   progsmap;

class TabButtons;
#if defined(linux)
class ArchiveSaveWarning;
#endif

struct FileDropRequest
{
    FXString targetDirectory;
    std::vector<FXString> sources;
};

class FilePanel : public FXVerticalFrame, public BackgroundImageOwner
{
    FXDECLARE(FilePanel)
protected:
    FilePanel* current = NULL;
    FileList* list = NULL;
    FileList* actionlist = NULL;                          // List served by handleOnList(), e.g. search results
    FilePanel* next = NULL;
    DirPanel* dirpanel = NULL;
    PathLinker* pathlink = NULL;
    TabButtons* tabbuttons = NULL;
    FXHorizontalFrame* tabbar = NULL;
    FXHorizontalFrame* addressbar = NULL;
    FXTextField* pathedit = NULL;
    FXbool editingPath = false;
    FXPacker* statusbar = NULL;
    FXLabel* statuslabel = NULL;
    FXLabel* freelabel = NULL;
    FXString freedir;
    time_t freestamp = 0;
    FXLabel* filterlabel = NULL;
    FXHorizontalSeparator* panelsep = NULL;
    FXButton* activeicon = NULL;
    FXFrame* activebar = NULL;
    FXButton* closefilter = NULL;
    FXHorizontalFrame* trashbar = NULL;
    FXString name;
    FXbool ctrlkey = false;
    FXbool selmult = false;
    FXString trashlocation;
    FXString trashfileslocation;
    FXString trashinfolocation;
    FXString startlocation;
    FXDragCorner* corner = NULL;
    FXDragType urilistType = 0;                           // Standard uri-list type
    FXDragType xfelistType = 0;                           // Xfe, Gnome and XFCE list type
    FXDragType kdelistType = 0;                           // KDE list type
    FXDragType utf8Type = 0;                              // UTF-8 text type
    FXbool clipboard_locked = false;                      // Clipboard locked to prevent changes when viewing it
    progsmap progs;                                       // Map between program string identifiers and integer indexes
    FXString mediaPopupName;                              // Media file under the context menu
    FXString mediaPopupUrl;
    std::vector<FXString> mediaPopupCommands;             // Play With choices; empty means the web browser
    InputDialog* newfiledialog = NULL;
    InputDialog* newdirdialog = NULL;
    InputDialog* newlinkdialog = NULL;
    HistInputDialog* opendialog = NULL;
    ArchInputDialog* archdialog = NULL;
    HistInputDialog* filterdialog = NULL;
    BrowseInputDialog* operationdialogsingle = NULL;
    InputDialog* operationdialogrename = NULL;
    BrowseInputDialog* operationdialogmultiple = NULL;
    BrowseInputDialog* comparedialog = NULL;
    BookmarkDialog* addbookmarkdialog = NULL;
    TextLabel* pathtext = NULL;
    FXuint single_click = SINGLE_CLICK_NONE;
    FXuint nbCols = 0;
    FXbool fromPaste = false;
    FXString placeTargetDir;      // One-shot target folder for Copy to / Move to Home or Desktop
    FXbool ctrl = false;                                  // Flag to select the right click control menu
    FXbool shiftf10 = false;                              // Flag indicating that Shift-F10 was pressed
    FXbool isactive = false;
    FXbool stopListRefresh = false;
    FXColor attenclr = FXRGB(0, 0, 0);
    FXbool sameFileType = false;                           // Flag indicating that two selected items have
                                                           // the same file type (files or directories)
#if defined(linux)
    struct ArchiveSave
    {
        pid_t process;
        FXString archive;
        struct stat before;
        FXString signature;
        FXTime deadline;
        FXbool verify;
        FXbool warned;
        ArchiveSaveWarning* warning;
    };
    std::vector<ArchiveSave> archiveSaves;
    struct ArchiveVerification
    {
        FXString archive;
        struct stat before;
        struct stat checked;
        pid_t process;
        int fd;
        FXString output;
    };
    std::vector<ArchiveVerification> archiveVerifications;
    struct PackageLookup
    {
        FXString path;
        FXuint format;
        pid_t process;
        int fd;
        FXTime deadline;
        FXString output;
    };
    std::vector<PackageLookup> packageLookups;
    void archiveVerifySave(const FXString&, const struct stat&, const FXString&);
    void archiveVerifyProblem(const FXString&, const struct stat&, const FXString&);
#endif

    // The list the file actions apply to and the window their dialogs belong to
    FileList* targetList() const
    {
        return actionlist ? actionlist : list;
    }
    FXWindow* dialogOwner()
    {
        return actionlist ? (FXWindow*)actionlist->getShell() : (FXWindow*)this;
    }
    FXString targetDirectory() const;
    void deselectParentItem(FileList* l);
    vector_FXString selectedRemovalPaths(FileList* l) const;
    long deleteSelectedFiles(const vector_FXString* confirmedPaths = NULL);
    FXbool checkTargetParents(FileList* l);
    void refreshAfterAction(FileList* l);
public:

#if defined(linux)
    void watchArchiveSave(pid_t process, const FXString& archive, const struct stat& before,
                          const FXString& signature, FXbool verify, FXuint warningMs = 60000);
    void forgetArchiveSaveWarning(ArchiveSaveWarning*);
    long onArchiveSaveTimeout(FXObject*, FXSelector, void*);
    FXbool lookupPackageIdentity(const FXString&, FXuint, FXuint timeoutMs = 30000);
    long onPackageLookupTimeout(FXObject*, FXSelector, void*);
#endif

    FilePanel(FXWindow* owner, const char*, FXComposite*, DirPanel*, FXuint*, FXuint, FXuint name_size = 200,
              FXuint size_size = 60, FXuint type_size = 100, FXuint ext_size = 100, FXuint date_size = 150,
              FXuint user_size = 50, FXuint group_size = 50, FXuint perms_size = 100, FXuint link_size = 100,
              FXuint deldate_size = 150,
              FXuint origpath_size = 200, FXbool showthumbs = false, FXColor listbackcolor = FXRGB(255, 255, 255),
              FXColor listforecolor = FXRGB(0, 0, 0), FXColor attentioncolor = FXRGB(255, 0, 0),
              FXbool smoothscroll = true,
              FXuint opts = 0, int x = 0, int y = 0, int w = 0, int h = 0);

    FilePanel()
    {
    }
    virtual void create();

    ~FilePanel();

    void setActive();

    void setInactive(FXbool = true);

    void Next(FilePanel*);
    void updateLocation();
    void showCorner(FXbool);
    void showActiveIcon(FXbool);
    void execFile(FXString, FXbool explicitAction = false);
    void openArchiveExternally(const FXString&);
    void runInTerminal(FXString);
    enum ArchiveMenuKind { MENU_NOT_ARCHIVE, MENU_ARCHIVE, MENU_COMPRESSED, MENU_PACKAGE };
    static ArchiveMenuKind archiveMenuKind(const FXString& name);
    int readScriptDir(FXWindow*, FXMenuPane*, FXString, std::vector<FXMenuPane*>&,
                      FXObject* target = NULL, FXSelector selector = 0);
    void createArchiveFromDrop(const FXString&, const std::vector<FXString>&);
    void extractArchiveFromDrop(const FXString&, const FXString&);
    void refreshPanelsShowing(const FXString&);

    enum
    {
        ID_FILELIST=FXVerticalFrame::ID_LAST,
        ID_STOP_LIST_REFRESH_TIMER,
#if defined(linux)
        ID_ARCHIVE_SAVE_TIMER,
        ID_PACKAGE_LOOKUP_TIMER,
#endif
        ID_DIRECTORY_UP,
        ID_VIEW,
        ID_EDIT,
        ID_COMPARE,
        ID_PROPERTIES,
        ID_FILE_COPY,
        ID_FILE_CUT,
        ID_FILE_COPYTO,
        ID_FILE_MOVETO,
        ID_FILE_COPY_HOME,
        ID_FILE_COPY_DESKTOP,
        ID_FILE_MOVE_HOME,
        ID_FILE_MOVE_DESKTOP,
        ID_FILE_RENAME,
        ID_CONTEXT_RENAME,
        ID_CONTEXT_BULK_RENAME,
        ID_FILE_SYMLINK,
        ID_FILE_DELETE,
        ID_FILE_TRASH,
        ID_FILE_RESTORE,
        ID_FILE_ASSOC,
        ID_POPUP_MENU,
        ID_XTERM,
        ID_EXTRACT,
        ID_RUN_SCRIPT,
        ID_GO_SCRIPTDIR,
        ID_EXTRACT_TO_FOLDER,
        ID_EXTRACT_HERE,
        ID_DIR_USAGE,
        ID_NEW_DIR,
        ID_NEW_FILE,
        ID_NEW_SYMLINK,
        ID_ADD_BOOKMARK,
        ID_ADD_TO_ARCH,
        ID_GO_HOME,
        ID_GO_TRASH,
        ID_TRASHBAR_RESTORE,
        ID_TRASHBAR_EMPTY,
        ID_PANE_BACK,
        ID_PANE_FORWARD,
        ID_PANE_UP,
        ID_PANE_HOME,
        ID_PANE_ROOT,
        ID_PANE_DESKTOP,
        ID_PANE_HISTORY,
        ID_EDIT_PATH,
        ID_INLINE_RENAME,
        ID_ENTER_PATH,
        ID_PATH_PASTE_GO,
        ID_TOGGLE_PATH_MODE,
        ID_PANE_HISTORY_FIRST,
        ID_PANE_HISTORY_LAST = ID_PANE_HISTORY_FIRST + 63,
        ID_NEW_TAB,
        ID_OPEN_NEW_TAB,
        ID_COPY_OTHER_PANE,
        ID_MOVE_OTHER_PANE,
        ID_LINK_OTHER_PANE,
        ID_REMOVE_ALL_TABS,
        ID_CLOSE_TAB,
        ID_COPY_CLIPBOARD,
        ID_COPYNAME_CLIPBOARD,
        ID_CUT_CLIPBOARD,
        ID_ADDCOPY_CLIPBOARD,
        ID_ADDCUT_CLIPBOARD,
        ID_PASTE_CLIPBOARD,
        ID_OPEN,
        ID_OPEN_DEFAULT_APP,
        ID_OPEN_WITH,
        ID_EDIT_WITH,
        ID_EXECUTE,
        ID_RUN_AS_ADMINISTRATOR,
        ID_RUN_IN_TERMINAL,
        ID_FILTER,
        ID_FILTER_CURRENT,
        ID_STATUS,
        ID_LABEL,
        ID_REFRESH,
        ID_SELECT_ALL,
        ID_DESELECT_ALL,
        ID_SELECT_INVERSE,
        ID_SHOW_BIG_ICONS,
        ID_SHOW_MINI_ICONS,
        ID_SHOW_DETAILS,
        ID_TOGGLE_HIDDEN,
        ID_TOGGLE_THUMBNAILS,
        ID_KEY_RETURN,
#if defined(linux)
        ID_MOUNT,
        ID_UMOUNT,
        ID_ARCHIVE_CLOSE,
        ID_PKG_QUERY,
        ID_PKG_INSTALL,
        ID_PKG_UNINSTALL,
#endif
        ID_SHOW_THUMBNAILS,
        ID_ZOOM_OUT,
        ID_ZOOM_IN,
        ID_ZOOM_RESET,
        ID_FILE_ICON_SIZE_16,
        ID_FILE_ICON_SIZE_24,
        ID_FILE_ICON_SIZE_32,
        ID_MEDIA_DOWNLOAD,
        ID_MEDIA_PLAY,
        ID_MEDIA_PLAY_WITH,
        ID_MEDIA_COPY_ADDRESS,
        ID_MEDIA_OPEN_WITH,
        ID_DROP_CREATE_ARCHIVE,
        ID_DROP_EXTRACT_ARCHIVE,
        ID_OPEN_AS_ARCHIVE,
        ID_EXTRACT_AS_ARCHIVE,
        ID_EDIT_ARCHIVE_COPY,
        ID_LAST,
    };
public:
    long onCmdZoom(FXObject*, FXSelector, void*);
    long onUpdZoom(FXObject*, FXSelector, void*);
    long onCmdFileIconSize(FXObject*, FXSelector, void*);
    long onUpdFileIconSize(FXObject*, FXSelector, void*);
    long onCmdCreateArchiveFromDrop(FXObject*, FXSelector, void*);
    long onCmdExtractArchiveFromDrop(FXObject*, FXSelector, void*);
    long onArchiveFailed(FXObject*, FXSelector, void*);
    long onClipboardGained(FXObject*, FXSelector, void*);
    long onClipboardLost(FXObject*, FXSelector, void*);
    long onClipboardRequest(FXObject*, FXSelector, void*);
    long onUpdStatus(FXObject*, FXSelector, void*);
    long onKeyPress(FXObject*, FXSelector, void*);
    long onCmdItemDoubleClicked(FXObject*, FXSelector, void*);
    long onCmdItemClicked(FXObject*, FXSelector, void*);
    long onCmdPreviewSelection(FXObject*, FXSelector, void*);
    long onCmdFocus(FXObject*, FXSelector, void*);
    long onCmdItemFilter(FXObject*, FXSelector, void*);
    long onCmdCopyCut(FXObject*, FXSelector, void*);
    long onCmdCopyName(FXObject*, FXSelector sel, void*);
    long onCmdPaste(FXObject*, FXSelector, void*);
    long onCmdDirectoryUp(FXObject*, FXSelector, void*);
    long onCmdGoHome(FXObject*, FXSelector, void*);
    long onCmdGoTrash(FXObject*, FXSelector, void*);
    long onCmdPaneNavigation(FXObject*, FXSelector, void*);
    long onUpdPaneNavigation(FXObject*, FXSelector, void*);
    long onCmdEditPath(FXObject*, FXSelector, void*);
    long onCmdTogglePathMode(FXObject*, FXSelector, void*);
    long onUpdTogglePathMode(FXObject*, FXSelector, void*);
    long onCmdInlineRename(FXObject*, FXSelector, void*);
    long onCmdEnterPath(FXObject*, FXSelector, void*);
    long onPathKeyPress(FXObject*, FXSelector, void*);
    long onPathPopup(FXObject*, FXSelector, void*);
    long onCmdPathPasteGo(FXObject*, FXSelector, void*);
    long onCmdTabs(FXObject*, FXSelector, void*);
    long onCmdOpenNewTab(FXObject*, FXSelector, void*);
    long onUpdOpenNewTab(FXObject*, FXSelector, void*);
    long onCmdOtherPane(FXObject*, FXSelector, void*);
    long onUpdNewItem(FXObject*, FXSelector, void*);
    long onUpdOtherPane(FXObject*, FXSelector, void*);
    TabButtons* getTabButtons() const
    {
        return tabbuttons;
    }
    void showTabbar(FXbool visible)
    {
        if (tabbar->shown() == visible) return;
        if (visible)
        {
            tabbar->show();
        }
        else
        {
            tabbar->hide();
        }
        tabbar->getParent()->recalc();
    }
    void finishPathEditing();
    FXbool navigatePane(const FXString& path);
    FXString mountTarget();
    int resolveNetworkPath(const FXString& text, FXString& localpath, FXbool savepassword = false);
    void openServerShares(const FXString& host);
    FXbool requiresMountedShare();
    FXbool rejectInArchive(FXbool selection = true);
    FXbool dimInArchive(FXObject* sender);
    FXString openablePath(const FXString& path);
    void openMediaItem(FXint index);
    void playMediaStream(const FXString& name, const FXString& url);
    void launchMediaStream(const FXString& url, const FXString& command, FXbool hostApplication);
    long onCmdMediaDownload(FXObject*, FXSelector, void*);
    long onCmdMediaPlay(FXObject*, FXSelector, void*);
    long onCmdMediaPlayWith(FXObject*, FXSelector, void*);
    long onCmdMediaCopyAddress(FXObject*, FXSelector, void*);
    long onCmdMediaOpenWith(FXObject*, FXSelector, void*);
    long onCmdEdit(FXObject*, FXSelector, void*);
    long onCmdCompare(FXObject*, FXSelector, void*);
    long onCmdProperties(FXObject*, FXSelector, void*);
    long onCmdFileMan(FXObject*, FXSelector, void*);
    long onCmdFileToPlace(FXObject*, FXSelector, void*);
    long onCmdContextRename(FXObject*, FXSelector, void*);
    long onUpdContextRename(FXObject*, FXSelector, void*);
    long bulkRename(FXObject*, const FXString&, const std::vector<FXString>&);
    int bulkRenameFolderItem() const;
    long onCmdFileTrash(FXObject*, FXSelector, void*);
    long onCmdFileRestore(FXObject*, FXSelector, void*);
    long onCmdFileDelete(FXObject*, FXSelector, void*);
    long onCmdFileAssoc(FXObject*, FXSelector, void*);
    long onCmdNewDir(FXObject*, FXSelector, void*);
    long onCmdNewFile(FXObject*, FXSelector, void*);
    long onCmdNewSymlink(FXObject*, FXSelector, void*);
    long onCmdAddBookmark(FXObject*, FXSelector, void*);
    long onCmdOpen(FXObject*, FXSelector, void*);
    long onCmdOpenAsArchive(FXObject*, FXSelector, void*);
    long onCmdEditArchiveCopy(FXObject*, FXSelector, void*);
    long onCmdOpenDefaultApp(FXObject*, FXSelector, void*);
    long onCmdOpenWith(FXObject*, FXSelector, void*);
    long onCmdExecute(FXObject*, FXSelector, void*);
    long onCmdRunAsAdministrator(FXObject*, FXSelector, void*);
    long onCmdRunInTerminal(FXObject*, FXSelector, void*);
    long onCmdXTerm(FXObject*, FXSelector, void*);
    long onCmdExtract(FXObject*, FXSelector, void*);
    long onCmdExtractAsArchive(FXObject*, FXSelector, void*);
    long onCmdExtractToFolder(FXObject*, FXSelector, void*);
    long onCmdExtractHere(FXObject*, FXSelector, void*);
    long onCmdRefresh(FXObject*, FXSelector, void*);
    long onCmdSelect(FXObject*, FXSelector, void*);
    long onCmdPopupMenu(FXObject*, FXSelector, void*);
    long onCmdShow(FXObject*, FXSelector, void*);
    long onUpdShow(FXObject*, FXSelector, void*);
    long onUpdUp(FXObject*, FXSelector, void*);
    long onUpdPaste(FXObject*, FXSelector, void*);
    long onCmdToggleHidden(FXObject*, FXSelector, void*);
    long onUpdToggleHidden(FXObject*, FXSelector, void*);
    long onCmdToggleThumbnails(FXObject*, FXSelector, void*);
    long onCmdRunScript(FXObject*, FXSelector, void*);
    long onCmdDirUsage(FXObject*, FXSelector, void*);
    long onUpdDirUsage(FXObject*, FXSelector, void*);
    long onUpdToggleThumbnails(FXObject*, FXSelector, void*);
    long onCmdAddToArch(FXObject*, FXSelector, void*);
    long onUpdMenu(FXObject*, FXSelector, void*);
    long onUpdOpen(FXObject*, FXSelector, void*);
    long onUpdAddToArch(FXObject*, FXSelector, void*);
    long onUpdSelMult(FXObject*, FXSelector, void*);
    long onUpdCompare(FXObject*, FXSelector, void*);
    long onUpdFileDelete(FXObject*, FXSelector, void*);
    long onUpdFileTrash(FXObject*, FXSelector, void*);
    long onUpdFileRestore(FXObject*, FXSelector, void*);
    long onUpdGoTrash(FXObject*, FXSelector, void*);
    long onCmdTrashbarRestore(FXObject*, FXSelector, void*);
    long onUpdTrashbarRestore(FXObject*, FXSelector, void*);
    long onCmdTrashbarEmpty(FXObject*, FXSelector, void*);
    void updatePath(FXbool resetEditor = false);
    long onCmdStopListRefreshTimer(FXObject*, FXSelector, void*);
    long onUpdRunScript(FXObject*, FXSelector, void*);
    long onCmdGoScriptDir(FXObject*, FXSelector, void*);

#if defined(linux)
    long onCmdMount(FXObject*, FXSelector, void*);
    long onCmdArchiveClose(FXObject*, FXSelector, void*);
    long onUpdMount(FXObject*, FXSelector, void*);
    long onUpdUnmount(FXObject*, FXSelector, void*);
    long onCmdPkgQuery(FXObject*, FXSelector, void*);
    long onUpdPkgQuery(FXObject*, FXSelector, void*);
    long onCmdPkgInstall(FXObject*, FXSelector, void*);
    long onCmdPkgUninstall(FXObject*, FXSelector, void*);
#endif

public:

    // Run a file action (open, copy, trash, properties...) on the selection of another list
    long handleOnList(FileList* l, FXObject* sender, FXSelector sel, void* ptr = NULL);

    // Change path text
    void setPathText(FXString title)
    {
        pathtext->setText(title);
    }

    // Toggle FileList refresh
    void setAllowRefresh(FXbool flag)
    {
        list->setAllowRefresh(flag);
    }

    // Change sort function
    void setSortFunc(IconListSortFunc func)
    {
        list->setSortFunc(func);
    }

    // Return sort function
    IconListSortFunc getSortFunc() const
    {
        return list->getSortFunc();
    }

    // Change default cursor
    void setDefaultCursor(FXCursor* cur)
    {
        list->setDefaultCursor(cur);
    }

    // Deselect all items
    void deselectAll(void)
    {
        list->onCmdDeselectAll(0, 0, 0);
    }

    // Redraw file list
    void redraw(void)
    {
        list->recalc();
    }

    // Return a pointer on the current panel
    FilePanel* getCurrent(void) const
    {
        return current;
    }

    // Return a pointer on the next panel
    FilePanel* getNext(void) const
    {
        return next;
    }

    // Set current directory
    void setDirectory(FXString pathname, FXbool notify = false)
    {
        list->setDirectory(pathname, notify);
    }

    // Get current directory
    FXString getDirectory(void) const
    {
        return list->getDirectory();
    }

    // Get associations
    FileDict* getAssociations(void)
    {
        return list->getAssociations();
    }

    // Get header size given its index
    int getHeaderSize(FXuint index) const
    {
        return list->getHeaderSize(index);
    }

    // Get header index given its column id
    int getHeaderIndex(FXuint id) const
    {
        return list->getHeaderIndex(id);
    }

    // Hidden files shown?
    FXbool shownHiddenFiles(void) const
    {
        return list->shownHiddenFiles();
    }

    // Show hidden files
    void showHiddenFiles(FXbool shown)
    {
        list->showHiddenFiles(shown);
    }

    // Thumbnails shown?
    FXbool shownThumbnails(void) const
    {
        return list->shownThumbnails();
    }

    // Show thumbnails
    void showThumbnails(FXbool shown)
    {
        list->showThumbnails(shown);
    }

    // Get the current icon list style
    FXuint getListStyle(void) const
    {
        return list->getListStyle();
    }

    // Get the current icon list style
    void setListStyle(FXuint style)
    {
        list->setListStyle(style);
    }

    // Return pointer on the file list
    FileList* getList(void) const
    {
        return list;
    }
    FXString themeArea(FXWindow* window) const
    {
        if (window == addressbar) return "address";
        if (window == statusbar) return "status";
        if (window == tabbar) return "tabs";
        return FXString::null;
    }
    // The status bar keeps its solid theme colour so its text stays readable over busy images
    FXbool allowsBackgroundImage(const FXWindow* window) const override
    {
        return !statusbar || (window != statusbar && !window->isChildOf(statusbar));
    }

    // Set ignore case
    void setIgnoreCase(FXbool ignorecase)
    {
        list->setIgnoreCase(ignorecase);
    }

    // Get ignore case
    FXbool getIgnoreCase(void)
    {
        return list->getIgnoreCase();
    }

    // Set directory first
    void setDirsFirst(FXbool dirsfirst)
    {
        list->setDirsFirst(dirsfirst);
    }

    // Set directory first
    FXbool getDirsFirst(void)
    {
        return list->getDirsFirst();
    }

    // Set focus on file list
    void setFocusOnList(void)
    {
        list->setFocus();
    }

    // Is panel active?
    FXbool isActive(void)
    {
        return isactive;
    }

    // Get current item
    int getCurrentItem(void) const
    {
        return list->getCurrentItem();
    }

    // Set current item
    void setCurrentItem(int item)
    {
        list->setCurrentItem(item);
        list->makeItemVisible(item);
    }

    // Select item
    void selectItem(int item)
    {
        list->selectItem(item);
    }

    // Deselect item
    void deselectItem(int item)
    {
        list->deselectItem(item);
    }

    // Is item selected?
    FXbool isItemSelected(int item)
    {
        return list->isItemSelected(item);
    }

    // Get number od selected items
    int getNumSelectedItems(void)
    {
        return list->getNumSelectedItems();
    }

    // Status bar is shown?
    FXbool statusbarShown(void)
    {
        return statusbar->shown();
    }

    // Return item path name at index
    FXString getItemPathname(int item)
    {
        return list->getItemPathname(item);
    }

    // Toggle status bar
    void toggleStatusbar(void)
    {
        statusbar->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_TOGGLESHOWN), NULL);
    }

    // Set path of the path linker
    void setPathLink(FXString pathname)
    {
        pathlink->setPath(pathname);
    }

    // Get back history first item
    StringItem* backhistGetFirst(void)
    {
        return list->backhist->getFirst();
    }

    // Get forward history first item
    StringItem* forwardhistGetFirst(void)
    {
        return list->forwardhist->getFirst();
    }

    // Get back history next item
    StringItem* backhistGetNext(StringItem* item)
    {
        return list->backhist->getNext(item);
    }

    // Get forward history next item
    StringItem* forwardhistGetNext(StringItem* item)
    {
        return list->forwardhist->getNext(item);
    }

    // Get back history string from item
    FXString backhistGetString(StringItem* item)
    {
        return list->backhist->getString(item);
    }

    // Get forward history string from item
    FXString forwardhistGetString(StringItem* item)
    {
        return list->forwardhist->getString(item);
    }

    // Remove back history first item
    void backhistRemoveFirstItem(void)
    {
        list->backhist->removeFirstItem();
    }

    // Remove forward history first item
    void forwardhistRemoveFirstItem(void)
    {
        list->forwardhist->removeFirstItem();
    }

    // Insert back history first item
    void backhistInsertFirstItem(FXString item)
    {
        list->backhist->insertFirstItem(item);
    }

    // Insert forward history first item
    void forwardhistInsertFirstItem(FXString item)
    {
        list->forwardhist->insertFirstItem(item);
    }

    // Get back history number of items
    int backhistGetNumItems(void)
    {
        if (list->backhist)
        {
            return list->backhist->getNumItems();
        }
        else
        {
            return 0;
        }
    }

    // Get forward history number of items
    int forwardhistGetNumItems(void)
    {
        if (list->forwardhist)
        {
            return list->forwardhist->getNumItems();
        }
        else
        {
            return 0;
        }
    }

    // Remove all back history items
    void backhistRemoveAllItems(void)
    {
        list->backhist->removeAllItems();
    }

    // Remove all forward history items
    void forwardhistRemoveAllItems(void)
    {
        list->forwardhist->removeAllItems();
    }

    // Remove all back history items before item
    void backhistRemoveAllItemsBefore(StringItem* item)
    {
        list->backhist->removeAllItemsBefore(item);
    }

    // Remove all forward history items before item
    void forwardhistRemoveAllItemsBefore(StringItem* item)
    {
        list->forwardhist->removeAllItemsBefore(item);
    }

    // Get back history item at position pos
    StringItem* backhistGetItemAtPos(int pos)
    {
        return list->backhist->getItemAtPos(pos);
    }

    // Get forward history item at position pos
    StringItem* forwardhistGetItemAtPos(int pos)
    {
        return list->forwardhist->getItemAtPos(pos);
    }

    // Show panel separator
    void showPanelSeparator(void)
    {
        panelsep->setSeparatorStyle(SEPARATOR_GROOVE);
    }

    // Hide panel separator
    void hidePanelSeparator(void)
    {
        panelsep->setSeparatorStyle(SEPARATOR_NONE);
    }

    // Return size of deletion date column
    FXuint getDeldateSize(void)
    {
        return list->getDeldateSize();
    }

    // Return size of original path column
    FXuint getOrigpathSize(void)
    {
        return list->getOrigpathSize();
    }
};
#endif
