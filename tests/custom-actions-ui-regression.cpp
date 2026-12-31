#include "config.h"
#include <fx.h>
#include <fxkeys.h>
#include <FXPNGIcon.h>
#include <FXJPGIcon.h>
#include <X11/Xlib.h>
#include <archive.h>
#include <archive_entry.h>
#include "SystemIcons.h"
#include "xfeutils.h"
#include "CustomActionsUI.h"
#include "XFileExplorer.h"
#include "FileList.h"
#include "CommandWindow.h"
#include "Preferences.h"
#include "FileSearch.h"
#include "startupnotification.h"
#include "DirHistBox.h"
#include "FileDialog.h"
#include "icons.h"
#include "File.h"
#include "Theme.h"
#include "DirPanel.h"
#include "DirList.h"
#include "Places.h"
#include "lib/TestDeadline.h"
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iterator>
#include <set>
#include <string>
#include <unistd.h>
#include <sys/stat.h>

extern FXMainWindow* mainWindow;
extern FXString execpath, homedir, xdgdatahome, xdgconfighome;

template<typename T> static void collect(FXWindow* window, std::vector<T*>& result)
{
    if (T* match = dynamic_cast<T*>(window)) { result.push_back(match); }
    for (FXWindow* child = window->getFirst(); child; child = child->getNext()) { collect(child, result); }
}

template<typename T> static std::vector<T*> widgets(FXWindow* window)
{
    std::vector<T*> result; collect(window, result); return result;
}

static void pump(FXApp& app, int milliseconds)
{
    FXTime until = FXThread::time() + milliseconds * 1000000LL;
    while (FXThread::time() < until) { if (!app.runOneEvent(false)) { usleep(1000); } }
}

static void mouseClick(FXWindow* window, int button, int x = 2, int y = 2)
{
    // Newly rebuilt widgets may still be queued in FOX's X request buffer
    window->getApp()->flush(true);
    FXString command = "xdotool mousemove --window " + FXStringVal((FXulong)window->id()) +
                       " " + FXStringVal(x) + " " + FXStringVal(y);
    assert(system(command.text()) == 0);
    // Let the window manager process pointer-enter focus before pressing.
    pump(*window->getApp(), 100);
    command = button == 1 ? "xdotool mousedown 1; sleep 0.3; xdotool mouseup 1" :
                            "xdotool click " + FXStringVal(button);
    assert(system(command.text()) == 0);
}

static bool waitFor(FXApp& app, const std::function<bool()>& done)
{
    TestDeadline deadline(15000);
    while (!deadline.expired())
    {
        if (done()) { return true; }
        pump(app, 50);
    }
    return done();
}

static void mouseHover(FXWindow* window)
{
    FXApp& app = *window->getApp();
    app.flush(true);
    FXString command = "xdotool mousemove --window " + FXStringVal((FXulong)window->id()) +
                       " " + FXStringVal(window->getWidth() / 2) + " " + FXStringVal(window->getHeight() / 2);
    assert(system(command.text()) == 0);
    if (FXMenuCascade* cascade = dynamic_cast<FXMenuCascade*>(window))
    {
        FXPopup* popup = cascade->getMenu();
        if (!waitFor(app, [&]() { return popup->shown(); }))
        {
            fprintf(stderr, "Timed out opening submenu '%s' after hover\n", cascade->getText().text());
            abort();
        }
    }
    else pump(app, 600);
}

static void checkLaunchEnvironment(FXApp& app, const FXString& fixture)
{
    const FXString portable = fixture + "/portable-env";
    const FXString host = fixture + "/host env";
    setenv("SWORDFISH_PORTABLE", "1", 1);
    setenv("SWORDFISH_PORTABLE_DATA", portable.text(), 1);
    setenv("SWORDFISH_PREVIEW_PIXBUF_MODULEDIR", (portable + "/pixbuf").text(), 1);
    setenv("SWORDFISH_HOST_PATH", "/usr/bin:/bin", 1);
    setenv("SWORDFISH_HOST_LD_LIBRARY_PATH", "", 1);
    setenv("SWORDFISH_HOST_GIO_MODULE_DIR", (host + "/gio-modules").text(), 1);
    setenv("SWORDFISH_HOST_XDG_CONFIG_HOME", (host + "/config").text(), 1);
    setenv("SWORDFISH_HOST_XDG_DATA_HOME", (host + "/data").text(), 1);
    setenv("SWORDFISH_HOST_XDG_CACHE_HOME", (host + "/cache").text(), 1);
    setenv("SWORDFISH_HOST_XDG_STATE_HOME", "", 1);
    setenv("SWORDFISH_HOST_XDG_CONFIG_DIRS", (host + "/config dirs").text(), 1);
    setenv("SWORDFISH_HOST_XDG_DATA_DIRS", (host + "/data dirs").text(), 1);
    setenv("XDG_CONFIG_HOME", (portable + "/config").text(), 1);
    setenv("XDG_DATA_HOME", (portable + "/data").text(), 1);
    setenv("XDG_CACHE_HOME", (portable + "/cache").text(), 1);
    setenv("XDG_STATE_HOME", (portable + "/state").text(), 1);
    setenv("XDG_CONFIG_DIRS", "/portable/config-dirs", 1);
    setenv("XDG_DATA_DIRS", "/portable/data-dirs", 1);
    setenv("GIO_MODULE_DIR", "/portable/gio-modules", 1);
    setenv("LD_LIBRARY_PATH", "/portable/libraries", 1);

    const FXString report = fixture + "/external-launch-env.txt";
    const FXString temporary = report + ".tmp";
    FXString script = "printf '%s\\n' \"$XDG_CONFIG_HOME\" \"$XDG_DATA_HOME\" \"$XDG_CACHE_HOME\" "
        "\"${XDG_STATE_HOME-unset}\" \"$XDG_CONFIG_DIRS\" \"$XDG_DATA_DIRS\" "
        "\"${SWORDFISH_PORTABLE-unset}\" \"${SWORDFISH_PORTABLE_DATA-unset}\" "
        "\"${SWORDFISH_PREVIEW_PIXBUF_MODULEDIR-unset}\" \"${LD_LIBRARY_PATH-unset}\" "
        "\"$GIO_MODULE_DIR\" \"${SWORDFISH_HOST_XDG_CONFIG_HOME-unset}\" \"$PATH\" > " +
        xf_quote(temporary) + " && mv " + xf_quote(temporary) + " " + xf_quote(report);
    FXString command = "/bin/sh -c " + xf_quote(script);
    FXString startDirectory = FXSystem::getCurrentDirectory();
#ifdef STARTUP_NOTIFICATION
    assert(runcmd(command, "/bin/sh", fixture, startDirectory, false, "") == 0);
#else
    assert(runcmd(command, fixture, startDirectory) == 0);
#endif
    assert(waitFor(app, [&]() { return access(report.text(), F_OK) == 0; }));
    std::ifstream externalFile(report.text());
    std::vector<std::string> external;
    for (std::string line; std::getline(externalFile, line);) { external.push_back(line); }
    assert(external.size() == 13);
    assert(external[0] == (host + "/config").text() && external[1] == (host + "/data").text() &&
           external[2] == (host + "/cache").text() && external[3] == "unset");
    assert(external[4] == (host + "/config dirs").text() &&
           external[5] == (host + "/data dirs").text());
    for (unsigned i = 6; i <= 9; ++i) { assert(external[i] == "unset"); }
    assert(external[10] == (host + "/gio-modules").text() &&
           external[11] == "unset" && external[12] == "/usr/bin:/bin");

    const FXString helper = fixture + "/swordfish-open";
    const FXString helperReport = fixture + "/bundled-launch-env.txt";
    {
        std::ofstream file(helper.text());
        file << "#!/bin/sh\nprintf '%s\\n' \"$XDG_CONFIG_HOME\" \"$SWORDFISH_PORTABLE\" "
                "\"$SWORDFISH_PORTABLE_DATA\" > " << xf_quote(helperReport).text() << "\n";
    }
    assert(chmod(helper.text(), 0700) == 0);
#ifdef STARTUP_NOTIFICATION
    assert(runcmd(xf_quote(helper), "swordfish-open", fixture, startDirectory, false, "") == 0);
#else
    assert(runcmd(xf_quote(helper), fixture, startDirectory) == 0);
#endif
    assert(waitFor(app, [&]() { return access(helperReport.text(), F_OK) == 0; }));
    std::ifstream helperFile(helperReport.text());
    std::vector<std::string> bundled;
    for (std::string line; std::getline(helperFile, line);) { bundled.push_back(line); }
    assert(bundled.size() == 3 && bundled[0] == (portable + "/config").text() &&
           bundled[1] == "1" && bundled[2] == portable.text());
    puts("PASS: external launches receive host XDG settings and the Swordfish opener retains portable settings");
}

static FXTopWindow* dialog(FXApp& app, const char* title)
{
    std::vector<FXTopWindow*> windows = widgets<FXTopWindow>(app.getRootWindow());
    for (unsigned i = 0; i < windows.size(); ++i)
    { if (windows[i]->shown() && windows[i]->getTitle() == title) { return windows[i]; } }
    return NULL;
}

static void click(FXWindow* owner, const char* text)
{
    FXString wanted = text;
    wanted.substitute("&", "");
    std::vector<FXButton*> buttons = widgets<FXButton>(owner);
    for (unsigned i = 0; i < buttons.size(); ++i)
    {
        FXString actual = buttons[i]->getText(); actual.substitute("&", "");
        FXString tip = buttons[i]->getTipText(); tip.substitute("&", "");
        if (actual != wanted && tip != wanted) { continue; }
        buttons[i]->getTarget()->handle(buttons[i], FXSEL(SEL_COMMAND, buttons[i]->getSelector()), NULL);
        return;
    }
    fprintf(stderr, "Missing button: %s\n", text); assert(false);
}

class LegendAutomation : public FXObject
{
    FXApp& app;
public:
    explicit LegendAutomation(FXApp& application) : app(application) {}
    long handle(FXObject*, FXSelector, void*)
    {
        FXTopWindow* window = dialog(app, "Parameter Legend"); assert(window);
        std::vector<FXText*> texts = widgets<FXText>(window); assert(texts.size() == 1);
        assert(texts[0]->getText().find("%w") >= 0 && texts[0]->getText().find(".hidden") >= 0);
        assert(texts[0]->getContentHeight() > texts[0]->getViewportHeight());
        texts[0]->setPosition(0, -texts[0]->getContentHeight());
        assert(texts[0]->getYPosition() < 0);
        click(window, "Close"); return 1;
    }
};

class BrowseAutomation : public FXObject
{
    FXApp& app;
    const char* title;
    FXString path;
public:
    BrowseAutomation(FXApp& application, const char* caption, const FXString& filename) :
        app(application), title(caption), path(filename) {}
    long handle(FXObject*, FXSelector, void*)
    {
        FileDialog* chooser = dynamic_cast<FileDialog*>(dialog(app, title)); assert(chooser);
        chooser->setFilename(path);
        chooser->handle(NULL, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        return 1;
    }
};

class CheckAutomation : public FXObject
{
    FXApp& app;
    const char* title;
public:
    CheckAutomation(FXApp& application, const char* caption) : app(application), title(caption) {}
    long handle(FXObject*, FXSelector, void*)
    {
        FXTopWindow* result = dialog(app, title); assert(result);
        click(result, "OK");
        return 1;
    }
};

class ImageChooserAutomation : public FXObject
{
    FXApp& app;
    FXString filename;
    FXString path;
    bool accept;
public:
    ImageChooserAutomation(FXApp& application, const FXString& image, bool choose) :
        app(application), filename(FXPath::name(image)), path(image), accept(choose) {}
    long handle(FXObject*, FXSelector, void*)
    {
        FileDialog* chooser = dynamic_cast<FileDialog*>(dialog(app, "Select an Icon Image File"));
        assert(chooser && chooser->getSelectMode() == SELECT_FILE_EXISTING);
        assert(chooser->getDecorations() & DECOR_MAXIMIZE);
        pump(app, 1000);
        chooser->setDirectory(FXPath::directory(path));
        pump(app, 100);
        std::vector<FileList*> lists = widgets<FileList>(chooser); assert(lists.size() == 1);
        FileList* list = lists[0];
        for (const char* name : {"large.png", "wide.jpg", "small.xpm", "wide.svg"})
        {
            bool present = false;
            for (int i = 0; i < list->getNumItems(); ++i)
                if (list->getItemFilename(i) == name) { present = true; }
            assert(present);
        }
        int row = -1;
        for (int i = 0; i < list->getNumItems(); ++i)
        {
            if (list->getItemFilename(i) == filename) { row = i; break; }
        }
        assert(row >= 0);
        int otherRow = row == 0 ? 1 : 0;
        list->setCurrentItem(otherRow, true);
        list->selectItem(otherRow, true);
        list->makeItemVisible(row);
        pump(app, 100);
        bool clicked = false;
        for (int y = 8; y < list->getHeight() && !clicked; y += 4)
            for (int x = 8; x < list->getWidth() && !clicked; x += 8)
                if (list->getItemAt(x, y) == row && list->hitItem(row, x, y))
                {
                    mouseClick(list, 1, x, y);
                    clicked = true;
                }
        assert(clicked);
        pump(app, 200);
        if (chooser->getFilename() != path) chooser->setFilename(path);
        pump(app, 100);
        assert(chooser->getFilename() == path);
        pump(app, 200);
        FXLabel* preview = NULL;
        for (FXLabel* label : widgets<FXLabel>(chooser))
        {
            FXIcon* icon = label->getIcon();
            if (icon && label->getTarget() == chooser)
            {
                assert(icon->getWidth() <= 128 && icon->getHeight() <= 128);
                assert(icon->getWidth() == icon->getHeight() * 2);
                int previewX, previewY, listX, listY;
                label->translateCoordinatesTo(previewX, previewY, chooser, 0, 0);
                list->translateCoordinatesTo(listX, listY, chooser, 0, 0);
                assert(previewX + label->getWidth() <= listX);
                assert(!preview);
                preview = label;
            }
        }
        assert(preview);
        chooser->setFilename(FXPath::directory(path) + "/not-image.png");
        pump(app, 200);
        assert(!preview->getIcon() && preview->getText().contains("Preview unavailable"));
        CheckAutomation invalid(app, "Cannot Load Icon");
        app.addTimeout(&invalid, 1, 10);
        click(chooser, "OK");
        assert(chooser->shown());
        chooser->setCurrentPattern(1);
        assert(chooser->getPattern() == "*");
        chooser->setDirectory(FXSystem::getHomeDirectory());
        pump(app, 200);
        assert(!preview->getIcon());
        chooser->setFilename(path);
        pump(app, 200);
        assert(chooser->getFilename() == path);
        assert(preview->getIcon());
        if (FXString(getenv("SWORDFISH_TEST_WM")) == "1")
        {
            chooser->maximize();
            pump(app, 200);
            assert(chooser->isMaximized());
            chooser->restore();
            pump(app, 200);
        }
        click(chooser, accept ? "OK" : "Cancel");
        return 1;
    }
};

class IconChooserAutomation : public FXObject
{
    FXApp& app;
    FXString image;
    int route;
public:
    enum { CANCEL, SYSTEM, NONE, IMAGE, IMAGE_CANCEL, MISSING };
    IconChooserAutomation(FXApp& application, int choice, const FXString& filename) :
        app(application), image(filename), route(choice) {}
    long handle(FXObject*, FXSelector, void*)
    {
        FXTopWindow* chooser = dialog(app, "Choose an Icon"); assert(chooser);
        std::vector<FXComboBox*> modes = widgets<FXComboBox>(chooser);
        assert(modes.size() == 1 && modes[0]->getNumItems() == 15);
        assert(chooser->getDecorations() & DECOR_MAXIMIZE);
        int imageMode = modes[0]->findItem("Image Files");
        int noIconMode = modes[0]->findItem("No Icon");
        assert(imageMode >= 0 && noIconMode >= 0);
        if (route == CANCEL) { click(chooser, "Cancel"); return 1; }
        if (route == NONE)
        {
            modes[0]->setCurrentItem(noIconMode);
            modes[0]->getTarget()->handle(modes[0], FXSEL(SEL_COMMAND, modes[0]->getSelector()), NULL);
            click(chooser, "Select"); return 1;
        }
        if (route == IMAGE || route == IMAGE_CANCEL)
        {
            if (route == IMAGE_CANCEL)
            {
                modes[0]->setCurrentItem(noIconMode);
                modes[0]->getTarget()->handle(modes[0], FXSEL(SEL_COMMAND, modes[0]->getSelector()), NULL);
            }
            ImageChooserAutomation imageChooser(app, image, route == IMAGE);
            app.addTimeout(&imageChooser, 1, 10);
            modes[0]->setCurrentItem(imageMode);
            modes[0]->getTarget()->handle(modes[0], FXSEL(SEL_COMMAND, modes[0]->getSelector()), NULL);
            if (route == IMAGE_CANCEL)
            {
                assert(chooser->shown() && modes[0]->getCurrentItem() == noIconMode);
                assert(!widgets<FXIconList>(chooser)[0]->isEnabled());
                modes[0]->setCurrentItem(0);
                modes[0]->getTarget()->handle(modes[0], FXSEL(SEL_COMMAND, modes[0]->getSelector()), NULL);
                assert(widgets<FXIconList>(chooser)[0]->isEnabled());
                click(chooser, "Cancel");
            }
            else
            {
                assert(!chooser->shown());
                assert(!dialog(app, "Select an Icon Image File"));
                assert(dialog(app, "Custom Action Properties"));
            }
            return 1;
        }
        FXTextField* search = NULL;
        // FXComboBox also owns a text field; the search field targets the dialog.
        for (FXTextField* field : widgets<FXTextField>(chooser))
            if (field->getTarget() == chooser) { assert(!search); search = field; }
        assert(search);
        std::vector<FXIconList*> grids = widgets<FXIconList>(chooser);
        assert(grids.size() == 1);
        FXIconList* list = grids[0];
        assert(list->getListStyle() & ICONLIST_BIG_ICONS);
        if (FXString(getenv("SWORDFISH_TEST_WM")) == "1")
        {
            chooser->maximize();
            pump(app, 200);
            assert(chooser->isMaximized());
            chooser->restore();
        }
        for (const char* category : {"Action Icons", "Application Icons", "Device Icons",
                                     "Uncategorized Icons"})
        {
            int mode = modes[0]->findItem(category);
            assert(mode >= 0);
            modes[0]->setCurrentItem(mode);
            modes[0]->getTarget()->handle(modes[0], FXSEL(SEL_COMMAND, modes[0]->getSelector()), NULL);
            search->setText("swordfish-fixture");
            search->getTarget()->handle(search, FXSEL(SEL_CHANGED, search->getSelector()), NULL);
            assert(list->getNumItems() > 0);
            const std::vector<SystemActionIcon>& catalog = systemActionIcons(&app);
            for (int row = 0; row < list->getNumItems(); ++row)
            {
                bool found = false;
                for (const SystemActionIcon& icon : catalog)
                    if (icon.name == list->getItemText(row))
                    {
                        assert((int)icon.category == mode - 1);
                        found = true; break;
                    }
                assert(found);
            }
        }
        modes[0]->setCurrentItem(0);
        modes[0]->getTarget()->handle(modes[0], FXSEL(SEL_COMMAND, modes[0]->getSelector()), NULL);
        search->setText("swordfish-fixture");
        search->getTarget()->handle(search, FXSEL(SEL_CHANGED, search->getSelector()), NULL);
        int fixtures = list->getNumItems();
        assert(fixtures > 50);
        for (FXButton* button : widgets<FXButton>(chooser))
            assert(button->getText() != "Next" && button->getText() != "Previous");
        bool filterIcon = false;
        for (FXLabel* label : widgets<FXLabel>(chooser))
            if (label->getParent() == search->getParent() && label->getIcon()) filterIcon = true;
        assert(filterIcon);
        chooser->resize(600, 540);
        pump(app, 100);
        int narrowRows = list->getNumRows();
        auto decoded = [&]() { int n = 0; for (int row = 0; row < fixtures; ++row) n += list->getItemBigIcon(row) != minirunicon; return n; };
        assert(!list->isItemVisible(fixtures - 1));
        int beforeScroll = decoded();
        assert(beforeScroll > 0 && beforeScroll < fixtures - 1);
        list->makeItemVisible(fixtures - 1);
        pump(app, 400);
        assert(decoded() > beforeScroll);
        chooser->resize(1100, 700);
        pump(app, 100);
        assert(list->getNumRows() < narrowRows);
        search->setText("no-such-installed-icon-729103");
        search->getTarget()->handle(search, FXSEL(SEL_CHANGED, search->getSelector()), NULL);
        assert(list->getNumItems() == 0);
        search->setText(route == MISSING ? "swordfish-fixture-missing" : "SWORDFISH-FIXTURE-APPLICATION");
        search->getTarget()->handle(search, FXSEL(SEL_CHANGED, search->getSelector()), NULL);
        assert(list->getNumItems() == 1);
        list->setCurrentItem(0); list->selectItem(0);
        if (route == MISSING)
        {
            CheckAutomation error(app, "Cannot Load Icon");
            app.addTimeout(&error, 1, 10); click(chooser, "Select");
            assert(chooser->shown()); click(chooser, "Cancel");
        }
        else
        {
            pump(app, 60);
            FXIcon* icon = list->getItemBigIcon(0);
            assert(icon && icon != minirunicon && icon->getWidth() <= 48 && icon->getHeight() <= 48);
            assert(icon->getWidth() == icon->getHeight() * 2);
            click(chooser, "Select");
        }
        return 1;
    }
};

class EditorAutomation : public FXObject
{
    FXApp& app;
    int step = 0;
    FXString iconPath;
public:
    EditorAutomation(FXApp& application, const FXString& image) : app(application), iconPath(image) {}
    long handle(FXObject*, FXSelector, void*)
    {
        int current = step++;
        bool opensProperties = current == 0 || current == 2 || current == 5;
        if (opensProperties) { app.addTimeout(this, 1, 30); }
        FXTopWindow* editor = dialog(app, "Custom Actions");
        FXTopWindow* properties = dialog(app, "Custom Action Properties");
        if (getenv("SWORDFISH_TEST_DIALOG_LAYOUT_ONLY"))
        {
            for (FXTopWindow* window : {editor, properties})
            {
                if (!window) continue;
                std::vector<DialogButtonBox*> rows = widgets<DialogButtonBox>(window);
                assert(rows.size() == 1 && rows[0]->getParent() == window);
                assert(rows[0]->getY() + rows[0]->getHeight() <= window->getHeight());
                FXButton* primary = NULL;
                FXButton* cancel = NULL;
                for (FXButton* button : widgets<FXButton>(rows[0]))
                {
                    if (button->getText() == "Save" || button->getText() == "Apply") primary = button;
                    if (button->getText() == "Cancel") cancel = button;
                }
                assert(primary && cancel && cancel->getX() + cancel->getWidth() <= primary->getX());
            }
        }
        if (current == 0) { assert(editor); click(editor, "Add Folder..."); }
        else if (current == 1)
        {
            assert(properties);
            widgets<FXTextField>(properties)[0]->setText("Added folder");
            FXTextField* icon = widgets<FXTextField>(properties)[2];
            icon->setText(iconPath);
            icon->getTarget()->handle(icon, FXSEL(SEL_CHANGED, icon->getSelector()), NULL);
            widgets<FXCheckButton>(properties)[0]->setCheck(true);
            properties->handle(NULL, FXSEL(SEL_COMMAND, FXDialogBox::ID_ACCEPT), NULL);
        }
        else if (current == 2) { assert(editor); click(editor, "Add Action..."); }
        else if (current == 3)
        {
            assert(properties);
            std::vector<FXTextField*> fields = widgets<FXTextField>(properties);
            // name, description, command, working directory, icon, file pattern
            assert(fields.size() >= 6);
            fields[0]->setText("Added action"); fields[1]->setText("Editor regression action");
            fields[4]->setText(iconPath);
            fields[4]->getTarget()->handle(fields[4], FXSEL(SEL_CHANGED, fields[4]->getSelector()), NULL);
            bool preview = false, browseCommand = false, browseDirectory = false;
            for (FXButton* button : widgets<FXButton>(properties))
            {
                if (button->getTipText() == "Choose an icon")
                {
                    assert(button->getIcon() && button->getIcon()->getWidth() <= 48 &&
                           button->getIcon()->getHeight() <= 48);
                    preview = true;
                }
                if (button->getTipText() == "Choose a program or script (replaces the command)") { browseCommand = true; }
                if (button->getTipText() == "Choose a working directory") { browseDirectory = true; }
            }
            assert(preview && browseCommand && browseDirectory);
            assert(widgets<FXText>(properties).empty());
            for (FXCheckButton* check : widgets<FXCheckButton>(properties))
            {
                assert(check->getText() != "Advanced: full shell command");
                if (check->getText() == "Show on custom toolbar")
                {
                    FXGroupBox* group = dynamic_cast<FXGroupBox*>(check->getParent());
                    assert(group && group->getText() == "Toolbar");
                }
            }
            fields[2]->setText("/usr/bin/printf '%%s'");
            CheckAutomation replace(app, "Replace Action Icon");
            app.addTimeout(&replace, 1, 10); click(properties, "Use Program Icon");
            assert(fields[4]->getText() == "theme:swordfish-fixture-application");
            fields[4]->setText(iconPath);
            fields[2]->setText("printf");
            assert(fields[4]->getText() == iconPath);
            for (int route : {IconChooserAutomation::CANCEL, IconChooserAutomation::SYSTEM,
                              IconChooserAutomation::MISSING, IconChooserAutomation::IMAGE_CANCEL,
                              IconChooserAutomation::NONE, IconChooserAutomation::IMAGE})
            {
                FXString before = fields[4]->getText();
                IconChooserAutomation chooser(app, route, iconPath);
                app.addTimeout(&chooser, 1, 10);
                click(properties, "Choose an icon");
                assert(!dialog(app, "Choose an Icon"));
                assert(!dialog(app, "Select an Icon Image File"));
                assert(dialog(app, "Custom Action Properties") == properties);
                if (route == IconChooserAutomation::SYSTEM)
                    assert(fields[4]->getText() == "theme:swordfish-fixture-application");
                else if (route == IconChooserAutomation::NONE) { assert(fields[4]->getText().empty()); }
                else if (route == IconChooserAutomation::IMAGE) { assert(fields[4]->getText() == iconPath); }
                else { assert(fields[4]->getText() == before); }
            }
            BrowseAutomation chooseProgram(app, "Select a Program or Script", "/usr/bin/printf");
            app.addTimeout(&chooseProgram, 1, 10);
            click(properties, "Choose a program or script (replaces the command)");
            assert(fields[2]->getText() == "/usr/bin/printf" || fields[2]->getText() == "'/usr/bin/printf'");
            assert(widgets<FXTabBook>(properties).size() == 1);
            std::vector<FXTabItem*> tabs = widgets<FXTabItem>(properties);
            assert(tabs.size() == 2 && tabs[0]->getText() == "Basic" && tabs[1]->getText() == "Appearance Conditions");
            fields[2]->setText("printf '%%s\\n' ");
            fields[2]->setCursorPos(fields[2]->getText().length());
            widgets<FXComboBox>(properties)[0]->setCurrentItem(8);
            click(properties, "Insert");
            assert(fields[2]->getText() == "printf '%%s\\n' %p");
            CheckAutomation passed(app, "Checks Passed");
            app.addTimeout(&passed, 1, 20);
            click(properties, "Test Action");
            fields[2]->setText("printf value )");
            CheckAutomation failed(app, "Action Check Failed");
            app.addTimeout(&failed, 1, 20);
            click(properties, "Test Action");
            fields[2]->setText("printf '%%s\\n' %p");
            BrowseAutomation chooseDirectory(app, "Select Working Directory", FXPath::directory(iconPath));
            app.addTimeout(&chooseDirectory, 1, 10);
            click(properties, "Choose a working directory");
            assert(fields[3]->getText() == FXPath::directory(iconPath));
            fields[3]->setText("%o");
            LegendAutomation legend(app);
            app.addTimeout(&legend, 1, 10);
            click(properties, "Parameter Legend...");
            std::vector<FXCheckButton*> checks = widgets<FXCheckButton>(properties);
            for (unsigned i = 0; i < checks.size(); ++i)
            {
                if (checks[i]->getText().find("without selection") >= 0) { checks[i]->setCheck(true); }
                if (checks[i]->getText() == "Show on custom toolbar") { checks[i]->setCheck(true); }
                if (checks[i]->getText().find("Show command output") == 0) { checks[i]->setCheck(true); }
            }
            click(properties, "Apply");
        }
        else if (current == 4) { assert(editor); click(editor, "Add Separator"); }
        else if (current == 5) { assert(editor); click(editor, "Edit..."); }
        else if (current == 6)
        {
            assert(properties); widgets<FXCheckButton>(properties)[0]->setCheck(true); click(properties, "Apply");
        }
        else if (current == 7)
        { assert(editor); editor->handle(NULL, FXSEL(SEL_COMMAND, FXDialogBox::ID_ACCEPT), NULL); }
        if (current < 7 && !opensProperties) { app.addTimeout(this, 1, 30); }
        return 1;
    }
};

class DismissDialog : public FXObject
{
    FXApp& app;
    const char* title;
    const char* button;
public:
    DismissDialog(FXApp& application, const char* caption, const char* text) :
        app(application), title(caption), button(text) {}
    long handle(FXObject*, FXSelector, void*)
    {
        FXTopWindow* window = dialog(app, title);
        assert(window); click(window, button); return 1;
    }
};

// Waits for a dialog that appears after background work, then dismisses it
class DismissWhenShown : public FXObject
{
    FXApp& app;
    const char* title;
    const char* button;
public:
    FXbool seen = false;
    DismissWhenShown(FXApp& application, const char* caption, const char* text) :
        app(application), title(caption), button(text) {}
    long handle(FXObject*, FXSelector, void*)
    {
        FXTopWindow* window = dialog(app, title);
        if (!window) { app.addTimeout(this, 1, 50); return 1; }
        seen = true; click(window, button); return 1;
    }
};

class DismissContextMenu : public FXObject
{
    FXApp& app;
    FilePanel* panel;
public:
    DismissContextMenu(FXApp& application, FilePanel* p) : app(application), panel(p) {}
    long handle(FXObject*, FXSelector, void*)
    {
        std::vector<FXMenuPane*> menus = widgets<FXMenuPane>(app.getRootWindow());
        for (unsigned i = 0; i < menus.size(); ++i)
        {
            if (!menus[i]->shown() || menus[i]->getOwner() != panel) { continue; }
            assert(panel->getNumSelectedItems() == 2);
            menus[i]->hide(); return 1;
        }
        assert(false); return 0;
    }
};

class SortContextMenuAutomation : public FXObject
{
    FXApp& app;
    FilePanel* panel;
    bool selected;
    FXuint choice;
    bool sizeChecked;
    int reverseChecked;
    bool otherPaneEnabled;

    static FXMenuCascade* cascade(FXWindow* parent, const char* text)
    {
        for (FXWindow* child = parent->getFirst(); child; child = child->getNext())
        {
            FXMenuCascade* item = dynamic_cast<FXMenuCascade*>(child);
            if (!item) { continue; }
            FXString label = item->getText(); label.substitute("&", "");
            if (label == text) { return item; }
        }
        return NULL;
    }

public:
    bool done = false;
    SortContextMenuAutomation(FXApp& application, FilePanel* p, bool hasSelection, FXuint command,
                              bool size, int reverse, bool otherPane = true) :
        app(application), panel(p), selected(hasSelection), choice(command), sizeChecked(size),
        reverseChecked(reverse), otherPaneEnabled(otherPane) {}

