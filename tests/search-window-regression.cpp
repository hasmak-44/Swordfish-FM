#include "config.h"
#include "i18n.h"
#include <fx.h>
#include <FXInputDialog.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xproto.h>
#include <X11/Xutil.h>
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <glib.h>
#include <limits.h>
#include <mntent.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>
#include "icons.h"
#include "xfedefs.h"
#include "xfeutils.h"
#include "AppLogger.h"
#include "DragPreview.h"
#include "FileList.h"
#include "FileSearch.h"
#include "FileDialog.h"
#include "BrowseInputDialog.h"
#include "RenameDialog.h"
#include "ArchInputDialog.h"
#include "ComboBox.h"
#include "CommandWindow.h"
#include "TextWindow.h"
#include "XFileExplorer.h"
#include "lib/TestDeadline.h"
#include "ExecuteBox.h"
#include "Execution.h"
#include "MessageBox.h"
#include "DialogBox.h"
#include "Preferences.h"
#include "Theme.h"
#include "TabButtons.h"
#include "File.h"
#include "Transfer.h"
#include "ExtractProgress.h"
#include <fxkeys.h>
#include <dlfcn.h>
#include <fstream>
#include <algorithm>
#include <atomic>
#include <iterator>
#include <vector>
#include <sys/stat.h>

extern FXMainWindow* mainWindow;
extern FXString execpath, homedir, xdgdatahome, xdgconfighome;
extern FXString clipboard;
extern FXuint clipboard_type;
extern "C" int swordfish_main(int, char**);

static FXString crossDeviceSource;
static int crossDeviceRenames;
static bool trackWaitCursor;
static int waitCursorBalance;
static bool failStageRead;
static bool failStageClose;
static FXString fakeMountTable;

extern "C" void __real__ZN2FX5FXApp15beginWaitCursorEv(FXApp*);
extern "C" void __real__ZN2FX5FXApp13endWaitCursorEv(FXApp*);
extern "C" struct dirent* __real_readdir(DIR*);
extern "C" int __real_closedir(DIR*);
extern "C" FILE* __real_setmntent(const char*, const char*);

extern "C" FILE* __wrap_setmntent(const char* path, const char* mode)
{
    if (!fakeMountTable.empty() && strcmp(path, MTAB_PATH) == 0 && strcmp(mode, "r") == 0)
        return __real_setmntent(fakeMountTable.text(), mode);
    return __real_setmntent(path, mode);
}

static bool isExtractionStage(DIR* directory)
{
    char link[64], path[PATH_MAX];
    snprintf(link, sizeof(link), "/proc/self/fd/%d", dirfd(directory));
    ssize_t length = readlink(link, path, sizeof(path) - 1);
    if (length < 0) return false;
    path[length] = '\0';
    return strncmp(path, "/tmp/swordfish-extract-", 23) == 0;
}

extern "C" struct dirent* __wrap_readdir(DIR* directory)
{
    if (failStageRead && isExtractionStage(directory))
    {
        failStageRead = false;
        errno = EIO;
        return NULL;
    }
    return __real_readdir(directory);
}

extern "C" int __wrap_closedir(DIR* directory)
{
    bool fail = failStageClose && isExtractionStage(directory);
    int result = __real_closedir(directory);
    if (fail && result == 0)
    {
        failStageClose = false;
        errno = EIO;
        return -1;
    }
    return result;
}

extern "C" void __wrap__ZN2FX5FXApp15beginWaitCursorEv(FXApp* app)
{
    if (trackWaitCursor) ++waitCursorBalance;
    __real__ZN2FX5FXApp15beginWaitCursorEv(app);
}

extern "C" void __wrap__ZN2FX5FXApp13endWaitCursorEv(FXApp* app)
{
    if (trackWaitCursor) --waitCursorBalance;
    __real__ZN2FX5FXApp13endWaitCursorEv(app);
}

extern "C" int rename(const char* source, const char* destination) noexcept
{
    const char* forcedSource = getenv("SWORDFISH_TEST_CROSS_DEVICE");
    if ((!crossDeviceSource.empty() && FXString(source).left(crossDeviceSource.length()) == crossDeviceSource) ||
        (forcedSource && strcmp(source, forcedSource) == 0))
    {
        ++crossDeviceRenames;
        errno = EXDEV;
        return -1;
    }
    typedef int (*Rename)(const char*, const char*);
    static Rename realRename = reinterpret_cast<Rename>(dlsym(RTLD_NEXT, "rename"));
    return realRename(source, destination);
}

extern "C" ssize_t read(int fd, void* buffer, size_t count)
{
    typedef ssize_t (*Read)(int, void*, size_t);
    static Read realRead = reinterpret_cast<Read>(dlsym(RTLD_NEXT, "read"));
    const char* slow = getenv("SWORDFISH_TEST_SLOW_FILE");
    if (slow && count >= 65536)
    {
        char link[64], path[PATH_MAX];
        snprintf(link, sizeof(link), "/proc/self/fd/%d", fd);
        ssize_t length = readlink(link, path, sizeof(path) - 1);
        if (length >= 0)
        {
            path[length] = '\0';
            if (strcmp(path, slow) == 0) usleep(250000);
        }
    }
    return realRead(fd, buffer, count);
}

extern "C" int lstat(const char* path, struct stat* info) noexcept
{
    const char* slow = getenv("SWORDFISH_TEST_SLOW_STAT");
    if (slow && strncmp(path, slow, strlen(slow)) == 0 && path[strlen(slow)] == '/')
    {
        const char* marker = getenv("SWORDFISH_TEST_STAT_MARKER");
        if (marker)
        {
            int fd = open(marker, O_CREAT | O_WRONLY, 0600);
            if (fd >= 0) close(fd);
        }
        usleep(40000);
    }
    typedef int (*Lstat)(const char*, struct stat*);
    static Lstat realLstat = reinterpret_cast<Lstat>(dlsym(RTLD_NEXT, "lstat"));
    return realLstat(path, info);
}

extern "C" int rmdir(const char* path) noexcept
{
    const char* late = getenv("SWORDFISH_TEST_LATE_SOURCE");
    if (late && strcmp(path, late) == 0)
    {
        int directory = open(path, O_RDONLY | O_DIRECTORY);
        assert(directory >= 0);
        int file = openat(directory, "added-after-scan.txt", O_WRONLY | O_CREAT | O_EXCL, 0600);
        assert(file >= 0 && write(file, "late", 4) == 4);
        assert(close(file) == 0 && close(directory) == 0);
        unsetenv("SWORDFISH_TEST_LATE_SOURCE");
    }
    typedef int (*Rmdir)(const char*);
    static Rmdir realRmdir = reinterpret_cast<Rmdir>(dlsym(RTLD_NEXT, "rmdir"));
    return realRmdir(path);
}

static int corruptVerifiedCopies;
static int verifiedCopySyncs;

// Copy verification flushes the new file before re-reading it; corrupting it here simulates bad storage
extern "C" int fdatasync(int fd)
{
    ++verifiedCopySyncs;
    if (corruptVerifiedCopies > 0)
    {
        --corruptVerifiedCopies;
        assert(pwrite(fd, "X", 1, 0) == 1);
    }
    typedef int (*Sync)(int);
    static Sync realSync = reinterpret_cast<Sync>(dlsym(RTLD_NEXT, "fdatasync"));
    return realSync(fd);
}

static void checkPreferencesScrolling(FXApp& app, FXWindow* window)
{
    if (!window->shown()) return;
    if (FXList* list = dynamic_cast<FXList*>(window))
    {
        if (list->getContentHeight() > list->verticalScrollBar()->getPage())
        {
            FXScrollWindow* outer = NULL;
            for (FXWindow* parent = list->getParent(); parent; parent = parent->getParent())
                if ((outer = dynamic_cast<FXScrollWindow*>(parent))) break;
            assert(outer);
            const FXint outerPosition = outer->getYPosition();
            list->setPosition(0, 0);
            FXEvent wheel = {};
            wheel.code = -120;
            list->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel);
            const FXTime deadline = FXThread::time() + 500000000LL;
            while (FXThread::time() < deadline) { app.runOneEvent(false); usleep(1000); }
            assert(list->getYPosition() < 0 && outer->getYPosition() == outerPosition);

        }
    }
    if (FXScrollWindow* scroll = dynamic_cast<FXScrollWindow*>(window))
    {
        if (scroll->shown() && scroll->getContentHeight() > scroll->getViewportHeight())
        {
            scroll->setPosition(0, -scroll->getContentHeight());
            assert(scroll->getYPosition() == scroll->verticalScrollBar()->getPage() - scroll->getContentHeight());
            assert(scroll->contentWindow()->getY() + scroll->contentWindow()->getHeight() <=
                   scroll->getViewportHeight());
            scroll->setPosition(0, 0);
            FXEvent wheel = {};
            wheel.code = -120;
            scroll->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel);
            const FXTime deadline = FXThread::time() + 500000000LL;
            while (FXThread::time() < deadline) { app.runOneEvent(false); usleep(1000); }
            assert(-scroll->getYPosition() >= FXMIN(app.getNormalFont()->getFontHeight(),
                     scroll->getContentHeight() - scroll->getViewportHeight()));
            wheel.code = -120000;
            scroll->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel);
            const FXTime bottomDeadline = FXThread::time() + 500000000LL;
            while (FXThread::time() < bottomDeadline) { app.runOneEvent(false); usleep(1000); }
            assert(scroll->getYPosition() == scroll->verticalScrollBar()->getPage() -
                   scroll->getContentHeight());
            FXWindow* last = scroll->contentWindow()->getLast();
            assert(last && last->getY() + last->getHeight() + scroll->getYPosition() <=
                   scroll->verticalScrollBar()->getPage());
            wheel.code = 120000;
            scroll->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &wheel);
            const FXTime topDeadline = FXThread::time() + 500000000LL;
            while (FXThread::time() < topDeadline) { app.runOneEvent(false); usleep(1000); }
            assert(scroll->getYPosition() == 0);
        }
    }
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        checkPreferencesScrolling(app, child);
}

static void dispatchWheel(FXApp& app, FXWindow* window, FXuint button)
{
    XEvent raw = {};
    raw.xbutton.type = ButtonPress;
    raw.xbutton.display = (Display*)app.getDisplay();
    raw.xbutton.window = window->id();
    raw.xbutton.button = button;
    raw.xbutton.subwindow = 1;
    raw.xbutton.x = window->getWidth() / 2;
    raw.xbutton.y = window->getHeight() / 2;
    static_cast<XFApp&>(app).dispatchEvent(raw);
    const FXTime deadline = FXThread::time() + 500000000LL;
    while (FXThread::time() < deadline) { app.runOneEvent(false); usleep(1000); }
}

// Firefox-style chaining: a nested list at its end passes the wheel on to the page around it
static void checkWheelChaining(FXApp& app, FXWindow* owner)
{
    FXDialogBox* dialog = new FXDialogBox(owner, "Wheel chaining", DECOR_ALL, 0, 0, 400, 300);
    FXScrollWindow* page = new FXScrollWindow(dialog, LAYOUT_FILL_X | LAYOUT_FILL_Y);
    xf_readablescrolling(page);
    FXVerticalFrame* content = new FXVerticalFrame(page, LAYOUT_FILL_X);
    new FXFrame(content, LAYOUT_FIX_HEIGHT, 0, 0, 0, 200);
    FXList* list = new FXList(content, NULL, 0, LAYOUT_FILL_X | LAYOUT_FIX_HEIGHT, 0, 0, 0, 100);
    for (FXint i = 0; i < 50; ++i) list->appendItem(FXStringVal(i));
    FXSpinner* spinner = new FXSpinner(content, 4, NULL, 0, FRAME_SUNKEN);
    new FXFrame(content, LAYOUT_FIX_HEIGHT, 0, 0, 0, 600);
    dialog->create();
    dialog->show(PLACEMENT_OWNER);
    dialog->layout();
    app.flush(true);
    app.repaint();
    assert(page->getContentHeight() > page->getViewportHeight());
    assert(list->getContentHeight() > list->getViewportHeight());

    page->setPosition(0, -60);
    list->setPosition(0, 0);
    assert(xf_wheeltarget(list, 120) == page);
    dispatchWheel(app, list, Button4);
    assert(list->getYPosition() == 0 && page->getYPosition() > -60);

    const FXint pagePosition = page->getYPosition();
    assert(xf_wheeltarget(list, -120) == NULL);
    dispatchWheel(app, list, Button5);
    assert(list->getYPosition() < 0 && page->getYPosition() == pagePosition);

    assert(xf_wheeltarget(spinner, 120) == NULL);
    page->setPosition(0, 0);
    assert(xf_wheeltarget(page->contentWindow(), 120) == NULL);
    delete dialog;
}

static FXTabBook* findPreferencesTabs(FXWindow* window)
{
    if (FXTabBook* tabs = dynamic_cast<FXTabBook*>(window)) return tabs;
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        if (FXTabBook* tabs = findPreferencesTabs(child)) return tabs;
    return NULL;
}

class LiveSearchTest : public FileSearch
{
public:
    explicit LiveSearchTest(FXApp* app) : FileSearch(app, "Live search regression") {}

    void setQuery(const FXString& text) { query->setText(text); }
    FXString queryText() const { return query->getText(); }
    FXString startStopText() const { return startstop->getText(); }
    FXString statusText() const { return status->getText(); }
    FXString unreadableText() const { return unreadable->getText(); }
    FXLabel* statusLabel() const { return status; }
    void setRegex(bool enabled) { regex->setCheck(enabled); }
    void showLimitStatus()
    {
        searching = false;
        stopped = false;
        limited = true;
        checked = 1234567890ULL;
        elapsed = 123000000000LL;
        unreadable->setText("1 folder could not be read");
        unreadable->show();
        unreadable->getParent()->recalc();
        SearchProgress progress;
        showProgress(progress);
    }
    const std::vector<std::string>& excludedFolders() const { return excluded; }
    FXList* managerList() const { return manageList; }
    size_t savedCount() const { return savedsearches.size(); }
    FXString savedName(size_t index) const { return savedsearches.at(index).name; }
    void applySaved(size_t index) { onCmdSavedSearch(savedcommands.at(index), 0, NULL); }
    bool pending()
    {
        return searching || engine.running() || incomingpos < incoming.size() || results->isSearchSorting() ||
               getApp()->hasTimeout(this, ID_DEBOUNCE) || getApp()->hasTimeout(this, ID_POLL);
    }
    bool queryState(SearchQuery& state, FXString& problem) { return buildQuery(state, problem); }
    void setAdvancedFilters()
    {
        typecheck[0]->setCheck(false);
        typecheck[2]->setCheck(true);
        otherext->setText("cfg");
        datecombo->setCurrentItem(5);
        datefrom->setText("2020-01-01");
        dateto->setText("2030-12-31");
        minsize->setText("0");
        maxsize->setText("8");
        hiddenfiles->setCheck(true);
        matchcase->setCheck(true);
        regex->setCheck(true);
        followlinks->setCheck(true);
        samedrive->setCheck(false);
    }
    void setDateRange(const FXString& from, const FXString& to)
    {
        datefrom->setText(from);
        dateto->setText(to);
    }
    void setMinimumSize(const FXString& value) { minsize->setText(value); }
};

static void waitForLiveSearch(FXApp& app, LiveSearchTest& search)
{
    TestDeadline deadline(10000);
    do
    {
        deadline.check("live search completion");
        app.runOneEvent(false);
        usleep(1000);
    }
    while (search.pending());
}

static bool searchHasPath(FileList* list, const FXString& path)
{
    for (FXint i = 0; i < list->getNumItems(); ++i)
        if (list->getItemPathname(i) == path) return true;
    return false;
}

class SearchInputAutomation : public FXObject
{
    FXApp& app;
    FXString title;
    FXString value;
public:
    bool handled = false;
    SearchInputAutomation(FXApp& application, const FXString& caption, const FXString& text) :
        app(application), title(caption), value(text) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        FXInputDialog* dialog = dynamic_cast<FXInputDialog*>(app.getModalWindow());
        assert(dialog && dialog->getTitle() == title);
        dialog->setText(value);
        dialog->handle(this, FXSEL(SEL_COMMAND, FXDialogBox::ID_ACCEPT), NULL);
        handled = true;
        return 1;
    }
};

class SearchFolderChooser : public FXObject
{
    FXApp& app;
    FXString folder;
public:
    bool handled = false;
    SearchFolderChooser(FXApp& application, const FXString& path) : app(application), folder(path) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
        assert(chooser && chooser->getTitle() == "Exclude Folder");
        chooser->setFilename(folder);
        assert(chooser->getFilename() == folder);
        chooser->handle(this, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        handled = true;
        return 1;
    }
};

class SearchExcludedAutomation : public FXObject
{
    FXApp& app;
    LiveSearchTest& search;
    FXString folder;
    bool add;
public:
    bool handled = false;
    SearchExcludedAutomation(FXApp& application, LiveSearchTest& window, const FXString& path, bool adding) :
        app(application), search(window), folder(path), add(adding) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        FXDialogBox* dialog = dynamic_cast<FXDialogBox*>(app.getModalWindow());
        assert(dialog && dialog->getTitle() == "Excluded Folders");
        if (add)
        {
            SearchFolderChooser chooser(app, folder);
            app.addTimeout(&chooser, 1, 10);
            search.onCmdAddExcludedFolder(NULL, 0, NULL);
            assert(chooser.handled);
            assert(search.managerList()->getNumItems() == 1);
        }
        else
        {
            assert(search.managerList()->getNumItems() == 1);
            search.managerList()->setCurrentItem(0);
            search.onCmdRemoveExcludedFolder(NULL, 0, NULL);
            assert(search.managerList()->getNumItems() == 0);
        }
        dialog->handle(this, FXSEL(SEL_COMMAND, FXDialogBox::ID_CANCEL), NULL);
        handled = true;
        return 1;
    }
};

class SearchManageAutomation : public FXObject
{
    FXApp& app;
    LiveSearchTest& search;
public:
    bool handled = false;
    SearchManageAutomation(FXApp& application, LiveSearchTest& window) : app(application), search(window) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        FXDialogBox* dialog = dynamic_cast<FXDialogBox*>(app.getModalWindow());
        assert(dialog && dialog->getTitle() == "Manage Saved Searches");
        assert(search.managerList()->getNumItems() == 2);
        search.managerList()->setCurrentItem(0);
        SearchInputAutomation rename(app, "Rename Saved Search", "Renamed & saved");
        app.addTimeout(&rename, 1, 10);
        search.onCmdRenameSavedSearch(NULL, 0, NULL);
        assert(rename.handled && search.managerList()->getItemText(0) == "Renamed & saved");
        search.managerList()->setCurrentItem(1);
        search.onCmdRemoveSavedSearch(NULL, 0, NULL);
        assert(search.managerList()->getNumItems() == 1);
        dialog->handle(this, FXSEL(SEL_COMMAND, FXDialogBox::ID_CANCEL), NULL);
        handled = true;
        return 1;
    }
};

class SearchUnreadableAutomation : public FXObject
{
    FXApp& app;
public:
    bool handled = false;
    explicit SearchUnreadableAutomation(FXApp& application) : app(application) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        MessageBox* dialog = dynamic_cast<MessageBox*>(app.getModalWindow());
        assert(dialog && dialog->getTitle() == "Folders Not Searched");
        assert(dialog->getText().contains("These folders could not be read:"));
        assert(dialog->getText().contains("and 973 more"));
        dialog->handle(this, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        handled = true;
        return 1;
    }
};

class CloseSearchPopup : public FXObject
{
    FXApp& app;
public:
    bool handled = false;
    explicit CloseSearchPopup(FXApp& application) : app(application) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        for (FXWindow* child = app.getRootWindow()->getFirst(); child; child = child->getNext())
        {
            FXMenuPane* menu = dynamic_cast<FXMenuPane*>(child);
            if (menu && menu->shown())
            {
                menu->popdown();
                handled = true;
                return 1;
            }
        }
        app.addTimeout(this, 1, 10);
        return 1;
    }
};

static std::atomic<bool> searchScanAtEnd(false);
static std::atomic<bool> searchScanMayFinish(false);

static void blockSearchScanEnd()
{
    TestDeadline deadline(15000);
    searchScanAtEnd = true;
    while (!searchScanMayFinish)
    {
        deadline.check("search window to release the worker");
        usleep(1000);
    }
}

static void checkLiveSearch(FXApp& app, const FXString& fixture)
{
    app.reg().deleteSection("FILE SEARCH");
    const FXString root = fixture + "/live-search", excluded = root + "/skip\nfolder",
                   alternate = fixture + "/alternate-search";
    assert(mkdir(root.text(), 0700) == 0);
    assert(mkdir(excluded.text(), 0700) == 0);
    assert(mkdir(alternate.text(), 0700) == 0);
    const FXString first = root + "/needle-one.txt";
    const FXString tabbed = root + "/needle\tsecond.txt";
    const FXString skipped = excluded + "/needle-skipped.txt";
    const FXString alternateFile = alternate + "/needle-alternate.txt";
    { std::ofstream file(first.text()); file << "one"; }
    { std::ofstream file(tabbed.text()); file << "two"; }
    { std::ofstream file(skipped.text()); file << "three"; }
    { std::ofstream file(alternateFile.text()); file << "four"; }

    LiveSearchTest* search = new LiveSearchTest(&app);
    assert(search->getWidth() == FXMIN(1100, app.getRootWindow()->getDefaultWidth()));
    assert(search->getHeight() == FXMIN(720, app.getRootWindow()->getDefaultHeight()));
    search->setSearchPath(root);
    search->create();
    search->show(PLACEMENT_DEFAULT);
    search->setQuery("needle");
    search->onCmdQuery(NULL, 0, NULL);
    assert(search->startStopText().contains("Stop"));
    waitForLiveSearch(app, *search);
    assert(search->startStopText().contains("Search"));
    FileList* list = search->getResults();
    assert(list->getNumItems() == 3);
    assert(searchHasPath(list, first) && searchHasPath(list, tabbed) && searchHasPath(list, skipped));
    for (FXint i = 1; i < list->getNumItems(); ++i)
        assert(list->getSortFunc()(list->getItem(i - 1), list->getItem(i)) <= 0);

    FXString longdir = root;
    for (int i = 0; i < 3; ++i)
    {
        FXString part;
        for (int j = 0; j < 100; ++j) part += "x";
        longdir += "/" + part + FXStringVal(i);
        assert(mkdir(longdir.text(), 0700) == 0);
    }
    { std::ofstream file((longdir + "/longonly.txt").text()); file << "long path"; }
    search->setQuery("longonly");
    search->onCmdQuery(NULL, 0, NULL);
    waitForLiveSearch(app, *search);
    assert(list->getNumItems() == 1);
    const FXint folderColumn = list->getHeaderIndex(FileList::ID_COL_DIRNAME);
    assert(list->getItemText(0).section('\t', folderColumn) == longdir);
    list->onHeaderResize(NULL, 0, (void*)(FXival)folderColumn);
    assert(list->getHeaderSize(folderColumn) >=
           list->getFont()->getTextWidth(longdir.text(), longdir.length()));
    list->setHeaderSize(folderColumn, 340);
    list->onHeaderChanged(NULL, 0, (void*)(FXival)folderColumn);
    assert(list->getHeaderSize(folderColumn) == 340);
    search->setQuery("needle");
    search->onCmdQuery(NULL, 0, NULL);
    waitForLiveSearch(app, *search);

    const FXTime layoutDeadline = FXThread::time() + 300000000LL;
    while (FXThread::time() < layoutDeadline) { app.runOneEvent(false); usleep(1000); }
    list->killSelection();
    list->selectItem(0);
    FXint x = -1, y = -1;
    for (FXint yy = 0; yy < list->getHeight() && y < 0; ++yy)
        for (FXint xx = 0; xx < list->getWidth(); xx += 5)
            if (list->getItemAt(xx, yy) == 1) { x = xx; y = yy; break; }
    if (x < 0 || y < 0)
        fprintf(stderr, "Search result list has no visible second row (%d x %d)\n", list->getWidth(), list->getHeight());
    assert(x >= 0 && y >= 0);
    XWarpPointer(static_cast<Display*>(app.getDisplay()), None, list->id(), 0, 0, 0, 0, x, y);
    XSync(static_cast<Display*>(app.getDisplay()), False);
    FXEvent event = {};
    event.win_x = x;
    event.win_y = y;
    list->onRightBtnPress(NULL, 0, &event);
    CloseSearchPopup popup(app);
    app.addTimeout(&popup, 1, 10);
    list->onRightBtnRelease(NULL, 0, &event);
    assert(popup.handled && list->isItemSelected(0) && list->isItemSelected(1));

    searchScanAtEnd = false;
    searchScanMayFinish = false;
    SearchEngine::setScanHooks(NULL, NULL, blockSearchScanEnd);
    search->onCmdQuery(NULL, 0, NULL);
    TestDeadline scanDeadline(10000);
    while (!searchScanAtEnd)
    {
        scanDeadline.check("search window worker to reach the scan hook");
        app.runOneEvent(false);
        usleep(1000);
    }
    TestDeadline stopResponse(500);
    search->onCmdStartStop(NULL, 0, NULL);
    stopResponse.check("Stop while the worker is blocked");
    assert(search->startStopText().contains("Search"));
    searchScanMayFinish = true;
    waitForLiveSearch(app, *search);
    assert(list->getNumItems() == 2 && searchHasPath(list, first) && searchHasPath(list, tabbed));
    SearchEngine::setScanHooks(FileList::folderScanGenerationNow, FileList::folderScanBegin,
                               FileList::folderScanEnd);

    search->setRegex(true);
    search->setQuery("[");
    search->onCmdQuery(NULL, 0, NULL);
    assert(search->startStopText().contains("Search"));
    assert(search->statusText().find("Can't start the search: ") == 0);
    search->setRegex(false);

    FXString missing = longdir;
    for (int i = 0; i < 20; ++i) missing += "/missing-folder";
    search->setSearchPath(missing);
    search->setQuery("needle");
    search->onCmdQuery(NULL, 0, NULL);
    const FXTime statusDeadline = FXThread::time() + 300000000LL;
    while (FXThread::time() < statusDeadline) { app.runOneEvent(false); usleep(1000); }
    FXLabel* label = search->statusLabel();
    FXWindow* close = label->getParent()->getFirst();
    assert(label->getX() + label->getWidth() <= close->getX());
    assert(close->getX() + close->getWidth() <= close->getParent()->getWidth());
    assert(label->getTipText() == search->statusText());

    search->setSearchPath(alternate);
    waitForLiveSearch(app, *search);
    assert(list->getNumItems() == 1 && searchHasPath(list, alternateFile));
    search->setSearchPath(root);
    waitForLiveSearch(app, *search);
    assert(list->getNumItems() == 3);

    SearchExcludedAutomation add(app, *search, excluded, true);
    app.addTimeout(&add, 1, 10);
    search->onCmdExcludedFolders(NULL, 0, NULL);
    assert(add.handled);
    waitForLiveSearch(app, *search);
    assert(list->getNumItems() == 2 && !searchHasPath(list, skipped));

    search->setAdvancedFilters();
    SearchInputAutomation save(app, "Save Search", "Finance & Reports");
    app.addTimeout(&save, 1, 10);
    search->onCmdSaveSearch(NULL, 0, NULL);
    assert(save.handled && search->savedCount() == 1);
    search->setQuery("other");
    SearchInputAutomation saveOther(app, "Save Search", "Other");
    app.addTimeout(&saveOther, 1, 10);
    search->onCmdSaveSearch(NULL, 0, NULL);
    assert(saveOther.handled && search->savedCount() == 2);
    SearchManageAutomation manage(app, *search);
    app.addTimeout(&manage, 1, 10);
    search->onCmdManageSearches(NULL, 0, NULL);
    assert(manage.handled && search->savedCount() == 1 && search->savedName(0) == "Renamed & saved");

    list->setColumnLayout({FileList::ID_COL_NAME, FileList::ID_COL_SIZE, FileList::ID_COL_DIRNAME,
                           FileList::ID_COL_DATE, FileList::ID_COL_USER, FileList::ID_COL_LINK});
    list->setHeaderSize(list->getHeaderIndex(FileList::ID_COL_SIZE), 287);
    list->setHeaderSize(list->getHeaderIndex(FileList::ID_COL_DIRNAME), 340);
    list->setHeaderSize(list->getHeaderIndex(FileList::ID_COL_DATE), 233);
    list->onToggleColumn(NULL, FXSEL(SEL_COMMAND, FileList::ID_COLUMN_TOGGLE +
                         FileList::ID_COL_DATE - FileList::ID_COL_NAME), NULL);
    const std::vector<FXuint> columns = list->getColumnLayout();
    search->onCmdClose(NULL, 0, NULL);
    delete search;
    const FXString config = fixture + "/live-search.rc";
    assert(app.reg().unparseFile(config));
    app.reg().deleteSection("FILE SEARCH");
    assert(app.reg().parseFile(config, true));

    LiveSearchTest* restored = new LiveSearchTest(&app);
    restored->create();
    restored->show(PLACEMENT_DEFAULT);
    assert(restored->savedCount() == 1 && restored->savedName(0) == "Renamed & saved");
    assert(restored->excludedFolders().size() == 1 && restored->excludedFolders()[0] == excluded.text());
    list = restored->getResults();
    assert(list->getColumnLayout() == columns);
    assert(list->getHeaderSize(list->getHeaderIndex(FileList::ID_COL_SIZE)) == 287);
    assert(list->getHeaderSize(list->getHeaderIndex(FileList::ID_COL_DIRNAME)) == 340);
    list->onToggleColumn(NULL, FXSEL(SEL_COMMAND, FileList::ID_COLUMN_TOGGLE +
                         FileList::ID_COL_DATE - FileList::ID_COL_NAME), NULL);
    assert(list->getHeaderSize(list->getHeaderIndex(FileList::ID_COL_DATE)) == 233);
    restored->applySaved(0);
    waitForLiveSearch(app, *restored);
    SearchQuery state;
    FXString problem;
    assert(restored->queryState(state, problem));
    assert(state.root == root.text() && state.text == "needle");
    assert(state.types == (SearchQuery::TYPE_DOCUMENTS | SearchQuery::TYPE_OTHER));
    assert(state.otherexts.size() == 1 && state.otherexts[0] == "cfg");
    assert(state.hidden && state.matchcase && state.regex && state.followlinks && !state.samedrive);
    assert(state.minsize == 0 && state.maxsize == 8 * 1048576LL);
    assert(state.modifiedfrom && state.modifiedto && state.excluded.size() == 1 &&
           state.excluded[0] == excluded.text());
    assert(list->getNumItems() == 2 && searchHasPath(list, tabbed));

    SearchExcludedAutomation remove(app, *restored, excluded, false);
    app.addTimeout(&remove, 1, 10);
    restored->onCmdExcludedFolders(NULL, 0, NULL);
    assert(remove.handled);
    waitForLiveSearch(app, *restored);
    assert(list->getNumItems() == 3 && searchHasPath(list, skipped));
    restored->setDateRange("2025-02-31", "2030-12-31");
    state = SearchQuery();
    assert(!restored->queryState(state, problem));
    restored->setDateRange("2030-01-01", "2020-01-01");
    state = SearchQuery();
    assert(!restored->queryState(state, problem));
    restored->setDateRange("2020-01-01", "2030-12-31");
    restored->setMinimumSize("1e100");
    state = SearchQuery();
    assert(!restored->queryState(state, problem));
    restored->position(0, 0, 811, 540);
    restored->showLimitStatus();
    const FXTime limitDeadline = FXThread::time() + 300000000LL;
    while (FXThread::time() < limitDeadline) { app.runOneEvent(false); usleep(1000); }
    FXLabel* limitLabel = restored->statusLabel();
    FXString limitMessage = "Stopped at 200,000 results; narrow the search";
    assert(restored->statusText().find(limitMessage) == 0);
    assert(limitLabel->getFont()->getTextWidth(limitMessage.text(), limitMessage.length()) +
           limitLabel->getPadLeft() + limitLabel->getPadRight() <= limitLabel->getWidth());
    assert(limitLabel->getX() + limitLabel->getWidth() <= limitLabel->getParent()->getFirst()->getX());
    restored->onCmdClose(NULL, 0, NULL);
    delete restored;
    app.reg().deleteSection("FILE SEARCH");
    puts("PASS: live search preserves exact paths and additive right-click selection; exclusions, saved searches and columns survive reload");
}

static void checkUnreadableSearchFolders(FXApp& app, const FXString& fixture)
{
    if (geteuid() == 0) return;
    const FXString root = fixture + "/unreadable-search";
    assert(mkdir(root.text(), 0700) == 0);
    for (int i = 0; i < 1003; ++i)
    {
        const FXString path = root + "/dir-" + FXStringVal(i);
        assert(mkdir(path.text(), 0700) == 0);
        assert(chmod(path.text(), 0) == 0);
    }
    LiveSearchTest* search = new LiveSearchTest(&app);
    search->setSearchPath(root);
    search->create();
    search->show(PLACEMENT_DEFAULT);
    search->setQuery("no-matches");
    search->onCmdQuery(NULL, 0, NULL);
    waitForLiveSearch(app, *search);
    assert(search->unreadableText().contains("1,003 folders could not be read"));
    SearchUnreadableAutomation dialog(app);
    app.addTimeout(&dialog, 1, 10);
    search->onCmdUnreadable(NULL, 0, NULL);
    assert(dialog.handled);
    search->onCmdClose(NULL, 0, NULL);
    delete search;
    for (int i = 0; i < 1003; ++i)
    {
        const FXString path = root + "/dir-" + FXStringVal(i);
        assert(chmod(path.text(), 0700) == 0);
    }
    puts("PASS: unreadable-folder status and details report counts above the retained path limit");
}

class ArchiveMenu : public FXObject
{
public:
    FXApp* app;
    FXbool seen = false;
    FXuint selector = FilePanel::ID_OPEN_NEW_TAB;
    ArchiveMenu(FXApp* application) : app(application) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        for (FXWindow* child = app->getRootWindow()->getFirst(); child; child = child->getNext())
        {
            FXMenuPane* menu = dynamic_cast<FXMenuPane*>(child);
            if (!menu || !menu->shown()) continue;
            for (FXWindow* entry = menu->getFirst(); entry; entry = entry->getNext())
            {
                FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(entry);
                if (command && command->getSelector() == selector)
                {
                    seen = true;
                    assert(command->isEnabled());
                }
            }
            menu->popdown();
            return 1;
        }
        app->addTimeout(this, 1, 10);
        return 1;
    }
};

static void checkRenameMenu(FileSearch* search, const FXString& fixture)
{
    FXString paths[] = {fixture + "/data/match.txt", fixture + "/data/other.txt"};
    FileList* list = search->getResults();
    list->appendSearchResults(paths, 2);
    FXMenuPane menu(search);
    FXMenuCommand* single = new FXMenuCommand(&menu, "Rename", NULL, search, FileSearch::ID_RENAME);
    FXMenuCommand* bulk = new FXMenuCommand(&menu, "Bulk Rename...", NULL, search, FileSearch::ID_BULK_RENAME);
    for (int count = 0; count <= 2; ++count)
    {
        list->killSelection();
        for (int i = 0; i < count; ++i) list->selectItem(i);
        search->handle(single, FXSEL(SEL_UPDATE, FileSearch::ID_RENAME), NULL);
        search->handle(bulk, FXSEL(SEL_UPDATE, FileSearch::ID_BULK_RENAME), NULL);
        assert(single->isEnabled() == (count == 1));
        assert(bulk->isEnabled() == (count > 1));
        const FXuint disabled = count == 1 ? FileSearch::ID_BULK_RENAME : FileSearch::ID_RENAME;
        search->handle(single, FXSEL(SEL_COMMAND, disabled), NULL);
    }
    list->clearItems();
    puts("PASS: search Rename and Bulk Rename are enabled only for their intended selection counts");
}

static void checkIcon(FXTopWindow* window)
{
    assert(window->getIcon() == xfedockicon);
    assert(window->getMiniIcon() == minixfeicon);
    Atom type;
    int format;
    unsigned long count, remaining;
    unsigned char* data = NULL;
    Display* display = static_cast<Display*>(window->getApp()->getDisplay());
    assert(XGetWindowProperty(display, window->id(), XInternAtom(display, "_NET_WM_ICON", False),
                              0, 1024 * 1024, False, XA_CARDINAL, &type, &format,
                              &count, &remaining, &data) == Success);
    assert(type == XA_CARDINAL && format == 32 && remaining == 0);
    unsigned long* values = reinterpret_cast<unsigned long*>(data);
    assert(count == 2 + static_cast<unsigned long>(xfedockicon->getWidth() * xfedockicon->getHeight()));
    assert(values[0] == static_cast<unsigned long>(xfedockicon->getWidth()));
    assert(values[1] == static_cast<unsigned long>(xfedockicon->getHeight()));
    const FXColor* pixels = xfedockicon->getData();
    for (unsigned long i = 0; i < count - 2; ++i)
    {
        unsigned long expected = (static_cast<unsigned long>(FXALPHAVAL(pixels[i])) << 24) |
                                 (static_cast<unsigned long>(FXREDVAL(pixels[i])) << 16) |
                                 (static_cast<unsigned long>(FXGREENVAL(pixels[i])) << 8) |
                                 FXBLUEVAL(pixels[i]);
        assert((values[i + 2] & 0xffffffffUL) == expected);
    }
    XFree(data);
}

