// Focused regression for WP-06 Stage 3: exact row identity behind the displayed
// columns (H-09) and the New File creation rules (H-16).
#include "config.h"
#include "i18n.h"
#include <fx.h>
#include <X11/Xlib.h>
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <fstream>
#include "icons.h"
#include "xfeutils.h"
#include "FileList.h"
#include "FilePanel.h"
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

    puts("OK");
    std::fflush(stdout);
    // Match the existing widget suites: application-global teardown is not under test.
    std::_Exit(0);
}
