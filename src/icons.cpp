// Global icons for all applications

#include "config.h"
#include "i18n.h"

#include <stdlib.h>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <vector>

#include <fx.h>
#include <FXPNGIcon.h>

#include "xfedefs.h"
#include "xfeutils.h"
#include "icons.h"
#include "AppLogger.h"
#include "MessageBox.h"
#include "SystemIcons.h"

// Application exec path
extern FXString execpath;

// Icons (global variables)

FXIcon* bigattribicon;
FXIcon* bigblockdevicon;
FXIcon* bigbrokenlinkicon;
FXIcon* bigcdromicon;
FXIcon* bigchardevicon;
FXIcon* bigcompareicon;
FXIcon* bigdocicon;
FXIcon* bigexecicon;
FXIcon* bigfileopenicon;
FXIcon* bigfiltericon;
FXIcon* bigfloppyicon;
FXIcon* bigfoldericon;
FXIcon* bigfolderopenicon;
FXIcon* bigfolderlinkicon;
FXIcon* bigfolderupicon;
FXIcon* bigfoldernewicon;
FXIcon* bigfolderlockedicon;
FXIcon* bigfolderremoteicon;
FXIcon* bigharddriveicon;
FXIcon* bignewfileicon;
FXIcon* bignewlinkicon;
FXIcon* bignetdriveicon;
FXIcon* bignetdriveumticon;
FXIcon* bigpipeicon;
FXIcon* bigsocketicon;
FXIcon* bigzipdiskicon;
FXIcon* bigrenameicon;
FXIcon* bigbookmarkicon;
FXIcon* bigaddbookicon;
FXIcon* bigeditbookicon;
FXIcon* bigremovebookicon;
FXIcon* bigcopyicon;
FXIcon* bigdeletepermicon;
FXIcon* bigdeleteicon;
FXIcon* bigerroricon;
FXIcon* biggotoicon;
FXIcon* biglinktoicon;
FXIcon* biglinkicon;
FXIcon* biginfoicon;
FXIcon* bigmoveicon;
FXIcon* bigprinticon;
FXIcon* bigquestionicon;
FXIcon* bigtrashfullicon;
FXIcon* bigwarningicon;
FXIcon* bigrestoreicon;
FXIcon* bigarchaddicon;
FXIcon* bigarchexticon;
FXIcon* bigkeybindingsicon;
FXIcon* bigsearchicon;
FXIcon* bigreplaceicon;
FXIcon* bigrunicon;
FXIcon* biglinkbadgeicon;
FXIcon* bigsavefileicon;
FXIcon* bigsaveasicon;
FXIcon* bigservericon;

FXIcon* miniarchaddicon;
FXIcon* miniarchexticon;
FXIcon* miniattribicon;
FXIcon* minibigiconsicon;
FXIcon* minicdromicon;
FXIcon* minicharticon;
FXIcon* miniclosefileicon;
FXIcon* minicolltreeicon;
FXIcon* minicopyicon;
FXIcon* minicuticon;
FXIcon* miniunselicon;
FXIcon* minidetailsicon;
FXIcon* minidirupicon;
FXIcon* miniediticon;
FXIcon* miniexptreeicon;
FXIcon* minideletepermicon;
FXIcon* minideleteicon;
FXIcon* minifileopenicon;
FXIcon* miniviewicon;
FXIcon* minifiltericon;
FXIcon* minicompareicon;
FXIcon* minifindagainicon;
FXIcon* minifliplricon;
FXIcon* miniflipudicon;
FXIcon* minifloppyicon;
FXIcon* minifontsicon;
FXIcon* minigotodiricon;
FXIcon* minigotoicon;
FXIcon* miniharddriveicon;
FXIcon* minihelpicon;
FXIcon* minihidehiddenicon;
FXIcon* minihidenumbersicon;
FXIcon* minihidethumbicon;
FXIcon* minihomeicon;
FXIcon* minidesktopicon;
FXIcon* miniinvselicon;
FXIcon* minilowercaseicon;
FXIcon* minimounticon;
FXIcon* miniappicon;
FXIcon* miniblockdevicon;
FXIcon* minibrokenlinkicon;
FXIcon* minichardevicon;
FXIcon* minidocicon;
FXIcon* miniexecicon;
FXIcon* minifoldericon;
FXIcon* minifolderopenicon;
FXIcon* minifolderlockedicon;
FXIcon* minifolderlinkicon;
FXIcon* minifolderupicon;
FXIcon* minifolderremoteicon;
FXIcon* minifolderdownloadicon;
FXIcon* minifoldernewicon;
FXIcon* minifolderhomeicon;
FXIcon* minifolderdocumentsicon;
FXIcon* minifolderimagesicon;
FXIcon* minifoldermusicicon;
FXIcon* minifoldervideosicon;
FXIcon* minilinktoicon;
FXIcon* minilinkicon;
FXIcon* minipipeicon;
FXIcon* minishellicon;
FXIcon* minisocketicon;
FXIcon* minimoveicon;
FXIcon* mininewfileicon;
FXIcon* mininetdriveicon;
FXIcon* mininetdriveumticon;
FXIcon* minionepanelicon;
FXIcon* minipackageicon;
FXIcon* minipasteicon;
FXIcon* miniprefsicon;
FXIcon* miniprinticon;
FXIcon* miniquiticon;
FXIcon* miniredoicon;
FXIcon* minireloadicon;
FXIcon* minirenameicon;
FXIcon* minireplaceicon;
FXIcon* minireverticon;
FXIcon* minirotatelefticon;
FXIcon* minirotaterighticon;
FXIcon* minirunicon;
FXIcon* minisaveasicon;
FXIcon* minisavefileicon;
FXIcon* minisearchnexticon;
FXIcon* minisearchicon;
FXIcon* minisearchprevicon;
FXIcon* miniselallicon;
FXIcon* minibookmarkicon;
FXIcon* miniaddbookicon;
FXIcon* minieditbookicon;
FXIcon* miniremovebookicon;
FXIcon* minishowhiddenicon;
FXIcon* minishownumbersicon;
FXIcon* minishowthumbicon;
FXIcon* minismalliconsicon;
FXIcon* minitrashfullicon;
FXIcon* minitreeonepanelicon;
FXIcon* minitreetwopanelsicon;
FXIcon* minitwopanelsicon;
FXIcon* miniundoicon;
FXIcon* miniunmounticon;
FXIcon* minidevicemounticon;
FXIcon* minideviceunmounticon;
FXIcon* minideviceejecticon;
FXIcon* miniuppercaseicon;
FXIcon* miniworkicon;
FXIcon* miniwrapofficon;
FXIcon* miniwraponicon;
FXIcon* minizipdiskicon;
FXIcon* minizoom100icon;
FXIcon* minizoominicon;
FXIcon* minizoomouticon;
FXIcon* minizoomwinicon;
FXIcon* minitotrashicon;
FXIcon* minidirbackicon;
FXIcon* minidirforwardicon;
FXIcon* minixferooticon;
FXIcon* minixfeicon;
FXIcon* xfedockicon;
FXIcon* minifiledialogicon;
FXIcon* miniswitchpanelsicon;
FXIcon* minisyncpanelsicon;
FXIcon* mininewlinkicon;
FXIcon* minigreenbuttonicon;
FXIcon* minigraybuttonicon;
FXIcon* minikeybindingsicon;
FXIcon* minirestoreicon;
FXIcon* minihorzpanelsicon;
FXIcon* minivertpanelsicon;
FXIcon* miniequalpanelsicon;
FXIcon* minitreeicon;
FXIcon* miniplacesicon;
FXIcon* miniupicon;
FXIcon* minidownicon;
FXIcon* miniremovabledeviceicon;
FXIcon* miniclosefiltericon;
FXIcon* minilinkbadgeicon;
FXIcon* minicloseicon;
FXIcon* miniaddicon;
FXIcon* mininewtabicon;
FXIcon* miniremovetabicon;
FXIcon* miniservericon;