class ColumnMenuProbe : public FXObject
{
public:
    FXApp* app;
    FXbool seen = false;
    explicit ColumnMenuProbe(FXApp* application) : app(application) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        for (FXWindow* window = app->getRootWindow()->getFirst(); window; window = window->getNext())
        {
            FXMenuPane* menu = dynamic_cast<FXMenuPane*>(window);
            if (!menu || !menu->shown()) continue;
            FXbool nameFound = false, sizeFound = false;
            for (FXWindow* entry = menu->getFirst(); entry; entry = entry->getNext())
            {
                FXMenuCheck* check = dynamic_cast<FXMenuCheck*>(entry);
                if (!check) continue;
                if (check->getSelector() == FileList::ID_COLUMN_TOGGLE)
                {
                    nameFound = true;
                    assert(check->getCheck() && !check->isEnabled());
                }
                if (check->getSelector() == FileList::ID_COLUMN_TOGGLE + 1)
                {
                    sizeFound = true;
                    assert(check->isEnabled() && check->getCheck());
                }
            }
            assert(nameFound && sizeFound);
            seen = true;
            menu->popdown();
            return 1;
        }
        app->addTimeout(this, 1, 10);
        return 1;
    }
};

class PaneColumnsRegression : public FXObject
{
public:
    PreferencesBox* preferences;
    FXbool accept = false;
    explicit PaneColumnsRegression(PreferencesBox* box) : preferences(box) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        preferences->columnPane->setCurrentItem(0);
        preferences->onCmdColumnPane(NULL, 0, NULL);
        preferences->sizecol->setCheck(false);
        preferences->extcol->setCheck(true);
        preferences->onCmdViewCol(NULL, 0, NULL);
        std::vector<FXuint> left(preferences->idCol, preferences->idCol + preferences->nbCols);
        preferences->columnPane->setCurrentItem(1);
        preferences->onCmdColumnPane(NULL, 0, NULL);
        preferences->sizecol->setCheck(true);
        preferences->extcol->setCheck(false);
        preferences->onCmdViewCol(NULL, 0, NULL);
        preferences->columnPane->setCurrentItem(0);
        preferences->onCmdColumnPane(NULL, 0, NULL);
        assert(std::vector<FXuint>(preferences->idCol, preferences->idCol + preferences->nbCols) == left);
        if (accept) preferences->onCmdAccept(NULL, 0, NULL);
        else preferences->onCmdCancel(NULL, 0, NULL);
        return 1;
    }
};

static DragPreviewTip* visibleDragPreview(FXApp* app)
{
    for (FXWindow* child = app->getRootWindow()->getFirst(); child; child = child->getNext())
    {
        DragPreviewTip* tip = dynamic_cast<DragPreviewTip*>(child);
        if (tip && tip->shown()) return tip;
    }
    return NULL;
}

static void checkColumns(FileList* files)
{
    const std::vector<FXuint> original = files->getColumnLayout();
    files->setColumnLayout({FileList::ID_COL_NAME, FileList::ID_COL_SIZE, FileList::ID_COL_TYPE,
                            FileList::ID_COL_DATE});
    files->setHeaderSize(1, 177);
    files->setHeaderSize(2, 211);
    FXString name = files->getItemFilename(0);
    FXString size = files->getItemText(0).section('\t', 1);
    FXString type = files->getItemText(0).section('\t', 2);
    files->selectItem(0);
    FXHeader* header = NULL;
    for (FXWindow* child = files->getFirst(); child; child = child->getNext())
        if ((header = dynamic_cast<FXHeader*>(child))) break;
    assert(header);
    ColumnMenuProbe menu(files->getApp());
    files->getApp()->addTimeout(&menu, 1, 10);
    FXEvent context = {};
    header->handle(NULL, FXSEL(SEL_RIGHTBUTTONRELEASE, 0), &context);
    assert(menu.seen);
    files->layout();
    header->layout();
    const FXint headerWidth = header->getWidth();
    header->resize(FXMAX(headerWidth, header->getTotalSize() + 1), header->getHeight());
    FXEvent event = {};
    event.win_x = header->getItem(1)->getPos() + header->getPosition() + 40;
    event.win_y = header->getHeight() / 2;
    event.state = LEFTBUTTONMASK;
    header->handle(NULL, FXSEL(SEL_LEFTBUTTONPRESS, 0), &event);
    FXWindow* focus = files->getApp()->getFocusWindow();
    event.win_x = header->getItem(2)->getPos() + header->getPosition() + 160;
    header->translateCoordinatesTo(event.root_x, event.root_y, header->getRoot(), event.win_x, event.win_y);
    header->handle(NULL, FXSEL(SEL_MOTION, 0), &event);
    // The column slides inside the header; no detached tooltip follows the pointer.
    assert(!visibleDragPreview(files->getApp()));
    assert(files->getApp()->getFocusWindow() == focus);
    header->ungrab();
    header->handle(NULL, FXSEL(SEL_UNGRABBED, 0), &event);
    assert(!visibleDragPreview(files->getApp()) && !header->isItemPressed(1));
    assert(files->getHeaderId(1) == FileList::ID_COL_SIZE);

    event.win_x = header->getItem(1)->getPos() + header->getPosition() + 40;
    header->handle(NULL, FXSEL(SEL_LEFTBUTTONPRESS, 0), &event);
    event.win_x = header->getItem(2)->getPos() + header->getPosition() + 160;
    header->handle(NULL, FXSEL(SEL_MOTION, 0), &event);
    event.state = 0;
    header->handle(NULL, FXSEL(SEL_LEFTBUTTONRELEASE, 0), &event);
    assert(!visibleDragPreview(files->getApp()));
    assert(files->getHeaderId(1) == FileList::ID_COL_TYPE);
    assert(files->getHeaderId(2) == FileList::ID_COL_SIZE);
    assert(files->getHeaderSize(1) == 211 && files->getHeaderSize(2) == 177);
    assert(files->getItemFilename(0) == name);
    assert(files->getItemText(0).section('\t', 1) == type);
    assert(files->getItemText(0).section('\t', 2) == size);
    assert(files->isItemSelected(0));

    event.state = LEFTBUTTONMASK;
    event.win_x = header->getItem(2)->getPos() + header->getPosition() + 40;
    header->handle(NULL, FXSEL(SEL_LEFTBUTTONPRESS, 0), &event);
    event.win_x = header->getItem(1)->getPos() + header->getPosition() + 20;
    header->handle(NULL, FXSEL(SEL_MOTION, 0), &event);
    event.state = 0;
    header->handle(NULL, FXSEL(SEL_LEFTBUTTONRELEASE, 0), &event);
    assert(files->getHeaderId(1) == FileList::ID_COL_SIZE);
    assert(files->getHeaderId(2) == FileList::ID_COL_TYPE);

    event.state = LEFTBUTTONMASK;
    event.win_x = header->getItem(1)->getPos() + header->getPosition() + 40;
    header->handle(NULL, FXSEL(SEL_LEFTBUTTONPRESS, 0), &event);
    event.win_x = header->getWidth();
    header->handle(NULL, FXSEL(SEL_MOTION, 0), &event);
    event.state = 0;
    header->handle(NULL, FXSEL(SEL_LEFTBUTTONRELEASE, 0), &event);
    assert(files->getHeaderId(1) == FileList::ID_COL_SIZE);
    assert(files->getHeaderId(2) == FileList::ID_COL_TYPE);
    assert(!visibleDragPreview(files->getApp()));
    header->resize(headerWidth, header->getHeight());

    files->onToggleColumn(NULL, FXSEL(SEL_COMMAND, FileList::ID_COLUMN_TOGGLE +
                             FileList::ID_COL_TYPE - FileList::ID_COL_NAME), NULL);
    assert(files->getHeaderIndex(FileList::ID_COL_TYPE) == -1);
    files->onToggleColumn(NULL, FXSEL(SEL_COMMAND, FileList::ID_COLUMN_TOGGLE +
                             FileList::ID_COL_TYPE - FileList::ID_COL_NAME), NULL);
    assert(files->getHeaderIndex(FileList::ID_COL_TYPE) >= 0);
    files->moveColumn(0, 1);
    files->onToggleColumn(NULL, FXSEL(SEL_COMMAND, FileList::ID_COLUMN_TOGGLE), NULL);
    assert(files->getHeaderId(0) == FileList::ID_COL_NAME);
    files->killSelection();
    files->setColumnLayout(original);
    puts("PASS: real header drag reorders values and widths; column checklist toggles visibility and protects Name");
}

