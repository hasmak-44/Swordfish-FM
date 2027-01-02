// Focused regressions for the WP-10 lifetime and crash fixes, one case per issue.
//
// H-37: the drag-hover expansion is armed while a folder row is under the pointer
// (DirList::onDNDMotion) and the 500 ms timer reschedules itself after each expansion.
// Rows can disappear before it fires (a refresh, a collapsed branch, a navigate away),
// and the callback dereferenced the row it found without a null check, so a still
// pending expansion crashed instead of cancelling.
//
// M-051: DirPanel::~DirPanel deleted the status bar and then the status label that the bar
// owns, so an explicit panel teardown freed the label twice.
//
// M-053: the folder panel's context menus allocated their menu panes with new and never freed
// them, so every reopened Tree, Places, Mounts, Bookmarks or sidebar menu retained its panes.
//
// M-190: the sidebar's scaled-icon cache was keyed by the row's source icon pointers and was only
// emptied when the icon size changed, so replacing those rows left scaled copies of icons that no
// longer exist.
//
// H-41: Expand Tree walked every child of the clicked row with no visited set and no depth limit, so
// a directory whose symlinks point back into it grew the tree without end.
#include "config.h"
#include "i18n.h"
#include <fx.h>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#include "xfeutils.h"
#include "icons.h"
#include "XFileExplorer.h"
#include "DirPanel.h"
#include "Places.h"
#include "DirList.h"
#include "xfedefs.h"
#include "ComboBox.h"
#include <fcntl.h>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

extern FXString execpath, homedir, xdgdatahome, xdgconfighome;
extern FXMainWindow* mainWindow;
extern FXint scaleint;                  // the interface scale the menu painters divide by (main.cpp)

// Runs the GUI event loop for a bounded time so the window is mapped and laid out.
static void pump(FXApp& app, int milliseconds)
{
    using Clock = std::chrono::steady_clock;
    const auto until = Clock::now() + std::chrono::milliseconds(milliseconds);
    while (Clock::now() < until)
    {
        app.runOneEvent(false);
        usleep(1000);
    }
}

// Leaves the real pointer inside the first visible folder-tree row that is a directory,
// so the callback's own getCursorPosition/getItemAt pair finds it exactly as it does
// during a drag hover over that row. Returns the row the pointer is on.
static FXTreeItem* movePointerToFolderRow(DirList* tree)
{
    const FXint width = tree->getWidth();
    const FXint height = tree->getHeight();

    for (FXint y = 1; y < height; ++y)
    {
        for (FXint x = 4; x < width; x += 4)
        {
            FXTreeItem* row = tree->getItemAt(x, y);
            if (row == NULL || !tree->isItemDirectory((DirItem*)row))
            {
                continue;
            }
            FXint sx = 0, sy = 0;
            tree->translateCoordinatesTo(sx, sy, tree->getRoot(), x, y);
            tree->setCursorPosition(sx, sy);
            if (tree->getItemAt(x, y) != row)
            {
                continue;
            }
            return row;
        }
    }
    return NULL;
}

// H-37: a pending drag-hover expansion must cancel, and leave no timer, once its row
// is no longer under the pointer.
static void checkHoverExpansionWithoutRow(XFileExplorer* window)
{
    DirList* tree = window->getDirPanel()->getList();
    assert(tree != NULL);
    assert(tree->getFirstItem() != NULL);

    // A folder row under the pointer: the hover expansion expands it and re-arms the
    // timer. The product arms the same target and selector from DirList::onDNDMotion
    // while a folder row is under the drop position.
    assert(movePointerToFolderRow(tree) != NULL);
    assert(tree->onExpandTimer(NULL, 0, NULL) == 1);
    assert(tree->getApp()->hasTimeout(tree, DirList::ID_EXPAND_TIMER));

    // The hovered row is expanded now. Re-probe it: the handler's own scan can rebuild
    // the rows, so the row address from before the call is not a safe reference.
    FXint hx = 0;
    FXint hy = 0;
    FXuint buttons = 0;
    assert(tree->getCursorPosition(hx, hy, buttons) == 1);
    FXTreeItem* hovered = tree->getItemAt(hx, hy);
    assert(hovered != NULL);
    assert(tree->isItemExpanded(hovered));
    puts("PASS: the hover expansion expands the row under the pointer and stays pending");

    // Leaving the drop clears the pending expansion, as DirList::onDNDLeave does.
    tree->getApp()->removeTimeout(tree, DirList::ID_EXPAND_TIMER);
    assert(!tree->getApp()->hasTimeout(tree, DirList::ID_EXPAND_TIMER));

    // The row is gone when the pending expansion expires: the callback must cancel, leave
    // no timer behind and not read the absent row (H-37). The product arms this timer with
    // EXPAND_INTERVAL (500 ms); a shorter delay only shortens the test.
    tree->clearItems();
    assert(tree->getFirstItem() == NULL);
    tree->getApp()->addTimeout(tree, DirList::ID_EXPAND_TIMER, 10);
    assert(tree->getApp()->hasTimeout(tree, DirList::ID_EXPAND_TIMER));
    for (int waited = 0; waited < 20 && tree->getApp()->hasTimeout(tree, DirList::ID_EXPAND_TIMER); ++waited)
    {
        usleep(10000);
        tree->getApp()->handleTimeouts();
    }
    assert(!tree->getApp()->hasTimeout(tree, DirList::ID_EXPAND_TIMER));
    puts("PASS: a pending hover expansion cancels when its row has gone (H-37)");
}

