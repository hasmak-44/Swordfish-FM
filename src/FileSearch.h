#ifndef FILESEARCH_H
#define FILESEARCH_H

#include <string>
#include <vector>

#include "FileList.h"
#include "SearchEngine.h"

class ComboBox;
class FilePanel;

// Standalone file and folder search window
class FXAPI FileSearch : public FXTopWindow
{
    FXDECLARE(FileSearch)
public:
    enum
    {
        ID_QUERY = FXTopWindow::ID_LAST,
        ID_START_STOP,
        ID_BROWSE_LOCATION,
        ID_TOGGLE_FILTERS,
        ID_SAVED_SEARCHES,
        ID_SAVE_SEARCH,
        ID_MANAGE_SEARCHES,
        ID_EXCLUDED_FOLDERS,
        ID_RESET_FILTERS,
        ID_TYPE,
        ID_DATE,
        ID_UNREADABLE,
        ID_CLOSE,
        ID_FILTER,
        ID_DEBOUNCE,
        ID_POLL,
        ID_RESULTS,
        ID_OPEN,
        ID_OPEN_WITH,
        ID_OPEN_FOLDER,
        ID_OPEN_DEFAULT,
        ID_VIEW,
        ID_EDIT,
        ID_EDIT_WITH,
        ID_EXECUTE,
        ID_RUN_ADMINISTRATOR,
        ID_RUN_TERMINAL,
        ID_COMPARE,
        ID_COMPARE_SIZES,
        ID_PACKAGE_QUERY,
        ID_ADD_ARCHIVE,
        ID_EXTRACT,
        ID_EXTRACT_HERE,
        ID_EXTRACT_FOLDER,
        ID_RUN_SCRIPT,
        ID_GO_SCRIPT_DIR,
        ID_COPY,
        ID_CUT,
        ID_COPY_PATH,
        ID_COPY_TO,
        ID_MOVE_TO,
        ID_LINK_TO,
        ID_RENAME,
        ID_BULK_RENAME,
        ID_INLINE_RENAME,
        ID_TRASH,
        ID_DELETE,
        ID_PROPERTIES,
        ID_SELECT_ALL,
        ID_DESELECT_ALL,
        ID_INVERT_SELECTION,
        ID_FOCUS_QUERY,
        ID_STATUS,
        ID_ADD_EXCLUDED_FOLDER,
        ID_REMOVE_EXCLUDED_FOLDER,
        ID_RENAME_SAVED_SEARCH,
        ID_REMOVE_SAVED_SEARCH,
        ID_LAST
    };

    FileSearch(FXApp* app, const FXString& title, int x = 0, int y = 0, int w = 0, int h = 0);
    virtual void create();
    using FXTopWindow::show;
    virtual void show(FXuint placement);
    virtual ~FileSearch();

    void setSearchPath(const FXString& path);
    void deselectAll()
    {
        results->killSelection(true);
    }
    FileList* getResults() const
    {
        return results;
    }
    void saveSettings();

    long onCmdBrowseLocation(FXObject*, FXSelector, void*);
    long onCmdToggleFilters(FXObject*, FXSelector, void*);
    long onCmdType(FXObject*, FXSelector, void*);
    long onCmdDate(FXObject*, FXSelector, void*);
    long onCmdClose(FXObject*, FXSelector, void*);
    long onCmdQuery(FXObject*, FXSelector, void*);
    long onChgQuery(FXObject*, FXSelector, void*);
    long onCmdFilter(FXObject*, FXSelector, void*);
    long onCmdStartStop(FXObject*, FXSelector, void*);
    long onUpdStartStop(FXObject*, FXSelector, void*);
    long onDebounce(FXObject*, FXSelector, void*);
    long onPoll(FXObject*, FXSelector, void*);
    long onCmdUnreadable(FXObject*, FXSelector, void*);
    long onCmdResetFilters(FXObject*, FXSelector, void*);
    long onCmdSaveSearch(FXObject*, FXSelector, void*);
    long onCmdManageSearches(FXObject*, FXSelector, void*);
    long onCmdSavedSearch(FXObject*, FXSelector, void*);
    long onCmdRenameSavedSearch(FXObject*, FXSelector, void*);
    long onCmdRemoveSavedSearch(FXObject*, FXSelector, void*);
    long onCmdExcludedFolders(FXObject*, FXSelector, void*);
    long onCmdAddExcludedFolder(FXObject*, FXSelector, void*);
    long onCmdRemoveExcludedFolder(FXObject*, FXSelector, void*);
    long onKeyPress(FXObject*, FXSelector, void*);
    long onResultsDoubleClicked(FXObject*, FXSelector, void*);
    long onResultsPopup(FXObject*, FXSelector, void*);
    long onCmdOpen(FXObject*, FXSelector, void*);
    long onCmdOpenFolder(FXObject*, FXSelector, void*);
    long onCmdFileAction(FXObject*, FXSelector, void*);
    long onCmdRename(FXObject*, FXSelector, void*);
    long onCmdInlineRename(FXObject*, FXSelector, void*);
    long onCmdSelectAll(FXObject*, FXSelector, void*);
    long onCmdFocusQuery(FXObject*, FXSelector, void*);
    long onUpdStatus(FXObject*, FXSelector, void*);
    long onUpdSelection(FXObject*, FXSelector, void*);
    long onUpdTrashDelete(FXObject*, FXSelector, void*);
    long onUpdSingleSelection(FXObject*, FXSelector, void*);
    long onUpdMultipleSelection(FXObject*, FXSelector, void*);
    long onUpdCompare(FXObject*, FXSelector, void*);
    long onUpdManageSelection(FXObject*, FXSelector, void*);

