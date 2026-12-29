// Focused regression for WP-07 (Properties):
//  - H-07: a recursive permission Add or Clear must apply the marked mask
//          against each item's own mode, keeping every bit it was not asked
//          to change (only Set assigns an identical mode to all).
//  - H-08: accepting a multi-file Properties dialog when nothing was changed
//          must not write any permission or owner.
#include "config.h"
#include "i18n.h"
#include <fx.h>
#include <X11/Xlib.h>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>
#include "icons.h"
#include "xfeutils.h"
#include "Properties.h"
#include "XFileExplorer.h"

extern FXString execpath, homedir, xdgdatahome, xdgconfighome;
extern FXMainWindow* mainWindow;

static mode_t modeOf(const FXString& path)
{
    struct stat info;
    assert(stat(path.text(), &info) == 0);
    return info.st_mode & 07777;
}

static void makeFile(const FXString& path)
{
    FILE* fp = fopen(path.text(), "w");
    assert(fp);
    assert(fclose(fp) == 0);
}

class PropertiesPermissionRegression
{
public:
    static void run(FXApp& app, XFileExplorer& window, const FXString& fixture)
    {
        // The confirmation box is the only modal; skip it so the accept path is
        // driven directly, as the lifecycle suite does.
        app.reg().writeUnsignedEntry("OPTIONS", "confirm_properties", false);

        // --- H-07: recursive Clear keeps unrelated bits -------------------
        const FXString clearDir = fixture + "/clear";
        const FXString clearChild = clearDir + "/child";
        assert(mkdir(clearDir.text(), 0775) == 0);
        makeFile(clearChild);
        assert(chmod(clearChild.text(), 0600) == 0);
        assert(chmod(clearDir.text(), 0775) == 0);

        PropertiesBox* single = new PropertiesBox(&window, "clear", fixture);
        single->recsize = false;
        single->create();
        single->perms->rec->setCheck(true);
        single->handle(single, FXSEL(SEL_COMMAND, PropertiesBox::ID_CLEAR), NULL);
        single->mode = S_IWGRP; // mark only group write
        assert(single->handle(single, FXSEL(SEL_COMMAND, PropertiesBox::ID_ACCEPT_SINGLE), NULL));
        assert(modeOf(clearDir) == 0755);
        assert(modeOf(clearChild) == 0600);
        puts("PASS: recursive Clear clears only the marked bit and keeps each child's own bits (H-07)");

        // --- H-07: recursive Add keeps unrelated bits ---------------------
        const FXString addDir = fixture + "/add";
        const FXString addChild = addDir + "/child";
        assert(mkdir(addDir.text(), 0755) == 0);
        makeFile(addChild);
        assert(chmod(addChild.text(), 0600) == 0);
        assert(chmod(addDir.text(), 0755) == 0);

        single = new PropertiesBox(&window, "add", fixture);
        single->recsize = false;
        single->create();
        single->perms->rec->setCheck(true);
        single->handle(single, FXSEL(SEL_COMMAND, PropertiesBox::ID_ADD), NULL);
        single->mode = S_IWGRP; // mark only group write
        assert(single->handle(single, FXSEL(SEL_COMMAND, PropertiesBox::ID_ACCEPT_SINGLE), NULL));
        assert(modeOf(addDir) == 0775);
        assert(modeOf(addChild) == 0620);
        puts("PASS: recursive Add sets only the marked bit and keeps each child's own bits (H-07)");

        // --- H-08: unchanged multi Accept writes nothing ------------------
        const FXString onePath = fixture + "/one";
        const FXString twoPath = fixture + "/two";
        makeFile(onePath);
        makeFile(twoPath);
        assert(chmod(onePath.text(), 0600) == 0);
        assert(chmod(twoPath.text(), 0666) == 0);

        PropertiesBox* multi = makeMulti(&window, fixture);
        assert(multi->handle(multi, FXSEL(SEL_COMMAND, PropertiesBox::ID_ACCEPT_MULT), NULL));
        assert(modeOf(onePath) == 0600);
        assert(modeOf(twoPath) == 0666);
        puts("PASS: accepting an unchanged multi-selection changes no permissions (H-08)");

        // --- H-08: a changed control is still applied ---------------------
        assert(chmod(onePath.text(), 0600) == 0);
        assert(chmod(twoPath.text(), 0666) == 0);

        multi = makeMulti(&window, fixture);
        multi->perms->gw->setCheck(true);
        multi->onCmdCheck(multi->perms->gw, FXSEL(SEL_COMMAND, PropertiesBox::ID_WGRP), NULL);
        assert(multi->mode != multi->orig_mode);
        assert(multi->handle(multi, FXSEL(SEL_COMMAND, PropertiesBox::ID_ACCEPT_MULT), NULL));
        assert(modeOf(onePath) == 0620);
        assert(modeOf(twoPath) == 0620);
        puts("PASS: accepting a changed multi-selection applies the marked mode (H-08)");
    }

private:
    static PropertiesBox* makeMulti(FXWindow* owner, const FXString& fixture)
    {
        FXString* names = new FXString[2];
        FXString* paths = new FXString[2];
        names[0] = "one";
        names[1] = "two";
        paths[0] = paths[1] = fixture;
        PropertiesBox* box = new PropertiesBox(owner, names, 2, paths);
        box->recsize = false;
        box->create();
        return box;
    }
};

int main(int argc, char** argv)
{
    std::setvbuf(stdout, NULL, _IOLBF, 0);
    assert(argc == 4);
    const FXString fixture = argv[1];
    const FXString executable = FXPath::absolute(argv[2]);
    const FXString icons = argv[3];

    FXApp app("SwordfishPropertiesTest", "SwordfishPropertiesTest");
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

    vector_FXString paths;
    XFileExplorer* explorer = new XFileExplorer(&app, paths, -1);
    mainWindow = explorer;
    app.create();
    explorer->show();

    PropertiesPermissionRegression::run(app, *explorer, fixture);

    puts("OK");
    std::fflush(stdout);
    // Match the existing widget suites: application-global teardown is not under test.
    std::_Exit(0);
}