// Finds the panel's status label (it updates the panel's own ID_TITLE).
static FXLabel* findStatusLabel(FXWindow* parent, FXObject* panel)
{
    if (FXLabel* label = dynamic_cast<FXLabel*>(parent))
    {
        if (label->getTarget() == panel && FXSELID(label->getSelector()) == DirPanel::ID_TITLE)
        {
            return label;
        }
    }
    for (FXWindow* child = parent->getFirst(); child != NULL; child = child->getNext())
    {
        if (FXLabel* found = findStatusLabel(child, panel))
        {
            return found;
        }
    }
    return NULL;
}

// M-051: explicit destruction of an initialized panel must free the status label once.
// The label is a FOX child of the status bar, so the bar's destruction already frees it.
static void checkPanelTeardown(XFileExplorer* window)
{
    DirPanel* panel = window->getDirPanel();
    assert(panel != NULL);

    FXLabel* label = findStatusLabel(panel, panel);
    assert(label != NULL);
    FXWindow* bar = label->getParent();
    assert(bar != NULL);
    assert(bar != panel);
    assert(bar->getParent() != NULL);
    puts("PASS: the status label belongs to the status bar inside the folder panel (M-051)");

    // Explicit teardown of the initialized panel. On the frozen tree the panel deletes the
    // bar and then the label the bar owned, which frees the label twice.
    delete panel;
    puts("PASS: explicit panel destruction frees the status label once (M-051)");
}

// Counts every window in the tree below the given one.
static int countWindows(FXWindow* window)
{
    int count = 1;
    for (FXWindow* child = window->getFirst(); child != NULL; child = child->getNext())
    {
        count += countWindows(child);
    }
    return count;
}

// Unposts the popup a context menu is showing, as clicking outside it does.
class PopupDismisser : public FXObject
{
    FXApp* app;
    int dismissals = 0;

public:
    explicit PopupDismisser(FXApp* application) : app(application)
    {
    }

    int count() const
    {
        return dismissals;
    }

    long handle(FXObject*, FXSelector, void*) override
    {
        FXPopup* popup = dynamic_cast<FXPopup*>(app->getModalWindow());
        if (popup == NULL)
        {
            app->addTimeout(this, 0, 20);
            return 1;
        }
        popup->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_UNPOST), NULL);
        if (app->getModalWindow() != NULL)
        {
            app->stopModal();
        }
        ++dismissals;
        return 1;
    }
};

// M-053: a repeated context menu must not accumulate menu panes. The menu and its cascaded
// panes are FOX children of the root window, so the window count of the application is a
// direct measure of what a popup left behind. This runs before the hover case, which removes
// the tree rows.
static void checkContextMenuPanes(XFileExplorer* window, FXApp& app)
{
    DirPanel* panel = window->getDirPanel();
    assert(panel != NULL);

    const int before = countWindows(app.getRootWindow());

    for (int round = 0; round < 3; ++round)
    {
        assert(movePointerToFolderRow(panel->getList()) != NULL);
        PopupDismisser dismisser(&app);
        app.addTimeout(&dismisser, 0, 30);
        FXEvent event = {};
        panel->onCmdPopupMenuDirList(NULL, FXSEL(SEL_RIGHTBUTTONRELEASE, DirPanel::ID_FILELIST), &event);
        assert(dismisser.count() == 1);
    }

    const int after = countWindows(app.getRootWindow());
    if (after != before)
    {
        fprintf(stderr, "window count grew from %d to %d over three directory-list menus\n", before, after);
    }
    assert(after == before);
    puts("PASS: repeating a context menu does not accumulate menu panes (M-053)");
}