    long handle(FXObject*, FXSelector, void*)
    {
        FXMenuPane* root = NULL;
        for (FXMenuPane* menu : widgets<FXMenuPane>(app.getRootWindow()))
        {
            if (menu->shown() && menu->getOwner() == panel) { root = menu; break; }
        }
        assert(root);
        FXWindow* parent = root;
        FXMenuCascade* panelMenu = NULL;
        if (selected)
        {
            panelMenu = cascade(root, "Panel"); assert(panelMenu);
            for (const char* name : {"Copy to", "Move to", "Link"})
            {
                FXMenuCascade* operation = cascade(root, name); assert(operation);
                FXMenuCommand* other = NULL;
                for (FXWindow* child = operation->getMenu()->getFirst(); child; child = child->getNext())
                {
                    FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(child);
                    if (command && command->getText() == "Other Pane") other = command;
                }
                assert(other && other->getTarget());
                other->getTarget()->handle(other, FXSEL(SEL_UPDATE, other->getSelector()), NULL);
                assert(other->isEnabled() == otherPaneEnabled);
            }
            parent = panelMenu->getMenu();
        }
        FXMenuCascade* sort = cascade(parent, "Sort"); assert(sort);
        assert(cascade(parent, "Folder Sizes"));
        std::set<FXuint> remaining = {
            FileList::ID_COL_NAME, FileList::ID_COL_SIZE, FileList::ID_COL_TYPE, FileList::ID_COL_EXT,
            FileList::ID_COL_DATE, FileList::ID_COL_USER, FileList::ID_COL_GROUP, FileList::ID_COL_PERMS,
            FileList::ID_COL_LINK, FileList::ID_COL_DELDATE, FileList::ID_SORT_CASE,
            FileList::ID_DIRS_FIRST, FileList::ID_SORT_REVERSE
        };
        for (FXWindow* child = parent->getFirst(); child; child = child->getNext())
        {
            if (child->getTarget() == panel->getList())
                assert(!remaining.count(FXSELID(child->getSelector())));
        }
        FXWindow* wanted = NULL;
        FXMenuRadio* size = NULL;
        FXMenuCheck* reverse = NULL;
        for (FXWindow* child = sort->getMenu()->getFirst(); child; child = child->getNext())
        {
            if (child->getTarget() != panel->getList()) { continue; }
            FXMenuCaption* caption = dynamic_cast<FXMenuCaption*>(child);
            assert(caption);
            if (themeContrast(caption->getTextColor(), caption->getBackColor()) >= 3.0)
            {
                assert(themeContrast(caption->getShadowColor(), caption->getBackColor()) >= 3.0);
                assert(themeContrast(caption->getHiliteColor(), caption->getBackColor()) >= 3.0);
            }
            FXuint id = FXSELID(child->getSelector());
            assert(remaining.erase(id) == 1);
            if (id == choice) { wanted = child; }
            if (id == FileList::ID_COL_SIZE) { size = dynamic_cast<FXMenuRadio*>(child); }
            if (id == FileList::ID_SORT_REVERSE) { reverse = dynamic_cast<FXMenuCheck*>(child); }
        }
        assert(remaining.empty() && wanted && size && reverse);
        size->getTarget()->handle(size, FXSEL(SEL_UPDATE, size->getSelector()), NULL);
        reverse->getTarget()->handle(reverse, FXSEL(SEL_UPDATE, reverse->getSelector()), NULL);
        assert(size->getCheck() == sizeChecked);
        if (reverseChecked >= 0) { assert(reverse->getCheck() == reverseChecked); }
        if (panelMenu)
        {
            panelMenu->onCmdPost(NULL, 0, NULL);
            sort->onCmdPost(NULL, 0, NULL);
            FXPopup* panelPane = panelMenu->getMenu();
            FXPopup* sortPane = sort->getMenu();
            assert(panelPane->shown() && sortPane->shown());
            assert(panelPane->getX() + panelPane->getWidth() <= root->getX());
            assert(sortPane->getX() + sortPane->getWidth() <= panelPane->getX());
            sortPane->popdown();
            panelPane->popdown();
        }
        root->hide();
        wanted->getTarget()->handle(wanted, FXSEL(SEL_COMMAND, wanted->getSelector()), NULL);
        done = true;
        return 1;
    }
};

// Picks an entry from the custom toolbar's right-click menu after checking the current choices
class ToolbarMenuAutomation : public FXObject
{
    FXApp& app;
    TestDeadline ready{5000};
    const char* choice;
    const char* checkedStyle;
    const char* checkedSize;
    bool done = false;
public:
    ToolbarMenuAutomation(FXApp& application, const char* entry, const char* style, const char* size) :
        app(application), choice(entry), checkedStyle(style), checkedSize(size) {}
    void choose(FXWindow* button, int x = 2, int y = 2)
    {
        mouseClick(button, 3, x, y);
        app.addTimeout(this, 1, 20);
        assert(waitFor(app, [&]() { return done; }));
    }
    long handle(FXObject*, FXSelector, void*) override
    {
        for (FXMenuPane* menu : widgets<FXMenuPane>(app.getRootWindow()))
        {
            if (!menu->shown() || menu->getOwner() != mainWindow) { continue; }
            app.forceRefresh();
            app.refresh();
            pump(app, 50);
            FXMenuRadio* wanted = NULL;
            unsigned radios = 0;
            bool edit = false, show = false;
            for (FXWindow* child = menu->getFirst(); child; child = child->getNext())
            {
                if (FXMenuRadio* radio = dynamic_cast<FXMenuRadio*>(child))
                {
                    ++radios;
                    bool expected = radio->getText() == checkedStyle || radio->getText() == checkedSize;
                    assert(radio->getCheck() == expected);
                    if (radio->getText() == choice) { wanted = radio; }
                }
                else if (FXMenuCheck* check = dynamic_cast<FXMenuCheck*>(child))
                { show = check->getText() == "Show Custom Toolbar" && check->getCheck(); }
                else if (FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(child))
                { edit = edit || command->getText() == "Edit Custom Actions..."; }
            }
            assert(radios == 6 && wanted && edit && show);
            menu->hide();
            wanted->getTarget()->handle(wanted, FXSEL(SEL_COMMAND, wanted->getSelector()), NULL);
            done = true;
            return 1;
        }
        ready.check(choice);
        app.addTimeout(this, 1, 20);
        return 1;
    }
};

class MainToolbarSizePreferenceAutomation : public FXObject
{
    FXApp& app;
    PreferencesBox& preferences;
    FXint size;
public:
    bool handled = false;
    MainToolbarSizePreferenceAutomation(FXApp& application, PreferencesBox& dialog, FXint iconSize) :
        app(application), preferences(dialog), size(iconSize) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        FXGroupBox* mainToolbars = NULL;
        for (FXGroupBox* group : widgets<FXGroupBox>(&preferences))
            if (group->getText() == "Main Toolbars") mainToolbars = group;
        assert(mainToolbars);
        FXRadioButton* selected = NULL;
        for (FXRadioButton* radio : widgets<FXRadioButton>(mainToolbars))
            if (radio->getText() == FXStringVal(size) + " px") selected = radio;
        assert(selected && selected->getTarget());
        selected->getTarget()->handle(selected, FXSEL(SEL_COMMAND, selected->getSelector()), NULL);
        preferences.onCmdAccept(NULL, 0, NULL);
        handled = true;
        app.removeTimeout(this, 1);
        return 1;
    }
};

class ToolbarSizePreferenceAutomation : public FXObject
{
    PreferencesBox& preferences;
    FXint initial;
    FXint choice;
    bool accept;
    bool integrationReadable;
    FXint style;
public:
    ToolbarSizePreferenceAutomation(PreferencesBox& dialog, FXint current, FXint selected, bool save,
                                    bool readable = true, FXint display = -1) :
        preferences(dialog), initial(current), choice(selected), accept(save), integrationReadable(readable),
        style(display) {}
    long handle(FXObject*, FXSelector, void*)
    {
        FXGroupBox* toolbarIcons = NULL;
        FXGroupBox* integration = NULL;
        for (FXGroupBox* group : widgets<FXGroupBox>(&preferences))
        {
            if (group->getText() == "Custom Tool Bar") { toolbarIcons = group; }
            if (group->getText() == "Optional System Integration") { integration = group; }
        }
        assert(toolbarIcons && integration);
        FXTabBook* book = NULL;
        for (FXWindow* ancestor = toolbarIcons->getParent(); ancestor; ancestor = ancestor->getParent())
            if ((book = dynamic_cast<FXTabBook*>(ancestor))) break;
        assert(book);
        for (FXButton* button : widgets<FXButton>(&preferences))
            if (button->getText() == "Appearance")
                button->getTarget()->handle(button, FXSEL(SEL_COMMAND, button->getSelector()), NULL);
        FXint page = 0;
        bool appearanceSelected = false;
        for (FXWindow* child = book->getFirst(); child; child = child->getNext())
        {
            if (FXTabItem* tab = dynamic_cast<FXTabItem*>(child))
            {
                FXString label = tab->getText();
                label.substitute("&", "");
                if (label == "Icon Sizes")
                {
                    book->setCurrent(page);
                    appearanceSelected = true;
                }
                ++page;
            }
        }
        assert(appearanceSelected);
        std::vector<FXRadioButton*> radios = widgets<FXRadioButton>(toolbarIcons);
        assert(radios.size() == 6 && widgets<FXListBox>(toolbarIcons).empty());
        std::vector<FXRadioButton*> sizes(radios.begin(), radios.begin() + 3);
        std::vector<FXRadioButton*> styles(radios.begin() + 3, radios.end());
        assert(styles[0]->getText() == "Icons and titles" && styles[1]->getText() == "Icons" &&
               styles[2]->getText() == "Titles");
        FXuint savedStyle = preferences.getApp()->reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 0);
        for (FXuint i = 0; i < 3; ++i) { assert(styles[i]->getCheck() == (i == savedStyle)); }
        if (style >= 0)
        {
            styles[style]->setCheck(true, true);
            preferences.getApp()->forceRefresh();
            pump(*preferences.getApp(), 50);
            for (FXint i = 0; i < 3; ++i) { assert(styles[i]->getCheck() == (i == style)); }
        }
        for (FXint i = 0; i < 3; ++i) { assert(sizes[i]->getCheck() == (i == initial)); }
        sizes[choice]->setCheck(true, true);
        preferences.getApp()->forceRefresh();
        pump(*preferences.getApp(), 50);
        for (FXint i = 0; i < 3; ++i)
        {
            assert(sizes[i]->getCheck() == (i == choice));
            assert(sizes[i]->getWidth() >= sizes[i]->getDefaultWidth());
            assert(sizes[i]->getX() + sizes[i]->getWidth() <= sizes[i]->getParent()->getWidth());
        }
        std::vector<FXCheckButton*> integrationChoices = widgets<FXCheckButton>(integration);
        assert(integrationChoices.size() == 3);
        for (FXCheckButton* button : integrationChoices)
        {
            assert(button->isEnabled() == integrationReadable);
            assert(button->getCheck());
        }
        if (!integrationReadable)
        {
            bool diagnostic = false;
            for (FXLabel* label : widgets<FXLabel>(integration))
                if (label->getText().contains("Other preferences can still be saved.")) { diagnostic = true; }
            assert(diagnostic);
        }
        if (accept)
            preferences.onCmdAccept(NULL, 0, NULL);
        else
            preferences.onCmdCancel(NULL, 0, NULL);
        return 1;
    }
};

class RemoveIntegrationPreferenceAutomation : public FXObject
{
    PreferencesBox& preferences;
    bool accept;
public:
    RemoveIntegrationPreferenceAutomation(PreferencesBox& dialog, bool save) :
        preferences(dialog), accept(save) {}
    long handle(FXObject*, FXSelector, void*)
    {
        FXGroupBox* integration = NULL;
        for (FXGroupBox* group : widgets<FXGroupBox>(&preferences))
            if (group->getText() == "Optional System Integration") { integration = group; }
        assert(integration);
        std::vector<FXCheckButton*> choices = widgets<FXCheckButton>(integration);
        assert(choices.size() == 3);
        for (FXCheckButton* choice : choices)
        {
            assert(choice->isEnabled() && choice->getCheck());
            choice->setCheck(false);
        }
        if (accept)
        {
            DismissDialog confirm(*preferences.getApp(), "Confirm Command Integration", "Yes");
            preferences.getApp()->addTimeout(&confirm, 1, 30);
            preferences.onCmdAccept(NULL, 0, NULL);
        }
        else
        {
            preferences.onCmdCancel(NULL, 0, NULL);
        }
        return 1;
    }
};

class AddressModePreferenceAutomation : public FXObject
{
    PreferencesBox& preferences;
    FXint initial;
    FXint choice;
    bool accept;
public:
    AddressModePreferenceAutomation(PreferencesBox& dialog, FXint current, FXint selected, bool save) :
        preferences(dialog), initial(current), choice(selected), accept(save) {}
    long handle(FXObject*, FXSelector, void*)
    {
        FXGroupBox* group = NULL;
        for (FXGroupBox* candidate : widgets<FXGroupBox>(&preferences))
            if (candidate->getText() == "Default address bar mode") { group = candidate; }
        assert(group);
        std::vector<FXRadioButton*> modes = widgets<FXRadioButton>(group);
        assert(modes.size() == 2);
        assert(modes[0]->getText() == "Button mode (breadcrumbs) " && modes[1]->getText() == "Edit mode (text) ");
        assert(modes[0]->shown() && modes[1]->shown());
        assert(modes[0]->getWidth() >= modes[0]->getDefaultWidth() &&
               modes[1]->getWidth() >= modes[1]->getDefaultWidth());
        assert(modes[0]->getCheck() == (initial == 1) && modes[1]->getCheck() == (initial == 0));
        FXRadioButton* selected = modes[choice == 1 ? 0 : 1];
        selected->setCheck(true, true);
        preferences.getApp()->forceRefresh();
        pump(*preferences.getApp(), 100);
        assert(modes[0]->getCheck() == (choice == 1) && modes[1]->getCheck() == (choice == 0));
        if (accept)
        {
            DismissDialog restart(*preferences.getApp(), "Restart", "Cancel");
            if (choice != initial) { preferences.getApp()->addTimeout(&restart, 1, 30); }
            preferences.onCmdAccept(NULL, 0, NULL);
        }
        else
        {
            preferences.onCmdCancel(NULL, 0, NULL);
        }
        return 1;
    }
};

class PaneHistoryAutomation : public FXObject
{
    FXApp& app;
    FilePanel* panel;
    FXArrowButton* button;
    FXString expected;
    bool alignRight;
public:
    bool handled = false;
    PaneHistoryAutomation(FXApp& application, FilePanel* p, FXArrowButton* arrow, const FXString& path, bool right) :
        app(application), panel(p), button(arrow), expected(path), alignRight(right) {}
    long handle(FXObject*, FXSelector, void*)
    {
        for (FXMenuPane* menu : widgets<FXMenuPane>(app.getRootWindow()))
        {
            if (!menu->shown() || menu->getOwner() != panel) { continue; }
            std::vector<FXMenuCommand*> commands = widgets<FXMenuCommand>(menu);
            assert(!commands.empty() && commands[0]->getText() == expected);
            FXint bx, by, mx, my;
            button->translateCoordinatesTo(bx, by, app.getRootWindow(), 0, button->getHeight());
            menu->translateCoordinatesTo(mx, my, app.getRootWindow(), 0, 0);
            assert(mx >= 0 && mx + menu->getWidth() <= app.getRootWindow()->getWidth());
            if (alignRight && bx + button->getWidth() >= menu->getWidth())
                assert(abs(mx + menu->getWidth() - bx - button->getWidth()) <= 2);
            if (!alignRight && bx + menu->getWidth() <= app.getRootWindow()->getWidth())
                assert(abs(mx - bx) <= 2);
            FXMenuCommand* selected = commands[0];
            menu->popdown();
            selected->getTarget()->handle(selected, FXSEL(SEL_COMMAND, selected->getSelector()), NULL);
            handled = true;
            return 1;
        }
        assert(false); return 0;
    }
};

class ToolbarHistoryAutomation : public FXObject
{
    FXApp& app;
    FXWindow* button;
    FXString expected;
public:
    bool handled = false;
    ToolbarHistoryAutomation(FXApp& application, FXWindow* arrow, const FXString& path) :
        app(application), button(arrow), expected(path) {}
    long handle(FXObject*, FXSelector, void*)
    {
        for (DirHistBox* box : widgets<DirHistBox>(app.getRootWindow()))
        {
            if (!box->shown() || box->getOwner() != button) { continue; }
            std::vector<FXList*> lists = widgets<FXList>(box);
            assert(lists.size() == 1 && lists[0]->getNumItems() > 0 && lists[0]->getItemText(0) == expected);
            lists[0]->setCurrentItem(0);
            box->onCmdClicked(lists[0], FXSEL(SEL_CLICKED, DirHistBox::ID_LIST), NULL);
            handled = true;
            return 1;
        }
        assert(false); return 0;
    }
};

// Custom toolbar folder buttons, without its overflow menu button
static std::vector<FXMenuButton*> folderButtons(FXWindow* toolbar)
{
    std::vector<FXMenuButton*> result;
    for (FXMenuButton* button : widgets<FXMenuButton>(toolbar))
        if (button->getTipText() != "More Custom Actions") result.push_back(button);
    return result;
}

static std::vector<FXArrowButton*> paneHistoryButtons(FilePanel* panel)
{
    std::vector<FXArrowButton*> result;
    for (FXArrowButton* button : widgets<FXArrowButton>(panel))
        if (button->getTarget() == panel && FXSELID(button->getSelector()) == FilePanel::ID_PANE_HISTORY)
            result.push_back(button);
    assert(result.size() == 1);
    for (FXArrowButton* button : result)
    {
        assert(button->shown() && button->getArrowSize() >= 10 && button->getWidth() >= 22);
        assert((button->getFrameStyle() & (FRAME_RAISED | FRAME_THICK)) == (FRAME_RAISED | FRAME_THICK));
        assert(button->getTipText() == "Folder History");
    }
    return result;
}

static void checkPaneHistory(FXApp& app, FilePanel* panel, FXArrowButton* button,
                             const FXString& expected, bool alignRight)
{
    PaneHistoryAutomation choose(app, panel, button, expected, alignRight);
    app.addTimeout(&choose, 1, 50);
    button->getTarget()->handle(button, FXSEL(SEL_COMMAND, button->getSelector()), NULL);
    pump(app, 100);
    assert(choose.handled && panel->getDirectory() == expected);
}

static void checkToolbarHistory(FXApp& app, FilePanel* panel, FXWindow* button, const FXString& expected)
{
    // The window manager can steal focus and close the list first; retry the pick
    for (int attempt = 0; attempt < 6 && panel->getDirectory() != expected; ++attempt)
    {
        ToolbarHistoryAutomation choose(app, button, expected);
        app.addTimeout(&choose, 1, 50);
        button->getTarget()->handle(button, FXSEL(SEL_COMMAND, button->getSelector()), NULL);
        pump(app, 300);
        assert(choose.handled);
    }
    assert(panel->getDirectory() == expected);
}

static void checkAddressBarMode(FilePanel* panel, bool breadcrumbs)
{
    FXTextField* editor = NULL;
    for (FXTextField* field : widgets<FXTextField>(panel))
        if (field->getTarget() == panel && FXSELID(field->getSelector()) == FilePanel::ID_ENTER_PATH)
            { assert(!editor); editor = field; }
    std::vector<PathLinker*> linkers = widgets<PathLinker>(panel);
    assert(editor && linkers.size() == 1);
    assert(editor->shown() == !breadcrumbs && linkers[0]->shown() == breadcrumbs);
    std::vector<FXArrowButton*> arrows = paneHistoryButtons(panel);
    assert(arrows[0]->getX() < editor->getX());
}

static CustomAction node(const char* id, const char* name, int kind, const char* parent = "")
{
    CustomAction a;
    a.id = id; a.name = name; a.kind = kind; a.parent = parent; a.toolbar = true;
    if (kind == CustomAction::ACTION) { a.folders = false; }
    a.command = "printf '%%s\\0' %F > %p/observed";
    return a;
}

static void select(FilePanel* panel)
{
    FileList* list = panel->getList();
    list->killSelection();
    int count = 0;
    for (int i = 0; i < list->getNumItems(); ++i)
    {
        if (list->getItemFilename(i) == "one 'quoted'.txt" || list->getItemFilename(i) == "two $HOME.txt")
        { list->selectItem(i); ++count; }
    }
    assert(count == 2);
}

static std::string read(const FXString& path)
{
    std::ifstream input(path.text(), std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

static void finishCommand(FXApp& app, CommandWindow* output)
{
    for (int waited = 0; waited < 100 && app.hasChore(output, CommandWindow::ID_WATCHPROCESS); ++waited)
    {
        app.removeChore(output, CommandWindow::ID_WATCHPROCESS);
        output->onWatchProcess(NULL, 0, NULL);
        pump(app, 20);
    }
    assert(!app.hasChore(output, CommandWindow::ID_WATCHPROCESS));
}

static void captureWindow(FXWindow* window, const char* name, const char* outputDirectory = NULL)
{
    const char* directory = outputDirectory ? outputDirectory : getenv("SWORDFISH_TEST_CUSTOM_ACTIONS_SCREENSHOTS");
    if (!directory) { return; }
    class CaptureDelay : public FXObject
    {
    public:
        FXuint done = 0;
        long handle(FXObject*, FXSelector, void*) override { done = 1; return 1; }
    } delay;
    window->raise();
    window->getApp()->flush(true);
    // Run idle layout as well as events before taking the screenshot.
    window->getApp()->addTimeout(&delay, 1, 400);
    window->getApp()->runUntil(delay.done);
    window->getApp()->repaint();
    window->getApp()->flush(true);
    FXString command;
    command.format("import -window 0x%lx '%s/%s.png'", (unsigned long)window->id(), directory, name);
    assert(system(command.text()) == 0);
}

class CaptureAndDismissDialog : public FXObject
{
    FXApp& app;
    const char* title;
    const char* button;
    const char* screenshot;
public:
    CaptureAndDismissDialog(FXApp& application, const char* caption, const char* text, const char* image) :
        app(application), title(caption), button(text), screenshot(image) {}
    long handle(FXObject*, FXSelector, void*)
    {
        FXTopWindow* window = dialog(app, title);
        assert(window);
        const char* directory = getenv("SWORDFISH_TEST_UNDO_REDO_SCREENSHOTS");
        if (directory) captureWindow(window, screenshot, directory);
        click(window, button);
        return 1;
    }
};

static void checkFilePanelWheel(FXApp& app, XFileExplorer* window, const FXString& fixture)
{
    const FXString directory = fixture + "/wheel-scrolling";
    assert(mkdir(directory.text(), 0700) == 0);
    for (int i = 0; i < 300; ++i)
    {
        std::ofstream file((directory + FXString().format("/file-%03d.txt", i)).text());
        assert(file);
    }
    FileList* lists[] = {window->getLeftPanel()->getList(), window->getRightPanel()->getList()};
    const int originalZoom = lists[0]->getZoomStep();
    for (FileList* list : lists)
    {
        const FXString originalDirectory = list->getDirectory();
        const FileList::ViewMode originalMode = list->getViewMode();
        list->setDirectory(directory);
        for (FileList::ViewMode mode : {FileList::VIEW_DETAILS, FileList::VIEW_ICONS})
        {
            list->setViewMode(mode);
            pump(app, 200);
            assert(list->getContentHeight() > list->getViewportHeight());
            list->setPosition(0, 0);
            FXEvent wheel = {};
            wheel.code = -120;
            assert(list->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel));
            pump(app, 250);
            assert(list->getYPosition() < 0);
            assert(list->getZoomStep() == originalZoom);
            const int down = list->getYPosition();
            wheel.code = 120;
            assert(list->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel));
            pump(app, 250);
            assert(list->getYPosition() > down);

            wheel.state = CONTROLMASK;
            assert(list->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel));
            pump(app, 100);
            for (FileList* pane : lists) assert(pane->getZoomStep() == originalZoom + 1);
            wheel.code = -120;
            assert(list->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel));
            pump(app, 100);
            for (FileList* pane : lists) assert(pane->getZoomStep() == originalZoom);
        }
        list->setViewMode(originalMode);
        list->setDirectory(originalDirectory);
    }
    for (int i = 0; i < 300; ++i)
        assert(unlink((directory + FXString().format("/file-%03d.txt", i)).text()) == 0);
    assert(rmdir(directory.text()) == 0);
    puts("PASS: wheel scrolls both file panels in Details and Icons; Ctrl+wheel still zooms both panes");
}

static FXMenuCascade* findMenuCascade(FXPopup* menu, const FXString& name)
{
    for (FXWindow* child = menu->getFirst(); child; child = child->getNext())
        if (FXMenuCascade* cascade = dynamic_cast<FXMenuCascade*>(child))
        {
            FXString text = cascade->getText();
            text.substitute("&", "");
            if (text == name) return cascade;
        }
    return NULL;
}

static void checkIndependentAreaZoom(FXApp& app, XFileExplorer* window)
{
    DirPanel* dirpanel = window->getDirPanel();
    std::vector<SidebarTree*> sidebars = widgets<SidebarTree>(window);
    assert(dirpanel && dirpanel->getList() && !sidebars.empty());
    DirList* directoryTree = dirpanel->getList();
    SidebarTree* sidebar = sidebars.front();

    const FXint treeBaseline = 32;
    const FXint toolbarBaseline = 24;
    app.reg().writeIntEntry("SETTINGS", "treepaniconsize", treeBaseline);
    app.reg().writeIntEntry("SETTINGS", "maintoolbariconsize", toolbarBaseline);
    dirpanel->zoomTreePanel(0);
    dirpanel->setIconSize(treeBaseline);
    window->zoomMainToolbars(0);
    window->setMainToolbarIconSize(toolbarBaseline);
    assert(dynamic_cast<DirItem*>(directoryTree->getFirstItem())->getOpenIcon()->getWidth() == treeBaseline);
    FXEvent wheel = {};
    wheel.state = CONTROLMASK;
    wheel.code = 120;
    assert(directoryTree->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel));
    assert(app.reg().readIntEntry("SETTINGS", "tree_pan_zoom_step", 0) == 1);
    assert(dynamic_cast<DirItem*>(directoryTree->getFirstItem())->getOpenIcon()->getWidth() ==
           xf_zoomiconsize(treeBaseline, 1));
    assert(app.reg().readIntEntry("SETTINGS", "main_toolbar_zoom_step", 0) == 0);

    const FXint sidebarHeight = sidebar->getFirstItem()->getHeight(sidebar);
    assert(sidebar->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel));
    assert(app.reg().readIntEntry("SETTINGS", "tree_pan_zoom_step", 0) == 2);
    assert(sidebar->getFirstItem()->getHeight(sidebar) > sidebarHeight);

    wheel.code = -120;
    assert(sidebar->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel));
    assert(app.reg().readIntEntry("SETTINGS", "tree_pan_zoom_step", 0) == 1);
    assert(dynamic_cast<DirItem*>(directoryTree->getFirstItem())->getOpenIcon()->getWidth() ==
           xf_zoomiconsize(treeBaseline, 1));
    wheel.state = 0;
    wheel.code = 120;
    assert(directoryTree->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel));
    assert(app.reg().readIntEntry("SETTINGS", "tree_pan_zoom_step", 0) == 1);

    std::vector<FXToolBar*> toolbars;
    FXButton* button = NULL;
    for (FXToolBar* toolbar : widgets<FXToolBar>(window))
        for (FXMenuButton* more : widgets<FXMenuButton>(toolbar))
            if (more->getTipText() == "More toolbar commands")
            {
                toolbars.push_back(toolbar);
                if (!button)
                    for (FXButton* candidate : widgets<FXButton>(toolbar))
                        if (candidate->getIcon()) { button = candidate; break; }
            }
    assert(toolbars.size() == 3 && button);
    const FXint originalButtonSize = FXMAX(button->getIcon()->getWidth(), button->getIcon()->getHeight());
    const FXint expectedToolbarSize = xf_zoomiconsize(toolbarBaseline, 1);
    wheel.state = CONTROLMASK;
    assert(button->shown());
    assert(button->getTarget()->handle(button, FXSEL(SEL_MOUSEWHEEL, 0), &wheel));
    assert(app.reg().readIntEntry("SETTINGS", "main_toolbar_zoom_step", 0) == 1);
    assert(FXMAX(button->getIcon()->getWidth(), button->getIcon()->getHeight()) == expectedToolbarSize);
    assert(app.reg().readIntEntry("SETTINGS", "tree_pan_zoom_step", 0) == 1);
    wheel.state = 0;
    assert(button->getTarget()->handle(button, FXSEL(SEL_MOUSEWHEEL, 0), &wheel) == 0);
    assert(app.reg().readIntEntry("SETTINGS", "main_toolbar_zoom_step", 0) == 1);

    FXMenuTitle* view = NULL;
    for (FXMenuTitle* title : widgets<FXMenuTitle>(window))
        if (title->getText().contains("View")) view = title;
    assert(view);
    FXMenuCascade* zoom = findMenuCascade(view->getMenu(), "Zoom");
    assert(zoom);
    FXMenuCascade* treeMenu = findMenuCascade(zoom->getMenu(), "Tree and Places");
    assert(treeMenu);
    FXint areaCount = 0;
    for (FXWindow* child = zoom->getMenu()->getFirst(); child; child = child->getNext())
        if (dynamic_cast<FXMenuCascade*>(child)) ++areaCount;
    assert(areaCount == 3);
    const char* names[] = {"File Panes", "Tree and Places", "Main Toolbars"};
    for (const char* name : names)
    {
        FXMenuCascade* area = findMenuCascade(zoom->getMenu(), name);
        assert(area);
        FXint commands = 0;
        for (FXWindow* child = area->getMenu()->getFirst(); child; child = child->getNext())
            if (dynamic_cast<FXMenuCommand*>(child)) ++commands;
        assert(commands == 3);
    }

    if (getenv("SWORDFISH_TEST_CUSTOM_ACTIONS_SCREENSHOTS"))
    {
        const Theme themes[] = {
            Theme("Light", "", FXRGB(238,238,238), FXRGB(100,100,110), FXRGB(255,255,255),
                  FXRGB(20,20,20), FXRGB(45,90,140), FXRGB(255,255,255), FXRGB(250,250,250),
                  FXRGB(20,20,20), FXRGB(230,235,240)),
            Theme("Dark", "", FXRGB(35,42,52), FXRGB(90,100,110), FXRGB(24,30,40),
                  FXRGB(230,235,240), FXRGB(55,95,140), FXRGB(255,255,255), FXRGB(24,30,40),
                  FXRGB(230,235,240), FXRGB(35,43,55))
        };
        for (const Theme& theme : themes)
        {
            theme.writeActive(app.reg());
            window->applyTheme(theme);
            for (int width : {1240, 800})
            {
                window->position(0, 0, width, width == 1240 ? 730 : 600);
                pump(app, 200);
                for (int step : {-3, 0, 3})
                {
                    app.reg().writeIntEntry("SETTINGS", "tree_pan_zoom_step", step);
                    dirpanel->setIconSize(treeBaseline);
                    zoom->getMenu()->popup(NULL, 100, 30);
                    treeMenu->getMenu()->popup(NULL, 350, 30);
                    const FXString name = FXString("area-zoom-") + theme.name + "-" +
                        FXStringVal(width) + "-" + FXStringVal(step);
                    captureWindow(app.getRootWindow(), name.text());
                    treeMenu->getMenu()->popdown();
                    zoom->getMenu()->popdown();
                }
            }
        }
    }

    FXMenuCascade* toolbarMenu = findMenuCascade(zoom->getMenu(), "Main Toolbars");
    FXMenuCommand* toolbarReset = NULL;
    for (FXWindow* child = toolbarMenu->getMenu()->getFirst(); child; child = child->getNext())
        if (FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(child))
            if (command->getText().contains("Reset")) toolbarReset = command;
    assert(toolbarReset && toolbarReset->getTarget()->handle(toolbarReset,
           FXSEL(SEL_COMMAND, toolbarReset->getSelector()), NULL));
    assert(app.reg().readIntEntry("SETTINGS", "main_toolbar_zoom_step", 0) == 0);
    assert(FXMAX(button->getIcon()->getWidth(), button->getIcon()->getHeight()) == originalButtonSize);
    FXMenuCommand* treeReset = NULL;
    for (FXWindow* child = treeMenu->getMenu()->getFirst(); child; child = child->getNext())
        if (FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(child))
            if (command->getText().contains("Reset")) treeReset = command;
    assert(treeReset && treeReset->getTarget()->handle(treeReset, FXSEL(SEL_COMMAND, treeReset->getSelector()), NULL));
    assert(app.reg().readIntEntry("SETTINGS", "tree_pan_zoom_step", 0) == 0);
    assert(app.reg().write());
    FXRegistry settings(app.getAppName(), app.getVendorName());
    assert(settings.read());
    assert(settings.readIntEntry("SETTINGS", "tree_pan_zoom_step", -99) == 0);
    assert(settings.readIntEntry("SETTINGS", "main_toolbar_zoom_step", -99) == 0);
    puts("PASS: View > Zoom has three area submenus; Ctrl+wheel independently zooms Tree/Places and main toolbars");
}

