// Standalone file and folder search window

#include "config.h"
#include "i18n.h"

#include <cstdio>
#include <ctime>
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>

#include <fx.h>
#include <fxkeys.h>
#include <FXInputDialog.h>
#include <glib.h>

#include "AppLogger.h"
#include "icons.h"
#include "xfeutils.h"
#include "FileDialog.h"
#include "FileDict.h"
#include "Execution.h"
#include "FileList.h"
#include "ComboBox.h"
#include "MessageBox.h"
#include "FilePanel.h"
#include "Theme.h"
#include "XFileExplorer.h"
#include "FileSearch.h"


extern FXMainWindow* mainWindow;


// Settings section
#define SECTION "FILE SEARCH"

// Delay after the last key press before a search starts (ms)
#define DEBOUNCE_DELAY 250

// How often found items are moved into the list (ms) and how long each move may take (ns)
#define POLL_INTERVAL 20
#define POLL_BUDGET 12000000LL
#define BACKLOG_INTERVAL 5

// Below this many results the list is kept sorted while the search runs
#define LIVE_SORT_LIMIT 5000


FXDEFMAP(FileSearch) FileSearchMap[] =
{
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_BROWSE_LOCATION, FileSearch::onCmdBrowseLocation),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_TOGGLE_FILTERS, FileSearch::onCmdToggleFilters),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_TYPE, FileSearch::onCmdType),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_DATE, FileSearch::onCmdDate),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_CLOSE, FileSearch::onCmdClose),
    FXMAPFUNC(SEL_CLOSE, 0, FileSearch::onCmdClose),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_SAVE_SEARCH, FileSearch::onCmdSaveSearch),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_MANAGE_SEARCHES, FileSearch::onCmdManageSearches),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_SAVED_SEARCHES, FileSearch::onCmdSavedSearch),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_RENAME_SAVED_SEARCH, FileSearch::onCmdRenameSavedSearch),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_REMOVE_SAVED_SEARCH, FileSearch::onCmdRemoveSavedSearch),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_EXCLUDED_FOLDERS, FileSearch::onCmdExcludedFolders),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_ADD_EXCLUDED_FOLDER, FileSearch::onCmdAddExcludedFolder),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_REMOVE_EXCLUDED_FOLDER, FileSearch::onCmdRemoveExcludedFolder),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_QUERY, FileSearch::onCmdQuery),
    FXMAPFUNC(SEL_CHANGED, FileSearch::ID_QUERY, FileSearch::onChgQuery),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_FILTER, FileSearch::onCmdFilter),
    FXMAPFUNC(SEL_CHANGED, FileSearch::ID_FILTER, FileSearch::onCmdFilter),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_START_STOP, FileSearch::onCmdStartStop),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_START_STOP, FileSearch::onUpdStartStop),
    FXMAPFUNC(SEL_TIMEOUT, FileSearch::ID_DEBOUNCE, FileSearch::onDebounce),
    FXMAPFUNC(SEL_TIMEOUT, FileSearch::ID_POLL, FileSearch::onPoll),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_UNREADABLE, FileSearch::onCmdUnreadable),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_RESET_FILTERS, FileSearch::onCmdResetFilters),
    FXMAPFUNC(SEL_KEYPRESS, 0, FileSearch::onKeyPress),
    FXMAPFUNC(SEL_DOUBLECLICKED, FileSearch::ID_RESULTS, FileSearch::onResultsDoubleClicked),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, FileSearch::ID_RESULTS, FileSearch::onResultsPopup),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_OPEN, FileSearch::onCmdOpen),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_OPEN_FOLDER, FileSearch::onCmdOpenFolder),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_OPEN_WITH, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_OPEN_DEFAULT, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_VIEW, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_EDIT, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_EDIT_WITH, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_EXECUTE, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_RUN_ADMINISTRATOR, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_RUN_TERMINAL, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_COMPARE, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_COMPARE_SIZES, FileSearch::onCmdFileAction),
#if defined(linux)
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_PACKAGE_QUERY, FileSearch::onCmdFileAction),
#endif
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_ADD_ARCHIVE, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_EXTRACT, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_EXTRACT_HERE, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_EXTRACT_FOLDER, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_RUN_SCRIPT, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_GO_SCRIPT_DIR, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_COPY, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_CUT, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_COPY_PATH, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_COPY_TO, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_MOVE_TO, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_LINK_TO, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_TRASH, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_DELETE, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_PROPERTIES, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_RENAME, FileSearch::onCmdRename),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_BULK_RENAME, FileSearch::onCmdFileAction),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_INLINE_RENAME, FileSearch::onCmdInlineRename),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_SELECT_ALL, FileSearch::onCmdSelectAll),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_DESELECT_ALL, FileSearch::onCmdSelectAll),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_INVERT_SELECTION, FileSearch::onCmdSelectAll),
    FXMAPFUNC(SEL_COMMAND, FileSearch::ID_FOCUS_QUERY, FileSearch::onCmdFocusQuery),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_STATUS, FileSearch::onUpdStatus),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_OPEN, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_OPEN_WITH, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_OPEN_DEFAULT, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_VIEW, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_EDIT, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_EDIT_WITH, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_EXECUTE, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_RUN_ADMINISTRATOR, FileSearch::onUpdSingleSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_RUN_TERMINAL, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_COMPARE, FileSearch::onUpdCompare),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_COMPARE_SIZES, FileSearch::onUpdMultipleSelection),
#if defined(linux)
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_PACKAGE_QUERY, FileSearch::onUpdSingleSelection),
#endif
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_ADD_ARCHIVE, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_EXTRACT, FileSearch::onUpdSingleSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_EXTRACT_HERE, FileSearch::onUpdSingleSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_EXTRACT_FOLDER, FileSearch::onUpdSingleSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_COPY, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_CUT, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_COPY_PATH, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_COPY_TO, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_MOVE_TO, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_LINK_TO, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_TRASH, FileSearch::onUpdTrashDelete),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_DELETE, FileSearch::onUpdTrashDelete),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_PROPERTIES, FileSearch::onUpdSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_OPEN_FOLDER, FileSearch::onUpdSingleSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_RENAME, FileSearch::onUpdSingleSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_BULK_RENAME, FileSearch::onUpdMultipleSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_RENAME_SAVED_SEARCH, FileSearch::onUpdManageSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_REMOVE_SAVED_SEARCH, FileSearch::onUpdManageSelection),
    FXMAPFUNC(SEL_UPDATE, FileSearch::ID_REMOVE_EXCLUDED_FOLDER, FileSearch::onUpdManageSelection),
};


FXIMPLEMENT(FileSearch, FXTopWindow, FileSearchMap, ARRAYNUMBER(FileSearchMap))


// Thousands separators make long counts readable
static FXString groupDigits(unsigned long long n)
{
    FXString digits = FXStringVal((FXulong)n);
    FXString out;
    for (int i = 0; i < digits.length(); i++)
    {
        if (i > 0 && (digits.length() - i) % 3 == 0)
        {
            out += ',';
        }
        out += digits[i];
    }
    return out;
}


static void setSearchStatus(FXLabel* label, const FXString& text)
{
    if (label->getText() != text)
    {
        label->setText(text);
        label->setTipText(text);
    }
}


// Parse YYYY-MM-DD as local time; end selects 23:59:59 of that day
static FXbool parseDate(const FXString& text, FXbool end, time_t& result)
{
    int y, m, d;
    char extra;
    if (sscanf(text.text(), "%d-%d-%d%c", &y, &m, &d, &extra) != 3 || m < 1 || m > 12 || d < 1 || d > 31)
    {
        return false;
    }
    struct tm t = {};
    t.tm_year = y - 1900;
    t.tm_mon = m - 1;
    t.tm_mday = d;
    t.tm_hour = end ? 23 : 0;
    t.tm_min = end ? 59 : 0;
    t.tm_sec = end ? 59 : 0;
    t.tm_isdst = -1;
    result = mktime(&t);
    return result != (time_t)-1 && t.tm_mday == d;
}


static FXGroupBox* sidebarGroup(FXComposite* parent, const FXString& title)
{
    return new FXGroupBox(parent, title, GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X,
                          0, 0, 0, 0, 8, 8, 4, 6, 2, 2);
}


static void readExcludedFolders(FXRegistry& reg, const FXString& key, std::vector<std::string>& folders)
{
    const FXString encodedKey = key + "_encoded";
    const FXbool encoded = reg.existingEntry(SECTION, encodedKey.text());
    const FXString list = reg.readStringEntry(SECTION, encoded ? encodedKey.text() : key.text(), "");
    folders.clear();
    for (int i = 0; i <= list.contains('\n'); ++i)
    {
        FXString folder = list.section('\n', i);
        if (folder.empty())
        {
            continue;
        }
        if (encoded)
        {
            gchar* decoded = g_uri_unescape_string(folder.text(), NULL);
            if (!decoded)
            {
                appLog(APP_LOG_ERRORS, "search-excluded-folder-invalid", key);
                continue;
            }
            folders.push_back(decoded);
            g_free(decoded);
        }
        else
        {
            folders.push_back(folder.text());
        }
    }
}


static void writeExcludedFolders(FXRegistry& reg, const FXString& key, const std::vector<std::string>& folders)
{
    FXString list;
    for (const std::string& folder : folders)
    {
        gchar* encoded = g_uri_escape_string(folder.c_str(), NULL, FALSE);
        if (!list.empty())
        {
            list += '\n';
        }
        list += encoded;
        g_free(encoded);
    }
    reg.writeStringEntry(SECTION, (key + "_encoded").text(), list.text());
    reg.deleteEntry(SECTION, key.text());
}


