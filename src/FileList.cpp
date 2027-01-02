// File list. Taken from the FOX library and heavily modified.
// The compare(), compare_nolocale() and compare_locale() functions are adapted from a patch
// submitted by Vladimir Támara Patiño


#include "config.h"
#include <glib.h>
#include "i18n.h"

#include "AppLogger.h"
#include "Preview.h"
#include "RemoteDirectory.h"
#include "ArchiveDirectory.h"

#if defined(linux)
#include <sys/statfs.h>
#endif

#include <fx.h>
#include <fxkeys.h>
#include <FXPNGIcon.h>
#include <FXJPGIcon.h>
#include <FXTIFIcon.h>
#if defined(linux)
#include <mntent.h>
#include <vector>
#include <map>
#include <set>
#include <utility>
#endif

#include "xfedefs.h"
#include "icons.h"
#include "xfeutils.h"
#include "File.h"
#include "Transfer.h"
#include "FileDict.h"
#include "IconList.h"
#include "MessageBox.h"
#include "InputDialog.h"
#include "StringList.h"
#include "FileList.h"
#include "FilePanel.h"
#include "XFileExplorer.h"
#include <algorithm>
#include <cmath>
#include <vector>

extern FXMainWindow* mainWindow;


// Background folder size computation, shared between a file list and its worker thread
struct FolderSizeWorker
{
    GAsyncQueue* jobs = NULL;
    GAsyncQueue* results = NULL;
    gint serial = 0;                                    // Jobs and results of other serials are stale
    gint refs = 2;                                      // Owner + thread
};

namespace
{
FXuint folderSizeMode = 3;                              // 0 none, 1 item count, 2 size, 3 size + count
FXbool folderSizeModeRead = false;
gint folderScansActive = 0;                             // Scans currently holding a folder open
gint folderScanGeneration = 0;                          // Bumped to abort every scan, e.g. before unmount

struct FolderSizeJob
{
    char* path;
    gint serial;
};

struct FolderSizeResult
{
    char* path;
    gint serial;
    guint64 size;
    guint dirs;
    guint files;
    gboolean sized;
    gboolean ok;
};

void releaseFolderSizeWorker(FolderSizeWorker* w)
{
    if (!g_atomic_int_dec_and_test(&w->refs))
    {
        return;
    }
    gpointer p;
    while ((p = g_async_queue_try_pop(w->jobs)))
    {
        g_free(((FolderSizeJob*)p)->path);
        g_free(p);
    }
    while ((p = g_async_queue_try_pop(w->results)))
    {
        g_free(((FolderSizeResult*)p)->path);
        g_free(p);
    }
    g_async_queue_unref(w->jobs);
    g_async_queue_unref(w->results);
    delete w;
}

// Network file systems only get an item count, a full walk would be too slow
FXbool folderSizeIsNetwork(const char* path)
{
    if (strstr(path, "/gvfs/") || strstr(path, "/.gvfs/"))
    {
        return true;
    }
    struct statfs fs;
    if (statfs(path, &fs) != 0)
    {
        return true;
    }
    switch ((unsigned long)fs.f_type)
    {
    case 0x6969UL:      // NFS
    case 0x517BUL:      // SMB
    case 0xFF534D42UL:  // CIFS
    case 0xFE534D42UL:  // SMB2
    case 0x564C:        // NCP
    case 0x47504653UL:  // GPFS
    case 0x5346414FUL:  // AFS
        return true;
    }
    return false;
}

// Count the direct children, then add up file sizes recursively without leaving the file system
// Returns false if cancelled
bool scanFolderSize(FolderSizeWorker* w, gint serial, const char* path, FolderSizeResult* r)
{
    const gint generation = g_atomic_int_get(&folderScanGeneration);
    auto cancelled = [&]() {
        return g_atomic_int_get(&w->serial) != serial || g_atomic_int_get(&folderScanGeneration) != generation;
    };
    struct stat st;
    if (lstat(path, &st) != 0 || !S_ISDIR(st.st_mode))
    {
        return true;
    }
    const FXbool wantsize = !folderSizeIsNetwork(path);
    if (wantsize)
    {
        r->size = (guint64)st.st_blocks * 512;
    }
    std::set<std::pair<dev_t, ino_t> > hardlinks;
    std::vector<std::string> stack;
    stack.push_back(path);
    FXbool top = true;
    FXuint ticks = 0;
    while (!stack.empty())
    {
        std::string dir = stack.back();
        stack.pop_back();
        if (cancelled())
        {
            return false;
        }
        DIR* dp = opendir(dir.c_str());
        if (!dp)
        {
            if (top)
            {
                return true;
            }
            continue;
        }
        struct dirent* de;
        while ((de = readdir(dp)))
        {
            if ((++ticks & 31) == 0 && cancelled())
            {
                closedir(dp);
                return false;
            }
            const char* n = de->d_name;
            if (n[0] == '.' && (n[1] == 0 || (n[1] == '.' && n[2] == 0)))
            {
                continue;
            }
            FXbool isdir = (de->d_type == DT_DIR);
            struct stat cs;
            FXbool havestat = false;
            if (wantsize || de->d_type == DT_UNKNOWN)
            {
                havestat = fstatat(dirfd(dp), n, &cs, AT_SYMLINK_NOFOLLOW) == 0;
                if (havestat)
                {
                    isdir = S_ISDIR(cs.st_mode);
                }
            }
            if (top)
            {
                if (isdir)
                {
                    r->dirs++;
                }
                else
                {
                    r->files++;
                }
            }
            if (!wantsize || !havestat)
            {
                continue;
            }
            // Size on disk, as allocated blocks; other file systems mounted inside are skipped
            if (cs.st_dev != st.st_dev)
            {
                continue;
            }
            if (isdir)
            {
                stack.push_back(dir + "/" + n);
            }
            else if ((cs.st_nlink > 1) && !hardlinks.insert(std::make_pair(cs.st_dev, cs.st_ino)).second)
            {
                continue;
            }
            r->size += (guint64)cs.st_blocks * 512;
        }
        closedir(dp);
        r->ok = true;
        if (!wantsize)
        {
            break;
        }
        top = false;
    }
    r->sized = wantsize;
    return true;
}

gpointer folderSizeThread(gpointer data)
{
    FolderSizeWorker* w = (FolderSizeWorker*)data;
    for (;;)
    {
        FolderSizeJob* job = (FolderSizeJob*)g_async_queue_pop(w->jobs);
        if (!job->path)
        {
            g_free(job);
            break;
        }
        if (job->serial == g_atomic_int_get(&w->serial))
        {
            FolderSizeResult* r = g_new0(FolderSizeResult, 1);
            r->serial = job->serial;
            g_atomic_int_inc(&folderScansActive);
            const bool finished = scanFolderSize(w, job->serial, job->path, r);
            g_atomic_int_dec_and_test(&folderScansActive);
            if (finished)
            {
                r->path = job->path;
                job->path = NULL;
                g_async_queue_push(w->results, r);
            }
            else
            {
                g_free(r);
            }
        }
        g_free(job->path);
        g_free(job);
    }
    releaseFolderSizeWorker(w);
    return NULL;
}
}


namespace
{
std::vector<FileList*> zoomLists;
struct ZoomLevel
{
    int step;
    double iconSize;
    double detailSize;
};

// Keep the old sizes as anchors so saved zoom settings migrate without a visual change.
constexpr ZoomLevel zoomAnchors[] = {
    {-7, 16, 10}, {-5, 20, 12}, {-3, 24, 14}, {0, 32, 16},
    {4, 48, 20}, {7, 64, 24}, {11, 96, 32}, {14, 128, 40}
};
constexpr int legacyResetIndex = 3;
constexpr int lastZoomAnchor = ARRAYNUMBER(zoomAnchors) - 1;
constexpr int minZoomStep = zoomAnchors[0].step;
constexpr int maxZoomStep = zoomAnchors[lastZoomAnchor].step;
constexpr char zoomLevelKey[] = "file_zoom_level";

ZoomLevel zoomLevel(int step)
{
    const ZoomLevel* upper = zoomAnchors + 1;
    while (step > upper->step) ++upper;
    const ZoomLevel& lower = upper[-1];
    const double fraction = double(step - lower.step) / (upper->step - lower.step);
    return {step, lower.iconSize + fraction * (upper->iconSize - lower.iconSize),
            lower.detailSize + fraction * (upper->detailSize - lower.detailSize)};
}

const ZoomLevel& legacyZoomLevel(FXRegistry& registry)
{
    if (registry.existingEntry("SETTINGS", "file_zoom_step"))
    {
        const int step = FXCLAMP(-legacyResetIndex, registry.readIntEntry("SETTINGS", "file_zoom_step", 0),
                                 lastZoomAnchor - legacyResetIndex);
        return zoomAnchors[step + legacyResetIndex];
    }
    const FXuint thumbnailSize = registry.readUnsignedEntry("SETTINGS", "bigthumb_size", 64);
    int nearest = legacyResetIndex;
    for (int i = legacyResetIndex + 1; i <= lastZoomAnchor; ++i)
    {
        if (std::abs(2 * zoomAnchors[i].iconSize - thumbnailSize) <
            std::abs(2 * zoomAnchors[nearest].iconSize - thumbnailSize))
        {
            nearest = i;
        }
    }
    return zoomAnchors[nearest];
}

// The thumbnail sizes the View menu and Preferences offer (owner's specification). The chosen one is the
// baseline the zoom scales, and it is independent of the icon size and the DPI setting.
const int thumbnailSizes[] = {96, 128, 192, 256};
const int thumbnailSizeCount = ARRAYNUMBER(thumbnailSizes);
const char thumbnailSizeKey[] = "thumbnail_size";

// The size a View menu entry stands for
// The four offered sizes are consecutive ids, so the selector picks the index (T-04)
int thumbnailPresetSize(FXSelector selector)
{
    const int index = FXCLAMP(0, FXSELID(selector) - FileList::ID_THUMB_SIZE_96, thumbnailSizeCount - 1);
    return thumbnailSizes[index];
}

// Quantise a computed size to 8 px so the cell, the request and the cached render always agree
int quantisedThumbnailSize(double size)
{
    const int quantised = ((int)(size + 0.5) + 4) / 8 * 8;
    return FXCLAMP(32, quantised, 512);
}

// The chosen thumbnail baseline, clamped to the sizes that are offered
int thumbnailSizePreference(FXApp* app)
{
    const int stored = app->reg().readIntEntry("SETTINGS", thumbnailSizeKey, thumbnailSizes[1]);
    int best = thumbnailSizes[0];
    for (int index = 0; index < thumbnailSizeCount; ++index)
    {
        if (std::abs(thumbnailSizes[index] - stored) < std::abs(best - stored)) best = thumbnailSizes[index];
    }
    return best;
}

FXint filePanelIconSize(FXApp* app)
{
    const FXint size = app->reg().readIntEntry("SETTINGS", "filepaneliconsize", 24);
    return size == 16 || size == 24 || size == 32 ? size : 24;
}

FXint filePanelDetailIconSize(FXApp* app)
{
    return FXMAX(8, FXMIN(64, app->reg().readIntEntry("SETTINGS", "filepaneldetailiconsize",
                                                       filePanelIconSize(app))));
}

FXString diagnosticPath(const FXString& path)
{
    FXString result;
    for (int i = 0; i < path.length(); ++i)
    {
        unsigned char c = path[i];
        if (c < 32 || c >= 127 || c == '%' || c == '"')
        {
            char escaped[4];
            snprintf(escaped, sizeof(escaped), "%%%02X", c);
            result += escaped;
        }
        else result += path[i];
    }
    return result;
}

FXIcon* sizedIcon(FXIcon* source, int size)
{
    if (!source || (source->getWidth() == size && source->getHeight() == size))
    {
        return NULL;
    }
    if (!source->getData())
    {
        source->restore();
    }
    if (!source->getData())
    {
        return NULL;
    }
    int width = source->getWidth(), height = source->getHeight();
    FXColor* pixels;
    if (!FXMEMDUP(&pixels, source->getData(), FXColor, width * height))
    {
        return NULL;
    }
    FXIcon* icon = new FXIcon(source->getApp(), pixels, source->getTransparentColor(),
                              IMAGE_OWNED | IMAGE_KEEP, width, height);
    int longest = FXMAX(width, height);
    icon->scale(FXMAX(1, width * size / longest), FXMAX(1, height * size / longest), 1);
    return icon;
}
}


// Time interval before refreshing the view
#define REFRESH_INTERVAL     1000
#define REFRESH_FREQUENCY    30

// Time interval before opening a folder
#define OPEN_INTERVAL        1000
#define DROP_SCROLL_ZONE     32     // Height of the band at the top and bottom of the list that scrolls a drop
#define DROP_SCROLL_MAXSTEP  24     // Largest scroll step at the edge of the list
#define DROP_SCROLL_INTERVAL 50

// Counter limit for image refreshing
#define REFRESH_COUNT        100

#define HASH1(x, n)    (((FXuint)(x) * 13) % (n))               // Probe Position [0..n-1]
#define HASH2(x, n)    (1 | (((FXuint)(x) * 17) % ((n) - 1)))   // Probe Distance [1..n-1]


// Global variables
extern FXString xdgdatahome;

#if defined(linux)
FXStringDict* fsdevices = NULL; // Devices from fstab
FXStringDict* mtdevices = NULL; // Mounted devices
FXStringDict* updevices = NULL; // Responding devices
#endif


// Initialize static variables
// The thumbnail sizes the View menu and the Preferences page offer (owner's specification)
int FileList::offeredThumbnailCount()
{
    return thumbnailSizeCount;
}

int FileList::offeredThumbnailSize(int index)
{
    return thumbnailSizes[FXCLAMP(0, index, thumbnailSizeCount - 1)];
}

// The baseline this list uses, and the way the Preferences page changes it for every pane
int FileList::thumbnailSize() const
{
    return thumbnailSizePreference(getApp());
}

void FileList::setThumbnailSize(int size)
{
    getApp()->reg().writeIntEntry("SETTINGS", thumbnailSizeKey, size);
    refreshIconSizes(getApp());
}

int FileList::name_index = -1;
int FileList::size_index = -1;
int FileList::type_index = -1;
int FileList::ext_index = -1;
int FileList::date_index = -1;
int FileList::user_index = -1;
int FileList::group_index = -1;
int FileList::perms_index = -1;
int FileList::link_index = -1;
int FileList::origpath_index = -1;
int FileList::deldate_index = -1;
int FileList::dirname_index = -1;


// Object implementation
FXIMPLEMENT(FileItem, IconItem, NULL, 0)


// Folder read job when listing expanded sub folders
#define MAX_EXPAND_DEPTH 8
struct ExpandJob
{
    FXString dir;
    FXString prefix;
    FileItem* parent = NULL;
    int depth = 0;
};


// Map
FXDEFMAP(FileList) FileListMap[] =
{
    FXMAPFUNCS(SEL_COMMAND, FileList::ID_COLUMN_TOGGLE, FileList::ID_COLUMN_TOGGLE_LAST, FileList::onToggleColumn),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_REMOTE_CHANGED, FileList::onRemoteChanged),
    FXMAPFUNC(SEL_CHORE, FileList::ID_ARCHIVE_FAILED, FileList::onArchiveFailed),
    FXMAPFUNC(SEL_TIMEOUT, FileList::ID_FOLDERSIZE_TIMER, FileList::onFolderSizeTimer),
    FXMAPFUNCS(SEL_COMMAND, FileList::ID_FOLDERSIZE_NONE, FileList::ID_FOLDERSIZE_BOTH, FileList::onCmdFolderSizeMode),
    FXMAPFUNCS(SEL_UPDATE, FileList::ID_FOLDERSIZE_NONE, FileList::ID_FOLDERSIZE_BOTH, FileList::onUpdFolderSizeMode),
    FXMAPFUNCS(SEL_COMMAND, FileList::ID_SHOW_DETAILS, FileList::ID_SHOW_BIG_ICONS, FileList::onCmdView),
    FXMAPFUNCS(SEL_UPDATE, FileList::ID_SHOW_DETAILS, FileList::ID_SHOW_BIG_ICONS, FileList::onUpdView),
    FXMAPFUNCS(SEL_COMMAND, FileList::ID_ZOOM_OUT, FileList::ID_ZOOM_RESET, FileList::onCmdZoom),
    FXMAPFUNCS(SEL_UPDATE, FileList::ID_ZOOM_OUT, FileList::ID_ZOOM_RESET, FileList::onUpdZoom),
    FXMAPFUNC(SEL_MOUSEWHEEL, 0, FileList::onMouseWheel),
    FXMAPFUNC(SEL_DRAGGED, 0, FileList::onDragged),
    FXMAPFUNC(SEL_LEFTBUTTONPRESS, 0, FileList::onLeftBtnPress),
    FXMAPFUNC(SEL_LEFTBUTTONRELEASE, 0, FileList::onLeftBtnRelease),
    FXMAPFUNC(SEL_RIGHTBUTTONPRESS, 0, FileList::onRightBtnPress),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, 0, FileList::onRightBtnRelease),
    FXMAPFUNC(SEL_TIMEOUT, FileList::ID_RENAME_TIMER, FileList::onRenameTimer),
    FXMAPFUNC(SEL_KEYPRESS, 0, FileList::onKeyPress),
    FXMAPFUNC(SEL_TIMEOUT, FileList::ID_REFRESH_TIMER, FileList::onCmdRefreshTimer),
    FXMAPFUNC(SEL_TIMEOUT, FileList::ID_SEARCH_SORT, FileList::onSearchSortTimer),
    FXMAPFUNC(SEL_TIMEOUT, FileList::ID_OPEN_TIMER, FileList::onOpenTimer),
    FXMAPFUNC(SEL_TIMEOUT, FileList::ID_DROP_SCROLL_TIMER, FileList::onDropScrollTimer),
    FXMAPFUNC(SEL_DND_ENTER, 0, FileList::onDNDEnter),
    FXMAPFUNC(SEL_DND_LEAVE, 0, FileList::onDNDLeave),
    FXMAPFUNC(SEL_DND_DROP, 0, FileList::onDNDDrop),
    FXMAPFUNC(SEL_DND_MOTION, 0, FileList::onDNDMotion),
    FXMAPFUNC(SEL_DND_REQUEST, 0, FileList::onDNDRequest),
    FXMAPFUNC(SEL_BEGINDRAG, 0, FileList::onBeginDrag),
    FXMAPFUNC(SEL_ENDDRAG, 0, FileList::onEndDrag),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_DRAG_COPY, FileList::onCmdDragCopy),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_DRAG_MOVE, FileList::onCmdDragMove),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_DRAG_LINK, FileList::onCmdDragLink),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_DRAG_REJECT, FileList::onCmdDragReject),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_DRAG_ARCHIVE, FileList::onCmdDragArchive),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_DRAG_EXTRACT, FileList::onCmdDragExtract),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_DIRECTORY_UP, FileList::onCmdDirectoryUp),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_COL_NAME, FileList::onCmdSortByName),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_COL_DIRNAME, FileList::onCmdSortByDirName),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_COL_TYPE, FileList::onCmdSortByType),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_COL_SIZE, FileList::onCmdSortBySize),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_COL_EXT, FileList::onCmdSortByExt),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_COL_DATE, FileList::onCmdSortByDate),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_COL_USER, FileList::onCmdSortByUser),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_COL_GROUP, FileList::onCmdSortByGroup),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_COL_PERMS, FileList::onCmdSortByPerms),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_COL_LINK, FileList::onCmdSortByLink),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_COL_DELDATE, FileList::onCmdSortByDeldate),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_COL_ORIGPATH, FileList::onCmdSortByOrigpath),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_SORT_REVERSE, FileList::onCmdSortReverse),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_SORT_CASE, FileList::onCmdSortCase),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_DIRS_FIRST, FileList::onCmdDirsFirst),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_SET_PATTERN, FileList::onCmdSetPattern),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_SHOW_HIDDEN, FileList::onCmdShowHidden),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_HIDE_HIDDEN, FileList::onCmdHideHidden),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_TOGGLE_HIDDEN, FileList::onCmdToggleHidden),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_TOGGLE_THUMBNAILS, FileList::onCmdToggleThumbnails),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_TOGGLE_THUMBNAIL_VIEW, FileList::onCmdToggleThumbnailView),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_THUMB_SIZE_96, FileList::onCmdThumbnailSize),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_THUMB_SIZE_128, FileList::onCmdThumbnailSize),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_THUMB_SIZE_192, FileList::onCmdThumbnailSize),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_THUMB_SIZE_256, FileList::onCmdThumbnailSize),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_HEADER_CHANGE, FileList::onCmdHeader),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_REFRESH, FileList::onCmdRefresh),
    FXMAPFUNC(SEL_COMMAND, FileList::ID_CLOSE_FILTER, FileList::onCmdCloseFilter),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_HEADER_CHANGE, FileList::onUpdHeader),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_DIRECTORY_UP, FileList::onUpdDirectoryUp),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_COL_NAME, FileList::onUpdSortByName),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_COL_DIRNAME, FileList::onUpdSortByDirName),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_COL_TYPE, FileList::onUpdSortByType),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_COL_SIZE, FileList::onUpdSortBySize),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_COL_EXT, FileList::onUpdSortByExt),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_COL_DATE, FileList::onUpdSortByDate),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_COL_USER, FileList::onUpdSortByUser),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_COL_GROUP, FileList::onUpdSortByGroup),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_COL_PERMS, FileList::onUpdSortByPerms),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_COL_LINK, FileList::onUpdSortByLink),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_COL_DELDATE, FileList::onUpdSortByDeldate),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_COL_ORIGPATH, FileList::onUpdSortByOrigpath),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_SORT_REVERSE, FileList::onUpdSortReverse),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_SORT_CASE, FileList::onUpdSortCase),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_DIRS_FIRST, FileList::onUpdDirsFirst),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_SET_PATTERN, FileList::onUpdSetPattern),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_SHOW_HIDDEN, FileList::onUpdShowHidden),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_HIDE_HIDDEN, FileList::onUpdHideHidden),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_TOGGLE_HIDDEN, FileList::onUpdToggleHidden),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_TOGGLE_THUMBNAILS, FileList::onUpdToggleThumbnails),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_TOGGLE_THUMBNAIL_VIEW, FileList::onUpdToggleThumbnailView),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_THUMB_SIZE_96, FileList::onUpdThumbnailSize),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_THUMB_SIZE_128, FileList::onUpdThumbnailSize),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_THUMB_SIZE_192, FileList::onUpdThumbnailSize),
    FXMAPFUNC(SEL_UPDATE, FileList::ID_THUMB_SIZE_256, FileList::onUpdThumbnailSize),
    FXMAPFUNC(SEL_UPDATE, 0, FileList::onUpdRefreshTimer),
};


// Object implementation
FXIMPLEMENT(FileList, IconList, FileListMap, ARRAYNUMBER(FileListMap))



// // Construct
FileList::FileList(FXWindow* focuswin, FXComposite* p, FXuint* ic, FXuint nc,
                   FXObject* tgt, FXSelector sel, FXbool showthumbs,
                   FXuint ds, FXuint os, FXuint opts, int x, int y, int w, int h) :
    IconList(p, ic, nc, tgt, sel, opts | ICONLIST_FILELIST, x, y, w, h),
    directory(ROOTDIR), orgdirectory(ROOTDIR), pattern("*")
{
    flags |= FLAG_ENABLED | FLAG_DROPTARGET;
    associations = NULL;
    deldate_size = ds;
    origpath_size = os;

    // Columns id
    nbCols = nc;
    for (FXuint i = 0; i < nbCols; i++)
    {
        idCol[i] = ic[i];
    }
    idCol[0] = ID_COL_NAME; // Force first column to name

    // Append headers
    for (FXuint i = 0; i < nbCols; i++)
    {
        appendHeader(getHeaderName(idCol[i]));
    }

    // Not in a search list
    if (!(options & FILELIST_SEARCH))
    {
        // Keep the Trash columns in the same order as Caja.
        idColTrash[0] = ID_COL_NAME;
        idColTrash[1] = ID_COL_SIZE;
        idColTrash[2] = ID_COL_TYPE;
        idColTrash[3] = ID_COL_DELDATE;
        idColTrash[4] = ID_COL_ORIGPATH;
        nbColsTrash = 5;
    }

    // Header indices by name
    name_index = 0; // Always 0
    size_index = getHeaderIndex(ID_COL_SIZE);
    type_index = getHeaderIndex(ID_COL_TYPE);
    ext_index = getHeaderIndex(ID_COL_EXT);
    date_index = getHeaderIndex(ID_COL_DATE);
    user_index = getHeaderIndex(ID_COL_USER);
    group_index = getHeaderIndex(ID_COL_GROUP);
    perms_index = getHeaderIndex(ID_COL_PERMS);
    link_index = getHeaderIndex(ID_COL_LINK);
    origpath_index = getHeaderIndex(ID_COL_ORIGPATH);
    deldate_index = getHeaderIndex(ID_COL_DELDATE);
    dirname_index = getHeaderIndex(ID_COL_DIRNAME);

    // Fractional scaling factor
    FXint res = getApp()->reg().readUnsignedEntry("SETTINGS", "screenres", 100);
    scalefrac = FXMAX(1.0, res / 100.0);

    // Initializations
    matchmode = FILEMATCH_FILE_NAME | FILEMATCH_NOESCAPE;
    associations = new FileDict(getApp());
    dropaction = DRAG_MOVE;
    sortfunc = ascendingCase;
    dirsfirst = true;
    filter_folders = false;
    allowrefresh = true;
    timestamp = 0;
    counter = 1;
    prevIndex = -1;
    list = NULL;
    displaythumbnails = showthumbs;
    if (showthumbs)
    {
        options = (options & ~ICONLIST_MINI_ICONS) | ICONLIST_BIG_ICONS;
    }
    else if (options & ICONLIST_MINI_ICONS)
    {
        options = (options & ~ICONLIST_MINI_ICONS) | ICONLIST_BIG_ICONS;
    }
    options |= ICONLIST_COLUMNS;
    FXRegistry& registry = getApp()->reg();
    const FXbool hasFilePanelIconSize = registry.existingEntry("SETTINGS", "filepaneliconsize");
    const FXbool hasZoomLevel = registry.existingEntry("SETTINGS", zoomLevelKey);
    const FXbool hasLegacyZoom = registry.existingEntry("SETTINGS", "file_zoom_step") ||
                                 registry.existingEntry("SETTINGS", "bigthumb_size");
    if (!hasFilePanelIconSize)
    {
        registry.writeIntEntry("SETTINGS", "filepaneliconsize", hasLegacyZoom ? 32 : 24);
    }
    if (!hasZoomLevel)
    {
        registry.writeIntEntry("SETTINGS", zoomLevelKey, legacyZoomLevel(registry).step);
    }
    if (!registry.existingEntry("SETTINGS", "filepaneldetailiconsize"))
    {
        FXint detailSize = filePanelIconSize(getApp());
        if (!hasFilePanelIconSize && hasLegacyZoom && !hasZoomLevel)
        {
            const FXuint oldSize = registry.readUnsignedEntry("SETTINGS", "minithumb_size", 16);
            detailSize = (FXint)FXCLAMP(8.0, oldSize * 16.0 / legacyZoomLevel(registry).detailSize + 0.5, 64.0);
        }
        registry.writeIntEntry("SETTINGS", "filepaneldetailiconsize", detailSize);
    }
    zoomLists.push_back(this);
    applyZoom();
    if (!folderSizeModeRead)
    {
        folderSizeModeRead = true;
        folderSizeMode = FXMIN(getApp()->reg().readUnsignedEntry("OPTIONS", "folder_size_mode", 3), 3);
    }
    backhist = NULL;
    forwardhist = NULL;
    focuswindow = focuswin;

#if defined(linux)
    // Initialize the fsdevices, mtdevices and updevices lists
    // if it was not done in DirList
    struct mntent* mnt;
    if (fsdevices == NULL)
    {
        // To list file system devices
        fsdevices = new FXStringDict();
        FILE* fstab = setmntent(FSTAB_PATH, "r");
        if (fstab)
        {
            while ((mnt = getmntent(fstab)))
            {
                if (!xf_strequal(mnt->mnt_type, MNTTYPE_IGNORE) && !xf_strequal(mnt->mnt_type, MNTTYPE_SWAP) &&
                    !xf_strequal(mnt->mnt_dir, "/"))
                {
                    if (!strncmp(mnt->mnt_fsname, "/dev/fd", 7))
                    {
                        fsdevices->insert(mnt->mnt_dir, "floppy");
                    }
                    else if (!strncmp(mnt->mnt_type, "iso", 3))
                    {
                        fsdevices->insert(mnt->mnt_dir, "cdrom");
                    }
                    else if (!strncmp(mnt->mnt_fsname, "/dev/zip", 8))
                    {
                        fsdevices->insert(mnt->mnt_dir, "zip");
                    }
                    else if (!strncmp(mnt->mnt_type, "nfs", 3))
                    {
                        fsdevices->insert(mnt->mnt_dir, "nfsdisk");
                    }
                    else if (xf_strequal(mnt->mnt_type, "smbfs") || xf_strequal(mnt->mnt_type, "cifs"))
                    {
                        fsdevices->insert(mnt->mnt_dir, "smbdisk");
                    }
                    else
                    {
                        fsdevices->insert(mnt->mnt_dir, "harddrive");
                    }
                }
            }
            endmntent(fstab);
        }
    }
    if (mtdevices == NULL)
    {
        // To list mounted devices
        mtdevices = new FXStringDict();
        FILE* mtab = setmntent(MTAB_PATH, "r");
        if (mtab)
        {
            while ((mnt = getmntent(mtab)))
            {
                // Filter out some file systems
                FXString mntdir = mnt->mnt_dir;
                if ((mntdir != "/dev/.static/dev") && (mntdir.rfind("gvfs", 4, mntdir.length()) == -1) &&
                    (mntdir.left(4) != "/sys") && (mntdir.left(5) != "/proc"))
                {
                    mtdevices->insert(mnt->mnt_dir, mnt->mnt_type);
                }
            }
            endmntent(mtab);
        }
    }
    if (updevices == NULL)
    {
        // To mark mount points that are up or down
        updevices = new FXStringDict();
        FXString mtstate;
        FILE* mtab = setmntent(MTAB_PATH, "r");

        if (mtab)
        {
            vector_FXString mntlist;
            while ((mnt = getmntent(mtab)))
            {
                // Filter out some file systems
                if (xf_keepmount(mnt->mnt_dir, mnt->mnt_fsname))
                {
                    mntlist.push_back(mnt->mnt_dir);
                }
            }
            endmntent(mtab);

            FXuint timeout = getApp()->reg().readUnsignedEntry("OPTIONS", "mount_timeout", MOUNT_TIMEOUT);

            for (FXuint i = 0; i < mntlist.size(); i++)
            {
                if (xf_statvfs_timeout(mntlist[i].text(), timeout) == 1)
                {
                    mtstate = "down";
                }
                else
                {
                    mtstate = "up";
                }
                updevices->insert(mntlist[i].text(), mtstate.text());
            }
        }
    }
#endif

    // Trashcan location
    trashfileslocation = xf_trashdatahome() + PATHSEPSTRING TRASHFILESPATH;
    trashinfolocation = xf_trashdatahome() + PATHSEPSTRING TRASHINFOPATH;
}


std::vector<FXuint> FileList::getColumnLayout() const
{
    return std::vector<FXuint>(idCol, idCol + nbCols);
}