FXIcon* xfeicon;

FXIcon* cmymodeicon;
FXIcon* dialmodeicon;
FXIcon* eyedropicon;
FXIcon* hsvmodeicon;
FXIcon* listmodeicon;
FXIcon* rgbmodeicon;

FXIcon* docktopicon;
FXIcon* docklefticon;
FXIcon* dockrighticon;
FXIcon* dockbottomicon;
FXIcon* dockflipicon;
FXIcon* dockfreeicon;


static FXbool pathIsWithin(const FXString& path, const FXString& directory)
{
    return path == directory ||
           (path.length() > directory.length() &&
            path.find(directory) == 0 &&
            path[directory.length()] == '/');
}

static FXString bundledIconDirectory()
{
    return xf_realpath(FXPath::absolute(FXPath::directory(execpath) + "/../share/swordfish/icons"));
}

static FXbool portableIconPathAllowed(const FXString& path, const FXString& data)
{
    FXString bundled = bundledIconDirectory();
    FXString sidecar = xf_realpath(FXPath::absolute(data));
    return path == xf_realpath(bundled + "/default-theme") ||
           pathIsWithin(path, bundled) ||
           pathIsWithin(path, sidecar + "/themes") ||
            pathIsWithin(path, sidecar + "/icons") ||
            isFreedesktopIconTheme(path);
}

static FXString resolvePortableIconReference(const FXString& reference, const FXString& data)
{
    FXString root, relative;
    FXbool bundled = false;
    const FXString dataIcons = "portable:icons/", dataThemes = "portable:themes/";
    const FXString bundledIcons = "bundle:icons/";
    if (reference.left(dataIcons.length()) == dataIcons)
    {
        root = xf_realpath(FXPath::absolute(data)) + "/icons";
        relative = reference.mid(dataIcons.length(), reference.length());
    }
    else if (reference.left(dataThemes.length()) == dataThemes)
    {
        root = xf_realpath(FXPath::absolute(data)) + "/themes";
        relative = reference.mid(dataThemes.length(), reference.length());
    }
    else if (reference.left(bundledIcons.length()) == bundledIcons)
    {
        root = bundledIconDirectory();
        relative = reference.mid(bundledIcons.length(), reference.length());
        bundled = true;
    }
    else
    {
        return FXString::null;
    }

    if (relative.empty()) return FXString::null;
    FXString candidate = FXPath::absolute(root + PATHSEPSTRING + relative);
    if (!pathIsWithin(candidate, root) || candidate == root) return FXString::null;
    FXString resolved = xf_realpath(candidate);
    if (!pathIsWithin(resolved, root) &&
        !(bundled && relative == "default-theme" && resolved == xf_realpath(root + "/default-theme")))
        return FXString::null;
    return resolved;
}

static FXString legacyPortableIconReference(const FXString& path)
{
    const char* markers[][2] = {
        {"/portable-data/icons/", "portable:icons/"},
        {"/portable-data/themes/", "portable:themes/"},
        {".data/icons/", "portable:icons/"},
        {".data/themes/", "portable:themes/"},
        {"/share/swordfish/icons/", "bundle:icons/"}
    };
    for (unsigned i = 0; i < sizeof(markers) / sizeof(markers[0]); ++i)
    {
        FXString marker = markers[i][0];
        FXint offset = path.rfind(marker.text());
        if (offset >= 0)
            return FXString(markers[i][1]) + path.mid(offset + marker.length(), path.length());
    }
    return FXString::null;
}

FXString getIconThemePath(FXSettings& settings, const FXString& defaultpath)
{
    FXString saved = settings.readStringEntry("SETTINGS", "iconpath", defaultpath.text());
    const char* data = getenv("SWORDFISH_PORTABLE_DATA");
    if (data && *data)
    {
        FXString resolved = resolvePortableIconReference(saved, data);
        if (!resolved.empty()) return resolved;
        if (saved.left(9) == "portable:" || saved.left(7) == "bundle:") return saved;

        FXString path = xf_realpath(saved);
        if (!portableIconPathAllowed(path, data))
        {
            FXString legacy = legacyPortableIconReference(saved);
            resolved = resolvePortableIconReference(legacy, data);
            if (!resolved.empty()) return resolved;
        }
        return path;
    }
    return xf_realpath(saved);
}

void setIconThemePath(FXSettings& settings, const FXString& path)
{
    FXString saved = path;
    const char* data = getenv("SWORDFISH_PORTABLE_DATA");
    if (data && *data)
    {
        FXString resolved = xf_realpath(path);
        FXString sidecar = xf_realpath(FXPath::absolute(data));
        FXString bundled = bundledIconDirectory();
        FXString icons = sidecar + "/icons", themes = sidecar + "/themes";
        if (pathIsWithin(resolved, icons) && resolved != icons)
            saved = "portable:icons/" + resolved.mid(icons.length() + 1, resolved.length());
        else if (pathIsWithin(resolved, themes) && resolved != themes)
            saved = "portable:themes/" + resolved.mid(themes.length() + 1, resolved.length());
        else if (resolved == xf_realpath(bundled + "/default-theme"))
            saved = "bundle:icons/default-theme";
        else if (pathIsWithin(resolved, bundled) && resolved != bundled)
            saved = "bundle:icons/" + resolved.mid(bundled.length() + 1, resolved.length());
    }
    settings.writeStringEntry("SETTINGS", "iconpath", saved.text());
}

FXString defaultIconThemePath()
{
    const FXString theme = bundledIconDirectory() + "/GNOME-Human";
    if (isFreedesktopIconTheme(theme))
        return theme;
    return xf_realpath(bundledIconDirectory() + "/default-theme");
}