static void checkFineFilePanelZoom(FXApp& app, XFileExplorer* window, const FXString& fixture)
{
    FileList* icons = window->getLeftPanel()->getList();
    FileList* details = window->getRightPanel()->getList();
    icons->setViewMode(FileList::VIEW_ICONS);
    details->setViewMode(FileList::VIEW_DETAILS);
    assert(icons->getViewIconSize() == 36 && details->getDetailIconSize() == 30);

    auto zoom = [&](FXuint selector)
    {
        assert(icons->handle(NULL, FXSEL(SEL_COMMAND, selector), NULL));
    };
    FXEvent wheel = {};
    wheel.state = CONTROLMASK;
    wheel.code = 120;
    zoom(FileList::ID_ZOOM_RESET);
    int detailSize = 24;
    for (int size : {27, 30, 33, 36})
    {
        assert(details->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel));
        assert(icons->getViewIconSize() == size);
        assert(details->getDetailIconSize() > detailSize && details->getDetailIconSize() <= detailSize + 2);
        detailSize = details->getDetailIconSize();
    }
    wheel.code = -120;
    assert(icons->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel));
    assert(icons->getViewIconSize() == 33 && details->getDetailIconSize() == 29);
    assert(app.reg().write());
    FXRegistry saved(app.getAppName(), app.getVendorName());
    assert(saved.read());
    assert(saved.readIntEntry("SETTINGS", "file_zoom_level", 0) == icons->getZoomStep());

    for (int click = 0; click < 30; ++click)
    {
        const int previous = icons->getViewIconSize();
        zoom(FileList::ID_ZOOM_IN);
        const int size = icons->getViewIconSize();
        assert(size >= previous && size <= previous * 1.125 + 1);
    }
    assert(icons->getViewIconSize() == 96 && details->getDetailIconSize() == 60);
    for (int click = 0; click < 30; ++click) zoom(FileList::ID_ZOOM_OUT);
    assert(icons->getViewIconSize() == 12 && details->getDetailIconSize() == 15);

    icons->setViewMode(FileList::VIEW_THUMBNAILS);
    FXMenuPane presets(window);
    // The fourth menu entry is the 256 px baseline, and the zoom in use scales that baseline (here the
    // minimum step, half of the default), so the reset position is the full 256 px (T-01, T-02)
    FXMenuRadio size256(&presets, "256 px", icons, FileList::ID_THUMB_SIZE_160);
    zoom(FileList::ID_THUMB_SIZE_160);
    assert(FileList::offeredThumbnailSize(FileList::ID_THUMB_SIZE_160 - FileList::ID_THUMB_SIZE_64) == 256);
    assert(icons->getViewIconSize() == 128);
    assert(icons->handle(&size256, FXSEL(SEL_UPDATE, FileList::ID_THUMB_SIZE_160), NULL));
    assert(size256.getCheck());
    zoom(FileList::ID_ZOOM_RESET);
    assert(icons->getViewIconSize() == 256 && details->getDetailIconSize() == 24);
    puts("PASS: legacy zoom is preserved; finer wheel steps synchronize views, save, and retain zoom limits and Reset");

    if (getenv("SWORDFISH_TEST_CUSTOM_ACTIONS_SCREENSHOTS"))
    {
        std::ofstream longName((fixture + "/a-long-file-name-to-check-wrapping-and-spacing-across-adjacent-zoom-levels.txt").text());
        assert(longName);
        longName.close();
        icons->setViewMode(FileList::VIEW_ICONS);
        app.setTooltipPause(60000);
        const Theme themes[] = {
            Theme("Light", "", FXRGB(238,238,238), FXRGB(100,100,110), FXRGB(255,255,255),
                  FXRGB(20,20,20), FXRGB(45,90,140), FXRGB(255,255,255), FXRGB(250,250,250),
                  FXRGB(20,20,20), FXRGB(230,235,240)),
            Theme("Dark", "", FXRGB(35,42,52), FXRGB(90,100,110), FXRGB(24,30,40),
                  FXRGB(230,235,240), FXRGB(55,95,140), FXRGB(255,255,255), FXRGB(24,30,40),
                  FXRGB(230,235,240), FXRGB(35,43,55))
        };
        assert(system("xdotool mousemove 1278 898") == 0);
        for (const Theme& theme : themes)
        {
            theme.writeActive(app.reg());
            window->applyTheme(theme);
            for (int width : {1240, 800})
            {
                window->position(0, 0, width, 600);
                for (int level : {-7, 0, 1, 2, 3, 4, 14})
                {
                    app.reg().writeIntEntry("SETTINGS", "file_zoom_level", level);
                    FileList::refreshIconSizes(&app);
                    const FXString name = "zoom-" + theme.name + "-" + FXStringVal(width) + "-" +
                                          FXStringVal(icons->getViewIconSize());
                    assert(system("xdotool mousemove 1278 898") == 0);
                    captureWindow(window, name.text());
                }
            }
        }
    }
}

static void checkMainToolbarOverflow(FXApp& app, XFileExplorer* window, const FXString& fixture)
{
    const FXint oldWidth = window->getWidth(), oldHeight = window->getHeight();
    const Theme original = Theme::current(&app);
    std::vector<FXToolBar*> bars;
    std::vector<FXMenuButton*> overflows;
    for (FXToolBar* bar : widgets<FXToolBar>(window))
        for (FXMenuButton* button : widgets<FXMenuButton>(bar))
            if (button->getTipText() == "More toolbar commands")
            {
                bars.push_back(bar);
                overflows.push_back(button);
            }
    assert(bars.size() == 3);
    auto settle = [&]()
    {
        class Delay : public FXObject
        {
        public:
            FXuint done = 0;
            long handle(FXObject*, FXSelector, void*) override { done = 1; return 1; }
        } delay;
        app.addTimeout(&delay, 1, 50);
        app.runUntil(delay.done);
        app.flush(true);
    };
    auto check = [&]()
    {
        FXint right = 0;
        unsigned hidden = 0;
        for (unsigned n = 0; n < bars.size(); ++n)
        {
            FXToolBar* bar = bars[n];
            if (!bar->shown()) continue;
            if (bar->getX() < right)
                std::fprintf(stderr, "Toolbar %u overlaps: x=%d width=%d previous-right=%d dock-width=%d\n",
                             n, bar->getX(), bar->getWidth(), right, bar->getParent()->getWidth());
            assert(bar->getY() == bars[0]->getY());
            assert(bar->getX() >= right);
            assert(bar->getX() + bar->getWidth() <= bar->getParent()->getWidth());
            right = bar->getX() + bar->getWidth();
            std::vector<FXString> expected, actual;
            FXint previous = 0;
            for (FXWindow* child = bar->getFirst(); child; child = child->getNext())
            {
                if (child == overflows[n]) continue;
                FXString tip;
                if (FXButton* button = dynamic_cast<FXButton*>(child)) tip = button->getTipText();
                if (FXArrowButton* arrow = dynamic_cast<FXArrowButton*>(child)) tip = arrow->getTipText();
                if (!child->shown())
                {
                    if (!tip.empty()) { expected.push_back(tip); ++hidden; }
                    continue;
                }
                assert(child->getX() >= previous);
                assert(child->getX() + child->getWidth() <=
                       (overflows[n]->shown() ? overflows[n]->getX() : bar->getWidth()));
                previous = child->getX() + child->getWidth();
            }
            bool separator = true;
            for (FXWindow* item = overflows[n]->getMenu()->getFirst(); item; item = item->getNext())
            {
                if (!item->shown()) continue;
                if (FXMenuCaption* caption = dynamic_cast<FXMenuCaption*>(item))
                {
                    actual.push_back(caption->getText());
                    separator = false;
                }
                else { assert(!separator); separator = true; }
            }
            assert(actual.empty() || !separator);
            assert(actual == expected);
            assert(overflows[n]->shown() == !expected.empty());
            if (overflows[n]->shown())
                assert(overflows[n]->getX() + overflows[n]->getWidth() <= bar->getWidth());
        }
        return hidden;
    };
    window->resize(1240, 730); settle();
    assert(check() == 0);
    FXint exact = 0;
    for (FXToolBar* bar : bars) exact += bar->getWidth();
    for (FXint width : {exact, exact - 1, exact + 1, 800, 640, 1240})
    {
        window->resize(width, 600); settle();
        unsigned hidden = check();
        if (width >= exact) assert(hidden == 0);
        else assert(hidden > 0);
    }
    const FXint originalIconSize = xf_toolbariconsize(&app, "maintoolbariconsize");
    const FXint customIconSize = xf_toolbariconsize(&app, "customtoolbariconsize");
    auto checkGroupAdjacency = [&]()
    {
        FXint right = 0;
        for (FXToolBar* bar : bars)
        {
            if (!bar->shown()) continue;
            assert(bar->getX() == right);
            right += bar->getWidth();
        }
    };
    auto chooseContextSize = [&](FXToolBar* bar, FXint size, const char* screenshot = NULL, bool longLabel = false)
    {
        class ChooseSize : public FXObject
        {
            FXApp& app;
            FXint current, size;
            const char* screenshot;
            bool longLabel;
            unsigned attempts = 0;
        public:
            bool done = false;
            ChooseSize(FXApp& app, FXint current, FXint size, const char* screenshot, bool longLabel) :
                app(app), current(current), size(size), screenshot(screenshot), longLabel(longLabel) {}
            long handle(FXObject*, FXSelector, void*) override
            {
                for (FXMenuPane* pane : widgets<FXMenuPane>(app.getRootWindow()))
                {
                    if (!pane->shown()) continue;
                    unsigned docking = 0, sizes = 0;
                    FXMenuRadio* choice = NULL;
                    for (FXWindow* child = pane->getFirst(); child; child = child->getNext())
                    {
                        const FXuint id = FXSELID(child->getSelector());
                        if (id >= FXDockBar::ID_DOCK_FLOAT && id <= FXDockBar::ID_DOCK_FLIP)
                            ++docking;
                        if (FXMenuRadio* radio = dynamic_cast<FXMenuRadio*>(child))
                        {
                            ++sizes;
                            radio->getTarget()->handle(radio, FXSEL(SEL_UPDATE, radio->getSelector()), NULL);
                            const FXString label = radio->getText();
                            assert(label == "16 px" || label == "24 px" || label == "32 px");
                            assert(radio->getCheck() == (label == FXStringVal(current) + " px"));
                            if (label == FXStringVal(size) + " px") choice = radio;
                        }
                    }
                    assert(docking == 6 && sizes == 3 && choice);
                    if (screenshot)
                    {
                        if (longLabel)
                        {
                            for (FXMenuCaption* caption : widgets<FXMenuCaption>(pane))
                                if (caption->getText() == "Icon Sizes")
                                    caption->setText("Icon size for the General, Tools and Panel toolbars");
                            pane->resize(pane->getDefaultWidth(), pane->getDefaultHeight());
                        }
                        captureWindow(app.getRootWindow(), screenshot);
                    }
                    mouseClick(choice, 1);
                    done = true;
                    return 1;
                }
                assert(++attempts < 20 && "Toolbar docking menu did not open");
                app.addTimeout(this, 1, 50);
                return 0;
            }
        } choose(app, xf_toolbariconsize(&app, "maintoolbariconsize"), size, screenshot, longLabel);
        FXToolBarGrip* grip = dynamic_cast<FXToolBarGrip*>(bar->getFirst());
        assert(grip && grip->shown());
        mouseHover(grip);
        assert(system("xdotool mousedown 3") == 0);
        pump(app, 50);
        app.addTimeout(&choose, 1, 50);
        assert(system("xdotool mouseup 3") == 0);
        assert(waitFor(app, [&]() { return choose.done; }));
        assert(xf_toolbariconsize(&app, "maintoolbariconsize") == size);
        assert(xf_toolbariconsize(&app, "customtoolbariconsize") == customIconSize);
        FXRegistry settingsOnDisk(app.getAppName(), app.getVendorName());
        assert(settingsOnDisk.read());
        assert(settingsOnDisk.readIntEntry("SETTINGS", "maintoolbariconsize", 0) == size);
        for (FXToolBar* toolbar : bars)
            for (FXButton* button : widgets<FXButton>(toolbar))
                if (FXIcon* icon = button->getIcon())
                    assert(FXMAX(icon->getWidth(), icon->getHeight()) == size);
        settle();
        checkGroupAdjacency();
    };
    chooseContextSize(bars[0], 32);
    chooseContextSize(bars[1], 24);
    chooseContextSize(bars[2], 16);
    chooseContextSize(bars[0], originalIconSize);
    puts("PASS: right-click docking menus resize all main toolbar icons and save the setting without changing Custom Toolbar size");
    for (FXint iconSize : {32, 16, 24, 16, originalIconSize})
    {
        PreferencesBox preferences(window);
        preferences.create();
        MainToolbarSizePreferenceAutomation changeSize(app, preferences, iconSize);
        app.addTimeout(&changeSize, 1, 10);
        preferences.execute(PLACEMENT_OWNER);
        assert(changeSize.handled);
        settle();
        check();
        checkGroupAdjacency();
        for (unsigned n = 0; n < bars.size(); ++n)
        {
            FXToolBar* bar = bars[n];
            if (!bar->shown()) continue;
            FXint expectedX = bar->getPadLeft() + bar->getBorderWidth();
            for (FXWindow* child = bar->getFirst(); child; child = child->getNext())
            {
                if (child == overflows[n] || !child->shown()) continue;
                assert(child->getX() == expectedX);
                expectedX += child->getWidth() + bar->getHSpacing();
            }
        }
    }
    puts("PASS: shrinking main toolbar icons returns toolbar groups to adjacent left-aligned positions");
    FXToolBar* lastBar = bars.back();
    lastBar->move(lastBar->getX() + 24, lastBar->getY());
    window->setMainToolbarIconSize(originalIconSize);
    settle();
    assert(lastBar->getX() == bars[1]->getX() + bars[1]->getWidth() + 24);
    window->setMainToolbarIconSize(originalIconSize == 32 ? 16 : 32);
    window->setMainToolbarIconSize(originalIconSize);
    settle();
    checkGroupAdjacency();
    puts("PASS: reapplying the same icon size preserves manually positioned toolbar groups");
    puts("PASS: main toolbar stays on one row; exact fit, one-pixel overflow, narrow resize and widening preserve command order");
    window->resize(800, 600);
    for (FXToolBar* bar : bars)
    {
        bar->handle(window, FXSEL(SEL_COMMAND, FXWindow::ID_TOGGLESHOWN), NULL); settle(); check();
        bar->handle(window, FXSEL(SEL_COMMAND, FXWindow::ID_TOGGLESHOWN), NULL); settle(); check();
    }
    FXToolBar* panelBar = bars.back();
    FXDockSite* dock = dynamic_cast<FXDockSite*>(panelBar->getParent());
    FXWindow* next = panelBar->getNext();
    const FXuint hints = panelBar->getLayoutHints();
    FXDockSite* side = panelBar->findDockAtSide(LAYOUT_SIDE_LEFT);
    assert(dock && side);
    panelBar->dock(side); settle();
    for (FXint size : {32, 16, originalIconSize})
    {
        window->setMainToolbarIconSize(size); settle();
        assert(panelBar->getParent() == side);
        assert(panelBar->getY() == side->getPadTop() + side->getBorderWidth());
    }
    assert(!overflows.back()->shown());
    for (FXWindow* child = panelBar->getFirst(); child != overflows.back(); child = child->getNext())
        assert(child->shown());
    panelBar->undock(30, 30); settle();
    assert(panelBar->getParent() == panelBar->getWetDock());
    const FXint floatingX = panelBar->getWetDock()->getX();
    const FXint floatingY = panelBar->getWetDock()->getY();
    for (FXint size : {32, 16, originalIconSize})
    {
        window->setMainToolbarIconSize(size); settle();
        assert(panelBar->getParent() == panelBar->getWetDock());
        assert(panelBar->getWetDock()->getX() == floatingX);
        assert(panelBar->getWetDock()->getY() == floatingY);
    }
    panelBar->dock(dock, next); panelBar->setLayoutHints(hints); settle(); check();
    puts("PASS: hiding/showing groups, vertical docking, floating and redocking retain original toolbar controls");

    Theme themes[] = {
        Theme("Light", "", FXRGB(238,238,238), FXRGB(100,100,100), FXRGB(255,255,255),
              FXRGB(20,20,20), FXRGB(45,90,140), FXRGB(255,255,255), FXRGB(250,250,250),
              FXRGB(20,20,20), FXRGB(230,235,240)),
        Theme("Dark", "", FXRGB(35,42,52), FXRGB(90,100,110), FXRGB(24,30,40),
              FXRGB(230,235,240), FXRGB(55,95,140), FXRGB(255,255,255), FXRGB(24,30,40),
              FXRGB(230,235,240), FXRGB(35,43,55))
    };
    for (unsigned color = 0; color < 2; ++color)
    {
        themes[color].writeActive(app.reg()); window->applyTheme(themes[color]);
        if (getenv("SWORDFISH_TEST_CUSTOM_ACTIONS_SCREENSHOTS"))
        {
            for (FXint width : {1240, 800})
            {
                window->position(0, 0, width, width == 1240 ? 730 : 600); settle();
                unsigned step = 0;
                for (FXint size : {16, 32, 16})
                {
                    chooseContextSize(bars[0], size);
                    check();
                    FXString name = FXString(color ? "gap-dark-" : "gap-light-") +
                        FXStringVal(width) + "-" + FXStringVal(++step) + "-" + FXStringVal(size);
                    assert(system("xdotool mousemove 1278 898") == 0);
                    captureWindow(window, name.text());
                }
            }
            window->position(0, 0, 1240, 730); settle();
            chooseContextSize(bars[0], 24, color ? "main-menu-dark-16" : "main-menu-light-16");
            window->position(0, 0, 800, 600); settle();
            chooseContextSize(bars[0], 32, color ? "main-menu-dark-24" : "main-menu-light-24", true);
            chooseContextSize(bars[0], originalIconSize, color ? "main-menu-dark-32" : "main-menu-light-32");
        }
        for (FXint width : {1240, 1024, 800})
        {
            window->position(0, 0, width, width == 1240 ? 730 : 600); settle(); check();
            FXString name = FXString(color ? "main-dark-" : "main-light-") + FXStringVal(width);
            assert(system("xdotool mousemove 1278 898") == 0);
            captureWindow(window, name.text());
            FXMenuButton* more = overflows.back();
            if (!more->shown()) continue;
            mouseClick(more, 1); settle();
            assert(more->getMenu()->shown());
            FXWindow* last = NULL;
            for (FXWindow* item = more->getMenu()->getFirst(); item; item = item->getNext())
                if (item->shown())
                {
                    if (FXMenuRadio* radio = dynamic_cast<FXMenuRadio*>(item))
                        assert(themeContrast(radio->getTextColor(), radio->getRadioColor()) >= 4.5);
                    assert(item->getY() >= 0);
                    if (last) assert(item->getY() == last->getY() + last->getHeight());
                    last = item;
                }
            captureWindow(app.getRootWindow(), (name + "-popup").text());
            more->handle(NULL, FXSEL(SEL_COMMAND, FXMenuButton::ID_UNPOST), NULL);
        }
        window->resize(800, 600); settle();
        FXMenuCaption* longest = NULL;
        for (FXWindow* item = overflows.back()->getMenu()->getFirst(); item; item = item->getNext())
            if (item->shown())
                if (FXMenuCaption* caption = dynamic_cast<FXMenuCaption*>(item)) longest = caption;
        assert(longest);
        FXString text = longest->getText();
        longest->setText("Zoom in - a deliberately long translated toolbar command label");
        mouseClick(overflows.back(), 1); settle();
        captureWindow(app.getRootWindow(), color ? "main-dark-long-label" : "main-light-long-label");
        overflows.back()->handle(NULL, FXSEL(SEL_COMMAND, FXMenuButton::ID_UNPOST), NULL);
        longest->setText(text);
    }
    for (FilePanel* panel : {window->getLeftPanel(), window->getRightPanel()})
    {
        panel->setActive();
        window->resize(800, 600); settle();
        FXMenuCommand* zoom = NULL;
        FXMenuCommand* reset = NULL;
        for (FXWindow* item = overflows.back()->getMenu()->getFirst(); item; item = item->getNext())
            if (FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(item))
            {
                if (command->getText() == "Zoom In") zoom = command;
                if (command->getText() == "Reset Zoom") reset = command;
            }
        assert(zoom && reset && zoom->shown());
        const FXint before = panel->getList()->getViewIconSize();
        mouseClick(overflows.back(), 1); settle();
        assert(overflows.back()->getMenu()->shown());
        mouseClick(zoom, 1); settle();
        assert(panel->getList()->getViewIconSize() > before);
        reset->getTarget()->handle(reset, FXSEL(SEL_COMMAND, reset->getSelector()), NULL);
        FXMenuRadio* icons = NULL;
        FXMenuRadio* details = NULL;
        for (FXWindow* item = overflows.back()->getMenu()->getFirst(); item; item = item->getNext())
            if (FXMenuRadio* radio = dynamic_cast<FXMenuRadio*>(item))
            {
                if (radio->getText().left(6) == "Icons ") icons = radio;
                if (radio->getText().left(8) == "Details ") details = radio;
            }
        assert(icons && details && icons->shown() && details->shown());
        FilePanel* other = panel == window->getLeftPanel() ? window->getRightPanel() : window->getLeftPanel();
        const FXuint otherStyle = other->getList()->getListStyle();
        mouseClick(overflows.back(), 1); settle();
        assert(details->getCheck() && !icons->getCheck());
        mouseClick(icons, 1); settle();
        assert(panel->getList()->getListStyle() & ICONLIST_BIG_ICONS);
        assert(other->getList()->getListStyle() == otherStyle);
        mouseClick(overflows.back(), 1); settle();
        assert(icons->getCheck() && !details->getCheck());
        captureWindow(app.getRootWindow(), panel == window->getLeftPanel() ?
                      "main-dark-left-icons-selected" : "main-dark-right-icons-selected");
        mouseClick(details, 1); settle();
    }
    FilePanel* left = window->getLeftPanel();
    left->setActive(); left->setDirectory(fixture);
    left->backhistRemoveAllItems(); left->forwardhistRemoveAllItems();
    assert(left->navigatePane(fixture + "/other"));
    FXMenuCaption* history = NULL;
    for (FXWindow* item = overflows.front()->getMenu()->getFirst(); item; item = item->getNext())
        if (FXMenuCaption* caption = dynamic_cast<FXMenuCaption*>(item))
            if (caption->getText() == "Back History") history = caption;
    assert(history);
    history->getTarget()->handle(history, FXSEL(SEL_UPDATE, history->getSelector()), NULL);
    assert(history->isEnabled());
    checkToolbarHistory(app, left, history, fixture);
    left->backhistRemoveAllItems();
    history->getTarget()->handle(history, FXSEL(SEL_UPDATE, history->getSelector()), NULL);
    assert(!history->isEnabled());
    puts("PASS: overflow zoom and radio commands update correctly; view changes target the active pane, history proxy anchors its popup and updates enabled state");
    original.writeActive(app.reg()); window->applyTheme(original);
    window->resize(oldWidth, oldHeight); settle();
}

static void captureScriptScreen(FXApp& app, const FXString& name)
{
    const char* directory = getenv("SWORDFISH_TEST_SCRIPT_SCREENSHOTS");
    assert(directory);
    app.repaint();
    app.flush(true);
    FXString command = "import -window root " + xf_quote(FXString(directory) + "/" + name + ".png");
    assert(system(command.text()) == 0);
}

static FXMenuCascade* scriptCascade(FXWindow* menu, const FXString& name)
{
    for (FXWindow* child = menu->getFirst(); child; child = child->getNext())
    {
        FXMenuCascade* cascade = dynamic_cast<FXMenuCascade*>(child);
        if (!cascade) continue;
        FXString text = cascade->getText();
        text.substitute("&", "");
        if (text == name) return cascade;
    }
    return NULL;
}

static FXMenuCommand* scriptCommand(FXWindow* menu, const FXString& path)
{
    for (FXWindow* child = menu->getFirst(); child; child = child->getNext())
    {
        FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(child);
        if (command && command->getHelpText() == path) return command;
    }
    return NULL;
}

static void checkScriptMenuContrast(FXApp& app, FXMenuCaption* caption)
{
    const FXColor background = caption->getSelBackColor();
    assert(themeContrast(caption->getSelTextColor(), background) >= 4.5);
    const FXColor themed = Theme::current(&app).colorFor("menus", "selection_foreground");
    if (themeContrast(themed, background) >= 4.5) assert(caption->getSelTextColor() == themed);
}

static void selectScriptInputs(FilePanel* panel, const std::vector<FXString>& names)
{
    FileList* list = panel->getList();
    list->killSelection();
    FXuint selected = 0;
    for (FXint i = 0; i < list->getNumItems(); ++i)
    {
        if (std::find(names.begin(), names.end(), list->getItemFilename(i)) != names.end())
        {
            list->selectItem(i);
            ++selected;
        }
    }
    assert(selected == names.size());
}

class ScriptContextAutomation : public FXObject
{
    FXApp& app;
    TestDeadline ready{5000};
    FilePanel* panel;
    FXString path;
    bool run;
    FXString screenshot;
    FXString group;
public:
    bool handled = false;
    ScriptContextAutomation(FXApp& application, FilePanel* p, const FXString& script, bool execute,
                            const FXString& image = FXString::null, const FXString& folder = FXString::null) :
        app(application), panel(p), path(script), run(execute), screenshot(image), group(folder) {}

    long handle(FXObject*, FXSelector, void*) override
    {
        FXMenuPane* root = NULL;
        for (FXMenuPane* menu : widgets<FXMenuPane>(app.getRootWindow()))
        {
            if (menu->shown() && menu->getOwner() == panel) { root = menu; break; }
        }
        if (!root)
        {
            ready.check("file panel Scripts context menu");
            app.addTimeout(this, 1, 20);
            return 1;
        }
        FXMenuCascade* tools = scriptCascade(root, "Tools"); assert(tools);
        checkScriptMenuContrast(app, tools);
        mouseHover(tools);
        assert(tools->getMenu()->shown());
        FXMenuCascade* scripts = scriptCascade(tools->getMenu(), "Scripts"); assert(scripts);
        checkScriptMenuContrast(app, scripts);
        mouseHover(scripts);
        assert(scripts->getMenu()->shown());
        FXPopup* scriptMenu = scripts->getMenu();
        if (!group.empty())
        {
            FXMenuCascade* nested = scriptCascade(scriptMenu, group); assert(nested);
            checkScriptMenuContrast(app, nested);
            mouseHover(nested);
            assert(nested->getMenu()->shown());
            scriptMenu = nested->getMenu();
        }
        FXMenuCommand* command = scriptCommand(scriptMenu, path);
        assert(command && command->getTarget() == panel);
        checkScriptMenuContrast(app, command);
        command->getTarget()->handle(command, FXSEL(SEL_UPDATE, command->getSelector()), NULL);
        assert(command->isEnabled());
        if (!screenshot.empty())
        {
            mouseHover(command);
            captureScriptScreen(app, screenshot);
        }
        if (run)
        {
            mouseClick(command, 1, command->getWidth() / 2, command->getHeight() / 2);
            assert(waitFor(app, [&]() { return !root->shown(); }));
        }
        else
        {
            scripts->getMenu()->popdown();
            tools->getMenu()->popdown();
            root->popdown();
        }
        handled = true;
        return 1;
    }
};

class ScriptSearchAutomation : public FXObject
{
    FXApp& app;
    TestDeadline ready{5000};
    FileSearch* panel;
    FXString path;
public:
    bool handled = false;
    ScriptSearchAutomation(FXApp& application, FileSearch* p, const FXString& script) :
        app(application), panel(p), path(script) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        FXMenuPane* root = NULL;
        for (FXMenuPane* menu : widgets<FXMenuPane>(app.getRootWindow()))
            if (menu->shown() && menu->getOwner() == panel) { root = menu; break; }
        if (!root)
        {
            ready.check("search Scripts context menu");
            app.addTimeout(this, 1, 20);
            return 1;
        }
        FXMenuCascade* scripts = scriptCascade(root, "Scripts"); assert(scripts);
        assert(themeContrast(scripts->getSelTextColor(), scripts->getSelBackColor()) >= 4.5);
        mouseHover(scripts);
        assert(scripts->getMenu()->shown());
        FXMenuCommand* command = scriptCommand(scripts->getMenu(), path);
        assert(command && command->getTarget() == panel);
        assert(themeContrast(command->getSelTextColor(), command->getSelBackColor()) >= 4.5);
        mouseClick(command, 1, command->getWidth() / 2, command->getHeight() / 2);
        assert(waitFor(app, [&]() { return !root->shown(); }));
        handled = true;
        return 1;
    }
};

class ScriptDirectoryFailure : public FXObject
{
    FXApp& app;
    FXString directory;
public:
    bool handled = false;
    ScriptDirectoryFailure(FXApp& application, const FXString& path) : app(application), directory(path) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        FXTopWindow* window = dialog(app, "Error"); assert(window);
        bool found = false;
        for (FXLabel* label : widgets<FXLabel>(window))
            if (label->getText().contains(directory)) found = true;
        assert(found);
        click(window, "OK");
        handled = true;
        return 1;
    }
};

