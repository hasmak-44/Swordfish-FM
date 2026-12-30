#include <fx.h>
#include <FXPNGImage.h>
#include <FXJPGImage.h>
#include <FXGradientBar.h>
#include <fxkeys.h>
#include "FileList.h"
#include "XFileExplorer.h"
#include "xfeutils.h"
#include "Preferences.h"
#include "Properties.h"
#include "CommandWindow.h"
#include "KeyBindingsDialog.h"
#include "ThemeEditor.h"
#include "ColorTools.h"
#include "ColorSelector.h"
#include "BackgroundEffect.h"
#include "BackgroundImage.h"
#include "FileDialog.h"
#include "FileDict.h"
#include "FontDialog.h"
#include "InputDialog.h"
#include "ArchInputDialog.h"
#include "MessageBox.h"
#include "icons.h"
#include "lib/TestDeadline.h"
#include <cassert>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <functional>
#include <cerrno>
#include <clocale>
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

extern FXMainWindow* mainWindow;
extern FXString execpath, homedir, xdgconfighome, xdgdatahome;

class PumpTimer : public FXObject
{
    FXApp& app;
public:
    explicit PumpTimer(FXApp& application) : app(application) {}
    long handle(FXObject*, FXSelector, void*) override { app.stopModal(1); return 1; }
};

class ActionTimer : public FXObject
{
    std::function<void()> action;
public:
    explicit ActionTimer(std::function<void()> callback) : action(callback) {}
    long handle(FXObject*, FXSelector, void*) override { action(); return 1; }
};

class TabGroupNameResponder : public FXObject
{
    FXApp& app;
public:
    explicit TabGroupNameResponder(FXApp& application) : app(application) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        InputDialog* dialog = dynamic_cast<InputDialog*>(app.getModalWindow());
        if (!dialog || dialog->getTitle() != "Bookmark All Tabs as Group")
        {
            app.addTimeout(this, 1, 20);
            return 1;
        }
        dialog->setText("Regression tab group");
        dialog->handle(this, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        return 1;
    }
};

static void pump(FXApp& app)
{
    PumpTimer timer(app);
    app.addTimeout(&timer, 1, 350);
    app.runModal();
    app.flush(true);
}

static void waitForProgressiveGallery(FXApp& app, FXIconList* gallery)
{
    assert(gallery->getNumItems() == 1 && gallery->getItemText(0) == "..");
    TestDeadline ready(10000);
    while (gallery->getNumItems() != 41 || !gallery->isItemEnabled(1))
    {
        ready.check("40 progressive gallery entries and the first thumbnail");
        pump(app);
    }
}

static FXWindow* findClass(FXWindow* parent, const FXString& name)
{
    if (parent->getClassName() == name) return parent;
    for (FXWindow* child = parent->getFirst(); child; child = child->getNext())
        if (FXWindow* result = findClass(child, name)) return result;
    return NULL;
}

static FXWindow* findShownClass(FXWindow* parent, const FXString& name)
{
    if (!parent->shown()) return NULL;
    if (parent->getClassName() == name && parent->getWidth() > 1 && parent->getHeight() > 1) return parent;
    for (FXWindow* child = parent->getFirst(); child; child = child->getNext())
        if (FXWindow* result = findShownClass(child, name)) return result;
    return NULL;
}

static FXButton* findButton(FXWindow* parent, const FXString& text)
{
    FXButton* button = dynamic_cast<FXButton*>(parent);
    if (button && button->getText() == text) return button;
    for (FXWindow* child = parent->getFirst(); child; child = child->getNext())
        if (FXButton* result = findButton(child, text)) return result;
    return NULL;
}

static FXint windowXIn(FXWindow* window, FXWindow* ancestor)
{
    FXint x = 0;
    FXWindow* current = window;
    while (current && current != ancestor)
    {
        x += current->getX();
        current = current->getParent();
    }
    assert(current == ancestor);
    return x;
}

class FolderImportResponder : public FXObject
{
public:
    enum CancelMode { KEEP_IMPORTING, CANCEL_DURING_SCAN, CANCEL_AFTER_COPY };
private:
    FXApp& app;
    FXString expected;
    CancelMode cancelMode;
public:
    FXbool sawProgress = false, sawReport = false;
    FXString reportText;
    FolderImportResponder(FXApp& application, const FXString& expectedText, CancelMode cancel = KEEP_IMPORTING) :
        app(application), expected(expectedText), cancelMode(cancel) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        FXWindow* modal = app.getModalWindow();
        if (MessageBox* report = dynamic_cast<MessageBox*>(modal))
        {
            assert(report->getTitle() == "Import status" && report->getText().contains(expected));
            assert(findClass(report, "LinkText"));
            reportText = report->getText();
            sawReport = true;
            report->handle(report, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        }
        else
        {
            DialogBox* progress = dynamic_cast<DialogBox*>(modal);
            assert(progress && progress->getTitle() == "Importing folder");
            FXProgressBar* bar = dynamic_cast<FXProgressBar*>(findClass(progress, "FXProgressBar"));
            FXButton* cancel = findButton(progress, "Cancel");
            assert(bar && cancel && !findButton(progress, "OK"));
            sawProgress = true;
            if (cancelMode == CANCEL_DURING_SCAN || (cancelMode == CANCEL_AFTER_COPY && bar->getProgress() > 0))
                cancel->getTarget()->handle(cancel, FXSEL(SEL_COMMAND, cancel->getSelector()), NULL);
            app.addTimeout(this, 1, 1);
        }
        return 1;
    }
};

class ThemeExportResponder : public FXObject
{
    FXApp& app;
    FXString parent;
    std::vector<FXString> names;
    FXbool rejectFirstExisting;
    FXbool rejectedExisting = false;
    size_t nameIndex = 0;
public:
    ThemeExportResponder(FXApp& application, const FXString& destination,
                         std::vector<FXString> folderNames, FXbool rejectExisting = false) :
        app(application), parent(destination), names(std::move(folderNames)),
        rejectFirstExisting(rejectExisting) {}

    long handle(FXObject*, FXSelector, void*) override
    {
        FXWindow* modal = app.getModalWindow();
        if (InputDialog* dialog = dynamic_cast<InputDialog*>(modal))
        {
            assert(dialog->getTitle() == "Export theme folder" && nameIndex < names.size());
            dialog->setText(names[nameIndex++]);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            app.addTimeout(this, 1, 150);
        }
        else if (FileDialog* dialog = dynamic_cast<FileDialog*>(modal))
        {
            assert(dialog->getTitle() == "Choose where to export the theme folder");
            assert(dialog->getWidth() >= 960);
            dialog->setFilename(parent);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            if (rejectFirstExisting && !rejectedExisting) app.addTimeout(this, 1, 150);
        }
        else if (MessageBox* dialog = dynamic_cast<MessageBox*>(modal))
        {
            assert(rejectFirstExisting && !rejectedExisting &&
                   dialog->getText().contains("folder already exists"));
            FXButton* no = findButton(dialog, "No");
            assert(no);
            no->getTarget()->handle(no, FXSEL(SEL_COMMAND, no->getSelector()), NULL);
            rejectedExisting = true;
            app.addTimeout(this, 1, 150);
        }
        else
            assert(false);
        return 1;
    }
};

static FXListBox* findListBoxWithItem(FXWindow* parent, const FXString& text)
{
    FXListBox* list = dynamic_cast<FXListBox*>(parent);
    if (list && list->findItem(text) >= 0) return list;
    for (FXWindow* child = parent->getFirst(); child; child = child->getNext())
        if (FXListBox* result = findListBoxWithItem(child, text)) return result;
    return NULL;
}

static FXTextField* findTextFieldStartingWith(FXWindow* parent, const FXString& prefix)
{
    FXTextField* field = dynamic_cast<FXTextField*>(parent);
    if (field && field->getText().left(prefix.length()) == prefix) return field;
    for (FXWindow* child = parent->getFirst(); child; child = child->getNext())
        if (FXTextField* result = findTextFieldStartingWith(child, prefix)) return result;
    return NULL;
}

static FXint findChooserItem(FileList*, const FXString&);

static void selectChooserFiles(FileDialog* chooser, const FXString& first, const FXString& second)
{
    assert(chooser->getSelectMode() == SELECT_FILE_MULTIPLE);
    assert(chooser->shownThumbnails());
    chooser->setFilename(first);
    FileList* list = dynamic_cast<FileList*>(findClass(chooser, "FileList"));
    assert(list);
    assert(list->loadsPreviews());
    FXint firstIndex = findChooserItem(list, FXPath::name(first));
    FXint secondIndex = findChooserItem(list, FXPath::name(second));
    assert(firstIndex >= 0 && secondIndex >= 0 && firstIndex != secondIndex);
    list->selectItem(firstIndex);
    list->selectItem(secondIndex);
    assert(list->isItemSelected(firstIndex) && list->isItemSelected(secondIndex));
    std::unique_ptr<FXString[]> selected(chooser->getFilenames());
    assert(selected && selected[0] == first && selected[1] == second && selected[2].empty());
}

static void selectChooserFile(FileDialog* chooser, const FXString& path)
{
    assert(chooser->getSelectMode() == SELECT_FILE_MULTIPLE);
    assert(chooser->shownThumbnails());
    chooser->setFilename(path);
    FileList* list = dynamic_cast<FileList*>(findClass(chooser, "FileList"));
    assert(list);
    assert(list->loadsPreviews());
    FXint index = findChooserItem(list, FXPath::name(path));
    assert(index >= 0);
    list->selectItem(index);
    std::unique_ptr<FXString[]> selected(chooser->getFilenames());
    assert(selected && selected[0] == FXPath::absolute(path) && selected[1].empty());
}

