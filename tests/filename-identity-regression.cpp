// Focused regression for WP-06 Stage 3: exact row identity behind the displayed
// columns (H-09) and the New File creation rules (H-16).
#include "config.h"
#include "i18n.h"
#include <fx.h>
#include <X11/Xlib.h>
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <iterator>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <fstream>
#include "icons.h"
#include "xfeutils.h"
#include "FileList.h"
#include "FilePanel.h"
#include "FileDialog.h"
#include "InputDialog.h"
#include "MessageBox.h"
#include "OverwriteBox.h"
#include "XFileExplorer.h"

extern FXString execpath, homedir, xdgdatahome, xdgconfighome;
extern FXMainWindow* mainWindow;

static void writeFile(const FXString& path, const char* data)
{
    std::ofstream out(path.text());
    assert(out);
    out << data;
    out.close();
    assert(out);
}

static std::string readFile(const FXString& path)
{
    std::ifstream in(path.text());
    assert(in);
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return data;
}

// The name another process creates just before the create (H-16)
static FXString raceTarget;
static FXbool raceArmed = false;
static int raceFired = 0;

extern "C" int __real_open(const char*, int, ...);
extern "C" FILE* __real_fopen(const char*, const char*);

// Another process wins the name: the caller must not truncate this content
static void winRace()
{
    raceArmed = false;
    ++raceFired;
    int fd = __real_open(raceTarget.text(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    assert(fd >= 0);
    assert(write(fd, "concurrent\n", 11) == 11);
    assert(close(fd) == 0);
}

extern "C" int __wrap_open(const char* path, int flags, ...)
{
    if (raceArmed && raceTarget == path)
    {
        winRace();
    }
    bool hasMode = (flags & O_CREAT) != 0;
#ifdef O_TMPFILE
    hasMode = hasMode || (flags & O_TMPFILE) == O_TMPFILE;
#endif
    if (hasMode)
    {
        va_list args;
        va_start(args, flags);
        mode_t mode = va_arg(args, int);
        va_end(args);
        return __real_open(path, flags, mode);
    }
    return __real_open(path, flags);
}

extern "C" FILE* __wrap_fopen(const char* path, const char* mode)
{
    if (raceArmed && raceTarget == path)
    {
        winRace();
    }
    return __real_fopen(path, mode);
}

// Drive the modal dialogs of the New File and rename commands
class ModalDriver : public FXObject
{
public:
    FXApp* app = NULL;
    FXString typed;
    FXbool stop = false;
    int inputs = 0;
    int errors = 0;
    int conflicts = 0;
    FXString errorText;
    FXint conflictAnswer = OverwriteBox::ID_CLICKED_SKIP;

    static void collectLabels(FXWindow* window, FXString& text)
    {
        for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        {
            if (FXLabel* label = dynamic_cast<FXLabel*>(child))
            {
                text += label->getText();
                text += "\n";
            }
            collectLabels(child, text);
        }
    }

    long handle(FXObject*, FXSelector, void*) override
    {
        FXWindow* modal = app->getModalWindow();
        if (InputDialog* input = dynamic_cast<InputDialog*>(modal))
        {
            ++inputs;
            input->setText(typed);
            input->handle(this, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        }
        else if (OverwriteBox* box = dynamic_cast<OverwriteBox*>(modal))
        {
            ++conflicts;
            box->handle(this, FXSEL(SEL_COMMAND, conflictAnswer), NULL);
        }
        else if (MessageBox* box = dynamic_cast<MessageBox*>(modal))
        {
            ++errors;
            errorText = "";
            collectLabels(box, errorText);
            box->handle(this, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        }
        if (!stop)
        {
            app->addTimeout(this, 1, 20);
        }
        return 1;
    }
};

// The search window forwards the inline rename to the panel with its own list
class SearchRenameTarget : public FXObject
{
public:
    FilePanel* panel = NULL;
    FileList* results = NULL;

    long handle(FXObject*, FXSelector sel, void* ptr) override
    {
        if (panel && results && (FXSELID(sel) == FilePanel::ID_INLINE_RENAME))
        {
            return panel->handleOnList(results, this, FXSEL(SEL_COMMAND, FilePanel::ID_INLINE_RENAME), ptr);
        }
        return 0;
    }
};

static FXTextField* findField(FXWindow* window, FXuint selector)
{
    FXTextField* field = dynamic_cast<FXTextField*>(window);
    if (field && field->getSelector() == selector)
    {
        return field;
    }
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
    {
        if (FXTextField* result = findField(child, selector))
        {
            return result;
        }
    }
    return NULL;
}

// Collapse whitespace so a wrapped dialog message still matches
static FXString collapseSpaces(const FXString& text)
{
    FXString result;
    FXbool space = false;
    for (FXint i = 0; i < text.length(); ++i)
    {
        const FXchar c = text[i];
        if ((c == ' ') || (c == '\n') || (c == '\r') || (c == '\t'))
        {
            if (!space)
            {
                result += ' ';
            }
            space = true;
        }
        else
        {
            result += c;
            space = false;
        }
    }
    return result;
}

// Number of column delimiters in a displayed label
static size_t tabCount(const FXString& label)
{
    const std::string text(label.text());
    return std::count(text.begin(), text.end(), '\t');
}

// Row index whose exact pathname matches, or -1
static int rowForPath(FileList* list, const FXString& path)
{
    for (int i = 0; i < list->getNumItems(); ++i)
    {
        if (list->getItemPathname(i) == path)
        {
            return i;
        }
    }
    return -1;
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, NULL, _IOLBF, 0);
    assert(argc == 4);
    const FXString fixture = argv[1];
    const FXString executable = FXPath::absolute(argv[2]);
    const FXString icons = argv[3];

    FXApp app("SwordfishFilenameIdentityTest", "SwordfishFilenameIdentityTest");
    int appArgc = 1;
    char* appArgv[] = {argv[0], NULL};
    app.init(appArgc, appArgv);
    homedir = FXSystem::getHomeDirectory();
    xdgconfighome = homedir + "/config";
    xdgdatahome = homedir + "/data";
    execpath = executable;
    app.reg().writeStringEntry("SETTINGS", "iconpath", icons.text());
    FXuint status;
    assert(loadAppIcons(&app, &status));

    // H-09: a file name containing a tab must keep its exact identity
    const FXString dir = fixture + "/dir";
    assert(mkdir(dir.text(), 0700) == 0);
    const FXString plainPath = dir + "/notes";
    const FXString tabPath = dir + "/notes\tx";
    writeFile(plainPath, "plain\n");
    writeFile(tabPath, "tabbed\n");

    vector_FXString paths;
    paths.push_back(dir);
    XFileExplorer* explorer = new XFileExplorer(&app, paths, -1);
    mainWindow = explorer;
    app.create();
    explorer->show();

    FilePanel* panel = explorer->getLeftPanel();
    panel->setDirectory(dir);
    FileList* list = panel->getList();
    list->setAllowRefresh(false);
    list->scan(true);

    // H-16: New File must create exclusively and keep the umask permissions
    const FXString newdir = fixture + "/new";
    assert(mkdir(newdir.text(), 0700) == 0);
    panel->setDirectory(newdir);
    list->scan(true);

    ModalDriver driver;
    driver.app = &app;
    app.addTimeout(&driver, 1, 20);

    // A plain New File creates the file with 0666 filtered by the umask
    const mode_t previousMask = umask(0077);
    driver.typed = "created.txt";
    driver.inputs = driver.errors = 0;
    panel->handle(panel, FXSEL(SEL_COMMAND, FilePanel::ID_NEW_FILE), NULL);
    umask(previousMask);
    const FXString createdPath = newdir + "/created.txt";
    struct stat createdInfo;
    assert(driver.inputs == 1);
    assert(driver.errors == 0);
    assert(stat(createdPath.text(), &createdInfo) == 0);
    assert(S_ISREG(createdInfo.st_mode));
    assert(createdInfo.st_size == 0);
    assert((createdInfo.st_mode & 07777) == 0600);
    puts("PASS: New File creates a file with the umask permissions (H-16)");

    // An existing name is reported and its contents are kept
    writeFile(newdir + "/taken.txt", "keep\n");
    driver.typed = "taken.txt";
    driver.inputs = driver.errors = 0;
    panel->handle(panel, FXSEL(SEL_COMMAND, FilePanel::ID_NEW_FILE), NULL);
    assert(driver.inputs == 1);
    assert(driver.errors == 1);
    assert(collapseSpaces(driver.errorText).find("already exists") >= 0);
    assert(readFile(newdir + "/taken.txt") == "keep\n");
    puts("PASS: New File refuses an existing name and keeps its contents (H-16)");

    // A creator that wins the name just before the create must not be truncated
    raceTarget = newdir + "/race.txt";
    raceArmed = true;
    driver.typed = "race.txt";
    driver.inputs = driver.errors = 0;
    panel->handle(panel, FXSEL(SEL_COMMAND, FilePanel::ID_NEW_FILE), NULL);
    raceArmed = false;
    assert(raceFired == 1);
    assert(driver.inputs == 1);
    assert(readFile(raceTarget) == "concurrent\n");
    assert(driver.errors == 1);
    assert(collapseSpaces(driver.errorText).find("already exists") >= 0);
    puts("PASS: New File never truncates a concurrently created file (H-16)");

    // The file-selection dialog's New File uses the same exclusive create
    const FXString selectdir = fixture + "/select";
    assert(mkdir(selectdir.text(), 0700) == 0);
    FXDialogBox* host = new FXDialogBox(explorer, "New File Host", DECOR_TITLE | DECOR_BORDER, 0, 0, 480, 320);
    FileSelector* selector = new FileSelector(host, NULL, 0, LAYOUT_FILL_X | LAYOUT_FILL_Y, 0, 0, 0, 0);
    host->create();
    host->show();
    selector->setDirectory(selectdir);
    raceTarget = selectdir + "/dialog-race.txt";
    raceArmed = true;
    driver.typed = "dialog-race.txt";
    driver.inputs = driver.errors = 0;
    selector->handle(selector, FXSEL(SEL_COMMAND, FileSelector::ID_NEWFILE), NULL);
    raceArmed = false;
    assert(raceFired == 2);
    assert(driver.inputs == 1);
    assert(readFile(raceTarget) == "concurrent\n");
    assert(driver.errors == 1);
    puts("PASS: the file dialog's New File never truncates a concurrently created file (H-16)");
    driver.stop = true;
    app.removeTimeout(&driver, 1);

    // Back to the H-09 fixture directory
    panel->setDirectory(dir);
    list->scan(true);

    int plainIndex = rowForPath(list, plainPath);
    int tabIndex = rowForPath(list, tabPath);
    for (int i = 0; i < list->getNumItems(); ++i)
    {
        printf("row %d name=[%s] path=[%s]\n", i, list->getItemFilename(i).text(), list->getItemPathname(i).text());
    }
    printf("rows: plain=%d tab=%d\n", plainIndex, tabIndex);
    assert(tabIndex >= 0);
    assert(plainIndex >= 0);
    assert(tabIndex != plainIndex);
    puts("PASS: both the plain and the tab-named file resolve to their own rows (H-09)");

    assert(list->getItemFilename(tabIndex) == "notes\tx");
    assert(list->getItemFilename(plainIndex) == "notes");
    assert(list->getItemFullPathname(tabIndex) == tabPath);
    puts("PASS: the tab-named row reports its exact name and full pathname (H-09)");

    // The displayed label must still carry exactly the column delimiters
    const FXString tabLabel = list->getItemText(tabIndex);
    assert(tabCount(tabLabel) == 11);
    assert(tabLabel.section('\t', 0) == "notes x");
    assert(tabLabel.section('\t', NMAX_COLS + 2) == dir + "/notes x");
    assert(tabCount(list->getItemText(plainIndex)) == 11);
    puts("PASS: the displayed columns keep their field count and hide the tab (H-09)");

    // A rescan must not swap or duplicate the two rows
    const int before = list->getNumItems();
    list->scan(true);
    assert(list->getNumItems() == before);
    assert(rowForPath(list, plainPath) == plainIndex);
    assert(rowForPath(list, tabPath) == tabIndex);
    assert(list->getItemFilename(tabIndex) == "notes\tx");
    puts("PASS: a rescan keeps the tab-named row's identity (H-09)");

    // Inline rename must start from the exact name
    assert(list->beginInlineRename(tabIndex));
    assert(list->getInlineEditItem() == "notes\tx");
    list->endInlineEdit(false);
    puts("PASS: inline rename starts from the exact tab-named file (H-09)");

    // Deleting the tab-named row must not touch the file with the same prefix
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_delete", false);
    list->killSelection();
    list->selectItem(tabIndex);
    assert(list->getNumSelectedItems() == 1);
    panel->handle(panel, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_DELETE), NULL);
    assert(access(plainPath.text(), F_OK) == 0);
    assert(access(tabPath.text(), F_OK) != 0);
    puts("PASS: deleting the tab-named row leaves its same-prefix sibling intact (H-09)");

    app.reg().writeUnsignedEntry("OPTIONS", "confirm_delete", true);

    // H-15: a search result may only be retargeted when the rename happened
    const FXString searchdir = fixture + "/search";
    assert(mkdir(searchdir.text(), 0700) == 0);
    const FXString originalPath = searchdir + "/original.txt";
    const FXString takenPath = searchdir + "/taken.txt";
    writeFile(originalPath, "original\n");
    writeFile(takenPath, "taken\n");

    FXDialogBox* searchHost = new FXDialogBox(explorer, "Search Host", DECOR_TITLE | DECOR_BORDER, 0, 0, 480, 320);
    FXuint searchCols[] = { FileList::ID_COL_NAME, FileList::ID_COL_DIRNAME };
    FileList* results = new FileList(panel, searchHost, searchCols, ARRAYNUMBER(searchCols), NULL, 0, false, 0, 0,
                                     LAYOUT_FILL_X | LAYOUT_FILL_Y | ICONLIST_DETAILED | ICONLIST_EXTENDEDSELECT |
                                     FILELIST_SEARCH);
    searchHost->create();
    searchHost->show();
    results->setAllowRefresh(false);
    SearchRenameTarget renameTarget;
    renameTarget.panel = panel;
    renameTarget.results = results;
    results->setInlineEditTarget(&renameTarget, FXSEL(SEL_COMMAND, FilePanel::ID_INLINE_RENAME));
    const FXString entries[] = { originalPath };
    results->appendSearchResults(entries, 1);
    assert(results->getNumItems() == 1);
    assert(results->getItemPathname(0) == originalPath);

    driver.stop = false;
    app.addTimeout(&driver, 1, 20);

    // Skip: the row keeps the original path
    driver.conflictAnswer = OverwriteBox::ID_CLICKED_SKIP;
    driver.conflicts = 0;
    assert(results->beginInlineRename(0));
    FXTextField* editor = findField(results, IconList::ID_INLINE_EDITOR);
    assert(editor);
    editor->setText("taken.txt");
    results->endInlineEdit(true);
    assert(driver.conflicts == 1);
    assert(access(originalPath.text(), F_OK) == 0);
    assert(results->getNumItems() == 1);
    printf("skip: row path=[%s]\n", results->getItemPathname(0).text());
    assert(results->getItemPathname(0) == originalPath);
    puts("PASS: skipping a conflicting search rename keeps the row on the original file (H-15)");

    // Cancel: unchanged as well
    driver.conflictAnswer = OverwriteBox::ID_CLICKED_CANCEL;
    driver.conflicts = 0;
    assert(results->beginInlineRename(0));
    editor = findField(results, IconList::ID_INLINE_EDITOR);
    assert(editor);
    editor->setText("taken.txt");
    results->endInlineEdit(true);
    assert(driver.conflicts == 1);
    assert(access(originalPath.text(), F_OK) == 0);
    assert(results->getItemPathname(0) == originalPath);
    puts("PASS: cancelling a conflicting search rename keeps the row on the original file (H-15)");

    // Rename: the row follows the numbered destination that was actually created
    driver.conflictAnswer = OverwriteBox::ID_CLICKED_RENAME;
    driver.conflicts = 0;
    assert(results->beginInlineRename(0));
    editor = findField(results, IconList::ID_INLINE_EDITOR);
    assert(editor);
    editor->setText("taken.txt");
    results->endInlineEdit(true);
    assert(driver.conflicts == 1);
    const FXString numberedPath = searchdir + "/taken (1).txt";
    assert(access(originalPath.text(), F_OK) != 0);
    assert(access(takenPath.text(), F_OK) == 0);
    assert(access(numberedPath.text(), F_OK) == 0);
    printf("numbered: row path=[%s]\n", results->getItemFullPathname(0).text());
    assert(results->getItemFullPathname(0) == numberedPath);
    puts("PASS: a numbered search rename points the row at the created file (H-15)");

    driver.stop = true;
    app.removeTimeout(&driver, 1);

    puts("OK");
    std::fflush(stdout);
    // Match the existing widget suites: application-global teardown is not under test.
    std::_Exit(0);
}