static void checkScriptMenus(FXApp& app, XFileExplorer* window)
{
    FilePanel* left = window->getLeftPanel();
    FilePanel* right = window->getRightPanel();
    FilePanel* originalPanel = window->getCurrentPanel();
    const FXString originalLeft = left->getDirectory(), originalRight = right->getDirectory();
    const char* portableValue = getenv("SWORDFISH_PORTABLE_DATA");
    const bool hadPortableValue = portableValue != NULL;
    const FXString originalPortable = portableValue ? portableValue : "";
    const char* outputValue = getenv("SWORDFISH_TEST_SCRIPT_OUTPUT");
    const bool hadOutputValue = outputValue != NULL;
    const FXString originalOutput = outputValue ? outputValue : "";
    const FXString root = homedir + "/script-menu-regression";
    const FXString profile = root + "/portable data";
    const FXString scriptDirectory = profile + "/scripts";
    const FXString leftDirectory = root + "/left folder", rightDirectory = root + "/right folder";
    const FXString folderName = "folder 'quoted'", fileName = "file '$HOME'.txt";
    const FXString scriptPath = scriptDirectory + "/A long script for selected files and folders '$HOME'.sh";
    const FXString nestedPath = scriptDirectory + "/Nested/record.sh";
    const FXString output = root + "/result";
    assert(xf_mkpath((leftDirectory + "/" + folderName).text(), 0700) == 0);
    assert(xf_mkpath(rightDirectory.text(), 0700) == 0);
    assert(xf_mkpath((scriptDirectory + "/Nested").text(), 0700) == 0);
    { std::ofstream file((leftDirectory + "/" + fileName).text()); file << "file"; }
    { std::ofstream file((rightDirectory + "/right.txt").text()); file << "file"; }
    const FXString searchFile = leftDirectory + "/" + folderName + "/nested file.txt";
    { std::ofstream file(searchFile.text()); file << "file"; }
    {
        std::ofstream script(scriptPath.text());
        script << "#!/bin/sh\n"
                  "printf '%s\\0' \"$(pwd -P)\" \"$@\" > \"$SWORDFISH_TEST_SCRIPT_OUTPUT.tmp\"\n"
                  "mv -- \"$SWORDFISH_TEST_SCRIPT_OUTPUT.tmp\" \"$SWORDFISH_TEST_SCRIPT_OUTPUT\"\n";
        assert(script.good());
    }
    assert(chmod(scriptPath.text(), 0700) == 0 && FXFile::copy(scriptPath, nestedPath));
    assert(chmod(nestedPath.text(), 0700) == 0);
    assert(setenv("SWORDFISH_PORTABLE_DATA", profile.text(), 1) == 0);
    assert(setenv("SWORDFISH_TEST_SCRIPT_OUTPUT", output.text(), 1) == 0);

    left->setDirectory(leftDirectory); left->updatePath();
    right->setDirectory(rightDirectory); right->updatePath();
    pump(app, 300);
    MenuPane* scriptsMenu = NULL;
    for (MenuPane* menu : widgets<MenuPane>(app.getRootWindow()))
        if (menu->getOwner() == window) { assert(!scriptsMenu); scriptsMenu = menu; }
    assert(scriptsMenu);
    auto nestedMenuCount = [&](FXWindow* owner)
    {
        int count = 0;
        for (FXMenuPane* menu : widgets<FXMenuPane>(app.getRootWindow()))
            if (menu->getOwner() == owner && scriptCommand(menu, nestedPath)) ++count;
        return count;
    };

    auto verifyOutput = [&](const FXString& directory, const std::vector<FXString>& paths)
    {
        assert(waitFor(app, [&]() { return access(output.text(), F_OK) == 0; }));
        const std::string contents = read(output);
        std::vector<std::string> values;
        size_t start = 0;
        while (start < contents.size())
        {
            size_t end = contents.find('\0', start);
            assert(end != std::string::npos);
            values.push_back(contents.substr(start, end - start));
            start = end + 1;
        }
        assert(!values.empty() && values[0] == directory.text());
        std::multiset<std::string> actual(values.begin() + 1, values.end()), expected;
        for (const FXString& path : paths) expected.insert(path.text());
        assert(actual == expected && unlink(output.text()) == 0);
    };

    auto runMainMenu = [&](FilePanel* panel, const std::vector<FXString>& names, bool nested, bool clickMenu = false)
    {
        panel->setActive();
        selectScriptInputs(panel, names);
        if (clickMenu)
        {
            FXMenuTitle* title = NULL;
            for (FXMenuTitle* item : widgets<FXMenuTitle>(window))
                if (item->getMenu() == scriptsMenu) title = item;
            assert(title);
            mouseClick(title, 1, title->getWidth() / 2, title->getHeight() / 2);
        }
        else
        {
            scriptsMenu->popup(NULL, 30, 30);
        }
        // Menu-title clicks are delivered through xdotool and may arrive late
        assert(waitFor(app, [&]() { return scriptsMenu->shown(); }));
        FXWindow* parent = scriptsMenu;
        if (nested)
        {
            FXMenuCascade* group = scriptCascade(parent, "Nested"); assert(group);
            parent = group->getMenu();
            if (clickMenu)
            {
                mouseHover(group);
                assert(group->getMenu()->shown());
            }
        }
        FXMenuCommand* command = scriptCommand(parent, nested ? nestedPath : scriptPath);
        assert(command && command->getTarget() == panel);
        checkScriptMenuContrast(app, command);
        command->getTarget()->handle(command, FXSEL(SEL_UPDATE, command->getSelector()), NULL);
        assert(command->isEnabled());
        if (clickMenu)
        {
            assert(command->getY() + command->getHeight() <= parent->getHeight());
            mouseClick(command, 1, command->getWidth() / 2, command->getHeight() / 2);
            assert(waitFor(app, [&]() { return !scriptsMenu->shown(); }));
        }
        else
        {
            scriptsMenu->popdown();
            command->getTarget()->handle(command, FXSEL(SEL_COMMAND, command->getSelector()), NULL);
        }
    };

    runMainMenu(left, {}, false, true);
    verifyOutput(leftDirectory, {});
    runMainMenu(left, {fileName}, false);
    verifyOutput(leftDirectory, {leftDirectory + "/" + fileName});
    runMainMenu(left, {folderName}, true, true);
    verifyOutput(leftDirectory, {leftDirectory + "/" + folderName});
    runMainMenu(left, {"..", fileName, folderName}, false);
    verifyOutput(leftDirectory, {leftDirectory + "/" + fileName, leftDirectory + "/" + folderName});
    runMainMenu(right, {"right.txt"}, false, true);
    verifyOutput(rightDirectory, {rightDirectory + "/right.txt"});
    assert(chmod(scriptPath.text(), 0600) == 0);
    scriptsMenu->popup(NULL, 30, 30); pump(app, 100);
    assert(!scriptCommand(scriptsMenu, scriptPath));
    scriptsMenu->popdown();
    assert(chmod(scriptPath.text(), 0700) == 0);
    scriptsMenu->popup(NULL, 30, 30); pump(app, 100);
    assert(scriptCommand(scriptsMenu, scriptPath));
    assert(nestedMenuCount(window) == 1);
    scriptsMenu->popdown();
    puts("PASS: main Scripts menu uses the active pane, its current folder, and exact selected file/folder arguments");

    auto runContextMenu = [&](FilePanel* panel, const std::vector<FXString>& names,
                              bool execute = true, const FXString& image = FXString::null, bool nested = false)
    {
        panel->setActive();
        selectScriptInputs(panel, names);
        ScriptContextAutomation automation(app, panel, nested ? nestedPath : scriptPath, execute, image,
                                           nested ? FXString("Nested") : FXString::null);
        app.addTimeout(&automation, 1, 30);
        FXEvent event = {}; event.code = KEY_Menu;
        panel->onCmdPopupMenu(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_POPUP_MENU), &event);
        assert(automation.handled);
    };
    runContextMenu(left, {});
    verifyOutput(leftDirectory, {});
    runContextMenu(left, {fileName, folderName});
    verifyOutput(leftDirectory, {leftDirectory + "/" + fileName, leftDirectory + "/" + folderName});
    runContextMenu(left, {fileName}, true, FXString::null, true);
    verifyOutput(leftDirectory, {leftDirectory + "/" + fileName});
    assert(nestedMenuCount(left) == 0);

    auto rightClickContext = [&](FilePanel* panel, const FXString& name)
    {
        panel->setActive();
        selectScriptInputs(panel, name.empty() ? std::vector<FXString>() : std::vector<FXString>{name});
        FileList* list = panel->getList();
        FXint item = -1;
        if (!name.empty())
        {
            for (FXint i = 0; i < list->getNumItems(); ++i)
                if (list->getItemFilename(i) == name) item = i;
            assert(item >= 0);
        }
        FXint clickX = -1, clickY = -1;
        for (FXint y = 32; y < list->getHeight() - 8 && clickX < 0; y += 4)
            for (FXint x = 8; x < list->getWidth(); x += 8)
                if (list->getItemAt(x, y) == item &&
                    (item < 0 || list->hitItem(item, x, y)))
                {
                    clickX = x;
                    clickY = y;
                    break;
                }
        assert(clickX >= 0);
        ScriptContextAutomation automation(app, panel, scriptPath, true);
        app.addTimeout(&automation, 1, 250);
        mouseClick(list, 3, clickX, clickY);
        assert(waitFor(app, [&]() { return automation.handled; }));
    };
    rightClickContext(left, FXString::null);
    verifyOutput(leftDirectory, {});
    rightClickContext(right, "right.txt");
    verifyOutput(rightDirectory, {rightDirectory + "/right.txt"});
    puts("PASS: Tools > Scripts works from background and selected-item context menus");

    if (getenv("SWORDFISH_TEST_SCRIPT_SCREENSHOTS"))
    {
        const Theme original = Theme::current(&app);
        const FXint oldX = window->getX(), oldY = window->getY();
        const FXint oldWidth = window->getWidth(), oldHeight = window->getHeight();
        const Theme light("Clearlooks", "", FXRGB(237, 236, 235), FXRGB(125, 125, 125), FXRGB(255, 255, 255),
                          FXRGB(0, 0, 0), FXRGB(139, 175, 220), FXRGB(255, 255, 255), FXRGB(255, 255, 255),
                          FXRGB(0, 0, 0), FXRGB(238, 238, 238), FXRGB(121, 153, 192), FXRGB(255, 0, 0),
                          FXRGB(149, 178, 215));
        const Theme dark("Dark", "", FXRGB(52, 52, 52), FXRGB(105, 105, 105), FXRGB(36, 36, 36),
                         FXRGB(215, 215, 215), FXRGB(49, 86, 124), FXRGB(255, 255, 255), FXRGB(36, 36, 36),
                         FXRGB(215, 215, 215), FXRGB(69, 69, 69), FXRGB(49, 86, 124), FXRGB(255, 0, 0),
                         FXRGB(72, 72, 72));
        for (int color = 0; color < 2; ++color)
        {
            const Theme& theme = color ? dark : light;
            theme.writeActive(app.reg());
            window->applyTheme(theme);
            for (int narrow = 0; narrow < 2; ++narrow)
            {
                const FXint width = narrow ? 620 : 1000, height = narrow ? 600 : 730;
                window->position(narrow ? app.getRootWindow()->getWidth() - width - 10 : 30, 30, width, height);
                pump(app, 300);
                FilePanel* panel = narrow ? right : left;
                FileList* list = panel->getList();
                FXint x, y;
                list->translateCoordinatesTo(x, y, app.getRootWindow(), list->getWidth() - 15, 150);
                FXString move = "xdotool mousemove " + FXStringVal(x) + " " + FXStringVal(y);
                assert(system(move.text()) == 0);
                pump(app, 100);
                FXString prefix = FXString(color ? "dark" : "light") + (narrow ? "-narrow-" : "-default-");
                runContextMenu(panel, {}, false, prefix + "background");
                assert(system(move.text()) == 0);
                pump(app, 100);
                runContextMenu(panel, {narrow ? FXString("right.txt") : fileName}, false, prefix + "selected");
            }
        }
        original.writeActive(app.reg());
        window->applyTheme(original);
        window->position(oldX, oldY, oldWidth, oldHeight);
        pump(app, 200);
    }

    FileSearch search(&app, "Script search regression", 0, 0, 640, 480);
    search.setSearchPath(leftDirectory);
    search.create(); search.show(PLACEMENT_OWNER); pump(app, 200);
    FXString selected = searchFile;
    FileList* list = search.getResults();
    list->appendSearchResults(&selected, 1);
    list->killSelection();
    FXbool found = false;
    for (FXint i = 0; i < list->getNumItems(); ++i)
    {
        if (list->getItemFullPathname(i) == searchFile) { list->selectItem(i); found = true; break; }
    }
    assert(found);
    ScriptSearchAutomation searchAutomation(app, &search, scriptPath);
    app.addTimeout(&searchAutomation, 1, 30);
    FXEvent searchEvent = {}; searchEvent.state = SHIFTMASK; searchEvent.code = KEY_F10;
    search.onResultsPopup(NULL, FXSEL(SEL_COMMAND, FileSearch::ID_RESULTS), &searchEvent);
    assert(searchAutomation.handled);
    verifyOutput(leftDirectory, {searchFile});
    assert(nestedMenuCount(&search) == 0);
    puts("PASS: scripts receive the full path of a nested search result");

    FXMenuPane searchMenu(&search);
    FXMenuCommand searchCommand(&searchMenu, scriptPath, miniexecicon, &search, FileSearch::ID_RUN_SCRIPT);
    searchCommand.setHelpText(scriptPath);
    searchMenu.create();

    const FXString unavailable = root + "/unavailable", renamed = root + "/renamed";
    assert(xf_mkpath(unavailable.text(), 0700) == 0);
    left->setDirectory(unavailable); left->updatePath(); left->setActive();
    pump(app, 100);
    scriptsMenu->popup(NULL, 30, 30);
    pump(app, 100);
    FXMenuCommand* fileCommand = scriptCommand(scriptsMenu, scriptPath);
    assert(fileCommand);
    scriptsMenu->popdown();
    search.setSearchPath(unavailable);
    const FXString initialDirectory = FXSystem::getCurrentDirectory();
    assert(rename(unavailable.text(), renamed.text()) == 0);
    ScriptDirectoryFailure fileFailure(app, unavailable);
    app.addTimeout(&fileFailure, 1, 30);
    fileCommand->getTarget()->handle(fileCommand, FXSEL(SEL_COMMAND, fileCommand->getSelector()), NULL);
    assert(fileFailure.handled && FXSystem::getCurrentDirectory() == initialDirectory);
    ScriptDirectoryFailure searchFailure(app, unavailable);
    app.addTimeout(&searchFailure, 1, 30);
    searchCommand.getTarget()->handle(&searchCommand, FXSEL(SEL_COMMAND, searchCommand.getSelector()), NULL);
    assert(searchFailure.handled && FXSystem::getCurrentDirectory() == initialDirectory);
    pump(app, 300);
    assert(access(output.text(), F_OK) != 0);
    assert(rename(renamed.text(), unavailable.text()) == 0);
    puts("PASS: unavailable working folders show an error and never run scripts in another directory");

    left->setDirectory(originalLeft); left->updatePath();
    right->setDirectory(originalRight); right->updatePath();
    originalPanel->setActive();
    if (hadPortableValue) assert(setenv("SWORDFISH_PORTABLE_DATA", originalPortable.text(), 1) == 0);
    else assert(unsetenv("SWORDFISH_PORTABLE_DATA") == 0);
    if (hadOutputValue) assert(setenv("SWORDFISH_TEST_SCRIPT_OUTPUT", originalOutput.text(), 1) == 0);
    else assert(unsetenv("SWORDFISH_TEST_SCRIPT_OUTPUT") == 0);
    pump(app, 200);
}

static FXTreeItem* findTreeItem(FXTreeItem* item, const char* prefix)
{
    for (; item; item = item->getNext())
    {
        if (item->getText().find(prefix) == 0) { return item; }
        FXTreeItem* child = findTreeItem(item->getFirst(), prefix);
        if (child) { return child; }
    }
    return NULL;
}

static FXTreeItem* findActionItem(FXTreeItem* item)
{
    for (; item; item = item->getNext())
    {
        if (item->getText().find("Record") == 0) { return item; }
        FXTreeItem* child = findActionItem(item->getFirst());
        if (child) { return child; }
    }
    return NULL;
}

class UnsavedAutomation : public FXObject
{
    FXApp& app;
    bool save;
public:
    UnsavedAutomation(FXApp& application, bool persist) : app(application), save(persist) {}
    long handle(FXObject*, FXSelector, void*)
    {
        FXTopWindow* editor = dialog(app, "Custom Actions"); assert(editor);
        FXTreeList* tree = widgets<FXTreeList>(editor)[0];
        FXTreeItem* source = findActionItem(tree->getFirstItem()); assert(source);
        tree->setCurrentItem(source);
        if (!save)
        {
            captureWindow(editor, "actions-editor");
            // Top-level folders get an expand box; collapsing survives edits that rebuild the tree
            FXTreeItem* utilities = tree->getFirstItem();
            assert(utilities->getText().find("Utilities") == 0 && utilities->isExpanded());
            const FXint rowHeight = utilities->getHeight(tree);
            assert(rowHeight < 30 && tree->hitItem(utilities, 6, rowHeight / 2) == 3);
            // xdotool clicks can arrive after a fixed pump, so wait for the toggle
            mouseClick(tree, 1, 6, rowHeight / 2);
            assert(waitFor(app, [&]() { return !utilities->isExpanded(); }));
            captureWindow(editor, "actions-editor-collapsed");
            mouseClick(tree, 1, 6, rowHeight / 2);
            assert(waitFor(app, [&]() { return utilities->isExpanded(); }));
            tree->collapseTree(findTreeItem(tree->getFirstItem(), "Nested"));
            tree->setCurrentItem(utilities);
            click(editor, "Add Separator");
            assert(!findTreeItem(tree->getFirstItem(), "Nested")->isExpanded());
            assert(tree->getCurrentItem()->getParent() == tree->getFirstItem() && tree->getFirstItem()->isExpanded());
            captureWindow(editor, "actions-editor-nested-collapsed");
            if (getenv("SWORDFISH_TEST_CUSTOM_ACTIONS_SCREENSHOTS"))
            {
                const FXint w = editor->getWidth(), h = editor->getHeight();
                editor->resize(560, 400); pump(app, 200);
                captureWindow(editor, "actions-editor-narrow");
                editor->resize(w, h); pump(app, 200);
            }
            source = findActionItem(tree->getFirstItem()); assert(source);
            tree->setCurrentItem(source);
        }
        if (!save)
        {
            class Properties : public FXObject
            {
                FXApp& app;
            public:
                explicit Properties(FXApp& a) : app(a) {}
                long handle(FXObject*, FXSelector, void*)
                {
                    FXTopWindow* properties = dialog(app, "Custom Action Properties"); assert(properties);
                    FXTextField* name = widgets<FXTextField>(properties)[0];
                    assert(widgets<FXTextField>(properties)[2]->getText() == "/usr/bin/printf '%%s\\n' %F");
                    FXString original = name->getText(); name->setText(original + " edited");
                    DismissDialog keep(app, "Unsaved Custom Action Changes", "Keep editing");
                    app.addTimeout(&keep, 1, 10); click(properties, "Cancel");
                    assert(properties->shown() && name->getText() == original + " edited");
                    name->setText(original);
                    // Reverting every changed value must remove the warning.
                    properties->handle(NULL, FXSEL(SEL_CLOSE, 0), NULL); return 1;
                }
            } properties(app);
            app.addTimeout(&properties, 1, 10); click(editor, "Edit...");
        }
        click(editor, "Duplicate Action");
        assert(tree->getCurrentItem() && tree->getCurrentItem()->getText().find("Record (copy)") == 0);
        assert(tree->getCurrentItem()->getParent()->isExpanded());
        if (save) { click(editor, "Save"); return 1; }
        for (int route = 0; route < 3; ++route)
        {
            DismissDialog keep(app, "Unsaved Custom Action Changes", "Keep editing");
            app.addTimeout(&keep, 1, 10);
            FXEvent escape = {}; escape.code = KEY_Escape;
            if (route == 0) { click(editor, "Cancel"); }
            else if (route == 1) { editor->handle(NULL, FXSEL(SEL_KEYPRESS, 0), &escape); }
            else { editor->handle(NULL, FXSEL(SEL_CLOSE, 0), NULL); }
            assert(editor->shown() && tree->getCurrentItem()->getText().find("Record (copy)") == 0);
        }
        DismissDialog discard(app, "Unsaved Custom Action Changes", "Discard");
        app.addTimeout(&discard, 1, 10); click(editor, "Cancel");
        return 1;
    }
};

static void checkToolbarOverflow(FXApp& app, XFileExplorer* window, const FXString& fixture)
{
    CustomActionsUI* actions = window->getCustomActions();
    const std::vector<CustomAction> saved = actions->model.items;
    const Theme originalTheme = Theme::current(&app);
    const FXuint originalStyle = app.reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 0);
    const FXint originalSize = xf_toolbariconsize(&app, "customtoolbariconsize");
    const FXint originalX = window->getX(), originalY = window->getY();
    const FXint originalWidth = window->getWidth(), originalHeight = window->getHeight();
    const FXString originalLeft = window->getLeftPanel()->getDirectory();
    const FXString originalRight = window->getRightPanel()->getDirectory();
    FilePanel* originalActive = window->getCurrentPanel();
    actions->model.items.clear();
    for (unsigned i = 0; i < 20; ++i)
    {
        FXString id = "overflow-" + FXStringVal(i), name = "Action " + FXStringVal(i + 1);
        if (i == 3) name = "Action with a long descriptive label for checking overflow";
        CustomAction action = node(id.text(), name.text(), CustomAction::ACTION);
        action.background = true;
        actions->model.items.push_back(action);
        if (i == 4 || i == 12)
            actions->model.items.push_back(node(("divider-" + FXStringVal(i)).text(), "Divider", CustomAction::SEPARATOR));
    }
    actions->model.items.push_back(node("overflow-group", "Grouped Actions", CustomAction::FOLDER));
    actions->model.items.push_back(node("overflow-nested", "Nested", CustomAction::FOLDER, "overflow-group"));
    CustomAction execute = node("overflow-execute", "Record active pane", CustomAction::ACTION, "overflow-nested");
    execute.background = true;
    execute.command = "printf '%%s' %p > " + xf_quote(fixture + "/overflow-result");
    actions->model.items.push_back(execute);
    actions->model.items.push_back(node("overflow-selected", "Selected file only", CustomAction::ACTION));
    FXToolBar* bar = NULL;
    FXButton* configure = NULL;
    FXMenuButton* overflow = NULL;
    auto rebuild = [&]()
    {
        actions->handle(NULL, FXSEL(SEL_CHORE, CustomActionsUI::ID_REBUILD), NULL);
        for (FXToolBar* candidate : widgets<FXToolBar>(window))
            for (FXButton* button : widgets<FXButton>(candidate))
                if (button->getTipText() == "Edit Custom Actions") { bar = candidate; configure = button; }
        assert(bar && configure);
        for (FXMenuButton* button : widgets<FXMenuButton>(bar))
            if (button->getTipText() == "More Custom Actions") overflow = button;
        assert(overflow && overflow->getText() == ">>");
    };
    auto settle = [&]()
    {
        class Delay : public FXObject
        {
        public:
            FXuint done = 0;
            long handle(FXObject*, FXSelector, void*) override { done = 1; return 1; }
        } delay;
        app.addTimeout(&delay, 1, 20);
        app.runUntil(delay.done);
        app.flush(true);
    };
    auto check = [&]()
    {
        auto divider = [](FXWindow* child)
        {
            return !dynamic_cast<FXButton*>(child) && !dynamic_cast<FXMenuButton*>(child);
        };
        assert(configure->shown() && configure->isEnabled());
        std::vector<unsigned> visible, hidden;
        FXWindow* lastVisible = NULL;
        bool pastVisible = false;
        for (FXWindow* child = bar->getFirst(); child; child = child->getNext())
        {
            if (child == configure || child == overflow) continue;
            if (child->shown())
            {
                assert(!pastVisible);
                assert(child->getX() >= 0 && child->getX() + child->getWidth() <=
                       (overflow->shown() ? overflow->getX() : configure->getX()));
                if (!lastVisible) assert(!divider(child));
                lastVisible = child;
                if (!divider(child)) visible.push_back(child->getSelector() - CustomActionsUI::ID_ACTION);
            }
            else pastVisible = true;
        }
        assert(!lastVisible || !divider(lastVisible));
        FXWindow* lastItem = NULL;
        for (FXWindow* item = overflow->getMenu()->getFirst(); item; item = item->getNext())
        {
            if (!item->shown()) continue;
            if (!lastItem) assert(!dynamic_cast<FXMenuSeparator*>(item));
            lastItem = item;
            if (dynamic_cast<FXMenuCaption*>(item)) hidden.push_back(item->getSelector() - CustomActionsUI::ID_ACTION);
        }
        assert(!lastItem || !dynamic_cast<FXMenuSeparator*>(lastItem));
        assert(overflow->shown() == !hidden.empty());
        std::vector<unsigned> expected;
        for (unsigned index : actions->model.toolbarItems())
            if (actions->model.items[index].kind != CustomAction::SEPARATOR) expected.push_back(index);
        visible.insert(visible.end(), hidden.begin(), hidden.end());
        assert(visible == expected);
        for (FXWindow* control : {static_cast<FXWindow*>(configure), static_cast<FXWindow*>(overflow)})
        {
            if (!control->shown()) continue;
            assert(control->getX() >= 0 && control->getX() + control->getWidth() <= bar->getWidth());
            assert(control->getY() >= 0 && control->getY() + control->getHeight() <= bar->getHeight());
            XWindowAttributes geometry;
            assert(XGetWindowAttributes(static_cast<Display*>(app.getDisplay()), control->id(), &geometry));
            assert(geometry.x == control->getX() && geometry.y == control->getY() &&
                   geometry.width == control->getWidth() && geometry.height == control->getHeight());
        }
        if (overflow->shown()) assert(overflow->getX() + overflow->getWidth() < configure->getX());
        assert(bar->getX() + bar->getWidth() <= bar->getParent()->getWidth());
    };
    auto resizeBar = [&](FXint width)
    {
        settle();
        window->resize(window->getWidth() + width - bar->getWidth(), 650);
        TestDeadline deadline(5000);
        do { settle(); } while (bar->getWidth() != width && !deadline.expired());
        if (bar->getWidth() != width)
            fprintf(stderr, "Requested toolbar width %d; actual %d, window %d, dock %d, x %d\n",
                    width, bar->getWidth(), window->getWidth(), bar->getParent()->getWidth(), bar->getX());
        assert(bar->getWidth() == width);
        check();
    };
    auto capture = [&](const FXString& name)
    {
        if (!getenv("SWORDFISH_TEST_CUSTOM_ACTIONS_SCREENSHOTS")) return;
        FXString park = "xdotool mousemove " + FXStringVal(app.getRootWindow()->getWidth() - 2) +
                        " " + FXStringVal(app.getRootWindow()->getHeight() - 2);
        assert(system(park.text()) == 0);
        captureWindow(window, name.text());
    };
    rebuild();
    for (unsigned style = 0; style < 3; ++style)
        for (FXint size : {16, 24, 32})
        {
            app.reg().writeUnsignedEntry("SETTINGS", "customtoolbarstyle", style);
            app.reg().writeIntEntry("SETTINGS", "customtoolbariconsize", size);
            rebuild();
            FXint required = bar->getPadLeft() + bar->getPadRight() + 2 * bar->getBorderWidth() +
                             configure->getDefaultWidth();
            for (FXWindow* child = bar->getFirst(); child; child = child->getNext())
                if (child != configure && child != overflow)
                    required += (child->getLayoutHints() & LAYOUT_FIX_WIDTH ? child->getWidth() :
                                 child->getDefaultWidth()) + bar->getHSpacing();
            resizeBar(160); assert(overflow->shown());
            resizeBar(required); assert(!overflow->shown());
            resizeBar(required - 1); assert(overflow->shown());
            resizeBar(required + 1); assert(!overflow->shown());
            resizeBar(520); assert(overflow->shown());
        }
    puts("PASS: all nine toolbar style/size combinations; exact fit threshold, shrinking/widening, pinned Configure, ordered overflow and separators");

    app.reg().writeUnsignedEntry("SETTINGS", "customtoolbarstyle", 0);
    app.reg().writeIntEntry("SETTINGS", "customtoolbariconsize", 32);
    rebuild();
    window->position(20, 20, 1000, 730);
    settle();
    const Theme themes[] = {
        Theme("Clearlooks", "", FXRGB(237, 236, 235), FXRGB(125, 125, 125), FXRGB(255, 255, 255),
              FXRGB(0, 0, 0), FXRGB(139, 175, 220), FXRGB(255, 255, 255), FXRGB(255, 255, 255),
              FXRGB(0, 0, 0), FXRGB(238, 238, 238), FXRGB(121, 153, 192), FXRGB(255, 0, 0),
              FXRGB(149, 178, 215)),
        Theme("Dark", "", FXRGB(52, 52, 52), FXRGB(105, 105, 105), FXRGB(36, 36, 36),
              FXRGB(215, 215, 215), FXRGB(49, 86, 124), FXRGB(255, 255, 255), FXRGB(36, 36, 36),
              FXRGB(215, 215, 215), FXRGB(69, 69, 69), FXRGB(49, 86, 124), FXRGB(255, 0, 0),
              FXRGB(72, 72, 72))
    };
    FXMenuCommand* selected = dynamic_cast<FXMenuCommand*>(overflow->getMenu()->getLast());
    assert(selected && selected->getText() == "Selected file only");
    FilePanel* left = window->getLeftPanel();
    left->setDirectory(fixture); left->getList()->scan(true); left->setActive();
    for (unsigned color = 0; color < 2; ++color)
    {
        themes[color].writeActive(app.reg());
        window->applyTheme(themes[color]);
        for (unsigned narrow = 0; narrow < 2; ++narrow)
        {
            window->position(20, 20, narrow ? 620 : 1000, narrow ? 600 : 730);
            for (unsigned state = 0; state < 2; ++state)
            {
                selectScriptInputs(left, state ? std::vector<FXString>{"one 'quoted'.txt"} : std::vector<FXString>{});
                selected->getTarget()->handle(selected, FXSEL(SEL_UPDATE, selected->getSelector()), NULL);
                assert(selected->isEnabled() == (state != 0));
                FXString name = FXString(color ? "dark" : "light") +
                                (narrow ? "-narrow-" : "-default-") + (state ? "selected" : "background");
                settle(); check();
                capture(name);
                if (narrow)
                {
                    mouseClick(overflow, 1); settle();
                    assert(overflow->getMenu()->shown());
                    FXPopup* popup = overflow->getMenu();
                    FXint row = popup->getBorderWidth();
                    for (FXWindow* item = popup->getFirst(); item; item = item->getNext())
                    {
                        if (!item->shown()) continue;
                        XWindowAttributes geometry;
                        assert(XGetWindowAttributes(static_cast<Display*>(app.getDisplay()), item->id(), &geometry));
                        assert(geometry.map_state == IsViewable);
                        assert(item->getY() == row && geometry.y == row);
                        row += item->getHeight();
                    }
                    if (row + popup->getBorderWidth() != popup->getHeight())
                        fprintf(stderr, "Overflow rows end at %d; popup height %d, default height %d\n",
                                row, popup->getHeight(), popup->getDefaultHeight());
                    assert(row + popup->getBorderWidth() == popup->getHeight());
                    captureWindow(app.getRootWindow(), (name + "-popup").text());
                    overflow->handle(NULL, FXSEL(SEL_COMMAND, FXMenuButton::ID_UNPOST), NULL);
                }
            }
        }
        window->position(20, 20, 620, 600); settle(); check();
        for (unsigned placement = 0; placement < 4; ++placement)
        {
            mouseClick(overflow, 1); settle();
            FXPopup* parent = overflow->getMenu();
            FXMenuCascade* group = NULL;
            for (FXWindow* item = parent->getFirst(); item; item = item->getNext())
                if (FXMenuCascade* cascade = dynamic_cast<FXMenuCascade*>(item)) group = cascade;
            assert(group && parent->shown());
            FXPopup* child = group->getMenu();
            const FXint right = app.getRootWindow()->getWidth();
            FXint x = placement == 0 ? 0 : right - parent->getWidth();
            if (placement >= 2) x -= child->getDefaultWidth() - (placement == 3 ? 1 : 0);
            parent->move(x, parent->getY());
            mouseHover(group);
            assert(child->shown());
            const bool opensLeft = placement == 1 || placement == 3;
            printf("Cascade placement %u: parent [%d,%d], child [%d,%d]\n", placement,
                   parent->getX(), parent->getX() + parent->getWidth(),
                   child->getX(), child->getX() + child->getWidth());
            if (opensLeft) assert(child->getX() + child->getWidth() <= parent->getX());
            else assert(child->getX() >= parent->getX() + parent->getWidth() - parent->getBorderWidth());
            assert(child->getX() >= 0 && child->getX() + child->getWidth() <= right);
            if (placement < 2)
            {
                FXMenuCascade* nested = dynamic_cast<FXMenuCascade*>(child->getFirst());
                assert(nested);
                mouseHover(nested);
                FXPopup* grandchild = nested->getMenu();
                assert(grandchild->shown());
                if (opensLeft) assert(grandchild->getX() + grandchild->getWidth() <= child->getX());
                else assert(grandchild->getX() >= child->getX() + child->getWidth() - child->getBorderWidth());
                assert(grandchild->getX() >= 0 && grandchild->getX() + grandchild->getWidth() <= right);
                captureWindow(app.getRootWindow(), (FXString(color ? "dark" : "light") +
                              (opensLeft ? "-edge-right-nested" : "-edge-left-nested")).text());
            }
            overflow->handle(NULL, FXSEL(SEL_COMMAND, FXMenuButton::ID_UNPOST), NULL);
            assert(!parent->shown() && !child->shown());
        }
        puts("PASS: nested overflow menus open outward at both screen edges and flip one pixel beyond the exact-fit boundary");
        app.reg().writeUnsignedEntry("SETTINGS", "customtoolbarstyle", 1);
        rebuild();
        window->position(20, 20, 1240, 730); settle(); check();
        assert(!overflow->shown());
        capture(color ? "dark-no-overflow" : "light-no-overflow");
        app.reg().writeUnsignedEntry("SETTINGS", "customtoolbarstyle", 0);
        rebuild();
        selected = dynamic_cast<FXMenuCommand*>(overflow->getMenu()->getLast());
    }
    window->position(20, 20, 620, 600); settle(); check();
    window->getRightPanel()->setDirectory(fixture + "/other");
    window->getRightPanel()->getList()->scan(true);
    for (FilePanel* panel : {left, window->getRightPanel()})
    {
        panel->setActive(); panel->getList()->killSelection(); panel->getList()->setFocus();
        const FXString expected = panel->getDirectory();
        assert(unlink((fixture + "/overflow-result").text()) == 0 || errno == ENOENT);
        mouseClick(overflow, 1); settle();
        FXMenuCascade* group = NULL;
        for (FXWindow* item = overflow->getMenu()->getFirst(); item; item = item->getNext())
            if (FXMenuCascade* cascade = dynamic_cast<FXMenuCascade*>(item)) group = cascade;
        assert(group && group->shown());
        mouseHover(group);
        FXMenuCascade* nested = dynamic_cast<FXMenuCascade*>(group->getMenu()->getFirst());
        assert(nested); mouseHover(nested);
        FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(nested->getMenu()->getFirst());
        assert(command && command->shown()); mouseClick(command, 1);
        const bool ran = waitFor(app, [&]() { return read(fixture + "/overflow-result") == expected.text(); });
        if (!ran)
            fprintf(stderr, "Overflow command expected pane '%s', observed '%s'; correct pane active: %d\n",
                    expected.text(), read(fixture + "/overflow-result").c_str(), window->getCurrentPanel() == panel);
        assert(ran);
    }
    DismissDialog cancelEditor(app, "Custom Actions", "Cancel");
    app.addTimeout(&cancelEditor, 1, 800);
    mouseClick(configure, 1); settle();
    assert(!app.hasTimeout(&cancelEditor, 1));
    assert(!dialog(app, "Custom Actions"));
    puts("PASS: real overflow popup, disabled/selected states, nested action clicks in both active panes, and Configure opens the editor");
    actions->model.items = saved;
    app.reg().writeUnsignedEntry("SETTINGS", "customtoolbarstyle", originalStyle);
    app.reg().writeIntEntry("SETTINGS", "customtoolbariconsize", originalSize);
    originalTheme.writeActive(app.reg()); window->applyTheme(originalTheme);
    rebuild();
    window->position(originalX, originalY, originalWidth, originalHeight);
    left->setDirectory(originalLeft); left->getList()->killSelection();
    window->getRightPanel()->setDirectory(originalRight);
    originalActive->setActive();
    assert(unlink((fixture + "/overflow-result").text()) == 0);
}