// Finds the sidebar (the Places hierarchy tree) below the given widget.
static SidebarTree* findSidebarTree(FXWindow* parent)
{
    if (SidebarTree* tree = dynamic_cast<SidebarTree*>(parent))
    {
        return tree;
    }
    for (FXWindow* child = parent->getFirst(); child != NULL; child = child->getNext())
    {
        if (SidebarTree* found = findSidebarTree(child))
        {
            return found;
        }
    }
    return NULL;
}

// Asks every sidebar row for its geometry, the production layout path that fills the shared
// scaled-icon cache, including the children of a folded group.
static void measureSidebarRows(FXTreeItem* item, SidebarTree* sidebar)
{
    for (; item != NULL; item = item->getNext())
    {
        item->getWidth(sidebar);
        item->getHeight(sidebar);
        if (FXTreeItem* child = item->getFirst())
        {
            measureSidebarRows(child, sidebar);
        }
    }
}

// M-190: the sidebar's scaled icons are cached by the source icons its rows hold. A rebuild
// replaces those rows, and with them the custom icon a bookmark owns, so the cache must not keep
// the scaled copies of icons that are gone: when the allocator reuses such an address the sidebar
// draws another row's icon, and the retained pixmaps live for the whole session.
static void checkSidebarIconCache(XFileExplorer* window, FXApp& app)
{
    DirPanel* panel = window->getDirPanel();
    assert(panel != NULL);

    // The tree panel mode hides the Places view the sidebar lives in, so its rows are not drawn
    // here; asking each row for its geometry is the production layout path
    // (SidebarItem::getWidth/getHeight) that fills the shared scaled-icon cache. The cache is only
    // used above the 16 px threshold, which is the registry default.
    SidebarTree* sidebar = findSidebarTree(panel);
    assert(sidebar != NULL);
    app.reg().writeIntEntry("SETTINGS", "treepaniconsize", 24);
    panel->setIconSize(24);
    measureSidebarRows(sidebar->getFirstItem(), sidebar);
    const FXint populated = SidebarTree::scaledIconCacheSize();
    fprintf(stderr, "sidebar scaled-icon cache: %d entries\n", populated);
    if (populated <= 0)
    {
        puts("SKIP: the sidebar rows did not use the shared scaled-icon cache (M-190)");
        return;
    }

    // The panel refreshes the sidebar every 250 ms in normal use; a new bookmark gives that
    // rebuild a changed row set.
    BookmarksList* bookmarks = panel->getBookmarksList();
    assert(bookmarks != NULL);
    FXString name = "wp10-m190";
    FXString path = FXSystem::getHomeDirectory();
    FXString icon;
    bookmarks->appendItem(name, path, icon);
    panel->onSidebarRefresh(NULL, 0, NULL);
    assert(SidebarTree::scaledIconCacheSize() == 0);
    puts("PASS: a sidebar rebuild drops the scaled icons of the rows it replaced (M-190)");
}

// Finds the tree row that shows the given directory, or NULL when it is not listed.
static DirItem* findTreeRow(DirList* tree, const FXString& directory)
{
    for (FXTreeItem* item = tree->getFirstItem(); item != NULL; item = item->getBelow())
    {
        DirItem* candidate = (DirItem*)item;
        if (tree->isItemDirectory(candidate) && tree->getItemPathname(candidate) == directory)
        {
            return candidate;
        }
    }
    return NULL;
}

// H-41: Expand Tree on a directory whose subtree loops back through symlinks must terminate. An
// alarm handler ends the suite with a distinctive status if the walk is still running, and an
// address-space limit stops the walk from exhausting the machine first, so an unbounded walk fails
// this case instead of hanging it.
static void expandTreeAlarmHandler(int)
{
    static const char message[] = "Expand Tree did not return on a symlink cycle (H-41)\n";
    const ssize_t ignored = write(STDERR_FILENO, message, sizeof(message) - 1);
    (void)ignored;
    _exit(99);
}

// Runs Expand Tree on the given row under a deadline and an address-space limit and reports how
// long the walk took.
static void runExpandTree(DirPanel* panel, DirItem* row, DirList* tree)
{
    struct sigaction action = {};
    action.sa_handler = expandTreeAlarmHandler;
    sigemptyset(&action.sa_mask);
    assert(sigaction(SIGALRM, &action, NULL) == 0);

    struct rlimit previous;
    assert(getrlimit(RLIMIT_AS, &previous) == 0);
    struct rlimit limit = previous;
    limit.rlim_cur = 512 * 1024 * 1024;
    if (previous.rlim_max != RLIM_INFINITY && limit.rlim_cur > previous.rlim_max)
    {
        limit.rlim_cur = previous.rlim_max;
    }
    assert(setrlimit(RLIMIT_AS, &limit) == 0);

    tree->setCurrentItem(row, true);
    alarm(20);
    const FXlong started = FXThread::time();
    panel->onExpandTree(NULL, 0, NULL);
    alarm(0);
    assert(setrlimit(RLIMIT_AS, &previous) == 0);
    const FXlong elapsed = (FXThread::time() - started) / 1000000;
    fprintf(stderr, "Expand Tree on %s returned in %lld ms\n", tree->getItemPathname(row).text(),
            (long long)elapsed);
}

