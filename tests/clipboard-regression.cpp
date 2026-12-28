// Focused regression for the clipboard encoding fixes in WP-06 Stage 2:
// H-30 (exported file URIs), M-021/M-046 (format serialization), and the
// percent-decoding contract shared with the tree drop parser (M-059).
#include "config.h"
#include "i18n.h"
#include <fx.h>
#include <X11/Xlib.h>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <fstream>
#include <vector>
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
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, NULL, _IOLBF, 0);
    assert(argc == 4);
    const FXString fixture = argv[1];
    const FXString executable = FXPath::absolute(argv[2]);
    const FXString icons = argv[3];

    // Part A: pure encoding helpers (H-30, M-046, M-059, M-054 contract)
    assert(xf_filetouri("/tmp/a b#c?d%e") == "file:///tmp/a%20b%23c%3Fd%25e");
    assert(xf_uritopath("file:///tmp/a%20b%23c%3Fd%25e") == "/tmp/a b#c?d%e");
    assert(xf_uritopath("file:///tmp/plain\r") == "/tmp/plain");
    assert(xf_uritopath("file:///tmp/plain\n") == "/tmp/plain");
    assert(xf_clipboardlist("file:///a\nfile:///b", false) == "copy\nfile:///a\nfile:///b");
    assert(xf_clipboardlist("file:///a", true) == "cut\nfile:///a");
    assert(xf_clipboardlist("cut\nfile:///a", false) == "cut\nfile:///a");
    assert(xf_clipboardlist("", false) == "");
    puts("PASS: file URI encoding, decoding and clipboard header serialization (H-30, M-046, M-059)");

    FXApp app("SwordfishClipboardTest", "SwordfishClipboardTest");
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

    const FXString dir = fixture + "/dir";
    assert(mkdir(dir.text(), 0700) == 0);
    const FXString name = "a b#c?d%e.txt";
    const FXString path = dir + "/" + name;
    writeFile(path, "payload\n");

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

    int index = -1;
    for (int i = 0; i < list->getNumItems(); ++i)
    {
        if (list->getItemFullPathname(i) == path)
        {
            index = i;
            break;
        }
    }
    assert(index >= 0);
    list->selectItem(index);

    // Copy the item so the panel owns the clipboard. The handler's return value
    // tracks the FOX acquireClipboard result, so verify via the read-back below.
    panel->onCmdCopyCut(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_COPY_CLIPBOARD), NULL);

    const FXDragType uriType = app.registerDragType("text/uri-list");
    const FXDragType xfeType = app.registerDragType("x-special/gnome-copied-files");
    const FXString encoded = "file://" + xf_encodeuripath(path);

    // Part B1: the strict URI list is clean, encoded and header-free (H-30)
    FXString uriData;
    assert(explorer->getDNDData(FROM_CLIPBOARD, uriType, uriData));
    assert(uriData == encoded);
    puts("PASS: uri-list export is percent-encoded exactly once (H-30)");

    // Part B2: the GNOME format carries exactly one copy header (M-046)
    FXString gnome;
    assert(explorer->getDNDData(FROM_CLIPBOARD, xfeType, gnome));
    assert(gnome == "copy\n" + encoded);
    puts("PASS: GNOME clipboard format carries a single copy header (M-046)");

    // Part B3: requesting the GNOME format must not mutate the URI list (M-021)
    FXString again;
    assert(explorer->getDNDData(FROM_CLIPBOARD, uriType, again));
    assert(again == encoded);
    puts("PASS: requesting one clipboard format does not change another (M-021)");

    // Part B4: the payload round-trips back to the original path (M-059 decode)
    assert(xf_uritopath(encoded) == path);
    puts("PASS: percent-encoded URI round-trips to the original path");

    puts("OK");
    std::fflush(stdout);
    // Match the existing widget suites: application-global teardown is not under test.
    std::_Exit(0);
}