// Old-format and converted icon themes are no longer supported. Replace them with
// their bundled successor, a same-named installed theme, or the default theme.
// One rule for the three ways a profile reaches a machine (S20-001):
//  - a fresh profile has no saved theme, so the built-in default is used;
//  - an upgrade keeps the saved theme when it is still present and valid;
//  - a profile copied to another machine keeps the saved theme when that machine
//    has it (including an installed theme recorded as "<name>-system"), and
//    otherwise adopts the built-in default while keeping the saved value, so the
//    choice returns if the theme becomes available again.
// A retired built-in name is never replaced by an installed theme that merely
// shares its name.
void migrateRetiredIconTheme(FXSettings& settings)
{
    const FXString saved = settings.readStringEntry("SETTINGS", "iconpath", "");
    if (saved.empty()) return;
    FXString path = getIconThemePath(settings, saved);
    if (path[0] == '~') path = FXSystem::getHomeDirectory() + path.after('~');
    const FXbool exists = xf_isdirectory(path);
    if (exists && isFreedesktopIconTheme(path) && !isHiddenFreedesktopIconTheme(path)) return;

    FXString name = path;
    while (name.length() > 1 && name[name.length() - 1] == '/') name.trunc(name.length() - 1);
    name = FXPath::name(name).lower();
    const FXbool converted = name.length() > 7 && name.right(7) == "-system";
    if (converted) name.trunc(name.length() - 7);
    static const char* const retired[] = {
        "adwaita", "faba", "highcontrast", "human", "moka", "numix", "numix-circle", "obsidian-amber",
        "obsidian-aqua", "obsidian-green", "papirus", "tango", "epapirus", "epapirus-dark", "gnome-brave",
        "gnome-dust", "gnome-human", "gnome-theme", "kde-theme", "xfce-theme", "default-theme"};
    FXbool known = converted;
    for (FXuint i = 0; i < ARRAYNUMBER(retired) && !known; ++i)
        known = name == retired[i];
    // An unavailable theme that was never bundled is reported at startup instead
    if (!exists && !known) return;

    FXString target;
    static const char* const successors[][2] = {
        {"gnome-human", "GNOME-Human"}, {"gnome-brave", "GNOME-Brave"}, {"gnome-dust", "GNOME-Dust"}};
    for (FXuint i = 0; i < ARRAYNUMBER(successors) && target.empty(); ++i)
        if (name == successors[i][0])
            target = bundledIconDirectory() + "/" + successors[i][1];
    // A reference that recorded an installed theme (the old portable profile's
    // "<name>-system" form) is re-resolved to that theme when the target machine
    // has it. A retired built-in name is never replaced by a system theme that
    // merely shares its name: it adopts the built-in successor or the default, so
    // the icons stay the ones Swordfish ships (S20-001).
    if (converted && target.empty() && name != "default-theme")
    {
        std::vector<SystemTheme> installed;
        scanSystemThemes(installed);
        for (const SystemTheme& theme : installed)
            if (FXString(theme.id).lower() == name)
            {
                target = theme.dir;
                break;
            }
    }
    if (target.empty() || !isFreedesktopIconTheme(target))
        target = defaultIconThemePath();
    setIconThemePath(settings, target);
    appLog(APP_LOG_SETTINGS, "icon-theme-migrated", "from=\"" + saved + "\" to=\"" + target + "\"");
}

// Device symbol geometry in whole pixels: solid shapes inside a thin square frame,
// centered so vertical and horizontal edges land exactly on pixel boundaries.
struct DeviceShapes
{
    std::vector<std::vector<FXPoint> > polygons;
    std::vector<FXRectangle> bars;
};

static DeviceShapes deviceSymbolShapes(DeviceSymbol symbol, FXint size)
{
    // Map a 16-unit design coordinate symmetrically around the icon center.
    auto at = [size](FXdouble unit)
    {
        const FXdouble offset = (unit - 8.0) * size / 16.0;
        return (FXshort)(size / 2 + (offset < 0 ? -(FXint)(0.5 - offset) : (FXint)(offset + 0.5)));
    };
    DeviceShapes shapes;
    const FXshort frame = (FXshort)FXMAX(1, (size + 8) / 16);
    shapes.bars.push_back(FXRectangle(0, 0, size, frame));
    shapes.bars.push_back(FXRectangle(0, size - frame, size, frame));
    shapes.bars.push_back(FXRectangle(0, frame, frame, size - 2 * frame));
    shapes.bars.push_back(FXRectangle(size - frame, frame, frame, size - 2 * frame));
    if (symbol == DEVICE_SYMBOL_MOUNT)
        shapes.polygons.push_back({FXPoint(at(5), at(4)), FXPoint(at(12), at(8)), FXPoint(at(5), at(12))});
    else if (symbol == DEVICE_SYMBOL_UNMOUNT)
    {
        shapes.bars.push_back(FXRectangle(at(4.5), at(4), at(7) - at(4.5), at(12) - at(4)));
        shapes.bars.push_back(FXRectangle(at(9), at(4), at(11.5) - at(9), at(12) - at(4)));
    }
    else
    {
        shapes.polygons.push_back({FXPoint(at(4), at(9)), FXPoint(at(8), at(4)), FXPoint(at(12), at(9))});
        shapes.bars.push_back(FXRectangle(at(4), at(10), at(12) - at(4), at(12) - at(10)));
    }
    return shapes;
}