static void checkExpandTreeCycle(XFileExplorer* window, FXApp& app, const FXString& fixture)
{
    DirPanel* panel = window->getDirPanel();
    assert(panel != NULL);
    DirList* tree = panel->getList();
    assert(tree != NULL);

    // Work inside the suite's own fixture directory, which the runner creates and removes
    panel->setDirectory(fixture, true);
    pump(app, 200);
    app.forceRefresh();

    // The row the panel selected shows the fixture directory; the fixtures live inside it.
    DirItem* row = (DirItem*)tree->getCurrentItem();
    assert(row != NULL);
    assert(tree->isItemDirectory(row));
    const FXString basedir = tree->getItemPathname(row);
    assert(basedir == fixture);

    // Two links that point back at their own directory: every expansion of one lists the same
    // directory again, so the walk used to double its work at each level for ever. The plain subtree
    // next to it proves the same walk still expands a normal hierarchy.
    const FXString loopdir = basedir + "/h41loop";
    const FXString normaldir = basedir + "/h41normal";
    assert(mkdir(loopdir.text(), 0700) == 0);
    assert(mkdir((loopdir + "/inside").text(), 0700) == 0);
    assert(symlink(".", (loopdir + "/a").text()) == 0);
    assert(symlink(".", (loopdir + "/b").text()) == 0);
    assert(mkdir(normaldir.text(), 0700) == 0);
    assert(mkdir((normaldir + "/one").text(), 0700) == 0);
    assert(mkdir((normaldir + "/one/two").text(), 0700) == 0);

    // List the base directory so both fixture rows exist
    assert(tree->expandDirTree(row, true));
    DirItem* looprow = findTreeRow(tree, loopdir);
    assert(looprow != NULL);
    DirItem* normalrow = findTreeRow(tree, normaldir);
    assert(normalrow != NULL);

    // The cycle terminates ...
    runExpandTree(panel, looprow, tree);
    // ... because the walk refused the directory identities it had already expanded, and not because
    // one of its bounds was reached
    assert(panel->lastExpandTreeRefusals() >= 1);
    assert(!panel->lastExpandTreeStopped());
    puts("PASS: Expand Tree returns on a directory whose symlinks loop back to it (H-41)");

    // ... and the same walk still expands a normal subtree to its leaves
    runExpandTree(panel, normalrow, tree);
    DirItem* deep = findTreeRow(tree, normaldir + "/one/two");
    assert(deep != NULL);
    assert(tree->isItemExpanded(deep));
    puts("PASS: Expand Tree still expands a normal subtree to its leaves (H-41)");
}

// H-41 correction: the walk decides from the identity the row carries, not from a fresh stat of the
// row's path. Two directories that are distinct objects on disk, but whose rows carry the same
// identity, are one directory as far as the walk is concerned: the first is expanded and the second is
// refused. A stat-based walk would have expanded both, because their inodes differ on disk.
static void checkExpandTreeRowIdentity(XFileExplorer* window, FXApp& app, const FXString& fixture)
{
    DirPanel* panel = window->getDirPanel();
    assert(panel != NULL);
    DirList* tree = panel->getList();
    assert(tree != NULL);

    const FXString basedir = fixture;
    const FXString first = basedir + "/h41first";
    const FXString second = basedir + "/h41second";
    assert(mkdir(first.text(), 0700) == 0);
    assert(mkdir((first + "/child").text(), 0700) == 0);
    assert(mkdir(second.text(), 0700) == 0);
    assert(mkdir((second + "/child").text(), 0700) == 0);

    // Opening a path expands the rows down to it, which lists both fixture directories in the tree
    panel->setDirectory(first + "/child", true);
    pump(app, 200);
    app.forceRefresh();
    DirItem* firstrow = findTreeRow(tree, first);
    assert(firstrow != NULL);

    panel->setDirectory(second + "/child", true);
    pump(app, 200);
    app.forceRefresh();
    DirItem* secondrow = findTreeRow(tree, second);
    assert(secondrow != NULL);

    // Both rows are listed and carry the identity they were listed with
    assert(firstrow->hasIdentity());
    assert(secondrow->hasIdentity());

    // Give the second row the identity of the first: one of the two must now be refused, whichever the
    // walk reaches first, and the other must be expanded. Opening the paths above expanded both rows, so
    // collapse them first: the walk must then be the only thing that expands a row again.
    secondrow->setIdentity(firstrow->getIdentityDev(), firstrow->getIdentityIno());
    tree->collapseTree(firstrow, true);
    tree->collapseTree(secondrow, true);
    assert(!tree->isItemExpanded(firstrow));
    assert(!tree->isItemExpanded(secondrow));

    DirItem* baserow = findTreeRow(tree, basedir);
    assert(baserow != NULL);
    runExpandTree(panel, baserow, tree);

    const FXbool firstExpanded = tree->isItemExpanded(firstrow) != 0;
    const FXbool secondExpanded = tree->isItemExpanded(secondrow) != 0;
    assert(firstExpanded != secondExpanded);
    assert(panel->lastExpandTreeRefusals() >= 1);
    assert(!panel->lastExpandTreeStopped());
    puts("PASS: Expand Tree refuses the second row that carries a directory identity it already expanded (H-41)");
}