static FXbool promptSearchName(FXWindow* owner, const FXString& title, FXString& name)
{
    FXInputDialog dialog(owner, title, _("Search name:"), minisavefileicon);
    dialog.setText(name);
    xf_windowcolors(&dialog);
    if (!dialog.execute(PLACEMENT_OWNER))
    {
        return false;
    }
    name = dialog.getText().trim();
    if (name.empty() || name.contains('\t') || name.contains('\n') || name.contains('\r'))
    {
        MessageBox::error(owner, BOX_OK, title.text(), _("Enter a name without tabs or line breaks."));
        return false;
    }
    return true;
}


FileSearch::FileSearch(FXApp* app, const FXString& title, int x, int y, int w, int h) :
    FXTopWindow(app, title, NULL, NULL,
                DECOR_TITLE | DECOR_MINIMIZE | DECOR_MAXIMIZE | DECOR_CLOSE | DECOR_BORDER | DECOR_STRETCHABLE,
                x, y, w > 0 ? w : 1100, h > 0 ? h : 720, 0, 0, 0, 0, 0, 0)
{
    setIcon(minisearchicon);

    FXVerticalFrame* main = new FXVerticalFrame(this, LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_NONE,
                                                0, 0, 0, 0, 0, 0, 0, 0, 0, 0);

    // Top bar: location, query, search button, filters toggle and saved searches
    FXHorizontalFrame* topbar = new FXHorizontalFrame(main, LAYOUT_FILL_X | FRAME_NONE,
                                                      0, 0, 0, 0, 8, 8, 8, 8, 6, 0);
    location = new FXButton(topbar, FXString("\t") + _("Folder to search in"), minifoldericon, this,
                            ID_BROWSE_LOCATION, FRAME_GROOVE | ICON_BEFORE_TEXT | JUSTIFY_LEFT | LAYOUT_CENTER_Y |
                            LAYOUT_FIX_WIDTH, 0, 0, 220, 0, 6, 6, 3, 3);
    new FXLabel(topbar, "", minisearchicon, LAYOUT_CENTER_Y);
    query = new FXTextField(topbar, 30, this, ID_QUERY, TEXTFIELD_NORMAL | LAYOUT_FILL_X | LAYOUT_CENTER_Y,
                            0, 0, 0, 0, 4, 4, 3, 3);
    query->setTipText(_("Words in any order; use * and ? as wildcards"));
    startstop = new FXButton(topbar, _("&Search\tStart or stop searching (Enter / Esc)"), NULL, this,
                             ID_START_STOP, FRAME_GROOVE | LAYOUT_CENTER_Y, 0, 0, 0, 0, 14, 14, 3, 3);
    filterstoggle = new FXToggleButton(topbar, _("Filters") + FXString("\t") + _("Hide filters"),
                                       _("Filters") + FXString("\t") + _("Show filters"), minifiltericon,
                                       minifiltericon, this, ID_TOGGLE_FILTERS, FRAME_GROOVE | ICON_BEFORE_TEXT |
                                       LAYOUT_CENTER_Y, 0, 0, 0, 0, 6, 6, 3, 3);
    filterstoggle->setState(true);

    savedmenu = new FXMenuPane(this);
    new FXMenuCaption(savedmenu, _("Saved searches"));
    new FXMenuSeparator(savedmenu);
    new FXMenuCommand(savedmenu, _("Save Current Search..."), minisavefileicon, this, ID_SAVE_SEARCH);
    new FXMenuCommand(savedmenu, _("Manage Saved Searches..."), NULL, this, ID_MANAGE_SEARCHES);
    savedbutton = new FXMenuButton(topbar, _("Saved\tSaved searches"), minibookmarkicon, savedmenu,
                                   MENUBUTTON_DOWN | MENUBUTTON_ATTACH_RIGHT | FRAME_GROOVE | ICON_BEFORE_TEXT |
                                   LAYOUT_CENTER_Y, 0, 0, 0, 0, 6, 6, 3, 3);

    new FXHorizontalSeparator(main, SEPARATOR_GROOVE | LAYOUT_FILL_X);

    // Body: filters sidebar and results
    FXSplitter* body = new FXSplitter(main, SPLITTER_HORIZONTAL | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    filterpane = new FXScrollWindow(body, HSCROLLING_OFF | LAYOUT_FIX_WIDTH | LAYOUT_FILL_Y,
                                                    0, 0, 290, 0);
    sidebar = new FXVerticalFrame(filterpane, LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_NONE,
                                  0, 0, 0, 0, 8, 6, 6, 6, 0, 8);

    FXGroupBox* typegroup = sidebarGroup(sidebar, _("File type"));
    const char* typenames[] =
    {
        _("Any"), _("Folders"), _("Documents"), _("Images"), _("Audio"), _("Video"), _("Archives")
    };
    FXMatrix* typematrix = new FXMatrix(typegroup, 2, MATRIX_BY_COLUMNS | LAYOUT_FILL_X,
                                        0, 0, 0, 0, 0, 0, 0, 0, 6, 2);
    for (int i = 0; i < 7; i++)
    {
        typecheck[i] = new FXCheckButton(typematrix, typenames[i], this, ID_TYPE, CHECKBUTTON_NORMAL | LAYOUT_FILL_COLUMN);
    }
    typecheck[0]->setCheck(true);
    FXHorizontalFrame* otherrow = new FXHorizontalFrame(typegroup, LAYOUT_FILL_X | FRAME_NONE,
                                                        0, 0, 0, 0, 0, 0, 2, 0, 4, 0);
    new FXLabel(otherrow, _("Other:"), NULL, LAYOUT_CENTER_Y);
    otherext = new FXTextField(otherrow, 8, this, ID_FILTER, TEXTFIELD_NORMAL | LAYOUT_FILL_X);
    otherext->setTipText(_("Extensions separated by spaces, for example: iso img"));

    FXGroupBox* dategroup = sidebarGroup(sidebar, _("Modified"));
    const char* datenames[] =
    {
        _("Any time"), _("Today"), _("Past 7 days"), _("Past 30 days"), _("Past year"), _("Custom range")
    };
    datecombo = new ComboBox(dategroup, 12, false, false, this, ID_DATE, COMBOBOX_STATIC | LAYOUT_FILL_X);
    for (int i = 0; i < 6; i++)
    {
        datecombo->appendItem(datenames[i]);
    }
    datecombo->setNumVisible(6);
    datecombo->setCurrentItem(0);
    customdates = new FXHorizontalFrame(dategroup, LAYOUT_FILL_X | FRAME_NONE, 0, 0, 0, 0, 0, 0, 2, 0, 4, 0);
    new FXLabel(customdates, _("From"), NULL, LAYOUT_CENTER_Y);
    datefrom = new FXTextField(customdates, 8, this, ID_FILTER, TEXTFIELD_NORMAL | LAYOUT_FILL_X);
    datefrom->setTipText(_("From date (YYYY-MM-DD)"));
    new FXLabel(customdates, _("to"), NULL, LAYOUT_CENTER_Y);
    dateto = new FXTextField(customdates, 8, this, ID_FILTER, TEXTFIELD_NORMAL | LAYOUT_FILL_X);
    dateto->setTipText(_("To date (YYYY-MM-DD)"));
    customdates->hide();

    FXGroupBox* sizegroup = sidebarGroup(sidebar, _("Size"));
    FXMatrix* sizematrix = new FXMatrix(sizegroup, 3, MATRIX_BY_COLUMNS | LAYOUT_FILL_X,
                                        0, 0, 0, 0, 0, 0, 0, 0, 4, 4);
    new FXLabel(sizematrix, _("At least:"), NULL, LAYOUT_CENTER_Y);
    minsize = new FXTextField(sizematrix, 6, this, ID_FILTER, TEXTFIELD_NORMAL | TEXTFIELD_REAL | LAYOUT_FILL_COLUMN);
    new FXLabel(sizematrix, _("MB"), NULL, LAYOUT_CENTER_Y);
    new FXLabel(sizematrix, _("At most:"), NULL, LAYOUT_CENTER_Y);
    maxsize = new FXTextField(sizematrix, 6, this, ID_FILTER, TEXTFIELD_NORMAL | TEXTFIELD_REAL | LAYOUT_FILL_COLUMN);
    new FXLabel(sizematrix, _("MB"), NULL, LAYOUT_CENTER_Y);

    FXGroupBox* optgroup = sidebarGroup(sidebar, _("Options"));
    hiddenfiles = new FXCheckButton(optgroup, _("Hidden files\tAlso find files and folders whose names start with a dot"), this, ID_FILTER);
    matchcase = new FXCheckButton(optgroup, _("Match case\tTreat upper and lower case letters as different"), this, ID_FILTER);
    regex = new FXCheckButton(optgroup, _("Regular expression\tTreat the search text as a regular expression"), this, ID_FILTER);
    followlinks = new FXCheckButton(optgroup, _("Follow links\tSearch inside folders reached through symbolic links"), this, ID_FILTER);
    samedrive = new FXCheckButton(optgroup, _("Stay on this drive\tDon't search other drives or network folders mounted inside the location"), this, ID_FILTER);
    samedrive->setCheck(true);

    new FXButton(sidebar, _("Excluded Folders...\tFolders that are never searched"), minifolderlockedicon, this,
                 ID_EXCLUDED_FOLDERS, FRAME_GROOVE | ICON_BEFORE_TEXT | LAYOUT_FILL_X, 0, 0, 0, 0, 6, 6, 3, 3);
    new FXButton(sidebar, _("Reset Filters\tShow everything that matches the search text"), NULL, this,
                 ID_RESET_FILTERS, FRAME_GROOVE | LAYOUT_FILL_X, 0, 0, 0, 0, 6, 6, 3, 3);

    FXuint idCol[] =
    {
        FileList::ID_COL_NAME, FileList::ID_COL_DIRNAME, FileList::ID_COL_SIZE, FileList::ID_COL_TYPE,
        FileList::ID_COL_DATE
    };
    FXVerticalFrame* resultsframe = new FXVerticalFrame(body, LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_NONE,
                                                        0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    results = new FileList(this, resultsframe, idCol, ARRAYNUMBER(idCol), this, ID_RESULTS, 0, 0, 0,
                           LAYOUT_FILL_X | LAYOUT_FILL_Y | ICONLIST_DETAILED | ICONLIST_EXTENDEDSELECT |
                           FILELIST_SEARCH);
    results->setHeaderSize(0, 215);
    results->setHeaderSize(1, 180);
    results->setHeaderSize(2, 75);
    results->setHeaderSize(3, 115);
    results->setHeaderSize(4, 150);
    FileList::ColumnSizing sizing;
    sizing.mode = FileList::ColumnSizing::MANUAL;
    results->setColumnSizing(sizing);
    results->setInlineEditTarget(this, ID_INLINE_RENAME);

    // The file manager's key bindings also work on the results
    addShortcut("open", "Ctrl-O", ID_OPEN);
    addShortcut("view", "Shift-F4", ID_VIEW);
    addShortcut("edit", "F4", ID_EDIT);
    addShortcut("compare", "F8", ID_COMPARE);
    addShortcut("copy", "Ctrl-C", ID_COPY);
    addShortcut("cut", "Ctrl-X", ID_CUT);
    addShortcut("copy_names", "Ctrl-Shift-N", ID_COPY_PATH);
    addShortcut("copy_to", "F5", ID_COPY_TO);
    addShortcut("move_to", "F6", ID_MOVE_TO);
    addShortcut("symlink_to", "Ctrl-S", ID_LINK_TO);
    addShortcut("rename", "F2", ID_RENAME);
    addShortcut("move_to_trash", "Del", ID_TRASH);
    addShortcut("delete", "Shift-Del", ID_DELETE);
    addShortcut("properties", "F9", ID_PROPERTIES);
    addShortcut("select_all", "Ctrl-A", ID_SELECT_ALL);
    addShortcut("deselect_all", "Ctrl-Shift-A", ID_DESELECT_ALL);
    addShortcut("invert_selection", "Ctrl-I", ID_INVERT_SELECTION);
    addShortcut("search", "Ctrl-F", ID_FOCUS_QUERY);

    // Status bar
    new FXHorizontalSeparator(main, SEPARATOR_GROOVE | LAYOUT_FILL_X);
    FXHorizontalFrame* statusbar = new FXHorizontalFrame(main, LAYOUT_FILL_X | FRAME_NONE,
                                                         0, 0, 0, 0, 8, 8, 3, 3, 8, 0);
    new FXButton(statusbar, _("&Close"), NULL, this, ID_CLOSE, FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y,
                 0, 0, 0, 0, 14, 14, 2, 2);
    status = new FXLabel(statusbar, _("Type to search."), NULL, LAYOUT_FILL_X | LAYOUT_CENTER_Y | JUSTIFY_LEFT);
    status->setTarget(this);
    status->setSelector(ID_STATUS);
    unreadable = new FXButton(statusbar, "", NULL, this, ID_UNREADABLE,
                              FRAME_NONE | LAYOUT_CENTER_Y | BUTTON_TOOLBAR, 0, 0, 0, 0, 4, 4, 0, 0);
    unreadable->setTipText(_("Show the folders that could not be read"));
    unreadable->hide();

    // Background searches join the folder scan abort used before unmounting drives
    SearchEngine::setScanHooks(FileList::folderScanGenerationNow, FileList::folderScanBegin,
                               FileList::folderScanEnd);

    setSearchPath(FXSystem::getHomeDirectory());
    loadSettings();
}


FileSearch::~FileSearch()
{
    saveSettings();
    getApp()->removeTimeout(this, ID_DEBOUNCE);
    getApp()->removeTimeout(this, ID_POLL);
    engine.stop();
    delete savedmenu;
}


void FileSearch::create()
{
    xf_windowcolors(this);
    FXTopWindow::create();
    savedmenu->create();
    query->setFocus();
}


// Every time the window comes up, typing replaces the previous search text
void FileSearch::show(FXuint placement)
{
    FXint xpos = getX();
    FXint ypos = getY();
    FXint width = getWidth();
    FXint height = getHeight();
    FXTopWindow::show(placement);
    position(xpos, ypos, width, height);
    query->setFocus();
    query->selectAll();
}


void FileSearch::setSearchPath(const FXString& path)
{
    const FXbool changed = searchpath != path;
    searchpath = path;
    FXString shown = path;
    const FXString home = FXSystem::getHomeDirectory();
    if (shown == home)
    {
        shown = _("Home");
    }
    else if (shown.left(home.length() + 1) == home + PATHSEPSTRING)
    {
        shown = "~" + shown.mid(home.length(), shown.length());
    }
    location->setText(shown);
    location->setTipText(path);
    if (changed && this->shown())
    {
        scheduleSearch();
    }
}


long FileSearch::onCmdBrowseLocation(FXObject*, FXSelector, void*)
{
    FileDialog browse(this, _("Search In"));
    browse.setSelectMode(SELECT_FILE_DIRECTORY);
    browse.setDirectory(searchpath);
    if (browse.execute(PLACEMENT_OWNER))
    {
        setSearchPath(browse.getFilename());
        scheduleSearch();
    }
    return 1;
}


long FileSearch::onCmdToggleFilters(FXObject*, FXSelector, void*)
{
    if (filterstoggle->getState())
    {
        filterpane->show();
    }
    else
    {
        filterpane->hide();
    }
    filterpane->getParent()->recalc();
    return 1;
}


long FileSearch::onCmdType(FXObject* sender, FXSelector, void*)
{
    // "Any" and specific types are mutually exclusive
    if (sender == typecheck[0])
    {
        for (int i = 1; i < 7; i++)
        {
            typecheck[i]->setCheck(false);
        }
        typecheck[0]->setCheck(true);
        scheduleSearch();
        return 1;
    }
    FXbool anyType = false;
    for (int i = 1; i < 7; i++)
    {
        anyType |= typecheck[i]->getCheck() == true;
    }
    typecheck[0]->setCheck(!anyType);
    scheduleSearch();
    return 1;
}


long FileSearch::onCmdDate(FXObject*, FXSelector, void*)
{
    if (datecombo->getCurrentItem() == 5)
    {
        customdates->show();
    }
    else
    {
        customdates->hide();
    }
    sidebar->recalc();
    scheduleSearch();
    return 1;
}


long FileSearch::onCmdClose(FXObject*, FXSelector, void*)
{
    stopSearch();
    saveSettings();
    hide();
    return 1;
}


void FileSearch::loadSettings()
{
    FXRegistry& reg = getApp()->reg();
    FXint xpos = reg.readIntEntry(SECTION, "x", getX());
    FXint ypos = reg.readIntEntry(SECTION, "y", getY());
    FXint width = reg.readIntEntry(SECTION, "width", getWidth() > 0 ? getWidth() : 1100);
    FXint height = reg.readIntEntry(SECTION, "height", getHeight() > 0 ? getHeight() : 720);
    xf_fitwindowtoscreen(width, height, &xpos, &ypos);
    position(xpos, ypos, width, height);

    FXbool showfilters = reg.readUnsignedEntry(SECTION, "show_filters", true);
    filterstoggle->setState(showfilters);
    if (!showfilters)
    {
        filterpane->hide();
    }
    filterpane->setWidth(reg.readIntEntry(SECTION, "filters_width", 290));
    FXuint types = reg.readUnsignedEntry(SECTION, "types", 0);
    for (int i = 1; i < 7; i++)
    {
        typecheck[i]->setCheck((types >> (i - 1)) & 1);
    }
    typecheck[0]->setCheck(!(types & 63));
    otherext->setText(reg.readStringEntry(SECTION, "other_types", ""));
    int date = reg.readIntEntry(SECTION, "modified", 0);
    datecombo->setCurrentItem(FXCLAMP(0, date, 5));
    datefrom->setText(reg.readStringEntry(SECTION, "modified_from", ""));
    dateto->setText(reg.readStringEntry(SECTION, "modified_to", ""));
    if (date == 5)
    {
        customdates->show();
    }
    minsize->setText(reg.readStringEntry(SECTION, "min_size", ""));
    maxsize->setText(reg.readStringEntry(SECTION, "max_size", ""));
    hiddenfiles->setCheck(reg.readUnsignedEntry(SECTION, "hidden", false));
    matchcase->setCheck(reg.readUnsignedEntry(SECTION, "match_case", false));
    regex->setCheck(reg.readUnsignedEntry(SECTION, "regex", false));
    followlinks->setCheck(reg.readUnsignedEntry(SECTION, "follow_links", false));
    samedrive->setCheck(reg.readUnsignedEntry(SECTION, "same_drive", true));
    readExcludedFolders(reg, "excluded", excluded);
    results->bindColumnSettings(SECTION, "");
    if (!reg.existingEntry(SECTION, "column_modedefault"))
    {
        for (int i = 0; i < 5 && i < results->getNumHeaders(); i++)
        {
            FXString key = "column" + FXStringVal(i);
            int size = reg.readIntEntry(SECTION, key.text(), 0);
            if (size > 10)
            {
                results->setHeaderSize(i, size);
            }
        }
    }
    loadSavedSearches();
    refreshSavedMenu();
}


void FileSearch::saveSettings()
{
    FXRegistry& reg = getApp()->reg();
    reg.writeUnsignedEntry(SECTION, "show_filters", filterstoggle->getState());
    reg.writeIntEntry(SECTION, "filters_width", filterpane->getWidth());
    FXuint types = 0;
    for (int i = 1; i < 7; i++)
    {
        if (typecheck[i]->getCheck() == true)
        {
            types |= 1 << (i - 1);
        }
    }
    reg.writeUnsignedEntry(SECTION, "types", types);
    reg.writeStringEntry(SECTION, "other_types", otherext->getText().text());
    reg.writeIntEntry(SECTION, "modified", datecombo->getCurrentItem());
    reg.writeStringEntry(SECTION, "modified_from", datefrom->getText().text());
    reg.writeStringEntry(SECTION, "modified_to", dateto->getText().text());
    reg.writeStringEntry(SECTION, "min_size", minsize->getText().text());
    reg.writeStringEntry(SECTION, "max_size", maxsize->getText().text());
    reg.writeUnsignedEntry(SECTION, "hidden", hiddenfiles->getCheck() == true);
    reg.writeUnsignedEntry(SECTION, "match_case", matchcase->getCheck() == true);
    reg.writeUnsignedEntry(SECTION, "regex", regex->getCheck() == true);
    reg.writeUnsignedEntry(SECTION, "follow_links", followlinks->getCheck() == true);
    reg.writeUnsignedEntry(SECTION, "same_drive", samedrive->getCheck() == true);
    writeExcludedFolders(reg, "excluded", excluded);
    FileList::saveColumnSizing(reg, SECTION, "default", results->getColumnSizing());
    if (shown())
    {
        reg.writeIntEntry(SECTION, "x", getX());
        reg.writeIntEntry(SECTION, "y", getY());
        reg.writeIntEntry(SECTION, "width", getWidth());
        reg.writeIntEntry(SECTION, "height", getHeight());
    }
}


void FileSearch::loadSavedSearches()
{
    FXRegistry& reg = getApp()->reg();
    int count = FXCLAMP(0, reg.readIntEntry(SECTION, "saved_count", 0), 128);
    savedsearches.clear();
    for (int i = 0; i < count; ++i)
    {
        FXString prefix = "saved" + FXStringVal(i) + "_";
        SavedSearch search;
        search.name = reg.readStringEntry(SECTION, (prefix + "name").text(), "");
        if (search.name.empty())
        {
            continue;
        }
        search.path = reg.readStringEntry(SECTION, (prefix + "path").text(), "");
        search.text = reg.readStringEntry(SECTION, (prefix + "text").text(), "");
        search.types = reg.readUnsignedEntry(SECTION, (prefix + "types").text(), 0);
        search.otherTypes = reg.readStringEntry(SECTION, (prefix + "other_types").text(), "");
        search.modified = FXCLAMP(0, reg.readIntEntry(SECTION, (prefix + "modified").text(), 0), 5);
        search.modifiedFrom = reg.readStringEntry(SECTION, (prefix + "modified_from").text(), "");
        search.modifiedTo = reg.readStringEntry(SECTION, (prefix + "modified_to").text(), "");
        search.minSize = reg.readStringEntry(SECTION, (prefix + "min_size").text(), "");
        search.maxSize = reg.readStringEntry(SECTION, (prefix + "max_size").text(), "");
        search.hidden = reg.readUnsignedEntry(SECTION, (prefix + "hidden").text(), false);
        search.matchCase = reg.readUnsignedEntry(SECTION, (prefix + "match_case").text(), false);
        search.regularExpression = reg.readUnsignedEntry(SECTION, (prefix + "regex").text(), false);
        search.followLinks = reg.readUnsignedEntry(SECTION, (prefix + "follow_links").text(), false);
        search.sameDrive = reg.readUnsignedEntry(SECTION, (prefix + "same_drive").text(), true);
        readExcludedFolders(reg, prefix + "excluded", search.excluded);
        savedsearches.push_back(search);
    }
}


void FileSearch::saveSavedSearches()
{
    FXRegistry& reg = getApp()->reg();
    const char* fields[] =
    {
        "name", "path", "text", "types", "other_types", "modified", "modified_from", "modified_to",
        "min_size", "max_size", "hidden", "match_case", "regex", "follow_links", "same_drive", "excluded",
        "excluded_encoded"
    };
    int oldCount = FXCLAMP(0, reg.readIntEntry(SECTION, "saved_count", 0), 128);
    for (int i = 0; i < oldCount; ++i)
    {
        FXString prefix = "saved" + FXStringVal(i) + "_";
        for (const char* field : fields)
        {
            reg.deleteEntry(SECTION, (prefix + field).text());
        }
    }
    reg.writeIntEntry(SECTION, "saved_count", savedsearches.size());
    for (size_t i = 0; i < savedsearches.size(); ++i)
    {
        const SavedSearch& search = savedsearches[i];
        FXString prefix = "saved" + FXStringVal(i) + "_";
        reg.writeStringEntry(SECTION, (prefix + "name").text(), search.name.text());
        reg.writeStringEntry(SECTION, (prefix + "path").text(), search.path.text());
        reg.writeStringEntry(SECTION, (prefix + "text").text(), search.text.text());
        reg.writeUnsignedEntry(SECTION, (prefix + "types").text(), search.types);
        reg.writeStringEntry(SECTION, (prefix + "other_types").text(), search.otherTypes.text());
        reg.writeIntEntry(SECTION, (prefix + "modified").text(), search.modified);
        reg.writeStringEntry(SECTION, (prefix + "modified_from").text(), search.modifiedFrom.text());
        reg.writeStringEntry(SECTION, (prefix + "modified_to").text(), search.modifiedTo.text());
        reg.writeStringEntry(SECTION, (prefix + "min_size").text(), search.minSize.text());
        reg.writeStringEntry(SECTION, (prefix + "max_size").text(), search.maxSize.text());
        reg.writeUnsignedEntry(SECTION, (prefix + "hidden").text(), search.hidden);
        reg.writeUnsignedEntry(SECTION, (prefix + "match_case").text(), search.matchCase);
        reg.writeUnsignedEntry(SECTION, (prefix + "regex").text(), search.regularExpression);
        reg.writeUnsignedEntry(SECTION, (prefix + "follow_links").text(), search.followLinks);
        reg.writeUnsignedEntry(SECTION, (prefix + "same_drive").text(), search.sameDrive);
        writeExcludedFolders(reg, prefix + "excluded", search.excluded);
    }
}


FileSearch::SavedSearch FileSearch::currentSearch(const FXString& name) const
{
    SavedSearch search;
    search.name = name;
    search.path = searchpath;
    search.text = query->getText();
    for (int i = 1; i < 7; ++i)
    {
        if (typecheck[i]->getCheck())
        {
            search.types |= 1U << (i - 1);
        }
    }
    search.otherTypes = otherext->getText();
    search.modified = datecombo->getCurrentItem();
    search.modifiedFrom = datefrom->getText();
    search.modifiedTo = dateto->getText();
    search.minSize = minsize->getText();
    search.maxSize = maxsize->getText();
    search.hidden = hiddenfiles->getCheck();
    search.matchCase = matchcase->getCheck();
    search.regularExpression = regex->getCheck();
    search.followLinks = followlinks->getCheck();
    search.sameDrive = samedrive->getCheck();
    search.excluded = excluded;
    return search;
}


void FileSearch::applySavedSearch(const SavedSearch& search)
{
    stopSearch();
    setSearchPath(search.path);
    query->setText(search.text);
    for (int i = 1; i < 7; ++i)
    {
        typecheck[i]->setCheck((search.types >> (i - 1)) & 1);
    }
    typecheck[0]->setCheck(search.types == 0);
    otherext->setText(search.otherTypes);
    datecombo->setCurrentItem(search.modified);
    datefrom->setText(search.modifiedFrom);
    dateto->setText(search.modifiedTo);
    minsize->setText(search.minSize);
    maxsize->setText(search.maxSize);
    hiddenfiles->setCheck(search.hidden);
    matchcase->setCheck(search.matchCase);
    regex->setCheck(search.regularExpression);
    followlinks->setCheck(search.followLinks);
    samedrive->setCheck(search.sameDrive);
    excluded = search.excluded;
    if (search.modified == 5)
    {
        customdates->show();
    }
    else
    {
        customdates->hide();
    }
    sidebar->recalc();
    scheduleSearch();
}


void FileSearch::refreshSavedMenu()
{
    for (FXMenuCommand* command : savedcommands)
    {
        delete command;
    }
    savedcommands.clear();
    if (savedseparator)
    {
        delete savedseparator;
    }
    if (savedsearches.empty())
    {
        savedseparator = NULL;
        return;
    }
    savedseparator = new FXMenuSeparator(savedmenu);
    for (const SavedSearch& search : savedsearches)
    {
        FXString label;
        for (int i = 0; i < search.name.length(); ++i)
        {
            label += search.name[i];
            if (search.name[i] == '&')
            {
                label += '&';
            }
        }
        savedcommands.push_back(new FXMenuCommand(savedmenu, label, NULL, this, ID_SAVED_SEARCHES));
    }
    if (id())
    {
        savedmenu->create();
    }
}


long FileSearch::onCmdSaveSearch(FXObject*, FXSelector, void*)
{
    FXString name;
    if (!promptSearchName(this, _("Save Search"), name))
    {
        return 1;
    }
    size_t index = 0;
    for (; index < savedsearches.size(); ++index)
    {
        if (savedsearches[index].name == name)
        {
            if (MessageBox::question(this, BOX_YES_NO, _("Replace Saved Search"),
                                     _("A saved search named %s already exists. Replace it?"), name.text()) !=
                BOX_CLICKED_YES)
            {
                return 1;
            }
            savedsearches[index] = currentSearch(name);
            saveSavedSearches();
            refreshSavedMenu();
            return 1;
        }
    }
    if (savedsearches.size() >= 128)
    {
        MessageBox::error(this, BOX_OK, _("Save Search"), _("At most 128 searches can be saved."));
        return 1;
    }
    savedsearches.push_back(currentSearch(name));
    saveSavedSearches();
    refreshSavedMenu();
    return 1;
}


long FileSearch::onCmdManageSearches(FXObject*, FXSelector, void*)
{
    FXDialogBox dialog(this, _("Manage Saved Searches"),
                       DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE | DECOR_RESIZE,
                       0, 0, 420, 320);
    FXVerticalFrame* contents = new FXVerticalFrame(&dialog, LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_NONE,
                                                    0, 0, 0, 0, 10, 10, 8, 8, 6, 6);
    new FXLabel(contents, _("Saved searches:"));
    manageList = new FXList(contents, NULL, 0,
                            LIST_BROWSESELECT | LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_SUNKEN | FRAME_THICK);
    for (const SavedSearch& search : savedsearches)
    {
        manageList->appendItem(search.name);
    }
    if (!savedsearches.empty())
    {
        manageList->setCurrentItem(0);
    }
    DialogButtonBox* buttons = new DialogButtonBox(&dialog);
    new FXButton(buttons, _("&Rename..."), NULL, this, ID_RENAME_SAVED_SEARCH,
                 FRAME_GROOVE | LAYOUT_RIGHT, 0, 0, 0, 0, 12, 8, 4, 4);
    new FXButton(buttons, _("&Remove"), NULL, this, ID_REMOVE_SAVED_SEARCH,
                 FRAME_GROOVE | LAYOUT_RIGHT, 0, 0, 0, 0, 12, 8, 4, 4);
    new FXButton(buttons, _("&Close"), NULL, &dialog, FXDialogBox::ID_CANCEL,
                 FRAME_GROOVE | LAYOUT_RIGHT, 0, 0, 0, 0, 12, 8, 4, 4);
    managerDialog = &dialog;
    managingExcluded = false;
    xf_scrollabledialog(&dialog);
    xf_windowcolors(&dialog);
    dialog.execute(PLACEMENT_OWNER);
    managerDialog = NULL;
    manageList = NULL;
    return 1;
}


long FileSearch::onCmdSavedSearch(FXObject* sender, FXSelector, void*)
{
    for (size_t i = 0; i < savedcommands.size(); ++i)
    {
        if (savedcommands[i] == sender)
        {
            applySavedSearch(savedsearches[i]);
            return 1;
        }
    }
    return 1;
}


long FileSearch::onCmdRenameSavedSearch(FXObject*, FXSelector, void*)
{
    if (!manageList || managingExcluded || !managerDialog)
    {
        return 1;
    }
    int index = manageList->getCurrentItem();
    if (index < 0 || (size_t)index >= savedsearches.size())
    {
        return 1;
    }
    FXString name = savedsearches[index].name;
    if (!promptSearchName(managerDialog, _("Rename Saved Search"), name) || name == savedsearches[index].name)
    {
        return 1;
    }
    for (const SavedSearch& search : savedsearches)
    {
        if (search.name == name)
        {
            MessageBox::error(managerDialog, BOX_OK, _("Rename Saved Search"),
                              _("A saved search named %s already exists."), name.text());
            return 1;
        }
    }
    savedsearches[index].name = name;
    manageList->setItemText(index, name);
    saveSavedSearches();
    refreshSavedMenu();
    return 1;
}


long FileSearch::onCmdRemoveSavedSearch(FXObject*, FXSelector, void*)
{
    if (!manageList || managingExcluded)
    {
        return 1;
    }
    int index = manageList->getCurrentItem();
    if (index < 0 || (size_t)index >= savedsearches.size())
    {
        return 1;
    }
    savedsearches.erase(savedsearches.begin() + index);
    saveSavedSearches();
    refreshSavedMenu();
    manageList->removeItem(index);
    if (manageList->getNumItems() > 0)
    {
        manageList->setCurrentItem(FXMIN(index, manageList->getNumItems() - 1));
    }
    return 1;
}


long FileSearch::onCmdExcludedFolders(FXObject*, FXSelector, void*)
{
    const std::vector<std::string> previous = excluded;
    FXDialogBox dialog(this, _("Excluded Folders"),
                       DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE | DECOR_RESIZE,
                       0, 0, 560, 360);
    FXVerticalFrame* contents = new FXVerticalFrame(&dialog, LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_NONE,
                                                    0, 0, 0, 0, 10, 10, 8, 8, 6, 6);
    new FXLabel(contents, _("These folders and their contents are skipped:"));
    manageList = new FXList(contents, NULL, 0,
                            LIST_BROWSESELECT | LAYOUT_FILL_X | LAYOUT_FILL_Y | FRAME_SUNKEN | FRAME_THICK);
    for (const std::string& folder : excluded)
    {
        manageList->appendItem(folder.c_str());
    }
    if (!excluded.empty())
    {
        manageList->setCurrentItem(0);
    }
    DialogButtonBox* buttons = new DialogButtonBox(&dialog);
    new FXButton(buttons, _("&Add Folder..."), NULL, this, ID_ADD_EXCLUDED_FOLDER,
                 FRAME_GROOVE | LAYOUT_RIGHT, 0, 0, 0, 0, 12, 8, 4, 4);
    new FXButton(buttons, _("&Remove"), NULL, this, ID_REMOVE_EXCLUDED_FOLDER,
                 FRAME_GROOVE | LAYOUT_RIGHT, 0, 0, 0, 0, 12, 8, 4, 4);
    new FXButton(buttons, _("&Close"), NULL, &dialog, FXDialogBox::ID_CANCEL,
                 FRAME_GROOVE | LAYOUT_RIGHT, 0, 0, 0, 0, 12, 8, 4, 4);
    managerDialog = &dialog;
    managingExcluded = true;
    xf_scrollabledialog(&dialog);
    xf_windowcolors(&dialog);
    dialog.execute(PLACEMENT_OWNER);
    managerDialog = NULL;
    manageList = NULL;
    managingExcluded = false;
    saveSettings();
    if (excluded != previous)
    {
        scheduleSearch();
    }
    return 1;
}


long FileSearch::onCmdAddExcludedFolder(FXObject*, FXSelector, void*)
{
    if (!manageList || !managingExcluded || !managerDialog)
    {
        return 1;
    }
    FileDialog browse(managerDialog, _("Exclude Folder"));
    browse.setSelectMode(SELECT_FILE_DIRECTORY);
    browse.setDirectory(FXSystem::getHomeDirectory());
    if (!browse.execute(PLACEMENT_OWNER))
    {
        return 1;
    }
    FXString path = browse.getFilename();
    if (!xf_isdirectory(path))
    {
        MessageBox::error(managerDialog, BOX_OK, _("Exclude Folder"), _("Select an existing folder."));
        return 1;
    }
    for (const std::string& folder : excluded)
    {
        if (folder == path.text())
        {
            MessageBox::information(managerDialog, BOX_OK, _("Exclude Folder"),
                                    _("This folder is already excluded."));
            return 1;
        }
    }
    excluded.push_back(path.text());
    manageList->appendItem(path);
    manageList->setCurrentItem(manageList->getNumItems() - 1);
    saveSettings();
    return 1;
}


long FileSearch::onCmdRemoveExcludedFolder(FXObject*, FXSelector, void*)
{
    if (!manageList || !managingExcluded)
    {
        return 1;
    }
    int index = manageList->getCurrentItem();
    if (index < 0 || (size_t)index >= excluded.size())
    {
        return 1;
    }
    excluded.erase(excluded.begin() + index);
    manageList->removeItem(index);
    if (manageList->getNumItems() > 0)
    {
        manageList->setCurrentItem(FXMIN(index, manageList->getNumItems() - 1));
    }
    saveSettings();
    return 1;
}


bool FileSearch::buildQuery(SearchQuery& q, FXString& problem)
{
    q.root = searchpath.text();
    q.text = query->getText().text();
    q.regex = regex->getCheck() == true;
    q.matchcase = matchcase->getCheck() == true;
    q.hidden = hiddenfiles->getCheck() == true;
    q.followlinks = followlinks->getCheck() == true;
    q.samedrive = samedrive->getCheck() == true;
    q.excluded = excluded;

    const unsigned typebits[] =
    {
        0, SearchQuery::TYPE_FOLDERS, SearchQuery::TYPE_DOCUMENTS, SearchQuery::TYPE_IMAGES,
        SearchQuery::TYPE_AUDIO, SearchQuery::TYPE_VIDEO, SearchQuery::TYPE_ARCHIVES
    };
    for (int i = 1; i < 7; i++)
    {
        if (typecheck[i]->getCheck() == true)
        {
            q.types |= typebits[i];
        }
    }
    FXString others = otherext->getText();
    others.substitute(',', ' ');
    for (int i = 0; i < others.contains(' ') + 1; i++)
    {
        FXString ext = others.section(' ', i).lower();
        while (ext.length() && ext[0] == '.')
        {
            ext.erase(0);
        }
        if (!ext.empty())
        {
            q.otherexts.push_back(ext.text());
        }
    }
    if (!q.otherexts.empty())
    {
        q.types |= SearchQuery::TYPE_OTHER;
    }

    const time_t now = time(NULL);
    struct tm today;
    localtime_r(&now, &today);
    today.tm_hour = today.tm_min = today.tm_sec = 0;
    today.tm_isdst = -1;
    const time_t midnight = mktime(&today);
    switch (datecombo->getCurrentItem())
    {
    case 1:
        q.modifiedfrom = midnight;
        break;
    case 2:
        q.modifiedfrom = now - 7 * 86400;
        break;
    case 3:
        q.modifiedfrom = now - 30 * 86400;
        break;
    case 4:
        q.modifiedfrom = now - 365 * 86400;
        break;
    case 5:
        if (!datefrom->getText().empty() && !parseDate(datefrom->getText(), false, q.modifiedfrom))
        {
            problem = _("Enter the From date as YYYY-MM-DD.");
            return false;
        }
        if (!dateto->getText().empty() && !parseDate(dateto->getText(), true, q.modifiedto))
        {
            problem = _("Enter the To date as YYYY-MM-DD.");
            return false;
        }
        if (q.modifiedfrom && q.modifiedto && q.modifiedfrom > q.modifiedto)
        {
            problem = _("The From date is later than the To date.");
            return false;
        }
        break;
    }

    FXTextField* sizes[] = { minsize, maxsize };
    long long* limits[] = { &q.minsize, &q.maxsize };
    for (int i = 0; i < 2; i++)
    {
        FXString text = sizes[i]->getText().trim();
        if (text.empty())
        {
            continue;
        }
        text.substitute(',', '.');
        char* end = NULL;
        errno = 0;
        double mb = strtod(text.text(), &end);
        if (end == text.text() || *end || errno == ERANGE || !std::isfinite(mb) ||
            mb < 0 || mb >= static_cast<double>(LLONG_MAX) / 1048576.0)
        {
            problem = _("Enter sizes as a number of MB.");
            return false;
        }
        *limits[i] = (long long)(mb * 1048576.0 + 0.5);
    }
    if (q.minsize >= 0 && q.maxsize >= 0 && q.minsize > q.maxsize)
    {
        problem = _("The smallest size is larger than the largest size.");
        return false;
    }
    return true;
}


void FileSearch::scheduleSearch()
{
    getApp()->addTimeout(this, ID_DEBOUNCE, DEBOUNCE_DELAY);
}


void FileSearch::startSearch()
{
    getApp()->removeTimeout(this, ID_DEBOUNCE);
    engine.stop();
    getApp()->removeTimeout(this, ID_POLL);
    incoming.clear();
    incomingpos = 0;
    results->clearItems();
    unreadable->hide();
    shownfound = -1;
    searching = false;
    onUpdStartStop(NULL, 0, NULL);
    limited = false;
    stopped = false;
    checked = 0;
    started = 0;

    SearchQuery q;
    FXString problem;
    if (!buildQuery(q, problem))
    {
        setSearchStatus(status, problem);
        return;
    }
    if (!q.hasCriteria())
    {
        setSearchStatus(status, _("Type to search."));
        return;
    }
    std::string error;
    if (!engine.start(q, error))
    {
        if (error == "not-a-folder")
        {
            setSearchStatus(status, FXString(_("Can't search: the folder doesn't exist: ")) + searchpath);
        }
        else
        {
            setSearchStatus(status, FXString(_("Can't start the search: ")) + error.c_str());
        }
        return;
    }
    searching = true;
    onUpdStartStop(NULL, 0, NULL);
    started = FXThread::time();
    setSearchStatus(status, _("Searching..."));
    getApp()->addTimeout(this, ID_POLL, POLL_INTERVAL);
}


void FileSearch::stopSearch()
{
    getApp()->removeTimeout(this, ID_DEBOUNCE);
    if (!searching)
    {
        return;
    }
    engine.stop();
    if (incomingpos >= incoming.size())
    {
        incoming.clear();
        incomingpos = 0;
    }
    engine.take(incoming);
    getApp()->removeTimeout(this, ID_POLL);
    searching = false;
    onUpdStartStop(NULL, 0, NULL);
    stopped = true;
    elapsed = FXThread::time() - started;
    // Paths already found are still shown
    onPoll(NULL, 0, NULL);
}


long FileSearch::onCmdQuery(FXObject*, FXSelector, void*)
{
    startSearch();
    return 1;
}


long FileSearch::onChgQuery(FXObject*, FXSelector, void*)
{
    scheduleSearch();
    return 1;
}


long FileSearch::onCmdFilter(FXObject*, FXSelector, void*)
{
    scheduleSearch();
    return 1;
}


long FileSearch::onCmdStartStop(FXObject*, FXSelector, void*)
{
    if (searching)
    {
        stopSearch();
    }
    else
    {
        startSearch();
    }
    return 1;
}


long FileSearch::onUpdStartStop(FXObject*, FXSelector, void*)
{
    const FXString label = searching ? _("&Stop") : _("&Search");
    if (startstop->getText() != label)
    {
        startstop->setText(label);
    }
    return 1;
}


long FileSearch::onDebounce(FXObject*, FXSelector, void*)
{
    startSearch();
    return 1;
}


long FileSearch::onPoll(FXObject*, FXSelector, void*)
{
    if (getApp()->getModalWindow())
    {
        getApp()->addTimeout(this, ID_POLL, POLL_INTERVAL);
        return 1;
    }
    SearchProgress p;
    if (searching || stopped || incomingpos < incoming.size())
    {
        if (incomingpos >= incoming.size())
        {
            incoming.clear();
            incomingpos = 0;
        }
        p = engine.take(incoming);
    }
    else
    {
        p.finished = true;
    }

    // Add found items for a bounded time so typing and scrolling stay smooth
    const FXlong tickstart = FXThread::time();
    const int before = results->getNumItems();
    while (incomingpos < incoming.size() && FXThread::time() - tickstart < POLL_BUDGET)
    {
        int room = MaxResults - results->getNumItems();
        if (room <= 0)
        {
            limited = true;
            break;
        }
        const int count = (int)FXMIN((size_t)FXMIN(room, 50), incoming.size() - incomingpos);
        FXString* paths = new FXString[count];
        for (int i = 0; i < count; i++)
        {
            paths[i] = incoming[incomingpos + i].c_str();
        }
        results->appendSearchResults(paths, count);
        delete[] paths;
        incomingpos += count;
    }
    if (limited)
    {
        engine.stop();
        incoming.clear();
        incomingpos = 0;
        p.finished = true;
    }
    const FXbool more = incomingpos < incoming.size();
    if (p.finished && !more && p.limited)
    {
        limited = true;
    }
    if ((results->getNumItems() != before && results->getNumItems() <= LIVE_SORT_LIMIT) ||
        (p.finished && !more && (searching || stopped)))
    {
        results->sortItems();
    }
    if (searching)
    {
        checked = p.checked;
        if (p.finished && !more)
        {
            searching = false;
            onUpdStartStop(NULL, 0, NULL);
            elapsed = FXThread::time() - started;
        }
    }
    else if (stopped)
    {
        checked = p.checked;
    }
    showProgress(p);
    if (searching || more || (stopped && !p.finished))
    {
        // With a backlog, come back almost at once; input is still handled between the slices
        getApp()->addTimeout(this, ID_POLL, more ? BACKLOG_INTERVAL : POLL_INTERVAL);
    }
    return 1;
}


void FileSearch::showProgress(const SearchProgress& p)
{
    if (&p != &lastprogress)
    {
        lastprogress = p;
    }
    const FXlong ns = searching ? FXThread::time() - started : elapsed;
    char seconds[32];
    snprintf(seconds, sizeof(seconds), "%.1f s", ns / 1e9);
    const int found = results->getNumItems();
    shownfound = found;
    FXString text;
    if (limited)
    {
        text = FXString(_("Stopped at ")) + groupDigits(MaxResults) + _(" results; narrow the search");
    }
    else if (stopped)
    {
        text = _("Stopped");
    }
    else if (p.aborted)
    {
        text = _("Stopped because a drive is being removed");
    }
    else if (searching)
    {
        text = _("Searching...");
    }
    if (!text.empty()) text += "  \xC2\xB7  ";
    text += groupDigits(found) + _(" found") + "  \xC2\xB7  " +
            groupDigits(checked) + _(" checked") + "  \xC2\xB7  " + seconds;
    setSearchStatus(status, text);
    const unsigned long long bad = engine.unreadableCount();
    if (bad)
    {
        FXString label;
        if (bad == 1)
        {
            label = FXString("\xC2\xB7  ") + _("1 folder could not be read");
        }
        else
        {
            label = FXString("\xC2\xB7  ") + groupDigits(bad) + _(" folders could not be read");
        }
        if (unreadable->getText() != label)
        {
            unreadable->setText(label);
        }
        if (!unreadable->shown())
        {
            unreadable->show();
            unreadable->getParent()->recalc();
        }
    }
}


long FileSearch::onCmdUnreadable(FXObject*, FXSelector, void*)
{
    std::vector<std::string> folders = engine.unreadable();
    const unsigned long long count = engine.unreadableCount();
    FXString list;
    const size_t shownmax = 30;
    const size_t shown = FXMIN(folders.size(), shownmax);
    for (size_t i = 0; i < shown; i++)
    {
        // Keep each path within one message line so long paths cannot hide the summary
        FXString path(folders[i].c_str());
        const FXint maxchars = MAX_MESSAGE_LENGTH - 6;
        if (path.count() > maxchars)
        {
            const FXint head = path.validate(maxchars / 2 - 2);
            const FXint tail = path.validate(path.length() - (maxchars / 2 - 1));
            path = path.left(head) + "..." + path.right(path.length() - tail);
        }
        list += path + "\n";
    }
    if (count > shown)
    {
        list += FXString(_("and ")) + groupDigits(count - shown) + _(" more");
    }
    MessageBox::information(this, BOX_OK, _("Folders Not Searched"), "%s\n\n%s",
                            _("These folders could not be read:"), list.text());
    return 1;
}


long FileSearch::onCmdResetFilters(FXObject*, FXSelector, void*)
{
    for (int i = 1; i < 7; i++)
    {
        typecheck[i]->setCheck(false);
    }
    typecheck[0]->setCheck(true);
    otherext->setText("");
    datecombo->setCurrentItem(0);
    datefrom->setText("");
    dateto->setText("");
    customdates->hide();
    minsize->setText("");
    maxsize->setText("");
    hiddenfiles->setCheck(false);
    matchcase->setCheck(false);
    regex->setCheck(false);
    followlinks->setCheck(false);
    samedrive->setCheck(true);
    sidebar->recalc();
    scheduleSearch();
    return 1;
}


long FileSearch::onKeyPress(FXObject* sender, FXSelector sel, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    // Esc while renaming only cancels the rename
    if ((event->code == KEY_Escape) && !results->isInlineEditing())
    {
        if (searching)
        {
            stopSearch();
        }
        else
        {
            onCmdClose(NULL, 0, NULL);
        }
        return 1;
    }
    if (results->hasFocus() && !results->isInlineEditing() &&
        (((event->state & SHIFTMASK) && (event->code == KEY_F10)) || (event->code == KEY_Menu)))
    {
        return onResultsPopup(results, 0, ptr);
    }
    return FXTopWindow::onKeyPress(sender, sel, ptr);
}


// File actions on the results are run by the active file panel, which knows how to open, copy, trash...
FilePanel* FileSearch::actionPanel() const
{
    XFileExplorer* explorer = dynamic_cast<XFileExplorer*>(mainWindow);
    return explorer ? explorer->getCurrentPanel() : NULL;
}


// The current item if it is selected, otherwise the first selected item, or -1
int FileSearch::selectedItem() const
{
    int item = results->getCurrentItem();
    if ((item >= 0) && (item < results->getNumItems()) && results->isItemSelected(item))
    {
        return item;
    }
    for (item = 0; item < results->getNumItems(); item++)
    {
        if (results->isItemSelected(item))
        {
            return item;
        }
    }
    return -1;
}


void FileSearch::addShortcut(const char* binding, const char* fallback, FXSelector sel)
{
    FXString key = getApp()->reg().readStringEntry("KEYBINDINGS", binding, fallback);
    FXHotKey hotkey = xf_parseaccel(key);
    if (hotkey)
    {
        getAccelTable()->addAccel(hotkey, this, FXSEL(SEL_COMMAND, sel));
    }
}


// Show a folder in the file manager window, or the folder holding an item with that item selected
void FileSearch::showInFileManager(const FXString& path, FXbool selectItem)
{
    XFileExplorer* explorer = dynamic_cast<XFileExplorer*>(mainWindow);
    if (!explorer)
    {
        return;
    }
    FXString folder = selectItem ? FXPath::directory(path) : path;
    if (!xf_isreadexecutable(folder))
    {
        MessageBox::error(this, BOX_OK_SU, _("Error"), _(" Permission to: %s denied."), folder.text());
        return;
    }
    explorer->setDirectory(folder);
    if (selectItem)
    {
        FilePanel* panel = explorer->getCurrentPanel();
        FileList* list = panel->getList();
        for (int u = 0; u < list->getNumItems(); u++)
        {
            if (list->getItemPathname(u) == path)
            {
                list->killSelection();
                list->selectItem(u);
                list->setAnchorItem(u);
                panel->setCurrentItem(u);
                break;
            }
        }
    }
    if (explorer->isMinimized())
    {
        explorer->restore();
    }
    explorer->raise();
    explorer->getCurrentPanel()->setFocusOnList();
}


// Double click or Return: folders open in the file manager, files in their application
long FileSearch::onResultsDoubleClicked(FXObject*, FXSelector, void* ptr)
{
    const int item = (int)(FXival)ptr;
    if ((item < 0) || (item >= results->getNumItems()))
    {
        return 1;
    }
    if (!results->isItemSelected(item) || (results->getNumSelectedItems() <= 1))
    {
        results->killSelection();
        results->selectItem(item);
        results->setCurrentItem(item);
    }
    return onCmdOpen(NULL, 0, NULL);
}


long FileSearch::onCmdOpen(FXObject*, FXSelector, void*)
{
    const int num = results->getNumSelectedItems();
    if (num == 0)
    {
        return 1;
    }
    int item = selectedItem();
    if ((num == 1) && xf_isdirectory(results->getItemPathname(item)))
    {
        showInFileManager(results->getItemPathname(item), false);
        return 1;
    }
    FilePanel* panel = actionPanel();
    if (panel)
    {
        panel->handleOnList(results, this, FXSEL(SEL_COMMAND, FilePanel::ID_OPEN));
    }
    return 1;
}


long FileSearch::onCmdOpenFolder(FXObject*, FXSelector, void*)
{
    int item = selectedItem();
    if (item >= 0)
    {
        showInFileManager(results->getItemPathname(item), true);
    }
    return 1;
}


long FileSearch::onCmdFileAction(FXObject* sender, FXSelector sel, void*)
{
    FilePanel* panel = actionPanel();
    if (!panel || (results->getNumSelectedItems() == 0))
    {
        return 1;
    }
    if (((FXSELID(sel) == ID_TRASH) || (FXSELID(sel) == ID_DELETE)) && !trashDeleteAllowed(FXSELID(sel)))
    {
        return 1;
    }
    FXSelector action;
    switch (FXSELID(sel))
    {
    case ID_OPEN_WITH:
        action = FilePanel::ID_OPEN_WITH;
        break;
    case ID_OPEN_DEFAULT:
        action = FilePanel::ID_OPEN_DEFAULT_APP;
        break;
    case ID_VIEW:
        action = FilePanel::ID_VIEW;
        break;
    case ID_EDIT:
        action = FilePanel::ID_EDIT;
        break;
    case ID_EDIT_WITH:
        action = FilePanel::ID_EDIT_WITH;
        break;
    case ID_EXECUTE:
        action = FilePanel::ID_EXECUTE;
        break;
    case ID_RUN_ADMINISTRATOR:
        action = FilePanel::ID_RUN_AS_ADMINISTRATOR;
        break;
    case ID_RUN_TERMINAL:
        action = FilePanel::ID_RUN_IN_TERMINAL;
        break;
    case ID_COMPARE:
        action = FilePanel::ID_COMPARE;
        break;
    case ID_COMPARE_SIZES:
        action = FilePanel::ID_DIR_USAGE;
        break;
#if defined(linux)
    case ID_PACKAGE_QUERY:
        action = FilePanel::ID_PKG_QUERY;
        break;
#endif
    case ID_ADD_ARCHIVE:
        action = FilePanel::ID_ADD_TO_ARCH;
        break;
    case ID_EXTRACT:
        action = FilePanel::ID_EXTRACT;
        break;
    case ID_EXTRACT_HERE:
        action = FilePanel::ID_EXTRACT_HERE;
        break;
    case ID_EXTRACT_FOLDER:
        action = FilePanel::ID_EXTRACT_TO_FOLDER;
        break;
    case ID_RUN_SCRIPT:
        action = FilePanel::ID_RUN_SCRIPT;
        break;
    case ID_GO_SCRIPT_DIR:
        if (panel->handle(this, FXSEL(SEL_COMMAND, FilePanel::ID_GO_SCRIPTDIR), NULL))
        {
            showInFileManager(xf_scriptpath(), false);
        }
        return 1;
    case ID_COPY:
        action = FilePanel::ID_COPY_CLIPBOARD;
        break;
    case ID_CUT:
        action = FilePanel::ID_CUT_CLIPBOARD;
        break;
    case ID_COPY_PATH:
        action = FilePanel::ID_COPYNAME_CLIPBOARD;
        break;
    case ID_COPY_TO:
        action = FilePanel::ID_FILE_COPYTO;
        break;
    case ID_MOVE_TO:
        action = FilePanel::ID_FILE_MOVETO;
        break;
    case ID_LINK_TO:
        action = FilePanel::ID_FILE_SYMLINK;
        break;
    case ID_BULK_RENAME:
        if (results->getNumSelectedItems() < 2) return 1;
        action = FilePanel::ID_FILE_RENAME;
        break;
    case ID_TRASH:
        action = FilePanel::ID_FILE_TRASH;
        break;
    case ID_DELETE:
        action = FilePanel::ID_FILE_DELETE;
        break;
    case ID_PROPERTIES:
        action = FilePanel::ID_PROPERTIES;
        break;
    default:
        return 0;
    }
    panel->handleOnList(results, sender ? sender : this, FXSEL(SEL_COMMAND, action),
                        (action == FilePanel::ID_RUN_SCRIPT || action == FilePanel::ID_ADD_TO_ARCH) ?
                        &searchpath : NULL);

    // Trashed or deleted items have left the list: keep a selection so keyboard actions continue to work
    int cur = results->getCurrentItem();
    if ((results->getNumSelectedItems() == 0) && (cur >= 0) && (cur < results->getNumItems()))
    {
        results->selectItem(cur);
    }
    showProgress(lastprogress);
    return 1;
}


long FileSearch::onCmdRename(FXObject*, FXSelector, void*)
{
    if (results->getNumSelectedItems() == 1)
    {
        results->setFocus();
        results->beginInlineRename(selectedItem());
    }
    return 1;
}


long FileSearch::onCmdInlineRename(FXObject*, FXSelector, void* ptr)
{
    FilePanel* panel = actionPanel();
    if (panel)
    {
        panel->handleOnList(results, this, FXSEL(SEL_COMMAND, FilePanel::ID_INLINE_RENAME), ptr);
    }
    return 1;
}


long FileSearch::onCmdSelectAll(FXObject*, FXSelector sel, void*)
{
    FXuint command = FileList::ID_SELECT_ALL;
    if (FXSELID(sel) == ID_DESELECT_ALL) command = FileList::ID_DESELECT_ALL;
    if (FXSELID(sel) == ID_INVERT_SELECTION) command = FileList::ID_SELECT_INVERSE;
    results->handle(this, FXSEL(SEL_COMMAND, command), NULL);
    results->setFocus();
    return 1;
}


long FileSearch::onCmdFocusQuery(FXObject*, FXSelector, void*)
{
    query->setFocus();
    query->selectAll();
    return 1;
}


// Rows can leave the list on its own refresh (e.g. a file moved from another window); keep the count right
long FileSearch::onUpdStatus(FXObject*, FXSelector, void*)
{
    if (!searching && (shownfound >= 0) && (shownfound != results->getNumItems()))
    {
        showProgress(lastprogress);
    }
    return 1;
}


long FileSearch::onUpdSelection(FXObject* sender, FXSelector, void*)
{
    sender->handle(this, FXSEL(SEL_COMMAND, results->getNumSelectedItems() > 0 ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}


// Same rules as the main panel: trash when the trash can is used, permanent delete when it is not or bypass is on
FXbool FileSearch::trashDeleteAllowed(FXuint id)
{
    FXbool usetrash = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
    FXbool bypass = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_bypass", false);
    return (id == ID_TRASH) ? usetrash : (!usetrash || bypass);
}


long FileSearch::onUpdTrashDelete(FXObject* sender, FXSelector sel, void*)
{
    FXbool enable = (results->getNumSelectedItems() > 0) && trashDeleteAllowed(FXSELID(sel));
    sender->handle(this, FXSEL(SEL_COMMAND, enable ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}


long FileSearch::onUpdSingleSelection(FXObject* sender, FXSelector, void*)
{
    sender->handle(this, FXSEL(SEL_COMMAND, results->getNumSelectedItems() == 1 ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}

long FileSearch::onUpdMultipleSelection(FXObject* sender, FXSelector, void*)
{
    sender->handle(this, FXSEL(SEL_COMMAND, results->getNumSelectedItems() > 1 ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}

long FileSearch::onUpdCompare(FXObject* sender, FXSelector, void*)
{
    const int selected = results->getNumSelectedItems();
    sender->handle(this, FXSEL(SEL_COMMAND, selected >= 1 && selected <= 2 ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}


long FileSearch::onUpdManageSelection(FXObject* sender, FXSelector, void*)
{
    FXbool selected = manageList && manageList->getCurrentItem() >= 0;
    sender->handle(this, FXSEL(SEL_COMMAND, selected ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}


// Context menu of the results, for the item under the pointer or the selection
long FileSearch::onResultsPopup(FXObject*, FXSelector, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    if (results->isInlineEditing())
    {
        return 1;
    }
    FXbool keyboard = event && (((event->state & SHIFTMASK) && (event->code == KEY_F10)) || (event->code == KEY_Menu));
    if (!keyboard)
    {
        int x, y;
        FXuint state;
        results->getCursorPosition(x, y, state);
        int item = results->getItemAt(x, y);
        if ((item >= 0) && !results->isItemSelected(item))
        {
            results->selectItem(item);
            results->setCurrentItem(item);
            results->setAnchorItem(item);
        }
        else if (item < 0)
        {
            results->killSelection();
        }
    }
    if (results->getNumSelectedItems() == 0)
    {
        return 1;
    }

    auto accel = [this](const char* binding, const char* fallback)
    {
        return getApp()->reg().readStringEntry("KEYBINDINGS", binding, fallback);
    };
    std::vector<FXMenuPane*> ownedPanes;
    FXMenuPane* menu = new FXMenuPane(this);
    FXMenuCommand* mc;
    mc = new FXMenuCommand(menu, _("&Open"), minifileopenicon, this, ID_OPEN);
    mc->setAccelText(accel("open", "Ctrl-O"));
    new FXMenuCommand(menu, _("Open &With..."), minifileopenicon, this, ID_OPEN_WITH);
    new FXMenuCommand(menu, _("Open &Containing Folder"), minifolderopenicon, this, ID_OPEN_FOLDER);
    const int count = results->getNumSelectedItems();
    const int item = selectedItem();
    const FXbool isfile = item >= 0 && results->isItemFile(item);
    FXMenuPane* tools = new FXMenuPane(this);
    ownedPanes.push_back(tools);
    new FXMenuCascade(menu, _("T&ools"), minicompareicon, tools);
    if (isfile)
    {
        new FXMenuCommand(tools, _("Open with &Default App"), minifileopenicon, this, ID_OPEN_DEFAULT);
        new FXMenuCommand(tools, _("&View"), miniviewicon, this, ID_VIEW);
        new FXMenuCommand(tools, _("&Edit"), miniediticon, this, ID_EDIT);
        new FXMenuCommand(tools, _("Edit With..."), miniediticon, this, ID_EDIT_WITH);
        new FXMenuCommand(tools, _("E&xecute"), miniexecicon, this, ID_EXECUTE);
        if (xf_administratorActionAvailable(count, results->getItemPathname(item)))
        {
            new FXMenuCommand(tools, _("Run as Administrator..."), miniexecicon, this, ID_RUN_ADMINISTRATOR);
        }
        new FXMenuCommand(tools, _("Run from &Terminal"), minishellicon, this, ID_RUN_TERMINAL);
    }
    new FXMenuCommand(tools, _("Com&pare..."), minicompareicon, this, ID_COMPARE);
    new FXMenuCommand(tools, _("Compare &Sizes"), minicharticon, this, ID_COMPARE_SIZES);
#if defined(linux)
    if (isfile && count == 1)
    {
        new FXMenuCommand(tools, _("Packages &Query "), minipackageicon, this, ID_PACKAGE_QUERY);
    }
#endif
    FXMenuPane* archives = new FXMenuPane(this);
    ownedPanes.push_back(archives);
    new FXMenuCascade(menu, _("Archive"), miniarchaddicon, archives);
    new FXMenuCommand(archives, _("&Add to Archive..."), miniarchaddicon, this, ID_ADD_ARCHIVE);
    FilePanel::ArchiveMenuKind archiveKind = isfile && count == 1 ?
        FilePanel::archiveMenuKind(results->getItemFilename(item)) : FilePanel::MENU_NOT_ARCHIVE;
    if (archiveKind == FilePanel::MENU_ARCHIVE || archiveKind == FilePanel::MENU_COMPRESSED)
    {
        new FXMenuCommand(archives, _("&Extract Here"), miniarchexticon, this, ID_EXTRACT_HERE);
        if (archiveKind == FilePanel::MENU_ARCHIVE)
        {
            new FXMenuCommand(archives, _("Extract to Folder"), miniarchexticon, this, ID_EXTRACT_FOLDER);
            new FXMenuCommand(archives, _("E&xtract to..."), miniarchexticon, this, ID_EXTRACT);
        }
    }
    FilePanel* panel = actionPanel();
    if (panel)
    {
        FXMenuPane* scripts = new FXMenuPane(this);
        ownedPanes.push_back(scripts);
        new FXMenuCascade(menu, _("Scripts"), minirunicon, scripts);
        panel->readScriptDir(this, scripts, xf_scriptpath(), ownedPanes, this, ID_RUN_SCRIPT);
        new FXMenuSeparator(scripts);
        new FXMenuCommand(scripts, _("&Go to Script Folder"), minigotodiricon, this, ID_GO_SCRIPT_DIR);
    }
    new FXMenuSeparator(menu);
    mc = new FXMenuCommand(menu, _("&Copy"), minicopyicon, this, ID_COPY);
    mc->setAccelText(accel("copy", "Ctrl-C"));
    mc = new FXMenuCommand(menu, _("C&ut"), minicuticon, this, ID_CUT);
    mc->setAccelText(accel("cut", "Ctrl-X"));
    mc = new FXMenuCommand(menu, _("Copy &Path"), minicopyicon, this, ID_COPY_PATH);
    mc->setAccelText(accel("copy_names", "Ctrl-Shift-N"));
    mc = new FXMenuCommand(menu, _("Re&name"), minirenameicon, this, ID_RENAME);
    mc->setAccelText(accel("rename", "F2"));
    new FXMenuCommand(menu, _("&Bulk Rename..."), minirenameicon, this, ID_BULK_RENAME);
    new FXMenuSeparator(menu);
    mc = new FXMenuCommand(menu, _("Copy &to..."), minicopyicon, this, ID_COPY_TO);
    mc->setAccelText(accel("copy_to", "F5"));
    mc = new FXMenuCommand(menu, _("&Move to..."), minimoveicon, this, ID_MOVE_TO);
    mc->setAccelText(accel("move_to", "F6"));
    mc = new FXMenuCommand(menu, _("Link to..."), minilinktoicon, this, ID_LINK_TO);
    mc->setAccelText(accel("symlink_to", "Ctrl-S"));
    new FXMenuSeparator(menu);
    mc = new FXMenuCommand(menu, _("M&ove to Trash"), minideleteicon, this, ID_TRASH);
    mc->setAccelText(accel("move_to_trash", "Del"));
    mc = new FXMenuCommand(menu, _("&Delete"), minideletepermicon, this, ID_DELETE);
    mc->setAccelText(accel("delete", "Shift-Del"));
    new FXMenuSeparator(menu);
    mc = new FXMenuCommand(menu, _("P&roperties"), miniattribicon, this, ID_PROPERTIES);
    mc->setAccelText(accel("properties", "F9"));
    xf_windowcolors(menu);
    themeImproveMenuContrast(menu);
    menu->create();
    int x, y;
    FXuint state;
    getRoot()->getCursorPosition(x, y, state);
    menu->popup(NULL, x, y);
    getApp()->runModalWhileShown(menu);
    delete menu;
    for (auto pane = ownedPanes.rbegin(); pane != ownedPanes.rend(); ++pane)
    {
        delete *pane;
    }
    return 1;
}