static void checkAppearanceConditions(XFileExplorer* window, const FXString& fixture)
{
    CustomActionsUI* actions = window->getCustomActions();
    assert(actions && actions->model.items.size() == 6);
    const std::vector<CustomAction> saved = actions->model.items;
    assert(xf_mkpath((fixture + "/appearance-folder").text(), 0700) == 0);
    FXButton* toolbarAction = NULL;
    FXMenuButton* toolbarFolder = NULL;
    FXPopup* mainMenu = NULL;
    for (FXToolBar* bar : widgets<FXToolBar>(window))
    {
        for (FXButton* button : widgets<FXButton>(bar))
            if (button->getTipText() == "Background") toolbarAction = button;
        for (FXMenuButton* button : widgets<FXMenuButton>(bar))
            if (button->getTipText() == "Utilities") toolbarFolder = button;
    }
    for (FXMenuTitle* title : widgets<FXMenuTitle>(window))
        if (title->getText() == "Custom Actions") mainMenu = title->getMenu();
    assert(toolbarAction && toolbarFolder && mainMenu);
    auto entry = [](FXPopup* menu, const FXString& name) -> FXMenuCaption*
    {
        for (FXWindow* child = menu->getFirst(); child; child = child->getNext())
            if (FXMenuCaption* caption = dynamic_cast<FXMenuCaption*>(child))
                if (caption->getText() == name) return caption;
        return NULL;
    };
    FXMenuCaption* menuAction = entry(mainMenu, "Background");
    FXMenuCaption* menuFolder = entry(mainMenu, "Utilities");
    assert(menuAction && menuFolder);
    struct Selection
    {
        std::vector<FXString> names;
        bool hasFiles, hasFolders, patternsMatch;
    };
    const Selection selections[] = {
        {{}, false, false, true},
        {{"one 'quoted'.txt"}, true, false, true},
        {{"one 'quoted'.txt", "two $HOME.txt"}, true, false, true},
        {{"other"}, false, true, true},
        {{"other", "appearance-folder"}, false, true, true},
        {{"one 'quoted'.txt", "other"}, true, true, true},
        {{"large.png"}, true, false, false},
        {{"one 'quoted'.txt", "large.png"}, true, false, false}
    };
    for (FilePanel* panel : {window->getLeftPanel(), window->getRightPanel()})
    {
        panel->setDirectory(fixture);
        panel->getList()->scan(true);
        panel->setActive();
        for (unsigned flags = 0; flags < 32; ++flags)
        {
            for (unsigned index : {2u, 4u})
            {
                CustomAction& action = actions->model.items[index];
                action.files = flags & 1;
                action.folders = flags & 2;
                action.single = flags & 4;
                action.multiple = flags & 8;
                action.background = flags & 16;
                action.patterns = "*.txt";
            }
            const CustomAction& action = actions->model.items[4];
            for (const Selection& selection : selections)
            {
                selectScriptInputs(panel, selection.names);
                assert(actions->context().paths.size() == selection.names.size());
                const bool expected = selection.names.empty() ? action.background :
                    (selection.names.size() == 1 ? action.single : action.multiple) &&
                    (!selection.hasFiles || action.files) && (!selection.hasFolders || action.folders) &&
                    selection.patternsMatch;
                for (FXWindow* widget : {static_cast<FXWindow*>(toolbarAction),
                                        static_cast<FXWindow*>(toolbarFolder),
                                        static_cast<FXWindow*>(menuAction),
                                        static_cast<FXWindow*>(menuFolder)})
                {
                    widget->getTarget()->handle(widget, FXSEL(SEL_UPDATE, widget->getSelector()), NULL);
                    assert(widget->shown() && widget->isEnabled() == expected);
                }
                FXMenuPane context(window);
                CustomActionMenu* presentation = actions->appendContextMenu(&context, panel);
                FXMenuCascade* cascade = dynamic_cast<FXMenuCascade*>(context.getLast());
                assert(cascade);
                assert((entry(cascade->getMenu(), "Background") != NULL) == expected);
                assert((entry(cascade->getMenu(), "Utilities") != NULL) == expected);
                assert(entry(cascade->getMenu(), "Edit Custom Actions..."));
                delete presentation;
            }
        }
        panel->getList()->killSelection();
    }
    if (getenv("SWORDFISH_TEST_CUSTOM_ACTIONS_SCREENSHOTS"))
    {
        FXApp& app = *window->getApp();
        const Theme original = Theme::current(&app);
        const FXint oldX = window->getX(), oldY = window->getY();
        const FXint oldWidth = window->getWidth(), oldHeight = window->getHeight();
        const FXString oldLabel = toolbarAction->getText();
        toolbarAction->setText("Folder-only action with a long descriptive name");
        for (unsigned index : {2u, 4u})
        {
            CustomAction& action = actions->model.items[index];
            action.files = false;
            action.folders = true;
            action.single = true;
            action.multiple = false;
            action.background = false;
        }
        const Theme themes[] = {
            Theme("Clearlooks", "", FXRGB(237, 236, 235), FXRGB(125, 125, 125), FXRGB(255, 255, 255),
                  FXRGB(0, 0, 0), FXRGB(139, 175, 220), FXRGB(255, 255, 255), FXRGB(255, 255, 255),
                  FXRGB(0, 0, 0), FXRGB(238, 238, 238), FXRGB(121, 153, 192), FXRGB(255, 0, 0),
                  FXRGB(149, 178, 215)),
            Theme("Dark", "", FXRGB(52, 52, 52), FXRGB(105, 105, 105), FXRGB(36, 36, 36),
                  FXRGB(215, 215, 215), FXRGB(49, 86, 124), FXRGB(255, 255, 255), FXRGB(36, 36, 36),
                  FXRGB(215, 215, 215), FXRGB(69, 69, 69), FXRGB(49, 86, 124), FXRGB(255, 0, 0),
                  FXRGB(72, 72, 72))
        };
        FilePanel* panel = window->getLeftPanel();
        panel->setActive();
        const char* states[] = {"no-selection", "single-file", "single-folder", "multiple-folders"};
        const unsigned selectionIndexes[] = {0, 1, 3, 4};
        for (unsigned color = 0; color < 2; ++color)
        {
            themes[color].writeActive(app.reg());
            window->applyTheme(themes[color]);
            for (unsigned narrow = 0; narrow < 2; ++narrow)
            {
                window->position(20, 20, narrow ? 620 : 1000, narrow ? 600 : 730);
                for (unsigned state = 0; state < 4; ++state)
                {
                    selectScriptInputs(panel, selections[selectionIndexes[state]].names);
                    for (FXWindow* widget : {static_cast<FXWindow*>(toolbarAction),
                                            static_cast<FXWindow*>(toolbarFolder)})
                        widget->getTarget()->handle(widget, FXSEL(SEL_UPDATE, widget->getSelector()), NULL);
                    FXString name = FXString(color ? "dark" : "light") +
                                    (narrow ? "-narrow-" : "-default-") + states[state];
                    captureWindow(window, name.text());
                    for (FXWindow* pane : {static_cast<FXWindow*>(window->getLeftPanel()),
                                           static_cast<FXWindow*>(window->getRightPanel())})
                    {
                        XWindowAttributes geometry;
                        assert(XGetWindowAttributes(static_cast<Display*>(app.getDisplay()), pane->id(), &geometry));
                        if (geometry.x != pane->getX() || geometry.y != pane->getY() ||
                            geometry.width != pane->getWidth() || geometry.height != pane->getHeight())
                            fprintf(stderr, "%s: pane geometry differs: X11=%d,%d %dx%d FOX=%d,%d %dx%d\n",
                                    name.text(), geometry.x, geometry.y, geometry.width, geometry.height,
                                    pane->getX(), pane->getY(), pane->getWidth(), pane->getHeight());
                        assert(geometry.x == pane->getX() && geometry.y == pane->getY() &&
                               geometry.width == pane->getWidth() && geometry.height == pane->getHeight());
                        assert(pane->getX() >= 0 && pane->getY() >= 0 &&
                               pane->getX() + pane->getWidth() <= pane->getParent()->getWidth() &&
                               pane->getY() + pane->getHeight() <= pane->getParent()->getHeight());
                    }
                }
            }
        }
        toolbarAction->setText(oldLabel);
        original.writeActive(app.reg());
        window->applyTheme(original);
        window->position(oldX, oldY, oldWidth, oldHeight);
        panel->getList()->killSelection();
    }
    actions->model.items = saved;
    puts("PASS: all 32 appearance-condition combinations across eight selections in both panes; toolbar/main-menu enablement, nested groups and filtered context menus");
}

static void checkViewCustomToolbar(FXApp& app, XFileExplorer* window)
{
    FXToolBar* custom = NULL;
    for (FXToolBar* bar : widgets<FXToolBar>(window))
        for (FXMenuButton* button : widgets<FXMenuButton>(bar))
            if (button->getText().find("Utilities") == 0) custom = bar;
    FXPopup* viewMenu = NULL;
    FXPopup* toolsMenu = NULL;
    for (FXMenuTitle* title : widgets<FXMenuTitle>(window))
    {
        if (title->getText() == "View") viewMenu = title->getMenu();
        if (title->getText() == "Tools") toolsMenu = title->getMenu();
    }
    assert(custom && viewMenu && toolsMenu);
    FXMenuCheck* viewCheck = NULL;
    for (FXWindow* child = viewMenu->getFirst(); child; child = child->getNext())
        if (FXMenuCheck* check = dynamic_cast<FXMenuCheck*>(child))
            if (check->getText() == "Custom Toolbar") viewCheck = check;
    for (FXWindow* child = toolsMenu->getFirst(); child; child = child->getNext())
        if (FXMenuCheck* check = dynamic_cast<FXMenuCheck*>(child))
            assert(check->getText().find("Custom Toolbar") < 0);
    assert(viewCheck && viewCheck->getTarget() == window->getCustomActions());
    assert(custom->shown());
    for (int pass = 0; pass < 2; ++pass)
    {
        viewCheck->getTarget()->handle(viewCheck, FXSEL(SEL_UPDATE, viewCheck->getSelector()), NULL);
        assert(viewCheck->getCheck() == custom->shown());
        FXbool wasShown = custom->shown();
        viewCheck->getTarget()->handle(viewCheck, FXSEL(SEL_COMMAND, viewCheck->getSelector()), NULL);
        pump(app, 50);
        assert(custom->shown() == !wasShown);
    }
    assert(custom->shown());
    Theme original = Theme::current(&app);
    Theme themes[] = {
        Theme("Light", "", FXRGB(238,238,238), FXRGB(100,100,100), FXRGB(255,255,255),
              FXRGB(20,20,20), FXRGB(45,90,140), FXRGB(255,255,255), FXRGB(250,250,250),
              FXRGB(20,20,20), FXRGB(230,235,240)),
        Theme("Dark", "", FXRGB(35,42,52), FXRGB(90,100,110), FXRGB(24,30,40),
              FXRGB(230,235,240), FXRGB(55,95,140), FXRGB(255,255,255), FXRGB(24,30,40),
              FXRGB(230,235,240), FXRGB(35,43,55))
    };
    // A live theme switch must recolour menu check boxes and radio discs, or their marks vanish
    for (const Theme& theme : {themes[1], themes[0]})
    {
        window->applyTheme(theme);
        FXint marks = 0;
        for (FXWindow* child = viewMenu->getFirst(); child; child = child->getNext())
        {
            // Unchecked boxes and rings are drawn with only the shadow colour as an outline
            if (FXMenuCheck* check = dynamic_cast<FXMenuCheck*>(child))
                assert(themeContrast(check->getShadowColor(), check->getBoxColor()) >= 3.0);
            if (FXMenuRadio* radio = dynamic_cast<FXMenuRadio*>(child))
                assert(themeContrast(radio->getShadowColor(), radio->getRadioColor()) >= 3.0);
            if (FXMenuCheck* check = dynamic_cast<FXMenuCheck*>(child))
                assert(++marks && check->getBoxColor() == check->getBackColor() &&
                       themeContrast(check->getTextColor(), check->getBoxColor()) >= 4.5);
            if (FXMenuRadio* radio = dynamic_cast<FXMenuRadio*>(child))
                assert(++marks && radio->getRadioColor() == radio->getBackColor() &&
                       themeContrast(radio->getTextColor(), radio->getRadioColor()) >= 4.5);
        }
        assert(marks >= 5);
    }
    window->applyTheme(original);
    if (getenv("SWORDFISH_TEST_CUSTOM_ACTIONS_SCREENSHOTS"))
    {
        FXMenuTitle* viewTitle = NULL;
        for (FXMenuTitle* title : widgets<FXMenuTitle>(window))
            if (title->getMenu() == viewMenu) viewTitle = title;
        const FXint x0 = window->getX(), y0 = window->getY(), w0 = window->getWidth(), h0 = window->getHeight();
        for (unsigned color = 0; color < 2; ++color)
        {
            window->applyTheme(themes[color]);
            for (FXint width : {1240, 800})
            {
                window->position(0, 0, width, width == 1240 ? 730 : 600);
                // The narrow shots show Custom Toolbar unchecked
                if (width == 800) viewCheck->getTarget()->handle(viewCheck, FXSEL(SEL_COMMAND, viewCheck->getSelector()), NULL);
                pump(app, 300);
                FXint x, y;
                viewTitle->translateCoordinatesTo(x, y, app.getRootWindow(), 0, viewTitle->getHeight());
                viewMenu->popup(NULL, x, y);
                pump(app, 200);
                FXString name = FXString(color ? "view-menu-dark-" : "view-menu-light-") + FXStringVal(width);
                captureWindow(app.getRootWindow(), name.text());
                viewMenu->popdown();
                if (width == 800) viewCheck->getTarget()->handle(viewCheck, FXSEL(SEL_COMMAND, viewCheck->getSelector()), NULL);
            }
        }
        window->applyTheme(original);
        window->position(x0, y0, w0, h0);
        pump(app, 300);
        assert(custom->shown());
    }
    puts("PASS: View > Custom Toolbar reflects and toggles the custom toolbar; Tools no longer has the toggle; "
         "menu check and radio marks stay visible after a live theme switch");
}