// Bytes in use on the heap, for leak slopes (glibc 2.33 and later provides mallinfo2).
static long heapInUse()
{
#if defined(__GLIBC__) && defined(__GLIBC_PREREQ) && __GLIBC_PREREQ(2, 33)
    struct mallinfo2 info = mallinfo2();
    return (long)info.uordblks;
#else
    return 0;
#endif
}


// H-38: a stored screen resolution outside the range the Preferences spinner offers used to round to a
// zero integer scale, and FXMenuRadio/FXMenuCheck divide by that scale while painting (5 / scaleint), so
// opening a menu such as View terminated the process. The repair makes the derived scale a positive
// integer, and the painters keep the divisor non-zero even if the global scale were changed elsewhere.
static void checkMenuPaintingScale(FXApp& app, XFileExplorer* window)
{
    assert(xf_repairedscreenres(0) == SCALEMIN);
    assert(xf_repairedscreenres(SCALEMIN - 1) == SCALEMIN);
    assert(xf_repairedscreenres(100) == 100);
    assert(xf_repairedscreenres(SCALEMAX + 500) == SCALEMAX);
    assert(xf_integerscale(0) == 1);
    assert(xf_integerscale(SCALEMIN) == 1);
    assert(xf_integerscale(SCALEMAX) == SCALEMAX / 100);
    puts("PASS: an out-of-range stored screen resolution is repaired to the supported range (H-38)");

    FXMenuPane menu(window);
    FXMenuRadio radio(&menu, "24 px");
    FXMenuCheck check(&menu, "Show hidden files");
    menu.create();
    menu.layout();
    radio.create();
    check.create();
    radio.recalc();
    check.recalc();

    const FXint saved = scaleint;
    scaleint = 0;                       // the scale a stored resolution below 50 used to produce
    FXEvent event = {};
    event.rect = FXRectangle(0, 0, radio.getWidth(), radio.getHeight());
    radio.onPaint(NULL, FXSEL(SEL_PAINT, 0), &event);
    event.rect = FXRectangle(0, 0, check.getWidth(), check.getHeight());
    check.onPaint(NULL, FXSEL(SEL_PAINT, 0), &event);
    scaleint = saved;
    app.forceRefresh();

    puts("PASS: painting a radio and a check menu item with a zero global scale stays alive (H-38)");
}


// Unposts every popup the application is showing, as clicking outside it does, and returns how many.
static int dismissShownPopups(FXApp& app)
{
    int dismissed = 0;
    for (FXWindow* child = app.getRootWindow()->getFirst(); child != NULL; child = child->getNext())
    {
        FXPopup* popup = dynamic_cast<FXPopup*>(child);
        if (popup != NULL && popup->shown())
        {
            popup->popdown();
            ++dismissed;
        }
    }
    return dismissed;
}