std::vector<FXuint> FileList::loadLegacyColumnLayout(FXSettings& settings)
{
    const char* keys[] = {
        "view_col_name", "view_col_size", "view_col_type", "view_col_ext", "view_col_date",
        "view_col_user", "view_col_group", "view_col_perms", "view_col_link"
    };
    FXbool visible[NMAX_COLS], seen[NMAX_COLS] = {false};
    for (FXuint i = 0; i < NMAX_COLS; ++i)
        visible[i] = settings.readBoolEntry("SETTINGS", keys[i], true);
    visible[0] = true;
    std::vector<FXuint> columns(1, ID_COL_NAME);
    seen[0] = true;
    FXuint first = settings.readUnsignedEntry("SETTINGS", "id_col_0", ID_COL_NAME);
    if (!first)
    {
        appLog(APP_LOG_ERRORS, "legacy-column-layout-invalid", "Name column ID is zero");
        first = ID_COL_NAME;
    }
    // The first saved column is Name; offsets survive changes to FOX message IDs.
    for (FXuint i = 1; i < NMAX_COLS; ++i)
    {
        FXString key = "id_col_" + FXStringVal(i);
        FXuint id = settings.readUnsignedEntry("SETTINGS", key.text(), 0);
        if (!id) continue;
        if (id < first || id - first >= NMAX_COLS || seen[id - first])
        {
            appLog(APP_LOG_ERRORS, "legacy-column-layout-invalid", key + "=" + FXStringVal(id));
            continue;
        }
        FXuint offset = id - first;
        seen[offset] = true;
        if (visible[offset]) columns.push_back(ID_COL_NAME + offset);
    }
    for (FXuint i = 1; i < NMAX_COLS; ++i)
        if (visible[i] && !seen[i]) columns.push_back(ID_COL_NAME + i);
    if (first != ID_COL_NAME)
        appLog(APP_LOG_SETTINGS, "legacy-column-layout-migrated",
               "Name ID " + FXStringVal(first) + " -> " + FXStringVal(ID_COL_NAME));
    settings.writeBoolEntry("SETTINGS", keys[0], true);
    for (FXuint i = 0; i < NMAX_COLS; ++i)
        settings.writeUnsignedEntry("SETTINGS", ("id_col_" + FXStringVal(i)).text(),
                                    i < columns.size() ? columns[i] : 0);
    return columns;
}

void FileList::saveColumnSizing(FXSettings& settings, const char* section, const FXString& suffix,
                                const ColumnSizing& sizing)
{
    settings.writeUnsignedEntry(section, ("column_mode" + suffix).text(), sizing.mode);
    for (const auto& column : sizing.widths)
        settings.writeUnsignedEntry(section, ("width" + suffix + "_" + FXStringVal(column.first)).text(), column.second);
}

FileList::ColumnSizing FileList::loadColumnSizing(FXSettings& settings, const char* section,
                                                  const FXString& suffix, const ColumnSizing& fallback)
{
    ColumnSizing sizing = fallback;
    FXString key = "column_mode" + suffix;
    FXuint mode = settings.readUnsignedEntry(section, key.text(), fallback.mode);
    if (mode > ColumnSizing::MANUAL)
        appLog(APP_LOG_ERRORS, "column-sizing-mode-invalid", FXString(section) + "/" + key);
    else sizing.mode = mode;
    for (FXuint id = ID_COL_NAME; id <= ID_COL_DIRNAME; ++id)
    {
        key = "width" + suffix + "_" + FXStringVal(id);
        if (!settings.existingEntry(section, key.text())) continue;
        FXuint width = settings.readUnsignedEntry(section, key.text(), 0);
        if (width < 16 || width > 16384)
            appLog(APP_LOG_ERRORS, "column-width-invalid", FXString(section) + "/" + key);
        else sizing.widths[id] = width;
    }
    return sizing;
}

FileList::ColumnSizing FileList::defaultColumnSizing() const
{
    ColumnSizing defaults;
    const FXuint sizes[] = {250, 100, 160, 100, 180, 100, 100, 140, 100};
    for (FXuint column = 0; column < NMAX_COLS; ++column) defaults.widths[ID_COL_NAME + column] = sizes[column];
    return columnSettingsSection.empty() ? defaults :
           loadColumnSizing(getApp()->reg(), columnSettingsSection.text(), "default", defaults);
}

FileList::ColumnSizing FileList::trashColumnSizing(FXSettings& settings)
{
    ColumnSizing defaults;
    defaults.widths[ID_COL_NAME] = 250;
    defaults.widths[ID_COL_SIZE] = 100;
    defaults.widths[ID_COL_TYPE] = 160;
    defaults.widths[ID_COL_DELDATE] = 160;
    defaults.widths[ID_COL_ORIGPATH] = 300;
    return loadColumnSizing(settings, "TRASH COLUMNS", "default", defaults);
}

FileList::ColumnSizing FileList::getColumnSizing()
{
    ColumnSizing sizing;
    sizing.mode = columnSizingMode;
    sizing.widths = normalColumnWidths;
    // Trash headers have their own widths; keep them out of the folder sizing
    if (!inTrash)
        for (FXint column = 0; column < getNumHeaders(); ++column)
            sizing.widths[getHeaderId(column)] = getHeaderSize(column);
    return sizing;
}

void FileList::setColumnSizing(const ColumnSizing& sizing)
{
    if (sizing.mode > ColumnSizing::MANUAL)
    {
        appLog(APP_LOG_ERRORS, "column-sizing-mode-invalid", FXStringVal(sizing.mode));
        return;
    }
    columnSizingMode = sizing.mode;
    for (const auto& column : sizing.widths) normalColumnWidths[column.first] = column.second;
    for (FXint column = 0; !inTrash && column < getNumHeaders(); ++column)
    {
        auto size = sizing.widths.find(getHeaderId(column));
        if (size != sizing.widths.end()) setHeaderSize(column, size->second);
    }
    recalc();
    applyColumnWidths();
}

void FileList::recalc()
{
    columnFitDirty = true;
    IconList::recalc();
}

FXbool FileList::applyColumnWidths()
{
    FXuint mode = inTrash ? trashSizingMode : columnSizingMode;
    if (mode == ColumnSizing::AUTO_FIT &&
        !(options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)))
    {
        if (columnFitDirty || columnFitWidths.size() != static_cast<size_t>(getNumHeaders()))
        {
            columnFitWidths.resize(getNumHeaders());
            for (FXint i = 0; i < getNumHeaders(); ++i) columnFitWidths[i] = getHeaderFitWidth(i);
        }
        for (FXint i = 0; i < getNumHeaders(); ++i)
        {
            FXint size = columnFitWidths[i];
            if (size != getHeaderSize(i)) setHeaderSize(i, size);
        }
        columnFitDirty = false;
    }
    if ((mode == ColumnSizing::MANUAL) && stretchColumnId && !inTrash &&
        !(options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)))
    {
        // Space for the vertical scroll bar is always reserved so the column does not jump when it appears
        FXint others = 0, stretch = -1;
        for (FXint i = 0; i < getNumHeaders(); ++i)
        {
            if (getHeaderId(i) == stretchColumnId)
            {
                stretch = i;
            }
            else
            {
                others += getHeaderSize(i);
            }
        }
        FXint avail = width - vertical->getDefaultWidth() - getBackgroundGutter();
        FXint size = FXMAX(120, avail - others);
        if ((stretch >= 0) && (width > 1) && (size != getHeaderSize(stretch)))
        {
            setHeaderSize(stretch, size);
        }
    }
    return mode != ColumnSizing::LEGACY;
}

void FileList::setColumnLayout(const std::vector<FXuint>& columns)
{
    if (columns == getColumnLayout()) return;
    if (columns.empty() || columns[0] != ID_COL_NAME || columns.size() > NMAX_COLS + 1)
    {
        appLog(APP_LOG_ERRORS, "column-layout-invalid", "Name must be first");
        return;
    }
    std::set<FXuint> seen;
    for (FXuint id : columns)
    {
        if (id < ID_COL_NAME || id > ID_COL_DIRNAME ||
            id == ID_COL_ORIGPATH || id == ID_COL_DELDATE ||
            (!(options & FILELIST_SEARCH) && id == ID_COL_DIRNAME) || !seen.insert(id).second)
        {
            appLog(APP_LOG_ERRORS, "column-layout-invalid", "Invalid or duplicate column");
            return;
        }
    }
    if ((options & FILELIST_SEARCH) && !seen.count(ID_COL_DIRNAME))
    {
        appLog(APP_LOG_ERRORS, "column-layout-invalid", "Search folder column is required");
        return;
    }
    endInlineEdit(false);
    FXuint sortedColumn = getHeaderId(getSortHeader());
    std::map<FXuint, FXint> widths;
    for (FXint i = 0; i < getNumHeaders(); ++i) widths[getHeaderId(i)] = getHeaderSize(i);
    if (!inTrash)
        for (const auto& column : widths) normalColumnWidths[column.first] = column.second;
    nbCols = columns.size();
    for (FXuint i = 0; i < nbCols; ++i) idCol[i] = columns[i];
    for (FXuint id : columns)
    {
        if (widths.count(id))
        {
            normalColumnWidths[id] = widths[id];
        }
        else if (!normalColumnWidths.count(id))
        {
            normalColumnWidths[id] = 120;
        }
    }
    nbColsTrash = 5;
    idColTrash[0] = ID_COL_NAME;
    idColTrash[1] = ID_COL_SIZE;
    idColTrash[2] = ID_COL_TYPE;
    idColTrash[3] = ID_COL_DELDATE;
    idColTrash[4] = ID_COL_ORIGPATH;
    header->clearItems();
    FXuint* ids = inTrash ? idColTrash : idCol;
    FXuint count = inTrash ? nbColsTrash : nbCols;
    for (FXuint i = 0; i < count; ++i)
    {
        FXString label = getHeaderName(ids[i]);
        if (inTrash && ids[i] == ID_COL_DELDATE) label = _("Trashed On");
        if (inTrash && ids[i] == ID_COL_ORIGPATH) label = _("Original Location");
        FXuint width = widths.count(ids[i]) ? widths[ids[i]] : 120;
        if (!inTrash && normalColumnWidths.count(ids[i])) width = normalColumnWidths[ids[i]];
        appendHeader(label, NULL, width);
    }
    name_index = 0;
    size_index = getHeaderIndex(ID_COL_SIZE);
    type_index = getHeaderIndex(ID_COL_TYPE);
    ext_index = getHeaderIndex(ID_COL_EXT);
    date_index = getHeaderIndex(ID_COL_DATE);
    user_index = getHeaderIndex(ID_COL_USER);
    group_index = getHeaderIndex(ID_COL_GROUP);
    perms_index = getHeaderIndex(ID_COL_PERMS);
    link_index = getHeaderIndex(ID_COL_LINK);
    dirname_index = getHeaderIndex(ID_COL_DIRNAME);
    origpath_index = getHeaderIndex(ID_COL_ORIGPATH);
    deldate_index = getHeaderIndex(ID_COL_DELDATE);
    if (getHeaderIndex(sortedColumn) < 0)
        sortfunc = dirsfirst ? ascendingCase : ascendingCaseMix;
    initheaderpct = true;
    scan(true);
    onHeaderChanged(NULL, 0, NULL);
    onUpdHeader(NULL, 0, NULL);
    recalc();
    update();
    if (!columnSettingsSection.empty())
    {
        FXString saved;
        for (FXuint id : columns)
        {
            if (!saved.empty()) saved += ",";
            saved += FXStringVal(id - ID_COL_NAME);
        }
        getApp()->reg().writeStringEntry(columnSettingsSection.text(), "column_layout", saved.text());
    }
}

void FileList::bindColumnSettings(const char* section, const char* legacyTabs)
{
    columnSettingsSection = section;
    ColumnSizing defaults = defaultColumnSizing();
    if (defaults.mode != ColumnSizing::LEGACY) setColumnSizing(defaults);
    FXString saved = getApp()->reg().readStringEntry(section, "column_layout", "");
    if (saved.empty() && legacyTabs && *legacyTabs)
    {
        FXuint selected = getApp()->reg().readUnsignedEntry(legacyTabs, "current_tab", 0);
        if (selected < NMAX_TABS)
        {
            FXString key = "columns" + FXStringVal(selected);
            saved = getApp()->reg().readStringEntry(legacyTabs, key.text(), "");
        }
    }
    if (saved.empty()) return;
    std::vector<FXuint> columns;
    for (FXint i = 0; i <= saved.contains(','); ++i)
    {
        FXString value = saved.section(',', i);
        FXuint offset = 0;
        if (value.empty() || value.length() > 2)
        {
            appLog(APP_LOG_ERRORS, "pane-column-layout-invalid", section);
            return;
        }
        for (FXint j = 0; j < value.length(); ++j)
        {
            if (value[j] < '0' || value[j] > '9')
            {
                appLog(APP_LOG_ERRORS, "pane-column-layout-invalid", section);
                return;
            }
            offset = offset * 10 + value[j] - '0';
        }
        if (offset > ID_COL_DIRNAME - ID_COL_NAME)
        {
            appLog(APP_LOG_ERRORS, "pane-column-layout-invalid", section);
            return;
        }
        columns.push_back(ID_COL_NAME + offset);
    }
    setColumnLayout(columns);
}

void FileList::moveColumn(FXint from, FXint to)
{
    if (from <= 0 || to <= 0 || from >= getNumHeaders() || to >= getNumHeaders()) return;
    FXuint source = getHeaderId(from), destination = getHeaderId(to);
    if (source == ID_COL_ORIGPATH || source == ID_COL_DELDATE ||
        destination == ID_COL_ORIGPATH || destination == ID_COL_DELDATE) return;
    std::vector<FXuint> columns = getColumnLayout();
    auto first = std::find(columns.begin(), columns.end(), source);
    auto last = std::find(columns.begin(), columns.end(), destination);
    FXint index = last - columns.begin();
    columns.erase(first);
    columns.insert(columns.begin() + index, source);
    setColumnLayout(columns);
}

long FileList::onToggleColumn(FXObject*, FXSelector selector, void*)
{
    FXuint id = ID_COL_NAME + FXSELID(selector) - ID_COLUMN_TOGGLE;
    if (id == ID_COL_NAME || id == ID_COL_ORIGPATH || id == ID_COL_DELDATE ||
        (id == ID_COL_DIRNAME && (options & FILELIST_SEARCH))) return 1;
    std::vector<FXuint> columns = getColumnLayout();
    auto column = std::find(columns.begin(), columns.end(), id);
    if (column == columns.end()) columns.push_back(id);
    else columns.erase(column);
    setColumnLayout(columns);
    return 1;
}

long FileList::showColumnMenu(FXEvent* event)
{
    FXMenuPane menu(this);
    for (FXuint id = ID_COL_NAME; id <= ID_COL_DIRNAME; ++id)
    {
        if (id == ID_COL_ORIGPATH || id == ID_COL_DELDATE ||
            (id == ID_COL_DIRNAME && !(options & FILELIST_SEARCH))) continue;
        FXMenuCheck* item = new FXMenuCheck(&menu, getHeaderName(id), this, ID_COLUMN_TOGGLE + id - ID_COL_NAME);
        item->setCheck(getHeaderIndex(id) >= 0);
        if (id == ID_COL_NAME || id == ID_COL_DIRNAME) item->disable();
    }
    xf_windowcolors(&menu);
    menu.create();
    menu.popup(NULL, event->root_x, event->root_y);
    getApp()->runModalWhileShown(&menu);
    return 1;
}

// Get header position from column id
// Return -1 if column id was not found
int FileList::getHeaderIndex(FXuint id)
{
    int index = -1;

    // In a search list
    if (options & FILELIST_SEARCH)
    {
        for (FXuint i = 0; i < nbCols; i++)
        {
            if (idCol[i] == id)
            {
                index = i;
                break;
            }
        }
    }
    // In a normal list
    else
    {
        // In trash
        if (inTrash)
        {
            for (FXuint i = 0; i < nbColsTrash; i++)
            {
                if (idColTrash[i] == id)
                {
                    index = i;
                    break;
                }
            }
        }
        // Not in trash
        else
        {
            for (FXuint i = 0; i < nbCols; i++)
            {
                if (idCol[i] == id)
                {
                    index = i;
                    break;
                }
            }
        }
    }

    return index;
}


#if defined(linux)

// Force mtdevices list refresh
void FileList::refreshMtdevices(void)
{
    struct mntent* mnt;
    FXStringDict* tmpdict = new FXStringDict();
    FILE* mtab = setmntent(MTAB_PATH, "r");

    if (mtab)
    {
        while ((mnt = getmntent(mtab)))
        {
            // Filter out some file systems
            if (xf_keepmount(mnt->mnt_dir, mnt->mnt_fsname))
            {
                tmpdict->insert(mnt->mnt_dir, "");
                if (mtdevices->find(mnt->mnt_dir))
                {
                    mtdevices->remove(mnt->mnt_dir);
                }
                else
                {
                    // A remount must not inherit the "down" state of the previous mount
                    updevices->remove(mnt->mnt_dir);
                }
                mtdevices->insert(mnt->mnt_dir, mnt->mnt_type);
            }
        }
        endmntent(mtab);
    }

    // Remove mount points that don't exist anymore
    int s;
    for (s = mtdevices->first(); s < mtdevices->size(); s = mtdevices->next(s))
    {
        if (!tmpdict->find(mtdevices->key(s)))
        {
            updevices->remove(mtdevices->key(s));
            mtdevices->remove(mtdevices->key(s));
        }
    }

    delete tmpdict;
}

#endif


// Create file list
void FileList::create()
{
    IconList::create();
    if (!deleteType)
    {
        deleteType = getApp()->registerDragType(deleteTypeName);
    }
    if (!urilistType)
    {
        urilistType = getApp()->registerDragType(urilistTypeName);
    }
    if (!rightDragType)
    {
        rightDragType = getApp()->registerDragType("application/x-swordfish-right-drag");
    }
    getApp()->addTimeout(this, ID_REFRESH_TIMER, REFRESH_INTERVAL);
}


// The Thumbnails view hides files without a preview by removing them from the item array. They are unlinked
// from the list chain as they are hidden, so the chain always matches the array, and they are freed here
// before the array is cleared or the list is destroyed. Walking the chain instead would meet nodes another
// path had already freed (S3-007, H-46).
void FileList::freeHiddenItems()
{
    for (FileItem* item : hiddenItems)
    {
        delete item;
    }
    hiddenItems.clear();
}


// Cleanup
FileList::~FileList()
{
    RemoteDirectory::release(this);
    getApp()->removeChore(this, ID_ARCHIVE_FAILED);
    if (remoteBusy) xf_setwaitcursor(getApp(), END_CURSOR);
    zoomLists.erase(std::remove(zoomLists.begin(), zoomLists.end(), this), zoomLists.end());
    getApp()->removeTimeout(this, ID_REFRESH_TIMER);
    getApp()->removeTimeout(this, ID_SEARCH_SORT);
    getApp()->removeTimeout(this, ID_OPEN_TIMER);
    getApp()->removeTimeout(this, ID_FOLDERSIZE_TIMER);
    getApp()->removeTimeout(this, ID_RENAME_TIMER);
    getApp()->removeTimeout(this, ID_DROP_SCROLL_TIMER);
    if (foldersizeworker)
    {
        // The thread may be busy on a slow disk: cancel it and let it free the shared state when it ends
        g_atomic_int_inc(&foldersizeworker->serial);
        g_async_queue_push(foldersizeworker->jobs, g_new0(FolderSizeJob, 1));
        releaseFolderSizeWorker(foldersizeworker);
        foldersizeworker = NULL;
    }
    delete associations;
    delete forwardhist;
    delete backhist;

    freeHiddenItems();
    associations = (FileDict*)-1;
    list = (FileItem*)-1L;
}


// Folder size label of a folder row, queueing the computation if needed
FXString FileList::folderSizeLabel(const FXString& path, time_t mtime)
{
    if (folderSizeMode == 0)
    {
        return "";
    }
    std::map<std::string, FolderSizeInfo>::iterator it = foldersizes.find(path.text());
    if ((it != foldersizes.end()) && (it->second.mtime == mtime))
    {
        return it->second.done ? formatFolderSize(it->second) : FXString("...");
    }

    // Keep showing the previous value until the folder has been counted again
    FXString label = "...";
    FolderSizeInfo info;
    if (it != foldersizes.end() && it->second.done)
    {
        info = it->second;
        label = formatFolderSize(info);
    }
    else if (foldersizes.size() > 20000)
    {
        foldersizes.clear();
    }
    info.mtime = mtime;
    foldersizes[path.text()] = info;

    if (!foldersizeworker)
    {
        foldersizeworker = new FolderSizeWorker;
        foldersizeworker->jobs = g_async_queue_new();
        foldersizeworker->results = g_async_queue_new();
        g_thread_unref(g_thread_new("folder-size", folderSizeThread, foldersizeworker));
    }
    FolderSizeJob* job = g_new0(FolderSizeJob, 1);
    job->path = g_strdup(path.text());
    job->serial = g_atomic_int_get(&foldersizeworker->serial);
    g_async_queue_push(foldersizeworker->jobs, job);
    if (foldersizepending++ == 0)
    {
        getApp()->addTimeout(this, ID_FOLDERSIZE_TIMER, 150);
    }
    return label;
}


FXString FileList::formatFolderSize(const FolderSizeInfo& info) const
{
    if (!info.ok)
    {
        return "";
    }
    FXuint n = info.dirs + info.files;
    FXString count = (n == 1) ? FXString(_("1 item")) : FXStringVal(n) + _(" items");
    if (!info.sized || folderSizeMode == 1)
    {
        return count;
    }
    char buf[64];
    snprintf(buf, sizeof(buf), "%llu", (unsigned long long)info.size);
    FXString size = xf_humansize(buf);
    return (folderSizeMode == 2) ? size : size + ", " + count;
}


int FileList::folderScanGenerationNow()
{
    return g_atomic_int_get(&folderScanGeneration);
}


void FileList::folderScanBegin()
{
    g_atomic_int_inc(&folderScansActive);
}


void FileList::folderScanEnd()
{
    g_atomic_int_dec_and_test(&folderScansActive);
}


// Abort every folder-size scan, waiting briefly until none still has a folder open
FXbool FileList::stopFolderScans(FXuint timeoutms)
{
    for (FileList* l : zoomLists)
    {
        l->resetFolderSizes();
    }
    g_atomic_int_inc(&folderScanGeneration);
    for (FXuint waited = 0; g_atomic_int_get(&folderScansActive) > 0; waited += 10)
    {
        if (waited >= timeoutms)
        {
            appLog(APP_LOG_ERRORS, "folder-size-scan-still-running", FXStringVal(timeoutms) + "ms");
            return false;
        }
        FXThread::sleep(10000000);
    }
    return true;
}


// Forget unfinished folder sizes and cancel their computation
void FileList::resetFolderSizes()
{
    for (std::map<std::string, FolderSizeInfo>::iterator it = foldersizes.begin(); it != foldersizes.end();)
    {
        if (it->second.done)
        {
            ++it;
        }
        else
        {
            it = foldersizes.erase(it);
        }
    }
    foldersizepending = 0;
    if (foldersizeworker)
    {
        g_atomic_int_inc(&foldersizeworker->serial);
    }
}


// Show folder sizes computed by the worker thread
long FileList::onFolderSizeTimer(FXObject*, FXSelector, void*)
{
    if (!foldersizeworker)
    {
        return 1;
    }
    const gint serial = g_atomic_int_get(&foldersizeworker->serial);
    const int col = getHeaderIndex(ID_COL_SIZE);
    std::map<std::string, int> rows;
    FXbool indexed = false, changed = false;
    FolderSizeResult* r;
    while ((r = (FolderSizeResult*)g_async_queue_try_pop(foldersizeworker->results)))
    {
        std::map<std::string, FolderSizeInfo>::iterator it;
        if ((r->serial == serial) && ((it = foldersizes.find(r->path)) != foldersizes.end()))
        {
            if (foldersizepending > 0)
            {
                foldersizepending--;
            }
            FolderSizeInfo& info = it->second;
            info.size = r->size;
            info.dirs = r->dirs;
            info.files = r->files;
            info.sized = r->sized;
            info.ok = r->ok;
            info.done = true;
            if (col >= 0)
            {
                if (!indexed)
                {
                    for (int i = 0; i < items.no(); i++)
                    {
                        if (((FileItem*)items[i])->isDirectory())
                        {
                            rows[getItemFullPathname(i).text()] = i;
                        }
                    }
                    indexed = true;
                }
                std::map<std::string, int>::iterator row = rows.find(r->path);
                if (row != rows.end())
                {
                    // Replace the size section of the label
                    FXString& label = ((FileItem*)items[row->second])->label;
                    int start = 0;
                    for (int k = 0; k < col && start >= 0; k++)
                    {
                        start = label.find('\t', start);
                        if (start >= 0)
                        {
                            start++;
                        }
                    }
                    if (start >= 0)
                    {
                        int end = label.find('\t', start);
                        if (end < 0)
                        {
                            end = label.length();
                        }
                        label.replace(start, end - start, formatFolderSize(info));
                        ((FileItem*)items[row->second])->foldersort = folderSortKey(info);
                        changed = true;
                    }
                }
            }
        }
        g_free(r->path);
        g_free(r);
    }
    if (changed)
    {
        if ((sortfunc == ascendingSize) || (sortfunc == descendingSize) ||
            (sortfunc == ascendingSizeMix) || (sortfunc == descendingSizeMix))
        {
            sortItems();
        }
        if ((inTrash ? trashSizingMode : columnSizingMode) == ColumnSizing::AUTO_FIT)
        {
            columnFitDirty = true;
            applyColumnWidths();
        }
        update();
    }
    if (foldersizepending > 0)
    {
        getApp()->addTimeout(this, ID_FOLDERSIZE_TIMER, 200);
    }
    return 1;
}


// Sort key of a counted folder for the current display mode, -1 if there is none
FXlong FileList::folderSortKey(const FolderSizeInfo& info)
{
    if (!info.done || !info.ok || (folderSizeMode == 0))
    {
        return -1;
    }
    if (folderSizeMode == 1)
    {
        return (FXlong)(info.dirs + info.files);
    }
    return info.sized ? (FXlong)info.size : -1;
}


// Compare two folders by size (ascending); folders without a known size go last, by name
int FileList::compareFolderSizes(const FileItem* a, const FileItem* b)
{
    if ((a->foldersort < 0) || (b->foldersort < 0))
    {
        return (int)(a->foldersort < 0) - (int)(b->foldersort < 0);
    }
    return (a->foldersort > b->foldersort) - (a->foldersort < b->foldersort);
}


// Folder size display mode, shared by all file lists
void FileList::appendFolderSizeMenu(FXWindow* owner, FXMenuPane* parent, FileList* list)
{
    FXMenuPane* pane = new FXMenuPane(owner);
    new FXMenuRadio(pane, _("&None"), list, ID_FOLDERSIZE_NONE);
    new FXMenuRadio(pane, _("Item &Count"), list, ID_FOLDERSIZE_COUNT);
    new FXMenuRadio(pane, _("&Size on Disk"), list, ID_FOLDERSIZE_SIZE);
    new FXMenuRadio(pane, _("Size &and Count"), list, ID_FOLDERSIZE_BOTH);
    new FXMenuCascade(parent, _("Folder Si&zes"), NULL, pane);
}


FXuint FileList::getFolderSizeMode(FXApp* app)
{
    if (!folderSizeModeRead)
    {
        folderSizeModeRead = true;
        folderSizeMode = FXMIN(app->reg().readUnsignedEntry("OPTIONS", "folder_size_mode", 3), 3);
    }
    return folderSizeMode;
}


void FileList::setFolderSizeMode(FXApp* app, FXuint mode)
{
    folderSizeMode = FXMIN(mode, 3);
    folderSizeModeRead = true;
    app->reg().writeUnsignedEntry("OPTIONS", "folder_size_mode", folderSizeMode);
    for (size_t i = 0; i < zoomLists.size(); ++i)
    {
        FileList* l = zoomLists[i];
        if (l->getApp() == app)
        {
            l->listItems(true);
            l->sortItems();
            l->update();
        }
    }
}


long FileList::onCmdFolderSizeMode(FXObject*, FXSelector sel, void*)
{
    setFolderSizeMode(getApp(), FXSELID(sel) - ID_FOLDERSIZE_NONE);
    return 1;
}


void FileList::setIconThumbnails(FXApp* app, FXbool show)
{
    app->reg().writeUnsignedEntry("OPTIONS", "icon_thumbnails", show);
    for (size_t i = 0; i < zoomLists.size(); ++i)
    {
        if (zoomLists[i]->getApp() == app && zoomLists[i]->getViewMode() == VIEW_ICONS)
        {
            zoomLists[i]->scan(true);
        }
    }
}


long FileList::onUpdFolderSizeMode(FXObject* sender, FXSelector sel, void*)
{
    FXuint mode = FXSELID(sel) - ID_FOLDERSIZE_NONE;
    sender->handle(this, FXSEL(SEL_COMMAND, (mode == folderSizeMode) ? ID_CHECK : ID_UNCHECK), NULL);
    return 1;
}


FXbool FileList::getFolderInfo(int index, FXulong& size, FXuint& dirs, FXuint& files, FXbool& sized)
{
    if ((index < 0) || (index >= items.no()) || !((FileItem*)items[index])->isDirectory())
    {
        return false;
    }
    std::map<std::string, FolderSizeInfo>::iterator it = foldersizes.find(getItemFullPathname(index).text());
    if ((it == foldersizes.end()) || !it->second.done || !it->second.ok)
    {
        return false;
    }
    size = it->second.size;
    dirs = it->second.dirs;
    files = it->second.files;
    sized = it->second.sized;
    return true;
}


// Open up folder when hovering long over a folder
long FileList::onOpenTimer(FXObject*, FXSelector, void*)
{
    int xx, yy, index;
    FXuint state;

    getCursorPosition(xx, yy, state);
    index = getItemAt(xx, yy);
    if ((0 <= index) && isItemDirectory(index))
    {
        dropdirectory = getItemPathname(index);
        setDirectory(dropdirectory);
        getApp()->addTimeout(this, ID_OPEN_TIMER, OPEN_INTERVAL);
        prevIndex = -1;
    }
    return 1;
}


// Give the folder hovered during a drop its normal icon and selection back
void FileList::clearDropHover()
{
    if ((prevIndex >= 0) && (prevIndex < items.no()) && (getItemFilename(prevIndex) == prevName))
    {
        if (isItemLink(prevIndex))
        {
            setItemMiniIcon(prevIndex, minifolderlinkicon);
            setItemBigIcon(prevIndex, bigfolderlinkicon);
        }
        else
        {
            setItemMiniIcon(prevIndex, minifoldericon);
            setItemBigIcon(prevIndex, bigfoldericon);
        }
        if (!prevSelected)
        {
            deselectItem(prevIndex);
        }
    }
    prevIndex = -1;
    prevSelected = false;
    prevName = FXString::null;
}


// Pixels to scroll when a drop hovers near the top or bottom of the list (positive scrolls up), or 0
int FileList::dropScrollStep(int y)
{
    int top = (options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)) ? 0 : header->getDefaultHeight();
    int bottom = top + viewport_h;
    int zone = FXCLAMP(8, viewport_h / 4, DROP_SCROLL_ZONE);
    int maxstep = FXCLAMP(6, itemHeight, DROP_SCROLL_MAXSTEP);

    if ((y < top + zone) && (pos_y < 0))
    {
        return FXMAX(2, maxstep * FXMIN(top + zone - y, zone) / zone);
    }
    if ((y >= bottom - zone) && (pos_y > viewport_h - getContentHeight()))
    {
        return -FXMAX(2, maxstep * FXMIN(y - bottom + zone + 1, zone) / zone);
    }
    return 0;
}


// Keep scrolling while a drop hovers near the top or bottom, even when the mouse stands still
long FileList::onDropScrollTimer(FXObject*, FXSelector, void*)
{
    int x, y;
    FXuint state;

    getCursorPosition(x, y, state);
    if (!(state & (LEFTBUTTONMASK | MIDDLEBUTTONMASK | RIGHTBUTTONMASK)) || (x < 0) || (x >= width))
    {
        return 1;
    }
    int step = dropScrollStep(y);
    if (step == 0)
    {
        return 1;
    }
    int oldy = pos_y;
    setPosition(pos_x, pos_y + step);
    if (pos_y == oldy)
    {
        return 1;
    }

    // Other items are now under the mouse, so update the drop folder
    int top = (options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)) ? 0 : header->getDefaultHeight();
    if ((y >= top) && (y < top + viewport_h))
    {
        FXEvent ev;
        ev.type = SEL_DND_MOTION;
        ev.win_x = x;
        ev.win_y = y;
        ev.state = state;
        onDNDMotion(this, FXSEL(SEL_DND_MOTION, 0), &ev);
    }
    getApp()->addTimeout(this, ID_DROP_SCROLL_TIMER, DROP_SCROLL_INTERVAL);
    return 1;
}


// Handle drag-and-drop enter
long FileList::onDNDEnter(FXObject* sender, FXSelector sel, void* ptr)
{
    if (RemoteDirectory::isServer(directory)) return 0;
    IconList::onDNDEnter(sender, sel, ptr);
    dropActionDirectory.clear();

    // Keep original directory
    orgdirectory = getDirectory();

    return 1;
}