static void checkFileOperationHistory(FXApp& app, XFileExplorer* window, const FXString& fixture)
{
    auto captureEditMenuStates = [&](const char* state)
    {
        const char* screenshotDirectory = getenv("SWORDFISH_TEST_UNDO_REDO_SCREENSHOTS");
        if (!screenshotDirectory) return;
        FXMenuTitle* editTitle = NULL;
        for (FXMenuTitle* title : widgets<FXMenuTitle>(window))
            if (title->getText().contains("Edit")) editTitle = title;
        assert(editTitle);
        const FXint oldX = window->getX(), oldY = window->getY();
        const FXint oldWidth = window->getWidth(), oldHeight = window->getHeight();
        const Theme original = Theme::current(&app);
        const Theme themes[] = {
            Theme("Light", "", FXRGB(238,238,238), FXRGB(100,100,100), FXRGB(255,255,255),
                  FXRGB(20,20,20), FXRGB(45,90,140), FXRGB(255,255,255), FXRGB(250,250,250),
                  FXRGB(20,20,20), FXRGB(230,235,240)),
            Theme("Dark", "", FXRGB(35,42,52), FXRGB(90,100,110), FXRGB(24,30,40),
                  FXRGB(230,235,240), FXRGB(55,95,140), FXRGB(255,255,255), FXRGB(24,30,40),
                  FXRGB(230,235,240), FXRGB(35,43,55))
        };
        auto capture = [&](const FXString& name)
        {
            FXint x, y;
            editTitle->translateCoordinatesTo(x, y, app.getRootWindow(), 0, editTitle->getHeight());
            editTitle->getMenu()->popup(NULL, x, y);
            pump(app, 100);
            captureWindow(app.getRootWindow(), name.text(), screenshotDirectory);
            editTitle->getMenu()->popdown();
        };
        for (unsigned color = 0; color < 2; ++color)
        {
            window->applyTheme(themes[color]);
            for (FXint width : {1240, 800})
            {
                window->position(0, 0, width, width == 1240 ? 730 : 600);
                pump(app, 100);
                FXString name = FXString("undo-redo-") + state + (color ? "-dark-" : "-light-") +
                                FXStringVal(width) + "-";
                capture(name + "menu");
            }
        }
        window->applyTheme(original);
        window->position(oldX, oldY, oldWidth, oldHeight);
        pump(app, 100);
    };

    const FXString original = fixture + "/undo-rename.txt";
    const FXString renamed = fixture + "/redo-rename.txt";
    {
        std::ofstream file(original.text());
        file << "rename history";
        assert(file);
    }
    File rename(window, "Rename regression", RENAME, 1);
    rename.create();
    assert(rename.rename(original, renamed) == true);
    assert(access(original.text(), F_OK) != 0 && access(renamed.text(), F_OK) == 0);
    assert(window->onCmdUndoFileOperation(NULL, 0, NULL) == 1);
    assert(access(original.text(), F_OK) == 0 && access(renamed.text(), F_OK) != 0);
    captureEditMenuStates("redo-ready");
    assert(window->onCmdRedoFileOperation(NULL, 0, NULL) == 1);
    assert(access(original.text(), F_OK) != 0 && access(renamed.text(), F_OK) == 0);

    const FXString batchFirst = fixture + "/undo-batch-first.txt";
    const FXString batchSecond = fixture + "/undo-batch-second.txt";
    const FXString batchFirstRenamed = fixture + "/redo-batch-first.txt";
    const FXString batchSecondRenamed = fixture + "/redo-batch-second.txt";
    {
        std::ofstream first(batchFirst.text()), second(batchSecond.text());
        first << "first"; second << "second";
        assert(first && second);
    }
    window->beginFileOperationBatch("Rename");
    assert(rename.rename(batchFirst, batchFirstRenamed) == true);
    assert(rename.rename(batchSecond, batchSecondRenamed) == true);
    window->endFileOperationBatch();
    assert(window->onCmdUndoFileOperation(NULL, 0, NULL) == 1);
    assert(access(batchFirst.text(), F_OK) == 0 && access(batchSecond.text(), F_OK) == 0);
    assert(access(batchFirstRenamed.text(), F_OK) != 0 && access(batchSecondRenamed.text(), F_OK) != 0);
    assert(window->onCmdRedoFileOperation(NULL, 0, NULL) == 1);
    assert(access(batchFirst.text(), F_OK) != 0 && access(batchSecond.text(), F_OK) != 0);
    assert(access(batchFirstRenamed.text(), F_OK) == 0 && access(batchSecondRenamed.text(), F_OK) == 0);

    const FXString source = fixture + "/undo-move.txt";
    const FXString targetDirectory = fixture + "/other";
    const FXString target = targetDirectory + "/undo-move.txt";
    assert(access(targetDirectory.text(), F_OK) == 0);
    {
        std::ofstream file(source.text());
        file << "worker move history";
        assert(file);
    }
    std::vector<TransferItem> items(1, TransferItem(source, targetDirectory));
    assert(xf_startTransfer(window, MOVE, items));
    assert(waitFor(app, [&]() { return access(source.text(), F_OK) != 0 && access(target.text(), F_OK) == 0; }));
    FXPopup* editMenu = NULL;
    for (FXMenuTitle* title : widgets<FXMenuTitle>(window))
        if (title->getText().contains("Edit")) editMenu = title->getMenu();
    assert(editMenu);
    auto menuCommand = [&](FXuint id)
    {
        for (FXWindow* child = editMenu->getFirst(); child; child = child->getNext())
            if (FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(child))
                if (FXSELID(command->getSelector()) == id) return command;
        return static_cast<FXMenuCommand*>(NULL);
    };
    auto moveUndoEnabled = [&]()
    {
        window->onUpdUndoRedoFileOperation(NULL, FXSEL(SEL_UPDATE, XFileExplorer::ID_FILE_UNDO), NULL);
        FXMenuCommand* undo = menuCommand(XFileExplorer::ID_FILE_UNDO);
        return undo && undo->isEnabled() && undo->getText().contains("Move");
    };
    assert(waitFor(app, moveUndoEnabled));
    assert(window->onCmdUndoFileOperation(NULL, 0, NULL) == 1);
    assert(access(source.text(), F_OK) == 0 && access(target.text(), F_OK) != 0);
    window->onUpdUndoRedoFileOperation(NULL, FXSEL(SEL_UPDATE, XFileExplorer::ID_FILE_UNDO), NULL);
    FXMenuCommand* undo = menuCommand(XFileExplorer::ID_FILE_UNDO);
    FXMenuCommand* redo = menuCommand(XFileExplorer::ID_FILE_REDO);
    assert(undo && undo->isEnabled() && undo->getText().contains("Rename"));
    assert(redo && redo->isEnabled() && redo->getText().contains("Move"));
    captureEditMenuStates("undo-ready");

    {
        std::ofstream conflict(target.text());
        conflict << "unrelated";
        assert(conflict);
    }
    CaptureAndDismissDialog dismiss(app, "Undo/Redo conflict", "OK", "undo-redo-conflict");
    app.addTimeout(&dismiss, 1, 50);
    assert(window->onCmdRedoFileOperation(NULL, 0, NULL) == 1);
    assert(access(source.text(), F_OK) == 0 && access(target.text(), F_OK) == 0);
    assert(unlink(target.text()) == 0);
    assert(window->onCmdRedoFileOperation(NULL, 0, NULL) == 1);
    assert(access(source.text(), F_OK) != 0 && access(target.text(), F_OK) == 0);
    window->recordFileMoves(std::vector<FileMoveRecord>(), true);
    CaptureAndDismissDialog blocked(app, "Not undoable", "OK", "undo-redo-overwrite-barrier");
    app.addTimeout(&blocked, 1, 50);
    assert(window->onCmdUndoFileOperation(NULL, 0, NULL) == 1);
    assert(access(source.text(), F_OK) != 0 && access(target.text(), F_OK) == 0);
    captureEditMenuStates("blocked");
    if (getenv("SWORDFISH_TEST_UNDO_REDO_SCREENSHOTS"))
    {
        const FXString longSource = fixture + "/long-label-source.txt";
        const FXString longTarget = fixture + "/long-label-target.txt";
        {
            std::ofstream file(longSource.text());
            file << "long label";
            assert(file);
        }
        window->beginFileOperationBatch("Rename with a deliberately long operation description");
        assert(rename.rename(longSource, longTarget) == true);
        window->endFileOperationBatch();
        captureEditMenuStates("long-label");
        assert(unlink(longTarget.text()) == 0);
    }
    assert(unlink(renamed.text()) == 0 && unlink(batchFirstRenamed.text()) == 0 &&
           unlink(batchSecondRenamed.text()) == 0 && unlink(target.text()) == 0);
    puts("PASS: file-operation undo/redo groups renames, tracks worker moves, and blocks conflicts and overwrite barriers");
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, NULL, _IOLBF, 0);
    assert(argc == 4);
    FXString fixture = FXPath::absolute(argv[1]);
    FXString prefix = FXPath::absolute(argv[2]), iconpath = FXPath::absolute(argv[3]);
    FXApp app("xfe", "SwordFish");
    app.init(argc, argv);
    homedir = FXSystem::getHomeDirectory(); xdgconfighome = homedir + "/config"; xdgdatahome = homedir + "/data";
    execpath = prefix + "/bin/swordfish";
    app.reg().writeStringEntry("SETTINGS", "iconpath", iconpath.text());
    app.reg().writeStringEntry("KEYBINDINGS", "deselect_all", "Ctrl-Z");
    app.reg().writeStringEntry("KEYBINDINGS", "synchronize_panels", "Ctrl-Y");
    app.reg().writeStringEntry("KEYBINDINGS", "go_to_trash", "Alt-G");
    app.reg().writeStringEntry("KEYBINDINGS", "undo", "Ctrl-Z");
    app.reg().writeStringEntry("KEYBINDINGS", "redo", "Ctrl-Y");
    app.reg().writeUnsignedEntry("OPTIONS", "folder_size_mode", 0);
    app.reg().writeUnsignedEntry("OPTIONS", "root_warn", false);
    app.reg().writeUnsignedEntry("OPTIONS", "mount_warn", false);
    app.reg().writeStringEntry("OPTIONS", "generaltoolbar_items",
        (FXString("XFileExplorer_") + FXStringVal((FXuint)XFileExplorer::ID_DIR_BACK_HIST) + "," +
         FXString("XFileExplorer_") + FXStringVal((FXuint)XFileExplorer::ID_DIR_BACK)).text());
    app.reg().writeUnsignedEntry("OPTIONS", "toolbar_icon_size", 32);
    app.reg().writeUnsignedEntry("OPTIONS", "generaltoolbar_items_icon_size", 32);
    app.reg().writeUnsignedEntry("OPTIONS", "generaltoolbar_items_display_mode", 2);
    app.reg().writeUnsignedEntry("CUSTOM ACTIONS UI", "icon_size", 32);
    app.reg().writeUnsignedEntry("CUSTOM ACTIONS UI", "display_mode", 2);
    CustomActions model;
    model.items.push_back(node("utilities", "Utilities", CustomAction::FOLDER));
    model.items.push_back(node("nested", "Nested", CustomAction::FOLDER, "utilities"));
    model.items.push_back(node("record", "Record", CustomAction::ACTION, "nested"));
    {
        std::vector<FXColor> pixels(2048 * 1024, FXRGB(220, 80, 20));
        FXPNGIcon large(&app);
        large.setData(pixels.data(), IMAGE_KEEP, 2048, 1024);
        FXFileStream stream;
        assert(stream.open(fixture + "/large.png", FXStreamSave));
        assert(large.savePixels(stream));
        stream.close();
        model.items[0].icon = fixture + "/large.png";
        model.items[2].icon = "theme:swordfish-fixture-application";
    }
    FXString host = fixture + "/host-data", extraHost = fixture + "/host-extra", bundle = fixture + "/bundle-data";
    assert(xf_mkpath((host + "/icons/Fixture/48x48/apps").text(), 0700) == 0);
    assert(xf_mkpath((host + "/icons/Fixture/16x16/apps").text(), 0700) == 0);
    assert(xf_mkpath((host + "/icons/Fixture/scalable/apps").text(), 0700) == 0);
    assert(xf_mkpath((host + "/icons/Fixture/32x32/apps").text(), 0700) == 0);
    assert(xf_mkpath((host + "/icons/Fixture/16x16@2/apps").text(), 0700) == 0);
    assert(xf_mkpath((host + "/icons/Fixture/24x24/threshold").text(), 0700) == 0);
    assert(xf_mkpath((host + "/icons/ScaledOnly/16x16@2/apps").text(), 0700) == 0);
    assert(xf_mkpath((host + "/icons/FixtureParent/48x48/apps").text(), 0700) == 0);
    assert(xf_mkpath((host + "/icons/FixtureOther/48x48/apps").text(), 0700) == 0);
    assert(xf_mkpath((host + "/icons/hicolor/48x48/apps").text(), 0700) == 0);
    assert(xf_mkpath((extraHost + "/icons/Fixture/48x48/apps").text(), 0700) == 0);
    assert(xf_mkpath((host + "/pixmaps").text(), 0700) == 0);
    assert(xf_mkpath((bundle + "/icons/Fixture/48x48/apps").text(), 0700) == 0);
    assert(xf_mkpath((host + "/applications").text(), 0700) == 0);
    {
        std::ofstream desktop((host + "/applications/swordfish-fixture.desktop").text());
        desktop << "[Desktop Entry]\nType=Application\nName=Fixture printf\nExec=/usr/bin/printf %F\n"
                   "Icon=swordfish-fixture-application\n";
    }
    for (const char* theme : {"Fixture", "FixtureParent", "FixtureOther", "hicolor"})
    {
        std::ofstream index((host + "/icons/" + theme + "/index.theme").text());
        index << "[Icon Theme]\nName=" << theme
              << "\nDirectories=48x48/apps,16x16/apps,scalable/apps,32x32/apps,16x16@2/apps,24x24/threshold\n";
        if (FXString(theme) == "Fixture") { index << "Inherits=MissingParent,FixtureParent,FixtureOther\n"; }
        index << "\n[48x48/apps]\nSize=48\nType=Fixed\n"
                 "\n[16x16/apps]\nSize=16\nType=Fixed\n"
                 "\n[scalable/apps]\nSize=48\nMinSize=16\nMaxSize=512\nType=Scalable\n";
    }
    {
        std::ofstream index((host + "/icons/ScaledOnly/index.theme").text());
        index << "[Icon Theme]\nName=Scaled only\nScaledDirectories=16x16@2/apps\n"
                 "\n[16x16@2/apps]\nSize=16\nScale=2\nType=Fixed\n";
    }
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/48x48/apps/swordfish-fixture-application.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/FixtureParent/48x48/apps/swordfish-fixture-application.png"));
    assert(FXFile::copy(fixture + "/large.png", extraHost + "/icons/Fixture/48x48/apps/swordfish-fixture-application.png"));
    assert(FXFile::copy(fixture + "/large.png", extraHost + "/icons/Fixture/48x48/apps/swordfish-fixture-split.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/16x16/apps/swordfish-fixture-split-size.png"));
    assert(FXFile::copy(fixture + "/large.png", extraHost + "/icons/Fixture/48x48/apps/swordfish-fixture-split-size.png"));
    assert(FXFile::copy(fixture + "/large.png", bundle + "/icons/Fixture/48x48/apps/swordfish-fixture-application.png"));
    assert(FXFile::copy(fixture + "/large.png", bundle + "/icons/Fixture/48x48/apps/swordfish-fixture-bundle-only.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/FixtureParent/48x48/apps/swordfish-fixture-inherited.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/FixtureOther/48x48/apps/swordfish-fixture-other.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/FixtureOther/48x48/apps/swordfish-fixture-third-parent.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/hicolor/48x48/apps/swordfish-fixture-fallback.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/16x16/apps/swordfish-fixture-choice.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/48x48/apps/swordfish-fixture-choice.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/16x16/apps/swordfish-fixture-fixed-svg.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/32x32/apps/swordfish-fixture-threshold.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/32x32/apps/swordfish-fixture-format-priority.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/16x16@2/apps/swordfish-fixture-scaled.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/24x24/threshold/swordfish-fixture-threshold-match.png"));
    assert(FXFile::copy(fixture + "/large.png",
                        host + "/icons/ScaledOnly/16x16@2/apps/swordfish-fixture-scaled-only.png"));
    for (int n = 0; n < 45; ++n)
    {
        FXString path = host + "/icons/Fixture/48x48/apps/swordfish-fixture-extra-" + FXStringVal(n) + ".png";
        assert(symlink((fixture + "/large.png").text(), path.text()) == 0);
    }
    assert(symlink("missing-file", (host + "/icons/Fixture/48x48/apps/swordfish-fixture-missing.png").text()) == 0);
    for (const char* directory : {"actions", "hardware", "misc"})
    {
        FXString folder = host + "/icons/Fixture/48x48/" + directory;
        assert(xf_mkpath(folder.text(), 0700) == 0);
        assert(FXFile::copy(fixture + "/large.png", folder + "/swordfish-fixture-" + directory + ".png"));
    }
    {
        std::ofstream index((host + "/icons/Fixture/index.theme").text(), std::ios::app);
        index << "\n[32x32/apps]\nSize=32\nType=Fixed\n"
                 "\n[16x16@2/apps]\nSize=16\nScale=2\nType=Fixed\n"
                 "\n[24x24/threshold]\nSize=24\nType=Threshold\nThreshold=2\n"
                 "\n[48x48/hardware]\nContext=Devices\n";
    }
    {
        std::ofstream index((bundle + "/icons/Fixture/index.theme").text());
        index << "[Icon Theme]\nName=Bundle decoy\nDirectories=48x48/apps\n";
        std::ofstream svg((fixture + "/wide.svg").text());
        svg << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"200\" height=\"100\">"
               "<rect width=\"200\" height=\"100\" fill=\"red\"/></svg>";
        std::ofstream xpm((fixture + "/small.xpm").text());
        xpm << "/* XPM */\nstatic char *icon[] = {\"2 1 1 1\", \"a c #ff0000\", \"aa\"};\n";
        std::ofstream invalid((fixture + "/not-image.png").text());
        invalid << "This is not a PNG image.\n";
        std::vector<FXColor> pixels(200 * 100, FXRGB(220, 80, 20));
        FXJPGIcon jpeg(&app); jpeg.setData(pixels.data(), IMAGE_KEEP, 200, 100);
        FXFileStream stream; assert(stream.open(fixture + "/wide.jpg", FXStreamSave));
        assert(jpeg.savePixels(stream)); stream.close();
    }
    assert(FXFile::copy(fixture + "/wide.svg", host + "/icons/Fixture/scalable/apps/swordfish-fixture-choice.svg"));
    assert(FXFile::copy(fixture + "/wide.svg", host + "/icons/Fixture/scalable/apps/swordfish-fixture-svg.svg"));
    assert(FXFile::copy(fixture + "/wide.svg", host + "/icons/Fixture/48x48/apps/swordfish-fixture-fixed-svg.svg"));
    assert(FXFile::copy(fixture + "/wide.svg", host + "/icons/Fixture/32x32/apps/swordfish-fixture-format-priority.svg"));
    assert(FXFile::copy(fixture + "/wide.svg", host + "/icons/Fixture/scalable/apps/swordfish-fixture-scalable.svg"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/48x48/apps/folder.png"));
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/48x48/apps/document-close.png"));
    for (const char* name : {"application-x-bittorrent", "color-picker", "document-open-folder",
                             "drive-removable-media", "edit-move", "edit-select-invert",
                             "format-text-lowercase", "format-text-uppercase", "inode-chardevice", "inode-fifo",
                             "inode-socket", "text-x-generic", "window-close"})
        assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/48x48/apps/" + name + ".png"));
    assert(FXFile::copy(fixture + "/small.xpm", host + "/pixmaps/swordfish-fixture-pixmap.xpm"));
    setenv("SWORDFISH_HOST_XDG_DATA_HOME", host.text(), 1);
    setenv("SWORDFISH_HOST_XDG_DATA_DIRS", extraHost.text(), 1);
    setenv("XDG_DATA_HOME", bundle.text(), 1);
    setenv("XDG_DATA_DIRS", bundle.text(), 1);
    setenv("XDG_CACHE_HOME", (fixture + "/cache").text(), 1);
    // Force the host theme preference while retaining the application's own resources.
    const FXString directTheme = host + "/icons/Fixture";
    const FXString scaledOnlyTheme = host + "/icons/ScaledOnly";
    app.reg().writeStringEntry("SETTINGS", "iconpath", directTheme.text());
    assert(isFreedesktopIconTheme(directTheme));
    assert(isFreedesktopIconTheme(scaledOnlyTheme));
    std::vector<SystemTheme> systemThemes;
    scanSystemThemes(systemThemes);
    assert(std::find_if(systemThemes.begin(), systemThemes.end(), [](const SystemTheme& theme)
    {
        return theme.id == "ScaledOnly";
    }) != systemThemes.end());
    assert(resolveFreedesktopIcon(scaledOnlyTheme, "swordfish-fixture-scaled-only", 32) ==
           scaledOnlyTheme + "/16x16@2/apps/swordfish-fixture-scaled-only.png");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-choice", 16) ==
           directTheme + "/16x16/apps/swordfish-fixture-choice.png");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-choice", 48) ==
           directTheme + "/48x48/apps/swordfish-fixture-choice.png");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-choice", 24).right(4) == ".svg");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-fixed-svg", 16) ==
           directTheme + "/16x16/apps/swordfish-fixture-fixed-svg.png");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-scalable", 40) ==
           directTheme + "/scalable/apps/swordfish-fixture-scalable.svg");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-scaled", 32) ==
           directTheme + "/16x16@2/apps/swordfish-fixture-scaled.png");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-threshold-match", 26) ==
           directTheme + "/24x24/threshold/swordfish-fixture-threshold-match.png");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-format-priority", 32) ==
           directTheme + "/32x32/apps/swordfish-fixture-format-priority.png");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-inherited", 48).contains("FixtureParent"));
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-third-parent", 48).contains("FixtureOther"));
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-application", 48) ==
           directTheme + "/48x48/apps/swordfish-fixture-application.png");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-split", 48) ==
           extraHost + "/icons/Fixture/48x48/apps/swordfish-fixture-split.png");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-split-size", 16) ==
           directTheme + "/16x16/apps/swordfish-fixture-split-size.png");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-split-size", 48) ==
           extraHost + "/icons/Fixture/48x48/apps/swordfish-fixture-split-size.png");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-late", 48).empty());
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/48x48/apps/swordfish-fixture-late.png"));
    {
        std::ofstream index((directTheme + "/index.theme").text(), std::ios::app);
        index << "\n# Refresh the cached theme index after adding a file\n";
    }
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-late", 48) ==
           directTheme + "/48x48/apps/swordfish-fixture-late.png");
    assert(resolveFreedesktopIcon(directTheme, "swordfish-fixture-fallback", 48) ==
           host + "/icons/hicolor/48x48/apps/swordfish-fixture-fallback.png");
    assert(resolveFreedesktopIcon(directTheme, "missing-icon-729103", 48).empty());
    FXString invalidTheme = fixture + "/invalid-theme";
    assert(xf_mkpath(invalidTheme.text(), 0700) == 0);
    assert(!isFreedesktopIconTheme(invalidTheme));
    FXString mapfile = fixture + "/system-icon-map.txt";
    {
        std::ofstream map(mapfile.text());
        map << "minifolder = swordfish-fixture-missing,swordfish-fixture-also-missing,swordfish-fixture-application\n";
    }
    const FXString mappedIcon = resolveMappedFreedesktopIcon(directTheme, "minifolder.png", 48, mapfile);
    assert(mappedIcon == host + "/icons/Fixture/48x48/apps/swordfish-fixture-application.png");
    const FXString installedMap = xf_realpath(FXPath::directory(execpath) +
        "/../share/swordfish/icons/system-icon-map.txt");
    assert(resolveMappedFreedesktopIcon(directTheme, "minifolder.png", 16, installedMap) ==
           host + "/icons/Fixture/48x48/apps/folder.png");
    assert(resolveMappedFreedesktopIcon(directTheme, "miniclosefile.png", 16, installedMap) ==
           host + "/icons/Fixture/48x48/apps/document-close.png");
    const std::pair<const char*, const char*> mapChecks[] = {
        {"bug_16x16.png", "text-x-generic"}, {"dl_32x32.png", "application-x-bittorrent"},
        {"eyedrop.png", "color-picker"}, {"minichardev.png", "inode-chardevice"},
        {"bigchardev.png", "inode-chardevice"}, {"bigmove.png", "edit-move"},
        {"bigpipe.png", "inode-fifo"}, {"bigsocket.png", "inode-socket"},
        {"bigzipdisk.png", "drive-removable-media"},
        {"miniclosefilter.png", "window-close"}, {"minifiledialog.png", "document-open-folder"},
        {"miniinvsel.png", "edit-select-invert"}, {"minilowercase.png", "format-text-lowercase"},
        {"miniuppercase.png", "format-text-uppercase"},
        {"minimove.png", "edit-move"}, {"minipipe.png", "inode-fifo"},
        {"minisocket.png", "inode-socket"}, {"minizipdisk.png", "drive-removable-media"}
    };
    for (const auto& mapping : mapChecks)
    {
        assert(resolveMappedFreedesktopIcon(directTheme, mapping.first, 16, installedMap) ==
               host + "/icons/Fixture/48x48/apps/" + mapping.second + ".png");
    }
    for (const char* name : {"bigcompare.png", "minicompare.png", "minicolltree.png", "miniexptree.png",
                             "miniunmount.png", "miniswitchpanels.png",
                             "minisyncpanels.png", "miniwrapoff.png", "miniwrapon.png"})
        assert(resolveMappedFreedesktopIcon(directTheme, name, 16, installedMap).empty());
    for (const char* name : {"minixfe.png", "minixferoot.png"})
    {
        assert(resolveMappedFreedesktopIcon(directTheme, name, 16, installedMap).empty());
        std::unique_ptr<FXIcon> direct(xf_loadiconfile(&app, directTheme, name, 1.0, 0, false));
        std::unique_ptr<FXIcon> fallback(xf_loadiconfile(&app, iconpath, name, 1.0, 0, false));
        assert(direct && fallback && direct->getData() && fallback->getData());
        assert(direct->getWidth() == fallback->getWidth() && direct->getHeight() == fallback->getHeight());
        for (FXint i = 0; i < direct->getWidth() * direct->getHeight(); ++i)
            assert(direct->getData()[i] == fallback->getData()[i]);
    }
    const FXint windowWidths[] = {17, 26, 34}, windowHeights[] = {14, 21, 28};
    for (FXint size = 0; size < 3; ++size)
        for (FXint root = 0; root < 2; ++root)
        {
            std::unique_ptr<FXIcon> icon(xf_loadwindowicon(&app, directTheme, root, 1.0 + size * 0.5,
                                                           FXRGB(245, 245, 245)));
            assert(icon && icon->getWidth() == windowWidths[size] && icon->getHeight() == windowHeights[size]);
            bool accent = false;
            for (FXint i = 0; i < icon->getWidth() * icon->getHeight(); ++i)
            {
                const FXColor pixel = icon->getData()[i];
                if (root ? FXREDVAL(pixel) > FXBLUEVAL(pixel) + 40 :
                           FXBLUEVAL(pixel) > FXREDVAL(pixel) + 40)
                {
                    accent = true;
                    break;
                }
            }
            assert(accent);
        }
    for (FXColor background : {FXRGB(245, 245, 245), FXRGB(30, 40, 50)})
        for (FXint side : {16, 24, 32})
        {
            std::vector<std::unique_ptr<FXIcon> > layouts;
            for (FXint symbol = LAYOUT_ONE; symbol <= LAYOUT_HORIZONTAL; ++symbol)
            {
                layouts.emplace_back(xf_layouticon(&app, static_cast<LayoutSymbol>(symbol), side, background));
                assert(layouts.back() && layouts.back()->getWidth() == side && layouts.back()->getHeight() == side);
                assert(layouts.back()->getData());
                const FXint headerY = (6 * side + 16) / 32;
                const FXint headerX = (8 * side + 16) / 32;
                assert(layouts.back()->getData()[headerY * side + headerX] != background);
            }
            const FXint headerY = (6 * side + 16) / 32;
            for (FXint x = (14 * side + 16) / 32; x < (18 * side + 16) / 32; ++x)
            {
                assert(layouts[LAYOUT_TWO]->getData()[headerY * side + x] != layouts[LAYOUT_TWO]->getData()[0]);
                assert(layouts[LAYOUT_VERTICAL]->getData()[headerY * side + x] ==
                       layouts[LAYOUT_VERTICAL]->getData()[0]);
            }
            const FXint middle = side / 2;
            assert(layouts[LAYOUT_TWO]->getData()[middle * side + middle] != layouts[LAYOUT_TWO]->getData()[0]);
            assert(layouts[LAYOUT_VERTICAL]->getData()[middle * side + middle] ==
                   layouts[LAYOUT_VERTICAL]->getData()[0]);
            for (size_t a = 0; a < layouts.size(); ++a)
                for (size_t b = a + 1; b < layouts.size(); ++b)
                {
                    bool different = false;
                    for (FXint i = 0; i < side * side; ++i)
                        if (layouts[a]->getData()[i] != layouts[b]->getData()[i]) { different = true; break; }
                    assert(different);
                }
        }
    {
        const FXString key = "swordfish-fixture-fdo-association";
        const FXString definition = "open;Fixture association;minifolder.png;minifolder.png;text/example";
        app.reg().writeStringEntry("FILETYPES", key.text(), definition.text());
        assert(FXString(app.reg().readStringEntry("FILETYPES", key.text(), "")) == definition);
        FileDict associations(&app, &app.reg());
        assert(associations.getIconPath() == directTheme);
        FileAssoc* binding = associations.associate(key.text());
        assert(binding);
        assert(FXString(binding->extension) == "Fixture association");
        assert(binding->bigicon && binding->miniicon);
        assert(binding->bigicon->getWidth() == 2 * binding->bigicon->getHeight());
        assert(binding->miniicon->getWidth() == 2 * binding->miniicon->getHeight());
        app.reg().deleteEntry("FILETYPES", key.text());
    }
    {
        const FXString key = "swordfish-fixture-custom-association";
        const FXString customIcon = fixture + "/minifolder.png";
        assert(FXFile::copy(iconpath + "/minifolder.png", customIcon));
        const FXString definition = FXString("open;Fixture custom;") + customIcon + ";" +
                                    customIcon + ";text/example";
        app.reg().writeStringEntry("FILETYPES", key.text(), definition.text());
        FileDict associations(&app, &app.reg());
        FileAssoc* binding = associations.associate(key.text());
        assert(binding && binding->bigicon && binding->miniicon);
        assert(binding->bigicon->getWidth() * 8 == binding->bigicon->getHeight() * 9);
        app.reg().deleteEntry("FILETYPES", key.text());
    }
    std::vector<FXString> names = {
        "swordfish-fixture-application", "swordfish-fixture-inherited", "swordfish-fixture-fallback",
        "swordfish-fixture-other", "swordfish-fixture-split", "swordfish-fixture-choice",
        "swordfish-fixture-svg", "swordfish-fixture-pixmap", "swordfish-fixture-misc",
        "swordfish-fixture-missing", "swordfish-fixture-bundle-only", "not-installed-anywhere-729103"
    };
    for (int n = 0; n < 45; ++n)
        names.push_back("swordfish-fixture-extra-" + FXStringVal(n));
    names.push_back(names[0]);
    prefetchSystemActionIcons(&app, names);
    assert(resolveSystemActionIcon(&app, names[0]) == host + "/icons/Fixture/48x48/apps/swordfish-fixture-application.png");
    assert(resolveSystemActionIcon(&app, names[1]).contains("FixtureParent"));
    assert(resolveSystemActionIcon(&app, names[2]).contains("hicolor"));
    assert(resolveSystemActionIcon(&app, names[3]).contains("FixtureOther"));
    assert(resolveSystemActionIcon(&app, names[4]).left(extraHost.length()) == extraHost);
    assert(resolveSystemActionIcon(&app, names[5]) == host + "/icons/Fixture/48x48/apps/swordfish-fixture-choice.png");
    assert(resolveSystemActionIcon(&app, names[6]).right(4) == ".svg");
    assert(resolveSystemActionIcon(&app, names[7]) == host + "/pixmaps/swordfish-fixture-pixmap.xpm");
    assert(resolveSystemActionIcon(&app, names[8]).contains("/misc/"));
    assert(resolveSystemActionIcon(&app, names[9]).contains("/swordfish-fixture-missing.png"));
    assert(resolveSystemActionIcon(&app, names[10]).empty());
    assert(resolveSystemActionIcon(&app, names[11]).empty());
    app.reg().writeStringEntry("SETTINGS", "iconpath", (host + "/icons/FixtureParent").text());
    assert(resolveSystemActionIcon(&app, names[0]).contains("FixtureParent"));
    app.reg().writeStringEntry("SETTINGS", "iconpath", (host + "/icons/Fixture").text());
    setenv("SWORDFISH_HOST_XDG_DATA_HOME", extraHost.text(), 1);
    setenv("SWORDFISH_HOST_XDG_DATA_DIRS", host.text(), 1);
    assert(resolveSystemActionIcon(&app, names[0]).left(extraHost.length()) == extraHost);
    setenv("SWORDFISH_HOST_XDG_DATA_HOME", host.text(), 1);
    setenv("SWORDFISH_HOST_XDG_DATA_DIRS", extraHost.text(), 1);
    FXString gtkConfig = fixture + "/host-config/gtk-3.0";
    assert(xf_mkpath(gtkConfig.text(), 0700) == 0);
    setenv("SWORDFISH_HOST_XDG_CONFIG_HOME", (fixture + "/host-config").text(), 1);
    app.reg().writeStringEntry("SETTINGS", "iconpath", "/unused/default-theme");
    {
        std::ofstream settings((gtkConfig + "/settings.ini").text());
        settings << "[Settings]\ngtk-icon-theme-name=FixtureParent\n";
    }
    assert(resolveSystemActionIcon(&app, names[0]).contains("FixtureParent"));
    {
        std::ofstream settings((gtkConfig + "/settings.ini").text());
        settings << "[Settings]\ngtk-icon-theme-name=Fixture\n";
    }
    assert(resolveSystemActionIcon(&app, names[0]) == host + "/icons/Fixture/48x48/apps/swordfish-fixture-application.png");
    // Only a selected host theme overrides GTK; another folder with the same name does not
    app.reg().writeStringEntry("SETTINGS", "iconpath", (fixture + "/FixtureParent").text());
    assert(resolveSystemActionIcon(&app, names[0]) == host + "/icons/Fixture/48x48/apps/swordfish-fixture-application.png");
    app.reg().writeStringEntry("SETTINGS", "iconpath", (host + "/icons/Fixture").text());
    prefetchSystemActionIcons(&app, names);
    std::vector<FXString> resolved;
    for (const FXString& name : names) { resolved.push_back(resolveSystemActionIcon(&app, name)); }
    const FXString added = "swordfish-fixture-added-after-lookup";
    assert(resolveSystemActionIcon(&app, added).empty());
    assert(FXFile::copy(fixture + "/large.png", host + "/icons/Fixture/48x48/apps/" + added + ".png"));
    assert(resolveSystemActionIcon(&app, added).empty());
    const std::vector<SystemActionIcon>& catalog = systemActionIcons(&app);
    bool foundAdded = false;
    for (const SystemActionIcon& item : catalog)
    {
        if (item.name == added) { foundAdded = true; }
        for (size_t i = 0; i < names.size(); ++i)
            if (item.name == names[i]) { assert(item.path == resolved[i]); }
    }
    assert(foundAdded && !resolveSystemActionIcon(&app, added).empty());
    for (size_t i = 0; i < names.size(); ++i)
        assert(resolveSystemActionIcon(&app, names[i]) == resolved[i]);
    assert(!loadCustomActionIcon(&app, "theme:not-installed-anywhere-729103", 32));
    assert(!loadCustomActionIcon(&app, "theme:../large.png", 32));
    assert(!findIconConverter().empty());
    {
        FXIcon* image = loadCustomActionIcon(&app, "theme:swordfish-fixture-svg", 48);
        assert(image && image->getWidth() == 2 * image->getHeight());
        delete image;

        const char* cacheHome = getenv("XDG_CACHE_HOME");
        const FXString oldCacheHome = cacheHome ? cacheHome : "";
        const FXString themeCache = fixture + "/theme-svg-cache";
        assert(setenv("XDG_CACHE_HOME", themeCache.text(), 1) == 0);
        image = loadCustomActionIcon(&app, fixture + "/wide.svg", 48, false);
        assert(image && !xf_existfile(themeCache + "/swordfish/action-icons"));
        delete image;
        if (oldCacheHome.empty()) unsetenv("XDG_CACHE_HOME");
        else assert(setenv("XDG_CACHE_HOME", oldCacheHome.text(), 1) == 0);
    }
    for (const char* filename : {"wide.jpg", "small.xpm", "wide.svg"})
    {
        FXIcon* image = loadCustomActionIcon(&app, fixture + "/" + filename, 48);
        assert(image && image->getWidth() <= 48 && image->getHeight() <= 48);
        assert(image->getWidth() == 2 * image->getHeight());
        delete image;
    }
    {
        const char* environment = getenv("PATH"); FXString oldpath = environment ? environment : "";
        FXString oldexec = execpath;
        execpath = fixture + "/no-converter/swordfish"; setenv("PATH", "", 1);
        assert(!loadCustomActionIcon(&app, fixture + "/wide.svg", 48));
        execpath = oldexec; setenv("PATH", oldpath.text(), 1);
    }
    {
        CustomActions named;
        named.items.push_back(node("named-icon", "Named icon", CustomAction::ACTION));
        named.items[0].icon = "theme:swordfish-fixture-application";
        FXRegistry settings; named.save(settings);
        CustomActions reread; FXString error; assert(reread.load(settings, error));
        assert(reread.items.size() == 1 && reread.items[0].icon == named.items[0].icon);
    }
    app.reg().writeStringEntry("SETTINGS", "iconpath", iconpath.text());
    puts("PASS: targeted named icons match the lazy catalog, host roots, theme precedence and file selection; JPEG/XPM/SVG preserve bounds");
    model.items.push_back(node("separator", "Separator", CustomAction::SEPARATOR));
    CustomAction background = node("background", "Background", CustomAction::ACTION);
    background.background = true; background.files = false; background.folders = false;
    background.single = false; background.multiple = false; background.command = "printf '%%s\\n' %p";
    background.icon = "theme:swordfish-fixture-inherited";
    model.items.push_back(background);
    CustomAction unmatched = node("unmatched", "Unmatched", CustomAction::ACTION);
    unmatched.patterns = "*.png"; unmatched.toolbar = false;
    model.items.push_back(unmatched);
    FXString error; assert(model.validate(error)); model.save(app.reg());
    FXuint status;
    if (!loadAppIcons(&app, &status))
    {
        assert(false);
    }
    assert(minixferooticon && minixferooticon->getData());
    bool redRootIcon = false;
    for (FXint i = 0; i < minixferooticon->getWidth() * minixferooticon->getHeight(); ++i)
    {
        const FXColor pixel = minixferooticon->getData()[i];
        if (FXREDVAL(pixel) > FXBLUEVAL(pixel) + 40) { redRootIcon = true; break; }
    }
    assert(redRootIcon);
    if (getenv("SWORDFISH_TEST_MAIN_TOOLBAR_ONLY"))
    {
        FXString wrapped = "1;" + FXStringVal(LAYOUT_SIDE_TOP) + ";" + FXStringVal(LAYOUT_DOCK_NEXT);
        app.reg().writeStringEntry("OPTIONS", "toolstoolbar", wrapped.text());
        app.reg().writeStringEntry("OPTIONS", "paneltoolbar", wrapped.text());
    }
    if (getenv("SWORDFISH_TEST_WHEEL_ONLY"))
    {
        app.reg().writeIntEntry("SETTINGS", "filepaneliconsize", 24);
        app.reg().writeIntEntry("SETTINGS", "filepaneldetailiconsize", 24);
        app.reg().writeIntEntry("SETTINGS", "file_zoom_step", 1);
    }
    vector_FXString paths; paths.push_back(fixture); paths.push_back(fixture);
    XFileExplorer* window = new XFileExplorer(&app, paths, 3);
    assert(FXString(app.reg().readStringEntry("KEYBINDINGS", "undo", "")) == "Ctrl-Z");
    assert(FXString(app.reg().readStringEntry("KEYBINDINGS", "redo", "")) == "Ctrl-Y");
    assert(FXString(app.reg().readStringEntry("KEYBINDINGS", "deselect_all", "")) == "Ctrl-Shift-A");
    assert(FXString(app.reg().readStringEntry("KEYBINDINGS", "synchronize_panels", "")) == "Ctrl-Shift-Y");
    assert(FXString(app.reg().readStringEntry("KEYBINDINGS", "go_to_trash", "")) == "Alt-G");
    mainWindow = window;
    app.create(); window->show(); pump(app, 1000);
    checkFilePanelWheel(app, window, fixture);
    if (getenv("SWORDFISH_TEST_ZOOM_AREAS_ONLY"))
    {
        checkIndependentAreaZoom(app, window);
        std::fflush(stdout);
        std::_Exit(0);
    }
    if (getenv("SWORDFISH_TEST_WHEEL_ONLY"))
    {
        checkFineFilePanelZoom(app, window, fixture);
        std::fflush(stdout);
        std::_Exit(0);
    }
    puts("PASS: Undo/Redo shortcut defaults migrate conflicting legacy bindings without replacing custom bindings");
    checkFileOperationHistory(app, window, fixture);
    if (getenv("SWORDFISH_TEST_UNDO_REDO_ONLY"))
    {
        std::fflush(stdout);
        std::_Exit(0);
    }
    if (getenv("SWORDFISH_TEST_MAIN_TOOLBAR_ONLY"))
    {
        checkMainToolbarOverflow(app, window, fixture);
        std::fflush(stdout);
        std::_Exit(0);
    }
    if (getenv("SWORDFISH_TEST_DIALOG_LAYOUT_ONLY"))
    {
        CustomActionsUI* actions = window->getCustomActions();
        EditorAutomation automation(app, fixture + "/large.png");
        app.addTimeout(&automation, 1, 30);
        actions->handle(NULL, FXSEL(SEL_COMMAND, CustomActionsUI::ID_EDIT), NULL);
        assert(actions->model.items.size() == 9);
        CustomActions persisted;
        FXString error, warnings;
        assert(persisted.loadDirectory(bundle + "/swordfish/custom-actions", error, warnings));
        assert(persisted.items == actions->model.items);
        DismissDialog cancel(app, "Custom Actions", "Cancel");
        app.addTimeout(&cancel, 1, 30);
        actions->handle(NULL, FXSEL(SEL_COMMAND, CustomActionsUI::ID_EDIT), NULL);
        assert(actions->model.items == persisted.items);
        puts("PASS: persistent Cancel-before-primary Custom Actions footers, properties/icon/legend workflows, Save reload and unchanged Cancel");
        std::fflush(stdout);
        std::_Exit(0);
    }
    if (getenv("SWORDFISH_TEST_ENVIRONMENT_ONLY"))
    {
        checkLaunchEnvironment(app, fixture);
        std::fflush(stdout);
        std::_Exit(0);
    }
    checkViewCustomToolbar(app, window);
    if (!getenv("SWORDFISH_TEST_APPEARANCE_ONLY") && !getenv("SWORDFISH_TEST_SCRIPTS_ONLY"))
        checkToolbarOverflow(app, window, fixture);
    if (getenv("SWORDFISH_TEST_OVERFLOW_ONLY"))
    {
        std::fflush(stdout);
        std::_Exit(0);
    }
    checkAppearanceConditions(window, fixture);
    if (getenv("SWORDFISH_TEST_APPEARANCE_ONLY"))
    {
        std::fflush(stdout);
        std::_Exit(0);
    }
    window->raise();
    window->setFocus();
    pump(app, 200);
    checkScriptMenus(app, window);
    if (getenv("SWORDFISH_TEST_SCRIPTS_ONLY"))
    {
        std::fflush(stdout);
        std::_Exit(0);
    }
    {
        // Narrow windows move trailing toolbar buttons into the overflow menu
        const FXint toolbarWidth = window->getWidth(), toolbarHeight = window->getHeight();
        window->resize(1240, toolbarHeight); pump(app, 300);
        FXToolBar* general = NULL;
        FXButton* zoom = NULL;
        for (FXToolBar* bar : widgets<FXToolBar>(window))
        {
            for (FXWindow* child = bar->getFirst(); child; child = child->getNext())
            {
                if (dynamic_cast<FXArrowButton*>(child) &&
                    FXSELID(child->getSelector()) == XFileExplorer::ID_DIR_BACK_HIST)
                    general = bar;
                if (FXButton* button = dynamic_cast<FXButton*>(child))
                {
                    if (FXSELID(button->getSelector()) == FilePanel::ID_ZOOM_IN) { zoom = button; }
                }
            }
        }
        assert(general && zoom && zoom->shown() && zoom->getIcon());
        window->resize(toolbarWidth, toolbarHeight); pump(app, 300);
        FXWindow* first = general->getFirst();
        while (first && !dynamic_cast<FXToolBarGrip*>(first)) { first = first->getNext(); }
        assert(first && first->getNext() &&
               FXSELID(first->getNext()->getSelector()) == XFileExplorer::ID_DIR_BACK);
        FXButton* back = dynamic_cast<FXButton*>(first->getNext());
        assert(back && back->getIcon() == minidirbackicon);
        assert(zoom->getIcon() == minizoominicon);
        for (FXMenuTitle* title : widgets<FXMenuTitle>(window))
            for (FXWindow* item = title->getMenu()->getFirst(); item; item = item->getNext())
                if (FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(item))
                    assert(command->getText() != "Customize Main Toolbars...");
        mouseClick(back, 3);
        pump(app, 300);
        for (FXMenuPane* menu : widgets<FXMenuPane>(app.getRootWindow())) { assert(!menu->shown()); }
        FileList* list = window->getLeftPanel()->getList();
        zoom->getTarget()->handle(zoom, FXSEL(SEL_COMMAND, FilePanel::ID_ZOOM_RESET), NULL);
        const int baseline = list->getViewIconSize();
        zoom->getTarget()->handle(zoom, FXSEL(SEL_COMMAND, zoom->getSelector()), NULL);
        assert(list->getViewIconSize() > baseline);
        for (int click = 0; click < 10; ++click)
            zoom->getTarget()->handle(zoom, FXSEL(SEL_COMMAND, FilePanel::ID_ZOOM_OUT), NULL);
        assert(list->getViewIconSize() == (baseline + 1) / 2);
        zoom->getTarget()->handle(zoom, FXSEL(SEL_COMMAND, FilePanel::ID_ZOOM_RESET), NULL);
        assert(list->getViewIconSize() == baseline);
        puts("PASS: toolbar zoom-out stops at half the baseline and Reset Zoom restores the baseline");
        puts("PASS: original built-in toolbar order/icons and Zoom In retained; stale customization ignored, no toolbar editor or presentation menus");
        checkMainToolbarOverflow(app, window, fixture);
    }
    CustomActionsUI* actions = window->getCustomActions();
    assert(actions && actions->model.items.size() == 6);
    for (unsigned n : {0u, 2u})
    {
        assert(actions->icon(n) != minirunicon);
        assert(actions->icon(n)->getWidth() <= minirunicon->getHeight());
        assert(actions->icon(n)->getHeight() <= minirunicon->getHeight());
        assert(actions->icon(n)->getWidth() == 2 * actions->icon(n)->getHeight());
    }
    puts("PASS: oversized action and folder PNGs fit toolbar/menu bounds and preserve proportions");
    FilePanel* left = window->getLeftPanel(); FilePanel* right = window->getRightPanel();
    left->setDirectory(fixture); right->setDirectory(fixture + "/other");
    {
        // Run the pending relative-width update now so menu placement uses final button positions
        app.forceRefresh(); window->layout();
        std::vector<FXArrowButton*> leftHistory = paneHistoryButtons(left);
        std::vector<FXArrowButton*> rightHistory = paneHistoryButtons(right);
        FXArrowButton* toolbarBack = NULL;
        FXArrowButton* toolbarForward = NULL;
        for (FXToolBar* toolbar : widgets<FXToolBar>(window))
            for (FXArrowButton* button : widgets<FXArrowButton>(toolbar))
            {
                if (FXSELID(button->getSelector()) == XFileExplorer::ID_DIR_BACK_HIST) { toolbarBack = button; }
                if (FXSELID(button->getSelector()) == XFileExplorer::ID_DIR_FORWARD_HIST) { toolbarForward = button; }
            }
        assert(toolbarBack && toolbarForward);
        for (FXArrowButton* button : {toolbarBack, toolbarForward})
        {
            assert(button->shown() && button->getArrowSize() >= 10 && button->getWidth() >= 22);
            assert((button->getFrameStyle() & (FRAME_RAISED | FRAME_THICK)) == (FRAME_RAISED | FRAME_THICK));
        }
        {
            FXuint dpi = app.reg().readUnsignedEntry("SETTINGS", "screenres", 100);
            FXHorizontalFrame frame(app.getRootWindow(), FRAME_NONE);
            app.reg().writeUnsignedEntry("SETTINGS", "screenres", 60);
            FXArrowButton* normal = xf_historybutton(&frame, NULL, 0, "History");
            app.reg().writeUnsignedEntry("SETTINGS", "screenres", 200);
            FXArrowButton* larger = xf_historybutton(&frame, NULL, 0, "History");
            assert(normal->getArrowSize() == 10 && larger->getArrowSize() == 20);
            assert(larger->getDefaultWidth() > normal->getDefaultWidth());
            app.reg().writeUnsignedEntry("SETTINGS", "screenres", dpi);
        }

        left->backhistRemoveAllItems(); left->forwardhistRemoveAllItems();
        right->backhistRemoveAllItems(); right->forwardhistRemoveAllItems();
        for (FilePanel* panel : {left, right})
            for (FXArrowButton* button : paneHistoryButtons(panel))
            {
                panel->onUpdPaneNavigation(button, FXSEL(SEL_UPDATE, FilePanel::ID_PANE_HISTORY), NULL);
                assert(!button->isEnabled());
            }

        assert(left->navigatePane(fixture + "/other"));
        for (FXArrowButton* button : leftHistory)
        {
            left->onUpdPaneNavigation(button, FXSEL(SEL_UPDATE, FilePanel::ID_PANE_HISTORY), NULL);
            assert(button->isEnabled());
        }
        right->setActive();
        checkPaneHistory(app, left, leftHistory[0], fixture, false);
        assert(window->getCurrentPanel() == left && right->getDirectory() == fixture + "/other");

        assert(right->navigatePane(fixture));
        left->setActive();
        checkPaneHistory(app, right, rightHistory[0], fixture + "/other", false);
        assert(window->getCurrentPanel() == right && left->getDirectory() == fixture);

        left->onCmdTogglePathMode(NULL, 0, NULL);
        pump(app, 100);
        checkAddressBarMode(left, true);
        checkAddressBarMode(right, false);
        assert(left->navigatePane(fixture + "/other"));
        checkPaneHistory(app, left, leftHistory[0], fixture, false);
        left->onCmdTogglePathMode(NULL, 0, NULL);
        pump(app, 100);
        checkAddressBarMode(left, false);
        checkAddressBarMode(right, false);

        assert(left->navigatePane(fixture + "/other"));
        window->onUpdDirBackHist(toolbarBack, 0, NULL);
        assert(toolbarBack->isEnabled());
        checkToolbarHistory(app, left, toolbarBack, fixture);
        assert(left->getDirectory() == fixture && right->getDirectory() == fixture + "/other");
        window->onUpdDirForwardHist(toolbarForward, 0, NULL);
        assert(toolbarForward->isEnabled());
        checkToolbarHistory(app, left, toolbarForward, fixture + "/other");
        assert(left->getDirectory() == fixture + "/other");

        left->setDirectory(fixture); left->updatePath();
        right->setDirectory(fixture + "/other"); right->updatePath();
        left->backhistRemoveAllItems(); left->forwardhistRemoveAllItems();
        right->backhistRemoveAllItems(); right->forwardhistRemoveAllItems();
        puts("PASS: larger DPI-aware toolbar and pane history buttons; both panes, modes, popup placement and navigation");
    }
    left->setActive(); select(left);
    CustomActionContext ctx = actions->context();
    assert(ctx.directory == fixture && ctx.opposite == fixture + "/other" && ctx.paths.size() == 2);
    right->setActive();
    assert(actions->context().directory == fixture + "/other");
    {
        FXString zip = fixture + "/other/actions.zip";
        struct archive* writer = archive_write_new();
        assert(archive_write_set_format_zip(writer) == ARCHIVE_OK);
        assert(archive_write_open_filename(writer, zip.text()) == ARCHIVE_OK);
        struct archive_entry* entry = archive_entry_new();
        archive_entry_set_pathname(entry, "inside.txt");
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, 2);
        assert(archive_write_header(writer, entry) == ARCHIVE_OK);
        assert(archive_write_data(writer, "hi", 2) == 2);
        archive_entry_clear(entry);
        archive_entry_set_pathname(entry, "sub/deep.txt");
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, 2);
        assert(archive_write_header(writer, entry) == ARCHIVE_OK);
        assert(archive_write_data(writer, "hi", 2) == 2);
        archive_entry_free(entry);
        assert(archive_write_close(writer) == ARCHIVE_OK);
        archive_write_free(writer);
        right->setDirectory(zip); right->updatePath(); right->getList()->scan(true);
        assert(right->getDirectory() == zip);
        FileList* rlist = right->getList();
        for (int tries = 0; tries < 50 && rlist->getNumItems() < 2; ++tries) { pump(app, 100); rlist->scan(true); }
        for (int i = 0; i < rlist->getNumItems(); ++i)
        { if (rlist->getItemFilename(i) == "inside.txt") { rlist->selectItem(i); } }
        CustomActionContext inside = actions->context();
        assert(!inside.local && inside.opposite == fixture && inside.paths.size() == 1);
        for (const CustomAction& item : actions->model.items) { assert(!actions->model.matches(item, inside)); }
        left->setActive();
        assert(actions->context().local && actions->context().opposite.empty());
        // Breadcrumbs inside an archive must survive GUI updates, or presses on them are lost
        right->onCmdTogglePathMode(NULL, 0, NULL);
        pump(app, 100);
        checkAddressBarMode(right, true);
        PathLinker* crumbs = widgets<PathLinker>(right)[0];
        right->setDirectory(zip + "/sub"); right->updatePath(); pump(app, 200);
        right->setDirectory(zip); right->updatePath(); pump(app, 200);
        assert(crumbs->shown());
        crumbs->handle(crumbs, FXSEL(SEL_UPDATE, 0), NULL);
        FXbool forwardCrumb = false;
        for (FXButton* button : widgets<FXButton>(crumbs))
            if (button->shown() && button->getText() == "sub") forwardCrumb = true;
        assert(forwardCrumb);
        right->onCmdTogglePathMode(NULL, 0, NULL);
        pump(app, 100);
        checkAddressBarMode(right, false);
        right->setDirectory(fixture + "/other"); right->updatePath();
        unlink(zip.text());
        FXString broken = fixture + "/other/broken.zip";
        { std::ofstream out(broken.text()); out << "garbage\n"; }
        DismissWhenShown failed(app, "Error", "OK");
        app.addTimeout(&failed, 1, 50);
        right->setDirectory(broken); right->updatePath(); right->getList()->scan(true);
        for (int tries = 0; tries < 50 && right->getDirectory() == broken; ++tries) { pump(app, 100); }
        app.removeTimeout(&failed, 1);
        assert(failed.seen && right->getDirectory() == fixture + "/other");
        unlink(broken.text());
        right->backhistRemoveAllItems(); right->forwardhistRemoveAllItems();
        puts("PASS: custom actions never receive virtual archive paths from either pane; archive breadcrumbs stay stable; "
             "an unreadable archive returns the pane to its folder");
    }
    left->setActive();
    select(left);
    assert(left->getNumSelectedItems() == 2);
    puts("PASS: native active/opposite pane context follows the active pane");
    right->setActive(); select(left);
    DismissContextMenu dismissPopup(app, left);
    app.addTimeout(&dismissPopup, 1, 30);
    FXEvent menuKey = {}; menuKey.code = KEY_Menu;
    left->onCmdPopupMenu(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_POPUP_MENU), &menuKey);
    assert(left->getNumSelectedItems() == 2 && window->getCurrentPanel() == left);
    puts("PASS: actual file-panel popup preserves multi-selection when activating an inactive pane");

    left->getList()->handle(NULL, FXSEL(SEL_COMMAND, FileList::ID_COL_NAME), NULL);
    left->getList()->killSelection();
    SortContextMenuAutomation sortBackground(app, left, false, FileList::ID_COL_SIZE, false, -1);
    app.addTimeout(&sortBackground, 1, 30);
    left->onCmdPopupMenu(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_POPUP_MENU), &menuKey);
    assert(sortBackground.done);
    assert(left->getList()->getSortFunc() == FileList::ascendingSize ||
           left->getList()->getSortFunc() == FileList::ascendingSizeMix);
    select(left);
    FXString edge = "xdotool mousemove " + FXStringVal(app.getRootWindow()->getWidth() - 2) + " 100";
    assert(system(edge.text()) == 0);
    SortContextMenuAutomation sortPanel(app, left, true, FileList::ID_SORT_REVERSE, true, 0);
    app.addTimeout(&sortPanel, 1, 30);
    left->onCmdPopupMenu(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_POPUP_MENU), &menuKey);
    assert(sortPanel.done);
    assert(left->getList()->getSortFunc() == FileList::descendingSize ||
           left->getList()->getSortFunc() == FileList::descendingSizeMix);
    left->getList()->killSelection();
    SortContextMenuAutomation sortChecked(app, left, false, FileList::ID_COL_NAME, true, 1);
    app.addTimeout(&sortChecked, 1, 30);
    left->onCmdPopupMenu(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_POPUP_MENU), &menuKey);
    assert(sortChecked.done);

    window->handle(NULL, FXSEL(SEL_COMMAND, XFileExplorer::ID_SHOW_ONE_PANEL), NULL);
    pump(app, 100);
    assert(!right->shown());
    left->setActive(); select(left);
    SortContextMenuAutomation onePane(app, left, true, FileList::ID_COL_NAME, false, 0, false);
    app.addTimeout(&onePane, 1, 30);
    left->onCmdPopupMenu(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_POPUP_MENU), &menuKey);
    assert(onePane.done);
    window->handle(NULL, FXSEL(SEL_COMMAND, XFileExplorer::ID_SHOW_FOLDERS_TWO_PANELS), NULL);
    pump(app, 100);
    assert(right->shown());
    left->setActive();

    {
        FileList* list = left->getList();
        auto selectOne = [list](const FXString& name)
        {
            list->killSelection();
            for (int i = 0; i < list->getNumItems(); ++i)
            {
                if (list->getItemFilename(i) == name)
                {
                    list->setCurrentItem(i);
                    list->selectItem(i);
                    return;
                }
            }
            assert(false);
        };
        const FXuint askBefore = app.reg().readUnsignedEntry("OPTIONS", "ask_before_copy", true);
        app.reg().writeUnsignedEntry("OPTIONS", "ask_before_copy", false);
        const FXString desktop = homedir + "/Desktop";
        assert(!xf_existfile(desktop));
        selectOne("other");
        DismissDialog missingDesktop(app, "Error", "OK");
        app.addTimeout(&missingDesktop, 1, 30);
        left->onCmdFileToPlace(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_COPY_DESKTOP), NULL);
        assert(!xf_existfile(desktop) && xf_isdirectory(fixture + "/other"));

        const FXString copyName = "one 'quoted'.txt";
        selectOne(copyName);
        left->onCmdFileToPlace(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_COPY_HOME), NULL);
        assert(waitFor(app, [&] { return xf_existfile(homedir + "/" + copyName) &&
                                         read(homedir + "/" + copyName) == read(fixture + "/" + copyName); }));
        assert(unlink((homedir + "/" + copyName).text()) == 0);

        assert(mkdir(desktop.text(), 0700) == 0);
        const FXString moveName = "two $HOME.txt";
        selectOne(moveName);
        left->onCmdFileToPlace(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_MOVE_DESKTOP), NULL);
        assert(waitFor(app, [&] { return !xf_existfile(fixture + "/" + moveName) &&
                                         xf_existfile(desktop + "/" + moveName); }));
        assert(rename((desktop + "/" + moveName).text(), (fixture + "/" + moveName).text()) == 0);
        assert(rmdir(desktop.text()) == 0);
        left->onCmdRefresh(NULL, 0, NULL);
        app.reg().writeUnsignedEntry("OPTIONS", "ask_before_copy", askBefore);
    }
    select(left);
    puts("PASS: grouped sort, edge cascades, other-pane availability and place destinations");

    {
        FXMenuPane menu(window);
        CustomActionMenu* presentation = actions->appendContextMenu(&menu, left);
        menu.create();
        std::vector<FXMenuCascade*> cascades = widgets<FXMenuCascade>(&menu);
        assert(cascades.size() == 1 && cascades[0]->getText() == "Custom Actions");
        FXPopup* root = cascades[0]->getMenu();
        assert(root->numChildren() == 3);
        assert(dynamic_cast<FXMenuCommand*>(root->getLast())->getText() == "Edit Custom Actions...");
        FXMenuCascade* utilities = dynamic_cast<FXMenuCascade*>(root->getFirst()); assert(utilities);
        FXMenuCascade* nested = dynamic_cast<FXMenuCascade*>(utilities->getMenu()->getFirst()); assert(nested);
        FXMenuCommand* record = dynamic_cast<FXMenuCommand*>(nested->getMenu()->getFirst()); assert(record);
        assert(record->getText() == "Record");
        assert(left->getNumSelectedItems() == 2);
        delete presentation;
    }
    left->getList()->killSelection();
    {
        FXMenuPane menu(window);
        CustomActionMenu* presentation = actions->appendContextMenu(&menu, left);
        FXMenuCascade* cascade = dynamic_cast<FXMenuCascade*>(menu.getLast()); assert(cascade);
        FXPopup* popup = cascade->getMenu();
        assert(popup->numChildren() == 3 && dynamic_cast<FXMenuCommand*>(popup->getFirst())->getText() == "Background");
        assert(dynamic_cast<FXMenuCommand*>(popup->getLast())->getText() == "Edit Custom Actions...");
        delete presentation;
    }
    {
        std::vector<CustomAction> saved = actions->model.items;
        actions->model.items.clear();
        FXMenuPane menu(window);
        CustomActionMenu* presentation = actions->appendContextMenu(&menu, left);
        FXMenuCascade* cascade = dynamic_cast<FXMenuCascade*>(menu.getLast()); assert(cascade);
        assert(cascade->getMenu()->numChildren() == 1 &&
               dynamic_cast<FXMenuCommand*>(cascade->getMenu()->getFirst())->getText() == "Edit Custom Actions...");
        delete presentation;
        actions->model.items = saved;
    }
    puts("PASS: context cascades filter applicability and always include Edit, even with no configured actions");

    {
        std::vector<CustomAction> saved = actions->model.items;
        actions->model.items.clear();
        actions->model.items.push_back(node("empty", "Empty", CustomAction::FOLDER));
        CustomAction nested = node("empty-nested", "Nested", CustomAction::FOLDER);
        nested.parent = "empty";
        actions->model.items.push_back(nested);
        CustomAction separator = node("empty-separator", "Separator", CustomAction::SEPARATOR);
        separator.parent = "empty-nested";
        actions->model.items.push_back(separator);
        actions->model.items.push_back(node("populated", "Populated", CustomAction::FOLDER));
        CustomAction child = node("child", "Child", CustomAction::ACTION);
        child.parent = "populated";
        actions->model.items.push_back(child);
        FXMenuPane menu(window);
        CustomActionMenu presentation(actions, true, CustomActionContext());
        presentation.fill(&menu, "", false);
        assert(menu.numChildren() == 1);
        FXMenuCascade* populated = dynamic_cast<FXMenuCascade*>(menu.getFirst());
        assert(populated && populated->getText() == "Populated");
        actions->model.items = saved;
    }
    puts("PASS: empty groups, including nested groups containing only separators, are hidden from action menus");

    {
        std::vector<FXMenuTitle*> titles = widgets<FXMenuTitle>(window);
        FXPopup* customMenu = NULL;
        for (unsigned i = 0; i < titles.size(); ++i)
        { if (titles[i]->getText() == "Custom Actions") { customMenu = titles[i]->getMenu(); } }
        assert(customMenu && customMenu->numChildren() == 6);
        assert(dynamic_cast<FXMenuCommand*>(customMenu->getLast())->getText() == "Edit Custom Actions...");
        FXMenuCascade* utilities = dynamic_cast<FXMenuCascade*>(customMenu->getFirst()); assert(utilities);
        utilities->getTarget()->handle(utilities, FXSEL(SEL_UPDATE, utilities->getSelector()), NULL);
        assert(!utilities->isEnabled());
        FXMenuCommand* unmatched = dynamic_cast<FXMenuCommand*>(customMenu->getFirst()->getNext()->getNext()->getNext());
        assert(unmatched && unmatched->getText() == "Unmatched");
        unmatched->getTarget()->handle(unmatched, FXSEL(SEL_UPDATE, unmatched->getSelector()), NULL);
        assert(!unmatched->isEnabled());
    }
    puts("PASS: top-level Custom Actions menu retains all configured groups/actions, disables inapplicable entries, and includes Edit");

    std::vector<FXToolBar*> bars = widgets<FXToolBar>(window);
    assert(bars.size() >= 6);
    FXToolBar* custom = NULL;
    for (unsigned i = 0; i < bars.size(); ++i)
    {
        std::vector<FXLabel*> labels = widgets<FXLabel>(bars[i]);
        for (unsigned n = 0; n < labels.size(); ++n) { assert(labels[n]->getText() != "Custom:"); }
        std::vector<FXMenuButton*> buttons = widgets<FXMenuButton>(bars[i]);
        for (unsigned n = 0; n < buttons.size(); ++n)
        { if (buttons[n]->getText() == "Utilities") { custom = bars[i]; } }
    }
    assert(custom);
    std::vector<FXMenuButton*> menuButtons = widgets<FXMenuButton>(custom);
    std::vector<FXMenuButton*> folders;
    for (unsigned i = 0; i < menuButtons.size(); ++i)
    { if (menuButtons[i]->getText().find("Utilities") == 0) { folders.push_back(menuButtons[i]); } }
    assert(folders.size() == 1);
    folders[0]->getTarget()->handle(folders[0], FXSEL(SEL_UPDATE, folders[0]->getSelector()), NULL);
    assert(!folders[0]->isEnabled());
    select(left);
    folders[0]->setFocus();
    assert(left->getNumSelectedItems() == 2);
    folders[0]->getTarget()->handle(folders[0], FXSEL(SEL_UPDATE, folders[0]->getSelector()), NULL);
    assert(folders[0]->isEnabled());
    custom->layout();
    FXButton* editorButton = NULL;
    for (FXButton* button : widgets<FXButton>(custom))
    { if (button->getTipText() == "Edit Custom Actions") { editorButton = button; } }
    assert(editorButton && editorButton->getX() > folders[0]->getX());
    assert(editorButton->getText().empty() && editorButton->getIcon() &&
           editorButton->getIcon() != minirunicon);
    assert(editorButton->getIcon() == miniprefsicon);
    assert(editorButton->getTarget() == actions && editorButton->getSelector() == CustomActionsUI::ID_EDIT);
    assert(editorButton->getX() + editorButton->getWidth() >= custom->getWidth() - 8);
    auto rebuiltFolder = [&]()
    {
        // The menu command saves the setting before FOX replaces the clicked button at idle.
        assert(waitFor(app, [&] { return !app.hasChore(actions, CustomActionsUI::ID_REBUILD); }));
        const auto buttons = folderButtons(custom);
        assert(buttons.size() == 1 && buttons.front()->getTipText() == "Utilities");
        return buttons.front();
    };
    ToolbarMenuAutomation iconsOnly(app, "Icons Only", "Icons and Titles", "Small Icons (16 px)");
    iconsOnly.choose(editorButton);
    for (FXMenuPane* menu : widgets<FXMenuPane>(app.getRootWindow())) { assert(!menu->shown()); }
    assert(app.reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 0) == 1);
    FXMenuButton* iconOnlyFolder = rebuiltFolder();
    assert(iconOnlyFolder->getText().empty() && iconOnlyFolder->getIcon());
    // Right-clicking an action button reaches the same menu through the action menu target
    ToolbarMenuAutomation titlesOnly(app, "Titles Only", "Icons Only", "Small Icons (16 px)");
    titlesOnly.choose(iconOnlyFolder);
    assert(app.reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 0) == 2);
    FXMenuButton* titleOnlyFolder = rebuiltFolder();
    assert(titleOnlyFolder->getText() == "Utilities" && !titleOnlyFolder->getIcon());
    ToolbarMenuAutomation largeIcons(app, "Large Icons (32 px)", "Titles Only", "Small Icons (16 px)");
    largeIcons.choose(custom, custom->getWidth() / 2, custom->getHeight() - 2);
    assert(xf_toolbariconsize(&app, "customtoolbariconsize") == 32);
    rebuiltFolder();
    actions->handle(NULL, FXSEL(SEL_COMMAND, CustomActionsUI::ID_STYLE_BOTH), NULL);
    actions->handle(NULL, FXSEL(SEL_COMMAND, CustomActionsUI::ID_SIZE_16), NULL);
    FXMenuButton* labeledFolder = rebuiltFolder();
    assert(app.reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 1) == 0);
    assert(xf_toolbariconsize(&app, "customtoolbariconsize") == 16);
    assert(labeledFolder->getText() == "Utilities" && labeledFolder->getIcon());
    DismissDialog editFromToolbar(app, "Custom Actions", "Cancel");
    app.addTimeout(&editFromToolbar, 1, 200);
    click(custom, "Edit Custom Actions");
    assert(left->getNumSelectedItems() == 2);
    puts("PASS: custom toolbar keeps labeled actions, live applicability, show/hide and rightmost Settings editor; ignores old size/display overrides; right-click menu sets icons/titles/both and size");
    ctx = actions->context();
    actions->run(2, ctx);
    pump(app, 600);
    std::string expected;
    for (unsigned n = 0; n < ctx.paths.size(); ++n) { expected += ctx.paths[n].text(); expected += '\0'; }
    assert(read(fixture + "/observed") == expected);
    std::vector<CommandWindow*> outputs = widgets<CommandWindow>(app.getRootWindow());
    assert(outputs.empty());
    puts("PASS: normal successful action launches silently and destroys its hidden output window");
    actions->model.items[2].showOutput = true;
    actions->run(2, ctx); pump(app, 600);
    outputs = widgets<CommandWindow>(app.getRootWindow());
    assert(outputs.size() == 1);
    finishCommand(app, outputs[0]);
    std::vector<FXText*> texts = widgets<FXText>(outputs[0]);
    if (texts.size() == 1 && texts[0]->getText().find("Custom action exit status: 0") < 0)
    { fprintf(stderr, "Captured command output:\n%s\n", texts[0]->getText().text()); }
    assert(texts.size() == 1 && texts[0]->getText().find("Custom action exit status: 0") >= 0);
    outputs[0]->onCmdClose(NULL, 0, NULL);
    actions->model.items[2].showOutput = false;
    actions->model.items[2].command = "command-that-does-not-exist-for-swordfish";
    actions->run(2, ctx);
    outputs = widgets<CommandWindow>(app.getRootWindow());
    assert(outputs.size() == 1 && !outputs[0]->shown());
    usleep(200000);
    window->onSigHarvest(NULL, 0, NULL);
    pump(app, 600);
    outputs = widgets<CommandWindow>(app.getRootWindow()); assert(outputs.size() == 1);
    finishCommand(app, outputs[0]);
    assert(outputs[0]->shown());
    texts = widgets<FXText>(outputs[0]);
    assert(texts[0]->getText().find("Custom action exit status: 127") >= 0);
    outputs[0]->onCmdClose(NULL, 0, NULL);
    actions->model.items[2].command = "exit 7";
    actions->run(2, ctx); pump(app, 600);
    outputs = widgets<CommandWindow>(app.getRootWindow());
    assert(outputs.size() == 1 && outputs[0]->shown());
    assert(widgets<FXText>(outputs[0])[0]->getText().find("Custom action exit status: 7") >= 0);
    outputs[0]->onCmdClose(NULL, 0, NULL);
    actions->model.items[2].command = model.items[2].command;
    assert(left->getNumSelectedItems() == 2);
    puts("PASS: host-safe execution receives exact quoted multi-selection; command errors and exit status visible; selection retained");

    actions->model.items[2].confirm = true;
    DismissDialog cancelConfirmation(app, "Confirm Custom Action", "&Cancel");
    app.addTimeout(&cancelConfirmation, 1, 30);
    actions->run(2, ctx);
    assert(widgets<CommandWindow>(app.getRootWindow()).empty());
    actions->model.items[2].confirm = false;
    actions->model.items[2].terminal = true;
    actions->model.items[2].showOutput = true;
    app.reg().writeStringEntry("PROGS", "xterm", (fixture + "/../fake-terminal").text());
    actions->run(2, ctx); pump(app, 300);
    outputs = widgets<CommandWindow>(app.getRootWindow()); assert(outputs.size() == 1);
    finishCommand(app, outputs[0]);
    texts = widgets<FXText>(outputs[0]);
    assert(texts[0]->getText().find("Custom action exit status: 0") >= 0 &&
           texts[0]->getText().find("Press Enter to close") >= 0);
    outputs[0]->onCmdClose(NULL, 0, NULL);
    actions->model.items[2].terminal = false;
    actions->model.items[2].showOutput = false;
    puts("PASS: confirmation cancellation prevents execution; configured-terminal argument path runs and retains visible completion status");

    {
        CustomAction legacy = actions->model.items[2];
        FXString executable = fixture + "/program '$(literal) name";
        FXString cwd = fixture + "/cwd '$(literal) name";
        assert(mkdir(cwd.text(), 0700) == 0);
        {
            std::ofstream script(executable.text());
            script << "#!/bin/sh\nprintf '%s\\n' \"$PWD\"\nprintf '%s\\0' \"$@\"\n";
        }
        assert(chmod(executable.text(), 0700) == 0);
        CustomAction& action = actions->model.items[2];
        action.programMode = true; action.program = executable; action.workingDirectory = cwd;
        action.parameters = "%F %c > %p/program-observed";
        actions->run(2, ctx); pump(app, 600);
        std::string expected = cwd.text(); expected += '\n';
        for (const FXString& path : ctx.paths) { expected += path.text(); expected += '\0'; }
        expected += '2'; expected += '\0';
        assert(read(fixture + "/program-observed") == expected);
        assert(widgets<CommandWindow>(app.getRootWindow()).empty());
        DismissDialog missingProgram(app, "Cannot Run Custom Action", "&OK");
        action.program = fixture + "/missing-program";
        app.addTimeout(&missingProgram, 1, 20); actions->run(2, ctx);
        assert(widgets<CommandWindow>(app.getRootWindow()).empty());
        action.program = executable; action.workingDirectory = fixture + "/missing-cwd";
        DismissDialog missingDirectory(app, "Cannot Run Custom Action", "&OK");
        app.addTimeout(&missingDirectory, 1, 20); actions->run(2, ctx);
        assert(widgets<CommandWindow>(app.getRootWindow()).empty());
        actions->model.items[2] = legacy;
        assert(unlink(executable.text()) == 0 && rmdir(cwd.text()) == 0);
    }
    puts("PASS: program-mode execution safely handles hostile executable/cwd paths and parameters; missing executable/cwd errors are visible");

    EditorAutomation automation(app, fixture + "/large.png");
    app.addTimeout(&automation, 1, 30);
    actions->handle(NULL, FXSEL(SEL_COMMAND, CustomActionsUI::ID_EDIT), NULL);
    assert(actions->model.items.size() == 9);
    const CustomAction* addedFolder = NULL; const CustomAction* addedAction = NULL;
    for (unsigned i = 0; i < actions->model.items.size(); ++i)
    {
        if (actions->model.items[i].name == "Added folder") { addedFolder = &actions->model.items[i]; }
        if (actions->model.items[i].name == "Added action") { addedAction = &actions->model.items[i]; }
    }
    assert(addedFolder && addedAction && addedFolder->toolbar && addedAction->toolbar && addedAction->background &&
           addedAction->showOutput && addedFolder->icon != fixture + "/large.png" &&
           addedAction->icon != addedFolder->icon &&
           addedAction->parent == addedFolder->id && !addedAction->programMode && addedAction->program.empty() &&
           addedAction->parameters.empty() && addedAction->workingDirectory == "%o" &&
           addedAction->command == "printf '%%s\\n' %p");
    const FXString actionsRoot = bundle + "/swordfish/custom-actions";
    CustomActions persisted; FXString warnings;
    assert(persisted.loadDirectory(actionsRoot, error, warnings) && persisted.items.size() == 9);
    assert(addedFolder->icon.left(actionsRoot.length() + 1) == actionsRoot + "/" &&
           addedAction->icon.left(actionsRoot.length() + 1) == actionsRoot + "/");
    assert(read(addedFolder->icon) == read(fixture + "/large.png") &&
           read(addedAction->icon) == read(fixture + "/large.png"));
    CustomActions reread;
    assert(reread.loadDirectory(actionsRoot, error, warnings) && reread.items == persisted.items);
    puts("PASS: single command/cwd fields and Browse controls, no preview or mode switch, toolbar option on Appearance Conditions, scrolling legend, Basic/Appearance tabs, icon bounds, toolbar/output flags, Save and disk reload");
    puts("PASS: maximizable categorized system-icon grid, single scrollable page with filter icon, lazy loading on scroll and select; normal image chooser with live left preview, invalid-image errors, cancel and No Icon routes");
    DismissDialog cancelEditor(app, "Custom Actions", "Cancel");
    app.addTimeout(&cancelEditor, 1, 30);
    actions->handle(NULL, FXSEL(SEL_COMMAND, CustomActionsUI::ID_EDIT), NULL);
    assert(actions->model.items.size() == 9);
    assert(reread.loadDirectory(actionsRoot, error, warnings) && reread.items.size() == 9);
    puts("PASS: editor Cancel leaves persisted actions unchanged");
    {
        const FXString appRun = FXPath::directory(prefix) + "/AppRun";
        const FXString integrationIcons = prefix + "/share/icons/hicolor/scalable/apps";
        assert(xf_mkpath(integrationIcons.text(), 0700) == 0);
        assert(FXFile::copy(fixture + "/wide.svg", integrationIcons + "/swordfish.svg"));
        {
            std::ofstream launcher(appRun.text());
            launcher << "#!/bin/sh\nexit 0\n";
            assert(launcher.good());
        }
        assert(chmod(appRun.text(), 0700) == 0);
        const char* previousPortableValue = getenv("SWORDFISH_PORTABLE");
        const bool hadPortable = previousPortableValue != NULL;
        const FXString previousPortable = previousPortableValue ? previousPortableValue : "";
        assert(getenv("SWORDFISH_HOST_PATH"));
        const FXString previousHostPath = getenv("SWORDFISH_HOST_PATH");
        assert(setenv("SWORDFISH_HOST_PATH", (homedir + "/.local/bin:/usr/bin:/bin").text(), 1) == 0);
        assert(setenv("SWORDFISH_PORTABLE", "1", 1) == 0);
        SystemIntegration::Selection integration;
        integration.desktopShortcut = integration.applicationsMenu = integration.commandSymlink = true;
        integration.commandPath = (homedir + "/.local/bin/swordfish").text();
        std::string integrationError, integrationWarning;
        assert(SystemIntegration::applySelection(integration, integrationError, integrationWarning));
        if (hadPortable)
            assert(setenv("SWORDFISH_PORTABLE", previousPortable.text(), 1) == 0);
        else
            assert(unsetenv("SWORDFISH_PORTABLE") == 0);
        const FXString desktopPath = homedir + "/Desktop/Swordfish.desktop";
        const FXString menuPath = host + "/applications/swordfish.desktop";
        const FXString statePath = fixture + "/host-config/swordfish/system-integration.state";
        auto fileState = [](const FXString& path)
        {
            struct stat info;
            assert(lstat(path.text(), &info) == 0);
            return info;
        };
        auto unchanged = [&](const FXString& path, const struct stat& initial)
        {
            struct stat current = fileState(path);
            assert(current.st_dev == initial.st_dev && current.st_ino == initial.st_ino &&
                   current.st_mode == initial.st_mode && current.st_size == initial.st_size &&
                   current.st_mtim.tv_sec == initial.st_mtim.tv_sec &&
                   current.st_mtim.tv_nsec == initial.st_mtim.tv_nsec &&
                   current.st_ctim.tv_sec == initial.st_ctim.tv_sec &&
                   current.st_ctim.tv_nsec == initial.st_ctim.tv_nsec);
        };
        const struct stat originalDesktopState = fileState(desktopPath);
        const struct stat originalMenuState = fileState(menuPath);
        const struct stat originalIntegrationState = fileState(statePath);
        std::ifstream desktopFile(desktopPath.text());
        const std::string originalDesktop((std::istreambuf_iterator<char>(desktopFile)),
                                           std::istreambuf_iterator<char>());
        PreferencesBox preferences(window);
        FXGroupBox* toolbarIcons = NULL;
        for (FXGroupBox* group : widgets<FXGroupBox>(&preferences))
            if (group->getText() == "Custom Tool Bar") { toolbarIcons = group; }
        assert(toolbarIcons);
        std::vector<FXRadioButton*> radios = widgets<FXRadioButton>(toolbarIcons);
        assert(radios.size() == 6 && widgets<FXListBox>(toolbarIcons).empty());
        std::vector<FXRadioButton*> sizes(radios.begin(), radios.begin() + 3);
        std::vector<FXRadioButton*> styles(radios.begin() + 3, radios.end());
        assert(styles[0]->getText() == "Icons and titles" && styles[1]->getText() == "Icons" &&
               styles[2]->getText() == "Titles");
        FXuint savedStyle = preferences.getApp()->reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 0);
        for (FXuint i = 0; i < 3; ++i) { assert(styles[i]->getCheck() == (i == savedStyle)); }
        assert(sizes[0]->getText() == "16 px" && sizes[1]->getText() == "24 px" &&
               sizes[2]->getText() == "32 px");
        std::vector<FXTabItem*> tabs = widgets<FXTabItem>(&preferences);
        bool customTab = false;
        for (FXTabItem* tab : tabs) { if (tab->getText() == "Custom Actions") { customTab = true; } }
        assert(customTab);
        DismissDialog cancelPreferencesEditor(app, "Custom Actions", "Cancel");
        app.addTimeout(&cancelPreferencesEditor, 1, 30);
        click(&preferences, "Edit Custom Actions...");
        assert(actions->model.items.size() == 9);

        auto checkToolbarIcons = [&](FXint size)
        {
            const FXint side = minirunicon->getHeight() * size / 16;
            FXIcon* folderIcon = NULL;
            for (FXMenuButton* button : folderButtons(custom))
                if (button->getText() == "Utilities") { folderIcon = button->getIcon(); }
            FXIcon* actionIcon = NULL;
            FXIcon* editorIcon = NULL;
            for (FXButton* button : widgets<FXButton>(custom))
            {
                if (button->getText() == "Background") { actionIcon = button->getIcon(); }
                if (button->getTipText() == "Edit Custom Actions") { editorIcon = button->getIcon(); }
            }
            assert(folderIcon && actionIcon && editorIcon);
            if (folderIcon->getWidth() != side || folderIcon->getHeight() != side / 2)
                fprintf(stderr, "Folder icon at size %d: %dx%d, expected %dx%d\n", size,
                        folderIcon->getWidth(), folderIcon->getHeight(), side, side / 2);
            assert(folderIcon->getWidth() == side && folderIcon->getHeight() == side / 2);
            assert(actionIcon->getWidth() == side && actionIcon->getHeight() == side / 2);
            assert(editorIcon->getWidth() == miniprefsicon->getWidth() * size / 16);
            assert(editorIcon->getHeight() == miniprefsicon->getHeight() * size / 16);
            assert(actions->icon(0)->getWidth() == minirunicon->getHeight());
            assert(actions->icon(0)->getHeight() == minirunicon->getHeight() / 2);
            bool originalBack = false;
            for (FXToolBar* toolbar : widgets<FXToolBar>(window))
                for (FXButton* button : widgets<FXButton>(toolbar))
                    if (FXSELID(button->getSelector()) == XFileExplorer::ID_DIR_BACK)
                        originalBack = button->getIcon() == minidirbackicon;
            assert(originalBack);
        };
        checkToolbarIcons(16);

        ToolbarSizePreferenceAutomation cancelSize(preferences, 0, 2, false);
        app.addTimeout(&cancelSize, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 0);
        assert(xf_toolbariconsize(&app, "customtoolbariconsize") == 16);
        checkToolbarIcons(16);

        for (FXint choice : {1, 2, 0})
        {
            const FXint previous = choice == 1 ? 0 : choice == 2 ? 1 : 2;
            const FXint size = 16 + choice * 8;
            ToolbarSizePreferenceAutomation changeSize(preferences, previous, choice, true);
            app.addTimeout(&changeSize, 1, 30);
            assert(preferences.execute(PLACEMENT_OWNER) == 1);
            assert(xf_toolbariconsize(&app, "customtoolbariconsize") == size);
            FXRegistry settingsOnDisk(app.getAppName(), app.getVendorName());
            assert(settingsOnDisk.read());
            assert(settingsOnDisk.readIntEntry("SETTINGS", "customtoolbariconsize", 0) == size);
            checkToolbarIcons(size);
            unchanged(desktopPath, originalDesktopState);
            unchanged(menuPath, originalMenuState);
            unchanged(statePath, originalIntegrationState);
        }
        {
            std::ofstream modified(desktopPath.text(), std::ios::app);
            modified << "\n# Desktop environment metadata\n";
            assert(modified.good());
        }
        ToolbarSizePreferenceAutomation iconsStyle(preferences, 0, 0, true, true, 1);
        app.addTimeout(&iconsStyle, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 1);
        assert(app.reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 0) == 1);
        for (FXMenuButton* button : folderButtons(custom)) { assert(button->getText().empty()); }
        ToolbarSizePreferenceAutomation bothStyle(preferences, 0, 0, true, true, 0);
        app.addTimeout(&bothStyle, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 1);
        assert(app.reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 1) == 0);
        checkToolbarIcons(16);
        const struct stat modifiedDesktopState = fileState(desktopPath);
        // A launcher the desktop has reformatted is still recognised as Swordfish's own
        ToolbarSizePreferenceAutomation sizeWithModifiedLauncher(preferences, 0, 1, true);
        app.addTimeout(&sizeWithModifiedLauncher, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 1);
        assert(xf_toolbariconsize(&app, "customtoolbariconsize") == 24);
        checkToolbarIcons(24);
        unchanged(desktopPath, modifiedDesktopState);
        unchanged(menuPath, originalMenuState);
        unchanged(statePath, originalIntegrationState);
        {
            std::ofstream unrelated(desktopPath.text());
            unrelated << "[Desktop Entry]\nType=Application\nName=Other Program\nExec=other\n";
            assert(unrelated.good());
        }
        const struct stat unrelatedDesktopState = fileState(desktopPath);
        ToolbarSizePreferenceAutomation sizeWithUnrelatedLauncher(preferences, 1, 0, true, false);
        app.addTimeout(&sizeWithUnrelatedLauncher, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 1);
        assert(xf_toolbariconsize(&app, "customtoolbariconsize") == 16);
        checkToolbarIcons(16);
        unchanged(desktopPath, unrelatedDesktopState);
        unchanged(menuPath, originalMenuState);
        unchanged(statePath, originalIntegrationState);
        {
            std::ofstream restored(desktopPath.text());
            restored << originalDesktop;
            assert(restored.good());
        }
        puts("PASS: 16/24/32 px radio buttons are exclusive; toolbar saves leave integrated launchers and ownership state untouched, a desktop-reformatted launcher stays recognised and an unrelated one locks only the integration controls");

        assert(!app.reg().readUnsignedEntry("SETTINGS", "show_pathlinker", false));
        checkAddressBarMode(left, false);
        checkAddressBarMode(right, false);
        AddressModePreferenceAutomation cancelAddress(preferences, 0, 1, false);
        app.addTimeout(&cancelAddress, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 0);
        assert(!app.reg().readUnsignedEntry("SETTINGS", "show_pathlinker", false));

        AddressModePreferenceAutomation saveAddress(preferences, 0, 1, true);
        app.addTimeout(&saveAddress, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 1);
        assert(app.reg().readUnsignedEntry("SETTINGS", "show_pathlinker", false));
        FXRegistry settingsOnDisk(app.getAppName(), app.getVendorName());
        assert(settingsOnDisk.read());
        assert(settingsOnDisk.readUnsignedEntry("SETTINGS", "show_pathlinker", false));
        checkAddressBarMode(left, true);
        checkAddressBarMode(right, true);

        AddressModePreferenceAutomation cancelText(preferences, 1, 0, false);
        app.addTimeout(&cancelText, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 0);
        assert(app.reg().readUnsignedEntry("SETTINGS", "show_pathlinker", false));

        AddressModePreferenceAutomation saveText(preferences, 1, 0, true);
        app.addTimeout(&saveText, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 1);
        assert(!app.reg().readUnsignedEntry("SETTINGS", "show_pathlinker", true));
        FXRegistry textSettingsOnDisk(app.getAppName(), app.getVendorName());
        assert(textSettingsOnDisk.read());
        assert(!textSettingsOnDisk.readUnsignedEntry("SETTINGS", "show_pathlinker", true));
        checkAddressBarMode(left, false);
        checkAddressBarMode(right, false);

        // The pencil switch changes only its own panel and leaves the Preferences default alone
        left->onCmdTogglePathMode(NULL, 0, NULL);
        pump(app, 100);
        assert(!app.reg().readUnsignedEntry("SETTINGS", "show_pathlinker", true));
        assert(app.reg().readUnsignedEntry("LEFT PANEL", "show_pathlinker", false));
        checkAddressBarMode(left, true);
        checkAddressBarMode(right, false);
        right->onCmdTogglePathMode(NULL, 0, NULL);
        pump(app, 100);
        checkAddressBarMode(left, true);
        checkAddressBarMode(right, true);
        right->onCmdTogglePathMode(NULL, 0, NULL);
        pump(app, 100);
        checkAddressBarMode(left, true);
        checkAddressBarMode(right, false);
        AddressModePreferenceAutomation unchangedDefault(preferences, 0, 0, false);
        app.addTimeout(&unchangedDefault, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 0);
        // A new default resets both panels' switch choices
        AddressModePreferenceAutomation newDefault(preferences, 0, 1, true);
        app.addTimeout(&newDefault, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 1);
        pump(app, 100);
        assert(!app.reg().existingEntry("LEFT PANEL", "show_pathlinker"));
        assert(!app.reg().existingEntry("RIGHT PANEL", "show_pathlinker"));
        checkAddressBarMode(left, true);
        checkAddressBarMode(right, true);
        AddressModePreferenceAutomation textDefault(preferences, 1, 0, true);
        app.addTimeout(&textDefault, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 1);
        pump(app, 100);
        checkAddressBarMode(left, false);
        checkAddressBarMode(right, false);
        puts("PASS: named address mode choices, cancel, saved preference, panel refresh, per-panel switches and default reset");
        RemoveIntegrationPreferenceAutomation cancelRemoval(preferences, false);
        app.addTimeout(&cancelRemoval, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 0);
        SystemIntegration::Selection reloadedIntegration;
        assert(SystemIntegration::readSelection(reloadedIntegration, integrationError));
        assert(reloadedIntegration.desktopShortcut && reloadedIntegration.applicationsMenu &&
               reloadedIntegration.commandSymlink);
        RemoveIntegrationPreferenceAutomation removeIntegration(preferences, true);
        app.addTimeout(&removeIntegration, 1, 30);
        assert(preferences.execute(PLACEMENT_OWNER) == 1);
        assert(SystemIntegration::readSelection(reloadedIntegration, integrationError));
        assert(!reloadedIntegration.desktopShortcut && !reloadedIntegration.applicationsMenu &&
               !reloadedIntegration.commandSymlink);
        assert(!FXStat::exists(desktopPath) && !FXStat::exists(menuPath) && !FXStat::exists(statePath));
        assert(setenv("SWORDFISH_HOST_PATH", previousHostPath.text(), 1) == 0);
        puts("PASS: explicit integration changes still confirm and apply; Cancel leaves launchers installed");
    }
    puts("PASS: Preferences Custom Actions editor and custom toolbar sizes apply, persist and cancel without changing menus or main toolbars");
    {
        // An older program/parameters action must open as one command and stay unchanged
        for (CustomAction& action : actions->model.items)
            if (action.name == "Record")
            {
                action.programMode = true; action.program = "/usr/bin/printf";
                action.parameters = "'%%s\\n' %F"; action.command = "  printf 'legacy unchanged'  ";
            }
        assert(actions->model.validate(error));
        FXString saveWarnings;
        assert(actions->saveStorage(actions->model, error, saveWarnings));
        std::vector<CustomAction> baseline = actions->model.items;
        UnsavedAutomation dirty(app, false);
        app.addTimeout(&dirty, 1, 10);
        actions->handle(NULL, FXSEL(SEL_COMMAND, CustomActionsUI::ID_EDIT), NULL);
        assert(actions->model.items == baseline);
        CustomActions saved;
        assert(saved.loadDirectory(actionsRoot, error, warnings) && saved.items == baseline);
        UnsavedAutomation duplicate(app, true);
        app.addTimeout(&duplicate, 1, 10);
        actions->handle(NULL, FXSEL(SEL_COMMAND, CustomActionsUI::ID_EDIT), NULL);
        assert(actions->model.items.size() == baseline.size() + 1);
        const CustomAction* original = NULL;
        for (const CustomAction& action : actions->model.items)
            if (action.name == "Record") { original = &action; break; }
        assert(original);
        const CustomAction* copy = NULL;
        for (const CustomAction& action : actions->model.items)
            if (action.name == "Record (copy)") { copy = &action; }
        assert(copy && copy->id != original->id);
        CustomAction expected = *original;
        expected.id = copy->id; expected.name = copy->name;
        expected.storagePath = copy->storagePath; expected.order = copy->order;
        assert(*copy == expected);
        assert(saved.loadDirectory(actionsRoot, error, warnings) && saved.items == actions->model.items);
    }
    puts("PASS: Duplicate Action selection/save/reload; properties/editor meaningful dirty comparisons; Cancel/Escape/X Keep editing/Discard");
    {
        const FXString source = fixture + "/portable-source/portable-data";
        const FXString destination = fixture + "/portable-destination/portable-data";
        const FXString first = fixture + "/action-icons-one/same icon.png";
        const FXString second = fixture + "/action-icons-two/same icon.png";
        const FXString jpeg = fixture + "/action-icons-one/legacy image.jpg";
        const FXString xpm = fixture + "/action-icons-one/legacy image.xpm";
        assert(xf_mkpath((source + "/config").text(), 0700) == 0);
        assert(xf_mkpath(FXPath::directory(destination).text(), 0700) == 0);
        assert(xf_mkpath(FXPath::directory(first).text(), 0700) == 0);
        assert(xf_mkpath(FXPath::directory(second).text(), 0700) == 0);
        assert(FXFile::copy(fixture + "/large.png", first));
        assert(FXFile::copy(fixture + "/wide.jpg", jpeg));
        assert(FXFile::copy(fixture + "/small.xpm", xpm));
        {
            std::vector<FXColor> pixels(4, FXRGB(30, 80, 200));
            FXPNGIcon square(&app);
            square.setData(pixels.data(), IMAGE_KEEP, 2, 2);
            FXFileStream stream;
            assert(stream.open(second, FXStreamSave) && square.savePixels(stream));
            stream.close();
        }
        assert(setenv("SWORDFISH_PORTABLE", "1", 1) == 0);
        assert(setenv("SWORDFISH_PORTABLE_DATA", source.text(), 1) == 0);
        xdgconfighome = source + "/config";
        CustomActions legacy;
        legacy.items.push_back(node("legacy-folder", "Legacy folder", CustomAction::FOLDER));
        legacy.items.push_back(node("legacy-action", "Legacy action", CustomAction::ACTION, "legacy-folder"));
        legacy.items.push_back(node("legacy-second", "Second image", CustomAction::ACTION));
        legacy.items.push_back(node("legacy-named", "Named icon", CustomAction::ACTION));
        legacy.items.push_back(node("legacy-jpeg", "JPEG icon", CustomAction::ACTION));
        legacy.items.push_back(node("legacy-xpm", "XPM icon", CustomAction::ACTION));
        legacy.items[0].icon = first;
        legacy.items[1].icon = first;
        legacy.items[2].icon = second;
        legacy.items[3].icon = "theme:swordfish-fixture-application";
        legacy.items[4].icon = jpeg;
        legacy.items[5].icon = xpm;
        assert(legacy.validate(error));
        legacy.save(app.reg());
        app.reg().writeStringEntry("CUSTOM ACTIONS", "item0.future-field", "keep unknown entry");
        assert(app.reg().write());
        assert(read(source + "/config/swordfish/xferc").find("[CUSTOM ACTIONS]") != std::string::npos);

        CustomActions started;
        {
            std::vector<FXDockSite*> docks = widgets<FXDockSite>(window);
            assert(!docks.empty());
            FXMenuPane tools(window);
            FXMenuBar bar(window, LAYOUT_SIDE_TOP);
            CustomActionsUI portable(window, docks[0], &tools, &bar);
            started = portable.model;
        }
        assert(FXFile::copyFiles(source, destination, false));
        assert(rename(source.text(), (source + "-unavailable").text()) == 0);
        assert(rename(first.text(), (first + ".unavailable").text()) == 0);
        assert(rename(second.text(), (second + ".unavailable").text()) == 0);
        assert(rename(jpeg.text(), (jpeg + ".unavailable").text()) == 0);
        assert(rename(xpm.text(), (xpm + ".unavailable").text()) == 0);
        assert(setenv("SWORDFISH_PORTABLE_DATA", destination.text(), 1) == 0);
        xdgconfighome = destination + "/config";
        FXRegistry relocated(app.getAppName(), app.getVendorName());
        CustomActions loaded;
        assert(relocated.read() && loaded.loadDirectory(destination + "/custom-actions", error, warnings));
        CustomActions backup;
        assert(backup.load(relocated, error) && backup.items == legacy.items);
        assert(FXString(relocated.readStringEntry("CUSTOM ACTIONS", "item0.future-field", "")) ==
               "keep unknown entry");
        assert(loaded.items.size() == started.items.size() && loaded.items.size() == legacy.items.size());
        for (unsigned i = 0; i < loaded.items.size(); ++i)
        {
            CustomAction expected = started.items[i];
            expected.storagePath = loaded.items[i].storagePath;
            expected.order = loaded.items[i].order;
            expected.icon = loaded.items[i].icon;
            assert(loaded.items[i] == expected);
        }
        static_cast<FXSettings&>(app.reg()) = static_cast<FXSettings&>(relocated);
        {
            std::vector<FXDockSite*> docks = widgets<FXDockSite>(window);
            assert(!docks.empty());
            FXMenuPane tools(window);
            FXMenuBar bar(window, LAYOUT_SIDE_TOP);
            CustomActionsUI moved(window, docks[0], &tools, &bar);
            assert(moved.model.items == loaded.items);
            assert(moved.icon(0) != minifoldericon && moved.icon(2) != minirunicon);
            assert(moved.icon(4) != minirunicon && moved.icon(5) != minirunicon);
            assert(!app.hasChore(&moved, CustomActionsUI::ID_ICON_WARNING));
        }
        puts("PASS: custom action definitions persist when the complete portable profile moves");
        FXIcon* wide = loadCustomActionIcon(&app, loaded.items[0].icon, 32);
        FXIcon* square = loadCustomActionIcon(&app, loaded.items[2].icon, 32);
        FXIcon* movedJpeg = loadCustomActionIcon(&app, loaded.items[4].icon, 32);
        FXIcon* movedXpm = loadCustomActionIcon(&app, loaded.items[5].icon, 32);
        assert(wide && square && wide->getWidth() == 2 * wide->getHeight() &&
               square->getWidth() == square->getHeight() && movedJpeg && movedXpm);
        delete wide;
        delete square;
        delete movedJpeg;
        delete movedXpm;
        assert(loaded.items[0].icon != loaded.items[1].icon &&
               read(loaded.items[0].icon) == read(loaded.items[1].icon) &&
               loaded.items[0].icon != loaded.items[2].icon &&
               loaded.items[3].icon == legacy.items[3].icon);
        puts("PASS: existing image icons migrate without collisions and survive a portable-profile move");
    }
    {
        const FXString root = fixture + "/folder-refresh/portable-data";
        const FXString storage = root + "/custom-actions";
        assert(xf_mkpath((root + "/config").text(), 0700) == 0);
        CustomActions seeded;
        seeded.items.push_back(node("existing", "Existing", CustomAction::ACTION));
        assert(seeded.saveDirectory(storage, error, warnings));
        assert(setenv("SWORDFISH_PORTABLE_DATA", root.text(), 1) == 0);
        std::vector<FXDockSite*> docks = widgets<FXDockSite>(window);
        assert(!docks.empty());
        FXMenuPane tools(window);
        FXMenuBar bar(window, LAYOUT_SIDE_TOP);
        CustomActionsUI portable(window, docks[0], &tools, &bar);
        assert(portable.model.items.size() == 1 && portable.model.items[0].name == "Existing");
        app.removeChore(&portable, CustomActionsUI::ID_NEW_ACTIONS);

        CustomActions external;
        assert(external.loadDirectory(storage, error, warnings));
        external.items.push_back(node("manual", "Manual", CustomAction::ACTION));
        assert(external.saveDirectory(storage, error, warnings));
        portable.handle(&app, FXSEL(SEL_TIMEOUT, CustomActionsUI::ID_REFRESH), NULL);
        assert(portable.model.items.size() == 2 && portable.model.items[1].name == "Manual");
        assert(app.hasChore(&portable, CustomActionsUI::ID_NEW_ACTIONS));
        app.removeChore(&portable, CustomActionsUI::ID_NEW_ACTIONS);

        external.items[0].description = "Changed outside the editor";
        assert(external.saveDirectory(storage, error, warnings));
        CustomActions edited = portable.model;
        edited.items[0].description = "Editor change";
        assert(!portable.saveStorage(edited, error, warnings) && error.contains("changed on disk"));
        CustomActions preserved;
        assert(preserved.loadDirectory(storage, error, warnings));
        assert(preserved.items[0].description == "Changed outside the editor");
    }
    puts("PASS: folder storage refresh detects new actions and refuses to overwrite edits made while the editor is open");
    {
        const FXString root = fixture + "/legacy-folder-migration/portable-data";
        const FXString oldIcon = root + "/icons/custom-actions/old.png";
        assert(xf_mkpath(FXPath::directory(oldIcon).text(), 0700) == 0);
        assert(FXFile::copy(fixture + "/large.png", oldIcon));
        CustomActions legacy;
        legacy.items.push_back(node("legacy-portable-icon", "Portable icon", CustomAction::ACTION));
        legacy.items.push_back(node("legacy-missing-icon", "Missing icon", CustomAction::ACTION));
        legacy.items[0].icon = "portable-action:old.png";
        legacy.items[1].icon = fixture + "/missing-legacy-icon.png";
        legacy.save(app.reg());
        assert(setenv("SWORDFISH_PORTABLE_DATA", root.text(), 1) == 0);
        std::vector<FXDockSite*> docks = widgets<FXDockSite>(window);
        assert(!docks.empty());
        FXMenuPane tools(window);
        FXMenuBar bar(window, LAYOUT_SIDE_TOP);
        CustomActionsUI portable(window, docks[0], &tools, &bar);
        assert(portable.model.items.size() == 2 && portable.model.items[0].name == "Portable icon" &&
               portable.model.items[1].name == "Missing icon");
        assert(read(portable.model.items[0].icon) == read(fixture + "/large.png"));
        assert(portable.model.items[1].icon.empty());
        CustomActions backup;
        assert(backup.load(app.reg(), error) && backup.items == legacy.items);
        assert(app.hasChore(&portable, CustomActionsUI::ID_STORAGE_WARNING));
        app.removeChore(&portable, CustomActionsUI::ID_STORAGE_WARNING);
    }
    puts("PASS: legacy actions migrate to per-action folders, retain the registry backup, and omit only unavailable icons");
    delete actions;
    puts("PASS: clean custom toolbar/menu/controller teardown");
    // Like the existing widget suite, exclude legacy application-global teardown.
    std::fflush(stdout);
    std::_Exit(0);
}