class ConflictResponder : public FXObject
{
    FXApp& app;
    struct Choice
    {
        FXuint command;
        bool all;
        bool merge;
    };
    std::vector<Choice> choices;
public:
    FXuint answered = 0;
    FXString details;
    FXString partialDestination;
    explicit ConflictResponder(FXApp& application) : app(application) {}
    ~ConflictResponder() { app.removeTimeout(this, 1); }
    void choose(FXuint command, bool all = false, bool merge = false)
    {
        choices.push_back({command, all, merge});
    }
    void start() { app.addTimeout(this, 1, 10); }
    void collect(FXWindow* window, FXCheckButton*& checkbox, FXButton*& replace)
    {
        if (FXLabel* label = dynamic_cast<FXLabel*>(window)) details += label->getText() + "\n";
        if (FXGroupBox* group = dynamic_cast<FXGroupBox*>(window)) details += group->getText() + "\n";
        if (FXTextField* field = dynamic_cast<FXTextField*>(window)) details += field->getText() + "\n";
        if (FXCheckButton* check = dynamic_cast<FXCheckButton*>(window)) checkbox = check;
        if (FXButton* button = dynamic_cast<FXButton*>(window))
            if (button->getSelector() == OverwriteBox::ID_CLICKED_OVERWRITE) replace = button;
        for (FXWindow* child = window->getFirst(); child; child = child->getNext())
            collect(child, checkbox, replace);
    }
    long handle(FXObject*, FXSelector, void*) override
    {
        OverwriteBox* dialog = dynamic_cast<OverwriteBox*>(app.getModalWindow());
        if (dialog)
        {
            assert(answered < choices.size());
            const Choice& choice = choices[answered++];
            FXCheckButton* checkbox = NULL;
            FXButton* replace = NULL;
            details.clear();
            collect(dialog, checkbox, replace);
            assert(checkbox && replace);
            assert(replace->getText() == (choice.merge ? "Merge" : "Replace"));
            assert(details.contains("Source (incoming)") && details.contains("Destination (existing)"));
            assert(details.contains("Location:") && details.contains("Modified:"));
            assert(!checkbox->getCheck());
            checkbox->setCheck(choice.all);
            dialog->handle(this, FXSEL(SEL_COMMAND, choice.command), NULL);
        }
        else if (MessageBox* message = dynamic_cast<MessageBox*>(app.getModalWindow()))
        {
            FXString text = message->getText();
            text.substitute("\n", ""); // MessageBox can wrap inside the destination.
            assert(!partialDestination.empty() && message->getTitle() == "Extraction cancelled");
            assert(text.contains("Some items were already copied to:") && text.contains(partialDestination));
            partialDestination.clear();
            message->handle(this, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        }
        app.addTimeout(this, 1, 10);
        return 1;
    }
    void done() { assert(answered == choices.size() && partialDestination.empty()); app.removeTimeout(this, 1); }
};

static void writeConflictFile(const FXString& path, const char* contents)
{
    std::ofstream file(path.text());
    file << contents;
    assert(file.good());
}

static std::string readConflictFile(const FXString& path)
{
    std::ifstream file(path.text());
    assert(file.good());
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

class ErrorResponder : public FXObject
{
    FXApp& app;
public:
    FXString text;
    int shown = 0;
    explicit ErrorResponder(FXApp& application) : app(application) {}
    ~ErrorResponder() { app.removeTimeout(this, 1); }
    void start() { app.addTimeout(this, 1, 10); }
    long handle(FXObject*, FXSelector, void*) override
    {
        if (MessageBox* box = dynamic_cast<MessageBox*>(app.getModalWindow()))
        {
            ++shown;
            text = box->getText();
            box->handle(this, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        }
        app.addTimeout(this, 1, 10);
        return 1;
    }
};

class MissingTabResponder : public FXObject
{
    FXApp& app;
    FXuint answer;
public:
    static void screenshot(FXApp& app, FXWindow* window, const FXString& name)
    {
        const char* directory = getenv("SWORDFISH_TEST_MISSING_PATH_SCREENSHOTS");
        if (!directory || !*directory) return;
        app.forceRefresh();
        app.flush();
        for (FXint i = 0; i < 5; ++i) app.runOneEvent(false);
        Display* display = static_cast<Display*>(app.getDisplay());
        XSync(display, False);
        FXString activate;
        activate.format("xdotool windowactivate --sync %lu", window->id());
        assert(system(activate.text()) == 0);
        FXString output = xf_quote(FXString(directory) + "/" + name + ".png");
        FXString command = "scrot -u -o " + output;
        assert(system(command.text()) == 0);
    }
private:
    static FXString textOf(FXWindow* window)
    {
        FXString text;
        if (FXLabel* label = dynamic_cast<FXLabel*>(window)) text += label->getText() + "\n";
        if (FXText* edit = dynamic_cast<FXText*>(window)) text += edit->getText() + "\n";
        for (FXWindow* child = window->getFirst(); child; child = child->getNext()) text += textOf(child);
        return text;
    }
public:
    FXbool shown = false;
    FXString text;
    FXString screenshotName;
    MissingTabResponder(FXApp& application, FXuint response) : app(application), answer(response) {}
    ~MissingTabResponder() { app.removeTimeout(this, 1); }
    long handle(FXObject*, FXSelector, void*) override
    {
        if (DialogBox* dialog = dynamic_cast<DialogBox*>(app.getModalWindow()))
        {
            if (dialog->getTitle() == _("Path not found"))
            {
                shown = true;
                text = textOf(dialog);
                if (!screenshotName.empty())
                {
                    app.removeTimeout(this, 1);
                    screenshot(app, dialog, screenshotName);
                }
                dialog->handle(this, FXSEL(SEL_COMMAND, answer), NULL);
            }
        }
        app.addTimeout(this, 1, 10);
        return 1;
    }
};

static void checkCopyVerification(FXApp& app, FXWindow* owner, const FXString& fixture)
{
    const FXString source = fixture + "/verify-source", destination = fixture + "/verify-destination";
    assert(mkdir(source.text(), 0700) == 0 && mkdir(destination.text(), 0700) == 0);
    const FXulong start = xf_getcurrenttime() - 1;
    std::string large(3 * 1024 * 1024 + 17, 'a');
    for (size_t i = 0; i < large.size(); ++i) large[i] = static_cast<char>('a' + i % 23);
    std::ofstream(source.text() + std::string("/large.bin")) << large;
    writeConflictFile(source + "/move.txt", "moved");
    writeConflictFile(source + "/bad-copy.txt", "precious");
    writeConflictFile(source + "/bad-move.txt", "precious");
    writeConflictFile(source + "/unverified.txt", "fast");

    app.reg().writeUnsignedEntry("OPTIONS", "verify_copy", false);
    verifiedCopySyncs = 0;
    corruptVerifiedCopies = 1;
    {
        File operation(owner, "Unverified copy regression", COPY);
        operation.create();
        assert(operation.copy(source + "/unverified.txt", destination, "1 kB", 1024, start) == 1);
    }
    assert(verifiedCopySyncs == 0 && readConflictFile(destination + "/unverified.txt") == "fast");
    corruptVerifiedCopies = 0;

    app.reg().writeUnsignedEntry("OPTIONS", "verify_copy", true);
    {
        File operation(owner, "Verified copy regression", COPY);
        operation.create();
        ErrorResponder errors(app);
        errors.start();
        assert(operation.copy(source + "/large.bin", destination, "3 MB", large.size(), start) == 1);
        crossDeviceSource = source + "/";
        assert(operation.fmove(source + "/move.txt", destination, "1 kB", 1024, start) == 1);
        crossDeviceSource.clear();
        assert(errors.shown == 0);
    }
    assert(verifiedCopySyncs == 2);
    assert(readConflictFile(destination + "/large.bin") == large);
    assert(readConflictFile(destination + "/move.txt") == "moved" && !xf_existfile(source + "/move.txt"));

    {
        File operation(owner, "Failed copy verification regression", COPY);
        operation.create();
        ErrorResponder errors(app);
        errors.start();
        corruptVerifiedCopies = 1;
        assert(operation.copy(source + "/bad-copy.txt", destination, "1 kB", 1024, start) == -2);
        assert(errors.shown == 1 && errors.text.contains("Verification failed"));
        corruptVerifiedCopies = 1;
        crossDeviceSource = source + "/";
        assert(operation.fmove(source + "/bad-move.txt", destination, "1 kB", 1024, start) == -1);
        crossDeviceSource.clear();
        assert(errors.shown == 2 && errors.text.contains("Verification failed"));
    }
    assert(corruptVerifiedCopies == 0);
    assert(readConflictFile(source + "/bad-copy.txt") == "precious" && !xf_existfile(destination + "/bad-copy.txt"));
    assert(readConflictFile(source + "/bad-move.txt") == "precious" && !xf_existfile(destination + "/bad-move.txt"));
    app.reg().writeUnsignedEntry("OPTIONS", "verify_copy", false);
    puts("PASS: copy verification is skipped when disabled; when enabled, copies and cross-device moves are MD5-checked, and a damaged copy is reported, removed and never replaces the move source");
}

static void checkFileConflicts(FXApp& app, FXWindow* owner, const FXString& fixture)
{
    const FXString root = fixture + "/conflicts";
    assert(mkdir(root.text(), 0700) == 0);
    const FXString source = root + "/source", destination = root + "/destination";
    assert(mkdir(source.text(), 0700) == 0 && mkdir(destination.text(), 0700) == 0);
    const FXulong start = xf_getcurrenttime() - 1;
    const char* names[] = {"report.txt", "backup.tar.gz", ".hidden"};
    for (const char* name : names)
    {
        writeConflictFile(source + "/" + name, "incoming");
        writeConflictFile(destination + "/" + name, "existing");
    }
    writeConflictFile(destination + "/report (2).txt", "numbered");
    assert(::symlink("missing", (destination + "/report (1).txt").text()) == 0);
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    {
        File operation(owner, "Conflict regression", COPY, 3);
        operation.create();
        ConflictResponder answer(app);
        answer.choose(OverwriteBox::ID_CLICKED_RENAME, true);
        answer.start();
        for (const char* name : names)
            assert(operation.copy(source + "/" + name, destination, "1 kB", 1024, start) == 1);
        answer.done();
        assert(readConflictFile(destination + "/report (3).txt") == "incoming");
        assert(readConflictFile(destination + "/report (2).txt") == "numbered");
        assert(readConflictFile(destination + "/backup (1).tar.gz") == "incoming");
        assert(readConflictFile(destination + "/.hidden (1)") == "incoming");
        for (const char* name : names) assert(readConflictFile(destination + "/" + name) == "existing");
        assert(answer.details.contains("8 bytes") && answer.details.contains("report.txt"));
        assert(answer.details.contains(source) && answer.details.contains(destination));
    }
    {
        File operation(owner, "Conflict regression", COPY, 3);
        operation.create();
        ConflictResponder answer(app);
        answer.choose(OverwriteBox::ID_CLICKED_OVERWRITE);
        answer.choose(OverwriteBox::ID_CLICKED_SKIP);
        answer.choose(OverwriteBox::ID_CLICKED_CANCEL);
        answer.start();
        assert(operation.copy(source + "/report.txt", destination, "1 kB", 1024, start) == 1);
        assert(operation.copy(source + "/backup.tar.gz", destination, "1 kB", 1024, start) == 1);
        assert(operation.copy(source + "/.hidden", destination, "1 kB", 1024, start) == 0);
        answer.done();
        assert(operation.isCancelled());
        assert(readConflictFile(destination + "/report.txt") == "incoming");
        assert(readConflictFile(destination + "/backup.tar.gz") == "existing");
        assert(readConflictFile(destination + "/.hidden") == "existing");
    }
    puts("PASS: file conflicts show source/destination metadata; numbered Rename keeps both, applies to all, skips occupied names and resets per operation; Replace, Skip and Cancel work");

    for (FXint mode = 0; mode < 5; ++mode)
    {
        const FXbool moving = mode == 1 || mode == 2 || mode == 4;
        const FXString from = root + "/from" + FXStringVal(mode), to = root + "/to" + FXStringVal(mode);
        for (const FXString& path : {from, to, from + "/tree", to + "/tree",
                                    from + "/tree/nested", to + "/tree/nested"})
            assert(mkdir(path.text(), 0700) == 0);
        writeConflictFile(from + "/tree/nested/conflict.txt", "incoming");
        writeConflictFile(to + "/tree/nested/conflict.txt", "existing");
        writeConflictFile(from + "/tree/nested/another.txt", "incoming");
        writeConflictFile(to + "/tree/nested/another.txt", "existing");
        writeConflictFile(from + "/tree/new.txt", "new");
        writeConflictFile(from + "/tree/nested/new.txt", "nested");
        writeConflictFile(to + "/tree/only-here.txt", "keep");
        File operation(owner, "Merge regression", moving ? MOVE : COPY);
        operation.create();
        ConflictResponder answer(app);
        answer.choose(OverwriteBox::ID_CLICKED_OVERWRITE, true, true);
        answer.choose(mode == 4 ? OverwriteBox::ID_CLICKED_CANCEL :
                      mode == 3 ? OverwriteBox::ID_CLICKED_OVERWRITE : OverwriteBox::ID_CLICKED_SKIP,
                      mode != 4);
        answer.start();
        crossDeviceRenames = 0;
        if (mode == 2) crossDeviceSource = from + "/";
        assert((moving ? operation.fmove(from + "/tree", to, "1 kB", 1024, start) :
                         operation.copy(from + "/tree", to, "1 kB", 1024, start)) == (mode == 4 ? 0 : 1));
        answer.done();
        if (mode == 2) assert(crossDeviceRenames > 0);
        crossDeviceSource.clear();
        assert(readConflictFile(from + "/tree/nested/conflict.txt") == "incoming");
        assert(readConflictFile(from + "/tree/nested/another.txt") == "incoming");
        assert(readConflictFile(to + "/tree/nested/conflict.txt") == (mode == 3 ? "incoming" : "existing"));
        assert(readConflictFile(to + "/tree/nested/another.txt") == (mode == 3 ? "incoming" : "existing"));
        assert(readConflictFile(to + "/tree/only-here.txt") == "keep");
        if (mode == 4)
        {
            assert(operation.isCancelled());
            continue;
        }
        assert(readConflictFile(to + "/tree/new.txt") == "new");
        assert(readConflictFile(to + "/tree/nested/new.txt") == "nested");
        assert(xf_existfile(from + "/tree/new.txt") == !moving);
        assert(xf_existfile(from + "/tree/nested/new.txt") == !moving);
    }
    puts("PASS: copy, same-drive move and cross-device move separate Merge All from file Replace/Skip All; skipped sources and unrelated destinations survive; nested Cancel stops safely");
    {
        writeConflictFile(source + "/link.txt", "incoming");
        writeConflictFile(destination + "/untouched.txt", "external");
        assert(::symlink("untouched.txt", (destination + "/link.txt").text()) == 0);
        File operation(owner, "Link conflict regression", COPY);
        operation.create();
        ConflictResponder answer(app);
        answer.choose(OverwriteBox::ID_CLICKED_OVERWRITE);
        answer.start();
        assert(operation.copy(source + "/link.txt", destination, "1 kB", 1024, start) == 1);
        answer.done();
        assert(readConflictFile(destination + "/link.txt") == "incoming");
        assert(readConflictFile(destination + "/untouched.txt") == "external");
    }
    {
        File operation(owner, "Numbered move regression", MOVE, 3);
        operation.create();
        ConflictResponder answer(app);
        answer.choose(OverwriteBox::ID_CLICKED_RENAME, true);
        answer.choose(OverwriteBox::ID_CLICKED_RENAME, true, true);
        answer.start();
        crossDeviceSource = source + "/";
        assert(operation.fmove(source + "/report.txt", destination, "1 kB", 1024, start) == 1);
        assert(operation.fmove(source + "/backup.tar.gz", destination, "1 kB", 1024, start) == 1);
        assert(mkdir((source + "/folder").text(), 0700) == 0);
        assert(mkdir((destination + "/folder").text(), 0700) == 0);
        writeConflictFile(source + "/folder/new.txt", "moved");
        writeConflictFile(destination + "/folder/old.txt", "keep");
        assert(operation.fmove(source + "/folder", destination, "1 kB", 1024, start) == 1);
        crossDeviceSource.clear();
        answer.done();
        assert(!xf_existfile(source + "/report.txt") && !xf_existfile(source + "/backup.tar.gz"));
        assert(readConflictFile(destination + "/report (4).txt") == "incoming");
        assert(readConflictFile(destination + "/backup (2).tar.gz") == "incoming");
        assert(!xf_existfile(source + "/folder"));
        assert(readConflictFile(destination + "/folder (1)/new.txt") == "moved");
        assert(readConflictFile(destination + "/folder/old.txt") == "keep");
    }
    puts("PASS: replacing a symbolic link leaves its target untouched; numbered file/folder moves keep both and honor renamed destinations across devices");
    for (FXuint type : {RENAME, SYMLINK})
    {
        const FXString name = type == RENAME ? "rename.txt" : "linked.txt";
        const FXString numbered = type == RENAME ? "rename (1).txt" : "linked (1).txt";
        writeConflictFile(source + "/" + name, "incoming");
        writeConflictFile(destination + "/" + name, "existing");
        File operation(owner, "Related conflict regression", type);
        operation.create();
        ConflictResponder answer(app);
        answer.choose(OverwriteBox::ID_CLICKED_RENAME);
        answer.start();
        assert((type == RENAME ? operation.rename(source + "/" + name, destination + "/" + name) :
                               operation.symlink(source + "/" + name, destination)) == 1);
        answer.done();
        assert(readConflictFile(destination + "/" + name) == "existing");
        assert(readConflictFile(destination + "/" + numbered) == "incoming");
        assert(xf_existfile(source + "/" + name) == (type == SYMLINK));
        if (type == SYMLINK)
        {
            struct stat info;
            assert(lstat((destination + "/" + numbered).text(), &info) == 0 && S_ISLNK(info.st_mode));
        }
    }
    {
        app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", false);
        File operation(owner, "Confirmation preference regression", COPY);
        operation.create();
        ConflictResponder answer(app);
        answer.start();
        assert(operation.copy(source + "/linked.txt", destination, "1 kB", 1024, start) == 1);
        answer.done();
        assert(readConflictFile(destination + "/linked.txt") == "incoming");
        app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    }
    puts("PASS: rename and link commands honor numbered conflict destinations; the existing overwrite-confirmation preference is preserved");
}

static void pumpTransferEvents(FXApp& app, FXTime duration)
{
    FXTime until = FXThread::time() + duration;
    while (FXThread::time() < until)
    {
        app.runOneEvent(false);
        usleep(1000);
    }
}

static Window findTransferWindowUnder(Display* display, Window parent, const char* title, int depth)
{
    char* name = NULL;
    XWindowAttributes attributes;
    if (XFetchName(display, parent, &name) && name)
    {
        bool matches = strcmp(name, title) == 0;
        XFree(name);
        if (matches && XGetWindowAttributes(display, parent, &attributes) && attributes.map_state == IsViewable)
            return parent;
    }
    if (!depth) return 0;
    Window root, actualParent, *children = NULL, found = 0;
    unsigned int count = 0;
    if (XQueryTree(display, parent, &root, &actualParent, &children, &count))
    {
        for (unsigned int i = 0; i < count && !found; ++i)
            found = findTransferWindowUnder(display, children[i], title, depth - 1);
        if (children) XFree(children);
    }
    return found;
}

static XErrorHandler previousTransferXError = NULL;

static int handleTransferXError(Display* display, XErrorEvent* error)
{
    if (error->error_code == BadWindow &&
        (error->request_code == X_GetProperty || error->request_code == X_QueryTree ||
         error->request_code == X_GetWindowAttributes))
        return 0;
    if (previousTransferXError) return previousTransferXError(display, error);
    fprintf(stderr, "Unexpected X error %d during transfer window lookup\n", error->error_code);
    std::abort();
}

static Window findTransferWindow(Display* display, Window root, const char* title)
{
    XSync(display, False);
    previousTransferXError = XSetErrorHandler(handleTransferXError);
    XGrabServer(display);
    Window found = findTransferWindowUnder(display, root, title, 2);
    XUngrabServer(display);
    XSync(display, False);
    XSetErrorHandler(previousTransferXError);
    return found;
}

static Window waitTransferWindow(FXApp& app, const char* title, bool visible, FXTime timeout)
{
    Display* display = static_cast<Display*>(app.getDisplay());
    TestDeadline deadline(timeout / 1000000);
    Window window = 0;
    while (!deadline.expired())
    {
        window = findTransferWindow(display, DefaultRootWindow(display), title);
        if ((window != 0) == visible) return window;
        pumpTransferEvents(app, 5000000LL);
    }
    if ((window != 0) != visible)
        fprintf(stderr, "Timed out waiting for window '%s' to become %s\n", title, visible ? "visible" : "hidden");
    assert((window != 0) == visible);
    return window;
}

static void clickTransferWindow(FXApp& app, Window window, FXint x, FXint y)
{
    typedef int (*FakeButton)(Display*, unsigned int, Bool, unsigned long);
    static void* library = dlopen("libXtst.so.6", RTLD_NOW | RTLD_LOCAL);
    assert(library);
    static FakeButton fakeButton = reinterpret_cast<FakeButton>(dlsym(library, "XTestFakeButtonEvent"));
    assert(fakeButton);
    Display* display = static_cast<Display*>(app.getDisplay());
    XRaiseWindow(display, window);
    XSetInputFocus(display, window, RevertToPointerRoot, CurrentTime);
    XWarpPointer(display, None, window, 0, 0, 0, 0, x, y);
    XSync(display, False);
    assert(fakeButton(display, 1, True, CurrentTime));
    XFlush(display);
    usleep(300000);
    assert(fakeButton(display, 1, False, CurrentTime));
    XSync(display, False);
}

static void captureTransferWindow(Window window, const char* name, const char* outputDirectory = NULL)
{
    const char* directory = outputDirectory ? outputDirectory : getenv("SWORDFISH_TEST_TRANSFER_SCREENSHOTS");
    if (!directory) return;
    Display* display = XOpenDisplay(NULL);
    assert(display);
    if (window != DefaultRootWindow(display)) XRaiseWindow(display, window);
    XSync(display, False);
    XCloseDisplay(display);
    FXString id, path = FXString(directory) + "/" + name + ".png";
    id.format("0x%lx", window);
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0)
    {
        execlp("import", "import", "-window", id.text(), path.text(), static_cast<char*>(NULL));
        std::_Exit(127);
    }
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static void captureAlternateTransferWidth(FXApp& app, Window window, const char* name,
                                          bool restore = true, FXint width = 0)
{
    if (!getenv("SWORDFISH_TEST_TRANSFER_SCREENSHOTS")) return;
    Display* display = static_cast<Display*>(app.getDisplay());
    XWindowAttributes geometry;
    assert(XGetWindowAttributes(display, window, &geometry));
    XResizeWindow(display, window, width ? width : geometry.width < 400 ? 500 : 320, geometry.height);
    XSync(display, False);
    pumpTransferEvents(app, 400000000LL);
    captureTransferWindow(window, name);
    if (restore)
    {
        XResizeWindow(display, window, geometry.width, geometry.height);
        XSync(display, False);
        pumpTransferEvents(app, 350000000LL);
    }
}

static void acknowledgeTransferFailure(FXApp& app, const char* title, const char* progressTitle,
                                       const char* screenshot = NULL)
{
    Display* display = static_cast<Display*>(app.getDisplay());
    XWindowAttributes geometry;
    Window error = waitTransferWindow(app, title, true, 8000000000LL);
    if (screenshot)
    {
        captureTransferWindow(error, screenshot);
        FXString alternate = FXString(screenshot) + "-narrow";
        captureAlternateTransferWidth(app, error, alternate.text(), true, 320);
    }
    assert(XGetWindowAttributes(display, error, &geometry));
    clickTransferWindow(app, error, geometry.width - 55, geometry.height - 18);
    waitTransferWindow(app, title, false, 3000000000LL);
    pumpTransferEvents(app, 250000000LL);
    Window progress = waitTransferWindow(app, progressTitle, true, 3000000000LL);
    assert(XGetWindowAttributes(display, progress, &geometry));
    clickTransferWindow(app, progress, geometry.width - 55, geometry.height - 18);
    waitTransferWindow(app, progressTitle, false, 3000000000LL);
}

static off_t transferFileSize(const FXString& path)
{
    struct stat info;
    return stat(path.text(), &info) == 0 ? info.st_size : -1;
}

static FXint transferItemIndex(FileList* list, const FXString& name)
{
    for (FXint i = 0; i < list->getNumItems(); ++i)
        if (list->getItemFilename(i) == name) return i;
    return -1;
}

static void makeSlowTransferFile(const FXString& path, off_t size)
{
    int fd = open(path.text(), O_CREAT | O_WRONLY | O_TRUNC, 0600);
    assert(fd >= 0);
    assert(ftruncate(fd, size) == 0);
    assert(close(fd) == 0);
}

static void waitTransferSize(FXApp& app, const FXString& path, off_t size, FXTime timeout)
{
    TestDeadline deadline(timeout / 1000000);
    while (transferFileSize(path) != size)
    {
        deadline.check(path.text());
        app.runOneEvent(false);
        usleep(1000);
    }
}

static char transferProcessState(pid_t pid)
{
    FXString path;
    path.format("/proc/%ld/stat", static_cast<long>(pid));
    std::ifstream status(path.text());
    long number;
    std::string command;
    char state = 0;
    status >> number >> command >> state;
    return state;
}

static int lockTransferPath(const FXString& path)
{
    FXString directory = xf_transferLockRoot();
    assert(mkdir(directory.text(), 0700) == 0 || errno == EEXIST);
    FXString canonical = xf_realpath(FXPath::absolute(path));
    gchar* digest = g_compute_checksum_for_string(G_CHECKSUM_SHA256, canonical.text(), canonical.length());
    FXString lock = directory + "/" + digest;
    g_free(digest);
    int fd = open(lock.text(), O_CREAT | O_RDWR, 0600);
    assert(fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) == 0);
    return fd;
}

class WaitingTransferProbe : public File
{
public:
    explicit WaitingTransferProbe(FXApp* app) : File(app, "Queued transfer regression", COPY) {}
    FXString sourceText() const { return uplabel->getText(); }
    FXString dataText() const { return datalabel->getText(); }
    FXString timeText() const { return timelabel->getText(); }
};

class MovingTransferProbe : public File
{
public:
    explicit MovingTransferProbe(FXApp* app) : File(app, "Move folder regression", MOVE) {}
    int moveDirectory(const FXString& source, const FXString& target)
    {
        struct stat info;
        assert(lstat(source.text(), &info) == 0);
        return copydir(source, target, "0 bytes", 0, xf_getcurrenttime(), info, NULL, true, true);
    }
};

class UnexpectedTransferStop : public FXObject
{
    FXApp& app;
public:
    explicit UnexpectedTransferStop(FXApp& application) : app(application) { app.addTimeout(this, 1, 10); }
    ~UnexpectedTransferStop() { app.removeTimeout(this, 1); }
    long handle(FXObject*, FXSelector, void*) override
    {
        MessageBox* dialog = dynamic_cast<MessageBox*>(app.getModalWindow());
        assert(!dialog || dialog->getTitle() != "Transfer stopped");
        app.addTimeout(this, 1, 10);
        return 1;
    }
};

static void checkIndependentTransfers(FXApp& app, XFileExplorer* explorer, const FXString& prefix,
                                      const FXString& fixture)
{
    UnexpectedTransferStop unexpectedStop(app);
    {
        WaitingTransferProbe waiting(&app);
        waiting.create();
        waiting.setIndependentPaths("/queued-source", "/queued-target");
        waiting.startIndependent();
        pumpTransferEvents(app, 700000000LL);
        assert(waiting.sourceText().find("/queued-source") >= 0);
        FXulong scanned = 0;
        waiting.sourcesize(std::vector<FXString>{fixture + "/data/match.txt"}, &scanned);
        assert(scanned > 0 && waiting.sourceText().find("/queued-source") >= 0);
        assert(waiting.dataText().find("Computing the size") >= 0);
        waiting.setTotalSourceSize(1024);
        waiting.onSourceSizeRefresh(NULL, 0, NULL);
        assert(waiting.sourceText().find("/queued-source") >= 0);
        assert(waiting.dataText().find("Computing the size") >= 0);
        waiting.beginTransfer();
        assert(waiting.dataText().find("Copied data:") >= 0 && waiting.dataText().find("/") >= 0);
        waiting.onCmdPause(NULL, 0, NULL);
        for (int tick = 0; tick < 25; ++tick) waiting.onCopySpeed(NULL, 0, NULL);
        assert(waiting.timeText().find("--") >= 0 && waiting.dataText().find("/s") < 0);
        waiting.onCmdPause(NULL, 0, NULL);
        waiting.hide();
    }
    {
        FXString sourceFolder = fixture + "/late-source-folder";
        FXString targetFolder = fixture + "/late-target-folder";
        assert(mkdir(sourceFolder.text(), 0700) == 0);
        writeConflictFile(sourceFolder + "/original.txt", "original");
        MovingTransferProbe moving(&app);
        moving.create();
        moving.setIndependentPaths(sourceFolder, targetFolder);
        moving.startIndependent();
        setenv("SWORDFISH_TEST_LATE_SOURCE", sourceFolder.text(), 1);
        assert(moving.moveDirectory(sourceFolder, targetFolder) == true);
        assert(moving.hasSkipped() && readConflictFile(sourceFolder + "/added-after-scan.txt") == "late");
        assert(readConflictFile(targetFolder + "/original.txt") == "original");
        moving.hide();
    }
    puts("PASS: items added after a moving folder was scanned remain at the source and are reported as skipped");

    if (getenv("SWORDFISH_TEST_LIGHT_PROGRESS"))
    {
        app.reg().writeColorEntry("SETTINGS", "basecolor", FXRGB(230, 232, 235));
        app.reg().writeColorEntry("SETTINGS", "bordercolor", FXRGB(120, 120, 120));
        app.reg().writeColorEntry("SETTINGS", "backcolor", FXRGB(248, 248, 248));
        app.reg().writeColorEntry("SETTINGS", "forecolor", FXRGB(20, 20, 20));
        app.reg().writeColorEntry("SETTINGS", "selbackcolor", FXRGB(55, 100, 160));
        app.reg().writeColorEntry("SETTINGS", "selforecolor", FXRGB(255, 255, 255));
    }
    const FXString source = fixture + "/transfer source";
    const FXString target = fixture + "/transfer target";
    const FXString inactive = fixture + "/inactive target";
    assert(mkdir(source.text(), 0700) == 0);
    assert(mkdir(target.text(), 0700) == 0);
    assert(mkdir(inactive.text(), 0700) == 0);
    writeConflictFile(source + "/m-middle.txt", "middle");
    writeConflictFile(target + "/a-first.txt", "first");
    writeConflictFile(target + "/z-last.txt", "last");
    const FXString slow = source + "/slow.bin";
    const off_t slowSize = 24 * 1024 * 1024;
    makeSlowTransferFile(slow, slowSize);

    FilePanel* left = explorer->getLeftPanel();
    FilePanel* right = explorer->getRightPanel();
    TabButtons::State leftState = left->getTabButtons()->saveState();
    TabButtons::State rightState = right->getTabButtons()->saveState();
    FileList* leftList = left->getList();
    FileList* rightList = right->getList();
    IconListSortFunc leftSort = leftList->getSortFunc();
    IconListSortFunc rightSort = rightList->getSortFunc();
    left->setDirectory(target);
    right->setDirectory(target);
    leftList->setSortFunc(FileList::ascending);
    rightList->setSortFunc(FileList::descending);
    leftList->scan(true);
    rightList->scan(true);

    setenv("SWORDFISH_TEST_SLOW_FILE", slow.text(), 1);
    std::vector<TransferItem> items;
    items.push_back(TransferItem(source + "/m-middle.txt", target));
    items.push_back(TransferItem(slow, target));
    FXTime started = FXThread::time();
    assert(xf_startTransfer(explorer, COPY, items));
    assert(FXThread::time() - started < 3000000000LL);
    Window progress = waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    Display* display = static_cast<Display*>(app.getDisplay());
    Window transient = None;
    assert(!XGetTransientForHint(display, progress, &transient) || transient == None);
    FXTime refreshDeadline = FXThread::time() + 3000000000LL;
    while ((transferItemIndex(leftList, "m-middle.txt") < 0 ||
            transferItemIndex(rightList, "m-middle.txt") < 0) && FXThread::time() < refreshDeadline)
    {
        app.runOneEvent(false);
        usleep(1000);
    }
    assert(transferFileSize(target + "/slow.bin") < slowSize);
    assert(transferItemIndex(leftList, "a-first.txt") < transferItemIndex(leftList, "m-middle.txt"));
    assert(transferItemIndex(leftList, "m-middle.txt") < transferItemIndex(leftList, "z-last.txt"));
    assert(transferItemIndex(rightList, "z-last.txt") < transferItemIndex(rightList, "m-middle.txt"));
    assert(transferItemIndex(rightList, "m-middle.txt") < transferItemIndex(rightList, "a-first.txt"));

    FXTime writeDeadline = FXThread::time() + 3000000000LL;
    while (transferFileSize(target + "/slow.bin") <= 0 && FXThread::time() < writeDeadline)
        pumpTransferEvents(app, 10000000LL);
    assert(transferFileSize(target + "/slow.bin") > 0);
    XWindowAttributes geometry;
    assert(XGetWindowAttributes(display, progress, &geometry));
    captureTransferWindow(progress, "copy-running");
    XResizeWindow(display, progress, 320, geometry.height);
    XSync(display, False);
    pumpTransferEvents(app, 600000000LL);
    assert(XGetWindowAttributes(display, progress, &geometry));
    captureTransferWindow(progress, "copy-narrow");
    clickTransferWindow(app, progress, geometry.width - 55, geometry.height - 18);
    pumpTransferEvents(app, 600000000LL);
    off_t pausedSize = transferFileSize(target + "/slow.bin");
    pumpTransferEvents(app, 800000000LL);
    captureTransferWindow(progress, "copy-paused");
    captureAlternateTransferWidth(app, progress, "copy-paused-wide");
    if (pausedSize >= slowSize || transferFileSize(target + "/slow.bin") != pausedSize)
        fprintf(stderr, "Pause did not stop copying: window %dx%d, sizes %lld and %lld of %lld\n",
                geometry.width, geometry.height, (long long)pausedSize,
                (long long)transferFileSize(target + "/slow.bin"), (long long)slowSize);
    assert(pausedSize < slowSize && transferFileSize(target + "/slow.bin") == pausedSize);
    clickTransferWindow(app, progress, geometry.width - 55, geometry.height - 18);
    waitTransferSize(app, target + "/slow.bin", slowSize, 12000000000LL);
    FXTime completion = FXThread::time();
    pumpTransferEvents(app, 400000000LL);
    assert(findTransferWindow(display, DefaultRootWindow(display), "Copy Files"));
    captureTransferWindow(progress, "copy-complete");
    waitTransferWindow(app, "Copy Files", false, 2000000000LL);
    assert(FXThread::time() - completion >= 600000000LL &&
           FXThread::time() - completion < 2000000000LL);
    unsetenv("SWORDFISH_TEST_SLOW_FILE");
    puts("PASS: independent copies refresh both panes in their existing sort order while running; pause/resume works and success closes after 750 ms");

    const FXString unusual = source + "/quote' percent% and\nnewline.txt";
    writeConflictFile(unusual, "unusual filename");
    TabButtons* tabs = right->getTabButtons();
    FXuint previousTab = tabs->getCurrentTab();
    tabs->addTab(inactive);
    FXuint inactiveTab = tabs->getCurrentTab();
    tabs->setCurrentTab(previousTab);
    FXString uris = xf_filetouri(unusual) + "\r\n";
    assert(xf_startDroppedTransfer(explorer, COPY, uris, inactive, false));
    waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    waitTransferSize(app, inactive + "/" + FXPath::name(unusual), 16, 5000000000LL);
    tabs->setCurrentTab(inactiveTab);
    assert(transferItemIndex(rightList, FXPath::name(unusual)) >= 0);
    waitTransferWindow(app, "Copy Files", false, 5000000000LL);
    puts("PASS: URI drops preserve newline, quote and percent in filenames and refresh an inactive destination tab when activated");

    const FXString moveSource = source + "/cross-device.txt";
    writeConflictFile(moveSource, "move safely");
    setenv("SWORDFISH_TEST_CROSS_DEVICE", moveSource.text(), 1);
    assert(xf_startTransfer(explorer, MOVE, {TransferItem(moveSource, target)}));
    FXTime moveDeadline = FXThread::time() + 5000000000LL;
    while ((FXStat::exists(moveSource) || transferFileSize(target + "/cross-device.txt") != 11) &&
           FXThread::time() < moveDeadline)
        pumpTransferEvents(app, 10000000LL);
    assert(!FXStat::exists(moveSource));
    assert(readConflictFile(target + "/cross-device.txt") == "move safely");
    FXTime moveCompletion = FXThread::time();
    Window moveProgress = waitTransferWindow(app, "Move Files", true, 3000000000LL);
    pumpTransferEvents(app, 400000000LL);
    assert(findTransferWindow(display, DefaultRootWindow(display), "Move Files"));
    captureTransferWindow(moveProgress, "move-complete");
    waitTransferWindow(app, "Move Files", false, 2000000000LL);
    assert(FXThread::time() - moveCompletion >= 600000000LL &&
           FXThread::time() - moveCompletion < 2000000000LL);
    unsetenv("SWORDFISH_TEST_CROSS_DEVICE");
    puts("PASS: cross-device moves copy before removing the source and success closes after 750 ms");

    const FXString hardLinkA = source + "/hard-link-a.txt";
    const FXString hardLinkB = source + "/hard-link-b.txt";
    writeConflictFile(hardLinkA, "linked");
    assert(link(hardLinkA.text(), hardLinkB.text()) == 0);
    assert(xf_startTransfer(explorer, MOVE, {TransferItem(hardLinkA, target), TransferItem(hardLinkB, target)}));
    waitTransferWindow(app, "Move Files", true, 3000000000LL);
    waitTransferSize(app, target + "/hard-link-a.txt", 6, 5000000000LL);
    waitTransferSize(app, target + "/hard-link-b.txt", 6, 5000000000LL);
    waitTransferWindow(app, "Move Files", false, 5000000000LL);
    struct stat movedA, movedB;
    assert(!FXStat::exists(hardLinkA) && !FXStat::exists(hardLinkB));
    assert(stat((target + "/hard-link-a.txt").text(), &movedA) == 0 &&
           stat((target + "/hard-link-b.txt").text(), &movedB) == 0 &&
           movedA.st_dev == movedB.st_dev && movedA.st_ino == movedB.st_ino);
    const FXString crossLinkA = source + "/cross-link-a.txt";
    const FXString crossLinkB = source + "/cross-link-b.txt";
    writeConflictFile(crossLinkA, "linked");
    assert(link(crossLinkA.text(), crossLinkB.text()) == 0);
    setenv("SWORDFISH_TEST_CROSS_DEVICE", crossLinkA.text(), 1);
    assert(xf_startTransfer(explorer, MOVE, {TransferItem(crossLinkA, target), TransferItem(crossLinkB, target)}));
    waitTransferWindow(app, "Move Files", true, 3000000000LL);
    waitTransferSize(app, target + "/cross-link-a.txt", 6, 5000000000LL);
    waitTransferSize(app, target + "/cross-link-b.txt", 6, 5000000000LL);
    waitTransferWindow(app, "Move Files", false, 5000000000LL);
    assert(!FXStat::exists(crossLinkA) && !FXStat::exists(crossLinkB));
    unsetenv("SWORDFISH_TEST_CROSS_DEVICE");
    puts("PASS: selected hard links move together without treating the first rename as an external change");

    const FXString changingMove = source + "/changing-during-move.bin";
    const off_t changingSize = 8 * 1024 * 1024;
    makeSlowTransferFile(changingMove, changingSize);
    setenv("SWORDFISH_TEST_SLOW_FILE", changingMove.text(), 1);
    setenv("SWORDFISH_TEST_CROSS_DEVICE", changingMove.text(), 1);
    assert(xf_startTransfer(explorer, MOVE, {TransferItem(changingMove, target)}));
    waitTransferWindow(app, "Move Files", true, 3000000000LL);
    FXTime changingDeadline = FXThread::time() + 5000000000LL;
    while (transferFileSize(target + "/changing-during-move.bin") <= 0 && FXThread::time() < changingDeadline)
        pumpTransferEvents(app, 10000000LL);
    assert(transferFileSize(target + "/changing-during-move.bin") > 0);
    int changingFd = open(changingMove.text(), O_WRONLY | O_APPEND);
    assert(changingFd >= 0 && write(changingFd, "new", 3) == 3 && close(changingFd) == 0);
    acknowledgeTransferFailure(app, "Move source changed", "Move Files", "move-source-modified");
    assert(transferFileSize(changingMove) == changingSize + 3);
    assert(transferFileSize(target + "/changing-during-move.bin") >= changingSize);
    unsetenv("SWORDFISH_TEST_SLOW_FILE");
    unsetenv("SWORDFISH_TEST_CROSS_DEVICE");
    puts("PASS: a cross-device move preserves and reports a source modified during copying");

    const FXString modifiedLinkA = source + "/modified-link-a.txt";
    const FXString modifiedLinkB = source + "/modified-link-b.txt";
    const FXString interveningMove = source + "/intervening-move.bin";
    writeConflictFile(modifiedLinkA, "linked");
    assert(chmod(modifiedLinkA.text(), 0644) == 0);
    assert(link(modifiedLinkA.text(), modifiedLinkB.text()) == 0);
    makeSlowTransferFile(interveningMove, changingSize);
    setenv("SWORDFISH_TEST_SLOW_FILE", interveningMove.text(), 1);
    setenv("SWORDFISH_TEST_CROSS_DEVICE", interveningMove.text(), 1);
    assert(xf_startTransfer(explorer, MOVE, {TransferItem(modifiedLinkA, target),
                                             TransferItem(interveningMove, target),
                                             TransferItem(modifiedLinkB, target)}));
    waitTransferWindow(app, "Move Files", true, 3000000000LL);
    FXTime interveningDeadline = FXThread::time() + 5000000000LL;
    while (transferFileSize(target + "/intervening-move.bin") <= 0 && FXThread::time() < interveningDeadline)
        pumpTransferEvents(app, 10000000LL);
    assert(transferFileSize(target + "/intervening-move.bin") > 0);
    assert(chmod(modifiedLinkB.text(), 0600) == 0);
    acknowledgeTransferFailure(app, "Transfer source changed", "Move Files");
    struct stat modifiedLinkInfo;
    assert(stat(modifiedLinkB.text(), &modifiedLinkInfo) == 0 && (modifiedLinkInfo.st_mode & 0777) == 0600);
    assert(readConflictFile(modifiedLinkB) == "linked" &&
           !FXStat::exists(target + "/modified-link-b.txt"));
    unsetenv("SWORDFISH_TEST_SLOW_FILE");
    unsetenv("SWORDFISH_TEST_CROSS_DEVICE");
    puts("PASS: moving one hard link does not hide later metadata changes to another selected link");

    const FXString blockedParent = fixture + "/locked parent";
    const FXString blockedTarget = blockedParent + "/nested";
    assert(mkdir(blockedParent.text(), 0700) == 0);
    assert(mkdir(blockedTarget.text(), 0700) == 0);
    writeConflictFile(source + "/blocked.txt", "blocked");
    writeConflictFile(source + "/unrelated.txt", "unrelated");
    int lock = lockTransferPath(blockedParent);
    assert(xf_startTransfer(explorer, COPY, {TransferItem(source + "/blocked.txt", blockedTarget)}));
    progress = waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    pumpTransferEvents(app, 400000000LL);
    captureTransferWindow(progress, "copy-waiting");
    captureAlternateTransferWidth(app, progress, "copy-waiting-narrow");
    assert(!FXStat::exists(blockedTarget + "/blocked.txt"));
    writeConflictFile(blockedTarget + "/created-while-waiting.txt", "unrelated");
    assert(xf_startTransfer(explorer, COPY, {TransferItem(source + "/unrelated.txt", target)}));
    waitTransferSize(app, target + "/unrelated.txt", 9, 5000000000LL);
    assert(!FXStat::exists(blockedTarget + "/blocked.txt"));
    assert(flock(lock, LOCK_UN) == 0 && close(lock) == 0);
    waitTransferSize(app, blockedTarget + "/blocked.txt", 7, 5000000000LL);
    waitTransferWindow(app, "Copy Files", false, 5000000000LL);
    puts("PASS: transfers wait for locked ancestor folders while unrelated destinations continue");

    const FXString changedTarget = fixture + "/changed destination";
    assert(mkdir(changedTarget.text(), 0700) == 0);
    writeConflictFile(source + "/destination-change.txt", "safe");
    lock = lockTransferPath(changedTarget);
    assert(xf_startTransfer(explorer, COPY, {TransferItem(source + "/destination-change.txt", changedTarget)}));
    waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    pumpTransferEvents(app, 300000000LL);
    assert(rename(changedTarget.text(), (changedTarget + "-moved").text()) == 0);
    assert(mkdir(changedTarget.text(), 0700) == 0);
    assert(flock(lock, LOCK_UN) == 0 && close(lock) == 0);
    acknowledgeTransferFailure(app, "Transfer destination changed", "Copy Files", "destination-replaced");
    assert(!FXStat::exists(changedTarget + "/destination-change.txt") &&
           !FXStat::exists(changedTarget + "-moved/destination-change.txt") &&
           FXStat::isFile(source + "/destination-change.txt"));

    const FXString recreatedTarget = fixture + "/recreated destination";
    assert(mkdir(recreatedTarget.text(), 0700) == 0);
    writeConflictFile(source + "/destination-recreated.txt", "safe");
    lock = lockTransferPath(recreatedTarget);
    assert(xf_startTransfer(explorer, COPY, {TransferItem(source + "/destination-recreated.txt", recreatedTarget)}));
    waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    pumpTransferEvents(app, 300000000LL);
    assert(rmdir(recreatedTarget.text()) == 0 && mkdir(recreatedTarget.text(), 0700) == 0);
    assert(flock(lock, LOCK_UN) == 0 && close(lock) == 0);
    acknowledgeTransferFailure(app, "Transfer destination changed", "Copy Files");
    assert(!FXStat::exists(recreatedTarget + "/destination-recreated.txt") &&
           FXStat::isFile(source + "/destination-recreated.txt"));

    const FXString linkTargetA = fixture + "/link target A";
    const FXString linkTargetB = fixture + "/link target B";
    const FXString targetLink = fixture + "/target link";
    assert(mkdir(linkTargetA.text(), 0700) == 0 && mkdir(linkTargetB.text(), 0700) == 0);
    assert(symlink(linkTargetA.text(), targetLink.text()) == 0);
    const FXString linkSource = source + "/link-destination-change.txt";
    writeConflictFile(linkSource, "preserve link source");
    lock = lockTransferPath(linkTargetA);
    assert(xf_startTransfer(explorer, MOVE, {TransferItem(linkSource, targetLink)}));
    waitTransferWindow(app, "Move Files", true, 3000000000LL);
    pumpTransferEvents(app, 300000000LL);
    assert(unlink(targetLink.text()) == 0 && symlink(linkTargetB.text(), targetLink.text()) == 0);
    assert(flock(lock, LOCK_UN) == 0 && close(lock) == 0);
    acknowledgeTransferFailure(app, "Transfer destination changed", "Move Files");
    assert(readConflictFile(linkSource) == "preserve link source" &&
           !FXStat::exists(linkTargetA + "/link-destination-change.txt") &&
           !FXStat::exists(linkTargetB + "/link-destination-change.txt"));
    puts("PASS: queued transfers reject replaced destination directories and retargeted symlinks");

    const FXString changedSource = source + "/source-change.txt";
    writeConflictFile(changedSource, "original source");
    lock = lockTransferPath(target);
    assert(xf_startTransfer(explorer, MOVE, {TransferItem(changedSource, target)}));
    waitTransferWindow(app, "Move Files", true, 3000000000LL);
    pumpTransferEvents(app, 300000000LL);
    assert(rename(changedSource.text(), (changedSource + ".saved").text()) == 0);
    writeConflictFile(changedSource, "replacement source");
    assert(flock(lock, LOCK_UN) == 0 && close(lock) == 0);
    acknowledgeTransferFailure(app, "Transfer source changed", "Move Files", "source-replaced");
    assert(readConflictFile(changedSource) == "replacement source" &&
           readConflictFile(changedSource + ".saved") == "original source" &&
           !FXStat::exists(target + "/source-change.txt"));

    const FXString recreatedSource = source + "/source-recreated.txt";
    writeConflictFile(recreatedSource, "original source");
    lock = lockTransferPath(target);
    assert(xf_startTransfer(explorer, MOVE, {TransferItem(recreatedSource, target)}));
    waitTransferWindow(app, "Move Files", true, 3000000000LL);
    pumpTransferEvents(app, 300000000LL);
    assert(unlink(recreatedSource.text()) == 0);
    usleep(20000);
    writeConflictFile(recreatedSource, "replacement source");
    assert(flock(lock, LOCK_UN) == 0 && close(lock) == 0);
    acknowledgeTransferFailure(app, "Transfer source changed", "Move Files");
    assert(readConflictFile(recreatedSource) == "replacement source" &&
           !FXStat::exists(target + "/source-recreated.txt"));
    puts("PASS: a queued move refuses a replaced source without deleting either file");

    const FXString firstMove = source + "/first-slow-move.bin";
    const FXString laterMove = source + "/later-move.txt";
    makeSlowTransferFile(firstMove, 8 * 1024 * 1024);
    writeConflictFile(laterMove, "original later source");
    setenv("SWORDFISH_TEST_SLOW_FILE", firstMove.text(), 1);
    setenv("SWORDFISH_TEST_CROSS_DEVICE", firstMove.text(), 1);
    assert(xf_startTransfer(explorer, MOVE,
                            {TransferItem(firstMove, target), TransferItem(laterMove, target)}));
    waitTransferWindow(app, "Move Files", true, 3000000000LL);
    FXTime firstMoveDeadline = FXThread::time() + 5000000000LL;
    while (transferFileSize(target + "/first-slow-move.bin") <= 0 && FXThread::time() < firstMoveDeadline)
        pumpTransferEvents(app, 10000000LL);
    assert(transferFileSize(target + "/first-slow-move.bin") > 0);
    assert(rename(laterMove.text(), (laterMove + ".saved").text()) == 0);
    writeConflictFile(laterMove, "replacement later source");
    acknowledgeTransferFailure(app, "Transfer source changed", "Move Files");
    assert(!FXStat::exists(firstMove) && transferFileSize(target + "/first-slow-move.bin") == 8 * 1024 * 1024);
    assert(readConflictFile(laterMove) == "replacement later source" &&
           readConflictFile(laterMove + ".saved") == "original later source" &&
           !FXStat::exists(target + "/later-move.txt"));
    unsetenv("SWORDFISH_TEST_SLOW_FILE");
    unsetenv("SWORDFISH_TEST_CROSS_DEVICE");
    puts("PASS: moves recheck later source identities after earlier items finish");

    const FXString selfMove = source + "/self-move.txt";
    writeConflictFile(selfMove, "unchanged");
    assert(xf_startTransfer(explorer, MOVE, {TransferItem(selfMove, source)}));
    acknowledgeTransferFailure(app, "Error", "Move Files");
    assert(readConflictFile(selfMove) == "unchanged");
    const FXString selfFolder = source + "/self-folder";
    assert(mkdir(selfFolder.text(), 0700) == 0 && mkdir((selfFolder + "/child").text(), 0700) == 0);
    writeConflictFile(selfFolder + "/file.txt", "unchanged");
    assert(xf_startTransfer(explorer, MOVE, {TransferItem(selfFolder, selfFolder + "/child")}));
    acknowledgeTransferFailure(app, "Error", "Move Files");
    assert(readConflictFile(selfFolder + "/file.txt") == "unchanged" &&
           !FXStat::exists(selfFolder + "/child/self-folder"));
    puts("PASS: moving onto the source or into its own child is refused without data loss");

    const FXString detachedSource = source + "/parent-closed.bin";
    const off_t detachedSize = 8 * 1024 * 1024;
    makeSlowTransferFile(detachedSource, detachedSize);
    setenv("SWORDFISH_TEST_SLOW_FILE", detachedSource.text(), 1);
    fflush(stdout);
    pid_t parent = fork();
    assert(parent >= 0);
    if (parent == 0)
    {
        execl(execpath.text(), execpath.text(), "--test-transfer-parent-close", prefix.text(),
              detachedSource.text(), target.text(), static_cast<char*>(NULL));
        std::_Exit(127);
    }
    int parentStatus = 0;
    assert(waitpid(parent, &parentStatus, 0) == parent);
    assert(WIFEXITED(parentStatus) && WEXITSTATUS(parentStatus) == 0);
    waitTransferSize(app, target + "/parent-closed.bin", detachedSize, 8000000000LL);
    assert(FXStat::isFile(detachedSource));
    waitTransferWindow(app, "Copy Files", false, 5000000000LL);
    unsetenv("SWORDFISH_TEST_SLOW_FILE");
    puts("PASS: a transfer continues after its Swordfish parent process exits");

    const FXString cancelSource = source + "/cancel.bin";
    makeSlowTransferFile(cancelSource, slowSize);
    setenv("SWORDFISH_TEST_SLOW_FILE", cancelSource.text(), 1);
    assert(xf_startTransfer(explorer, COPY, {TransferItem(cancelSource, target)}));
    progress = waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    writeDeadline = FXThread::time() + 3000000000LL;
    while (transferFileSize(target + "/cancel.bin") <= 0 && FXThread::time() < writeDeadline)
        pumpTransferEvents(app, 10000000LL);
    assert(transferFileSize(target + "/cancel.bin") > 0);
    assert(XGetWindowAttributes(display, progress, &geometry));
    clickTransferWindow(app, progress, geometry.width - 150, geometry.height - 18);
    pumpTransferEvents(app, 400000000LL);
    captureTransferWindow(progress, "copy-cancelled");
    captureAlternateTransferWidth(app, progress, "copy-cancelled-narrow");
    waitTransferWindow(app, "Copy Files", false, 5000000000LL);
    assert(FXStat::isFile(cancelSource) && !FXStat::exists(target + "/cancel.bin"));
    unsetenv("SWORDFISH_TEST_SLOW_FILE");
    puts("PASS: cancelling an independent direct copy removes the incomplete destination and keeps the source");

    const FXString flatSource = source + "/many-flat-files";
    const FXString statMarker = fixture + "/stat-started";
    assert(mkdir(flatSource.text(), 0700) == 0);
    for (FXint i = 0; i < 100; ++i)
        writeConflictFile(flatSource + "/" + FXStringVal(i), "file");
    setenv("SWORDFISH_TEST_SLOW_STAT", flatSource.text(), 1);
    setenv("SWORDFISH_TEST_STAT_MARKER", statMarker.text(), 1);
    assert(xf_startTransfer(explorer, COPY, {TransferItem(flatSource, target)}));
    progress = waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    FXTime scanDeadline = FXThread::time() + 3000000000LL;
    while (!FXStat::isFile(statMarker) && FXThread::time() < scanDeadline)
        pumpTransferEvents(app, 10000000LL);
    assert(FXStat::isFile(statMarker));
    captureTransferWindow(progress, "copy-preparing");
    captureAlternateTransferWidth(app, progress, "copy-preparing-narrow", false);
    assert(XGetWindowAttributes(display, progress, &geometry));
    started = FXThread::time();
    clickTransferWindow(app, progress, geometry.width - 150, geometry.height - 18);
    pumpTransferEvents(app, 300000000LL);
    captureTransferWindow(progress, "copy-scan-cancelled");
    waitTransferWindow(app, "Copy Files", false, 5000000000LL);
    assert(FXThread::time() - started < 4500000000LL);
    assert(FXStat::isDirectory(flatSource) && !FXStat::exists(target + "/many-flat-files"));
    unsetenv("SWORDFISH_TEST_SLOW_STAT");
    unsetenv("SWORDFISH_TEST_STAT_MARKER");
    puts("PASS: cancellation remains responsive while scanning a large flat source folder");

    writeConflictFile(source + "/conflict.txt", "incoming");
    writeConflictFile(target + "/conflict.txt", "existing");
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    assert(xf_startTransfer(explorer, COPY, {TransferItem(source + "/conflict.txt", target)}));
    Window conflict = waitTransferWindow(app, "Name already exists", true, 3000000000LL);
    assert(XGetWindowAttributes(display, conflict, &geometry));
    captureTransferWindow(conflict, "copy-conflict");
    clickTransferWindow(app, conflict, geometry.width * 5 / 8, geometry.height - 27);
    waitTransferWindow(app, "Name already exists", false, 3000000000LL);
    progress = waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    pumpTransferEvents(app, 300000000LL);
    captureTransferWindow(progress, "copy-skipped");
    captureAlternateTransferWidth(app, progress, "copy-skipped-narrow");
    waitTransferWindow(app, "Copy Files", false, 5000000000LL);
    assert(readConflictFile(target + "/conflict.txt") == "existing");
    assert(readConflictFile(source + "/conflict.txt") == "incoming");
    puts("PASS: skipping an independent transfer conflict preserves both files");

    const FXString gioTools = fixture + "/gio tools";
    const FXString gioTarget = fixture + "/mtp:host=test";
    const FXString gioMarker = fixture + "/gio.pid";
    assert(mkdir(gioTools.text(), 0700) == 0);
    assert(mkdir(gioTarget.text(), 0700) == 0);
    const FXString gioScript = gioTools + "/gio";
    // MTP copies are always staged: "gio copy -T -i <src> <dst.part>" is followed by
    // "gio move -T <part> <dst>". The stand-in accepts those options and stays silent,
    // because any output makes the staged copy look unconfirmed.
    writeConflictFile(gioScript,
        "#!/bin/sh\n"
        "cmd=$1; shift\n"
        "case \"$cmd\" in copy|move) ;; *) exit 64 ;; esac\n"
        "while [ $# -gt 2 ] && [ \"${1#-}\" != \"$1\" ]; do shift; done\n"
        "case \"$SWORDFISH_TEST_GIO_MODE\" in\n"
        "  success) if [ \"$cmd\" = move ]; then /bin/mv \"$1\" \"$2\"; "
        "else /bin/cp \"$1\" \"$2\"; fi || exit $?; exit 0 ;;\n"
        "  failure) exit 42 ;;\n"
        "  slow) echo \"$$\" > \"$SWORDFISH_TEST_GIO_MARKER\"; trap '' TERM; /bin/sleep 15; "
        "/bin/cp \"$1\" \"$2\" ;;\n"
        "  noisy) echo \"$$\" > \"$SWORDFISH_TEST_GIO_MARKER\"; trap '' TERM; exec /usr/bin/yes diagnostic ;;\n"
        "  orphan) /bin/sh -c 'trap \"\" TERM; echo \"$$\" > \"$SWORDFISH_TEST_GIO_MARKER\"; "
        "/bin/sleep 15; /bin/cp \"$1\" \"$2\"' sh \"$1\" \"$2\" & wait ;;\n"
        "  *) exit 65 ;;\n"
        "esac\n");
    assert(chmod(gioScript.text(), 0700) == 0);
    const char* previousHostPath = getenv("SWORDFISH_HOST_PATH");
    const bool hadHostPath = previousHostPath != NULL;
    const FXString savedHostPath = hadHostPath ? previousHostPath : "";
    const FXString testHostPath = gioTools + ":/usr/bin:/bin";
    setenv("SWORDFISH_HOST_PATH", testHostPath.text(), 1);
    setenv("SWORDFISH_TEST_GIO_MARKER", gioMarker.text(), 1);
    setenv("SWORDFISH_TEST_GIO_MODE", "success", 1);
    writeConflictFile(source + "/gio-success.txt", "gio success");
    assert(xf_startTransfer(explorer, COPY, {TransferItem(source + "/gio-success.txt", gioTarget)}));
    waitTransferSize(app, gioTarget + "/gio-success.txt", 11, 5000000000LL);
    waitTransferWindow(app, "Copy Files", false, 5000000000LL);
    assert(readConflictFile(gioTarget + "/gio-success.txt") == "gio success");

    setenv("SWORDFISH_TEST_GIO_MODE", "slow", 1);
    writeConflictFile(source + "/gio-cancel.txt", "do not remove");
    assert(xf_startTransfer(explorer, COPY, {TransferItem(source + "/gio-cancel.txt", gioTarget)}));
    progress = waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    FXTime gioDeadline = FXThread::time() + 3000000000LL;
    while (transferFileSize(gioMarker) <= 0 && FXThread::time() < gioDeadline)
        pumpTransferEvents(app, 10000000LL);
    std::ifstream gioPidFile(gioMarker.text());
    long gioPid = -1;
    gioPidFile >> gioPid;
    assert(gioPid > 0);
    assert(XGetWindowAttributes(display, progress, &geometry));
    clickTransferWindow(app, progress, geometry.width - 55, geometry.height - 18);
    gioDeadline = FXThread::time() + 3000000000LL;
    while (transferProcessState(gioPid) != 'T' && FXThread::time() < gioDeadline)
        pumpTransferEvents(app, 10000000LL);
    assert(transferProcessState(gioPid) == 'T');
    clickTransferWindow(app, progress, geometry.width - 55, geometry.height - 18);
    gioDeadline = FXThread::time() + 3000000000LL;
    while (transferProcessState(gioPid) == 'T' && FXThread::time() < gioDeadline)
        pumpTransferEvents(app, 10000000LL);
    assert(transferProcessState(gioPid) != 'T' && transferProcessState(gioPid) != 0);
    clickTransferWindow(app, progress, geometry.width - 150, geometry.height - 18);
    pumpTransferEvents(app, 250000000LL);
    captureTransferWindow(progress, "copy-cancelling");
    captureAlternateTransferWidth(app, progress, "copy-cancelling-narrow");
    waitTransferWindow(app, "Copy Files", false, 6000000000LL);
    assert(transferProcessState(gioPid) == 0);
    assert(FXStat::isFile(source + "/gio-cancel.txt") && !FXStat::exists(gioTarget + "/gio-cancel.txt"));
    puts("PASS: GIO copy uses exit status and pauses, resumes, and cancels its process group safely");

    assert(unlink(gioMarker.text()) == 0);
    writeConflictFile(source + "/gio-paused-cancel.txt", "do not remove");
    assert(xf_startTransfer(explorer, COPY, {TransferItem(source + "/gio-paused-cancel.txt", gioTarget)}));
    progress = waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    gioDeadline = FXThread::time() + 3000000000LL;
    while (transferFileSize(gioMarker) <= 0 && FXThread::time() < gioDeadline)
        pumpTransferEvents(app, 10000000LL);
    std::ifstream pausedPidFile(gioMarker.text());
    long pausedPid = -1;
    pausedPidFile >> pausedPid;
    assert(pausedPid > 0);
    assert(XGetWindowAttributes(display, progress, &geometry));
    clickTransferWindow(app, progress, geometry.width - 55, geometry.height - 18);
    gioDeadline = FXThread::time() + 3000000000LL;
    while (transferProcessState(pausedPid) != 'T' && FXThread::time() < gioDeadline)
        pumpTransferEvents(app, 10000000LL);
    assert(transferProcessState(pausedPid) == 'T');
    clickTransferWindow(app, progress, geometry.width - 150, geometry.height - 18);
    waitTransferWindow(app, "Copy Files", false, 6000000000LL);
    assert(transferProcessState(pausedPid) == 0);
    assert(FXStat::isFile(source + "/gio-paused-cancel.txt") &&
           !FXStat::exists(gioTarget + "/gio-paused-cancel.txt"));
    puts("PASS: cancelling a paused GIO copy resumes and stops its whole process group");

    assert(unlink(gioMarker.text()) == 0);
    setenv("SWORDFISH_TEST_GIO_MODE", "noisy", 1);
    writeConflictFile(source + "/gio-noisy-cancel.txt", "do not remove");
    assert(xf_startTransfer(explorer, COPY, {TransferItem(source + "/gio-noisy-cancel.txt", gioTarget)}));
    progress = waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    gioDeadline = FXThread::time() + 3000000000LL;
    while (transferFileSize(gioMarker) <= 0 && FXThread::time() < gioDeadline)
        pumpTransferEvents(app, 10000000LL);
    std::ifstream noisyPidFile(gioMarker.text());
    long noisyPid = -1;
    noisyPidFile >> noisyPid;
    assert(noisyPid > 0);
    assert(XGetWindowAttributes(display, progress, &geometry));
    clickTransferWindow(app, progress, geometry.width - 150, geometry.height - 18);
    waitTransferWindow(app, "Copy Files", false, 6000000000LL);
    assert(transferProcessState(noisyPid) == 0 &&
           FXStat::isFile(source + "/gio-noisy-cancel.txt") &&
           !FXStat::exists(gioTarget + "/gio-noisy-cancel.txt"));
    puts("PASS: cancelling remains responsive when a GIO command emits continuous output");

    assert(unlink(gioMarker.text()) == 0);
    setenv("SWORDFISH_TEST_GIO_MODE", "orphan", 1);
    writeConflictFile(source + "/gio-orphan.txt", "do not remove");
    assert(xf_startTransfer(explorer, COPY, {TransferItem(source + "/gio-orphan.txt", gioTarget)}));
    progress = waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    gioDeadline = FXThread::time() + 3000000000LL;
    while (transferFileSize(gioMarker) <= 0 && FXThread::time() < gioDeadline)
        pumpTransferEvents(app, 10000000LL);
    std::ifstream orphanPidFile(gioMarker.text());
    long orphanPid = -1;
    orphanPidFile >> orphanPid;
    assert(orphanPid > 0);
    assert(XGetWindowAttributes(display, progress, &geometry));
    clickTransferWindow(app, progress, geometry.width - 150, geometry.height - 18);
    waitTransferWindow(app, "Copy Files", false, 6000000000LL);
    const char orphanState = transferProcessState(orphanPid);
    assert(orphanState == 0 || orphanState == 'Z');
    assert(FXStat::isFile(source + "/gio-orphan.txt") && !FXStat::exists(gioTarget + "/gio-orphan.txt"));
    puts("PASS: cancelling GIO also stops descendants if the process-group leader exits first");

    setenv("SWORDFISH_TEST_GIO_MODE", "failure", 1);
    writeConflictFile(source + "/gio-failure.txt", "preserve");
    assert(xf_startTransfer(explorer, COPY, {TransferItem(source + "/gio-failure.txt", gioTarget)}));
    Window gioError = waitTransferWindow(app, "Error", true, 3000000000LL);
    assert(XGetWindowAttributes(display, gioError, &geometry));
    captureTransferWindow(gioError, "gio-error-dialog");
    clickTransferWindow(app, gioError, geometry.width - 55, geometry.height - 18);
    waitTransferWindow(app, "Error", false, 3000000000LL);
    pumpTransferEvents(app, 3500000000LL);
    progress = waitTransferWindow(app, "Copy Files", true, 1000000000LL);
    assert(XGetWindowAttributes(display, progress, &geometry));
    clickTransferWindow(app, progress, geometry.width - 55, geometry.height - 18);
    waitTransferWindow(app, "Copy Files", false, 3000000000LL);
    assert(FXStat::isFile(source + "/gio-failure.txt") && !FXStat::exists(gioTarget + "/gio-failure.txt"));
    if (hadHostPath) setenv("SWORDFISH_HOST_PATH", savedHostPath.text(), 1);
    else unsetenv("SWORDFISH_HOST_PATH");
    unsetenv("SWORDFISH_TEST_GIO_MARKER");
    unsetenv("SWORDFISH_TEST_GIO_MODE");
    puts("PASS: a GIO failure without diagnostic output remains visible and preserves the source");

    assert(xf_startTransfer(explorer, COPY, {TransferItem(source + "/missing.txt", target)}));
    Window error = waitTransferWindow(app, "Error", true, 3000000000LL);
    assert(XGetWindowAttributes(display, error, &geometry));
    clickTransferWindow(app, error, geometry.width - 55, geometry.height - 18);
    waitTransferWindow(app, "Error", false, 3000000000LL);
    pumpTransferEvents(app, 3500000000LL);
    progress = waitTransferWindow(app, "Copy Files", true, 1000000000LL);
    captureTransferWindow(progress, "copy-error");
    captureAlternateTransferWidth(app, progress, "copy-error-narrow");
    assert(XGetWindowAttributes(display, progress, &geometry));
    clickTransferWindow(app, progress, geometry.width - 55, geometry.height - 18);
    waitTransferWindow(app, "Copy Files", false, 3000000000LL);
    puts("PASS: failed independent transfers remain visible until explicitly closed");

    const FXString burst = source + "/many-notifications";
    assert(mkdir(burst.text(), 0700) == 0);
    for (FXint i = 0; i < 800; ++i)
        writeConflictFile(burst + "/item-" + FXStringVal(i), "data");
    assert(xf_startTransfer(explorer, COPY, {TransferItem(burst, target)}));
    waitTransferWindow(app, "Copy Files", true, 3000000000LL);
    FXTime burstDeadline = FXThread::time() + 15000000000LL;
    while (findTransferWindow(display, DefaultRootWindow(display), "Copy Files") &&
           FXThread::time() < burstDeadline)
        usleep(10000);
    assert(!findTransferWindow(display, DefaultRootWindow(display), "Copy Files"));
    assert(readConflictFile(target + "/many-notifications/item-799") == "data");
    {
        ErrorResponder unexpected(app);
        unexpected.start();
        pumpTransferEvents(app, 1000000000LL);
        assert(unexpected.shown == 0);
    }
    puts("PASS: a busy transfer reports completion correctly even while the parent is not processing events");

    left->getTabButtons()->restoreState(leftState);
    right->getTabButtons()->restoreState(rightState);
    leftList->setSortFunc(leftSort);
    rightList->setSortFunc(rightSort);
    leftList->scan(true);
    rightList->scan(true);
}

static int runTransferParentClose(char** argv)
{
    FXString prefix = argv[2], source = argv[3], target = argv[4];
    XFApp app("SwordfishParentExitTest", "SwordfishParentExitTest");
    int appArgc = 1;
    char* appArgv[] = {argv[0], NULL};
    app.init(appArgc, appArgv);
    homedir = FXSystem::getHomeDirectory();
    xdgconfighome = homedir + "/config";
    xdgdatahome = homedir + "/data";
    execpath = prefix + "/bin/swordfish";
    FXuint status;
    if (!loadAppIcons(&app, &status)) return 1;
    vector_FXString paths;
    paths.push_back(FXPath::directory(source));
    XFileExplorer* explorer = new XFileExplorer(&app, paths, -1);
    mainWindow = explorer;
    app.create();
    explorer->show();
    std::_Exit(xf_startTransfer(explorer, COPY, {TransferItem(source, target)}) ? 0 : 1);
}

class ColumnWidthsRegression : public FXObject
{
    PreferencesBox* preferences;
public:
    FXbool accept = false;
    FXbool automatic = false;
    void screenshot(const char* name)
    {
        FXApp* app = preferences->getApp();
        app->repaint();
        app->flush(true);
        Display* display = static_cast<Display*>(app->getDisplay());
        XWindowAttributes attributes;
        assert(XGetWindowAttributes(display, preferences->id(), &attributes) && attributes.map_state == IsViewable);
        captureTransferWindow(preferences->id(), name);
    }
    explicit ColumnWidthsRegression(PreferencesBox* box) : preferences(box)
    {
        if (getenv("SWORDFISH_TEST_TRANSFER_SCREENSHOTS"))
            for (const Theme& theme : preferences->Themes)
                if (theme.name == (getenv("SWORDFISH_TEST_COLUMNS_DARK") ? "Dark" : "Clearlooks"))
                {
                    theme.writeActive(preferences->getApp()->reg());
                    preferences->currTheme = theme;
                }
    }
    long handle(FXObject*, FXSelector, void*) override
    {
        preferences->widthPane->setCurrentItem(0);
        preferences->onCmdColumnPane(preferences->widthPane, 0, NULL);
        preferences->autoColumnWidths->setCheck(true);
        preferences->onCmdColumnWidths(NULL, 0, NULL);
        for (FXuint column = 0; column < NMAX_COLS; ++column)
            assert(!preferences->columnWidths[column]->isEnabled());
        preferences->autoColumnWidths->setCheck(false);
        preferences->columnWidths[0]->setValue(333);
        preferences->columnWidths[2]->setValue(91);
        preferences->columnWidths[8]->setValue(213);
        preferences->onCmdColumnWidths(NULL, 0, NULL);
        preferences->widthPane->setCurrentItem(1);
        preferences->onCmdColumnPane(preferences->widthPane, 0, NULL);
        preferences->autoColumnWidths->setCheck(false);
        preferences->columnWidths[1]->setValue(117);
        preferences->onCmdColumnWidths(NULL, 0, NULL);
        preferences->widthPane->setCurrentItem(0);
        preferences->onCmdColumnPane(preferences->widthPane, 0, NULL);
        assert(!preferences->autoColumnWidths->getCheck() && preferences->columnWidths[0]->getValue() == 333);
        for (FXuint column = 0; column < NMAX_COLS; ++column)
            assert(preferences->columnWidths[column]->isEnabled() && preferences->columnWidths[column]->getValue() >= 32);
        if (getenv("SWORDFISH_TEST_TRANSFER_SCREENSHOTS") && accept)
        {
            preferences->show(PLACEMENT_OWNER);
            preferences->selectCategory(PreferencesBox::FILE_LIST);
            FXTabBook* tabs = preferences->categories[PreferencesBox::FILE_LIST].tabs;
            for (FXWindow* child = tabs->getFirst(); child; child = child->getNext())
            {
                FXTabItem* tab = dynamic_cast<FXTabItem*>(child);
                if (tab && tab->getText() == "Column widths")
                    tabs->setCurrent(tabs->indexOfChild(child) / 2);
            }
            preferences->layout();
            pumpTransferEvents(*preferences->getApp(), 200000000LL);
            screenshot("column-widths-manual");
            preferences->autoColumnWidths->setCheck(true);
            preferences->onUpdColumnWidths(NULL, 0, NULL);
            pumpTransferEvents(*preferences->getApp(), 200000000LL);
            screenshot("column-widths-auto");
            preferences->autoColumnWidths->setCheck(false);
            preferences->onUpdColumnWidths(NULL, 0, NULL);
            preferences->resize(620, 440);
            preferences->layout();
            pumpTransferEvents(*preferences->getApp(), 200000000LL);
            screenshot("column-widths-narrow");
            preferences->autoColumnWidths->setCheck(true);
            preferences->onUpdColumnWidths(NULL, 0, NULL);
            pumpTransferEvents(*preferences->getApp(), 200000000LL);
            screenshot("column-widths-auto-narrow");
            preferences->autoColumnWidths->setCheck(false);
            preferences->onUpdColumnWidths(NULL, 0, NULL);
            checkPreferencesScrolling(*preferences->getApp(), preferences);
            FXScrollWindow* outer = NULL;
            for (FXWindow* child = preferences->getFirst(); child && !outer; child = child->getNext())
                outer = dynamic_cast<FXScrollWindow*>(child);
            assert(outer);
            outer->setPosition(-outer->getContentWidth(), -outer->getContentHeight());
            pumpTransferEvents(*preferences->getApp(), 200000000LL);
            screenshot("column-widths-narrow-bottom");
        }
        if (automatic)
        {
            preferences->autoColumnWidths->setCheck(true);
            preferences->onCmdColumnWidths(NULL, 0, NULL);
        }
        if (accept) preferences->onCmdAccept(NULL, 0, NULL);
        else preferences->onCmdCancel(NULL, 0, NULL);
        return 1;
    }
};

// Select Trash in Preferences > Column widths, edit its own widths and accept
class TrashWidthsRegression : public FXObject
{
    PreferencesBox* preferences;
public:
    FXbool checked = false;
    explicit TrashWidthsRegression(PreferencesBox* box) : preferences(box) {}
    static void applyScreenshotTheme(PreferencesBox& box, XFileExplorer* explorer)
    {
        for (const Theme& theme : box.Themes)
            if (theme.name == (getenv("SWORDFISH_TEST_COLUMNS_DARK") ? "Dark" : "Clearlooks"))
                explorer->applyTheme(theme);
    }
    static FXuint row(FXuint id) { return id - FileList::ID_COL_NAME; }
    FXint visibleRows(std::vector<FXString>* names = NULL)
    {
        FXint count = 0;
        for (FXuint column = 0; column < NMAX_COLS + 2; ++column)
        {
            assert(preferences->columnWidthLabels[column]->shown() == preferences->columnWidths[column]->shown());
            if (!preferences->columnWidths[column]->shown()) continue;
            ++count;
            if (names) names->push_back(preferences->columnWidthLabels[column]->getText());
        }
        return count;
    }
    void screenshot(const char* name)
    {
        FXApp* app = preferences->getApp();
        app->repaint();
        app->flush(true);
        captureTransferWindow(preferences->id(), name);
    }
    long handle(FXObject*, FXSelector, void*) override
    {
        assert(preferences->widthPane->getNumItems() == 3 && preferences->widthPane->getItemText(2) == "Trash");
        FXint leftName = preferences->paneManualWidths[0][0];
        preferences->widthPane->setCurrentItem(2);
        preferences->onCmdColumnPane(preferences->widthPane, 0, NULL);
        std::vector<FXString> names;
        assert(visibleRows(&names) == 5);
        assert(std::find(names.begin(), names.end(), "Trashed On") != names.end() &&
               std::find(names.begin(), names.end(), "Original Location") != names.end() &&
               std::find(names.begin(), names.end(), "Permissions") == names.end());
        assert(preferences->columnWidthsNote->getText().find("Trash") >= 0);
        // Folder columns keep their own pane selection
        assert(preferences->columnPane->getCurrentItem() < 2);
        preferences->autoColumnWidths->setCheck(false);
        preferences->columnWidths[row(FileList::ID_COL_NAME)]->setValue(301);
        preferences->columnWidths[row(FileList::ID_COL_ORIGPATH)]->setValue(333);
        preferences->columnWidths[row(FileList::ID_COL_DELDATE)]->setValue(177);
        preferences->onCmdColumnWidths(NULL, 0, NULL);
        preferences->widthPane->setCurrentItem(0);
        preferences->onCmdColumnPane(preferences->widthPane, 0, NULL);
        assert(visibleRows() == NMAX_COLS && preferences->columnWidths[0]->getValue() == leftName);
        preferences->widthPane->setCurrentItem(2);
        preferences->onCmdColumnPane(preferences->widthPane, 0, NULL);
        assert(!preferences->autoColumnWidths->getCheck() &&
               preferences->columnWidths[row(FileList::ID_COL_NAME)]->getValue() == 301 &&
               preferences->columnWidths[row(FileList::ID_COL_DELDATE)]->getValue() == 177);
        if (getenv("SWORDFISH_TEST_TRANSFER_SCREENSHOTS"))
        {
            preferences->show(PLACEMENT_OWNER);
            preferences->selectCategory(PreferencesBox::FILE_LIST);
            FXTabBook* tabs = preferences->categories[PreferencesBox::FILE_LIST].tabs;
            for (FXWindow* child = tabs->getFirst(); child; child = child->getNext())
            {
                FXTabItem* tab = dynamic_cast<FXTabItem*>(child);
                if (tab && tab->getText() == "Column widths") tabs->setCurrent(tabs->indexOfChild(child) / 2);
            }
            preferences->layout();
            pumpTransferEvents(*preferences->getApp(), 200000000LL);
            screenshot("trash-widths");
            preferences->resize(620, 440);
            preferences->layout();
            pumpTransferEvents(*preferences->getApp(), 200000000LL);
            screenshot("trash-widths-narrow");
        }
        checked = true;
        preferences->onCmdAccept(NULL, 0, NULL);
        return 1;
    }
};

static void captureOnePanel(FXApp& app, XFileExplorer* explorer, const char* name)
{
    const FXbool tree = explorer->getDirPanel()->shown(), two = explorer->getRightPanel()->shown();
    const FXuint previous = tree ? (two ? XFileExplorer::ID_SHOW_FOLDERS_TWO_PANELS : XFileExplorer::ID_SHOW_FOLDERS_ONE_PANEL)
                                 : (two ? XFileExplorer::ID_SHOW_TWO_PANELS : XFileExplorer::ID_SHOW_ONE_PANEL);
    const FXint x = explorer->getX(), y = explorer->getY(), w = explorer->getWidth(), h = explorer->getHeight();
    explorer->handle(NULL, FXSEL(SEL_COMMAND, XFileExplorer::ID_SHOW_ONE_PANEL), NULL);
    explorer->position(0, 0, 1240, 600);
    explorer->raise();
    pumpTransferEvents(app, 300000000LL);
    // Update handlers retitle the panel menus; lay out afterwards so the menu bar has no stale gap
    app.forceRefresh();
    explorer->layout();
    pumpTransferEvents(app, 100000000LL);
    app.repaint();
    app.flush(true);
    captureTransferWindow(explorer->id(), name);
    explorer->handle(NULL, FXSEL(SEL_COMMAND, previous), NULL);
    explorer->position(x, y, w, h);
    pumpTransferEvents(app, 100000000LL);
    assert(explorer->getDirPanel()->shown() == tree && explorer->getRightPanel()->shown() == two);
}

static int vanishedRequestorErrors = 0;

static int countVanishedRequestorErrors(Display*, XErrorEvent* error)
{
    if (error->error_code == BadWindow) ++vanishedRequestorErrors;
    return 0;
}

// Another client may ask for our clipboard and close its window before we answer
static void checkVanishedSelectionRequestor(FXApp& app)
{
    Display* display = (Display*)app.getDisplay();
    FXMainWindow owner(&app, "clipboard owner", NULL, NULL, DECOR_NONE, 0, 0, 10, 10);
    owner.create();
    FXDragType types[] = {FXWindow::stringType, FXWindow::textType};
    assert(owner.acquireClipboard(types, 2));
    // FOX stamps ownership with its last event time, which the server may treat as stale
    const Atom ownedClipboard = XInternAtom(display, "CLIPBOARD", False);
    XSetSelectionOwner(display, ownedClipboard, owner.id(), CurrentTime);
    assert(XGetSelectionOwner(display, ownedClipboard) == owner.id());
    Display* other = XOpenDisplay(DisplayString(display));
    assert(other);
    const Atom clipboard = XInternAtom(other, "CLIPBOARD", False), targets = XInternAtom(other, "TARGETS", False);
    const Atom utf8 = XInternAtom(other, "UTF8_STRING", False), property = XInternAtom(other, "SFM_PROBE", False);
    for (Atom target : {targets, utf8, (Atom)XA_STRING})
    {
        Window requestor = XCreateSimpleWindow(other, DefaultRootWindow(other), 0, 0, 1, 1, 0, 0, 0);
        XConvertSelection(other, clipboard, target, property, requestor, CurrentTime);
        XDestroyWindow(other, requestor);
    }
    XSync(other, False);
    XCloseDisplay(other);
    XSync(display, False);
    XErrorHandler previous = XSetErrorHandler(countVanishedRequestorErrors);
    // Earlier checks can leave thousands of events queued; drain them so the requests are answered
    for (int i = 0; i < 2000 && XPending(display) > 0; ++i)
        for (int j = 0; j < 50; ++j) app.runOneEvent(false);
    for (int i = 0; i < 20; ++i)
    {
        app.runOneEvent(false);
        usleep(2000);
    }
    XSync(display, False);
    // Answering must restore whichever handler was installed before
    assert(XSetErrorHandler(previous) == countVanishedRequestorErrors);
    owner.releaseClipboard();
    assert(vanishedRequestorErrors == 0);
    puts("PASS: clipboard requests from a client that has already closed its window are answered without X errors");
}

static void checkTrashColumnWidths(FXApp& app, XFileExplorer* explorer)
{
    FilePanel* panel = explorer->getLeftPanel();
    FileList* list = panel->getList();
    TabButtons::State saved = panel->getTabButtons()->saveState();
    FXString folder = list->getDirectory();
    FXString trash = xf_trashdatahome() + PATHSEPSTRING TRASHFILESPATH;
    assert(system(("mkdir -p " + xf_quote(trash)).text()) == 0);
    writeConflictFile(trash + "/trashed-width-check.txt", "trash");
    FXbool leftDefault = app.reg().existingEntry("LEFT PANEL", "column_modedefault");
    FXString leftMode = app.reg().readStringEntry("LEFT PANEL", "column_modedefault", "");
    FileList::ColumnSizing folderSizing = list->getColumnSizing();
    folderSizing.mode = FileList::ColumnSizing::MANUAL;
    folderSizing.widths[FileList::ID_COL_NAME] = 222;
    list->setColumnSizing(folderSizing);

    const FXbool screenshots = getenv("SWORDFISH_TEST_TRANSFER_SCREENSHOTS") != NULL;
    const std::vector<FXString> samples = {trash + "/large-trashed-archive.tar", folder + "/size-sample-large.bin",
                                           folder + "/size-sample-small.txt"};
    if (screenshots)
        for (size_t i = 0; i < samples.size(); ++i)
            writeConflictFile(samples[i], FXString('x', i == 2 ? 42 : 1234567 / (FXint)(i + 1)).text());
    PreferencesBox preferences(explorer);
    Theme originalTheme = Theme::current(&app);
    if (screenshots) TrashWidthsRegression::applyScreenshotTheme(preferences, explorer);
    preferences.create();
    TrashWidthsRegression driver(&preferences);
    app.addTimeout(&driver, 1, 10);
    preferences.execute(PLACEMENT_OWNER);
    assert(driver.checked);
    assert(app.reg().readUnsignedEntry("TRASH COLUMNS", "column_modedefault", 0) == FileList::ColumnSizing::MANUAL);
    assert(app.reg().readUnsignedEntry("TRASH COLUMNS",
                                       ("widthdefault_" + FXStringVal(FileList::ID_COL_DELDATE)).text(), 0) == 177);
    assert(app.reg().existingEntry("LEFT PANEL", "column_modedefault") == leftDefault &&
           FXString(app.reg().readStringEntry("LEFT PANEL", "column_modedefault", "")) == leftMode);

    list->setDirectory(trash);
    list->scan(true);
    list->layout();
    assert(list->getNumHeaders() == 5);
    assert(list->getHeaderSize(list->getHeaderIndex(FileList::ID_COL_NAME)) == 301);
    assert(list->getHeaderSize(list->getHeaderIndex(FileList::ID_COL_ORIGPATH)) == 333);
    assert(list->getHeaderSize(list->getHeaderIndex(FileList::ID_COL_DELDATE)) == 177);
    if (screenshots)
    {
        preferences.hide();
        captureOnePanel(app, explorer, "trash-list");
    }
    // Resizing a Trash column leaves the folder widths alone
    list->setHeaderSize(0, 288);
    list->onHeaderChanged(NULL, 0, NULL);
    list->onConfigure(NULL, 0, NULL);
    assert(list->getHeaderSize(0) == 288);
    assert(list->getColumnSizing().widths[FileList::ID_COL_NAME] == 222);
    // Re-applying folder widths (as Preferences does for every tab) leaves Trash headers alone
    list->setColumnSizing(folderSizing);
    assert(list->getHeaderSize(0) == 288);
    list->setDirectory(folder);
    list->scan(true);
    list->layout();
    assert(list->getHeaderIndex(FileList::ID_COL_DELDATE) < 0 && list->getHeaderSize(0) == 222);
    if (screenshots)
    {
        captureOnePanel(app, explorer, "size-left-aligned");
        explorer->applyTheme(originalTheme);
    }

    app.reg().deleteSection("TRASH COLUMNS");
    assert(unlink((trash + "/trashed-width-check.txt").text()) == 0);
    if (screenshots)
        for (const FXString& sample : samples) assert(unlink(sample.text()) == 0);
    panel->getTabButtons()->restoreState(saved);
    puts("PASS: Preferences offers Trash column widths; they apply when a panel opens Trash and stay separate from folder widths");
}

static void checkColumnWidthPreferences(FXApp& app, XFileExplorer* explorer, const FXString& fixture)
{
    FileList* left = explorer->getLeftPanel()->getList();
    FileList* right = explorer->getRightPanel()->getList();
    TabButtons::State leftTabs = explorer->getLeftPanel()->getTabButtons()->saveState();
    TabButtons::State rightTabs = explorer->getRightPanel()->getTabButtons()->saveState();
    FileList::ColumnSizing original = left->getColumnSizing();
    FileList::ColumnSizing originalRight = right->getColumnSizing();
    const std::vector<FXuint> leftLayout = left->getColumnLayout(), rightLayout = right->getColumnLayout();
    FXString longest;
    for (int i = 0; i < 180; ++i) longest += "W";
    FXString folder = fixture + "/widths";
    assert(mkdir(folder.text(), 0700) == 0);
    writeConflictFile(folder + "/" + longest, "long");
    writeConflictFile(folder + "/short.txt", "short");
    left->setDirectory(folder);
    right->setDirectory(folder);
    std::vector<FXuint> columns;
    for (FXuint i = 0; i < NMAX_COLS; ++i) columns.push_back(FileList::ID_COL_NAME + i);
    left->setColumnLayout(columns);
    right->setColumnLayout(columns);
    right->moveColumn(2, 1);
    FileList::ColumnSizing automatic = left->getColumnSizing();
    automatic.mode = FileList::ColumnSizing::AUTO_FIT;
    left->setColumnSizing(automatic);
    left->layout();
    FXint widest = left->getHeaderSize(0);
    assert(widest > 1000 && widest >= left->getFont()->getTextWidth(longest.text(), longest.length()));
    for (FXint column = 0; column < left->getNumHeaders(); ++column)
    {
        for (FXint item = 0; item < left->getNumItems(); ++item)
        {
            FXString text = left->getItemText(item).section('\t', column);
            assert(left->getHeaderSize(column) >= left->getFont()->getTextWidth(text.text(), text.length()));
        }
    }
    assert(unlink((folder + "/" + longest).text()) == 0);
    left->scan(true);
    left->layout();
    assert(left->getHeaderSize(0) < widest);
    left->onConfigure(NULL, 0, NULL);
    left->onConfigure(NULL, 0, NULL);
    FileList::ColumnSizing legacy = left->getColumnSizing();
    legacy.mode = FileList::ColumnSizing::LEGACY;
    left->setColumnSizing(legacy);
    left->setHeaderSize(0, 400);
    left->onHeaderChanged(NULL, 0, NULL);
    left->autosizeNameHeader();
    FXint legacyFit = left->getHeaderSize(0);
    assert(legacyFit < 400);
    left->onConfigure(NULL, 0, NULL);
    assert(left->getHeaderSize(0) == legacyFit);
    left->setColumnSizing(automatic);
    TabButtons* tabs = explorer->getLeftPanel()->getTabButtons();
    FXuint autoTab = tabs->getCurrentTab();
    tabs->addTab(folder);
    FXuint legacyTab = tabs->getCurrentTab();
    tabs->addTab(folder);
    FXuint preservedManualTab = tabs->getCurrentTab();
    FileList::ColumnSizing existingManual = left->getColumnSizing();
    existingManual.mode = FileList::ColumnSizing::MANUAL;
    existingManual.widths[FileList::ID_COL_NAME] = 411;
    left->setColumnSizing(existingManual);
    tabs->onUpdCurrentTab(tabs, 0, NULL);
    TabButtons* rightTabButtons = explorer->getRightPanel()->getTabButtons();
    FileList::ColumnSizing existingRight = right->getColumnSizing();
    existingRight.mode = FileList::ColumnSizing::MANUAL;
    existingRight.widths[FileList::ID_COL_SIZE] = 73;
    right->setColumnSizing(existingRight);
    rightTabButtons->onUpdCurrentTab(rightTabButtons, 0, NULL);
    BookmarksList* bookmarks = explorer->getDirPanel()->getBookmarksList();
    FXString earlyBookmark = "Column widths before preferences", earlyIcon, earlyFolder = fixture + "/widths-early";
    assert(mkdir(earlyFolder.text(), 0700) == 0);
    assert(bookmarks->appendBookmark(earlyBookmark, earlyFolder, earlyIcon, &automatic) == 1);

    PreferencesBox preferences(explorer);
    preferences.create();
    ColumnWidthsRegression driver(&preferences);
    app.addTimeout(&driver, 1, 10);
    preferences.execute(PLACEMENT_OWNER);
    assert(!app.reg().existingEntry("LEFT PANEL", "column_modedefault"));
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::MANUAL &&
           left->getHeaderSize(0) == 411);
    FileList::ColumnSizing existingLeft = left->getColumnSizing();
    existingRight = right->getColumnSizing();
    assert(existingRight.mode == FileList::ColumnSizing::MANUAL &&
           right->getHeaderSize(right->getHeaderIndex(FileList::ID_COL_SIZE)) == 73);
    driver.accept = true;
    app.addTimeout(&driver, 1, 10);
    preferences.execute(PLACEMENT_OWNER);
    assert(left->getColumnSizing().mode == existingLeft.mode &&
           left->getHeaderSize(0) == static_cast<FXint>(existingLeft.widths[FileList::ID_COL_NAME]));
    assert(right->getColumnSizing().mode == existingRight.mode &&
           right->getHeaderSize(right->getHeaderIndex(FileList::ID_COL_SIZE)) ==
               static_cast<FXint>(existingRight.widths[FileList::ID_COL_SIZE]));
    tabs->setCurrentTab(autoTab);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::AUTO_FIT);
    tabs->setCurrentTab(legacyTab);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::LEGACY);
    tabs->setCurrentTab(preservedManualTab);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::MANUAL && left->getHeaderSize(0) == 411);
    tabs->addTab(folder);
    FXuint defaultManualTab = tabs->getCurrentTab();
    rightTabButtons->addTab(folder);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::MANUAL &&
           right->getColumnSizing().mode == FileList::ColumnSizing::MANUAL);
    assert(left->getHeaderSize(0) == 333 && left->getHeaderSize(left->getHeaderIndex(FileList::ID_COL_TYPE)) == 91);
    assert(right->getHeaderSize(right->getHeaderIndex(FileList::ID_COL_SIZE)) == 117);
    left->moveColumn(2, 1);
    left->layout();
    assert(left->getHeaderSize(left->getHeaderIndex(FileList::ID_COL_TYPE)) == 91);
    std::vector<FXuint> hidden = left->getColumnLayout();
    left->setHeaderSize(left->getHeaderIndex(FileList::ID_COL_LINK), 229);
    hidden.erase(std::find(hidden.begin(), hidden.end(), FileList::ID_COL_LINK));
    left->setColumnLayout(hidden);
    hidden.push_back(FileList::ID_COL_LINK);
    left->setColumnLayout(hidden);
    assert(left->getHeaderSize(left->getHeaderIndex(FileList::ID_COL_LINK)) == 229);
    left->setHeaderSize(0, 357);
    left->onHeaderChanged(NULL, 0, NULL);
    assert(left->getHeaderSize(0) == 357);
    explorer->resize(700, 500);
    left->onConfigure(NULL, 0, NULL);
    assert(left->getHeaderSize(0) == 357);
    tabs->setCurrentTab(autoTab);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::AUTO_FIT && left->getHeaderSize(0) != 333);
    tabs->setCurrentTab(defaultManualTab);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::MANUAL && left->getHeaderSize(0) == 357);
    assert(left->getHeaderSize(left->getHeaderIndex(FileList::ID_COL_LINK)) == 229);
    tabs->addTab(folder);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::MANUAL && left->getHeaderSize(0) == 333);
    left->setListStyle(ICONLIST_BIG_ICONS);
    left->layout();
    left->setListStyle(ICONLIST_DETAILED);
    left->layout();
    assert(left->getHeaderSize(0) == 333);
    driver.automatic = true;
    app.addTimeout(&driver, 1, 10);
    preferences.execute(PLACEMENT_OWNER);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::MANUAL && left->getHeaderSize(0) == 333);
    tabs->setCurrentTab(defaultManualTab);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::MANUAL && left->getHeaderSize(0) == 357);
    tabs->addTab(folder);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::AUTO_FIT && left->getHeaderSize(0) != 333);
    assert(right->getColumnSizing().mode == FileList::ColumnSizing::MANUAL &&
           right->getHeaderSize(right->getHeaderIndex(FileList::ID_COL_SIZE)) == 117);
    driver.automatic = false;
    app.addTimeout(&driver, 1, 10);
    preferences.execute(PLACEMENT_OWNER);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::AUTO_FIT && left->getHeaderSize(0) != 333);
    tabs->addTab(folder);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::MANUAL && left->getHeaderSize(0) == 333);
    FXString bookmarkName = "Column widths regression", bookmarkIcon;
    assert(bookmarks->appendBookmark(bookmarkName, folder, bookmarkIcon) == 1);
    left->setColumnSizing(automatic);
    bookmarks->setBookmark(bookmarkName);
    explorer->getDirPanel()->onCmdGotoBookmark(NULL, 0, NULL);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::MANUAL && left->getHeaderSize(0) == 333);
    left->setColumnSizing(automatic);
    FXString renamed = "Renamed column widths";
    assert(bookmarks->modifyBookmark(bookmarkName, renamed, bookmarkIcon, bookmarkIcon, folder) == 1);
    bookmarks->restoreColumnSizing(renamed, left);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::MANUAL && left->getHeaderSize(0) == 333);
    left->setColumnSizing(automatic);
    explorer->getDirPanel()->onCmdOpenBookmarkNewTab(NULL, 0, NULL);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::MANUAL && left->getHeaderSize(0) == 333);
    tabs->setCurrentTab(autoTab);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::AUTO_FIT);
    tabs->saveTabs("LEFT TABS");
    explorer->getRightPanel()->getTabButtons()->saveTabs("RIGHT TABS");
    app.reg().writeUnsignedEntry("OPTIONS", "restore_tabs", true);
    assert(app.reg().write());
    explorer->saveConfig();
    app.reg().writeUnsignedEntry("LEFT TABS", "test_count", tabs->getNumActiveTabs());
    app.reg().writeUnsignedEntry("RIGHT TABS", "test_count", explorer->getRightPanel()->getTabButtons()->getNumActiveTabs());
    assert(app.reg().write());
    assert(app.reg().unparseFile(fixture + "/columns-expected.rc"));
    pid_t child = fork();
    assert(child >= 0);
    if (!child)
    {
        setenv("SWORDFISH_TEST_COLUMNS_RESTORE", "1", 1);
        execl("/proc/self/exe", "swordfish-columns-test", FXPath::directory(FXPath::directory(execpath)).text(),
              fixture.text(), (char*)NULL);
        _exit(127);
    }
    int childStatus;
    assert(waitpid(child, &childStatus, 0) == child && WIFEXITED(childStatus) && WEXITSTATUS(childStatus) == 0);
    bookmarks->removeItem(renamed);
    left->setColumnSizing(automatic);
    bookmarks->restoreColumnSizing(renamed, left);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::AUTO_FIT);
    tabs->setCurrentTab(preservedManualTab);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::MANUAL);
    bookmarks->restoreColumnSizing(earlyBookmark, left);
    assert(left->getColumnSizing().mode == FileList::ColumnSizing::AUTO_FIT && left->getHeaderSize(0) != 333);
    bookmarks->removeItem(earlyBookmark);
    FXSettings saved;
    FXString filename = xdgconfighome + "/swordfish/" + app.getAppName() + "rc";
    assert(saved.parseFile(filename, true));
    assert(FileList::loadColumnSizing(saved, "LEFT PANEL", "default", original).widths[FileList::ID_COL_NAME] == 333 &&
           FileList::loadColumnSizing(saved, "RIGHT PANEL", "default", originalRight).widths[FileList::ID_COL_SIZE] == 117);
    for (const char* section : {"LEFT PANEL", "RIGHT PANEL"})
    {
        app.reg().deleteEntry(section, "column_modedefault");
        for (FXuint column = 0; column < NMAX_COLS; ++column)
            app.reg().deleteEntry(section, ("widthdefault_" + FXStringVal(FileList::ID_COL_NAME + column)).text());
    }
    left->setColumnLayout(leftLayout);
    right->setColumnLayout(rightLayout);
    explorer->getLeftPanel()->getTabButtons()->restoreState(leftTabs);
    explorer->getRightPanel()->getTabButtons()->restoreState(rightTabs);
    left->setColumnSizing(original);
    right->setColumnSizing(originalRight);
    puts("PASS: automatic/manual defaults affect only new tabs in the selected pane; existing tab modes and widths, bookmarks and fresh-process restoration are preserved; Cancel changes nothing");
}