// Handle drag-and-drop leave
long FileList::onDNDLeave(FXObject* sender, FXSelector sel, void* ptr)
{
    IconList::onDNDLeave(sender, sel, ptr);

    clearDropHover();

    // Cancel open up timer
    getApp()->removeTimeout(this, ID_OPEN_TIMER);

    // Stop scrolling, unless the mouse only moved onto the column header
    stopAutoScroll();
    int xx, yy;
    FXuint state;
    getCursorPosition(xx, yy, state);
    if ((xx < 0) || (yy < 0) || (xx >= width) || (yy >= height))
    {
        getApp()->removeTimeout(this, ID_DROP_SCROLL_TIMER);
    }

    // Restore original directory
    setDirectory(orgdirectory);
    return 1;
}


// Handle drag-and-drop motion
long FileList::onDNDMotion(FXObject* sender, FXSelector sel, void* ptr)
{
    if (RemoteDirectory::isServer(directory)) return 0;
    FXEvent* event = (FXEvent*)ptr;
    int index = -1;

    // Cancel open up timer
    getApp()->removeTimeout(this, ID_OPEN_TIMER);

    // Scroll when hovering near the top or bottom of the list
    if ((dropScrollStep(event->win_y) != 0) && !getApp()->hasTimeout(this, ID_DROP_SCROLL_TIMER))
    {
        getApp()->addTimeout(this, ID_DROP_SCROLL_TIMER, DROP_SCROLL_INTERVAL);
    }

    // Give base class a shot
    if (IconList::onDNDMotion(sender, sel, ptr))
    {
        return 1;
    }

    // Dropping list of filenames, or files saved by the source itself (archive managers)
    const FXbool archiveDrag = offeredDNDType(FROM_DRAGNDROP, ArchiveDirectory::dragType(getApp()));
    if (archiveDrag || offeredDNDType(FROM_DRAGNDROP, urilistType) ||
        offeredDNDType(FROM_DRAGNDROP, xf_xdsdragtype(getApp())))
    {
        index = getItemAt(event->win_x, event->win_y);
        if ((prevIndex != -1) && (prevIndex != index))
        {
            clearDropHover();
        }

        // Drop in the background
        dropdirectory = getDirectory();

        // What is being done (move,copy,link)
        dropaction = archiveDrag ? DRAG_COPY : inquireDNDAction();

        // Dropping on a nested file goes to the folder that contains it
        if ((0 <= index) && !isItemDirectory(index) && (((FileItem*)items[index])->treeDepth > 0))
        {
            dropdirectory = FXPath::directory(getItemPathname(index));
        }

        // We will open up a folder if we can hover over it for a while
        if ((0 <= index) && isItemDirectory(index))
        {
            // Set open up timer
            getApp()->addTimeout(this, ID_OPEN_TIMER, OPEN_INTERVAL);
            if (prevIndex != index)
            {
                prevIndex = index;
                prevSelected = isItemSelected(index);
                prevName = getItemFilename(index);
            }
            setItemMiniIcon(index, minifolderopenicon);
            setItemBigIcon(index, bigfolderopenicon);
            selectItem(index);

            // Directory where to drop, or directory to open up
            dropdirectory = getItemPathname(index);
        }

        // See if dropdirectory is writable
        if (!ArchiveDirectory::handles(dropdirectory) && xf_iswritable(dropdirectory))
        {
            if (dropaction == DRAG_MOVE && !(event->state & (CONTROLMASK | SHIFTMASK)) &&
                offeredDNDType(FROM_DRAGNDROP, urilistType))
            {
                dropaction = xf_defaultdropaction(this, dropdirectory, dropActionDirectory, defaultDropAction);
            }
            acceptDrop(dropaction);
        }
        return 1;
    }
    return 0;
}


// Set drag type to copy
long FileList::onCmdDragCopy(FXObject* sender, FXSelector sel, void* ptr)
{
    dropaction = DRAG_COPY;
    dropMenuAction = DROP_MENU_NONE;
    return 1;
}


// Set drag type to move
long FileList::onCmdDragMove(FXObject* sender, FXSelector sel, void* ptr)
{
    dropaction = DRAG_MOVE;
    dropMenuAction = DROP_MENU_NONE;
    return 1;
}


// Set drag type to symlink
long FileList::onCmdDragLink(FXObject* sender, FXSelector sel, void* ptr)
{
    dropaction = DRAG_LINK;
    dropMenuAction = DROP_MENU_NONE;
    return 1;
}


// Cancel drag action
long FileList::onCmdDragReject(FXObject* sender, FXSelector sel, void* ptr)
{
    dropaction = DRAG_REJECT;
    dropMenuAction = DROP_MENU_NONE;
    return 1;
}


long FileList::onCmdDragArchive(FXObject*, FXSelector, void*)
{
    dropaction = DRAG_REJECT;
    dropMenuAction = DROP_MENU_ARCHIVE;
    return 1;
}


long FileList::onCmdDragExtract(FXObject*, FXSelector, void*)
{
    dropaction = DRAG_REJECT;
    dropMenuAction = DROP_MENU_EXTRACT;
    return 1;
}


long FileList::onRightBtnPress(FXObject* sender, FXSelector sel, void* ptr)
{
    flushSelectionReduce();
    FXEvent* event = static_cast<FXEvent*>(ptr);
    int index = getItemAt(event->win_x, event->win_y, event->state);
    rightButtonDown = false;
    rightDragStarted = false;

    if ((index >= 0) && items[index]->isEnabled())
    {
        setCurrentItem(index, true);
        if (!isItemSelected(index))
        {
            // Add an unselected item so it can be included in a right-button drag
            selectItem(index, true);
        }
        rightButtonDown = isItemSelected(index) && items[index]->isDraggable() &&
                          (getItemFilename(index) != "..");
    }

    long result = IconList::onRightBtnPress(sender, sel, ptr);
    if (rightButtonDown)
    {
        flags &= ~FLAG_SCROLLING;
        flags |= FLAG_PRESSED | FLAG_TRYDRAG;
    }
    return result;
}


long FileList::onRightBtnRelease(FXObject* sender, FXSelector sel, void* ptr)
{
    if (rightDragStarted)
    {
        ungrab();
        stopAutoScroll();
        flags |= FLAG_UPDATE;
        flags &= ~(FLAG_PRESSED | FLAG_TRYDRAG | FLAG_LASSO | FLAG_DODRAG | FLAG_SCROLLING);
        handle(this, FXSEL(SEL_ENDDRAG, 0), ptr);
        rightButtonDown = false;
        rightDragStarted = false;
        return 1;
    }

    if (rightButtonDown)
    {
        flags &= ~(FLAG_PRESSED | FLAG_TRYDRAG);
    }
    rightButtonDown = false;
    return IconList::onRightBtnRelease(sender, sel, ptr);
}


// Drop the dragged items into a folder, for drops received by another widget (e.g. a tab)
long FileList::dropIntoDirectory(const FXString& pathname, FXDragAction action, void* ptr)
{
    orgdirectory = getDirectory();
    dropdirectory = pathname;
    dropaction = action;
    return onDNDDrop(this, FXSEL(SEL_DND_DROP, 0), ptr);
}


// Handle drag-and-drop drop
long FileList::onDNDDrop(FXObject* sender, FXSelector sel, void* ptr)
{
    if (RemoteDirectory::isServer(directory)) return 0;
    FXuchar* data;
    FXuint len;
    FXbool showdialog = true;
    FXbool waitcursor = false;
    File* f = NULL;
    int ret;

    FXbool ask_before_copy = getApp()->reg().readUnsignedEntry("OPTIONS", "ask_before_copy", true);
    FXbool confirm_dnd = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_drag_and_drop", true);

    // Cancel open up timer
    getApp()->removeTimeout(this, ID_OPEN_TIMER);

    // Stop scrolling
    stopAutoScroll();
    getApp()->removeTimeout(this, ID_DROP_SCROLL_TIMER);

    // Perhaps target wants to deal with it
    if (IconList::onDNDDrop(sender, sel, ptr))
    {
        return 1;
    }

    // Check if control key or shift key were pressed
    FXbool ctrlshiftkey = false;

    if (ptr != NULL)
    {
        FXEvent* event = (FXEvent*)ptr;
        if (event->state & CONTROLMASK)
        {
            ctrlshiftkey = true;
        }
        if (event->state & SHIFTMASK)
        {
            ctrlshiftkey = true;
        }
    }

    // Archive managers offer XdndDirectSave0 instead of a list of existing files
    const FXDragType archiveType = ArchiveDirectory::dragType(getApp());
    const FXbool archiveDrag = offeredDNDType(FROM_DRAGNDROP, archiveType);
    FXbool xdsdrop = !archiveDrag && !offeredDNDType(FROM_DRAGNDROP, urilistType) &&
                     offeredDNDType(FROM_DRAGNDROP, xf_xdsdragtype(getApp()));
    FXbool rightdnd = offeredDNDType(FROM_DRAGNDROP, rightDragType);

    // Get DND data
    // This is done before displaying the popup menu to fix a drag and drop problem
    // with Konqueror and Dolphin file managers
    FXbool dnd = !xdsdrop && getDNDData(FROM_DRAGNDROP, archiveDrag ? archiveType : urilistType, data, len);
    if (dnd)
    {
        FXRESIZE(&data, FXuchar, len + 1);
        data[len] = '\0';
    }
    // Items inside an archive can only be copied out
    const FXbool fromArchive = dnd && (archiveDrag || ArchiveDirectory::containsAny(FXString((const FXchar*)data, len)));
    std::vector<FXString> rightDropPaths;
    if (rightdnd && dnd)
    {
        const char* p = reinterpret_cast<const char*>(data);
        while (*p)
        {
            while (*p == '\r' || *p == '\n') ++p;
            if (!*p) break;
            const char* q = p;
            while (*q && *q != '\r' && *q != '\n') ++q;
            FXString uri(p, q - p);
            FXString path(FXURL::decode(FXURL::fileFromURL(uri)));
            if (!path.empty()) rightDropPaths.push_back(path);
            p = q;
        }
    }

    int xx, yy, index = -1;

    // Display the dnd dialog if the control or shift key were not pressed
    // Direct save drops are always extracted (copied), so there is nothing to choose
    if ((rightdnd || (confirm_dnd && !ctrlshiftkey)) && !xdsdrop && (dnd || !rightdnd))
    {
        // Get item index
        FXuint state;
        getCursorPosition(xx, yy, state);
        index = getItemAt(xx, yy);

        // Display a popup to select the drag type
        dropaction = DRAG_REJECT;
        FXMenuPane menu(this);
        int x, y;
        getRoot()->getCursorPosition(x, y, state);
        new FXMenuCommand(&menu, _("Copy Here"), minicopyicon, this, FileList::ID_DRAG_COPY);
        FXMenuCommand* moveHere = new FXMenuCommand(&menu, _("Move Here"), minimoveicon, this, FileList::ID_DRAG_MOVE);
        FXMenuCommand* linkHere = new FXMenuCommand(&menu, _("Link Here"), minilinktoicon, this, FileList::ID_DRAG_LINK);
        if (fromArchive)
        {
            moveHere->disable();
            linkHere->disable();
        }
        if (rightdnd && !rightDropPaths.empty())
        {
            new FXMenuSeparator(&menu);
            if (rightDropPaths.size() == 1)
            {
                FXString name = FXPath::name(rightDropPaths.front());
                FXString ext1 = name.rafter('.', 1).lower();
                FXString ext2 = name.rafter('.', 2).lower();
                FXbool archive = (ext2 == "tar.gz") || (ext2 == "tar.bz2") || (ext2 == "tar.xz") ||
                                 (ext2 == "tar.zst") || (ext2 == "tar.z") || (ext1 == "tar") ||
                                 (ext1 == "tgz") || (ext1 == "tbz") || (ext1 == "tbz2") ||
                                 (ext1 == "txz") || (ext1 == "tzst") || (ext1 == "taz") ||
                                 (ext1 == "zip") || (ext1 == "7z") || (ext1 == "rar") ||
                                 (ext1 == "lzh") || (ext1 == "ace") || (ext1 == "arj");
                if (archive)
                {
                    FXMenuCommand* extractHere = new FXMenuCommand(&menu, _("Extract Here"), miniarchexticon, this,
                                                                   FileList::ID_DRAG_EXTRACT);
                    if (fromArchive)
                    {
                        extractHere->disable();
                    }
                }
            }
            // Archive tools need real files, so items inside an archive must be copied out first
            FXMenuCommand* createArchive = new FXMenuCommand(&menu, _("Create Archive Here..."), miniarchaddicon,
                                                             this, FileList::ID_DRAG_ARCHIVE);
            if (fromArchive)
            {
                createArchive->disable();
            }
        }
        new FXMenuSeparator(&menu);
        new FXMenuCommand(&menu, _("Cancel"), NULL, this, FileList::ID_DRAG_REJECT);

        xf_windowcolors(&menu);
        menu.create();
        menu.popup(NULL, x, y);
        getApp()->runModalWhileShown(&menu);
    }

    if (prevIndex != -1)
    {
        clearDropHover();
    }
    // Restore original directory
    setDirectory(orgdirectory);

    if (dropMenuAction != DROP_MENU_NONE)
    {
        DropMenuAction action = dropMenuAction;
        dropMenuAction = DROP_MENU_NONE;
        if (dnd)
        {
            FileDropRequest request;
            request.targetDirectory = dropdirectory;
            request.sources = rightDropPaths;
            FXSelector command = (action == DROP_MENU_ARCHIVE) ? FilePanel::ID_DROP_CREATE_ARCHIVE :
                                                                  FilePanel::ID_DROP_EXTRACT_ARCHIVE;
            if (getTarget() && getTarget()->tryHandle(this, FXSEL(SEL_COMMAND, command), &request))
            {
                FXFREE(&data);
            }
            else
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Unable to perform this drop operation"));
                FXFREE(&data);
            }
        }
        return 1;
    }

    if (xdsdrop)
    {
        FXuint time = (ptr != NULL) ? ((FXEvent*)ptr)->time : 0;
        ret = xf_xdsdrop(this, dropdirectory, time);
        if (ret == XDS_DROP_TIMEOUT)
        {
            MessageBox::information(this, BOX_OK, _("Information"),
                                    _("The source application is still saving the dropped items.\nThey will appear when it has finished."));
        }
        else if (ret == XDS_DROP_ERROR)
        {
            MessageBox::error(this, BOX_OK, _("Error"),
                              _("The dropped items could not be saved in:\n%s"), dropdirectory.text());
        }
        handle(this, FXSEL(SEL_COMMAND, ID_REFRESH), NULL);
        return 1;
    }

    // Get uri-list of files being dropped
    if (dnd) // See comment upper
    {
        FXRESIZE(&data, FXuchar, len + 1);
        data[len] = '\0';
        char* p, * q;
        p = q = (char*)data;

        // Number of selected items
        FXString buf = p;
        int num = buf.contains('\n') + 1;

        // Possibly correct the number of selected items
        // because sometimes there is another '\n' at the end of the string
        int pos = buf.rfind('\n');
        if (pos == buf.length() - 1)
        {
            num = num - 1;
        }

        if (fromArchive && dropaction == DRAG_LINK)
        {
            MessageBox::error(this, BOX_OK, _("Error"),
                              _("Archive folders are read-only. Their items can only be copied."));
            dropFinished(DRAG_REJECT);
            FXFREE(&data);
            return 0;
        }
        if (fromArchive && dropaction == DRAG_MOVE)
        {
            dropaction = DRAG_COPY;
        }
        if ((dropaction == DRAG_COPY || dropaction == DRAG_MOVE) && xf_hasTransferStarter())
        {
            FXbool confirm = (!confirm_dnd || ctrlshiftkey) && ask_before_copy && showdialog;
            FXbool started = xf_startDroppedTransfer(this, dropaction == DRAG_COPY ? COPY : MOVE,
                                                     buf, dropdirectory, confirm);
            // The worker removes moved sources only after copying; the drag source must not delete them.
            dropFinished(started ? DRAG_COPY : DRAG_REJECT);
            FXFREE(&data);
            return started ? 1 : 0;
        }

        // File object
        if (dropaction == DRAG_COPY)
        {
            f = new File(this, _("Copy Files"), COPY, num);
            f->create();
        }
        else if (dropaction == DRAG_MOVE)
        {
            f = new File(this, _("Move Files"), MOVE, num);
            f->create();
        }
        else if (dropaction == DRAG_LINK)
        {
            f = new File(this, _("Symlink Files"), SYMLINK, num);
            f->create();
        }
        else
        {
            // Deselect item
            if (index >= 0)
            {
                deselectItem(index);
            }
            FXFREE(&data);
            return 0;
        }

        // Target directory
        FXString targetdir = dropdirectory;

        // Get total source size
        FXString hsourcesize;
        FXulong sourcesize = 0, tstart = 0;

        if (dropaction == DRAG_COPY || dropaction == DRAG_MOVE)
        {
            hsourcesize = f->sourcesize(buf, &sourcesize, true);
            tstart = xf_getcurrenttime();

            // If action is cancelled in progress dialog
            if (f->isCancelled())
            {
                f->hideProgressDialog();
                if (dropaction == DRAG_COPY)
                {
                    MessageBox::warning(this, BOX_OK, _("Warning"), _("Copy file operation cancelled!"));
                }
                else
                {
                    MessageBox::warning(this, BOX_OK, _("Warning"), _("Move file operation cancelled!"));
                }
                goto out;
            }
        }

        // Process sources
        while (*p)
        {
            while (*q && *q != '\r')
            {
                q++;
            }
            FXString url(p, q - p);
            FXString source(FXURL::decode(FXURL::fileFromURL(url)));
            FXString target(targetdir);
            FXString sourcedir = FXPath::directory(source);

            // File operation dialog, if needed
            if (((!confirm_dnd) | ctrlshiftkey) & ask_before_copy & showdialog)
            {
                f->hideProgressDialog();
                
                FXIcon* icon = NULL;
                FXString title, message;
                if (dropaction == DRAG_COPY)
                {
                    title = _("Copy");
                    icon = bigcopyicon;
                    if (num == 1)
                    {
                        message = title + source;
                    }
                    else
                    {
                        message.format(_("Copy %s files/folders from: %s"), FXStringVal(num).text(),
                                       sourcedir.text());
                    }
                }
                else if (dropaction == DRAG_MOVE)
                {
                    title = _("Move");
                    icon = bigmoveicon;
                    if (num == 1)
                    {
                        message = title + source;
                    }
                    else
                    {
                        message.format(_("Move %s files/folders from: %s"), FXStringVal(num).text(),
                                       sourcedir.text());
                    }
                }
                else if ((dropaction == DRAG_LINK) && (num == 1))
                {
                    title = _("Symlink");
                    icon = biglinktoicon;
                    message = title + source;
                }

                InputDialog* dialog = new InputDialog(this, targetdir, message, title, _("To:"), icon);
                dialog->CursorEnd();
                int rc = dialog->execute();
                target = dialog->getText();
                target = xf_filepath(target);

                if (num > 1)
                {
                    showdialog = false;
                }
                delete dialog;
                if (!rc)
                {
                    delete f;
                    return 0;
                }
            }

            f->showProgressDialog();
            getApp()->beginWaitCursor();
            waitcursor = true;

            // Move the source file
            if (dropaction == DRAG_MOVE)
            {

                // If target file is located at trash location, also create the corresponding trashinfo file
                // Do it silently and don't report any error if it fails
                FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
                if (use_trash_can && (FXPath::directory(target) == trashfileslocation))
                {
                    // Trash files path name
                    FXString trashpathname = xf_create_trashpathname(source, trashfileslocation);

                    // Adjust target name to get the _N suffix if any
                    FXString trashtarget = FXPath::directory(target) + PATHSEPSTRING + FXPath::name(trashpathname);

                    // Create trashinfo file
                    xf_create_trashinfo(source, trashpathname, trashfileslocation, trashinfolocation);

                    // Move source to trash target
                    ret = f->fmove(source, trashtarget, hsourcesize, sourcesize, tstart);
                }
                // Move source to target
                else
                {
                    ret = f->fmove(source, target, hsourcesize, sourcesize, tstart);
                }

                // If source file is located at trash location, try to also remove the corresponding
                // trashinfo file if it exists
                // Do it silently and don't report any error if it fails
                if (use_trash_can && ret && (source.left(trashfileslocation.length()) == trashfileslocation))
                {
                    xf_cleanuptrashinfo(source);
                }

                // An error has occurred
                if ((ret == 0) && !f->isCancelled())
                {
                    f->hideProgressDialog();
                    MessageBox::error(this, BOX_OK, _("Error"),
                                      _("An error has occurred during the move file operation!"));
                    break;
                }

                // If action is cancelled in progress dialog
                if (f->isCancelled())
                {
                    f->hideProgressDialog();
                    MessageBox::warning(this, BOX_OK, _("Warning"), _("Move file operation cancelled!"));
                    break;
                }
            }
            // Copy the source file
            else if (dropaction == DRAG_COPY)
            {
                // If target file is located at trash location, also create the corresponding trashinfo file
                // Do it silently and don't report any error if it fails
                FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
                if (use_trash_can && (FXPath::directory(target) == trashfileslocation))
                {
                    // Trash files path name
                    FXString trashpathname = xf_create_trashpathname(source, trashfileslocation);

                    // Adjust target name to get the _N suffix if any
                    FXString trashtarget = FXPath::directory(target) + PATHSEPSTRING + FXPath::name(trashpathname);

                    // Create trashinfo file
                    xf_create_trashinfo(source, trashpathname, trashfileslocation, trashinfolocation);

                    // Copy source to trash target
                    ret = f->copy(source, trashtarget, hsourcesize, sourcesize, tstart);
                }
                // Copy source to target
                else
                {
                    ret = f->copy(source, target, hsourcesize, sourcesize, tstart);
                }

                // An error has occurred
                if ((ret == 0) && !f->isCancelled())
                {
                    f->hideProgressDialog();
                    MessageBox::error(this, BOX_OK, _("Error"),
                                      _("An error has occurred during the copy file operation!"));
                    break;
                }

                // If action is cancelled in progress dialog
                if (f->isCancelled())
                {
                    f->hideProgressDialog();
                    MessageBox::warning(this, BOX_OK, _("Warning"), _("Copy file operation cancelled!"));
                    break;
                }
            }
            // Link the source file (no progress dialog in this case)
            else if (dropaction == DRAG_LINK)
            {
                // Link file
                f->symlink(source, target);
            }
            if (*q == '\r')
            {
                q += 2;
            }
            p = q;

            getApp()->endWaitCursor();
            waitcursor = false;
        }
out:
        if (waitcursor)
        {
            getApp()->endWaitCursor();
        }
        delete f;
        FXFREE(&data);
        return 1;
    }

    return 0;
}


// Somebody wants our dragged data
long FileList::onDNDRequest(FXObject* sender, FXSelector sel, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    FXuchar* data;
    FXuint len;

    if (rightDragStarted && event->target == rightDragType)
    {
        const FXuchar marker = 1;
        FXMEMDUP(&data, &marker, FXuchar, 1);
        setDNDData(FROM_DRAGNDROP, event->target, data, 1);
        return 1;
    }

    // Perhaps the target wants to supply its own data
    if (IconList::onDNDRequest(sender, sel, ptr))
    {
        return 1;
    }

    // Return list of filenames as a uri-list
    if (event->target == dragFileType)
    {
        if (!dragfiles.empty())
        {
            len = dragfiles.length();
            FXMEMDUP(&data, dragfiles.text(), FXuchar, len);
            setDNDData(FROM_DRAGNDROP, event->target, data, len);
        }
        return 1;
    }

    // Delete selected files
    if (event->target == deleteType)
    {
        return 1;
    }

    return 0;
}


// Start a drag operation
long FileList::onBeginDrag(FXObject* sender, FXSelector sel, void* ptr)
{
    if (RemoteDirectory::isServer(directory)) return 0;

    if (IconList::onBeginDrag(sender, sel, ptr))
    {
        return 1;
    }
    dragfiles.clear();
    for (int i = 0; i < getNumItems(); ++i)
    {
        if (!isItemSelected(i)) continue;
        if (getItemFilename(i) == "..") deselectItem(i);
        else
        {
            dragfiles += ::xf_filetouri(getItemFullPathname(i));
            dragfiles += "\r\n";
        }
    }
    if (dragfiles.empty()) return 0;
    dragFileType = ArchiveDirectory::containsAny(dragfiles) ? ArchiveDirectory::dragType(getApp()) : urilistType;
    FXbool rightDrag = rightButtonDown;
    FXDragType rightDragTypes[] = { dragFileType, rightDragType };
    rightDragStarted = rightDrag;
    FXbool started = rightDrag ? beginDrag(rightDragTypes, ARRAYNUMBER(rightDragTypes)) :
                                 beginDrag(rightDragTypes, 1);
    if (started)
    {
        xf_keepdraggrab(this);
        return 1;
    }
    dragfiles.clear();
    dragFileType = 0;
    rightDragStarted = false;
    return 0;
}


// End drag operation
long FileList::onEndDrag(FXObject* sender, FXSelector sel, void* ptr)
{
    if (IconList::onEndDrag(sender, sel, ptr))
    {
        return 1;
    }
    FXint rootx, rooty;
    FXuint buttons;
    getRoot()->getCursorPosition(rootx, rooty, buttons);
    if (!getApp()->findWindowAt(rootx, rooty))
    {
        appLog(APP_LOG_UI, "drag-to-other-program",
               didAccept() == DRAG_REJECT ? "rejected by the target program" : "accepted by the target program");
    }
    endDrag((didAccept() != DRAG_REJECT));
    setDragCursor(getDefaultCursor());
    dragfiles = FXString::null;
    dragFileType = 0;
    return 1;
}


// Dragged stuff around
long FileList::onDragged(FXObject* sender, FXSelector sel, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    FXDragAction action;

    if (IconList::onDragged(sender, sel, ptr))
    {
        return 1;
    }
    action = DRAG_MOVE;

    if (event->state & CONTROLMASK)
    {
        action = DRAG_COPY;
    }
    if (event->state & SHIFTMASK)
    {
        action = DRAG_MOVE;
    }
    if ((event->state & CONTROLMASK) && (event->state & SHIFTMASK))
    {
        action = DRAG_LINK;
    }

    // If source directory is read-only, convert move action to copy
    if (!xf_iswritable(getDirectory()) && (action == DRAG_MOVE))
    {
        action = DRAG_COPY;
    }

    action = xf_dragaction(getApp(), event->root_x, event->root_y, action);
    if (dragFileType == ArchiveDirectory::dragType(getApp())) action = DRAG_COPY;
    handleDrag(event->root_x, event->root_y, action);
    if (didAccept() != DRAG_REJECT)
    {
        action = didAccept();
        if (action == DRAG_MOVE)
        {
            setDragCursor(getApp()->getDefaultCursor(DEF_DNDMOVE_CURSOR));
        }
        else if (action == DRAG_LINK)
        {
            setDragCursor(getApp()->getDefaultCursor(DEF_DNDLINK_CURSOR));
        }
        else
        {
            setDragCursor(getApp()->getDefaultCursor(DEF_DNDCOPY_CURSOR));
        }
    }
    else
    {
        setDragCursor(getApp()->getDefaultCursor(DEF_DNDSTOP_CURSOR));
    }
    return 1;
}


// Toggle hidden files display
long FileList::onCmdToggleHidden(FXObject*, FXSelector, void*)
{
    showHiddenFiles(!shownHiddenFiles());
    return 1;
}


// Close filter
long FileList::onCmdCloseFilter(FXObject*, FXSelector, void*)
{
    setPattern("*");
    onCmdRefresh(0, 0, 0);

    return 1;
}


// Toggle thumbnails display
long FileList::onCmdToggleThumbnails(FXObject*, FXSelector, void*)
{
    setViewMode(displaythumbnails ? VIEW_ICONS : VIEW_THUMBNAILS);
    return 1;
}


long FileList::onCmdToggleThumbnailView(FXObject*, FXSelector, void*)
{
    setViewMode(VIEW_THUMBNAILS);
    return 1;
}


// Update toggle thumbnails button
long FileList::onUpdToggleThumbnails(FXObject* sender, FXSelector, void*)
{
    if (shownThumbnails())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_CHECK), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);
    }
    return 1;
}


long FileList::onUpdToggleThumbnailView(FXObject* sender, FXSelector, void*)
{
    if (shownThumbnails() && (getListStyle() & ICONLIST_BIG_ICONS))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_CHECK), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);
    }
    return 1;
}


// Choosing a size makes it the zoom baseline, and the zoom factor in use is kept (owner's specification)
long FileList::onCmdThumbnailSize(FXObject*, FXSelector sel, void*)
{
    setThumbnailSize(thumbnailPresetSize(sel));
    return 1;
}


long FileList::onUpdThumbnailSize(FXObject* sender, FXSelector sel, void*)
{
    const FXbool checked = thumbnailSize() == thumbnailPresetSize(sel);
    sender->handle(this, FXSEL(SEL_COMMAND, checked ? ID_CHECK : ID_UNCHECK), NULL);
    return 1;
}


// Update toggle hidden files button
long FileList::onUpdToggleHidden(FXObject* sender, FXSelector, void*)
{
    if (shownHiddenFiles())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_CHECK), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);
    }
    return 1;
}


// Show hidden files
long FileList::onCmdShowHidden(FXObject*, FXSelector, void*)
{
    showHiddenFiles(true);
    return 1;
}


// Update show hidden files widget
long FileList::onUpdShowHidden(FXObject* sender, FXSelector, void*)
{
    if (shownHiddenFiles())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_CHECK), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);
    }
    return 1;
}


// Hide hidden files
long FileList::onCmdHideHidden(FXObject*, FXSelector, void*)
{
    showHiddenFiles(false);
    return 1;
}


// Update hide hidden files widget
long FileList::onUpdHideHidden(FXObject* sender, FXSelector, void*)
{
    if (!shownHiddenFiles())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_CHECK), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);
    }
    return 1;
}


// Move up one level
long FileList::onCmdDirectoryUp(FXObject*, FXSelector, void*)
{
    if (RemoteDirectory::isServer(directory))
    {
        const FXString parent = RemoteDirectory::mediaParent(directory);
        if (!parent.empty())
        {
            setFocus();
            setDirectory(parent, true, directory);
        }
        return 1;
    }
    setFocus();
    setDirectory(FXPath::upLevel(directory), true, directory);
    return 1;
}


// Determine if we can still go up more
long FileList::onUpdDirectoryUp(FXObject* sender, FXSelector, void* ptr)
{
    FXuint msg = (RemoteDirectory::isServer(directory) ? RemoteDirectory::mediaParent(directory).empty() :
                  FXPath::isTopDirectory(directory)) ? ID_DISABLE : ID_ENABLE;

    sender->handle(this, FXSEL(SEL_COMMAND, msg), ptr);
    return 1;
}


// Change pattern
long FileList::onCmdSetPattern(FXObject*, FXSelector, void* ptr)
{
    if (!ptr)
    {
        return 0;
    }
    setPattern((const char*)ptr);
    return 1;
}


// Update pattern
long FileList::onUpdSetPattern(FXObject* sender, FXSelector, void*)
{
    sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_SETVALUE), (void*)pattern.text());
    return 1;
}