    // Most results kept in the list; the search stops there and asks for a narrower query
    static const int MaxResults = SearchEngine::MaxResults;
protected:
    struct SavedSearch
    {
        FXString name;
        FXString path;
        FXString text;
        FXuint types = 0;
        FXString otherTypes;
        int modified = 0;
        FXString modifiedFrom;
        FXString modifiedTo;
        FXString minSize;
        FXString maxSize;
        FXbool hidden = false;
        FXbool matchCase = false;
        FXbool regularExpression = false;
        FXbool followLinks = false;
        FXbool sameDrive = true;
        std::vector<std::string> excluded;
    };

    void startSearch();
    void stopSearch();
    void scheduleSearch();
    bool buildQuery(SearchQuery& q, FXString& problem);
    void showProgress(const SearchProgress& p);
    void loadSettings();
    void loadSavedSearches();
    void saveSavedSearches();
    void refreshSavedMenu();
    SavedSearch currentSearch(const FXString& name) const;
    void applySavedSearch(const SavedSearch& search);
    FilePanel* actionPanel() const;
    int selectedItem() const;
    FXbool trashDeleteAllowed(FXuint id);
    void showInFileManager(const FXString& path, FXbool selectItem);
    void addShortcut(const char* binding, const char* fallback, FXSelector sel);

    FXTextField* query = NULL;
    FXButton* location = NULL;
    FXButton* startstop = NULL;
    FXToggleButton* filterstoggle = NULL;
    FXMenuButton* savedbutton = NULL;
    FXMenuPane* savedmenu = NULL;
    FXMenuSeparator* savedseparator = NULL;
    std::vector<FXMenuCommand*> savedcommands;
    std::vector<SavedSearch> savedsearches;
    FXList* manageList = NULL;
    FXDialogBox* managerDialog = NULL;
    FXbool managingExcluded = false;
    FXScrollWindow* filterpane = NULL;
    FXVerticalFrame* sidebar = NULL;
    FXCheckButton* typecheck[7] = { NULL };
    FXTextField* otherext = NULL;
    ComboBox* datecombo = NULL;
    FXHorizontalFrame* customdates = NULL;
    FXTextField* datefrom = NULL;
    FXTextField* dateto = NULL;
    FXTextField* minsize = NULL;
    FXTextField* maxsize = NULL;
    FXCheckButton* hiddenfiles = NULL;
    FXCheckButton* matchcase = NULL;
    FXCheckButton* regex = NULL;
    FXCheckButton* followlinks = NULL;
    FXCheckButton* samedrive = NULL;
    FileList* results = NULL;
    FXLabel* status = NULL;
    FXButton* unreadable = NULL;
    FXString searchpath;
    SearchEngine engine;
    std::vector<std::string> incoming;      // Found paths not yet added to the list
    size_t incomingpos = 0;
    std::vector<std::string> excluded;
    FXlong started = 0;                     // Search start (ns), 0 when no search was run
    FXlong elapsed = 0;
    FXbool searching = false;
    FXbool limited = false;
    FXbool stopped = false;                 // The user stopped the last search
    unsigned long long checked = 0;
    SearchProgress lastprogress;            // Last status shown, redrawn after file actions
    int shownfound = -1;                    // Result count in the status, -1 when it shows no count

    FileSearch()
    {
    }

    FileSearch(const FileSearch&);
    FileSearch& operator=(const FileSearch&);
};

#endif