static void checkDefaultDrops(FXApp& app, XFileExplorer* explorer, const FXString& fixture)
{
    class LayoutTimer : public FXObject
    {
        FXApp& app;
    public:
        explicit LayoutTimer(FXApp& application) : app(application) {}
        long handle(FXObject*, FXSelector, void*) override { app.stopModal(1); return 1; }
    } timer(app);
    class DropConfirmation : public FXObject
    {
        FXApp& app;
        FXString title;
    public:
        FXbool seen = false;
        DropConfirmation(FXApp& application, const FXString& expected) : app(application), title(expected) {}
        long handle(FXObject*, FXSelector, void*) override
        {
            InputDialog* dialog = dynamic_cast<InputDialog*>(app.getModalWindow());
            if (!dialog) { app.addTimeout(this, 1, 10); return 1; }
            assert(dialog->getTitle() == title);
            seen = true;
            app.repaint();
            captureTransferWindow(dialog->id(), ("drop-confirm-" + title).text());
            dialog->handle(this, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            return 1;
        }
    };
    typedef int (*FakeButton)(Display*, unsigned int, Bool, unsigned long);
    typedef int (*FakeKey)(Display*, unsigned int, Bool, unsigned long);
    void* library = dlopen("libXtst.so.6", RTLD_NOW | RTLD_LOCAL);
    assert(library);
    FakeButton button = reinterpret_cast<FakeButton>(dlsym(library, "XTestFakeButtonEvent"));
    FakeKey key = reinterpret_cast<FakeKey>(dlsym(library, "XTestFakeKeyEvent"));
    assert(button && key);
    Display* display = static_cast<Display*>(app.getDisplay());
    FilePanel* left = explorer->getLeftPanel();
    FilePanel* right = explorer->getRightPanel();
    TabButtons::State leftSaved = left->getTabButtons()->saveState();
    TabButtons::State rightSaved = right->getTabButtons()->saveState();
    FXString source = fixture + "/drag-source", local = fixture + "/drag-target";
    assert(mkdir(source.text(), 0700) == 0 && mkdir(local.text(), 0700) == 0);
    const char* other = getenv("SWORDFISH_TEST_SECOND_DIR");
    struct stat from, to;
    assert(other && stat(source.text(), &from) == 0 && stat(other, &to) == 0 && from.st_dev != to.st_dev);
    FXRegistry& settings = app.reg();
    FXuint ask = settings.readUnsignedEntry("OPTIONS", "ask_before_copy", true);
    FXuint confirm = settings.readUnsignedEntry("OPTIONS", "confirm_drag_and_drop", true);
    for (FXint test = 0; test < 16; ++test)
    {
        FXint scenario = test % 7;
        FXbool tabDrop = test >= 7;
        FXbool asking = scenario >= 5;
        settings.writeUnsignedEntry("OPTIONS", "ask_before_copy", asking);
        settings.writeUnsignedEntry("OPTIONS", "confirm_drag_and_drop", false);
        FXbool across = scenario == 1 || scenario == 3 || scenario == 6;
        FXbool control = scenario == 2 || scenario == 4;
        FXbool shift = scenario == 3 || scenario == 4;
        FXbool moving = scenario == 0 || scenario == 3 || scenario == 5;
        DropConfirmation prompt(app, moving ? "Move" : "Copy");
        FXString target = across ? FXString(other) : local;
        FXString name = "drag-fixture-" + FXStringVal(test) + ".txt";
        writeConflictFile(source + "/" + name, "drag content");
        left->navigatePane(source);
        FXWindow* dropWidget = right->getList();
        if (tabDrop)
        {
            TabButtons* tabs = right->getTabButtons();
            tabs->restoreState(rightSaved);
            right->navigatePane(source);
            FXuint previous = tabs->getCurrentTab();
            tabs->addTab(target);
            FXuint tab = tabs->getCurrentTab();
            tabs->setCurrentTab(previous);
            FXWindow* frame = tabs->childAtIndex(tab);
            assert(frame && frame->getFirst());
            dropWidget = frame->getFirst();
        }
        else right->navigatePane(target);
        left->getList()->handle(NULL, FXSEL(SEL_COMMAND, FileList::ID_REFRESH), NULL);
        right->getList()->handle(NULL, FXSEL(SEL_COMMAND, FileList::ID_REFRESH), NULL);
        app.addTimeout(&timer, 1, 200);
        app.runModal();
        captureTransferWindow(explorer->id(), ("drop-" + FXStringVal(test) + "-before").text());
        FileList* list = left->getList();
        FXint item = -1;
        for (FXint i = 0; i < list->getNumItems(); ++i)
            if (list->getItemFilename(i) == name) item = i;
        assert(item >= 0);
        list->killSelection();
        list->selectItem(item);
        list->setCurrentItem(item);
        FXint y = 0;
        while (y < list->getHeight() && list->getItemAt(60, y) != item) ++y;
        assert(y < list->getHeight());
        Window child;
        int sx, sy, tx, ty;
        assert(XTranslateCoordinates(display, list->id(), DefaultRootWindow(display), 60, y + 4, &sx, &sy, &child));
        FXint dropX = tabDrop ? dropWidget->getWidth() / 2 : 100;
        FXint dropY = tabDrop ? dropWidget->getHeight() / 2 : dropWidget->getHeight() - 45;
        assert(XTranslateCoordinates(display, dropWidget->id(), DefaultRootWindow(display),
                                     dropX, dropY, &tx, &ty, &child));
        XRaiseWindow(display, explorer->id());
        XWarpPointer(display, None, DefaultRootWindow(display), 0, 0, 0, 0, sx, sy);
        if (control) assert(key(display, XKeysymToKeycode(display, XK_Control_L), True, 0));
        if (shift) assert(key(display, XKeysymToKeycode(display, XK_Shift_L), True, 0));
        assert(button(display, 1, True, 0));
        XSync(display, False);
        pumpTransferEvents(app, 50000000LL);
        for (int step = 1; step <= 30; ++step)
        {
            XWarpPointer(display, None, DefaultRootWindow(display), 0, 0, 0, 0,
                         sx + (tx - sx) * step / 30, sy + (ty - sy) * step / 30);
            XSync(display, False);
            pumpTransferEvents(app, 10000000LL);
        }
        if (test >= 14)
        {
            pumpTransferEvents(app, 1200000000LL);
            assert(right->getDirectory() == target);
        }
        assert(list->isDragging());
        assert(list->didAccept() == (scenario == 4 ? DRAG_LINK : moving ? DRAG_MOVE : DRAG_COPY));
        captureTransferWindow(explorer->id(), ("drop-" + FXStringVal(test) + "-hover").text());
        if (asking) app.addTimeout(&prompt, 1, 10);
        assert(button(display, 1, False, 0));
        XSync(display, False);
        TestDeadline released(5000);
        while (list->isDragging() || (asking && !prompt.seen))
        {
            released.check(name.text());
            app.runOneEvent(false);
            usleep(1000);
        }
        app.removeTimeout(&prompt, 1);
        assert(prompt.seen == asking);
        if (control) assert(key(display, XKeysymToKeycode(display, XK_Control_L), False, 0));
        if (shift) assert(key(display, XKeysymToKeycode(display, XK_Shift_L), False, 0));
        XSync(display, False);
        if (scenario != 4)
        {
            waitTransferWindow(app, moving ? "Move Files" : "Copy Files", true, 5000000000LL);
            waitTransferWindow(app, moving ? "Move Files" : "Copy Files", false, 5000000000LL);
        }
        else
        {
            while (!FXStat::isLink(target + "/" + name))
            {
                released.check(name.text());
                app.runOneEvent(false);
                usleep(1000);
            }
        }
        assert(readConflictFile(target + "/" + name) == "drag content");
        assert(FXStat::exists(source + "/" + name) == !moving);
        assert(FXStat::isLink(target + "/" + name) == (scenario == 4));
        assert(unlink((target + "/" + name).text()) == 0);
        if (!moving) assert(unlink((source + "/" + name).text()) == 0);
    }
    settings.writeUnsignedEntry("OPTIONS", "ask_before_copy", ask);
    settings.writeUnsignedEntry("OPTIONS", "confirm_drag_and_drop", confirm);
    left->getTabButtons()->restoreState(leftSaved);
    right->getTabButtons()->restoreState(rightSaved);
    assert(rmdir(other) == 0);
    dlclose(library);
    puts("PASS: real pane and tab drops move within a device, copy across devices, honor Ctrl/Shift/link, and show matching confirmation/progress titles before and after hover activation");
}

// Right-drag an archive, choose Extract Here from the drop menu and watch the progress window
typedef int (*ExtractFakeButton)(Display*, unsigned int, Bool, unsigned long);

class ExtractDriver : public FXObject
{
    FXApp& app;
    ExtractFakeButton button;
    Display* display;
    FXint phase = 0;
public:
    FXbool chosen = false, seenProgress = false, closedAlone = false;
    FXTime shownAt = 0, closedAt = 0;
    FXint lastProgress = -1;
    ExtractDriver(FXApp& application, ExtractFakeButton fake, Display* x) : app(application), button(fake), display(x) {}
    void start(FXint first = 0)
    {
        phase = first;
        chosen = seenProgress = closedAlone = false;
        shownAt = closedAt = 0;
        lastProgress = -1;
        app.addTimeout(this, 1, 20);
    }
    long handle(FXObject*, FXSelector, void*) override
    {
        FXWindow* modal = app.getModalWindow();
        if (phase == 0)
        {
            FXMenuPane* menu = dynamic_cast<FXMenuPane*>(modal);
            FXMenuCommand* extract = NULL;
            for (FXWindow* child = menu ? menu->getFirst() : NULL; child; child = child->getNext())
            {
                FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(child);
                if (command && command->getText() == "Extract Here") extract = command;
            }
            if (!extract) { app.addTimeout(this, 1, 20); return 1; }
            captureTransferWindow(menu->id(), "extract-drop-menu");
            Window ignored;
            int x, y;
            assert(XTranslateCoordinates(display, extract->id(), DefaultRootWindow(display),
                                         extract->getWidth() / 2, extract->getHeight() / 2, &x, &y, &ignored));
            XWarpPointer(display, None, DefaultRootWindow(display), 0, 0, 0, 0, x, y);
            XSync(display, False);
            phase = 1;
            app.addTimeout(this, 1, 150);
            return 1;
        }
        if (phase == 1 || phase == 2)
        {
            assert(button(display, 1, phase == 1, 0));
            XSync(display, False);
            chosen = phase == 2;
            phase++;
            app.addTimeout(this, 1, phase == 2 ? 300 : 5);
            return 1;
        }
        ExtractProgress* progress = dynamic_cast<ExtractProgress*>(modal);
        assert(!dynamic_cast<MessageBox*>(modal));
        if (progress && progress->shown())
        {
            FXProgressBar* bar = NULL;
            std::vector<FXWindow*> pending(1, progress);
            while (!pending.empty() && !bar)
            {
                FXWindow* window = pending.back();
                pending.pop_back();
                bar = dynamic_cast<FXProgressBar*>(window);
                for (FXWindow* child = window->getFirst(); child; child = child->getNext()) pending.push_back(child);
            }
            assert(bar && progress->getTitle() == "Extract Archive");
            if (!seenProgress)
            {
                seenProgress = true;
                shownAt = FXThread::time();
                captureTransferWindow(progress->id(), "extract-progress");
            }
            if ((FXint)bar->getProgress() != lastProgress && bar->getProgress() == 100)
                captureTransferWindow(progress->id(), "extract-complete");
            lastProgress = bar->getProgress();
        }
        else if (seenProgress)
        {
            closedAt = FXThread::time();
            closedAlone = true;
            return 1;
        }
        app.addTimeout(this, 1, 5);
        return 1;
    }
};

static void checkRightDropExtract(FXApp& app, XFileExplorer* explorer, const FXString& fixture)
{
    void* library = dlopen("libXtst.so.6", RTLD_NOW | RTLD_LOCAL);
    assert(library);
    ExtractFakeButton button = reinterpret_cast<ExtractFakeButton>(dlsym(library, "XTestFakeButtonEvent"));
    assert(button);
    Display* display = static_cast<Display*>(app.getDisplay());
    ExtractDriver driver(app, button, display);
    // The fixture host PATH only holds stub tools; extraction needs the real tar
    FXString hostPath = getenv("SWORDFISH_HOST_PATH") ? getenv("SWORDFISH_HOST_PATH") : "";
    setenv("SWORDFISH_HOST_PATH", (hostPath + ":/usr/bin:/bin").text(), 1);
    FilePanel* left = explorer->getLeftPanel();
    FilePanel* right = explorer->getRightPanel();
    TabButtons::State rightSaved = right->getTabButtons()->saveState();
    FXString source = fixture + "/extract-source", target = fixture + "/extract-target";
    FXString build = fixture + "/extract-build";
    assert(mkdir(source.text(), 0700) == 0 && mkdir(target.text(), 0700) == 0);
    assert(mkdir(build.text(), 0700) == 0 && mkdir((build + "/extracted-dir").text(), 0700) == 0);
    writeConflictFile(build + "/extracted-a.txt", "archive file");
    writeConflictFile(build + "/extracted-dir/inner.txt", "inner file");
    assert(system(("head -c 8000000 /dev/urandom > " + xf_quote(build + "/extracted-big.bin") +
                   " && tar -czf " + xf_quote(source + "/bundle.tar.gz") + " -C " + xf_quote(build) +
                   " extracted-a.txt extracted-dir extracted-big.bin").text()) == 0);
    for (FXint test = 0; test < 2; ++test)
    {
        FXbool tabDrop = test == 1;
        FXString destination = target + "/" + FXStringVal(test);
        assert(mkdir(destination.text(), 0700) == 0);
        left->navigatePane(source);
        FXWindow* dropWidget = right->getList();
        if (tabDrop)
        {
            TabButtons* tabs = right->getTabButtons();
            tabs->restoreState(rightSaved);
            right->navigatePane(source);
            FXuint previous = tabs->getCurrentTab();
            tabs->addTab(destination);
            FXuint tab = tabs->getCurrentTab();
            tabs->setCurrentTab(previous);
            FXWindow* frame = tabs->childAtIndex(tab);
            assert(frame && frame->getFirst());
            dropWidget = frame->getFirst();
        }
        else right->navigatePane(destination);
        left->getList()->handle(NULL, FXSEL(SEL_COMMAND, FileList::ID_REFRESH), NULL);
        right->getList()->handle(NULL, FXSEL(SEL_COMMAND, FileList::ID_REFRESH), NULL);
        pumpTransferEvents(app, 200000000LL);
        FileList* list = left->getList();
        FXint item = -1;
        for (FXint i = 0; i < list->getNumItems(); ++i)
            if (list->getItemFilename(i) == "bundle.tar.gz") item = i;
        assert(item >= 0);
        list->killSelection();
        FXint y = 0;
        while (y < list->getHeight() && list->getItemAt(60, y) != item) ++y;
        assert(y < list->getHeight());
        Window child;
        int sx, sy, tx, ty;
        assert(XTranslateCoordinates(display, list->id(), DefaultRootWindow(display), 60, y + 4, &sx, &sy, &child));
        FXint dropX = tabDrop ? dropWidget->getWidth() / 2 : 100;
        FXint dropY = tabDrop ? dropWidget->getHeight() / 2 : dropWidget->getHeight() - 45;
        assert(XTranslateCoordinates(display, dropWidget->id(), DefaultRootWindow(display), dropX, dropY,
                                     &tx, &ty, &child));
        XRaiseWindow(display, explorer->id());
        XWarpPointer(display, None, DefaultRootWindow(display), 0, 0, 0, 0, sx, sy);
        assert(button(display, 3, True, 0));
        XSync(display, False);
        pumpTransferEvents(app, 50000000LL);
        for (int step = 1; step <= 30; ++step)
        {
            XWarpPointer(display, None, DefaultRootWindow(display), 0, 0, 0, 0,
                         sx + (tx - sx) * step / 30, sy + (ty - sy) * step / 30);
            XSync(display, False);
            pumpTransferEvents(app, 10000000LL);
        }
        if (tabDrop) pumpTransferEvents(app, 1200000000LL);
        assert(list->isDragging());
        driver.start();
        assert(button(display, 3, False, 0));
        XSync(display, False);
        FXTime until = FXThread::time() + 20000000000LL;
        while (!driver.closedAlone && FXThread::time() < until) pumpTransferEvents(app, 20000000LL);
        app.removeTimeout(&driver, 1);
        assert(driver.chosen && driver.seenProgress && driver.closedAlone);
        assert(driver.lastProgress == 100);
        assert(driver.closedAt - driver.shownAt >= 700000000LL);
        assert(readConflictFile(destination + "/extracted-a.txt") == "archive file");
        assert(readConflictFile(destination + "/extracted-dir/inner.txt") == "inner file");
        pumpTransferEvents(app, 800000000LL);
        assert(right->getDirectory() == destination);
        FileList* shown = right->getList();
        FXbool file = false, folder = false;
        for (FXint i = 0; i < shown->getNumItems(); ++i)
        {
            file = file || shown->getItemFilename(i) == "extracted-a.txt";
            folder = folder || shown->getItemFilename(i) == "extracted-dir";
        }
        captureTransferWindow(explorer->id(), ("extract-after-" + FXStringVal(test)).text());
        assert(file && folder);
    }

    // Context-menu Extract Here waits for the extractor and honours upper-case extensions
    FXString menuDir = target + "/menu";
    assert(mkdir(menuDir.text(), 0700) == 0);
    assert(system(("cd " + xf_quote(build) + " && zip -qr " + xf_quote(menuDir + "/BUNDLE.ZIP") +
                   " extracted-a.txt extracted-dir extracted-big.bin").text()) == 0);
    left->navigatePane(menuDir);
    right->navigatePane(menuDir);
    left->getList()->handle(NULL, FXSEL(SEL_COMMAND, FileList::ID_REFRESH), NULL);
    right->getList()->handle(NULL, FXSEL(SEL_COMMAND, FileList::ID_REFRESH), NULL);
    pumpTransferEvents(app, 200000000LL);
    left->setActive();
    FileList* list = left->getList();
    list->killSelection();
    for (FXint i = 0; i < list->getNumItems(); ++i)
        if (list->getItemFilename(i) == "BUNDLE.ZIP") list->selectItem(i);
    assert(list->getNumSelectedItems() == 1);
    driver.start(3);
    left->handle(left, FXSEL(SEL_COMMAND, FilePanel::ID_EXTRACT_HERE), NULL);
    pumpTransferEvents(app, 100000000LL);
    app.removeTimeout(&driver, 1);
    assert(driver.seenProgress && driver.closedAlone && driver.lastProgress == 100);
    assert(driver.closedAt - driver.shownAt >= 700000000LL);
    assert(readConflictFile(menuDir + "/extracted-dir/inner.txt") == "inner file");
    for (FilePanel* panel : {left, right})
    {
        FXbool found = false;
        for (FXint i = 0; i < panel->getList()->getNumItems(); ++i)
            found = found || panel->getList()->getItemFilename(i) == "extracted-a.txt";
        assert(found);
    }
    left->navigatePane(source);
    right->getTabButtons()->restoreState(rightSaved);
    setenv("SWORDFISH_HOST_PATH", hostPath.text(), 1);
    assert(system(("rm -rf " + xf_quote(source) + " " + xf_quote(target) + " " + xf_quote(build)).text()) == 0);
    dlclose(library);
    puts("PASS: right-drag and context-menu Extract Here show a progress bar, close themselves after completion and the target pane or tab lists extracted items");
}

static void checkDeleteRefresh(XFileExplorer* explorer, const FXString& fixture)
{
    FilePanel* panel = explorer->getCurrentPanel();
    FileList* list = panel->getList();
    TabButtons::State saved = panel->getTabButtons()->saveState();
    FXString directory = fixture + "/delete-refresh";
    assert(mkdir(directory.text(), 0700) == 0);
    panel->navigatePane(directory);
    list->handle(list, FXSEL(SEL_COMMAND, FileList::ID_REFRESH), NULL);
    // Model a stale remote snapshot whose rows disappear at the post-delete refresh.
    for (FXint i = 0; i < 8; ++i) list->appendItem("stale-" + FXStringVal(i));
    assert(mkdir((directory + "/victim").text(), 0700) == 0);
    writeConflictFile(directory + "/victim/content.txt", "delete fixture");
    FXint victim = list->appendItem("victim");
    list->killSelection();
    list->selectItem(victim);
    list->setCurrentItem(victim);
    FXRegistry& settings = panel->getApp()->reg();
    FXuint confirm = settings.readUnsignedEntry("OPTIONS", "confirm_delete", true);
    settings.writeUnsignedEntry("OPTIONS", "confirm_delete", false);
    assert(panel->onCmdFileDelete(NULL, 0, NULL) == 1);
    assert(!FXStat::exists(directory + "/victim"));
    assert(list->getNumItems() == 1 && list->getCurrentItem() == 0);
    settings.writeUnsignedEntry("OPTIONS", "confirm_delete", confirm);
    panel->getTabButtons()->restoreState(saved);
    puts("PASS: deleting from a stale listing safely reselects the surviving parent row after refresh");
}

class SearchDestinationAutomation : public FXObject
{
    FXApp& app;
    FileSearch* owner;
    FXString destination;
public:
    bool handled = false;
    SearchDestinationAutomation(FXApp& application, FileSearch* search, const FXString& target) :
        app(application), owner(search), destination(target) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        BrowseInputDialog* dialog = dynamic_cast<BrowseInputDialog*>(app.getModalWindow());
        assert(dialog && dialog->getOwner() == owner);
        dialog->setText(destination);
        dialog->handle(this, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        handled = true;
        return 1;
    }
};

class SearchExecuteCancelAutomation : public FXObject
{
    FXApp& app;
public:
    bool handled = false;
    explicit SearchExecuteCancelAutomation(FXApp& application) : app(application) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        ExecuteBox* dialog = dynamic_cast<ExecuteBox*>(app.getModalWindow());
        assert(dialog);
        dialog->handle(this, FXSEL(SEL_COMMAND, ExecuteBox::ID_CLICKED_CANCEL), NULL);
        handled = true;
        return 1;
    }
};