// H-39: every right-click on a combo box built a new context menu and overwrote the pointer, so each one
// kept its menu and X windows for the rest of the session, and an application-wide refresh later walked a
// menu item whose target had been freed with its owning dialog. The menu is built once, reused, and freed
// with the combo box. Menu panes are children of the root window, so its window count measures them.
static void checkComboMenuLifetime(FXApp& app, XFileExplorer* window)
{
    const int before = countWindows(app.getRootWindow());

    FXDialogBox* dialog = new FXDialogBox(window, "Combo lifetime", DECOR_TITLE | DECOR_CLOSE);
    ComboBox* combo = new ComboBox(dialog, 10, false, false, dialog, 0, COMBOBOX_STATIC | LAYOUT_FILL_X);
    dialog->create();
    const int withDialog = countWindows(app.getRootWindow());
    assert(withDialog > before);

    assert(combo->onCmdPopupMenu(NULL, FXSEL(SEL_COMMAND, 0), NULL) == 1);
    pump(app, 60);
    assert(dismissShownPopups(app) == 1);
    const int withMenu = countWindows(app.getRootWindow());
    assert(withMenu > withDialog);

    for (int round = 0; round < 3; ++round)
    {
        assert(combo->onCmdPopupMenu(NULL, FXSEL(SEL_COMMAND, 0), NULL) == 1);
        pump(app, 60);
        assert(dismissShownPopups(app) == 1);
    }
    const int afterRepeats = countWindows(app.getRootWindow());
    if (afterRepeats != withMenu)
    {
        fprintf(stderr, "root window count grew from %d to %d over three combo menus\n", withMenu, afterRepeats);
    }
    assert(afterRepeats == withMenu);

    delete dialog;
    const int afterDelete = countWindows(app.getRootWindow());
    if (afterDelete != before)
    {
        fprintf(stderr, "deleting the combo box left %d windows behind\n", afterDelete - before);
    }
    assert(afterDelete == before);

    app.forceRefresh();     // the crash path: a whole-application refresh after the owning dialog is gone
    puts("PASS: a combo box reuses one context menu, leaves nothing behind, and survives a forced refresh (H-39)");
}