// Sort by name
long FileList::onCmdSortByName(FXObject*, FXSelector, void*)
{
    name_index = getHeaderIndex(ID_COL_NAME);

    if (dirsfirst == false)
    {
        if (getIgnoreCase() == true)
        {
            sortfunc = (sortfunc == ascendingCaseMix) ? descendingCaseMix : ascendingCaseMix;
        }
        else
        {
            sortfunc = (sortfunc == ascendingMix) ? descendingMix : ascendingMix;
        }
    }
    else
    {
        if (getIgnoreCase() == true)
        {
            sortfunc = (sortfunc == ascendingCase) ? descendingCase : ascendingCase;
        }
        else
        {
            sortfunc = (sortfunc == ascending) ? descending : ascending;
        }
    }
    setSortHeader(name_index);
    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortByName(FXObject* sender, FXSelector, void*)
{
    name_index = getHeaderIndex(ID_COL_NAME);

    sender->handle(this,
                   (sortfunc == ascending || sortfunc == descending || sortfunc == ascendingCase ||
                    sortfunc == descendingCase || sortfunc == ascendingMix || sortfunc == descendingMix ||
                    sortfunc == ascendingCaseMix || sortfunc == descendingCaseMix) ?
                    FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);
    return 1;
}


// Sort by directory name (for search list)
long FileList::onCmdSortByDirName(FXObject*, FXSelector, void*)
{
    dirname_index = getHeaderIndex(ID_COL_DIRNAME);

    if (dirsfirst == false)
    {
        if (getIgnoreCase() == true)
        {
            sortfunc = (sortfunc == ascendingDirCaseMix) ? descendingDirCaseMix : ascendingDirCaseMix;
        }
        else
        {
            sortfunc = (sortfunc == ascendingDirMix) ? descendingDirMix : ascendingDirMix;
        }
    }
    else
    {
        if (getIgnoreCase() == true)
        {
            sortfunc = (sortfunc == ascendingDirCase) ? descendingDirCase : ascendingDirCase;
        }
        else
        {
            sortfunc = (sortfunc == ascendingDir) ? descendingDir : ascendingDir;
        }
    }

    setSortHeader(dirname_index);

    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortByDirName(FXObject* sender, FXSelector, void*)
{
    dirname_index = getHeaderIndex(ID_COL_DIRNAME);

    sender->handle(this, (sortfunc == ascendingDir || sortfunc == descendingDir || sortfunc == ascendingDirCase ||
                          sortfunc == descendingDirCase || sortfunc == ascendingDirMix ||
                          sortfunc == descendingDirMix || sortfunc == ascendingDirCaseMix ||
                          sortfunc == descendingDirCaseMix) ?
                          FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);
    return 1;
}


// Sort by type
long FileList::onCmdSortByType(FXObject*, FXSelector, void*)
{
    type_index = getHeaderIndex(ID_COL_TYPE);

    if (dirsfirst == false)
    {
        sortfunc = (sortfunc == ascendingTypeMix) ? descendingTypeMix : ascendingTypeMix;
    }
    else
    {
        sortfunc = (sortfunc == ascendingType) ? descendingType : ascendingType;
    }

    setSortHeader(type_index);

    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortByType(FXObject* sender, FXSelector, void*)
{
    type_index = getHeaderIndex(ID_COL_TYPE);

    sender->handle(this, (sortfunc == ascendingType || sortfunc == descendingType || sortfunc == ascendingTypeMix ||
                          sortfunc == descendingTypeMix) ?
                          FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);

    FXbool isShown = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_type", 1);

    if (isShown)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Sort by size
long FileList::onCmdSortBySize(FXObject*, FXSelector, void*)
{
    size_index = getHeaderIndex(ID_COL_SIZE);

    if (dirsfirst == false)
    {
        sortfunc = (sortfunc == ascendingSizeMix) ? descendingSizeMix : ascendingSizeMix;
    }
    else
    {
        sortfunc = (sortfunc == ascendingSize) ? descendingSize : ascendingSize;
    }

    setSortHeader(size_index);

    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortBySize(FXObject* sender, FXSelector, void*)
{
    size_index = getHeaderIndex(ID_COL_SIZE);

    sender->handle(this, (sortfunc == ascendingSize || sortfunc == descendingSize || sortfunc == ascendingSizeMix ||
                          sortfunc == descendingSizeMix) ?
                          FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);

    FXbool isShown = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_size", 1);

    if (isShown)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Sort by ext
long FileList::onCmdSortByExt(FXObject*, FXSelector, void*)
{
    ext_index = getHeaderIndex(ID_COL_EXT);

    if (dirsfirst == false)
    {
        sortfunc = (sortfunc == ascendingExtMix) ? descendingExtMix : ascendingExtMix;
    }
    else
    {
        sortfunc = (sortfunc == ascendingExt) ? descendingExt : ascendingExt;
    }

    setSortHeader(ext_index);

    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortByExt(FXObject* sender, FXSelector, void*)
{
    ext_index = getHeaderIndex(ID_COL_EXT);

    sender->handle(this, (sortfunc == ascendingExt || sortfunc == descendingExt || sortfunc == ascendingExtMix ||
                          sortfunc == descendingExtMix) ?
                          FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);

    FXbool isShown = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_ext", 1);

    if (isShown)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Sort by original path
long FileList::onCmdSortByOrigpath(FXObject*, FXSelector, void*)
{
    origpath_index = getHeaderIndex(ID_COL_ORIGPATH);

    if (dirsfirst == false)
    {
        if (getIgnoreCase() == true)
        {
            sortfunc = (sortfunc == ascendingOrigpathCaseMix) ? descendingOrigpathCaseMix : ascendingOrigpathCaseMix;
        }
        else
        {
            sortfunc = (sortfunc == ascendingOrigpathMix) ? descendingOrigpathMix : ascendingOrigpathMix;
        }
    }
    else
    {
        if (getIgnoreCase() == true)
        {
            sortfunc = (sortfunc == ascendingOrigpathCase) ? descendingOrigpathCase : ascendingOrigpathCase;
        }
        else
        {
            sortfunc = (sortfunc == ascendingOrigpath) ? descendingOrigpath : ascendingOrigpath;
        }
    }

    setSortHeader(origpath_index);

    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortByOrigpath(FXObject* sender, FXSelector, void*)
{
    origpath_index = getHeaderIndex(ID_COL_ORIGPATH);

    sender->handle(this, (sortfunc == ascendingOrigpath || sortfunc == descendingOrigpath ||
                   sortfunc == ascendingOrigpathCase || sortfunc == descendingOrigpathCase ||
                   sortfunc == ascendingOrigpathMix || sortfunc == descendingOrigpathMix ||
                   sortfunc == ascendingOrigpathCaseMix || sortfunc == descendingOrigpathCaseMix) ?
                   FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);

    if (!(options & FILELIST_SEARCH) && inTrash)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Sort by deletion date
long FileList::onCmdSortByDeldate(FXObject*, FXSelector, void*)
{
    deldate_index = getHeaderIndex(ID_COL_DELDATE);

    if (dirsfirst == false)
    {
        sortfunc = (sortfunc == ascendingDeldateMix) ? descendingDeldateMix : ascendingDeldateMix;
    }
    else
    {
        sortfunc = (sortfunc == ascendingDeldate) ? descendingDeldate : ascendingDeldate;
    }

    setSortHeader(deldate_index);

    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortByDeldate(FXObject* sender, FXSelector, void*)
{
    deldate_index = getHeaderIndex(ID_COL_DELDATE);

    sender->handle(this, (sortfunc == ascendingDeldate || sortfunc == descendingDeldate ||
                   sortfunc == ascendingDeldateMix || sortfunc == descendingDeldateMix) ?
                   FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);

    if (!(options & FILELIST_SEARCH) && inTrash)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Sort by date
long FileList::onCmdSortByDate(FXObject*, FXSelector, void*)
{
    date_index = getHeaderIndex(ID_COL_DATE);
    if (dirsfirst == false)
    {
        sortfunc = (sortfunc == ascendingDateMix) ? descendingDateMix : ascendingDateMix;
    }
    else
    {
        sortfunc = (sortfunc == ascendingDate) ? descendingDate : ascendingDate;
    }

    setSortHeader(date_index);

    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortByDate(FXObject* sender, FXSelector, void*)
{
    date_index = getHeaderIndex(ID_COL_DATE);

    sender->handle(this, (sortfunc == ascendingDate || sortfunc == descendingDate ||
                   sortfunc == ascendingDateMix || sortfunc == descendingDateMix) ?
                   FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);

    FXbool isShown = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_date", 1);

    if (isShown)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Sort by user
long FileList::onCmdSortByUser(FXObject*, FXSelector, void*)
{
    user_index = getHeaderIndex(ID_COL_USER);

    if (dirsfirst == false)
    {
        sortfunc = (sortfunc == ascendingUserMix) ? descendingUserMix : ascendingUserMix;
    }
    else
    {
        sortfunc = (sortfunc == ascendingUser) ? descendingUser : ascendingUser;
    }

    setSortHeader(user_index);

    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortByUser(FXObject* sender, FXSelector, void*)
{
    user_index = getHeaderIndex(ID_COL_USER);

    sender->handle(this, (sortfunc == ascendingUser || sortfunc == descendingUser ||
                   sortfunc == ascendingUserMix || sortfunc == descendingUserMix) ?
                   FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);

    FXbool isShown = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_user", 1);

    if (isShown)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Sort by group
long FileList::onCmdSortByGroup(FXObject*, FXSelector, void*)
{
    group_index = getHeaderIndex(ID_COL_GROUP);

    if (dirsfirst == false)
    {
        sortfunc = (sortfunc == ascendingGroupMix) ? descendingGroupMix : ascendingGroupMix;
    }
    else
    {
        sortfunc = (sortfunc == ascendingGroup) ? descendingGroup : ascendingGroup;
    }

    setSortHeader(group_index);

    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortByGroup(FXObject* sender, FXSelector, void*)
{
    group_index = getHeaderIndex(ID_COL_GROUP);

    sender->handle(this, (sortfunc == ascendingGroup || sortfunc == descendingGroup ||
                   sortfunc == ascendingGroupMix || sortfunc == descendingGroupMix) ?
                   FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);

    FXbool isShown = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_group", 1);

    if (isShown)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Sort by permissions
long FileList::onCmdSortByPerms(FXObject*, FXSelector, void*)
{
    perms_index = getHeaderIndex(ID_COL_PERMS);

    if (dirsfirst == false)
    {
        sortfunc = (sortfunc == ascendingPermsMix) ? descendingPermsMix : ascendingPermsMix;
    }
    else
    {
        sortfunc = (sortfunc == ascendingPerms) ? descendingPerms : ascendingPerms;
    }

    setSortHeader(perms_index);

    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortByPerms(FXObject* sender, FXSelector, void*)
{
    perms_index = getHeaderIndex(ID_COL_PERMS);

    sender->handle(this, (sortfunc == ascendingPerms || sortfunc == descendingPerms ||
                   sortfunc == ascendingPermsMix || sortfunc == descendingPermsMix) ?
                   FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);

    FXbool isShown = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_perms", 1);

    if (isShown)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    return 1;
}


// Sort by link
long FileList::onCmdSortByLink(FXObject*, FXSelector, void*)
{
    link_index = getHeaderIndex(ID_COL_LINK);

    if (dirsfirst == false)
    {
        if (getIgnoreCase() == true)
        {
            sortfunc = (sortfunc == ascendingLinkCaseMix) ? descendingLinkCaseMix : ascendingLinkCaseMix;
        }
        else
        {
            sortfunc = (sortfunc == ascendingLinkMix) ? descendingLinkMix : ascendingLinkMix;
        }
    }
    else
    {
        if (getIgnoreCase() == true)
        {
            sortfunc = (sortfunc == ascendingLinkCase) ? descendingLinkCase : ascendingLinkCase;
        }
        else
        {
            sortfunc = (sortfunc == ascendingLink) ? descendingLink : ascendingLink;
        }
    }

    setSortHeader(link_index);

    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortByLink(FXObject* sender, FXSelector, void*)
{
    link_index = getHeaderIndex(ID_COL_LINK);

    sender->handle(this, (sortfunc == ascendingLink || sortfunc == descendingLink ||
                   sortfunc == ascendingLinkCase || sortfunc == descendingLinkCase ||
                   sortfunc == ascendingLinkMix || sortfunc == descendingLinkMix ||
                   sortfunc == ascendingLinkCaseMix || sortfunc == descendingLinkCaseMix) ?
                   FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK), NULL);

    FXbool isShown = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_link", 1);

    if (isShown)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Reverse sort order
long FileList::onCmdSortReverse(FXObject*, FXSelector, void*)
{
    if (sortfunc == ascending)
    {
        sortfunc = descending;
    }
    else if (sortfunc == ascendingMix)
    {
        sortfunc = descendingMix;
    }
    else if (sortfunc == descending)
    {
        sortfunc = ascending;
    }
    else if (sortfunc == descendingMix)
    {
        sortfunc = ascendingMix;
    }
    else if (sortfunc == ascendingCase)
    {
        sortfunc = descendingCase;
    }
    else if (sortfunc == ascendingCaseMix)
    {
        sortfunc = descendingCaseMix;
    }
    else if (sortfunc == descendingCase)
    {
        sortfunc = ascendingCase;
    }
    else if (sortfunc == descendingCaseMix)
    {
        sortfunc = ascendingCaseMix;
    }
    else if (sortfunc == ascendingType)
    {
        sortfunc = descendingType;
    }
    else if (sortfunc == ascendingTypeMix)
    {
        sortfunc = descendingTypeMix;
    }
    else if (sortfunc == descendingType)
    {
        sortfunc = ascendingType;
    }
    else if (sortfunc == descendingTypeMix)
    {
        sortfunc = ascendingTypeMix;
    }
    else if (sortfunc == ascendingExt)
    {
        sortfunc = descendingExt;
    }
    else if (sortfunc == ascendingExtMix)
    {
        sortfunc = descendingExtMix;
    }
    else if (sortfunc == descendingExt)
    {
        sortfunc = ascendingExt;
    }
    else if (sortfunc == descendingExtMix)
    {
        sortfunc = ascendingExtMix;
    }
    else if (sortfunc == ascendingSize)
    {
        sortfunc = descendingSize;
    }
    else if (sortfunc == ascendingSizeMix)
    {
        sortfunc = descendingSizeMix;
    }
    else if (sortfunc == descendingSize)
    {
        sortfunc = ascendingSize;
    }
    else if (sortfunc == descendingSizeMix)
    {
        sortfunc = ascendingSizeMix;
    }
    else if (sortfunc == ascendingDate)
    {
        sortfunc = descendingDate;
    }
    else if (sortfunc == ascendingDateMix)
    {
        sortfunc = descendingDateMix;
    }
    else if (sortfunc == descendingDate)
    {
        sortfunc = ascendingDate;
    }
    else if (sortfunc == descendingDateMix)
    {
        sortfunc = ascendingDateMix;
    }
    else if (sortfunc == ascendingUser)
    {
        sortfunc = descendingUser;
    }
    else if (sortfunc == ascendingUserMix)
    {
        sortfunc = descendingUserMix;
    }
    else if (sortfunc == descendingUser)
    {
        sortfunc = ascendingUser;
    }
    else if (sortfunc == descendingUserMix)
    {
        sortfunc = ascendingUserMix;
    }
    else if (sortfunc == ascendingGroup)
    {
        sortfunc = descendingGroup;
    }
    else if (sortfunc == ascendingGroupMix)
    {
        sortfunc = descendingGroupMix;
    }
    else if (sortfunc == descendingGroup)
    {
        sortfunc = ascendingGroup;
    }
    else if (sortfunc == descendingGroupMix)
    {
        sortfunc = ascendingGroupMix;
    }
    else if (sortfunc == ascendingPerms)
    {
        sortfunc = descendingPerms;
    }
    else if (sortfunc == ascendingPermsMix)
    {
        sortfunc = descendingPermsMix;
    }
    else if (sortfunc == descendingPerms)
    {
        sortfunc = ascendingPerms;
    }
    else if (sortfunc == descendingPermsMix)
    {
        sortfunc = ascendingPermsMix;
    }
    else if (sortfunc == ascendingLink)
    {
        sortfunc = descendingLink;
    }
    else if (sortfunc == ascendingLinkMix)
    {
        sortfunc = descendingLinkMix;
    }
    else if (sortfunc == descendingLink)
    {
        sortfunc = ascendingLink;
    }
    else if (sortfunc == descendingLinkMix)
    {
        sortfunc = ascendingLinkMix;
    }
    else if (sortfunc == ascendingLinkCase)
    {
        sortfunc = descendingLinkCase;
    }
    else if (sortfunc == ascendingLinkCaseMix)
    {
        sortfunc = descendingLinkCaseMix;
    }
    else if (sortfunc == descendingLinkCase)
    {
        sortfunc = ascendingLinkCase;
    }
    else if (sortfunc == descendingLinkCaseMix)
    {
        sortfunc = ascendingLinkCaseMix;
    }
    else if (sortfunc == ascendingDir)
    {
        sortfunc = descendingDir;
    }
    else if (sortfunc == ascendingDirMix)
    {
        sortfunc = descendingDirMix;
    }
    else if (sortfunc == descendingDir)
    {
        sortfunc = ascendingDir;
    }
    else if (sortfunc == descendingDirMix)
    {
        sortfunc = ascendingDirMix;
    }
    else if (sortfunc == ascendingDirCase)
    {
        sortfunc = descendingDirCase;
    }
    else if (sortfunc == ascendingDirCaseMix)
    {
        sortfunc = descendingDirCaseMix;
    }
    else if (sortfunc == descendingDirCase)
    {
        sortfunc = ascendingDirCase;
    }
    else if (sortfunc == descendingDirCaseMix)
    {
        sortfunc = ascendingDirCaseMix;
    }
    else if (sortfunc == ascendingOrigpathCase)
    {
        sortfunc = descendingOrigpathCase;
    }
    else if (sortfunc == ascendingOrigpathCaseMix)
    {
        sortfunc = descendingOrigpathCaseMix;
    }
    else if (sortfunc == descendingOrigpathCase)
    {
        sortfunc = ascendingOrigpathCase;
    }
    else if (sortfunc == descendingOrigpathCaseMix)
    {
        sortfunc = ascendingOrigpathCaseMix;
    }
    else if (sortfunc == ascendingDeldate)
    {
        sortfunc = descendingDeldate;
    }
    else if (sortfunc == ascendingDeldateMix)
    {
        sortfunc = descendingDeldateMix;
    }
    else if (sortfunc == descendingDeldate)
    {
        sortfunc = ascendingDeldate;
    }
    else if (sortfunc == descendingDeldateMix)
    {
        sortfunc = ascendingDeldateMix;
    }

    refreshSort();
    return 1;
}


// Update sender
long FileList::onUpdSortReverse(FXObject* sender, FXSelector, void*)
{
    FXSelector selector = FXSEL(SEL_COMMAND, ID_UNCHECK);

    if (sortfunc == descending)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingCase)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingCaseMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingType)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingTypeMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingExt)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingExtMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingSize)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingSizeMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingDate)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingDateMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingUser)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingUserMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingGroup)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingGroupMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingPerms)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingPermsMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingLink)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingLinkMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingLinkCase)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingLinkCaseMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingDir)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingDirMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingDirCase)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingDirCaseMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingOrigpath)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingOrigpathMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingOrigpathCase)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingOrigpathCaseMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingDeldate)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }
    else if (sortfunc == descendingDeldateMix)
    {
        selector = FXSEL(SEL_COMMAND, ID_CHECK);
    }

    sender->handle(this, selector, NULL);

    return 1;
}


// Toggle case sensitivity
long FileList::onCmdSortCase(FXObject*, FXSelector, void*)
{
    setIgnoreCase(!getIgnoreCase());
    if (dirsfirst == false)
    {
        if (getIgnoreCase() == true)
        {
            if ((sortfunc == ascending) || (sortfunc == ascendingMix) ||
                (sortfunc == ascendingCase))
            {
                sortfunc = ascendingCaseMix;
            }
            else if ((sortfunc == descending) || (sortfunc == descendingMix) ||
                     (sortfunc == descendingCase))
            {
                sortfunc = descendingCaseMix;
            }

            else if ((sortfunc == ascendingDir) || (sortfunc == ascendingDirMix) ||
                     (sortfunc == ascendingDirCase))
            {
                sortfunc = ascendingDirCaseMix;
            }
            else if ((sortfunc == descendingDir) || (sortfunc == descendingDirMix) ||
                     (sortfunc == descendingDirCase))
            {
                sortfunc = descendingDirCaseMix;
            }
            else if ((sortfunc == ascendingLink) || (sortfunc == ascendingLinkMix) ||
                     (sortfunc == ascendingLinkCase))
            {
                sortfunc = ascendingLinkCaseMix;
            }
            else if ((sortfunc == descendingLink) || (sortfunc == descendingLinkMix) ||
                     (sortfunc == descendingLinkCase))
            {
                sortfunc = descendingLinkCaseMix;
            }
            else if ((sortfunc == ascendingOrigpath) || (sortfunc == ascendingOrigpathMix) ||
                     (sortfunc == ascendingOrigpathCase))
            {
                sortfunc = ascendingOrigpathCaseMix;
            }
            else if ((sortfunc == descendingOrigpath) || (sortfunc == descendingOrigpathMix) ||
                     (sortfunc == descendingOrigpathCase))
            {
                sortfunc = descendingOrigpathCaseMix;
            }
        }
        else
        {
            if ((sortfunc == ascending) || (sortfunc == ascendingCase) ||
                (sortfunc == ascendingCaseMix))
            {
                sortfunc = ascendingMix;
            }
            else if ((sortfunc == descending) || (sortfunc == descendingCase) ||
                     (sortfunc == descendingCaseMix))
            {
                sortfunc = descendingMix;
            }
            else if ((sortfunc == ascendingDir) || (sortfunc == ascendingDirCase) ||
                     (sortfunc == ascendingDirCaseMix))
            {
                sortfunc = ascendingDirMix;
            }
            else if ((sortfunc == descendingDir) || (sortfunc == descendingDirCase) ||
                     (sortfunc == descendingDirCaseMix))
            {
                sortfunc = descendingDirMix;
            }
            else if ((sortfunc == ascendingLink) || (sortfunc == ascendingLinkCase) ||
                     (sortfunc == ascendingLinkCaseMix))
            {
                sortfunc = ascendingLinkMix;
            }
            else if ((sortfunc == descendingLink) || (sortfunc == descendingLinkCase) ||
                     (sortfunc == descendingLinkCaseMix))
            {
                sortfunc = descendingLinkMix;
            }
            else if ((sortfunc == ascendingOrigpath) || (sortfunc == ascendingOrigpathCase) ||
                     (sortfunc == ascendingOrigpathCaseMix))
            {
                sortfunc = ascendingOrigpathMix;
            }
            else if ((sortfunc == descendingOrigpath) || (sortfunc == descendingOrigpathCase) ||
                     (sortfunc == descendingOrigpathCaseMix))
            {
                sortfunc = descendingOrigpathMix;
            }
        }
    }
    else
    {
        if (getIgnoreCase() == true)
        {
            if ((sortfunc == ascending) || (sortfunc == ascendingMix) ||
                (sortfunc == ascendingCaseMix))
            {
                sortfunc = ascendingCase;
            }
            else if ((sortfunc == descending) || (sortfunc == descendingMix) ||
                     (sortfunc == descendingCaseMix))
            {
                sortfunc = descendingCase;
            }

            else if ((sortfunc == ascendingDir) || (sortfunc == ascendingDirMix) ||
                     (sortfunc == ascendingDirCaseMix))
            {
                sortfunc = ascendingDirCase;
            }
            else if ((sortfunc == descendingDir) || (sortfunc == descendingDirMix) ||
                     (sortfunc == descendingDirCaseMix))
            {
                sortfunc = descendingDirCase;
            }
            else if ((sortfunc == ascendingLink) || (sortfunc == ascendingLinkMix) ||
                     (sortfunc == ascendingLinkCaseMix))
            {
                sortfunc = ascendingLinkCase;
            }
            else if ((sortfunc == descendingLink) || (sortfunc == descendingLinkMix) ||
                     (sortfunc == descendingLinkCaseMix))
            {
                sortfunc = descendingLinkCase;
            }
            else if ((sortfunc == ascendingOrigpath) || (sortfunc == ascendingOrigpathMix) ||
                     (sortfunc == ascendingOrigpathCaseMix))
            {
                sortfunc = ascendingOrigpathCase;
            }
            else if ((sortfunc == descendingOrigpath) || (sortfunc == descendingOrigpathMix) ||
                     (sortfunc == descendingOrigpathCaseMix))
            {
                sortfunc = descendingOrigpathCase;
            }
        }
        else
        {
            if ((sortfunc == ascendingMix) || (sortfunc == ascendingCase) ||
                (sortfunc == ascendingCaseMix))
            {
                sortfunc = ascending;
            }
            else if ((sortfunc == descendingMix) || (sortfunc == descendingCase) ||
                     (sortfunc == descendingCaseMix))
            {
                sortfunc = descending;
            }
            else if ((sortfunc == ascendingDirMix) || (sortfunc == ascendingDirCase) ||
                     (sortfunc == ascendingDirCaseMix))
            {
                sortfunc = ascendingDir;
            }
            else if ((sortfunc == descendingDirMix) || (sortfunc == descendingDirCase) ||
                     (sortfunc == descendingDirCaseMix))
            {
                sortfunc = descendingDir;
            }
            else if ((sortfunc == ascendingLinkMix) || (sortfunc == ascendingLinkCase) ||
                     (sortfunc == ascendingLinkCaseMix))
            {
                sortfunc = ascendingLink;
            }
            else if ((sortfunc == descendingLinkMix) || (sortfunc == descendingLinkCase) ||
                     (sortfunc == descendingLinkCaseMix))
            {
                sortfunc = descendingLink;
            }
            else if ((sortfunc == ascendingOrigpathMix) || (sortfunc == ascendingOrigpathCase) ||
                     (sortfunc == ascendingOrigpathCaseMix))
            {
                sortfunc = ascendingOrigpath;
            }
            else if ((sortfunc == descendingOrigpathMix) || (sortfunc == descendingOrigpathCase) ||
                     (sortfunc == descendingOrigpathCaseMix))
            {
                sortfunc = descendingOrigpath;
            }
        }
    }
    refreshSort();
    return 1;
}


// Update case sensitivity
long FileList::onUpdSortCase(FXObject* sender, FXSelector, void* ptr)
{
    if ((sortfunc == ascending) || (sortfunc == descending) || (sortfunc == ascendingMix) ||
        (sortfunc == descendingMix) || (sortfunc == ascendingCase) || (sortfunc == descendingCase) ||
        (sortfunc == ascendingCaseMix) || (sortfunc == descendingCaseMix))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), ptr);

        if (getIgnoreCase() == true)
        {
            sender->handle(this, FXSEL(SEL_COMMAND, ID_CHECK), ptr);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, ID_UNCHECK), ptr);
        }
    }
    else if ((sortfunc == ascendingDir) || (sortfunc == descendingDir) || (sortfunc == ascendingDirMix) ||
             (sortfunc == descendingDirMix) || (sortfunc == ascendingDirCase) || (sortfunc == descendingDirCase) ||
             (sortfunc == ascendingDirCaseMix) || (sortfunc == descendingDirCaseMix))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), ptr);

        if (getIgnoreCase() == true)
        {
            sender->handle(this, FXSEL(SEL_COMMAND, ID_CHECK), ptr);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, ID_UNCHECK), ptr);
        }
    }
    else if ((sortfunc == ascendingLink) || (sortfunc == descendingLink) || (sortfunc == ascendingLinkMix) ||
             (sortfunc == descendingLinkMix) || (sortfunc == ascendingLinkCase) || (sortfunc == descendingLinkCase) ||
             (sortfunc == ascendingLinkCaseMix) || (sortfunc == descendingLinkCaseMix))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), ptr);

        if (getIgnoreCase() == true)
        {
            sender->handle(this, FXSEL(SEL_COMMAND, ID_CHECK), ptr);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, ID_UNCHECK), ptr);
        }
    }
    else if ((sortfunc == ascendingOrigpath) || (sortfunc == descendingOrigpath) ||
             (sortfunc == ascendingOrigpathMix) || (sortfunc == descendingOrigpathMix) ||
             (sortfunc == ascendingOrigpathCase) || (sortfunc == descendingOrigpathCase) ||
             (sortfunc == ascendingOrigpathCaseMix) || (sortfunc == descendingOrigpathCaseMix))
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), ptr);

        if (getIgnoreCase() == true)
        {
            sender->handle(this, FXSEL(SEL_COMMAND, ID_CHECK), ptr);
        }
        else
        {
            sender->handle(this, FXSEL(SEL_COMMAND, ID_UNCHECK), ptr);
        }
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), ptr);
    }

    return 1;
}


// Toggle directories first
long FileList::onCmdDirsFirst(FXObject*, FXSelector, void*)
{
    dirsfirst = !dirsfirst;
    if (dirsfirst == false)
    {
        if (sortfunc == ascending)
        {
            sortfunc = ascendingMix;
        }
        else if (sortfunc == descending)
        {
            sortfunc = descendingMix;
        }
        else if (sortfunc == ascendingCase)
        {
            sortfunc = ascendingCaseMix;
        }
        else if (sortfunc == descendingCase)
        {
            sortfunc = descendingCaseMix;
        }
        else if (sortfunc == ascendingType)
        {
            sortfunc = ascendingTypeMix;
        }
        else if (sortfunc == descendingType)
        {
            sortfunc = descendingTypeMix;
        }
        else if (sortfunc == ascendingExt)
        {
            sortfunc = ascendingExtMix;
        }
        else if (sortfunc == descendingExt)
        {
            sortfunc = descendingExtMix;
        }
        else if (sortfunc == ascendingSize)
        {
            sortfunc = ascendingSizeMix;
        }
        else if (sortfunc == descendingSize)
        {
            sortfunc = descendingSizeMix;
        }
        else if (sortfunc == ascendingDate)
        {
            sortfunc = ascendingDateMix;
        }
        else if (sortfunc == descendingDate)
        {
            sortfunc = descendingDateMix;
        }
        else if (sortfunc == ascendingUser)
        {
            sortfunc = ascendingUserMix;
        }
        else if (sortfunc == descendingUser)
        {
            sortfunc = descendingUserMix;
        }
        else if (sortfunc == ascendingGroup)
        {
            sortfunc = ascendingGroupMix;
        }
        else if (sortfunc == descendingGroup)
        {
            sortfunc = descendingGroupMix;
        }
        else if (sortfunc == ascendingPerms)
        {
            sortfunc = ascendingPermsMix;
        }
        else if (sortfunc == descendingPerms)
        {
            sortfunc = descendingPermsMix;
        }
        else if (sortfunc == ascendingLink)
        {
            sortfunc = ascendingLinkMix;
        }
        else if (sortfunc == descendingLink)
        {
            sortfunc = descendingLinkMix;
        }
        else if (sortfunc == ascendingLinkCase)
        {
            sortfunc = ascendingLinkCaseMix;
        }
        else if (sortfunc == descendingLinkCase)
        {
            sortfunc = descendingLinkCaseMix;
        }
        else if (sortfunc == ascendingDir)
        {
            sortfunc = ascendingDirMix;
        }
        else if (sortfunc == descendingDir)
        {
            sortfunc = descendingDirMix;
        }
        else if (sortfunc == ascendingDirCase)
        {
            sortfunc = ascendingDirCaseMix;
        }
        else if (sortfunc == descendingDirCase)
        {
            sortfunc = descendingDirCaseMix;
        }
        else if (sortfunc == ascendingOrigpath)
        {
            sortfunc = ascendingOrigpathMix;
        }
        else if (sortfunc == descendingOrigpath)
        {
            sortfunc = descendingOrigpathMix;
        }
        else if (sortfunc == ascendingOrigpathCase)
        {
            sortfunc = ascendingOrigpathCaseMix;
        }
        else if (sortfunc == descendingOrigpathCase)
        {
            sortfunc = descendingOrigpathCaseMix;
        }
        else if (sortfunc == ascendingDeldate)
        {
            sortfunc = ascendingDeldateMix;
        }
        else if (sortfunc == descendingDeldate)
        {
            sortfunc = descendingDeldateMix;
        }
    }
    else
    {
        if (sortfunc == ascendingMix)
        {
            sortfunc = ascending;
        }
        else if (sortfunc == descendingMix)
        {
            sortfunc = descending;
        }
        else if (sortfunc == ascendingCaseMix)
        {
            sortfunc = ascendingCase;
        }
        else if (sortfunc == descendingCaseMix)
        {
            sortfunc = descendingCase;
        }
        else if (sortfunc == ascendingTypeMix)
        {
            sortfunc = ascendingType;
        }
        else if (sortfunc == descendingTypeMix)
        {
            sortfunc = descendingType;
        }
        else if (sortfunc == ascendingExtMix)
        {
            sortfunc = ascendingExt;
        }
        else if (sortfunc == descendingExtMix)
        {
            sortfunc = descendingExt;
        }
        else if (sortfunc == ascendingSizeMix)
        {
            sortfunc = ascendingSize;
        }
        else if (sortfunc == descendingSizeMix)
        {
            sortfunc = descendingSize;
        }
        else if (sortfunc == ascendingDateMix)
        {
            sortfunc = ascendingDate;
        }
        else if (sortfunc == descendingDateMix)
        {
            sortfunc = descendingDate;
        }
        else if (sortfunc == ascendingUserMix)
        {
            sortfunc = ascendingUser;
        }
        else if (sortfunc == descendingUserMix)
        {
            sortfunc = descendingUser;
        }
        else if (sortfunc == ascendingGroupMix)
        {
            sortfunc = ascendingGroup;
        }
        else if (sortfunc == descendingGroupMix)
        {
            sortfunc = descendingGroup;
        }
        else if (sortfunc == ascendingPermsMix)
        {
            sortfunc = ascendingPerms;
        }
        else if (sortfunc == descendingPermsMix)
        {
            sortfunc = descendingPerms;
        }
        else if (sortfunc == ascendingLinkMix)
        {
            sortfunc = ascendingLink;
        }
        else if (sortfunc == descendingLinkMix)
        {
            sortfunc = descendingLink;
        }
        else if (sortfunc == ascendingLinkCaseMix)
        {
            sortfunc = ascendingLinkCase;
        }
        else if (sortfunc == descendingLinkCaseMix)
        {
            sortfunc = descendingLinkCase;
        }
        else if (sortfunc == ascendingDirMix)
        {
            sortfunc = ascendingDir;
        }
        else if (sortfunc == descendingDirMix)
        {
            sortfunc = descendingDir;
        }
        else if (sortfunc == ascendingDirCaseMix)
        {
            sortfunc = ascendingDirCase;
        }
        else if (sortfunc == descendingDirCaseMix)
        {
            sortfunc = descendingDirCase;
        }
        else if (sortfunc == ascendingOrigpathMix)
        {
            sortfunc = ascendingOrigpath;
        }
        else if (sortfunc == descendingOrigpathMix)
        {
            sortfunc = descendingOrigpath;
        }
        else if (sortfunc == ascendingOrigpathCaseMix)
        {
            sortfunc = ascendingOrigpathCase;
        }
        else if (sortfunc == descendingOrigpathCaseMix)
        {
            sortfunc = descendingOrigpathCase;
        }
        else if (sortfunc == ascendingDeldateMix)
        {
            sortfunc = ascendingDeldate;
        }
        else if (sortfunc == descendingDeldateMix)
        {
            sortfunc = descendingDeldate;
        }
    }
    refreshSort();
    return 1;
}