class SearchUnavailableCancelAutomation : public FXObject
{
    FXApp& app;
public:
    bool handled = false;
    explicit SearchUnavailableCancelAutomation(FXApp& application) : app(application) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        FXDialogBox* dialog = dynamic_cast<FXDialogBox*>(app.getModalWindow());
        assert(dialog && dialog->getTitle() == "Application Unavailable");
        dialog->handle(this, FXSEL(SEL_COMMAND, 3), NULL);
        handled = true;
        return 1;
    }
};

static FXTextField* findField(FXWindow* window, FXuint selector)
{
    FXTextField* field = dynamic_cast<FXTextField*>(window);
    if (field && field->getSelector() == selector) return field;
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        if (FXTextField* result = findField(child, selector)) return result;
    return NULL;
}

static IconList* findRenameList(FXWindow* window)
{
    if (IconList* list = dynamic_cast<IconList*>(window)) return list;
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        if (IconList* result = findRenameList(child)) return result;
    return NULL;
}

static SidebarTree* findSidebarTree(FXWindow* window)
{
    if (SidebarTree* tree = dynamic_cast<SidebarTree*>(window)) return tree;
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        if (SidebarTree* tree = findSidebarTree(child)) return tree;
    return NULL;
}

static FXMenuCommand* findMenuCommand(FXWindow* window, const FXString& text)
{
    if (FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(window))
        if (command->getText() == text) return command;
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        if (FXMenuCommand* command = findMenuCommand(child, text)) return command;
    return NULL;
}

static FXGroupBox* findGroupBox(FXWindow* window, const FXString& text)
{
    if (FXGroupBox* group = dynamic_cast<FXGroupBox*>(window))
        if (group->getText() == text) return group;
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        if (FXGroupBox* group = findGroupBox(child, text)) return group;
    return NULL;
}

static FXRadioButton* findRadioButton(FXWindow* window, const FXString& text)
{
    if (FXRadioButton* radio = dynamic_cast<FXRadioButton*>(window))
        if (radio->getText() == text) return radio;
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        if (FXRadioButton* radio = findRadioButton(child, text)) return radio;
    return NULL;
}

static void selectIconSize(FXWindow* group, FXint size)
{
    FXRadioButton* radio = findRadioButton(group, FXStringVal(size) + " px");
    assert(radio && radio->getTarget());
    radio->getTarget()->handle(radio, FXSEL(SEL_COMMAND, radio->getSelector()), NULL);
}

class IconSizePreferencesAutomation : public FXObject
{
    FXApp& app;
    PreferencesBox* preferences;
    FXint mainSize;
    FXint fileSize;
    FXint treeSize;
    FXbool cancel;
    FXbool applying = false;
public:
    FXbool handled = false;
    IconSizePreferencesAutomation(FXApp& application, PreferencesBox* box, FXint main, FXint file, FXint tree,
                                  FXbool cancelEdit) :
        app(application), preferences(box), mainSize(main), fileSize(file), treeSize(tree), cancel(cancelEdit) {}
    ~IconSizePreferencesAutomation() { app.removeTimeout(this, 1); }
    void start() { app.addTimeout(this, 1, 10); }
    long handle(FXObject*, FXSelector, void*) override
    {
        if (MessageBox* message = dynamic_cast<MessageBox*>(app.getModalWindow()))
        {
            assert(message->getTitle() == "Restart");
            message->handle(this, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_CANCEL), NULL);
            app.addTimeout(this, 1, 10);
            return 1;
        }
        if (applying)
        {
            app.addTimeout(this, 1, 10);
            return 1;
        }
        FXGroupBox* mainGroup = findGroupBox(preferences, "Main Toolbars");
        FXGroupBox* fileGroup = findGroupBox(preferences, "File Panels");
        FXGroupBox* treeGroup = findGroupBox(preferences, "Tree and Places");
        assert(mainGroup && fileGroup && treeGroup);
        selectIconSize(mainGroup, mainSize);
        selectIconSize(fileGroup, fileSize);
        selectIconSize(treeGroup, treeSize);
        applying = true;
        if (cancel) preferences->onCmdCancel(NULL, 0, NULL);
        else preferences->onCmdAccept(NULL, 0, NULL);
        handled = true;
        return 1;
    }
};

class InlineRenameMenuAutomation : public FXObject
{
    FXApp& app;
    FXTextField* editor;
    IconList* list;
    FXbool cancel;
public:
    FXbool handled = false;
    InlineRenameMenuAutomation(FXApp& application, FXTextField* field, IconList* owner, FXbool cancelEdit) :
        app(application), editor(field), list(owner), cancel(cancelEdit) {}
    ~InlineRenameMenuAutomation() { app.removeTimeout(this, 1); }
    void start() { app.addTimeout(this, 1, 10); }
    long handle(FXObject*, FXSelector, void*) override
    {
        FXMenuPane* menu = dynamic_cast<FXMenuPane*>(app.getModalWindow());
        if (!menu)
        {
            app.addTimeout(this, 1, 10);
            return 1;
        }
        FXMenuCommand* cut = NULL;
        FXMenuCommand* copy = NULL;
        FXMenuCommand* paste = NULL;
        FXMenuCommand* cancelCommand = NULL;
        FXMenuCommand* rename = NULL;
        for (FXWindow* child = menu->getFirst(); child; child = child->getNext())
        {
            FXMenuCommand* command = dynamic_cast<FXMenuCommand*>(child);
            if (!command) continue;
            if (command->getTarget() == editor)
            {
                switch (FXSELID(command->getSelector()))
                {
                    case FXTextField::ID_CUT_SEL: cut = command; break;
                    case FXTextField::ID_COPY_SEL: copy = command; break;
                    case FXTextField::ID_PASTE_SEL: paste = command; break;
                }
            }
            else if (command->getTarget() == list)
            {
                if (FXSELID(command->getSelector()) == IconList::ID_INLINE_CANCEL) cancelCommand = command;
                if (FXSELID(command->getSelector()) == IconList::ID_INLINE_EDITOR) rename = command;
            }
        }
        assert(cut && copy && paste && cancelCommand && rename);
        assert(cut->getTarget() == editor && copy->getTarget() == editor && paste->getTarget() == editor);
        assert(cancelCommand->getTarget() == list && rename->getTarget() == list);
        FXMenuCommand* selected = cancel ? cancelCommand : rename;
        selected->getTarget()->handle(selected, FXSEL(SEL_COMMAND, selected->getSelector()), NULL);
        menu->popdown();
        handled = true;
        return 1;
    }
};

static FXText* findCommandText(FXWindow* window)
{
    if (FXText* text = dynamic_cast<FXText*>(window)) return text;
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        if (FXText* result = findCommandText(child)) return result;
    return NULL;
}

class SearchBulkRenameAutomation : public FXObject
{
    FXApp& app;
    FileSearch* owner;
public:
    bool handled = false;
    SearchBulkRenameAutomation(FXApp& application, FileSearch* search) : app(application), owner(search) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        RenameDialog* dialog = dynamic_cast<RenameDialog*>(app.getModalWindow());
        assert(dialog && dialog->getOwner() == owner);
        FXTextField* find = findField(dialog, RenameDialog::ID_SEARCH_TEXT);
        FXTextField* replace = findField(dialog, RenameDialog::ID_REPLACE_TEXT);
        assert(find && replace);
        find->setText("batch");
        replace->setText("renamed");
        dialog->updateListReplace();
        IconList* list = findRenameList(dialog);
        assert(list && list->getNumItems() == 2);
        for (int i = 0; i < list->getNumItems(); ++i)
        {
            assert(list->getItemText(i).contains('\t') == 2);
            assert(list->getItemText(i).find('\n') < 0);
            assert(static_cast<FXString*>(list->getItemData(i))->find("batch") >= 0);
        }
        dialog->handle(this, FXSEL(SEL_COMMAND, RenameDialog::ID_ACCEPT), NULL);
        handled = true;
        return 1;
    }
};

class SearchArchiveAutomation : public FXObject
{
    FXApp& app;
    FileSearch* owner;
    FXString archive;
public:
    bool handled = false;
    SearchArchiveAutomation(FXApp& application, FileSearch* search, const FXString& path) :
        app(application), owner(search), archive(path) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        ArchInputDialog* dialog = dynamic_cast<ArchInputDialog*>(app.getModalWindow());
        assert(dialog && dialog->getOwner() == owner);
        dialog->setText(archive);
        dialog->handle(this, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        handled = true;
        return 1;
    }
};

class ArchiveDestinationAutomation : public FXObject
{
    FXApp& app;
    FXString target;
    FXString title;
public:
    bool handled = false;
    ArchiveDestinationAutomation(FXApp& application, const FXString& path, const FXString& caption) :
        app(application), target(path), title(caption) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        FileDialog* chooser = dynamic_cast<FileDialog*>(app.getModalWindow());
        assert(chooser && chooser->getTitle() == title);
        chooser->setFilename(target);
        chooser->handle(this, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
        handled = true;
        return 1;
    }
};

class PanelArchiveAutomation : public FXObject
{
    FXApp& app;
    FXString output;
    FXbool accepted;
public:
    FXbool handled = false;
    FXbool warned = false;
    PanelArchiveAutomation(FXApp& application, const FXString& path, FXbool accept = true) :
        app(application), output(path), accepted(accept) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        if (ArchInputDialog* dialog = dynamic_cast<ArchInputDialog*>(app.getModalWindow()))
        {
            dialog->setText(output);
            dialog->handle(this, FXSEL(SEL_COMMAND, DialogBox::ID_ACCEPT), NULL);
            handled = true;
        }
        else if (MessageBox* dialog = dynamic_cast<MessageBox*>(app.getModalWindow()))
        {
            assert(dialog->getTitle() == "Warning");
            dialog->handle(this, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
            warned = true;
            handled = !accepted;
        }
        app.addTimeout(this, 1, 10);
        return 1;
    }
    void finish() { app.removeTimeout(this, 1); }
};

static void checkTreeArchiveRejectsStream(FXApp& app, XFileExplorer* explorer, const FXString& fixture)
{
    const FXString folder = fixture + "/tree-stream-folder";
    const FXString output = fixture + "/tree-stream.gz";
    assert(mkdir(folder.text(), 0700) == 0);
    writeConflictFile(folder + "/keep.txt", "keep");
    const int cwd = open(".", O_RDONLY | O_DIRECTORY);
    assert(cwd >= 0);
    DirPanel* tree = explorer->getDirPanel();
    tree->setDirectory(folder, true);
    assert(tree->getDirectory() == folder);
    PanelArchiveAutomation reject(app, output, false);
    app.addTimeout(&reject, 1, 10);
    tree->onCmdAddToArch(NULL, 0, NULL);
    reject.finish();
    assert(fchdir(cwd) == 0 && close(cwd) == 0);
    assert(reject.handled && reject.warned && !xf_existfile(output));
    assert(readConflictFile(folder + "/keep.txt") == "keep");
    puts("PASS: tree Add to Archive rejects a single-stream format for a folder");
}