static FXdouble symbolLuminance(FXColor color)
{
    auto linear = [](FXuint component)
    {
        const FXdouble value = component / 255.0;
        return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(FXREDVAL(color)) + 0.7152 * linear(FXGREENVAL(color)) +
           0.0722 * linear(FXBLUEVAL(color));
}

static FXColor deviceSymbolColor(FXColor background)
{
    const FXdouble luminance = symbolLuminance(background);
    // Choose whichever of black or white has the stronger contrast.
    return (luminance + 0.05) / 0.05 >= 1.05 / (luminance + 0.05) ? FXRGB(0, 0, 0) : FXRGB(255, 255, 255);
}

namespace
{
// Global icons are blended over the theme colours when loaded. Each one keeps its unblended
// pixels (or a painter for generated symbols) so a live theme change can blend it again.
struct IconBlend
{
    FXIcon* icon;
    FXbool back;
    std::vector<FXColor> pixels;
    std::function<void(FXColor*, FXColor)> paint;
};
std::vector<IconBlend> iconBlends;
FXbool recordBlends = false;
FXColor recordBase = 0, recordBack = 0;
}

void xf_rememberblend(FXIcon* icon, FXColor color, std::function<void(FXColor*, FXColor)> paint)
{
    if (!recordBlends || !icon || !icon->getData()) return;
    if (color != recordBase && color != recordBack) return;
    IconBlend entry{icon, color != recordBase, {}, paint};
    if (!paint) entry.pixels.assign(icon->getData(), icon->getData() + icon->getWidth() * icon->getHeight());
    iconBlends.push_back(entry);
}

void xf_reblendicons(FXColor base, FXColor back)
{
    if (base == recordBase && back == recordBack) return;
    recordBase = base;
    recordBack = back;
    for (IconBlend& entry : iconBlends)
    {
        FXIcon* icon = entry.icon;
        const FXint count = icon->getWidth() * icon->getHeight();
        if (!icon->getData() || (!entry.paint && (FXint)entry.pixels.size() != count)) continue;
        const FXColor color = entry.back ? back : base;
        if (entry.paint) entry.paint(icon->getData(), color);
        else memcpy(icon->getData(), entry.pixels.data(), sizeof(FXColor) * count);
        icon->blend(color);
        if (icon->id()) icon->render();
    }
}

static void paintLayoutSymbol(FXColor* pixels, LayoutSymbol symbol, FXint size, FXColor background)
{
    memset(pixels, 0, sizeof(FXColor) * size * size);
    const FXdouble backgroundLuminance = symbolLuminance(background);
    FXColor ink = backgroundLuminance > 0.25 ? FXRGB(23, 92, 153) : FXRGB(134, 200, 244);
    const FXdouble inkLuminance = symbolLuminance(ink);
    const FXdouble contrast = (FXMAX(backgroundLuminance, inkLuminance) + 0.05) /
                              (FXMIN(backgroundLuminance, inkLuminance) + 0.05);
    if (contrast < 3.0) ink = deviceSymbolColor(background);
    auto at = [size](FXint n) { return (n * size + 16) / 32; };
    auto rectangle = [pixels, size, ink](FXint x0, FXint y0, FXint x1, FXint y1)
    {
        for (FXint y = FXMAX(0, y0); y < FXMIN(size, y1); ++y)
            for (FXint x = FXMAX(0, x0); x < FXMIN(size, x1); ++x)
                pixels[y * size + x] = ink;
    };
    const FXint left = at(3), right = at(29), top = at(4), bottom = at(28);
    const FXint thickness = FXMAX(1, (size + 8) / 16);
    if (symbol == LAYOUT_VERTICAL)
    {
        const FXint innerLeft = at(13), innerRight = at(19);
        for (const std::pair<FXint, FXint>& pane :
             {std::make_pair(left, innerLeft), std::make_pair(innerRight, right)})
        {
            rectangle(pane.first, top, pane.second, at(9));
            rectangle(pane.first, bottom - thickness, pane.second, bottom);
            rectangle(pane.first, top, pane.first + thickness, bottom);
            rectangle(pane.second - thickness, top, pane.second, bottom);
        }
    }
    else
    {
        rectangle(left, top, right, top + thickness);
        rectangle(left, bottom - thickness, right, bottom);
        rectangle(left, top, left + thickness, bottom);
        rectangle(right - thickness, top, right, bottom);
        rectangle(at(4), at(5), at(28), at(9));
    }
    if (symbol == LAYOUT_TREE_ONE)
        rectangle(at(12) - thickness / 2, at(9), at(12) - thickness / 2 + thickness, bottom);
    if (symbol == LAYOUT_TWO || symbol == LAYOUT_EQUAL)
        rectangle(at(16) - thickness / 2, at(9), at(16) - thickness / 2 + thickness, bottom);
    if (symbol == LAYOUT_TREE_TWO)
    {
        rectangle(at(10) - thickness / 2, at(9), at(10) - thickness / 2 + thickness, bottom);
        rectangle(at(19) - thickness / 2, at(9), at(19) - thickness / 2 + thickness, bottom);
    }
    if (symbol == LAYOUT_EQUAL)
    {
        // Matching width markers in both panes
        for (const std::pair<FXint, FXint>& pane : {std::make_pair(at(6), at(14)), std::make_pair(at(18), at(26))})
        {
            rectangle(pane.first, at(18) - thickness / 2, pane.second, at(18) - thickness / 2 + thickness);
            rectangle(pane.first, at(14), pane.first + thickness, at(23));
            rectangle(pane.second - thickness, at(14), pane.second, at(23));
        }
    }
    if (symbol == LAYOUT_HORIZONTAL)
    {
        rectangle(at(4), at(16), at(28), at(16) + thickness);
        rectangle(at(4), at(17), at(28), at(21));
    }
}

FXIcon* xf_layouticon(FXApp* app, LayoutSymbol symbol, FXint size, FXColor background)
{
    if (size < 16) return NULL;
    FXColor* pixels = NULL;
    if (!FXMALLOC(&pixels, FXColor, size * size)) return NULL;
    paintLayoutSymbol(pixels, symbol, size, background);
    FXIcon* icon = new FXIcon(app, pixels, 0, IMAGE_OWNED | IMAGE_KEEP, size, size);
    xf_rememberblend(icon, background, [symbol, size](FXColor* data, FXColor color)
    {
        paintLayoutSymbol(data, symbol, size, color);
    });
    icon->blend(background);
    icon->create();
    return icon;
}

static FXbool insidePolygon(FXdouble x, FXdouble y, const std::vector<FXPoint>& polygon)
{
    FXbool inside = false;
    for (size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++)
    {
        const FXdouble ax = polygon[i].x, ay = polygon[i].y, bx = polygon[j].x, by = polygon[j].y;
        if ((ay > y) != (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax) inside = !inside;
    }
    return inside;
}

// Menu/toolbar icon blended over the theme color like loaded PNG icons. Straight
// edges are pixel-exact; only the diagonal edges are smoothed.
static void paintDeviceSymbol(FXColor* pixels, DeviceSymbol symbol, FXint size, FXColor background)
{
    const FXColor ink = deviceSymbolColor(background);
    const DeviceShapes shapes = deviceSymbolShapes(symbol, size);
    for (FXint py = 0; py < size; ++py)
        for (FXint px = 0; px < size; ++px)
        {
            FXint covered = 0;
            for (FXint sample = 0; sample < 16; ++sample)
            {
                const FXdouble sx = px + (sample % 4 + 0.5) / 4.0, sy = py + (sample / 4 + 0.5) / 4.0;
                FXbool inside = false;
                for (const FXRectangle& bar : shapes.bars)
                    inside = inside || (sx >= bar.x && sx < bar.x + bar.w && sy >= bar.y && sy < bar.y + bar.h);
                for (const std::vector<FXPoint>& polygon : shapes.polygons)
                    inside = inside || insidePolygon(sx, sy, polygon);
                if (inside) ++covered;
            }
            pixels[py * size + px] = FXRGBA(FXREDVAL(ink), FXGREENVAL(ink), FXBLUEVAL(ink), covered * 255 / 16);
        }
}

static FXIcon* makeDeviceIcon(FXApp* app, DeviceSymbol symbol, FXint size, FXColor background)
{
    FXColor* pixels = NULL;
    if (!FXMALLOC(&pixels, FXColor, size * size)) return NULL;
    paintDeviceSymbol(pixels, symbol, size, background);
    FXIcon* icon = new FXIcon(app, pixels, 0, IMAGE_OWNED | IMAGE_KEEP, size, size);
    xf_rememberblend(icon, background, [symbol, size](FXColor* data, FXColor color)
    {
        paintDeviceSymbol(data, symbol, size, color);
    });
    icon->blend(background);
    icon->create();
    return icon;
}

void drawDeviceSymbol(FXDC& dc, FXApp* app, DeviceSymbol symbol, FXint x, FXint y, FXint size, FXColor background)
{
    // Sidebar rows reuse the smoothed menu rendering; icons are cached per row background.
    static std::map<std::vector<FXuint>, FXIcon*> cache;
    FXIcon*& icon = cache[{(FXuint)symbol, (FXuint)size, (FXuint)background}];
    if (!icon) icon = makeDeviceIcon(app, symbol, size, background);
    if (icon) dc.drawIcon(icon, x, y);
}

FXint xf_toolbariconsize(FXApp* app, const char* key)
{
    const FXint size = app->reg().readIntEntry("SETTINGS", key, 16);
    return size == 24 || size == 32 ? size : 16;
}

FXint xf_zoomiconsize(FXint baseSize, FXint step)
{
    step = FXCLAMP(-3, step, 3);
    return FXMAX(1, (FXint)(baseSize * std::pow(1.1, step) + 0.5));
}

FXIcon* xf_toolbaricon(FXApp* app, FXIcon* icon, FXint size)
{
    if (!icon || size < 1) return NULL;
    const FXint sourceWidth = icon->getWidth(), sourceHeight = icon->getHeight();
    const FXint longest = FXMAX(sourceWidth, sourceHeight);
    const FXint width = FXMAX(1, (sourceWidth * size + longest / 2) / longest);
    const FXint height = FXMAX(1, (sourceHeight * size + longest / 2) / longest);
    if (width == sourceWidth && height == sourceHeight) return NULL;
    // Device symbols are redrawn at the target size so they stay sharp.
    if (icon == minidevicemounticon || icon == minideviceunmounticon || icon == minideviceejecticon)
    {
        const DeviceSymbol symbol = icon == minidevicemounticon ? DEVICE_SYMBOL_MOUNT :
                                    icon == minideviceunmounticon ? DEVICE_SYMBOL_UNMOUNT : DEVICE_SYMBOL_EJECT;
        return makeDeviceIcon(app, symbol, size, app->getBaseColor());
    }
    if (!icon->getData()) return NULL;
    FXColor* pixels = NULL;
    if (!FXMALLOC(&pixels, FXColor, icon->getWidth() * icon->getHeight())) return NULL;
    memcpy(pixels, icon->getData(), sizeof(FXColor) * icon->getWidth() * icon->getHeight());
    FXIcon* copy = new FXIcon(app, pixels, icon->getTransparentColor(), icon->getOptions() | IMAGE_OWNED | IMAGE_KEEP,
                              icon->getWidth(), icon->getHeight());
    // Exact doubling keeps edges crisp; other sizes are smoothed.
    copy->scale(width, height, size == 32 ? 0 : 1);
    copy->create();
    return copy;
}

// Load an icon recolored red (blue and red channels swapped, red brightened) so
// root actions stand out in any icon theme. Recoloring happens before blending
// so the transparent background is left untouched.
static FXIcon* loadRedIcon(FXApp* app, const FXString& iconpath, const FXString& iconname,
                           double scale, FXColor blendcolor)
{
    FXString loadpath = iconpath;
    if (isFreedesktopIconTheme(iconpath))
        loadpath = xf_realpath(FXPath::directory(execpath) + "/../share/swordfish/icons/default-theme");
    FXString iconfile = FXPath::search(loadpath, iconname.text());
    FXFileStream str;
    if (iconfile.empty() || !str.open(iconfile, FXStreamLoad))
    {
        return NULL;
    }
    FXIcon* icon = new FXPNGIcon(app);
    icon->loadPixels(str);
    str.close();
    icon->setOptions(IMAGE_KEEP);
    FXColor* data = icon->getData();
    if (data)
    {
        for (FXint i = 0; i < icon->getWidth() * icon->getHeight(); ++i)
        {
            FXColor c = data[i];
            data[i] = FXRGBA(FXMIN(255, FXBLUEVAL(c) * 3 / 2), FXGREENVAL(c), FXREDVAL(c), FXALPHAVAL(c));
        }
    }
    icon->scale(scale * icon->getWidth(), scale * icon->getHeight());
    xf_rememberblend(icon, blendcolor);
    icon->blend(blendcolor);
    icon->create();
    return icon;
}

FXIcon* xf_loadwindowicon(FXApp* app, const FXString& iconpath, FXbool root, FXdouble scale, FXColor background)
{
    const FXString basename = root ? "minixferoot" : "minixfe";
    const FXString source = isFreedesktopIconTheme(iconpath) ?
        xf_realpath(FXPath::directory(execpath) + "/../share/swordfish/icons/default-theme") : iconpath;
    FXString name = basename + ".png";
    FXdouble sourceScale = 1.0;
    if (scale > 1.0)
    {
        const FXint size = scale <= 1.5 ? 24 : 32;
        const FXString sized = basename + "-" + FXStringVal(size) + ".png";
        if (xf_existfile(source + "/" + sized))
        {
            name = sized;
            sourceScale = size / 16.0;
        }
    }
    return root ? loadRedIcon(app, iconpath, name, scale / sourceScale, background) :
                  xf_loadiconfile(app, iconpath, name, scale / sourceScale, background);
}

// Load all application icons as global variables
FXbool loadAppIcons(FXApp* app, FXuint* iconpathstatus)
{
    FreedesktopIconLookupBatch themeLookups;
    *iconpathstatus = ICONPATH_FOUND;
    FXbool success = true;

    // Fractional scaling factor
    FXint res = app->reg().readUnsignedEntry("SETTINGS", "screenres", 100);
    double scalefrac = FXMAX(1.0, res / 100.0);

    // Default icon path
    migrateRetiredIconTheme(app->reg());
    FXString defaulticonpath = defaultIconThemePath();

    // Select icon path
    FXString iconpath = getIconThemePath(app->reg(), defaulticonpath);
    const char* portabledata = getenv("SWORDFISH_PORTABLE_DATA");
    if (portabledata && *portabledata)
    {
        if (!portableIconPathAllowed(iconpath, portabledata))
        {
            *iconpathstatus = ICONPATH_NOT_FOUND;
            iconpath = defaulticonpath;
        }
    }
    if (iconpath[0] == '~')
    {
        iconpath = FXSystem::getHomeDirectory() + iconpath.after('~');
    }

    // Icon path does not exist
    if (!xf_existfile(iconpath))
    {
        *iconpathstatus = ICONPATH_NOT_FOUND;
    
        // Default icon path does not exist
        if (!xf_existfile(defaulticonpath))
        {
            *iconpathstatus = DEFAULTICONPATH_NOT_FOUND;
        }

        // Set icon path to default
        else
        {
            iconpath = defaulticonpath;
            setIconThemePath(app->reg(), iconpath);
        }
    }
    if (portabledata && *portabledata && *iconpathstatus != DEFAULTICONPATH_NOT_FOUND)
    {
        setIconThemePath(app->reg(), iconpath);
    }

    // Colors for blending
    FXColor baseColor = app->getBaseColor();
    FXColor backColor = app->getBackColor();
    recordBlends = true;
    recordBase = baseColor;
    recordBack = backColor;

    // Load icons and set the success flag
    FXbool firstpass = true;

load:

    // Big icons with base color background
    success = ((bigattribicon = xf_loadiconfile(app, iconpath, "bigattrib.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigcompareicon = xf_loadiconfile(app, iconpath, "bigcompare.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigfiltericon = xf_loadiconfile(app, iconpath, "bigfilter.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigfoldernewicon = xf_loadiconfile(app, iconpath, "bigfoldernew.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigfolderlinkicon = xf_loadiconfile(app, iconpath, "bigfolderlink.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bignewfileicon = xf_loadiconfile(app, iconpath, "bignewfile.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bignewlinkicon = xf_loadiconfile(app, iconpath, "bignewlink.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigcopyicon = xf_loadiconfile(app, iconpath, "bigcopy.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigdeletepermicon = xf_loadiconfile(app, iconpath, "bigdeleteperm.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigdeleteicon = xf_loadiconfile(app, iconpath, "bigdelete.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigerroricon = xf_loadiconfile(app, iconpath, "bigerror.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigfileopenicon = xf_loadiconfile(app, iconpath, "bigfileopen.png", scalefrac, baseColor)) != NULL) & success;
    success = ((biggotoicon = xf_loadiconfile(app, iconpath, "biggoto.png", scalefrac, baseColor)) != NULL) & success;
    success = ((biglinktoicon = xf_loadiconfile(app, iconpath, "biglinkto.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigmoveicon = xf_loadiconfile(app, iconpath, "bigmove.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigquestionicon = xf_loadiconfile(app, iconpath, "bigquestion.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigprinticon = xf_loadiconfile(app, iconpath, "bigprint.png", scalefrac, baseColor)) != NULL) & success;
    success = ((biginfoicon = xf_loadiconfile(app, iconpath, "biginfo.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigrenameicon = xf_loadiconfile(app, iconpath, "bigrename.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigbookmarkicon = xf_loadiconfile(app, iconpath, "bigbookmark.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigaddbookicon = xf_loadiconfile(app, iconpath, "bigaddbook.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigeditbookicon = xf_loadiconfile(app, iconpath, "bigeditbook.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigremovebookicon = xf_loadiconfile(app, iconpath, "bigremovebook.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigwarningicon = xf_loadiconfile(app, iconpath, "bigwarning.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigtrashfullicon = xf_loadiconfile(app, iconpath, "bigtrashfull.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigrestoreicon = xf_loadiconfile(app, iconpath, "bigrestore.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigarchaddicon = xf_loadiconfile(app, iconpath, "bigarchadd.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigarchexticon = xf_loadiconfile(app, iconpath, "bigarchext.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigkeybindingsicon = xf_loadiconfile(app, iconpath, "bigkeybindings.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigsearchicon = xf_loadiconfile(app, iconpath, "bigsearch.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigreplaceicon = xf_loadiconfile(app, iconpath, "bigreplace.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigrunicon = xf_loadiconfile(app, iconpath, "bigrun.png", scalefrac, baseColor)) != NULL) & success;
    success = ((biglinkbadgeicon = xf_loadiconfile(app, iconpath, "biglinkbadge.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigsavefileicon = xf_loadiconfile(app, iconpath, "bigsavefile.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigsaveasicon = xf_loadiconfile(app, iconpath, "bigsaveas.png", scalefrac, baseColor)) != NULL) & success;
    success = ((bigservericon = xf_loadiconfile(app, iconpath, "bigserver.png", scalefrac, baseColor)) != NULL) & success;

    // Big icons with back color background
    success = ((bigblockdevicon = xf_loadiconfile(app, iconpath, "bigblockdev.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigbrokenlinkicon = xf_loadiconfile(app, iconpath, "bigbrokenlink.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigcdromicon = xf_loadiconfile(app, iconpath, "bigcdrom.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigchardevicon = xf_loadiconfile(app, iconpath, "bigchardev.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigdocicon = xf_loadiconfile(app, iconpath, "bigdoc.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigexecicon = xf_loadiconfile(app, iconpath, "bigexec.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigfloppyicon = xf_loadiconfile(app, iconpath, "bigfloppy.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigfolderlockedicon = xf_loadiconfile(app, iconpath, "bigfolderlocked.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigfoldericon = xf_loadiconfile(app, iconpath, "bigfolder.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigfolderopenicon = xf_loadiconfile(app, iconpath, "bigfolderopen.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigfolderupicon = xf_loadiconfile(app, iconpath, "bigfolderup.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigfolderremoteicon = xf_loadiconfile(app, iconpath, "bigfolderremote.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigharddriveicon = xf_loadiconfile(app, iconpath, "bigharddrive.png", scalefrac, backColor)) != NULL) & success;
    success = ((bignetdriveicon = xf_loadiconfile(app, iconpath, "bignetdrive.png", scalefrac, backColor)) != NULL) & success;
    success = ((bignetdriveumticon = xf_loadiconfile(app, iconpath, "bignetdriveumt.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigpipeicon = xf_loadiconfile(app, iconpath, "bigpipe.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigsocketicon = xf_loadiconfile(app, iconpath, "bigsocket.png", scalefrac, backColor)) != NULL) & success;
    success = ((bigzipdiskicon = xf_loadiconfile(app, iconpath, "bigzipdisk.png", scalefrac, backColor)) != NULL) & success;
    success = ((biglinkicon = xf_loadiconfile(app, iconpath, "biglink.png", scalefrac, backColor)) != NULL) & success;

    // Mini icons with base color background
    success = ((miniarchaddicon = xf_loadiconfile(app, iconpath, "miniarchadd.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniarchexticon = xf_loadiconfile(app, iconpath, "miniarchext.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniattribicon = xf_loadiconfile(app, iconpath, "miniattrib.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minibigiconsicon = xf_loadiconfile(app, iconpath, "minibigicons.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minicharticon = xf_loadiconfile(app, iconpath, "minichart.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniclosefileicon = xf_loadiconfile(app, iconpath, "miniclosefile.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniaddbookicon = xf_loadiconfile(app, iconpath, "miniaddbook.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minieditbookicon = xf_loadiconfile(app, iconpath, "minieditbook.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniremovebookicon = xf_loadiconfile(app, iconpath, "miniremovebook.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minicolltreeicon = xf_loadiconfile(app, iconpath, "minicolltree.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minicopyicon = xf_loadiconfile(app, iconpath, "minicopy.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minicuticon = xf_loadiconfile(app, iconpath, "minicut.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniunselicon = xf_loadiconfile(app, iconpath, "miniunsel.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minidetailsicon = xf_loadiconfile(app, iconpath, "minidetails.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minidirupicon = xf_loadiconfile(app, iconpath, "minidirup.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniediticon = xf_loadiconfile(app, iconpath, "miniedit.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniexptreeicon = xf_loadiconfile(app, iconpath, "miniexptree.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minicompareicon = xf_loadiconfile(app, iconpath, "minicompare.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minideletepermicon = xf_loadiconfile(app, iconpath, "minideleteperm.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minideleteicon = xf_loadiconfile(app, iconpath, "minidelete.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minifileopenicon = xf_loadiconfile(app, iconpath, "minifileopen.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniviewicon = xf_loadiconfile(app, iconpath, "miniview.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minifiltericon = xf_loadiconfile(app, iconpath, "minifilter.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minifindagainicon = xf_loadiconfile(app, iconpath, "minifindagain.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minifliplricon = xf_loadiconfile(app, iconpath, "minifliplr.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniflipudicon = xf_loadiconfile(app, iconpath, "miniflipud.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minifontsicon = xf_loadiconfile(app, iconpath, "minifonts.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minigotodiricon = xf_loadiconfile(app, iconpath, "minigotodir.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minigotoicon = xf_loadiconfile(app, iconpath, "minigoto.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minihelpicon = xf_loadiconfile(app, iconpath, "minihelp.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minihidehiddenicon = xf_loadiconfile(app, iconpath, "minihidehidden.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minihidenumbersicon = xf_loadiconfile(app, iconpath, "minihidenumbers.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minihidethumbicon = xf_loadiconfile(app, iconpath, "minihidethumb.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minihomeicon = xf_loadiconfile(app, iconpath, "minihome.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniinvselicon = xf_loadiconfile(app, iconpath, "miniinvsel.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minilowercaseicon = xf_loadiconfile(app, iconpath, "minilowercase.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minimounticon = xf_loadiconfile(app, iconpath, "minimount.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minifoldernewicon = xf_loadiconfile(app, iconpath, "minifoldernew.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minilinktoicon = xf_loadiconfile(app, iconpath, "minilinkto.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minishellicon = xf_loadiconfile(app, iconpath, "minishell.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minimoveicon = xf_loadiconfile(app, iconpath, "minimove.png", scalefrac, baseColor)) != NULL) & success;
    success = ((mininewfileicon = xf_loadiconfile(app, iconpath, "mininewfile.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minionepanelicon = xf_layouticon(app, LAYOUT_ONE, 16 * scalefrac, baseColor)) != NULL) & success;
    success = ((minipackageicon = xf_loadiconfile(app, iconpath, "minipackage.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minipasteicon = xf_loadiconfile(app, iconpath, "minipaste.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniprefsicon = xf_loadiconfile(app, iconpath, "miniprefs.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniprinticon = xf_loadiconfile(app, iconpath, "miniprint.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniquiticon = xf_loadiconfile(app, iconpath, "miniquit.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniredoicon = xf_loadiconfile(app, iconpath, "miniredo.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minireloadicon = xf_loadiconfile(app, iconpath, "minireload.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minirenameicon = xf_loadiconfile(app, iconpath, "minirename.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minireplaceicon = xf_loadiconfile(app, iconpath, "minireplace.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minireverticon = xf_loadiconfile(app, iconpath, "minirevert.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minirotatelefticon = xf_loadiconfile(app, iconpath, "minirotateleft.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minirotaterighticon = xf_loadiconfile(app, iconpath, "minirotateright.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minirunicon = xf_loadiconfile(app, iconpath, "minirun.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minisaveasicon = xf_loadiconfile(app, iconpath, "minisaveas.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minisavefileicon = xf_loadiconfile(app, iconpath, "minisavefile.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minisearchnexticon = xf_loadiconfile(app, iconpath, "minisearchnext.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minisearchicon = xf_loadiconfile(app, iconpath, "minisearch.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minisearchprevicon = xf_loadiconfile(app, iconpath, "minisearchprev.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniselallicon = xf_loadiconfile(app, iconpath, "miniselall.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minishowhiddenicon = xf_loadiconfile(app, iconpath, "minishowhidden.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minishownumbersicon = xf_loadiconfile(app, iconpath, "minishownumbers.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minishowthumbicon = xf_loadiconfile(app, iconpath, "minishowthumb.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minismalliconsicon = xf_loadiconfile(app, iconpath, "minismallicons.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minitrashfullicon = xf_loadiconfile(app, iconpath, "minitrashfull.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minitreeonepanelicon = xf_layouticon(app, LAYOUT_TREE_ONE, 16 * scalefrac, baseColor)) != NULL) & success;
    success = ((minitreetwopanelsicon = xf_layouticon(app, LAYOUT_TREE_TWO, 16 * scalefrac, baseColor)) != NULL) & success;
    success = ((minitwopanelsicon = xf_layouticon(app, LAYOUT_TWO, 16 * scalefrac, baseColor)) != NULL) & success;
    success = ((miniundoicon = xf_loadiconfile(app, iconpath, "miniundo.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniunmounticon = xf_loadiconfile(app, iconpath, "miniunmount.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniuppercaseicon = xf_loadiconfile(app, iconpath, "miniuppercase.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniworkicon = xf_loadiconfile(app, iconpath, "miniwork.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniwrapofficon = xf_loadiconfile(app, iconpath, "miniwrapoff.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniwraponicon = xf_loadiconfile(app, iconpath, "miniwrapon.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minizoom100icon = xf_loadiconfile(app, iconpath, "minizoom100.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minizoominicon = xf_loadiconfile(app, iconpath, "minizoomin.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minizoomouticon = xf_loadiconfile(app, iconpath, "minizoomout.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minizoomwinicon = xf_loadiconfile(app, iconpath, "minizoomwin.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minitotrashicon = xf_loadiconfile(app, iconpath, "minitotrash.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minidirbackicon = xf_loadiconfile(app, iconpath, "minidirback.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minidirforwardicon = xf_loadiconfile(app, iconpath, "minidirforward.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minixferooticon = xf_loadwindowicon(app, iconpath, true, scalefrac, baseColor)) != NULL) & success;
    success = ((minixfeicon = xf_loadwindowicon(app, iconpath, false, scalefrac, baseColor)) != NULL) & success;
    xfedockicon = xf_loadiconfile(app, defaulticonpath, "xfe-dock.png", scalefrac, baseColor, false);
    success = (xfedockicon != NULL) & success;
    success = ((minifiledialogicon = xf_loadiconfile(app, iconpath, "minifiledialog.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniswitchpanelsicon = xf_loadiconfile(app, iconpath, "miniswitchpanels.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minisyncpanelsicon = xf_loadiconfile(app, iconpath, "minisyncpanels.png", scalefrac, baseColor)) != NULL) & success;
    success = ((mininewlinkicon = xf_loadiconfile(app, iconpath, "mininewlink.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minigreenbuttonicon = xf_loadiconfile(app, iconpath, "minigreenbutton.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minigraybuttonicon = xf_loadiconfile(app, iconpath, "minigraybutton.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minikeybindingsicon = xf_loadiconfile(app, iconpath, "minikeybindings.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minirestoreicon = xf_loadiconfile(app, iconpath, "minirestore.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minihorzpanelsicon = xf_layouticon(app, LAYOUT_HORIZONTAL, 16 * scalefrac, baseColor)) != NULL) & success;
    success = ((minivertpanelsicon = xf_layouticon(app, LAYOUT_VERTICAL, 16 * scalefrac, baseColor)) != NULL) & success;
    success = ((miniequalpanelsicon = xf_layouticon(app, LAYOUT_EQUAL, 16 * scalefrac, baseColor)) != NULL) & success;
    success = ((minitreeicon = xf_loadiconfile(app, iconpath, "minitree.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniplacesicon = xf_loadiconfile(app, iconpath, "miniplaces.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniupicon = xf_loadiconfile(app, iconpath, "miniup.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minidownicon = xf_loadiconfile(app, iconpath, "minidown.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniremovabledeviceicon = xf_loadiconfile(app, iconpath, "miniremovabledevice.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniclosefiltericon = xf_loadiconfile(app, iconpath, "miniclosefilter.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minilinkbadgeicon = xf_loadiconfile(app, iconpath, "minilinkbadge.png", scalefrac, baseColor)) != NULL) & success;
    success = ((minicloseicon = xf_loadiconfile(app, iconpath, "miniclose.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniaddicon = xf_loadiconfile(app, iconpath, "miniadd.png", scalefrac, baseColor)) != NULL) & success;
    success = ((mininewtabicon = xf_loadiconfile(app, iconpath, "mininewtab.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniremovetabicon = xf_loadiconfile(app, iconpath, "miniremovetab.png", scalefrac, baseColor)) != NULL) & success;
    success = ((miniservericon = xf_loadiconfile(app, iconpath, "miniserver.png", scalefrac, baseColor)) != NULL) & success;

    // Mini icons with back color background
    success = ((minicdromicon = xf_loadiconfile(app, iconpath, "minicdrom.png", scalefrac, backColor)) != NULL) & success;
    success = ((minibookmarkicon = xf_loadiconfile(app, iconpath, "minibookmark.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifloppyicon = xf_loadiconfile(app, iconpath, "minifloppy.png", scalefrac, backColor)) != NULL) & success;
    success = ((miniharddriveicon = xf_loadiconfile(app, iconpath, "miniharddrive.png", scalefrac, backColor)) != NULL) & success;
    success = ((minidesktopicon = xf_loadiconfile(app, iconpath, "minidesktop.png", scalefrac, backColor)) != NULL) & success;
    success = ((miniblockdevicon = xf_loadiconfile(app, iconpath, "miniblockdev.png", scalefrac, backColor)) != NULL) & success;
    success = ((minibrokenlinkicon = xf_loadiconfile(app, iconpath, "minibrokenlink.png", scalefrac, backColor)) != NULL) & success;
    success = ((minichardevicon = xf_loadiconfile(app, iconpath, "minichardev.png", scalefrac, backColor)) != NULL) & success;
    success = ((minidocicon = xf_loadiconfile(app, iconpath, "minidoc.png", scalefrac, backColor)) != NULL) & success;
    success = ((miniexecicon = xf_loadiconfile(app, iconpath, "miniexec.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifolderlockedicon = xf_loadiconfile(app, iconpath, "minifolderlocked.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifolderopenicon = xf_loadiconfile(app, iconpath, "minifolderopen.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifoldericon = xf_loadiconfile(app, iconpath, "minifolder.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifolderlinkicon = xf_loadiconfile(app, iconpath, "minifolderlink.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifolderupicon = xf_loadiconfile(app, iconpath, "minifolderup.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifolderremoteicon = xf_loadiconfile(app, iconpath, "minifolderremote.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifolderhomeicon = xf_loadiconfile(app, iconpath, "minifolderhome.png", scalefrac, backColor)) != NULL) & success;
    success = ((miniappicon = xf_loadiconfile(app, iconpath, "miniapp.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifolderdownloadicon = xf_loadiconfile(app, iconpath, "minifolderdownload.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifolderdocumentsicon = xf_loadiconfile(app, iconpath, "minifolderdocuments.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifoldermusicicon = xf_loadiconfile(app, iconpath, "minifoldermusic.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifolderimagesicon = xf_loadiconfile(app, iconpath, "minifolderimages.png", scalefrac, backColor)) != NULL) & success;
    success = ((minifoldervideosicon = xf_loadiconfile(app, iconpath, "minifoldervideos.png", scalefrac, backColor)) != NULL) & success;
    success = ((minilinkicon = xf_loadiconfile(app, iconpath, "minilink.png", scalefrac, backColor)) != NULL) & success;
    success = ((minipipeicon = xf_loadiconfile(app, iconpath, "minipipe.png", scalefrac, backColor)) != NULL) & success;
    success = ((minisocketicon = xf_loadiconfile(app, iconpath, "minisocket.png", scalefrac, backColor)) != NULL) & success;
    success = ((mininetdriveicon = xf_loadiconfile(app, iconpath, "mininetdrive.png", scalefrac, backColor)) != NULL) & success;
    success = ((mininetdriveumticon = xf_loadiconfile(app, iconpath, "mininetdriveumt.png", scalefrac, backColor)) != NULL) & success;
    success = ((minizipdiskicon = xf_loadiconfile(app, iconpath, "minizipdisk.png", scalefrac, backColor)) != NULL) & success;

    // Mini icons with base color background
    success = ((xfeicon = xf_loadiconfile(app, iconpath, "xfe.png", scalefrac, baseColor)) != NULL) & success;

    // Mini icons with base color background
    success = ((cmymodeicon = xf_loadiconfile(app, iconpath, "cmymode.png", scalefrac, baseColor)) != NULL) & success;
    success = ((dialmodeicon = xf_loadiconfile(app, iconpath, "dialmode.png", scalefrac, baseColor)) != NULL) & success;
    success = ((eyedropicon = xf_loadiconfile(app, iconpath, "eyedrop.png", scalefrac, baseColor)) != NULL) & success;
    success = ((hsvmodeicon = xf_loadiconfile(app, iconpath, "hsvmode.png", scalefrac, baseColor)) != NULL) & success;
    success = ((listmodeicon = xf_loadiconfile(app, iconpath, "listmode.png", scalefrac, baseColor)) != NULL) & success;
    success = ((rgbmodeicon = xf_loadiconfile(app, iconpath, "rgbmode.png", scalefrac, baseColor)) != NULL) & success;

    success = ((docktopicon = xf_loadiconfile(app, iconpath, "docktop.png", scalefrac, baseColor)) != NULL) & success;
    success = ((dockbottomicon = xf_loadiconfile(app, iconpath, "dockbottom.png", scalefrac, baseColor)) != NULL) & success;
    success = ((docklefticon = xf_loadiconfile(app, iconpath, "dockleft.png", scalefrac, baseColor)) != NULL) & success;
    success = ((dockrighticon = xf_loadiconfile(app, iconpath, "dockright.png", scalefrac, baseColor)) != NULL) & success;
    success = ((dockflipicon = xf_loadiconfile(app, iconpath, "dockflip.png", scalefrac, baseColor)) != NULL) & success;
    success = ((dockfreeicon = xf_loadiconfile(app, iconpath, "dockfree.png", scalefrac, baseColor)) != NULL) & success;


    // If some icons from icon path were missing, reload using default icon path 
    if (!success && firstpass)
    {
        *iconpathstatus = ICONPATH_MISSING_ICONS;
        
        // Default icon path does not exist
        if (!xf_existfile(defaulticonpath))
        {
            *iconpathstatus = DEFAULTICONPATH_NOT_FOUND;
        }

        // Set icon path to default
        else
        {
            iconpath = defaulticonpath;
            setIconThemePath(app->reg(), iconpath);
        }

        firstpass = false;
        goto load;
    }

    const FXint symbolSize = minimounticon ? minimounticon->getHeight() : (FXint)(20 * scalefrac);
    minidevicemounticon = makeDeviceIcon(app, DEVICE_SYMBOL_MOUNT, symbolSize, baseColor);
    minideviceunmounticon = makeDeviceIcon(app, DEVICE_SYMBOL_UNMOUNT, symbolSize, baseColor);
    minideviceejecticon = makeDeviceIcon(app, DEVICE_SYMBOL_EJECT, symbolSize, baseColor);
    success = minidevicemounticon && minideviceunmounticon && minideviceejecticon && success;
    recordBlends = false;

    return success;
}