// H-46: in the Thumbnails view, files without a preview were removed from items[] only, so every
// directory change left their items, their scaled icons and their X pixmaps behind. The chain is private,
// so the case measures the heap over repeated directory changes in folders full of files that cannot be
// previewed, and it first proves that the view really hides them.
static void checkThumbnailHiddenItemsFreed(FXApp& app, XFileExplorer* window, const FXString& root)
{
    const FXString first = root + PATHSEPSTRING "thumbs-a";
    const FXString second = root + PATHSEPSTRING "thumbs-b";
    const int files = 400;

    for (const FXString& dir : {first, second})
    {
        if (!xf_isdirectory(dir))
        {
            assert(mkdir(dir.text(), 0755) == 0);
        }
        for (int i = 0; i < files; ++i)
        {
            FXString path;
            path.format("%s/entry-%04d.bin", dir.text(), i);
            int descriptor = open(path.text(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
            assert(descriptor >= 0);
            assert(write(descriptor, "not a previewable file\n", 23) == 23);
            close(descriptor);
        }
    }

    FileList* list = window->getLeftPanel()->getList();
    assert(list != NULL);
    list->setViewMode(FileList::VIEW_THUMBNAILS);
    for (int round = 0; round < 4; ++round)
    {
        list->setDirectory(round % 2 ? second : first);
        pump(app, 60);
    }
    assert(list->getNumItems() > 0);
    const int hidden = list->getThumbnailHiddenCount();
    if (hidden == 0)
    {
        fprintf(stderr, "the Thumbnails view hid nothing, so this case cannot measure the leak\n");
    }
    assert(hidden > 0);
    puts("PASS: the Thumbnails view hides files that have no preview (H-46 precondition)");

#if defined(__GLIBC__) && defined(__GLIBC_PREREQ) && __GLIBC_PREREQ(2, 33)
    for (int round = 0; round < 4; ++round)         // warm-up, not measured
    {
        list->setDirectory(round % 2 ? first : second);
        pump(app, 30);
    }
    const long warmed = heapInUse();
    const int navigations = 20;
    for (int round = 0; round < navigations; ++round)
    {
        list->setDirectory(round % 2 ? second : first);
        pump(app, 30);
    }
    const long after = heapInUse();
    const long perNavigation = (after - warmed) / navigations;
    if (perNavigation > 8192)
    {
        fprintf(stderr, "%ld bytes are kept per directory change with %d hidden files\n", perNavigation, hidden);
    }
    assert(perNavigation < 8192);
    puts("PASS: leaving a Thumbnails folder frees the items it hid (H-46)");
#else
    puts("SKIP: malloc statistics are unavailable, so the Thumbnails leak could not be measured");
#endif
}


// T-01/T-02: the Thumbnails view is sized from its own setting (96/128/192/256), independently of the icon
// size, and the zoom scales that baseline while keeping its factor (owner's specification).
static void checkThumbnailBaseline(FXApp& app, XFileExplorer* window, const FXString& root)
{
    FileList* list = window->getLeftPanel()->getList();
    assert(list != NULL);
    list->setDirectory(root);
    pump(app, 60);
    list->setViewMode(FileList::VIEW_THUMBNAILS);
    pump(app, 60);

    assert(FileList::offeredThumbnailCount() == 4);
    assert(FileList::offeredThumbnailSize(0) == 96 && FileList::offeredThumbnailSize(1) == 128);
    assert(FileList::offeredThumbnailSize(2) == 192 && FileList::offeredThumbnailSize(3) == 256);

    // The zoom step starts at the reset position, so the chosen size is exactly what the view uses
    app.reg().writeIntEntry("SETTINGS", "file_zoom_level", 0);
    list->setThumbnailSize(128);
    pump(app, 60);
    assert(list->thumbnailSize() == 128 && list->getViewIconSize() == 128);

    // The base icon size no longer changes the Thumbnails view: that was the reported regression
    app.reg().writeIntEntry("SETTINGS", "filepaneliconsize", 16);
    app.reg().writeIntEntry("SETTINGS", "filepaneldetailiconsize", 16);
    FileList::refreshIconSizes(&app);
    pump(app, 60);
    assert(list->getViewIconSize() == 128);

    // The zoom scales the baseline, and a new baseline keeps the factor that is in use
    app.reg().writeIntEntry("SETTINGS", "file_zoom_level", 4);
    FileList::refreshIconSizes(&app);
    pump(app, 60);
    const FXint zoomed = list->getViewIconSize();
    assert(zoomed > 128);
    list->setThumbnailSize(256);
    pump(app, 60);
    assert(list->thumbnailSize() == 256 && list->getViewIconSize() > zoomed);

    // Back to the reset position for the cases that follow
    app.reg().writeIntEntry("SETTINGS", "file_zoom_level", 0);
    app.reg().writeIntEntry("SETTINGS", "filepaneliconsize", 24);
    app.reg().writeIntEntry("SETTINGS", "filepaneldetailiconsize", 24);
    list->setThumbnailSize(128);
    list->setViewMode(FileList::VIEW_ICONS);
    FileList::refreshIconSizes(&app);
    pump(app, 60);
    puts("PASS: the Thumbnails view follows its own size setting, and the zoom scales that baseline (T-01, T-02)");
}

static void checkSizeMenus(XFileExplorer* window, FXApp& app)
{
    FilePanel* panel = window->getLeftPanel();
    assert(panel != NULL);
    FileList* list = panel->getList();
    assert(list != NULL);

    // The file-pane context menu now carries a Thumbnail Size cascade, and opening the menu
    // must still work: the cascade's pane is owned by the menu that holds it (T-04, M-053).
    // The window count is measured, not asserted, because the menu already grows it
    // independently of this cascade - 1315 -> 1330 over three opens with the cascade removed
    // as well - which is recorded as a separate finding for the owner's decision.
    const int before = countWindows(app.getRootWindow());
    for (int round = 0; round < 3; ++round)
    {
        PopupDismisser dismisser(&app);
        app.addTimeout(&dismisser, 0, 30);
        FXEvent event = {};
        panel->onCmdPopupMenu(NULL, FXSEL(SEL_RIGHTBUTTONRELEASE, FilePanel::ID_FILELIST), &event);
        assert(dismisser.count() == 1);
    }
    const int after = countWindows(app.getRootWindow());
    printf("note: the file-pane menu grew the window count from %d to %d over three opens, "
           "with and without the new cascade (pre-existing, recorded separately)\n", before, after);

    // Each offered size has its own selector and the selector picks the size it names. Before
    // T-04 the ids were named for the old 64/96/128/160 presets, so the id called `_96`
    // selected 128 and the View and context menus would have chosen the wrong size: this loop
    // is the fail-before for that rename.
    app.reg().writeIntEntry("SETTINGS", "file_zoom_level", 0);
    const FXSelector ids[] = { FileList::ID_THUMB_SIZE_96, FileList::ID_THUMB_SIZE_128,
                               FileList::ID_THUMB_SIZE_192, FileList::ID_THUMB_SIZE_256 };
    const FXint sizes[] = { 96, 128, 192, 256 };
    for (int i = 0; i < 4; ++i)
    {
        list->handle(NULL, FXSEL(SEL_COMMAND, ids[i]), NULL);
        pump(app, 40);
        if (list->thumbnailSize() != sizes[i])
        {
            fprintf(stderr, "selector %d selected %d, expected %d\n", i, list->thumbnailSize(), sizes[i]);
        }
        assert(list->thumbnailSize() == sizes[i]);
    }

    // The baseline is one global value, which is why the menu entry carries no per-pane
    // state: a change made from one pane is what the other pane uses (T-04).
    FileList* right = window->getRightPanel()->getList();
    assert(right != NULL);
    list->handle(NULL, FXSEL(SEL_COMMAND, FileList::ID_THUMB_SIZE_192), NULL);
    pump(app, 40);
    assert(right->thumbnailSize() == 192);

    // Back to the agreed default for the cases that follow
    list->setThumbnailSize(128);
    pump(app, 40);
    puts("PASS: the size menus select the size they name, and the thumbnail baseline is global (T-04)");
}


// T-03: the preview overlay must be able to host the 512 px image ceiling and follow the
// sidebar height, instead of the fixed 190 px cap that left the preview near 150 px.
static SidebarFrame* findPreviewFrame(FXWindow* parent)
{
    if (SidebarFrame* frame = dynamic_cast<SidebarFrame*>(parent))
    {
        if (frame->overlay && frame->tree) return frame;
    }
    for (FXWindow* child = parent->getFirst(); child != NULL; child = child->getNext())
    {
        if (SidebarFrame* found = findPreviewFrame(child)) return found;
    }
    return NULL;
}

static void checkPreviewOverlayHeight(XFileExplorer* window, FXApp& app)
{
    DirPanel* panel = window->getDirPanel();
    assert(panel != NULL);
    SidebarFrame* frame = findPreviewFrame(panel);
    assert(frame != NULL && frame->overlay != NULL && frame->tree != NULL);

    // The overlay is hidden until a preview is shown; SidebarFrame::layout only sizes a shown one
    frame->overlay->show();

    frame->resize(600, 900);
    frame->layout();
    const FXint tall = frame->overlay->getHeight();
    fprintf(stderr, "preview overlay in a 900 px sidebar: %d px\n", tall);
    // The image label needs 512 px plus its 8 px padding, so the overlay must host at least
    // that (the old 190 px cap could never reach it)
    assert(tall >= 520);
    // ... and must leave the tree a usable minimum height
    assert(tall <= 900 - 120);

    // Repeat-state (R12): a short sidebar shrinks it, a tall one grows it again
    frame->resize(600, 300);
    frame->layout();
    const FXint shortSide = frame->overlay->getHeight();
    assert(shortSide < tall && shortSide >= 60);

    frame->resize(600, 900);
    frame->layout();
    assert(frame->overlay->getHeight() == tall);

    puts("PASS: the preview overlay follows the sidebar and can host the 512 px image ceiling (T-03)");
}


int main(int argc, char** argv)
{
    std::setvbuf(stdout, NULL, _IOLBF, 0);
    assert(argc == 4);
    const FXString fixture = argv[1];
    const FXString executable = FXPath::absolute(argv[2]);
    const FXString icons = argv[3];

    FXApp app("SwordfishLifetimeTest", "SwordfishLifetimeTest");
    int appArgc = 1;
    char* appArgv[] = {argv[0], NULL};
    app.init(appArgc, appArgv);
    homedir = FXSystem::getHomeDirectory();
    xdgconfighome = homedir + "/config";
    xdgdatahome = homedir + "/data";
    execpath = executable;
    app.reg().writeStringEntry("SETTINGS", "iconpath", icons.text());
    // The folder tree has to be the visible side panel: dirpanel_mode 2 shows the tree
    // instead of the Places tab, where the hover expansion lives.
    app.reg().writeUnsignedEntry("OPTIONS", "dirpanel_mode", 2);
    FXuint status = 0;
    assert(loadAppIcons(&app, &status));

    vector_FXString paths;
    paths.push_back(fixture);
    XFileExplorer* window = new XFileExplorer(&app, paths, -1);
    mainWindow = window;
    app.create();
    window->show();
    pump(app, 300);
    app.forceRefresh();

    // The sidebar and context-menu cases need the tree rows, which the hover case removes, so they
    // run first.
    checkSidebarIconCache(window, app);
    checkContextMenuPanes(window, app);
    checkExpandTreeCycle(window, app, fixture);
    checkExpandTreeRowIdentity(window, app, fixture);
    checkHoverExpansionWithoutRow(window);

    checkMenuPaintingScale(app, window);
    checkComboMenuLifetime(app, window);
    checkThumbnailHiddenItemsFreed(app, window, fixture);
    checkThumbnailBaseline(app, window, fixture);
    checkSizeMenus(window, app);
    checkPreviewOverlayHeight(window, app);

    // Destructive last for this window: it tears the folder panel down.
    mainWindow = window;
    checkPanelTeardown(window);

    puts("OK");
    std::fflush(stdout);
    std::_Exit(0);
}