static void chooseFolderInDialog(FileDialog* chooser, const FXString& path)
{
    assert(chooser->getSelectMode() == SELECT_FILE_DIRECTORY);
    chooser->setFilename(path);
    assert(chooser->getFilename() == FXPath::absolute(path));
    chooser->handle(chooser, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
}

static FXint findChooserItem(FileList* list, const FXString& name)
{
    for (FXint i = 0; i < list->getNumItems(); ++i)
        if (list->getItemFilename(i) == name) return i;
    return -1;
}

static FXLabel* findLabel(FXWindow* parent, const FXString& text)
{
    FXLabel* label = dynamic_cast<FXLabel*>(parent);
    if (label && !dynamic_cast<FXButton*>(parent) && label->getText() == text) return label;
    for (FXWindow* child = parent->getFirst(); child; child = child->getNext())
        if (FXLabel* result = findLabel(child, text)) return result;
    return NULL;
}

// Clicks a gallery tile: opens a folder or applies a graphic.
static void activateItem(FXIconList* gallery, const FXString& text)
{
    FXint index = gallery->findItem(text);
    assert(index >= 0);
    gallery->setCurrentItem(index);
    gallery->getTarget()->handle(gallery, FXSEL(SEL_COMMAND, gallery->getSelector()), (void*)(FXival)index);
}

static void clickItem(FXApp& app, FXIconList* gallery, const FXString& text)
{
    FXint index = gallery->findItem(text);
    assert(index >= 0);
    gallery->makeItemVisible(index);
    pump(app);
    FXEvent event = {};
    FXint x = gallery->getXPosition() + (index % gallery->getNumCols()) * gallery->getItemSpace() +
              gallery->getItemSpace() / 2;
    FXint y = gallery->getYPosition() + (index / gallery->getNumCols()) * gallery->getItemHeight() + 8;
    assert(x >= 0 && x < gallery->getWidth() && y >= 0 && y < gallery->getHeight());
    assert(gallery->getItemAt(x, y) == index);
    event.win_x = event.click_x = x;
    event.win_y = event.click_y = y;
    gallery->translateCoordinatesTo(event.root_x, event.root_y, app.getRootWindow(), x, y);
    event.rootclick_x = event.root_x;
    event.rootclick_y = event.root_y;
    event.code = event.click_button = 1;
    event.click_count = 1;
    gallery->handle(gallery, FXSEL(SEL_LEFTBUTTONPRESS, 0), &event);
    gallery->handle(gallery, FXSEL(SEL_LEFTBUTTONRELEASE, 0), &event);
    pump(app);
}

static void pressKey(FXIconList* gallery, FXuint code)
{
    FXEvent event;
    event.type = SEL_KEYPRESS;
    event.code = code;
    event.state = 0;
    gallery->handle(gallery, FXSEL(SEL_KEYPRESS, 0), &event);
}

static FXbool galleryFillsWidth(FXIconList* gallery)
{
    return gallery->getItemSpace() >= 108 &&
           gallery->getWidth() - gallery->getNumCols() * gallery->getItemSpace() < 40;
}

static FXbool itemShowsPixel(FXIconList* list, FXint index, FXColor color)
{
    Display* display = static_cast<Display*>(list->getApp()->getDisplay());
    XWindowAttributes attributes;
    if (!XGetWindowAttributes(display, list->id(), &attributes) || attributes.map_state != IsViewable)
        return false;
    XImage* image = XGetImage(display, list->id(), 0, 0, list->getWidth(), list->getHeight(), AllPlanes, ZPixmap);
    if (!image) return false;
    auto channel = [](unsigned long pixel, unsigned long mask) -> FXuint
    {
        unsigned int shift = 0;
        while (!(mask & 1)) { mask >>= 1; ++shift; }
        return ((pixel >> shift) & mask) * 255 / mask;
    };
    FXbool found = false;
    for (FXint y = 0; y < list->getHeight() && !found; ++y)
        for (FXint x = 0; x < list->getWidth() && !found; ++x)
            if (list->getItemAt(x, y) == index)
            {
                unsigned long pixel = XGetPixel(image, x, y);
                found = channel(pixel, image->red_mask) == FXREDVAL(color) &&
                        channel(pixel, image->green_mask) == FXGREENVAL(color) &&
                        channel(pixel, image->blue_mask) == FXBLUEVAL(color);
            }
    XDestroyImage(image);
    return found;
}

static FXbool windowShowsPixel(FXWindow* window, FXColor color)
{
    Display* display = static_cast<Display*>(window->getApp()->getDisplay());
    XWindowAttributes attributes;
    if (!XGetWindowAttributes(display, window->id(), &attributes) || attributes.map_state != IsViewable)
        return false;
    XImage* image = XGetImage(display, window->id(), 0, 0, window->getWidth(), window->getHeight(), AllPlanes, ZPixmap);
    if (!image) return false;
    auto channel = [](unsigned long pixel, unsigned long mask) -> FXuint
    {
        unsigned int shift = 0;
        while (!(mask & 1)) { mask >>= 1; ++shift; }
        return ((pixel >> shift) & mask) * 255 / mask;
    };
    FXbool found = false;
    for (FXint y = 0; y < window->getHeight() && !found; ++y)
        for (FXint x = 0; x < window->getWidth() && !found; ++x)
        {
            unsigned long pixel = XGetPixel(image, x, y);
            found = channel(pixel, image->red_mask) == FXREDVAL(color) &&
                    channel(pixel, image->green_mask) == FXGREENVAL(color) &&
                    channel(pixel, image->blue_mask) == FXBLUEVAL(color);
        }
    XDestroyImage(image);
    return found;
}

static FXbool sampleBackground(FXWindow* window, FXColor& color)
{
    FXImage image(window->getApp(), NULL, IMAGE_KEEP, 1, 1);
    image.create();
    FXbool drawn = false;
    {
        FXDCWindow dc(&image);
        drawn = drawBackgroundImage(window, dc, 0, 0, 1, 1);
    }
    if (!drawn) return false;
    image.restore();
    color = image.getData()[0];
    return true;
}

static std::vector<unsigned long> windowPixels(FXWindow* window)
{
    Display* display = static_cast<Display*>(window->getApp()->getDisplay());
    XSync(display, False);
    std::vector<unsigned long> pixels;
    XImage* image = XGetImage(display, window->id(), 0, 0, window->getWidth(), window->getHeight(), AllPlanes, ZPixmap);
    if (!image) return pixels;
    for (FXint y = 0; y < window->getHeight(); ++y)
        for (FXint x = 0; x < window->getWidth(); ++x)
            pixels.push_back(XGetPixel(image, x, y));
    XDestroyImage(image);
    return pixels;
}

// A full theme apply repaints the whole window; slow Xvfb hosts may need more than one pump.
static FXbool showsPixelSoon(FXApp& app, FXWindow* window, FXColor color, bool expected = true)
{
    TestDeadline ready(5000);
    while (!ready.expired())
    {
        if (windowShowsPixel(window, color) == expected) return true;
        pump(app);
    }
    return windowShowsPixel(window, color) == expected;
}

static void checkManual(FXApp& app, FXObject* target, FXSelector selector, FXObject* sender, bool theme)
{
    const char* oldPath = getenv("SWORDFISH_HOST_PATH");
    const bool hadPath = oldPath != NULL;
    FXString previous = oldPath ? oldPath : "";
    FXString path = FXString(getenv("SWORDFISH_TEST_MANUAL_LAUNCHER")) + ":/usr/bin:/bin";
    assert(setenv("SWORDFISH_HOST_PATH", path.text(), 1) == 0);
    assert(target->handle(sender, FXSEL(SEL_COMMAND, selector), NULL));
    pump(app);
    if (hadPath) assert(setenv("SWORDFISH_HOST_PATH", previous.text(), 1) == 0);
    else assert(unsetenv("SWORDFISH_HOST_PATH") == 0);
    static int calls = 0;
    std::ifstream input(getenv("SWORDFISH_TEST_MANUAL_CAPTURE"));
    std::string line, last;
    int lines = 0;
    while (std::getline(input, line)) { last = line; ++lines; }
    assert(lines == ++calls);
    std::string suffix = theme ? "/share/swordfish/manual/index.html#theme-editor" :
                                 "/share/swordfish/manual/index.html";
    assert(last.size() >= suffix.size() && last.compare(last.size() - suffix.size(), suffix.size(), suffix) == 0);
}

static void screenshot(FXWindow* window, const char* name)
{
    const char* directory = getenv("SWORDFISH_THEME_SCREENSHOTS");
    if (!directory) return;
    window->getApp()->flush(true);
    Display* display = static_cast<Display*>(window->getApp()->getDisplay());
    int x, y;
    Window child;
    XTranslateCoordinates(display, window->id(), window->getRoot()->id(), 0, 0, &x, &y, &child);
    XImage* screen = XGetImage(display, window->getRoot()->id(), x, y,
                              window->getWidth(), window->getHeight(), AllPlanes, ZPixmap);
    assert(screen);
    FXColor* pixels = NULL;
    assert(FXMALLOC(&pixels, FXColor, window->getWidth() * window->getHeight()));
    auto channel = [](unsigned long pixel, unsigned long mask) -> FXuint
    {
        unsigned int shift = 0;
        while (!(mask & 1)) { mask >>= 1; ++shift; }
        return ((pixel >> shift) & mask) * 255 / mask;
    };
    for (FXint row = 0; row < window->getHeight(); ++row)
        for (FXint column = 0; column < window->getWidth(); ++column)
        {
            unsigned long pixel = XGetPixel(screen, column, row);
            pixels[row * window->getWidth() + column] =
                FXRGB(channel(pixel, screen->red_mask), channel(pixel, screen->green_mask), channel(pixel, screen->blue_mask));
        }
    XDestroyImage(screen);
    FXPNGImage image(window->getApp());
    image.setData(pixels, IMAGE_KEEP | IMAGE_OWNED, window->getWidth(), window->getHeight());
    FXFileStream output;
    assert(output.open(FXString(directory) + "/" + name + ".png", FXStreamSave));
    assert(image.savePixels(output));
}

static void solidPng(FXApp& app, const FXString& path, FXColor color)
{
    FXColor* pixels = NULL;
    assert(FXMALLOC(&pixels, FXColor, 4));
    for (FXint i = 0; i < 4; ++i) pixels[i] = color;
    FXPNGImage image(&app);
    image.setData(pixels, IMAGE_KEEP | IMAGE_OWNED, 2, 2);
    FXFileStream output;
    assert(output.open(path, FXStreamSave));
    assert(image.savePixels(output));
}

static void checkActionRow(FXTopWindow& dialog, const char* primaryText, const char* cancelText)
{
    FXButton* primary = findButton(&dialog, primaryText);
    FXButton* cancel = findButton(&dialog, cancelText);
    assert(primary && cancel);
    DialogButtonBox* row = dynamic_cast<DialogButtonBox*>(primary->getParent());
    assert(row && row->getParent() == &dialog && cancel->getParent() == row);
    assert(row->getY() >= 0 && row->getY() + row->getHeight() <= dialog.getHeight());
    std::vector<FXWindow*> visible;
    for (FXWindow* child = row->getFirst(); child; child = child->getNext())
    {
        if (!child->shown()) continue;
        assert(child->getX() >= 0 && child->getX() + child->getWidth() <= row->getWidth());
        assert(child->getY() >= 0 && child->getY() + child->getHeight() <= row->getHeight());
        if (dynamic_cast<FXButton*>(child)) assert(child->getWidth() >= child->getDefaultWidth());
        for (FXWindow* other : visible)
            assert(child->getX() >= other->getX() + other->getWidth() ||
                   other->getX() >= child->getX() + child->getWidth() ||
                   child->getY() >= other->getY() + other->getHeight() ||
                   other->getY() >= child->getY() + child->getHeight());
        visible.push_back(child);
    }
    assert(cancel->getY() <= primary->getY());
    FXButton* apply = findButton(row, "Apply");
    if (apply && apply != primary)
    {
        assert(cancel->getY() <= apply->getY() && apply->getY() <= primary->getY());
        if (cancel->getY() == apply->getY())
            assert(cancel->getX() + cancel->getWidth() <= apply->getX());
        if (apply->getY() == primary->getY())
            assert(apply->getX() + apply->getWidth() <= primary->getX());
    }
    if (cancel->getY() == primary->getY())
        assert(cancel->getX() + cancel->getWidth() <= primary->getX());
    assert(primary->getX() + primary->getWidth() >= row->getWidth() - 12);
}

static void exerciseDialog(FXTopWindow& dialog, const char* primary, const char* cancel, const char* name)
{
    dialog.create();
    dialog.show(PLACEMENT_SCREEN);
    pump(*dialog.getApp());
    checkActionRow(dialog, primary, cancel);
    screenshot(&dialog, (FXString(name) + "-default").text());
    dialog.resize(480, 300);
    pump(*dialog.getApp());
    checkActionRow(dialog, primary, cancel);
    screenshot(&dialog, (FXString(name) + "-narrow").text());
    dialog.hide();
}

static void checkArchiveFormats(FXApp& app, FXWindow* owner)
{
    ArchInputDialog dialog(owner, "document.tar.gz");
    dialog.create();
    dialog.show(PLACEMENT_SCREEN);
    pump(app);
    FXOptionMenu* menu = dynamic_cast<FXOptionMenu*>(findClass(&dialog, "FXOptionMenu"));
    assert(menu && menu->getMenu());
    screenshot(owner, "archive-host");
    bool passed = true;
    auto choose = [&](const char* before, const char* format, const char* expected, const char* capture = NULL)
    {
        dialog.setText(before);
        FXOption* choice = dynamic_cast<FXOption*>(menu->getMenu()->getFirst());
        while (choice && choice->getText() != format) choice = dynamic_cast<FXOption*>(choice->getNext());
        assert(choice && choice->getTarget() == &dialog);
        assert(dialog.handle(choice, FXSEL(SEL_COMMAND, choice->getSelector()), NULL));
        assert(dialog.handle(choice, FXSEL(SEL_UPDATE, choice->getSelector()), NULL));
        if (dialog.getText() != expected || menu->getCurrent() != choice)
        {
            fprintf(stderr, "Archive format %s -> %s: expected %s, got %s (menu: %s)\n", before, format,
                    expected, dialog.getText().text(), menu->getCurrent() ? menu->getCurrent()->getText().text() : "-");
            passed = false;
        }
        // FXOptionMenu::onPaint derives its gradient from the frame's base colour.
        const double contrast = themeContrast(menu->getTextColor(), menu->getBaseColor());
        if (contrast < 4.5 || themeContrast(choice->getTextColor(), choice->getBackColor()) < 4.5 ||
            themeContrast(choice->getSelTextColor(), choice->getSelBackColor()) < 4.5)
        {
            fprintf(stderr, "Archive format %s has low contrast (selector %.2f)\n", format, contrast);
            passed = false;
        }
        if (capture && getenv("SWORDFISH_THEME_SCREENSHOTS"))
        {
            dialog.resize(dialog.getDefaultWidth(), dialog.getDefaultHeight());
            pump(app);
            checkActionRow(dialog, "Accept", "Cancel");
            screenshot(&dialog, (FXString(capture) + "-default").text());
            dialog.resize(360, dialog.getDefaultHeight() + 50);
            pump(app);
            checkActionRow(dialog, "Accept", "Cancel");
            screenshot(&dialog, (FXString(capture) + "-narrow").text());
        }
    };
    choose("document.bz2", "bz2", "document.bz2", "archive-bz2");
    choose("document.zst", "zst", "document.zst", "archive-zst");
    choose("document.tar.xz", "tar.zst", "document.tar.zst", "archive-tar-zst");
    choose("a.7z", "rar", "a.rar", "archive-rar");
    choose("a.TBZ", "tar.bz2", "a.TBZ", "archive-tar-bz2");
    choose("a.tar.bz2", "bz2", "a.bz2");
    choose("a.tar.Z", "zip", "a.zip");
    choose("a.txt", "7z", "a.txt.7z", "archive-7z");
    choose("folder.tar.gz/report", "gz", "folder.tar.gz/report.gz", "archive-gz");
    choose("folder.v1/.report.TZST", "tar.xz", "folder.v1/.report.tar.xz", "archive-tar-xz");
    choose("folder/.tar.gz", "zip", "folder/.zip", "archive-zip");
    choose("folder/.zip", "tar", "folder/.tar", "archive-tar");
    choose("report.txz", "xz", "report.xz", "archive-xz");
    choose("a very long folder name with spaces & punctuation/report.v2.TAR.XZ", "tar.gz",
           "a very long folder name with spaces & punctuation/report.v2.tar.gz", "archive-long");
    assert(passed);
    if (getenv("SWORDFISH_THEME_SCREENSHOTS"))
    {
        FXScrollWindow* area = dynamic_cast<FXScrollWindow*>(findClass(&dialog, "DialogScroller"));
        assert(area);
        area->setPosition(-area->getContentWidth(), 0);
        pump(app);
        screenshot(&dialog, "archive-long-right");
        menu->onCmdPost(NULL, 0, NULL);
        pump(app);
        assert(menu->isPopped());
        screenshot(menu->getMenu(), "archive-popup");
        menu->onCmdUnpost(NULL, 0, NULL);
    }
    dialog.hide();
    puts("PASS: Add to Archive preserves basenames, recognises aliases and replaces only the complete format suffix");
}

static void checkDialogLayout(FXApp& app, XFileExplorer& owner)
{
    checkArchiveFormats(app, &owner);
    InputDialog dialog(&owner, "", "A long folder name and explanatory text must remain accessible without hiding the actions.",
                       "Dialog layout regression", "", NULL, true, "Apply to matching files");
    findButton(&dialog, "Accept")->setText("Save");
    dialog.addHelpButton(&owner, XFileExplorer::ID_USER_MANUAL);
    dialog.resize(240, 120);
    dialog.create();
    dialog.show(PLACEMENT_SCREEN);
    pump(app);
    printf("Initial dialog: %d x %d, natural: %d x %d\n", dialog.getWidth(), dialog.getHeight(),
           dialog.getDefaultWidth(), dialog.getDefaultHeight());
    fflush(stdout);
    assert(dialog.getWidth() >= dialog.getDefaultWidth());
    assert(dialog.getHeight() >= dialog.getDefaultHeight());
    FXScrollWindow* scroller = dynamic_cast<FXScrollWindow*>(findClass(&dialog, "DialogScroller"));
    assert(scroller && scroller->getContentWidth() <= scroller->getViewportWidth());
    assert(scroller->getContentHeight() <= scroller->getViewportHeight());
    checkActionRow(dialog, "Save", "Cancel");
    screenshot(&dialog, "dialog-default");
    dialog.resize(480, 150);
    pump(app);
    checkActionRow(dialog, "Save", "Cancel");
    screenshot(&dialog, "dialog-narrow");
    findButton(&dialog, "Save")->setText("Save all changes to this theme");
    FXString status;
    for (int i = 0; i < 35; ++i) status += "A longer status message after the operation has started.\n";
    dialog.setMessage(status);
    dialog.resize(320, 190);
    pump(app);
    checkActionRow(dialog, "Save all changes to this theme", "Cancel");
    screenshot(&dialog, "dialog-long-status");
    dialog.hide();
    dialog.show(PLACEMENT_SCREEN);
    pump(app);
    assert(dialog.getWidth() == 320 && dialog.getHeight() == 190);
    dialog.hide();

    FileDialog files(&owner, "Choose a file");
    FXString path = owner.getCurrentPanel()->getDirectory() + "/real-preview-file.txt";
    files.setSelectMode(SELECTFILE_EXISTING);
    files.setFilename(path);
    exerciseDialog(files, "OK", "Cancel", "file-dialog");
    files.show(PLACEMENT_SCREEN);
    FXButton* open = findButton(&files, "OK");
    open->getTarget()->handle(open, FXSEL(SEL_COMMAND, open->getSelector()), NULL);
    assert(!files.shown() && files.getFilename() == path);

    FontDialog fonts(&owner, "Choose a font");
    exerciseDialog(fonts, "Accept", "Cancel", "font-dialog");
    ColorDialog colors(&owner, "Choose a colour");
    colors.setRGBA(FXRGB(40, 80, 120));
    exerciseDialog(colors, "Accept", "Cancel", "colour-dialog");
    assert(colors.getRGBA() == FXRGB(40, 80, 120));

    DialogBox constrained(&owner, "Screen-constrained dialog", DECOR_ALL, 0, 0, 100, 100);
    DialogButtonBox* buttons = new DialogButtonBox(&constrained);
    new FXButton(buttons, "Save", NULL, &constrained, DialogBox::ID_ACCEPT, BUTTON_NORMAL | LAYOUT_RIGHT);
    new FXButton(buttons, "Cancel", NULL, &constrained, DialogBox::ID_CANCEL, BUTTON_NORMAL | LAYOUT_RIGHT);
    FXString tall;
    for (int i = 0; i < 100; ++i) tall += "Long content should scroll without obscuring the bottom actions.\n";
    new FXLabel(&constrained, tall, NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    constrained.create();
    constrained.show(PLACEMENT_SCREEN);
    pump(app);
    checkActionRow(constrained, "Save", "Cancel");
    assert(constrained.getWidth() <= app.getRootWindow()->getWidth() - 20);
    assert(constrained.getHeight() <= app.getRootWindow()->getHeight() - 40);
    scroller = dynamic_cast<FXScrollWindow*>(findClass(&constrained, "DialogScroller"));
    assert(scroller && scroller->verticalScrollBar()->shown() && !scroller->horizontalScrollBar()->shown());
    screenshot(&constrained, "dialog-screen-constrained");
    constrained.hide();
    puts("PASS: initial natural dialog size and persistent ordered actions after shrinking");
}

static void chooserCloseRegression(FXApp& app, XFileExplorer& owner, const FXString& path)
{
    const char* visibleKeys[] = {
        "view_col_name", "view_col_size", "view_col_type", "view_col_ext", "view_col_date",
        "view_col_user", "view_col_group", "view_col_perms", "view_col_link"
    };
    FXuint savedIds[NMAX_COLS], savedVisible[NMAX_COLS];
    for (FXuint i = 0; i < NMAX_COLS; ++i)
    {
        FXString key = "id_col_" + FXStringVal(i);
        savedIds[i] = app.reg().readUnsignedEntry("SETTINGS", key.text(), FileList::ID_COL_NAME + i);
        savedVisible[i] = app.reg().readUnsignedEntry("SETTINGS", visibleKeys[i], 1);
    }
    for (FXint action = 0; action < 4; ++action)
    {
        for (FXuint i = 0; i < NMAX_COLS; ++i)
        {
            // Adding IconList::ID_REDUCE_SELECTION shifted all saved column IDs by one.
            app.reg().writeUnsignedEntry("SETTINGS", ("id_col_" + FXStringVal(i)).text(),
                                        FileList::ID_COL_NAME - 1 + i);
            app.reg().writeUnsignedEntry("SETTINGS", visibleKeys[i], 1);
        }
        puts("Checking chooser teardown with pre-search column IDs");
        FXint columns = 0;
        {
            FileDialog chooser(&owner, "Chooser close regression");
            chooser.setSelectMode(SELECT_FILE_EXISTING);
            chooser.setFilename(path);
            ActionTimer close([&] {
                if (action == 3)
                    chooser.handle(&chooser, FXSEL(SEL_CLOSE, 0), NULL);
                else if (action == 2)
                {
                    FXWindow* field = findClass(&chooser, "FXTextField");
                    assert(field);
                    FXEvent event = {};
                    event.code = KEY_Return;
                    field->handle(field, FXSEL(SEL_KEYPRESS, 0), &event);
                }
                else
                {
                    FXButton* button = findButton(&chooser, action == 0 ? "Cancel" : "OK");
                    assert(button);
                    button->getTarget()->handle(button, FXSEL(SEL_COMMAND, button->getSelector()), NULL);
                }
            });
            app.addTimeout(&close, 1, 100);
            assert(chooser.execute(PLACEMENT_SCREEN) == (action == 1 || action == 2));
            FileList* list = dynamic_cast<FileList*>(findClass(&chooser, "FileList"));
            assert(list);
            columns = list->getNumHeaders();
            if (action == 1 || action == 2) assert(chooser.getFilename() == path);
        }
        assert(columns == NMAX_COLS && owner.shown() && app.getModalWindow() == NULL);
        pump(app);
    }
    HistInputDialog openWith(&owner, "Open With", "Custom command", "/bin/true", "", NULL,
                             false, false, HIST_INPUT_EXECUTABLE_FILE);
    openWith.create();
    openWith.show(PLACEMENT_SCREEN);
    PreferencesBox preferences(&owner);
    preferences.create();
    for (FXint caller = 0; caller < 2; ++caller)
    {
        for (FXint accept = 0; accept < 2; ++accept)
        {
            for (FXuint i = 0; i < NMAX_COLS; ++i)
                app.reg().writeUnsignedEntry("SETTINGS", ("id_col_" + FXStringVal(i)).text(),
                                            FileList::ID_COL_NAME - 1 + i);
            FXString before = openWith.getText();
            ActionTimer close([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser);
                chooser->setFilename("/bin/echo");
                FXButton* button = findButton(chooser, accept ? "OK" : "Cancel");
                assert(button);
                button->getTarget()->handle(button, FXSEL(SEL_COMMAND, button->getSelector()), NULL);
            });
            app.addTimeout(&close, 1, 100);
            if (caller == 0)
            {
                openWith.onCmdBrowsePath(NULL, 0, NULL);
                assert(openWith.getText() == (accept ? FXString("/bin/echo") : before));
                assert(openWith.shown());
            }
            else
                preferences.onCmdBrowse(NULL, FXSEL(SEL_COMMAND, PreferencesBox::ID_BROWSE_TXTEDIT), NULL);
            assert(owner.shown() && app.getModalWindow() == NULL);
        }
    }
    openWith.hide();
    for (FXuint i = 0; i < NMAX_COLS; ++i)
    {
        app.reg().writeUnsignedEntry("SETTINGS", visibleKeys[i], i == 0 || i == 1 || i == 8);
        app.reg().writeUnsignedEntry("SETTINGS", ("id_col_" + FXStringVal(i)).text(), 0);
    }
    FXuint oldName = FileList::ID_COL_NAME - 1;
    app.reg().writeUnsignedEntry("SETTINGS", "id_col_0", oldName);
    app.reg().writeUnsignedEntry("SETTINGS", "id_col_1", oldName + 8);
    app.reg().writeUnsignedEntry("SETTINGS", "id_col_2", oldName + 1);
    app.reg().writeUnsignedEntry("FILEDIALOG", "size_size", 177);
    {
        FileDialog chooser(&owner, "Chooser column regression");
        chooser.setFilename(path);
        FileList* list = dynamic_cast<FileList*>(findClass(&chooser, "FileList"));
        assert(list);
        const std::vector<FXuint> expected = {FileList::ID_COL_NAME, FileList::ID_COL_LINK, FileList::ID_COL_SIZE};
        assert(list->getColumnLayout() == expected);
        list->setColumnLayout({FileList::ID_COL_NAME, FileList::ID_COL_LINK});
        list->setHeaderSize(list->getHeaderIndex(FileList::ID_COL_LINK), 141);
    }
    assert(app.reg().readUnsignedEntry("FILEDIALOG", "link_size", 0) == 141);
    assert(app.reg().readUnsignedEntry("FILEDIALOG", "size_size", 0) == 177);
    for (FXuint i = 0; i < NMAX_COLS; ++i)
    {
        app.reg().writeUnsignedEntry("SETTINGS", ("id_col_" + FXStringVal(i)).text(), savedIds[i]);
        app.reg().writeUnsignedEntry("SETTINGS", visibleKeys[i], savedVisible[i]);
    }
    puts("PASS: chooser Cancel, OK, Enter and window close survive pre-search, reordered and hidden columns");
}

static FXColor pngPixel(FXApp& app, const FXString& path)
{
    FXPNGImage image(&app, NULL, IMAGE_KEEP);
    FXFileStream input;
    assert(input.open(path, FXStreamLoad) && image.loadPixels(input) && image.getData());
    return image.getPixel(0, 0);
}

static void solidJpeg(FXApp& app, const FXString& path, FXColor color)
{
    FXColor* pixels = NULL;
    assert(FXMALLOC(&pixels, FXColor, 4));
    for (FXint i = 0; i < 4; ++i) pixels[i] = color;
    FXJPGImage image(&app);
    image.setData(pixels, IMAGE_KEEP | IMAGE_OWNED, 2, 2);
    FXFileStream output;
    assert(output.open(path, FXStreamSave));
    assert(image.savePixels(output));
}

static void checkerPng(FXApp& app, const FXString& path)
{
    FXColor* pixels = NULL;
    assert(FXMALLOC(&pixels, FXColor, 4));
    pixels[0] = pixels[3] = FXRGB(0, 0, 0);
    pixels[1] = pixels[2] = FXRGB(255, 255, 255);
    FXPNGImage image(&app);
    image.setData(pixels, IMAGE_KEEP | IMAGE_OWNED, 2, 2);
    FXFileStream output;
    assert(output.open(path, FXStreamSave));
    assert(image.savePixels(output));
}

static void patternMaskPng(FXApp& app, const FXString& path)
{
    FXColor* pixels = NULL;
    assert(FXMALLOC(&pixels, FXColor, 4));
    pixels[0] = FXRGB(0, 0, 0);
    pixels[1] = FXRGB(255, 255, 255);
    pixels[2] = FXRGBA(255, 255, 255, 0);
    pixels[3] = FXRGBA(255, 255, 255, 128);
    FXPNGImage image(&app);
    image.setData(pixels, IMAGE_KEEP | IMAGE_OWNED, 2, 2);
    FXFileStream output;
    assert(output.open(path, FXStreamSave));
    assert(image.savePixels(output));
}

static void copyThemeWithName(const FXString& source, const FXString& destination, const FXString& name)
{
    std::ifstream input(source.text());
    std::ofstream output(destination.text());
    assert(input && output);
    std::string line;
    while (std::getline(input, line))
        output << (line.compare(0, 5, "name=") == 0 ? "name=" + std::string(name.text()) : line) << '\n';
    assert(!input.bad() && output.good());
}

class PropertiesLifecycleRegression
{
    class ObservedProperties : public PropertiesBox
    {
        bool& destroyed;
    public:
        ObservedProperties(FXWindow* owner, const FXString& name, const FXString& path, bool& result)
            : PropertiesBox(owner, name, path), destroyed(result) {}
        ObservedProperties(FXWindow* owner, FXString* names, FXString* paths, bool& result)
            : PropertiesBox(owner, names, 2, paths), destroyed(result) {}
        ~ObservedProperties() override { destroyed = true; }
    };

public:
    static void run(FXApp& app, XFileExplorer& window, const FXString& fixture)
    {
        const char* selectedRoute = getenv("SWORDFISH_TEST_PROPERTIES_LIFECYCLE_ONLY");
        for (const char* route : {"button", "escape", "close"})
        {
            if (selectedRoute && FXString(selectedRoute) != "1" && FXString(selectedRoute) != route) continue;
            bool destroyed = false;
            FXString* names = new FXString[2];
            FXString* paths = new FXString[2];
            names[0] = names[1] = "real-preview-file.txt";
            paths[0] = paths[1] = fixture;
            ObservedProperties* box = new ObservedProperties(&window, names, paths, destroyed);
            box->recsize = false;
            box->create();
            box->show(PLACEMENT_OWNER);
            assert(pipe(box->pipes) == 0);
            const int readfd = box->pipes[0], writefd = box->pipes[1];
            pid_t child = fork();
            assert(child >= 0);
            if (child == 0)
            {
                alarm(5);
                for (;;) pause();
            }
            box->pid = child;
            // The component registers its worker with the harvester (M-043); this test
            // simulates that worker, so it registers it the same way.
            xf_ownchild(child);
            app.addChore(box, PropertiesBox::ID_WATCHPROCESS);
            if (FXString(route) == "button")
                box->handle(box, FXSEL(SEL_COMMAND, PropertiesBox::ID_CANCEL), NULL);
            else if (FXString(route) == "escape")
            {
                FXEvent event = {};
                event.code = KEY_Escape;
                box->handle(box, FXSEL(SEL_KEYPRESS, 0), &event);
            }
            else box->handle(box, FXSEL(SEL_CLOSE, 0), NULL);
            assert(destroyed);
            assert(fcntl(readfd, F_GETFD) == -1 && errno == EBADF);
            assert(fcntl(writefd, F_GETFD) == -1 && errno == EBADF);
            siginfo_t status = {};
            for (int i = 0; i < 200 && status.si_pid == 0; ++i)
            {
                assert(waitid(P_PID, child, &status, WEXITED | WNOHANG | WNOWAIT) == 0);
                if (status.si_pid == 0) usleep(10000);
            }
            assert(status.si_pid == child && status.si_code == CLD_KILLED && status.si_status == SIGTERM);
            window.onSigHarvest(NULL, 0, NULL);
            assert(waitpid(child, NULL, WNOHANG) == -1 && errno == ECHILD);
            printf("PASS: Properties %s deletes dialog and closes worker resources\n", route);
        }

        bool destroyed = false;
        ObservedProperties* box = new ObservedProperties(&window, "folder", fixture, destroyed);
        box->create();
        box->onUpdSizeAndPerms(NULL, 0, NULL);
        assert(box->pid > 0);
        for (int i = 0; i < 200 && box->pid > 0; ++i)
        {
            app.removeChore(box, PropertiesBox::ID_WATCHPROCESS);
            box->onWatchProcess(NULL, 0, NULL);
            if (box->pid > 0) usleep(10000);
        }
        assert(box->pid == -1 && box->pipes[0] == -1 && box->pipes[1] == -1);
        box->handle(box, FXSEL(SEL_CLOSE, 0), NULL);
        assert(destroyed);
        puts("PASS: completed Properties worker clears its pid and pipe descriptors");

        destroyed = false;
        box = new ObservedProperties(&window, "folder", fixture, destroyed);
        box->create();
        box->onUpdSizeAndPerms(NULL, 0, NULL);
        const pid_t globallyHarvested = box->pid;
        assert(globallyHarvested > 0);
        siginfo_t finished = {};
        for (int i = 0; i < 200 && finished.si_pid == 0; ++i)
        {
            assert(waitid(P_PID, globallyHarvested, &finished, WEXITED | WNOHANG | WNOWAIT) == 0);
            if (finished.si_pid == 0) usleep(10000);
        }
        assert(finished.si_pid == globallyHarvested);
        window.onSigHarvest(NULL, 0, NULL);
        assert(box->pid == -1 && box->childFinished);
        app.removeChore(box, PropertiesBox::ID_WATCHPROCESS);
        box->onWatchProcess(NULL, 0, NULL);
        assert(!box->childFinished && box->pipes[0] == -1 && box->pipes[1] == -1);
        box->handle(box, FXSEL(SEL_CLOSE, 0), NULL);
        assert(destroyed);
        puts("PASS: global child harvesting clears the Properties worker pid before later cleanup");

        destroyed = false;
        box = new ObservedProperties(&window, "folder", fixture, destroyed);
        box->create();
        box->onUpdSizeAndPerms(NULL, 0, NULL);
        const pid_t harvested = box->pid;
        assert(harvested > 0 && box->pipes[1] == -1);
        int status = 0;
        assert(waitpid(harvested, &status, 0) == harvested);
        app.removeChore(box, PropertiesBox::ID_WATCHPROCESS);
        box->onWatchProcess(NULL, 0, NULL);
        assert(box->pid == -1 && box->pipes[0] == -1 && box->pipes[1] == -1);
        box->handle(box, FXSEL(SEL_CLOSE, 0), NULL);
        assert(destroyed);
        puts("PASS: Properties handles a worker already reaped by the global handler");

        destroyed = false;
        FXString* missingNames = new FXString[2];
        FXString* missingPaths = new FXString[2];
        missingNames[0] = missingNames[1] = "missing-properties-fixture";
        missingPaths[0] = missingPaths[1] = fixture;
        box = new ObservedProperties(&window, missingNames, missingPaths, destroyed);
        assert(box->files == missingNames && box->paths == missingPaths);
        delete box;
        assert(destroyed);

        app.reg().writeUnsignedEntry("OPTIONS", "confirm_properties", false);
        destroyed = false;
        box = new ObservedProperties(&window, "real-preview-file.txt", fixture, destroyed);
        box->recsize = false;
        box->create();
        assert(box->handle(box, FXSEL(SEL_COMMAND, PropertiesBox::ID_ACCEPT_SINGLE), NULL));
        assert(destroyed);

        destroyed = false;
        FXString* acceptedNames = new FXString[2];
        FXString* acceptedPaths = new FXString[2];
        acceptedNames[0] = acceptedNames[1] = "real-preview-file.txt";
        acceptedPaths[0] = acceptedPaths[1] = fixture;
        box = new ObservedProperties(&window, acceptedNames, acceptedPaths, destroyed);
        box->recsize = false;
        box->create();
        assert(unlink((fixture + "/real-preview-file.txt").text()) == 0);
        assert(box->handle(box, FXSEL(SEL_COMMAND, PropertiesBox::ID_ACCEPT_MULT), NULL));
        assert(destroyed);
        puts("PASS: Properties owns selections after an early return and accepts single and multiple items");
    }
};

class CommandWindowRegression
{
    class ObservedCommand : public CommandWindow
    {
        bool& destroyed;
    public:
        ObservedCommand(FXApp& app, bool& result, const FXString& program, const FXString& argument)
            : CommandWindow(&app, "Command regression", std::vector<FXString>{program, argument}, 8, 40),
              destroyed(result) {}
        ~ObservedCommand() override { destroyed = true; }
        int child() const { return pid; }
    };

    static void dismiss(ObservedCommand* window, int route)
    {
        if (route < 3)
        {
            FXEvent event = {};
            event.code = route == 0 ? KEY_Escape : route == 1 ? KEY_Return : KEY_KP_Enter;
            window->handle(window, FXSEL(SEL_KEYPRESS, 0), &event);
        }
        else if (route == 3) window->handle(window, FXSEL(SEL_CLOSE, 0), NULL);
        else if (route == 4) window->handle(window, FXSEL(SEL_COMMAND, DialogBox::ID_CANCEL), NULL);
        else if (route == 5) window->handle(window, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        else window->handle(window, FXSEL(SEL_COMMAND, CommandWindow::ID_CLOSE), NULL);
    }

    static void finish(FXApp& app, ObservedCommand* window)
    {
        TestDeadline deadline(10000);
        while (app.hasChore(window, CommandWindow::ID_WATCHPROCESS))
        {
            deadline.check("command finishes and output is drained");
            app.removeChore(window, CommandWindow::ID_WATCHPROCESS);
            window->onWatchProcess(NULL, 0, NULL);
            usleep(10000);
        }
    }
public:
    static void run(FXApp& app)
    {
        bool destroyed = false;
        ObservedCommand* running = new ObservedCommand(app, destroyed, "/bin/sleep", "30");
        running->create();
        const int child = running->child();
        assert(child > 0 && app.hasChore(running, CommandWindow::ID_WATCHPROCESS));
        TestDeadline ready(5000);
        while (getpgid(child) != child) { ready.check("command process group"); usleep(10000); }
        for (int route = 0; route < 7; ++route)
        {
            dismiss(running, route);
            assert(!destroyed && running->shown() && app.hasChore(running, CommandWindow::ID_WATCHPROCESS));
            assert(kill(child, 0) == 0);
        }
        running->handle(running, FXSEL(SEL_COMMAND, CommandWindow::ID_KILLPROCESS), NULL);
        finish(app, running);
        dismiss(running, 3);
        assert(destroyed);
        for (int route = 0; route < 7; ++route)
        {
            destroyed = false;
            ObservedCommand* completed = new ObservedCommand(app, destroyed, "/bin/sleep", "0");
            completed->create();
            finish(app, completed);
            assert(!destroyed && completed->shown());
            dismiss(completed, route);
            assert(destroyed);
        }
        puts("PASS: running command resists dismissal; Cancel stops it and completed windows clean up");
    }
};

class ThemeWorkflowRegression
{
public:
    static void paletteFiles(FXApp& app, XFileExplorer& window, const FXString& fixture)
    {
        ColorDialog picker(&window, "Palette file regression");
        picker.create();
        ColorTools* tools = static_cast<ColorTools*>(findClass(&picker, "ColorTools"));
        assert(tools);
        FXString selected;
        FXbool expectError = false, confirmOverwrite = false, sawError = false;
        ActionTimer dismissError([&] {
            MessageBox* dialog = dynamic_cast<MessageBox*>(app.getModalWindow());
            assert(dialog);
            sawError = true;
            dialog->handle(dialog, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        });
        ActionTimer confirm([&] {
            MessageBox* dialog = dynamic_cast<MessageBox*>(app.getModalWindow());
            assert(dialog);
            if (expectError) app.addTimeout(&dismissError, 1, 50);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_YES), NULL);
        });
        ActionTimer chooseFile([&] {
            FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
            assert(chooser);
            chooser->setFilename(selected);
            if (confirmOverwrite) app.addTimeout(&confirm, 1, 50);
            else if (expectError) app.addTimeout(&dismissError, 1, 50);
            chooser->handle(chooser, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        });
        auto exchange = [&](FXint action, const FXString& path, FXbool fail = false, FXbool overwrite = false) {
            selected = path;
            expectError = fail;
            confirmOverwrite = overwrite;
            sawError = false;
            app.addTimeout(&chooseFile, 1, 50);
            tools->onPaletteFile(NULL, FXSEL(SEL_COMMAND, action), NULL);
            app.removeTimeout(&dismissError, 1);
            app.removeTimeout(&confirm, 1);
            assert(sawError == fail);
        };
        tools->paletteName->setText("Regression palette");
        tools->entries = {{FXRGB(23, 45, 67), "First"}, {FXRGB(12, 34, 56), ""}};
        const FXString gpl = fixture + "/colours.gpl";
        exchange(ColorTools::ID_PALETTE_EXPORT, gpl);
        std::ifstream gimpFile(gpl.text());
        std::string header;
        assert(std::getline(gimpFile, header) && header == "GIMP Palette");
        tools->entries.clear();
        exchange(ColorTools::ID_PALETTE_IMPORT, gpl);
        assert(tools->entries.size() == 2 && tools->entries[0].color == FXRGB(23, 45, 67) &&
               tools->entries[0].name == "First" && tools->entries[1].name.empty());
        tools->entries[0].color = FXRGBA(23, 45, 67, 128);
        const FXString native = fixture + "/colours.swordfish-palette";
        exchange(ColorTools::ID_PALETTE_EXPORT, native);
        tools->entries.clear();
        exchange(ColorTools::ID_PALETTE_IMPORT, native);
        assert(tools->entries.size() == 2 && tools->entries[0].color == FXRGBA(23, 45, 67, 128));
        exchange(ColorTools::ID_PALETTE_EXPORT, gpl, true, true);
        std::ifstream unchangedGpl(gpl.text());
        assert(std::getline(unchangedGpl, header) && header == "GIMP Palette");
        tools->entries.clear();
        exchange(ColorTools::ID_PALETTE_EXPORT, native, true, true);
        tools->entries.assign(1024, ColorTools::Entry{FXRGB(1, 2, 3), "Colour"});
        const FXString boundary = fixture + "/boundary.swordfish-palette";
        exchange(ColorTools::ID_PALETTE_EXPORT, boundary);
        tools->entries.clear();
        exchange(ColorTools::ID_PALETTE_IMPORT, boundary);
        assert(tools->entries.size() == 1024);
        tools->entries.push_back(ColorTools::Entry{FXRGB(4, 5, 6), "Extra"});
        exchange(ColorTools::ID_PALETTE_EXPORT, boundary, true, true);
        tools->entries.clear();
        exchange(ColorTools::ID_PALETTE_IMPORT, boundary);
        assert(tools->entries.size() == 1024);
        const FXString oversized = fixture + "/oversized.swordfish-palette";
        {
            std::ofstream output(oversized.text());
            output << "name=Oversized\n";
            for (FXint i = 0; i < 1025; ++i) output << "color=#010203FF Colour\n";
            assert(output.good());
        }
        exchange(ColorTools::ID_PALETTE_IMPORT, oversized, true);
        assert(tools->entries.size() == 1024);
        const FXString protectedFile = fixture + "/protected.swordfish-palette";
        { std::ofstream output(protectedFile.text()); output << "original"; assert(output.good()); }
        struct rlimit originalLimit;
        assert(getrlimit(RLIMIT_FSIZE, &originalLimit) == 0);
        struct rlimit constrained = originalLimit;
        constrained.rlim_cur = 32;
        assert(constrained.rlim_cur <= originalLimit.rlim_max);
        void (*previousSignal)(int) = signal(SIGXFSZ, SIG_IGN);
        assert(previousSignal != SIG_ERR && setrlimit(RLIMIT_FSIZE, &constrained) == 0);
        FXString error;
        assert(!tools->exportPalette(protectedFile, error) && !error.empty());
        assert(setrlimit(RLIMIT_FSIZE, &originalLimit) == 0);
        assert(signal(SIGXFSZ, previousSignal) != SIG_ERR);
        std::ifstream original(protectedFile.text());
        assert(std::getline(original, header) && header == "original");
        FXDir directory;
        assert(directory.open(fixture));
        while (directory.next()) assert(directory.name().find(".swordfish-palette-") != 0);
        const FXString brokenLink = fixture + "/broken-palette";
        assert(symlink("missing-palette", brokenLink.text()) == 0);
        error.clear();
        assert(!tools->exportPalette(brokenLink, error) && !error.empty());
        struct stat linkInfo;
        assert(lstat(brokenLink.text(), &linkInfo) == 0 && S_ISLNK(linkInfo.st_mode));
        puts("PASS: palette exports match their format and round-trip within consistent limits");
        puts("PASS: failed exports preserve existing files and broken symbolic links");
    }

    static void graphicReplacementFailure(FXApp& app, const FXString& fixture)
    {
        const FXString source = fixture + "/replacement.png";
        const FXString original = fixture + "/original.png";
        const FXColor oldColor = FXRGB(30, 70, 110), newColor = FXRGB(180, 90, 40);
        solidPng(app, original, oldColor);
        solidPng(app, source, newColor);
        const FXString imageReference = "Recovery/replace.png", tileReference = "Recovery/replace";
        FXString error;
        assert(BackgroundImage::importImage(&app, original, imageReference, error));
        assert(BackgroundEffect::importTexture(&app, original, tileReference, false, error));
        assert(BackgroundEffect::importPattern(&app, original, tileReference, false, error));
        const FXString destinations[] = {
            xf_userdatahome() + "/images/Recovery/replace.png",
            xf_userdatahome() + "/textures/Recovery/replace.png",
            xf_userdatahome() + "/patterns/Recovery/replace.png"
        };
        for (FXint kind = 0; kind < 3; ++kind)
        {
            for (FXint attempt = 0; attempt < 2; ++attempt)
            {
                FXString targetReference = kind == 0 ? imageReference : tileReference;
                FXString target = destinations[kind];
                if (attempt)
                {
                    targetReference = kind == 0 ? "Recovery/new.png" : "Recovery/new";
                    target = FXPath::directory(target) + "/new.png";
                }
                struct rlimit originalLimit;
                assert(getrlimit(RLIMIT_FSIZE, &originalLimit) == 0);
                struct rlimit constrained = originalLimit;
                constrained.rlim_cur = 32;
                assert(constrained.rlim_cur <= originalLimit.rlim_max);
                void (*previousSignal)(int) = signal(SIGXFSZ, SIG_IGN);
                assert(previousSignal != SIG_ERR);
                assert(setrlimit(RLIMIT_FSIZE, &constrained) == 0);
                error.clear();
                FXbool imported = kind == 0 ? BackgroundImage::importImage(&app, source, targetReference, error, !attempt) :
                    kind == 1 ? BackgroundEffect::importTexture(&app, source, targetReference, false, error, !attempt) :
                                BackgroundEffect::importPattern(&app, source, targetReference, false, error, !attempt);
                assert(setrlimit(RLIMIT_FSIZE, &originalLimit) == 0);
                assert(signal(SIGXFSZ, previousSignal) != SIG_ERR);
                assert(!imported && !error.empty());
                if (attempt) assert(!xf_existfile(target));
                else assert(pngPixel(app, target) == oldColor);
                FXDir directory;
                assert(directory.open(FXPath::directory(destinations[kind])));
                while (directory.next()) assert(directory.name().find(".swordfish-graphic-") != 0);
                imported = kind == 0 ? BackgroundImage::importImage(&app, source, targetReference, error, !attempt) :
                    kind == 1 ? BackgroundEffect::importTexture(&app, source, targetReference, false, error, !attempt) :
                                BackgroundEffect::importPattern(&app, source, targetReference, false, error, !attempt);
                assert(imported && pngPixel(app, target) == newColor);
            }
        }
        puts("PASS: failed graphic replacements retain the old image, texture and pattern");
    }

    static void numericLocale(FXApp& app, XFileExplorer& window)
    {
        assert(setlocale(LC_NUMERIC, "C"));
        ColorDialog picker(&window, "Numeric locale regression");
        picker.create();
        ColorTools* tools = static_cast<ColorTools*>(findClass(&picker, "ColorTools"));
        assert(tools);
        const FXColor original = FXRGBA(23, 45, 67, 128);
        tools->setRGBA(original);
        FXString canonical[6];
        for (FXint i = 0; i < 6; ++i) canonical[i] = tools->codes[i]->getText();
        BackgroundEffect effect;
        effect.fill = "gradient";
        effect.direction = "linear";
        effect.angled = true;
        effect.angle = 37.25;
        effect.colors = {FXRGB(0, 0, 0), FXRGB(255, 0, 0), FXRGB(255, 255, 255)};
        effect.positions = {0, 0.3, 1};
        effect.midpoints = {0.2, 0.7};
        const FXString serialized = effect.serialize();
        BackgroundEffect dotParsed = BackgroundEffect::parse(serialized);
        assert(dotParsed.positions.size() == 3 && dotParsed.midpoints.size() == 2 && dotParsed.angled);
        FXColor dotColor;
        FXString dotError;
        assert(ColorTools::parseColor(canonical[3], dotColor, dotError) && dotColor == original);
        assert(setlocale(LC_NUMERIC, "de_DE.UTF-8"));
        assert(FXString(localeconv()->decimal_point) == ",");
        tools->setRGBA(original);
        for (FXint i = 0; i < 6; ++i)
        {
            FXColor parsed;
            FXString error;
            assert(tools->codes[i]->getText() == canonical[i]);
            assert(ColorTools::parseColor(canonical[i], parsed, error));
            assert(abs(FXREDVAL(parsed) - FXREDVAL(original)) <= 1);
            assert(abs(FXGREENVAL(parsed) - FXGREENVAL(original)) <= 1);
            assert(abs(FXBLUEVAL(parsed) - FXBLUEVAL(original)) <= 1);
            if (i == 1 || i == 3) assert(FXALPHAVAL(parsed) == FXALPHAVAL(original));
        }
        FXColor ignored;
        FXString error;
        assert(!ColorTools::parseColor("rgba(23,45,67,0.5x)", ignored, error));
        assert(effect.serialize() == serialized);
        BackgroundEffect parsed = BackgroundEffect::parse(serialized);
        assert(parsed.positions.size() == 3 && parsed.midpoints.size() == 2 && parsed.angled);
        assert(std::fabs(parsed.positions[1] - 0.3) < 0.000001);
        assert(std::fabs(parsed.midpoints[0] - 0.2) < 0.000001);
        assert(std::fabs(parsed.midpoints[1] - 0.7) < 0.000001);
        assert(std::fabs(parsed.angle - 37.25) < 0.000001);
        assert(setlocale(LC_NUMERIC, "C"));
        puts("PASS: transferable colours and gradient effects round-trip under decimal-comma locales");
    }

    static void paletteInvalidIndex(FXApp& app, XFileExplorer& window)
    {
        app.reg().writeIntEntry("COLOR_PALETTES", "count", 2);
        app.reg().writeStringEntry("COLOR_PALETTES", "0.name", "First");
        app.reg().writeStringEntry("COLOR_PALETTES", "0.colors", "#112233FF first");
        app.reg().writeStringEntry("COLOR_PALETTES", "1.name", "Second");
        app.reg().writeStringEntry("COLOR_PALETTES", "1.colors", "#445566FF second");
        ColorDialog picker(&window, "Palette index regression");
        picker.create();
        ColorTools* tools = static_cast<ColorTools*>(findClass(&picker, "ColorTools"));
        assert(tools);
        Theme theme = Theme::current(&app);
        theme.properties["palette.Theme palette"] = "#AABBCCFF theme";
        tools->setTheme(&theme);
        for (const char* invalid : {"-1", "129", "not-a-number"})
        {
            tools->scope->setCurrentItem(1);
            tools->onPalette(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_SCOPE), NULL);
            assert(tools->paletteName->getText() == "Theme palette" && !tools->entries.empty());
            app.reg().writeStringEntry("COLOR_PALETTES", "count", invalid);
            tools->scope->setCurrentItem(0);
            tools->onPalette(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_SCOPE), NULL);
            assert(tools->paletteName->getText().empty() && tools->entries.empty() &&
                   tools->paletteColors->getNumItems() == 0);
            tools->paletteName->setText("New palette");
            tools->colorName->setText("New colour");
            tools->onPaletteEdit(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_PALETTE_ADD), NULL);
            FXbool sawError = false;
            ActionTimer dismissError([&] {
                MessageBox* dialog = dynamic_cast<MessageBox*>(app.getModalWindow());
                assert(dialog);
                sawError = true;
                dialog->handle(dialog, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
            });
            app.addTimeout(&dismissError, 1, 50);
            tools->onPaletteEdit(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_PALETTE_SAVE), NULL);
            app.removeTimeout(&dismissError, 1);
            assert(sawError);
            assert(FXString(app.reg().readStringEntry("COLOR_PALETTES", "count", "")) == invalid);
            assert(FXString(app.reg().readStringEntry("COLOR_PALETTES", "0.name", "")) == "First");
            assert(FXString(app.reg().readStringEntry("COLOR_PALETTES", "1.colors", "")) == "#445566FF second");
        }
        tools->scope->setCurrentItem(1);
        tools->onPalette(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_SCOPE), NULL);
        tools->paletteName->setText("New theme palette");
        tools->onPaletteEdit(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_PALETTE_SAVE), NULL);
        assert(theme.properties.count("palette.New theme palette"));
        app.reg().writeIntEntry("COLOR_PALETTES", "count", 2);
        tools->scope->setCurrentItem(0);
        tools->onPalette(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_SCOPE), NULL);
        assert(tools->palettes->getNumItems() == 2 && tools->paletteName->getText() == "First");
        tools->paletteName->setText("Third");
        tools->onPaletteEdit(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_PALETTE_SAVE), NULL);
        assert(app.reg().readIntEntry("COLOR_PALETTES", "count", 0) == 3);
        puts("PASS: unreadable shared palette indexes cannot overwrite existing entries");
    }

    static void editorCancelledSave(FXApp& app, XFileExplorer& window)
    {
        app.reg().writeStringEntry("SETTINGS", "theme_name", "");
        PreferencesBox preferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                   app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        preferences.create();
        preferences.rememberPreferences();
        ThemeEditor editor(&preferences, &window, preferences.Themes, 0, ThemeEditor::EDIT_CURRENT);
        assert(editor.isReady());
        editor.create();
        ActionTimer naming([&] {
            InputDialog* dialog = dynamic_cast<InputDialog*>(app.getModalWindow());
            assert(dialog);
            dialog->setText("Cancelled save fixture");
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        });
        app.addTimeout(&naming, 1, 50);
        assert(editor.saveTheme(false));
        editor.previewEffect("fill=solid colors=#111111", true);
        editor.onApply(NULL, 0, NULL);
        editor.previewEffect("fill=solid colors=#222222", true);
        editor.onApply(NULL, 0, NULL);
        editor.onUndo(NULL, 0, NULL);
        editor.previewEffect("fill=solid colors=#333333", true);
        editor.previewEffect("fill=solid colors=#444444", true);
        const Theme applied = editor.applied, draft = editor.draft, saved = editor.saved;
        const std::vector<Theme> undo = editor.undoStates, redo = editor.redoStates, pending = editor.pendingSteps;
        assert(!undo.empty() && !redo.empty() && !pending.empty() && draft != applied);
        auto unchanged = [&] {
            assert(editor.applied == applied && editor.draft == draft && editor.saved == saved);
            assert(editor.undoStates == undo && editor.redoStates == redo && editor.pendingSteps == pending);
        };
        ActionTimer cancel([&] {
            DialogBox* dialog = dynamic_cast<DialogBox*>(app.getModalWindow());
            assert(dialog);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&cancel, 1, 50);
        assert(!editor.saveTheme(false));
        unchanged();
        app.addTimeout(&cancel, 1, 50);
        assert(!editor.saveTheme(true));
        unchanged();
        ActionTimer chooseCopy([&] {
            FXWindow* dialog = app.getModalWindow();
            FXButton* button = dialog ? findButton(dialog, "Save a copy") : NULL;
            assert(button);
            app.addTimeout(&cancel, 1, 50);
            button->getTarget()->handle(button, FXSEL(SEL_COMMAND, button->getSelector()), NULL);
        });
        app.addTimeout(&chooseCopy, 1, 50);
        assert(!editor.saveTheme(false));
        unchanged();
        ActionTimer dismissError([&] {
            MessageBox* dialog = dynamic_cast<MessageBox*>(app.getModalWindow());
            assert(dialog);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        });
        ActionTimer invalidName([&] {
            InputDialog* dialog = dynamic_cast<InputDialog*>(app.getModalWindow());
            assert(dialog);
            dialog->setText(".invalid");
            app.addTimeout(&dismissError, 1, 50);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        });
        app.addTimeout(&invalidName, 1, 50);
        assert(!editor.saveTheme(true));
        unchanged();
        ActionTimer overwrite([&] {
            FXWindow* dialog = app.getModalWindow();
            FXButton* button = dialog ? findButton(dialog, "Overwrite") : NULL;
            assert(button);
            button->getTarget()->handle(button, FXSEL(SEL_COMMAND, button->getSelector()), NULL);
        });
        editor.draft.properties["list.foreground"] = "invalid";
        const Theme invalid = editor.draft;
        app.addTimeout(&overwrite, 1, 50);
        app.addTimeout(&dismissError, 1, 150);
        assert(!editor.saveTheme(false));
        assert(editor.draft == invalid && editor.applied == applied && editor.saved == saved);
        assert(editor.undoStates == undo && editor.redoStates == redo && editor.pendingSteps == pending);
        editor.draft = draft;
        editor.onDiscard(NULL, 0, NULL);
        assert(editor.draft == applied && editor.redoStates == redo && editor.pendingSteps.empty());
        editor.previewEffect("fill=solid colors=#333333", true);
        editor.previewEffect("fill=solid colors=#444444", true);
        app.addTimeout(&overwrite, 1, 50);
        assert(editor.saveTheme(false));
        assert(editor.applied.effect == "fill=solid colors=#444444" && editor.pendingSteps.empty() &&
               editor.redoStates.empty());
        editor.onUndo(NULL, 0, NULL);
        assert(editor.draft.effect == "fill=solid colors=#333333");
        puts("PASS: cancelled saves preserve pending edits and history; successful save retains undo");
    }

    static void editorCurrentAfterSave(FXApp& app, XFileExplorer& window)
    {
        app.reg().writeStringEntry("SETTINGS", "theme_name", "");
        PreferencesBox preferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                   app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        preferences.create();
        preferences.rememberPreferences();
        ThemeEditor editor(&preferences, &window, preferences.Themes, 0, ThemeEditor::EDIT_CURRENT);
        assert(editor.isReady());
        editor.create();
        const FXString effect = "fill=solid colors=#173F51 rows=off";
        editor.draft.effect = effect;
        editor.draft.setProperty("list", "foreground", "#13579B");
        ActionTimer naming([&] {
            InputDialog* dialog = dynamic_cast<InputDialog*>(app.getModalWindow());
            assert(dialog);
            dialog->setText("Current refresh fixture");
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        });
        app.addTimeout(&naming, 1, 50);
        assert(editor.saveTheme(false));
        const FXint savedIndex = editor.replaceIndex;
        assert(savedIndex > 0 && Theme::current(&app).effect == effect);
        editor.onStart(NULL, FXSEL(SEL_COMMAND, ThemeEditor::ID_START_CURRENT), NULL);
        assert(editor.replaceIndex == savedIndex);
        assert(editor.draft.effect == effect);
        assert(editor.draft.property("list", "foreground") == "#13579B");
        editor.draft.setProperty("headers", "foreground", "#2468AC");
        ActionTimer overwrite([&] {
            FXWindow* dialog = app.getModalWindow();
            FXButton* button = dialog ? findButton(dialog, "Overwrite") : NULL;
            assert(button);
            button->getTarget()->handle(button, FXSEL(SEL_COMMAND, button->getSelector()), NULL);
        });
        app.addTimeout(&overwrite, 1, 50);
        assert(editor.saveTheme(false));
        Theme reloaded;
        assert(preferences.resolveTheme(preferences.Themes[savedIndex], reloaded));
        assert(reloaded.effect == effect);
        assert(reloaded.property("list", "foreground") == "#13579B");
        assert(reloaded.property("headers", "foreground") == "#2468AC");
        puts("PASS: Edit current uses the freshly saved appearance and preserves it when overwritten");
    }

    static void keyBindingsCancel(FXApp& app, XFileExplorer& window)
    {
        app.reg().writeStringEntry("KEYBINDINGS", "open", "Ctrl-O");
        app.reg().writeStringEntry("KEYBINDINGS", "refresh", "Ctrl-R");
        assert(app.reg().write());
        PreferencesBox preferences(&window);
        preferences.create();
        auto listFor = [](KeyBindingsBox* dialog, FXint page) {
            FXTabBook* tabs = dynamic_cast<FXTabBook*>(findClass(dialog, "FXTabBook"));
            assert(tabs);
            IconList* list = dynamic_cast<IconList*>(findClass(tabs->childAtIndex(2 * page + 1), "IconList"));
            assert(list);
            return list;
        };
        auto rowFor = [](IconList* list, const FXString& key) {
            for (FXint i = 0; i < list->getNumItems(); ++i)
                if (list->getItemText(i).section('\t', 1) == key) return i;
            return -1;
        };
        auto assign = [&](KeyBindingsBox* dialog, FXint page, const FXString& key, FXint code,
                          const FXString& expected) {
            IconList* list = listFor(dialog, page);
            const FXint row = rowFor(list, key);
            assert(row >= 0);
            list->selectItem(row);
            ActionTimer enter([&] {
                KeyBindingsDialog* input = dynamic_cast<KeyBindingsDialog*>(app.getModalWindow());
                assert(input);
                FXEvent event = {};
                event.code = code;
                input->onCmdKeyPress(NULL, 0, &event);
                input->handle(input, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            app.addTimeout(&enter, 1, 50);
            if (page) assert(dialog->onCmdDefineXfeKeyBindings(NULL, 0, NULL));
            else assert(dialog->onCmdDefineGlbKeyBindings(NULL, 0, NULL));
            assert(list->getItemText(row).rafter('\t') == expected);
        };
        const char* selectedRoute = getenv("SWORDFISH_TEST_BINDING_CANCEL_ONLY");
        for (const char* route : {"button", "escape", "close"})
        {
            if (selectedRoute && FXString(selectedRoute) != "1" && FXString(selectedRoute) != route) continue;
            ActionTimer dismiss([&] {
                KeyBindingsBox* dialog = dynamic_cast<KeyBindingsBox*>(app.getModalWindow());
                assert(dialog);
                assign(dialog, 0, "open", KEY_F13, "F13");
                assign(dialog, 1, "refresh", KEY_F14, "F14");
                if (FXString(route) == "button")
                    dialog->handle(dialog, FXSEL(SEL_COMMAND, KeyBindingsBox::ID_CANCEL), NULL);
                else if (FXString(route) == "escape")
                {
                    FXEvent event = {};
                    event.code = KEY_Escape;
                    dialog->handle(dialog, FXSEL(SEL_KEYPRESS, 0), &event);
                }
                else dialog->handle(dialog, FXSEL(SEL_CLOSE, 0), NULL);
            });
            app.addTimeout(&dismiss, 1, 50);
            preferences.onCmdChangeKeyBindings(NULL, 0, NULL);
            ActionTimer reopen([&] {
                KeyBindingsBox* dialog = dynamic_cast<KeyBindingsBox*>(app.getModalWindow());
                assert(dialog);
                IconList* global = listFor(dialog, 0);
                IconList* filemanager = listFor(dialog, 1);
                const FXint open = rowFor(global, "open"), refresh = rowFor(filemanager, "refresh");
                assert(open >= 0 && refresh >= 0);
                assert(global->getItemText(open).rafter('\t') == "Ctrl-O");
                assert(filemanager->getItemText(refresh).rafter('\t') == "Ctrl-R");
                dialog->handle(dialog, FXSEL(SEL_COMMAND, KeyBindingsBox::ID_ACCEPT), NULL);
            });
            app.addTimeout(&reopen, 1, 50);
            preferences.onCmdChangeKeyBindings(NULL, 0, NULL);
            FXRegistry disk(app.getAppName(), app.getVendorName());
            assert(disk.read());
            assert(FXString(disk.readStringEntry("KEYBINDINGS", "open", "")) == "Ctrl-O");
            assert(FXString(disk.readStringEntry("KEYBINDINGS", "refresh", "")) == "Ctrl-R");
            printf("PASS: key bindings %s restores both lists after reopening and Accept\n", route);
        }
        bool restartPrompt = false;
        ActionTimer restart([&] {
            MessageBox* message = dynamic_cast<MessageBox*>(app.getModalWindow());
            assert(message && message->getTitle() == "Restart");
            restartPrompt = true;
            message->handle(message, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_CANCEL), NULL);
        });
        ActionTimer save([&] {
            KeyBindingsBox* dialog = dynamic_cast<KeyBindingsBox*>(app.getModalWindow());
            assert(dialog);
            assign(dialog, 0, "open", KEY_F13, "F13");
            app.addTimeout(&restart, 1, 50);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, KeyBindingsBox::ID_ACCEPT), NULL);
        });
        app.addTimeout(&save, 1, 50);
        preferences.onCmdChangeKeyBindings(NULL, 0, NULL);
        assert(restartPrompt);
        FXRegistry saved(app.getAppName(), app.getVendorName());
        assert(saved.read());
        assert(FXString(saved.readStringEntry("KEYBINDINGS", "open", "")) == "F13");
        ActionTimer cancelAfterSave([&] {
            KeyBindingsBox* dialog = dynamic_cast<KeyBindingsBox*>(app.getModalWindow());
            assert(dialog);
            IconList* global = listFor(dialog, 0);
            const FXint open = rowFor(global, "open");
            assert(open >= 0 && global->getItemText(open).rafter('\t') == "F13");
            assign(dialog, 0, "open", KEY_F14, "F14");
            dialog->handle(dialog, FXSEL(SEL_CLOSE, 0), NULL);
        });
        app.addTimeout(&cancelAfterSave, 1, 50);
        preferences.onCmdChangeKeyBindings(NULL, 0, NULL);
        ActionTimer verifySaved([&] {
            KeyBindingsBox* dialog = dynamic_cast<KeyBindingsBox*>(app.getModalWindow());
            assert(dialog);
            IconList* global = listFor(dialog, 0);
            const FXint open = rowFor(global, "open");
            assert(open >= 0 && global->getItemText(open).rafter('\t') == "F13");
            dialog->handle(dialog, FXSEL(SEL_COMMAND, KeyBindingsBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&verifySaved, 1, 50);
        preferences.onCmdChangeKeyBindings(NULL, 0, NULL);
        puts("PASS: accepted key bindings persist and later dismissal preserves them");
    }

    static void mountTimeoutRollback(FXApp& app, XFileExplorer& window)
    {
#if defined(linux)
        app.reg().writeUnsignedEntry("OPTIONS", "mount_timeout", 42);
        assert(app.reg().write());
        PreferencesBox preferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                   app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        preferences.create();
        std::function<FXSpinner*(FXWindow*)> findSpinner = [&](FXWindow* parent) -> FXSpinner* {
            FXSpinner* spinner = dynamic_cast<FXSpinner*>(parent);
            if (spinner && spinner->getTarget() == &preferences &&
                spinner->getSelector() == PreferencesBox::ID_MOUNT_TIMEOUT) return spinner;
            for (FXWindow* child = parent->getFirst(); child; child = child->getNext())
                if (FXSpinner* found = findSpinner(child)) return found;
            return NULL;
        };
        FXSpinner* spinner = findSpinner(&preferences);
        assert(spinner && spinner->getValue() == 42);
        ActionTimer cancel([&] {
            spinner->setValue(1);
            preferences.handle(spinner, FXSEL(SEL_COMMAND, PreferencesBox::ID_MOUNT_TIMEOUT), NULL);
            assert(app.reg().readUnsignedEntry("OPTIONS", "mount_timeout", 0) == 42);
            FXRegistry unchanged(app.getAppName(), app.getVendorName());
            assert(unchanged.read());
            assert(unchanged.readUnsignedEntry("OPTIONS", "mount_timeout", 0) == 42);
            preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&cancel, 1, 50);
        assert(!preferences.execute(PLACEMENT_SCREEN));
        FXRegistry disk(app.getAppName(), app.getVendorName());
        assert(disk.read());
        assert(app.reg().readUnsignedEntry("OPTIONS", "mount_timeout", 0) == 42);
        assert(disk.readUnsignedEntry("OPTIONS", "mount_timeout", 0) == 42);
        ActionTimer apply([&] {
            assert(spinner->getValue() == 42);
            spinner->setValue(73);
            preferences.handle(spinner, FXSEL(SEL_COMMAND, PreferencesBox::ID_MOUNT_TIMEOUT), NULL);
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_APPLY), NULL));
            spinner->setValue(98);
            preferences.handle(spinner, FXSEL(SEL_COMMAND, PreferencesBox::ID_MOUNT_TIMEOUT), NULL);
            preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&apply, 1, 50);
        assert(!preferences.execute(PLACEMENT_SCREEN));
        FXRegistry applied(app.getAppName(), app.getVendorName());
        assert(applied.read());
        assert(app.reg().readUnsignedEntry("OPTIONS", "mount_timeout", 0) == 73);
        assert(applied.readUnsignedEntry("OPTIONS", "mount_timeout", 0) == 73);
        assert(spinner->getValue() == 73);
        ActionTimer accept([&] {
            assert(spinner->getValue() == 73);
            spinner->setValue(300);
            preferences.handle(spinner, FXSEL(SEL_COMMAND, PreferencesBox::ID_MOUNT_TIMEOUT), NULL);
            preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_ACCEPT), NULL);
        });
        app.addTimeout(&accept, 1, 50);
        assert(preferences.execute(PLACEMENT_SCREEN));
        FXRegistry accepted(app.getAppName(), app.getVendorName());
        assert(accepted.read());
        assert(app.reg().readUnsignedEntry("OPTIONS", "mount_timeout", 0) == 300);
        assert(accepted.readUnsignedEntry("OPTIONS", "mount_timeout", 0) == 300);
        puts("PASS: mount warning delay changes only on Apply or OK, and Cancel restores it");
#else
        puts("SKIP: mount warning delay is Linux-only");
#endif
    }

    static void preferencesDirectoryModes(FXApp& app, XFileExplorer& window)
    {
        app.reg().writeUnsignedEntry("OPTIONS", "startdir_mode", START_HOMEDIR);
        app.reg().writeUnsignedEntry("OPTIONS", "newtabdir_mode", NEWTAB_HOMEDIR);
        PreferencesBox preferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                   app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        preferences.create();
        ActionTimer first([&] {
            assert(app.getModalWindow() == &preferences);
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_START_CURRENTDIR), NULL));
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_NEWTAB_ROOTDIR), NULL));
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_APPLY), NULL));
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_START_LASTDIR), NULL));
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_NEWTAB_CURRENTDIR), NULL));
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_CANCEL), NULL));
        });
        app.addTimeout(&first, 1, 50);
        assert(!preferences.execute(PLACEMENT_SCREEN));
        ActionTimer reopen([&] {
            assert(app.getModalWindow() == &preferences);
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_ACCEPT), NULL));
        });
        app.addTimeout(&reopen, 1, 50);
        assert(preferences.execute(PLACEMENT_SCREEN));
        const char* mode = getenv("SWORDFISH_TEST_DIRECTORY_MODES_ONLY");
        if (!mode || FXString(mode) != "newtab")
            assert(app.reg().readUnsignedEntry("OPTIONS", "startdir_mode", START_HOMEDIR) == START_CURRENTDIR);
        assert(app.reg().readUnsignedEntry("OPTIONS", "newtabdir_mode", NEWTAB_HOMEDIR) == NEWTAB_ROOTDIR);
        puts("PASS: applied startup and new-tab choices survive Cancel, reopen and OK");
    }

    static void themeLibraryTiming(FXApp& app, XFileExplorer& window)
    {
        const FXString bundled = FXPath::directory(execpath) +
            "/../share/swordfish/themes/porcelain-blue.swordfish-theme";
        const FXString root = xf_userdatahome() + "/themes/colors/";
        for (FXint count : {1, 108})
        {
            const FXint start = count == 1 ? 0 : 1;
            for (FXint i = start; i < count; ++i)
            {
                const FXString name = "Timing fixture " + FXStringVal(i);
                const FXString folder = root + name;
                assert(xf_mkpath(folder.text(), 0755) == 0);
                copyThemeWithName(bundled, folder + "/theme.swordfish-theme", name);
                if (getenv("SWORDFISH_TEST_THEME_TIMING_PROPERTIES"))
                {
                    std::ofstream output((folder + "/theme.swordfish-theme").text(), std::ios::app);
                    output << "theme_details=";
                    for (FXint property = 0; property < 1000; ++property)
                    {
                        if (property) output << '&';
                        output << "palette.slot-" << property << "=colour";
                    }
                    output << '\n';
                    assert(output.good());
                }
            }
            PreferencesBox preferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                       app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
            preferences.create();
            preferences.rememberPreferences();
            assert(preferences.themeLibraryFiles.size() == static_cast<size_t>(count));

            auto started = std::chrono::steady_clock::now();
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_ACCEPT), NULL));
            auto unchanged = std::chrono::steady_clock::now();
            const auto unchangedMs = std::chrono::duration_cast<std::chrono::milliseconds>(unchanged - started).count();
            preferences.themesList->setCurrentItem(count == 1 ? 1 : 2);
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_THEME), NULL));
            started = std::chrono::steady_clock::now();
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_APPLY), NULL));
            auto changed = std::chrono::steady_clock::now();
            printf("TIMING: themes=%d unchanged-ok-ms=%lld changed-apply-ms=%lld\n", count,
                   static_cast<long long>(unchangedMs),
                   static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(changed - started).count()));
        }
    }

    static void removeSelectedTheme(FXApp& app, XFileExplorer& window)
    {
        const Theme original = Theme::current(&app);
        PreferencesBox preferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                   app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        preferences.create();
        preferences.rememberPreferences();
        const Theme displayed = preferences.currTheme;

        Theme removed = original;
        removed.name = "Removal selection fixture";
        removed.color[0] = original.color[0] == FXRGB(12, 34, 56) ? FXRGB(78, 90, 12) : FXRGB(12, 34, 56);
        preferences.Themes.push_back(removed);
        assert(preferences.saveCustomThemes(preferences.Themes));
        const FXString file = preferences.themeLibraryFiles.at(removed.name);
        const FXint index = static_cast<FXint>(preferences.Themes.size()) - 1;
        preferences.themesList->appendItem(removed.name);
        preferences.themesList->setCurrentItem(index);
        assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_THEME), NULL));
        assert(preferences.currTheme == removed);
        assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_THEME_REMOVE), NULL));
        assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_ACCEPT), NULL));
        assert(!xf_existfile(file));
        assert(Theme::current(&app) == original);
        assert(app.getBaseColor() == original.color[0]);
        assert(preferences.themesList->getCurrentItem() == 0);
        assert(preferences.currTheme == displayed);
        puts("PASS: removing a selected inactive theme leaves the current appearance unchanged");
    }

    static void themePersistence(FXApp& app, XFileExplorer& window)
    {
        FXString fifoFolder = xf_userdatahome() + "/themes/colors/FIFO theme";
        assert(xf_mkpath(fifoFolder.text(), 0755) == 0);
        FXString fifoFile = fifoFolder + "/theme.swordfish-theme";
        unlink(fifoFile.text());
        assert(mkfifo(fifoFile.text(), 0600) == 0);

        PreferencesBox preferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                   app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        preferences.create();
        preferences.numDefaultThemes = 0;
        preferences.themeLibraryFiles.clear();

        Theme hidden;
        hidden.name = ".Blue";
        hidden.tip = "Hidden name fixture";
        hidden.effect = "fill=solid colors=#FFFFFF";
        vector_Theme hiddenThemes;
        hiddenThemes.push_back(hidden);
        assert(!preferences.saveCustomThemes(hiddenThemes));

        Theme oversized = hidden;
        oversized.name = "Oversized theme";
        for (FXint i = 0; i < 900; ++i)
            oversized.properties["palette.slot-" + FXStringVal(i)] = FXString('A', 90);
        vector_Theme oversizedThemes;
        oversizedThemes.push_back(oversized);
        assert(!preferences.saveCustomThemes(oversizedThemes));
        puts("PASS: hidden names and unreadable oversized themes are rejected before library replacement");
    }

    static void preferencesCancel(FXApp& app, XFileExplorer& window)
    {
        const Theme original = Theme::current(&app);
        const FXbool hadName = app.reg().existingEntry("SETTINGS", "theme_name");
        const FXString originalName = app.reg().readStringEntry("SETTINGS", "theme_name", "");
        const char* selectedRoute = getenv("SWORDFISH_TEST_PREFERENCES_CANCEL_ONLY");
        assert(!selectedRoute || FXString(selectedRoute) == "1" || FXString(selectedRoute) == "button" ||
               FXString(selectedRoute) == "escape" || FXString(selectedRoute) == "close");
        for (const char* route : {"button", "escape", "close"})
        {
            if (selectedRoute && FXString(selectedRoute) != "1" && FXString(selectedRoute) != route) continue;
            PreferencesBox preferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                       app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
            preferences.create();
            preferences.rememberPreferences();
            Theme retained = original;
            retained.name = FXString("Cancel retained theme ") + route;
            assert(preferences.saveEditedTheme(retained, -1));
            const FXint retainedIndex = preferences.themesList->getCurrentItem();
            const FXString retainedFile = preferences.themeLibraryFiles.at(retained.name);
            const FXString suffix = preferences.copysuffix->getText();
            Theme explicitSave = retained;
            explicitSave.name += " explicit save";
            explicitSave.setProperty("list", "foreground", "#28496A");
            ActionTimer dismiss([&] {
                assert(app.getModalWindow() == &preferences);
                preferences.themesList->setCurrentItem(retainedIndex);
                assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_THEME_REMOVE), NULL));
                assert(xf_existfile(retainedFile));
                assert(preferences.saveEditedTheme(explicitSave, -1));
                preferences.copysuffix->setText("discard this pending suffix");
                if (FXString(route) == "button")
                {
                    FXButton* cancel = findButton(&preferences, "Cancel");
                    assert(cancel);
                    assert(cancel->getTarget()->handle(cancel, FXSEL(SEL_COMMAND, cancel->getSelector()), NULL));
                }
                else if (FXString(route) == "escape")
                {
                    FXEvent event = {};
                    event.code = KEY_Escape;
                    assert(preferences.handle(&preferences, FXSEL(SEL_KEYPRESS, 0), &event));
                }
                else
                    assert(preferences.handle(&preferences, FXSEL(SEL_CLOSE, 0), NULL));
            });
            app.addTimeout(&dismiss, 1, 50);
            assert(!preferences.execute(PLACEMENT_SCREEN));
            assert(!preferences.shown());
            assert(preferences.currTheme.name == explicitSave.name);
            assert(Theme::current(&app) == explicitSave);
            const FXString explicitFile = preferences.themeLibraryFiles.at(explicitSave.name);
            ActionTimer reopen([&] {
                assert(app.getModalWindow() == &preferences);
                assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_APPLY), NULL));
                assert(xf_existfile(retainedFile) && xf_existfile(explicitFile));
                Theme reloaded;
                assert(preferences.resolveTheme(preferences.Themes.back(), reloaded));
                assert(reloaded == explicitSave);
                auto retainedRow = std::find_if(preferences.Themes.begin(), preferences.Themes.end(),
                    [&](const Theme& theme) { return theme.name == retained.name; });
                assert(retainedRow != preferences.Themes.end());
                assert(preferences.copysuffix->getText() == suffix);
                assert(FXString(app.reg().readStringEntry("SETTINGS", "theme_name", "")) == explicitSave.name);
                preferences.themesList->setCurrentItem(std::distance(preferences.Themes.begin(), retainedRow));
                assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_THEME_REMOVE), NULL));
                assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_APPLY), NULL));
                assert(!xf_existfile(retainedFile) && xf_existfile(explicitFile));
                preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_CANCEL), NULL);
            });
            app.addTimeout(&reopen, 1, 50);
            assert(!preferences.execute(PLACEMENT_SCREEN));
            vector_Theme withoutFixture = preferences.Themes;
            withoutFixture.erase(std::remove_if(withoutFixture.begin(), withoutFixture.end(),
                [&](const Theme& theme) { return theme.name == explicitSave.name; }), withoutFixture.end());
            assert(preferences.saveCustomThemes(withoutFixture));
            assert(!xf_existfile(explicitFile));
            original.writeActive(app.reg());
            if (hadName) app.reg().writeStringEntry("SETTINGS", "theme_name", originalName.text());
            else app.reg().deleteEntry("SETTINGS", "theme_name");
            assert(app.reg().write());
            window.applyTheme(original);
            printf("PASS: Preferences %s rolls back staged deletion and edits, preserves explicit Save, and permits applied removal\n",
                   route);
        }
    }

    static void fileManagerBindings(FXApp& app, XFileExplorer& window)
    {
        PreferencesBox preferences(&window);
        preferences.create();
        ActionTimer inspect([&] {
            KeyBindingsBox* dialog = dynamic_cast<KeyBindingsBox*>(app.getModalWindow());
            assert(dialog);
            FXTabBook* tabs = dynamic_cast<FXTabBook*>(findClass(dialog, "FXTabBook"));
            assert(tabs);
            auto row = [](IconList* list, const FXString& key) {
                for (FXint i = 0; i < list->getNumItems(); ++i)
                    if (list->getItemText(i).section('\t', 1) == key) return i;
                return -1;
            };
            auto assign = [&](IconList* list, const FXString& action, FXint code, FXbool global,
                              const FXString& binding, FXbool conflict) {
                const FXint index = row(list, action);
                assert(index >= 0);
                list->selectItem(index);
                const FXString original = list->getItemText(index);
                bool rejected = false;
                ActionTimer dismiss([&] {
                    MessageBox* error = dynamic_cast<MessageBox*>(app.getModalWindow());
                    assert(conflict && error && error->getText().contains("already used in the Swordfish section"));
                    assert(error->getText().contains(binding));
                    rejected = true;
                    if (!global) screenshot(error, code == KEY_z ? "binding-conflict-undo" : "binding-conflict-redo");
                    error->handle(error, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
                });
                ActionTimer edit([&] {
                    KeyBindingsDialog* input = dynamic_cast<KeyBindingsDialog*>(app.getModalWindow());
                    assert(input);
                    if (global && code == KEY_z) screenshot(input, "binding-modify");
                    FXEvent key = {};
                    key.code = code;
                    key.state = CONTROLMASK | (binding.contains("Shift") ? SHIFTMASK : 0);
                    input->onCmdKeyPress(NULL, 0, &key);
                    app.addTimeout(&dismiss, 1, 100);
                    input->handle(input, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
                });
                app.addTimeout(&edit, 1, 50);
                if (global) dialog->onCmdDefineGlbKeyBindings(NULL, 0, NULL);
                else dialog->onCmdDefineXfeKeyBindings(NULL, 0, NULL);
                app.removeTimeout(&dismiss, 1);
                assert(rejected == conflict);
                if (conflict) assert(list->getItemText(index) == original);
                else assert(list->getItemText(index).rafter('\t') == binding);
            };
            for (FXint page : {1, 0})
            {
                tabs->setCurrent(page, true);
                IconList* list = dynamic_cast<IconList*>(findClass(tabs->childAtIndex(2 * page + 1), "IconList"));
                assert(list);
                assign(list, page ? "refresh" : "go_back", KEY_z, !page, "Ctrl-Z", true);
                assign(list, page ? "refresh" : "go_back", KEY_y, !page, "Ctrl-Y", true);
                if (page) assert(row(list, "undo") >= 0 && row(list, "redo") >= 0);
                if (getenv("SWORDFISH_THEME_SCREENSHOTS"))
                {
                    if (page) list->makeItemVisible(row(list, "undo"));
                    pump(app);
                    screenshot(dialog, page ? "bindings-swordfish" : "bindings-global");
                }
            }
            assert(tabs->numChildren() == 4);
            if (getenv("SWORDFISH_THEME_SCREENSHOTS"))
            {
                dialog->resize(620, 460);
                tabs->setCurrent(1, true);
                pump(app);
                screenshot(dialog, "bindings-swordfish-narrow");
                tabs->setCurrent(0, true);
                pump(app);
                screenshot(dialog, "bindings-global-narrow");
                dialog->resize(800, 600);
                pump(app);
                screenshot(dialog, "bindings-global-restored");
            }
            IconList* global = dynamic_cast<IconList*>(findClass(tabs->childAtIndex(1), "IconList"));
            assert(global && row(global, "search") >= 0);
            assign(global, "go_back", KEY_p, true, "Ctrl-P", false);
            assign(global, "go_back", KEY_g, true, "Ctrl-G", false);
            assign(global, "go_back", KEY_g, true, "Ctrl-Shift-G", false);
            assert(row(global, "print") < 0 && row(global, "search_prev") < 0 && row(global, "search_next") < 0);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, KeyBindingsBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&inspect, 1, 100);
        preferences.onCmdChangeKeyBindings(NULL, 0, NULL);
        puts("PASS: Undo and Redo block conflicts; retired Print and Find shortcuts can be reassigned");
    }

    static void dialogs(FXApp& app, XFileExplorer& window)
    {
        checkDialogLayout(app, window);
        PreferencesBox preferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                   app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        exerciseDialog(preferences, "OK", "Cancel", "preferences");
        ThemeEditor editor(&preferences, &window, preferences.Themes, 0, ThemeEditor::EDIT_CURRENT);
        exerciseDialog(editor, "Save", "Close", "theme-editor");
        editor.show(PLACEMENT_SCREEN);
        for (const char* key : {"effect", "background_image"})
        {
            editor.selectElement(FXString(key) == "effect" ? "list" : "main");
            auto property = std::find(editor.propertyKeys.begin(), editor.propertyKeys.end(), key);
            assert(property != editor.propertyKeys.end());
            editor.properties->setCurrentItem(std::distance(editor.propertyKeys.begin(), property));
            ActionTimer inspect([&]()
            {
                FXTopWindow* popup = dynamic_cast<FXTopWindow*>(app.getModalWindow());
                assert(popup);
                FXint width = popup->getWidth(), height = popup->getHeight();
                FXTabBook* tabs = FXString(key) == "effect" ?
                    dynamic_cast<FXTabBook*>(findClass(popup, "FXTabBook")) : NULL;
                for (FXint page = 0; page < (tabs ? 3 : 1); ++page)
                {
                    if (tabs) tabs->setCurrent(page, true);
                    popup->resize(width, height);
                    pump(app);
                    checkActionRow(*popup, "Apply to mockup", "Cancel");
                    FXString name = FXString(key) + "-" + FXStringVal(page);
                    screenshot(popup, (name + "-default").text());
                    popup->resize(480, 300);
                    pump(app);
                    checkActionRow(*popup, "Apply to mockup", "Cancel");
                    screenshot(popup, (name + "-narrow").text());
                }
                FXButton* cancel = findButton(popup, "Cancel");
                cancel->getTarget()->handle(cancel, FXSEL(SEL_COMMAND, cancel->getSelector()), NULL);
            });
            app.addTimeout(&inspect, 1, 150);
            editor.onEditProperty(NULL, 0, NULL);
        }
        editor.hide();
        puts("PASS: Preferences and Theme Editor keep ordered actions outside scrolling content");
    }

    static void themeBoundary(FXApp& app, XFileExplorer& window, const FXString& fixture)
    {
        const FXString originalExec = execpath;
        const FXString bundled = FXPath::directory(execpath) + "/../share/swordfish/themes";
        const Theme original = Theme::current(&app);
        const FXString originalName = app.reg().readStringEntry("SETTINGS", "theme_name", "");
        const FXbool hadName = app.reg().existingEntry("SETTINGS", "theme_name");
        const char* selectedScenario = getenv("SWORDFISH_TEST_THEME_BOUNDARY_ONLY");
        assert(!selectedScenario || FXString(selectedScenario) == "1" || FXString(selectedScenario) == "missing" ||
               FXString(selectedScenario) == "invalid" || FXString(selectedScenario) == "empty");
        for (const char* scenario : {"missing", "invalid", "empty"})
        {
            if (selectedScenario && FXString(selectedScenario) != "1" && FXString(selectedScenario) != scenario) continue;
            const FXString prefix = fixture + "/themes-" + scenario;
            const FXString themes = prefix + "/share/swordfish/themes";
            assert(xf_mkpath(themes.text(), 0755) == 0);
            FXDir entries;
            assert(entries.open(bundled));
            while (entries.next())
            {
                const FXString name = entries.name();
                if (FXPath::extension(name) != "swordfish-theme" || FXString(scenario) == "empty") continue;
                if (name == "porcelain-blue.swordfish-theme")
                {
                    if (FXString(scenario) == "invalid")
                    {
                        std::ofstream output((themes + "/" + name).text());
                        output << "not a valid theme\n";
                        assert(output.good());
                    }
                    continue;
                }
                assert(FXFile::copyFiles(bundled + "/" + name, themes + "/" + name, false));
            }
            const FXString library = xf_userdatahome() + "/themes/colors/";
            const FXString alphaFile = library + "C09 Alpha/theme.swordfish-theme";
            const FXString betaFile = library + "C09 Beta/theme.swordfish-theme";
            assert(xf_mkpath(FXPath::directory(alphaFile).text(), 0755) == 0);
            assert(xf_mkpath(FXPath::directory(betaFile).text(), 0755) == 0);
            copyThemeWithName(bundled + "/porcelain-blue.swordfish-theme", alphaFile, "C09 Alpha");
            copyThemeWithName(bundled + "/porcelain-blue.swordfish-theme", betaFile, "C09 Beta");
            FXString legacy = "C09 Legacy;Legacy theme;";
            for (FXint i = 0; i < NUM_COLORS; ++i) legacy += FXStringVal(original.color[i]) + ";";
            legacy += original.effect + ";" + original.encodeProperties() + ";";
            app.reg().writeStringEntry("THEMES", "theme0", legacy.text());
            execpath = prefix + "/bin/swordfish";
            PreferencesBox preferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                       app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
            execpath = originalExec;
            preferences.create();
            preferences.rememberPreferences();
            auto row = [&](const FXString& name) {
                for (FXint i = 0; i < static_cast<FXint>(preferences.Themes.size()); ++i)
                    if (preferences.Themes[i].name == name) return i;
                return -1;
            };
            const FXint alpha = row("C09 Alpha");
            assert(alpha >= 0 && row("C09 Beta") >= 0 && row("C09 Legacy") >= 0);
            const FXString suffix = preferences.copysuffix->getText();
            preferences.copysuffix->setText(suffix + " C09");
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_APPLY), NULL));
            assert(xf_existfile(alphaFile) && xf_existfile(betaFile));
            auto migrated = preferences.themeLibraryFiles.find("C09 Legacy");
            assert(migrated != preferences.themeLibraryFiles.end() && xf_existfile(migrated->second));
            const FXString legacyFile = migrated->second;
            Theme edited;
            assert(preferences.resolveTheme(preferences.Themes[alpha], edited));
            edited.setProperty("list", "foreground", "#28496A");
            assert(preferences.saveEditedTheme(edited, alpha));
            {
                ThemeEditor editor(&preferences, &window, preferences.Themes, alpha, ThemeEditor::EDIT_CURRENT);
                assert(editor.isReady() && editor.replaceIndex == alpha);
                editor.create();
                editor.draft.setProperty("headers", "foreground", "#193857");
                ActionTimer overwrite([&] {
                    FXWindow* dialog = app.getModalWindow();
                    assert(dialog);
                    FXButton* button = findButton(dialog, "Overwrite");
                    assert(button);
                    button->getTarget()->handle(button, FXSEL(SEL_COMMAND, button->getSelector()), NULL);
                });
                app.addTimeout(&overwrite, 1, 50);
                assert(editor.saveTheme(false));
                app.removeTimeout(&overwrite, 1);
            }
            Theme reloaded;
            assert(preferences.resolveTheme(preferences.Themes[alpha], reloaded));
            assert(reloaded.property("list", "foreground") == "#28496A");
            assert(reloaded.property("headers", "foreground") == "#193857");
            preferences.themesList->setCurrentItem(row("C09 Legacy"));
            ActionTimer rename([&] {
                InputDialog* dialog = dynamic_cast<InputDialog*>(app.getModalWindow());
                assert(dialog);
                dialog->setText("C09 Renamed");
                dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            app.addTimeout(&rename, 1, 50);
            assert(preferences.onCmdThemeRename(NULL, 0, NULL));
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_APPLY), NULL));
            assert(!xf_existfile(legacyFile));
            assert(xf_existfile(preferences.themeLibraryFiles.at("C09 Renamed")));
            preferences.themesList->setCurrentItem(1);
            assert(!preferences.onCmdThemeRemove(NULL, 0, NULL));
            vector_Theme withoutFixtures = preferences.Themes;
            withoutFixtures.erase(std::remove_if(withoutFixtures.begin(), withoutFixtures.end(),
                [](const Theme& theme) { return theme.name.left(4) == "C09 "; }), withoutFixtures.end());
            assert(preferences.saveCustomThemes(withoutFixtures));
            assert(!xf_existfile(alphaFile) && !xf_existfile(betaFile));
            preferences.copysuffix->setText(suffix);
            preferences.Themes = withoutFixtures;
            preferences.themesList->clearItems();
            for (const Theme& theme : preferences.Themes) preferences.themesList->appendItem(theme.name);
            preferences.themesList->setCurrentItem(0);
            preferences.currTheme = original;
            assert(preferences.handle(&preferences, FXSEL(SEL_COMMAND, PreferencesBox::ID_APPLY), NULL));
            original.writeActive(app.reg());
            if (hadName) app.reg().writeStringEntry("SETTINGS", "theme_name", originalName.text());
            else app.reg().deleteEntry("SETTINGS", "theme_name");
            assert(app.reg().write());
            window.applyTheme(original);
            printf("PASS: %s bundled themes preserve user files and legacy entries; custom editor overwrite and rename work\n",
                   scenario);
        }
    }

    static void run(FXApp& app, XFileExplorer& window)
    {
        screenshot(&window, "layout-icons-main");
        PreferencesBox preferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                   app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        preferences.create();
        preferences.rememberPreferences();
        preferences.show(PLACEMENT_SCREEN);
        pump(app);
        const FXString bundledIconRoot = xf_realpath(FXPath::directory(execpath) + "/../share/swordfish/icons");
        const FXString bundledHuman = xf_realpath(bundledIconRoot + "/GNOME-Human");
        const FXString bundledCommon = xf_realpath(bundledIconRoot + "/gnome-colors-common");
        assert(isFreedesktopIconTheme(bundledHuman) && !isHiddenFreedesktopIconTheme(bundledHuman));
        assert(isFreedesktopIconTheme(bundledCommon) && isHiddenFreedesktopIconTheme(bundledCommon));
        assert(resolveFreedesktopIcon(bundledHuman, "accessories-text-editor", 48).contains("gnome-colors-common"));
        assert(xf_realpath(preferences.iconpath->getText()) == bundledHuman);
        assert(std::find(preferences.iconthemepaths.begin(), preferences.iconthemepaths.end(), bundledHuman) !=
               preferences.iconthemepaths.end());
        assert(std::find(preferences.iconthemepaths.begin(), preferences.iconthemepaths.end(), bundledCommon) ==
               preferences.iconthemepaths.end());
        {
            const FXString gnomeBase = xf_realpath(bundledIconRoot + "/gnome");
            const FXString elementary = xf_realpath(bundledIconRoot + "/elementary-xfce");
            assert(isFreedesktopIconTheme(gnomeBase) && isHiddenFreedesktopIconTheme(gnomeBase));
            assert(std::find(preferences.iconthemepaths.begin(), preferences.iconthemepaths.end(), gnomeBase) ==
                   preferences.iconthemepaths.end());
            assert(std::find(preferences.iconthemepaths.begin(), preferences.iconthemepaths.end(), elementary) !=
                   preferences.iconthemepaths.end());
            bool named = false;
            for (const auto& entry : preferences.iconthemes)
                named = named || (entry.path == elementary && entry.name == "elementary Xfce" && entry.category == 1);
            assert(named);
            // GNOME Colors inherits icons it lacks from the bundled GNOME base theme
            assert(resolveFreedesktopIcon(bundledHuman, "edit-copy", 48).contains("/gnome/48x48/"));
            assert(resolveFreedesktopIcon(elementary, "folder", 16).contains("/elementary-xfce/places/16/"));
            {
                // Soft-edged theme icons keep their pixels so their edges blend into the background
                std::unique_ptr<FXIcon> icon(xf_loadiconfile(&app, elementary, "minidoc.png", 1.0, FXRGB(255, 255, 255)));
                assert(icon && icon->getData());
                FXint soft = 0;
                for (FXint i = 0; i < icon->getWidth() * icon->getHeight(); i++)
                {
                    const FXColor pixel = icon->getData()[i];
                    if (FXALPHAVAL(pixel) == 0 || FXALPHAVAL(pixel) == 255) continue;
                    soft++;
                    assert(FXREDVAL(pixel) >= 254 - FXALPHAVAL(pixel));
                }
                assert(soft > 0);
            }
            for (const char* retired : {"default-theme", "Adwaita", "gnome-human", "gnome-theme"})
                assert(std::find(preferences.iconthemepaths.begin(), preferences.iconthemepaths.end(),
                                 xf_realpath(bundledIconRoot + "/" + retired)) == preferences.iconthemepaths.end());
            puts("PASS: bundled GNOME base is hidden and elementary Xfce is selectable");
        }
        {
            FXSettings settings;
            auto selected = [&settings]() { return xf_realpath(settings.readStringEntry("SETTINGS", "iconpath", "")); };
            const FXString scratch = window.getLeftPanel()->getDirectory() + "/retired-icon-themes";
            const FXString oldFormat = scratch + "/Old format";
            assert(xf_mkpath(oldFormat.text(), 0755) == 0);
            assert(FXFile::copy(bundledIconRoot + "/default-theme/bigfolder.png", oldFormat + "/bigfolder.png"));
            // A machine that also has a theme with a retired built-in name must not
            // change the outcome, while a recorded installed-theme choice (the old
            // "<name>-system" form) is kept when this machine has that theme (S20-001)
            const FXString installedRoot = scratch + "/system-data";
            const FXString installedTheme = installedRoot + "/icons/Obsidian-Aqua";
            const FXString places = installedTheme + "/16x16/places";
            assert(xf_mkpath(places.text(), 0755) == 0);
            {
                std::ofstream index((installedTheme + "/index.theme").text());
                index << "[Icon Theme]\nName=Obsidian-Aqua\nDirectories=16x16/places\n\n"
                         "[16x16/places]\nSize=16\nType=Fixed\nContext=Places\n";
            }
            assert(FXFile::copy(bundledIconRoot + "/default-theme/bigfolder.png",
                                installedTheme + "/16x16/places/bigfolder.png"));
            const char* previousDirs = getenv("XDG_DATA_DIRS");
            const FXString savedDirs = previousDirs ? previousDirs : "";
            assert(setenv("XDG_DATA_DIRS", installedRoot.text(), 1) == 0);
            const char* cases[][2] = {
                {"/usr/share/swordfish/icons/gnome-human", "GNOME-Human"},
                {"/usr/share/swordfish/icons/gnome-brave/", "GNOME-Brave"},
                {"/opt/swordfish/share/swordfish/icons/gnome-dust", "GNOME-Dust"},
                {"/usr/share/swordfish/icons/xfce-theme", "GNOME-Human"},
                {"/usr/share/swordfish/icons/Obsidian-Aqua", "GNOME-Human"},
                {"~/.config/swordfish/icons/No such installed theme-system", "GNOME-Human"},
            };
            for (const auto& item : cases)
            {
                settings.writeStringEntry("SETTINGS", "iconpath", item[0]);
                migrateRetiredIconTheme(settings);
                assert(selected() ==
                       xf_realpath(bundledIconRoot + "/" + item[1]));
            }
            // The recorded installed-theme choice is kept when the machine has it
            settings.writeStringEntry("SETTINGS", "iconpath",
                                      "~/.config/swordfish/icons/Obsidian-Aqua-system");
            migrateRetiredIconTheme(settings);
            assert(selected() == xf_realpath(installedTheme));
            if (previousDirs) assert(setenv("XDG_DATA_DIRS", savedDirs.text(), 1) == 0);
            else assert(unsetenv("XDG_DATA_DIRS") == 0);
            settings.writeStringEntry("SETTINGS", "iconpath", (bundledIconRoot + "/default-theme").text());
            migrateRetiredIconTheme(settings);
            assert(selected() == xf_realpath(defaultIconThemePath()));
            settings.writeStringEntry("SETTINGS", "iconpath", oldFormat.text());
            migrateRetiredIconTheme(settings);
            assert(selected() == xf_realpath(defaultIconThemePath()));
            settings.writeStringEntry("SETTINGS", "iconpath", (bundledIconRoot + "/gnome-colors-common").text());
            migrateRetiredIconTheme(settings);
            assert(selected() == xf_realpath(defaultIconThemePath()));
            // Valid selections and unknown missing themes are left alone
            for (const FXString& kept : {xf_realpath(bundledIconRoot + "/GNOME-Wise"),
                                         FXString("/media/unmounted/My theme")})
            {
                settings.writeStringEntry("SETTINGS", "iconpath", kept.text());
                migrateRetiredIconTheme(settings);
                assert(selected() == kept);
            }
            std::vector<SystemTheme> installed;
            scanSystemThemes(installed);
            if (!installed.empty())
            {
                const FXString converted = "/home/user/.config/swordfish/icons/" + installed[0].id + "-system";
                settings.writeStringEntry("SETTINGS", "iconpath", converted.text());
                migrateRetiredIconTheme(settings);
                assert(selected() == xf_realpath(installed[0].dir));
            }
            FXFile::removeFiles(scratch, true);
            puts("PASS: retired and old-format icon themes migrate to Freedesktop themes");
        }
        {
            const FXString data = window.getLeftPanel()->getDirectory() + "/icon-selector-profile";
            const FXString userTheme = data + "/icons/Fixture dropped theme";
            const FXString invalidTheme = data + "/icons/Invalid dropped theme";
            const FXString longTheme = data + "/icons/Very long icon theme name to verify that previews remain visible in a narrow preferences window";
            assert(xf_mkpath((userTheme + "/16x16/places").text(), 0755) == 0);
            assert(xf_mkpath(invalidTheme.text(), 0755) == 0);
            assert(xf_mkpath(longTheme.text(), 0755) == 0);
            const FXString oldFormatTheme = data + "/icons/Old format dropped theme";
            assert(xf_mkpath((longTheme + "/16x16/places").text(), 0755) == 0);
            assert(xf_mkpath(oldFormatTheme.text(), 0755) == 0);
            assert(FXFile::copy(FXPath::directory(execpath) + "/../share/swordfish/icons/default-theme/bigfolder.png",
                                oldFormatTheme + "/bigfolder.png"));
            {
                std::ofstream index((longTheme + "/index.theme").text());
                index << "[Icon Theme]\nName=" << FXPath::name(longTheme).text()
                      << "\nDirectories=16x16/places\n[16x16/places]\nSize=16\nType=Fixed\n";
            }
            solidPng(app, longTheme + "/16x16/places/folder.png", FXRGB(20, 120, 230));
            {
                std::ofstream index((userTheme + "/index.theme").text());
                index << "[Icon Theme]\nName=Fixture dropped theme\nDirectories=16x16/places\n"
                         "[16x16/places]\nSize=16\nType=Fixed\n";
            }
            solidPng(app, userTheme + "/16x16/places/folder.png", FXRGB(230, 40, 20));
            const char* previous = getenv("SWORDFISH_PORTABLE_DATA");
            const bool hadPrevious = previous != NULL;
            const FXString previousValue = previous ? previous : "";
            assert(setenv("SWORDFISH_PORTABLE_DATA", data.text(), 1) == 0);
            preferences.fillIconThemeList();
            auto found = std::find(preferences.iconthemepaths.begin(), preferences.iconthemepaths.end(), userTheme);
            assert(found != preferences.iconthemepaths.end());
            assert(std::find(preferences.iconthemepaths.begin(), preferences.iconthemepaths.end(), invalidTheme) ==
                   preferences.iconthemepaths.end());
            assert(std::find(preferences.iconthemepaths.begin(), preferences.iconthemepaths.end(), oldFormatTheme) ==
                   preferences.iconthemepaths.end());
            assert(std::find(preferences.iconthemepaths.begin(), preferences.iconthemepaths.end(), longTheme) !=
                   preferences.iconthemepaths.end());
            preferences.iconthemelist->setCurrentItem(std::distance(preferences.iconthemepaths.begin(), found), true);
            assert(preferences.iconpath->getText() == userTheme);
            preferences.iconthemecategory->setCurrentItem(3);
            preferences.iconthemesearch->setText("dRoPpEd ThEmE");
            preferences.onFilterIconThemes(NULL, 0, NULL);
            assert(preferences.iconthemepaths.size() == 1 && preferences.iconthemepaths[0] == userTheme);
            assert(preferences.iconthemelist->isItemSelected(0));
            preferences.iconthemesearch->setText("no such theme 729103");
            preferences.onFilterIconThemes(NULL, 0, NULL);
            assert(preferences.iconthemepaths.empty());
            assert(preferences.iconpath->getText() == userTheme);
            preferences.iconthemesearch->setText("");
            preferences.iconthemecategory->setCurrentItem(0);
            preferences.onFilterIconThemes(NULL, 0, NULL);
            assert(preferences.iconthemelist->getCurrentItem() >= 0);
            assert(preferences.iconthemepaths[preferences.iconthemelist->getCurrentItem()] == userTheme);
            preferences.selectCategory(PreferencesBox::APPEARANCE);
            preferences.categories[PreferencesBox::APPEARANCE].tabs->setCurrent(2, true);
            preferences.iconthemecategory->setCurrentItem(3);
            preferences.iconthemesearch->setText("dropped theme");
            preferences.onFilterIconThemes(NULL, 0, NULL);
            pump(app);
            pump(app);
            assert(preferences.iconthemelist->shown());
            {
                FXDCWindow dc(preferences.iconthemelist);
                FXint redPixels = 0;
                for (FXint y = 2; y < 36; ++y)
                    for (FXint x = FXMAX(2, preferences.iconthemelist->getWidth() - 150);
                         x < preferences.iconthemelist->getWidth() - 2; ++x)
                    {
                        FXColor pixel = dc.readPixel(x, y);
                        if (FXREDVAL(pixel) > 200 && FXGREENVAL(pixel) < 70 && FXBLUEVAL(pixel) < 70)
                            ++redPixels;
                    }
                assert(redPixels >= 100);
            }
            preferences.iconthemecategory->setCurrentItem(0);
            preferences.iconthemesearch->setText("");
            preferences.onFilterIconThemes(NULL, 0, NULL);
            for (int i = 0; i < 5; ++i) pump(app);
            screenshot(&preferences, "icon-themes-default");
            const FXint width = preferences.getWidth(), height = preferences.getHeight();
            preferences.resize(640, 500);
            pump(app);
            screenshot(&preferences, "icon-themes-narrow");
            preferences.iconthemecategory->setCurrentItem(3);
            preferences.iconthemesearch->setText("very long icon theme");
            preferences.onFilterIconThemes(NULL, 0, NULL);
            pump(app);
            screenshot(&preferences, "icon-themes-long");
            preferences.iconthemecategory->setCurrentItem(0);
            preferences.iconthemesearch->setText("no such theme 729103");
            preferences.onFilterIconThemes(NULL, 0, NULL);
            pump(app);
            assert(preferences.iconthemestatus->shown());
            screenshot(&preferences, "icon-themes-empty");
            preferences.resize(width, height);
            preferences.iconthemesearch->setText("");
            preferences.iconpath->setText(preferences.oldiconpath);
            if (hadPrevious) assert(setenv("SWORDFISH_PORTABLE_DATA", previousValue.text(), 1) == 0);
            else assert(unsetenv("SWORDFISH_PORTABLE_DATA") == 0);
            preferences.fillIconThemeList();
            puts("PASS: dropped Freedesktop themes are selectable without admitting invalid folders");
        }
        const char* builtinNames[] = {
            "Arctic Aurora", "Autumn Leaves", "Carbon Fiber", "Desert Canyon", "Desert Dusk", "Forest Mist",
            "Graphite Copper", "Indigo Weave", "Linen Sage", "Midnight Tide", "Ocean Depth", "Porcelain Blue",
            "Red-Green Accessible Dark", "Red-Green Accessible Light", "Rose Quartz", "Warm Parchment"};
        for (const char* name : builtinNames)
        {
            bool found = false;
            for (FXint i = 1; i < preferences.getNumDefaultThemes(); ++i)
                if (preferences.Themes[i].name == name) found = true;
            assert(found);
        }
        for (const char* removed : {"Swordfish", "GNOME", "KDE", "XFCE", "Gray On Blue"})
            for (FXint i = 1; i < preferences.getNumDefaultThemes(); ++i)
                assert(preferences.Themes[i].name != removed);
        FXint oceanIndex = -1;
        for (FXint i = 1; i < preferences.getNumDefaultThemes(); ++i)
            if (preferences.Themes[i].name == "Ocean Depth") oceanIndex = i;
        assert(oceanIndex >= 0);
        preferences.themesList->setCurrentItem(oceanIndex);
        assert(preferences.onCmdThemeRemove(NULL, 0, NULL) == 0);
        assert(preferences.Themes[oceanIndex].name == "Ocean Depth");
        preferences.themesList->setCurrentItem(0);
        Theme ocean = Theme::current(&app);
        assert(ocean.color[0] == app.getBaseColor());
        assert(ocean.color[2] == app.getBackColor());
        assert(ocean.color[4] == app.getSelbackColor());
        assert(ocean.effect == app.reg().readStringEntry("SETTINGS", "list_background_effect",
            "fill=gradient colors=#135563,#0A2A33,#05141A direction=vertical"));
        assert(preferences.getBackColor() == DialogColors::background);
        assert(preferences.settingsFilter->getBackColor() == DialogColors::field);
        for (const auto& category : preferences.categories)
            assert(category.icon && category.selectedIcon);
        preferences.settingsFilter->setText("copied");
        preferences.onFilter(NULL, 0, NULL);
        preferences.settingsFilter->setText("suffix used for file copying");
        preferences.onFilter(NULL, 0, NULL);
        assert(preferences.currentCategory == PreferencesBox::FILE_OPERATIONS);
        {
            FXTabBook* tabs = preferences.categories[PreferencesBox::FILE_OPERATIONS].tabs;
            FXTabItem* tab = dynamic_cast<FXTabItem*>(tabs->childAtIndex(2 * tabs->getCurrent()));
            assert(tab && tab->getText() == "Copy and move");
        }
        preferences.settingsFilter->setText("no such setting 7391");
        preferences.onFilter(NULL, 0, NULL);
        for (const auto& category : preferences.categories) assert(!category.button->shown());
        preferences.settingsFilter->setText("");
        preferences.onFilter(NULL, 0, NULL);
        preferences.selectCategory(PreferencesBox::APPEARANCE);
        pump(app);
        assert(preferences.categories[PreferencesBox::APPEARANCE].button->getBackColor() == DialogColors::accent);
        screenshot(&preferences, "preferences");
        FXButton* category = preferences.categories[PreferencesBox::APPEARANCE].button;
        {
            FXDCWindow dc(category);
            assert(themeLuminance(dc.readPixel(6, 6)) < 0.15);
        }
        puts("PASS: fixed Preferences palette, category icons and setting-label filtering");

        DialogBox tabPalette(&window, "Fixed-palette tab repaint");
        FXTabBook* tabBook = new FXTabBook(&tabPalette, NULL, 0,
                                           TABBOOK_NORMAL | LAYOUT_FILL_X | LAYOUT_FILL_Y);
        DialogTabItem* firstTab = new DialogTabItem(tabBook, "First");
        new FXVerticalFrame(tabBook, LAYOUT_FILL_X | LAYOUT_FILL_Y);
        DialogTabItem* secondTab = new DialogTabItem(tabBook, "Second");
        new FXVerticalFrame(tabBook, LAYOUT_FILL_X | LAYOUT_FILL_Y);
        tabPalette.create();
        tabPalette.show(PLACEMENT_SCREEN);
        pump(app);
        assert(xf_fixedpalette(firstTab) && xf_fixedpalette(secondTab));
        auto tabPixel = [](DialogTabItem* tab)
        {
            FXDCWindow dc(tab);
            return dc.readPixel(4, 4);
        };
        assert(tabPixel(firstTab) == DialogColors::accent);
        tabBook->setCurrent(1);
        pump(app);
        assert(tabPixel(firstTab) == DialogColors::field);
        assert(tabPixel(secondTab) == DialogColors::accent);
        tabBook->setCurrent(0);
        pump(app);
        assert(tabPixel(firstTab) == DialogColors::accent);
        assert(tabPixel(secondTab) == DialogColors::field);
        tabPalette.hide();
        puts("PASS: fixed-palette tabs repaint both old and newly selected tabs");

        assert((preferences.getDecorations() & (DECOR_RESIZE | DECOR_MAXIMIZE)) == (DECOR_RESIZE | DECOR_MAXIMIZE));
        assert(findClass(&preferences, "DialogScroller"));
        FXCheckButton* toggle = NULL;
        std::vector<FXButton*> rowButtons;
        std::vector<FXWindow*> pending = {&preferences};
        while (!pending.empty())
        {
            FXWindow* item = pending.back();
            pending.pop_back();
            if (!toggle) toggle = dynamic_cast<FXCheckButton*>(item);
            FXButton* button = dynamic_cast<FXButton*>(item);
            if (button && button->getText() == "OK" && rowButtons.empty())
                for (FXWindow* sibling = button->getParent()->getFirst(); sibling; sibling = sibling->getNext())
                    if (dynamic_cast<FXButton*>(sibling)) rowButtons.push_back((FXButton*)sibling);
            for (FXWindow* child = item->getFirst(); child; child = child->getNext()) pending.push_back(child);
        }
        assert(toggle && toggle->getBackColor() == DialogColors::background && toggle->getDefaultHeight() >= 25);
        assert(rowButtons.size() == 3);
        for (FXButton* button : rowButtons)
        {
            assert(button->getBackColor() == DialogColors::field);
            assert(button->getX() >= 0 && button->getX() + button->getWidth() <= button->getParent()->getWidth());
        }
        puts("PASS: fixed dialogs are resizable/maximizable/scrollable with large toggles and persistent field buttons");

        FileList* files = window.getCurrentPanel()->getList();
        FXColor before = files->getBackColor();
        FXString effectBefore = app.reg().readStringEntry("SETTINGS", "list_background_effect", "");
        ThemeEditor editor(&preferences, &window, preferences.Themes, 0, ThemeEditor::EDIT_CURRENT);
        editor.create();
        editor.show(PLACEMENT_SCREEN);
        editor.zoom->setCurrentItem(0);
        editor.onPreview(NULL, 0, NULL);
        pump(app);
        {
            Theme savedOriginal = editor.original;
            Theme savedApplied = editor.applied;
            Theme savedDraft = editor.draft;
            Theme savedTheme = editor.saved;
            std::vector<Theme> savedUndo = editor.undoStates;
            std::vector<Theme> savedRedo = editor.redoStates;
            std::vector<Theme> savedPending = editor.pendingSteps;
            FXString savedArea = editor.area;
            editor.selectElement("main");
            editor.original.setProperty("main", "background_image", "images/Regression.png");
            editor.original.setProperty("main", "image_mode", "fill");
            editor.original.setProperty("main", "image_opacity", "55");
            editor.original.setProperty("main", "image_scope", "panels");
            editor.original.setProperty("list", "foreground", "#123456");
            editor.applied = editor.draft = editor.saved = editor.original;
            editor.refreshProperties();
            editor.draft.setProperty("main", "background_image", "images/Other.png");
            editor.draft.setProperty("main", "image_mode", "tile");
            editor.draft.setProperty("main", "image_opacity", "20");
            editor.draft.setProperty("main", "image_scope", "files");
            auto imageProperty = std::find(editor.propertyKeys.begin(), editor.propertyKeys.end(), "background_image");
            assert(imageProperty != editor.propertyKeys.end());
            FXint imagePropertyIndex = std::distance(editor.propertyKeys.begin(), imageProperty);
            editor.properties->setCurrentItem(imagePropertyIndex);
            editor.properties->selectItem(imagePropertyIndex);
            FXButton* resetProperty = findButton(&editor, "Reset selected property");
            assert(resetProperty);
            ActionTimer confirmPropertyReset([&]()
            {
                MessageBox* confirmation = dynamic_cast<MessageBox*>(app.getModalWindow());
                assert(confirmation);
                FXButton* yes = findButton(confirmation, "Yes");
                assert(yes);
                yes->getTarget()->handle(yes, FXSEL(SEL_COMMAND, yes->getSelector()), NULL);
            });
            app.addTimeout(&confirmPropertyReset, 1, 150);
            resetProperty->getTarget()->handle(resetProperty,
                FXSEL(SEL_COMMAND, resetProperty->getSelector()), NULL);
            assert(editor.getDraft().property("main", "background_image") == "images/Regression.png");
            assert(editor.getDraft().property("main", "image_mode") == "fill");
            assert(editor.getDraft().property("main", "image_opacity") == "55");
            assert(editor.getDraft().property("main", "image_scope") == "panels");
            assert(editor.getDraft().property("list", "foreground") == "#123456");
            FXButton* resetElement = findButton(&editor, "Reset this element");
            assert(resetElement);
            ActionTimer confirmReset([&]()
            {
                MessageBox* confirmation = dynamic_cast<MessageBox*>(app.getModalWindow());
                assert(confirmation);
                FXButton* yes = findButton(confirmation, "Yes");
                assert(yes);
                yes->getTarget()->handle(yes, FXSEL(SEL_COMMAND, yes->getSelector()), NULL);
            });
            app.addTimeout(&confirmReset, 1, 150);
            resetElement->getTarget()->handle(resetElement,
                FXSEL(SEL_COMMAND, resetElement->getSelector()), NULL);
            assert(!editor.getDraft().overrides("main", "background_image"));
            assert(!editor.getDraft().overrides("main", "image_mode"));
            assert(!editor.getDraft().overrides("main", "image_opacity"));
            assert(!editor.getDraft().overrides("main", "image_scope"));
            assert(editor.getDraft().property("list", "foreground") == "#123456");
            editor.original = savedOriginal;
            editor.applied = savedApplied;
            editor.draft = savedDraft;
            editor.saved = savedTheme;
            editor.undoStates = savedUndo;
            editor.redoStates = savedRedo;
            editor.pendingSteps = savedPending;
            editor.area = savedArea;
            editor.refreshProperties();
            editor.refreshPreview();
        }
        FXButton* editorManual = findButton(&editor, "User Manual");
        assert(editorManual);
        checkManual(app, editorManual->getTarget(), editorManual->getSelector(), editorManual, true);
        checkManual(app, &window, XFileExplorer::ID_USER_MANUAL, &window, false);
        ActionTimer editorPickerHelp([&]()
        {
            ColorDialog* picker = dynamic_cast<ColorDialog*>(app.getModalWindow());
            assert(picker);
            FXButton* help = findButton(picker, "User Manual");
            assert(help);
            checkManual(app, help->getTarget(), help->getSelector(), help, true);
            picker->handle(picker, FXSEL(SEL_COMMAND, FXDialogBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&editorPickerHelp, 1, 150);
        editor.onEditProperty(NULL, 0, NULL);
        editor.selectElement("main");
        auto selectProperty = [&](const char* key)
        {
            auto item = std::find(editor.propertyKeys.begin(), editor.propertyKeys.end(), key);
            assert(item != editor.propertyKeys.end());
            editor.properties->setCurrentItem(item - editor.propertyKeys.begin());
        };
        ActionTimer fontHelp([&]()
        {
            FontDialog* dialog = dynamic_cast<FontDialog*>(app.getModalWindow());
            assert(dialog);
            FXButton* help = findButton(dialog, "User Manual");
            assert(help);
            checkManual(app, help->getTarget(), help->getSelector(), help, true);
            assert(app.getModalWindow() == dialog);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_CANCEL), NULL);
        });
        selectProperty("font");
        app.addTimeout(&fontHelp, 1, 150);
        editor.onEditProperty(NULL, 0, NULL);
        ActionTimer percentageHelp([&]()
        {
            InputDialog* dialog = dynamic_cast<InputDialog*>(app.getModalWindow());
            assert(dialog && dialog->getTitle() == "Bar shading");
            FXButton* help = findButton(dialog, "User Manual");
            assert(help);
            checkManual(app, help->getTarget(), help->getSelector(), help, true);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_CANCEL), NULL);
        });
        selectProperty("shading");
        app.addTimeout(&percentageHelp, 1, 150);
        editor.onEditProperty(NULL, 0, NULL);
        ActionTimer namingHelp([&]()
        {
            InputDialog* dialog = dynamic_cast<InputDialog*>(app.getModalWindow());
            assert(dialog && dialog->getTitle() == "Save theme");
            FXButton* help = findButton(dialog, "User Manual");
            assert(help);
            checkManual(app, help->getTarget(), help->getSelector(), help, true);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&namingHelp, 1, 150);
        editor.onSave(NULL, FXSEL(SEL_COMMAND, ThemeEditor::ID_SAVE_AS), NULL);
        editor.previewEffect("fill=solid colors=#123456", false);
        ActionTimer decisionHelp([&]()
        {
            FXWindow* dialog = app.getModalWindow();
            assert(dialog && FXString(dialog->getClassName()) == "ThemeDecision");
            FXButton* help = findButton(dialog, "User Manual");
            assert(help);
            checkManual(app, help->getTarget(), help->getSelector(), help, true);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&decisionHelp, 1, 150);
        editor.selectElement("tree");
        assert(editor.area == "main");
        editor.onDiscard(NULL, 0, NULL);
        editor.selectElement("list");
        assert(findClass(&editor, "ThemeMockup"));
        assert(!findClass(&editor, "FilePanel") && !findClass(&editor, "FileList"));
        assert(editor.getBackColor() == DialogColors::background);
        editor.onColor(NULL, 0, reinterpret_cast<void*>(static_cast<FXuval>(FXRGB(20, 45, 70))));
        assert(files->getBackColor() == before);
        editor.onApply(NULL, 0, NULL);
        assert(files->getBackColor() == before);
        assert(app.reg().readStringEntry("SETTINGS", "list_background_effect", "") == effectBefore);
        Theme applied = editor.getApplied();
        editor.onColor(NULL, 0, reinterpret_cast<void*>(static_cast<FXuval>(FXRGB(70, 45, 20))));
        editor.onDiscard(NULL, 0, NULL);
        assert(editor.getDraft() == applied);
        puts("PASS: safe mockup contains no operational file panels; Apply and discard leave live lists/settings unchanged");

        editor.previewEffect("fill=gradient colors=#000000,#FFFFFF direction=horizontal", true);
        editor.previewEffect("fill=gradient colors=#000000,#FF0000,#FFFFFF positions=0,0.3,1 direction=horizontal", true);
        editor.onApply(NULL, 0, NULL);
        editor.onUndo(NULL, 0, NULL);
        assert(editor.getDraft().effect.contains("#000000,#FFFFFF"));
        editor.onUndo(NULL, 0, NULL);
        assert(editor.getDraft().effect == applied.effect);
        editor.onRedo(NULL, 0, NULL);
        assert(editor.getDraft().effect.contains("#000000,#FFFFFF"));
        editor.onRedo(NULL, 0, NULL);
        assert(editor.getDraft().effect.contains("positions=0,0.3,1"));
        assert(files->getBackColor() == before);
        editor.selectElement("tree");
        for (const FXString& key : editor.propertyKeys) assert(key != "effect");
        editor.selectElement("list");
        editor.privacy->setCheck(true);
        editor.onPreview(NULL, 0, NULL);
        pump(app);
        screenshot(&editor, "theme-editor-private");
        editor.privacy->setCheck(false);
        editor.outlines->setCheck(false);
        editor.onPreview(NULL, 0, NULL);
        pump(app);
        screenshot(&editor, "theme-editor");
        {
            FXScrollWindow* column = dynamic_cast<FXScrollWindow*>(editor.properties->getParent()->getParent());
            assert(column);
            FXint width = editor.getWidth(), height = editor.getHeight();
            editor.resize(1000, 560);
            pump(app);
            assert(column->verticalScrollBar()->shown());
            screenshot(&editor, "theme-editor-small");
            editor.resize(width, height);
            pump(app);
        }
        {
            FXWindow* mockup = findClass(&editor, "ThemeMockup");
            Display* display = static_cast<Display*>(app.getDisplay());
            int x, y;
            Window child;
            XTranslateCoordinates(display, files->id(), window.id(), 0, 0, &x, &y, &child);
            double scale = FXMIN(mockup->getWidth() / static_cast<double>(window.getWidth()),
                                 mockup->getHeight() / static_cast<double>(window.getHeight()));
            FXDCWindow dc(mockup);
            FXColor pixel = dc.readPixel((x + files->getWidth() * 0.8) * scale,
                                          (y + files->getHeight() * 0.6) * scale);
            assert(FXREDVAL(pixel) > 200 && FXGREENVAL(pixel) > 80 && FXBLUEVAL(pixel) > 80);
        }
        puts("PASS: separate gradient-stop undo/redo and supported-property filtering");
        ActionTimer background([&]()
        {
            FXWindow* dialog = findClass(app.getRootWindow(), "BackgroundEditor");
            assert(dialog && dialog->getBackColor() == DialogColors::background);
            FXButton* backgroundManual = findButton(dialog, "User Manual");
            assert(backgroundManual);
            checkManual(app, backgroundManual->getTarget(), backgroundManual->getSelector(), backgroundManual, true);
            ActionTimer backgroundPickerHelp([&]()
            {
                ColorDialog* picker = dynamic_cast<ColorDialog*>(app.getModalWindow());
                assert(picker);
                FXButton* help = findButton(picker, "User Manual");
                assert(help);
                checkManual(app, help->getTarget(), help->getSelector(), help, true);
                picker->handle(picker, FXSEL(SEL_COMMAND, FXDialogBox::ID_CANCEL), NULL);
            });
            FXButton* colour = findButton(dialog, "First colour...");
            assert(colour);
            app.addTimeout(&backgroundPickerHelp, 1, 150);
            colour->getTarget()->handle(colour, FXSEL(SEL_COMMAND, colour->getSelector()), NULL);
            FXGradientBar* gradient = static_cast<FXGradientBar*>(findClass(dialog, "FXGradientBar"));
            assert(gradient && gradient->getNumSegments() == 2);
            gradient->moveSegmentMiddle(0, 0.06);
            gradient->getTarget()->handle(gradient, FXSEL(SEL_COMMAND, gradient->getSelector()), NULL);
            BackgroundEffect actual = BackgroundEffect::parse(editor.getDraft().effect);
            assert(actual.midpoints.size() == 2 && std::fabs(actual.midpoints[0] - 0.2) < 0.000001);
            FXString validEffect = editor.getDraft().effect;
            std::vector<FXGradient> invalid(gradient->getNumSegments());
            for (FXint i = 0; i < gradient->getNumSegments(); ++i)
            {
                invalid[i].lower = gradient->getSegmentLower(i);
                invalid[i].middle = gradient->getSegmentMiddle(i);
                invalid[i].upper = gradient->getSegmentUpper(i);
                invalid[i].lowerColor = gradient->getSegmentLowerColor(i);
                invalid[i].upperColor = gradient->getSegmentUpperColor(i);
                invalid[i].blend = GRADIENT_BLEND_LINEAR;
            }
            invalid[0].upper = invalid[0].lower;
            gradient->setGradients(invalid.data(), invalid.size());
            gradient->getTarget()->handle(gradient, FXSEL(SEL_COMMAND, gradient->getSelector()), NULL);
            assert(editor.getDraft().effect == validEffect);
            assert(gradient->getSegmentUpper(0) > gradient->getSegmentLower(0));
            screenshot(dialog, "background-editor");
            FXTabBook* effectTabs = static_cast<FXTabBook*>(findClass(dialog, "FXTabBook"));
            assert(effectTabs && effectTabs->numChildren() >= 6);
            const char* tabShots[] = {"background-pattern", "background-texture"};
            for (FXint tab = 1; tab <= 2; ++tab)
            {
                effectTabs->setCurrent(tab, true);
                effectTabs->layout();
                pump(app);
                FXWindow* page = effectTabs->childAtIndex(tab * 2 + 1);
                FXIconList* samples = static_cast<FXIconList*>(findClass(page, "ThemeGallery"));
                assert(page->shown() && samples && samples->shown());
                // Top level lists the category folders first, like the file list's thumbnail view.
                FXint firstChoice = samples->findItem(tab == 1 ? "No pattern" : "No texture");
                assert(firstChoice > 0 && samples->findItem(tab == 1 ? "Fabric" : "Wood") >= 0);
                for (FXint item = 0; item < samples->getNumItems(); ++item)
                    assert((samples->getItemData(item) != NULL) == (item < firstChoice));
                assert(samples->getNumCols() > 1 && galleryFillsWidth(samples));
                screenshot(dialog, tab == 1 ? "background-pattern-folders" : "background-texture-folders");
                if (tab == 1)
                {
                    FXint columns = samples->getNumCols();
                    dialog->resize(dialog->getWidth() + 360, dialog->getHeight());
                    pump(app);
                    assert(samples->getNumCols() > columns && galleryFillsWidth(samples));
                    dialog->resize(dialog->getWidth() - 360, dialog->getHeight());
                    pump(app);
                    assert(samples->getNumCols() == columns);
                    // Arrow keys only move the cursor; Enter opens and Backspace goes back up.
                    samples->setCurrentItem(0);
                    pressKey(samples, KEY_Right);
                    assert(samples->getCurrentItem() == 1 && samples->findItem("Horizontal stripes") >= 0);
                    pressKey(samples, KEY_Return);
                    assert(samples->getItemText(0) == ".." && samples->findItem("Horizontal stripes") < 0);
                    pressKey(samples, KEY_BackSpace);
                    assert(samples->findItem("Horizontal stripes") >= 0 && samples->getItemText(0) != "..");
                }
                activateItem(samples, tab == 1 ? "Fabric" : "Wood");
                pump(app);
                assert(samples->getItemText(0) == ".." && samples->getItemData(0) && !samples->isItemSelected(0));
                FXint bundledIndex = samples->findItem(tab == 1 ? "Gingham-Check" : "Oak-Veneer-01");
                assert(bundledIndex > 0 && samples->getItemBigIcon(bundledIndex) &&
                       samples->getItemBigIcon(bundledIndex)->getData());
                FXint sampleIndex = bundledIndex;
                FXint otherIndex = 0;
                samples->setCurrentItem(otherIndex);
                samples->selectItem(otherIndex);
                samples->makeItemVisible(sampleIndex);
                pump(app);
                FXIcon* visibleSample = samples->getItemBigIcon(sampleIndex);
                assert(visibleSample && visibleSample->getData() &&
                       itemShowsPixel(samples, sampleIndex, visibleSample->getData()[0]));
                screenshot(dialog, tabShots[tab - 1]);
                FXint checked = 0;
                for (FXint item = 0; item < samples->getNumItems(); ++item)
                    if (samples->getItemBigIcon(item))
                    {
                        assert(samples->getItemBigIcon(item)->getData());
                        ++checked;
                    }
                assert(checked >= 6);
                if (tab == 2)
                {
                    // Thumbnails show the PNG's true colours, not a theme or greyscale tint.
                    FXFileStream stream;
                    FXPNGImage source(&app, NULL, IMAGE_KEEP);
                    assert(stream.open(FXPath::directory(execpath) + "/../share/swordfish/textures/Wood/Oak-Veneer-01.png",
                                       FXStreamLoad) && source.loadPixels(stream));
                    double expected[3] = {0, 0, 0}, actual[3] = {0, 0, 0};
                    FXint sourceCount = source.getWidth() * source.getHeight();
                    for (FXint i = 0; i < sourceCount; ++i)
                    {
                        expected[0] += FXREDVAL(source.getData()[i]) / static_cast<double>(sourceCount);
                        expected[1] += FXGREENVAL(source.getData()[i]) / static_cast<double>(sourceCount);
                        expected[2] += FXBLUEVAL(source.getData()[i]) / static_cast<double>(sourceCount);
                    }
                    FXIcon* oak = samples->getItemBigIcon(bundledIndex);
                    FXint oakCount = oak->getWidth() * oak->getHeight();
                    for (FXint i = 0; i < oakCount; ++i)
                    {
                        actual[0] += FXREDVAL(oak->getData()[i]) / static_cast<double>(oakCount);
                        actual[1] += FXGREENVAL(oak->getData()[i]) / static_cast<double>(oakCount);
                        actual[2] += FXBLUEVAL(oak->getData()[i]) / static_cast<double>(oakCount);
                    }
                    for (FXint channel = 0; channel < 3; ++channel)
                        assert(fabs(expected[channel] - actual[channel]) < 4);
                    assert(actual[0] - actual[2] > 40);
                }
            }
            ActionTimer textureNamingHelp([&]()
            {
                InputDialog* naming = dynamic_cast<InputDialog*>(app.getModalWindow());
                assert(naming && naming->getTitle() == "Texture name");
                FXButton* help = findButton(naming, "User Manual");
                assert(help);
                checkManual(app, help->getTarget(), help->getSelector(), help, true);
                naming->handle(naming, FXSEL(SEL_COMMAND, DialogBox::ID_CANCEL), NULL);
            });
            ActionTimer chooseTexture([&]()
            {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Add PNG texture");
                selectChooserFile(chooser, FXPath::directory(execpath) + "/../share/swordfish/textures/brick.png");
                app.addTimeout(&textureNamingHelp, 1, 150);
                chooser->handle(chooser, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            FXButton* addTexture = findButton(effectTabs->childAtIndex(5), "Add PNG...");
            assert(addTexture);
            app.addTimeout(&chooseTexture, 1, 150);
            addTexture->getTarget()->handle(addTexture, FXSEL(SEL_COMMAND, addTexture->getSelector()), NULL);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        });
        app.addTimeout(&background, 1, 150);
        editor.properties->setCurrentItem(editor.propertyKeys.size() - 1);
        editor.onEditProperty(NULL, 0, NULL);
        assert(files->getBackColor() == before);
        puts("PASS: native gradient midpoint editing and degenerate-segment rejection leave the running app unchanged");

        Theme saved = editor.getApplied();
        saved.name = "Regression theme";
        saved.setProperty("list", "background", "#172D43");
        saved.setProperty("headers", "foreground", "#BFDFFF");
        saved.setProperty("menus", "background", "#253A50");
        saved.setProperty("palette", "large-regression", "#FF0000FF " + FXString('A', 2990));
        saved.setProperty("gradient", "sunset=warm", "fill=gradient colors=#FF0000,#0000FF");
        FXFontDesc bold;
        app.getNormalFont()->getFontDesc(bold);
        bold.weight = FXFont::Bold;
        FXFont font(&app, bold);
        saved.setProperty("main", "font", font.getFont());
        preferences.copysuffix->setText("unsaved suffix");
        assert(preferences.saveEditedTheme(saved, -1));
        FXString savedThemeFile = xf_userdatahome() + "/themes/colors/Regression theme/theme.swordfish-theme";
        assert(xf_existfile(savedThemeFile));
        {
            FILE* file = fopen(savedThemeFile.text(), "r");
            assert(file);
            char line[40000];
            FXbool foundName = false, foundDetails = false;
            while (fgets(line, sizeof(line), file))
            {
                if (FXString(line).trim() == "name=Regression theme") foundName = true;
                if (FXString(line).trim() == "theme_details=" + saved.encodeProperties()) foundDetails = true;
            }
            fclose(file);
            assert(foundName && foundDetails);
        }
        FXString unknownFolder = xf_userdatahome() + "/themes/colors/z-unrecognized";
        FXString duplicateFolder = xf_userdatahome() + "/themes/colors/z-duplicate";
        FXString outsideFolder = xf_userdatahome() + "/outside-theme";
        FXString linkedFolder = xf_userdatahome() + "/themes/colors/z-linked";
        assert(xf_mkpath(unknownFolder.text(), 0755) == 0);
        assert(xf_mkpath(duplicateFolder.text(), 0755) == 0);
        assert(xf_mkpath(outsideFolder.text(), 0755) == 0);
        FXString unknownFile = unknownFolder + "/theme.swordfish-theme";
        FXString duplicateFile = duplicateFolder + "/theme.swordfish-theme";
        {
            std::ofstream output(unknownFile.text());
            output << "not a valid theme\n";
            assert(output.good());
        }
        assert(FXFile::copyFiles(savedThemeFile, duplicateFile, false));
        FXString outsideFile = outsideFolder + "/theme.swordfish-theme";
        assert(FXFile::copyFiles(savedThemeFile, outsideFile, false));
        assert(symlink(outsideFolder.text(), linkedFolder.text()) == 0);
        PreferencesBox loadedPreferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                        app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        FXint savedIndex = -1;
        for (FXint i = loadedPreferences.getNumDefaultThemes(); i < static_cast<FXint>(loadedPreferences.Themes.size()); ++i)
            if (loadedPreferences.Themes[i].name == saved.name) savedIndex = i;
        assert(savedIndex >= loadedPreferences.getNumDefaultThemes());
        const Theme& savedReference = loadedPreferences.Themes[savedIndex];
        assert(savedReference.deferred && savedReference.properties.empty() && savedReference.effect.empty());
        Theme loadedTheme;
        assert(loadedPreferences.resolveTheme(savedReference, loadedTheme));
        assert(loadedTheme.encodeProperties() == saved.encodeProperties() && loadedTheme.effect == saved.effect);
        assert(loadedPreferences.Themes[savedIndex].deferred);
        {
            ThemeEditor duplicate(&loadedPreferences, &window, loadedPreferences.Themes, savedIndex, ThemeEditor::DUPLICATE);
            assert(duplicate.getDraft().name == saved.name + " copy");
            assert(duplicate.getDraft().encodeProperties() == saved.encodeProperties());
            assert(loadedPreferences.Themes[savedIndex].deferred);
        }
        loadedPreferences.create();
        loadedPreferences.rememberPreferences();
        loadedPreferences.themesList->setCurrentItem(savedIndex);
        assert(loadedPreferences.onCmdTheme(NULL, 0, NULL));
        assert(loadedPreferences.currTheme.encodeProperties() == saved.encodeProperties());
        assert(loadedPreferences.Themes[savedIndex].deferred);
        loadedPreferences.themesList->setCurrentItem(1);
        assert(loadedPreferences.onCmdTheme(NULL, 0, NULL));
        assert(loadedPreferences.currTheme.name == loadedPreferences.Themes[1].name &&
               loadedPreferences.Themes[savedIndex].properties.empty());
        loadedPreferences.themesList->setCurrentItem(savedIndex);
        assert(loadedPreferences.onCmdTheme(NULL, 0, NULL));
        ActionTimer renameTheme([&] {
            InputDialog* dialog = dynamic_cast<InputDialog*>(app.getModalWindow());
            assert(dialog && dialog->getTitle() == "Rename theme");
            dialog->setText("Renamed regression");
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        });
        app.addTimeout(&renameTheme, 1, 150);
        assert(loadedPreferences.onCmdThemeRename(NULL, 0, NULL));
        assert(!loadedPreferences.Themes[savedIndex].deferred &&
               loadedPreferences.Themes[savedIndex].encodeProperties() == saved.encodeProperties());
        loadedPreferences.onCmdCancel(NULL, FXSEL(SEL_COMMAND, PreferencesBox::ID_CANCEL), NULL);
        assert(loadedPreferences.Themes[savedIndex].deferred &&
               loadedPreferences.Themes[savedIndex].name == saved.name);
        FXString movedThemeFile = savedThemeFile + ".held";
        assert(rename(savedThemeFile.text(), movedThemeFile.text()) == 0);
        Theme previousTheme = loadedPreferences.currTheme;
        FXString loadError;
        ActionTimer missingTheme([&] {
            MessageBox* message = dynamic_cast<MessageBox*>(app.getModalWindow());
            assert(message && message->getTitle() == "Load theme");
            loadError = message->getText();
            message->handle(message, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        });
        loadedPreferences.themesList->setCurrentItem(savedIndex);
        app.addTimeout(&missingTheme, 1, 150);
        assert(!loadedPreferences.onCmdTheme(NULL, 0, NULL));
        assert(loadedPreferences.currTheme == previousTheme &&
               loadedPreferences.themesList->getCurrentItem() != savedIndex);
        assert(!loadError.empty());
        {
            ThemeEditor switching(&loadedPreferences, &window, loadedPreferences.Themes, 0, ThemeEditor::EDIT_CURRENT);
            assert(switching.isReady());
            switching.draft.setProperty("list", "foreground", "#123456");
            Theme pending = switching.draft;
            switching.baseTheme->setCurrentItem(savedIndex);
            app.addTimeout(&missingTheme, 1, 150);
            assert(!switching.start(savedIndex, ThemeEditor::DUPLICATE));
            assert(switching.draft == pending && switching.baseTheme->getCurrentItem() == switching.currentBase);
        }
        FXbool unexpectedEditor = false;
        ActionTimer closeUnexpectedEditor([&] {
            ThemeEditor* fallback = dynamic_cast<ThemeEditor*>(app.getModalWindow());
            assert(fallback);
            unexpectedEditor = true;
            fallback->handle(fallback, FXSEL(SEL_COMMAND, ThemeEditor::ID_CLOSE), NULL);
        });
        ActionTimer editorLoadError([&] {
            MessageBox* message = dynamic_cast<MessageBox*>(app.getModalWindow());
            assert(message && message->getTitle() == "Load theme");
            app.addTimeout(&closeUnexpectedEditor, 1, 150);
            message->handle(message, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        });
        loadedPreferences.themesList->setCurrentItem(savedIndex);
        app.addTimeout(&editorLoadError, 1, 150);
        loadedPreferences.onCmdThemeEditor(NULL, FXSEL(SEL_COMMAND, PreferencesBox::ID_THEME_DUPLICATE), NULL);
        app.removeTimeout(&closeUnexpectedEditor, 1);
        assert(!unexpectedEditor);
        copyThemeWithName(movedThemeFile, savedThemeFile, "Externally changed");
        loadedPreferences.themesList->setCurrentItem(savedIndex);
        app.addTimeout(&missingTheme, 1, 150);
        assert(!loadedPreferences.onCmdTheme(NULL, 0, NULL));
        assert(loadError.contains("name no longer matches"));
        assert(unlink(savedThemeFile.text()) == 0);
        assert(symlink(outsideFile.text(), savedThemeFile.text()) == 0);
        loadedPreferences.themesList->setCurrentItem(savedIndex);
        app.addTimeout(&missingTheme, 1, 150);
        assert(!loadedPreferences.onCmdTheme(NULL, 0, NULL));
        assert(loadError.contains("no longer safe"));
        assert(unlink(savedThemeFile.text()) == 0);
        assert(rename(movedThemeFile.text(), savedThemeFile.text()) == 0);

        Theme updated = saved;
        updated.setProperty("list", "foreground", "#123456");
        assert(loadedPreferences.saveEditedTheme(updated, savedIndex));
        Theme updatedFromDisk;
        assert(loadedPreferences.Themes[savedIndex].deferred &&
               loadedPreferences.resolveTheme(loadedPreferences.Themes[savedIndex], updatedFromDisk));
        assert(updatedFromDisk.property("list", "foreground") == "#123456" &&
               Theme::current(&app).property("list", "foreground") == "#123456");
        assert(loadedPreferences.saveEditedTheme(saved, savedIndex));
        ActionTimer replaceTheme([&] {
            MessageBox* message = dynamic_cast<MessageBox*>(app.getModalWindow());
            assert(message && message->getTitle() == "Replace theme");
            message->handle(message, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_YES), NULL);
        });
        app.addTimeout(&replaceTheme, 1, 150);
        assert(loadedPreferences.importThemeFile(outsideFile));
        assert(!loadedPreferences.Themes[savedIndex].deferred &&
               loadedPreferences.Themes[savedIndex].assetRoot == outsideFolder);
        loadedPreferences.onCmdCancel(NULL, FXSEL(SEL_COMMAND, PreferencesBox::ID_CANCEL), NULL);
        assert(loadedPreferences.Themes[savedIndex].deferred &&
               loadedPreferences.Themes[savedIndex].assetRoot == FXPath::directory(savedThemeFile));

        FXString blockerFolder = xf_userdatahome() + "/themes/colors/zz-rollback-blocker";
        FXString blockerFile = blockerFolder + "/theme.swordfish-theme";
        assert(xf_mkpath(blockerFolder.text(), 0755) == 0);
        copyThemeWithName(savedThemeFile, blockerFile, "Rollback blocker");
        PreferencesBox rollbackPreferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                           app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        rollbackPreferences.create();
        rollbackPreferences.rememberPreferences();
        FXint rollbackIndex = -1, blockerIndex = -1;
        for (FXint i = rollbackPreferences.getNumDefaultThemes(); i < static_cast<FXint>(rollbackPreferences.Themes.size()); ++i)
        {
            if (rollbackPreferences.Themes[i].name == saved.name) rollbackIndex = i;
            if (rollbackPreferences.Themes[i].name == "Rollback blocker") blockerIndex = i;
        }
        assert(rollbackIndex >= rollbackPreferences.getNumDefaultThemes() &&
               blockerIndex >= rollbackPreferences.getNumDefaultThemes());
        FXString heldBlocker = blockerFile + ".held";
        assert(rename(blockerFile.text(), heldBlocker.text()) == 0);
        FXString retainedAfterFailure = FXPath::directory(savedThemeFile) + "/images/unused.png";
        assert(xf_mkpath(FXPath::directory(retainedAfterFailure).text(), 0755) == 0);
        solidPng(app, retainedAfterFailure, FXRGB(30, 40, 50));
        Theme attempted = saved;
        attempted.setProperty("list", "foreground", "#123456");
        Theme activeBeforeFailure = Theme::current(&app);
        ActionTimer failedSave([&] {
            MessageBox* message = dynamic_cast<MessageBox*>(app.getModalWindow());
            assert(message && message->getTitle() == "Save theme");
            message->handle(message, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        });
        app.addTimeout(&failedSave, 1, 150);
        assert(!rollbackPreferences.saveEditedTheme(attempted, rollbackIndex));
        Theme restored;
        assert(rollbackPreferences.resolveTheme(rollbackPreferences.Themes[rollbackIndex], restored));
        assert(restored.encodeProperties() == saved.encodeProperties() &&
               Theme::current(&app) == activeBeforeFailure);
        assert(xf_existfile(retainedAfterFailure));
        assert(rename(heldBlocker.text(), blockerFile.text()) == 0);
        ActionTimer renameSavedTheme([&] {
            InputDialog* dialog = dynamic_cast<InputDialog*>(app.getModalWindow());
            assert(dialog && dialog->getTitle() == "Rename theme");
            dialog->setText("Renamed deferred fixture");
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        });
        rollbackPreferences.themesList->setCurrentItem(blockerIndex);
        app.addTimeout(&renameSavedTheme, 1, 150);
        assert(rollbackPreferences.onCmdThemeRename(NULL, 0, NULL));
        assert(!rollbackPreferences.Themes[blockerIndex].deferred &&
               rollbackPreferences.saveCustomThemes(rollbackPreferences.Themes));
        FXString renamedFile = xf_userdatahome() + "/themes/colors/Renamed deferred fixture/theme.swordfish-theme";
        assert(xf_existfile(renamedFile) && !xf_existfile(blockerFile));
        PreferencesBox renamedPreferences(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                          app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        FXint renamedIndex = -1;
        for (FXint i = renamedPreferences.getNumDefaultThemes(); i < static_cast<FXint>(renamedPreferences.Themes.size()); ++i)
            if (renamedPreferences.Themes[i].name == "Renamed deferred fixture") renamedIndex = i;
        assert(renamedIndex >= renamedPreferences.getNumDefaultThemes() && renamedPreferences.Themes[renamedIndex].deferred);
        Theme renamedFromDisk;
        assert(renamedPreferences.resolveTheme(renamedPreferences.Themes[renamedIndex], renamedFromDisk) &&
               renamedFromDisk.encodeProperties() == saved.encodeProperties());
        vector_Theme withoutFixture = renamedPreferences.Themes;
        withoutFixture.erase(withoutFixture.begin() + renamedIndex);
        assert(renamedPreferences.saveCustomThemes(withoutFixture) && !xf_existfile(renamedFile));
        puts("PASS: deferred themes load on demand; switching, overwrite, import, rename, stale files and rollback are safe");
        vector_Theme withoutCustom = loadedPreferences.Themes;
        withoutCustom.erase(withoutCustom.begin() + loadedPreferences.getNumDefaultThemes(), withoutCustom.end());
        assert(loadedPreferences.saveCustomThemes(withoutCustom));
        assert(!xf_existfile(savedThemeFile));
        assert(xf_existfile(unknownFile) && xf_existfile(duplicateFile) && xf_existfile(outsideFile));
        assert(xf_mkpath(FXPath::directory(savedThemeFile).text(), 0755) == 0);
        assert(FXFile::copyFiles(duplicateFile, savedThemeFile, false));
        FXRegistry disk(app.getAppName(), app.getVendorName());
        assert(disk.read());
        assert(disk.readStringEntry("SETTINGS", "theme_name", "") == saved.name);
        FXString diskDetails;
        for (FXint i = 0; i < 128; ++i)
        {
            FXString key = FXStringFormat("theme_details_%03d", i);
            FXString chunk = disk.readStringEntry("SETTINGS", key.text(), "");
            if (chunk.empty()) break;
            diskDetails += chunk;
        }
        if (diskDetails.empty()) diskDetails = disk.readStringEntry("SETTINGS", "theme_details", "");
        assert(diskDetails == saved.encodeProperties());
        assert(files->getBackColor() == FXRGB(23, 45, 67));
        assert(app.getNormalFont()->getFont() == font.getFont());
        Theme reloaded = Theme::current(&app);
        assert(reloaded.property("list", "background") == "#172D43");
        assert(reloaded.effect == saved.effect);
        assert(preferences.copysuffix->getText() == "unsaved suffix");
        preferences.onCmdCancel(NULL, FXSEL(SEL_COMMAND, PreferencesBox::ID_CANCEL), NULL);
        assert(app.reg().readStringEntry("SETTINGS", "theme_name", "") == saved.name);
        assert(files->getBackColor() == FXRGB(23, 45, 67));
        assert(preferences.copysuffix->getText() != "unsaved suffix");
        preferences.show(PLACEMENT_SCREEN);
        preferences.copysuffix->setText("applied suffix");
        preferences.onCmdAccept(NULL, FXSEL(SEL_COMMAND, PreferencesBox::ID_APPLY), NULL);
        assert(preferences.shown());
        assert(FXString(app.reg().readStringEntry("OPTIONS", "copysuffix", "")) == "applied suffix");
        preferences.copysuffix->setText("discarded suffix");
        preferences.onCmdCancel(NULL, FXSEL(SEL_COMMAND, PreferencesBox::ID_CANCEL), NULL);
        assert(preferences.copysuffix->getText() == "applied suffix");
        puts("PASS: explicit editor Save persists/activates every property and survives cancelling unrelated Preferences edits");
        FXMenuPane late(&window);
        FXMenuCommand* command = new FXMenuCommand(&late, "Late menu");
        xf_windowcolors(&late);
        late.create();
        assert(late.getBackColor() == FXRGB(37, 58, 80));
        assert(command->getFont()->getFont() == font.getFont());
        editor.hide();
        preferences.hide();
        pump(app);

        FileDialog chooser(&window, "Fixed file chooser");
        chooser.setWidth(640);
        chooser.create();
        chooser.show(PLACEMENT_SCREEN);
        pump(app);
        assert(chooser.getBackColor() == DialogColors::background);
        FXWindow* list = findClass(&chooser, "FileList");
        assert(list && list->getBackColor() == DialogColors::field);
        assert(!static_cast<FileList*>(list)->hasBackgroundEffect());
        FXButton* chooserOK = findButton(&chooser, "OK");
        FXButton* chooserCancel = findButton(&chooser, "Cancel");
        assert(chooserOK && chooserCancel);
        assert(windowXIn(chooserOK, &chooser) + chooserOK->getWidth() <= chooser.getWidth());
        assert(windowXIn(chooserCancel, &chooser) + chooserCancel->getWidth() <= chooser.getWidth());
        FXMenuPane childMenu(&chooser);
        new FXMenuCommand(&childMenu, "Fixed late menu");
        xf_windowcolors(&childMenu);
        childMenu.create();
        assert(childMenu.getBackColor() == DialogColors::background);
        FXWindow* tabStrip = findClass(&window, "TabButtons");
        assert(tabStrip);
        FXWindow* tabFrame = NULL;
        for (FXWindow* child = tabStrip->getFirst(); child; child = child->getNext())
        {
            if (FXString(child->getClassName()) == FXString("TabFrame") && child->shown())
            {
                tabFrame = child;
                break;
            }
        }
        assert(tabFrame);
        FXDCWindow tabDC(tabFrame);
        assert(tabDC.readPixel(0, 0) == tabFrame->getBackColor());
        assert(tabDC.readPixel(3, 0) == app.getBorderColor());
        screenshot(&window, "theme-active");

        ColorDialog picker(&window, "Native colour picker");
        picker.setRGBA(FXRGBA(32, 96, 160, 180));
        picker.create();
        picker.show(PLACEMENT_SCREEN);
        pump(app);
        screenshot(&picker, "colour-picker");
        {
            FXTabBook* modes = static_cast<FXTabBook*>(findClass(&picker, "FXTabBook"));
            assert(modes && modes->numChildren() == 4);
            for (FXWindow* tab = modes->getFirst(); tab; tab = tab->getNext()->getNext())
                assert(tab->shown() && !static_cast<FXTabItem*>(tab)->getText().empty());
        }
        ColorTools* tools = static_cast<ColorTools*>(findClass(&picker, "ColorTools"));
        assert(tools);
        tools->codes[0]->setText("#12");
        tools->onCode(tools->codes[0], 0, NULL);
        assert(!tools->validInput());
        tools->codes[0]->setText("cmyk(100%, 0%, 0%, 0%)");
        tools->onCode(tools->codes[0], 0, NULL);
        assert(tools->validInput());
        assert(picker.getRGBA() == FXRGB(0, 255, 255));
        Theme paletteTheme = Theme::current(&app);
        tools->setTheme(&paletteTheme);
        tools->scope->setCurrentItem(1);
        tools->onPalette(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_SCOPE), NULL);
        tools->paletteName->setText("Draft colours");
        tools->colorName->setText("Named cyan");
        tools->onPaletteEdit(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_PALETTE_ADD), NULL);
        tools->onPaletteEdit(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_PALETTE_SAVE), NULL);
        assert(paletteTheme.properties["palette.Draft colours"].contains("Named cyan"));
        assert(!Theme::current(&app).properties.count("palette.Draft colours"));
        tools->scope->setCurrentItem(0);
        tools->onPalette(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_SCOPE), NULL);
        tools->paletteName->setText("Shared colours");
        tools->onPaletteEdit(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_PALETTE_ADD), NULL);
        tools->onPaletteEdit(NULL, FXSEL(SEL_COMMAND, ColorTools::ID_PALETTE_SAVE), NULL);
        FXRegistry shared(app.getAppName(), app.getVendorName());
        assert(shared.read() && shared.readIntEntry("COLOR_PALETTES", "count", 0) == 1);
        assert(FXString(shared.readStringEntry("COLOR_PALETTES", "0.name", "")) == "Shared colours");
        assert(!paletteTheme.properties.count("palette.Shared colours"));
        picker.hide();
        puts("PASS: file chooser stays fixed and effect-free; native picker rejects incomplete values and accepts format autodetection");

        FXString fixture = window.getLeftPanel()->getDirectory();
        TabButtons* leftTabs = window.getLeftPanel()->getTabButtons();
        TabButtons* rightTabs = window.getRightPanel()->getTabButtons();
        leftTabs->clearTabs();
        leftTabs->addTab(fixture);
        window.getLeftPanel()->getList()->setViewMode(FileList::VIEW_ICONS);
        leftTabs->addTab(homedir);
        window.getLeftPanel()->getList()->setViewMode(FileList::VIEW_DETAILS);
        rightTabs->clearTabs();
        rightTabs->addTab(homedir);
        window.getRightPanel()->getList()->setViewMode(FileList::VIEW_DETAILS);
        rightTabs->addTab(fixture);
        window.getRightPanel()->getList()->setViewMode(FileList::VIEW_ICONS);
        window.onCmdHorzVertPanels(&window, FXSEL(SEL_COMMAND, XFileExplorer::ID_VERT_PANELS), NULL);
        window.onCmdShowPanels(&window, FXSEL(SEL_COMMAND, XFileExplorer::ID_SHOW_FOLDERS_TWO_PANELS), NULL);
        TabGroupNameResponder groupName(app);
        app.addTimeout(&groupName, 1, 20);
        assert(window.onCmdAddTabGroup(NULL, 0, NULL) == 1);
        assert(window.getNumTabGroups() == 1);
        FXString groupData = app.reg().readStringEntry("TAB GROUPS", "group0", "");
        FXString groupId = groupData.rafter(';');
        FXString groupLayout = "TAB GROUP " + groupId;
        assert(app.reg().readUnsignedEntry(groupLayout.text(), "panel_view", 99) == 3);
        assert(app.reg().readUnsignedEntry(groupLayout.text(), "vert_panels", 0) == 1);
        for (const char* key : {"twopanels_lpanel_pct", "treepanel_tree_pct",
                                "treetwopanels_tree_pct", "treetwopanels_lpanel_pct"})
            assert(app.reg().existingEntry(groupLayout.text(), key));
        window.onCmdShowPanels(&window, FXSEL(SEL_COMMAND, XFileExplorer::ID_SHOW_ONE_PANEL), NULL);
        window.onCmdHorzVertPanels(&window, FXSEL(SEL_COMMAND, XFileExplorer::ID_HORZ_PANELS), NULL);
        assert(window.openTabGroup(0));
        pump(app);
        assert(window.getDirPanel()->shown() && window.getRightPanel()->shown());
        FXSplitter* panelSplitter = dynamic_cast<FXSplitter*>(window.getLeftPanel()->getParent());
        assert(panelSplitter && !(panelSplitter->getSplitterStyle() & SPLITTER_VERTICAL));
        assert(leftTabs->getNumActiveTabs() == 2 && rightTabs->getNumActiveTabs() == 2);
        assert(leftTabs->getCurrentTab() == 1 && rightTabs->getCurrentTab() == 1);
        assert(leftTabs->getPath(0) == fixture && leftTabs->getPath(1) == homedir);
        assert(rightTabs->getPath(0) == homedir && rightTabs->getPath(1) == fixture);
        leftTabs->setCurrentTab(0);
        assert(window.getLeftPanel()->getList()->getViewMode() == FileList::VIEW_ICONS);
        leftTabs->setCurrentTab(1);
        assert(window.getLeftPanel()->getList()->getViewMode() == FileList::VIEW_DETAILS);
        rightTabs->setCurrentTab(0);
        assert(window.getRightPanel()->getList()->getViewMode() == FileList::VIEW_DETAILS);
        rightTabs->setCurrentTab(1);
        assert(window.getRightPanel()->getList()->getViewMode() == FileList::VIEW_ICONS);
        puts("PASS: tab groups restore panel layout/orientation and every tab's view type");

        {
            const char* previous = getenv("SWORDFISH_PORTABLE_DATA");
            FXbool hadPortable = previous != NULL;
            FXString previousValue = previous ? previous : "";
            FXString source = fixture + "/portable source/portable-data";
            FXString destination = fixture + "/portable destination/portable-data";
            assert(xf_mkpath((source + "/documents").text(), 0755) == 0);
            assert(xf_mkpath(FXPath::directory(destination).text(), 0755) == 0);
            assert(setenv("SWORDFISH_PORTABLE_DATA", source.text(), 1) == 0);
            FXString semicolonBookmark = "Special;" + source + "/folder;part;";
            assert(BookmarksList::portableBookmarkData(semicolonBookmark) == semicolonBookmark);

            BookmarksList* bookmarks = window.getDirPanel()->getBookmarksList();
            FXString bookmarkName = "Portable documents", bookmarkPath = source + "/documents", noIcon;
            FXString rootName = "Portable root", rootPath = source;
            FXint firstBookmark = bookmarks->getNumItems();
            assert(bookmarks->appendBookmark(bookmarkName, bookmarkPath, noIcon));
            assert(bookmarks->appendBookmark(rootName, rootPath, noIcon));
            FXString key = "bookmark" + FXStringVal(firstBookmark);
            assert(FXString(app.reg().readStringEntry("BOOKMARKS", key.text(), "")) ==
                   "Portable documents;@portable/documents;");
            key = "bookmark" + FXStringVal(firstBookmark + 1);
            assert(FXString(app.reg().readStringEntry("BOOKMARKS", key.text(), "")) ==
                   "Portable root;@portable/;");

            FXString leftSection = groupLayout + " LEFT";
            leftTabs->clearTabs();
            leftTabs->addTab(source + "/documents");
            leftTabs->addTab(source);
            leftTabs->addTab(fixture);
            leftTabs->saveTabs(leftSection.text());
            assert(FXString(app.reg().readStringEntry(leftSection.text(), "tab0", "")) == "@portable/documents");
            assert(FXString(app.reg().readStringEntry(leftSection.text(), "tab1", "")) == "@portable/");
            assert(FXString(app.reg().readStringEntry(leftSection.text(), "tab2", "")) == fixture);

            assert(rename(source.text(), destination.text()) == 0);
            assert(setenv("SWORDFISH_PORTABLE_DATA", destination.text(), 1) == 0);
            assert(bookmarks->getItemPathname(bookmarkName) == destination + "/documents");
            assert(bookmarks->getItemPathname(rootName) == destination);
            assert(window.openTabGroup(0));
            assert(leftTabs->getNumActiveTabs() == 3 && leftTabs->getPath(0) == destination + "/documents" &&
                   leftTabs->getPath(1) == destination && leftTabs->getPath(2) == fixture);

            app.reg().writeStringEntry(leftSection.text(), "tab0", (source + "/documents").text());
            app.reg().writeStringEntry(leftSection.text(), "tab1", source.text());
            app.reg().writeStringEntry(leftSection.text(), "dir", (source + "/documents").text());
            assert(window.openTabGroup(0));
            assert(leftTabs->getPath(0) == destination + "/documents" && leftTabs->getPath(1) == destination);
            assert(FXString(app.reg().readStringEntry(leftSection.text(), "tab0", "")) == "@portable/documents");
            assert(FXString(app.reg().readStringEntry(leftSection.text(), "tab1", "")) == "@portable/");
            assert(FXString(app.reg().readStringEntry(leftSection.text(), "dir", "")) == "@portable/documents");

            app.reg().deleteSection(leftSection.text());
            app.reg().writeStringEntry(leftSection.text(), "dir", (source + "/documents").text());
            assert(window.openTabGroup(0));
            assert(window.getLeftPanel()->getDirectory() == destination + "/documents");
            assert(FXString(app.reg().readStringEntry(leftSection.text(), "dir", "")) == "@portable/documents");
            bookmarks->removeItem(bookmarkName);
            bookmarks->removeItem(rootName);
            if (hadPortable) assert(setenv("SWORDFISH_PORTABLE_DATA", previousValue.text(), 1) == 0);
            else assert(unsetenv("SWORDFISH_PORTABLE_DATA") == 0);
            leftTabs->clearTabs();
            leftTabs->addTab(fixture);
            window.getLeftPanel()->getList()->setViewMode(FileList::VIEW_ICONS);
            leftTabs->addTab(homedir);
            window.getLeftPanel()->getList()->setViewMode(FileList::VIEW_DETAILS);
            puts("PASS: portable bookmarks and saved tabs follow copied profiles, including the profile root and legacy paths");
        }

        FXString data = FXPath::absolute(xf_userdatahome());
        FXString globalTextures = data + "/textures";
        FXString redSource = data + "/source-red";
        FXString blueSource = data + "/source-blue";
        assert(xf_mkpath(globalTextures.text(), 0755) == 0);
        FXString progressiveTextures = globalTextures + "/Progressive";
        assert(xf_mkpath(progressiveTextures.text(), 0755) == 0);
        for (FXint i = 0; i < 40; ++i)
        {
            FXString filename = FXString().format("Tile-%02d.png", i);
            solidPng(app, progressiveTextures + PATHSEPSTRING + filename, FXRGB(30 + i, 90, 140));
        }
        assert(xf_mkpath((redSource + "/textures").text(), 0755) == 0);
        assert(xf_mkpath((blueSource + "/textures").text(), 0755) == 0);
        solidPng(app, globalTextures + "/shared.png", FXRGB(0, 255, 0));
        solidPng(app, redSource + "/textures/shared.png", FXRGB(255, 0, 0));
        solidPng(app, blueSource + "/textures/shared.png", FXRGB(0, 0, 255));
        solidPng(app, redSource + "/textures/paper.png", FXRGB(255, 0, 0));
        assert(BackgroundEffect::texturePath("paper", redSource) == redSource + "/textures/paper.png");

        FXString occupied = data + "/themes/colors/Red pack";
        assert(xf_mkpath(occupied.text(), 0755) == 0);
        {
            std::ofstream keep((occupied + "/keep.txt").text());
            keep << "unrecognized content";
            assert(keep.good());
        }
        Theme red = Theme::current(&app);
        red.name = "Red pack";
        red.assetRoot = redSource;
        red.effect = "fill=solid colors=#000000 texture=shared strength=100 texture_colors=original rows=off";
        assert(preferences.saveEditedTheme(red, -1));
        assert(red.assetRoot == occupied + "-2");
        assert(xf_existfile(occupied + "/keep.txt"));
        assert(red.assetRoot[0] == '/');
        assert(BackgroundEffect::texturePath("shared", red.assetRoot) == red.assetRoot + "/textures/shared.png");
        assert(Theme::current(&app).assetRoot == red.assetRoot);

        Theme blue = red;
        blue.name = "Blue pack";
        blue.assetRoot = blueSource;
        assert(preferences.saveEditedTheme(blue, -1));
        assert(red != blue);
        assert(Theme::current(&app).assetRoot == blue.assetRoot);
        assert(BackgroundEffect::texturePath("shared") == globalTextures + "/shared.png");
        std::unique_ptr<FXIcon> global(BackgroundEffect::preview(&window, blue.effect, FXRGB(0, 0, 0), 8));
        assert(global->getData()[0] == FXRGB(0, 255, 0));

        auto liveBackground = [&]() -> FXColor
        {
            FXImage image(&app, NULL, IMAGE_KEEP, 8, 8);
            image.create();
            {
                FXDCWindow dc(&image);
                files->fillBackground(dc, 0, 0, 8, 8);
            }
            image.restore();
            assert(image.getData());
            return image.getData()[0];
        };
        window.applyTheme(red);
        assert(liveBackground() == FXRGB(255, 0, 0));
        auto blendedOver = [&](FXIcon* icon)
        {
            // The transparent corner of a generated layout icon shows the colour it was blended over
            const FXColor corner = icon->getData()[0], base = app.getBaseColor();
            return FXREDVAL(corner) == FXREDVAL(base) && FXGREENVAL(corner) == FXGREENVAL(base) &&
                   FXBLUEVAL(corner) == FXBLUEVAL(base);
        };
        assert(blendedOver(minionepanelicon));
        window.applyTheme(blue);
        assert(liveBackground() == FXRGB(0, 0, 255));
        assert(blendedOver(minionepanelicon));
        Theme pale = blue;
        pale.color[0] = FXRGB(240, 240, 240);
        window.applyTheme(pale);
        assert(app.getBaseColor() == FXRGB(240, 240, 240) && blendedOver(minionepanelicon));
        window.applyTheme(blue);
        assert(blendedOver(minionepanelicon));

        FXString copied = data + "/themes/colors/Copied folder";
        assert(xf_mkpath((copied + "/textures").text(), 0755) == 0);
        copyThemeWithName(red.assetRoot + "/theme.swordfish-theme", copied + "/shared.swordfish-theme",
                          "Copied pack");
        assert(FXFile::copyFiles(red.assetRoot + "/textures/shared.png", copied + "/textures/shared.png", false));
        PreferencesBox imported(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        imported.create();
        imported.rememberPreferences();
        FXbool foundRed = false, foundBlue = false, foundCopy = false;
        for (const Theme& theme : imported.Themes)
        {
            if (theme.name == red.name) foundRed = theme.assetRoot == red.assetRoot;
            if (theme.name == blue.name) foundBlue = theme.assetRoot == blue.assetRoot;
            if (theme.name == "Copied pack") foundCopy = theme.assetRoot == copied;
        }
        assert(foundRed && foundBlue && foundCopy);
        assert(imported.saveCustomThemes(imported.Themes));
        assert(xf_existfile(copied + "/shared.swordfish-theme"));

        FXString external = data + "/external-pack";
        assert(xf_mkpath((external + "/textures").text(), 0755) == 0);
        copyThemeWithName(red.assetRoot + "/theme.swordfish-theme", external + "/exported.swordfish-theme",
                          "Imported pack");
        assert(FXFile::copyFiles(red.assetRoot + "/textures/shared.png", external + "/textures/shared.png", false));
        assert(imported.importThemeFile(external + "/exported.swordfish-theme"));
        assert(imported.currTheme.assetRoot == external);
        imported.onCmdAccept(NULL, FXSEL(SEL_COMMAND, PreferencesBox::ID_APPLY), NULL);
        Theme active = Theme::current(&app);
        assert(active.assetRoot == data + "/themes/colors/Imported pack");
        assert(BackgroundEffect::texturePath("shared", active.assetRoot) == active.assetRoot + "/textures/shared.png");
        assert(liveBackground() == FXRGB(255, 0, 0));
        global.reset(BackgroundEffect::preview(&window, blue.effect, FXRGB(0, 0, 0), 8));
        assert(global->getData()[0] == FXRGB(0, 255, 0));

        FXString portable = data + "/relocated-portable";
        FXString relocated = portable + "/themes/colors/Imported pack";
        assert(xf_mkpath((relocated + "/textures").text(), 0755) == 0);
        assert(FXFile::copyFiles(active.assetRoot + "/theme.swordfish-theme",
                                 relocated + "/theme.swordfish-theme", false));
        assert(FXFile::copyFiles(active.assetRoot + "/textures/shared.png", relocated + "/textures/shared.png", false));
        const char* previousPortable = getenv("SWORDFISH_PORTABLE_DATA");
        FXString previousValue = previousPortable ? previousPortable : "";
        assert(setenv("SWORDFISH_PORTABLE_DATA", portable.text(), 1) == 0);
        Theme moved = Theme::current(&app);
        assert(moved.assetRoot == relocated);
        assert(BackgroundEffect::texturePath("shared", moved.assetRoot) == relocated + "/textures/shared.png");
        if (previousPortable) assert(setenv("SWORDFISH_PORTABLE_DATA", previousValue.text(), 1) == 0);
        else assert(unsetenv("SWORDFISH_PORTABLE_DATA") == 0);

        FXString categoryName = "Natural Stone/River 1";
        FXString categoryReference = BackgroundEffect::textureReference(categoryName);
        assert(categoryReference == "Natural%20Stone/River%201");
        FXString decodedCategory;
        assert(BackgroundEffect::textureRelativePath(categoryReference, decodedCategory) &&
               decodedCategory == categoryName);
        for (const char* invalid : {"../tile", "/absolute", "a//tile", "a/%2E%2E", "a/%2Ftile",
                                    "a/%5Ctile", "a/%00", "a/%0Atile", "a/%zz"})
            assert(!BackgroundEffect::validTextureName(invalid));
        FXString unicode = FXString("Colors/caf") + "\xC3\xA9";
        assert(BackgroundEffect::textureRelativePath(BackgroundEffect::textureReference(unicode), decodedCategory));
        assert(decodedCategory == unicode);
        checkerPng(app, redSource + "/textures/checker.png");
        FXString textureError;
        assert(BackgroundEffect::importTexture(&app, redSource + "/textures/checker.png",
                                                categoryReference, false, textureError));
        assert(xf_existfile(globalTextures + "/Natural Stone/River 1.png"));
        FXString secondReference = BackgroundEffect::textureReference("Paint/River 1");
        assert(BackgroundEffect::importTexture(&app, blueSource + "/textures/shared.png",
                                                secondReference, false, textureError));
        FXString replacementTexture = redSource + "/textures/replacement.png";
        FXColor replacementColor = FXRGB(30, 190, 90);
        solidPng(app, replacementTexture, replacementColor);
        assert(!BackgroundEffect::importTexture(&app, replacementTexture, secondReference, false, textureError));
        assert(BackgroundEffect::importTexture(&app, replacementTexture, secondReference, false, textureError, true));
        assert(pngPixel(app, globalTextures + "/Paint/River 1.png") == replacementColor);
        assert(BackgroundEffect::texturePath(categoryReference) == globalTextures + "/Natural Stone/River 1.png");
        assert(BackgroundEffect::texturePath(secondReference) == globalTextures + "/Paint/River 1.png");
        assert(xf_mkpath((globalTextures + "/Uppercase").text(), 0755) == 0);
        solidPng(app, globalTextures + "/Uppercase/Tile.PnG", FXRGB(10, 20, 30));
        assert(BackgroundEffect::texturePath("Uppercase/Tile") == globalTextures + "/Uppercase/Tile.PnG");
        assert(symlink(outsideFolder.text(), (globalTextures + "/linked-category").text()) == 0);
        textureError.clear();
        assert(!BackgroundEffect::importTexture(&app, redSource + "/textures/checker.png",
                                                 "linked-category/escape", false, textureError));
        assert(!textureError.empty() && !xf_existfile(outsideFolder + "/escape.png"));

        Theme categorized = Theme::current(&app);
        categorized.name = "Categorized pack";
        categorized.effect = "fill=solid colors=#808080 texture=" + categoryReference +
                             " strength=100 texture_colors=original rows=off";
        assert(imported.saveEditedTheme(categorized, -1));
        assert(xf_existfile(categorized.assetRoot + "/textures/Natural Stone/River 1.png"));
        assert(BackgroundEffect::texturePath(categoryReference, categorized.assetRoot) ==
               categorized.assetRoot + "/textures/Natural Stone/River 1.png");
        assert(liveBackground() == FXRGB(0, 0, 0));
        PreferencesBox reloadedCategories(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                          app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        FXbool foundCategorized = false;
        for (const Theme& theme : reloadedCategories.Themes)
            if (theme.name == categorized.name)
            {
                Theme loaded;
                assert(theme.deferred && reloadedCategories.resolveTheme(theme, loaded));
                foundCategorized = loaded.assetRoot == categorized.assetRoot &&
                                   BackgroundEffect::parse(loaded.effect).texture == categoryReference;
            }
        assert(foundCategorized);

        FXString exportParent = data + "/exports";
        assert(xf_mkpath(exportParent.text(), 0755) == 0);
        ThemeExportResponder chooseExport(app, exportParent, {"Categorized pack"});
        app.addTimeout(&chooseExport, 1, 150);
        imported.onCmdThemeExport(NULL, 0, NULL);
        FXString exported = exportParent + "/Categorized pack";
        assert(xf_existfile(exported + "/theme.swordfish-theme"));
        assert(xf_existfile(exported + "/textures/Natural Stone/River 1.png"));
        assert(BackgroundEffect::texturePath(categoryReference, exported) ==
               exported + "/textures/Natural Stone/River 1.png");

        ThemeExportResponder chooseAlternateExport(app, exportParent,
                                                    {"Categorized pack", "Categorized pack alternate"}, true);
        app.addTimeout(&chooseAlternateExport, 1, 150);
        imported.onCmdThemeExport(NULL, 0, NULL);
        FXString alternateExport = exportParent + "/Categorized pack alternate";
        assert(xf_existfile(alternateExport + "/theme.swordfish-theme"));

        editor.draft = editor.applied = editor.saved = categorized;
        editor.selectElement("list");
        editor.show(PLACEMENT_SCREEN);
        pump(app);
        ActionTimer categoryDialog([&] {
            FXWindow* dialog = app.getModalWindow();
            assert(dialog);
            FXTabBook* pages = static_cast<FXTabBook*>(findClass(dialog, "FXTabBook"));
            assert(pages);
            pages->setCurrent(2, true);
            pump(app);
            FXWindow* page = pages->childAtIndex(5);
            FXIconList* gallery = static_cast<FXIconList*>(findClass(page, "ThemeGallery"));
            assert(page->shown() && gallery && gallery->shown());
            // Opens in the applied texture's folder, with the folder named and the target category preset.
            assert(gallery->getNumItems() == 2 && gallery->getItemText(0) == "..");
            assert(gallery->getItemText(1) == "River 1" && gallery->getCurrentItem() == 1);
            assert(findLabel(page, "Textures / Natural Stone"));
            FXButton* up = findButton(page, "Up");
            assert(up && up->isEnabled());
            up->getTarget()->handle(up, FXSEL(SEL_COMMAND, up->getSelector()), NULL);
            assert(gallery->findItem("Natural Stone") >= 0 && gallery->findItem("River 1") < 0 && !up->isEnabled());
            assert(findLabel(page, "Textures"));
            activateItem(gallery, "Progressive");
            waitForProgressiveGallery(app, gallery);
            activateItem(gallery, "..");
            activateItem(gallery, "Natural Stone");
            pump(app);
            assert(gallery->getNumItems() == 2 && up->isEnabled());
            FXIcon* sample = gallery->getItemBigIcon(1);
            assert(sample && sample->getData());
            gallery->setCurrentItem(0);
            gallery->selectItem(0);
            pump(app);
            screenshot(page, "categorized-textures");
            assert(itemShowsPixel(gallery, 1, sample->getData()[0]));
            gallery->setCurrentItem(1);
            gallery->getTarget()->handle(gallery, FXSEL(SEL_COMMAND, gallery->getSelector()), NULL);
            assert(BackgroundEffect::parse(editor.getDraft().effect).texture == categoryReference);
            FXString batchTextureOne = redSource + "/textures/Batch One.png";
            FXString batchTextureTwo = redSource + "/textures/Batch Two.png";
            solidPng(app, batchTextureOne, FXRGB(30, 80, 130));
            solidPng(app, batchTextureTwo, FXRGB(130, 80, 30));
            ActionTimer chooseBatchTexture([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Add PNG texture");
                selectChooserFiles(chooser, batchTextureOne, batchTextureTwo);
                chooser->handle(chooser, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            FXButton* addTexture = findButton(page, "Add PNG...");
            assert(addTexture);
            app.addTimeout(&chooseBatchTexture, 1, 150);
            addTexture->getTarget()->handle(addTexture, FXSEL(SEL_COMMAND, addTexture->getSelector()), NULL);
            FXString batchTextureReference = BackgroundEffect::textureReference("Natural Stone/Batch One");
            assert(xf_existfile(globalTextures + "/Natural Stone/Batch One.png") &&
                   xf_existfile(globalTextures + "/Natural Stone/Batch Two.png") &&
                   BackgroundEffect::parse(editor.getDraft().effect).texture == batchTextureReference);
            FXString batchTextureThree = redSource + "/textures/Batch Three.png";
            solidPng(app, batchTextureThree, FXRGB(30, 130, 80));
            FXColor replacementBatchColor = FXRGB(175, 35, 95);
            solidPng(app, batchTextureOne, replacementBatchColor);
            ActionTimer replaceTextureConflict([&] {
                DialogBox* conflict = dynamic_cast<DialogBox*>(app.getModalWindow());
                assert(conflict && conflict->getTitle() == "Graphic name already exists");
                assert(findLabel(conflict, "Incoming") && findLabel(conflict, "Existing"));
                assert(findButton(conflict, "Replace") && findButton(conflict, "Replace all") &&
                       findButton(conflict, "Skip") && findButton(conflict, "Skip all") &&
                       findButton(conflict, "Rename") && findButton(conflict, "Cancel"));
                screenshot(conflict, "graphic-import-conflict");
                FXButton* replace = findButton(conflict, "Replace");
                replace->getTarget()->handle(replace, FXSEL(SEL_COMMAND, replace->getSelector()), NULL);
            });
            ActionTimer choosePartialTextureBatch([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Add PNG texture");
                selectChooserFiles(chooser, batchTextureOne, batchTextureThree);
                app.addTimeout(&replaceTextureConflict, 1, 150);
                chooser->handle(chooser, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            app.addTimeout(&choosePartialTextureBatch, 1, 150);
            addTexture->getTarget()->handle(addTexture, FXSEL(SEL_COMMAND, addTexture->getSelector()), NULL);
            assert(xf_existfile(globalTextures + "/Natural Stone/Batch Three.png") &&
                   pngPixel(app, globalTextures + "/Natural Stone/Batch One.png") == replacementBatchColor &&
                   BackgroundEffect::parse(editor.getDraft().effect).texture ==
                       BackgroundEffect::textureReference("Natural Stone/Batch One"));

            ActionTimer skipRemainingTextureConflicts([&] {
                DialogBox* conflict = dynamic_cast<DialogBox*>(app.getModalWindow());
                assert(conflict && conflict->getTitle() == "Graphic name already exists");
                FXButton* skipAll = findButton(conflict, "Skip all");
                assert(skipAll);
                skipAll->getTarget()->handle(skipAll, FXSEL(SEL_COMMAND, skipAll->getSelector()), NULL);
            });
            ActionTimer renameTextureConflict([&] {
                DialogBox* conflict = dynamic_cast<DialogBox*>(app.getModalWindow());
                assert(conflict && conflict->getTitle() == "Graphic name already exists");
                FXTextField* name = findTextFieldStartingWith(conflict, "Copy of ");
                FXButton* rename = findButton(conflict, "Rename");
                assert(name && rename);
                name->setText("Batch One Copy");
                app.addTimeout(&skipRemainingTextureConflicts, 1, 150);
                rename->getTarget()->handle(rename, FXSEL(SEL_COMMAND, rename->getSelector()), NULL);
            });
            ActionTimer chooseRenamedTextureBatch([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Add PNG texture");
                selectChooserFiles(chooser, batchTextureOne, batchTextureThree);
                app.addTimeout(&renameTextureConflict, 1, 150);
                chooser->handle(chooser, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            app.addTimeout(&chooseRenamedTextureBatch, 1, 150);
            addTexture->getTarget()->handle(addTexture, FXSEL(SEL_COMMAND, addTexture->getSelector()), NULL);
            assert(xf_existfile(globalTextures + "/Natural Stone/Batch One Copy.png"));
            FXString textureFolderImport = data + "/Batch Texture Pack";
            assert(xf_mkpath((textureFolderImport + "/Oak").text(), 0755) == 0);
            assert(xf_mkpath((textureFolderImport + "/Pine").text(), 0755) == 0);
            solidPng(app, textureFolderImport + "/Oak/Leaves.png", FXRGB(30, 70, 110));
            solidPng(app, textureFolderImport + "/Pine/Needles.png", FXRGB(110, 70, 30));
            solidPng(app, textureFolderImport + "/Root.png", FXRGB(70, 30, 110));
            {
                std::ofstream unsupported((textureFolderImport + "/readme.txt").text());
                unsupported << "not a texture";
                assert(unsupported.good());
            }
            {
                std::ofstream invalid((textureFolderImport + "/Broken.png").text());
                invalid << "not a PNG";
                assert(invalid.good());
            }
            FXButton* addFolder = findButton(page, "Add folder...");
            assert(addFolder);
            FolderImportResponder confirmFolderReport(app, "readme.txt: Unsupported file type.");
            ActionTimer chooseFolder([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Import texture folder");
                app.addTimeout(&confirmFolderReport, 1, 150);
                chooseFolderInDialog(chooser, textureFolderImport);
            });
            app.addTimeout(&chooseFolder, 1, 150);
            addFolder->getTarget()->handle(addFolder, FXSEL(SEL_COMMAND, addFolder->getSelector()), NULL);
            assert(xf_existfile(globalTextures + "/Batch Texture Pack/Oak/Leaves.png") &&
                   xf_existfile(globalTextures + "/Batch Texture Pack/Pine/Needles.png") &&
                   xf_existfile(globalTextures + "/Batch Texture Pack/Root.png") &&
                   BackgroundEffect::parse(editor.getDraft().effect).texture ==
                       BackgroundEffect::textureReference("Batch Texture Pack/Oak/Leaves"));
            assert(confirmFolderReport.sawReport);
            assert(confirmFolderReport.reportText.contains("Imported: 3\nSkipped: 0") &&
                   confirmFolderReport.reportText.contains("Successfully imported:\nOak/Leaves.png") &&
                   confirmFolderReport.reportText.contains("Broken.png: ") &&
                   !xf_existfile(globalTextures + "/Batch Texture Pack/Broken.png"));

            FXint conflictAction = 0;
            ActionTimer renameImportedFolder([&] {
                InputDialog* naming = dynamic_cast<InputDialog*>(app.getModalWindow());
                assert(naming && naming->getTitle() == "Rename imported folder");
                naming->setText("Renamed Texture Pack");
                app.addTimeout(&confirmFolderReport, 1, 150);
                naming->handle(naming, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            ActionTimer chooseAlternateParent([&] {
                InputDialog* destination = dynamic_cast<InputDialog*>(app.getModalWindow());
                assert(destination && destination->getTitle() == "Save under another folder");
                destination->setText("Alternate Parent");
                app.addTimeout(&confirmFolderReport, 1, 150);
                destination->handle(destination, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            TestDeadline conflictReady(10000);
            ActionTimer skipFolderFileConflicts([&] {
                DialogBox* conflict = dynamic_cast<DialogBox*>(app.getModalWindow());
                if (conflict && conflict->getTitle() == "Importing folder")
                {
                    conflictReady.check("Graphic name already exists");
                    app.addTimeout(&skipFolderFileConflicts, 1, 20);
                    return;
                }
                assert(conflict && conflict->getTitle() == "Graphic name already exists");
                FXButton* skipAll = findButton(conflict, "Skip all");
                assert(skipAll);
                app.addTimeout(&confirmFolderReport, 1, 150);
                skipAll->getTarget()->handle(skipAll, FXSEL(SEL_COMMAND, skipAll->getSelector()), NULL);
            });
            ActionTimer resolveFolderConflict([&] {
                DialogBox* conflict = dynamic_cast<DialogBox*>(app.getModalWindow());
                assert(conflict && conflict->getTitle() == "Folder already exists");
                FXButton* choice = findButton(conflict, conflictAction == 1 ? "Merge" :
                                                       conflictAction == 2 ? "Rename" :
                                                                           "Save under another folder");
                assert(choice);
                if (conflictAction == 1) app.addTimeout(&skipFolderFileConflicts, 1, 150);
                else if (conflictAction == 2) app.addTimeout(&renameImportedFolder, 1, 150);
                else app.addTimeout(&chooseAlternateParent, 1, 150);
                choice->getTarget()->handle(choice, FXSEL(SEL_COMMAND, choice->getSelector()), NULL);
            });
            ActionTimer chooseConflictingFolder([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Import texture folder");
                app.addTimeout(&resolveFolderConflict, 1, 150);
                chooseFolderInDialog(chooser, textureFolderImport);
            });
            for (conflictAction = 1; conflictAction <= 3; ++conflictAction)
            {
                app.addTimeout(&chooseConflictingFolder, 1, 150);
                addFolder->getTarget()->handle(addFolder, FXSEL(SEL_COMMAND, addFolder->getSelector()), NULL);
                if (conflictAction == 2)
                    assert(xf_existfile(globalTextures + "/Renamed Texture Pack/Oak/Leaves.png"));
                if (conflictAction == 3)
                    assert(xf_existfile(globalTextures + "/Alternate Parent/Batch Texture Pack/Oak/Leaves.png"));
            }

            FXString beforeCancel = editor.getDraft().effect;
            FXString cancelFolder = data + "/Cancelled Texture Pack";
            assert(xf_mkpath((cancelFolder + "/Nested").text(), 0755) == 0);
            for (FXint i = 0; i < 40; ++i)
                solidPng(app, cancelFolder + FXString().format("/Nested/Tile %02d.png", i),
                         FXRGB(30, 70, 110));
            FolderImportResponder cancelImport(app, "Import cancelled.", FolderImportResponder::CANCEL_AFTER_COPY);
            ActionTimer chooseCancelledFolder([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser);
                app.addTimeout(&cancelImport, 1, 0);
                chooseFolderInDialog(chooser, cancelFolder);
            });
            app.addTimeout(&chooseCancelledFolder, 1, 150);
            addFolder->getTarget()->handle(addFolder, FXSEL(SEL_COMMAND, addFolder->getSelector()), NULL);
            assert(cancelImport.sawProgress && cancelImport.sawReport);
            assert(!xf_existfile(globalTextures + "/Cancelled Texture Pack") &&
                   editor.getDraft().effect == beforeCancel);

            FolderImportResponder cancelScan(app, "Import cancelled.", FolderImportResponder::CANCEL_DURING_SCAN);
            ActionTimer chooseCancelledScan([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser);
                app.addTimeout(&cancelScan, 1, 0);
                chooseFolderInDialog(chooser, cancelFolder);
            });
            app.addTimeout(&chooseCancelledScan, 1, 150);
            addFolder->getTarget()->handle(addFolder, FXSEL(SEL_COMMAND, addFolder->getSelector()), NULL);
            assert(cancelScan.sawProgress && cancelScan.sawReport &&
                   !xf_existfile(globalTextures + "/Cancelled Texture Pack") &&
                   editor.getDraft().effect == beforeCancel);

            // Cancel after a new nested file and an existing graphic have both been imported.
            assert(xf_mkpath((textureFolderImport + "/A New Folder").text(), 0755) == 0);
            solidPng(app, textureFolderImport + "/A New Folder/Added.png", FXRGB(15, 25, 35));
            FXColor originalLeaves = pngPixel(app, globalTextures + "/Batch Texture Pack/Oak/Leaves.png");
            solidPng(app, textureFolderImport + "/Oak/Leaves.png", FXRGB(215, 125, 35));
            FolderImportResponder cancelledMergeReport(app, "Import cancelled.");
            ActionTimer cancelMergeConflict([&] {
                DialogBox* conflict = dynamic_cast<DialogBox*>(app.getModalWindow());
                assert(conflict && conflict->getTitle() == "Graphic name already exists");
                assert(xf_existfile(globalTextures + "/Batch Texture Pack/A New Folder/Added.png"));
                assert(pngPixel(app, globalTextures + "/Batch Texture Pack/Oak/Leaves.png") != originalLeaves);
                FXButton* cancel = findButton(conflict, "Cancel");
                assert(cancel);
                app.addTimeout(&cancelledMergeReport, 1, 1);
                cancel->getTarget()->handle(cancel, FXSEL(SEL_COMMAND, cancel->getSelector()), NULL);
            });
            ActionTimer replaceMergeConflict([&] {
                DialogBox* conflict = dynamic_cast<DialogBox*>(app.getModalWindow());
                assert(conflict && conflict->getTitle() == "Graphic name already exists");
                FXButton* replace = findButton(conflict, "Replace");
                assert(replace);
                app.addTimeout(&cancelMergeConflict, 1, 150);
                replace->getTarget()->handle(replace, FXSEL(SEL_COMMAND, replace->getSelector()), NULL);
            });
            ActionTimer mergeForCancellation([&] {
                DialogBox* conflict = dynamic_cast<DialogBox*>(app.getModalWindow());
                assert(conflict && conflict->getTitle() == "Folder already exists");
                FXButton* merge = findButton(conflict, "Merge");
                assert(merge);
                app.addTimeout(&replaceMergeConflict, 1, 150);
                merge->getTarget()->handle(merge, FXSEL(SEL_COMMAND, merge->getSelector()), NULL);
            });
            ActionTimer chooseCancelledMerge([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser);
                app.addTimeout(&mergeForCancellation, 1, 150);
                chooseFolderInDialog(chooser, textureFolderImport);
            });
            app.addTimeout(&chooseCancelledMerge, 1, 150);
            addFolder->getTarget()->handle(addFolder, FXSEL(SEL_COMMAND, addFolder->getSelector()), NULL);
            assert(cancelledMergeReport.sawReport);
            assert(pngPixel(app, globalTextures + "/Batch Texture Pack/Oak/Leaves.png") == originalLeaves &&
                   xf_existfile(globalTextures + "/Batch Texture Pack/Pine/Needles.png") &&
                   !xf_existfile(globalTextures + "/Batch Texture Pack/A New Folder") &&
                   editor.getDraft().effect == beforeCancel);
            FXDir importedFiles(globalTextures + "/Batch Texture Pack/Oak");
            while (importedFiles.next()) assert(importedFiles.name().left(18) != ".swordfish-import-");
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&categoryDialog, 1, 150);
        editor.properties->setCurrentItem(editor.propertyKeys.size() - 1);
        editor.onEditProperty(NULL, 0, NULL);
        editor.hide();
        puts("PASS: categorized texture import, safe references, theme copies and visible gallery thumbnails");
        puts("PASS: folder import progress/status, scan/copy cancellation, nested cleanup and merged originals restored");

        FXString patternReference = BackgroundEffect::textureReference("Geometric/Checker Board");
        FXString patternOther = BackgroundEffect::textureReference("Geometric/Other");
        FXString differentCategory = BackgroundEffect::textureReference("Organic/Checker Board");
        FXString globalPatterns = data + "/patterns";
        FXString progressiveFolder = globalPatterns + "/Progressive";
        assert(xf_mkpath(progressiveFolder.text(), 0755) == 0);
        for (FXint i = 0; i < 40; ++i)
        {
            FXString filename = FXString().format("Tile-%02d.png", i);
            solidPng(app, progressiveFolder + PATHSEPSTRING + filename, FXRGB(30 + i, 90, 140));
        }
        patternMaskPng(app, redSource + "/textures/mask.png");
        FXString patternError;
        assert(BackgroundEffect::importPattern(&app, redSource + "/textures/mask.png",
                                                patternReference, false, patternError));
        assert(BackgroundEffect::importPattern(&app, redSource + "/textures/checker.png",
                                                patternOther, false, patternError));
        assert(BackgroundEffect::importPattern(&app, redSource + "/textures/checker.png",
                                                differentCategory, false, patternError));
        assert(BackgroundEffect::patternPath(patternReference) == globalPatterns + "/Geometric/Checker Board.png");
        assert(BackgroundEffect::patternPath(differentCategory) == globalPatterns + "/Organic/Checker Board.png");
        FXString patternReplacement = redSource + "/textures/pattern-replacement.png";
        FXColor replacementPatternColor = FXRGB(210, 80, 35);
        solidPng(app, patternReplacement, replacementPatternColor);
        assert(!BackgroundEffect::importPattern(&app, patternReplacement, differentCategory, false, patternError));
        assert(BackgroundEffect::importPattern(&app, patternReplacement, differentCategory, false, patternError, true));
        assert(pngPixel(app, globalPatterns + "/Organic/Checker Board.png") == replacementPatternColor);
        patternError.clear();
        assert(!BackgroundEffect::importPattern(&app, redSource + "/textures/checker.png",
                                                 patternReference, false, patternError));
        assert(!patternError.empty());
        assert(symlink(outsideFolder.text(), (globalPatterns + "/linked-category").text()) == 0);
        patternError.clear();
        assert(!BackgroundEffect::importPattern(&app, redSource + "/textures/checker.png",
                                                 "linked-category/escape", false, patternError));
        assert(!patternError.empty() && !xf_existfile(outsideFolder + "/escape.png"));
        assert(BackgroundEffect::patternPath("../escape").empty());
        {
            const unsigned char oversized[] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a,
                                               0, 0, 0, 13, 'I', 'H', 'D', 'R',
                                               0, 0, 4, 1, 0, 0, 0, 2};
            std::ofstream file((data + "/oversized-pattern.png").text(), std::ios::binary);
            file.write(reinterpret_cast<const char*>(oversized), sizeof(oversized));
            file.close();
            patternError.clear();
            assert(!BackgroundEffect::validatePattern(&app, data + "/oversized-pattern.png", patternError));
            assert(!patternError.empty());
        }

        Theme patterned = Theme::current(&app);
        patterned.name = "Pattern pack";
        patterned.assetRoot.clear();
        FXString originalPattern = "fill=pattern colors=#102030,#E0C080 pattern_image=" + patternReference +
                                   " size=4 rows=off";
        assert(BackgroundEffect::parse(originalPattern).patternOriginalColors);
        std::unique_ptr<FXIcon> originalPreview(
            BackgroundEffect::preview(&window, originalPattern, FXRGB(0, 0, 0), 8));
        assert(originalPreview->getData()[0] == FXRGB(0, 0, 0));
        assert(originalPreview->getData()[2] == FXRGB(255, 255, 255));
        patterned.effect = originalPattern + " pattern_colors=theme";
        patterned.properties["gradient.Pattern preset"] =
            "fill=pattern colors=#000000,#FFFFFF pattern_image=" + patternOther + " size=4 rows=off";
        BackgroundEffect roundTrip = BackgroundEffect::parse(patterned.effect);
        assert(roundTrip.patternImage == patternReference && !roundTrip.patternOriginalColors &&
               BackgroundEffect::parse(roundTrip.serialize()).patternImage == patternReference &&
               !BackgroundEffect::parse(roundTrip.serialize()).patternOriginalColors);
        std::unique_ptr<FXIcon> patternPreview(
            BackgroundEffect::preview(&window, patterned.effect, FXRGB(0, 0, 0), 8));
        assert(patternPreview->getData()[0] == FXRGB(16, 32, 48));
        assert(patternPreview->getData()[2] == FXRGB(224, 192, 128));
        assert(patternPreview->getData()[16] == FXRGB(16, 32, 48));
        FXColor half = patternPreview->getData()[18];
        assert(FXREDVAL(half) == 120 && FXGREENVAL(half) == 112 && FXBLUEVAL(half) == 88);
        assert(xf_mkpath((blueSource + "/patterns/Geometric").text(), 0755) == 0);
        solidPng(app, blueSource + "/patterns/Geometric/Checker Board.png", FXRGB(255, 255, 255));
        std::unique_ptr<FXIcon> localPattern(
            BackgroundEffect::preview(&window, patterned.effect, FXRGB(0, 0, 0), 8, blueSource));
        assert(localPattern->getData()[0] == FXRGB(224, 192, 128));
        assert(imported.saveEditedTheme(patterned, -1));
        assert(xf_existfile(patterned.assetRoot + "/patterns/Geometric/Checker Board.png"));
        assert(xf_existfile(patterned.assetRoot + "/patterns/Geometric/Other.png"));
        assert(BackgroundEffect::patternPath(patternReference, patterned.assetRoot) ==
               patterned.assetRoot + "/patterns/Geometric/Checker Board.png");
        assert(liveBackground() == FXRGB(16, 32, 48));
        PreferencesBox reloadedPatterns(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                        app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        FXbool foundPattern = false;
        for (const Theme& theme : reloadedPatterns.Themes)
            if (theme.name == patterned.name)
            {
                Theme loaded;
                assert(theme.deferred && reloadedPatterns.resolveTheme(theme, loaded));
                foundPattern = loaded.assetRoot == patterned.assetRoot &&
                               BackgroundEffect::parse(loaded.effect).patternImage == patternReference;
            }
        assert(foundPattern);

        ThemeExportResponder choosePatternExport(app, exportParent, {"Pattern pack"});
        app.addTimeout(&choosePatternExport, 1, 150);
        imported.onCmdThemeExport(NULL, 0, NULL);
        FXString patternExport = exportParent + "/Pattern pack";
        assert(xf_existfile(patternExport + "/patterns/Geometric/Checker Board.png"));
        assert(xf_existfile(patternExport + "/patterns/Geometric/Other.png"));
        copyThemeWithName(patternExport + "/theme.swordfish-theme", patternExport + "/import.swordfish-theme",
                          "Imported pattern pack");
        assert(imported.importThemeFile(patternExport + "/import.swordfish-theme"));
        assert(imported.currTheme.assetRoot == patternExport);
        assert(BackgroundEffect::patternPath(patternReference, imported.currTheme.assetRoot) ==
               patternExport + "/patterns/Geometric/Checker Board.png");

        editor.draft = editor.applied = editor.saved = patterned;
        editor.show(PLACEMENT_SCREEN);
        pump(app);
        ActionTimer patternDialog([&] {
            FXWindow* dialog = app.getModalWindow();
            assert(dialog);
            FXTabBook* pages = static_cast<FXTabBook*>(findClass(dialog, "FXTabBook"));
            assert(pages);
            pages->setCurrent(1, true);
            pages->layout();
            pump(app);
            FXWindow* page = pages->childAtIndex(3);
            FXIconList* gallery = static_cast<FXIconList*>(findClass(page, "ThemeGallery"));
            assert(page->shown() && gallery && gallery->shown());
            assert(findLabel(page, "Patterns / Geometric"));
            assert(gallery->getNumItems() == 3 && gallery->getItemText(0) == ".." &&
                   gallery->getItemText(1) == "Checker Board");
            FXIcon* sample = gallery->getItemBigIcon(1);
            gallery->setCurrentItem(2);
            gallery->selectItem(2);
            pump(app);
            assert(sample && sample->getData() && itemShowsPixel(gallery, 1, sample->getData()[0]));
            activateItem(gallery, "Checker Board");
            assert(BackgroundEffect::parse(editor.getDraft().effect).patternImage == patternReference);
            activateItem(gallery, "..");
            assert(gallery->findItem("Geometric") >= 0 && gallery->findItem("Crosshatch") >= 0);
            FXSpinner* size = static_cast<FXSpinner*>(findClass(page, "FXSpinner"));
            assert(size);
            size->setValue(12);
            size->getTarget()->handle(size, FXSEL(SEL_COMMAND, size->getSelector()), NULL);
            assert(BackgroundEffect::parse(editor.getDraft().effect).patternImage == patternReference);
            activateItem(gallery, "Grid");
            BackgroundEffect shape = BackgroundEffect::parse(editor.getDraft().effect);
            assert(shape.patternImage.empty() && shape.pattern == 5);
            activateItem(gallery, "Progressive");
            waitForProgressiveGallery(app, gallery);
            activateItem(gallery, "..");
            activateItem(gallery, "Geometric");
            ActionTimer namePattern([&] {
                InputDialog* naming = dynamic_cast<InputDialog*>(app.getModalWindow());
                assert(naming && naming->getTitle() == "Pattern name");
                naming->setText("UI Added");
                naming->handle(naming, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            ActionTimer choosePattern([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Add PNG pattern");
                selectChooserFile(chooser, redSource + "/textures/checker.png");
                app.addTimeout(&namePattern, 1, 150);
                chooser->handle(chooser, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            FXButton* addPattern = findButton(page, "Add PNG...");
            assert(addPattern);
            app.addTimeout(&choosePattern, 1, 150);
            addPattern->getTarget()->handle(addPattern, FXSEL(SEL_COMMAND, addPattern->getSelector()), NULL);
            assert(xf_existfile(globalPatterns + "/Geometric/UI Added.png"));
            assert(BackgroundEffect::parse(editor.getDraft().effect).patternImage ==
                   BackgroundEffect::textureReference("Geometric/UI Added"));
            pump(app);
            assert(gallery->getItemText(0) == ".." && gallery->findItem("UI Added") > 0 &&
                   gallery->getCurrentItem() == gallery->findItem("UI Added"));
            FXString batchPatternOne = redSource + "/textures/Batch One.png";
            FXString batchPatternTwo = redSource + "/textures/Batch Two.png";
            solidPng(app, batchPatternOne, FXRGB(40, 90, 140));
            solidPng(app, batchPatternTwo, FXRGB(140, 90, 40));
            ActionTimer chooseBatchPattern([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Add PNG pattern");
                selectChooserFiles(chooser, batchPatternOne, batchPatternTwo);
                chooser->handle(chooser, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            app.addTimeout(&chooseBatchPattern, 1, 150);
            addPattern->getTarget()->handle(addPattern, FXSEL(SEL_COMMAND, addPattern->getSelector()), NULL);
            FXString batchPatternReference = BackgroundEffect::textureReference("Geometric/Batch One");
            assert(xf_existfile(globalPatterns + "/Geometric/Batch One.png") &&
                   xf_existfile(globalPatterns + "/Geometric/Batch Two.png") &&
                   BackgroundEffect::parse(editor.getDraft().effect).patternImage == batchPatternReference);
            FXString patternFolderImport = data + "/Batch Pattern Pack";
            assert(xf_mkpath((patternFolderImport + "/Lines").text(), 0755) == 0);
            solidPng(app, patternFolderImport + "/Lines/Needle.png", FXRGB(30, 90, 150));
            FXButton* addFolder = findButton(page, "Add folder...");
            assert(addFolder);
            FolderImportResponder patternFolderReport(app, "Imported: 1\nSkipped: 0");
            ActionTimer choosePatternFolder([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Import pattern folder");
                app.addTimeout(&patternFolderReport, 1, 1);
                chooseFolderInDialog(chooser, patternFolderImport);
            });
            app.addTimeout(&choosePatternFolder, 1, 150);
            addFolder->getTarget()->handle(addFolder, FXSEL(SEL_COMMAND, addFolder->getSelector()), NULL);
            FXString patternFolderReference = BackgroundEffect::textureReference("Batch Pattern Pack/Lines/Needle");
            assert(xf_existfile(globalPatterns + "/Batch Pattern Pack/Lines/Needle.png") &&
                   BackgroundEffect::parse(editor.getDraft().effect).patternImage == patternFolderReference);
            assert(patternFolderReport.sawReport);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&patternDialog, 1, 150);
        editor.properties->setCurrentItem(editor.propertyKeys.size() - 1);
        editor.onEditProperty(NULL, 0, NULL);
        editor.hide();
        puts("PASS: categorized pattern masks, safe imports, theme sharing and visible gallery previews");

        FXColor strip[] = {FXRGB(255, 0, 0), FXRGB(0, 0, 255)};
        FXImage stripImage(&app, strip, IMAGE_KEEP, 2, 1);
        FXColor pixels[16];
        std::fill(pixels, pixels + 16, FXRGB(255, 255, 255));
        BackgroundImage::composite(pixels, 4, 4, stripImage, "fit");
        assert(pixels[0] == FXRGB(255, 255, 255) && pixels[4] == FXRGB(255, 0, 0));
        assert(pixels[7] == FXRGB(0, 0, 255) && pixels[15] == FXRGB(255, 255, 255));
        std::fill(pixels, pixels + 16, FXRGB(255, 255, 255));
        BackgroundImage::composite(pixels, 4, 4, stripImage, "fill");
        assert(FXREDVAL(pixels[0]) > FXBLUEVAL(pixels[0]) &&
               FXBLUEVAL(pixels[3]) > FXREDVAL(pixels[3]) && pixels[0] == pixels[12]);
        std::fill(pixels, pixels + 16, FXRGB(0, 0, 0));
        BackgroundImage::composite(pixels, 4, 4, stripImage, "tile");
        assert(pixels[0] == pixels[2] && pixels[1] == pixels[3] && pixels[0] == pixels[4]);
        FXColor translucent[] = {FXRGBA(255, 0, 0, 128)};
        FXImage translucentImage(&app, translucent, IMAGE_KEEP, 1, 1);
        BackgroundImage::composite(pixels, 4, 4, translucentImage, "tile");
        assert(pixels[0] == FXRGB(255, 0, 0) && pixels[1] == FXRGB(128, 0, 127));

        FXString globalImages = data + "/images";
        assert(xf_mkpath(globalImages.text(), 0755) == 0);
        FXString progressiveImages = globalImages + "/Progressive";
        assert(xf_mkpath(progressiveImages.text(), 0755) == 0);
        for (FXint i = 0; i < 40; ++i)
        {
            FXString filename = FXString().format("Image-%02d.png", i);
            solidPng(app, progressiveImages + PATHSEPSTRING + filename, FXRGB(30 + i, 90, 140));
        }
        FXString imageSource = data + "/image-source.png", jpegSource = data + "/image-source.jpg";
        FXString checkerSource = data + "/image-checker.png";
        FXColor rose = FXRGB(235, 17, 173);
        solidPng(app, imageSource, rose);
        solidJpeg(app, jpegSource, FXRGB(50, 100, 150));
        checkerPng(app, checkerSource);
        FXString imageReference = BackgroundEffect::textureReference("Photographs/Rose.png");
        FXString checkerReference = BackgroundEffect::textureReference("Photographs/Checker.png");
        FXString jpegReference = BackgroundEffect::textureReference("Photographs/Photo.jpg");
        FXString imageError;
        assert(BackgroundImage::importImage(&app, imageSource, imageReference, imageError));
        assert(BackgroundImage::importImage(&app, checkerSource, checkerReference, imageError));
        assert(BackgroundImage::importImage(&app, jpegSource, jpegReference, imageError));
        assert(BackgroundImage::load(&app, BackgroundImage::path(jpegReference), imageError));
        assert(BackgroundImage::path(imageReference) == globalImages + "/Photographs/Rose.png");
        FXString replacementImage = data + "/replacement-image.png";
        FXColor replacementImageColor = FXRGB(45, 170, 210);
        solidPng(app, replacementImage, replacementImageColor);
        FXString replaceReference = BackgroundEffect::textureReference("Photographs/Replace Me.png");
        assert(BackgroundImage::importImage(&app, imageSource, replaceReference, imageError));
        assert(!BackgroundImage::importImage(&app, replacementImage, replaceReference, imageError));
        assert(BackgroundImage::importImage(&app, replacementImage, replaceReference, imageError, true));
        assert(pngPixel(app, globalImages + "/Photographs/Replace Me.png") == replacementImageColor);
        imageError.clear();
        assert(!BackgroundImage::importImage(&app, imageSource, imageReference, imageError) && !imageError.empty());
        assert(!BackgroundImage::validReference("../escape.png") &&
               !BackgroundImage::validReference("Photo.gif") &&
               !BackgroundImage::validReference("a/%2Fescape.png"));
        assert(symlink(outsideFolder.text(), (globalImages + "/linked-category").text()) == 0);
        imageError.clear();
        assert(!BackgroundImage::importImage(&app, imageSource, "linked-category/escape.png", imageError) &&
               !imageError.empty() && !xf_existfile(outsideFolder + "/escape.png"));
        {
            const unsigned char oversized[] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a,
                                               0, 0, 0, 13, 'I', 'H', 'D', 'R',
                                               0, 0, 0x20, 1, 0, 0, 0, 2};
            std::ofstream file((data + "/oversized-image.png").text(), std::ios::binary);
            file.write(reinterpret_cast<const char*>(oversized), sizeof(oversized));
            file.close();
            imageError.clear();
            assert(!BackgroundImage::load(&app, data + "/oversized-image.png", imageError) && !imageError.empty());
        }
        Theme decodedImages;
        imageError.clear();
        assert(!decodedImages.decodeProperties("list.image_mode=stretch", imageError));
        assert(!decodedImages.decodeProperties("menus.background_image=Photo.png", imageError));
        assert(!decodedImages.decodeProperties("main.image_opacity=101", imageError));
        assert(!decodedImages.decodeProperties("main.image_scope=desktop", imageError));
        assert(decodedImages.decodeProperties("main.image_opacity=40", imageError));
        assert(decodedImages.decodeProperties("main.image_scope=files", imageError));
        assert(decodedImages.property("main", "image_scope") == "files");
        assert(decodedImages.encodeProperties().contains("main.image_scope=files"));
        for (const char* scopeName : {"window", "panels"})
        {
            Theme scoped;
            assert(scoped.decodeProperties(FXString("main.image_scope=") + scopeName, imageError));
            assert(scoped.property("main", "image_scope") == scopeName);
        }
        assert(decodedImages.decodeProperties("tree.background_image=" + imageReference +
                                              "&tree.image_mode=tile&tabs.background_image=" + checkerReference,
                                              imageError));
        assert(decodedImages.property("main", "background_image") == imageReference &&
               decodedImages.property("main", "image_mode") == "tile" &&
               decodedImages.property("tree", "background_image").empty() &&
               decodedImages.property("tabs", "background_image").empty());

        window.applyTheme(patterned);
        FXColor liveBeforeImage = liveBackground();
        editor.draft = editor.applied = editor.saved = patterned;
        editor.draft.setProperty("main", "foreground", "#FFFFFF");
        editor.applied = editor.saved = editor.draft;
        editor.selectElement("main");
        editor.refreshProperties();
        selectProperty("background_image");
        editor.refreshPreview();
        editor.show(PLACEMENT_SCREEN);
        pump(app);
        ActionTimer cancelImage([&] {
            FXWindow* dialog = app.getModalWindow();
            assert(dialog && FXString(dialog->getClassName()) == "BackgroundImageEditor");
            FXButton* help = findButton(dialog, "User Manual");
            assert(help);
            checkManual(app, help->getTarget(), help->getSelector(), help, true);
            FXListBox* placement = findListBoxWithItem(dialog, "Fill (crop to cover)");
            FXListBox* scope = findListBoxWithItem(dialog, "All panels");
            FXIconList* gallery = static_cast<FXIconList*>(findClass(dialog, "ThemeGallery"));
            assert(placement && scope && gallery && findLabel(dialog, "Images"));
            assert(gallery->findItem("No image") > gallery->findItem("Photographs") && gallery->findItem("Photographs") >= 0);
            screenshot(dialog, "background-image-folders");
            activateItem(gallery, "Progressive");
            waitForProgressiveGallery(app, gallery);
            activateItem(gallery, "..");
            activateItem(gallery, "Photographs");
            pump(app);
            assert(findLabel(dialog, "Images / Photographs") && gallery->findItem("No image") < 0);
            screenshot(dialog, "background-image");
            FXint roseIndex = -1, checkerIndex = -1;
            for (FXint i = 0; i < gallery->getNumItems(); ++i)
            {
                if (gallery->getItemText(i) == "Rose.png") roseIndex = i;
                if (gallery->getItemText(i) == "Checker.png") checkerIndex = i;
            }
            assert(roseIndex > 0 && checkerIndex > 0);
            FXIcon* sample = gallery->getItemBigIcon(roseIndex);
            gallery->setCurrentItem(0);
            gallery->selectItem(0);
            pump(app);
            assert(sample && sample->getData() && itemShowsPixel(gallery, roseIndex, sample->getData()[0]));
            placement->setCurrentItem(1);
            gallery->setCurrentItem(roseIndex);
            gallery->getTarget()->handle(gallery, FXSEL(SEL_COMMAND, gallery->getSelector()), NULL);
            pump(app);
            assert(editor.getDraft().property("main", "background_image") == imageReference);
            assert(editor.getDraft().property("main", "image_mode") == "fill");
            scope->setCurrentItem(1);
            scope->getTarget()->handle(scope, FXSEL(SEL_COMMAND, scope->getSelector()), NULL);
            assert(editor.getDraft().property("main", "image_scope") == "files");
            scope->setCurrentItem(2);
            scope->getTarget()->handle(scope, FXSEL(SEL_COMMAND, scope->getSelector()), NULL);
            assert(editor.getDraft().property("main", "image_scope") == "panels");
            scope->setCurrentItem(0);
            scope->getTarget()->handle(scope, FXSEL(SEL_COMMAND, scope->getSelector()), NULL);
            assert(editor.getDraft().property("main", "image_scope").empty());
            scope->setCurrentItem(2);
            scope->getTarget()->handle(scope, FXSEL(SEL_COMMAND, scope->getSelector()), NULL);
            FXSpinner* opacity = dynamic_cast<FXSpinner*>(findClass(dialog, "FXSpinner"));
            assert(opacity && opacity->getValue() == 100);
            opacity->setValue(40);
            opacity->getTarget()->handle(opacity, FXSEL(SEL_COMMAND, opacity->getSelector()), NULL);
            assert(editor.getDraft().property("main", "image_opacity") == "40");
            opacity->setValue(100);
            opacity->getTarget()->handle(opacity, FXSEL(SEL_COMMAND, opacity->getSelector()), NULL);
            assert(editor.getDraft().property("main", "image_opacity").empty());
            dialog->hide();
            pump(app);
            assert(windowShowsPixel(findClass(&editor, "ThemeMockup"), rose));
            dialog->show();
            pump(app);
            assert(liveBackground() == liveBeforeImage);
            placement->setCurrentItem(2);
            placement->getTarget()->handle(placement, FXSEL(SEL_COMMAND, placement->getSelector()), NULL);
            gallery->setCurrentItem(checkerIndex);
            gallery->getTarget()->handle(gallery, FXSEL(SEL_COMMAND, gallery->getSelector()), NULL);
            editor.onReadability(NULL, 0, NULL);
            assert(editor.readability->getText().contains("1.00:1"));

            ActionTimer nameImage([&] {
                InputDialog* naming = dynamic_cast<InputDialog*>(app.getModalWindow());
                assert(naming && naming->getTitle() == "Image name");
                naming->setText("UI Added");
                naming->handle(naming, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            ActionTimer chooseImage([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Add background image");
                selectChooserFile(chooser, jpegSource);
                app.addTimeout(&nameImage, 1, 150);
                chooser->handle(chooser, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            FXButton* add = findButton(dialog, "Add image...");
            assert(add);
            app.addTimeout(&chooseImage, 1, 150);
            add->getTarget()->handle(add, FXSEL(SEL_COMMAND, add->getSelector()), NULL);
            assert(xf_existfile(globalImages + "/Photographs/UI Added.jpg"));
            FXString batchImageOne = data + "/Batch One.png";
            FXString batchImageTwo = data + "/Batch Two.jpg";
            assert(FXFile::copyFiles(imageSource, batchImageOne, false));
            assert(FXFile::copyFiles(jpegSource, batchImageTwo, false));
            ActionTimer chooseBatchImages([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Add background image");
                selectChooserFiles(chooser, batchImageOne, batchImageTwo);
                chooser->handle(chooser, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            app.addTimeout(&chooseBatchImages, 1, 150);
            add->getTarget()->handle(add, FXSEL(SEL_COMMAND, add->getSelector()), NULL);
            assert(xf_existfile(globalImages + "/Photographs/Batch One.png") &&
                   xf_existfile(globalImages + "/Photographs/Batch Two.jpg") &&
                   editor.getDraft().property("main", "background_image") ==
                       BackgroundEffect::textureReference("Photographs/Batch One.png"));
            FXString batchImageThree = data + "/Batch Three.png";
            FXColor replacementImageBatchColor = FXRGB(175, 45, 115);
            solidPng(app, batchImageOne, replacementImageBatchColor);
            solidPng(app, batchImageThree, FXRGB(40, 145, 95));
            ActionTimer replaceImageConflict([&] {
                DialogBox* conflict = dynamic_cast<DialogBox*>(app.getModalWindow());
                assert(conflict && conflict->getTitle() == "Graphic name already exists");
                FXButton* replace = findButton(conflict, "Replace");
                assert(replace);
                replace->getTarget()->handle(replace, FXSEL(SEL_COMMAND, replace->getSelector()), NULL);
            });
            ActionTimer chooseConflictingImages([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Add background image");
                selectChooserFiles(chooser, batchImageOne, batchImageThree);
                app.addTimeout(&replaceImageConflict, 1, 150);
                chooser->handle(chooser, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            });
            app.addTimeout(&chooseConflictingImages, 1, 150);
            add->getTarget()->handle(add, FXSEL(SEL_COMMAND, add->getSelector()), NULL);
            assert(xf_existfile(globalImages + "/Photographs/Batch Three.png") &&
                   pngPixel(app, globalImages + "/Photographs/Batch One.png") == replacementImageBatchColor);
            FXString imageFolderImport = data + "/Batch Background Pack";
            assert(xf_mkpath((imageFolderImport + "/Oak").text(), 0755) == 0);
            assert(xf_mkpath((imageFolderImport + "/Pine").text(), 0755) == 0);
            assert(FXFile::copyFiles(imageSource, imageFolderImport + "/Oak/Scene.png", false));
            assert(FXFile::copyFiles(jpegSource, imageFolderImport + "/Pine/View.jpg", false));
            FXButton* addFolder = findButton(dialog, "Add folder...");
            assert(addFolder);
            FolderImportResponder imageFolderReport(app, "Imported: 2\nSkipped: 0");
            ActionTimer chooseImageFolder([&] {
                FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
                assert(chooser && chooser->getTitle() == "Import background-image folder");
                app.addTimeout(&imageFolderReport, 1, 1);
                chooseFolderInDialog(chooser, imageFolderImport);
            });
            app.addTimeout(&chooseImageFolder, 1, 150);
            addFolder->getTarget()->handle(addFolder, FXSEL(SEL_COMMAND, addFolder->getSelector()), NULL);
            assert(xf_existfile(globalImages + "/Batch Background Pack/Oak/Scene.png") &&
                   xf_existfile(globalImages + "/Batch Background Pack/Pine/View.jpg") &&
                   editor.getDraft().property("main", "background_image") ==
                       BackgroundEffect::textureReference("Batch Background Pack/Oak/Scene.png"));
            assert(imageFolderReport.sawReport);
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&cancelImage, 1, 150);
        editor.onEditProperty(NULL, 0, NULL);
        assert(editor.getDraft().property("main", "background_image").empty());
        assert(liveBackground() == liveBeforeImage);
        ActionTimer applyImage([&] {
            FXWindow* dialog = app.getModalWindow();
            FXListBox* placement = findListBoxWithItem(dialog, "Tile (original size)");
            FXIconList* gallery = static_cast<FXIconList*>(findClass(dialog, "ThemeGallery"));
            assert(placement && gallery);
            activateItem(gallery, "Photographs");
            pump(app);
            placement->setCurrentItem(2);
            activateItem(gallery, "Rose.png");
            dialog->handle(dialog, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        });
        app.addTimeout(&applyImage, 1, 150);
        editor.onEditProperty(NULL, 0, NULL);
        assert(editor.getApplied().property("main", "background_image") == imageReference);
        assert(editor.getApplied().property("main", "image_mode") == "tile");
        assert(liveBackground() == liveBeforeImage);
        editor.onUndo(NULL, 0, NULL);
        assert(editor.getDraft().property("main", "background_image").empty());
        editor.onRedo(NULL, 0, NULL);
        assert(editor.getDraft().property("main", "background_image") == imageReference);
        editor.hide();
        puts("PASS: image compositing, categorized PNG/JPEG gallery, preview, contrast and rollback");

        Theme imageTheme = editor.getDraft();
        imageTheme.name = "Image pack";
        assert(imported.saveEditedTheme(imageTheme, -1));
        assert(imageTheme.assetRoot[0] == '/');
        assert(BackgroundImage::path(imageReference, imageTheme.assetRoot) ==
               imageTheme.assetRoot + "/images/Photographs/Rose.png");
        assert(xf_mkpath((redSource + "/images/Photographs").text(), 0755) == 0);
        solidPng(app, redSource + "/images/Photographs/Rose.png", FXRGB(255, 0, 0));
        Theme localImage = imageTheme;
        localImage.assetRoot = redSource;
        assert(BackgroundImage::path(imageReference, localImage.assetRoot) ==
               redSource + "/images/Photographs/Rose.png");
        window.applyTheme(localImage);
        assert(liveBackground() == FXRGB(255, 0, 0));
        window.applyTheme(imageTheme);
        pump(app);
        assert(liveBackground() == rose);
        FXWindow* sidebar = findClass(&window, "SidebarTree");
        FXWindow* toolbar = findShownClass(&window, "ThemeToolBar");
        assert(sidebar && toolbar && showsPixelSoon(app, sidebar, rose) && showsPixelSoon(app, toolbar, rose));
        assert(preferences.getBackColor() == DialogColors::background);
        FXWindow* activeTab = NULL;
        FXWindow* inactiveTab = NULL;
        for (FXWindow* child = leftTabs->getFirst(); child; child = child->getNext())
        {
            if (FXString(child->getClassName()) != "TabFrame" || !child->shown()) continue;
            if (leftTabs->allowsBackgroundImage(child)) inactiveTab = child;
            else activeTab = child;
        }
        assert(activeTab && inactiveTab && !windowShowsPixel(activeTab, rose) && windowShowsPixel(inactiveTab, rose));
        leftTabs->setCurrentTab(leftTabs->getCurrentTab() == 0 ? 1 : 0);
        pump(app);
        assert(windowShowsPixel(activeTab, rose) && !windowShowsPixel(inactiveTab, rose));
        FXWindow* tree = window.getDirPanel()->getList();
        FXTabBook* sidebarTabs = dynamic_cast<FXTabBook*>(tree->getParent()->getParent());
        assert(sidebarTabs);
        sidebarTabs->setCurrent(1, true);
        sidebarTabs->layout();
        pump(app);
        assert(windowShowsPixel(tree, rose));
        {
            ThemeEditor treeEditor(&preferences, &window, preferences.Themes, 0, ThemeEditor::EDIT_CURRENT);
            treeEditor.draft = treeEditor.applied = treeEditor.saved = patterned;
            treeEditor.draft.setProperty("main", "background_image", imageReference);
            treeEditor.draft.setProperty("main", "image_mode", "tile");
            treeEditor.create();
            treeEditor.zoom->setCurrentItem(0);
            treeEditor.onPreview(NULL, 0, NULL);
            treeEditor.show(PLACEMENT_SCREEN);
            pump(app);
            assert(windowShowsPixel(findClass(&treeEditor, "ThemeMockup"), rose));
            treeEditor.hide();
        }
        FXint previousHeight = tree->getHeight();
        window.resize(window.getWidth() - 50, window.getHeight() - 60);
        pump(app);
        assert(tree->getHeight() != previousHeight && showsPixelSoon(app, tree, rose));
        window.applyTheme(patterned);
        pump(app);
        assert(liveBackground() == liveBeforeImage && showsPixelSoon(app, tree, rose, false));
        window.applyTheme(imageTheme);
        pump(app);
        assert(liveBackground() == rose && showsPixelSoon(app, tree, rose));
        {
            // One image spans the window: each pane shows the part under its own position
            FXString rampSource = data + "/image-ramp.png";
            FXColor* ramp = NULL;
            assert(FXMALLOC(&ramp, FXColor, 4096));
            for (FXint x = 0; x < 4096; ++x) ramp[x] = FXRGB(x & 255, x >> 8, 0);
            {
                FXPNGImage image(&app);
                image.setData(ramp, IMAGE_KEEP | IMAGE_OWNED, 4096, 1);
                FXFileStream output;
                assert(output.open(rampSource, FXStreamSave) && image.savePixels(output));
            }
            FXString rampReference = BackgroundEffect::textureReference("Photographs/Ramp.png");
            assert(BackgroundImage::importImage(&app, rampSource, rampReference, imageError));
            Theme rampTheme = imageTheme;
            rampTheme.setProperty("main", "background_image", rampReference);
            rampTheme.setProperty("main", "image_mode", "tile");
            window.applyTheme(rampTheme);
            pump(app);
            auto paneBackground = [&](IconList* list) -> FXColor
            {
                FXImage image(&app, NULL, IMAGE_KEEP, 1, 1);
                image.create();
                {
                    FXDCWindow dc(&image);
                    list->fillBackground(dc, 0, 0, 1, 1);
                }
                image.restore();
                return image.getData()[0];
            };
            FXint leftX, rightX, unused;
            IconList* leftList = window.getLeftPanel()->getList();
            IconList* rightList = window.getRightPanel()->getList();
            FileList* leftFiles = dynamic_cast<FileList*>(leftList);
            assert(leftFiles);
            assert(leftList->getHeaderSize(-1) == 0);
            assert(leftList->getHeaderSize(leftList->getNumHeaders()) == 0);
            assert(leftList->getHeaderId(-1) == 0);
            leftList->setHeaderSize(-1, 200);
            leftList->setHeaderSize(leftList->getNumHeaders(), 200);
            assert(leftFiles->getHeaderSize(static_cast<FXuint>(-1)) == 0);
            leftFiles->setHeaderSize(static_cast<FXuint>(-1), 200);
            leftList->translateCoordinatesTo(leftX, unused, &window, 0, 0);
            rightList->translateCoordinatesTo(rightX, unused, &window, 0, 0);
            assert(leftX != rightX);
            assert(paneBackground(leftList) == FXRGB(leftX & 255, leftX >> 8, 0));
            assert(paneBackground(rightList) == FXRGB(rightX & 255, rightX >> 8, 0));
            {
                // Scrolling must repaint the window-fixed image rather than blit it along with the items
                FXString gridSource = data + "/image-grid.png";
                FXColor* grid = NULL;
                assert(FXMALLOC(&grid, FXColor, 256 * 256));
                for (FXint i = 0; i < 256 * 256; ++i) grid[i] = FXRGB(i & 255, i >> 8, 128);
                {
                    FXPNGImage image(&app);
                    image.setData(grid, IMAGE_KEEP | IMAGE_OWNED, 256, 256);
                    FXFileStream output;
                    assert(output.open(gridSource, FXStreamSave) && image.savePixels(output));
                }
                FXString gridReference = BackgroundEffect::textureReference("Photographs/Grid.png");
                assert(BackgroundImage::importImage(&app, gridSource, gridReference, imageError));
                Theme gridTheme = rampTheme;
                gridTheme.setProperty("main", "background_image", gridReference);
                gridTheme.effect.clear();
                FXint oldWidth = window.getWidth(), oldHeight = window.getHeight();
                FXuint oldStyle = leftList->getListStyle();
                FXint oldColumn = leftList->getHeaderSize(0);
                leftList->setListStyle(oldStyle & ~(ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS));
                leftList->setHeaderSize(0, 3000);
                window.resize(oldWidth, 360);
                window.applyTheme(gridTheme);
                pump(app);
                auto scrollMatchesRepaint = [&](FXScrollArea* area, FXint x, FXint y)
                {
                    area->setPosition(x, y);
                    pump(app);
                    std::vector<unsigned long> scrolled = windowPixels(area);
                    area->update();
                    pump(app);
                    return !scrolled.empty() && scrolled == windowPixels(area);
                };
                FXScrollArea* treeArea = dynamic_cast<FXScrollArea*>(tree);
                assert(treeArea && treeArea->getContentHeight() > treeArea->getViewportHeight());
                assert(leftList->getContentWidth() > leftList->getViewportWidth());
                assert(scrollMatchesRepaint(leftList, -37, 0));
                assert(scrollMatchesRepaint(leftList, -11, 0));
                assert(scrollMatchesRepaint(treeArea, 0, -29));
                assert(scrollMatchesRepaint(treeArea, 0, -7));
                leftList->setHeaderSize(0, oldColumn);
                leftList->setListStyle(oldStyle);
                leftList->setPosition(0, 0);
                treeArea->setPosition(0, 0);
                window.resize(oldWidth, oldHeight);
                pump(app);
                puts("PASS: scrolled file lists and trees repaint the fixed background image");

                FXColor leftPixel, rightPixel, treePixel, sidebarPixel, toolbarPixel;
                gridTheme.setProperty("main", "image_mode", "fill");
                gridTheme.setProperty("main", "image_scope", "files");
                window.applyTheme(gridTheme);
                pump(app);
                assert(sampleBackground(leftList, leftPixel) && sampleBackground(rightList, rightPixel));
                assert(leftPixel != rightPixel);
                assert(!sampleBackground(tree, treePixel) && !sampleBackground(sidebar, sidebarPixel) &&
                       !sampleBackground(toolbar, toolbarPixel));

                gridTheme.setProperty("main", "image_scope", "panels");
                window.applyTheme(gridTheme);
                pump(app);
                assert(sampleBackground(leftList, leftPixel) && sampleBackground(rightList, rightPixel));
                assert(sampleBackground(tree, treePixel) && sampleBackground(sidebar, sidebarPixel));
                assert(!sampleBackground(toolbar, toolbarPixel));

                gridTheme.setProperty("main", "image_scope", "");
                window.applyTheme(gridTheme);
                pump(app);
                assert(sampleBackground(toolbar, toolbarPixel));
                puts("PASS: background image scopes cover the selected panels with one shared image");
            }
            rampTheme.setProperty("main", "background_image", imageReference);
            rampTheme.setProperty("main", "image_opacity", "50");
            window.applyTheme(rampTheme);
            pump(app);
            auto half = [](FXuint base, FXuint image) { return (image * 128 + base * 127 + 127) / 255; };
            assert(liveBackground() == FXRGB(half(FXREDVAL(liveBeforeImage), FXREDVAL(rose)),
                                             half(FXGREENVAL(liveBeforeImage), FXGREENVAL(rose)),
                                             half(FXBLUEVAL(liveBeforeImage), FXBLUEVAL(rose))));
            window.applyTheme(imageTheme);
            pump(app);
            assert(liveBackground() == rose);
        }

        PreferencesBox reloadedImages(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                      app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        FXbool foundImages = false;
        for (const Theme& theme : reloadedImages.Themes)
            if (theme.name == imageTheme.name)
            {
                Theme loaded;
                assert(theme.deferred && reloadedImages.resolveTheme(theme, loaded));
                foundImages = loaded.assetRoot == imageTheme.assetRoot &&
                              loaded.property("main", "background_image") == imageReference &&
                              loaded.property("main", "image_mode") == "tile";
            }
        assert(foundImages);
        ThemeExportResponder chooseImageExport(app, exportParent, {"Image pack"});
        app.addTimeout(&chooseImageExport, 1, 150);
        imported.onCmdThemeExport(NULL, 0, NULL);
        FXString imageExport = exportParent + "/Image pack";
        assert(xf_existfile(imageExport + "/images/Photographs/Rose.png"));
        copyThemeWithName(imageExport + "/theme.swordfish-theme", imageExport + "/import.swordfish-theme",
                          "Imported image pack");
        assert(imported.importThemeFile(imageExport + "/import.swordfish-theme"));
        imported.onCmdAccept(NULL, FXSEL(SEL_COMMAND, PreferencesBox::ID_APPLY), NULL);
        Theme importedImage = Theme::current(&app);
        assert(importedImage.assetRoot == data + "/themes/colors/Imported image pack");
        assert(BackgroundImage::path(imageReference, importedImage.assetRoot) ==
               importedImage.assetRoot + "/images/Photographs/Rose.png");
        assert(liveBackground() == rose);
        FXString movedImageFolder = portable + "/themes/colors/Imported image pack";
        assert(xf_mkpath((movedImageFolder + "/images/Photographs").text(), 0755) == 0);
        assert(FXFile::copyFiles(importedImage.assetRoot + "/theme.swordfish-theme",
                                 movedImageFolder + "/theme.swordfish-theme", false));
        assert(FXFile::copyFiles(importedImage.assetRoot + "/images/Photographs/Rose.png",
                                 movedImageFolder + "/images/Photographs/Rose.png", false));
        const char* oldPortable = getenv("SWORDFISH_PORTABLE_DATA");
        FXbool hadPortable = oldPortable != NULL;
        FXString oldPortableValue = oldPortable ? oldPortable : "";
        assert(setenv("SWORDFISH_PORTABLE_DATA", portable.text(), 1) == 0);
        Theme relocatedImage = Theme::current(&app);
        assert(relocatedImage.assetRoot == movedImageFolder);
        assert(BackgroundImage::path(imageReference, relocatedImage.assetRoot) ==
               movedImageFolder + "/images/Photographs/Rose.png");
        if (hadPortable) assert(setenv("SWORDFISH_PORTABLE_DATA", oldPortableValue.text(), 1) == 0);
        else assert(unsetenv("SWORDFISH_PORTABLE_DATA") == 0);
        puts("PASS: live list, sidebar, tree, tabs and toolbar images; resize, persistence and sharing");

        Theme removalTheme = imageTheme;
        removalTheme.effect = "fill=pattern colors=#122334,#778899 pattern_image=Fabric/Gingham-Check"
                              " texture=Wood/Oak-Veneer-01 strength=100 rows=off";
        editor.draft = editor.applied = editor.saved = removalTheme;
        editor.selectElement("main");
        editor.refreshProperties();
        selectProperty("background_image");
        editor.refreshPreview();
        editor.show(PLACEMENT_SCREEN);
        pump(app);
        assert(windowShowsPixel(findClass(&editor, "ThemeMockup"), rose));
        FXbool acceptImageRemoval = false;
        ActionTimer removeImage([&] {
            FXWindow* dialog = app.getModalWindow();
            FXIconList* gallery = static_cast<FXIconList*>(findClass(dialog, "ThemeGallery"));
            FXButton* up = findButton(dialog, "Up");
            FXSpinner* opacity = dynamic_cast<FXSpinner*>(findClass(dialog, "FXSpinner"));
            assert(gallery && up && opacity);
            opacity->setValue(40);
            opacity->getTarget()->handle(opacity, FXSEL(SEL_COMMAND, opacity->getSelector()), NULL);
            up->getTarget()->handle(up, FXSEL(SEL_COMMAND, up->getSelector()), NULL);
            clickItem(app, gallery, "No image");
            assert(editor.getDraft().property("main", "background_image").empty());
            assert(editor.getDraft().property("main", "image_mode").empty());
            assert(editor.getDraft().property("main", "image_opacity").empty());
            assert(editor.getDraft().property("main", "image_scope").empty());
            dialog->hide();
            pump(app);
            assert(!windowShowsPixel(findClass(&editor, "ThemeMockup"), rose));
            assert(liveBackground() == rose);
            dialog->show();
            dialog->handle(dialog, FXSEL(SEL_COMMAND, acceptImageRemoval ? DialogBox::ID_ACCEPT :
                                                                          DialogBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&removeImage, 1, 150);
        editor.onEditProperty(NULL, 0, NULL);
        assert(editor.getDraft().property("main", "background_image") == imageReference);
        acceptImageRemoval = true;
        app.addTimeout(&removeImage, 1, 150);
        editor.onEditProperty(NULL, 0, NULL);
        assert(editor.getApplied().property("main", "background_image").empty());
        editor.onUndo(NULL, 0, NULL);
        assert(editor.getDraft().property("main", "background_image") == imageReference);
        editor.onRedo(NULL, 0, NULL);
        assert(editor.getDraft().property("main", "background_image").empty());

        editor.selectElement("list");
        editor.refreshProperties();
        selectProperty("effect");
        FXbool acceptEffectRemoval = false;
        ActionTimer removeEffects([&] {
            FXWindow* dialog = app.getModalWindow();
            FXTabBook* tabs = static_cast<FXTabBook*>(findClass(dialog, "FXTabBook"));
            assert(tabs);
            tabs->setCurrent(1, true);
            tabs->layout();
            pump(app);
            FXWindow* patternPage = tabs->childAtIndex(3);
            FXIconList* patterns = static_cast<FXIconList*>(findClass(patternPage, "ThemeGallery"));
            FXButton* patternUp = findButton(patternPage, "Up");
            assert(patterns && patternUp);
            patternUp->getTarget()->handle(patternUp, FXSEL(SEL_COMMAND, patternUp->getSelector()), NULL);
            clickItem(app, patterns, "No pattern");
            BackgroundEffect effect = BackgroundEffect::parse(editor.getDraft().effect);
            assert(effect.patternImage.empty() && effect.pattern == 0 && effect.fill == "solid");
            assert(effect.texture == "Wood/Oak-Veneer-01");
            FXListBox* fill = findListBoxWithItem(dialog, "Gradient");
            assert(fill);
            fill->setCurrentItem(2);
            fill->getTarget()->handle(fill, FXSEL(SEL_COMMAND, fill->getSelector()), NULL);
            effect = BackgroundEffect::parse(editor.getDraft().effect);
            assert(effect.fill == "pattern" && effect.pattern > 0);
            assert(patterns->getItemText(patterns->getCurrentItem()) == "Horizontal stripes");
            clickItem(app, patterns, "No pattern");
            fill->setCurrentItem(1);
            fill->getTarget()->handle(fill, FXSEL(SEL_COMMAND, fill->getSelector()), NULL);
            clickItem(app, patterns, "No pattern");
            effect = BackgroundEffect::parse(editor.getDraft().effect);
            assert(effect.fill == "gradient" && effect.texture == "Wood/Oak-Veneer-01");
            clickItem(app, patterns, "Horizontal stripes");
            effect = BackgroundEffect::parse(editor.getDraft().effect);
            assert(effect.fill == "pattern" && effect.pattern > 0);
            patterns->setCurrentItem(patterns->findItem("No pattern"));
            pressKey(patterns, KEY_Return);
            assert(BackgroundEffect::parse(editor.getDraft().effect).fill == "solid");
            clickItem(app, patterns, "Horizontal stripes");
            tabs->setCurrent(2, true);
            tabs->layout();
            pump(app);
            FXWindow* texturePage = tabs->childAtIndex(5);
            FXIconList* textures = static_cast<FXIconList*>(findClass(texturePage, "ThemeGallery"));
            FXButton* textureUp = findButton(texturePage, "Up");
            assert(textures && textureUp);
            textureUp->getTarget()->handle(textureUp, FXSEL(SEL_COMMAND, textureUp->getSelector()), NULL);
            clickItem(app, textures, "No texture");
            effect = BackgroundEffect::parse(editor.getDraft().effect);
            assert(effect.texture.empty() && effect.fill == "pattern" && effect.pattern > 0);

            tabs->setCurrent(1, true);
            tabs->layout();
            pump(app);
            clickItem(app, patterns, "No pattern");
            effect = BackgroundEffect::parse(editor.getDraft().effect);
            assert(effect.patternImage.empty() && effect.pattern == 0 && effect.fill != "pattern");
            dialog->handle(dialog, FXSEL(SEL_COMMAND, acceptEffectRemoval ? DialogBox::ID_ACCEPT :
                                                                           DialogBox::ID_CANCEL), NULL);
        });
        app.addTimeout(&removeEffects, 1, 150);
        editor.onEditProperty(NULL, 0, NULL);
        assert(editor.getDraft().effect == removalTheme.effect);
        acceptEffectRemoval = true;
        app.addTimeout(&removeEffects, 1, 150);
        editor.onEditProperty(NULL, 0, NULL);
        BackgroundEffect removed = BackgroundEffect::parse(editor.getApplied().effect);
        assert(removed.texture.empty() && removed.patternImage.empty() && removed.fill != "pattern");
        Theme persistedRemoval = editor.getApplied();
        persistedRemoval.name = "No graphics regression";
        assert(imported.saveEditedTheme(persistedRemoval, -1));
        PreferencesBox reloadedRemoval(&window, app.getBackColor(), app.getForeColor(), app.getBackColor(),
                                       app.getSelbackColor(), FXRGB(255, 0, 0), app.getBaseColor());
        FXbool foundRemoval = false;
        for (const Theme& theme : reloadedRemoval.Themes)
            if (theme.name == persistedRemoval.name)
            {
                Theme loaded;
                assert(reloadedRemoval.resolveTheme(theme, loaded));
                BackgroundEffect effect = BackgroundEffect::parse(loaded.effect);
                foundRemoval = loaded.property("main", "background_image").empty() &&
                               effect.texture.empty() && effect.patternImage.empty() && effect.fill != "pattern";
                window.applyTheme(loaded);
                assert(liveBackground() == FXRGB(0x12, 0x23, 0x34));
            }
        assert(foundRemoval);
        puts("PASS: removing image, texture and pattern through gallery clicks");

        Theme cleanupTheme = imageTheme;
        cleanupTheme.name = "Graphic cleanup regression";
        cleanupTheme.effect = patterned.effect + " texture=" + categoryReference;
        cleanupTheme.properties["gradient.Pattern preset"] = patterned.properties["gradient.Pattern preset"];
        assert(imported.saveEditedTheme(cleanupTheme, -1));
        FXString cleanupRoot = cleanupTheme.assetRoot;
        FXint cleanupIndex = imported.themesList->getCurrentItem();
        assert(cleanupIndex >= imported.getNumDefaultThemes());
        FXString oldImage = cleanupRoot + "/images/Photographs/Rose.png";
        FXString presetPattern = cleanupRoot + "/patterns/Geometric/Other.png";
        FXString activePattern = cleanupRoot + "/patterns/Geometric/Checker Board.png";
        FXString activeTexture = cleanupRoot + "/textures/Natural Stone/River 1.png";
        assert(xf_existfile(oldImage) && xf_existfile(presetPattern) &&
               xf_existfile(activePattern) && xf_existfile(activeTexture));
        assert(xf_mkpath((cleanupRoot + "/images/Old category").text(), 0755) == 0);
        solidPng(app, cleanupRoot + "/images/Old category/Unused.PNG", FXRGB(1, 2, 3));
        assert(FXFile::copyFiles(jpegSource, cleanupRoot + "/images/Old category/Unused.jpg", false));
        solidPng(app, cleanupRoot + "/patterns/Geometric/Unused.png", FXRGB(4, 5, 6));
        solidPng(app, cleanupRoot + "/textures/Natural Stone/Unused.png", FXRGB(7, 8, 9));
        FXString outsideGraphic = outsideFolder + "/keep.png";
        solidPng(app, outsideGraphic, FXRGB(11, 12, 13));
        assert(symlink(outsideFolder.text(), (cleanupRoot + "/images/linked").text()) == 0);
        assert(symlink(outsideGraphic.text(), (cleanupRoot + "/images/linked.png").text()) == 0);
        {
            std::ofstream notes((cleanupRoot + "/images/notes.txt").text());
            notes << "not a graphic copy";
            assert(notes.good());
        }
        cleanupTheme.setProperty("main", "background_image",
                                 BackgroundEffect::textureReference("Photographs/Batch One.png"));
        assert(imported.saveEditedTheme(cleanupTheme, cleanupIndex));
        assert(!xf_existfile(oldImage) && !xf_existfile(cleanupRoot + "/images/Old category/Unused.PNG"));
        assert(!xf_existfile(cleanupRoot + "/images/Old category/Unused.jpg"));
        assert(!xf_existfile(cleanupRoot + "/patterns/Geometric/Unused.png"));
        assert(!xf_existfile(cleanupRoot + "/textures/Natural Stone/Unused.png"));
        assert(xf_existfile(cleanupRoot + "/images/Photographs/Batch One.png"));
        assert(xf_existfile(presetPattern) && xf_existfile(activePattern) && xf_existfile(activeTexture));
        assert(xf_existfile(cleanupRoot + "/images/notes.txt") && xf_existfile(outsideGraphic));
        assert(xf_islink(cleanupRoot + "/images/linked") && xf_islink(cleanupRoot + "/images/linked.png"));
        assert(xf_existfile(globalImages + "/Photographs/Rose.png") &&
               xf_existfile(imageTheme.assetRoot + "/images/Photographs/Rose.png"));

        cleanupTheme.setProperty("main", "background_image", "");
        cleanupTheme.setProperty("main", "image_mode", "");
        cleanupTheme.setProperty("main", "image_opacity", "");
        assert(imported.saveEditedTheme(cleanupTheme, cleanupIndex));
        assert(!xf_existfile(cleanupRoot + "/images/Photographs/Batch One.png"));
        assert(xf_existfile(presetPattern) && xf_existfile(activePattern) && xf_existfile(activeTexture));

        FXString localOnly = cleanupRoot + "/images/Photographs/Local only.png";
        solidPng(app, localOnly, FXRGB(41, 42, 43));
        FXString localReference = BackgroundEffect::textureReference("Photographs/Local only.png");
        assert(xf_mkpath((cleanupRoot + "/textures/Mixed").text(), 0755) == 0);
        FXString localTexture = cleanupRoot + "/textures/Mixed/Tile.png";
        FXString uppercaseTexture = cleanupRoot + "/textures/Mixed/Tile.PnG";
        solidPng(app, localTexture, FXRGB(44, 45, 46));
        cleanupTheme.setProperty("main", "background_image", localReference);
        cleanupTheme.effect = "fill=solid colors=#808080 texture=Mixed/Tile strength=100";
        assert(imported.saveEditedTheme(cleanupTheme, cleanupIndex));
        assert(rename(localTexture.text(), uppercaseTexture.text()) == 0);
        {
            ThemeEditor undoEditor(&imported, &window, imported.Themes, cleanupIndex, ThemeEditor::EDIT_CURRENT);
            assert(undoEditor.isReady() && undoEditor.replaceIndex == cleanupIndex);
            undoEditor.create();
            undoEditor.draft.setProperty("main", "background_image", "");
            undoEditor.draft.effect.clear();
            ActionTimer overwrite([&] {
                FXWindow* dialog = app.getModalWindow();
                FXButton* button = dialog ? findButton(dialog, "Overwrite") : NULL;
                assert(button);
                button->getTarget()->handle(button, FXSEL(SEL_COMMAND, button->getSelector()), NULL);
            });
            app.addTimeout(&overwrite, 1, 150);
            assert(undoEditor.saveTheme(false));
            assert(xf_existfile(localOnly) && xf_existfile(uppercaseTexture));
            undoEditor.onUndo(NULL, 0, NULL);
            assert(undoEditor.getDraft().property("main", "background_image") == localReference &&
                   BackgroundImage::path(localReference, undoEditor.getDraft().assetRoot) == localOnly);
            assert(BackgroundEffect::texturePath("Mixed/Tile", undoEditor.getDraft().assetRoot) == uppercaseTexture);
            undoEditor.onRedo(NULL, 0, NULL);
            assert(undoEditor.getDraft().property("main", "background_image").empty());
        }
        assert(!xf_existfile(localOnly) && !xf_existfile(uppercaseTexture));
        {
            ThemeEditor historyEditor(&imported, &window, imported.Themes, cleanupIndex, ThemeEditor::EDIT_CURRENT);
            assert(historyEditor.isReady());
            historyEditor.create();
            const FXString start = historyEditor.getDraft().property("list", "foreground");
            ActionTimer overwrite([&] {
                FXWindow* dialog = app.getModalWindow();
                FXButton* button = dialog ? findButton(dialog, "Overwrite") : NULL;
                assert(button);
                button->getTarget()->handle(button, FXSEL(SEL_COMMAND, button->getSelector()), NULL);
            });
            const char* steps[] = {"#110000", "#002200", "#000033"};
            for (const char* colour : steps)
            {
                historyEditor.draft.setProperty("list", "foreground", colour);
                historyEditor.onApply(NULL, 0, NULL);
                app.addTimeout(&overwrite, 1, 150);
                assert(historyEditor.saveTheme(false));
            }
            for (int i = 2; i >= 0; i--)
            {
                historyEditor.onUndo(NULL, 0, NULL);
                assert(historyEditor.getDraft().property("list", "foreground") == (i ? steps[i - 1] : start));
            }
            for (const char* colour : steps)
            {
                historyEditor.onRedo(NULL, 0, NULL);
                assert(historyEditor.getDraft().property("list", "foreground") == colour);
            }
            historyEditor.onUndo(NULL, 0, NULL);
            historyEditor.onUndo(NULL, 0, NULL);
            app.addTimeout(&overwrite, 1, 150);
            assert(historyEditor.saveTheme(false));
            assert(imported.Themes[0].property("list", "foreground") == steps[0]);
        }
        puts("PASS: multi-level undo and redo across repeated saves");

        cleanupTheme.setProperty("main", "background_image", "");
        cleanupTheme.effect.clear();
        FXString sharedFolderImage = cleanupRoot + "/images/Photographs/other-theme.png";
        solidPng(app, sharedFolderImage, FXRGB(21, 22, 23));
        assert(FXFile::copyFiles(cleanupRoot + "/theme.swordfish-theme",
                                 cleanupRoot + "/other.swordfish-theme", false));
        ActionTimer cleanupWarning([&] {
            MessageBox* message = dynamic_cast<MessageBox*>(app.getModalWindow());
            assert(message && message->getText().contains("Another theme file shares") &&
                   message->getText().contains("other.swordfish-theme"));
            message->handle(message, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        });
        app.addTimeout(&cleanupWarning, 1, 150);
        assert(imported.saveEditedTheme(cleanupTheme, cleanupIndex));
        assert(xf_existfile(sharedFolderImage));
        puts("PASS: saved themes remove unused graphic copies and preserve references and shared files");

        FXString savedImage = imageTheme.assetRoot + "/images/Photographs/Rose.png";
        assert(unlink(savedImage.text()) == 0);
        assert(symlink(outsideFile.text(), savedImage.text()) == 0);
        auto modifiedTheme = [&](const FXString& name) {
            vector_Theme themes = imported.Themes;
            FXbool found = false;
            for (Theme& theme : themes)
            {
                if (theme.name != name) continue;
                if (theme.deferred)
                {
                    Theme resolved;
                    assert(imported.resolveTheme(theme, resolved));
                    theme = resolved;
                }
                theme.tip += " modified";
                found = true;
                break;
            }
            assert(found);
            return themes;
        };
        assert(!imported.saveCustomThemes(modifiedTheme(imageTheme.name)));
        assert(xf_existfile(outsideFile));
        assert(unlink(savedImage.text()) == 0);
        assert(FXFile::copyFiles(globalImages + "/Photographs/Rose.png", savedImage, false));

        assert(unlink((copied + "/textures/shared.png").text()) == 0);
        assert(symlink(outsideFile.text(), (copied + "/textures/shared.png").text()) == 0);
        assert(!imported.saveCustomThemes(modifiedTheme("Copied pack")));
        assert(xf_existfile(outsideFile));
        puts("PASS: theme-local absolute texture paths, collision isolation, copied folders and portable relocation");
    }
};

static void themePropertyRoundTrip(FXApp& app)
{
    Theme theme = Theme::current(&app);
    theme.name = "C-08 long palette";
    theme.setProperty("palette", "large-regression", FXString('A', 3000));
    theme.writeActive(app.reg());
    assert(app.reg().write());

    FXRegistry disk(app.getAppName(), app.getVendorName());
    assert(disk.read());
    FXString details;
    for (FXint i = 0; i < 128; ++i)
    {
        FXString key = FXStringFormat("theme_details_%03d", i);
        FXString chunk = disk.readStringEntry("SETTINGS", key.text(), "");
        if (chunk.empty()) break;
        details += chunk;
    }
    if (details.empty()) details = disk.readStringEntry("SETTINGS", "theme_details", "");
    assert(details == theme.encodeProperties());
    FXString decodeError;
    Theme reloaded;
    assert(reloaded.decodeProperties(details, decodeError));
    assert(reloaded.property("palette", "large-regression") == FXString('A', 3000));
    puts("PASS: C-08 active theme properties survive a registry round trip");
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, NULL, _IOLBF, 0);
    assert(argc == 3);
    FXString prefix = argv[1], fixture = argv[2];
    FXApp app("SwordfishThemeRegression", "SwordfishThemeRegression");
    app.init(argc, argv);
    app.setBaseColor(FXRGB(15, 46, 54));
    app.setBorderColor(FXRGB(7, 21, 25));
    app.setBackColor(FXRGB(12, 37, 44));
    app.setForeColor(FXRGB(226, 244, 246));
    app.setSelbackColor(FXRGB(191, 67, 42));
    app.setSelforeColor(FXRGB(255, 255, 255));
    if (FXString(getenv("SWORDFISH_TEST_DIALOG_HOST_THEME")) == "light")
    {
        app.setBaseColor(FXRGB(235, 235, 235));
        app.setBorderColor(FXRGB(130, 130, 130));
        app.setBackColor(FXRGB(255, 255, 255));
        app.setForeColor(FXRGB(30, 30, 30));
        app.setSelbackColor(FXRGB(30, 100, 210));
        app.reg().writeColorEntry("SETTINGS", "listbackcolor", FXRGB(255, 255, 255));
        app.reg().writeColorEntry("SETTINGS", "listforecolor", FXRGB(30, 30, 30));
        app.reg().writeStringEntry("SETTINGS", "list_background_effect", "fill=solid colors=#FFFFFF");
    }
    homedir = FXSystem::getHomeDirectory();
    xdgconfighome = homedir + "/config";
    xdgdatahome = homedir + "/data";
    execpath = prefix + "/bin/swordfish";
    {
        const char* previous = getenv("SWORDFISH_PORTABLE_DATA");
        FXbool hadPortable = previous != NULL;
        FXString previousValue = previous ? previous : "";
        FXString source = fixture + "/old portable/portable-data";
        FXString destination = fixture + "/new portable/portable-data";
        assert(xf_mkpath((source + "/icons/Custom theme").text(), 0755) == 0);
        assert(xf_mkpath((source + "/themes/Manual theme").text(), 0755) == 0);
        assert(xf_mkpath((destination + "/icons/Custom theme").text(), 0755) == 0);
        assert(xf_mkpath((destination + "/themes/Manual theme").text(), 0755) == 0);
        assert(xf_mkpath((destination + "/icons/AppImage theme").text(), 0755) == 0);
        FXString defaultpath = xf_realpath(prefix + "/share/swordfish/icons/default-theme");
        FXString sourceIcon = source + "/icons/Custom theme/bookmark.png";
        FXString destinationIcon = destination + "/icons/Custom theme/bookmark.png";
        assert(FXFile::copyFiles(defaultpath + "/minibookmark.png", sourceIcon, false));
        assert(FXFile::copyFiles(defaultpath + "/minibookmark.png", destinationIcon, false));
        FXSettings icons;
        assert(setenv("SWORDFISH_PORTABLE_DATA", source.text(), 1) == 0);
        FXString iconReference = xf_portablepathreference(sourceIcon);
        assert(iconReference == "@portable/icons/Custom theme/bookmark.png");
        assert(xf_portablepathreference(source) == "@portable/");
        setIconThemePath(icons, source + "/icons/Custom theme");
        assert(FXString(icons.readStringEntry("SETTINGS", "iconpath", "")) == "portable:icons/Custom theme");
        assert(setenv("SWORDFISH_PORTABLE_DATA", destination.text(), 1) == 0);
        assert(getIconThemePath(icons, defaultpath) == destination + "/icons/Custom theme");
        assert(xf_resolveportablepath(iconReference) == destinationIcon);
        assert(xf_resolveportablepath(sourceIcon) == sourceIcon);
        assert(xf_portablepathreference(sourceIcon) == sourceIcon);
        assert(xf_resolveportablepath(sourceIcon, true) == destinationIcon);
        assert(xf_portablepathreference(sourceIcon, true) == iconReference);
        assert(xf_resolveportablepath("@portable/") == destination);
        FXString externalBookmark = "External;" + source + "/themes/Manual theme;";
        assert(BookmarksList::portableBookmarkData(externalBookmark) == externalBookmark);
        {
            IconDict dictionary(&app, defaultpath);
            assert(dictionary.insert(iconReference.text()));
            assert(dictionary.insert(sourceIcon.text()));
        }
        FXString association = "open;Example;" + sourceIcon + ":minibookmark.png;" + sourceIcon + ";;text/example";
        app.reg().writeStringEntry("FILETYPES", "portable-icon-test", association.text());
        {
            FileDict associations(&app);
            FXString expectedAssociation = "open;Example;" + iconReference + ":minibookmark.png;" +
                                           iconReference + ";;text/example";
            assert(FXString(app.reg().readStringEntry("FILETYPES", "portable-icon-test", "")) == expectedAssociation);
            FileAssoc* binding = associations.associate("portable-icon-test");
            assert(binding && binding->bigicon && binding->miniicon);
            assert(FileDict::associationIconPaths(iconReference + ":minibookmark.png", false) ==
                   destinationIcon + ":minibookmark.png");
        }
        app.reg().deleteEntry("FILETYPES", "portable-icon-test");
        {
            // Saved commands for retired Swordfish helpers fall back to the desktop default
            FXSettings saved;
            saved.writeStringEntry("FILETYPES", "deb", "xfp,xfp,xfp;DEB Package;deb_32x32.png;deb_16x16.png;;");
            saved.writeStringEntry("FILETYPES", "png", "<imgviewer>,/usr/bin/swfi -r,gimp;PNG;a.png;b.png;;");
            saved.writeStringEntry("FILETYPES", "txt", "<txteditor>,<txtviewer>,swfw;Text;a.png;b.png;;");
            saved.writeStringEntry("FILETYPES", "old-write", "xfw,xfw,xfw;Old Write;a.png;b.png;;");
            saved.writeStringEntry("USER_ASSOCIATIONS", "zip", "swfa,,xarchiver");
            saved.writeStringEntry("USER_ASSOCIATIONS", "rpm", "xfp,swfp,");
            saved.writeStringEntry("USER_ASSOCIATIONS", "txt", "xfw,,");
            saved.writeStringEntry("EDIT_ASSOCIATIONS", "jpg", "\"swfi\" --edit");
            saved.writeStringEntry("EDIT_ASSOCIATIONS", "c", "swfw");
            saved.writeStringEntry("EDIT_ASSOCIATIONS", "old-write", "\"/usr/bin/xfw\" --edit");
            saved.writeStringEntry("EDIT_ASSOCIATIONS", "portable", "\"/old bundle/run-swfw\" --edit");
            saved.writeStringEntry("EDIT_ASSOCIATIONS", "custom", "my-swfw --edit");
            saved.writeStringEntry("PROGS", "imgviewer", "swfi");
            saved.writeStringEntry("PROGS", "archiver", "xfa");
            saved.writeStringEntry("PROGS", "txteditor", "swfw");
            FileDict::migrateRetiredHelpers(saved);
            assert(FXString(saved.readStringEntry("FILETYPES", "deb", "")) ==
                   "swordfish-open,swordfish-open,swordfish-open;DEB Package;deb_32x32.png;deb_16x16.png;;");
            assert(FXString(saved.readStringEntry("FILETYPES", "png", "")) ==
                   "<imgviewer>,swordfish-open,gimp;PNG;a.png;b.png;;");
            assert(FXString(saved.readStringEntry("FILETYPES", "txt", "")) ==
                   "<txteditor>,<txtviewer>,swordfish-open;Text;a.png;b.png;;");
            assert(FXString(saved.readStringEntry("FILETYPES", "old-write", "")) ==
                   "swordfish-open,swordfish-open,swordfish-open;Old Write;a.png;b.png;;");
            assert(FXString(saved.readStringEntry("USER_ASSOCIATIONS", "zip", "")) == ",,xarchiver");
            assert(!saved.existingEntry("USER_ASSOCIATIONS", "rpm"));
            assert(!saved.existingEntry("USER_ASSOCIATIONS", "txt"));
            assert(!saved.existingEntry("EDIT_ASSOCIATIONS", "jpg"));
            assert(!saved.existingEntry("EDIT_ASSOCIATIONS", "c"));
            assert(!saved.existingEntry("EDIT_ASSOCIATIONS", "old-write"));
            assert(!saved.existingEntry("EDIT_ASSOCIATIONS", "portable"));
            assert(FXString(saved.readStringEntry("EDIT_ASSOCIATIONS", "custom", "")) == "my-swfw --edit");
            assert(FXString(saved.readStringEntry("PROGS", "imgviewer", "")) == "swordfish-open");
            assert(FXString(saved.readStringEntry("PROGS", "archiver", "")) == "swordfish-open");
            assert(FXString(saved.readStringEntry("PROGS", "txteditor", "")) == "swordfish-open");
        }
        assert(xf_resolveportablepath("@portable/../../outside") == "@portable/../../outside");
        { std::ofstream outside((fixture + "/outside.png").text()); outside << "outside"; }
        assert(symlink((fixture + "/outside.png").text(), (destination + "/icons/escape.png").text()) == 0);
        assert(xf_resolveportablepath("@portable/icons/escape.png") == "@portable/icons/escape.png");
        assert(xf_portablepathreference(fixture + "/host.png") == fixture + "/host.png");
        FXString escaped = destination + "/icons/../../outside/missing.png";
        assert(xf_portablepathreference(escaped) == escaped);

        icons.writeStringEntry("SETTINGS", "iconpath", (source + "/themes/Manual theme").text());
        assert(getIconThemePath(icons, defaultpath) == destination + "/themes/Manual theme");
        icons.writeStringEntry("SETTINGS", "iconpath", (fixture + "/old.AppImage.data/icons/AppImage theme").text());
        assert(getIconThemePath(icons, defaultpath) == destination + "/icons/AppImage theme");
        icons.writeStringEntry("SETTINGS", "iconpath", (fixture + "/old/usr/share/swordfish/icons/default-theme").text());
        assert(getIconThemePath(icons, defaultpath) == defaultpath);
        setIconThemePath(icons, defaultpath);
        assert(FXString(icons.readStringEntry("SETTINGS", "iconpath", "")) == "bundle:icons/default-theme");

        icons.writeStringEntry("SETTINGS", "iconpath", "portable:icons/../../outside");
        assert(getIconThemePath(icons, defaultpath) == "portable:icons/../../outside");
        assert(symlink(fixture.text(), (destination + "/icons/outside").text()) == 0);
        FXString escapedMissing = "@portable/icons/outside/missing.png";
        assert(xf_resolveportablepath(escapedMissing) == escapedMissing);
        FXString absoluteMissing = destination + "/icons/outside/missing.png";
        assert(xf_portablepathreference(absoluteMissing) == absoluteMissing);
        assert(xf_resolveportablepath("@portable/images/missing.png") == destination + "/images/missing.png");
        icons.writeStringEntry("SETTINGS", "iconpath", "portable:icons/outside");
        assert(getIconThemePath(icons, defaultpath) == "portable:icons/outside");
        icons.writeStringEntry("SETTINGS", "iconpath", (fixture + "/unrelated/icons/Custom theme").text());
        assert(getIconThemePath(icons, defaultpath) == fixture + "/unrelated/icons/Custom theme");
        if (hadPortable) assert(setenv("SWORDFISH_PORTABLE_DATA", previousValue.text(), 1) == 0);
        else assert(unsetenv("SWORDFISH_PORTABLE_DATA") == 0);
        puts("PASS: portable icon themes relocate, migrate old paths, and reject unsafe references");
    }
    FXString systemIconTheme = fixture + "/host-icons/Fixture";
    assert(xf_mkpath((systemIconTheme + "/16x16/apps").text(), 0755) == 0);
    {
        std::ofstream index((systemIconTheme + "/index.theme").text());
        index << "[Icon Theme]\nName=Fixture\nDirectories=16x16/apps\n"
                 "[16x16/apps]\nSize=16\nType=Fixed\n";
    }
    const char* previousPortable = getenv("SWORDFISH_PORTABLE_DATA");
    FXbool hadPortable = previousPortable != NULL;
    FXString previousPortableValue = previousPortable ? previousPortable : "";
    assert(setenv("SWORDFISH_PORTABLE_DATA", (fixture + "/portable-data").text(), 1) == 0);
    app.reg().writeStringEntry("SETTINGS", "iconpath", systemIconTheme.text());
    app.reg().writeBoolEntry("OPTIONS", "automount", false);
    app.reg().writeBoolEntry("OPTIONS", "welcome_completed", true);
    app.reg().writeBoolEntry("OPTIONS", "root_warn", false);
    app.reg().writeBoolEntry("OPTIONS", "mount_warn", false);
    FXuint status;
    assert(loadAppIcons(&app, &status));
    assert(status == ICONPATH_FOUND);
    assert(FXString(app.reg().readStringEntry("SETTINGS", "iconpath", "")) == systemIconTheme);
    if (hadPortable) assert(setenv("SWORDFISH_PORTABLE_DATA", previousPortableValue.text(), 1) == 0);
    else assert(unsetenv("SWORDFISH_PORTABLE_DATA") == 0);
    app.reg().writeStringEntry("SETTINGS", "iconpath", (prefix + "/share/swordfish/icons/GNOME-Human").text());
    app.create();
    if (getenv("SWORDFISH_TEST_C08_ONLY"))
    {
        themePropertyRoundTrip(app);
        std::_Exit(0);
    }
    vector_FXString paths;
    paths.push_back(fixture);
    for (FXuint i = 0; i < NMAX_COLS; ++i)
        app.reg().writeUnsignedEntry("SETTINGS", ("id_col_" + FXStringVal(i)).text(),
                                    FileList::ID_COL_NAME - 1 + i);
    XFileExplorer* window = new XFileExplorer(&app, paths, 3);
    mainWindow = window;
    window->create();
    window->resize(1380, 880);
    window->show(PLACEMENT_SCREEN);
    window->getCurrentPanel()->setDirectory(fixture);
    window->getCurrentPanel()->getList()->onCmdRefresh(NULL, 0, NULL);
    pump(app);

    if (getenv("SWORDFISH_TEST_COMMAND_DISMISS_ONLY"))
    {
        CommandWindowRegression::run(app);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_PALETTE_FILES_ONLY"))
    {
        ThemeWorkflowRegression::paletteFiles(app, *window, fixture);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_GRAPHIC_REPLACE_ONLY"))
    {
        ThemeWorkflowRegression::graphicReplacementFailure(app, fixture);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_NUMERIC_LOCALE_ONLY"))
    {
        ThemeWorkflowRegression::numericLocale(app, *window);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_PALETTE_INDEX_ONLY"))
    {
        ThemeWorkflowRegression::paletteInvalidIndex(app, *window);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_THEME_SAVE_CANCEL_ONLY"))
    {
        ThemeWorkflowRegression::editorCancelledSave(app, *window);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_THEME_CURRENT_ONLY"))
    {
        ThemeWorkflowRegression::editorCurrentAfterSave(app, *window);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_PROPERTIES_LIFECYCLE_ONLY"))
    {
        PropertiesLifecycleRegression::run(app, *window, fixture);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_BINDING_CANCEL_ONLY"))
    {
        ThemeWorkflowRegression::keyBindingsCancel(app, *window);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_MOUNT_TIMEOUT_ONLY"))
    {
        ThemeWorkflowRegression::mountTimeoutRollback(app, *window);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_DIRECTORY_MODES_ONLY"))
    {
        ThemeWorkflowRegression::preferencesDirectoryModes(app, *window);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_THEME_TIMING_ONLY"))
    {
        ThemeWorkflowRegression::themeLibraryTiming(app, *window);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_THEME_REMOVE_ONLY"))
    {
        ThemeWorkflowRegression::removeSelectedTheme(app, *window);
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_H43_FIFO_ONLY"))
    {
        FXString folder = xf_userdatahome() + "/themes/colors/FIFO theme";
        assert(xf_mkpath(folder.text(), 0755) == 0);
        FXString file = folder + "/theme.swordfish-theme";
        unlink(file.text());
        assert(mkfifo(file.text(), 0600) == 0);
        PreferencesBox preferences(window);
        preferences.create();
        puts("PASS: H-43 FIFO theme entry does not block Preferences construction");
        std::_Exit(0);
    }

    if (getenv("SWORDFISH_TEST_THEME_PERSISTENCE_ONLY"))
    {
        ThemeWorkflowRegression::themePersistence(app, *window);
        std::_Exit(0);
    }

    chooserCloseRegression(app, *window, fixture + "/real-preview-file.txt");
    if (getenv("SWORDFISH_TEST_CHOOSER_ONLY"))
        std::_Exit(0);

    ThemeWorkflowRegression::themeBoundary(app, *window, fixture);
    if (getenv("SWORDFISH_TEST_THEME_BOUNDARY_ONLY"))
        std::_Exit(0);

    ThemeWorkflowRegression::preferencesCancel(app, *window);
    if (getenv("SWORDFISH_TEST_PREFERENCES_CANCEL_ONLY"))
        std::_Exit(0);

    ThemeWorkflowRegression::fileManagerBindings(app, *window);
    if (getenv("SWORDFISH_TEST_DIALOG_LAYOUT_ONLY"))
    {
        ThemeWorkflowRegression::dialogs(app, *window);
        std::_Exit(0);
    }

    FXColor color;
    FXString error;
    assert(ColorTools::parseColor("#1234", color, error) && color == FXRGBA(17, 34, 51, 68));
    assert(ColorTools::parseColor("rgba(10,20,30,50%)", color, error) && color == FXRGBA(10, 20, 30, 128));
    assert(ColorTools::parseColor("hsb(120,100%,100%)", color, error) && color == FXRGB(0, 255, 0));
    assert(ColorTools::parseColor("hsv(360,100%,100%)", color, error) && color == FXRGB(255, 0, 0));
    for (const char* invalid : {"#12", "rgb(256,0,0)", "rgba(0,0,0,2)", "hsv(nan,0,0)", "cmyk(0,0,0,-1)"})
        assert(!ColorTools::parseColor(invalid, color, error) && !error.empty());
    assert(std::fabs(themeContrast(FXRGB(0, 0, 0), FXRGB(255, 255, 255)) - 21) < 0.000001);
    Theme metadata = Theme::current(&app), decoded;
    metadata.setProperty("list", "foreground", "#BFDFFF80");
    metadata.properties["palette.Ocean blue"] = "#123456FF Deep blue|#ABCDEFAA Light blue";
    assert(decoded.decodeProperties(metadata.encodeProperties(), error));
    assert(decoded.properties == metadata.properties);
    Theme manyProperties, manyDecoded;
    for (FXint i = 0; i < 1000; ++i)
        manyProperties.properties["palette.slot-" + FXStringVal(i)] = "colour";
    assert(manyDecoded.decodeProperties(manyProperties.encodeProperties(), error));
    assert(manyDecoded.properties == manyProperties.properties);
    for (const char* invalid : {"&palette.x=colour", "palette.x=colour&",
                                "palette.x=colour&&palette.y=colour"})
    {
        assert(!manyDecoded.decodeProperties(invalid, error));
        assert(manyDecoded.properties == manyProperties.properties);
    }
    assert(!decoded.decodeProperties("main.opacity=bogus", error));
    assert(!decoded.decodeProperties("list.foreground=%00", error));
    assert(!decoded.decodeProperties("main.font=bad\nfont", error));
    std::unique_ptr<FXIcon> gradient(BackgroundEffect::preview(window,
        "fill=gradient colors=#FF000000,#00FF00,#0000FF positions=0,0.25,1 direction=horizontal",
        FXRGB(255, 255, 255), 101));
    assert(gradient->getData()[0] == FXRGB(255, 255, 255));
    assert(gradient->getData()[25] == FXRGB(0, 255, 0));
    assert(gradient->getData()[100] == FXRGB(0, 0, 255));
    gradient.reset(BackgroundEffect::preview(window,
        "fill=gradient colors=#000000,#FFFFFF direction=horizontal midpoints=0.25",
        FXRGB(0, 0, 0), 101));
    assert(gradient->getData()[25] == FXRGB(128, 128, 128));
    puts("PASS: strict colour formats, WCAG contrast, theme metadata round trip, positioned RGBA gradient pixels");
    ThemeWorkflowRegression::run(app, *window);
    puts("PASS: theme workflow regression");
    std::_Exit(0);
}
