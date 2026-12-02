#ifndef SYSTEMICONS_H
#define SYSTEMICONS_H

#include <fx.h>
#include <vector>

// A freedesktop icon theme installed on the host system
struct SystemTheme
{
    FXString id;    // Folder name of the theme
    FXString name;  // Display name from index.theme
    FXString dir;   // Full path of the theme folder
};

// List the installed freedesktop icon themes (reads folder and theme names only)
void scanSystemThemes(std::vector<SystemTheme>& themes);

// Resolve an icon directly from a Freedesktop theme and its inherited themes.
FXbool isFreedesktopIconTheme(const FXString& directory);
FXbool isHiddenFreedesktopIconTheme(const FXString& directory);
FXString resolveFreedesktopIcon(const FXString& directory, const FXString& name, FXint size);
FXString resolveMappedFreedesktopIcon(const FXString& directory, const FXString& legacyName, FXint size,
                                      const FXString& mapfile);

// Folder where the converted copy of a system theme is stored
FXString systemThemeFolder(const FXString& id);

// Folder suffix used for converted themes
const char* systemThemeSuffix();

// Path of the bundled SVG converter, or an empty string if none is available
FXString findIconConverter();

// Named icons are resolved against the host, never the portable bundle.
// The catalog indexes filenames only; images are decoded on demand.
struct SystemActionIcon
{
    enum Category
    {
        ACTIONS, ANIMATIONS, APPLICATIONS, CATEGORIES, DEVICES, EMBLEMS,
        EMOTIONS, MIMETYPES, PLACES, STATUS, STOCK, UNCATEGORIZED
    };
    FXString name;
    FXString path;
    Category category = UNCATEGORIZED;
};
const std::vector<SystemActionIcon>& systemActionIcons(FXApp* app);
// Resolve several names together without building the icon chooser's catalog.
void prefetchSystemActionIcons(FXApp* app, const std::vector<FXString>& names);
FXString resolveSystemActionIcon(FXApp* app, const FXString& name);

// Encode and resolve image paths relative to portable-data/icons/custom-actions.
FXString portableCustomActionIconReference(const FXString& relative);
FXString customActionIconPath(const FXString& value);

// Accepts theme:NAME, an image filename, or a portable image reference.
// SVG requires rsvg-convert; set cacheSvg false for direct theme assets.
// Returned icons belong to the caller and fit inside side x side.
FXIcon* loadCustomActionIcon(FXApp* app, const FXString& value, FXint side, bool cacheSvg = true,
                             bool upscale = false);

// Progress callback: done, total
typedef void (*SystemIconProgress)(int, int, void*);

// Convert a system theme to a flat Swordfish icon folder.
// Returns the number of icons taken from the theme, or -1 on failure (error is set).
int convertSystemTheme(FXApp* app, const SystemTheme& theme, const FXString& mapfile,
                       const FXString& defaultdir, const FXString& dest, FXString& error,
                       SystemIconProgress progress, void* userdata);

#endif