// Update directories first
long FileList::onUpdDirsFirst(FXObject* sender, FXSelector, void* ptr)
{
    if (dirsfirst == true)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_CHECK), ptr);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_UNCHECK), ptr);
    }

    return 1;
}


// Clicked header button
long FileList::onCmdHeader(FXObject*, FXSelector, void* ptr)
{
    FXuint index = (FXuint)(FXuval)ptr;

    handle(this, FXSEL(SEL_COMMAND, getHeaderId(index)), NULL);

    setSortHeader(index);

    // Limit header size
    if ((FXuint)getHeaderSize(getHeaderIndex(ID_COL_NAME)) < MIN_NAME_SIZE)
    {
        setHeaderSize((FXuint)getHeaderIndex(ID_COL_NAME), MIN_NAME_SIZE);
    }
    if ((FXuint)getHeaderSize(getHeaderIndex(ID_COL_NAME)) > MAX_NAME_SIZE)
    {
        setHeaderSize((FXuint)getHeaderIndex(ID_COL_NAME), MAX_NAME_SIZE);
    }

    return 1;
}


// Update header button
long FileList::onUpdHeader(FXObject*, FXSelector, void* ptr)
{
    // Set arrow on header, depending on the sort function

    // Column always displayed
    header->setArrowDir(getHeaderIndex(ID_COL_NAME), (sortfunc == ascending || sortfunc == ascendingCase ||
                        sortfunc == ascendingMix || sortfunc == ascendingCaseMix)  ?
                        false : (sortfunc == descending || sortfunc == descendingCase ||
                        sortfunc == descendingMix || sortfunc == descendingCaseMix) ? true : MAYBE);                       // Name

    if (getHeaderIndex(ID_COL_SIZE) >= 0)
    {
        header->setArrowDir(getHeaderIndex(ID_COL_SIZE), (sortfunc == ascendingSize || sortfunc == ascendingSizeMix) ?
                            false : (sortfunc == descendingSize || sortfunc == descendingSizeMix) ? true : MAYBE);         // Size
    }

    if (getHeaderIndex(ID_COL_TYPE) >= 0)
    {
        header->setArrowDir(getHeaderIndex(ID_COL_TYPE), (sortfunc == ascendingType || sortfunc == ascendingTypeMix) ?
                            false : (sortfunc == descendingType || sortfunc == descendingTypeMix) ? true : MAYBE);         // Type
    }

    if (getHeaderIndex(ID_COL_EXT) >= 0)
    {
        header->setArrowDir(getHeaderIndex(ID_COL_EXT), (sortfunc == ascendingExt || sortfunc == ascendingExtMix) ?
                            false : (sortfunc == descendingExt || sortfunc == descendingExtMix)  ? true : MAYBE);          // Extension
    }

    if (getHeaderIndex(ID_COL_DATE) >= 0)
    {
        header->setArrowDir(getHeaderIndex(ID_COL_DATE), (sortfunc == ascendingDate || sortfunc == ascendingDateMix) ?
                            false : (sortfunc == descendingDate || sortfunc == descendingDateMix) ? true : MAYBE);         // Date
    }

    if (getHeaderIndex(ID_COL_USER) >= 0)
    {
        header->setArrowDir(getHeaderIndex(ID_COL_USER), (sortfunc == ascendingUser || sortfunc == ascendingUserMix) ?
                            false : (sortfunc == descendingUser || sortfunc == descendingUserMix) ? true : MAYBE);         // User
    }

    if (getHeaderIndex(ID_COL_GROUP) >= 0)
    {
        header->setArrowDir(getHeaderIndex(ID_COL_GROUP), (sortfunc == ascendingGroup || sortfunc == ascendingGroupMix) ?
                            false : (sortfunc == descendingGroup || sortfunc == descendingGroupMix) ? true : MAYBE);       // Group
    }

    if (getHeaderIndex(ID_COL_PERMS) >= 0)
    {
        header->setArrowDir(getHeaderIndex(ID_COL_PERMS), (sortfunc == ascendingPerms || sortfunc == ascendingPermsMix)  ?
                            false : (sortfunc == descendingPerms || sortfunc == descendingPermsMix) ? true : MAYBE);       // Permissions
    }

    if (getHeaderIndex(ID_COL_LINK) >= 0)
    {
        header->setArrowDir(getHeaderIndex(ID_COL_LINK), (sortfunc == ascendingLink || sortfunc == ascendingLinkCase ||
                            sortfunc == ascendingLinkMix || sortfunc == ascendingLinkCaseMix)  ? false :
                            (sortfunc == descendingLink || sortfunc == descendingLinkCase ||
                            sortfunc == descendingLinkMix || sortfunc == descendingLinkCaseMix) ? true : MAYBE);           // Link
    }

    if (options & FILELIST_SEARCH)
    {
        // Column always displayed in a search list
        header->setArrowDir(getHeaderIndex(ID_COL_DIRNAME), (sortfunc == ascendingDir || sortfunc == ascendingDirCase ||
                            sortfunc == ascendingDirMix || sortfunc == ascendingDirCaseMix)  ? false :
                            (sortfunc == descendingDir || sortfunc == descendingDirCase ||
                            sortfunc == descendingDirMix || sortfunc == descendingDirCaseMix) ? true : MAYBE);            // Dir Name
    }
    else
    {
        // Columns always displayed in a file list, when in Trash
        if (!(options & FILELIST_SEARCH) && inTrash)
        {
            header->setArrowDir(getHeaderIndex(ID_COL_ORIGPATH), (sortfunc == ascendingOrigpath ||
                                sortfunc == ascendingOrigpathCase || sortfunc == ascendingOrigpathMix ||
                                sortfunc == ascendingOrigpathCaseMix)  ? false :
                                (sortfunc == descendingOrigpath || sortfunc == descendingOrigpathCase ||
                                sortfunc == descendingOrigpathMix || sortfunc == descendingOrigpathCaseMix) ?
                                true : MAYBE);                                                                            // Original path
            origpath_size = header->getItemSize(getHeaderIndex(ID_COL_ORIGPATH));

            header->setArrowDir(getHeaderIndex(ID_COL_DELDATE), (sortfunc == ascendingDeldate ||
                                sortfunc == ascendingDeldateMix) ? false : (sortfunc == descendingDeldate ||
                                sortfunc == descendingDeldateMix) ? true : MAYBE);                                        // Deletion date
            deldate_size = header->getItemSize(getHeaderIndex(ID_COL_DELDATE));
        }
    }

    // Set sort header, depending on the sort function
    if ((sortfunc == ascending) || (sortfunc == ascendingCase) || (sortfunc == ascendingMix) ||
        (sortfunc == ascendingCaseMix) ||
        (sortfunc == descending) || (sortfunc == descendingCase) || (sortfunc == descendingMix) ||
        (sortfunc == descendingCaseMix))
    {
        setSortHeader(getHeaderIndex(ID_COL_NAME));
    }
    else if ((sortfunc == ascendingDir) || (sortfunc == ascendingDirCase) || (sortfunc == ascendingDirMix) ||
             (sortfunc == ascendingDirCaseMix) ||
             (sortfunc == descendingDir) || (sortfunc == descendingDirCase) || (sortfunc == descendingDirMix) ||
             (sortfunc == descendingDirCaseMix))
    {
        setSortHeader(getHeaderIndex(ID_COL_DIRNAME));
    }
    else if ((sortfunc == ascendingSize) || (sortfunc == ascendingSizeMix) || (sortfunc == descendingSize) ||
             (sortfunc == descendingSizeMix))
    {
        setSortHeader(getHeaderIndex(ID_COL_SIZE));
    }
    else if ((sortfunc == ascendingType) || (sortfunc == ascendingTypeMix) || (sortfunc == descendingType) ||
             (sortfunc == descendingTypeMix))
    {
        setSortHeader(getHeaderIndex(ID_COL_TYPE));
    }
    else if ((sortfunc == ascendingExt) || (sortfunc == ascendingExtMix) || (sortfunc == descendingExt) ||
             (sortfunc == descendingExtMix))
    {
        setSortHeader(getHeaderIndex(ID_COL_EXT));
    }
    else if ((sortfunc == ascendingDate) || (sortfunc == ascendingDateMix) || (sortfunc == descendingDate) ||
             (sortfunc == descendingDateMix))
    {
        setSortHeader(getHeaderIndex(ID_COL_DATE));
    }
    else if ((sortfunc == ascendingUser) || (sortfunc == ascendingUserMix) || (sortfunc == descendingUser) ||
             (sortfunc == descendingUserMix))
    {
        setSortHeader(getHeaderIndex(ID_COL_USER));
    }
    else if ((sortfunc == ascendingGroup) || (sortfunc == ascendingGroupMix) || (sortfunc == descendingGroup) ||
             (sortfunc == descendingGroupMix))
    {
        setSortHeader(getHeaderIndex(ID_COL_GROUP));
    }
    else if ((sortfunc == ascendingPerms) || (sortfunc == ascendingPermsMix) || (sortfunc == descendingPerms) ||
             (sortfunc == descendingPermsMix))
    {
        setSortHeader(getHeaderIndex(ID_COL_PERMS));
    }
    else if ((sortfunc == ascendingLink) || (sortfunc == ascendingLinkCase) || (sortfunc == ascendingLinkMix) ||
             (sortfunc == ascendingLinkCaseMix) || (sortfunc == descendingLink) || (sortfunc == descendingLinkCase) ||
             (sortfunc == descendingLinkMix) || (sortfunc == descendingLinkCaseMix))
    {
        setSortHeader(getHeaderIndex(ID_COL_LINK));
    }
    else if ((sortfunc == ascendingOrigpath) || (sortfunc == ascendingOrigpathCase) ||
             (sortfunc == ascendingOrigpathMix) || (sortfunc == ascendingOrigpathCaseMix) ||
             (sortfunc == descendingOrigpath) || (sortfunc == descendingOrigpathCase) ||
             (sortfunc == descendingOrigpathMix) || (sortfunc == descendingOrigpathCaseMix))
    {
        setSortHeader(getHeaderIndex(ID_COL_ORIGPATH));
    }
    else if ((sortfunc == ascendingDeldate) || (sortfunc == ascendingDeldateMix) ||
             (sortfunc == descendingDeldate) || (sortfunc == descendingDeldateMix))
    {
        setSortHeader(getHeaderIndex(ID_COL_DELDATE));
    }

    return 1;
}


/**
 * Compares fields of p and q, supposing they are single byte strings
 * without using the current locale.
 * @param  igncase    Ignore upper/lower-case?
 * @param  asc        Ascending?  If false is descending order
 * @param  jmp        Field to compare (separated with \t)
 *
 * @return 0 if equal, negative if p<q, positive if p>q
 * If jmp has an invalid value returns 0 and errno will be EINVAL
 */
static inline int compare_nolocale(char* p, char* q, FXbool igncase, FXbool asc, FXuint jmp)
{
    int retnames, ret = 0, i;

    // Compare names

    char* pp = p;
    char* qq = q;

    // Go to next '\t' or '\0'
    while (*pp != '\0' && *pp > '\t')
    {
        pp++;
    }

    while (*qq != '\0' && *qq > '\t')
    {
        qq++;
    }

    // Save characters at current position
    char pw = *pp;
    char qw = *qq;

    // Set characters to null, to stop comparison
    *pp = '\0';
    *qq = '\0';

    // Compare strings
    retnames = xf_comparenat(p, q, igncase);

    // Restore saved characters
    *pp = pw;
    *qq = qw;

    // Name column
    if (jmp == 0)
    {
        ret = retnames;
        goto end;
    }

    // Other columns
    else if (jmp < NMAX_COLS + 2)
    {
        for (i = jmp; *pp && i; i -= (*pp++ == '\t'))
        {
        }
        for (i = jmp; *qq && i; i -= (*qq++ == '\t'))
        {
        }
    }

    // Error
    else
    {
        errno = EINVAL;
        return 0;
    }

    // This part between brackets to make the compiler happy!
    {
        char* sp = pp;
        char* sq = qq;

        // Find where to stop comparison
        while (*pp != '\0' && *pp > '\t')
        {
            pp++;
        }

        while (*qq != '\0' && *qq > '\t')
        {
            qq++;
        }

        // Save characters at current position
        pw = *pp;
        qw = *qq;

        // Set characters to null, to stop comparison
        *pp = '\0';
        *qq = '\0';

        // Compare wide strings
        ret = xf_comparenat(sp, sq, igncase);

        // Restore saved characters
        *pp = pw;
        *qq = qw;

        if (ret == 0)
        {
            ret = retnames;
        }
    }

end:

    // If descending flip
    if (!asc)
    {
        ret = ret * -1;
    }

    return ret;
}


/**
 * Compares fields of p and q, supposing they are wide strings
 * and using the current locale.
 * @param  igncase    Ignore upper/lower-case?
 * @param  asc        Ascending?  If false is descending order
 * @param  jmp        Field to compare (separated with \t)
 *
 * @return 0 if equal, negative if p<q, positive if p>q
 * If jmp has an invalid value returns 0 and errno will be EINVAL
 */
static inline int compare_locale(wchar_t* p, wchar_t* q, FXbool igncase, FXbool asc, int jmp)
{
    int retnames, ret = 0, i;

    // Compare names

    wchar_t* pp = p;
    wchar_t* qq = q;

    // Go to next '\t' or '\0'
    while (*pp != '\0' && *pp > '\t')
    {
        pp++;
    }

    while (*qq != '\0' && *qq > '\t')
    {
        qq++;
    }

    // Save characters at current position
    wchar_t pw = *pp;
    wchar_t qw = *qq;

    // Set characters to null, to stop comparison
    *pp = '\0';
    *qq = '\0';

    // Compare wide strings
    retnames = xf_comparewnat(p, q, igncase);

    // Restore saved characters
    *pp = pw;
    *qq = qw;


    // Name column
    if (jmp == 0)
    {
        ret = retnames;
        goto end;
    }

    // Other columns
    else if (jmp < NMAX_COLS + 2)
    {
        for (i = jmp; *pp && i; i -= (*pp++ == '\t'))
        {
        }
        for (i = jmp; *qq && i; i -= (*qq++ == '\t'))
        {
        }
    }

    // Error
    else
    {
        errno = EINVAL;
        return 0;
    }

    // This part between brackets to make the compiler happy!
    {
        wchar_t* sp = pp;
        wchar_t* sq = qq;

        // Find where to stop comparison
        while (*pp != '\0' && *pp > '\t')
        {
            pp++;
        }

        while (*qq != '\0' && *qq > '\t')
        {
            qq++;
        }

        // Save characters at current position
        pw = *pp;
        qw = *qq;

        // Set characters to null, to stop comparison
        *pp = '\0';
        *qq = '\0';

        // Compare wide strings
        ret = xf_comparewnat(sp, sq, igncase);

        // Restore saved characters
        *pp = pw;
        *qq = qw;

        if (ret == 0)
        {
            ret = retnames;
        }
    }

end:

    // If descending flip
    if (!asc)
    {
        ret = ret * -1;
    }

    return ret;
}


// Resolve different branches to siblings; ancestors always precede descendants.
FXbool FileList::compareParents(const IconItem*& pa, const IconItem*& pb, int& order)
{
    const FileItem* x = (const FileItem*)pa;
    const FileItem* y = (const FileItem*)pb;
    int depthdiff = x->treeDepth - y->treeDepth;

    // Nested rows follow their expanded parent, siblings are compared normally
    if (x->treeDepth || y->treeDepth)
    {
        while (x->treeDepth > y->treeDepth && x->parentitem)
        {
            x = x->parentitem;
        }
        while (y->treeDepth > x->treeDepth && y->parentitem)
        {
            y = y->parentitem;
        }
        if (x == y)
        {
            order = depthdiff;
            return true;
        }
        while (x->parentitem != y->parentitem && x->parentitem && y->parentitem)
        {
            x = x->parentitem;
            y = y->parentitem;
        }
    }
    pa = x;
    pb = y;
    return false;
}


/**
 * Compares a field of pa with the same field of pb, if the fields are
 * equal compare by name
 * @param  igncase    Ignore upper/lower-case?
 * @param  asc        Ascending?  If false is descending order
 * @param  mixdir    Mix directories with files?
 * @param  jmp        Field to compare (separated with \t)
 *
 * @return 0 if equal, negative if pa<pb, positive if pa>pb
 * Requires to allocate some space, if there is no memory this
 * function returns 0 and errno will be ENOMEM
 * If jmp has an invalid value returns 0 and errno will be EINVAL
 */
int FileList::compare(const IconItem* pa, const IconItem* pb,
                      FXbool igncase, FXbool asc, FXbool mixdir, FXuint jmp)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    return compareFlat(pa, pb, igncase, asc, mixdir, jmp);
}


// Compare two sibling items
int FileList::compareFlat(const IconItem* pa, const IconItem* pb,
                          FXbool igncase, FXbool asc, FXbool mixdir, FXuint jmp)
{
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;
    char* p = (char*)a->label.text();
    char* q = (char*)b->label.text();

    // Common cases
    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }

    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    if (!mixdir)
    {
        int diff = (int)b->isFolderLike() - (int)a->isFolderLike();
        if (diff)
        {
            return diff;
        }
    }

    // Prepare wide char strings
    wchar_t* wa = NULL;
    wchar_t* wb = NULL;
    size_t an, bn;
    an = mbstowcs(NULL, (const char*)p, 0);
    if (an == (size_t)-1)
    {
        return compare_nolocale(p, q, igncase, asc, jmp); // If error, fall back to no locale comparison
    }
    wa = (wchar_t*)calloc(an + 1, sizeof(wchar_t));
    if (wa == NULL)
    {
        errno = ENOMEM;
        return 0;
    }
    mbstowcs(wa, p, an + 1);
    bn = mbstowcs(NULL, (const char*)q, 0);
    if (bn == (size_t)-1)
    {
        free(wa);
        return compare_nolocale(p, q, igncase, asc, jmp); // If error, fall back to no locale comparison
    }
    wb = (wchar_t*)calloc(bn + 1, sizeof(wchar_t));
    if (wb == NULL)
    {
        errno = ENOMEM;
        free(wa);
        return 0;
    }
    mbstowcs(wb, q, bn + 1);

    // Perform comparison based on the current locale
    int ret = compare_locale(wa, wb, igncase, asc, jmp);

    // Free memory
    if (wa != NULL)
    {
        free(wa);
    }
    if (wb != NULL)
    {
        free(wb);
    }

    return ret;
}


// Compare file names
int FileList::ascending(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, false, name_index);
}


// Compare file names, mixing files and directories
int FileList::ascendingMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, true, name_index);
}


// Compare file names, case insensitive
int FileList::ascendingCase(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, true, false, name_index);
}


// Compare file names, case insensitive, mixing files and directories
int FileList::ascendingCaseMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, true, true, name_index);
}


// Compare directory names
int FileList::ascendingDir(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, false, dirname_index);
}


// Compare directory names, mixing files and directories
int FileList::ascendingDirMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, true, dirname_index);
}


// Compare directory names, case insensitive
int FileList::ascendingDirCase(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, true, false, dirname_index);
}


// Compare directory names, case insensitive, mixing files and directories
int FileList::ascendingDirCaseMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, true, true, dirname_index);
}


// Compare file types
int FileList::ascendingType(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, false, type_index);
}


// Compare file types, mixing files and directories
int FileList::ascendingTypeMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, true, type_index);
}


// Compare file extension
int FileList::ascendingExt(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, false, ext_index);
}


// Compare file extension, mixing files and directories
int FileList::ascendingExtMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, true, ext_index);
}


// Compare file size - Warning: only returns the sign of the comparison!!!
int FileList::ascendingSize(const IconItem* pa, const IconItem* pb)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;

    const FXuchar* p = (const FXuchar*)a->label.text();
    const FXuchar* q = (const FXuchar*)b->label.text();

    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }
    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    int diff = (int)b->isFolderLike() - (int)a->isFolderLike();
    const FXbool bothFolders = b->isDirectory() && a->isDirectory();

    if (diff)
    {
        return diff;
    }
    if (bothFolders)
    {
        int c = compareFolderSizes(a, b);
        return c ? c : ascendingCase(pa, pb);
    }

    FXlong l = a->size - b->size;
    if (l)
    {
        if (l >= 0)
        {
            return 1;
        }
        else
        {
            return -1;
        }
    }
    return ascendingCase(pa, pb);
}


// Compare file size - Warning: only returns the sign of the comparison!!!
// Mixing files and directories
int FileList::ascendingSizeMix(const IconItem* pa, const IconItem* pb)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;

    const FXuchar* p = (const FXuchar*)a->label.text();
    const FXuchar* q = (const FXuchar*)b->label.text();
    int adir = (int)a->isDirectory();
    int bdir = (int)b->isDirectory();

    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }
    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    if (adir && bdir)
    {
        int c = compareFolderSizes(a, b);
        return c ? c : ascendingCaseMix(pa, pb);
    }
    if (adir && !bdir)
    {
        return -1;
    }
    if (!adir && bdir)
    {
        return 1;
    }

    FXlong l = a->size - b->size;
    if (l)
    {
        if (l >= 0)
        {
            return 1;
        }
        else
        {
            return -1;
        }
    }
    return ascendingCaseMix(pa, pb);
}


// Compare file time
int FileList::ascendingDate(const IconItem* pa, const IconItem* pb)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;

    const FXuchar* p = (const FXuchar*)a->label.text();
    const FXuchar* q = (const FXuchar*)b->label.text();

    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }
    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    int diff = (int)b->isFolderLike() - (int)a->isFolderLike();
    if (diff)
    {
        return diff;
    }

    FXlong l = (FXlong)a->date - (FXlong)b->date;
    if (l)
    {
        return l;
    }
    return ascendingCase(pa, pb);
}


// Compare file time, mixing files and directories
int FileList::ascendingDateMix(const IconItem* pa, const IconItem* pb)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;

    const FXuchar* p = (const FXuchar*)a->label.text();
    const FXuchar* q = (const FXuchar*)b->label.text();

    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }
    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    FXlong l = (FXlong)a->date - (FXlong)b->date;
    if (l)
    {
        return l;
    }
    return ascendingCaseMix(pa, pb);
}


// Compare file user
int FileList::ascendingUser(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, false, user_index);
}


// Compare file user, mixing files and directories
int FileList::ascendingUserMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, true, user_index);
}


// Compare file group
int FileList::ascendingGroup(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, false, group_index);
}


// Compare file group, mixing files and directories
int FileList::ascendingGroupMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, true, group_index);
}


// Compare file permissions
int FileList::ascendingPerms(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, false, perms_index);
}


// Compare file permissions, mixing files and directories
int FileList::ascendingPermsMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, true, perms_index);
}


// Compare link
int FileList::ascendingLink(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, false, link_index);
}


// Compare link, case insensitive
int FileList::ascendingLinkCase(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, true, false, link_index);
}


// Compare link, mixing files and directories
int FileList::ascendingLinkMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, true, link_index);
}


// Compare link, mixing files and directories, case insensitive
int FileList::ascendingLinkCaseMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, true, true, link_index);
}


// Compare file deletion time
int FileList::ascendingDeldate(const IconItem* pa, const IconItem* pb)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;

    const FXuchar* p = (const FXuchar*)a->label.text();
    const FXuchar* q = (const FXuchar*)b->label.text();

    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }
    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    int diff = (int)b->isFolderLike() - (int)a->isFolderLike();
    if (diff)
    {
        return diff;
    }
    FXlong l = (FXlong)a->deldate - (FXlong)b->deldate;
    if (l)
    {
        return l;
    }
    return ascendingCase(pa, pb);
}


// Compare file deletion time, mixing files and directories
int FileList::ascendingDeldateMix(const IconItem* pa, const IconItem* pb)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;

    const FXuchar* p = (const FXuchar*)a->label.text();
    const FXuchar* q = (const FXuchar*)b->label.text();

    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }
    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    FXlong l = (FXlong)a->deldate - (FXlong)b->deldate;
    if (l)
    {
        return l;
    }
    return ascendingCaseMix(pa, pb);
}


// Compare original path
int FileList::ascendingOrigpath(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, false, origpath_index);
}


// Compare original path, case insensitive
int FileList::ascendingOrigpathCase(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, true, false, origpath_index);
}


// Compare original path, mixing files and directories
int FileList::ascendingOrigpathMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, true, true, origpath_index);
}


// Compare original path, mixing files and directories, case insensitive
int FileList::ascendingOrigpathCaseMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, true, true, origpath_index);
}


// Reversed compare file name, case insensitive
int FileList::descendingCase(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, false, false, name_index);
}


// Reversed compare file name, case insensitive, mixing files and directories
int FileList::descendingCaseMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, false, true, name_index);
}


// Reversed compare file name
int FileList::descending(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, false, name_index);
}


// Reversed compare file name, mixing files and directories
int FileList::descendingMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, true, name_index);
}


// Reversed compare directory names, case insensitive
int FileList::descendingDirCase(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, false, false, dirname_index);
}


// Reversed compare directory names, case insensitive, mixing files and directories
int FileList::descendingDirCaseMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, false, true, dirname_index);
}


// Reversed compare directory names
int FileList::descendingDir(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, false, dirname_index);
}


// Reversed compare directory names, mixing files and directories
int FileList::descendingDirMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, true, dirname_index);
}


// Reversed compare file type
int FileList::descendingType(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, false, type_index);
}


// Reversed compare file type, mixing files and directories
int FileList::descendingTypeMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, true, type_index);
}


// Reversed compare file extension
int FileList::descendingExt(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, false, ext_index);
}


// Reversed compare file extension, mixing files and directories
int FileList::descendingExtMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, true, ext_index);
}


// Reversed compare file size
int FileList::descendingSize(const IconItem* pa, const IconItem* pb)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;

    const FXuchar* p = (const FXuchar*)a->label.text();
    const FXuchar* q = (const FXuchar*)b->label.text();

    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }
    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    int diff = (int)b->isFolderLike() - (int)a->isFolderLike();
    const FXbool bothFolders = b->isDirectory() && a->isDirectory();
    if (diff)
    {
        return diff;
    }
    if (bothFolders)
    {
        int c = compareFolderSizes(a, b);
        if ((a->foldersort < 0) != (b->foldersort < 0))
        {
            return c;
        }
        return c ? -c : -ascendingCase(pa, pb);
    }
    FXlong l = a->size - b->size;
    if (l)
    {
        if (l >= 0)
        {
            return -1;
        }
        else
        {
            return 1;
        }
    }
    return -ascendingCase(pa, pb);
}


// Reversed compare file size, mixing files and directories
int FileList::descendingSizeMix(const IconItem* pa, const IconItem* pb)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;

    const FXuchar* p = (const FXuchar*)a->label.text();
    const FXuchar* q = (const FXuchar*)b->label.text();
    int adir = (int)a->isDirectory();
    int bdir = (int)b->isDirectory();

    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }
    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    if (adir && bdir)
    {
        int c = compareFolderSizes(a, b);
        if ((a->foldersort < 0) != (b->foldersort < 0))
        {
            return c;
        }
        return c ? -c : -ascendingCaseMix(pa, pb);
    }
    if (adir && !bdir)
    {
        return 1;
    }
    if (!adir && bdir)
    {
        return -1;
    }

    FXlong l = a->size - b->size;
    if (l)
    {
        if (l >= 0)
        {
            return -1;
        }
        else
        {
            return 1;
        }
    }
    return -ascendingCaseMix(pa, pb);
}


// Reversed compare file time
int FileList::descendingDate(const IconItem* pa, const IconItem* pb)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;

    const FXuchar* p = (const FXuchar*)a->label.text();
    const FXuchar* q = (const FXuchar*)b->label.text();

    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }
    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    int diff = (int)b->isFolderLike() - (int)a->isFolderLike();
    if (diff)
    {
        return diff;
    }
    FXlong l = (FXlong)a->date - (FXlong)b->date;
    if (l)
    {
        return -l;
    }
    return -ascendingCase(pa, pb);
}


// Reversed compare file time, mixing files and directories
int FileList::descendingDateMix(const IconItem* pa, const IconItem* pb)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;

    const FXuchar* p = (const FXuchar*)a->label.text();
    const FXuchar* q = (const FXuchar*)b->label.text();

    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }
    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    FXlong l = (FXlong)a->date - (FXlong)b->date;
    if (l)
    {
        return -l;
    }
    return -ascendingCaseMix(pa, pb);
}


// Reversed compare file user
int FileList::descendingUser(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, false, user_index);
}


// Reversed compare file user, mixing files and directories
int FileList::descendingUserMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, true, user_index);
}


// Reversed compare file group
int FileList::descendingGroup(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, false, group_index);
}


// Reversed compare file group, mixing files and directories
int FileList::descendingGroupMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, true, group_index);
}


// Reversed compare file permission
int FileList::descendingPerms(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, false, perms_index);
}

// Reversed compare file permission, mixing files and directories
int FileList::descendingPermsMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, true, perms_index);
}


// Reversed compare link
int FileList::descendingLink(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, false, link_index);
}


// Reversed compare link, case insensitive
int FileList::descendingLinkCase(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, false, false, link_index);
}


// Reversed compare link, mixing files and directories
int FileList::descendingLinkMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, true, link_index);
}


// Reversed compare link, mixing files and directories, case insensitive
int FileList::descendingLinkCaseMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, false, true, link_index);
}


// Reversed compare file deletion time
int FileList::descendingDeldate(const IconItem* pa, const IconItem* pb)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;

    const FXuchar* p = (const FXuchar*)a->label.text();
    const FXuchar* q = (const FXuchar*)b->label.text();

    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }
    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    int diff = (int)b->isFolderLike() - (int)a->isFolderLike();
    if (diff)
    {
        return diff;
    }
    FXlong l = (FXlong)a->deldate - (FXlong)b->deldate;
    if (l)
    {
        return -l;
    }
    return -ascendingCase(pa, pb);
}


// Reversed compare file deletion time, mixing files and directories
int FileList::descendingDeldateMix(const IconItem* pa, const IconItem* pb)
{
    int order;
    if (compareParents(pa, pb, order))
    {
        return order;
    }
    const FileItem* a = (FileItem*)pa;
    const FileItem* b = (FileItem*)pb;

    const FXuchar* p = (const FXuchar*)a->label.text();
    const FXuchar* q = (const FXuchar*)b->label.text();

    // Directory '..' should always be on top
    if ((p[0] == '.') && (p[1] == '.') && (p[2] == '\t'))
    {
        return -1;
    }
    if ((q[0] == '.') && (q[1] == '.') && (q[2] == '\t'))
    {
        return 1;
    }

    FXlong l = (FXlong)a->deldate - (FXlong)b->deldate;
    if (l)
    {
        return -l;
    }
    return -ascendingCaseMix(pa, pb);
}