class PackageRemovalResponder : public FXObject
{
    FXApp& app;
    FXString expectedTitle;
public:
    FXuint dialogs = 0;
    explicit PackageRemovalResponder(FXApp& application, const FXString& title = "Confirm Package Removal") :
        app(application), expectedTitle(title) {}
    ~PackageRemovalResponder() { app.removeTimeout(this, 1); }
    void start() { app.addTimeout(this, 1, 10); }
    long handle(FXObject*, FXSelector, void*) override
    {
        if (MessageBox* dialog = dynamic_cast<MessageBox*>(app.getModalWindow()))
        {
            assert(dialog->getTitle() == expectedTitle);
            ++dialogs;
            dialog->handle(this, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        }
        app.addTimeout(this, 1, 10);
        return 1;
    }
};

#if defined(linux)
static void checkLegacyArchiveClose(FXApp& app, XFileExplorer* explorer, const FXString& fixture)
{
    const FXString root = fixture + "/legacy-close", mount = root + "/sample_archive";
    const FXString archive = root + "/sample.zip", tools = root + "/tools", log = root + "/unmount.log";
    assert(mkdir(root.text(), 0700) == 0 && mkdir(mount.text(), 0700) == 0 && mkdir(tools.text(), 0700) == 0);
    writeConflictFile(archive, "PK original");
    writeConflictFile(tools + "/fusermount",
                      "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$SWORDFISH_TEST_UNMOUNT_LOG\"\n");
    assert(chmod((tools + "/fusermount").text(), 0700) == 0);
    const FXString table = root + "/mounts";
    FILE* mtab = __real_setmntent(table.text(), "w");
    assert(mtab);
    struct mntent entry = {};
    entry.mnt_fsname = const_cast<char*>(archive.text());
    entry.mnt_dir = const_cast<char*>(mount.text());
    entry.mnt_type = const_cast<char*>("fuse.archivemount");
    entry.mnt_opts = const_cast<char*>("rw");
    assert(addmntent(mtab, &entry) == 0 && endmntent(mtab) == 1);
    pid_t child = fork();
    assert(child >= 0);
    if (!child)
    {
        execl("/proc/self/exe", "archivemount", archive.text(), mount.text(), (char*)NULL);
        _exit(127);
    }
    FXString cmdline = FXString("/proc/") + FXStringVal((FXlong)child) + "/cmdline";
    bool ready = false;
    const FXTime readyDeadline = FXThread::time() + 5000000000LL;
    while (!ready && FXThread::time() < readyDeadline)
    {
        FILE* file = fopen(cmdline.text(), "r");
        char name[13] = {};
        if (file) { ready = fread(name, 1, 13, file) == 13 && memcmp(name, "archivemount", 13) == 0; fclose(file); }
        if (!ready) usleep(1000);
    }
    assert(ready);
    const char* oldPath = getenv("SWORDFISH_HOST_PATH");
    const bool hadPath = oldPath != NULL;
    const FXString savedPath = hadPath ? oldPath : "";
    assert(setenv("SWORDFISH_HOST_PATH", (tools + ":/usr/bin:/bin").text(), 1) == 0);
    assert(setenv("SWORDFISH_TEST_UNMOUNT_LOG", log.text(), 1) == 0);
    fakeMountTable = table;
    FilePanel* panel = explorer->getCurrentPanel();
    assert(panel->navigatePane(root));
    FileList* list = panel->getList();
    list->scan(true);
    list->killSelection();
    bool selected = false;
    const FXTime selectDeadline = FXThread::time() + 5000000000LL;
    while (!selected && FXThread::time() < selectDeadline)
    {
        for (int i = 0; i < list->getNumItems(); ++i)
            if (list->getItemPathname(i) == mount)
            {
                list->setCurrentItem(i);
                list->selectItem(i);
                selected = true;
                break;
            }
        if (!selected) { app.runOneEvent(false); usleep(1000); }
    }
    assert(selected);
    FilePanel* other = panel == explorer->getLeftPanel() ? explorer->getRightPanel() : explorer->getLeftPanel();
    assert(other->navigatePane(mount));
    panel->setActive();
    for (int i = 0; i < list->getNumItems(); ++i)
        if (list->getItemPathname(i) == mount) list->selectItem(i);
    assert(list->getNumSelectedItems() == 1);
    const int cwd = open(".", O_RDONLY | O_DIRECTORY);
    assert(cwd >= 0 && chdir(mount.text()) == 0);
    {
        PackageRemovalResponder error(app, "Error");
        error.start();
        assert(panel->onCmdArchiveClose(NULL, 0, NULL) == 0 && error.dialogs == 1);
    }
    char actual[PATH_MAX];
    assert(getcwd(actual, sizeof(actual)) && FXString(actual) == mount && !xf_existfile(log));
    assert(other->getDirectory() == mount);
    assert(fchdir(cwd) == 0);
    const FXTime started = FXThread::time();
    assert(panel->onCmdArchiveClose(NULL, 0, NULL) == 1);
    assert(FXThread::time() - started < 3000000000LL);
    assert(readConflictFile(log) == (std::string("-u\n") + mount.text() + "\n"));
    struct stat expectedCwd, actualCwd;
    assert(fstat(cwd, &expectedCwd) == 0 && stat(".", &actualCwd) == 0);
    assert(expectedCwd.st_dev == actualCwd.st_dev && expectedCwd.st_ino == actualCwd.st_ino);
    assert(close(cwd) == 0);
    assert(other->getDirectory() == root);
    assert(other->navigatePane(root));
    list->setAllowRefresh(false);
    other->getList()->setAllowRefresh(false);
    writeConflictFile(root + "/refresh-marker", "refresh");
    assert(rename(archive.text(), (archive + ".orig").text()) == 0);
    writeConflictFile(archive, "");
    assert(kill(child, SIGTERM) == 0);
    int status;
    assert(waitpid(child, &status, 0) == child);
    {
        PackageRemovalResponder error(app, "Error");
        error.start();
        const FXTime deadline = FXThread::time() + 5000000000LL;
        while (!error.dialogs && FXThread::time() < deadline) { app.runOneEvent(false); usleep(1000); }
        assert(error.dialogs == 1);
    }
    assert(readConflictFile(archive) == "PK original");
    for (FileList* pane : {list, other->getList()})
    {
        bool found = false;
        const FXTime deadline = FXThread::time() + 5000000000LL;
        while (!found && FXThread::time() < deadline)
        {
            for (int i = 0; i < pane->getNumItems(); ++i)
                if (pane->getItemPathname(i) == root + "/refresh-marker") found = true;
            if (!found) { app.runOneEvent(false); usleep(1000); }
        }
        assert(found);
        pane->setAllowRefresh(true);
    }
    fakeMountTable.clear();
    unsetenv("SWORDFISH_TEST_UNMOUNT_LOG");
    if (hadPath) setenv("SWORDFISH_HOST_PATH", savedPath.text(), 1);
    else unsetenv("SWORDFISH_HOST_PATH");
    panel->setActive();
    puts("PASS: legacy archive close uses a fake unmount, preserves cwd and verifies after the save exits");
}
#endif

class TimeoutMarker : public FXObject
{
public:
    FXbool fired = false;
    long handle(FXObject*, FXSelector, void*) override
    {
        fired = true;
        return 1;
    }
};

static MessageBox* findArchiveSaveWarning(FXWindow* window)
{
    MessageBox* box = dynamic_cast<MessageBox*>(window);
    if (box && box->shown())
    {
        FXString text = box->getText();
        text.substitute("\n", "");
        if (text.contains("is still being saved")) return box;
    }
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        if (MessageBox* found = findArchiveSaveWarning(child)) return found;
    return NULL;
}

static void checkEditArchiveCopy(FXApp& app, FilePanel* panel, const FXString& archive, const FXString& folder,
                                 FXuint action)
{
    const FXString base = folder + "/edit copy " + FXStringVal(action);
    const FXString target = base + ".txt", numbered = base + " (1).txt", log = base + ".args";
    if (action) writeConflictFile(target, "mine");
    assert(setenv("SWORDFISH_TEST_ACTION_LOG", log.text(), 1) == 0);
    FileList* list = panel->getList();
    list->killSelection();
    TestDeadline listed(10000);
    while (!list->getNumSelectedItems())
    {
        listed.check("Edit a Copy archive member");
        app.runOneEvent(false);
        for (int i = 0; i < list->getNumItems(); ++i)
            if (list->getItemPathname(i) == archive + "/archive-content.txt") list->selectItem(i);
        usleep(1000);
    }
    ArchiveDestinationAutomation save(app, target, "Save a Copy to Edit");
    app.addTimeout(&save, 1, 10);
    ConflictResponder conflict(app);
    if (action) conflict.choose(action);
    conflict.start();
    panel->handle(panel, FXSEL(SEL_COMMAND, FilePanel::ID_EDIT_ARCHIVE_COPY), NULL);
    conflict.done();
    assert(save.handled);
    const FXString saved = action == OverwriteBox::ID_CLICKED_RENAME ? numbered : target;
    if (action && action != OverwriteBox::ID_CLICKED_OVERWRITE) assert(readConflictFile(target) == "mine");
    // file-edit is logged synchronously before the editor is started; no sleep-based absence check.
    const std::string events = readConflictFile(appLogDirectory() + "/file-operations.log");
    const std::string launch = "event=file-edit " + std::string(base.text());
    if (action == OverwriteBox::ID_CLICKED_CANCEL || action == OverwriteBox::ID_CLICKED_SKIP)
    {
        assert(events.find(launch) == std::string::npos && !xf_existfile(log) && !xf_existfile(numbered));
        return;
    }
    assert(events.find(launch) != std::string::npos && readConflictFile(saved) == "archive content");
    TestDeadline launched(5000);
    std::string args;
    while (args.find('\0') == std::string::npos)
    {
        launched.check("editor received the saved archive copy");
        if (xf_existfile(log)) args = readConflictFile(log);
        app.runOneEvent(false);
        usleep(1000);
    }
    assert(args == std::string(saved.text()) + '\0');
}

static void checkPartialArchiveRefresh(FXApp& app, XFileExplorer* explorer, const FXString& fixture, bool all)
{
    const FXString root = fixture + (all ? "/partial-extract" : "/partial-copy");
    const FXString archive = root + "/contents.tar", destination = root + "/target";
    assert(mkdir(root.text(), 0700) == 0 && mkdir(destination.text(), 0700) == 0);
    writeConflictFile(root + "/a", "incoming");
    writeConflictFile(root + "/b", "published");
    assert(system(("tar -cf " + xf_quote(archive) + " -C " + xf_quote(root) + " a b").text()) == 0);
    writeConflictFile(destination + "/a", "mine");
    FilePanel* source = explorer->getCurrentPanel();
    FilePanel* target = source == explorer->getLeftPanel() ? explorer->getRightPanel() : explorer->getLeftPanel();
    const FXString previous = source->getDirectory(), previousTarget = target->getDirectory();
    assert(target->navigatePane(destination) && source->navigatePane(root));
    FileList* shown = target->getList();
    shown->setAllowRefresh(false);  // Only the operation's explicit rescan can reveal the new item.
    auto visible = [&]()
    {
        for (int i = 0; i < shown->getNumItems(); ++i)
            if (shown->getItemFilename(i) == "b") return true;
        return false;
    };
    assert(!visible());
    ConflictResponder conflict(app);
    conflict.choose(OverwriteBox::ID_CLICKED_CANCEL);
    conflict.partialDestination = destination;
    conflict.start();
    if (all)
    {
        FileList* list = source->getList();
        list->killSelection();
        for (int i = 0; i < list->getNumItems(); ++i)
            if (list->getItemPathname(i) == archive) list->selectItem(i);
        assert(list->getNumSelectedItems() == 1);
        ArchiveDestinationAutomation select(app, destination, "Select a Destination Folder");
        app.addTimeout(&select, 1, 10);
        source->handle(source, FXSEL(SEL_COMMAND, FilePanel::ID_EXTRACT_AS_ARCHIVE), NULL);
        assert(select.handled);
    }
    else
    {
        assert(!xf_startTransfer(source, COPY, {TransferItem(archive + "/a", destination),
                                               TransferItem(archive + "/b", destination)}));
    }
    assert(visible() && readConflictFile(destination + "/a") == "mine");
    assert(readConflictFile(destination + "/b") == "published");
    conflict.done();
    shown->setAllowRefresh(true);
    assert(target->navigatePane(previousTarget) && source->navigatePane(previous));
}

static void checkSearchFileActions(FXApp& app, XFileExplorer* explorer, const FXString& fixture)
{
    const FXString root = fixture + "/search-actions";
    const FXString sourceA = root + "/a", sourceB = root + "/b\tfolder";
    const FXString copy = root + "/copy", links = root + "/links", moved = root + "/moved";
    for (const FXString& dir : {root, sourceA, sourceB, copy, links, moved})
        assert(mkdir(dir.text(), 0700) == 0);
    const FXString nameA = "needle\tfirst.txt", nameB = "needle\nsecond.txt";
    const FXString pathA = sourceA + "/" + nameA, pathB = sourceB + "/" + nameB;
    { std::ofstream file(pathA.text()); file << "first search source"; }
    { std::ofstream file(pathB.text()); file << "second search source"; }

    FilePanel* panel = explorer->getCurrentPanel();
    FileList* pane = panel->getList();
    const int paneItems = pane->getNumItems();
    const FXuint startupNotification = app.reg().readUnsignedEntry("OPTIONS", "use_startup_notification", true);
    app.reg().writeUnsignedEntry("OPTIONS", "use_startup_notification", false);
    LiveSearchTest* search = new LiveSearchTest(&app);
    search->setSearchPath(root);
    search->create();
    search->show(PLACEMENT_DEFAULT);
    search->setQuery("needle");
    search->onCmdQuery(NULL, 0, NULL);
    waitForLiveSearch(app, *search);
    FileList* results = search->getResults();
    assert(results->getNumItems() == 2);
    for (int i = 0; i < results->getNumItems(); ++i) results->selectItem(i);
    assert(results->isItemSelected(0));

    const FXString recorder = fixture + "/search-action-recorder";
    writeConflictFile(recorder, "#!/bin/sh\nprintf '%s\\0' \"$@\" >> \"$SWORDFISH_TEST_ACTION_LOG\"\n");
    assert(chmod(recorder.text(), 0700) == 0);
    const FXString oldViewer = app.reg().readStringEntry("PROGS", "txtviewer", DEFAULT_TXTVIEWER);
    const FXString oldEditor = app.reg().readStringEntry("PROGS", "txteditor", DEFAULT_TXTEDITOR);
    const FXString oldComparator = app.reg().readStringEntry("PROGS", "filecomparator", DEFAULT_FILECOMPARATOR);
    const FXbool hadEditAssociation = app.reg().existingEntry("EDIT_ASSOCIATIONS", "txt");
    const FXString oldEditAssociation = app.reg().readStringEntry("EDIT_ASSOCIATIONS", "txt", "");
    app.reg().writeStringEntry("PROGS", "txtviewer", xf_quote(recorder).text());
    app.reg().writeStringEntry("PROGS", "txteditor", xf_quote(recorder).text());
    app.reg().writeStringEntry("PROGS", "filecomparator", xf_quote(recorder).text());
    app.reg().writeStringEntry("EDIT_ASSOCIATIONS", "txt", xf_quote(recorder).text());
    auto verifyArguments = [&](FXuint action, const FXString& log)
    {
        assert(setenv("SWORDFISH_TEST_ACTION_LOG", log.text(), 1) == 0);
        ErrorResponder errors(app);
        errors.start();
        search->handle(search, FXSEL(SEL_COMMAND, action), NULL);
        if (errors.shown) fprintf(stderr, "Unexpected search action error: %s\n", errors.text.text());
        assert(errors.shown == 0);
        std::string arguments;
        const FXTime deadline = FXThread::time() + 5000000000LL;
        while (FXThread::time() < deadline)
        {
            if (xf_existfile(log))
            {
                arguments = readConflictFile(log);
                if (std::count(arguments.begin(), arguments.end(), '\0') >= 2) break;
            }
            app.runOneEvent(false);
            usleep(1000);
        }
        std::vector<std::string> actual;
        for (size_t start = 0, end; (end = arguments.find('\0', start)) != std::string::npos; start = end + 1)
            actual.push_back(arguments.substr(start, end - start));
        std::sort(actual.begin(), actual.end());
        std::vector<std::string> expected = {pathA.text(), pathB.text()};
        std::sort(expected.begin(), expected.end());
        assert(actual == expected);
    };
    verifyArguments(FileSearch::ID_VIEW, fixture + "/search-view-arguments");
    verifyArguments(FileSearch::ID_EDIT, fixture + "/search-edit-arguments");
    verifyArguments(FileSearch::ID_COMPARE, fixture + "/search-compare-arguments");
    results->killSelection();
    waitCursorBalance = 0;
    trackWaitCursor = true;
    panel->handleOnList(results, search, FXSEL(SEL_COMMAND, FilePanel::ID_COMPARE));
    trackWaitCursor = false;
    assert(waitCursorBalance == 0);
    for (int i = 0; i < results->getNumItems(); ++i) results->selectItem(i);
    app.reg().writeStringEntry("PROGS", "filecomparator", "/nonexistent-swordfish-test-comparator");
    {
        ErrorResponder missingComparator(app);
        missingComparator.start();
        waitCursorBalance = 0;
        trackWaitCursor = true;
        search->handle(search, FXSEL(SEL_COMMAND, FileSearch::ID_COMPARE), NULL);
        trackWaitCursor = false;
        assert(missingComparator.shown == 1 && missingComparator.text.contains("comparator"));
        assert(waitCursorBalance == 0);
    }
    for (FXbool active : {false, true})
    {
        SearchUnavailableCancelAutomation cancel(app);
        app.addTimeout(&cancel, 1, 10);
        waitCursorBalance = 0;
        trackWaitCursor = true;
        if (active) app.beginWaitCursor();
        const FXbool available = xf_prepareAssociation(search, "/nonexistent-swordfish-test-app", pathA,
                                                        FilePanel::ID_OPEN_WITH, explorer,
                                                        XFileExplorer::ID_PREFS, active);
        if (active) app.endWaitCursor();
        trackWaitCursor = false;
        if (!cancel.handled || available || waitCursorBalance != 0)
            fprintf(stderr, "Unavailable app cursor balance: active=%d handled=%d available=%d balance=%d\n",
                    active, cancel.handled, available, waitCursorBalance);
        assert(cancel.handled && !available && waitCursorBalance == 0);
    }
    app.reg().writeStringEntry("PROGS", "txtviewer", oldViewer.text());
    app.reg().writeStringEntry("PROGS", "txteditor", oldEditor.text());
    app.reg().writeStringEntry("PROGS", "filecomparator", oldComparator.text());
    if (hadEditAssociation) app.reg().writeStringEntry("EDIT_ASSOCIATIONS", "txt", oldEditAssociation.text());
    else app.reg().deleteEntry("EDIT_ASSOCIATIONS", "txt");
    unsetenv("SWORDFISH_TEST_ACTION_LOG");

    const FXString savedHostPath = getenv("SWORDFISH_HOST_PATH");
    setenv("SWORDFISH_HOST_PATH", "/usr/bin:/bin", 1);
    search->handle(search, FXSEL(SEL_COMMAND, FileSearch::ID_COMPARE_SIZES), NULL);
    CommandWindow* sizes = NULL;
    FXString sizeOutput;
    const FXTime sizeDeadline = FXThread::time() + 5000000000LL;
    while (FXThread::time() < sizeDeadline)
    {
        for (FXWindow* child = app.getRootWindow()->getFirst(); child; child = child->getNext())
        {
            CommandWindow* candidate = dynamic_cast<CommandWindow*>(child);
            if (candidate && candidate->getTitle() == "Sizes of Selected Items")
            {
                sizes = candidate;
                break;
            }
        }
        FXText* output = sizes ? findCommandText(sizes) : NULL;
        if (sizes && app.hasChore(sizes, CommandWindow::ID_WATCHPROCESS))
        {
            app.removeChore(sizes, CommandWindow::ID_WATCHPROCESS);
            sizes->onWatchProcess(NULL, 0, NULL);
        }
        if (output)
        {
            sizeOutput = output->getText();
            if (sizeOutput.find("\t" + pathA) >= 0 && sizeOutput.find("\t" + pathB) >= 0 &&
                sizeOutput.find("\ttotal") >= 0) break;
        }
        app.runOneEvent(false);
        usleep(1000);
    }
    if (!sizes || sizeOutput.find("\t" + pathA) < 0 || sizeOutput.find("\t" + pathB) < 0 ||
        sizeOutput.find("\ttotal") < 0)
        fprintf(stderr, "Compare sizes output: %s\n", sizeOutput.text());
    assert(sizes && sizeOutput.find("\t" + pathA) >= 0 && sizeOutput.find("\t" + pathB) >= 0 &&
           sizeOutput.find("\ttotal") >= 0);
    sizes->handle(sizes, FXSEL(SEL_COMMAND, CommandWindow::ID_CLOSE), NULL);
    setenv("SWORDFISH_HOST_PATH", savedHostPath.text(), 1);
    puts("PASS: view, edit, compare and compare sizes use exact search paths across folders, including control characters");

    auto action = [&](FXuint id, const FXString& destination)
    {
        SearchDestinationAutomation choose(app, search, destination);
        app.addTimeout(&choose, 1, 10);
        search->handle(search, FXSEL(SEL_COMMAND, id), NULL);
        assert(choose.handled);
    };
    auto waitFor = [&](const FXString& first, const FXString& second)
    {
        const FXTime deadline = FXThread::time() + 15000000000LL;
        while ((!FXStat::exists(first) || !FXStat::exists(second)) && FXThread::time() < deadline)
            pumpTransferEvents(app, 10000000LL);
        assert(FXStat::exists(first) && FXStat::exists(second));
    };

    action(FileSearch::ID_COPY_TO, copy);
    waitFor(copy + "/" + nameA, copy + "/" + nameB);
    assert(readConflictFile(copy + "/" + nameA) == "first search source");
    assert(readConflictFile(copy + "/" + nameB) == "second search source");
    assert(FXStat::exists(pathA) && FXStat::exists(pathB));
    assert(pane->getNumItems() == paneItems);

    action(FileSearch::ID_LINK_TO, links);
    struct stat info;
    assert(lstat((links + "/" + nameA).text(), &info) == 0 && S_ISLNK(info.st_mode));
    assert(lstat((links + "/" + nameB).text(), &info) == 0 && S_ISLNK(info.st_mode));

    action(FileSearch::ID_MOVE_TO, moved);
    waitFor(moved + "/" + nameA, moved + "/" + nameB);
    assert(!FXStat::exists(pathA) && !FXStat::exists(pathB));
    assert(readConflictFile(moved + "/" + nameA) == "first search source");
    assert(readConflictFile(moved + "/" + nameB) == "second search source");
    pumpTransferEvents(app, 1000000000LL);

    const FXString executable = sourceB + "/needle\trun\nscript.sh";
    const FXString executionLog = fixture + "/search-execution";
    writeConflictFile(executable, "#!/bin/sh\nprintf ran > \"$SWORDFISH_TEST_ACTION_LOG\"\n");
    assert(chmod(executable.text(), 0700) == 0);
    assert(setenv("SWORDFISH_TEST_ACTION_LOG", executionLog.text(), 1) == 0);
    const FXuint scriptAction = app.reg().readUnsignedEntry("OPTIONS", "script_action", 0);
    app.reg().writeUnsignedEntry("OPTIONS", "script_action", 0);
    search->setQuery("needle run script");
    search->onCmdQuery(NULL, 0, NULL);
    waitForLiveSearch(app, *search);
    assert(results->getNumItems() == 1 && results->getItemPathname(0) == executable);
    results->selectItem(0);
    search->handle(search, FXSEL(SEL_COMMAND, FileSearch::ID_EXECUTE), NULL);
    const FXTime executionDeadline = FXThread::time() + 5000000000LL;
    while (!xf_existfile(executionLog) && FXThread::time() < executionDeadline)
        pumpTransferEvents(app, 10000000LL);
    assert(readConflictFile(executionLog) == "ran");
    app.reg().writeUnsignedEntry("OPTIONS", "script_action", 1);
    for (FXuint command : {FileSearch::ID_EXECUTE, FileSearch::ID_OPEN_DEFAULT, FileSearch::ID_OPEN})
    {
        SearchExecuteCancelAutomation cancel(app);
        app.addTimeout(&cancel, 1, 10);
        waitCursorBalance = 0;
        trackWaitCursor = true;
        search->handle(search, FXSEL(SEL_COMMAND, command), NULL);
        trackWaitCursor = false;
        assert(cancel.handled && waitCursorBalance == 0);
    }
    writeConflictFile(executable, "#!/nonexistent-swordfish-test-interpreter\n");
    app.reg().writeUnsignedEntry("OPTIONS", "script_action", 0);
    {
        ErrorResponder missingInterpreter(app);
        missingInterpreter.start();
        waitCursorBalance = 0;
        trackWaitCursor = true;
        search->handle(search, FXSEL(SEL_COMMAND, FileSearch::ID_EXECUTE), NULL);
        trackWaitCursor = false;
        assert(missingInterpreter.shown == 1 && waitCursorBalance == 0);
    }
    app.reg().writeUnsignedEntry("OPTIONS", "script_action", scriptAction);
    unsetenv("SWORDFISH_TEST_ACTION_LOG");
    puts("PASS: execute launches the exact selected result and command dialogs preserve wait-cursor nesting");

    const FXString renamedA = sourceA + "/renamed-first\tname.txt";
    const FXString renamedB = sourceB + "/renamed-second\nname.txt";
    { std::ofstream file((sourceA + "/batch-first\tname.txt").text()); file << "first rename"; }
    { std::ofstream file((sourceB + "/batch-second\nname.txt").text()); file << "second rename"; }
    search->setQuery("batch");
    search->onCmdQuery(NULL, 0, NULL);
    waitForLiveSearch(app, *search);
    assert(results->getNumItems() == 2);
    for (int i = 0; i < results->getNumItems(); ++i) results->selectItem(i);
    SearchBulkRenameAutomation rename(app, search);
    app.addTimeout(&rename, 1, 10);
    search->handle(search, FXSEL(SEL_COMMAND, FileSearch::ID_BULK_RENAME), NULL);
    assert(rename.handled);
    assert(readConflictFile(renamedA) == "first rename");
    assert(readConflictFile(renamedB) == "second rename");
    assert(results->getNumItems() == 0);

    search->setQuery("renamed");
    search->onCmdQuery(NULL, 0, NULL);
    waitForLiveSearch(app, *search);
    assert(results->getNumItems() == 2);
    for (int i = 0; i < results->getNumItems(); ++i) results->selectItem(i);
    const FXString archive = root + "/combined.zip";
    const FXString hostPath = getenv("SWORDFISH_HOST_PATH");
    setenv("SWORDFISH_HOST_PATH", "/usr/bin:/bin", 1);
    SearchArchiveAutomation createArchive(app, search, archive);
    app.addTimeout(&createArchive, 1, 10);
    search->handle(search, FXSEL(SEL_COMMAND, FileSearch::ID_ADD_ARCHIVE), NULL);
    assert(createArchive.handled);
    pumpTransferEvents(app, 1000000000LL);
    assert(system(("unzip -tq " + xf_quote(archive) + " >/dev/null").text()) == 0);
    const FXString archiveOutput = root + "/archive-output";
    assert(system(("unzip -p " + xf_quote(archive) + " " + xf_quote("a/" + FXPath::name(renamedA)) + " > " +
                   xf_quote(archiveOutput)).text()) == 0);
    assert(readConflictFile(archiveOutput) == "first rename");
    assert(system(("unzip -p " + xf_quote(archive) + " " +
                   xf_quote(FXPath::name(sourceB) + "/" + FXPath::name(renamedB)) + " > " +
                   xf_quote(archiveOutput)).text()) == 0);
    assert(readConflictFile(archiveOutput) == "second rename");

    const FXString zip = sourceA + "/needle\tarchive.zip";
    const FXString archiveMember = sourceB + "/archive-content.txt";
    writeConflictFile(archiveMember, "archive content");
    assert(system(("zip -q -j " + xf_quote(zip) + " " + xf_quote(archiveMember)).text()) == 0);
    search->setQuery("needle archive");
    search->onCmdQuery(NULL, 0, NULL);
    waitForLiveSearch(app, *search);
    assert(results->getNumItems() == 1 && results->getItemPathname(0) == zip);
    results->selectItem(0);
    search->handle(search, FXSEL(SEL_COMMAND, FileSearch::ID_EXTRACT_HERE), NULL);
    assert(readConflictFile(sourceA + "/archive-content.txt") == "archive content");
    search->handle(search, FXSEL(SEL_COMMAND, FileSearch::ID_EXTRACT_FOLDER), NULL);
    assert(readConflictFile(sourceA + "/needle\tarchive/archive-content.txt") == "archive content");
    ArchiveDestinationAutomation extractDestination(app, copy, "Select a Destination Folder");
    app.addTimeout(&extractDestination, 1, 10);
    search->handle(search, FXSEL(SEL_COMMAND, FileSearch::ID_EXTRACT), NULL);
    assert(extractDestination.handled);
    assert(readConflictFile(copy + "/archive-content.txt") == "archive content");
    setenv("SWORDFISH_HOST_PATH", hostPath.text(), 1);

    search->onCmdClose(NULL, 0, NULL);
    delete search;
    const FXString previous = panel->getDirectory();
    const FXuint level = appLogLevel();
    appLogSetLevel(APP_LOG_LEVEL_NORMAL);
    app.reg().writeStringEntry("EDIT_ASSOCIATIONS", "txt", xf_quote(recorder).text());
    assert(panel->navigatePane(zip));
    const FXuint choices[] = {OverwriteBox::ID_CLICKED_CANCEL, OverwriteBox::ID_CLICKED_SKIP,
                              OverwriteBox::ID_CLICKED_RENAME, OverwriteBox::ID_CLICKED_OVERWRITE, 0};
    for (FXuint choice : choices) checkEditArchiveCopy(app, panel, zip, copy, choice);
    assert(panel->navigatePane(previous));
    unsetenv("SWORDFISH_TEST_ACTION_LOG");
    if (hadEditAssociation) app.reg().writeStringEntry("EDIT_ASSOCIATIONS", "txt", oldEditAssociation.text());
    else app.reg().deleteEntry("EDIT_ASSOCIATIONS", "txt");
    appLogSetLevel(level);
    app.reg().writeUnsignedEntry("OPTIONS", "use_startup_notification", startupNotification);
    puts("PASS: Edit a Copy launches only a saved file, including the actual numbered path after Rename");
    checkPartialArchiveRefresh(app, explorer, fixture, false);
    checkPartialArchiveRefresh(app, explorer, fixture, true);
    puts("PASS: archive copy and Extract as Archive report and refresh partial output after conflict cancellation");
    puts("PASS: search file actions and archive operations use selected paths, not the active pane");
}

static void checkWp04ExternalArchiveActions(FXApp& app, XFileExplorer* explorer, const FXString& fixture)
{
    const char* initialHostPathValue = getenv("SWORDFISH_HOST_PATH");
    const char* initialPathValue = getenv("PATH");
    const FXbool hadInitialHostPath = initialHostPathValue != NULL;
    const FXString initialHostPath = hadInitialHostPath ? initialHostPathValue : "";
    const FXString initialPath = initialPathValue ? initialPathValue : "";
    FXString testHostPath = initialHostPath;
    if (!testHostPath.empty()) testHostPath += ":";
    testHostPath += "/usr/bin:/bin";
    if (!initialPath.empty()) testHostPath += ":" + initialPath;
    assert(setenv("SWORDFISH_HOST_PATH", testHostPath.text(), 1) == 0);
    FilePanel* panel = explorer->getCurrentPanel();
    const FXString root = fixture + "/wp04-external";
    const FXString source = root + "/source", drop = root + "/drop", skip = root + "/skip";
    const FXString chosen = root + "/chosen";
    assert(mkdir(root.text(), 0700) == 0 && mkdir(source.text(), 0700) == 0 &&
           mkdir(drop.text(), 0700) == 0 && mkdir(skip.text(), 0700) == 0 && mkdir(chosen.text(), 0700) == 0);
    const FXString member = root + "/archive-content.txt";
    const FXString zip = source + "/ordinary.zip";
    writeConflictFile(member, "archive bytes");
    assert(system(("zip -q -j " + xf_quote(zip) + " " + xf_quote(member)).text()) == 0);

    auto selectArchive = [&]()
    {
        assert(panel->navigatePane(source));
        FileList* list = panel->getList();
        list->scan(true);
        list->killSelection();
        for (int i = 0; i < list->getNumItems(); ++i)
        {
            if (list->getItemPathname(i) == zip)
            {
                list->setCurrentItem(i);
                list->selectItem(i);
                break;
            }
        }
        assert(list->getNumSelectedItems() == 1);
    };

    writeConflictFile(drop + "/archive-content.txt", "keep drop");
    ConflictResponder dropConflict(app);
    dropConflict.choose(OverwriteBox::ID_CLICKED_RENAME);
    dropConflict.start();
    panel->extractArchiveFromDrop(drop, zip);
    dropConflict.done();
    assert(readConflictFile(drop + "/archive-content.txt") == "keep drop");
    assert(readConflictFile(drop + "/archive-content (1).txt") == "archive bytes");

    writeConflictFile(skip + "/archive-content.txt", "keep skip");
    ConflictResponder skipConflict(app);
    skipConflict.choose(OverwriteBox::ID_CLICKED_SKIP);
    skipConflict.start();
    panel->extractArchiveFromDrop(skip, zip);
    skipConflict.done();
    assert(readConflictFile(skip + "/archive-content.txt") == "keep skip");
    assert(xf_existfile(zip));

    const FXString failed = root + "/failed-stage-read";
    assert(mkdir(failed.text(), 0700) == 0);
    ErrorResponder stageError(app);
    stageError.start();
    failStageRead = true;
    panel->extractArchiveFromDrop(failed, zip);
    app.removeTimeout(&stageError, 1);
    assert(!failStageRead && stageError.shown == 1);
    assert(stageError.text.contains("Can't read extraction staging folder"));
    assert(!xf_existfile(failed + "/archive-content.txt") && xf_existfile(zip));

    ErrorResponder closeError(app);
    closeError.start();
    failStageClose = true;
    panel->extractArchiveFromDrop(failed, zip);
    app.removeTimeout(&closeError, 1);
    assert(!failStageClose && closeError.shown == 1);
    assert(closeError.text.contains("Can't close extraction staging folder"));
    assert(readConflictFile(failed + "/archive-content.txt") == "archive bytes" && xf_existfile(zip));

    const FXString archiveFolder = root + "/archive-folder";
    const FXString folderArchive = root + "/folder-conflict.zip";
    const FXString folderDestination = root + "/folder-destination";
    assert(mkdir(archiveFolder.text(), 0700) == 0 && mkdir(folderDestination.text(), 0700) == 0);
    writeConflictFile(archiveFolder + "/inside.txt", "archived folder item");
    assert(system(("cd " + xf_quote(root) + " && zip -q -r " + xf_quote(folderArchive) +
                   " archive-folder").text()) == 0);
    assert(mkdir((folderDestination + "/archive-folder").text(), 0700) == 0);
    writeConflictFile(folderDestination + "/archive-folder/inside.txt", "keep folder item");
    ConflictResponder folderMerge(app);
    folderMerge.choose(OverwriteBox::ID_CLICKED_OVERWRITE, false, true);
    folderMerge.choose(OverwriteBox::ID_CLICKED_RENAME);
    folderMerge.start();
    panel->extractArchiveFromDrop(folderDestination, folderArchive);
    folderMerge.done();
    assert(readConflictFile(folderDestination + "/archive-folder/inside.txt") == "keep folder item");
    assert(readConflictFile(folderDestination + "/archive-folder/inside (1).txt") == "archived folder item");

    writeConflictFile(source + "/archive-content.txt", "keep here");
    selectArchive();
    ConflictResponder hereConflict(app);
    hereConflict.choose(OverwriteBox::ID_CLICKED_RENAME);
    hereConflict.start();
    panel->onCmdExtractHere(NULL, 0, NULL);
    hereConflict.done();
    assert(readConflictFile(source + "/archive-content.txt") == "keep here");
    assert(readConflictFile(source + "/archive-content (1).txt") == "archive bytes");
    assert(xf_existfile(zip));

    const FXString folder = source + "/ordinary";
    assert(mkdir(folder.text(), 0700) == 0);
    writeConflictFile(folder + "/archive-content.txt", "keep folder");
    selectArchive();
    ConflictResponder folderConflict(app);
    folderConflict.choose(OverwriteBox::ID_CLICKED_RENAME);
    folderConflict.start();
    panel->onCmdExtractToFolder(NULL, 0, NULL);
    folderConflict.done();
    assert(readConflictFile(folder + "/archive-content.txt") == "keep folder");
    assert(readConflictFile(folder + "/archive-content (1).txt") == "archive bytes");

    writeConflictFile(chosen + "/archive-content.txt", "keep chosen");
    selectArchive();
    ArchiveDestinationAutomation destination(app, chosen, "Select a Destination Folder");
    app.addTimeout(&destination, 1, 10);
    ConflictResponder chosenConflict(app);
    chosenConflict.choose(OverwriteBox::ID_CLICKED_RENAME);
    chosenConflict.start();
    panel->onCmdExtract(NULL, 0, NULL);
    chosenConflict.done();
    assert(destination.handled);
    assert(readConflictFile(chosen + "/archive-content.txt") == "keep chosen");
    assert(readConflictFile(chosen + "/archive-content (1).txt") == "archive bytes");
    app.removeTimeout(&destination, 1);

    const FXString longName = "a-very-long-archived-filename-that-needs-to-remain-readable-in-the-conflict-dialog.txt";
    const FXString longMember = root + "/" + longName;
    const FXString longArchive = source + "/long-name.zip";
    const FXString longDestination = root + "/destination-with-a-long-name-for-the-extraction-conflict";
    assert(mkdir(longDestination.text(), 0700) == 0);
    writeConflictFile(longMember, "long archived content");
    writeConflictFile(longDestination + "/" + longName, "keep long content");
    assert(system(("zip -q -j " + xf_quote(longArchive) + " " + xf_quote(longMember)).text()) == 0);
    ConflictResponder cancelConflict(app);
    cancelConflict.choose(OverwriteBox::ID_CLICKED_CANCEL);
    cancelConflict.start();
    panel->extractArchiveFromDrop(longDestination, longArchive);
    cancelConflict.done();
    assert(cancelConflict.details.contains(longArchive) && !cancelConflict.details.contains("swordfish-extract-"));
    assert(readConflictFile(longDestination + "/" + longName) == "keep long content");
    assert(xf_existfile(longArchive));

    const FXString streamSource = source + "/stream.txt";
    writeConflictFile(streamSource, "single-stream bytes");
    const char* codecs[] = {"gzip", "bzip2", "xz", "zstd -q"};
    const char* decoders[] = {"gzip -dc", "bzip2 -dc", "xz -dc", "zstd -q -dc"};
    const char* suffixes[] = {"gz", "bz2", "xz", "zst"};
    for (size_t i = 0; i < 4; ++i)
    {
        FXString stream = source + "/stream.txt." + suffixes[i];
        FXString output = root + "/decoded-" + suffixes[i];
        assert(mkdir(output.text(), 0700) == 0);
        assert(system((FXString(codecs[i]) + " -c " + xf_quote(streamSource) + " > " +
                       xf_quote(stream)).text()) == 0);
        panel->extractArchiveFromDrop(output, stream);
        assert(readConflictFile(output + "/stream.txt") == "single-stream bytes");
        assert(xf_existfile(stream));
    }

    for (size_t i = 0; i < 4; ++i)
    {
        assert(panel->navigatePane(source));
        FileList* streamList = panel->getList();
        streamList->scan(true);
        streamList->killSelection();
        for (int j = 0; j < streamList->getNumItems(); ++j)
            if (streamList->getItemPathname(j) == streamSource)
            {
                streamList->setCurrentItem(j);
                streamList->selectItem(j);
            }
        assert(streamList->getNumSelectedItems() == 1);
        const FXString compressedOutput = root + "/chosen-name." + suffixes[i];
        PanelArchiveAutomation createStream(app, compressedOutput);
        app.addTimeout(&createStream, 1, 10);
        panel->onCmdAddToArch(NULL, 0, NULL);
        createStream.finish();
        assert(createStream.handled && xf_existfile(compressedOutput) && xf_existfile(streamSource));
        const FXString streamCopy = root + "/stream-output-" + suffixes[i];
        assert(system((FXString(decoders[i]) + " " + xf_quote(compressedOutput) + " > " +
                       xf_quote(streamCopy)).text()) == 0);
        assert(readConflictFile(streamCopy) == "single-stream bytes");
    }

    const FXString second = source + "/second.txt";
    writeConflictFile(second, "second source");
    FileList* list = panel->getList();
    list->scan(true);
    list->killSelection();
    for (int i = 0; i < list->getNumItems(); ++i)
        if (list->getItemPathname(i) == streamSource || list->getItemPathname(i) == second)
            list->selectItem(i);
    assert(list->getNumSelectedItems() == 2);
    const FXString rejected = root + "/multiple.xz";
    PanelArchiveAutomation rejectMultiple(app, rejected, false);
    app.addTimeout(&rejectMultiple, 1, 10);
    panel->onCmdAddToArch(NULL, 0, NULL);
    rejectMultiple.finish();
    assert(rejectMultiple.handled && !xf_existfile(rejected));
    assert(readConflictFile(streamSource) == "single-stream bytes" && xf_existfile(second));
    puts("PASS: external extraction preserves file and folder conflicts; all four routes preserve existing files; gzip, bzip2, xz and zstd preserve inputs and destinations; single-stream outputs honor chosen names and reject multiple sources");

#if defined(linux)
    const FXString fakebin = root + "/fakebin", packages = root + "/packages", packageLog = root + "/package.log";
    assert(mkdir(fakebin.text(), 0700) == 0 && mkdir(packages.text(), 0700) == 0);
    const FXString dpkgDeb = fakebin + "/dpkg-deb", dpkg = fakebin + "/dpkg", rpm = fakebin + "/rpm";
    writeConflictFile(dpkgDeb,
                      "#!/bin/sh\ncase \"$2\" in "
                      "*hang*) echo \"$$\" > \"$SWORDFISH_TEST_PACKAGE_MARKER\"; sleep 30;; "
                      "*invalid*) printf '%s\\n' 'bad;identity';; "
                      "*slow*) sleep 3; printf '%s\\n' verified-deb;; "
                      "*) printf '%s\\n' verified-deb;; esac\n");
    writeConflictFile(dpkg, "#!/bin/sh\nprintf '%s\\n' \"$@\" >> \"$SWORDFISH_TEST_PACKAGE_LOG\"\n");
    writeConflictFile(rpm, "#!/bin/sh\nif [ \"$1\" = -qp ]; then printf '%s\\n' verified-rpm; else printf '%s\\n' \"$@\" >> \"$SWORDFISH_TEST_PACKAGE_LOG\"; fi\n");
    for (const FXString& tool : {dpkgDeb, dpkg, rpm}) assert(chmod(tool.text(), 0700) == 0);
    const char* packagePathValue = getenv("PATH");
    const char* packageHostPathValue = getenv("SWORDFISH_HOST_PATH");
    const FXString packagePath = packagePathValue ? packagePathValue : "";
    const FXString packageHostPath = packageHostPathValue ? packageHostPathValue : "";
    FXString fakePath = fakebin + ":/usr/bin:/bin";
    assert(setenv("PATH", fakePath.text(), 1) == 0);
    assert(setenv("SWORDFISH_HOST_PATH", fakePath.text(), 1) == 0);
    assert(setenv("SWORDFISH_TEST_PACKAGE_LOG", packageLog.text(), 1) == 0);
    app.addSignal(SIGCHLD, explorer, XFileExplorer::ID_HARVEST);

    auto uninstallPackage = [&](const FXString& filename, const FXString& expected, const FXString& dialogTitle)
    {
        const FXString package = packages + "/" + filename;
        writeConflictFile(package, "fake package");
        assert(panel->navigatePane(packages));
        FileList* files = panel->getList();
        files->scan(true);
        files->killSelection();
        FXbool selected = false;
        const FXTime deadline = FXThread::time() + 5000000000LL;
        while (!selected && FXThread::time() < deadline)
        {
            for (int i = 0; i < files->getNumItems(); ++i)
                if (files->getItemPathname(i) == package)
                {
                    files->setCurrentItem(i);
                    files->selectItem(i);
                    selected = true;
                    break;
                }
            if (!selected) { app.runOneEvent(false); usleep(1000); }
        }
        assert(selected);
        unlink(packageLog.text());
        PackageRemovalResponder confirm(app, dialogTitle);
        confirm.start();
        const FXTime started = FXThread::time();
        panel->onCmdPkgUninstall(NULL, 0, NULL);
        assert(FXThread::time() - started < 1000000000LL);
        TimeoutMarker marker;
        app.addChore(&marker, 1);
        const FXTime confirmationDeadline = FXThread::time() + 10000000000LL;
        while ((!confirm.dialogs || !marker.fired) && FXThread::time() < confirmationDeadline)
        {
            app.runOneEvent(false);
            usleep(1000);
        }
        app.removeChore(&marker, 1);
        assert(marker.fired);
        assert(confirm.dialogs == 1);
        std::string actual;
        if (expected.empty())
        {
            assert(!xf_existfile(packageLog));
        }
        else
        {
            const FXTime commandDeadline = FXThread::time() + 5000000000LL;
            while (FXThread::time() < commandDeadline)
            {
                app.runOneEvent(false);
                if (xf_existfile(packageLog)) actual = readConflictFile(packageLog);
                if (actual.find(expected.text()) != std::string::npos) break;
                usleep(1000);
            }
            assert(actual == expected.text());
        }
    };
    uninstallPackage("misleading-hyphenated_filename.deb", "-r\nverified-deb\n", "Confirm Package Removal");
    uninstallPackage("misleading-package-version-9.rpm", "-e\nverified-rpm\n", "Confirm Package Removal");
    uninstallPackage("invalid.deb", FXString::null, "Error");
    uninstallPackage("slow.deb", "-r\nverified-deb\n", "Confirm Package Removal");

    const FXString hangPackage = packages + "/hang.deb", packageMarker = root + "/package-marker";
    writeConflictFile(hangPackage, "fake package");
    assert(setenv("SWORDFISH_TEST_PACKAGE_MARKER", packageMarker.text(), 1) == 0);
    FXComposite* packageParent = dynamic_cast<FXComposite*>(panel->getParent());
    assert(packageParent);
    FXuint packageColumns[] = { FileList::ID_COL_NAME };
    FilePanel* packagePanel = new FilePanel(explorer, "PACKAGE TEST", packageParent, explorer->getDirPanel(),
                                            packageColumns, 1);
    packagePanel->Next(panel);
    packagePanel->create();
    auto waitPackageProcess = [&]() {
        const FXTime deadline = FXThread::time() + 5000000000LL;
        while (transferFileSize(packageMarker) <= 0 && FXThread::time() < deadline)
        {
            app.runOneEvent(false);
            usleep(1000);
        }
        std::ifstream file(packageMarker.text());
        long process = -1;
        file >> process;
        assert(process > 0);
        return process;
    };
    auto assertPackageStopped = [&](long process) {
        const FXTime deadline = FXThread::time() + 5000000000LL;
        char state;
        while ((state = transferProcessState(process)) != 0 && state != 'Z' && FXThread::time() < deadline)
        {
            app.runOneEvent(false);
            usleep(1000);
        }
        assert(state == 0 || state == 'Z');
    };
    {
        PackageRemovalResponder error(app, "Error");
        error.start();
        assert(packagePanel->lookupPackageIdentity(hangPackage, DEB_PKG, 500));
        long process = waitPackageProcess();
        const FXTime deadline = FXThread::time() + 5000000000LL;
        while (!error.dialogs && FXThread::time() < deadline) { app.runOneEvent(false); usleep(1000); }
        assert(error.dialogs == 1 && !app.hasTimeout(packagePanel, FilePanel::ID_PACKAGE_LOOKUP_TIMER));
        assertPackageStopped(process);
    }
    assert(unlink(packageMarker.text()) == 0);
    assert(packagePanel->lookupPackageIdentity(hangPackage, DEB_PKG, 10000));
    long packageProcess = waitPackageProcess();
    delete packagePanel;
    assertPackageStopped(packageProcess);
    unsetenv("SWORDFISH_TEST_PACKAGE_MARKER");
    unsetenv("SWORDFISH_TEST_PACKAGE_LOG");
    if (packagePath.empty()) unsetenv("PATH"); else setenv("PATH", packagePath.text(), 1);
    if (packageHostPath.empty()) unsetenv("SWORDFISH_HOST_PATH");
    else setenv("SWORDFISH_HOST_PATH", packageHostPath.text(), 1);
    app.removeSignal(SIGCHLD);
    puts("PASS: package lookup stays responsive, rejects invalid identities, times out and stops on panel teardown");
#endif

#if defined(linux)
    FilePanel* watcher = explorer->getLeftPanel();
    const FXString saveA = root + "/save-a.zip", saveB = root + "/save-b.zip";
    struct stat beforeA = {}, beforeB = {};
    for (const FXString& archive : {saveA, saveB}) writeConflictFile(archive, "PK original");
    assert(stat(saveA.text(), &beforeA) == 0 && stat(saveB.text(), &beforeB) == 0);
    for (const FXString& archive : {saveA, saveB})
    {
        assert(rename(archive.text(), (archive + ".orig").text()) == 0);
        writeConflictFile(archive, "");
    }
    pid_t childA = fork();
    assert(childA >= 0);
    if (!childA) { for (;;) pause(); }
    pid_t childB = fork();
    assert(childB >= 0);
    if (!childB) { for (;;) pause(); }
    pid_t childC = fork();
    assert(childC >= 0);
    if (!childC) { for (;;) pause(); }
    const FXTime started = FXThread::time();
    watcher->watchArchiveSave(childA, saveA, beforeA, "zip", true, 4000);
    watcher->watchArchiveSave(childB, saveB, beforeB, "zip", true, 10000);
    watcher->watchArchiveSave(childC, saveA, beforeA, "zip", true, 10000);
    assert(FXThread::time() - started < 200000000LL);
    TimeoutMarker markers[200];
    for (TimeoutMarker& marker : markers) app.addChore(&marker, 1);
    const FXTime choresDeadline = FXThread::time() + 3000000000LL;
    for (;;)
    {
        bool complete = true;
        for (const TimeoutMarker& marker : markers) complete = complete && marker.fired;
        if (complete) break;
        assert(FXThread::time() < choresDeadline);
        app.runOneEvent(false);
    }
    MessageBox* warning = NULL;
    const FXTime warningDeadline = FXThread::time() + 6000000000LL;
    while (!warning && FXThread::time() < warningDeadline)
    {
        app.runOneEvent(false);
        warning = findArchiveSaveWarning(app.getRootWindow());
        usleep(1000);
    }
    assert(warning && !app.getModalWindow());
    TimeoutMarker whileWarned;
    app.addChore(&whileWarned, 1);
    const FXTime responsivenessDeadline = FXThread::time() + 1000000000LL;
    while (!whileWarned.fired && FXThread::time() < responsivenessDeadline) app.runOneEvent(false);
    assert(whileWarned.fired);
    for (TimeoutMarker& marker : markers)
    {
        app.removeChore(&marker, 1);
        assert(marker.fired);
    }
    assert(readConflictFile(saveA).empty() && readConflictFile(saveB).empty());
    int status = 0;
    assert(kill(childA, SIGTERM) == 0 && waitpid(childA, &status, 0) == childA);
    const FXTime stillSavingDeadline = FXThread::time() + 400000000LL;
    while (FXThread::time() < stillSavingDeadline) { app.runOneEvent(false); usleep(1000); }
    assert(readConflictFile(saveA).empty());
    assert(findArchiveSaveWarning(app.getRootWindow()) == warning);
    assert(kill(childC, SIGTERM) == 0 && waitpid(childC, &status, 0) == childC);
    {
        PackageRemovalResponder error(app, "Error");
        error.start();
        const FXTime deadline = FXThread::time() + 5000000000LL;
        while (!error.dialogs && FXThread::time() < deadline) { app.runOneEvent(false); usleep(1000); }
        assert(error.dialogs == 1);
    }
    assert(readConflictFile(saveA) == "PK original" && readConflictFile(saveB).empty());
    assert(!findArchiveSaveWarning(app.getRootWindow()));
    assert(app.hasTimeout(watcher, FilePanel::ID_ARCHIVE_SAVE_TIMER));
    assert(kill(childB, SIGTERM) == 0 && waitpid(childB, &status, 0) == childB);
    {
        PackageRemovalResponder error(app, "Error");
        error.start();
        const FXTime deadline = FXThread::time() + 5000000000LL;
        while (!error.dialogs && FXThread::time() < deadline) { app.runOneEvent(false); usleep(1000); }
        assert(error.dialogs == 1);
    }
    assert(readConflictFile(saveB) == "PK original");
    assert(!app.hasTimeout(watcher, FilePanel::ID_ARCHIVE_SAVE_TIMER));
    puts("PASS: concurrent legacy archive saves remain responsive and verify after completion, including after warning");

    pid_t dismissedChild = fork();
    assert(dismissedChild >= 0);
    if (!dismissedChild) { for (;;) pause(); }
    watcher->watchArchiveSave(dismissedChild, saveB, beforeB, "zip", false, 50);
    warning = NULL;
    const FXTime dismissDeadline = FXThread::time() + 5000000000LL;
    while (!warning && FXThread::time() < dismissDeadline)
    {
        app.runOneEvent(false);
        warning = findArchiveSaveWarning(app.getRootWindow());
        usleep(1000);
    }
    assert(warning && !app.getModalWindow());
    warning->handle(NULL, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
    assert(!findArchiveSaveWarning(app.getRootWindow()));
    assert(kill(dismissedChild, SIGTERM) == 0 && waitpid(dismissedChild, &status, 0) == dismissedChild);
    const FXTime stopDeadline = FXThread::time() + 5000000000LL;
    while (app.hasTimeout(watcher, FilePanel::ID_ARCHIVE_SAVE_TIMER) && FXThread::time() < stopDeadline)
    {
        app.runOneEvent(false);
        usleep(1000);
    }
    assert(!app.hasTimeout(watcher, FilePanel::ID_ARCHIVE_SAVE_TIMER));

    const FXString verifyTools = root + "/verify-tools", slowArchive = root + "/slow-save.zip";
    const FXString verifyMarker = root + "/verification-started";
    assert(mkdir(verifyTools.text(), 0700) == 0);
    writeConflictFile(verifyTools + "/tar",
                      "#!/bin/sh\n"
                      "if [ \"$2\" = \"$SWORDFISH_TEST_BAD_ARCHIVE\" ]; then\n"
                      "  echo \"$$\" > \"$SWORDFISH_TEST_VERIFY_MARKER\"\n"
                      "  sleep 3\n"
                      "  echo damaged >&2\n"
                      "  exit 1\n"
                      "fi\n"
                      "exit 0\n");
    assert(chmod((verifyTools + "/tar").text(), 0700) == 0);
    writeConflictFile(slowArchive, "PK original");
    struct stat slowBefore;
    assert(stat(slowArchive.text(), &slowBefore) == 0);
    assert(rename(slowArchive.text(), (slowArchive + ".orig").text()) == 0);
    writeConflictFile(slowArchive, "PK damaged archive");
    assert(setenv("SWORDFISH_HOST_PATH", (verifyTools + ":/usr/bin:/bin").text(), 1) == 0);
    assert(setenv("SWORDFISH_TEST_BAD_ARCHIVE", slowArchive.text(), 1) == 0);
    assert(setenv("SWORDFISH_TEST_VERIFY_MARKER", verifyMarker.text(), 1) == 0);
    app.addSignal(SIGCHLD, explorer, XFileExplorer::ID_HARVEST);
    pid_t verifyChild = fork();
    assert(verifyChild >= 0);
    if (!verifyChild) { for (;;) pause(); }
    watcher->watchArchiveSave(verifyChild, slowArchive, slowBefore, "zip", true, 10000);
    assert(kill(verifyChild, SIGTERM) == 0 && waitpid(verifyChild, &status, 0) == verifyChild);
    {
        PackageRemovalResponder error(app, "Error");
        error.start();
        const FXTime deadline = FXThread::time() + 10000000000LL;
        FXTime longest = 0;
        while (!error.dialogs && FXThread::time() < deadline)
        {
            const FXTime eventStart = FXThread::time();
            app.runOneEvent(false);
            longest = FXMAX(longest, FXThread::time() - eventStart);
            usleep(1000);
        }
        assert(error.dialogs == 1 && xf_existfile(verifyMarker));
        assert(longest < 1500000000LL);
    }
    assert(readConflictFile(slowArchive) == "PK original");
    assert(readConflictFile(slowArchive + ".failed") == "PK damaged archive");

    const FXString changingArchive = root + "/changing-save.zip";
    writeConflictFile(changingArchive, "PK original");
    struct stat changingBefore;
    assert(stat(changingArchive.text(), &changingBefore) == 0);
    assert(rename(changingArchive.text(), (changingArchive + ".orig").text()) == 0);
    writeConflictFile(changingArchive, "PK damaged archive");
    assert(unlink(verifyMarker.text()) == 0);
    assert(setenv("SWORDFISH_TEST_BAD_ARCHIVE", changingArchive.text(), 1) == 0);
    verifyChild = fork();
    assert(verifyChild >= 0);
    if (!verifyChild) { for (;;) pause(); }
    watcher->watchArchiveSave(verifyChild, changingArchive, changingBefore, "zip", true, 10000);
    assert(kill(verifyChild, SIGTERM) == 0 && waitpid(verifyChild, &status, 0) == verifyChild);
    {
        PackageRemovalResponder error(app, "Error");
        error.start();
        const FXTime deadline = FXThread::time() + 10000000000LL;
        while (!xf_existfile(verifyMarker) && FXThread::time() < deadline)
        {
            app.runOneEvent(false);
            usleep(1000);
        }
        assert(xf_existfile(verifyMarker));
        writeConflictFile(changingArchive, "PK user changed this archive while checking");
        while (!error.dialogs && FXThread::time() < deadline) { app.runOneEvent(false); usleep(1000); }
        assert(error.dialogs == 1);
    }
    assert(readConflictFile(changingArchive) == "PK user changed this archive while checking");
    assert(readConflictFile(changingArchive + ".orig") == "PK original");
    assert(!xf_existfile(changingArchive + ".failed"));

    const FXString teardownArchive = root + "/teardown-save.zip";
    writeConflictFile(teardownArchive, "PK original");
    struct stat teardownBefore;
    assert(stat(teardownArchive.text(), &teardownBefore) == 0);
    assert(rename(teardownArchive.text(), (teardownArchive + ".orig").text()) == 0);
    writeConflictFile(teardownArchive, "PK damaged archive");
    assert(unlink(verifyMarker.text()) == 0);
    assert(setenv("SWORDFISH_TEST_BAD_ARCHIVE", teardownArchive.text(), 1) == 0);
    FXComposite* parent = dynamic_cast<FXComposite*>(watcher->getParent());
    assert(parent);
    FXuint columns[] = { FileList::ID_COL_NAME };
    FilePanel* temporary = new FilePanel(explorer, "VERIFIER TEST", parent, explorer->getDirPanel(), columns, 1);
    temporary->Next(watcher);
    verifyChild = fork();
    assert(verifyChild >= 0);
    if (!verifyChild) { for (;;) pause(); }
    temporary->watchArchiveSave(verifyChild, teardownArchive, teardownBefore, "zip", true, 10000);
    assert(kill(verifyChild, SIGTERM) == 0 && waitpid(verifyChild, &status, 0) == verifyChild);
    const FXTime teardownDeadline = FXThread::time() + 5000000000LL;
    while (transferFileSize(verifyMarker) <= 0 && FXThread::time() < teardownDeadline)
    {
        app.runOneEvent(false);
        usleep(1000);
    }
    assert(transferFileSize(verifyMarker) > 0);
    std::ifstream verifierPidFile(verifyMarker.text());
    long verifierPid = -1;
    verifierPidFile >> verifierPid;
    assert(verifierPid > 0 && transferProcessState(verifierPid) != 0);
    delete temporary;
    const FXTime terminationDeadline = FXThread::time() + 5000000000LL;
    char verifierState;
    while ((verifierState = transferProcessState(verifierPid)) != 0 && verifierState != 'Z' &&
           FXThread::time() < terminationDeadline)
    {
        app.runOneEvent(false);
        usleep(1000);
    }
    assert(verifierState == 0 || verifierState == 'Z');
    assert(readConflictFile(teardownArchive) == "PK damaged archive");
    assert(readConflictFile(teardownArchive + ".orig") == "PK original");
    app.removeSignal(SIGCHLD);
    unsetenv("SWORDFISH_TEST_BAD_ARCHIVE");
    unsetenv("SWORDFISH_TEST_VERIFY_MARKER");
    puts("PASS: archive verification stays responsive, preserves later changes and stops on panel teardown");
#endif
    if (hadInitialHostPath) setenv("SWORDFISH_HOST_PATH", initialHostPath.text(), 1);
    else unsetenv("SWORDFISH_HOST_PATH");
}

static void checkSearchPerformance(FXApp& app, const FXString& fixture)
{
    const FXString root = fixture + "/search-performance";
    assert(mkdir(root.text(), 0700) == 0);
    const int count = 30000;
    for (int i = count - 1; i >= 0; --i)
    {
        char name[64];
        snprintf(name, sizeof(name), "/needle-%05d.txt", i);
        const FXString path = root + name;
        const int file = open(path.text(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        assert(file >= 0);
        assert(close(file) == 0);
    }

    LiveSearchTest* search = new LiveSearchTest(&app);
    search->setSearchPath(root);
    search->create();
    search->show(PLACEMENT_DEFAULT);
    search->setQuery("needle");
    pumpTransferEvents(app, 200000000LL);
    const FXTime started = FXThread::time();
    search->onCmdQuery(NULL, 0, NULL);
    FXTime first = 0, worst = FXThread::time() - started;
    int worstAt = 0;
    const FXTime deadline = started + 60000000000LL;
    while (search->pending() && FXThread::time() < deadline)
    {
        const FXTime before = FXThread::time();
        app.runOneEvent(false);
        const FXTime now = FXThread::time(), duration = now - before;
        if (duration > worst)
        {
            worst = duration;
            worstAt = search->getResults()->getNumItems();
        }
        if (!first && search->getResults()->getNumItems()) first = now - started;
        usleep(1000);
    }
    assert(!search->pending() && search->getResults()->getNumItems() == count);
    for (int i = 1; i < search->getResults()->getNumItems(); ++i)
        assert(search->getResults()->getSortFunc()(search->getResults()->getItem(i - 1),
                                                   search->getResults()->getItem(i)) <= 0);
    printf("Search performance, %d results: first %.1f ms; longest GUI event %.1f ms at %d results; total %.1f ms\n",
           count, first / 1e6, worst / 1e6, worstAt, (FXThread::time() - started) / 1e6);
    assert(first > 0 && first < 100000000LL);
    assert(worst < 50000000LL);

    FileList* results = search->getResults();
    const FXString selected = results->getItemPathname(0);
    results->selectItem(0);
    results->setCurrentItem(0);
    results->setAnchorItem(0);
    const FXTime sortStart = FXThread::time();
    results->onCmdSortByName(NULL, 0, NULL);
    FXTime worstSort = FXThread::time() - sortStart;
    while (results->isSearchSorting() && FXThread::time() < deadline)
    {
        const FXTime before = FXThread::time();
        app.runOneEvent(false);
        worstSort = FXMAX(worstSort, FXThread::time() - before);
        usleep(1000);
    }
    assert(!results->isSearchSorting());
    for (int i = 1; i < results->getNumItems(); ++i)
        assert(results->getSortFunc()(results->getItem(i - 1), results->getItem(i)) <= 0);
    assert(results->getItemPathname(results->getCurrentItem()) == selected);
    assert(results->isItemSelected(results->getCurrentItem()));
    printf("Search column sort: longest GUI event %.1f ms\n", worstSort / 1e6);
    assert(worstSort < 50000000LL);

    const FXTime restart = FXThread::time();
    search->onCmdQuery(NULL, 0, NULL);
    assert(FXThread::time() - restart < 50000000LL);
    while (search->pending() && search->getResults()->getNumItems() < 20000 && FXThread::time() < deadline)
    {
        app.runOneEvent(false);
        usleep(1000);
    }
    assert(search->pending() && search->getResults()->getNumItems() >= 20000);
    const FXTime stopStart = FXThread::time();
    search->onCmdStartStop(NULL, 0, NULL);
    const FXTime stopDuration = FXThread::time() - stopStart;
    printf("Search stop with %d results: %.1f ms\n", search->getResults()->getNumItems(), stopDuration / 1e6);
    assert(stopDuration < 100000000LL);
    waitForLiveSearch(app, *search);
    search->onCmdClose(NULL, 0, NULL);
    delete search;
}

static void checkSearchResultLimit(FXApp& app, const FXString& fixture)
{
    const FXString root = fixture + "/search-limit";
    assert(mkdir(root.text(), 0700) == 0);
    const int count = 200003;
    for (int i = 0; i < count; ++i)
    {
        const FXString path = root + "/needle-" + FXStringVal(i);
        const int file = open(path.text(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        assert(file >= 0);
        assert(close(file) == 0);
    }
    LiveSearchTest* search = new LiveSearchTest(&app);
    search->setSearchPath(root);
    search->create();
    search->show(PLACEMENT_DEFAULT);
    search->setQuery("needle");
    search->onCmdQuery(NULL, 0, NULL);
    TestDeadline deadline(160000);
    while (search->pending())
    {
        deadline.check("visible search result limit");
        app.runOneEvent(false);
        usleep(1000);
    }
    assert(!search->pending());
    assert(search->getResults()->getNumItems() == 200000);
    assert(search->statusText().find("Stopped at 200,000 results; narrow the search") == 0);
    assert(search->startStopText().contains("Search"));
    search->setQuery("no-matches");
    search->onCmdQuery(NULL, 0, NULL);
    waitForLiveSearch(app, *search);
    assert(search->getResults()->getNumItems() == 0);
    assert(search->statusText().find("0 found") == 0);
    search->onCmdClose(NULL, 0, NULL);
    delete search;
    puts("PASS: a real search stops at 200,000 results, displays the limit, and resets it on the next search");
}

int main(int argc, char** argv)
{
    if (argc == 3 && strcmp(argv[0], "archivemount") == 0)
    {
        for (;;) pause();
    }
    if (argc == 2 && FXString(argv[1]) == "--internal-transfer-worker")
        return swordfish_main(argc, argv);
    if (argc == 5 && FXString(argv[1]) == "--test-transfer-parent-close")
        return runTransferParentClose(argv);
    assert(argc == 3);
    setvbuf(stdout, NULL, _IONBF, 0);
    FXString prefix = argv[1], fixture = argv[2];
    XFApp app("SwordfishSearchTest", "SwordfishSearchTest");
    app.init(argc, argv);
    homedir = FXSystem::getHomeDirectory();
    xdgconfighome = homedir + "/config";
    xdgdatahome = homedir + "/data";
    execpath = prefix + "/bin/swordfish";
    // As in main(): FXApp::init() ran before the isolated config folder was chosen.
    assert(app.reg().read());
    FXuint status;
    assert(loadAppIcons(&app, &status));
    if (getenv("SWORDFISH_TEST_RESTORE_SESSION") || getenv("SWORDFISH_TEST_COLUMNS_RESTORE"))
    {
        vector_FXString noPaths;
        XFileExplorer* restored = new XFileExplorer(&app, noPaths, -1);
        mainWindow = restored;
        app.create();
        FilePanel* panels[] = {restored->getLeftPanel(), restored->getRightPanel()};
        const char* sections[] = {"LEFT TABS", "RIGHT TABS"};
        FXSettings expected;
        assert(expected.parseFile(fixture + (getenv("SWORDFISH_TEST_COLUMNS_RESTORE") ?
                                  "/columns-expected.rc" : "/session-expected.rc"), true));
        for (FXint pane = 0; pane < 2; ++pane)
        {
            TabButtons* tabs = panels[pane]->getTabButtons();
            TabButtons::State state = tabs->saveState();
            assert(state.paths.size() == expected.readUnsignedEntry(sections[pane], "test_count", 0));
            assert(state.selected == expected.readUnsignedEntry(sections[pane], "current_tab", 0));
            for (FXuint i = 0; i < state.paths.size(); ++i)
            {
                FXString key = "tab" + FXStringVal(i);
                assert(state.paths[i] == expected.readStringEntry(sections[pane], key.text(), ""));
                key = "view" + FXStringVal(i);
                assert(state.views[i] == expected.readUnsignedEntry(sections[pane], key.text(), 99));
                key = "column_mode" + FXStringVal(i);
                assert(state.columnModes[i] == expected.readUnsignedEntry(sections[pane], key.text(), 99));
                for (FXuint id = FileList::ID_COL_NAME; id <= FileList::ID_COL_DIRNAME; ++id)
                {
                    key = "width" + FXStringVal(i) + "_" + FXStringVal(id);
                    if (!expected.existingEntry(sections[pane], key.text())) continue;
                    auto width = state.columns[i].find(id);
                    assert(width != state.columns[i].end());
                    if (width->second != expected.readUnsignedEntry(sections[pane], key.text(), 0))
                        fprintf(stderr, "pane %d tab %u column %u width %u, expected %u\n", pane, i, id, width->second,
                                expected.readUnsignedEntry(sections[pane], key.text(), 0));
                    assert(width->second == expected.readUnsignedEntry(sections[pane], key.text(), 0));
                }
                FXString order;
                for (FXuint id : state.columnOrder)
                {
                    if (!order.empty()) order += ",";
                    order += FXStringVal(id - FileList::ID_COL_NAME);
                }
                FXString expectedOrder = expected.readStringEntry(pane ? "RIGHT PANEL" : "LEFT PANEL", "column_layout", "");
                if (order != expectedOrder)
                    fprintf(stderr, "pane %d restored columns '%s', expected '%s'\n", pane, order.text(), expectedOrder.text());
                assert(order == expectedOrder);
            }
        }
        assert(restored->getLeftPanel()->shown() && restored->getRightPanel()->shown());
        if (getenv("SWORDFISH_TEST_RESTORE_SESSION"))
        {
            restored->onCmdFileSearch(NULL, 0, NULL);
            FileList* searchFiles = restored->getFileSearchWindow()->getResults();
            assert((searchFiles->getColumnLayout() == std::vector<FXuint>{
                FileList::ID_COL_NAME, FileList::ID_COL_SIZE, FileList::ID_COL_DIRNAME}));
            assert(searchFiles->getHeaderSize(searchFiles->getHeaderIndex(FileList::ID_COL_SIZE)) == 287);
        }
        std::fflush(stdout);
        std::_Exit(0);
    }
    mainWindow = new FXMainWindow(&app, "Main regression");
    app.create();
    if (getenv("SWORDFISH_TEST_SEARCH_PERF"))
    {
        checkSearchPerformance(app, fixture);
        std::_Exit(0);
    }
    if (getenv("SWORDFISH_TEST_SEARCH_LIMIT"))
    {
        checkSearchResultLimit(app, fixture);
        std::_Exit(0);
    }
    app.reg().writeIntEntry("FILE SEARCH", "x", 60);
    app.reg().writeIntEntry("FILE SEARCH", "y", 50);
    app.reg().writeIntEntry("FILE SEARCH", "width", 900);
    app.reg().writeIntEntry("FILE SEARCH", "height", 650);
    FileSearch* geometrySearch = new FileSearch(&app, "Search geometry regression");
    assert(geometrySearch->getX() == 60 && geometrySearch->getY() == 50);
    assert(geometrySearch->getWidth() == 900 && geometrySearch->getHeight() == 650);
    geometrySearch->create();
    geometrySearch->show(PLACEMENT_DEFAULT);
    assert(geometrySearch->getX() == 60 && geometrySearch->getY() == 50);
    assert(geometrySearch->getWidth() == 900 && geometrySearch->getHeight() == 650);
    geometrySearch->position(120, 90, 760, 540);
    geometrySearch->onCmdClose(NULL, 0, NULL);
    FXint savedX = app.reg().readIntEntry("FILE SEARCH", "x", -1);
    FXint savedY = app.reg().readIntEntry("FILE SEARCH", "y", -1);
    FXint savedWidth = app.reg().readIntEntry("FILE SEARCH", "width", -1);
    FXint savedHeight = app.reg().readIntEntry("FILE SEARCH", "height", -1);
    assert(savedX == 120 && savedY == 90 && savedWidth == 760 && savedHeight == 540);
    FileSearch* restoredSearch = new FileSearch(&app, "Restored search geometry regression");
    assert(restoredSearch->getX() == savedX && restoredSearch->getY() == savedY);
    assert(restoredSearch->getWidth() == savedWidth && restoredSearch->getHeight() == savedHeight);
    delete restoredSearch;
    delete geometrySearch;
    puts("PASS: file search window geometry is saved and restored");
    checkLiveSearch(app, fixture);
    checkUnreadableSearchFolders(app, fixture);
    if (getenv("SWORDFISH_TEST_SEARCH_ONLY")) std::_Exit(0);
    checkFileConflicts(app, mainWindow, fixture);
    checkCopyVerification(app, mainWindow, fixture);
    LiveSearchTest* search = new LiveSearchTest(&app);
    search->create();
    search->show(PLACEMENT_SCREEN);
    checkIcon(search);
    FXDialogBox* dialog = new FXDialogBox(search, "Child regression");
    dialog->create();
    dialog->show(PLACEMENT_OWNER);
    checkIcon(dialog);
    dialog->hide();
    dialog->show(PLACEMENT_OWNER);
    checkIcon(dialog);
    puts("PASS: search and child windows expose the complete Swordfish taskbar icon");
    checkRenameMenu(search, fixture);

    search->setSearchPath(fixture + "/data");
    search->setQuery("match");
    search->onCmdQuery(NULL, 0, NULL);
    waitForLiveSearch(app, *search);
    assert(search->getResults()->getNumItems() == 1);
    assert(search->getResults()->getItemPathname(0) == fixture + "/data/match.txt");
    puts("PASS: in-process filename search returns only the matching path");

    const FXString bundleLibraries = fixture + "/bundle libraries";
    setenv("LD_LIBRARY_PATH", bundleLibraries.text(), 1);
    setenv("SWORDFISH_HOST_PATH", "/usr/bin:/bin", 1);
    FXString hostOutput;
    setenv("SWORDFISH_HOST_LD_LIBRARY_PATH", "/host/library path", 1);
    assert(xf_hostcommandoutput("sh -c 'printf \"%s\" \"$LD_LIBRARY_PATH\"'", hostOutput));
    assert(hostOutput == "/host/library path");
    unsetenv("SWORDFISH_HOST_LD_LIBRARY_PATH");
    assert(xf_hostcommandoutput("sh -c 'printf \"%s\" \"$LD_LIBRARY_PATH\"'", hostOutput));
    assert(hostOutput == bundleLibraries);
    puts("PASS: explicit host library paths and nonportable environments are preserved");
    unsetenv("LD_LIBRARY_PATH");
    setenv("SWORDFISH_HOST_LD_LIBRARY_PATH", "", 1);
    const FXString tools = fixture + "/tools", browserLog = fixture + "/browser.log";
    assert(mkdir(tools.text(), 0700) == 0);
    assert(symlink("/usr/bin/env", (tools + "/env").text()) == 0);
    {
        std::ofstream browser((tools + "/xdg-open").text());
        browser << "#!/bin/sh\n"
                   "test -z \"$LD_LIBRARY_PATH\" || exit 1\n"
                   "printf '%s\\n' \"$1\" > \"$SWORDFISH_TEST_BROWSER_LOG\"\n";
    }
    assert(chmod((tools + "/xdg-open").text(), 0700) == 0);
    setenv("SWORDFISH_TEST_BROWSER_LOG", browserLog.text(), 1);
    setenv("SWORDFISH_HOST_PATH", tools.text(), 1);
    const FXString data = fixture + "/data";
    { std::ofstream zip((data + "/sample.zip").text()); }
    { std::ofstream iso((data + "/sample.iso").text()); }
    { std::ofstream inlineRename((data + "/inline-context-original.txt").text()); inlineRename << "rename"; }
    vector_FXString paths;
    paths.push_back(data);
    mainWindow = NULL;
    app.reg().writeUnsignedEntry("OPTIONS", "panel_view", 3);
    XFileExplorer* explorer = new XFileExplorer(&app, paths, -1);
    mainWindow = explorer;
    explorer->create();
    explorer->show();
    FilePanel* panel = explorer->getCurrentPanel();
    FileList* files = panel->getList();
    const FXint savedFileIconSize = xf_toolbariconsize(&app, "filepaneliconsize");
    const FXint savedDetailIconSize = app.reg().readIntEntry("SETTINGS", "filepaneldetailiconsize", 24);
    const FXint savedTreeIconSize = xf_toolbariconsize(&app, "treepaniconsize");
    const FXint savedZoomStep = files->getZoomStep();
    assert(savedFileIconSize == 24 && savedDetailIconSize == 24);
    for (FXint size : {16, 24, 32})
    {
        app.reg().writeIntEntry("SETTINGS", "filepaneliconsize", size);
        app.reg().writeIntEntry("SETTINGS", "filepaneldetailiconsize", size);
        app.reg().writeIntEntry("SETTINGS", "file_zoom_level", 0);
        FileList::refreshIconSizes(&app);
        assert(files->getViewIconSize() == size);
        assert(explorer->getRightPanel()->getList()->getViewIconSize() == size);
        assert(files->getDetailIconSize() == size);
        assert(explorer->getRightPanel()->getList()->getDetailIconSize() == size);
        const char* screenshotDirectory = getenv("SWORDFISH_TEST_ICON_SIZE_SCREENSHOTS");
        if (screenshotDirectory && *screenshotDirectory)
        {
            const FileList::ViewMode originalMode = files->getViewMode();
            for (FileList::ViewMode mode : {FileList::VIEW_DETAILS, FileList::VIEW_ICONS})
            {
                files->setViewMode(mode);
                explorer->raise();
                pumpTransferEvents(app, 300000000LL);
                app.forceRefresh();
                explorer->layout();
                app.repaint();
                app.flush();
                app.flush(true);
                XSync(static_cast<Display*>(app.getDisplay()), False);
                const FXString modeName = mode == FileList::VIEW_DETAILS ? "details" : "icons";
                const FXString name = "file-icons-" + FXStringVal(size) + "-" + modeName;
                captureTransferWindow(explorer->id(), name.text(), screenshotDirectory);
            }
            files->setViewMode(originalMode);
        }
    }
    app.reg().writeIntEntry("SETTINGS", "filepaneliconsize", 24);
    app.reg().writeIntEntry("SETTINGS", "filepaneldetailiconsize", 24);
    app.reg().writeIntEntry("SETTINGS", "file_zoom_level", 0);
    FileList::refreshIconSizes(&app);
    assert(files->onCmdZoom(NULL, FXSEL(SEL_COMMAND, FileList::ID_ZOOM_IN), NULL) == 1);
    assert(files->getZoomStep() == 1 && files->getViewIconSize() == 27 && files->getDetailIconSize() == 26);
    assert(files->onCmdZoom(NULL, FXSEL(SEL_COMMAND, FileList::ID_ZOOM_RESET), NULL) == 1);
    assert(files->getZoomStep() == 0 && files->getViewIconSize() == 24 && files->getDetailIconSize() == 24);
    app.reg().writeIntEntry("SETTINGS", "filepaneliconsize", savedFileIconSize);
    app.reg().writeIntEntry("SETTINGS", "filepaneldetailiconsize", savedDetailIconSize);
    app.reg().writeIntEntry("SETTINGS", "file_zoom_level", savedZoomStep);
    FileList::refreshIconSizes(&app);
    DirPanel* sizePanel = explorer->getDirPanel();
    DirItem* treeRoot = static_cast<DirItem*>(sizePanel->getList()->getFirstItem());
    SidebarTree* sidebar = findSidebarTree(sizePanel);
    SidebarItem* sidebarRoot = sidebar ? static_cast<SidebarItem*>(sidebar->getFirstItem()) : NULL;
    assert(treeRoot && treeRoot->getOpenIcon());
    assert(sidebarRoot && sidebarRoot->getOpenIcon());
    for (FXint size : {16, 24, 32})
    {
        FXIcon* scaledFolder = xf_toolbaricon(&app, minifoldericon, size);
        FXIcon* scaledAction = xf_toolbaricon(&app, minicopyicon, size);
        FXIcon* folder = scaledFolder ? scaledFolder : minifoldericon;
        FXIcon* action = scaledAction ? scaledAction : minicopyicon;
        const FXint folderLongest = FXMAX(minifoldericon->getWidth(), minifoldericon->getHeight());
        const FXint actionLongest = FXMAX(minicopyicon->getWidth(), minicopyicon->getHeight());
        assert(FXMAX(folder->getWidth(), folder->getHeight()) == size);
        assert(FXMAX(action->getWidth(), action->getHeight()) == size);
        assert(folder->getWidth() == FXMAX(1, (minifoldericon->getWidth() * size + folderLongest / 2) /
                                                folderLongest));
        assert(folder->getHeight() == FXMAX(1, (minifoldericon->getHeight() * size + folderLongest / 2) /
                                                 folderLongest));
        assert(action->getWidth() == FXMAX(1, (minicopyicon->getWidth() * size + actionLongest / 2) /
                            actionLongest));
        assert(action->getHeight() == FXMAX(1, (minicopyicon->getHeight() * size + actionLongest / 2) /
                             actionLongest));
        delete scaledFolder;
        delete scaledAction;
    }
    puts("PASS: toolbar and tree icon sources fit the selected footprint without distortion");
    app.reg().writeIntEntry("SETTINGS", "file_zoom_level", 0);
    FXMenuPane fileSizeMenu(panel);
    FXMenuRadio fileSize24(&fileSizeMenu, "24 px", panel, FilePanel::ID_FILE_ICON_SIZE_24);
    assert(panel->onCmdFileIconSize(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_ICON_SIZE_24), NULL) == 1);
    assert(xf_toolbariconsize(&app, "filepaneliconsize") == 24);
    assert(app.reg().readIntEntry("SETTINGS", "filepaneldetailiconsize", 0) == 24);
    assert(files->getViewIconSize() == 24 && explorer->getRightPanel()->getList()->getViewIconSize() == 24);
    assert(files->getDetailIconSize() == 24 && explorer->getRightPanel()->getList()->getDetailIconSize() == 24);
    assert(panel->onUpdFileIconSize(&fileSize24, FXSEL(SEL_UPDATE, FilePanel::ID_FILE_ICON_SIZE_24), NULL) == 1);
    assert(fileSize24.getCheck());
    FXMenuPane treeSizeMenu(sizePanel);
    FXMenuRadio treeSize32(&treeSizeMenu, "32 px", sizePanel, DirPanel::ID_TREE_ICON_SIZE_32);
    assert(sizePanel->onCmdTreeIconSize(NULL, FXSEL(SEL_COMMAND, DirPanel::ID_TREE_ICON_SIZE_32), NULL) == 1);
    assert(xf_toolbariconsize(&app, "treepaniconsize") == 32);
    assert(FXMAX(treeRoot->getOpenIcon()->getWidth(), treeRoot->getOpenIcon()->getHeight()) == 32);
    assert(sizePanel->onUpdTreeIconSize(&treeSize32, FXSEL(SEL_UPDATE, DirPanel::ID_TREE_ICON_SIZE_32), NULL) == 1);
    assert(treeSize32.getCheck());
    sizePanel->setIconSize(24);
    assert(FXMAX(treeRoot->getOpenIcon()->getWidth(), treeRoot->getOpenIcon()->getHeight()) == 24);
    app.reg().writeIntEntry("SETTINGS", "treepaniconsize", 24);
    sizePanel->setIconSize(24);
    const FXint sidebarHeight24 = sidebarRoot->getHeight(sidebar);
    sizePanel->setIconSize(16);
    assert(FXMAX(treeRoot->getOpenIcon()->getWidth(), treeRoot->getOpenIcon()->getHeight()) == 16);
    app.reg().writeIntEntry("SETTINGS", "treepaniconsize", 16);
    sizePanel->setIconSize(16);
    const FXint sidebarHeight16 = sidebarRoot->getHeight(sidebar);
    assert(sidebarHeight24 > sidebarHeight16);
    app.reg().writeIntEntry("SETTINGS", "treepaniconsize", 32);
    sizePanel->setIconSize(32);
    const FXint sidebarHeight32 = sidebarRoot->getHeight(sidebar);
    assert(sidebarHeight32 > sidebarHeight24);
    sizePanel->setIconSize(xf_toolbariconsize(&app, "treepaniconsize"));

    const FXint savedMainToolbarSize = xf_toolbariconsize(&app, "maintoolbariconsize");
    const FXint savedCustomToolbarSize = xf_toolbariconsize(&app, "customtoolbariconsize");
    {
        PreferencesBox sizePreferences(explorer);
        sizePreferences.create();
        IconSizePreferencesAutomation applySizes(app, &sizePreferences, 32, 16, 32, false);
        applySizes.start();
        sizePreferences.execute(PLACEMENT_OWNER);
        assert(applySizes.handled);
        assert(xf_toolbariconsize(&app, "maintoolbariconsize") == 32);
        assert(xf_toolbariconsize(&app, "filepaneliconsize") == 16);
        assert(xf_toolbariconsize(&app, "treepaniconsize") == 32);
        assert(xf_toolbariconsize(&app, "customtoolbariconsize") == savedCustomToolbarSize);
        assert(files->getViewIconSize() == 16);
        assert(explorer->getRightPanel()->getList()->getViewIconSize() == 16);
        assert(files->getDetailIconSize() == 16);
        assert(explorer->getRightPanel()->getList()->getDetailIconSize() == 16);
        assert(FXMAX(treeRoot->getOpenIcon()->getWidth(), treeRoot->getOpenIcon()->getHeight()) == 32);
    }
    {
        PreferencesBox cancelledSizePreferences(explorer);
        cancelledSizePreferences.create();
        FXGroupBox* mainGroup = findGroupBox(&cancelledSizePreferences, "Main Toolbars");
        FXGroupBox* fileGroup = findGroupBox(&cancelledSizePreferences, "File Panels");
        FXGroupBox* treeGroup = findGroupBox(&cancelledSizePreferences, "Tree and Places");
        assert(mainGroup && fileGroup && treeGroup);
        assert(findRadioButton(mainGroup, "32 px")->getCheck());
        assert(findRadioButton(fileGroup, "16 px")->getCheck());
        assert(findRadioButton(treeGroup, "32 px")->getCheck());
        IconSizePreferencesAutomation cancelSizes(app, &cancelledSizePreferences, 16, 24, 16, true);
        cancelSizes.start();
        cancelledSizePreferences.execute(PLACEMENT_OWNER);
        assert(cancelSizes.handled);
        assert(xf_toolbariconsize(&app, "maintoolbariconsize") == 32);
        assert(xf_toolbariconsize(&app, "filepaneliconsize") == 16);
        assert(xf_toolbariconsize(&app, "treepaniconsize") == 32);
        assert(xf_toolbariconsize(&app, "customtoolbariconsize") == savedCustomToolbarSize);
        assert(files->getViewIconSize() == 16 && files->getDetailIconSize() == 16 &&
             FXMAX(treeRoot->getOpenIcon()->getWidth(), treeRoot->getOpenIcon()->getHeight()) == 32);
    }
    app.reg().writeIntEntry("SETTINGS", "maintoolbariconsize", savedMainToolbarSize);
    static_cast<XFileExplorer*>(mainWindow)->setMainToolbarIconSize(savedMainToolbarSize);
    app.reg().writeIntEntry("SETTINGS", "filepaneliconsize", savedFileIconSize);
    app.reg().writeIntEntry("SETTINGS", "file_zoom_level", savedZoomStep);
    FileList::refreshIconSizes(&app);
    app.reg().writeIntEntry("SETTINGS", "treepaniconsize", savedTreeIconSize);
    sizePanel->setIconSize(savedTreeIconSize);
    puts("PASS: Preferences applies independent toolbar, file-pane and Tree sizes; values persist, reopen and Cancel safely");
    puts("PASS: file icon baselines are independent of relative zoom; both panes and Tree icons resize");
    if (getenv("SWORDFISH_TEST_ICON_SIZES_ONLY")) std::_Exit(0);
    app.reg().writeIntEntry("SETTINGS", "file_zoom_level", 0);
    FXEvent zoomWheel = {};
    zoomWheel.state = CONTROLMASK;
    zoomWheel.code = 120;
    files->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &zoomWheel);
    assert(files->getZoomStep() == 1);
    zoomWheel.state = 0;
    zoomWheel.code = -120;
    files->handle(NULL, FXSEL(SEL_MOUSEWHEEL, 0), &zoomWheel);
    assert(files->getZoomStep() == 1);
    puts("PASS: Ctrl+wheel changes file zoom; plain wheel remains list scrolling");
    if (getenv("SWORDFISH_TEST_CTRL_WHEEL_ONLY")) std::_Exit(0);
    int inlineRenameIndex = -1;
    for (int i = 0; i < files->getNumItems(); ++i)
        if (files->getItemFilename(i) == "inline-context-original.txt") inlineRenameIndex = i;
    assert(inlineRenameIndex >= 0 && files->beginInlineRename(inlineRenameIndex));
    FXTextField* inlineEditor = findField(files, IconList::ID_INLINE_EDITOR);
    assert(inlineEditor);
    FXEvent inlineRenameEvent = {};
    inlineRenameEvent.root_x = 20;
    inlineRenameEvent.root_y = 20;
    InlineRenameMenuAutomation cancelInlineRename(app, inlineEditor, files, true);
    cancelInlineRename.start();
    assert(files->onInlineEditorPopupMenu(NULL, FXSEL(SEL_RIGHTBUTTONRELEASE, IconList::ID_INLINE_EDITOR),
                                          &inlineRenameEvent));
    assert(cancelInlineRename.handled && !files->isInlineEditing());
    assert(xf_existfile(data + "/inline-context-original.txt"));
    assert(!xf_existfile(data + "/inline-context-cancelled.txt"));
    assert(files->beginInlineRename(inlineRenameIndex));
    inlineEditor->setText("inline-context-renamed.txt");
    InlineRenameMenuAutomation commitInlineRename(app, inlineEditor, files, false);
    commitInlineRename.start();
    assert(files->onInlineEditorPopupMenu(NULL, FXSEL(SEL_RIGHTBUTTONRELEASE, IconList::ID_INLINE_EDITOR),
                                          &inlineRenameEvent));
    assert(commitInlineRename.handled && !files->isInlineEditing());
    assert(!xf_existfile(data + "/inline-context-original.txt"));
    assert(xf_existfile(data + "/inline-context-renamed.txt"));
    puts("PASS: inline rename context menu exposes text editing, Cancel preserves the name, and Rename commits it");
    if (getenv("SWORDFISH_TEST_INLINE_RENAME_ONLY")) std::_Exit(0);
    checkWp04ExternalArchiveActions(app, explorer, fixture);
#if defined(linux)
    app.addSignal(SIGCHLD, explorer, XFileExplorer::ID_HARVEST);
    checkLegacyArchiveClose(app, explorer, fixture);
    app.removeSignal(SIGCHLD);
#endif
    checkTreeArchiveRejectsStream(app, explorer, fixture);
    checkSearchFileActions(app, explorer, fixture);
    if (getenv("SWORDFISH_TEST_SEARCH_ACTIONS_ONLY")) std::_Exit(0);
    checkDeleteRefresh(explorer, fixture);
    if (getenv("SWORDFISH_TEST_DELETE_ONLY")) std::_Exit(0);
    checkDefaultDrops(app, explorer, fixture);
    checkRightDropExtract(app, explorer, fixture);
    if (getenv("SWORDFISH_TEST_DROPS_ONLY")) std::_Exit(0);
    if (getenv("SWORDFISH_TEST_COLUMNS_ONLY"))
    {
        checkColumnWidthPreferences(app, explorer, fixture);
        checkTrashColumnWidths(app, explorer);
        std::fflush(stdout);
        std::_Exit(0);
    }
    checkColumns(files);
    checkIndependentTransfers(app, explorer, prefix, fixture);
    {
        FileList* results = search->getResults();
        std::vector<FXuint> original = results->getColumnLayout();
        results->setColumnLayout({FileList::ID_COL_NAME, FileList::ID_COL_DIRNAME, FileList::ID_COL_SIZE});
        results->moveColumn(2, 1);
        assert(results->getHeaderId(1) == FileList::ID_COL_SIZE);
        FXString extra = data + "/match.txt";
        results->appendSearchResults(&extra, 1);
        FXint last = results->getNumItems() - 1;
        assert(results->getItemText(last).section('\t', 2) == data);
        assert(results->getItemFullPathname(last) == extra);
        results->setColumnLayout(original);
        puts("PASS: search results use the live column order for existing and newly arriving rows");
    }
    // Five normal columns (the Trash column count) must not be mistaken for the Trash layout
    files->setColumnLayout({FileList::ID_COL_NAME, FileList::ID_COL_SIZE, FileList::ID_COL_TYPE,
                            FileList::ID_COL_EXT, FileList::ID_COL_DATE});
    assert(files->getHeaderIndex(FileList::ID_COL_EXT) == 3);
    assert(files->getHeaderIndex(FileList::ID_COL_DATE) == 4);
    assert(files->getHeaderIndex(FileList::ID_COL_ORIGPATH) == -1);
    assert(files->getHeaderIndex(FileList::ID_COL_USER) == -1);
    files->onToggleColumn(NULL, FXSEL(SEL_COMMAND, FileList::ID_COLUMN_TOGGLE +
                             FileList::ID_COL_EXT - FileList::ID_COL_NAME), NULL);
    assert(files->getHeaderIndex(FileList::ID_COL_EXT) == -1);
    assert(files->getHeaderIndex(FileList::ID_COL_DATE) == 3);
    puts("PASS: a normal five-column layout reports its own columns, not the Trash columns");
    TabButtons* columnTabs = panel->getTabButtons();
    files->setColumnLayout({FileList::ID_COL_NAME, FileList::ID_COL_SIZE, FileList::ID_COL_TYPE});
    files->setHeaderSize(0, 333);
    const std::vector<FXuint> firstLayout = files->getColumnLayout();
    columnTabs->addTab(data);
    files->onToggleColumn(NULL, FXSEL(SEL_COMMAND, FileList::ID_COLUMN_TOGGLE +
                             FileList::ID_COL_LINK - FileList::ID_COL_NAME), NULL);
    const std::vector<FXuint> secondLayout = files->getColumnLayout();
    assert(firstLayout != secondLayout);
    files->setHeaderSize(files->getHeaderIndex(FileList::ID_COL_LINK), 278);
    files->setHeaderSize(0, 555);
    columnTabs->setCurrentTab(0);
    assert(files->getHeaderSize(0) == 333);
    assert(files->getColumnLayout() == secondLayout);
    columnTabs->setCurrentTab(1);
    assert(files->getHeaderSize(0) == 555);
    assert(files->getColumnLayout() == secondLayout);
    columnTabs->moveTab(1, 0);
    assert(files->getHeaderSize(0) == 555);
    assert(files->getColumnLayout() == secondLayout);
    columnTabs->saveTabs("COLUMN_TEST");
    const FXString savedColumns = fixture + "/columns.rc";
    assert(app.reg().unparseFile(savedColumns));
    app.reg().deleteSection("COLUMN_TEST");
    assert(app.reg().parseFile(savedColumns, true));
    columnTabs->clearTabs();
    assert(columnTabs->restoreTabs("COLUMN_TEST", 0));
    assert(files->getHeaderSize(0) == 555);
    assert(files->getHeaderSize(files->getHeaderIndex(FileList::ID_COL_LINK)) == 278);
    columnTabs->setCurrentTab(1);
    assert(files->getHeaderSize(0) == 333);
    const TabButtons::State savedTabs = columnTabs->saveState();
    columnTabs->onCmdMoveLeft(NULL, FXSEL(SEL_COMMAND, TabButtons::ID_START_MOVE_LEFT + 1), NULL);
    assert(files->getHeaderSize(0) == 333);
    columnTabs->onCmdMoveRight(NULL, FXSEL(SEL_COMMAND, TabButtons::ID_START_MOVE_RIGHT), NULL);
    assert(files->getHeaderSize(0) == 333);
    columnTabs->onCmdCloseButton(NULL, FXSEL(SEL_COMMAND, TabButtons::ID_START_CLOSE + 1), NULL);
    assert(files->getHeaderSize(0) == 555);
    columnTabs->restoreState(savedTabs);
    assert(files->getHeaderSize(0) == 333);
    const std::vector<FXuint> newDefaults = {FileList::ID_COL_NAME, FileList::ID_COL_DATE};
    columnTabs->clearTabs();
    files->setColumnLayout(newDefaults);
    assert(columnTabs->restoreTabs("COLUMN_TEST", 0));
    assert(files->getColumnLayout() == newDefaults);
    columnTabs->restoreState(savedTabs);
    const FXString renamedFolder = fixture +
        "/A-folder-name-that-is-deliberately-long-to-check-unavailable-tab-labels-and-path-not-found-messages";
    const FXString renamedTarget = fixture + "/Z";
    assert(mkdir(renamedFolder.text(), 0700) == 0);
    assert(rename(renamedFolder.text(), renamedTarget.text()) == 0);
    app.reg().deleteSection("MISSING TAB TEST");
    app.reg().writeStringEntry("MISSING TAB TEST", "tab0", renamedFolder.text());
    app.reg().writeStringEntry("MISSING TAB TEST", "tab1", data.text());
    app.reg().writeUnsignedEntry("MISSING TAB TEST", "current_tab", 0);
    columnTabs->clearTabs();
    assert(columnTabs->restoreTabs("MISSING TAB TEST", 0));
    assert(columnTabs->getNumActiveTabs() == 2 && columnTabs->getPath(0) == renamedFolder &&
           columnTabs->getPath(1) == data);
    assert(columnTabs->getCurrentTab() == 1 && files->getDirectory() == data);
    FXButton* missingTabButton = dynamic_cast<FXButton*>(columnTabs->childAtIndex(0)->getFirst());
    assert(missingTabButton && missingTabButton->getTextColor() == app.getShadowColor());
    MissingTabResponder::screenshot(app, explorer, "missing-tab-default");
    const FXint savedExplorerWidth = explorer->getWidth();
    explorer->resize(640, explorer->getHeight());
    app.forceRefresh();
    MissingTabResponder::screenshot(app, explorer, "missing-tab-narrow");
    explorer->resize(savedExplorerWidth, explorer->getHeight());
    app.forceRefresh();
    {
        MissingTabResponder cancelMissingTab(app, DialogBox::ID_CANCEL);
        cancelMissingTab.screenshotName = "missing-tab-dialog-narrow";
        app.addTimeout(&cancelMissingTab, 1, 10);
        explorer->resize(640, explorer->getHeight());
        app.forceRefresh();
        columnTabs->onCmdPathButton(NULL, FXSEL(SEL_COMMAND, TabButtons::ID_START_TAB), NULL);
        explorer->resize(savedExplorerWidth, explorer->getHeight());
        app.forceRefresh();
        assert(cancelMissingTab.shown && cancelMissingTab.text.contains(renamedFolder) &&
               columnTabs->getNumActiveTabs() == 2 &&
               columnTabs->getCurrentTab() == 1 && files->getDirectory() == data);
    }
    {
        MissingTabResponder removeMissingTab(app, DialogBox::ID_ACCEPT);
        removeMissingTab.screenshotName = "missing-tab-dialog-default";
        app.addTimeout(&removeMissingTab, 1, 10);
        columnTabs->onCmdPathButton(NULL, FXSEL(SEL_COMMAND, TabButtons::ID_START_TAB), NULL);
        assert(removeMissingTab.shown && columnTabs->getNumActiveTabs() == 1 &&
               columnTabs->getPath(0) == data && files->getDirectory() == data);
    }
    columnTabs->restoreState(savedTabs);
    const FXString unavailableGvfsTab = "/run/user/" + FXStringVal(getuid()) +
        "/gvfs/smb-share:server=restore.test,share=Missing";
    app.reg().deleteSection("REMOTE TAB TEST");
    app.reg().writeStringEntry("REMOTE TAB TEST", "tab0", unavailableGvfsTab.text());
    app.reg().writeStringEntry("REMOTE TAB TEST", "tab1", data.text());
    app.reg().writeUnsignedEntry("REMOTE TAB TEST", "current_tab", 0);
    columnTabs->clearTabs();
    assert(columnTabs->restoreTabs("REMOTE TAB TEST", 0));
    assert(columnTabs->getCurrentTab() == 0 && columnTabs->getPath(0) == unavailableGvfsTab &&
           files->getDirectory() == unavailableGvfsTab);
    columnTabs->restoreState(savedTabs);
    app.reg().deleteSection("MISSING TAB TEST");
        if (getenv("SWORDFISH_TEST_TAB_RESTORE_ONLY")) std::_Exit(0);
    BookmarksList* sidebarBookmarks = explorer->getDirPanel()->getBookmarksList();
    FXString missingBookmarkName = "Unavailable bookmark regression";
    FXString missingBookmarkPath = renamedFolder;
    FXString missingBookmarkIcon;
    assert(sidebarBookmarks->appendBookmark(missingBookmarkName, missingBookmarkPath, missingBookmarkIcon) == 1);
    assert(sidebarBookmarks->getItemPathname(missingBookmarkName) == renamedFolder);
    explorer->getDirPanel()->onUpdBookmarks(NULL, 0, NULL);
    int missingBookmarkIndex = sidebarBookmarks->findItem(missingBookmarkName);
    assert(missingBookmarkIndex >= 0);
    app.forceRefresh();
    pumpTransferEvents(app, 300000000);
    SidebarTree* bookmarkTree = findSidebarTree(explorer->getDirPanel());
    assert(bookmarkTree);
    auto findMissingBookmark = [&]() -> SidebarItem*
    {
        for (FXTreeItem* node = bookmarkTree->getFirstItem(); node; node = node->getBelow())
        {
            SidebarItem* item = static_cast<SidebarItem*>(node);
            if (item->kind == SidebarItem::BOOKMARK && item->key == missingBookmarkName)
                return item;
        }
        return NULL;
    };
    SidebarItem* missingBookmarkItem = findMissingBookmark();
    assert(missingBookmarkItem && missingBookmarkItem->muted && missingBookmarkItem->isEnabled() &&
           missingBookmarkItem->tip.contains(renamedFolder));
    explorer->onUpdBookmarksMenu(NULL, 0, NULL);
    FXMenuCommand* missingBookmarkCommand =
        findMenuCommand(explorer->getBookmarksMenu(), missingBookmarkName);
    assert(missingBookmarkCommand && missingBookmarkCommand->isEnabled() &&
           missingBookmarkCommand->getTipText().contains(renamedFolder));
    const FXColor normalBookmarkText = Theme::current(&app).colorFor("menus", "foreground");
    assert(missingBookmarkCommand->getTextColor() != normalBookmarkText);
    assert(mkdir(renamedFolder.text(), 0700) == 0);
    app.forceRefresh();
    pumpTransferEvents(app, 500000000);
    missingBookmarkItem = findMissingBookmark();
    assert(missingBookmarkItem && !missingBookmarkItem->muted && missingBookmarkItem->tip.empty());
    explorer->onUpdBookmarksMenu(NULL, 0, NULL);
    missingBookmarkCommand = findMenuCommand(explorer->getBookmarksMenu(), missingBookmarkName);
    assert(missingBookmarkCommand && missingBookmarkCommand->isEnabled() &&
           missingBookmarkCommand->getTextColor() == normalBookmarkText);
    assert(rmdir(renamedFolder.text()) == 0);
    app.forceRefresh();
    pumpTransferEvents(app, 500000000);
    missingBookmarkItem = findMissingBookmark();
    assert(missingBookmarkItem && missingBookmarkItem->muted && missingBookmarkItem->isEnabled());
    explorer->onUpdBookmarksMenu(NULL, 0, NULL);
    missingBookmarkCommand = findMenuCommand(explorer->getBookmarksMenu(), missingBookmarkName);
    assert(missingBookmarkCommand && missingBookmarkCommand->isEnabled() &&
           missingBookmarkCommand->getTextColor() != normalBookmarkText);
    const FXString beforeMissingBookmark = explorer->getCurrentPanel()->getDirectory();
    MissingTabResponder::screenshot(app, explorer, "missing-bookmark-default");
    {
        MissingTabResponder cancelMissingBookmarkMenu(app, DialogBox::ID_CANCEL);
        app.addTimeout(&cancelMissingBookmarkMenu, 1, 10);
        explorer->onCmdGotoBookmark(missingBookmarkCommand, FXSEL(SEL_COMMAND, 0), NULL);
        assert(cancelMissingBookmarkMenu.shown && cancelMissingBookmarkMenu.text.contains(renamedFolder) &&
               sidebarBookmarks->getItemPathname(missingBookmarkName) == renamedFolder &&
               explorer->getCurrentPanel()->getDirectory() == beforeMissingBookmark);
    }
    sidebarBookmarks->setCurrentItem(missingBookmarkIndex);
    assert(sidebarBookmarks->getCurrentItem() == missingBookmarkName);
    {
        MissingTabResponder cancelMissingBookmark(app, DialogBox::ID_CANCEL);
        cancelMissingBookmark.screenshotName = "missing-bookmark-dialog";
        app.addTimeout(&cancelMissingBookmark, 1, 10);
        explorer->getDirPanel()->onSidebarActivate(NULL, FXSEL(SEL_COMMAND, DirPanel::ID_SIDEBAR),
                                                 missingBookmarkItem);
        assert(cancelMissingBookmark.shown && cancelMissingBookmark.text.contains(renamedFolder) &&
               sidebarBookmarks->getItemPathname(missingBookmarkName) == renamedFolder &&
               explorer->getCurrentPanel()->getDirectory() == beforeMissingBookmark);
    }
    {
        sidebarBookmarks->setCurrentItem(missingBookmarkIndex);
        MissingTabResponder removeMissingBookmark(app, DialogBox::ID_ACCEPT);
        app.addTimeout(&removeMissingBookmark, 1, 10);
        explorer->getDirPanel()->onSidebarActivate(NULL, FXSEL(SEL_COMMAND, DirPanel::ID_SIDEBAR),
                                                 missingBookmarkItem);
        assert(removeMissingBookmark.shown && sidebarBookmarks->getItemPathname(missingBookmarkName).empty() &&
               explorer->getCurrentPanel()->getDirectory() == beforeMissingBookmark &&
               !findMissingBookmark());
    }
    puts("PASS: missing saved tabs stay dimmed; selecting one reports the path, Cancel preserves it, and Remove Tab leaves the pane unchanged");
    puts("PASS: unavailable bookmarks in the menu and sidebar are dimmed, clickable, report the path, and can be kept or removed");
    puts("PASS: tab column widths survive switching, both reorder methods, closing and saved-settings restoration");
    puts("PASS: changing tabs or restoring saved tabs preserves the panel's shared column layout");
    const FXString folder = data + "/tab target";
    assert(mkdir(folder.text(), 0700) == 0);
    files->setDirectory(fixture);
    files->setDirectory(data);
    files->killSelection();
    FXint folderIndex = 0;
    while (folderIndex < files->getNumItems() && files->getItemFilename(folderIndex) != "tab target")
        ++folderIndex;
    assert(folderIndex < files->getNumItems());
    files->setCurrentItem(folderIndex);
    files->selectItem(folderIndex);
    panel->onCmdCopyName(NULL, 0, NULL);
    assert(clipboard == folder && clipboard_type == COPYNAME_CLIPBOARD);
    // A second Copy Path in the same session must keep serving the path. acquireClipboard()
    // calls onClipboardLost() on the window that already owns the clipboard - this same
    // panel - which used to reset the type, so every copy after the first served nothing
    // until the application restarted (T-05).
    panel->onCmdCopyName(NULL, 0, NULL);
    assert(clipboard == folder && clipboard_type == COPYNAME_CLIPBOARD);
    // A second Cut must stay a Cut rather than turning into a Copy (M-049 / T-05)
    panel->handle(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_CUT_CLIPBOARD), NULL);
    assert(clipboard_type == CUT_CLIPBOARD);
    panel->handle(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_CUT_CLIPBOARD), NULL);
    assert(clipboard_type == CUT_CLIPBOARD);
    ArchiveMenu folderMenu(&app);
    folderMenu.selector = FilePanel::ID_OPEN_NEW_TAB;
    app.addTimeout(&folderMenu, 1, 10);
    FXEvent folderEvent = {};
    folderEvent.code = KEY_Menu;
    panel->onCmdPopupMenu(NULL, 0, &folderEvent);
    assert(folderMenu.seen);
    TabButtons* tabs = panel->getTabButtons();
    const FXuint originalTab = tabs->getCurrentTab(), originalCount = tabs->getNumActiveTabs();
    assert(panel->onCmdOpenNewTab(NULL, 0, NULL) == 1);
    assert(tabs->getNumActiveTabs() == originalCount + 1 && panel->getDirectory() == folder);
    assert(tabs->getPath(originalTab) == data);
    tabs->onCmdPathButton(NULL, FXSEL(SEL_COMMAND, TabButtons::ID_START_TAB + originalTab), NULL);
    assert(panel->getDirectory() == data);
    files->killSelection();
    assert(panel->onCmdOpenNewTab(NULL, 0, NULL) == 0);
    FXMenuPane validationMenu(panel);
    FXMenuCommand folderCommand(&validationMenu, "Open in New Tab", NULL, panel, FilePanel::ID_OPEN_NEW_TAB);
    for (FXint i = 0; i < files->getNumItems(); ++i)
    {
        if (files->getItemFilename(i) == "match.txt")
        {
            files->setCurrentItem(i);
            files->selectItem(i);
            panel->onUpdOpenNewTab(&folderCommand, 0, NULL);
            assert(!folderCommand.isEnabled() && panel->onCmdOpenNewTab(NULL, 0, NULL) == 0);
        }
    }
    files->setCurrentItem(folderIndex);
    files->selectItem(folderIndex);
    panel->onUpdOpenNewTab(&folderCommand, 0, NULL);
    assert(!folderCommand.isEnabled() && panel->onCmdOpenNewTab(NULL, 0, NULL) == 0);
    assert(tabs->getNumActiveTabs() == originalCount + 1);
    files->killSelection();
    puts("PASS: selected folder context menu opens a new active tab without changing the original tab");
    FilePanel* destination = panel == explorer->getLeftPanel() ?
                             explorer->getRightPanel() : explorer->getLeftPanel();
    const FXString target = fixture + "/other pane";
    assert(mkdir(target.text(), 0700) == 0);
    destination->getTabButtons()->addTab(target, false);
    panel->setActive();
    app.reg().writeUnsignedEntry("OPTIONS", "ask_before_copy", false);
    files->killSelection();
    FXint sourceIndex = 0;
    while (sourceIndex < files->getNumItems() && files->getItemFilename(sourceIndex) != "other.txt") ++sourceIndex;
    assert(sourceIndex < files->getNumItems());
    files->setCurrentItem(sourceIndex);
    files->selectItem(sourceIndex);
    panel->onCmdFileMan(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_COPY), NULL);
    FXTime copyDeadline = FXThread::time() + 5000000000LL;
    while ((!FXStat::isFile(target + "/other.txt") ||
            readConflictFile(target + "/other.txt") != "other\n") && FXThread::time() < copyDeadline)
    {
        app.runOneEvent(false);
        usleep(1000);
    }
    assert(FXStat::isFile(target + "/other.txt"));
    assert(readConflictFile(target + "/other.txt") == "other\n");
    assert(unlink((target + "/other.txt").text()) == 0);
    files->selectItem(sourceIndex);
    panel->onCmdOtherPane(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_LINK_OTHER_PANE), NULL);
    assert(FXStat::isLink(target + "/other.txt"));
    assert(unlink((target + "/other.txt").text()) == 0);
    files->selectItem(sourceIndex);
    panel->onCmdFileMan(NULL, FXSEL(SEL_COMMAND, FilePanel::ID_FILE_CUT), NULL);
    FXTime moveDeadline = FXThread::time() + 5000000000LL;
    while ((!FXStat::isFile(target + "/other.txt") || FXStat::exists(data + "/other.txt")) &&
           FXThread::time() < moveDeadline)
    {
        app.runOneEvent(false);
        usleep(1000);
    }
    assert(FXStat::isFile(target + "/other.txt") && !FXStat::exists(data + "/other.txt"));
    puts("PASS: Copy Path is plain full-path text and other-pane transfers use its active tab");
    PreferencesBox* preferences = new PreferencesBox(explorer);
    preferences->create();
    preferences->show();
    preferences->resize(preferences->getWidth(), 400);
    preferences->layout();
    FXTabBook* pages = findPreferencesTabs(preferences);
    assert(pages);
    for (FXint page = 0; page < pages->numChildren() / 2; ++page)
    {
        pages->setCurrent(page);
        preferences->layout();
        checkPreferencesScrolling(app, preferences);
    }
    preferences->hide();
    puts("PASS: every Preferences page scrolls by readable lines and reaches both ends; nested lists scroll independently");
    checkWheelChaining(app, explorer);
    puts("PASS: wheel over a nested list at its end scrolls the page; otherwise the list or spinner keeps the wheel");
    const std::vector<FXuint> beforeLeft = explorer->getLeftPanel()->getList()->getColumnLayout();
    const std::vector<FXuint> beforeRight = explorer->getRightPanel()->getList()->getColumnLayout();
    PaneColumnsRegression panePreferences(preferences);
    app.addTimeout(&panePreferences, 1, 10);
    preferences->execute(PLACEMENT_OWNER);
    assert(explorer->getLeftPanel()->getList()->getColumnLayout() == beforeLeft);
    assert(explorer->getRightPanel()->getList()->getColumnLayout() == beforeRight);
    panePreferences.accept = true;
    app.addTimeout(&panePreferences, 1, 10);
    preferences->execute(PLACEMENT_OWNER);
    assert(explorer->getLeftPanel()->getList()->getHeaderIndex(FileList::ID_COL_SIZE) < 0);
    assert(explorer->getRightPanel()->getList()->getHeaderIndex(FileList::ID_COL_SIZE) >= 0);
    assert(explorer->getLeftPanel()->getList()->getHeaderIndex(FileList::ID_COL_EXT) >= 0);
    assert(explorer->getRightPanel()->getList()->getHeaderIndex(FileList::ID_COL_EXT) < 0);
    {
        FileList* left = explorer->getLeftPanel()->getList();
        FileList* right = explorer->getRightPanel()->getList();
        right->setColumnLayout({FileList::ID_COL_NAME, FileList::ID_COL_TYPE, FileList::ID_COL_EXT});
        left->setSortFunc(FileList::ascendingExt);
        left->sortItems();
        FXString previous;
        for (FXint i = 0; i < left->getNumItems(); ++i)
        {
            if (left->isItemDirectory(i) || left->isItemArchive(i)) continue;
            FXString extension = left->getItemText(i).section('\t', left->getHeaderIndex(FileList::ID_COL_EXT));
            assert(compare(previous, extension) <= 0);
            previous = extension;
        }
        right->setColumnLayout({FileList::ID_COL_NAME, FileList::ID_COL_SIZE});
        puts("PASS: sorting resolves field indices from the current pane, not the other pane's layout");
    }
    std::vector<FXuint> sharedLayout = explorer->getLeftPanel()->getList()->getColumnLayout();
    for (FXuint i = 0; i < explorer->getLeftPanel()->getTabButtons()->getNumActiveTabs(); ++i)
    {
        explorer->getLeftPanel()->getTabButtons()->setCurrentTab(i);
        assert(explorer->getLeftPanel()->getList()->getColumnLayout() == sharedLayout);
    }
    panel->setActive();
    files->setDirectory(data);
    puts("PASS: Preferences edits left/right columns independently, Cancel discards, Accept applies immediately to every tab");
    checkColumnWidthPreferences(app, explorer, fixture);
    checkTrashColumnWidths(app, explorer);
    checkVanishedSelectionRequestor(app);
    assert(explorer->onCmdUserManual(NULL, 0, NULL) == 1);
    for (int i = 0; i < 500 && access(browserLog.text(), F_OK) != 0; ++i)
    {
        app.runOneEvent(false);
        usleep(10000);
    }
    {
        std::ifstream browser(browserLog.text());
        std::string uri;
        std::getline(browser, uri);
        assert(FXURL::decode(uri.c_str()) == "file://" + prefix + "/share/swordfish/manual/index.html");
        assert(uri.find(' ') == std::string::npos && uri.find("%25") != std::string::npos);
    }
    assert(unlink(browserLog.text()) == 0);
    puts("PASS: User Manual uses the host browser and safely encodes spaces and percent signs in its local path");
    for (const char* name : {"sample.zip", "sample.iso"})
    {
        files->killSelection();
        int index = 0;
        while (index < files->getNumItems() && files->getItemFilename(index) != name) ++index;
        assert(index < files->getNumItems() && files->isItemArchive(index));
        files->setCurrentItem(index);
        files->selectItem(index);
        ArchiveMenu menu(&app);
        app.addTimeout(&menu, 1, 10);
        FXEvent event = {};
        event.code = KEY_Menu;
        panel->onCmdPopupMenu(NULL, 0, &event);
        assert(menu.seen);
    }
    {
        // Archives open in place with libarchive; nothing is mounted next to them
        const FXString zipDir = fixture + "/zip";
        assert(mkdir(zipDir.text(), 0755) == 0);
        FXString buildZip = "python3 -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1], \"w\").writestr(\"sub/inside.txt\", \"inside\\n\")' " +
                            xf_quote(zipDir + "/sample.zip");
        assert(system(buildZip.text()) == 0);
        files->setDirectory(zipDir + "/sample.zip/sub");
        int index = -1;
        for (int tries = 0; tries < 300 && index < 0; ++tries)
        {
            for (int i = 0; i < files->getNumItems(); ++i)
                if (files->getItemFilename(i) == "inside.txt") index = i;
            if (index < 0) { app.runOneEvent(false); usleep(10000); }
        }
        assert(index >= 0 && files->getItemFileSize(index) == 7);
        assert(!xf_existfile(zipDir + "/sample_archive") && !xf_existfile(zipDir + "/sub"));
        files->setDirectory(data);
        puts("PASS: ZIP/ISO rows offer Open in New Tab, and a ZIP lists its contents in place without a mount");
    }
    explorer->onCmdFileSearch(NULL, 0, NULL);
    FileSearch* savedSearch = explorer->getFileSearchWindow();
    assert(savedSearch);
    FileList* searchFiles = savedSearch->getResults();
    assert(searchFiles);
    searchFiles->setColumnLayout({FileList::ID_COL_NAME, FileList::ID_COL_DIRNAME, FileList::ID_COL_SIZE});
    searchFiles->moveColumn(2, 1);
    searchFiles->setHeaderSize(searchFiles->getHeaderIndex(FileList::ID_COL_SIZE), 287);
    FilePanel* savedPanels[] = {explorer->getLeftPanel(), explorer->getRightPanel()};
    const char* savedSections[] = {"LEFT TABS", "RIGHT TABS"};
    for (FXint pane = 0; pane < 2; ++pane)
    {
        FileList* paneFiles = savedPanels[pane]->getList();
        paneFiles->setColumnLayout({FileList::ID_COL_NAME, FileList::ID_COL_SIZE, FileList::ID_COL_TYPE});
        paneFiles->onToggleColumn(NULL, FXSEL(SEL_COMMAND, FileList::ID_COLUMN_TOGGLE + 1), NULL);
        paneFiles->onToggleColumn(NULL, FXSEL(SEL_COMMAND, FileList::ID_COLUMN_TOGGLE + 3), NULL);
        paneFiles->moveColumn(2, 1);
        paneFiles->setHeaderSize(1, 193 + pane);
        TabButtons* savedTabs = savedPanels[pane]->getTabButtons();
        savedTabs->saveTabs(savedSections[pane]);
        app.reg().writeUnsignedEntry(savedSections[pane], "test_count", savedTabs->getNumActiveTabs());
    }
    assert(FXStat::isDirectory(xdgconfighome) || mkdir(xdgconfighome.text(), 0700) == 0);
    app.reg().writeUnsignedEntry("OPTIONS", "restore_tabs", true);
    assert(app.reg().write());
    assert(app.reg().unparseFile(fixture + "/session-expected.rc"));
    explorer->saveConfig();
    FXSettings savedSession;
    assert(savedSession.parseFile(xdgconfighome + "/swordfish/" + app.getAppName() + "rc", true));
    FXString searchSizeKey = "widthdefault_" + FXStringVal(FileList::ID_COL_SIZE);
    assert(savedSession.readUnsignedEntry("FILE SEARCH", searchSizeKey.text(), 0) == 287);
    assert(savedSession.readUnsignedEntry("OPTIONS", "panel_view", 99) == 3);
    pid_t restoreChild = fork();
    assert(restoreChild >= 0);
    if (!restoreChild)
    {
        setenv("SWORDFISH_TEST_RESTORE_SESSION", "1", 1);
        execl("/proc/self/exe", "swordfish-session-test", prefix.text(), fixture.text(), (char*)NULL);
        _exit(127);
    }
    int restoreStatus;
    assert(waitpid(restoreChild, &restoreStatus, 0) == restoreChild);
    assert(WIFEXITED(restoreStatus) && WEXITSTATUS(restoreStatus) == 0);
    puts("PASS: full shutdown save and fresh-process startup restore both panes, tabs, active tabs and changed columns; search columns save independently");
    std::fflush(stdout);
    // Match the existing widget suite: application-global teardown is not under test.
    std::_Exit(0);
}