// Reversed compare original path
int FileList::descendingOrigpath(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, false, origpath_index);
}


// Reversed original path, mixing files and directories
int FileList::descendingOrigpathMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, false, false, true, origpath_index);
}


// Reversed compare original path, case insensitive
int FileList::descendingOrigpathCase(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, false, false, origpath_index);
}


// Reversed compare original path, mixing files and directories, case insensitive
int FileList::descendingOrigpathCaseMix(const IconItem* pa, const IconItem* pb)
{
    return compare(pa, pb, true, false, true, origpath_index);
}


// Force an immediate update of the list
long FileList::onCmdRefresh(FXObject*, FXSelector, void*)
{
    if (RemoteDirectory::handles(directory)) RemoteDirectory::refresh(directory);
    // Expanded archives in a local folder are read in process too
    for (const std::string& path : expandedset)
    {
        FXString nested = FXPath::absolute(directory, path.c_str());
        if (RemoteDirectory::handles(nested)) RemoteDirectory::refresh(nested);
    }
    // Force a refresh of the file association table
    if (associations)
    {
        delete associations;
        associations = new FileDict(getApp());
    }
    allowrefresh = true;
    foldersizes.clear();
    resetFolderSizes();
    scan(true);
    return 1;
}


// Allow or forbid file list refresh
void FileList::setAllowRefresh(const FXbool allow)
{
    if (allow == false)
    {
        allowrefresh = false;
    }
    else
    {
        allowrefresh = true;
    }
}


// Rescan quickly for a while and select the first new item that appears (e.g. a folder created by a script)
void FileList::boostRefresh(FXuint seconds)
{
    boostcount = seconds;
    boostdir = directory;
    boostname = "";
    knownnames.clear();
    for (int i = 0; i < getNumItems(); i++)
    {
        knownnames.insert(getItemFilename(i).text());
    }
}


void FileList::updateRemoteBusy()
{
    FXbool busy = RemoteDirectory::loading(this) || remoteChangedPending;
    if (busy != remoteBusy)
    {
        xf_setwaitcursor(getApp(), busy ? BEGIN_CURSOR : END_CURSOR);
        remoteBusy = busy;
    }
}

long FileList::onRemoteChanged(FXObject*, FXSelector, void*)
{
    if (!allowrefresh || !(flags & FLAG_UPDATE))
    {
        remoteChangedPending = true;
        updateRemoteBusy();
        return 1;
    }
    remoteChangedPending = false;
    listItems(false);
    sortItems();
    updateRemoteBusy();
    FXString failure = RemoteDirectory::error(directory);
    FXString failedPath = directory;
    FXbool failedArchive = !failure.empty() && ArchiveDirectory::handles(directory);
    FXString externalArchive = !failure.empty() && ArchiveDirectory::encryptionUnsupported(directory) ?
                               ArchiveDirectory::outerArchiveFile(directory) : FXString::null;
    for (const std::string& path : expandedset)
    {
        FXString folder = FXPath::absolute(directory, path.c_str());
        FXString nested = RemoteDirectory::error(folder);
        if (!nested.empty())
        {
            failure = nested;
            failedPath = folder;
            failedArchive = ArchiveDirectory::handles(folder);
            if (ArchiveDirectory::encryptionUnsupported(folder))
                externalArchive = ArchiveDirectory::outerArchiveFile(folder);
        }
    }
    if (!failure.empty() && !remoteBusy && failure != remoteError)
    {
        FXString mountpoint = xf_gvfsmount(directory);
        struct stat info;
        if (!mountpoint.empty() && lstat(mountpoint.text(), &info) < 0 && errno == ENOENT)
        {
            if (mainWindow->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_NETWORK_UNMOUNTED), &mountpoint))
                return 1;
        }
        remoteError = failure;
        if (failedArchive)
        {
            if (!ArchiveDirectory::offerSplitArchive(this, ArchiveDirectory::outerArchiveFile(failedPath)))
            {
                if (externalArchive.empty())
                    MessageBox::error(this, BOX_OK, _("Error"), _("Archive folder loading failed: %s"), failure.text());
                else
                    ArchiveDirectory::offerExternalArchiveManager(
                        this, externalArchive,
                        FXString(_("This archive uses encryption that Swordfish can't open.\n\n")) + failure);
            }
            if (failure == RemoteDirectory::error(directory))
                getApp()->addChore(this, ID_ARCHIVE_FAILED);
        }
        else
            MessageBox::error(this, BOX_OK, _("Error"), _("Remote folder loading failed: %s"), failure.text());
    }
    if (failure.empty()) remoteError.clear();
    return 1;
}

// Lets the owner leave an archive that can't be read
long FileList::onArchiveFailed(FXObject*, FXSelector, void*)
{
    if (target) target->tryHandle(this, FXSEL(SEL_CHORE, message), NULL);
    return 1;
}

// Refresh; don't update if user is interacting with the list
long FileList::onCmdRefreshTimer(FXObject*, FXSelector, void*)
{
    if (remoteChangedPending && allowrefresh && (flags & FLAG_UPDATE))
        onRemoteChanged(NULL, 0, NULL);
    if (RemoteDirectory::handles(directory))
    {
        if (allowrefresh && (flags & FLAG_UPDATE) &&
            loadsPreviews() && previewRevision != Preview::revision())
        {
            previewRevision = Preview::revision();
            refreshPreviews();
        }
        getApp()->addTimeout(this, ID_REFRESH_TIMER, REFRESH_INTERVAL);
        return 0;
    }
    // Don't refresh if window is minimized
    if (((FXTopWindow*)focuswindow)->isMinimized())
    {
        return 0;
    }
    // Don't refresh if not allowed
    if (flags & FLAG_UPDATE && allowrefresh)
    {
        if (boostcount > 0 && boostdir == directory)
        {
            // A mount changes a folder without changing its parent date, so rescan fully for a while
            boostcount--;
            listItems(true);
            sortItems();

            // Select the new item (ignoring entries that are not ready yet)
            int found = -1;
            if (!boostname.empty())
            {
                found = findItem(boostname);
            }
            else
            {
                for (int i = 0; i < getNumItems(); i++)
                {
                    FXString n = getItemFilename(i);
                    if (!n.empty() && knownnames.find(n.text()) == knownnames.end())
                    {
                        boostname = n;
                        found = i;
                        break;
                    }
                }
            }
            if (found >= 0)
            {
                killSelection(true);
                setCurrentItem(found, true);
                selectItem(found, true);
                makeItemVisible(found);
                if (boostcount > 3)
                {
                    boostcount = 3;
                }
            }
            if (boostcount == 0)
            {
                boostname = "";
            }
        }
        else
        {
            boostcount = 0;
            FXbool previewsChanged = loadsPreviews() && previewRevision != Preview::revision();
            previewRevision = Preview::revision();
            appLog(APP_LOG_UI, "filelist-timer-tick",
                   FXString("dir=\"") + directory + "\" counter=" + FXStringVal(counter));
            scan(false);
            if (previewsChanged)
            {
                refreshPreviews();
            }
            counter = (counter + 1) % REFRESH_FREQUENCY;
        }
    }

    // Move previews for the items on screen to the front of the queue (reverse order keeps the first on top)
    if (loadsPreviews() && Preview::pending())
    {
        for (int i = getNumItems() - 1; i >= 0; i--)
        {
            FileItem* item = (FileItem*)getItem(i);
            if (item->previewPending && isItemVisible(i))
            {
                Preview::request(getApp(), getItemPathname(i), getViewIconSize(), true);
            }
        }
    }

    // Restart timer
    getApp()->addTimeout(this, ID_REFRESH_TIMER, REFRESH_INTERVAL);
    return 0;
}


// Set current filename
void FileList::setCurrentFile(const FXString& pathname)
{
    // FIXME notify argument?
    if (!pathname.empty())
    {
        setDirectory(FXPath::directory(pathname));
        setCurrentItem(findItem(FXPath::name(pathname)));
    }
}


// Get pathname to current file, if any
FXString FileList::getCurrentFile() const
{
    if (current < 0)
    {
        return FXString::null;
    }
    return getItemPathname(current);
}


// Set directory being displayed and update the history if necessary
void FileList::setDirectory(const FXString& pathname, const FXbool histupdate, FXString prevpath)
{
    FXbool changed = false;
    xf_setwaitcursor(getApp(), BEGIN_CURSOR);

    // Only update the history if it was requested
    if (histupdate)
    {
        // At first call, allocate the history
        if (forwardhist == NULL)
        {
            forwardhist = new StringList();
        }
        if (backhist == NULL)
        {
            backhist = new StringList();
        }
        // Update the history
        else
        {
            backhist->insertFirstItem(getDirectory());
            forwardhist->removeAllItems();
        }
    }

    FXString path("");

    // FIXME notify argument?
    if (!pathname.empty())
    {
        path = RemoteDirectory::isServer(pathname) ? pathname : FXPath::absolute(directory, pathname);

        while (!RemoteDirectory::handles(path) && !FXPath::isTopDirectory(path) && !xf_isdirectory(path))
        {
            path = FXPath::upLevel(path);
        }
        if (directory != path)
        {
            // Showing the same folder again (e.g. clicking its tab) keeps the rename and the current item
            changed = true;
            getApp()->removeTimeout(this, ID_RENAME_TIMER);
            renameClickIndex = -1;
            endInlineEdit(false);
            RemoteDirectory::release(this);
            remoteChangedPending = false;
            updateRemoteBusy();
            // Remember the expanded folders of each directory, so a refresh (which bounces
            // through the root directory) or coming back to a folder restores them
            if (!directory.empty())
            {
                if (expandedmemory.size() > 64)
                {
                    expandedmemory.clear();
                }
                if (expandedset.empty())
                {
                    expandedmemory.erase(directory.text());
                }
                else
                {
                    expandedmemory[directory.text()] = expandedset;
                }
            }
            expandedset.clear();
            std::map<std::string, std::set<std::string> >::iterator mit = expandedmemory.find(xf_cleanpath(path).text());
            if (mit != expandedmemory.end())
            {
                expandedset = mit->second;
            }
            expandedstamp = 0;
            resetFolderSizes();
            directory = xf_cleanpath(path);
            freeHiddenItems();
            clearItems();
            list = NULL;
            scan(true);
        }
    }
    // If possible, select directory we came from, otherwise select first item
    if (changed && hasFocus())
    {
        int sel_index = 0;

        if (!prevpath.empty())
        {
            if (path == FXPath::upLevel(prevpath)) // Did we come from subdirectory?
            {
                // Find dir in list
                sel_index = findItem(FXPath::name(prevpath));
                if ((sel_index == -1) && getNumItems())
                {
                    // Not found, select first item
                    sel_index = 0;
                }
            }
        }

        if ((sel_index != -1) && getNumItems())
        {
            enableItem(sel_index);
            setCurrentItem(sel_index);
        }
    }

    // Autosize name column in detailed mode
    IconList::autosizeNameHeader();
    xf_setwaitcursor(getApp(), END_CURSOR);
}


// Set the pattern to filter
void FileList::setPattern(const FXString& ptrn)
{
    if (ptrn.empty())
    {
        return;
    }
    if (pattern != ptrn)
    {
        pattern = ptrn;
        scan(true);
    }
    setFocus();
}


// Change file match mode
void FileList::setMatchMode(FXuint mode)
{
    if (matchmode != mode)
    {
        matchmode = mode;
        scan(true);
    }
    setFocus();
}


// Return true if showing hidden files
FXbool FileList::shownHiddenFiles() const
{
    return (options & FILELIST_SHOWHIDDEN) != 0;
}


// Change show hidden files mode
void FileList::showHiddenFiles(FXbool shown)
{
    FXuint opts = shown ? (options | FILELIST_SHOWHIDDEN) : (options & ~FILELIST_SHOWHIDDEN);

    if (opts != options)
    {
        options = opts;
        appLog(APP_LOG_UI, "hidden-files-changed", FXString("enabled=") + (shown ? "yes" : "no"));
        scan(true);
    }
    setFocus();
}


// Return true if showing thumbnails
FXbool FileList::shownThumbnails() const
{
    return displaythumbnails;
}


FXbool FileList::loadsPreviews() const
{
    if (displaythumbnails)
    {
        return true;
    }
    return getViewMode() == VIEW_ICONS && getApp()->reg().readUnsignedEntry("OPTIONS", "icon_thumbnails", true);
}


FXbool FileList::loadPreviewIcons(FileItem* item, const FXString& pathname, FXbool isLink, FXbool isBrokenLink)
{
    item->previewable = false;
    item->previewPending = false;
    if (!item->isFile() || !loadsPreviews() || !associations || (item->state & FileItem::FIFO))
    {
        return false;
    }

    FXbool waiting = false;
    FXString cached = Preview::request(getApp(), pathname, getViewIconSize(), false, &waiting);
    item->previewPending = waiting;
    if (cached.empty() || isBrokenLink)
    {
        return false;
    }
    FXIcon* bigthumb = associations->getIconDict()->getIconSource()->loadIconFile(cached);
    if (!bigthumb)
    {
        item->previewPending = false;
        return false;
    }

    // Scaled max sizes
    FXuint max_bigthumb_size = getViewIconSize();
    FXuint max_minithumb_size = getDetailIconSize();

    // Scale in both directions: a small source image fills its cell exactly as a large one is shrunk to it
    // (owner's specification)
    FXuint w = bigthumb->getWidth();
    FXuint h = bigthumb->getHeight();
    if (w != max_bigthumb_size || h != max_bigthumb_size)
    {
        if (w >= h)
        {
            bigthumb->scale(max_bigthumb_size, FXMAX(1u, (max_bigthumb_size * h) / FXMAX(1u, w)), 1);
        }
        else
        {
            bigthumb->scale(FXMAX(1u, (max_bigthumb_size * w) / FXMAX(1u, h)), max_bigthumb_size, 1);
        }
        w = bigthumb->getWidth();
        h = bigthumb->getHeight();
    }

    // Copy the big icon to the mini icon (faster than direct rescaling)
    FXIcon* minithumb = new FXIcon(getApp());
    FXColor* tmpdata;
    if (!FXMEMDUP(&tmpdata, bigthumb->getData(), FXColor, w * h))
    {
        throw FXMemoryException(_("Unable to load image"));
    }
    minithumb->setData(tmpdata, IMAGE_OWNED, w, h);

    // Possibly scale the mini icon (best quality)
    if ((w > max_minithumb_size) || (h > max_minithumb_size))
    {
        if (w > h)
        {
            minithumb->scale(max_minithumb_size, (max_minithumb_size * h) / w, 1);
        }
        else
        {
            minithumb->scale((max_minithumb_size * w) / h, max_minithumb_size, 1);
        }
    }

    // Set thumbnail icons as owned
    if (isLink)
    {
        item->setBigIcon(bigthumb, true, biglinkbadgeicon);
        item->setMiniIcon(minithumb, true, minilinkbadgeicon);
    }
    else
    {
        item->setBigIcon(bigthumb, true);
        item->setMiniIcon(minithumb, true);
    }
    item->previewable = true;
    return true;
}


void FileList::refreshPreviews()
{
    if (!loadsPreviews())
    {
        return;
    }
    FXbool changed = false;
    FXbool dropped = false;
    for (int i = 0; i < items.no(); i++)
    {
        FileItem* item = (FileItem*)items[i];
        if (item->previewPending)
        {
            if (loadPreviewIcons(item, getItemPathname(i), item->isSymlink(), false))
            {
                scaleItemIcons(item);
                if (id())
                {
                    item->create();
                }
                changed = true;
            }
            else if (!item->previewPending && displaythumbnails)
            {
                dropped = true;
            }
        }
    }

    // A file that could not be previewed leaves the Thumbnails view
    if (dropped)
    {
        scan(true);
    }
    else if (changed)
    {
        update();
    }
}


// Change show thumbnails mode
void FileList::showThumbnails(FXbool display, FXbool keepFilesWithoutPreview)
{
    keepFilesWithoutThumbnails = display && keepFilesWithoutPreview;
    setViewMode(display ? VIEW_THUMBNAILS : VIEW_ICONS);
}

FileList::ViewMode FileList::getViewMode() const
{
    if (!(options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS)))
    {
        return VIEW_DETAILS;
    }
    return displaythumbnails ? VIEW_THUMBNAILS : VIEW_ICONS;
}

void FileList::setViewMode(ViewMode mode)
{
    displaythumbnails = mode == VIEW_THUMBNAILS;
    FXuint style = getListStyle() & ~(ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS);
    if (mode != VIEW_DETAILS)
    {
        style |= ICONLIST_BIG_ICONS;
    }
    IconList::setListStyle(style | ICONLIST_COLUMNS);
    applyZoom();
    scan(true);
    recalc();
    update();
}

void FileList::setListStyle(FXuint style)
{
    // Old small-icon settings now select the compact, row-major Icons grid.
    if (style & ICONLIST_MINI_ICONS)
    {
        style = (style & ~ICONLIST_MINI_ICONS) | ICONLIST_BIG_ICONS;
    }
    if (displaythumbnails)
    {
        style |= ICONLIST_BIG_ICONS;
    }
    IconList::setListStyle(style | ICONLIST_COLUMNS);
    applyZoom();
}

long FileList::onCmdView(FXObject*, FXSelector sel, void*)
{
    setViewMode(FXSELID(sel) == ID_SHOW_DETAILS ? VIEW_DETAILS : VIEW_ICONS);
    return 1;
}

long FileList::onUpdView(FXObject* sender, FXSelector sel, void*)
{
    FXbool checked = FXSELID(sel) == ID_SHOW_DETAILS ? getViewMode() == VIEW_DETAILS :
                                                       getViewMode() == VIEW_ICONS;
    sender->handle(this, FXSEL(SEL_COMMAND, checked ? ID_CHECK : ID_UNCHECK), NULL);
    return 1;
}

int FileList::getZoomStep() const
{
    return FXCLAMP(minZoomStep, getApp()->reg().readIntEntry("SETTINGS", zoomLevelKey, 0), maxZoomStep);
}

void FileList::applyZoom()
{
    const ZoomLevel level = zoomLevel(getZoomStep());
    const double baseScale = filePanelIconSize(getApp()) / 32.0;
    const double bigIconSize = level.iconSize * baseScale;
    const double detailIconSize = level.detailSize * filePanelDetailIconSize(getApp()) / 16.0;
    const int detailSize = (int)(detailIconSize * scalefrac + 0.5);
    getApp()->reg().writeUnsignedEntry("SETTINGS", "minithumb_size", (FXuint)(detailIconSize + 0.5));

    if (displaythumbnails)
    {
        // The Thumbnails view is sized from its own baseline, and the zoom scales that baseline: the icon
        // size and the DPI setting do not change it (owner's specification). The step is a fraction of the
        // default step, so step 0 is 100% of the chosen size.
        const double factor = double(level.iconSize) / double(zoomLevel(0).iconSize);
        const int size = quantisedThumbnailSize(thumbnailSizePreference(getApp()) * factor);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "bigthumb_size", (FXuint)size);
        setViewMetrics(size, detailSize, true);
        return;
    }

    const int bigSize = (int)(bigIconSize * scalefrac + 0.5);
    getApp()->reg().writeUnsignedEntry("SETTINGS", "bigthumb_size", (FXuint)(bigIconSize * 2 + 0.5));
    setViewMetrics(bigSize, detailSize, false);
}


void FileList::refreshIconSizes(FXApp* app)
{
    for (FileList* list : zoomLists)
    {
        if (list->getApp() == app && !(list->getListType() & FILELIST_SEARCH))
        {
            list->applyZoom();
            list->scan(true);
        }
    }
}

void FileList::scaleItemIcons(FileItem* item)
{
    FXIcon* big = sizedIcon(item->getBigIcon(), getViewIconSize());
    FXIcon* mini = sizedIcon(item->getMiniIcon(), getDetailIconSize());
    if (big)
    {
        item->setBigIcon(big, true, item->bigIconBadge);
    }
    if (mini)
    {
        item->setMiniIcon(mini, true, item->miniIconBadge);
    }
}

long FileList::onCmdZoom(FXObject*, FXSelector sel, void*)
{
    int step = FXSELID(sel) == ID_ZOOM_RESET ? 0 :
               FXCLAMP(minZoomStep, getZoomStep() + (FXSELID(sel) == ID_ZOOM_IN ? 1 : -1), maxZoomStep);
    getApp()->reg().writeIntEntry("SETTINGS", zoomLevelKey, step);
    refreshIconSizes(getApp());
    return 1;
}

long FileList::onMouseWheel(FXObject* sender, FXSelector sel, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    if (!(event->state & CONTROLMASK) || (getListType() & FILELIST_SEARCH))
        return FXScrollArea::onVMouseWheel(sender, sel, ptr);
    onCmdZoom(this, FXSEL(SEL_COMMAND, event->code > 0 ? ID_ZOOM_IN : ID_ZOOM_OUT), NULL);
    return 1;
}

long FileList::onUpdZoom(FXObject* sender, FXSelector sel, void*)
{
    FXbool enabled = FXSELID(sel) == ID_ZOOM_RESET ||
                     (FXSELID(sel) == ID_ZOOM_IN ? getZoomStep() < maxZoomStep : getZoomStep() > minZoomStep);
    sender->handle(this, FXSEL(SEL_COMMAND, enabled ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}

void FileList::refreshSort()
{
    if (options & FILELIST_SEARCH) sortItems();
    else scan(true);
}


void FileList::prepareSortColumns()
{
    name_index = getHeaderIndex(ID_COL_NAME);
    size_index = getHeaderIndex(ID_COL_SIZE);
    type_index = getHeaderIndex(ID_COL_TYPE);
    ext_index = getHeaderIndex(ID_COL_EXT);
    date_index = getHeaderIndex(ID_COL_DATE);
    user_index = getHeaderIndex(ID_COL_USER);
    group_index = getHeaderIndex(ID_COL_GROUP);
    perms_index = getHeaderIndex(ID_COL_PERMS);
    link_index = getHeaderIndex(ID_COL_LINK);
    dirname_index = getHeaderIndex(ID_COL_DIRNAME);
    origpath_index = getHeaderIndex(ID_COL_ORIGPATH);
    deldate_index = getHeaderIndex(ID_COL_DELDATE);
}


void FileList::sortItems()
{
    prepareSortColumns();
    if (options & FILELIST_SEARCH)
    {
        getApp()->removeTimeout(this, ID_SEARCH_SORT);
        searchSorting = false;
        if (sortfunc && items.no() > 512)
        {
            searchSorting = true;
            searchSortRevision = itemRevision;
            searchSortFunction = sortfunc;
            for (searchSortGap = 1; searchSortGap <= items.no() / 9; searchSortGap = 3 * searchSortGap + 1) {}
            searchSortIndex = searchSortGap;
            getApp()->addTimeout(this, ID_SEARCH_SORT, 1);
            return;
        }
    }
    IconList::sortItems();
    if (!displaythumbnails || (options & FILELIST_SEARCH))
    {
        return;
    }
    IconItem* currentItem = current >= 0 ? items[current] : NULL;
    IconItem* anchorItem = anchor >= 0 ? items[anchor] : NULL;
    IconItem* extentItem = extent >= 0 ? items[extent] : NULL;
    std::vector<IconItem*> ordered;
    for (int pass = 0; pass < 2; ++pass)
    {
        for (int i = 0; i < items.no(); ++i)
        {
            if (((FileItem*)items[i])->isDirectory() == (pass == 0))
            {
                ordered.push_back(items[i]);
            }
        }
    }
    for (int i = 0; i < items.no(); ++i)
    {
        items[i] = ordered[i];
        if (items[i] == currentItem) current = i;
        if (items[i] == anchorItem) anchor = i;
        if (items[i] == extentItem) extent = i;
    }
    update();
}


long FileList::onSearchSortTimer(FXObject*, FXSelector, void*)
{
    if (!searchSorting) return 1;
    if (isInlineEditing() || getApp()->getModalWindow())
    {
        getApp()->addTimeout(this, ID_SEARCH_SORT, 20);
        return 1;
    }
    if (itemRevision != searchSortRevision || sortfunc != searchSortFunction)
    {
        sortItems();
        return 1;
    }

    prepareSortColumns();
    int* positions[] = {&current, &anchor, &extent, &viewable};
    IconItem* tracked[ARRAYNUMBER(positions)];
    for (size_t i = 0; i < ARRAYNUMBER(positions); ++i)
        tracked[i] = *positions[i] >= 0 && *positions[i] < items.no() ? items[*positions[i]] : NULL;

    const FXlong deadline = FXThread::time() + 8000000LL;
    FXbool changed = false;
    while (searchSortGap > 0 && FXThread::time() < deadline)
    {
        if (searchSortIndex >= items.no())
        {
            searchSortGap /= 3;
            searchSortIndex = searchSortGap;
            continue;
        }
        IconItem* item = items[searchSortIndex];
        int index = searchSortIndex;
        while (index >= searchSortGap && sortfunc(items[index - searchSortGap], item) > 0)
        {
            items[index] = items[index - searchSortGap];
            index -= searchSortGap;
            changed = true;
        }
        items[index] = item;
        ++searchSortIndex;
    }
    if (changed)
    {
        for (int i = 0; i < items.no(); ++i)
            for (size_t j = 0; j < ARRAYNUMBER(positions); ++j)
                if (items[i] == tracked[j]) *positions[j] = i;
        update();
    }
    if (searchSortGap > 0)
    {
        getApp()->addTimeout(this, ID_SEARCH_SORT, 1);
    }
    else
    {
        searchSorting = false;
    }
    return 1;
}


// Return true if showing directories only
FXbool FileList::showOnlyDirectories() const
{
    return (options & FILELIST_SHOWDIRS) != 0;
}


// Change show directories only mode
void FileList::showOnlyDirectories(FXbool shown)
{
    FXuint opts = shown ? (options | FILELIST_SHOWDIRS) : (options & ~FILELIST_SHOWDIRS);

    if (opts != options)
    {
        options = opts;
        scan(true);
    }
    setFocus();
}


// Tabs separate the displayed label columns, so a displayed field must not
// contain one: the exact name and path live in FileItem::itemName/itemPath (H-09)
static FXString displayText(const FXString& text)
{
    FXString shown = text;
    shown.substitute('\t', ' ');
    return shown;
}


// Create custom item
IconItem* FileList::createItem(const FXString& text, FXIcon* big, FXIcon* mini, void* ptr)
{
    return new FileItem(getApp(), text, big, mini, ptr);
}


// Is directory
FXbool FileList::isItemDirectory(int index) const
{
    if ((FXuint)index >= (FXuint)items.no())
    {
        fprintf(stderr, "%s::isItemDirectory: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return (((FileItem*)items[index])->state & FileItem::FOLDER) != 0;
}


// Return true if item is an archive shown as a folder
FXbool FileList::isItemArchive(int index) const
{
    return (index >= 0) && (index < items.no()) && ((FileItem*)items[index])->isArchive();
}


// Is file
FXbool FileList::isItemFile(int index) const
{
    if ((FXuint)index >= (FXuint)items.no())
    {
        fprintf(stderr, "%s::isItemFile: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return (((FileItem*)items[index])->state &
            (FileItem::FOLDER | FileItem::CHARDEV | FileItem::BLOCKDEV | FileItem::FIFO | FileItem::SOCK)) == 0;
}


// Is executable
FXbool FileList::isItemExecutable(int index) const
{
    if ((FXuint)index >= (FXuint)items.no())
    {
        fprintf(stderr, "%s::isItemExecutable: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return (((FileItem*)items[index])->state & FileItem::EXECUTABLE) != 0;
}


// Is link
FXbool FileList::isItemLink(int index) const
{
    if ((FXuint)index >= (FXuint)items.no())
    {
        fprintf(stderr, "%s::isItemLink: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return (((FileItem*)items[index])->state & FileItem::SYMLINK) != 0;
}


// Get file name from item at index
FXString FileList::getItemFilename(int index) const
{
    if ((FXuint)index >= (FXuint)items.no())
    {
        fprintf(stderr, "%s::getItemFilename: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    const FileItem* item = (const FileItem*)items[index];
    if ((options & FILELIST_SEARCH) && !item->itemPath.empty())
    {
        return FXPath::name(item->itemPath);
    }
    // The displayed label cannot carry the name: tabs separate its columns (H-09)
    if (!item->itemName.empty())
    {
        return item->itemName;
    }
    FXString label = item->getText();
    return label.section('\t', 0);
}


// Get pathname from item at index, relatively to the current directory
FXString FileList::getItemPathname(int index) const
{
    if ((FXuint)index >= (FXuint)items.no())
    {
        fprintf(stderr, "%s::getItemPathname: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    const FXString name = getItemFilename(index);
    // Search results and trash rows keep their physical full path
    if ((options & FILELIST_SEARCH) || (inTrash && name != ".."))
    {
        return getItemFullPathname(index);
    }
    if (RemoteDirectory::isServer(directory))
    {
        gchar* escaped = g_uri_escape_string(name.text(), NULL, false);
        FXString path = directory + "/" + escaped;
        g_free(escaped);
        return path;
    }
    return FXPath::absolute(directory, name);
}


// Exact name of the item being edited in place (the displayed label omits tabs)
FXString FileList::inlineItemName(int index) const
{
    if ((FXuint)index >= (FXuint)items.no())
    {
        return FXString::null;
    }
    return getItemFilename(index);
}


// Point a search result at another path, e.g. after it was renamed
void FileList::setSearchResultPath(int index, const FXString& path)
{
    if (!(options & FILELIST_SEARCH) || (index < 0) || (index >= items.no()))
    {
        return;
    }
    ((FileItem*)items[index])->itemPath = path;
    setItemText(index, displayText(FXPath::name(path)) + "\t\t\t\t\t\t\t\t\t\t\t" + displayText(path));
    updateItems(true, index, 1);
    sortItems();
}


// Get full pathname from item at index, independent of the displayed columns
FXString FileList::getItemFullPathname(int index) const
{
    if ((FXuint)index >= (FXuint)items.no())
    {
        fprintf(stderr, "%s::getItemFullPathname: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    const FileItem* item = (const FileItem*)items[index];
    if (!item->itemPath.empty())
    {
        return item->itemPath;
    }
    FXString label = item->getText();
    return label.rafter('\t');
}


// Get associations (if any) from the file
FileAssoc* FileList::getItemAssoc(int index) const
{
    if ((FXuint)index >= (FXuint)items.no())
    {
        fprintf(stderr, "%s::getItemAssoc: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return ((FileItem*)items[index])->assoc;
}


// Return file size of the item
FXulong FileList::getItemFileSize(int index) const
{
    if ((FXuint)index >= (FXuint)items.no())
    {
        fprintf(stderr, "%s::getItemFileSize: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return ((FileItem*)items[index])->size;
}


// Change associations table; force a rescan so as to
// update the bindings in each item to the new associations
void FileList::setAssociations(FileDict* assocs)
{
    if (associations != assocs)
    {
        associations = assocs;
        scan(true);
    }
    setFocus();
}


// Change header size
void FileList::setHeaderSize(FXuint index, FXuint size)
{
    if (index >= (FXuint)getNumHeaders())
    {
        appLog(APP_LOG_ERRORS, "file-list-header-index-invalid", FXString(getClassName()) + "::setHeaderSize");
        return;
    }

    if (getHeaderId(index) == ID_COL_ORIGPATH)
    {
        origpath_size = size;
    }
    else if (getHeaderId(index) == ID_COL_DELDATE)
    {
        deldate_size = size;
    }
    else
    {
        if ((FXuint)index >= (FXuint)header->getNumItems())
        {
            fprintf(stderr, "%s::setHeaderSize: index out of range.\n", getClassName());
            exit(EXIT_FAILURE);
        }
        else
        {
            header->setItemSize(index, size);
        }
    }
}


// Get header size
int FileList::getHeaderSize(FXuint index)
{
    if (index >= (FXuint)getNumHeaders())
    {
        appLog(APP_LOG_ERRORS, "file-list-header-index-invalid", FXString(getClassName()) + "::getHeaderSize");
        return 0;
    }

    if (getHeaderId(index) == ID_COL_ORIGPATH)
    {
        return origpath_size;
    }

    if (getHeaderId(index) == ID_COL_DELDATE)
    {
        return deldate_size;
    }

    return header->getItemSize(index);
}


// Update refresh timer if the window is unminimized
// Expand or collapse the folder at index (forcestate: 1 expand, 0 collapse, -1 toggle)
void FileList::toggleExpand(int index, int forcestate)
{
    if ((index < 0) || (index >= items.no()) || (options & FILELIST_SEARCH) ||
        (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS)))
    {
        return;
    }
    FileItem* item = (FileItem*)items[index];
    if (item->treeMark < 1)
    {
        return;
    }
    std::string rel = item->label.section('\t', 0).text();
    FXbool expanded = (expandedset.count(rel) > 0);
    FXbool want = (forcestate < 0) ? !expanded : (forcestate == 1);
    if (want == expanded)
    {
        return;
    }
    xf_setwaitcursor(getApp(), BEGIN_CURSOR);
    if (want)
    {
        expandedset.insert(rel);
    }
    else
    {
        // Collapse the folder and everything below it
        std::string sub = rel + "/";
        for (std::set<std::string>::iterator it = expandedset.begin(); it != expandedset.end();)
        {
            if ((*it == rel) || (it->compare(0, sub.length(), sub) == 0))
            {
                RemoteDirectory::release(this, FXPath::absolute(directory, it->c_str()));
                it = expandedset.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }
    listItems(false);
    sortItems();
    updateRemoteBusy();
    xf_setwaitcursor(getApp(), END_CURSOR);
}


// Click on the expander arrow of a folder
long FileList::onLeftBtnPress(FXObject* sender, FXSelector sel, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    cancelSelectionReduce();

    getApp()->removeTimeout(this, ID_RENAME_TIMER);
    renameClickIndex = -1;

    // A click in the list while renaming commits the new name
    if (isInlineEditing())
    {
        endInlineEdit(true);
        return 1;
    }

    // Clicking the name of the only selected item again starts renaming it, unless it becomes a double click.
    // The window must be active, but the list itself may not have the focus yet (after clicking a tab, the
    // other panel or the folder tree), otherwise the first click back on the item would be lost
    if (isEnabled() && hasInlineEditTarget() && panelActive && getShell()->hasFocus() &&
        (single_click == SINGLE_CLICK_NONE) &&
        (event->click_count == 1) && !(event->state & (SHIFTMASK | CONTROLMASK | ALTMASK | METAMASK)))
    {
        int index = getItemAt(event->win_x, event->win_y, event->state);
        int tx, ty, tw, th, ax, aw;
        if ((index > 0 || ((index == 0) && (getItemFilename(0) != ".."))) &&
            items[index]->isSelected() && (getNumSelectedItems() == 1) &&
            getItemLabelRect(index, tx, ty, tw, th, ax, aw) &&
            ((options & ICONLIST_BIG_ICONS) ?
             ((event->win_x >= tx) && (event->win_x < tx + tw) && (event->win_y >= ty) && (event->win_y < ty + th)) :
             // In the list views, anywhere in the name cell of the row counts, not only on the text
             ((event->win_x >= tx) && (event->win_x < ax + aw))))
        {
            renameClickIndex = index;
            renameClickLabel = items[index]->getText().section('\t', 0);
        }
    }

    if (isEnabled() && !(options & FILELIST_SEARCH) && !(options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS)))
    {
        int index = getItemAt(event->win_x, event->win_y, event->state);
        if ((index >= 0) && (index < items.no()))
        {
            FileItem* item = (FileItem*)items[index];
            int mx = pos_x + 2 + item->treeDepth * TREE_INDENT;
            if ((item->treeMark > 0) && (event->win_x >= mx) && (event->win_x < mx + TREE_MARK_W))
            {
                setFocus();
                toggleExpand(index);
                return 1;
            }
        }
    }
    return IconList::onLeftBtnPress(sender, sel, ptr);
}


// A plain click released on the selected item arms the slow click rename
long FileList::onLeftBtnRelease(FXObject* sender, FXSelector sel, void* ptr)
{
    FXuint flg = flags;
    long ret = IconList::onLeftBtnRelease(sender, sel, ptr);
    if ((renameClickIndex >= 0) && (flg & FLAG_PRESSED) && !(flg & (FLAG_DODRAG | FLAG_LASSO)))
    {
        getApp()->addTimeout(this, ID_RENAME_TIMER, getApp()->getClickSpeed() + 150);
    }
    else
    {
        renameClickIndex = -1;
    }
    return ret;
}


long FileList::onRenameTimer(FXObject*, FXSelector, void*)
{
    int index = renameClickIndex;
    renameClickIndex = -1;
    if ((index >= 0) && (index == current) && (index < items.no()) && items[index]->isSelected() &&
        (getNumSelectedItems() == 1) && (items[index]->getText().section('\t', 0) == renameClickLabel) &&
        hasFocus() && !isInlineEditing())
    {
        beginInlineRename(index);
    }
    return 1;
}


// Edit the name of an item in place, the extension of files is left unselected
FXbool FileList::beginInlineRename(int index)
{
    getApp()->removeTimeout(this, ID_RENAME_TIMER);
    renameClickIndex = -1;
    if (!hasInlineEditTarget() || (index < 0) || (index >= items.no()) ||
        (!(options & FILELIST_SEARCH) && RemoteDirectory::handles(directory)))
    {
        return false;
    }
    FXString name = FXPath::name(getItemFilename(index));
    if (name.empty() || (name == "..") || (name == ".") || ArchiveDirectory::contains(getItemPathname(index)))
    {
        return false;
    }
    int end = name.length();
    if (!isItemDirectory(index))
    {
        int pos = name.rfind('.');
        if (pos > 0)
        {
            end = pos;
        }
    }
    return startInlineEdit(index, name, 0, end);
}


// Right and Left keys expand and collapse the current folder
long FileList::onKeyPress(FXObject* sender, FXSelector sel, void* ptr)
{
    flushSelectionReduce();
    FXEvent* event = (FXEvent*)ptr;

    getApp()->removeTimeout(this, ID_RENAME_TIMER);
    renameClickIndex = -1;
    if (forwardInlineEditorKey(sender, sel, ptr))
    {
        return 1;
    }

    if (isEnabled() && (current >= 0) && !(event->state & (SHIFTMASK | CONTROLMASK | ALTMASK)) &&
        ((event->code == KEY_Right) || (event->code == KEY_Left) ||
         (event->code == KEY_KP_Right) || (event->code == KEY_KP_Left)))
    {
        FileItem* item = (FileItem*)items[current];
        FXbool right = (event->code == KEY_Right) || (event->code == KEY_KP_Right);
        if ((item->treeMark == 1) && right)
        {
            toggleExpand(current, 1);
            return 1;
        }
        if ((item->treeMark == 2) && !right)
        {
            toggleExpand(current, 0);
            return 1;
        }
    }
    return IconList::onKeyPress(sender, sel, ptr);
}


long FileList::onUpdRefreshTimer(FXObject*, FXSelector, void*)
{
    static FXbool prevMinimized = true;
    static FXbool minimized = true;

    prevMinimized = minimized;
    if (((FXTopWindow*)focuswindow)->isMinimized())
    {
        minimized = false;
    }
    else
    {
        minimized = true;
    }

    // Update refresh timer
    if ((prevMinimized == false) && (minimized == true))
    {
        onCmdRefreshTimer(0, 0, 0);
    }

    return 1;
}


// Scan items to see if listing is necessary
void FileList::scan(FXbool force)
{
    if (!(options & FILELIST_SEARCH) && RemoteDirectory::handles(directory))
    {
        listItems(force);
        sortItems();
        updateRemoteBusy();
        return;
    }
    // Start wait cursor if refresh forced (use custom function)
    if (force)
    {
        xf_setwaitcursor(getApp(), BEGIN_CURSOR);
    }

    // Special case where the file list is a search list
    if (options & FILELIST_SEARCH)
    {
        // Large result lists are checked a slice at a time so the refresh never stalls the window
        const int slice = 2000;
        FXbool updated;
        if (force || getNumItems() <= slice)
        {
            updated = updateItems(force);
            searchRefreshPos = 0;
        }
        else
        {
            if (searchRefreshPos >= getNumItems())
            {
                searchRefreshPos = 0;
            }
            const int before = getNumItems();
            updated = updateItems(false, searchRefreshPos, slice);
            searchRefreshPos += slice - (before - getNumItems());
        }
        if (updated)
        {
            sortItems(); // Only sort if search list was updated
        }
    }
    // Normal case
    else
    {
        struct stat info;

        // Stat the current directory
        if (xf_info(directory, info))
        {
            // New date of directory
            FXTime newdate = (FXTime)FXMAX(info.st_mtime, info.st_ctime);

            // Forced, directory date was changed, or failed to get proper date or counter expired
            // FUSE mounts (archivemount, sshfs...) often don't update the folder date when contents change
            FXbool fusedir = false;
#if defined(linux)
            struct statfs fsinfo;
            if (statfs(directory.text(), &fsinfo) == 0 && fsinfo.f_type == 0x65735546)
            {
                fusedir = (counter % 3 == 0);
            }
#endif
            // Changes inside expanded sub folders don't change the date of the current folder
            FXbool subchanged = false;
            if (!expandedset.empty() && !(options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS)))
            {
                FXTime sum = 0;
                for (std::set<std::string>::iterator it = expandedset.begin(); it != expandedset.end(); ++it)
                {
                    struct stat sinfo;
                    if (xf_info(FXPath::absolute(directory, it->c_str()), sinfo))
                    {
                        sum += (FXTime)FXMAX(sinfo.st_mtime, sinfo.st_ctime);
                    }
                }
                if (sum != expandedstamp)
                {
                    expandedstamp = sum;
                    subchanged = true;
                }
            }
            if (force || subchanged || (timestamp != newdate) || (counter == 0) || fusedir ||
                (inTrash && counter % 3 == 0))
            {
                FXString reason = force ? "forced" : (subchanged ? "subfolder-changed" :
                    ((timestamp != newdate) ? "mtime-changed" :
                    ((counter == 0) ? "counter-zero" :
                    (fusedir ? "fuse-rescan" : "trash-cycle"))));
                appLog(APP_LOG_UI, "filelist-rescan-trigger",
                       FXString("dir=\"") + directory + "\" reason=" + reason);
                // And do the refresh
#if defined(linux)
                refreshMtdevices();
#endif
                listItems(force);
                sortItems();

                // Remember when we did this
                timestamp = newdate;
            }
        }
        // Move to higher directory
        else
        {
            setDirectory(FXPath::upLevel(directory));
        }
    }

    // Stop wait cursor if refresh forced (use custom function)
    if (force)
    {
        xf_setwaitcursor(getApp(), END_CURSOR);
    }
}


// Set labels for file and search lists
void FileList::setItemLabels(FXuint* idCol, FXuint* idColTrash, FXbool inTrash, FXString filename, FXString dirname,
                             FXString hsize, FXString filetype, FXString ext, FXString mod, FXString usrid,
                             FXString grpid, FXString perms, FXString linkpath, FXString origpath, FXString del,
                             FXString pathname, FXString* labels)
{
    // In Trash
    if (!(options & FILELIST_SEARCH) && inTrash)
    {
        for (FXuint i = 0; i < nbColsTrash; i++)
        {
            switch (idColTrash[i])
            {
            case ID_COL_NAME:
                labels[i] = filename;
                break;

            case ID_COL_ORIGPATH:
                labels[i] = origpath;
                break;

            case ID_COL_SIZE:
                labels[i] = hsize;
                break;

            case ID_COL_TYPE:
                labels[i] = filetype;
                break;

            case ID_COL_EXT:
                labels[i] = ext;
                break;

            case ID_COL_DATE:
                labels[i] = mod;
                break;

            case ID_COL_DELDATE:
                labels[i] = del;
                break;

            case ID_COL_USER:
                labels[i] = usrid;
                break;

            case ID_COL_GROUP:
                labels[i] = grpid;
                break;

            case ID_COL_PERMS:
                labels[i] = perms;
                break;

            case ID_COL_LINK:
                if (linkpath.length() != 0)
                {
                    labels[i] = "-> " + linkpath;
                }
                else
                {
                    labels[i] = linkpath;                    
                }
                break;
            }
        }

        // Pathname is always at last position
        labels[NMAX_COLS + 2] = pathname;
    }
    // Not in Trash
    else
    {
        for (FXuint i = 0; i < nbCols; i++)
        {
            switch (idCol[i])
            {
            case ID_COL_NAME:
                labels[i] = filename;
                break;

            case ID_COL_DIRNAME:
                labels[i] = dirname;
                break;

            case ID_COL_SIZE:
                labels[i] = hsize;
                break;

            case ID_COL_TYPE:
                labels[i] = filetype;
                break;

            case ID_COL_EXT:
                labels[i] = ext;
                break;

            case ID_COL_DATE:
                labels[i] = mod;
                break;

            case ID_COL_USER:
                labels[i] = usrid;
                break;

            case ID_COL_GROUP:
                labels[i] = grpid;
                break;

            case ID_COL_PERMS:
                labels[i] = perms;
                break;

            case ID_COL_LINK:
                if (linkpath.length() != 0)
                {
                    labels[i] = "-> " + linkpath;
                }
                else
                {
                    labels[i] = linkpath;                    
                }
                break;
            }
        }

        // Pathname is always at last position
        labels[NMAX_COLS + 2] = pathname;
    }
}


// Update the list (used in a search list)
FXbool FileList::updateItems(FXbool force, int first, int count)
{
    FXString grpid, usrid, perms, linkpath, mod, ext, del;
    FXString filename, dirname, pathname;
    FileItem* item;
    FileAssoc* fileassoc;
    FXString filetype, lowext;
    FXIcon* big, * mini;
    time_t filemtime, filectime;
    struct stat info, linfo;
    FXbool isLink, isBrokenLink, isLinkToDir;
    FXbool updated = false;

    // Name lookups read the system user and group files, so do each one once per update
    std::map<uid_t, FXString> usernames;
    std::map<gid_t, FXString> groupnames;

    // Creating an item renders its shared icons, so in a batch each icon only needs it once
    std::set<FXIcon*> createdicons;

    // Loop over the requested items (removed items shorten the range)
    int last = (count < 0) ? getNumItems() : FXMIN(getNumItems(), first + count);
    for (int u = first; u < last; u++)
    {
        // Current item
        item = (FileItem*)getItem(u);
        pathname = getItemFullPathname(u);
        dirname = FXPath::directory(pathname);
        filename = FXPath::name(pathname);

        // Get file/link info and indicate if it is a link
        if (xf_lstat(pathname.text(), &linfo) != 0)
        {
            removeItem(u, true);
            u--;
            last--;
            continue;
        }
        isLink = S_ISLNK(linfo.st_mode);

        // Find if it is a broken link or a link to a directory
        isBrokenLink = false;
        isLinkToDir = false;
        if (isLink)
        {
            if (xf_stat(pathname.text(), &info) != 0)
            {
                isBrokenLink = true;
            }
            else if (S_ISDIR(info.st_mode))
            {
                isLinkToDir = true;
            }

            linkpath = xf_cleanpath(xf_readlink(pathname));
        }
        else
        {
            linkpath = "";
        }

        // If not a directory, nor a link to a directory and we want only directories, skip it
        if (!isLinkToDir && !S_ISDIR(linfo.st_mode) && (options & FILELIST_SHOWDIRS))
        {
            continue;
        }

        // File times
        filemtime = linfo.st_mtime;
        filectime = linfo.st_ctime;

        // Update only if the item has changed (mtime or ctime)
        if (force || (item->date != filemtime) || (item->cdate != filectime))
        {
            // Indicate that the list was updated
            updated = true;

            // Obtain user name
            auto knownuser = usernames.find(linfo.st_uid);
            if (knownuser == usernames.end())
            {
                knownuser = usernames.insert(std::make_pair(linfo.st_uid, FXSystem::userName(linfo.st_uid))).first;
            }
            usrid = knownuser->second;

            // Obtain group name
            auto knowngroup = groupnames.find(linfo.st_gid);
            if (knowngroup == groupnames.end())
            {
                knowngroup = groupnames.insert(std::make_pair(linfo.st_gid, FXSystem::groupName(linfo.st_gid))).first;
            }
            grpid = knowngroup->second;

            // Permissions (caution : we don't use the FXSystem::modeString() function because
            // it seems to be incompatible with the info.st_mode format)
            perms = xf_permissions(linfo.st_mode);

            // Mod time
            mod = FXSystem::time("%x %X", filemtime);

            del = "";
            ext = "";
            // Obtain the extension for files only
            if (!S_ISDIR(linfo.st_mode))
            {
                ext = FXPath::name(pathname).rafter('.', 2).lower();
                if ((ext == "tar.gz") || (ext == "tar.bz2") || (ext == "tar.xz") || (ext == "tar.zst") ||
                    (ext == "tar.z")) // Special cases
                {
                    // Do nothing
                }
                else
                {
                    ext = FXPath::extension(pathname).lower();
                }
            }

            // Obtain the stat info on the file itself
            if (xf_stat(pathname.text(), &info) != 0)
            {
                // Except in the case of a broken link
                if (isBrokenLink)
                {
                    int ret = xf_lstat(pathname.text(), &info);
                    if (ret < 0)  // Should not happen
                    {
                        fprintf(stderr, "%s", strerror(errno));
                    }
                }
                else
                {
                    removeItem(u, true);
                    u--;
                    last--;
                    continue;
                }
            }

            // Set item flags from the obtained info
            if (S_ISDIR(info.st_mode))
            {
                item->state |= FileItem::FOLDER;
            }
            else
            {
                item->state &= ~FileItem::FOLDER;
            }
            if (S_ISLNK(info.st_mode))
            {
                item->state |= FileItem::SYMLINK;
            }
            else
            {
                item->state &= ~FileItem::SYMLINK;
            }
            if (S_ISCHR(info.st_mode))
            {
                item->state |= FileItem::CHARDEV;
            }
            else
            {
                item->state &= ~FileItem::CHARDEV;
            }
            if (S_ISBLK(info.st_mode))
            {
                item->state |= FileItem::BLOCKDEV;
            }
            else
            {
                item->state &= ~FileItem::BLOCKDEV;
            }
            if (S_ISFIFO(info.st_mode))
            {
                item->state |= FileItem::FIFO;
            }
            else
            {
                item->state &= ~FileItem::FIFO;
            }
            if (S_ISSOCK(info.st_mode))
            {
                item->state |= FileItem::SOCK;
            }
            else
            {
                item->state &= ~FileItem::SOCK;
            }
            if ((info.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) && !(S_ISDIR(info.st_mode) || S_ISCHR(info.st_mode) ||
                                                                    S_ISBLK(info.st_mode) || S_ISFIFO(info.st_mode) ||
                                                                    S_ISSOCK(info.st_mode)))
            {
                item->state |= FileItem::EXECUTABLE;
            }
            else
            {
                item->state &= ~FileItem::EXECUTABLE;
            }

            // We can drag items
            item->state |= FileItem::DRAGGABLE;

            // Assume no associations
            fileassoc = NULL;

            // Determine icons and type
            if (item->state & FileItem::FOLDER)
            {
                if (!xf_isreadexecutable(pathname))
                {
                    big = bigfolderlockedicon;
                    mini = minifolderlockedicon;
                    filetype = _("Folder");
                }
                else
                {
                    big = bigfoldericon;
                    mini = minifoldericon;
                    filetype = _("Folder");
                }
            }
            else if (item->state & FileItem::CHARDEV)
            {
                big = bigchardevicon;
                mini = minichardevicon;
                filetype = _("Character Device");
            }
            else if (item->state & FileItem::BLOCKDEV)
            {
                big = bigblockdevicon;
                mini = miniblockdevicon;
                filetype = _("Block Device");
            }
            else if (item->state & FileItem::FIFO)
            {
                big = bigpipeicon;
                mini = minipipeicon;
                filetype = _("Named Pipe");
            }
            else if (item->state & FileItem::SOCK)
            {
                big = bigsocketicon;
                mini = minisocketicon;
                filetype = _("Socket");
            }
            else if (item->state & FileItem::EXECUTABLE)
            {
                big = bigexecicon;
                mini = miniexecicon;
                filetype = _("Executable");
                if (associations)
                {
                    fileassoc = associations->findFileBinding(pathname.text());
                }
            }
            else
            {
                big = bigdocicon;
                mini = minidocicon;
                filetype = _("Document");
                if (associations)
                {
                    fileassoc = associations->findFileBinding(pathname.text());
                }
            }

            // If association is found, use it
            if (fileassoc)
            {
                // Don't use associations when the file name is also an extension name (ex: zip, rar, tar, etc.)
                // and is not executable
                if (!(FXPath::name(pathname) == fileassoc->key) || !(item->state & FileItem::EXECUTABLE))
                {
                    filetype = fileassoc->extension.text();

                    if (fileassoc->bigicon)
                    {
                        big = fileassoc->bigicon;
                    }
                    if (fileassoc->miniicon)
                    {
                        mini = fileassoc->miniicon;
                    }
                }
            }

            // Symbolic links have a specific type
            if (isBrokenLink)
            {
                filetype = _("Broken Link");
            }
            else if (isLink)
            {
                // Referred file is executable
                if (item->state & FileItem::EXECUTABLE)
                {
                    filetype = FXString(_("Link to ")) + _("Executable");
                }
                else
                {
                    if (associations)
                    {
                        // Don't forget to remove trailing '/' here!
                        fileassoc = associations->findFileBinding(linkpath.text());
                        if (fileassoc && (fileassoc->extension != ""))
                        {
                            filetype = _("Link to ") + fileassoc->extension;

                            if (fileassoc->bigicon)
                            {
                                big = fileassoc->bigicon;
                            }
                            if (fileassoc->miniicon)
                            {
                                mini = fileassoc->miniicon;
                            }
                        }
                        // If no association found, get the link file type from the referred file type
                        else
                        {
                            if (item->state & FileItem::FOLDER)
                            {
                                filetype = _("Folder");
                            }
                            else if (item->state & FileItem::CHARDEV)
                            {
                                filetype = _("Character Device");
                            }
                            else if (item->state & FileItem::BLOCKDEV)
                            {
                                filetype = _("Block Device");
                            }
                            else if (item->state & FileItem::FIFO)
                            {
                                filetype = _("Named Pipe");
                            }
                            else if (item->state & FileItem::SOCK)
                            {
                                filetype = _("Socket");
                            }
                            else if (item->state & FileItem::EXECUTABLE)
                            {
                                filetype = _("Executable");
                            }
                            else
                            {
                                filetype = _("Document");
                            }

                            filetype = _("Link to ") + filetype;
                        }
                    }
                }
            }

            // Don't display the file size for directories
            FXString hsize;
            if (S_ISDIR(linfo.st_mode))
            {
                hsize = "";
            }
            else
            {
                char size[64];
#if __WORDSIZE == 64
                snprintf(size, sizeof(size), "%lu", (FXulong)linfo.st_size);
#else
                snprintf(size, sizeof(size), "%llu", (FXulong)linfo.st_size);
#endif
                hsize = xf_humansize(size);
            }

            // Set item icons
            if (isLink)
            {
                if (isBrokenLink)
                {
                    item->setBigIcon(bigbrokenlinkicon);
                    item->setMiniIcon(minibrokenlinkicon);
                }
                else
                {
                    item->setBigIcon(big, false, biglinkbadgeicon);
                    item->setMiniIcon(mini, false, minilinkbadgeicon);
                }
            }
            else
            {
                item->setBigIcon(big);
                item->setMiniIcon(mini);
            }

            // Attempt to load thumbnails for image files
            loadPreviewIcons(item, pathname, isLink, isBrokenLink);

            // Set other item attributes
            item->size = (FXulong)linfo.st_size;
            item->assoc = fileassoc;
            item->date = filemtime;
            item->cdate = filectime;

#if defined(linux)
            // Devices have a specific icon
            if (fsdevices->find(pathname.text()))
            {
                filetype = _("Mount Point");

                if (xf_strequal(fsdevices->find(pathname.text()), "harddrive"))
                {
                    item->setBigIcon(bigharddriveicon);
                    item->setMiniIcon(miniharddriveicon);
                }
                else if (xf_strequal(fsdevices->find(pathname.text()), "nfsdisk"))
                {
                    item->setBigIcon(bignetdriveicon);
                    item->setMiniIcon(mininetdriveicon);
                }
                else if (xf_strequal(fsdevices->find(pathname.text()), "smbdisk"))
                {
                    item->setBigIcon(bignetdriveicon);
                    item->setMiniIcon(mininetdriveicon);
                }
                else if (xf_strequal(fsdevices->find(pathname.text()), "floppy"))
                {
                    item->setBigIcon(bigfloppyicon);
                    item->setMiniIcon(minifloppyicon);
                }
                else if (xf_strequal(fsdevices->find(pathname.text()), "cdrom"))
                {
                    item->setBigIcon(bigcdromicon);
                    item->setMiniIcon(minicdromicon);
                }
                else if (xf_strequal(fsdevices->find(pathname.text()), "zip"))
                {
                    item->setBigIcon(bigzipdiskicon);
                    item->setMiniIcon(minizipdiskicon);
                }
            }
#endif

            // Update item label
            // NB : Item del is empty if we are not in trash can
            //      Item pathname is not displayed but is used in the tooltip
            // Order labels
            setItemLabels(idCol, idColTrash, false, filename, dirname, hsize, filetype, ext, mod, usrid, grpid, perms,
                          linkpath, "", del, pathname, labels);
            for (int i = 0; i < NMAX_COLS + 3; ++i)
            {
                labels[i].substitute('\t', ' ');
            }

            // Set labels
            item->label.format("%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s",
                               labels[0].text(), labels[1].text(), labels[2].text(), labels[3].text(),
                               labels[4].text(), labels[5].text(), labels[6].text(), labels[7].text(),
                               labels[8].text(), labels[9].text(), labels[10].text(), labels[11].text());
        }

        // Finally don't forget to create the item!
        const FXbool newbig = createdicons.insert(item->getBigIcon()).second;
        const FXbool newmini = createdicons.insert(item->getMiniIcon()).second;
        if (newbig || newmini)
        {
            item->create();
        }

        // Refresh the GUI if an image has to be drawn and recompute the icon height
        /*
         * if (displaythumbnails)
         * {
         *  if (updated && bigthumb && minithumb && (u < REFRESH_COUNT))
         *  {
         *      update();
         *      recompute();
         *      makeItemVisible(0); // Fix some refresh problems
         *      repaint();
         *  }
         * }
         */
    }

    // Gotta recalc size of content
    if (updated)
    {
        recalc();
    }

    return updated;
}


void FileList::appendSearchResults(const FXString* paths, int count)
{
    if (count <= 0)
    {
        return;
    }
    const int first = getNumItems();
    for (int i = 0; i < count; i++)
    {
        // Keep the exact path separately: a filename can itself contain a tab
        int index = appendItem(displayText(FXPath::name(paths[i])) + "\t\t\t\t\t\t\t\t\t\t\t" + displayText(paths[i]),
                               minidocicon, minidocicon, NULL, false);
        ((FileItem*)getItem(index))->itemPath = paths[i];
    }
    updateItems(true, first, count);
}


// List directory (used in a standard file list)
void FileList::listItems(FXbool force)
{
    const FXlong started = FXThread::time();
    const FXuint logLevel = appLogLevel();
    const bool diagnostic = logLevel >= APP_LOG_LEVEL_DETAILED;
    const bool entryDiagnostic = logLevel >= APP_LOG_LEVEL_DEBUG;
    static FXulong nextScan = 0;
    const FXString scanId = FXStringVal(++nextScan);
    FXint readEntries = 0, skippedEntries = 0, completedEntries = 0;
    auto trace = [&](const char* event, const FXString& details)
    {
        appLog(APP_LOG_LISTING_DIAGNOSTIC, event, "scan=" + scanId + " " + details);
    };
    auto skipped = [&](const char* reason, const FXString& folder, const FXString& entry)
    {
        ++skippedEntries;
        if (entryDiagnostic)
            trace("entry-skipped", FXString("reason=") + reason + " path=\"" + diagnosticPath(folder + entry) + "\"");
    };
    if (diagnostic)
        trace("scan-begin", "path=\"" + diagnosticPath(directory) + "\" force=" + FXStringVal(force) +
              " options=" + FXStringVal(options) + " thumbnails=" + FXStringVal(displaythumbnails) +
              " filter_folders=" + FXStringVal(filter_folders) + " pattern=\"" + diagnosticPath(pattern) + "\"");
    FXlong metadataTime = 0, permissionTime = 0;
    FXint metadataCalls = 0, permissionCalls = 0;
    FXbool itemsChanged = false;
    std::map<uid_t, FXString> users;
    std::map<gid_t, FXString> groups;
    FileItem* oldlist, * newlist;
    FileItem** po, ** pn, ** pp;
    FXString grpid, usrid, perms, linkpath, mod, ext, del, origpath;
    FXString name, dirname, pathname;
    FileItem* curitem = NULL;
    FileItem* item, * link;
    FileAssoc* fileassoc;
    FXString filetype, lowext, timeformat;
    FXIcon* big, * mini;
    time_t filemtime, filectime;
    struct stat info, linfo;
    struct dirent* dp;
    DIR* dirp;
    FXbool isLink, isBrokenLink, isLinkToDir;
    FXbool archiveItem = false, archiveSized = false;
    FXulong archiveSize = 0;
    FXlong deldate;

    // Read time format
    timeformat = getApp()->reg().readStringEntry("SETTINGS", "time_format", DEFAULT_TIME_FORMAT);

    // Build old and new insert-order lists
    oldlist = list;
    newlist = NULL;

    // Head of old and new lists
    po = &oldlist;
    pn = &newlist;

    // Remember current item
    if (0 <= current)
    {
        curitem = (FileItem*)items[current];
    }

    // Start inserting
    items.clear();

    // Get info about directory
    const FXbool remoteRoot = RemoteDirectory::handles(directory);
    if (diagnostic) errno = 0;
    const int rootResult = remoteRoot ? 0 : xf_stat(directory.text(), &info);
    const int rootError = errno;
    if (rootResult == 0)
    {
        if (remoteRoot) memset(&info, 0, sizeof(info));
        // Need latest change no matter what actually changed!
        timestamp = FXMAX(info.st_mtime, info.st_ctime);

        // Set path to stat with
        dirname = directory.text();

        if (dirname != ROOTDIR)
        {
            dirname += PATHSEPSTRING;
        }

        std::vector<TrashLocation> trashlocations;
        TrashLocation trashLocation;
        FXbool trashDirectory = false;
        if (!(options & FILELIST_SEARCH) &&
            (directory == trashfileslocation ||
             directory.left(trashfileslocation.length() + 1) == trashfileslocation + "/" ||
             directory.find("/.Trash") >= 0))
        {
            trashlocations = xf_trashlocations();
            for (const TrashLocation& location : trashlocations)
            {
                FXString files = location.directory + "/files";
                if (directory == files || directory.left(files.length() + 1) == files + "/")
                {
                    trashDirectory = true;
                    trashLocation = location;
                    break;
                }
            }
        }

        // Use the Caja-style recovery columns when in Trash.
        if (trashDirectory)
        {
            if (!inTrash)
            {
                std::map<FXuint, FXuint> widths;
                for (FXuint i = 0; i < nbCols; i++)
                {
                    FXuint id = getHeaderId(i);
                    widths[id] = getHeaderSize(i);
                    normalColumnWidths[id] = widths[id];
                }

                ColumnSizing trashSizing = trashColumnSizing(getApp()->reg());
                trashSizingMode = trashSizing.mode;
                while (getNumHeaders() > 0) removeHeader(0);
                for (FXuint i = 0; i < nbColsTrash; i++)
                {
                    FXuint id = idColTrash[i];
                    FXString label = getHeaderName(id);
                    FXuint width = widths.count(id) ? widths[id] : 120;
                    if (id == ID_COL_DELDATE)
                    {
                        label = _("Trashed On");
                        width = deldate_size;
                    }
                    else if (id == ID_COL_ORIGPATH)
                    {
                        label = _("Original Location");
                        width = origpath_size;
                    }
                    if (trashSizingMode == ColumnSizing::MANUAL && trashSizing.widths.count(id))
                        width = trashSizing.widths[id];
                    appendHeader(label, NULL, width);
                }
            }
            inTrash = true;
            // Trash has no modification date column; sort by deletion date instead
            if (sortfunc == ascendingDate || sortfunc == ascendingDateMix)
                sortfunc = sortfunc == ascendingDate ? ascendingDeldate : ascendingDeldateMix;
            else if (sortfunc == descendingDate || sortfunc == descendingDateMix)
                sortfunc = sortfunc == descendingDate ? descendingDeldate : descendingDeldateMix;
            onUpdHeader(0, 0, 0); // Force update header
        }
        // If needed remove the deletion and original path headers if we are not in trash can
        else
        {
            // Not in a search list
            if (!(options & FILELIST_SEARCH) && inTrash)
            {
                int origpath = getHeaderIndex(ID_COL_ORIGPATH);
                int deldate = getHeaderIndex(ID_COL_DELDATE);
                if (origpath >= 0) origpath_size = getHeaderSize(origpath);
                if (deldate >= 0) deldate_size = getHeaderSize(deldate);
                while (getNumHeaders() > 0) removeHeader(0);
                for (FXuint i = 0; i < nbCols; ++i)
                {
                    FXuint id = idCol[i];
                    FXuint width = normalColumnWidths.count(id) ? normalColumnWidths[id] : 120;
                    appendHeader(getHeaderName(id), NULL, width);
                }

                // Change back the sort function to default if necessary
                if ((sortfunc == ascendingOrigpath) || (sortfunc == ascendingOrigpathMix) ||
                    (sortfunc == descendingOrigpath) || (sortfunc == descendingOrigpathMix))
                {
                    sortfunc = ascendingCase;
                    setSortHeader(getHeaderIndex(ID_COL_NAME));
                }
                if ((sortfunc == ascendingDeldate) || (sortfunc == ascendingDeldateMix) ||
                    (sortfunc == descendingDeldate) || (sortfunc == descendingDeldateMix))
                {
                    sortfunc = sortfunc == ascendingDeldate ? ascendingDate :
                               sortfunc == ascendingDeldateMix ? ascendingDateMix :
                               sortfunc == descendingDeldate ? descendingDate : descendingDateMix;
                }
            }
            inTrash = false;
            onUpdHeader(0, 0, 0); // Force update header
        }

        // Folders to read: the current one, then the expanded sub folders
        const FXbool details = !RemoteDirectory::isServer(directory) && !(options & FILELIST_SEARCH) &&
                               !(options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS));
        const FXbool expandFolders = details && !inTrash;
        std::vector<ExpandJob> jobs;
        ExpandJob rootjob;
        rootjob.dir = dirname;
        jobs.push_back(rootjob);
        if (directory == trashfileslocation && !(options & FILELIST_SEARCH))
        {
            for (const TrashLocation& location : trashlocations)
            {
                if (location.directory + "/files" == trashfileslocation) continue;
                FXString files = location.directory + "/files";
                struct stat trashinfo;
                if (lstat(files.text(), &trashinfo) != 0)
                {
                    if (errno != ENOENT)
                        appLog(APP_LOG_ERRORS, "trash-list", files + ": " + strerror(errno));
                }
                else if (S_ISDIR(trashinfo.st_mode) && trashinfo.st_uid == getuid())
                {
                    ExpandJob job;
                    job.dir = files + "/";
                    jobs.push_back(job);
                }
                else appLog(APP_LOG_ERRORS, "trash-list", "Unsafe Trash folder: " + files);
            }
        }

        for (size_t jobidx = 0; jobidx < jobs.size(); jobidx++)
        {
        dirname = jobs[jobidx].dir;
        FXString prefix = jobs[jobidx].prefix;
        FileItem* jobparent = jobs[jobidx].parent;
        int jobdepth = jobs[jobidx].depth;
        if (inTrash)
        {
            for (const TrashLocation& location : trashlocations)
            {
                FXString files = location.directory + "/files/";
                if (dirname.left(files.length()) == files)
                {
                    trashLocation = location;
                    break;
                }
            }
        }

        // Get directory stream pointer
        const FXbool remote = RemoteDirectory::handles(dirname);
        const std::vector<RemoteDirectory::Entry>* remoteRows = NULL;
        if (remote)
            remoteRows = &RemoteDirectory::entries(getApp(), dirname, this, ID_REMOTE_CHANGED);
        size_t remoteIndex = 0;
        RemoteDirectory::Entry parentEntry;
        memset(&parentEntry.info, 0, sizeof(parentEntry.info));
        parentEntry.name = "..";
        parentEntry.info.st_mode = S_IFDIR | 0755;
        const RemoteDirectory::Entry* remoteEntry = NULL;
        dirp = remote ? NULL : opendir(dirname.text());
        const int openError = dirp || remote ? 0 : errno;
        if (inTrash && openError)
            appLog(APP_LOG_ERRORS, "trash-list", dirname + ": " + strerror(openError));
        if (diagnostic)
            trace("directory-open", "path=\"" + diagnosticPath(dirname) + "\" remote=" + FXStringVal(remote) +
                  " errno=" + FXStringVal(openError));
        int readError = 0;

        // Managed to open directory
        if (dirp || remote)
        {
            const int firstChild = items.no();
            // Loop over directory entries
            const bool parentRow = jobdepth == 0 && !RemoteDirectory::isServer(directory);
            while (remote ? (remoteIndex < remoteRows->size() + (parentRow ? 1 : 0)) :
                            ((errno = 0, dp = readdir(dirp), readError = dp ? 0 : errno, dp != NULL)))
            {
                if (remote)
                {
                    remoteEntry = parentRow && remoteIndex == 0 ? &parentEntry :
                                  &(*remoteRows)[remoteIndex - (parentRow ? 1 : 0)];
                    ++remoteIndex;
                }
                // Directory entry name
                name = remote ? remoteEntry->name : dp->d_name;
                if (inTrash && jobidx > 0 && (name == "." || name == "..")) continue;
                ++readEntries;
                const FXlong entryStarted = entryDiagnostic ? FXThread::time() : 0;
                if (entryDiagnostic)
                    trace("entry-begin", "path=\"" + diagnosticPath(dirname + name) + "\"");

                // Nested folders never show . and ..
                if (jobdepth > 0 && name[0] == '.' && (name[1] == 0 || (name[1] == '.' && name[2] == 0)))
                {
                    skipped("nested-dot-entry", dirname, name);
                    continue;
                }

                // Hidden file (.xxx) or directory (. or .yyy) normally not shown,
                // but directory .. is always shown so we can navigate up or down
                // Hidden files in the trash can base directory are always shown
                if ((name[0] == '.') && ((name[1] == 0) || (!((name[1] == '.') && (name[2] == 0)) &&
                                                            !(options & FILELIST_SHOWHIDDEN) &&
                                                            !inTrash)))
                {
                    skipped("hidden-or-dot-entry", dirname, name);
                    continue;
                }

                // Build full pathname
                pathname = dirname + name;
                FXString relname = prefix + name;

                // Get file/link info and indicate if it is a link
                FXlong operationStarted = FXThread::time();
                int metadataResult = 0;
                if (remote)
                {
                    linfo = remoteEntry->info;
                    if (remoteEntry->symlink) linfo.st_mode = (linfo.st_mode & ~S_IFMT) | S_IFLNK;
                }
                else
                {
                    if (diagnostic) errno = 0;
                    metadataResult = xf_lstat(pathname.text(), &linfo);
                }
                const int metadataError = metadataResult == 0 ? 0 : errno;
                metadataTime += FXThread::time() - operationStarted;
                if (!remote) ++metadataCalls;
                if (metadataResult != 0)
                {
                    if (diagnostic)
                        trace("metadata-failed", "path=\"" + diagnosticPath(pathname) + "\" errno=" +
                              FXStringVal(metadataError) + " message=\"" + diagnosticPath(strerror(metadataError)) + "\"");
                    skipped("metadata-failed", pathname, FXString());
                    continue;
                }
                isLink = S_ISLNK(linfo.st_mode);

                // Find if it is a broken link or a link to a directory
                isBrokenLink = false;
                isLinkToDir = false;
                if (isLink)
                {
                    if (remote) info = remoteEntry->info;
                    if (remote ? S_ISLNK(info.st_mode) : xf_stat(pathname.text(), &info) != 0)
                    {
                        isBrokenLink = true;
                    }
                    else if (S_ISDIR(info.st_mode))
                    {
                        isLinkToDir = true;
                    }

                    linkpath = remote ? remoteEntry->link : xf_cleanpath(xf_readlink(pathname));
                }
                else
                {
                    linkpath = "";
                }

                // If not a directory, nor a link to a directory and we want only directories, skip it
                if (!isLinkToDir && !S_ISDIR(linfo.st_mode) && (options & FILELIST_SHOWDIRS))
                {
                    skipped("directories-only", pathname, FXString());
                    continue;
                }

                // If directory or link to directory and filter folders option, skip it
                if ((name != "..") && (isLinkToDir || S_ISDIR(linfo.st_mode)) && filter_folders &&
                    !FXPath::match(pattern, name, matchmode))
                {
                    skipped("folder-pattern", pathname, FXString());
                    continue;
                }

                // Does it match the filter pattern?
                if ((!isLinkToDir && !S_ISDIR(linfo.st_mode)) && (name != ".." &&
                    !FXPath::match(pattern, name, matchmode)))
                {
                    skipped("file-pattern", pathname, FXString());
                    continue;
                }

                // File times
                filemtime = linfo.st_mtime;
                filectime = linfo.st_ctime;

                FXbool newItem = false;
                // Find it, and take it out from the old list if found
                for (pp = po; (item = *pp) != NULL; pp = &item->link)
                {
                    if ((item->itemName == relname) &&
                        (!inTrash || (item->itemPath == pathname)))
                    {
                        *pp = item->link;
                        item->link = NULL;
                        po = pp;
                        goto fnd;
                    }
                }

                // Make new item if we have to
                item = (FileItem*)createItem(FXString::null, NULL, NULL, NULL);
                newItem = true;

                // Append item in list
fnd:
                *pn = item;
                pn = &item->link;

                // Archive files open as read-only folders
                archiveItem = archiveFolders && !inTrash && name != ".." && ArchiveDirectory::enabled() &&
                              ArchiveDirectory::isArchiveName(name) &&
                              (S_ISREG(linfo.st_mode) || (isLink && !isBrokenLink && S_ISREG(info.st_mode)));
                archiveSize = 0;
                archiveSized = archiveItem && ArchiveDirectory::knownSize(pathname, archiveSize);

                // Expandable folder state
                item->treeDepth = jobdepth;
                item->parentitem = jobparent;
                if (expandFolders)
                {
                    FXbool realdir = (S_ISDIR(linfo.st_mode) || isLinkToDir || archiveItem) && (name != "..");
                    // Discover empty folders on expansion, never by opening every child.
                    if (realdir && !force && item->isDirectory() && item->treeMark == 0 &&
                        item->date == filemtime && item->cdate == filectime)
                    {
                        realdir = false;
                    }
                    FXbool isexp = realdir && (expandedset.count(relname.text()) > 0);
                    item->treeMark = realdir ? (isexp ? 2 : 1) : 0;
                    if (isexp && jobdepth < MAX_EXPAND_DEPTH)
                    {
                        ExpandJob job;
                        job.dir = pathname + PATHSEPSTRING;
                        job.prefix = relname + PATHSEPSTRING;
                        job.parent = item;
                        job.depth = jobdepth + 1;
                        jobs.push_back(job);
                    }
                }
                else
                {
                    item->treeMark = -1;
                }

                // Append
                if (item == curitem)
                {
                    current = items.no();
                }
                items.append(item);

                // Update only if forced, or if the item has changed (mtime or ctime)
                if (force || newItem || (remote && item->remoteRevision != remoteEntry->revision) ||
                    (item->date != filemtime) || (item->cdate != filectime) || (archiveItem != item->isArchive()) ||
                    (archiveItem && item->size != (archiveSized ? archiveSize : (FXulong)linfo.st_size)))
                {
                    itemsChanged = true;
                    if (remote) item->remoteRevision = remoteEntry->revision;
                    // Keep the exact name and pathname out of the displayed label (H-09)
                    item->itemName = relname;
                    item->itemPath = pathname;
                    // Obtain user name
                    std::map<uid_t, FXString>::iterator user = users.find(linfo.st_uid);
                    if (user == users.end())
                    {
                        user = users.insert(std::make_pair(linfo.st_uid,
                            remote && linfo.st_uid == (uid_t)-1 ? FXString("?") : FXSystem::userName(linfo.st_uid))).first;
                    }
                    usrid = user->second;

                    // Obtain group name
                    std::map<gid_t, FXString>::iterator group = groups.find(linfo.st_gid);
                    if (group == groups.end())
                    {
                        group = groups.insert(std::make_pair(linfo.st_gid,
                            remote && linfo.st_gid == (gid_t)-1 ? FXString("?") : FXSystem::groupName(linfo.st_gid))).first;
                    }
                    grpid = group->second;

                    // Permissions (caution : we don't use the FXSystem::modeString() function because
                    // it seems to be incompatible with the info.st_mode format)
                    perms = xf_permissions(linfo.st_mode);

                    // Mod time
                    mod = FXSystem::time(timeformat.text(), filemtime);

                    // The ".." row of a network or archive folder has no real metadata
                    if (remoteEntry == &parentEntry)
                    {
                        usrid = grpid = mod = "";
                    }

                    // If we are in trash can, obtain the deletion time and the original path
                    deldate = 0;
                    del = "";
                    ext = "";
                    origpath = "";
                    FXString delstr = "";
                    if (inTrash)
                    {
                        FXString infofile;
                        if (name != "..")
                            xf_readtrashinfo(pathname, trashLocation, origpath, delstr, infofile);

                        // Convert date
                        deldate = xf_deltime(delstr);
                        if (deldate != 0)
                        {
                            del = FXSystem::time(timeformat.text(), deldate);
                        }

                        // Obtain the extension for files only
                        if (!S_ISDIR(linfo.st_mode))
                        {
                            ext = "";
                            TrashLocation tloc;
                            if (xf_trashlocation(pathname, tloc) && FXPath::directory(pathname) == tloc.directory + "/files")
                            {
                                FXString base = FXPath::name(pathname);
                                int underscore = base.rfind('_');
                                if (underscore > 0)
                                {
                                    FXbool digitsOnly = true;
                                    for (int ci = underscore + 1; ci < base.length(); ci++)
                                    {
                                        if (!isdigit(base[ci])) { digitsOnly = false; break; }
                                    }
                                    if (digitsOnly)
                                    {
                                        ext = FXPath::extension(base.left(underscore));
                                    }
                                }
                            }
                            if (ext == "")
                            {
                                ext = FXPath::name(pathname).rafter('.', 2).lower();
                                if ((ext == "tar.gz") || (ext == "tar.bz2") || (ext == "tar.xz") ||
                                    (ext == "tar.zst") || (ext == "tar.z")) // Special cases
                                {
                                    // Do nothing
                                }
                                else
                                {
                                    ext = FXPath::extension(pathname).lower();
                                }
                            }
                        }
                    }
                    else
                    {
                        // Obtain the extension for files only
                        if (!S_ISDIR(linfo.st_mode))
                        {
                            ext = FXPath::name(pathname).rafter('.', 2).lower();
                            if ((ext == "tar.gz") || (ext == "tar.bz2") || (ext == "tar.xz") ||
                                (ext == "tar.zst") || (ext == "tar.z")) // Special cases
                            {
                                // Do nothing
                            }
                            else
                            {
                                ext = FXPath::extension(pathname).lower();
                            }
                        }
                    }

                    // Symlink targets were already stated above; other entries use lstat's metadata.
                    if (!isLink || isBrokenLink)
                    {
                        info = linfo;
                    }

                    // Set item flags from the obtained info or linfo
                    if (S_ISDIR(info.st_mode))
                    {
                        item->state |= FileItem::FOLDER;
                    }
                    else
                    {
                        item->state &= ~FileItem::FOLDER;
                    }
                    if (S_ISLNK(linfo.st_mode))
                    {
                        item->state |= FileItem::SYMLINK;
                    }
                    else
                    {
                        item->state &= ~FileItem::SYMLINK;
                    }
                    if (S_ISCHR(info.st_mode))
                    {
                        item->state |= FileItem::CHARDEV;
                    }
                    else
                    {
                        item->state &= ~FileItem::CHARDEV;
                    }
                    if (S_ISBLK(info.st_mode))
                    {
                        item->state |= FileItem::BLOCKDEV;
                    }
                    else
                    {
                        item->state &= ~FileItem::BLOCKDEV;
                    }
                    if (S_ISFIFO(info.st_mode))
                    {
                        item->state |= FileItem::FIFO;
                    }
                    else
                    {
                        item->state &= ~FileItem::FIFO;
                    }
                    if (S_ISSOCK(info.st_mode))
                    {
                        item->state |= FileItem::SOCK;
                    }
                    else
                    {
                        item->state &= ~FileItem::SOCK;
                    }
                    if ((info.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) &&
                        !(S_ISDIR(info.st_mode) || S_ISCHR(info.st_mode) ||
                          S_ISBLK(info.st_mode) ||
                          S_ISFIFO(info.st_mode) || S_ISSOCK(info.st_mode)))
                    {
                        item->state |= FileItem::EXECUTABLE;
                    }
                    else
                    {
                        item->state &= ~FileItem::EXECUTABLE;
                    }

                    if (archiveItem)
                    {
                        item->state |= FileItem::ARCHIVE;
                    }
                    else
                    {
                        item->state &= ~FileItem::ARCHIVE;
                    }

                    // We can drag items
                    item->state |= FileItem::DRAGGABLE;

                    // Assume no associations
                    fileassoc = NULL;

                    // Determine icons and type
                    if (item->state & FileItem::FOLDER)
                    {
                        operationStarted = FXThread::time();
                        int permissionResult = remote ?
                            (remoteEntry->readable == 0 || remoteEntry->executable == 0 ? -1 : 0) :
                            access(pathname.text(), R_OK | X_OK);
                        permissionTime += FXThread::time() - operationStarted;
                        ++permissionCalls;
                        if (permissionResult != 0)
                        {
                            big = bigfolderlockedicon;
                            mini = minifolderlockedicon;
                            filetype = _("Folder");
                        }
                        else
                        {
                            big = bigfoldericon;
                            mini = minifoldericon;
                            filetype = _("Folder");
                        }
                    }
                    else if (item->state & FileItem::CHARDEV)
                    {
                        big = bigchardevicon;
                        mini = minichardevicon;
                        filetype = _("Character Device");
                    }
                    else if (item->state & FileItem::BLOCKDEV)
                    {
                        big = bigblockdevicon;
                        mini = miniblockdevicon;
                        filetype = _("Block Device");
                    }
                    else if (item->state & FileItem::FIFO)
                    {
                        big = bigpipeicon;
                        mini = minipipeicon;
                        filetype = _("Named Pipe");
                    }
                    else if (item->state & FileItem::SOCK)
                    {
                        big = bigsocketicon;
                        mini = minisocketicon;
                        filetype = _("Socket");
                    }
                    else if (item->state & FileItem::EXECUTABLE)
                    {
                        big = bigexecicon;
                        mini = miniexecicon;
                        filetype = _("Executable");
                        if (associations)
                        {
                            fileassoc = associations->findFileBinding(pathname.text());
                        }
                    }
                    else
                    {
                        big = bigdocicon;
                        mini = minidocicon;
                        filetype = _("Document");
                        if (associations)
                        {
                            // Possibly strip the '_N' collision suffix when we are in trash root
                            TrashLocation tloc;
                            if (xf_trashlocation(pathname, tloc) && FXPath::directory(pathname) == tloc.directory + "/files")
                            {
                                FXString base = FXPath::name(pathname);
                                int underscore = base.rfind('_');
                                FXString stripname = "";
                                if (underscore > 0)
                                {
                                    FXbool digitsOnly = true;
                                    for (int ci = underscore + 1; ci < base.length(); ci++)
                                    {
                                        if (!isdigit(base[ci])) { digitsOnly = false; break; }
                                    }
                                    if (digitsOnly)
                                    {
                                        stripname = FXPath::directory(pathname) + PATHSEPSTRING + base.left(underscore);
                                    }
                                }
                                if (stripname == "")
                                {
                                    fileassoc = associations->findFileBinding(pathname.text());
                                }
                                else
                                {
                                    fileassoc = associations->findFileBinding(stripname.text());
                                }
                            }
                            else
                            {
                                fileassoc = associations->findFileBinding(pathname.text());
                            }
                        }
                    }

                    // If association is found, use it
                    if (fileassoc)
                    {
                        // Don't use associations when the file name is also an extension name (ex: zip, rar, tar, etc.)
                        // and is not executable
                        if (!(FXPath::name(pathname) == fileassoc->key) || !(item->state & FileItem::EXECUTABLE))
                        {
                            if ((fileassoc->extension != "") || !(item->state & FileItem::EXECUTABLE))
                            {
                                filetype = fileassoc->extension.text();
                            }
                            if (fileassoc->bigicon)
                            {
                                big = fileassoc->bigicon;
                            }
                            if (fileassoc->miniicon)
                            {
                                mini = fileassoc->miniicon;
                            }
                        }
                    }

                    // Symbolic links have a specific type
                    if (isBrokenLink)
                    {
                        filetype = _("Broken Link");
                    }
                    else if (isLink)
                    {
                        // Referred file is executable
                        if (item->state & FileItem::EXECUTABLE)
                        {
                            filetype = FXString(_("Link to ")) + _("Executable");
                        }
                        else
                        {
                            if (associations)
                            {
                                // Don't forget to remove trailing '/' here!
                                fileassoc = associations->findFileBinding(linkpath.text());
                                if (fileassoc && (fileassoc->extension != ""))
                                {
                                    filetype = _("Link to ") + fileassoc->extension;

                                    if (fileassoc->bigicon)
                                    {
                                        big = fileassoc->bigicon;
                                    }
                                    if (fileassoc->miniicon)
                                    {
                                        mini = fileassoc->miniicon;
                                    }
                                }
                                // If no association found, get the link file type from the referred file type
                                else
                                {
                                    if (item->state & FileItem::FOLDER)
                                    {
                                        filetype = _("Folder");
                                    }
                                    else if (item->state & FileItem::CHARDEV)
                                    {
                                        filetype = _("Character Device");
                                    }
                                    else if (item->state & FileItem::BLOCKDEV)
                                    {
                                        filetype = _("Block Device");
                                    }
                                    else if (item->state & FileItem::FIFO)
                                    {
                                        filetype = _("Named Pipe");
                                    }
                                    else if (item->state & FileItem::SOCK)
                                    {
                                        filetype = _("Socket");
                                    }
                                    else if (item->state & FileItem::EXECUTABLE)
                                    {
                                        filetype = _("Executable");
                                    }
                                    else
                                    {
                                        filetype = _("Document");
                                    }

                                    filetype = _("Link to ") + filetype;
                                }
                            }
                        }
                    }

                    // Links to folders keep the folder icon
                    if (isLink && !isBrokenLink && (item->state & FileItem::FOLDER) &&
                        !(fileassoc && fileassoc->miniicon))
                    {
                        FXbool accessible = remote ?
                            remoteEntry->readable != 0 && remoteEntry->executable != 0 :
                            xf_isreadexecutable(pathname);
                        big = accessible ? bigfoldericon : bigfolderlockedicon;
                        mini = accessible ? minifoldericon : minifolderlockedicon;
                    }

                    // Real folders can show a background size; links do not.
                    const FXbool summarizeFolder = details && !remote && S_ISDIR(linfo.st_mode) && name != "..";
                    // Folders inside an archive are totalled from its index at once
                    FolderSizeInfo archiveFolder;
                    archiveFolder.ok = archiveFolder.sized = archiveFolder.done =
                        details && remote && folderSizeMode != 0 && S_ISDIR(linfo.st_mode) && name != ".." &&
                        ArchiveDirectory::contains(pathname) &&
                        ArchiveDirectory::folderTotals(pathname, archiveFolder.size, archiveFolder.dirs,
                                                       archiveFolder.files);
                    FXString hsize;
                    if (S_ISDIR(linfo.st_mode) || S_ISLNK(linfo.st_mode))
                    {
                        if (summarizeFolder)
                        {
                            hsize = folderSizeLabel(pathname, filemtime);
                        }
                        else if (archiveFolder.ok)
                        {
                            hsize = formatFolderSize(archiveFolder);
                        }
                    }
                    else
                    {
                        // Archives show their uncompressed size once they have been read
                        const FXulong shownSize = archiveSized ? archiveSize : (FXulong)linfo.st_size;
                        char size[64];
#if __WORDSIZE == 64
                        snprintf(size, sizeof(size), "%lu", shownSize);
#else
                        snprintf(size, sizeof(size), "%llu", shownSize);
#endif
                        hsize = xf_humansize(size);
                    }

                    // Set item icons
                    if (isLink)
                    {
                        if (isBrokenLink)
                        {
                            item->setBigIcon(bigbrokenlinkicon);
                            item->setMiniIcon(minibrokenlinkicon);
                        }
                        else
                        {
                            item->setBigIcon(big, false, biglinkbadgeicon);
                            item->setMiniIcon(mini, false, minilinkbadgeicon);
                        }
                    }
                    else
                    {
                        item->setBigIcon(big);
                        item->setMiniIcon(mini);
                    }

                    // Attempt to load thumbnails for image files
                    loadPreviewIcons(item, pathname, isLink, isBrokenLink);

                    // Set other item attributes
                    item->size = archiveSized ? archiveSize : (FXulong)linfo.st_size;
                    item->foldersort = archiveFolder.ok ? folderSortKey(archiveFolder) : -1;
                    if (summarizeFolder)
                    {
                        std::map<std::string, FolderSizeInfo>::iterator fs = foldersizes.find(pathname.text());
                        if (fs != foldersizes.end())
                        {
                            item->foldersort = folderSortKey(fs->second);
                        }
                    }
                    item->assoc = fileassoc;
                    item->date = filemtime;
                    item->cdate = filectime;
                    item->deldate = deldate;

#if defined(linux)
                    // Mounted devices may have a specific icon
                    if (mtdevices->find(pathname.text()))
                    {
                        filetype = _("Mount Point");

                        if (xf_strequal(mtdevices->find(pathname.text()), "cifs"))
                        {
                            item->setBigIcon(bignetdriveicon);
                            item->setMiniIcon(mininetdriveicon);
                        }
                        else if (xf_strequal(mtdevices->find(pathname.text()), "fuse.archivemount"))
                        {
                            filetype = _("Archive Folder");
                            item->setBigIcon(bigarchexticon);
                            item->setMiniIcon(miniarchexticon);
                        }
                        else
                        {
                            item->setBigIcon(bigharddriveicon);
                            item->setMiniIcon(miniharddriveicon);
                        }
                    }

                    // Devices found in fstab may have a specific icon
                    if (fsdevices->find(pathname.text()))
                    {
                        filetype = _("Mount Point");

                        if (xf_strequal(fsdevices->find(pathname.text()), "harddrive"))
                        {
                            item->setBigIcon(bigharddriveicon);
                            item->setMiniIcon(miniharddriveicon);
                        }
                        else if (xf_strequal(fsdevices->find(pathname.text()), "nfsdisk"))
                        {
                            item->setBigIcon(bignetdriveicon);
                            item->setMiniIcon(mininetdriveicon);
                        }
                        else if (xf_strequal(fsdevices->find(pathname.text()), "smbdisk"))
                        {
                            item->setBigIcon(bignetdriveicon);
                            item->setMiniIcon(mininetdriveicon);
                        }
                        else if (xf_strequal(fsdevices->find(pathname.text()), "floppy"))
                        {
                            item->setBigIcon(bigfloppyicon);
                            item->setMiniIcon(minifloppyicon);
                        }
                        else if (xf_strequal(fsdevices->find(pathname.text()), "cdrom"))
                        {
                            item->setBigIcon(bigcdromicon);
                            item->setMiniIcon(minicdromicon);
                        }
                        else if (xf_strequal(fsdevices->find(pathname.text()), "zip"))
                        {
                            item->setBigIcon(bigzipdiskicon);
                            item->setMiniIcon(minizipdiskicon);
                        }
                    }
#endif

                    // Order labels
                    setItemLabels(idCol, idColTrash, inTrash, relname, "", hsize, filetype, ext, mod, usrid, grpid,
                                  perms, linkpath, origpath, del, pathname, labels);
                    for (int i = 0; i < NMAX_COLS + 3; ++i)
                    {
                        labels[i].substitute('\t', ' ');
                    }

                    // Set labels
                    // NB : Item del is empty if we are not in trash can
                    //      Item pathname is not displayed but is used in the tooltip

                    item->label.format("%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s",
                                       labels[0].text(), labels[1].text(), labels[2].text(), labels[3].text(),
                                       labels[4].text(), labels[5].text(), labels[6].text(), labels[7].text(),
                                       labels[8].text(), labels[9].text(), labels[10].text(), labels[11].text());

                    // Dotdot folders have a specific icon
                    if ((name[0] == '.') && (name[1] == '.') && (name[2] == 0))
                    {
                        item->setBigIcon(bigfolderupicon);
                        item->setMiniIcon(minifolderupicon);
                    }
                    scaleItemIcons(item);
                }

                // Create item
                if (id())
                {
                    item->create();
                }

                ++completedEntries;
                if (entryDiagnostic)
                    trace("entry-complete", "path=\"" + diagnosticPath(pathname) + "\" elapsed_ms=" +
                          FXStringVal((FXThread::time() - entryStarted) / 1000000));
            }
            if (diagnostic)
                trace("directory-read-end", "path=\"" + diagnosticPath(dirname) + "\" errno=" +
                      FXStringVal(readError) + " remote=" + FXStringVal(remote));
            if (dirp) closedir(dirp);
            if (inTrash && readError)
                appLog(APP_LOG_ERRORS, "trash-list", dirname + ": " + strerror(readError));
            if (jobparent && items.no() == firstChild && (!remote || !RemoteDirectory::loading(dirname)) &&
                (!remote || RemoteDirectory::error(dirname).empty()))
            {
                jobparent->treeMark = 0;
                expandedset.erase(jobs[jobidx].prefix.left(jobs[jobidx].prefix.length() - 1).text());
            }
        }
        }
    }
    else if (diagnostic)
        trace("root-metadata-failed", "path=\"" + diagnosticPath(directory) + "\" errno=" + FXStringVal(rootError));

    thumbnailHidden = 0;
    std::vector<FileItem*> hidden;
    if (displaythumbnails)
    {
        for (int i = items.no() - 1; i >= 0; --i)
        {
            FileItem* visible = (FileItem*)items[i];
            if (!keepFilesWithoutThumbnails && !visible->isDirectory() &&
                !visible->previewable && !visible->previewPending)
            {
                items.erase(i);
                hidden.push_back(visible);
                thumbnailHidden++;
            }
        }
        current = -1;
        for (int i = 0; i < items.no(); ++i)
        {
            if (items[i] == curitem) current = i;
        }
        anchor = extent = -1;
    }

    // Wipe items remaining in list:- they have disappeared!!
    if (oldlist) itemsChanged = true;
    for (item = oldlist; item; item = link)
    {
        link = item->link;
        delete item;
    }

    // Validate
    if (current >= items.no())
    {
        current = -1;
    }
    if (anchor >= items.no())
    {
        anchor = -1;
    }
    if (extent >= items.no())
    {
        extent = -1;
    }

    // Remember new list
    list = newlist;

    // The hidden items leave the chain here, where it is still whole, and the list owns them from now on:
    // freeHiddenItems frees them before the item array is cleared (S3-007, H-46)
    for (FileItem* hiddenItem : hidden)
    {
        FileItem** link = &list;
        while (*link)
        {
            if (*link == hiddenItem)
            {
                *link = hiddenItem->link;
                hiddenItem->link = NULL;
                break;
            }
            link = &(*link)->link;
        }
    }
    hiddenItems.insert(hiddenItems.end(), hidden.begin(), hidden.end());

    // Only recalc and trigger repaints if items actually changed or force was requested
    if (itemsChanged || force)
    {
        recalc();
    }
    if (diagnostic)
        trace("scan-end", "read=" + FXStringVal(readEntries) + " skipped=" + FXStringVal(skippedEntries) +
              " completed=" + FXStringVal(completedEntries) + " visible=" + FXStringVal(items.no()) +
              " elapsed_ms=" + FXStringVal((FXThread::time() - started) / 1000000));
    const FXlong elapsed = FXThread::time() - started;
    if (elapsed >= 1000000000LL)
    {
        appLog(APP_LOG_FILE_OPERATIONS, "slow-directory-listing",
               FXString("path=\"") + directory + "\" elapsed_ms=" + FXStringVal((FXlong)(elapsed / 1000000)) +
               " items=" + FXStringVal(items.no()) +
               " entry_metadata_ms=" + FXStringVal((FXlong)(metadataTime / 1000000)) +
               " entry_metadata_calls=" + FXStringVal(metadataCalls) +
               " folder_access_ms=" + FXStringVal((FXlong)(permissionTime / 1000000)) +
               " folder_access_calls=" + FXStringVal(permissionCalls));
    }
}
