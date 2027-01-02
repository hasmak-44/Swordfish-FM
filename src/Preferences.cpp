// Preferences dialog box

#include "config.h"
#include "i18n.h"

#include <fx.h>
#include <fxkeys.h>

#include "AppLogger.h"
#include <dirent.h>
#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "icons.h"
#include "xfedefs.h"
#include "xfeutils.h"
#include "FileDialog.h"
#include "FontDialog.h"
#include "FileDict.h"
#include "XFileExplorer.h"
#include "MessageBox.h"
#include "KeyBindings.h"
#include "Preferences.h"
#include "HistInputDialog.h"
#include "SystemIntegration.h"
#include "SystemIcons.h"
#include "CustomActionsUI.h"
#include <FXPNGIcon.h>
#include "ThemeEditor.h"
#include "BackgroundEffect.h"
#include "BackgroundImage.h"
#include <set>
#include "ProfileBackup.h"
#include "ArchiveDirectory.h"

extern FXString execpath;

ProgramChoice::ProgramChoice(FXComposite* parent) :
    ComboBox(parent, 30, false, false, NULL, 0, COMBOBOX_NORMAL |
             LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW | LAYOUT_FILL_X)
{
    setNumVisible(8);
}

class IconThemeItem : public FXListItem
{
    FXIcon* previews[5] = {};
    FXbool loaded = false;
public:
    explicit IconThemeItem(const FXString& text) : FXListItem(text) {}
    ~IconThemeItem() override
    {
        for (FXIcon* preview : previews) delete preview;
    }
    FXint getWidth(const FXList*) const override { return 360; }
    FXint getHeight(const FXList* list) const override { return FXMAX(36, list->getFont()->getFontHeight() + 8); }
    FXbool isLoaded() const { return loaded; }
    void load(FXApp* app, const FXString& path)
    {
        static const char* const names[] = {"minifolderhome.png", "minifolderdownload.png",
                                           "minifolderimages.png", "zip_16x16.png", "minifolder.png"};
        const FXString fallback = xf_realpath(FXPath::directory(execpath) + "/../share/swordfish/icons/default-theme");
        for (FXuint i = 0; i < ARRAYNUMBER(names); ++i)
        {
            previews[i] = xf_loadiconfile(app, path, names[i], 1.5, 0, false, true);
            if (!previews[i] && path != fallback)
                previews[i] = xf_loadiconfile(app, fallback, names[i], 1.5, 0, false);
            if (!previews[i]) appLog(APP_LOG_ERRORS, "icon-theme-preview-load-failed", path + "/" + names[i]);
        }
        loaded = true;
    }
protected:
    void draw(const FXList* list, FXDC& dc, FXint x, FXint y, FXint w, FXint h) override
    {
        dc.setForeground(isSelected() ? list->getSelBackColor() : list->getBackColor());
        dc.fillRectangle(x, y, w, h);
        dc.setForeground(isSelected() ? list->getSelTextColor() : list->getTextColor());
        FXFont* font = list->getFont();
        dc.setFont(font);
        FXString text = label;
        const FXint textWidth = FXMAX(0, w - 164);
        if (font->getTextWidth(text.text(), text.length()) > textWidth)
        {
            while (!text.empty() && font->getTextWidth((text + "...").text(), text.length() + 3) > textWidth)
                text.trunc(text.dec(text.length()));
            text += "...";
        }
        dc.drawText(x + 5, y + (h - font->getFontHeight()) / 2 + font->getFontAscent(), text);
        for (FXuint i = 0; i < ARRAYNUMBER(previews); ++i)
            if (previews[i])
                dc.drawIcon(previews[i], x + w - 154 + i * 30 + (24 - previews[i]->getWidth()) / 2,
                            y + (h - previews[i]->getHeight()) / 2);
    }
};

void ProgramChoice::addApplication(const FXString& name, const FXString& command)
{
    FXString label = name;
    if (std::find(names.begin(), names.end(), label) != names.end())
    {
        label += " [" + command + "]";
    }
    names.push_back(label);
    commands.push_back(command);
    appendItem(label);
}

void ProgramChoice::setText(const FXString& command)
{
    if (command.empty() && !names.empty())
    {
        ComboBox::setText(names[0]);
        return;
    }
    for (size_t i = 0; i < commands.size(); i++)
    {
        if (commands[i] == command)
        {
            ComboBox::setText(names[i]);
            return;
        }
    }
    ComboBox::setText(command);
}

FXString ProgramChoice::getText() const
{
    FXString text = ComboBox::getText();
    if (text.empty() && !commands.empty())
    {
        return commands[0];
    }
    for (size_t i = 0; i < names.size(); i++)
    {
        if (names[i] == text)
        {
            return commands[i];
        }
    }
    return text;
}


// Main window
extern FXMainWindow* mainWindow;
extern FXString xdgconfighome;

static const char* const themeColorKeys[NUM_COLORS] = {
    "base", "border", "background", "foreground", "selected_background", "selected_foreground",
    "list_background", "list_foreground", "highlight", "progress_bar", "attention", "scrollbar"};

static const char* const builtinThemeFiles[] = {
    "arctic-aurora.swordfish-theme", "autumn-leaves.swordfish-theme", "carbon-fiber.swordfish-theme",
    "desert-canyon.swordfish-theme", "desert-dusk.swordfish-theme", "forest-mist.swordfish-theme",
    "graphite-copper.swordfish-theme", "indigo-weave.swordfish-theme", "linen-sage.swordfish-theme",
    "midnight-tide.swordfish-theme", "ocean-depth.swordfish-theme", "porcelain-blue.swordfish-theme",
    "red-green-accessible-dark.swordfish-theme", "red-green-accessible-light.swordfish-theme",
    "rose-quartz.swordfish-theme", "warm-parchment.swordfish-theme"};

static FXbool loadThemeFile(const FXString& file, Theme& theme, FXString& error)
{
#ifdef O_PATH
    int pin = open(file.text(), O_PATH | O_NOFOLLOW | O_CLOEXEC);
    if (pin < 0)
    {
        error = FXStringFormat("Cannot read theme %s: %s", file.text(), strerror(errno));
        return false;
    }
    struct stat pinned;
    if (fstat(pin, &pinned) != 0 || !S_ISREG(pinned.st_mode))
    {
        close(pin);
        error = FXStringFormat("Cannot read theme %s: not a regular file", file.text());
        return false;
    }
    char pinnedPath[64];
    snprintf(pinnedPath, sizeof(pinnedPath), "/proc/self/fd/%d", pin);
    int descriptor = open(pinnedPath, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    close(pin);
#else
    struct stat pinned;
    if (xf_lstat(file.text(), &pinned) != 0 || !S_ISREG(pinned.st_mode))
    {
        error = FXStringFormat("Cannot read theme %s: not a regular file", file.text());
        return false;
    }
    int descriptor = open(file.text(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
#endif
    if (descriptor < 0)
    {
        error = FXStringFormat("Cannot read theme %s: %s", file.text(), strerror(errno));
        return false;
    }
    struct stat opened;
    if (fstat(descriptor, &opened) != 0 || !S_ISREG(opened.st_mode))
    {
        int errorNumber = errno;
        close(descriptor);
        error = FXStringFormat("Cannot read theme %s: not a regular file", file.text());
        if (errorNumber != 0) error += FXStringFormat(": %s", strerror(errorNumber));
        return false;
    }
    FILE* fp = fdopen(descriptor, "r");
    if (!fp)
    {
        int errorNumber = errno;
        close(descriptor);
        error = FXStringFormat("Cannot read theme %s: %s", file.text(), strerror(errorNumber));
        return false;
    }

    FXString name, tip, effect, details;
    FXColor colors[NUM_COLORS] = {0};
    FXbool have[NUM_COLORS] = {false};
    char* line = NULL;
    size_t capacity = 0;
    FXbool readable = true;
    ssize_t length;
    while ((length = getline(&line, &capacity, fp)) >= 0)
    {
        if (length > 65536)
        {
            readable = false;
            break;
        }
        FXString text = FXString(line).trim();
        if (text.empty() || text[0] == '#' || !text.contains('=')) continue;
        FXString key = text.before('=').trim();
        FXString value = text.after('=').trim();
        if (key == "name") name = value;
        else if (key == "tip") tip = value;
        else if (key == "list_background_effect") effect = value;
        else if (key == "theme_details") details = value;
        else
        {
            for (int i = 0; i < NUM_COLORS; ++i)
                if (key == themeColorKeys[i]) have[i] = themeColorParse(value, colors[i]);
        }
    }
    readable = readable && !ferror(fp);
    free(line);
    fclose(fp);

    FXbool valid = readable && !name.empty() && !name.contains(';') && !name.contains('\r') && !name.contains('\n');
    for (int i = 0; i < NUM_COLORS; ++i) valid = valid && have[i];
    if (!valid)
    {
        error = "Invalid theme file: " + file;
        return false;
    }

    Theme loaded(name.text(), tip.text(), colors[0], colors[1], colors[2], colors[3], colors[4], colors[5],
                 colors[6], colors[7], colors[8], colors[9], colors[10], colors[11]);
    loaded.effect = effect;
    if (!loaded.decodeProperties(details, error)) return false;
    if (!loaded.validateLibrary(error)) return false;
    theme = loaded;
    return true;
}

static FXString colorThemeLibraryPath()
{
    return FXPath::absolute(xf_userdatahome() + PATHSEPSTRING "themes" PATHSEPSTRING "colors");
}

static FXString themeFolderName(const FXString& name)
{
    FXString folder = name;
    for (FXint i = 0; i < folder.length(); ++i)
    {
        unsigned char c = folder[i];
        if (c < 32 || strchr("/\\<>:\"|?*", c))
            folder[i] = '_';
    }
    if (folder.empty() || folder == "." || folder == "..") folder = "Theme";
    return folder;
}

static FXbool writeThemeFile(const FXString& file, const Theme& theme, FXString& error)
{
    if (!theme.validateLibrary(error)) return false;
    FXString directory = FXPath::directory(file);
    if (xf_mkpath(directory.text(), 0755) != 0)
    {
        error = _("Cannot create theme folder: ") + directory;
        return false;
    }

    FXString templateName = file + ".tmp.XXXXXX";
    std::vector<char> temporary(templateName.text(), templateName.text() + templateName.length());
    temporary.push_back('\0');
    int descriptor = mkstemp(temporary.data());
    FILE* fp = descriptor < 0 ? NULL : fdopen(descriptor, "w");
    if (!fp)
    {
        int errorNumber = errno;
        if (descriptor >= 0)
        {
            close(descriptor);
            unlink(temporary.data());
        }
        error = FXStringFormat(_("Cannot write theme file %s: %s"), file.text(), strerror(errorNumber));
        return false;
    }
    fprintf(fp, "# Swordfish color theme\nname=%s\ntip=%s\n", theme.name.text(), theme.tip.text());
    for (int i = 0; i < NUM_COLORS; ++i)
        fprintf(fp, "%s=%s\n", themeColorKeys[i], themeColorText(theme.color[i]).text());
    if (!theme.effect.empty()) fprintf(fp, "list_background_effect=%s\n", theme.effect.text());
    if (!theme.properties.empty()) fprintf(fp, "theme_details=%s\n", theme.encodeProperties().text());
    FXbool written = !ferror(fp);
    if (fclose(fp) != 0) written = false;
    Theme reloaded;
    FXString reloadError;
    if (written && !loadThemeFile(temporary.data(), reloaded, reloadError))
    {
        written = false;
        error = _("Cannot save an unreadable theme file: ") + reloadError;
    }
    FXbool colorsMatch = written;
    if (colorsMatch)
    {
        for (FXint i = 0; i < NUM_COLORS && colorsMatch; ++i)
            colorsMatch = reloaded.color[i] == theme.color[i];
    }
    if (written && (reloaded.name != theme.name || reloaded.tip != theme.tip ||
                    reloaded.effect != theme.effect || reloaded.properties != theme.properties || !colorsMatch))
    {
        written = false;
        error = _("Cannot save theme file: the saved representation did not round-trip.");
    }
    if (!written || rename(temporary.data(), file.text()) != 0)
    {
        int errorNumber = errno;
        unlink(temporary.data());
        error = FXStringFormat(_("Cannot save theme file %s: %s"), file.text(), strerror(errorNumber));
        return false;
    }
    return true;
}

static void themeTileNames(const Theme& theme, FXbool pattern, std::set<FXString>& names)
{
    BackgroundEffect effect = BackgroundEffect::parse(theme.effect);
    FXString name = pattern ? effect.patternImage : effect.texture;
    if (!name.empty()) names.insert(name);
    for (const auto& entry : theme.properties)
    {
        if (entry.first.left(9) != "gradient.") continue;
        effect = BackgroundEffect::parse(entry.second);
        name = pattern ? effect.patternImage : effect.texture;
        if (!name.empty()) names.insert(name);
    }
}

static FXbool copyThemeTiles(FXApp* app, const Theme& theme, const FXString& folder, FXbool pattern, FXString& error)
{
    std::set<FXString> names;
    themeTileNames(theme, pattern, names);
    if (names.empty()) return true;

    FXString tileFolder = folder + PATHSEPSTRING + (pattern ? "patterns" : "textures");
    for (const FXString& name : names)
    {
        FXString source = pattern ? BackgroundEffect::patternPath(name, theme.assetRoot) :
                                    BackgroundEffect::texturePath(name, theme.assetRoot);
        if (!source.empty() && !(pattern ? BackgroundEffect::validatePattern(app, source, error) :
                                           BackgroundEffect::validateTexture(app, source, error)))
            return false;
        FXString destination;
        FXbool prepared = !source.empty() &&
            (pattern ? BackgroundEffect::preparePatternDestination(tileFolder, name, destination, error) :
                       BackgroundEffect::prepareTextureDestination(tileFolder, name, destination, error));
        if (source.empty() || !prepared ||
            (xf_realpath(source) != xf_realpath(destination) &&
                               !FXFile::copyFiles(source, destination, true)))
        {
            if (error.empty()) error = (pattern ? _("Cannot include pattern in theme folder: ") :
                                                  _("Cannot include texture in theme folder: ")) + name;
            return false;
        }
    }
    return true;
}

static void themeImageNames(const Theme& theme, std::set<FXString>& names)
{
    FXString name = theme.property("main", "background_image");
    if (!name.empty()) names.insert(name);
}

static FXbool copyThemeImages(FXApp* app, const Theme& theme, const FXString& folder, FXString& error)
{
    std::set<FXString> names;
    themeImageNames(theme, names);
    for (const FXString& name : names)
    {
        FXString source = BackgroundImage::path(name, theme.assetRoot);
        if (source.empty())
        {
            error = _("Cannot find background image: ") + name;
            return false;
        }
        std::unique_ptr<FXImage> image = BackgroundImage::load(app, source, error);
        if (!image) return false;
        FXString destination;
        if (!BackgroundEffect::prepareImageDestination(folder + PATHSEPSTRING "images", name, destination, error) ||
            (xf_realpath(source) != xf_realpath(destination) && !FXFile::copyFiles(source, destination, true)))
        {
            if (error.empty()) error = _("Cannot include background image in theme folder: ") + name;
            return false;
        }
    }
    return true;
}

static FXbool removeUnusedThemeGraphics(int parent, const FXString& name, const FXString& relative,
                                       const std::set<FXString>& keep, FXbool images,
                                       FXint depth, FXString& error)
{
    int fd = openat(parent, name.text(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
    {
        if (errno == ENOENT) return true;
        error = relative + ": " + strerror(errno);
        return false;
    }
    DIR* directory = fdopendir(fd);
    if (!directory)
    {
        error = relative + ": " + strerror(errno);
        close(fd);
        return false;
    }
    FXbool success = true;
    while (true)
    {
        errno = 0;
        struct dirent* entry = readdir(directory);
        if (!entry)
        {
            if (errno)
            {
                error = relative + ": " + strerror(errno);
                success = false;
            }
            break;
        }
        FXString child = entry->d_name;
        if (child == "." || child == "..") continue;
        FXString path = relative.empty() ? child : relative + "/" + child;
        struct stat info;
        if (fstatat(fd, child.text(), &info, AT_SYMLINK_NOFOLLOW) != 0)
        {
            error = path + ": " + strerror(errno);
            success = false;
            break;
        }
        if (S_ISDIR(info.st_mode))
        {
            if (depth >= 64)
            {
                error = path + ": " + _("The graphic folder nesting is too deep.");
                success = false;
                break;
            }
            if (!removeUnusedThemeGraphics(fd, child, path, keep, images, depth + 1, error))
            {
                success = false;
                break;
            }
        }
        else if (S_ISREG(info.st_mode))
        {
            FXString extension = FXPath::extension(child).lower();
            if ((extension == "png" || (images && (extension == "jpg" || extension == "jpeg"))) &&
                keep.find(path) == keep.end() && unlinkat(fd, child.text(), 0) != 0)
            {
                error = path + ": " + strerror(errno);
                success = false;
                break;
            }
        }
    }
    if (closedir(directory) != 0 && success)
    {
        error = relative + ": " + strerror(errno);
        success = false;
    }
    return success;
}

static FXbool cleanThemeGraphics(const Theme& theme, const FXString& themeFile,
                                 const std::vector<Theme>& retained, FXString& error)
{
    int root = open(theme.assetRoot.text(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (root < 0)
    {
        error = theme.assetRoot + ": " + strerror(errno);
        return false;
    }
    DIR* directory = fdopendir(root);
    if (!directory)
    {
        error = theme.assetRoot + ": " + strerror(errno);
        close(root);
        return false;
    }
    FXbool success = true;
    while (true)
    {
        errno = 0;
        struct dirent* entry = readdir(directory);
        if (!entry)
        {
            if (errno)
            {
                error = theme.assetRoot + ": " + strerror(errno);
                success = false;
            }
            break;
        }
        FXString name = entry->d_name;
        if (name != FXPath::name(themeFile) && FXPath::extension(name).lower() == "swordfish-theme")
        {
            error = _("Another theme file shares this folder: ") + name;
            success = false;
            break;
        }
    }
    const char* folders[] = {"textures", "patterns", "images"};
    for (FXint kind = 0; success && kind < 3; ++kind)
    {
        std::set<FXString> names, keep;
        if (kind == 2) themeImageNames(theme, names);
        else themeTileNames(theme, kind == 1, names);
        for (const Theme& previous : retained)
        {
            if (previous.assetRoot.empty() ||
                FXPath::absolute(previous.assetRoot) != FXPath::absolute(theme.assetRoot)) continue;
            if (kind == 2) themeImageNames(previous, names);
            else themeTileNames(previous, kind == 1, names);
        }
        for (const FXString& name : names)
        {
            FXString relative;
            if (!BackgroundEffect::textureRelativePath(name, relative))
            {
                error = _("Invalid graphic reference: ") + name;
                success = false;
                break;
            }
            keep.insert(FXString(folders[kind]) + "/" + relative + (kind == 2 ? "" : ".png"));
            FXString resolved = kind == 2 ? BackgroundImage::path(name, theme.assetRoot) :
                                kind == 1 ? BackgroundEffect::patternPath(name, theme.assetRoot) :
                                            BackgroundEffect::texturePath(name, theme.assetRoot);
            FXString prefix = FXPath::absolute(theme.assetRoot) + PATHSEPSTRING;
            if (!resolved.empty())
            {
                resolved = FXPath::absolute(resolved);
                if (resolved.left(prefix.length()) == prefix)
                    keep.insert(resolved.mid(prefix.length(), resolved.length() - prefix.length()));
            }
        }
        if (success)
            success = removeUnusedThemeGraphics(root, folders[kind], folders[kind], keep, kind == 2, 0, error);
    }
    if (closedir(directory) != 0 && success)
    {
        error = theme.assetRoot + ": " + strerror(errno);
        success = false;
    }
    return success;
}

static void loadCustomThemeFolders(vector_Theme& themes, std::map<FXString, FXString>& libraryFiles)
{
    FXString root = colorThemeLibraryPath();
    FXDir directory;
    if (!directory.open(root)) return;

    std::vector<FXString> folders;
    while (directory.next())
    {
        FXString entry = directory.name();
        if (entry == "." || entry == ".." || entry[0] == '.') continue;
        FXString path = root + PATHSEPSTRING + entry;
        if (xf_isdirectory(path) && !xf_islink(path)) folders.push_back(path);
    }
    std::sort(folders.begin(), folders.end());
    for (const FXString& folder : folders)
    {
        FXString file = folder + PATHSEPSTRING "theme.swordfish-theme";
        if (!xf_existfile(file))
        {
            FXDir contents;
            std::vector<FXString> candidates;
            if (contents.open(folder))
                while (contents.next())
                {
                    FXString entry = contents.name();
                    FXString candidate = folder + PATHSEPSTRING + entry;
                    if (!entry.empty() && entry[0] != '.' && FXPath::extension(entry) == "swordfish-theme" &&
                        !xf_islink(candidate) && xf_isfile(candidate))
                        candidates.push_back(candidate);
                }
            if (candidates.size() > 1)
            {
                appLog(APP_LOG_ERRORS, "theme-library-ambiguous", folder);
                continue;
            }
            if (candidates.empty()) continue;
            file = candidates[0];
        }
        if (xf_islink(file))
        {
            appLog(APP_LOG_ERRORS, "theme-library-load-failed", file + ": " + _("Theme file is a symbolic link."));
            continue;
        }
        Theme theme;
        FXString error;
        if (!loadThemeFile(file, theme, error))
        {
            if (xf_existfile(file)) appLog(APP_LOG_ERRORS, "theme-library-load-failed", error);
            continue;
        }
        FXbool duplicate = false;
        for (const Theme& existing : themes)
            if (existing.name == theme.name) duplicate = true;
        if (duplicate)
        {
            appLog(APP_LOG_ERRORS, "theme-library-duplicate", theme.name + " in " + folder);
            continue;
        }
        theme.assetRoot = folder;
        themes.push_back(theme.libraryReference());
        libraryFiles[theme.name] = file;
    }
}


static FXbool isExtensionAssociationKey(const FXString& key)
{
    return !key.empty() && key[0] != '/' && key != FileDict::defaultExecBinding &&
           key != FileDict::defaultDirBinding && key != FileDict::defaultFileBinding;
}

static std::map<std::string, FXString> hostExtensionMimeTypes()
{
    std::map<std::string, FXString> types;
    std::map<std::string, int> weights;
    const char* home = getenv("SWORDFISH_HOST_XDG_DATA_HOME");
    if (!home)
    {
        home = getenv("XDG_DATA_HOME");
    }
    FXString directories = home && *home ? FXString(home) : FXSystem::getHomeDirectory() + "/.local/share";
    const char* system = getenv("SWORDFISH_HOST_XDG_DATA_DIRS");
    if (!system)
    {
        system = getenv("XDG_DATA_DIRS");
    }
    directories += ":" + FXString(system && *system ? system : "/usr/local/share:/usr/share");
    for (int i = 0; i <= directories.contains(':'); i++)
    {
        FXString directory = directories.section(':', i);
        if (directory.empty())
        {
            continue;
        }
        FXString path = directory + "/mime/globs2";
        FILE* file = fopen(path.text(), "r");
        FXbool legacy = false;
        if (!file && errno == ENOENT)
        {
            path = directory + "/mime/globs";
            file = fopen(path.text(), "r");
            legacy = true;
        }
        if (!file)
        {
            if (errno != ENOENT)
            {
                appLog(APP_LOG_ERRORS, "mime-database-read-failed", path + ": " + strerror(errno));
            }
            continue;
        }
        char buffer[4096];
        while (fgets(buffer, sizeof(buffer), file))
        {
            FXString line = FXString(buffer).trim();
            if (line.empty() || line[0] == '#')
            {
                continue;
            }
            FXString mime = line.section(':', legacy ? 0 : 1);
            FXString pattern = line.section(':', legacy ? 1 : 2);
            if (pattern.left(2) != "*." || mime.find('/') < 0)
            {
                continue;
            }
            FXString extension = pattern.mid(2, pattern.length() - 2).lower();
            if (extension.empty() || extension.find_first_of("*?[]/") >= 0)
            {
                continue;
            }
            int weight = legacy ? 50 : atoi(line.section(':', 0).text());
            std::string key(extension.text());
            if (types.find(key) == types.end() || weight > weights[key])
            {
                types[key] = mime;
                weights[key] = weight;
            }
        }
        if (ferror(file))
        {
            appLog(APP_LOG_ERRORS, "mime-database-read-failed", path + ": " + strerror(errno));
        }
        fclose(file);
    }
    return types;
}


class PreferencesScrollWindow : public FXScrollWindow
{
private:
    FXint maxHeight;
    FXint minHeight;

public:
    PreferencesScrollWindow(FXComposite* parent, FXuint opts, FXint minheight, FXint maxheight) :
        FXScrollWindow(parent, opts),
        maxHeight(maxheight),
        minHeight(minheight)
    {
        verticalScrollBar()->setLine(getApp()->getNormalFont()->getFontHeight());
        horizontalScrollBar()->setLine(getApp()->getNormalFont()->getFontWidth());
    }

    FXint getDefaultHeight() override
    {
        return FXMAX(minHeight, FXMIN(FXScrollWindow::getDefaultHeight(), maxHeight));
    }
};


static FXVerticalFrame* createPreferencesPage(FXTabBook* tabbook)
{
    FXint screenHeight = tabbook->getRoot()->getHeight();
    FXint maxHeight = FXMAX(160, screenHeight - 220);
    FXint minHeight = FXMIN(480, maxHeight);
    PreferencesScrollWindow* scroll = new PreferencesScrollWindow(tabbook, LAYOUT_FILL_X | LAYOUT_FILL_Y,
                                                                 minHeight, maxHeight);
    return new FXVerticalFrame(scroll, FRAME_NONE | LAYOUT_FILL_X, 0, 0, 0, 0, 0, 0, 10, 0);
}

FXVerticalFrame* PreferencesBox::addPage(Category category, const FXString& name)
{
    FXTabBook* book = categories[category].tabs;
    new DialogTabItem(book, name);
    return createPreferencesPage(book);
}

void PreferencesBox::selectCategory(FXint category)
{
    currentCategory = category;
    categoryPages->show();
    categoryPages->setCurrent(category);
    pageTitle->setText(categories[category].name);
    pageTitle->setBackColor(DialogColors::accent);
    for (FXint i = 0; i < CATEGORY_COUNT; ++i)
    {
        categories[i].button->setBackColor(i == category ? DialogColors::accent : DialogColors::background);
        categories[i].button->setIcon(i == category && categories[i].selectedIcon ?
                                       categories[i].selectedIcon : categories[i].icon);
    }
}

void PreferencesBox::rememberNavigation()
{
    getApp()->reg().writeIntEntry("PREFERENCES", "category", currentCategory);
    for (FXint i = 0; i < CATEGORY_COUNT; ++i)
        getApp()->reg().writeIntEntry("PREFERENCES", FXStringVal(i).text(), categories[i].tabs->getCurrent());
}

long PreferencesBox::onCmdCategory(FXObject*, FXSelector selector, void*)
{
    selectCategory(FXSELID(selector) - ID_CATEGORY_FIRST);
    rememberNavigation();
    return 1;
}

long PreferencesBox::onCmdPage(FXObject*, FXSelector, void*)
{
    rememberNavigation();
    return 1;
}

static FXString settingLabels(FXWindow* window)
{
    FXString text;
    if (FXLabel* label = dynamic_cast<FXLabel*>(window)) text += label->getText() + "\n";
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        text += settingLabels(child);
    text.substitute("&", "");
    return text.lower();
}

long PreferencesBox::onFilter(FXObject*, FXSelector, void*)
{
    FXString query = settingsFilter->getText().lower().trim();
    FXint first = -1;
    for (FXint category = 0; category < CATEGORY_COUNT; ++category)
    {
        CategoryPage& page = categories[category];
        FXString name = page.name;
        FXbool match = query.empty() || (name.lower().find(query) >= 0);
        FXint matchingTab = -1;
        for (FXint tab = 0; tab < page.tabs->numChildren() / 2; ++tab)
        {
            FXString labels = settingLabels(page.tabs->childAtIndex(2 * tab)) +
                              settingLabels(page.tabs->childAtIndex(2 * tab + 1));
            if (!query.empty() && labels.find(query) >= 0)
            {
                match = true;
                if (matchingTab < 0) matchingTab = tab;
            }
        }
        if (match)
        {
            page.button->show();
            if (first < 0) first = category;
            if (matchingTab >= 0) page.tabs->setCurrent(matchingTab);
        }
        else
            page.button->hide();
    }
    if (first < 0)
    {
        pageTitle->setText(_("No matching settings"));
        categoryPages->hide();
    }
    else
        selectCategory(categories[currentCategory].button->shown() ? currentCategory : first);
    categories[0].button->getParent()->recalc();
    return 1;
}

void PreferencesBox::create()
{
    DialogBox::create();
    for (CategoryPage& page : categories)
    {
        if (page.icon) page.icon->create();
        if (page.selectedIcon) page.selectedIcon->create();
    }
    selectCategory(currentCategory);
}

void PreferencesBox::show(FXuint placement)
{
    resize(FXMAX(getWidth(), FXMIN(1000, FXMAX(160, getRoot()->getWidth() - 80))),
           FXMAX(getHeight(), FXMIN(740, FXMAX(160, getRoot()->getHeight() - 100))));
    DialogBox::show(placement);
    onFilter(NULL, 0, NULL);
    getApp()->addTimeout(this, ID_ICON_THEME_PREVIEWS, 100);
}

PreferencesBox::~PreferencesBox()
{
    getApp()->removeTimeout(this, ID_BACKUP_CHECK);
    getApp()->removeTimeout(this, ID_ICON_THEME_PREVIEWS);
    for (CategoryPage& page : categories)
    {
        delete page.icon;
        delete page.selectedIcon;
    }
}


// Create hilite color from given color for gradient controls
static FXColor makeHiliteColorGradient(FXColor color)
{
    FXuint r, g, b;

    r = FXREDVAL(color);
    g = FXGREENVAL(color);
    b = FXBLUEVAL(color);

    r = (FXuint)(FXMIN(1.2 * r, 255));
    g = (FXuint)(FXMIN(1.2 * g, 255));
    b = (FXuint)(FXMIN(1.2 * b, 255));

    return FXRGB(r, g, b);
}


// Create shadow color from given color for gradient controls
static FXColor makeShadowColorGradient(FXColor color)
{
    FXuint r, g, b;

    r = FXREDVAL(color);
    g = FXGREENVAL(color);
    b = FXBLUEVAL(color);

    r = (FXuint)(0.7 * r);
    g = (FXuint)(0.7 * g);
    b = (FXuint)(0.7 * b);

    return FXRGB(r, g, b);
}


// Get header name from the column id
FXString getHeaderName(FXuint id)
{
    FXString name;

    switch (id)
    {
    case FileList::ID_COL_NAME:
        name = _("Name");
        break;

    case FileList::ID_COL_SIZE:
        name = _("Size");
        break;

    case FileList::ID_COL_TYPE:
        name = _("Type");
        break;

    case FileList::ID_COL_EXT:
        name = _("Extension");
        break;

    case FileList::ID_COL_DATE:
        name = _("Modified Date");
        break;

    case FileList::ID_COL_USER:
        name = _("User");
        break;

    case FileList::ID_COL_GROUP:
        name = _("Group");
        break;

    case FileList::ID_COL_PERMS:
        name = _("Permissions");
        break;

    case FileList::ID_COL_LINK:
        name = _("Link");
        break;
    }
    return name;
}


// Map
FXDEFMAP(PreferencesBox) PreferencesMap[] =
{
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_ACCEPT, PreferencesBox::onCmdAccept),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_CANCEL, PreferencesBox::onCmdCancel),
    FXMAPFUNC(SEL_COMMAND, DialogBox::ID_CANCEL, PreferencesBox::onCmdCancel),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_APPLY, PreferencesBox::onCmdAccept),
    FXMAPFUNCS(SEL_COMMAND, PreferencesBox::ID_CATEGORY_FIRST, PreferencesBox::ID_CATEGORY_LAST,
               PreferencesBox::onCmdCategory),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_CATEGORY_TAB, PreferencesBox::onCmdPage),
    FXMAPFUNC(SEL_CHANGED, PreferencesBox::ID_FILTER, PreferencesBox::onFilter),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_THEME_EDIT, PreferencesBox::onCmdThemeEditor),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_THEME_NEW, PreferencesBox::onCmdThemeEditor),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_THEME_DUPLICATE, PreferencesBox::onCmdThemeEditor),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_CUSTOM_ACTIONS, PreferencesBox::onCmdCustomActions),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BACKUP_NOW, PreferencesBox::onCmdBackupNow),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_BACKUP_NOW, PreferencesBox::onUpdBackupNow),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BACKUP_RESTORE, PreferencesBox::onCmdBackupRestore),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_BACKUP_RESTORE, PreferencesBox::onUpdBackupRestore),
    FXMAPFUNC(SEL_TIMEOUT, PreferencesBox::ID_BACKUP_CHECK, PreferencesBox::onBackupCheck),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_ASSOCIATION_LIST, PreferencesBox::onCmdAssociationSelected),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_ASSOCIATION_APPLY, PreferencesBox::onCmdAssociationApply),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_ASSOCIATION_RESET, PreferencesBox::onCmdAssociationReset),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_RESTORE_PROGRAM_DEFAULTS,
              PreferencesBox::onCmdRestoreProgramDefaults),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BROWSE_TXTEDIT, PreferencesBox::onCmdBrowse),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BROWSE_TXTVIEW, PreferencesBox::onCmdBrowse),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BROWSE_IMGVIEW, PreferencesBox::onCmdBrowse),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BROWSE_IMGEDIT, PreferencesBox::onCmdBrowse),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BROWSE_ARCHIVER, PreferencesBox::onCmdBrowse),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BROWSE_PDFVIEW, PreferencesBox::onCmdBrowse),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BROWSE_PDFEDIT, PreferencesBox::onCmdBrowse),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BROWSE_VIDEOPLAY, PreferencesBox::onCmdBrowse),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BROWSE_AUDIOPLAY, PreferencesBox::onCmdBrowse),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BROWSE_XTERM, PreferencesBox::onCmdBrowse),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BROWSE_MOUNTCMD, PreferencesBox::onCmdBrowse),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_BROWSE_UMOUNTCMD, PreferencesBox::onCmdBrowse),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_THEME_SAVEAS, PreferencesBox::onCmdThemeSaveAs),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_THEME_RENAME, PreferencesBox::onCmdThemeRename),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_THEME_REMOVE, PreferencesBox::onCmdThemeRemove),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_THEME_EXPORT, PreferencesBox::onCmdThemeExport),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_THEME_IMPORT, PreferencesBox::onCmdThemeImport),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_THEME_EXPORT, PreferencesBox::onUpdThemeExport),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_THEME_RENAME, PreferencesBox::onUpdThemeExport),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_THEME_REMOVE, PreferencesBox::onUpdThemeExport),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, PreferencesBox::ID_THEME, PreferencesBox::onCmdPopupMenu),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_NORMALFONT, PreferencesBox::onCmdNormalFont),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_TEXTFONT, PreferencesBox::onCmdTextFont),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_THEME, PreferencesBox::onCmdTheme),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_ICON_THEME, PreferencesBox::onCmdIconTheme),
    FXMAPFUNC(SEL_CHANGED, PreferencesBox::ID_ICON_THEME, PreferencesBox::onCmdIconTheme),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_ICON_THEME_FILTER, PreferencesBox::onFilterIconThemes),
    FXMAPFUNC(SEL_CHANGED, PreferencesBox::ID_ICON_THEME_FILTER, PreferencesBox::onFilterIconThemes),
    FXMAPFUNC(SEL_TIMEOUT, PreferencesBox::ID_ICON_THEME_PREVIEWS, PreferencesBox::onIconThemePreviews),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_START_HOMEDIR, PreferencesBox::onCmdStartDir),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_START_CURRENTDIR, PreferencesBox::onCmdStartDir),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_START_LASTDIR, PreferencesBox::onCmdStartDir),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_NEWTAB_HOMEDIR, PreferencesBox::onCmdNewTabDir),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_NEWTAB_CURRENTDIR, PreferencesBox::onCmdNewTabDir),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_NEWTAB_ROOTDIR, PreferencesBox::onCmdNewTabDir),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_PKEXEC_CMD, PreferencesBox::onCmdSuMode),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_SU_CMD, PreferencesBox::onCmdSuMode),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_SUDO_CMD, PreferencesBox::onCmdSuMode),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_WHEELADJUST, PreferencesBox::onCmdWheelAdjust),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_SCROLLBARSIZE, PreferencesBox::onCmdScrollBarSize),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_CHANGE_KEYBINDINGS, PreferencesBox::onCmdChangeKeyBindings),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_RESTORE_KEYBINDINGS, PreferencesBox::onCmdRestoreKeyBindings),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_COPY_SUFFIX_BEFORE, PreferencesBox::onCmdCopySuffixPos),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_COPY_SUFFIX_AFTER, PreferencesBox::onCmdCopySuffixPos),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_DIRPANEL_PLACES_TREE, PreferencesBox::onCmdDirPanelMode),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_DIRPANEL_PLACES, PreferencesBox::onCmdDirPanelMode),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_DIRPANEL_TREE, PreferencesBox::onCmdDirPanelMode),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_LISTCOL_UP, PreferencesBox::onCmdColUp),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_LISTCOL_DOWN, PreferencesBox::onCmdColDown),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_VIEW_COL, PreferencesBox::onCmdViewCol),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_COLUMN_PANE, PreferencesBox::onCmdColumnPane),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_COLUMN_WIDTH, PreferencesBox::onUpdColumnWidths),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_COLUMN_WIDTH, PreferencesBox::onCmdColumnWidths),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_DIRPANEL_PLACES_STARTUP, PreferencesBox::onCmdDirPanelStartup),
    FXMAPFUNC(SEL_COMMAND, PreferencesBox::ID_DIRPANEL_TREE_STARTUP, PreferencesBox::onCmdDirPanelStartup),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_LISTCOL_UP, PreferencesBox::onUpdListColUpDown),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_LISTCOL_DOWN, PreferencesBox::onUpdListColUpDown),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_WHEELADJUST, PreferencesBox::onUpdWheelAdjust),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_SCROLLBARSIZE, PreferencesBox::onUpdScrollBarSize),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_MOUNT_TIMEOUT, PreferencesBox::onUpdMountTimeout),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_SINGLE_CLICK_FILEOPEN, PreferencesBox::onUpdSingleClickFileopen),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_EXEC_TEXT_FILES, PreferencesBox::onUpdExecTextFiles),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_CONFIRM_TRASH, PreferencesBox::onUpdTrash),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_TRASH_BYPASS, PreferencesBox::onUpdTrash),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_ARCHIVE_FORMAT, PreferencesBox::onUpdArchiveFormat),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_CONFIRM_DEL_EMPTYDIR, PreferencesBox::onUpdConfirmDelEmptyDir),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_PKEXEC_CMD, PreferencesBox::onUpdSuMode),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_SU_CMD, PreferencesBox::onUpdSuMode),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_SUDO_CMD, PreferencesBox::onUpdSuMode),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_START_HOMEDIR, PreferencesBox::onUpdStartDir),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_START_CURRENTDIR, PreferencesBox::onUpdStartDir),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_START_LASTDIR, PreferencesBox::onUpdStartDir),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_NEWTAB_HOMEDIR, PreferencesBox::onUpdNewTabDir),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_NEWTAB_CURRENTDIR, PreferencesBox::onUpdNewTabDir),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_NEWTAB_ROOTDIR, PreferencesBox::onUpdNewTabDir),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_COPY_SUFFIX_BEFORE, PreferencesBox::onUpdCopySuffixPos),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_COPY_SUFFIX_AFTER, PreferencesBox::onUpdCopySuffixPos),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_DIRPANEL_PLACES_TREE, PreferencesBox::onUpdDirPanelMode),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_DIRPANEL_PLACES, PreferencesBox::onUpdDirPanelMode),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_DIRPANEL_TREE, PreferencesBox::onUpdDirPanelMode),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_DIRPANEL_PLACES_STARTUP, PreferencesBox::onUpdDirPanelStartup),
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_DIRPANEL_TREE_STARTUP, PreferencesBox::onUpdDirPanelStartup),
#if defined(linux) && defined(XFE_AUTOMOUNTER)
    FXMAPFUNC(SEL_UPDATE, PreferencesBox::ID_AUTO_OPEN, PreferencesBox::onUpdAutoOpen),
#endif
    FXMAPFUNC(SEL_QUERY_TIP, PreferencesBox::ID_THEME, PreferencesBox::onQueryTip),
};

// Object implementation
FXIMPLEMENT(PreferencesBox, DialogBox, PreferencesMap, ARRAYNUMBER(PreferencesMap))

// Construct
PreferencesBox::PreferencesBox(FXWindow* win, FXColor listbackcolor, FXColor listforecolor, FXColor highlightcolor,
                               FXColor pbarcolor, FXColor attentioncolor, FXColor scrollbarcolor) :
    DialogBox(win, _("Preferences"),
              DECOR_TITLE | DECOR_BORDER | DECOR_MAXIMIZE | DECOR_SHRINKABLE | DECOR_STRETCHABLE | DECOR_CLOSE)
{
    // Current theme
    currTheme.name = _("Current Theme");
    currTheme.tip = _("Applied theme, right click to save");
    Theme activeTheme = Theme::current(getApp());
    for (FXint i = 0; i < 6; ++i) currTheme.color[i] = activeTheme.color[i];
    currTheme.color[6] = getApp()->reg().readColorEntry("SETTINGS", "listbackcolor", listbackcolor);
    currTheme.color[7] = getApp()->reg().readColorEntry("SETTINGS", "listforecolor", listforecolor);
    currTheme.color[8] = getApp()->reg().readColorEntry("SETTINGS", "highlightcolor", highlightcolor);
    currTheme.color[9] = getApp()->reg().readColorEntry("SETTINGS", "pbarcolor", pbarcolor);
    currTheme.color[10] = getApp()->reg().readColorEntry("SETTINGS", "attentioncolor", attentioncolor);
    currTheme.color[11] = getApp()->reg().readColorEntry("SETTINGS", "scrollbarcolor", scrollbarcolor);
    currTheme.effect = getApp()->reg().readStringEntry("SETTINGS", "list_background_effect", "");
    currTheme.assetRoot = activeTheme.assetRoot;
    currTheme.properties = activeTheme.properties;

    Themes.push_back(currTheme);

    // Other default themes
    Theme theme;

    theme = Theme("MX Blues", _("A dark blue grey theme with teal lists and yellow selected text"),
                      FXRGB(41, 53, 59), FXRGB(125, 125, 125), FXRGB(30, 36, 45), FXRGB(240, 248, 255),
                      FXRGB(28, 69, 137), FXRGB(255, 255, 0), FXRGB(15, 53, 64), FXRGB(240, 248, 255),
                      FXRGB(17, 61, 72), FXRGB(82, 129, 148), FXRGB(255, 0, 0), FXRGB(156, 186, 205));
    Themes.push_back(theme);

    theme = Theme("Clearlooks", _("A light grey theme with white background"), FXRGB(237, 236, 235),
                      FXRGB(125, 125, 125), FXRGB(255, 255, 255), FXRGB(0, 0, 0),
                      FXRGB(139, 175, 220), FXRGB(255, 255, 255), FXRGB(255, 255, 255), FXRGB(0, 0, 0),
                      FXRGB(238, 238, 238), FXRGB(121, 153, 192), FXRGB(255, 0, 0), FXRGB(149, 178, 215));
    Themes.push_back(theme);

    theme = Theme("Dark", _("A dark theme"), FXRGB(52, 52, 52), FXRGB(105, 105, 105), FXRGB(36, 36, 36),
                      FXRGB(215, 215, 215),
                      FXRGB(49, 86, 124), FXRGB(255, 255, 255), FXRGB(36, 36, 36), FXRGB(215, 215, 215),
                      FXRGB(69, 69, 69), FXRGB(49, 86, 124), FXRGB(255, 0, 0), FXRGB(72, 72, 72));
    Themes.push_back(theme);

    theme = Theme("Blue Bird", _("A blue grey theme with white background"), FXRGB(165, 178, 198),
                      FXRGB(115, 115, 115), FXRGB(255, 255, 255), FXRGB(0, 0, 0),
                      FXRGB(49, 101, 156), FXRGB(255, 255, 255), FXRGB(255, 255, 255), FXRGB(0, 0, 0),
                      FXRGB(238, 238, 238), FXRGB(49, 101, 156), FXRGB(255, 0, 0), FXRGB(68, 106, 146));
    Themes.push_back(theme);

    theme = Theme("Slate Blue", _("A light blue theme with grey background"), FXRGB(156, 186, 205),
                      FXRGB(125, 125, 125), FXRGB(197, 194, 197), FXRGB(0, 0, 0),
                      FXRGB(82, 129, 148), FXRGB(255, 255, 255), FXRGB(197, 194, 197), FXRGB(0, 0, 0),
                      FXRGB(238, 238, 238), FXRGB(82, 129, 148), FXRGB(255, 0, 0), FXRGB(156, 186, 205));
    Themes.push_back(theme);

    theme = Theme("Charcoal", _("A charcoal grey theme"), FXRGB(52, 52, 52), FXRGB(105, 105, 105),
                      FXRGB(56, 56, 56), FXRGB(215, 215, 215), FXRGB(49, 86, 124), FXRGB(255, 255, 255),
                      FXRGB(63, 63, 63), FXRGB(215, 215, 215), FXRGB(69, 69, 69), FXRGB(49, 86, 124),
                      FXRGB(255, 0, 0), FXRGB(72, 72, 72));
    Themes.push_back(theme);

    theme = Theme("Forest Green", _("A teal theme with dark grey bars"), FXRGB(41, 53, 59), FXRGB(125, 125, 125),
                      FXRGB(0, 147, 147), FXRGB(255, 255, 255), FXRGB(82, 129, 148), FXRGB(255, 255, 255),
                      FXRGB(0, 128, 128), FXRGB(0, 0, 0), FXRGB(0, 123, 128), FXRGB(82, 129, 148),
                      FXRGB(255, 0, 0), FXRGB(156, 186, 205));
    Themes.push_back(theme);

    theme = Theme("Forest Green 2", _("A teal theme with bright cyan selections"), FXRGB(41, 53, 59), FXRGB(0, 0, 255),
                      FXRGB(0, 147, 147), FXRGB(255, 255, 255), FXRGB(0, 255, 255), FXRGB(0, 0, 0),
                      FXRGB(0, 128, 128), FXRGB(255, 255, 255), FXRGB(6, 143, 148), FXRGB(82, 129, 148),
                      FXRGB(255, 0, 0), FXRGB(156, 186, 205));
    Themes.push_back(theme);

    theme = Theme("Gray-Blue", _("A dark blue grey theme with charcoal bars"), FXRGB(39, 47, 48),
                      FXRGB(125, 125, 125), FXRGB(30, 36, 45), FXRGB(240, 248, 255),
                      FXRGB(28, 69, 137), FXRGB(255, 255, 0), FXRGB(30, 36, 45), FXRGB(240, 248, 255),
                      FXRGB(43, 51, 64), FXRGB(82, 129, 148), FXRGB(255, 0, 0), FXRGB(156, 186, 205));
    Themes.push_back(theme);

    FXString builtinThemeDirectory = FXPath::directory(execpath) + "/../share/swordfish/themes";
    if (!xf_isdirectory(builtinThemeDirectory))
        builtinThemeDirectory = FXPath::directory(execpath) + "/../themes";
    for (const char* filename : builtinThemeFiles)
    {
        Theme builtin;
        FXString error;
        FXString path = builtinThemeDirectory + PATHSEPSTRING + filename;
        if (loadThemeFile(path, builtin, error))
            Themes.push_back(builtin);
        else
            appLog(APP_LOG_ERRORS, "builtin-theme-load-failed", error);
    }

    numDefaultThemes = static_cast<FXint>(Themes.size());
    loadCustomThemeFolders(Themes, themeLibraryFiles);

    // Custom themes
    if (getApp()->reg().readStringEntry("THEMES", "theme0", NULL))
    {
        FXuint i = 0;
        while (1)
        {
            FXString regkey = "theme" + FXStringVal(i);
            FXString data = getApp()->reg().readStringEntry("THEMES", regkey.text(), NULL);

            if (data != "")
            {
                FXString name = data.section(';', 0);
                FXString tip = data.section(';', 1);
                if (tip == "")
                {
                    tip = _("Custom theme, right click to rename or remove");
                }
                FXColor color0 = FXUIntVal(data.section(';', 2));
                FXColor color1 = FXUIntVal(data.section(';', 3));
                FXColor color2 = FXUIntVal(data.section(';', 4));
                FXColor color3 = FXUIntVal(data.section(';', 5));
                FXColor color4 = FXUIntVal(data.section(';', 6));
                FXColor color5 = FXUIntVal(data.section(';', 7));
                FXColor color6 = FXUIntVal(data.section(';', 8));
                FXColor color7 = FXUIntVal(data.section(';', 9));
                FXColor color8 = FXUIntVal(data.section(';', 10));
                FXColor color9 = FXUIntVal(data.section(';', 11));
                FXColor color10 = FXUIntVal(data.section(';', 12));
                FXColor color11 = FXUIntVal(data.section(';', 13));

                Theme theme = Theme(name.text(), tip.text(), color0, color1, color2, color3, color4,
                                    color5, color6, color7, color8, color9, color10, color11);
                theme.effect = data.section(';', 14);
                FXString error;
                FXbool validTheme = true;
                if (!theme.decodeProperties(data.section(';', 15), error))
                {
                    appLog(APP_LOG_ERRORS, "theme-properties-invalid", theme.name + ": " + error);
                    validTheme = false;
                }
                else if (!theme.validateLibrary(error))
                {
                    appLog(APP_LOG_ERRORS, "theme-library-invalid", theme.name + ": " + error);
                    validTheme = false;
                }
                FXbool duplicate = false;
                for (const Theme& existing : Themes)
                    if (existing.name == theme.name) duplicate = true;
                if (validTheme && !duplicate) Themes.push_back(theme);

                i++;
            }
            else
            {
                break;
            }
        }
    }

    // Buttons
    FXHorizontalFrame* buttons = new DialogButtonBox(this, LAYOUT_SIDE_BOTTOM | LAYOUT_FILL_X, 0, 0, 0, 0, 10, 10, 5, 5);

    // Contents
    FXHorizontalFrame* contents = new FXHorizontalFrame(this,
                                                        LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y);

    // Accept
    FXButton* ok = new FXButton(buttons, _("&OK"), NULL, this, PreferencesBox::ID_ACCEPT,
                                BUTTON_INITIAL | BUTTON_DEFAULT | FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0,
                                0, 0, 20, 20);
    ok->addHotKey(KEY_Return);
    ok->setFocus();

    new FXButton(buttons, _("&Apply"), NULL, this, ID_APPLY,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    new FXButton(buttons, _("&Cancel"), NULL, this, PreferencesBox::ID_CANCEL,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);

    FXVerticalFrame* navigation = new FXVerticalFrame(contents, FRAME_NONE | LAYOUT_FILL_Y | LAYOUT_FIX_WIDTH,
                                                       0, 0, 178, 0, 0, 8, 0, 0);
    PreferencesScrollWindow* categoryScroll = new PreferencesScrollWindow(navigation, LAYOUT_FILL_X | LAYOUT_FILL_Y,
                                                                           400, 640);
    FXVerticalFrame* categoryButtons = new FXVerticalFrame(categoryScroll, FRAME_NONE | LAYOUT_FILL_X,
                                                            0, 0, 0, 0, 0, 0, 0, 0);
    new FXLabel(navigation, _("Filter settings:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    settingsFilter = new FXTextField(navigation, 16, this, ID_FILTER, TEXTFIELD_NORMAL | LAYOUT_FILL_X);
    settingsFilter->setTipText(_("Filter settings by category or setting label"));
    FXVerticalFrame* pages = new FXVerticalFrame(contents, FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y,
                                                 0, 0, 0, 0, 4, 0, 0, 0);
    pageTitle = new FXLabel(pages, "", NULL, JUSTIFY_LEFT | LAYOUT_FILL_X, 0, 0, 0, 0, 12, 12, 10, 10);
    categoryPages = new FXSwitcher(pages, LAYOUT_FILL_X | LAYOUT_FILL_Y | SWITCHER_HCOLLAPSE | SWITCHER_VCOLLAPSE);
    const char* names[CATEGORY_COUNT] = {_("General"), _("Panels & Tabs"), _("File List"), _("File Operations"),
        _("Appearance"), _("Language"), _("Programs"), _("Key Bindings"), _("Custom Actions"), _("System")};
    const char* icons[CATEGORY_COUNT] = {"general", "panels", "filelist", "fileops", "appearance", "language",
                                        "programs", "keybindings", "customactions", "system"};
    FXString iconDirectory = FXPath::directory(execpath) + "/../share/swordfish/icons/preferences/";
    FXint iconSize = FXCLAMP(32, getApp()->reg().readIntEntry("SETTINGS", "screenres", 100) * 48 / 100, 96);
    for (FXint category = 0; category < CATEGORY_COUNT; ++category)
    {
        CategoryPage& page = categories[category];
        page.name = names[category];
        for (FXint selected = 0; selected < 2; ++selected)
        {
            FXString path = iconDirectory + "pref-" + icons[category] + (selected ? "-selected.png" : ".png");
            FXFileStream stream;
            FXPNGIcon* icon = new FXPNGIcon(getApp());
            if (!stream.open(path, FXStreamLoad) || !icon->loadPixels(stream))
            {
                appLog(APP_LOG_ERRORS, "preferences-icon-load-failed", path);
                delete icon;
                continue;
            }
            icon->scale(iconSize, iconSize);
            if (selected) page.selectedIcon = icon;
            else page.icon = icon;
        }
        FXString label = page.name;
        label.substitute("&", "&&");
        page.button = new FXButton(categoryButtons, label, page.icon, this, ID_CATEGORY_FIRST + category,
                                    BUTTON_NORMAL | ICON_ABOVE_TEXT | LAYOUT_FILL_X, 0, 0, 0, 0, 4, 4, 10, 10);
        page.button->setJustify(JUSTIFY_CENTER_X | JUSTIFY_CENTER_Y);
        page.button->setIconPosition(ICON_ABOVE_TEXT);
        page.tabs = new FXTabBook(categoryPages, this, ID_CATEGORY_TAB, LAYOUT_FILL_X | LAYOUT_FILL_Y);
    }

    FXVerticalFrame* general = addPage(GENERAL, _("Starting"));
    FXVerticalFrame* generalOptions = addPage(GENERAL, _("General options"));
    FXVerticalFrame* addressAndScripts = addPage(GENERAL, _("Address bar and scripts"));
    FXVerticalFrame* backupPage = addPage(GENERAL, _("Backup"));
    FXVerticalFrame* folderPanel = addPage(PANELS, _("Folder panel view"));
    FXVerticalFrame* startupList = addPage(PANELS, _("Startup list"));
    FXVerticalFrame* copyOptions = addPage(FILE_OPERATIONS, _("Copy and move"));
    FXVerticalFrame* archivesPage = addPage(FILE_OPERATIONS, _("Archives"));

    FXGroupBox* group = new FXGroupBox(general, _("Starting"), GROUPBOX_TITLE_LEFT | FRAME_GROOVE |
                                       LAYOUT_FILL_X | LAYOUT_FILL_Y);
    new FXRadioButton(group, _("Start in home folder") + FXString(" "), this, PreferencesBox::ID_START_HOMEDIR);
    new FXRadioButton(group, _("Start in current folder") + FXString(" "), this, PreferencesBox::ID_START_CURRENTDIR);
    new FXRadioButton(group, _("Start in last visited folder") + FXString(" "), this, PreferencesBox::ID_START_LASTDIR);

    newtabdirmode = getApp()->reg().readUnsignedEntry("OPTIONS", "newtabdir_mode", NEWTAB_HOMEDIR) + ID_NEWTAB_HOMEDIR;
    oldnewtabdirmode = newtabdirmode;
    newtabdirtarget.connect(newtabdirmode);

    group = new FXGroupBox(generalOptions, _("General Options"), GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    trashcan = new FXCheckButton(group, _("Use trash can for file deletion (safe delete)") + FXString(" "));
    trashbypass = new FXCheckButton(group, _("Include a command to bypass the trash can (permanent delete)") + FXString(" "),
                                    this, ID_TRASH_BYPASS);
    autosave = new FXCheckButton(group, _("Auto save layout") + FXString(" "));
    savewinpos = new FXCheckButton(group, _("Save window position") + FXString(" "));
    diropen = new FXCheckButton(group, _("Single click folder open") + FXString(" "));
    fileopen = new FXCheckButton(group, _("Single click file open") + FXString(" "), this, ID_SINGLE_CLICK_FILEOPEN);
    filetooltips = new FXCheckButton(group, _("Display tooltips in file and folder lists") + FXString(" "), this,
                                     ID_FILE_TOOLTIPS);
    relativeresize = new FXCheckButton(group, _("Relative resizing of file lists") + FXString(" "), this,
                                       ID_RELATIVE_RESIZE);
    FXGroupBox* addressModeGroup = new FXGroupBox(addressAndScripts, _("Default address bar mode"),
                                                   GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    FXHorizontalFrame* addressModeRow = new FXHorizontalFrame(addressModeGroup, LAYOUT_FILL_X | FRAME_NONE,
                                                               0, 0, 0, 0, 0, 0, 0, 0);
    addressbuttonmode = new FXRadioButton(addressModeRow, _("Button mode (breadcrumbs)") + FXString(" "),
                                          &addressbarmodetarget, FXDataTarget::ID_OPTION + 1);
    addresseditmode = new FXRadioButton(addressModeRow, _("Edit mode (text)") + FXString(" "),
                                        &addressbarmodetarget, FXDataTarget::ID_OPTION + 0);
#ifdef STARTUP_NOTIFICATION
    usesn = new FXCheckButton(group, _("Notify when applications start up") + FXString(" "));
#endif

    FXGroupBox* script_group = new FXGroupBox(addressAndScripts, _("Executable scripts"),
                                              GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    FXVerticalFrame* script_vframe = new FXVerticalFrame(script_group, FRAME_NONE | LAYOUT_FILL_X);
    script_always = new FXRadioButton(script_vframe, _("Always run") + FXString(" "),
                                      &script_action_target, FXDataTarget::ID_OPTION + 0);
    script_ask = new FXRadioButton(script_vframe, _("Ask") + FXString(" "),
                                   &script_action_target, FXDataTarget::ID_OPTION + 1);
    script_never = new FXRadioButton(script_vframe, _("Don't run") + FXString(" "),
                                     &script_action_target, FXDataTarget::ID_OPTION + 2);

    FXMatrix* matrix = new FXMatrix(folderPanel, 3, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP);
    FXVerticalFrame* vframe = new FXVerticalFrame(matrix,
                                                  LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y |
                                                  LAYOUT_LEFT);
    new FXLabel(vframe, _("Folders panel view:"), NULL, JUSTIFY_LEFT);
    dirpanel_places_tree = new FXRadioButton(vframe, _("Places and tree"), this, ID_DIRPANEL_PLACES_TREE);
    dirpanel_places = new FXRadioButton(vframe, _("Places"), this, ID_DIRPANEL_PLACES);
    dirpanel_tree = new FXRadioButton(vframe, _("Tree"), this, ID_DIRPANEL_TREE);
    dirpanel_mode = getApp()->reg().readUnsignedEntry("OPTIONS", "dirpanel_mode", 0);

    if (dirpanel_mode == 0)
    {
        dirpanel_places_tree->setCheck(true);
        dirpanel_places->setCheck(false);
        dirpanel_tree->setCheck(false);
    }
    else if (dirpanel_mode == 1)
    {
        dirpanel_places_tree->setCheck(false);
        dirpanel_places->setCheck(true);
        dirpanel_tree->setCheck(false);
    }
    else // dirpanel_mode == 2
    {
        dirpanel_places_tree->setCheck(false);
        dirpanel_places->setCheck(false);
        dirpanel_tree->setCheck(true);
    }

    vframe = new FXVerticalFrame(startupList, LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y | LAYOUT_LEFT);
    dirpanel_startup = new FXLabel(vframe, _("Displayed list at startup:"), NULL, JUSTIFY_LEFT);
    dirpanel_placesstartup = new FXRadioButton(vframe, _("Places"), this, ID_DIRPANEL_PLACES_STARTUP);
    dirpanel_treestartup = new FXRadioButton(vframe, _("Tree"), this, ID_DIRPANEL_TREE_STARTUP);
    dirpanel_list_startup = getApp()->reg().readUnsignedEntry("OPTIONS", "dirpanel_list_startup", 0);
    if (dirpanel_list_startup == 0)
    {
        dirpanel_placesstartup->setCheck(true);
        dirpanel_treestartup->setCheck(false);
    }
    else
    {
        dirpanel_placesstartup->setCheck(false);
        dirpanel_treestartup->setCheck(true);
    }

    FXVerticalFrame* fileDisplay = addPage(FILE_LIST, _("Displayed columns"));
    matrix = new FXMatrix(fileDisplay, 2,
                          MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP | LAYOUT_FILL_COLUMN | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    new FXLabel(matrix,
                _("Date format used in file and folder lists:\n(Type 'man strftime' in a terminal for help on the format)"),
                NULL, JUSTIFY_LEFT);
    timeformat = new FXTextField(matrix, 15, NULL, 0, TEXTFIELD_NORMAL | LAYOUT_FILL_COLUMN | LAYOUT_FILL_X);
    oldtimeformat = getApp()->reg().readStringEntry("SETTINGS", "time_format", DEFAULT_TIME_FORMAT);
    timeformat->setText(oldtimeformat);

    matrix = new FXMatrix(copyOptions, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP | LAYOUT_FILL_X);
    new FXLabel(matrix, _("Suffix used for file copying in the same folder"), NULL, JUSTIFY_LEFT);
    copysuffix = new FXTextField(matrix, 15, NULL, 0, TEXTFIELD_NORMAL | LAYOUT_FILL_COLUMN | LAYOUT_FILL_X);
    oldcopysuffix = getApp()->reg().readStringEntry("OPTIONS", "copysuffix", DEFAULT_COPY_SUFFIX);
    copysuffix->setText(oldcopysuffix);

    vframe = new FXVerticalFrame(matrix, LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    FXRadioButton* copysuffix_before = new FXRadioButton(vframe,
                                                         _("Suffix added before file extension (ex: file (copy).txt)"),
                                                         this, ID_COPY_SUFFIX_BEFORE);
    FXRadioButton* copysuffix_after = new FXRadioButton(vframe,
                                                        _("Suffix added after file extension (ex: file.txt.copy)"),
                                                        this, ID_COPY_SUFFIX_AFTER);
    copysuffix_pos = getApp()->reg().readUnsignedEntry("OPTIONS", "copysuffix_pos", 0);
    if (copysuffix_pos == 0)
    {
        copysuffix_before->setCheck(true);
        copysuffix_after->setCheck(false);
    }
    else
    {
        copysuffix_before->setCheck(false);
        copysuffix_after->setCheck(true);
    }

    group = new FXGroupBox(copyOptions, _("Verification"), GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    verify_copy = new FXCheckButton(group, _("Verify copied and moved files with MD5 checksums (slower)") +
                                    FXString(" "));
    verify_copy->setCheck(getApp()->reg().readUnsignedEntry("OPTIONS", "verify_copy", false));

    group = new FXGroupBox(copyOptions, _("Intermediate file"), GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    FXHorizontalFrame* intermediateFrame = new FXHorizontalFrame(group, LAYOUT_FILL_X, 0, 0, 0, 0, 0, 0, 0, 0);
    new FXLabel(intermediateFrame, _("Copy to a .part file, then rename it when complete:"), NULL,
                JUSTIFY_LEFT | LAYOUT_CENTER_Y);
    intermediatelist = new FXListBox(intermediateFrame, NULL, 0, FRAME_SUNKEN | FRAME_THICK | LAYOUT_CENTER_Y);
    intermediatelist->appendItem(_("Never"));
    intermediatelist->appendItem(_("Local Only"));
    intermediatelist->appendItem(_("Always"));
    intermediatelist->setNumVisible(3);
    intermediatelist->setCurrentItem(FXMIN(getApp()->reg().readUnsignedEntry("OPTIONS", "copy_intermediate",
                                                                              COPY_INTERMEDIATE_NEVER),
                                           (FXuint)COPY_INTERMEDIATE_ALWAYS));

    FXVerticalFrame* dialogs = addPage(FILE_OPERATIONS, _("Confirmations"));
    group = new FXGroupBox(dialogs, _("Confirmations"),
                           GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    ask = new FXCheckButton(group, _("Confirm copy/move/rename/symlink") + FXString(" "));
    dnd = new FXCheckButton(group, _("Confirm drag and drop") + FXString(" "));
    trashmv = new FXCheckButton(group, _("Confirm move to trash/restore from trash") + FXString(" "), this,
                                ID_CONFIRM_TRASH);
    del = new FXCheckButton(group, _("Confirm delete") + FXString(" "));
    del_emptydir = new FXCheckButton(group, _("Confirm delete non empty folders") + FXString(" "), this,
                                     ID_CONFIRM_DEL_EMPTYDIR);
    overwrite = new FXCheckButton(group, _("Confirm overwrite") + FXString(" "));
    exec = new FXCheckButton(group, _("Confirm execute text files") + FXString(" "), this, ID_EXEC_TEXT_FILES);
    properties = new FXCheckButton(group, _("Confirm change properties") + FXString(" "));

    FXVerticalFrame* warnings = addPage(FILE_OPERATIONS, _("Warnings"));
    group = new FXGroupBox(warnings, _("Warnings"), GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    folder_warning = new FXCheckButton(group, _("Warn when setting current folder in search window") + FXString(" "));

#if defined(linux)

    matrix = new FXMatrix(group, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP);
    mountwarn = new FXCheckButton(matrix, _("Warn when mount points are not responding") + FXString(" "));
    FXbool mount_warn = getApp()->reg().readUnsignedEntry("OPTIONS", "mount_warn", true);
    mountwarn->setCheck(mount_warn);
    new FXLabel(matrix, "", NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    new FXLabel(matrix, _("Delay before warning (seconds):"), NULL,
                JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    mounttimeout = new FXSpinner(matrix, 3, this, PreferencesBox::ID_MOUNT_TIMEOUT,
                                 JUSTIFY_RIGHT | LAYOUT_FILL_X | LAYOUT_FILL_ROW, 0, 0, 0, 0, 2, 2, 1, 1);
    mounttimeout->setRange(1, 300);

    FXuint value = getApp()->reg().readUnsignedEntry("OPTIONS", "mount_timeout", MOUNT_TIMEOUT);
    mounttimeout->setValue(value);

    show_mount = new FXCheckButton(group, _("Display mount / unmount success messages") + FXString(" "));
    FXbool mount_messages = getApp()->reg().readUnsignedEntry("OPTIONS", "mount_messages", true);
    show_mount->setCheck(mount_messages);

#endif

    preserve_date_warning = new FXCheckButton(group, _("Warn when date preservation failed") + FXString(" "));
    root_warning = new FXCheckButton(group, _("Warn if running as root") + FXString(" "));

    FXbool confirm_trash = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_trash", true);
    trashmv->setCheck(confirm_trash);
    FXbool confirm_del = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_delete", true);
    del->setCheck(confirm_del);
    FXbool confirm_properties = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_properties", true);
    properties->setCheck(confirm_properties);
    FXbool confirm_del_emptydir = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_delete_emptydir", true);
    del_emptydir->setCheck(confirm_del_emptydir);
    FXbool confirm_overwrite = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_overwrite", true);
    overwrite->setCheck(confirm_overwrite);
    FXbool confirm_exec = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_execute", true);
    exec->setCheck(confirm_exec);
    FXbool ask_before_copy = getApp()->reg().readUnsignedEntry("OPTIONS", "ask_before_copy", true);
    ask->setCheck(ask_before_copy);
    FXbool confirm_dnd = getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_drag_and_drop", true);
    dnd->setCheck(confirm_dnd);

    FXbool folder_warn = getApp()->reg().readUnsignedEntry("OPTIONS", "folderwarn", true);
    folder_warning->setCheck(folder_warn);

    FXbool preserve_date_warn = getApp()->reg().readUnsignedEntry("OPTIONS", "preserve_date_warn", true);
    preserve_date_warning->setCheck(preserve_date_warn);

    // Only shown when running as root, but selectable by any user so it can be preset
    root_warning->setCheck(getApp()->reg().readUnsignedEntry("OPTIONS", "root_warn", true));

    FXVerticalFrame* settings = addPage(PANELS, _("Tabs"));

    startdirmode = getApp()->reg().readUnsignedEntry("OPTIONS", "startdir_mode", START_HOMEDIR) + ID_START_HOMEDIR;
    oldstartdirmode = startdirmode;
    startdirtarget.connect(startdirmode);

    group = new FXGroupBox(settings, _("Tabs"),
                           GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);

    matrix = new FXMatrix(group, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP);

    new FXRadioButton(matrix, _("Open new tab in home folder") + FXString(" "), this, PreferencesBox::ID_NEWTAB_HOMEDIR);
    alwaysshowtabbar = new FXCheckButton(matrix, _("Always show tab bar") + FXString(" "), this, ID_SHOW_TABBAR);
    new FXRadioButton(matrix, _("Open new tab in current folder") + FXString(" "), this, PreferencesBox::ID_NEWTAB_CURRENTDIR);
    restoretabs = new FXCheckButton(matrix, _("Restore tabs on startup") + FXString(" "), this, ID_RESTORE_TABS);
    new FXRadioButton(matrix, _("Open new tab in root folder") + FXString(" "), this, PreferencesBox::ID_NEWTAB_ROOTDIR);

    FXVerticalFrame* scrolling = addPage(PANELS, _("Scrolling"));
    group = new FXGroupBox(scrolling, _("Scrolling"),
                           GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    matrix = new FXMatrix(group, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP);
    scroll = new FXCheckButton(matrix, _("Smooth scrolling in file lists and text windows") + FXString(" "));
    FXbool smoothscroll = getApp()->reg().readUnsignedEntry("SETTINGS", "smooth_scroll", true);
    scroll->setCheck(smoothscroll);
    new FXLabel(matrix, "", NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    new FXLabel(matrix, _("Mouse scrolling speed:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    FXSpinner* spinner = new FXSpinner(matrix, 3, this, PreferencesBox::ID_WHEELADJUST,
                            JUSTIFY_RIGHT | LAYOUT_FILL_X | LAYOUT_FILL_ROW, 0, 0, 0, 0, 2, 2, 1, 1);
    spinner->setRange(1, 100);
    new FXLabel(matrix, _("Scrollbar width:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    spinner = new FXSpinner(matrix, 3, this, PreferencesBox::ID_SCROLLBARSIZE,
                            JUSTIFY_RIGHT | LAYOUT_FILL_X | LAYOUT_FILL_ROW, 0, 0, 0, 0, 2, 2, 1, 1);
    spinner->setRange(1, 100);

    // Thumbnail sizes follow the zoom buttons (Ctrl+wheel)
    FXHorizontalFrame* hframe = NULL;

#if defined(linux) && defined(XFE_AUTOMOUNTER)
    FXVerticalFrame* automountPage = addPage(SYSTEM, _("Automount"));
    automountgroup = new FXGroupBox(automountPage, _("Automount"),
                                    GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    vframe = new FXVerticalFrame(automountgroup, LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    automountlabel = new FXLabel(vframe, _("(Only enable automounting if your system does not have this feature)"), NULL, JUSTIFY_LEFT);
    matrix = new FXMatrix(vframe, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP);
    automountbutton = new FXCheckButton(matrix, _("Enable automounting") + FXString(" "));
    FXbool automount = getApp()->reg().readUnsignedEntry("OPTIONS", "automount", false);
    automountbutton->setCheck(automount);
    FXbool automount_open = getApp()->reg().readUnsignedEntry("OPTIONS", "automount_open", false);
    autoopenbutton = new FXCheckButton(matrix, _("Open new Swordfish window when mounting") + FXString(" "), this, ID_AUTO_OPEN);
    autoopenbutton->setCheck(automount_open);

#endif
 
    FXVerticalFrame* rootPage = addPage(SYSTEM, _("Root mode"));
    rootgroup = new FXGroupBox(rootPage, _("Root Mode"),
                               GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    vframe = new FXVerticalFrame(rootgroup, LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    rootmode = new FXCheckButton(vframe, _("Allow root mode") + FXString(" "));
    FXRadioButton* pkexecbutton = new FXRadioButton(vframe,
                                                    _("Authentication using pkexec (requires the pkexec package)") +
                                                    FXString(" "), this, ID_PKEXEC_CMD);
    FXRadioButton* sudobutton = new FXRadioButton(vframe,
                                                  _("Authentication using sudo (uses user password)") + FXString(" "),
                                                  this, ID_SUDO_CMD);
    matrix = new FXMatrix(vframe, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP | LAYOUT_FILL_X);
    sudolabel = new FXLabel(matrix, _("sudo command:"), NULL, JUSTIFY_LEFT);
    sudocmd = new FXTextField(matrix, 40, NULL, 0, TEXTFIELD_NORMAL);
    FXRadioButton* subutton = new FXRadioButton(vframe,
                                                _("Authentication using su (uses root password)") + FXString(" "), this,
                                                ID_SU_CMD);
    matrix = new FXMatrix(vframe, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP | LAYOUT_FILL_X);
    sulabel = new FXLabel(matrix, _("su command:"), NULL, JUSTIFY_LEFT);
    sucmd = new FXTextField(matrix, 40, NULL, 0, TEXTFIELD_NORMAL);

    FXString sudo_cmd = getApp()->reg().readStringEntry("OPTIONS", "sudo_cmd", DEFAULT_SUDO_CMD);
    FXString su_cmd = getApp()->reg().readStringEntry("OPTIONS", "su_cmd", DEFAULT_SU_CMD);
    sudocmd->setText(sudo_cmd);
    sucmd->setText(su_cmd);

    FXbool root_mode = getApp()->reg().readUnsignedEntry("OPTIONS", "root_mode", true);
    rootmode->setCheck(root_mode);

    // User is root
    if (getuid() == 0)
    {
#if defined(linux) && defined(XFE_AUTOMOUNTER)
        automountgroup->disable();
        automountlabel->disable();
        automountbutton->disable();
        autoopenbutton->disable();
#endif
        rootgroup->disable();
        rootmode->disable();
        pkexecbutton->disable();
        sudobutton->disable();
        subutton->disable();
        sulabel->disable();
        sucmd->hide();
        sudolabel->disable();
        sudocmd->hide();
    }
    root_auth = getApp()->reg().readUnsignedEntry("OPTIONS", "root_auth", 0);

    FXVerticalFrame* logging = addPage(SYSTEM, _("Logging"));
    group = new FXGroupBox(logging, _("Logging"), GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    vframe = new FXVerticalFrame(group, LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X);
    hframe = new FXHorizontalFrame(vframe, LAYOUT_FILL_X | FRAME_NONE);
    new FXLabel(hframe, _("Log level:"), NULL, JUSTIFY_LEFT | LAYOUT_CENTER_Y);
    loglevellist = new FXListBox(hframe, NULL, 0, FRAME_SUNKEN | FRAME_THICK | LAYOUT_CENTER_Y);
    loglevellist->appendItem(_("Off"));
    loglevellist->appendItem(_("Errors only"));
    loglevellist->appendItem(_("Normal"));
    loglevellist->appendItem(_("Detailed (folder loading summaries)"));
    loglevellist->appendItem(_("Debug (every file, slower)"));
    loglevellist->setNumVisible(5);
    new FXLabel(vframe, _("Log files folder:") + FXString(" ") + appLogDirectory(), NULL, JUSTIFY_LEFT);

    group = new FXGroupBox(backupPage, _("Automatic backup"), GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    backuponstart = new FXCheckButton(group, _("Back up the settings when Swordfish starts") + FXString(" "));
    backuponstart->setCheck(getApp()->reg().readUnsignedEntry("OPTIONS", "backup_on_start", false));
    hframe = new FXHorizontalFrame(group, LAYOUT_FILL_X | FRAME_NONE);
    new FXLabel(hframe, _("Number of backups to keep:"), NULL, JUSTIFY_LEFT | LAYOUT_CENTER_Y);
    backupkeep = new FXSpinner(hframe, 3, NULL, 0, JUSTIFY_RIGHT | FRAME_SUNKEN | FRAME_THICK | LAYOUT_CENTER_Y);
    backupkeep->setRange(1, ProfileBackup::MAX_KEEP);
    backupkeep->setValue(ProfileBackup::keepCount(getApp()));

    group = new FXGroupBox(backupPage, _("Backups"), GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    new FXLabel(group, _("Copies settings, bookmarks, tab groups and theme choices.\n"
                         "Themes, icons, images and custom actions are not copied."), NULL, JUSTIFY_LEFT);
    new FXLabel(group, _("Backups folder:") + FXString(" ") + ProfileBackup::folder(), NULL, JUSTIFY_LEFT);
    // The button row must be packed before the list, which takes all remaining height.
    hframe = new FXHorizontalFrame(group, LAYOUT_SIDE_BOTTOM | LAYOUT_FILL_X | FRAME_NONE);
    new FXButton(hframe, _("&Back Up Now"), NULL, this, ID_BACKUP_NOW, FRAME_RAISED | FRAME_THICK | LAYOUT_CENTER_Y);
    new FXButton(hframe, _("Res&tore..."), NULL, this, ID_BACKUP_RESTORE,
                 FRAME_RAISED | FRAME_THICK | LAYOUT_CENTER_Y);
    backupstatus = new FXLabel(hframe, "", NULL, JUSTIFY_LEFT | LAYOUT_CENTER_Y | LAYOUT_FILL_X);
    FXVerticalFrame* backupframe = new FXVerticalFrame(group, FRAME_SUNKEN | FRAME_THICK | LAYOUT_FILL_X | LAYOUT_FILL_Y,
                                                       0, 0, 0, 0, 0, 0, 0, 0);
    backuplist = new FXList(backupframe, NULL, 0,
                            LIST_BROWSESELECT | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    backuplist->setNumVisible(6);
    fillBackupList();

    FXGroupBox* archiveGroup = new FXGroupBox(archivesPage, _("Archive folders"),
                                              GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    archivefolders = new FXCheckButton(archiveGroup, _("View archives as folders (read-only)") + FXString(" "));
    archivefolders->setCheck(ArchiveDirectory::enabled());
    FXGroupBox* formatGroup = new FXGroupBox(archivesPage, _("Formats shown as folders"),
                                             GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    FXMatrix* formatMatrix = new FXMatrix(formatGroup, 2, MATRIX_BY_COLUMNS | LAYOUT_FILL_X);
    const char* formatNames[] =
    {
        N_("ZIP (.zip)"), N_("7-Zip (.7z)"), N_("RAR (.rar)"),
        N_("Tar (.tar, .tar.gz, .tgz, .tar.xz, .tar.zst, ...)"), N_("Disc images (.iso)"),
        N_("Packages (.deb, .rpm)"), N_("Other (.cpio, .cab, .lzh, .lha, .xar, .ar)"),
        N_("Single compressed files (.gz, .bz2, .xz, .zst, .z)")
    };
    for (FXuint i = 0; i < ARRAYNUMBER(archiveformats); ++i)
    {
        archiveformats[i] = new FXCheckButton(formatMatrix, _(formatNames[i]) + FXString(" "), this,
                                              ID_ARCHIVE_FORMAT, CHECKBUTTON_NORMAL | LAYOUT_FILL_COLUMN);
        archiveformats[i]->setCheck((ArchiveDirectory::formats() & (1U << i)) != 0);
    }
    FXGroupBox* aboutGroup = new FXGroupBox(archivesPage, _("How archive folders work"),
                                            GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    new FXLabel(aboutGroup,
                _("Archives open like folders, but read-only: nothing is mounted, unpacked or changed.\n\n"
                  "Sorting: archive folders are listed with the folders. Size shows the archive file size\n"
                  "until it has been opened, then the unpacked size. Properties shows both.\n\n"
                  "Use: double click to open, then copy items out by drag and drop, Copy and Paste,\n"
                  "or Extract. Names that already exist ask to Replace, Rename, Skip or Merge.\n"
                  "Password-protected and split archives ask for the password or missing parts.\n\n"
                  "Limits: none on size or item count. Free space for the unpacked size plus 10% is\n"
                  "checked first and again while copying, always keeping 512 MiB free.\n\n"
                  "Unticked and unsupported formats show as ordinary files and open with their\n"
                  "associated program."), NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);

    FXbool use_trash_can = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_can", true);
    trashcan->setCheck(use_trash_can);

    if (trashcan->getCheck())
    {
        FXbool use_trash_bypass = getApp()->reg().readUnsignedEntry("OPTIONS", "use_trash_bypass", false);
        trashbypass->setCheck(use_trash_bypass);
    }
    else
    {
        trashbypass->disable();
    }

    FXbool auto_save_layout = getApp()->reg().readUnsignedEntry("OPTIONS", "auto_save_layout", true);
    autosave->setCheck(auto_save_layout);

    FXbool save_win_pos = getApp()->reg().readUnsignedEntry("SETTINGS", "save_win_pos", false);
    savewinpos->setCheck(save_win_pos);

    // Single click navigation
    FXuint single_click = getApp()->reg().readUnsignedEntry("SETTINGS", "single_click", SINGLE_CLICK_NONE);
    if (single_click == SINGLE_CLICK_DIR)
    {
        diropen->setCheck(true);
        fileopen->setCheck(false);
    }
    else if (single_click == SINGLE_CLICK_DIR_FILE)
    {
        diropen->setCheck(true);
        fileopen->setCheck(true);
    }
    else
    {
        diropen->setCheck(false);
        fileopen->setCheck(false);
    }

    // File tooltips
    FXbool file_tooltips = getApp()->reg().readUnsignedEntry("SETTINGS", "file_tooltips", true);
    filetooltips->setCheck(file_tooltips);

    // Relative resizing
    FXbool relative_resize = getApp()->reg().readUnsignedEntry("SETTINGS", "relative_resize", true);
    relativeresize->setCheck(relative_resize);

    // Always show tab bar
    FXbool always_show_tabbar = getApp()->reg().readUnsignedEntry("OPTIONS", "always_show_tabbar", true);
    alwaysshowtabbar->setCheck(always_show_tabbar);

    // Restore tabs
    FXbool restore_tabs = getApp()->reg().readUnsignedEntry("OPTIONS", "restore_tabs", false);
    restoretabs->setCheck(restore_tabs);

    // Address bar mode
    addressbarmode = getApp()->reg().readUnsignedEntry("SETTINGS", "show_pathlinker", false) ? 1 : 0;
    addressbarmodetarget.connect(addressbarmode);
    addressbuttonmode->setCheck(addressbarmode == 1);
    addresseditmode->setCheck(addressbarmode == 0);

#ifdef STARTUP_NOTIFICATION
    FXbool use_sn = getApp()->reg().readUnsignedEntry("OPTIONS", "use_startup_notification", true);
    usesn->setCheck(use_sn);
#endif

    // Executable scripts preference: 0 = Always run, 1 = Ask, 2 = Don't run
    script_action = getApp()->reg().readUnsignedEntry("OPTIONS", "script_action", 1);
    FXbool no_script = getApp()->reg().readUnsignedEntry("OPTIONS", "no_script", false);
    if (no_script)
    {
        script_action = 2;
    }
    else if (!getApp()->reg().readUnsignedEntry("OPTIONS", "confirm_execute", true))
    {
        script_action = 0;
    }
    old_script_action = script_action;
    script_action_target.connect(script_action);
    script_always->setCheck(script_action == 0);
    script_ask->setCheck(script_action == 1);
    script_never->setCheck(script_action == 2);

    FXVerticalFrame* columns = fileDisplay;
    new FXLabel(columns, _("Column visibility and order apply to every tab in the selected panel."),
                NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    columnPane = new FXListBox(columns, this, ID_COLUMN_PANE, FRAME_SUNKEN | FRAME_THICK | LAYOUT_FILL_X);
    columnPane->appendItem(_("Left / Top Panel"));
    columnPane->appendItem(_("Right / Bottom Panel"));
    columnPane->setNumVisible(2);
    group = new FXGroupBox(columns, _("Displayed Columns"),
                           GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    FXVerticalFrame* frame = new FXVerticalFrame(group, LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X);
    new FXLabel(frame, _("(Name column is always displayed)"), NULL, JUSTIFY_LEFT);
    matrix = new FXMatrix(frame, 4, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP | LAYOUT_FILL_X | LAYOUT_FILL_Y);

    FXCheckButton* namecol = new FXCheckButton(matrix, _("Name") + FXString("       ")); // Always at first position
    sizecol = new FXCheckButton(matrix, _("Size") + FXString("       "), this, ID_VIEW_COL);
    typecol = new FXCheckButton(matrix, _("Type") + FXString("       "), this, ID_VIEW_COL);
    extcol = new FXCheckButton(matrix, _("Extension") + FXString("       "), this, ID_VIEW_COL);
    datecol = new FXCheckButton(matrix, _("Modified Date") + FXString("       "), this, ID_VIEW_COL);
    usercol = new FXCheckButton(matrix, _("User") + FXString("       "), this, ID_VIEW_COL);
    groupcol = new FXCheckButton(matrix, _("Group") + FXString("       "), this, ID_VIEW_COL);
    permscol = new FXCheckButton(matrix, _("Permissions") + FXString("       "), this, ID_VIEW_COL);
    linkcol = new FXCheckButton(matrix, _("Link") + FXString("       "), this, ID_VIEW_COL);

    // Read file list columns order and show status
    idCol[0] = FileList::ID_COL_NAME; // Name is always at position 0
    namecol->setCheck(true);
    namecol->disable();

    FXuint i = FileList::ID_COL_NAME;
    colShown[i] = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_name", 1);
    namecol->setCheck(colShown[i++]);
    colShown[i] = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_size", 1);
    sizecol->setCheck(colShown[i++]);
    colShown[i] = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_type", 1);
    typecol->setCheck(colShown[i++]);
    colShown[i] = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_ext", 1);
    extcol->setCheck(colShown[i++]);
    colShown[i] = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_date", 1);
    datecol->setCheck(colShown[i++]);
    colShown[i] = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_user", 1);
    usercol->setCheck(colShown[i++]);
    colShown[i] = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_group", 1);
    groupcol->setCheck(colShown[i++]);
    colShown[i] = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_perms", 1);
    permscol->setCheck(colShown[i++]);
    colShown[i] = getApp()->reg().readUnsignedEntry("SETTINGS", "view_col_link", 1);
    linkcol->setCheck(colShown[i++]);

    FXuint id = 0;
    i = 0;

    id = getApp()->reg().readUnsignedEntry("SETTINGS", "id_col_0", FileList::ID_COL_NAME);
    if (id > 0 && colShown[id])
    {
        idCol[i++] = id;
    }
    id = getApp()->reg().readUnsignedEntry("SETTINGS", "id_col_1", FileList::ID_COL_SIZE);
    if (id > 0 && colShown[id])
    {
        idCol[i++] = id;
    }
    id = getApp()->reg().readUnsignedEntry("SETTINGS", "id_col_2", FileList::ID_COL_TYPE);
    if (id > 0 && colShown[id])
    {
        idCol[i++] = id;
    }
    id = getApp()->reg().readUnsignedEntry("SETTINGS", "id_col_3", FileList::ID_COL_EXT);
    if (id > 0 && colShown[id])
    {
        idCol[i++] = id;
    }
    id = getApp()->reg().readUnsignedEntry("SETTINGS", "id_col_4", FileList::ID_COL_DATE);
    if (id > 0 && colShown[id])
    {
        idCol[i++] = id;
    }
    id = getApp()->reg().readUnsignedEntry("SETTINGS", "id_col_5", FileList::ID_COL_USER);
    if (id > 0 && colShown[id])
    {
        idCol[i++] = id;
    }
    id = getApp()->reg().readUnsignedEntry("SETTINGS", "id_col_6", FileList::ID_COL_GROUP);
    if (id > 0 && colShown[id])
    {
        idCol[i++] = id;
    }
    id = getApp()->reg().readUnsignedEntry("SETTINGS", "id_col_7", FileList::ID_COL_PERMS);
    if (id > 0 && colShown[id])
    {
        idCol[i++] = id;
    }
    id = getApp()->reg().readUnsignedEntry("SETTINGS", "id_col_8", FileList::ID_COL_LINK);
    if (id > 0 && colShown[id])
    {
        idCol[i++] = id;
    }
    nbCols = i;

    FXVerticalFrame* columnOrder = addPage(FILE_LIST, _("Column order"));
    group = new FXGroupBox(columnOrder, _("Column Order"),
                           GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    frame = new FXVerticalFrame(group, LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X);
    new FXLabel(frame, _("(Name column is always first)"), NULL, JUSTIFY_LEFT);
    hframe = new FXHorizontalFrame(frame, LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    listcol = new FXList(hframe, this, ID_LISTCOL,
                         LAYOUT_FILL_X | LAYOUT_FILL_Y | SCROLLERS_DONT_TRACK | FRAME_NONE | LIST_BROWSESELECT);
    listcol->setNumVisible(NMAX_COLS);
    for (FXuint i = 0; i < nbCols; i++)
    {
        listcol->appendItem(getHeaderName(idCol[i]));
    }
    listcol->disableItem(0);
    if (nbCols > 1)
    {
        listcol->selectItem(1);
    }

    frame = new FXVerticalFrame(hframe, LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_Y);
    listcol_up = new FXButton(frame, _("\tMove up"), miniupicon, this, ID_LISTCOL_UP,
                              FRAME_GROOVE | LAYOUT_LEFT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 10, 10);
    listcol_down = new FXButton(frame, _("\tMove down"), minidownicon, this, ID_LISTCOL_DOWN,
                                FRAME_GROOVE | LAYOUT_LEFT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 10, 10);

    FXVerticalFrame* widthsPage = addPage(FILE_LIST, _("Column widths"));
    widthPane = new FXListBox(widthsPage, this, ID_COLUMN_PANE, FRAME_SUNKEN | FRAME_THICK | LAYOUT_FILL_X);
    widthPane->appendItem(_("Left / Top Panel"));
    widthPane->appendItem(_("Right / Bottom Panel"));
    widthPane->appendItem(_("Trash"));
    widthPane->setNumVisible(3);
    autoColumnWidths = new FXCheckButton(widthsPage, _("Automatically fit columns to the widest item"),
                                         this, ID_COLUMN_WIDTH, JUSTIFY_LEFT | ICON_BEFORE_TEXT | LAYOUT_FILL_X);
    columnWidthsNote = new FXLabel(widthsPage,
                                   _("Clear automatic fitting to edit widths.\nChanges affect only new tabs in this panel."),
                                   NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    group = new FXGroupBox(widthsPage, _("Default column widths"),
                           GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    matrix = new FXMatrix(group, 2, MATRIX_BY_COLUMNS | LAYOUT_FILL_X);
    new FXLabel(matrix, _("Column"), NULL, JUSTIFY_LEFT);
    new FXLabel(matrix, _("Width (pixels)"), NULL, JUSTIFY_LEFT);
    for (FXuint column = 0; column < NMAX_COLS + 2; ++column)
    {
        FXuint id = FileList::ID_COL_NAME + column;
        FXString name = id == FileList::ID_COL_ORIGPATH ? _("Original Location") :
                        id == FileList::ID_COL_DELDATE ? _("Trashed On") : getHeaderName(id);
        columnWidthLabels[column] = new FXLabel(matrix, name, NULL, JUSTIFY_LEFT | LAYOUT_CENTER_Y);
        columnWidths[column] = new FXSpinner(matrix, 6, this, ID_COLUMN_WIDTH, FRAME_SUNKEN | FRAME_THICK);
        columnWidths[column]->setRange(32, 10000);
    }

    FXVerticalFrame* folderSizes = addPage(FILE_LIST, _("Folder sizes and previews"));
    group = new FXGroupBox(folderSizes, _("Folder Sizes"), GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    hframe = new FXHorizontalFrame(group, LAYOUT_FILL_X | FRAME_NONE);
    new FXLabel(hframe, _("Size column shows for folders:"), NULL, JUSTIFY_LEFT | LAYOUT_CENTER_Y);
    foldersizelist = new FXListBox(hframe, NULL, 0, FRAME_SUNKEN | FRAME_THICK | LAYOUT_CENTER_Y);
    foldersizelist->appendItem(_("None"));
    foldersizelist->appendItem(_("Item count"));
    foldersizelist->appendItem(_("Size on disk"));
    foldersizelist->appendItem(_("Size on disk and item count"));
    foldersizelist->setNumVisible(4);

    group = new FXGroupBox(folderSizes, _("Previews"), GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    iconthumbnails = new FXCheckButton(group, _("Show image previews in Icons view\tImages, RAW photos, "
                                                "videos and PDFs show a preview instead of the file type icon"),
                                       NULL, 0, JUSTIFY_LEFT | LAYOUT_LEFT | ICON_BEFORE_TEXT);

    FXVerticalFrame* programs = addPage(PROGRAMS, _("Default programs"));
    FXVerticalFrame* applicationHandling = addPage(PROGRAMS, _("Application handling"));
    group = new FXGroupBox(applicationHandling, _("Application Handling"),
                           GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    vframe = new FXVerticalFrame(group, FRAME_NONE | LAYOUT_FILL_X);
    new FXLabel(vframe, _("Files use the system's XDG application by default. Local overrides affect only "
                          "the selected file type."), NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    restoreprogramdefaults = new FXButton(vframe, _("Restore System Defaults..."), NULL, this,
                                           ID_RESTORE_PROGRAM_DEFAULTS,
                                           FRAME_GROOVE | LAYOUT_LEFT);

    group = new FXGroupBox(programs, _("Swordfish default programs"),
                           GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    matrix = new FXMatrix(group, 3, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP | LAYOUT_FILL_X | LAYOUT_FILL_Y);

    new FXLabel(matrix, _("Text viewer:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    txtviewer = new ProgramChoice(matrix);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_TXTVIEW,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldtxtviewer = getApp()->reg().readStringEntry("PROGS", "txtviewer", DEFAULT_TXTVIEWER);
    txtviewer->setText(oldtxtviewer);

    new FXLabel(matrix, _("Text editor:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    txteditor = new ProgramChoice(matrix);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_TXTEDIT,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldtxteditor = getApp()->reg().readStringEntry("PROGS", "txteditor", DEFAULT_TXTEDITOR);
    txteditor->setText(oldtxteditor);
    txteditor->setTipText(_("swordfish-open uses the system default application. A custom command overrides it only in Swordfish."));

    new FXLabel(matrix, _("File / folder comparator:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    filecomparator = new ProgramChoice(matrix);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_FILECOMP,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldfilecomparator = getApp()->reg().readStringEntry("PROGS", "filecomparator", DEFAULT_FILECOMPARATOR);
    filecomparator->setText(oldfilecomparator);

    new FXLabel(matrix, _("Image editor (ask if empty):"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    imgeditor = new ProgramChoice(matrix);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_IMGEDIT,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldimgeditor = getApp()->reg().readStringEntry("PROGS", "imgeditor", DEFAULT_IMGEDITOR);
    imgeditor->setText(oldimgeditor);

    new FXLabel(matrix, _("Image viewer:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    imgviewer = new ProgramChoice(matrix);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_IMGVIEW,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldimgviewer = getApp()->reg().readStringEntry("PROGS", "imgviewer", DEFAULT_IMGVIEWER);
    imgviewer->setText(oldimgviewer);

    new FXLabel(matrix, _("Archiver:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    archiver = new ProgramChoice(matrix);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_ARCHIVER,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldarchiver = getApp()->reg().readStringEntry("PROGS", "archiver", DEFAULT_ARCHIVER);
    archiver->setText(oldarchiver);

    new FXLabel(matrix, _("Pdf viewer:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    pdfviewer = new ProgramChoice(matrix);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_PDFVIEW,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldpdfviewer = getApp()->reg().readStringEntry("PROGS", "pdfviewer", DEFAULT_PDFVIEWER);
    pdfviewer->setText(oldpdfviewer);

    new FXLabel(matrix, _("PDF editor (ask if empty):"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    pdfeditor = new ProgramChoice(matrix);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_PDFEDIT,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldpdfeditor = getApp()->reg().readStringEntry("PROGS", "pdfeditor", "");
    pdfeditor->setText(oldpdfeditor);
    pdfeditor->setTipText(_("Leave empty to choose an installed application when editing. No editor will be guessed."));
    imgeditor->setTipText(_("Leave empty to choose an installed application when editing. No editor will be guessed."));

    new FXLabel(matrix, _("Audio player:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    audioplayer = new ProgramChoice(matrix);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_AUDIOPLAY,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldaudioplayer = getApp()->reg().readStringEntry("PROGS", "audioplayer", DEFAULT_AUDIOPLAYER);
    audioplayer->setText(oldaudioplayer);

    new FXLabel(matrix, _("Video player:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    videoplayer = new ProgramChoice(matrix);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_VIDEOPLAY,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldvideoplayer = getApp()->reg().readStringEntry("PROGS", "videoplayer", DEFAULT_VIDEOPLAYER);
    videoplayer->setText(oldvideoplayer);

    new FXLabel(matrix, _("Terminal:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    xterm = new ProgramChoice(matrix);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_XTERM,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldxterm = getApp()->reg().readStringEntry("PROGS", "xterm", "");
    xterm->setText(oldxterm);
    xterm->setTipText(_("Leave empty to use your desktop's default terminal. Changes apply only to Swordfish."));
    systemdefaults = xf_defaultApplications(systemdefaultserror);
    populateProgramChoices();

    FXVerticalFrame* volumeManagement = addPage(PROGRAMS, _("Volume management"));
    group = new FXGroupBox(volumeManagement, _("Volume Management"),
                           GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    matrix = new FXMatrix(group, 3, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP | LAYOUT_FILL_X | LAYOUT_FILL_Y);

    new FXLabel(matrix, _("Mount:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    mountcmd = new FXTextField(matrix, 30, NULL, 0,
                               TEXTFIELD_NORMAL | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW | LAYOUT_FILL_X);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_MOUNTCMD,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldmountcmd = getApp()->reg().readStringEntry("PROGS", "mount", DEFAULT_MOUNTCMD);
    mountcmd->setText(oldmountcmd);

    new FXLabel(matrix, _("Unmount:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    umountcmd = new FXTextField(matrix, 30, NULL, 0,
                                TEXTFIELD_NORMAL | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW | LAYOUT_FILL_X);
    new FXButton(matrix, _("\tSelect file..."), minifiledialogicon, this, ID_BROWSE_UMOUNTCMD,
                 FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);
    oldumountcmd = getApp()->reg().readStringEntry("PROGS", "unmount", DEFAULT_UMOUNTCMD);
    umountcmd->setText(oldumountcmd);
    FXVerticalFrame* visual = addPage(APPEARANCE, _("Theme"));
    FXGroupBox* themes = new FXGroupBox(visual, _("Color Theme"),
                                        GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);

    vframe = new FXVerticalFrame(themes, FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y, 0, 0, 0, 0, 0, 0, 0, 0);
    new FXLabel(vframe, _("Select a theme, or open the separate Theme Editor to change its appearance."),
                NULL, JUSTIFY_LEFT | LAYOUT_FILL_X, 0, 0, 0, 0, 0, 0, 10, 10);
    new FXLabel(vframe, _("Custom theme folders are stored in:") + FXString("\n") + colorThemeLibraryPath(),
                NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);

    FXPacker* pack = new FXPacker(vframe, FRAME_NONE | LAYOUT_FILL_Y | LAYOUT_FILL_X, 0, 0, 0, 0, 0, 0, 0, 0);
    themesList = new FXList(pack, this, ID_THEME, LIST_BROWSESELECT | FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    themesList->setNumVisible(7);
    for (FXuint i = 0; i < Themes.size(); i++)
    {
        themesList->appendItem(Themes[i].name);
    }
    themesList->setCurrentItem(0);

    FXHorizontalFrame* editorbuttons = new FXHorizontalFrame(vframe, FRAME_NONE | LAYOUT_FILL_X,
                                                              0, 0, 0, 0, 0, 0, 5, 0);
    new FXButton(editorbuttons, _("&Edit..."), NULL, this, ID_THEME_EDIT, BUTTON_NORMAL);
    new FXButton(editorbuttons, _("&New theme..."), NULL, this, ID_THEME_NEW, BUTTON_NORMAL);
    new FXButton(editorbuttons, _("&Duplicate and edit..."), NULL, this, ID_THEME_DUPLICATE, BUTTON_NORMAL);
    FXHorizontalFrame* themebuttons = new FXHorizontalFrame(vframe, FRAME_NONE | LAYOUT_FILL_X, 0, 0, 0, 0, 0, 0, 5, 0);
    new FXButton(themebuttons, _("&Import theme..."), NULL, this, ID_THEME_IMPORT,
                 FRAME_RAISED | FRAME_THICK | LAYOUT_LEFT, 0, 0, 0, 0, 10, 10, 3, 3);
    new FXButton(themebuttons, _("&Export theme..."), NULL, this, ID_THEME_EXPORT,
                 FRAME_RAISED | FRAME_THICK | LAYOUT_LEFT, 0, 0, 0, 0, 10, 10, 3, 3);
    new FXButton(themebuttons, _("Rename..."), NULL, this, ID_THEME_RENAME, BUTTON_NORMAL);
    new FXButton(themebuttons, _("Remove"), NULL, this, ID_THEME_REMOVE, BUTTON_NORMAL);

    // Icon size and labels of the custom actions toolbar; the built-in toolbars keep the theme look
    FXVerticalFrame* toolbarPage = addPage(APPEARANCE, _("Icon and Thumbnails Sizes"));
    const char* toolbariconlabels[] = { _("16 px"), _("24 px"), _("32 px") };
    FXGroupBox* maintoolbaricons = new FXGroupBox(toolbarPage, _("Main Toolbars"),
                                                  GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    FXMatrix* maintoolbarmatrix = new FXMatrix(maintoolbaricons, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP);
    new FXLabel(maintoolbarmatrix, _("Icon size:") + FXString(" "), NULL,
                JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    FXHorizontalFrame* maintoolbariconrow = new FXHorizontalFrame(maintoolbarmatrix, FRAME_NONE | LAYOUT_FILL_ROW,
                                                                   0, 0, 0, 0, 0, 0, 0, 0);
    maintoolbariconsize = xf_toolbariconsize(getApp(), "maintoolbariconsize");
    maintoolbariconsizetarget.connect(maintoolbariconsize);
    for (FXint i = 0; i < 3; ++i)
    {
        maintoolbariconsizebuttons[i] = new FXRadioButton(maintoolbariconrow, toolbariconlabels[i],
                                                          &maintoolbariconsizetarget,
                                                          FXDataTarget::ID_OPTION + 16 + i * 8);
        maintoolbariconsizebuttons[i]->setCheck(maintoolbariconsize == 16 + i * 8);
    }
    new FXLabel(maintoolbarmatrix, _("Applies to General, Tools and Panel toolbars.") , NULL,
                JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);

    FXGroupBox* filepanelicons = new FXGroupBox(toolbarPage, _("File Panels"),
                                                GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    FXMatrix* filepanelmatrix = new FXMatrix(filepanelicons, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP);
    new FXLabel(filepanelmatrix, _("Base icon size:") + FXString(" "), NULL,
                JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    FXHorizontalFrame* filepaneliconrow = new FXHorizontalFrame(filepanelmatrix, FRAME_NONE | LAYOUT_FILL_ROW,
                                                                 0, 0, 0, 0, 0, 0, 0, 0);
    filepaneliconsize = xf_toolbariconsize(getApp(), "filepaneliconsize");
    filepaneliconsizetarget.connect(filepaneliconsize);
    for (FXint i = 0; i < 3; ++i)
    {
        filepaneliconsizebuttons[i] = new FXRadioButton(filepaneliconrow, toolbariconlabels[i],
                                                        &filepaneliconsizetarget,
                                                        FXDataTarget::ID_OPTION + 16 + i * 8);
        filepaneliconsizebuttons[i]->setCheck(filepaneliconsize == 16 + i * 8);
    }
    new FXLabel(filepanelmatrix, _("Both panes; zoom remains relative to this size.") , NULL,
                JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);

    FXGroupBox* thumbnails = new FXGroupBox(toolbarPage, _("Thumbnails"),
                                            GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    FXMatrix* thumbnailmatrix = new FXMatrix(thumbnails, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP);
    new FXLabel(thumbnailmatrix, _("Thumbnail size:") + FXString(" "), NULL,
                JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    FXHorizontalFrame* thumbnailrow = new FXHorizontalFrame(thumbnailmatrix, FRAME_NONE | LAYOUT_FILL_ROW,
                                                            0, 0, 0, 0, 0, 0, 0, 0);
    thumbnailsize = static_cast<XFileExplorer*>(mainWindow)->getCurrentPanel()->getList()->thumbnailSize();
    thumbnailsizetarget.connect(thumbnailsize);
    for (FXint i = 0; i < FileList::offeredThumbnailCount(); ++i)
    {
        const FXString label = FXStringVal(FileList::offeredThumbnailSize(i)) + _(" px");
        thumbnailsizebuttons[i] = new FXRadioButton(thumbnailrow, label, &thumbnailsizetarget,
                                                    FXDataTarget::ID_OPTION + FileList::offeredThumbnailSize(i));
        thumbnailsizebuttons[i]->setCheck(thumbnailsize == FileList::offeredThumbnailSize(i));
    }
    new FXLabel(thumbnailmatrix, _("Thumbnails view only; zoom remains relative to this size."), NULL,
                JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);

    FXGroupBox* treeicons = new FXGroupBox(toolbarPage, _("Tree and Places"),
                                           GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    FXMatrix* treematrix = new FXMatrix(treeicons, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP);
    new FXLabel(treematrix, _("Icon size:") + FXString(" "), NULL,
                JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    FXHorizontalFrame* treeiconrow = new FXHorizontalFrame(treematrix, FRAME_NONE | LAYOUT_FILL_ROW,
                                                            0, 0, 0, 0, 0, 0, 0, 0);
    treepaniconsize = xf_toolbariconsize(getApp(), "treepaniconsize");
    treepaniconsizetarget.connect(treepaniconsize);
    for (FXint i = 0; i < 3; ++i)
    {
        treepaniconsizebuttons[i] = new FXRadioButton(treeiconrow, toolbariconlabels[i],
                                                     &treepaniconsizetarget,
                                                     FXDataTarget::ID_OPTION + 16 + i * 8);
        treepaniconsizebuttons[i]->setCheck(treepaniconsize == 16 + i * 8);
    }

    FXGroupBox* toolbaricons = new FXGroupBox(toolbarPage, _("Custom Tool Bar"),
                                              GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    FXMatrix* toolbarmatrix = new FXMatrix(toolbaricons, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP);
    new FXLabel(toolbarmatrix, _("Icon size:") + FXString(" "), NULL,
                JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    FXHorizontalFrame* toolbariconrow = new FXHorizontalFrame(toolbarmatrix, FRAME_NONE | LAYOUT_FILL_ROW,
                                                               0, 0, 0, 0, 0, 0, 0, 0);
    customtoolbariconsize = xf_toolbariconsize(getApp(), "customtoolbariconsize");
    customtoolbariconsizetarget.connect(customtoolbariconsize);
    for (FXint i = 0; i < 3; ++i)
    {
        customtoolbariconsizebuttons[i] = new FXRadioButton(toolbariconrow, toolbariconlabels[i],
                                                            &customtoolbariconsizetarget,
                                                            FXDataTarget::ID_OPTION + 16 + i * 8);
        customtoolbariconsizebuttons[i]->setCheck(customtoolbariconsize == 16 + i * 8);
        customtoolbariconsizebuttons[i]->setTipText(
            _("Custom actions toolbar only. Sizes are scaled with DPI and apply when Preferences is accepted."));
    }
    new FXLabel(toolbarmatrix, _("Show:") + FXString(" "), NULL,
                JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    FXHorizontalFrame* toolbarstylerow = new FXHorizontalFrame(toolbarmatrix, FRAME_NONE | LAYOUT_FILL_ROW,
                                                                0, 0, 0, 0, 0, 0, 0, 0);
    customtoolbarstyle = getApp()->reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 0);
    customtoolbarstyletarget.connect(customtoolbarstyle);
    const char* toolbarstylelabels[] = { _("Icons and titles"), _("Icons"), _("Titles") };
    for (FXuint i = 0; i < 3; ++i)
    {
        customtoolbarstylebuttons[i] = new FXRadioButton(toolbarstylerow, toolbarstylelabels[i],
                                                         &customtoolbarstyletarget, FXDataTarget::ID_OPTION + i);
        customtoolbarstylebuttons[i]->setCheck(customtoolbarstyle == i);
        customtoolbarstylebuttons[i]->setTipText(
            _("Custom actions toolbar only. Also available by right-clicking the custom toolbar."));
    }

    // Monitor resolution
    FXVerticalFrame* iconPage = addPage(APPEARANCE, _("Icon theme"));
    FXVerticalFrame* fonts = addPage(APPEARANCE, _("Fonts"));
    FXVerticalFrame* dpiPage = addPage(APPEARANCE, _("Screen DPI"));
    FXGroupBox* ui = new FXGroupBox(dpiPage, _("Screen Resolution"), GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    matrix = new FXMatrix(ui, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP);
    new FXLabel(matrix, _("DPI:") + FXString(" "), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    spindpi = new FXSpinner(matrix, 4, this, ID_UIDPI, JUSTIFY_RIGHT | LAYOUT_FILL_X | LAYOUT_FILL_ROW, 0, 0, 0, 0, 2,
                            2, 1, 1);
    spindpi->setRange(SCALEMIN, SCALEMAX);
    uidpi = getApp()->reg().readUnsignedEntry("SETTINGS", "screenres", 100);
    spindpi->setValue(uidpi);

    // Find iconpath from the Xfe registry settings or set it to default
    iconPage->setLayoutHints(iconPage->getLayoutHints() | LAYOUT_FILL_Y);
    FXGroupBox* group2 = new FXGroupBox(iconPage, _("Icon Theme"),
                                        GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    FXHorizontalFrame* iconfilters = new FXHorizontalFrame(group2, LAYOUT_FILL_X, 0, 0, 0, 0, 0, 0, 0, 0);
    iconthemecategory = new FXListBox(iconfilters, this, ID_ICON_THEME_FILTER, FRAME_SUNKEN | FRAME_THICK);
    iconthemecategory->appendItem(_("All"));
    iconthemecategory->appendItem(_("Built in"));
    iconthemecategory->appendItem(_("System"));
    iconthemecategory->appendItem(_("User"));
    iconthemecategory->setNumVisible(4);
    iconthemecategory->setCurrentItem(0);
    new FXLabel(iconfilters, _("Search:"), NULL, JUSTIFY_LEFT);
    iconthemesearch = new FXTextField(iconfilters, 12, this, ID_ICON_THEME_FILTER, TEXTFIELD_NORMAL | LAYOUT_FILL_X);
    iconthemesearch->setTipText(_("Search icon themes"));
    iconthemestatus = new FXLabel(group2, _("No icon themes match the filter."), NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    iconthemestatus->hide();
    iconthemelist = new FXList(group2, this, ID_ICON_THEME,
                               LIST_SINGLESELECT | FRAME_SUNKEN | FRAME_THICK | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    iconthemelist->setNumVisible(6);

    // The selected path is kept in a hidden field used by the apply/cancel logic
    iconpath = new FXTextField(group2, 1, NULL, 0, TEXTFIELD_NORMAL);
    iconpath->hide();
    oldiconpath = getIconThemePath(getApp()->reg(), defaultIconThemePath());
    iconpath->setText(oldiconpath);
    fillIconThemeList();

    // Language of the user interface, applied after restart
    FXVerticalFrame* languagePage = addPage(LANGUAGE, _("Language"));
    FXGroupBox* langgroup = new FXGroupBox(languagePage, _("Language"),
                                           GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    languagelist = new FXListBox(langgroup, NULL, 0, FRAME_SUNKEN | FRAME_THICK | LAYOUT_FILL_X);
    fillLanguageList();

    FXGroupBox* fgroup = new FXGroupBox(fonts, _("Fonts"),
                                        GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);

    FXMatrix* fmatrix = new FXMatrix(fgroup, 3, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    new FXLabel(fmatrix, _("Normal font:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    normalfont = new FXTextField(fmatrix, 30, NULL, 0,
                                 TEXTFIELD_NORMAL | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW | LAYOUT_FILL_X);
    new FXButton(fmatrix, _(" Select..."), NULL, this, ID_NORMALFONT, FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y); //,0,0,0,0,20,20);
    oldnormalfont = getApp()->reg().readStringEntry("SETTINGS", "font", DEFAULT_NORMAL_FONT);
    normalfont->setText(oldnormalfont);

    new FXLabel(fmatrix, _("Text font:"), NULL, JUSTIFY_LEFT | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);
    textfont = new FXTextField(fmatrix, 30, NULL, 0,
                               TEXTFIELD_NORMAL | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW | LAYOUT_FILL_X);
    new FXButton(fmatrix, _(" Select..."), NULL, this, ID_TEXTFONT, FRAME_GROOVE | LAYOUT_RIGHT | LAYOUT_CENTER_Y); //0,0,0,0,20,20);
    oldtextfont = getApp()->reg().readStringEntry("SETTINGS", "textfont", DEFAULT_TEXT_FONT);
    textfont->setText(oldtextfont);

    FXVerticalFrame* keybindings = addPage(KEY_BINDINGS, _("Key bindings"));
    FXGroupBox* kbgroup = new FXGroupBox(keybindings, _("Key Bindings"),
                                         GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X | LAYOUT_FILL_Y);

    FXPacker* kbpack = new FXPacker(kbgroup, LAYOUT_FILL_X);
    new FXButton(kbpack, _("&Modify key bindings..."), minikeybindingsicon, this, ID_CHANGE_KEYBINDINGS,
                 FRAME_GROOVE | ICON_BEFORE_TEXT | LAYOUT_SIDE_TOP | LAYOUT_FILL_X);    //,0,0,0,0,20,20);
    new FXButton(kbpack, _("&Restore default key bindings..."), minireloadicon, this, ID_RESTORE_KEYBINDINGS,
                 FRAME_GROOVE | ICON_BEFORE_TEXT | LAYOUT_SIDE_TOP | LAYOUT_FILL_X);    //,0,0,0,0,20,20);

    // System integration
    preferencesTabs = categories[SYSTEM].tabs;
    integrationTabIndex = preferencesTabs->numChildren() / 2;
    FXVerticalFrame* integration = addPage(SYSTEM, _("System integration"));
    FXGroupBox* integrationGroup = new FXGroupBox(integration, _("Optional System Integration"),
                                                   GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    integrationDesktop = new FXCheckButton(integrationGroup, _("Create a desktop shortcut") + FXString(" "));
    integrationMenu = new FXCheckButton(integrationGroup,
                                        _("Add Swordfish to the applications menu") + FXString(" "));
    integrationCommand = new FXCheckButton(integrationGroup,
                                           _("Create a swordfish command symlink") + FXString(" "));
    new FXLabel(integrationGroup, _("Command destination (existing host PATH; PATH is never changed):"),
                NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    integrationDestination = new ComboBox(integrationGroup, 65, false, false, NULL, 0,
                                          COMBOBOX_STATIC | LAYOUT_FILL_X);
    integrationDestination->setNumVisible(8);
    new FXLabel(integrationGroup,
                _("Desktop/menu shortcuts affect only your account. Shared command locations affect other users;\n"
                  "protected locations require system administrator authorization. Unrelated files are never replaced."),
                NULL, JUSTIFY_LEFT | LAYOUT_FILL_X | LAYOUT_TOP);
    new FXLabel(integrationGroup,
                _("If your desktop marks the shortcut untrusted, right-click it and choose “Allow Launching”."),
                NULL, JUSTIFY_LEFT | LAYOUT_FILL_X | LAYOUT_TOP);
    new FXLabel(integrationGroup,
                _("Portable launchers use the current AppRun path. Moving the portable folder will break them."),
                NULL, JUSTIFY_LEFT | LAYOUT_FILL_X | LAYOUT_TOP);
    integrationStatus = new FXLabel(integrationGroup, "", NULL, JUSTIFY_LEFT | LAYOUT_FILL_X | LAYOUT_TOP);
    FXVerticalFrame* custom = addPage(CUSTOM_ACTIONS, _("Custom Actions"));
    FXGroupBox* customGroup = new FXGroupBox(custom, _("Custom Actions"),
                                            GROUPBOX_TITLE_LEFT | FRAME_GROOVE | LAYOUT_FILL_X);
    new FXLabel(customGroup, _("Configure commands for the Custom Actions menu, file and background menus,\n"
                              "and the independent custom toolbar. Organize actions in cascading folders."),
                NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    new FXButton(customGroup, _("Edit Custom Actions..."), minirunicon, this, ID_CUSTOM_ACTIONS,
                 BUTTON_NORMAL | ICON_BEFORE_TEXT | LAYOUT_LEFT);
    new FXLabel(customGroup, _("This opens the same editor as the Custom Actions menu.\n"
                              "Its Save button applies changes immediately, independently of Preferences."),
                NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    resetPaneColumns();
    for (FXint category = 0; category < CATEGORY_COUNT; ++category)
    {
        FXint page = getApp()->reg().readIntEntry("PREFERENCES", FXStringVal(category).text(), 0);
        categories[category].tabs->setCurrent(FXCLAMP(0, page, categories[category].tabs->numChildren() / 2 - 1));
    }
    selectCategory(FXCLAMP(0, getApp()->reg().readIntEntry("PREFERENCES", "category", GENERAL), CATEGORY_COUNT - 1));

    // Reset restarted flag
    getApp()->reg().writeUnsignedEntry("SETTINGS", "restarted", false);
}

void PreferencesBox::fillBackupList()
{
    FXString selected = backuplist->getCurrentItem() >= 0 ? backuplist->getItemText(backuplist->getCurrentItem()) :
                                                            FXString::null;
    backuplist->clearItems();
    for (const FXString& name : ProfileBackup::list()) backuplist->appendItem(name);
    FXint index = selected.empty() ? -1 : backuplist->findItem(selected);
    if (index < 0 && backuplist->getNumItems()) index = 0;
    if (index >= 0)
    {
        backuplist->setCurrentItem(index);
        backuplist->selectItem(index);
    }
}

long PreferencesBox::onCmdBackupNow(FXObject*, FXSelector, void*)
{
    // Include settings changed since they were last saved, and refuse to make a backup that could not
    // contain them (S9-047)
    if (!getApp()->reg().write())
    {
        MessageBox::error(this, BOX_OK, _("Backup"), _("The settings could not be saved, so no backup was made."));
        return 1;
    }
    // The stored count decides what is pruned: the spinner is a draft until this page is accepted
    // (S9-048, H-21)
    FXString backupError;
    if (!ProfileBackup::startBackground(ProfileBackup::keepCount(getApp()), backupRequest, backupError))
    {
        MessageBox::error(this, BOX_OK, _("Backup"), "%s", backupError.text());
        return 1;
    }
    backupstatus->setText(_("Making a backup..."));
    getApp()->addTimeout(this, ID_BACKUP_CHECK, 300);
    return 1;
}

long PreferencesBox::onUpdBackupNow(FXObject* sender, FXSelector, void*)
{
    sender->handle(this, FXSEL(SEL_COMMAND, ProfileBackup::busy() ? ID_DISABLE : ID_ENABLE), NULL);
    return 1;
}

long PreferencesBox::onBackupCheck(FXObject*, FXSelector, void*)
{
    ProfileBackup::Outcome outcome = ProfileBackup::Outcome::Failed;
    FXString name, error;
    if (!ProfileBackup::finished(backupRequest, outcome, name, error))
    {
        // Wait for this page's own request; success is never inferred from "not busy" (S9-046)
        if (ProfileBackup::busy())
        {
            getApp()->addTimeout(this, ID_BACKUP_CHECK, 300);
            return 1;
        }
        error = _("The backup did not report a result.");
    }
    fillBackupList();
    if (outcome == ProfileBackup::Outcome::Created)
    {
        appLog(APP_LOG_SETTINGS, "profile-backup-created", "name=\"" + name + "\"");
        backuplist->setCurrentItem(0);
        backuplist->selectItem(0);
        backupstatus->setText(_("Backup created."));
    }
    else if (outcome == ProfileBackup::Outcome::NothingToBackUp)
    {
        // An empty snapshot is not a backup, and saying "created" would be a lie (S9-042)
        backupstatus->setText(_("Nothing to back up yet."));
    }
    else
    {
        appLog(APP_LOG_ERRORS, "profile-backup-failed", error);
        backupstatus->setText(_("Backup failed."));
        MessageBox::error(this, BOX_OK, _("Backup"), _("The backup could not be made.\n\n%s"), error.text());
    }
    return 1;
}

long PreferencesBox::onCmdBackupRestore(FXObject*, FXSelector, void*)
{
    FXint index = backuplist->getCurrentItem();
    if (index < 0) return 1;
    FXString name = backuplist->getItemText(index);
    if (BOX_CLICKED_CANCEL ==
        MessageBox::question(this, BOX_OK_CANCEL, _("Restore Backup"),
                             _("Restore the backup from %s?\n\n"
                               "Your current settings are backed up first, then replaced by this backup.\n"
                               "Swordfish restarts to load it. Close other Swordfish windows first.\n\n"
                               "Press OK to restore and restart, or Cancel to keep your current settings."),
                             name.text()))
        return 1;

    FXString previous, error;
    getApp()->beginWaitCursor();
    backupstatus->setText(_("Restoring..."));
    backupstatus->repaint();
    getApp()->flush();
    // Commit the settings first, then keep every backup until the chosen one has been restored (S9-047)
    if (!getApp()->reg().write())
    {
        getApp()->endWaitCursor();
        MessageBox::error(this, BOX_OK, _("Restore Backup"),
                          _("The settings could not be saved, so nothing was restored."));
        return 1;
    }
    const ProfileBackup::Outcome safety = ProfileBackup::create(~0u, previous, error, _("before restore"));
    if (safety == ProfileBackup::Outcome::Failed)
    {
        getApp()->endWaitCursor();
        backupstatus->setText(_("Restore failed."));
        MessageBox::error(this, BOX_OK, _("Restore Backup"),
                          _("Your current settings could not be backed up, so nothing was restored.\n\n%s"),
                          error.text());
        return 1;
    }
    if (safety == ProfileBackup::Outcome::NothingToBackUp) previous = FXString::null;   // only name a real copy
    FXbool ok = ProfileBackup::restore(name, error);
    getApp()->endWaitCursor();
    if (!ok)
    {
        appLog(APP_LOG_ERRORS, "profile-restore-failed", error);
        backupstatus->setText(_("Restore failed."));
        fillBackupList();
        if (!previous.empty())
            error += FXString("\n\n") + _("Your settings from before the restore are saved as backup ") + previous + ".";
        MessageBox::error(this, BOX_OK, _("Restore Backup"), _("The backup could not be restored.\n\n%s"),
                          error.text());
        return 1;
    }
    appLog(APP_LOG_SETTINGS, "profile-restored", "name=\"" + name + "\" previous=\"" + previous + "\"");

    XFileExplorer* explorer = dynamic_cast<XFileExplorer*>(mainWindow);
    if (!explorer || !explorer->restartWithoutSaving(error))
    {
        xf_blocksettingswrites();
        backupstatus->setText(_("Restored. Restart Swordfish."));
        MessageBox::error(this, BOX_OK, _("Restore Backup"),
                          _("The backup was restored, but Swordfish could not restart.\n"
                            "Close every Swordfish window and start Swordfish again.\n"
                            "Changes made in this window are no longer saved.\n\n%s"),
                          error.text());
    }
    return 1;
}

long PreferencesBox::onUpdBackupRestore(FXObject* sender, FXSelector, void*)
{
    FXbool enable = backuplist->getCurrentItem() >= 0 && !ProfileBackup::busy();
    sender->handle(this, FXSEL(SEL_COMMAND, enable ? ID_ENABLE : ID_DISABLE), NULL);
    return 1;
}

long PreferencesBox::onCmdCustomActions(FXObject*, FXSelector, void*)
{
    XFileExplorer* window = dynamic_cast<XFileExplorer*>(getOwner());
    if (window && window->getCustomActions())
    {
        return window->getCustomActions()->handle(this, FXSEL(SEL_COMMAND, CustomActionsUI::ID_EDIT), NULL);
    }
    return 0;
}

long PreferencesBox::onCmdThemeEditor(FXObject*, FXSelector selector, void*)
{
    XFileExplorer* window = dynamic_cast<XFileExplorer*>(getOwner());
    if (!window)
    {
        MessageBox::error(this, BOX_OK, _("Theme Editor"), _("The main window is unavailable."));
        return 1;
    }
    FXint selected = themesList->getCurrentItem();
    ThemeEditor::StartMode mode = FXSELID(selector) == ID_THEME_NEW ? ThemeEditor::NEW_THEME :
        FXSELID(selector) == ID_THEME_DUPLICATE ? ThemeEditor::DUPLICATE : ThemeEditor::EDIT_CURRENT;
    ThemeEditor editor(this, window, Themes, selected, mode);
    if (editor.isReady()) editor.execute(PLACEMENT_OWNER);
    return 1;
}

FXbool PreferencesBox::resolveTheme(const Theme& reference, Theme& resolved)
{
    if (!reference.deferred)
    {
        resolved = reference;
        return true;
    }
    FXString error, file;
    auto tracked = themeLibraryFiles.find(reference.name);
    if (tracked == themeLibraryFiles.end())
        error = _("The theme is no longer in the library.");
    else
    {
        file = tracked->second;
        FXString folder = FXPath::directory(file);
        if (folder != reference.assetRoot || xf_islink(folder) || xf_islink(file))
            error = _("The theme file or folder is no longer safe.");
        else if (loadThemeFile(file, resolved, error))
        {
            if (resolved.name == reference.name)
            {
                resolved.assetRoot = folder;
                return true;
            }
            error = _("The theme file name no longer matches the library entry.");
        }
    }
    appLog(APP_LOG_ERRORS, "theme-library-load-failed", file + ": " + error);
    MessageBox::error(this, BOX_OK, _("Load theme"), _("Cannot load theme \"%s\": %s"),
                      reference.name.text(), error.text());
    return false;
}

FXbool PreferencesBox::saveEditedTheme(Theme& theme, FXint replace, const std::vector<Theme>& retained)
{
    XFileExplorer* window = dynamic_cast<XFileExplorer*>(getOwner());
    if (!window || theme.name.empty() || theme.name.find_first_of(";\r\n") >= 0 ||
        (replace >= 0 && (replace < numDefaultThemes || replace >= static_cast<FXint>(Themes.size()))))
    {
        MessageBox::error(this, BOX_OK, _("Save theme"), _("The theme name or destination is invalid."));
        return false;
    }
    for (size_t i = 0; i < Themes.size(); ++i)
    {
        if (Themes[i].name == theme.name && static_cast<FXint>(i) != replace)
        {
            MessageBox::error(this, BOX_OK, _("Save theme"), _("Theme name already exists. Please use another name."));
            return false;
        }
    }
    vector_Theme persistent = themesPrevious;
    FXint persistentIndex = -1;
    if (replace >= numDefaultThemes)
        for (size_t i = numDefaultThemes; i < persistent.size(); ++i)
            if (persistent[i].name == Themes[replace].name) persistentIndex = i;
    vector_Theme rollback = themesPrevious;
    if (persistentIndex >= 0 && rollback[persistentIndex].deferred)
    {
        Theme previousTheme;
        if (!resolveTheme(rollback[persistentIndex], previousTheme)) return false;
        rollback[persistentIndex] = previousTheme;
    }
    if (persistentIndex < 0)
    {
        persistentIndex = persistent.size();
        persistent.push_back(theme);
    }
    else persistent[persistentIndex] = theme;
    const char* keys[] = {"basecolor", "bordercolor", "backcolor", "forecolor", "selbackcolor", "selforecolor",
        "listbackcolor", "listforecolor", "highlightcolor", "pbarcolor", "attentioncolor", "scrollbarcolor",
        "hilitecolor", "shadowcolor", "list_background_effect", "theme_details", "theme_name", "theme_asset_folder",
        "font", "bar_shading"};
    std::vector<FXString> previous;
    std::vector<FXbool> existed;
    for (const char* key : keys)
    {
        existed.push_back(getApp()->reg().existingEntry("SETTINGS", key));
        previous.push_back(getApp()->reg().readStringEntry("SETTINGS", key, ""));
    }
    std::vector<FXString> chunkKeys;
    std::vector<FXString> previousChunks;
    std::vector<FXbool> chunkExisted;
    for (FXint i = 0; i < 128; ++i)
    {
        FXString key = FXStringFormat("theme_details_%03d", i);
        chunkKeys.push_back(key);
        chunkExisted.push_back(getApp()->reg().existingEntry("SETTINGS", key.text()));
        previousChunks.push_back(getApp()->reg().readStringEntry("SETTINGS", key.text(), ""));
    }
    if (!saveCustomThemes(persistent))
    {
        if (!saveCustomThemes(rollback))
            appLog(APP_LOG_ERRORS, "theme-save-rollback-failed", theme.name);
        MessageBox::error(this, BOX_OK, _("Save theme"), _("The custom theme library could not be written."));
        return false;
    }
    FXString previousRoot = theme.assetRoot;
    theme.assetRoot = FXPath::directory(themeLibraryFiles[theme.name]);
    persistent[persistentIndex] = theme.libraryReference();
    if (!theme.writeActive(getApp()->reg()))
    {
        if (!saveCustomThemes(rollback))
            appLog(APP_LOG_ERRORS, "theme-save-rollback-failed", theme.name);
        theme.assetRoot = previousRoot;
        appLog(APP_LOG_ERRORS, "theme-save-too-large", theme.name);
        MessageBox::error(this, BOX_OK, _("Save theme"), _("The theme properties are too large to save safely."));
        return false;
    }
    getApp()->reg().writeStringEntry("SETTINGS", "theme_name", theme.name.text());
    if (!getApp()->reg().write())
    {
        for (size_t i = 0; i < ARRAYNUMBER(keys); ++i)
        {
            if (existed[i]) getApp()->reg().writeStringEntry("SETTINGS", keys[i], previous[i].text());
            else getApp()->reg().deleteEntry("SETTINGS", keys[i]);
        }
        for (size_t i = 0; i < chunkKeys.size(); ++i)
        {
            if (chunkExisted[i]) getApp()->reg().writeStringEntry("SETTINGS", chunkKeys[i].text(), previousChunks[i].text());
            else getApp()->reg().deleteEntry("SETTINGS", chunkKeys[i].text());
        }
        if (!saveCustomThemes(rollback))
            appLog(APP_LOG_ERRORS, "theme-save-rollback-failed", theme.name);
        theme.assetRoot = previousRoot;
        appLog(APP_LOG_ERRORS, "theme-save-failed", theme.name);
        MessageBox::error(this, BOX_OK, _("Save theme"), _("The settings file could not be written. The theme was not activated."));
        return false;
    }
    window->applyTheme(theme);
    if (replace < 0) { replace = Themes.size(); Themes.push_back(theme.libraryReference()); themesList->appendItem(theme.name); }
    else { Themes[replace] = theme.libraryReference(); themesList->setItemText(replace, theme.name); }
    currTheme = currTheme_prev = theme;
    themesList->setCurrentItem(replace);
    themesList->selectItem(replace);
    Themes[0] = theme;
    Themes[0].name = _("Current Theme");
    persistent[0] = Themes[0];
    themesPrevious = persistent;
    themelist_prev = persistentIndex;
    FXString normal = theme.fontFor("main", getApp()->getNormalFont()->getFont());
    if (normalfont->getText() == oldnormalfont) normalfont->setText(normal);
    oldnormalfont = normal;
    appLog(APP_LOG_SETTINGS, "theme-saved", theme.name);
    FXString cleanupError;
    if (!cleanThemeGraphics(theme, themeLibraryFiles[theme.name], retained, cleanupError))
    {
        appLog(APP_LOG_ERRORS, "theme-graphics-cleanup-failed", cleanupError);
        MessageBox::warning(this, BOX_OK, _("Save theme"),
                            _("The theme was saved, but unused graphic copies could not all be removed: %s"),
                            cleanupError.text());
    }
    return true;
}

void PreferencesBox::cleanupSavedThemeGraphics(const FXString& name)
{
    auto tracked = themeLibraryFiles.find(name);
    FXString error;
    Theme theme;
    if (tracked == themeLibraryFiles.end())
        error = _("The theme is no longer in the library.");
    else if (xf_islink(FXPath::directory(tracked->second)) || xf_islink(tracked->second))
        error = _("The theme file or folder is no longer safe.");
    else if (loadThemeFile(tracked->second, theme, error))
    {
        if (theme.name != name)
            error = _("The theme file name no longer matches the library entry.");
        else
        {
            theme.assetRoot = FXPath::directory(tracked->second);
            if (cleanThemeGraphics(theme, tracked->second, std::vector<Theme>(), error)) return;
        }
    }
    appLog(APP_LOG_ERRORS, "theme-graphics-cleanup-failed", name + ": " + error);
    MessageBox::warning(this, BOX_OK, _("Save theme"),
                        _("The theme was saved, but unused graphic copies could not all be removed: %s"),
                        error.text());
}


// Context menu on themes list
long PreferencesBox::onCmdPopupMenu(FXObject* sender, FXSelector sel, void* ptr)
{
    int x, y;
    FXuint state;

    themesList->getCursorPosition(x, y, state);
    int item = themesList->getItemAt(x, y);

    // Current theme
    if (item == 0)
    {
        themesList->setCurrentItem(item);
        themesList->selectItem(item);

        // Menu items
        FXMenuPane* menu = new FXMenuPane(this);

        getRoot()->getCursorPosition(x, y, state);

        new FXMenuCommand(menu, _("&Save As..."), minisaveasicon, this, PreferencesBox::ID_THEME_SAVEAS);
        new FXMenuCommand(menu, _("&Import theme..."), NULL, this, PreferencesBox::ID_THEME_IMPORT);

        menu->create();
        menu->popup(NULL, x, y);
        getApp()->runModalWhileShown(menu);

        delete(menu);
    }
    else if (item >= numDefaultThemes && item < (int)Themes.size())
    {
        themesList->setCurrentItem(item);
        themesList->selectItem(item);

        // Menu items
        FXMenuPane* menu = new FXMenuPane(this);

        getRoot()->getCursorPosition(x, y, state);

        new FXMenuCommand(menu, _("Re&name..."), minirenameicon, this, PreferencesBox::ID_THEME_RENAME);
        new FXMenuCommand(menu, _("&Remove"), minideleteicon, this, PreferencesBox::ID_THEME_REMOVE);
        new FXMenuCommand(menu, _("&Export theme..."), NULL, this, PreferencesBox::ID_THEME_EXPORT);
        new FXMenuCommand(menu, _("&Import theme..."), NULL, this, PreferencesBox::ID_THEME_IMPORT);

        menu->create();
        menu->popup(NULL, x, y);
        getApp()->runModalWhileShown(menu);

        delete(menu);
        
    }
    else
    {
        return 0;
    }

    return 1;
}


// Save current theme
long PreferencesBox::onCmdThemeSaveAs(FXObject* sender, FXSelector sel, void* ptr)
{
    // Dialog
    InputDialog* savecurrentdialog = new InputDialog(this, "", _("Enter theme name:"), _("Save current theme"), "",
                                                     bigsaveasicon, false);
    savecurrentdialog->setText("");

    // Accept was pressed
    if (savecurrentdialog->execute(PLACEMENT_CURSOR))
    {
        FXString name = savecurrentdialog->getText().trim();
        FXString nameError;
        if (!Theme::validName(name, nameError))
        {
            MessageBox::warning(this, BOX_OK, _("Warning"), "%s", nameError.text());
            return 0;
        }
        
        // Theme name already exists
        FXbool exist = false;
        for (FXuint n = 0; n < Themes.size(); n++)
        {
            if (Themes[n].name == name)
            {
                exist = true;
                break;
            }
        }
        if (exist)
        {
            MessageBox::warning(this, BOX_OK, _("Warning"), _("Theme name already exists, operation cancelled"));
            return 0;            
        }
   
        // Add theme
        Theme theme = Theme(name.text(), "", currTheme.color[0], currTheme.color[1], currTheme.color[2],
                            currTheme.color[3], currTheme.color[4], currTheme.color[5], currTheme.color[6],
                            currTheme.color[7], currTheme.color[8], currTheme.color[9], currTheme.color[10],
                            currTheme.color[11]);
        theme.effect = currTheme.effect;
        theme.assetRoot = currTheme.assetRoot;
        theme.properties = currTheme.properties;
        Themes.push_back(theme);
        themesList->appendItem(theme.name);
    }

    // Cancel was pressed
    else
    {
        return 0;
    }

    return 1;
}


// Export button is only useful for custom themes
long PreferencesBox::onUpdThemeExport(FXObject* sender, FXSelector, void*)
{
    int index = themesList->getCurrentItem();
    if (index >= numDefaultThemes && index < (int)Themes.size())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    return 1;
}


// Export the selected custom theme and its graphics to a named folder.
long PreferencesBox::onCmdThemeExport(FXObject*, FXSelector, void*)
{
    int index = themesList->getCurrentItem();
    if (index < numDefaultThemes || index >= (int)Themes.size())
    {
        MessageBox::warning(this, BOX_OK, _("Warning"), _("Select a custom theme to export"));
        return 1;
    }
    Theme theme;
    if (!resolveTheme(Themes[index], theme)) return 1;

    FXString safe = themeFolderName(theme.name);
    FXString folder, file;
    while (true)
    {
        InputDialog nameDialog(this, safe, _("Name for the exported theme folder:"), _("Export theme folder"),
                               _("Folder name:"));
        if (!nameDialog.execute(PLACEMENT_CURSOR)) return 1;
        FXString enteredName = nameDialog.getText().trim();
        if (enteredName.empty())
        {
            MessageBox::warning(this, BOX_OK, _("Export theme"), _("The export folder name cannot be empty."));
            return 1;
        }
        safe = themeFolderName(enteredName);

        FileDialog savedialog(this, _("Choose where to export the theme folder"));
        savedialog.setSelectMode(SELECT_FILE_DIRECTORY);
        savedialog.setDirectory(FXSystem::getHomeDirectory());
        savedialog.resize(FXMAX(savedialog.getWidth(), 960), savedialog.getHeight());
        if (!savedialog.execute()) return 1;

        folder = FXPath::absolute(savedialog.getFilename()) + PATHSEPSTRING + safe;
        file = folder + PATHSEPSTRING "theme.swordfish-theme";
        if (xf_islink(folder) || (xf_existfile(folder) && !xf_isdirectory(folder)))
        {
            MessageBox::error(this, BOX_OK, _("Export theme"), _("The export folder is not a regular directory: %s"),
                              folder.text());
            return 1;
        }
        if (!xf_existfile(folder) ||
            MessageBox::question(this, BOX_YES_NO, _("Export theme"),
                _("The folder already exists. Export into %s? Choose No to select another name or location."),
                folder.text()) == BOX_CLICKED_YES)
            break;
    }
    if (xf_mkpath(folder.text(), 0755) != 0)
    {
        MessageBox::error(this, BOX_OK, _("Export theme"), _("Cannot create export folder: %s"),
                          folder.text());
        return 1;
    }

    for (FXint kind = 0; kind < 3; ++kind)
    {
        FXbool pattern = kind == 1;
        FXbool image = kind == 2;
        std::set<FXString> names;
        if (image) themeImageNames(theme, names);
        else themeTileNames(theme, pattern, names);
        for (const FXString& name : names)
        {
            FXString source = image ? BackgroundImage::path(name, theme.assetRoot) :
                              pattern ? BackgroundEffect::patternPath(name, theme.assetRoot) :
                                        BackgroundEffect::texturePath(name, theme.assetRoot);
            FXString directory = folder + PATHSEPSTRING + (image ? "images" : pattern ? "patterns" : "textures");
            FXString relative, error;
            if (!BackgroundEffect::textureRelativePath(name, relative))
            {
                MessageBox::error(this, BOX_OK, _("Export theme"), _("Invalid graphic name: %s"), name.text());
                return 1;
            }
            FXString destination = directory + PATHSEPSTRING + relative + (image ? "" : ".png");
            if (source.empty()) error = _("Graphic was not found in the theme or its library.");
            FXbool valid = false;
            if (!source.empty())
            {
                if (image) valid = BackgroundImage::load(getApp(), source, error) != nullptr;
                else valid = pattern ? BackgroundEffect::validatePattern(getApp(), source, error) :
                                       BackgroundEffect::validateTexture(getApp(), source, error);
            }
            if (!valid)
            {
                MessageBox::error(this, BOX_OK, _("Export theme"), _("Cannot read graphic \"%s\": %s"),
                                  name.text(), error.text());
                return 1;
            }
            if (xf_existfile(destination) && xf_realpath(source) != xf_realpath(destination) &&
                MessageBox::question(this, BOX_YES_NO, _("Replace graphic"),
                    _("Graphic \"%s\" already exists in the export folder. Replace it?"), name.text()) != BOX_CLICKED_YES)
                return 1;
            FXbool prepared = image ? BackgroundEffect::prepareImageDestination(directory, name, destination, error) :
                              pattern ? BackgroundEffect::preparePatternDestination(directory, name, destination, error) :
                                        BackgroundEffect::prepareTextureDestination(directory, name, destination, error);
            if (!prepared ||
                (xf_realpath(source) != xf_realpath(destination) &&
                 !FXFile::copyFiles(source, destination, true)))
            {
                if (error.empty()) error = strerror(errno);
                MessageBox::error(this, BOX_OK, _("Export theme"), _("Cannot export graphic \"%s\" to %s.\n%s"),
                                  name.text(), destination.text(), error.text());
                return 1;
            }
        }
    }
    FXString writeError;
    if (!writeThemeFile(file, theme, writeError))
    {
        MessageBox::error(this, BOX_OK, _("Export theme"), "%s", writeError.text());
        return 1;
    }
    appLog(APP_LOG_SETTINGS, "theme-exported", "theme=\"" + theme.name + "\" file=\"" + file + "\"");
    return 1;
}


// Import a theme from a text file and add it to the custom themes
long PreferencesBox::onCmdThemeImport(FXObject*, FXSelector, void*)
{
    FileDialog browse(this, _("Import color themes"));
    const char* patterns[] =
    {
        _("Swordfish themes"), "*.swordfish-theme", _("All Files"), "*", NULL
    };
    browse.setPatternList(patterns);
    browse.setSelectMode(SELECT_FILE_MULTIPLE);
    browse.setFilename(FXSystem::getHomeDirectory() + PATHSEPSTRING);
    if (!browse.execute())
    {
        return 1;
    }

    FXString* files = browse.getFilenames();
    if (!files)
    {
        return 1;
    }
    for (int i = 0; !files[i].empty(); i++)
    {
        importThemeFile(files[i]);
    }
    delete[] files;
    return 1;
}


// Validate a theme pack's tiles without modifying the shared libraries.
FXbool PreferencesBox::importThemeTiles(const FXString& themefile, const FXString& effect)
{
    FXString spec = effect;
    spec.simplify();
    for (int i = 0; i < spec.contains(' ') + 1; i++)
    {
        FXString token = spec.section(' ', i);
        FXString key = token.before('=');
        FXbool pattern = key == "pattern_image";
        if (key != "texture" && !pattern) continue;
        FXString name = token.after('=');
        if (name.empty()) continue;
        if (!BackgroundEffect::validTextureName(name))
        {
            MessageBox::error(this, BOX_OK, _("Import theme"), _("Invalid graphic name: %s"), name.text());
            return false;
        }
        FXString base = FXPath::absolute(FXPath::directory(themefile));
        FXString source = pattern ? BackgroundEffect::patternPath(name, base) :
                                    BackgroundEffect::texturePath(name, base);
        if (source.empty())
        {
            MessageBox::error(this, BOX_OK, _("Import theme"),
                              _("Graphic \"%s\" was not found next to the theme file or in its library."),
                              name.text());
            return false;
        }
        FXString error;
        FXbool valid = pattern ? BackgroundEffect::validatePattern(getApp(), source, error) :
                                 BackgroundEffect::validateTexture(getApp(), source, error);
        if (!valid)
        {
            MessageBox::error(this, BOX_OK, _("Import theme"), "%s\n\n%s", error.text(), source.text());
            return false;
        }
    }
    return true;
}


// Import one theme file; returns true when a theme was added or replaced
FXbool PreferencesBox::importThemeFile(const FXString& file)
{
    FXString error;
    Theme imported;
    if (!loadThemeFile(file, imported, error))
    {
        MessageBox::error(this, BOX_OK, _("Import theme"), "%s", error.empty() ?
                          _("This is not a valid Swordfish theme file.") : error.text());
        return false;
    }
    if (imported.tip.empty()) imported.tip = _("Custom theme, right click to rename or remove");
    FXString nameError;
    if (!Theme::validName(imported.name, nameError))
    {
        MessageBox::error(this, BOX_OK, _("Import theme"), "%s", nameError.text());
        return false;
    }
    imported.assetRoot = FXPath::absolute(FXPath::directory(file));
    if (!importThemeTiles(file, imported.effect)) return false;
    for (const auto& entry : imported.properties)
        if (entry.first.left(9) == "gradient." && !importThemeTiles(file, entry.second)) return false;
    std::set<FXString> images;
    themeImageNames(imported, images);
    for (const FXString& name : images)
    {
        FXString path = BackgroundImage::path(name, imported.assetRoot), imageError;
        std::unique_ptr<FXImage> image;
        if (!path.empty()) image = BackgroundImage::load(getApp(), path, imageError);
        if (!image)
        {
            if (imageError.empty()) imageError = _("Image was not found next to the theme or in its library.");
            MessageBox::error(this, BOX_OK, _("Import theme"), _("Cannot read image \"%s\": %s"),
                              name.text(), imageError.text());
            return false;
        }
    }

    // Offer to replace a custom theme with the same name
    for (FXuint n = 0; n < Themes.size(); n++)
    {
        if (Themes[n].name == imported.name)
        {
            if (n < static_cast<FXuint>(numDefaultThemes))
            {
                MessageBox::warning(this, BOX_OK, _("Warning"), _("Theme name already exists, operation cancelled"));
                return false;
            }
            if (BOX_CLICKED_NO == MessageBox::question(this, BOX_YES_NO, _("Replace theme"),
                                                       _("A theme named \"%s\" already exists. Replace it?"), imported.name.text()))
            {
                return false;
            }
            Themes[n] = imported;
            themesList->setCurrentItem(n);
            themesList->selectItem(n);
            currTheme = Themes[n];
            appLog(APP_LOG_SETTINGS, "theme-imported", "theme=\"" + imported.name + "\" file=\"" + file + "\"");
            return true;
        }
    }

    Themes.push_back(imported);
    themesList->appendItem(imported.name);
    int last = (int)Themes.size() - 1;
    themesList->setCurrentItem(last);
    themesList->selectItem(last);
    currTheme = Themes[last];
    appLog(APP_LOG_SETTINGS, "theme-imported", "theme=\"" + imported.name + "\" file=\"" + file + "\"");
    return true;
}


// Rename theme
long PreferencesBox::onCmdThemeRename(FXObject* sender, FXSelector sel, void* ptr)
{
    int index = themesList->getCurrentItem();
    
    if (index >= numDefaultThemes && index < (int)Themes.size())
    {
        // Dialog
        InputDialog* renamedialog = new InputDialog(this, "", _("Enter theme name:"), _("Rename theme"), "",
                                                    bigrenameicon, false);
        renamedialog->setText(Themes[index].name);

        // Accept was pressed
        if (renamedialog->execute(PLACEMENT_CURSOR))
        {
            FXString name = renamedialog->getText().trim();
            FXString nameError;
            if (!Theme::validName(name, nameError))
            {
                MessageBox::warning(this, BOX_OK, _("Warning"), "%s", nameError.text());
                return 0;
            }

            // Theme name already exists
            FXbool exist = false;
            for (FXuint n = 0; n < Themes.size(); n++)
            {
                if (Themes[n].name == name)
                {
                    exist = true;
                    break;
                }
            }
            if (exist)
            {
                MessageBox::warning(this, BOX_OK, _("Warning"), _("Theme name already exists, operation cancelled"));
                return 0;            
            }

            Theme renamed;
            if (!resolveTheme(Themes[index], renamed)) return 0;

            // Rename theme
            if (currTheme.name == Themes[index].name) currTheme.name = name;
            renamed.name = name;
            Themes[index] = renamed;
            themesList->setItemText(index, name);
        }

        // Cancel was pressed
        else
        {
            return 0;
        }      
    }
    else
    {
        return 0;
    }

    return 1;
}


// Remove theme
long PreferencesBox::onCmdThemeRemove(FXObject* sender, FXSelector sel, void* ptr)
{
    int index = themesList->getCurrentItem();
    
    if (index >= numDefaultThemes && index < (int)Themes.size())
    {
        if (currTheme.name == Themes[index].name)
            currTheme = Themes[0];
        Themes.erase(Themes.begin() + index);
        themesList->clearItems();
        FXint selected = 0;
        for (FXuint i = 0; i < Themes.size(); i++)
        {
            themesList->appendItem(Themes[i].name);
            if (Themes[i].name == currTheme.name) selected = i;
        }
        themesList->setCurrentItem(selected);
        themesList->selectItem(selected);
    }
    else
    {
        return 0;
    }

    return 1;
}


// Select theme
long PreferencesBox::onCmdTheme(FXObject* sender, FXSelector sel, void* ptr)
{
    FXint index = themesList->getCurrentItem();
    if (index < 0 || index >= static_cast<FXint>(Themes.size()))
    {
        appLog(APP_LOG_ERRORS, "theme-selection-invalid", FXStringVal(index));
        return 0;
    }
    Theme selected;
    if (!resolveTheme(Themes[index], selected))
    {
        FXint previous = 0;
        for (FXint i = 0; i < static_cast<FXint>(Themes.size()); ++i)
            if (Themes[i].name == currTheme.name) previous = i;
        themesList->setCurrentItem(previous);
        themesList->selectItem(previous);
        return 0;
    }
    currTheme = selected;
    return 1;
}


// Add a visible Freedesktop icon theme folder to the list
static void addIconTheme(std::vector<FXString>& paths, const FXString& dir)
{
    FXString real = xf_realpath(dir);
    if (!xf_isdirectory(real) || !isFreedesktopIconTheme(real) || isHiddenFreedesktopIconTheme(real))
    {
        return;
    }
    for (size_t i = 0; i < paths.size(); i++)
    {
        if (paths[i] == real)
        {
            return;
        }
    }
    paths.push_back(real);
}


// Scan a directory for icon theme folders
static void scanIconThemes(std::vector<FXString>& paths, const FXString& parent)
{
    std::vector<FXString> found;
    DIR* dir = opendir(parent.text());
    if (dir)
    {
        struct dirent* entry;
        while ((entry = readdir(dir)) != NULL)
        {
            if (entry->d_name[0] != '.')
            {
                addIconTheme(found, parent + "/" + entry->d_name);
            }
        }
        closedir(dir);
    }
    std::sort(found.begin(), found.end());
    for (size_t i = 0; i < found.size(); i++)
    {
        addIconTheme(paths, found[i]);
    }
}


// Discover available icon themes once; filtering only rebuilds visible rows.
void PreferencesBox::fillIconThemeList()
{
    iconthemes.clear();
    std::vector<FXString> paths;
    scanIconThemes(paths, xf_realpath(FXPath::directory(execpath) + "/../share/swordfish/icons"));
    auto addPaths = [this](const std::vector<FXString>& found, FXint category)
    {
        for (const FXString& path : found)
        {
            bool duplicate = false;
            for (const IconThemeEntry& entry : iconthemes)
                if (entry.path == path) { duplicate = true; break; }
            if (duplicate) continue;
            FXString name = freedesktopIconThemeName(path);
            if (name.empty()) name = FXPath::name(path);
            iconthemes.push_back({path, name, category});
        }
    };
    addPaths(paths, 1);
    paths.clear();
    const char* portabledata = getenv("SWORDFISH_PORTABLE_DATA");
    if (portabledata && *portabledata)
        scanIconThemes(paths, FXString(portabledata) + "/themes");
    scanIconThemes(paths, userIconThemeDirectory());
    addPaths(paths, 3);
    std::vector<SystemTheme> installed;
    scanSystemThemes(installed);
    const FXString home = xf_realpath(FXSystem::getHomeDirectory());
    const char* datahome = getenv("SWORDFISH_HOST_XDG_DATA_HOME");
    if (!datahome) datahome = getenv("XDG_DATA_HOME");
    const FXString usericons = datahome && *datahome ? xf_realpath(FXString(datahome) + "/icons") : FXString::null;
    for (const SystemTheme& theme : installed)
    {
        const FXString dir = xf_realpath(theme.dir);
        bool duplicate = false;
        for (const IconThemeEntry& entry : iconthemes)
            if (entry.path == dir) { duplicate = true; break; }
        if (duplicate) continue;
        const bool user = dir.left(home.length() + 1) == home + "/" ||
                          (!usericons.empty() && FXPath::directory(dir) == usericons);
        iconthemes.push_back({dir, theme.name, user ? 3 : 2});
    }
    paths.clear();
    addIconTheme(paths, oldiconpath);
    addPaths(paths, 3);
    std::stable_sort(iconthemes.begin(), iconthemes.end(),
                     [](const IconThemeEntry& a, const IconThemeEntry& b) { return a.category < b.category; });
    showIconThemeList();
}

void PreferencesBox::showIconThemeList()
{
    const FXint category = iconthemecategory->getCurrentItem();
    const FXString query = iconthemesearch->getText().trim().lower();
    iconthemelist->clearItems();
    iconthemepaths.clear();
    const char* categories[] = {"", _("Built in"), _("System"), _("User")};
    for (const IconThemeEntry& entry : iconthemes)
    {
        if (category > 0 && category != entry.category) continue;
        if (!query.empty() && FXString(entry.name).lower().find(query) < 0 &&
            FXString(entry.path).lower().find(query) < 0) continue;
        iconthemepaths.push_back(entry.path);
        iconthemelist->appendItem(new IconThemeItem(entry.name + " (" + categories[entry.category] + ")"));
    }
    if (iconthemepaths.empty()) iconthemestatus->show();
    else iconthemestatus->hide();
    selectIconTheme();
}

long PreferencesBox::onFilterIconThemes(FXObject*, FXSelector, void*)
{
    showIconThemeList();
    if (shown()) getApp()->addTimeout(this, ID_ICON_THEME_PREVIEWS, 1);
    return 1;
}

long PreferencesBox::onIconThemePreviews(FXObject*, FXSelector, void*)
{
    if (!shown()) return 1;
    FXbool visible = true;
    for (FXWindow* window = iconthemelist; window; window = window->getParent())
        if (!window->shown()) { visible = false; break; }
    if (!visible)
    {
        getApp()->addTimeout(this, ID_ICON_THEME_PREVIEWS, 400);
        return 1;
    }
    bool remaining = false, loaded = false;
    for (FXint i = 0; i < iconthemelist->getNumItems(); ++i)
    {
        IconThemeItem* item = static_cast<IconThemeItem*>(iconthemelist->getItem(i));
        if (!item->isLoaded())
        {
            remaining = true;
            if (!loaded && iconthemelist->isItemVisible(i))
            {
                item->load(getApp(), iconthemepaths[i]);
                iconthemelist->updateItem(i);
                loaded = true;
            }
        }
    }
    if (remaining) getApp()->addTimeout(this, ID_ICON_THEME_PREVIEWS, loaded ? 10 : 400);
    return 1;
}


// Language name written in the language itself
static FXString languageName(const FXString& code)
{
    static const char* const names[][2] = {
        {"bs", "Bosanski"}, {"ca", "Català"}, {"cs", "Čeština"}, {"da", "Dansk"}, {"de", "Deutsch"},
        {"el", "Ελληνικά"}, {"es", "Español"}, {"es_AR", "Español (Argentina)"}, {"es_CO", "Español (Colombia)"},
        {"fi", "Suomi"}, {"fr", "Français"}, {"hu", "Magyar"}, {"it", "Italiano"}, {"ja", "日本語"},
        {"ka", "ქართული"}, {"nl", "Nederlands"}, {"no", "Norsk"}, {"pl", "Polski"},
        {"pt_BR", "Português (Brasil)"}, {"pt_PT", "Português (Portugal)"}, {"ru", "Русский"},
        {"sv", "Svenska"}, {"tr", "Türkçe"}, {"zh_CN", "中文 (简体)"}, {"zh_TW", "中文 (繁體)"}};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        if (code == names[i][0])
        {
            return names[i][1];
        }
    }
    return code;
}


// Build the list of languages found in the translations folder
void PreferencesBox::fillLanguageList()
{
    languagecodes.clear();
    languagelist->clearItems();

    languagecodes.push_back(FXString());
    languagelist->appendItem(_("System default"));
    languagecodes.push_back("en");
    languagelist->appendItem("English");

    std::vector<FXString> found;
    FXString localedir = xf_localedir();
    DIR* dir = localedir.empty() ? NULL : opendir(localedir.text());
    if (dir)
    {
        struct dirent* entry;
        while ((entry = readdir(dir)) != NULL)
        {
            if (entry->d_name[0] != '.' && FXString(entry->d_name) != "en" &&
                xf_existfile(localedir + "/" + entry->d_name + "/LC_MESSAGES/" PACKAGE ".mo"))
            {
                found.push_back(entry->d_name);
            }
        }
        closedir(dir);
    }
    std::sort(found.begin(), found.end());
    for (size_t i = 0; i < found.size(); i++)
    {
        languagecodes.push_back(found[i]);
        languagelist->appendItem(languageName(found[i]));
    }

    oldlanguage = xf_readlanguage();
    int current = 0;
    for (size_t i = 0; i < languagecodes.size(); i++)
    {
        if (languagecodes[i] == oldlanguage)
        {
            current = (int)i;
        }
    }
    languagelist->setNumVisible(FXMIN((int)languagecodes.size(), 12));
    languagelist->setCurrentItem(current);
}


// Select the list entry matching the current icon path
void PreferencesBox::selectIconTheme()
{
    FXString current = xf_realpath(iconpath->getText());
    iconthemelist->killSelection();
    iconthemelist->setCurrentItem(-1);
    for (size_t i = 0; i < iconthemepaths.size(); i++)
    {
        if (iconthemepaths[i] == current)
        {
            iconthemelist->setCurrentItem((int)i);
            iconthemelist->selectItem((int)i);
            return;
        }
    }
}


// Icon theme chosen from the list
long PreferencesBox::onCmdIconTheme(FXObject*, FXSelector, void*)
{
    int index = iconthemelist->getCurrentItem();
    if (index < 0 || index >= (int)iconthemepaths.size())
    {
        return 1;
    }

    iconpath->setText(iconthemepaths[index]);
    return 1;
}


void PreferencesBox::populateProgramChoices()
{
    std::vector<DesktopApplication> applications = xf_installedApplications();
    struct Tool
    {
        ProgramChoice* choice;
        const char* key;
        const char* mime;
        const char* defaultCommand;
        FXString* previous;
        FXbool editing;
    };
    Tool tools[] = {
        {txtviewer, "txtviewer", "text/plain", DEFAULT_TXTVIEWER, &oldtxtviewer, false},
        {txteditor, "txteditor", "text/plain", DEFAULT_TXTEDITOR, &oldtxteditor, false},
        {imgviewer, "imgviewer", "image/png", DEFAULT_IMGVIEWER, &oldimgviewer, false},
        {imgeditor, "imgeditor", "image/png", "", &oldimgeditor, true},
        {archiver, "archiver", "application/zip", DEFAULT_ARCHIVER, &oldarchiver, false},
        {pdfviewer, "pdfviewer", "application/pdf", DEFAULT_PDFVIEWER, &oldpdfviewer, false},
        {pdfeditor, "pdfeditor", "application/pdf", "", &oldpdfeditor, true},
        {audioplayer, "audioplayer", "audio/mpeg", DEFAULT_AUDIOPLAYER, &oldaudioplayer, false},
        {videoplayer, "videoplayer", "video/mp4", DEFAULT_VIDEOPLAYER, &oldvideoplayer, false},
        {filecomparator, "filecomparator", "", "", &oldfilecomparator, true},
        {xterm, "xterm", "", "", &oldxterm, false}
    };
    std::map<std::string, std::pair<FXString, FXString> > defaults;
    for (size_t i = 0; i < sizeof(tools) / sizeof(tools[0]); i++)
    {
        Tool& tool = tools[i];
        FXString label = _("Not configured");
        if (!tool.editing && *tool.mime)
        {
            std::string key(tool.mime);
            if (defaults.find(key) == defaults.end())
            {
                FXString application, error;
                querySystemDefaultApplication(tool.mime, application, error);
                defaults[key] = std::make_pair(application, error);
            }
            const std::pair<FXString, FXString>& result = defaults[key];
            if (!result.second.empty())
            {
                label = result.second;
            }
            else if (!result.first.empty())
            {
                label = result.first;
                for (size_t j = 0; j < applications.size(); j++)
                {
                    if (applications[j].id == result.first)
                    {
                        label = applications[j].name;
                        break;
                    }
                }
                label += _(" (system default)");
            }
        }
        else if (tool.choice == xterm)
        {
            FXString terminal = xf_terminalprogram(getApp());
            if (!terminal.empty())
            {
                label = _("Desktop default") + FXString(" (") + terminal + ")";
            }
        }
        tool.choice->addApplication(label, tool.defaultCommand);
        for (size_t j = 0; j < applications.size(); j++)
        {
            const DesktopApplication& application = applications[j];
            FXbool applicable = *tool.mime &&
                (FXString(";") + application.mimetypes).find(FXString(";") + tool.mime + ";") >= 0;
            if (tool.choice == xterm)
            {
                applicable = (FXString(";") + application.categories).find(";TerminalEmulator;") >= 0;
            }
            if (applicable)
            {
                tool.choice->addApplication(application.name, application.command);
            }
        }
        FXString command = getApp()->reg().readStringEntry("PROGS", tool.key, tool.defaultCommand);
        tool.choice->setText(command);
        *tool.previous = tool.choice->getText();
        tool.choice->setTipText(
            _("Choose a listed application or enter a command. Choices affect Swordfish only. "
              "MIME support identifies compatible applications, not proof that an app can edit. "
              "Remember exact file-type choices through Open With."));
    }
}

// Query the host XDG default application for a MIME type (read-only).
FXbool PreferencesBox::querySystemDefaultApplication(const FXString& mimetype, FXString& application,
                                                     FXString& error)
{
    application = FXString::null;
    error = FXString::null;
    if (mimetype.empty())
    {
        error = _("Unable to determine file type");
        return false;
    }
    std::map<FXString, FXString>::const_iterator entry = systemdefaults.find(mimetype);
    if (entry != systemdefaults.end())
    {
        application = entry->second;
        return true;
    }
    error = systemdefaultserror;
    return error.empty();
}


FXString PreferencesBox::associationEntryStatus(const AssociationEntry& entry)
{
    return entry.systemError.empty() ? associationApplicationStatus(entry.systemApplication) : entry.systemError;
}


FXString PreferencesBox::associationApplicationStatus(const FXString& application)
{
    return application.empty() ? _("Not configured") : application;
}


void PreferencesBox::applyPreferredToolDefaults(FXSettings& settings)
{
    const char* keys[] = {"txtviewer", "txteditor", "filecomparator", "imgeditor", "imgviewer",
                          "archiver", "pdfviewer", "pdfeditor", "audioplayer", "videoplayer", "xterm"};
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
    {
        settings.deleteEntry("PROGS", keys[i]);
    }
    settings.writeUnsignedEntry("OPTIONS", "program_mode", PROGRAM_MODE_SYSTEM_DEFAULTS);
}


void PreferencesBox::discardAssociationChanges(std::vector<AssociationOverride>& overrides, FXbool& restore)
{
    overrides.clear();
    restore = false;
}


void PreferencesBox::loadAssociations()
{
    if (!associationlist)
    {
        return;
    }
    FXint selected = associationlist->getCurrentItem();
    associationentries.clear();
    associationlist->clearItems();
    std::map<std::string, std::pair<FXString, FXString> > systemApplications;
    std::map<std::string, FXString> mimeTypes = hostExtensionMimeTypes();

    FXStringDict* filetypes = getApp()->reg().find("FILETYPES");
    if (filetypes)
    {
        for (int i = filetypes->first(); i < filetypes->size(); i = filetypes->next(i))
        {
            AssociationEntry entry;
            entry.extension = filetypes->key(i);
            if (!isExtensionAssociationKey(entry.extension))
            {
                continue;
            }
            entry.mimetype = FXString(filetypes->data(i)).section(';', 4).trim();
            associationentries.push_back(entry);
        }
    }

    FXStringDict* local = getApp()->reg().find("USER_ASSOCIATIONS");
    if (local)
    {
        for (int i = local->first(); i < local->size(); i = local->next(i))
        {
            FXString extension = local->key(i);
            if (!isExtensionAssociationKey(extension))
            {
                continue;
            }
            FXbool found = false;
            for (size_t j = 0; j < associationentries.size(); j++)
            {
                if (associationentries[j].extension == extension)
                {
                    found = true;
                    break;
                }
            }
            if (!found)
            {
                AssociationEntry entry;
                entry.extension = extension;
                entry.systemApplication = FXString::null;
                associationentries.push_back(entry);
            }
        }
    }

    for (size_t i = 0; i < associationentries.size(); i++)
    {
        AssociationEntry& entry = associationentries[i];
        std::map<std::string, FXString>::const_iterator type = mimeTypes.find(FXString(entry.extension).lower().text());
        if (type != mimeTypes.end())
        {
            entry.mimetype = type->second;
        }
        std::string mimeKey(entry.mimetype.text());
        std::map<std::string, std::pair<FXString, FXString> >::iterator cached = systemApplications.find(mimeKey);
        if (cached == systemApplications.end())
        {
            FXString application;
            FXString error;
            querySystemDefaultApplication(entry.mimetype, application, error);
            cached = systemApplications.insert(std::make_pair(
                mimeKey, std::make_pair(application, error))).first;
        }
        entry.systemApplication = cached->second.first;
        entry.systemError = cached->second.second;
        FXString localCommand;
        if (!restoreprogramsettings)
        {
            for (size_t j = 0; j < associationoverrides.size(); j++)
            {
                if (associationoverrides[j].extension == entry.extension)
                {
                    localCommand = associationoverrides[j].command;
                    break;
                }
            }
            if (localCommand.empty())
            {
                FXbool stagedForRow = false;
                for (size_t j = 0; j < associationoverrides.size(); j++)
                {
                    if (associationoverrides[j].extension == entry.extension)
                    {
                        stagedForRow = true;
                        break;
                    }
                }
                if (!stagedForRow)
                {
                    localCommand = getApp()->reg().readStringEntry("USER_ASSOCIATIONS",
                                                                    entry.extension.text(), "");
                }
            }
        }
        FXString label = entry.extension;
        if (!entry.mimetype.empty())
        {
            label += " (" + entry.mimetype + ")";
        }
        label += ": ";
        label += associationEntryStatus(entry);
        FXbool stagedReset = false;
        for (size_t j = 0; j < associationoverrides.size(); j++)
        {
            if (associationoverrides[j].extension == entry.extension && associationoverrides[j].command.empty())
            {
                stagedReset = true;
                break;
            }
        }
        if (restoreprogramsettings)
        {
            label += _(" [Will be cleared on Accept]");
        }
        else if (stagedReset)
        {
            label += _(" [Will use system default on Accept]");
        }
        else if (!localCommand.empty())
        {
            label += _(" [Local override]");
        }
        associationlist->appendItem(label);
    }

    if (!associationentries.empty())
    {
        selected = FXCLAMP(selected, 0, (FXint)associationentries.size() - 1);
        associationlist->setCurrentItem(selected);
        associationlist->selectItem(selected);
    }
    updateAssociationSelection();
}


void PreferencesBox::updateAssociationSelection()
{
    FXint selected = associationlist->getCurrentItem();
    if (selected < 0 || selected >= (FXint)associationentries.size())
    {
        associationcommand->setText(FXString::null);
        associationstatus->setText(_("Select a file type to view its system application."));
        return;
    }

    const AssociationEntry& entry = associationentries[selected];
    FXString localCommand;
    FXbool stagedForRow = false;
    for (size_t i = 0; i < associationoverrides.size(); i++)
    {
        if (associationoverrides[i].extension == entry.extension)
        {
            localCommand = associationoverrides[i].command;
            stagedForRow = true;
            break;
        }
    }
    if (localCommand.empty() && !stagedForRow && !restoreprogramsettings)
    {
        localCommand = getApp()->reg().readStringEntry("USER_ASSOCIATIONS", entry.extension.text(), "");
    }

    associationcommand->setText(localCommand.section(',', 0));
    FXString status = _("System default: ");
    status += associationEntryStatus(entry);
    if (restoreprogramsettings)
    {
        status += _(" | Local overrides will be cleared on Accept");
    }
    else if (stagedForRow && localCommand.empty())
    {
        status += _(" | Will use system default on Accept");
    }
    else
    {
        status += localCommand.empty() ? _(" | Using system default") : _(" | Local override");
    }
    associationstatus->setText(status);
}


void PreferencesBox::applyAssociationChanges(FXSettings& settings,
                                              const std::vector<AssociationOverride>& overrides,
                                              FXbool restore)
{
    if (restore)
    {
        const char* sections[] = {"USER_ASSOCIATIONS", "EDIT_ASSOCIATIONS"};
        for (size_t section = 0; section < sizeof(sections) / sizeof(sections[0]); section++)
        {
            FXStringDict* local = settings.find(sections[section]);
            if (local)
            {
                std::vector<FXString> keys;
                for (int i = local->first(); i < local->size(); i = local->next(i))
                {
                    keys.push_back(local->key(i));
                }
                for (size_t i = 0; i < keys.size(); i++)
                {
                    settings.deleteEntry(sections[section], keys[i].text());
                }
            }
        }
    }

    for (size_t i = 0; i < overrides.size(); i++)
    {
        FileDict::setUserCommand(settings, overrides[i].extension, overrides[i].command);
    }
}


long PreferencesBox::onCmdAssociationSelected(FXObject*, FXSelector, void*)
{
    updateAssociationSelection();
    return 1;
}


long PreferencesBox::onCmdAssociationApply(FXObject*, FXSelector, void*)
{
    FXint selected = associationlist->getCurrentItem();
    FXString command = associationcommand->getText().trim();
    if (selected < 0 || selected >= (FXint)associationentries.size() || command.empty())
    {
        return 1;
    }

    const FXString extension = associationentries[selected].extension;
    FXString userCommand = command + ",,";
    FXbool replaced = false;
    for (size_t i = 0; i < associationoverrides.size(); i++)
    {
        if (associationoverrides[i].extension == extension)
        {
            associationoverrides[i].command = userCommand;
            replaced = true;
            break;
        }
    }
    if (!replaced)
    {
        AssociationOverride entry;
        entry.extension = extension;
        entry.command = userCommand;
        associationoverrides.push_back(entry);
    }
    loadAssociations();
    return 1;
}


long PreferencesBox::onCmdAssociationReset(FXObject*, FXSelector, void*)
{
    FXint selected = associationlist->getCurrentItem();
    if (selected < 0 || selected >= (FXint)associationentries.size())
    {
        return 1;
    }

    const FXString extension = associationentries[selected].extension;
    FXbool replaced = false;
    for (size_t i = 0; i < associationoverrides.size(); i++)
    {
        if (associationoverrides[i].extension == extension)
        {
            associationoverrides[i].command = FXString::null;
            replaced = true;
            break;
        }
    }
    if (!replaced)
    {
        AssociationOverride entry;
        entry.extension = extension;
        entry.command = FXString::null;
        associationoverrides.push_back(entry);
    }
    associationcommand->setText(FXString::null);
    loadAssociations();
    return 1;
}


long PreferencesBox::onCmdRestoreProgramDefaults(FXObject*, FXSelector, void*)
{
    if (BOX_CLICKED_YES != MessageBox::question(
            this, BOX_YES_NO, _("Restore System Defaults"),
            _("This clears all local opening and editing associations and preferred tool overrides for Swordfish only. "
              "Your desktop's system application settings and other preferences are unchanged. Continue?")))
    {
        return 1;
    }

    restoreprogramsettings = true;
    associationoverrides.clear();
    txtviewer->setText(DEFAULT_TXTVIEWER);
    txteditor->setText(DEFAULT_TXTEDITOR);
    filecomparator->setText(DEFAULT_FILECOMPARATOR);
    imgeditor->setText(DEFAULT_IMGEDITOR);
    imgviewer->setText(DEFAULT_IMGVIEWER);
    archiver->setText(DEFAULT_ARCHIVER);
    pdfviewer->setText(DEFAULT_PDFVIEWER);
    pdfeditor->setText(FXString::null);
    audioplayer->setText(DEFAULT_AUDIOPLAYER);
    videoplayer->setText(DEFAULT_VIDEOPLAYER);
    xterm->setText(FXString::null);
    loadAssociations();
    return 1;
}


// Browse file system
long PreferencesBox::onCmdBrowse(FXObject* sender, FXSelector sel, void* ptr)
{
    FileDialog browse(this, _("Select an executable file"));
    const char* patterns[] =
    {
        _("All Files"), "*", NULL
    };

    browse.setFilename(ROOTDIR);
    browse.setPatternList(patterns);
    browse.setSelectMode(SELECT_FILE_EXISTING);
    if (browse.execute())
    {
        FXString path = browse.getFilename();

        switch (FXSELID(sel))
        {
        case ID_BROWSE_TXTVIEW:
            txtviewer->setText(path);
            break;

        case ID_BROWSE_TXTEDIT:
            txteditor->setText(path);
            break;

        case ID_BROWSE_FILECOMP:
            filecomparator->setText(path);
            break;

        case ID_BROWSE_IMGVIEW:
            imgviewer->setText(path);
            break;
        case ID_BROWSE_IMGEDIT:
            imgeditor->setText(path);
            break;

        case ID_BROWSE_ARCHIVER:
            archiver->setText(path);
            break;

        case ID_BROWSE_PDFVIEW:
            pdfviewer->setText(path);
            break;
        case ID_BROWSE_PDFEDIT:
            pdfeditor->setText(xf_quote(path) + " --draw");
            break;

        case ID_BROWSE_AUDIOPLAY:
            audioplayer->setText(path);
            break;

        case ID_BROWSE_VIDEOPLAY:
            videoplayer->setText(path);
            break;

        case ID_BROWSE_XTERM:
            xterm->setText(path);
            break;

        case ID_BROWSE_MOUNTCMD:
            mountcmd->setText(path);
            break;

        case ID_BROWSE_UMOUNTCMD:
            umountcmd->setText(path);
            break;
        }
    }
    return 1;
}


// Change normal font
long PreferencesBox::onCmdNormalFont(FXObject*, FXSelector, void*)
{
    FontDialog fontdlg(this, _("Change Normal Font"), DECOR_BORDER | DECOR_TITLE);
    FXFontDesc fontdesc;
    FXString fontspec;

    fontspec = getApp()->reg().readStringEntry("SETTINGS", "font", DEFAULT_NORMAL_FONT);
    FXFont* nfont = new FXFont(getApp(), fontspec);
    nfont->create();
    nfont->getFontDesc(fontdesc);

    fontdlg.setFontSelection(fontdesc);
    if (fontdlg.execute())
    {
        fontdlg.getFontSelection(fontdesc);
        nfont->setFontDesc(fontdesc);
        fontspec = nfont->getFont();
        normalfont->setText(fontspec);
    }

    delete nfont;
    return 1;
}


// Change text font
long PreferencesBox::onCmdTextFont(FXObject*, FXSelector, void*)
{
    FontDialog fontdlg(this, _("Change Text Font"), DECOR_BORDER | DECOR_TITLE);
    FXFontDesc fontdesc;
    FXString fontspec;

    fontspec = getApp()->reg().readStringEntry("SETTINGS", "textfont", DEFAULT_TEXT_FONT);
    FXFont* tfont = new FXFont(getApp(), fontspec);
    tfont->create();
    tfont->getFontDesc(fontdesc);
    fontdlg.setFontSelection(fontdesc);
    if (fontdlg.execute())
    {
        fontdlg.getFontSelection(fontdesc);
        tfont->setFontDesc(fontdesc);
        fontspec = tfont->getFont();
        textfont->setText(fontspec);
    }

    delete tfont;
    return 1;
}


// Change key bindings
long PreferencesBox::onCmdChangeKeyBindings(FXObject*, FXSelector, void*)
{
    FXString key, str;

    // String dictionary used to store global key bindings
    if (glbBindingsDict == NULL)
    {
        glbBindingsDict = new FXStringDict();
    }

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "go_back", "Ctrl-Backspace");
    str = _("Go to previous folder") + TAB + key;
    glbBindingsDict->insert("go_back", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "go_forward", "Shift-Backspace");
    str = _("Go to next folder") + TAB + key;
    glbBindingsDict->insert("go_forward", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "go_up", "Backspace");
    str = _("Go to parent folder") + TAB + key;
    glbBindingsDict->insert("go_up", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "go_home", "Ctrl-H");
    str = _("Go to home folder") + TAB + key;
    glbBindingsDict->insert("go_home", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_file", "Ctrl-N");
    str = _("Create new file") + TAB + key;
    glbBindingsDict->insert("new_file", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_folder", "F7");
    str = _("Create new folder") + TAB + key;
    glbBindingsDict->insert("new_folder", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "copy", "Ctrl-C");
    str = _("Copy to clipboard") + TAB + key;
    glbBindingsDict->insert("copy", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "cut", "Ctrl-X");
    str = _("Cut to clipboard") + TAB + key;
    glbBindingsDict->insert("cut", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "paste", "Ctrl-V");
    str = _("Paste from clipboard") + TAB + key;
    glbBindingsDict->insert("paste", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "big_icons", "F10");
    str = _("Big icon list") + TAB + key;
    glbBindingsDict->insert("big_icons", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "small_icons", "F11");
    str = _("Small icon list") + TAB + key;
    glbBindingsDict->insert("small_icons", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "detailed_file_list", "F12");
    str = _("Detailed file list") + TAB + key;
    glbBindingsDict->insert("detailed_file_list", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "open", "Ctrl-O");
    str = _("Open file") + TAB + key;
    glbBindingsDict->insert("open", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "quit", "Ctrl-Q");
    str = _("Quit application") + TAB + key;
    glbBindingsDict->insert("quit", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "select_all", "Ctrl-A");
    str = _("Select all") + TAB + key;
    glbBindingsDict->insert("select_all", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "deselect_all", "Ctrl-Shift-A");
    str = _("Deselect all") + TAB + key;
    glbBindingsDict->insert("deselect_all", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "invert_selection", "Ctrl-I");
    str = _("Invert selection") + TAB + key;
    glbBindingsDict->insert("invert_selection", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "help", "F1");
    str = _("Display help") + TAB + key;
    glbBindingsDict->insert("help", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "hidden_files", "Ctrl-F6");
    str = _("Toggle display hidden files") + TAB + key;
    glbBindingsDict->insert("hidden_files", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "thumbnails", "Ctrl-F7");
    str = _("Toggle display thumbnails") + TAB + key;
    glbBindingsDict->insert("thumbnails", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "go_work", "Shift-F2");
    str = _("Go to working folder") + TAB + key;
    glbBindingsDict->insert("go_work", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "close", "Ctrl-W");
    str = _("Close window") + TAB + key;
    glbBindingsDict->insert("close", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "search", "Ctrl-F");
    str = _("Search") + TAB + key;
    glbBindingsDict->insert("search", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "vert_panels", "Ctrl-Shift-F1");
    str = _("Vertical panels") + TAB + key;
    glbBindingsDict->insert("vert_panels", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "horz_panels", "Ctrl-Shift-F2");
    str = _("Horizontal panels") + TAB + key;
    glbBindingsDict->insert("horz_panels", str.text());

    // Key bindings specific to X File Explorer (Xfe)
    if (xfeBindingsDict == NULL)
    {
        xfeBindingsDict = new FXStringDict();
    }

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "refresh", "Ctrl-R");
    str = _("Refresh panels") + TAB + key;
    xfeBindingsDict->insert("refresh", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "undo", "Ctrl-Z");
    str = _("Undo") + TAB + key;
    xfeBindingsDict->insert("undo", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "redo", "Ctrl-Y");
    str = _("Redo") + TAB + key;
    xfeBindingsDict->insert("redo", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_symlink", "Ctrl-J");
    str = _("Create new symbolic link") + TAB + key;
    xfeBindingsDict->insert("new_symlink", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "properties", "F9");
    str = _("File properties") + TAB + key;
    xfeBindingsDict->insert("properties", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "dirpanel_places", "Ctrl-F9");
    str = _("Show places") + TAB + key;
    xfeBindingsDict->insert("dirpanel_places", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "dirpanel_tree", "Ctrl-F10");
    str = _("Show tree") + TAB + key;
    xfeBindingsDict->insert("dirpanel_tree", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "move_to_trash", "Del");
    str = _("Move files to trash") + TAB + key;
    xfeBindingsDict->insert("move_to_trash", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "restore_from_trash", "Alt-Del");
    str = _("Restore files from trash") + TAB + key;
    xfeBindingsDict->insert("restore_from_trash", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "delete", "Shift-Del");
    str = _("Delete files") + TAB + key;
    xfeBindingsDict->insert("delete", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "copy_names", "Ctrl-Shift-N");
    str = _("Copy file names to clipboard") + TAB + key;
    xfeBindingsDict->insert("copy_names", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_window", "F3");
    str = _("Create new window") + TAB + key;
    xfeBindingsDict->insert("new_window", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_root_window", "Shift-F3");
    str = _("Create new root window") + TAB + key;
    xfeBindingsDict->insert("new_root_window", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "execute_command", "Ctrl-E");
    str = _("Execute command") + TAB + key;
    xfeBindingsDict->insert("execute_command", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "terminal", "Ctrl-T");
    str = _("Launch terminal") + TAB + key;
    xfeBindingsDict->insert("terminal", str.text());

#if defined(linux)
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "connect_to_server", "Shift-F5");
    str = _("Connect to server (Linux only)") + TAB + key;
    xfeBindingsDict->insert("connect_to_server", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "mount", "Ctrl-M");
    str = _("Mount file system (Linux only)") + TAB + key;
    xfeBindingsDict->insert("mount", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "unmount", "Ctrl-U");
    str = _("Unmount file system (Linux only)") + TAB + key;
    xfeBindingsDict->insert("unmount", str.text());
#endif
    key = getApp()->reg().readStringEntry("KEYBINDINGS", "one_panel", "Alt-Shift-1");
    str = _("One panel mode") + TAB + key;
    xfeBindingsDict->insert("one_panel", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "tree_panel", "Alt-Shift-2");
    str = _("Folders and panel mode") + TAB + key;
    xfeBindingsDict->insert("tree_panel", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "two_panels", "Alt-Shift-3");
    str = _("Two panels mode") + TAB + key;
    xfeBindingsDict->insert("two_panels", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "tree_two_panels", "Alt-Shift-4");
    str = _("Folders and two panels mode") + TAB + key;
    xfeBindingsDict->insert("tree_two_panels", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "clear_address", "Ctrl-L");
    str = _("Edit Path") + TAB + key;
    xfeBindingsDict->insert("clear_address", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "rename", "F2");
    str = _("Rename files") + TAB + key;
    xfeBindingsDict->insert("rename", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "copy_to", "F5");
    str = _("Copy files to location") + TAB + key;
    xfeBindingsDict->insert("copy_to", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "move_to", "F6");
    str = _("Move files to location") + TAB + key;
    xfeBindingsDict->insert("move_to", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "symlink_to", "Ctrl-S");
    str = _("Symlink files to location") + TAB + key;
    xfeBindingsDict->insert("symlink_to", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "add_bookmark", "Ctrl-B");
    str = _("Add bookmark") + TAB + key;
    xfeBindingsDict->insert("add_bookmark", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "synchronize_panels", "Ctrl-Shift-Y");
    str = _("Synchronize panels") + TAB + key;
    xfeBindingsDict->insert("synchronize_panels", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "switch_panels", "Ctrl-K");
    str = _("Switch panels") + TAB + key;
    xfeBindingsDict->insert("switch_panels", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "go_to_trash", "Alt-Shift-T");
    str = _("Go to trash can") + TAB + key;
    xfeBindingsDict->insert("go_to_trash", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "empty_trash_can", "Ctrl-Del");
    str = _("Empty trash can") + TAB + key;
    xfeBindingsDict->insert("empty_trash_can", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "view", "Shift-F4");
    str = _("View") + TAB + key;
    xfeBindingsDict->insert("view", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "edit", "F4");
    str = _("Edit") + TAB + key;
    xfeBindingsDict->insert("edit", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "compare", "F8");
    str = _("Compare") + TAB + key;
    xfeBindingsDict->insert("compare", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "hidden_dirs", "Ctrl-F5");
    str = _("Toggle display hidden folders") + TAB + key;
    xfeBindingsDict->insert("hidden_dirs", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "filter", "Ctrl-D");
    str = _("Filter files") + TAB + key;
    xfeBindingsDict->insert("filter", str.text());

    key = getApp()->reg().readStringEntry("KEYBINDINGS", "new_tab", "Shift-F1");
    str = _("New tab") + TAB + key;
    xfeBindingsDict->insert("new_tab", str.text());

    // Display the key bindings dialog box
    if (bindingsbox == NULL)
    {
        bindingsbox = new KeyBindingsBox(this, glbBindingsDict, xfeBindingsDict);
    }

    bindingsbox->execute(PLACEMENT_OWNER);

    return 1;
}


// Restore default key bindings
long PreferencesBox::onCmdRestoreKeyBindings(FXObject*, FXSelector, void*)
{
    // Confirmation message
    FXString message =
        _("Do you really want to restore the default key bindings?\n\nAll your customizations will be lost!");
    MessageBox box(this, _("Restore default key bindings"), message, bigkeybindingsicon,
                   BOX_OK_CANCEL | DECOR_TITLE | DECOR_BORDER);

    if (box.execute(PLACEMENT_CURSOR) != BOX_CLICKED_OK)
    {
        return 0;
    }

    // Write default key bindings to the registry

    // Global key bindings
    getApp()->reg().writeStringEntry("KEYBINDINGS", "go_back", "Ctrl-Backspace");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "go_forward", "Shift-Backspace");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "go_up", "Backspace");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "go_home", "Ctrl-H");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "new_file", "Ctrl-N");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "new_folder", "F7");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "copy", "Ctrl-C");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "cut", "Ctrl-X");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "paste", "Ctrl-V");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "big_icons", "F10");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "small_icons", "F11");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "detailed_file_list", "F12");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "open", "Ctrl-O");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "quit", "Ctrl-Q");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "select_all", "Ctrl-A");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "deselect_all", "Ctrl-Shift-A");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "invert_selection", "Ctrl-I");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "help", "F1");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "hidden_files", "Ctrl-F6");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "thumbnails", "Ctrl-F7");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "go_work", "Shift-F2");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "close", "Ctrl-W");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "search", "Ctrl-F");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "vert_panels", "Ctrl-Shift-F1");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "horz_panels", "Ctrl-Shift-F2");

    // Key bindings specific to X File Explorer (Xfe)
    getApp()->reg().writeStringEntry("KEYBINDINGS", "refresh", "Ctrl-R");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "undo", "Ctrl-Z");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "redo", "Ctrl-Y");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "new_symlink", "Ctrl-J");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "properties", "F9");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "dirpanel_places", "Ctrl-F9");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "dirpanel_tree", "Ctrl-F10");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "move_to_trash", "Del");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "restore_from_trash", "Alt-Del");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "delete", "Shift-Del");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "new_window", "F3");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "new_root_window", "Shift-F3");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "execute_command", "Ctrl-E");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "terminal", "Ctrl-T");
#if defined(linux)
    getApp()->reg().writeStringEntry("KEYBINDINGS", "connect_to_server", "Shift-F5");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "mount", "Ctrl-M");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "unmount", "Ctrl-U");
#endif
    getApp()->reg().writeStringEntry("KEYBINDINGS", "one_panel", "Alt-Shift-1");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "tree_panel", "Alt-Shift-2");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "two_panels", "Alt-Shift-3");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "tree_two_panels", "Alt-Shift-4");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "clear_address", "Ctrl-L");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "rename", "F2");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "copy_to", "F5");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "copy_names", "Ctrl-Shift-N");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "move_to", "F6");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "symlink_to", "Ctrl-S");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "add_bookmark", "Ctrl-B");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "synchronize_panels", "Ctrl-Shift-Y");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "switch_panels", "Ctrl-K");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "go_to_trash", "Alt-Shift-T");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "empty_trash_can", "Ctrl-Del");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "view", "Shift-F4");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "edit", "F4");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "compare", "F8");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "hidden_dirs", "Ctrl-F5");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "filter", "Ctrl-D");
    getApp()->reg().writeStringEntry("KEYBINDINGS", "new_tab", "Shift-F1");

    // Finally, update the registry
    getApp()->reg().write();

    // Ask the user if he wants to restart Xfe
    if (BOX_CLICKED_CANCEL != MessageBox::question(this, BOX_OK_CANCEL, _("Restart"),
                              _("Key bindings will be changed after restart.\nRestart Swordfish now?")))
    {
        mainWindow->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_RESTART), NULL);
    }

    return 1;
}


// Accept button pressed
void PreferencesBox::storePaneColumns()
{
    paneColumns[selectedColumnPane].assign(idCol, idCol + nbCols);
    storePaneWidths();
}

void PreferencesBox::storePaneWidths()
{
    if (paneAutoWidths[selectedWidthPane] != autoColumnWidths->getCheck())
        paneWidthChanges[selectedWidthPane] = true;
    paneAutoWidths[selectedWidthPane] = autoColumnWidths->getCheck();
    for (FXuint column = 0; column < NMAX_COLS + 2; ++column)
    {
        if (!columnWidths[column]->shown()) continue;
        FXint size = columnWidths[column]->getValue();
        if (size != paneManualWidths[selectedWidthPane][column]) paneWidthChanges[selectedWidthPane] = true;
        paneManualWidths[selectedWidthPane][column] = size;
    }
}

void PreferencesBox::loadPaneColumns()
{
    nbCols = paneColumns[selectedColumnPane].size();
    for (FXuint i = 0; i < nbCols; ++i) idCol[i] = paneColumns[selectedColumnPane][i];
    FXCheckButton* checks[] = {sizecol, typecol, extcol, datecol, usercol, groupcol, permscol, linkcol};
    for (FXuint i = 0; i < ARRAYNUMBER(checks); ++i)
    {
        FXbool visible = false;
        for (FXuint id : paneColumns[selectedColumnPane])
            if (id == FileList::ID_COL_SIZE + i) visible = true;
        checks[i]->setCheck(visible);
    }
    listcol->clearItems();
    for (FXuint id : paneColumns[selectedColumnPane]) listcol->appendItem(getHeaderName(id));
    listcol->disableItem(0);
    if (nbCols > 1) listcol->selectItem(1);
    loadPaneWidths();
}

void PreferencesBox::loadPaneWidths()
{
    FXbool trash = selectedWidthPane == 2;
    autoColumnWidths->setCheck(paneAutoWidths[selectedWidthPane]);
    columnWidthsNote->setText(trash ?
                              _("Clear automatic fitting to edit widths.\nChanges apply the next time a panel opens Trash.") :
                              _("Clear automatic fitting to edit widths.\nChanges affect only new tabs in this panel."));
    for (FXuint column = 0; column < NMAX_COLS + 2; ++column)
    {
        FXuint id = FileList::ID_COL_NAME + column;
        FXbool trashColumn = id == FileList::ID_COL_NAME || id == FileList::ID_COL_SIZE || id == FileList::ID_COL_TYPE ||
                             id == FileList::ID_COL_ORIGPATH || id == FileList::ID_COL_DELDATE;
        FXbool visible = trash ? trashColumn : column < NMAX_COLS;
        if (visible)
        {
            columnWidthLabels[column]->show();
            columnWidths[column]->show();
        }
        else
        {
            columnWidthLabels[column]->hide();
            columnWidths[column]->hide();
        }
        columnWidths[column]->setValue(paneManualWidths[selectedWidthPane][column]);
    }
    columnWidths[0]->getParent()->recalc();
    onUpdColumnWidths(NULL, 0, NULL);
}

void PreferencesBox::resetPaneColumns()
{
    XFileExplorer* explorer = static_cast<XFileExplorer*>(mainWindow);
    paneColumns[0] = explorer->getLeftPanel()->getList()->getColumnLayout();
    paneColumns[1] = explorer->getRightPanel()->getList()->getColumnLayout();
    FileList* lists[] = {explorer->getLeftPanel()->getList(), explorer->getRightPanel()->getList()};
    for (FXuint pane = 0; pane < 3; ++pane)
    {
        paneWidthChanges[pane] = false;
        // Show the saved defaults, not widths adjusted in the current tab
        FileList::ColumnSizing defaults = pane < 2 ? lists[pane]->defaultColumnSizing() :
                                          FileList::trashColumnSizing(getApp()->reg());
        paneAutoWidths[pane] = defaults.mode != FileList::ColumnSizing::MANUAL;
        for (FXuint column = 0; column < NMAX_COLS + 2; ++column)
        {
            auto width = defaults.widths.find(FileList::ID_COL_NAME + column);
            paneManualWidths[pane][column] = width != defaults.widths.end() ? static_cast<FXint>(width->second) : 120;
        }
    }
    selectedColumnPane = explorer->getCurrentPanel() == explorer->getRightPanel() ? 1 : 0;
    selectedWidthPane = selectedColumnPane;
    columnPane->setCurrentItem(selectedColumnPane);
    widthPane->setCurrentItem(selectedWidthPane);
    loadPaneColumns();
}

long PreferencesBox::onCmdColumnPane(FXObject* sender, FXSelector, void*)
{
    FXint pane = sender == widthPane ? widthPane->getCurrentItem() : columnPane->getCurrentItem();
    storePaneColumns();
    selectedWidthPane = pane;
    widthPane->setCurrentItem(selectedWidthPane);
    // Trash has fixed columns, so it only changes the width selection
    if (pane < 2)
    {
        selectedColumnPane = pane;
        columnPane->setCurrentItem(selectedColumnPane);
        loadPaneColumns();
    }
    else loadPaneWidths();
    return 1;
}

long PreferencesBox::onUpdColumnWidths(FXObject*, FXSelector, void*)
{
    FXbool automatic = autoColumnWidths->getCheck();
    FXColor ink = automatic ? themeBlend(DialogColors::field, DialogColors::text, 0.55) : DialogColors::text;
    FXColor edge = automatic ? ink : DialogColors::outline;
    for (FXuint column = 0; column < NMAX_COLS + 2; ++column)
    {
        if (!automatic) columnWidths[column]->enable();
        else columnWidths[column]->disable();
        columnWidths[column]->setTextColor(ink);
        columnWidths[column]->setUpArrowColor(ink);
        columnWidths[column]->setDownArrowColor(ink);
        for (FXWindow* child = columnWidths[column]->getFirst(); child; child = child->getNext())
            if (FXFrame* frame = dynamic_cast<FXFrame*>(child)) frame->setBorderColor(edge);
    }
    return 1;
}

long PreferencesBox::onCmdColumnWidths(FXObject*, FXSelector, void*)
{
    paneWidthChanges[selectedWidthPane] = true;
    return onUpdColumnWidths(NULL, 0, NULL);
}

long PreferencesBox::onCmdAccept(FXObject* sender, FXSelector sel, void* ptr)
{
    FXbool restart_theme = false;
    FXbool restart_smoothscroll = false;
    FXbool restart_scrollbarsize = false;
    FXbool restart_showpathlink = false;
    FXbool restart_normalfont = false;
    FXbool restart_textfont = false;
    FXbool restart_uidpi = false;
    FXbool restart_dirpanel_mode = false;
    FXbool restart_diropen = false;
    FXbool restart_fileopen = false;
    FXbool restart_relativeresize = false;
    FXbool restart_alwaysshowtabbar = false;
    FXbool restart_filetooltips = false;
    FXbool restart_automount = false;

    SystemIntegration::Selection integrationSelection;
    integrationSelection.desktopShortcut = integrationDesktop->getCheck();
    integrationSelection.applicationsMenu = integrationMenu->getCheck();
    integrationSelection.commandSymlink = integrationCommand->getCheck();
    const FXint destinationIndex = integrationDestination->getCurrentItem();
    if (destinationIndex >= 0 && (size_t)destinationIndex < integrationCommandPaths.size())
    {
        integrationSelection.commandPath = integrationCommandPaths[destinationIndex];
    }
    const bool integrationChanged =
        integrationSelection.desktopShortcut != integrationInitialSelection.desktopShortcut ||
        integrationSelection.applicationsMenu != integrationInitialSelection.applicationsMenu ||
        integrationSelection.commandSymlink != integrationInitialSelection.commandSymlink ||
        (integrationSelection.commandSymlink &&
         integrationSelection.commandPath != integrationInitialSelection.commandPath);
    if (integrationChanged)
    {
        if (integrationSelection.commandSymlink && integrationSelection.commandPath.empty())
        {
            MessageBox::error(this, BOX_OK, _("System Integration Error"),
                              _("No usable command destination is available in the host PATH. PATH will not be modified."));
            return 0;
        }
        if (integrationSelection.commandSymlink || !integrationPreviousCommand.empty())
        {
            FXString details;
            if (!integrationPreviousCommand.empty() &&
                (!integrationSelection.commandSymlink ||
                 integrationSelection.commandPath != integrationPreviousCommand))
            {
                const SystemIntegration::CommandDestination previous =
                    SystemIntegration::commandDestinationInfo(integrationPreviousCommand);
                details += FXString(_("Remove managed command link:\n")) + integrationPreviousCommand.c_str();
                details += previous.shared ? _(" — shared") : _(" — your account");
                details += previous.requiresAuthorization ? _("; administrator authorization required\n\n") :
                                                             _("; no administrator authorization\n\n");
            }
            if (integrationSelection.commandSymlink)
            {
                details += FXString(_("Create/keep command link:\n")) + integrationDestination->getText() + "\n\n";
            }
            details += _("Shared locations make this command available to other users. Protected link creation/removal\n"
                         "requires explicit system authorization to run the bundled/installed command-link helper;\n"
                         "no password is collected by Swordfish.\n"
                         "PATH is never changed. Continue?");
            if (BOX_CLICKED_YES != MessageBox::question(this, BOX_YES_NO, _("Confirm Command Integration"),
                                                        "%s", details.text()))
            {
                return 0;
            }
        }
        std::string integrationError;
        std::string integrationWarning;
        if (!SystemIntegration::applySelection(integrationSelection, integrationError, integrationWarning))
        {
            MessageBox::error(this, BOX_OK, _("System Integration Error"), "%s", integrationError.c_str());
            return 0;
        }
        integrationInitialSelection = integrationSelection;
        integrationPreviousCommand = integrationSelection.commandSymlink ? integrationSelection.commandPath : "";
        if (!integrationWarning.empty())
        {
            MessageBox::warning(this, BOX_OK, _("System Integration"), "%s", integrationWarning.c_str());
        }
    }

    oldtimeformat = timeformat->getText();
    oldcopysuffix = copysuffix->getText();

    if (iconpath->getText() == "")
    {
        iconpath->setText(oldiconpath);
    }

    // Icon path has changed
    if (oldiconpath != iconpath->getText())
    {
        setIconThemePath(getApp()->reg(), iconpath->getText());
        getApp()->reg().write();
        restart_theme = true;
    }

    // Log level applies immediately, no restart needed
    const FXuint newLogLevel = (FXuint)loglevellist->getCurrentItem();
    const FXuint oldLogLevel = getApp()->reg().readUnsignedEntry("OPTIONS", "log_level", APP_LOG_LEVEL_NORMAL);
    if (newLogLevel != oldLogLevel)
    {
        appLog(APP_LOG_SETTINGS, "log-level-changed",
               "from=" + FXStringVal(oldLogLevel) + " to=" + FXStringVal(newLogLevel));
        appLogSetLevel(newLogLevel);
        getApp()->reg().writeUnsignedEntry("OPTIONS", "log_level", newLogLevel);
    }

    // Folder size display mode applies immediately, no restart needed
    if ((FXuint)foldersizelist->getCurrentItem() != FileList::getFolderSizeMode(getApp()))
    {
        FileList::setFolderSizeMode(getApp(), foldersizelist->getCurrentItem());
    }

    if (iconthumbnails->getCheck() != (FXbool)getApp()->reg().readUnsignedEntry("OPTIONS", "icon_thumbnails", true))
    {
        FileList::setIconThumbnails(getApp(), iconthumbnails->getCheck());
    }

    // Language has changed
    int langindex = languagelist->getCurrentItem();
    if (langindex >= 0 && langindex < (int)languagecodes.size() && languagecodes[langindex] != oldlanguage)
    {
        xf_writelanguage(languagecodes[langindex]);
        appLog(APP_LOG_SETTINGS, "language-changed", "language=\"" + languagecodes[langindex] + "\"");
        oldlanguage = languagecodes[langindex];
        restart_theme = true;
    }

    // Normal font has changed
    if (oldnormalfont != normalfont->getText())
    {
        getApp()->reg().writeStringEntry("SETTINGS", "font", normalfont->getText().text());
        getApp()->reg().write();
        restart_normalfont = true;
    }

    // Text font has changed
    if (oldtextfont != textfont->getText())
    {
        getApp()->reg().writeStringEntry("SETTINGS", "textfont", textfont->getText().text());
        getApp()->reg().write();
        restart_textfont = true;
    }

    // Preferred tools are independent of file-type associations. Changing one must not rewrite FILETYPES.
    if (restoreprogramsettings)
    {
        applyPreferredToolDefaults(getApp()->reg());
    }
    else
    {
        if (oldtxtviewer != txtviewer->getText())
            getApp()->reg().writeStringEntry("PROGS", "txtviewer", txtviewer->getText().text());
        if (oldtxteditor != txteditor->getText())
            getApp()->reg().writeStringEntry("PROGS", "txteditor", txteditor->getText().text());
        if (oldfilecomparator != filecomparator->getText())
            getApp()->reg().writeStringEntry("PROGS", "filecomparator", filecomparator->getText().text());
        if (oldimgeditor != imgeditor->getText())
            getApp()->reg().writeStringEntry("PROGS", "imgeditor", imgeditor->getText().text());
        if (oldimgviewer != imgviewer->getText())
            getApp()->reg().writeStringEntry("PROGS", "imgviewer", imgviewer->getText().text());
        if (oldarchiver != archiver->getText())
            getApp()->reg().writeStringEntry("PROGS", "archiver", archiver->getText().text());
        if (oldpdfviewer != pdfviewer->getText())
            getApp()->reg().writeStringEntry("PROGS", "pdfviewer", pdfviewer->getText().text());
        if (oldpdfeditor != pdfeditor->getText())
            getApp()->reg().writeStringEntry("PROGS", "pdfeditor", pdfeditor->getText().text());
        if (oldaudioplayer != audioplayer->getText())
            getApp()->reg().writeStringEntry("PROGS", "audioplayer", audioplayer->getText().text());
        if (oldvideoplayer != videoplayer->getText())
            getApp()->reg().writeStringEntry("PROGS", "videoplayer", videoplayer->getText().text());
    }

    // Terminal has changed
    if (!restoreprogramsettings && oldxterm != xterm->getText())
    {
        getApp()->reg().writeStringEntry("PROGS", "xterm", xterm->getText().text());
    }

    // Mount command has changed
    if (oldmountcmd != mountcmd->getText())
    {
        getApp()->reg().writeStringEntry("PROGS", "mount", mountcmd->getText().text());
    }

    // Unmount command has changed
    if (oldumountcmd != umountcmd->getText())
    {
        getApp()->reg().writeStringEntry("PROGS", "unmount", umountcmd->getText().text());
    }

    getApp()->reg().writeUnsignedEntry("OPTIONS", "auto_save_layout", autosave->getCheck());
    getApp()->reg().writeUnsignedEntry("SETTINGS", "save_win_pos", savewinpos->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "use_trash_can", trashcan->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "view_archives_as_folders", archivefolders->getCheck());
    FXuint archiveMask = 0;
    for (FXuint i = 0; i < ARRAYNUMBER(archiveformats); ++i)
        if (archiveformats[i]->getCheck()) archiveMask |= 1U << i;
    getApp()->reg().writeUnsignedEntry("OPTIONS", "archive_folder_formats", archiveMask);
    {
        // Panels showing contents of an archive that no longer opens as a folder go back to the folder that
        // holds the archive
        XFileExplorer* explorer = static_cast<XFileExplorer*>(mainWindow);
        FilePanel* panels[] = {explorer->getLeftPanel(), explorer->getRightPanel()};
        FXString realFolders[2];
        for (FXuint i = 0; i < 2; ++i)
            if (panels[i] && ArchiveDirectory::handles(panels[i]->getDirectory()))
                realFolders[i] = ArchiveDirectory::realFolder(panels[i]->getDirectory());
        ArchiveDirectory::setEnabled(archivefolders->getCheck());
        ArchiveDirectory::setFormats(archiveMask);
        for (FXuint i = 0; i < 2; ++i)
        {
            if (!realFolders[i].empty() && !ArchiveDirectory::handles(panels[i]->getDirectory()))
            {
                panels[i]->setDirectory(realFolders[i]);
                panels[i]->updatePath();
            }
        }
    }
    getApp()->reg().writeUnsignedEntry("OPTIONS", "use_trash_bypass", trashbypass->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "ask_before_copy", ask->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "verify_copy", verify_copy->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", (FXuint)intermediatelist->getCurrentItem());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "backup_on_start", backuponstart->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "backup_keep", (FXuint)backupkeep->getValue());
    getApp()->reg().writeStringEntry("SETTINGS", "time_format", timeformat->getText().text());
    getApp()->reg().writeStringEntry("OPTIONS", "copysuffix", copysuffix->getText().text());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "copysuffix_pos", copysuffix_pos);
    getApp()->reg().writeUnsignedEntry("OPTIONS", "confirm_trash", trashmv->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "confirm_delete", del->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "confirm_properties", properties->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "confirm_delete_emptydir", del_emptydir->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", overwrite->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "confirm_execute", exec->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "confirm_drag_and_drop", dnd->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "folder_warn", folder_warning->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "preserve_date_warn", preserve_date_warning->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "startdir_mode", startdirmode - ID_START_HOMEDIR);
    getApp()->reg().writeUnsignedEntry("OPTIONS", "newtabdir_mode", newtabdirmode - ID_NEWTAB_HOMEDIR);
    getApp()->reg().writeUnsignedEntry("OPTIONS", "root_warn", root_warning->getCheck());
#if defined(linux) && defined(XFE_AUTOMOUNTER)
    getApp()->reg().writeUnsignedEntry("OPTIONS", "automount", automountbutton->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "automount_open", autoopenbutton->getCheck());
#endif
    getApp()->reg().writeUnsignedEntry("OPTIONS", "root_mode", rootmode->getCheck());
    FXString settingDetails;
    settingDetails.format("root_mode=%u dirpanel_mode=%u",
                          static_cast<FXuint>(rootmode->getCheck()), dirpanel_mode);
    appLog(APP_LOG_SETTINGS, "preferences-saved", settingDetails);
    getApp()->reg().writeStringEntry("OPTIONS", "sudo_cmd", sudocmd->getText().text());
    getApp()->reg().writeStringEntry("OPTIONS", "su_cmd", sucmd->getText().text());
#ifdef STARTUP_NOTIFICATION
    getApp()->reg().writeUnsignedEntry("OPTIONS", "use_startup_notification", usesn->getCheck());
#endif
    getApp()->reg().writeUnsignedEntry("OPTIONS", "script_action", script_action);
    getApp()->reg().writeUnsignedEntry("OPTIONS", "no_script", script_action == 2);
    getApp()->reg().writeUnsignedEntry("OPTIONS", "confirm_execute", script_action == 1);
#if defined(linux)
    getApp()->reg().writeUnsignedEntry("OPTIONS", "mount_warn", mountwarn->getCheck());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "mount_timeout", mounttimeout->getValue());
    getApp()->reg().writeUnsignedEntry("OPTIONS", "mount_messages", show_mount->getCheck());
#endif
    getApp()->reg().writeUnsignedEntry("OPTIONS", "dirpanel_mode", dirpanel_mode);
    getApp()->reg().writeUnsignedEntry("OPTIONS", "dirpanel_list_startup", dirpanel_list_startup);

    // Smooth scrolling
    getApp()->reg().writeUnsignedEntry("SETTINGS", "smooth_scroll", scroll->getCheck());
    if (scroll->getCheck() != smoothscroll_prev)
    {
        getApp()->reg().write();
        restart_smoothscroll = true;
    }

    // Scrollbar size
    if (getApp()->getScrollBarSize() != scrollbarsize_prev)
    {
        getApp()->reg().write();
        restart_scrollbarsize = true;
    }

    // Define hilite and shadow from basecolor
    getApp()->reg().writeColorEntry("SETTINGS", "hilitecolor", makeHiliteColorGradient(currTheme.color[0]));
    getApp()->reg().writeColorEntry("SETTINGS", "shadowcolor", makeShadowColorGradient(currTheme.color[0]));

    getApp()->reg().write();

    // Single click navigation
    FXuint single_click;
    if (diropen->getCheck() && fileopen->getCheck())
    {
        single_click = SINGLE_CLICK_DIR_FILE;
    }
    else if (diropen->getCheck() && !fileopen->getCheck())
    {
        single_click = SINGLE_CLICK_DIR;
    }
    else
    {
        single_click = SINGLE_CLICK_NONE;
    }

    if (single_click == SINGLE_CLICK_DIR_FILE)
    {
        ((XFileExplorer*)mainWindow)->setDefaultCursor(getApp()->getDefaultCursor(DEF_HAND_CURSOR));
    }
    else
    {
        ((XFileExplorer*)mainWindow)->setDefaultCursor(getApp()->getDefaultCursor(DEF_ARROW_CURSOR));
    }
    getApp()->reg().writeUnsignedEntry("SETTINGS", "single_click", (FXuint)single_click);
    if (diropen_prev != diropen->getCheck())
    {
        restart_diropen = true;
    }
    if (fileopen_prev != fileopen->getCheck())
    {
        restart_fileopen = true;
    }

    // File tooltips
    getApp()->reg().writeUnsignedEntry("SETTINGS", "file_tooltips", (FXuint)filetooltips->getCheck());
    if (filetooltips_prev != filetooltips->getCheck())
    {
        restart_filetooltips = true;
    }

    // Relative resize
    getApp()->reg().writeUnsignedEntry("SETTINGS", "relative_resize", (FXuint)relativeresize->getCheck());
    if (relativeresize_prev != relativeresize->getCheck())
    {
        restart_relativeresize = true;
    }

    // Always show tab bar
    getApp()->reg().writeUnsignedEntry("OPTIONS", "always_show_tabbar", (FXuint)alwaysshowtabbar->getCheck());
    if (alwaysshowtabbar_prev != alwaysshowtabbar->getCheck())
    {
        restart_alwaysshowtabbar = true;
    }

    // Restore tabs
    getApp()->reg().writeUnsignedEntry("OPTIONS", "restore_tabs", (FXuint)restoretabs->getCheck());

    // Address bar mode
    FXbool show_pathlink = addressbarmode == 1;
    getApp()->reg().writeUnsignedEntry("SETTINGS", "show_pathlinker", show_pathlink);
    if (show_pathlink != show_pathlink_prev)
    {
        // A new default replaces both panels' address bar switch choices
        getApp()->reg().deleteEntry("LEFT PANEL", "show_pathlinker");
        getApp()->reg().deleteEntry("RIGHT PANEL", "show_pathlinker");
        getApp()->reg().write();
        restart_showpathlink = true;
    }

    if (!saveCustomThemes(Themes))
    {
        MessageBox::error(this, BOX_OK, _("Preferences"),
                          _("The custom theme library could not be written completely. Check the library and try again."));
        return 1;
    }
    for (FXuint i = numDefaultThemes; i < Themes.size(); ++i)
    {
        Themes[i].assetRoot = FXPath::directory(themeLibraryFiles[Themes[i].name]);
        Themes[i] = Themes[i].libraryReference();
    }
    FXint selectedTheme = themesList->getCurrentItem();
    if (selectedTheme >= numDefaultThemes && selectedTheme < static_cast<FXint>(Themes.size()) &&
        currTheme.name == Themes[selectedTheme].name)
        currTheme.assetRoot = Themes[selectedTheme].assetRoot;

    // Theme has changed
    if (currTheme != Themes[0])
    {
        if (!currTheme.writeActive(getApp()->reg()))
        {
            MessageBox::error(this, BOX_OK, _("Preferences"),
                              _("The active theme properties are too large to save safely."));
            return 1;
        }
        getApp()->reg().writeStringEntry("SETTINGS", "theme_name",
            selectedTheme >= numDefaultThemes ? currTheme.name.text() : "");
    }

    // UI DPI
    uidpi = spindpi->getValue();
    if (uidpi != uidpi_prev)
    {
        getApp()->reg().writeUnsignedEntry("SETTINGS", "screenres", uidpi);
        getApp()->reg().write();
        restart_uidpi = true;
    }

    // Custom toolbar icon size and labels
    if (customtoolbariconsize != xf_toolbariconsize(getApp(), "customtoolbariconsize") ||
        customtoolbarstyle != getApp()->reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 0))
    {
        getApp()->reg().writeIntEntry("SETTINGS", "customtoolbariconsize", customtoolbariconsize);
        getApp()->reg().writeUnsignedEntry("SETTINGS", "customtoolbarstyle", customtoolbarstyle);
        CustomActionsUI* customactions = static_cast<XFileExplorer*>(mainWindow)->getCustomActions();
        if (customactions)
        {
            customactions->refreshToolbarIcons();
        }
    }

    if (maintoolbariconsize != xf_toolbariconsize(getApp(), "maintoolbariconsize"))
    {
        getApp()->reg().writeIntEntry("SETTINGS", "maintoolbariconsize", maintoolbariconsize);
        static_cast<XFileExplorer*>(mainWindow)->setMainToolbarIconSize(maintoolbariconsize);
    }
    if (filepaneliconsize != xf_toolbariconsize(getApp(), "filepaneliconsize"))
    {
        getApp()->reg().writeIntEntry("SETTINGS", "filepaneliconsize", filepaneliconsize);
        getApp()->reg().writeIntEntry("SETTINGS", "filepaneldetailiconsize", filepaneliconsize);
        FileList::refreshIconSizes(getApp());
    }
    // The Thumbnails view has its own size setting, independent of the icon size, and it applies to every
    // pane's list (owner's specification)
    static_cast<XFileExplorer*>(mainWindow)->getCurrentPanel()->getList()->setThumbnailSize(thumbnailsize);
    if (treepaniconsize != xf_toolbariconsize(getApp(), "treepaniconsize"))
    {
        getApp()->reg().writeIntEntry("SETTINGS", "treepaniconsize", treepaniconsize);
        static_cast<XFileExplorer*>(mainWindow)->getDirPanel()->setIconSize(treepaniconsize);
    }

    if (dirpanel_mode != dirpanel_mode_prev)
    {
        restart_dirpanel_mode = true;
    }

    storePaneColumns();
    XFileExplorer* explorer = static_cast<XFileExplorer*>(mainWindow);
    explorer->getLeftPanel()->getList()->setColumnLayout(paneColumns[0]);
    explorer->getRightPanel()->getList()->setColumnLayout(paneColumns[1]);
    FileList* columnLists[] = {explorer->getLeftPanel()->getList(), explorer->getRightPanel()->getList()};
    for (FXuint pane = 0; pane < 2; ++pane)
    {
        const char* section = columnLists[pane]->columnSettingsSection.text();
        if (!paneWidthChanges[pane]) continue;
        FileList::ColumnSizing sizing;
        sizing.mode = paneAutoWidths[pane] ? FileList::ColumnSizing::AUTO_FIT : FileList::ColumnSizing::MANUAL;
        for (FXuint column = 0; column < NMAX_COLS; ++column)
            sizing.widths[FileList::ID_COL_NAME + column] = paneManualWidths[pane][column];
        FileList::saveColumnSizing(getApp()->reg(), section, "default", sizing);
    }
    if (paneWidthChanges[2])
    {
        FileList::ColumnSizing sizing;
        sizing.mode = paneAutoWidths[2] ? FileList::ColumnSizing::AUTO_FIT : FileList::ColumnSizing::MANUAL;
        const FXuint trashColumns[] = {FileList::ID_COL_NAME, FileList::ID_COL_SIZE, FileList::ID_COL_TYPE,
                                       FileList::ID_COL_ORIGPATH, FileList::ID_COL_DELDATE};
        for (FXuint id : trashColumns) sizing.widths[id] = paneManualWidths[2][id - FileList::ID_COL_NAME];
        FileList::saveColumnSizing(getApp()->reg(), "TRASH COLUMNS", "default", sizing);
    }

#if defined(linux) && defined(XFE_AUTOMOUNTER)
    if (automountbutton->getCheck() != automount_prev || autoopenbutton->getCheck() != autoopen_prev)
    {
        getApp()->reg().writeUnsignedEntry("OPTIONS", "restart_automount", true);
        restart_automount = true;
    }
#endif

    // Restart application if necessary
    if (restart_smoothscroll | restart_scrollbarsize | restart_theme | restart_showpathlink |
        restart_normalfont | restart_textfont | restart_uidpi | restart_dirpanel_mode |
        restart_filetooltips | restart_relativeresize | restart_alwaysshowtabbar |
        restart_diropen | restart_fileopen | restart_automount)
    {
        if (BOX_CLICKED_CANCEL != MessageBox::question(this, BOX_OK_CANCEL, _("Restart"),
                                 _("Preferences will be changed after restart.\nRestart Swordfish now?")))
        {
            // Set restarted flag
            getApp()->reg().writeUnsignedEntry("SETTINGS", "restarted", true);

            // Restart Xfe
            mainWindow->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_RESTART), NULL);
        }
    }

    applyAssociationChanges(getApp()->reg(), associationoverrides, restoreprogramsettings);

    rememberNavigation();
    if (!getApp()->reg().write())
    {
        MessageBox::error(this, BOX_OK, _("Preferences"), _("The settings file could not be written."));
        return 1;
    }
    if (currTheme != Themes[0])
        static_cast<XFileExplorer*>(getOwner())->applyTheme(currTheme);

    // Refresh panels
    mainWindow->handle(this, FXSEL(SEL_COMMAND, XFileExplorer::ID_REFRESH), NULL);

    Themes[0] = currTheme;
    Themes[0].name = _("Current Theme");
    if (FXSELID(sel) == ID_APPLY)
    {
        rememberPreferences();
    }
    else
        DialogBox::onCmdAccept(sender, sel, ptr);

    return 1;
}


// Cancel button pressed
long PreferencesBox::onCmdCancel(FXObject* sender, FXSelector sel, void* ptr)
{
    rememberNavigation();
    Themes = themesPrevious;
    themesList->clearItems();
    for (const Theme& theme : Themes) themesList->appendItem(theme.name);
    // Reset preferences to their previous values
    discardAssociationChanges(associationoverrides, restoreprogramsettings);

    // First tab - General options
    trashcan->setCheck(trashcan_prev);
    archivefolders->setCheck(archivefolders_prev);
    for (FXuint i = 0; i < ARRAYNUMBER(archiveformats); ++i)
        archiveformats[i]->setCheck((archiveformats_prev & (1U << i)) != 0);
    trashbypass->setCheck(trashbypass_prev);
    autosave->setCheck(autosave_prev);
    savewinpos->setCheck(savewinpos_prev);
    diropen->setCheck(diropen_prev);
    fileopen->setCheck(fileopen_prev);
    filetooltips->setCheck(filetooltips_prev);
    relativeresize->setCheck(relativeresize_prev);
    alwaysshowtabbar->setCheck(alwaysshowtabbar_prev);
    restoretabs->setCheck(restoretabs_prev);
    addressbarmode = show_pathlink_prev ? 1 : 0;
    addressbuttonmode->setCheck(addressbarmode == 1);
    addresseditmode->setCheck(addressbarmode == 0);
    dirpanel_mode = dirpanel_mode_prev;
    dirpanel_list_startup = dirpanel_list_startup_prev;
    copysuffix_pos = copysuffix_pos_prev;

#ifdef STARTUP_NOTIFICATION
    usesn->setCheck(usesn_prev);
#endif
    script_action = script_action_prev;
    script_always->setCheck(script_action == 0);
    script_ask->setCheck(script_action == 1);
    script_never->setCheck(script_action == 2);
    timeformat->setText(oldtimeformat);
    copysuffix->setText(oldcopysuffix);

    // Second tab - Modes
    startdirmode = oldstartdirmode;
    newtabdirmode = oldnewtabdirmode;
    scroll->setCheck(smoothscroll_prev);
    getApp()->setWheelLines(wheellines_prev);
    getApp()->setScrollBarSize(scrollbarsize_prev);
#if defined(linux) && defined(XFE_AUTOMOUNTER)
    automountbutton->setCheck(automount_prev);
    autoopenbutton->setCheck(autoopen_prev);
#endif
    rootmode->setCheck(rootmode_prev);
    root_auth = root_auth_prev;
    getApp()->reg().writeUnsignedEntry("OPTIONS", "root_auth", root_auth);
    sudocmd->setText(sudocmd_prev);
    sucmd->setText(sucmd_prev);

    // Third tab - Dialogs
    ask->setCheck(ask_prev);
    verify_copy->setCheck(verify_copy_prev);
    dnd->setCheck(dnd_prev);
    trashmv->setCheck(trashmv_prev);
    del->setCheck(del_prev);
    properties->setCheck(properties_prev);
    del_emptydir->setCheck(del_emptydir_prev);
    overwrite->setCheck(overwrite_prev);
    exec->setCheck(exec_prev);
#if defined(linux)
    mountwarn->setCheck(mountwarn_prev);
    mounttimeout->setValue(mounttimeout_prev);
    show_mount->setCheck(show_mount_prev);
#endif
    folder_warning->setCheck(folder_warning_prev);
    preserve_date_warning->setCheck(preserve_date_warning_prev);
    root_warning->setCheck(root_warning_prev);

    // Fourth tab - Columns
    sizecol->setCheck(sizecol_prev);
    typecol->setCheck(typecol_prev);
    extcol->setCheck(extcol_prev);
    datecol->setCheck(datecol_prev);
    usercol->setCheck(usercol_prev);
    groupcol->setCheck(groupcol_prev);
    permscol->setCheck(permscol_prev);
    linkcol->setCheck(linkcol_prev);
    nbCols = nbCols_prev;
    for (FXuint i = 0; i < nbCols_prev; i++)
    {
        idCol[i] = idCol_prev[i];
    }
    listcol->clearItems();
    for (FXuint i = 0; i < nbCols; i++)
    {
        listcol->appendItem(getHeaderName(idCol[i]));
    }
    listcol->disableItem(0);
    if (nbCols > 1)
    {
        listcol->selectItem(1);
    }

    // Fifth tab - Programs
    txtviewer->setText(oldtxtviewer);
    txteditor->setText(oldtxteditor);
    filecomparator->setText(oldfilecomparator);
    imgeditor->setText(oldimgeditor);
    imgviewer->setText(oldimgviewer);
    archiver->setText(oldarchiver);
    pdfviewer->setText(oldpdfviewer);
    pdfeditor->setText(oldpdfeditor);
    audioplayer->setText(oldaudioplayer);
    videoplayer->setText(oldvideoplayer);
    xterm->setText(oldxterm);
    mountcmd->setText(oldmountcmd);
    umountcmd->setText(oldumountcmd);

    // Sixth tab - Visual
    themesList->setCurrentItem(themelist_prev);
    currTheme = currTheme_prev;
    iconpath->setText(oldiconpath);
    selectIconTheme();
    for (size_t i = 0; i < languagecodes.size(); i++)
    {
        if (languagecodes[i] == oldlanguage)
        {
            languagelist->setCurrentItem((int)i);
        }
    }
    spindpi->setValue(uidpi_prev);
    uidpi = uidpi_prev;

    // Seventh tab - Fonts
    normalfont->setText(oldnormalfont);
    textfont->setText(oldtextfont);

    // Finally, update the registry (really necessary?)
    getApp()->reg().write();

    DialogBox::onCmdCancel(sender, sel, ptr);
    return 1;
}


// Execute dialog box modally
FXuint PreferencesBox::execute(FXuint placement)
{
    maintoolbariconsize = xf_toolbariconsize(getApp(), "maintoolbariconsize");
    filepaneliconsize = xf_toolbariconsize(getApp(), "filepaneliconsize");
    treepaniconsize = xf_toolbariconsize(getApp(), "treepaniconsize");
    for (FXint i = 0; i < 3; ++i)
    {
        maintoolbariconsizebuttons[i]->setCheck(maintoolbariconsize == 16 + i * 8);
        filepaneliconsizebuttons[i]->setCheck(filepaneliconsize == 16 + i * 8);
        treepaniconsizebuttons[i]->setCheck(treepaniconsize == 16 + i * 8);
    }
    // The Thumbnails view size, and the radios that show it (a cancelled session discards the choice)
    thumbnailsize = static_cast<XFileExplorer*>(mainWindow)->getCurrentPanel()->getList()->thumbnailSize();
    for (FXint i = 0; i < FileList::offeredThumbnailCount(); ++i)
    {
        thumbnailsizebuttons[i]->setCheck(thumbnailsize == FileList::offeredThumbnailSize(i));
    }
    // Show the saved toolbar icon size (also discards a choice from a cancelled session)
    customtoolbariconsize = xf_toolbariconsize(getApp(), "customtoolbariconsize");
    for (FXint i = 0; i < 3; ++i)
    {
        customtoolbariconsizebuttons[i]->setCheck(customtoolbariconsize == 16 + i * 8);
    }
    customtoolbarstyle = getApp()->reg().readUnsignedEntry("SETTINGS", "customtoolbarstyle", 0);
    for (FXuint i = 0; i < 3; ++i)
    {
        customtoolbarstylebuttons[i]->setCheck(customtoolbarstyle == i);
    }
    SystemIntegration::Selection integrationSelection;
    std::string integrationError;
    integrationPreviousCommand.clear();
    integrationDestination->clearItems();
    integrationCommandPaths.clear();
    const std::vector<SystemIntegration::CommandDestination> destinations = SystemIntegration::commandDestinations();
    for (size_t i = 0; i < destinations.size(); ++i)
    {
        const SystemIntegration::CommandDestination& destination = destinations[i];
        FXString label = destination.path.c_str();
        label += destination.shared ? _(" — shared") : _(" — your account");
        label += destination.requiresAuthorization ? _("; administrator authorization required") :
                                                     _("; writable, no administrator authorization");
        integrationDestination->appendItem(label);
        integrationCommandPaths.push_back(destination.path);
    }
    if (!destinations.empty())
    {
        integrationDestination->setCurrentItem(0);
    }
    const bool integrationReadable = SystemIntegration::readSelection(integrationSelection, integrationError);
    if (integrationReadable)
    {
        integrationDesktop->setCheck(integrationSelection.desktopShortcut);
        integrationMenu->setCheck(integrationSelection.applicationsMenu);
        integrationCommand->setCheck(integrationSelection.commandSymlink);
        integrationPreviousCommand = integrationSelection.commandPath;
        bool found = integrationPreviousCommand.empty();
        for (size_t i = 0; i < integrationCommandPaths.size(); ++i)
        {
            if (integrationCommandPaths[i] == integrationPreviousCommand)
            {
                integrationDestination->setCurrentItem((FXint)i);
                found = true;
            }
        }
        integrationStatus->setText("");
        if (!found)
        {
            integrationStatus->setText(FXString(_("Previously managed command (no longer a usable host PATH destination):\n")) +
                                        integrationPreviousCommand.c_str());
        }
    }
    else
    {
        integrationDesktop->setCheck(integrationSelection.desktopShortcut);
        integrationMenu->setCheck(integrationSelection.applicationsMenu);
        integrationCommand->setCheck(integrationSelection.commandSymlink);
        integrationStatus->setText(FXString(_("Unable to read integration ownership state: ")) +
                                   integrationError.c_str() +
                                   _("\nIntegration controls are disabled to protect existing launchers.\nOther preferences can still be saved."));
    }
    FXWindow* integrationControls[] = { integrationDesktop, integrationMenu, integrationCommand,
                                        integrationDestination };
    for (FXWindow* control : integrationControls)
    {
        if (integrationReadable)
            control->enable();
        else
            control->disable();
    }
    integrationInitialSelection.desktopShortcut = integrationDesktop->getCheck();
    integrationInitialSelection.applicationsMenu = integrationMenu->getCheck();
    integrationInitialSelection.commandSymlink = integrationCommand->getCheck();
    const FXint initialDestination = integrationDestination->getCurrentItem();
    integrationInitialSelection.commandPath =
        initialDestination >= 0 && (size_t)initialDestination < integrationCommandPaths.size() ?
        integrationCommandPaths[initialDestination] : "";

    rememberPreferences();
    create();
    if (getHeight() < 160)
    {
        FXint minimumHeight = FXMIN(580, FXMAX(160, getRoot()->getHeight() - 120));
        resize(FXMAX(getWidth(), getDefaultWidth()), FXMAX(getDefaultHeight(), minimumHeight));
    }
    show(placement);
    selectCategory(currentCategory);
    getApp()->refresh();
    return getApp()->runModalFor(this);
}

void PreferencesBox::rememberPreferences()
{
    themesPrevious = Themes;
    associationoverrides.clear();
    restoreprogramsettings = false;
    // First tab - Options
    trashcan_prev = trashcan->getCheck();
    archivefolders_prev = archivefolders->getCheck();
    archiveformats_prev = 0;
    for (FXuint i = 0; i < ARRAYNUMBER(archiveformats); ++i)
        if (archiveformats[i]->getCheck()) archiveformats_prev |= 1U << i;
    trashbypass_prev = trashbypass->getCheck();
    autosave_prev = autosave->getCheck();
    savewinpos_prev = savewinpos->getCheck();
    diropen_prev = diropen->getCheck();
    fileopen_prev = fileopen->getCheck();
    filetooltips_prev = filetooltips->getCheck();
    relativeresize_prev = relativeresize->getCheck();
    alwaysshowtabbar_prev = alwaysshowtabbar->getCheck();
    restoretabs_prev = restoretabs->getCheck();
    // The address bar button can switch modes while this dialog is hidden
    show_pathlink_prev = getApp()->reg().readUnsignedEntry("SETTINGS", "show_pathlinker", false);
    addressbarmode = show_pathlink_prev ? 1 : 0;
    addressbuttonmode->setCheck(addressbarmode == 1);
    addresseditmode->setCheck(addressbarmode == 0);
    foldersizelist->setCurrentItem(FileList::getFolderSizeMode(getApp()));
    loglevellist->setCurrentItem(FXMIN(getApp()->reg().readUnsignedEntry("OPTIONS", "log_level", APP_LOG_LEVEL_NORMAL),
                                       (FXuint)APP_LOG_LEVEL_DEBUG));
    intermediatelist->setCurrentItem(FXMIN(getApp()->reg().readUnsignedEntry("OPTIONS", "copy_intermediate",
                                                                              COPY_INTERMEDIATE_NEVER),
                                           (FXuint)COPY_INTERMEDIATE_ALWAYS));
    backuponstart->setCheck(getApp()->reg().readUnsignedEntry("OPTIONS", "backup_on_start", false));
    backupkeep->setValue(ProfileBackup::keepCount(getApp()));
    fillBackupList();
    iconthumbnails->setCheck(getApp()->reg().readUnsignedEntry("OPTIONS", "icon_thumbnails", true));
#ifdef STARTUP_NOTIFICATION
    usesn_prev = usesn->getCheck();
#endif
    script_action_prev = script_action;

    copysuffix_pos_prev = copysuffix_pos;
    dirpanel_mode_prev = dirpanel_mode;
    dirpanel_list_startup_prev = dirpanel_list_startup;

    // Second tab - Modes
    oldstartdirmode = startdirmode;
    oldnewtabdirmode = newtabdirmode;
    wheellines_prev = getApp()->getWheelLines();
    scrollbarsize_prev = getApp()->getScrollBarSize();
    root_auth_prev = root_auth;
    smoothscroll_prev = scroll->getCheck();
#if defined(linux) && defined(XFE_AUTOMOUNTER)
    automount_prev = automountbutton->getCheck();
    autoopen_prev = autoopenbutton->getCheck();
#endif
    rootmode_prev = rootmode->getCheck();
    sudocmd_prev = sudocmd->getText();
    sucmd_prev = sucmd->getText();
    uidpi_prev = uidpi;

    // Third tab - Dialogs
    ask_prev = ask->getCheck();
    verify_copy_prev = verify_copy->getCheck();
    dnd_prev = dnd->getCheck();
    trashmv_prev = trashmv->getCheck();
    del_prev = del->getCheck();
    properties_prev = properties->getCheck();
    del_emptydir_prev = del_emptydir->getCheck();
    overwrite_prev = overwrite->getCheck();
    exec_prev = exec->getCheck();
#if defined(linux)
    mountwarn_prev = mountwarn->getCheck();
    mounttimeout_prev = mounttimeout->getValue();
    show_mount_prev = show_mount->getCheck();
#endif
    folder_warning_prev = folder_warning->getCheck();
    preserve_date_warning_prev = preserve_date_warning->getCheck();
    root_warning_prev = root_warning->getCheck();

    // Fourth tab - Columns
    resetPaneColumns();
    sizecol_prev = sizecol->getCheck();
    typecol_prev = typecol->getCheck();
    extcol_prev = extcol->getCheck();
    datecol_prev = datecol->getCheck();
    usercol_prev = usercol->getCheck();
    groupcol_prev = groupcol->getCheck();
    permscol_prev = permscol->getCheck();
    linkcol_prev = linkcol->getCheck();
    nbCols_prev = nbCols;
    for (FXuint i = 0; i < nbCols_prev; i++)
    {
        idCol_prev[i] = idCol[i];
    }

    // Fifth tab - Programs
    oldtxtviewer = txtviewer->getText();
    oldtxteditor = txteditor->getText();
    oldfilecomparator = filecomparator->getText();
    oldimgeditor = imgeditor->getText();
    oldimgviewer = imgviewer->getText();
    oldarchiver = archiver->getText();
    oldpdfviewer = pdfviewer->getText();
    oldpdfeditor = pdfeditor->getText();
    oldaudioplayer = audioplayer->getText();
    oldvideoplayer = videoplayer->getText();
    oldxterm = xterm->getText();
    oldmountcmd = mountcmd->getText();
    oldumountcmd = umountcmd->getText();

    // Sixth tab - Visual
    themelist_prev = themesList->getCurrentItem();
    currTheme_prev = currTheme;
    oldiconpath = iconpath->getText();

    // Seventh tab - Fonts
    oldnormalfont = normalfont->getText();
    oldtextfont = textfont->getText();

}

FXbool PreferencesBox::saveCustomThemes(const vector_Theme& themes)
{
    FXString root = colorThemeLibraryPath();
    std::map<FXString, FXString> savedFiles;
    for (FXuint i = numDefaultThemes; i < themes.size(); ++i)
    {
        const Theme& theme = themes[i];
        Theme existing;
        FXString folder, file;
        auto tracked = themeLibraryFiles.find(theme.name);
        if (tracked != themeLibraryFiles.end())
        {
            file = tracked->second;
            folder = FXPath::directory(file);
            FXString error;
            if (FXPath::directory(folder) != root || xf_islink(folder) || xf_islink(file) ||
                !loadThemeFile(file, existing, error) || existing.name != theme.name)
            {
                appLog(APP_LOG_ERRORS, "theme-library-save-failed",
                       file + ": " + _("The theme file or folder no longer matches the loaded theme."));
                return false;
            }
            existing.assetRoot = folder;
        }
        else
        {
            if (theme.deferred)
            {
                appLog(APP_LOG_ERRORS, "theme-library-save-failed",
                       theme.name + ": " + _("The theme is no longer in the library."));
                return false;
            }
            FXString base = themeFolderName(theme.name);
            folder = root + PATHSEPSTRING + base;
            for (FXuint suffix = 2; xf_existfile(folder); ++suffix)
                folder = root + PATHSEPSTRING + base + "-" + FXStringVal(suffix);
            file = folder + PATHSEPSTRING "theme.swordfish-theme";
        }
        FXString error;
        const Theme& contents = theme.deferred ? existing : theme;
        if (!contents.validateLibrary(error))
        {
            appLog(APP_LOG_ERRORS, "theme-library-save-failed", error);
            return false;
        }
        if (tracked != themeLibraryFiles.end())
        {
            FXbool unchanged = existing.name == contents.name && existing.tip == contents.tip &&
                               existing.effect == contents.effect && existing.properties == contents.properties;
            for (FXint i = 0; unchanged && i < NUM_COLORS; ++i)
                unchanged = existing.color[i] == contents.color[i];
            if (unchanged)
            {
                savedFiles[theme.name] = file;
                continue;
            }
        }
        if (xf_mkpath(folder.text(), 0755) != 0)
        {
            appLog(APP_LOG_ERRORS, "theme-library-save-failed", folder + ": " + strerror(errno));
            return false;
        }
        if (!copyThemeTiles(getApp(), contents, folder, false, error) ||
            !copyThemeTiles(getApp(), contents, folder, true, error) ||
            !copyThemeImages(getApp(), contents, folder, error) ||
            !writeThemeFile(file, contents, error))
        {
            appLog(APP_LOG_ERRORS, "theme-library-save-failed", error);
            return false;
        }
        savedFiles[theme.name] = file;
    }

    for (const auto& entry : themeLibraryFiles)
    {
        auto saved = savedFiles.find(entry.first);
        if (saved != savedFiles.end() && saved->second == entry.second) continue;
        if (!xf_existfile(entry.second)) continue;
        Theme existing;
        FXString error;
        if (xf_islink(FXPath::directory(entry.second)) || xf_islink(entry.second) ||
            !loadThemeFile(entry.second, existing, error) || existing.name != entry.first)
        {
            appLog(APP_LOG_ERRORS, "theme-library-remove-failed", entry.second + ": " +
                   _("The theme file or folder no longer matches the loaded theme."));
            return false;
        }
        if (unlink(entry.second.text()) != 0)
        {
            appLog(APP_LOG_ERRORS, "theme-library-remove-failed", entry.second + ": " + strerror(errno));
            return false;
        }
        rmdir(FXPath::directory(entry.second).text());
    }
    themeLibraryFiles = savedFiles;
    getApp()->reg().deleteSection("THEMES");
    return true;
}

void PreferencesBox::selectIntegrationPage()
{
    if (preferencesTabs && integrationTabIndex >= 0)
    {
        settingsFilter->setText("");
        onFilter(NULL, 0, NULL);
        selectCategory(SYSTEM);
        preferencesTabs->setCurrent(integrationTabIndex);
    }
}


// Update buttons related to the trash can option item
long PreferencesBox::onUpdArchiveFormat(FXObject* sender, FXSelector, void*)
{
    sender->handle(this, FXSEL(SEL_COMMAND, archivefolders->getCheck() ? FXWindow::ID_ENABLE : FXWindow::ID_DISABLE),
                   NULL);
    return 1;
}


long PreferencesBox::onUpdTrash(FXObject* sender, FXSelector, void*)
{
    if (trashcan->getCheck())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    return 1;
}


// Update the confirm delete empty directories option item
long PreferencesBox::onUpdConfirmDelEmptyDir(FXObject* sender, FXSelector, void*)
{
    if (del->getCheck())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    return 1;
}


// Set root mode
long PreferencesBox::onCmdSuMode(FXObject*, FXSelector sel, void*)
{
    if (FXSELID(sel) == ID_PKEXEC_CMD)
    {
        root_auth = 0;
    }
    else if (FXSELID(sel) == ID_SUDO_CMD)
    {
        root_auth = 1;
    }
    else if (FXSELID(sel) == ID_SU_CMD)
    {
        root_auth = 2;
    }
    else
    {
        // Should not happen
    }

    getApp()->reg().writeUnsignedEntry("OPTIONS", "root_auth", root_auth);
    getApp()->reg().write();

    return 1;
}


// Update root mode radio button
long PreferencesBox::onUpdSuMode(FXObject* sender, FXSelector sel, void*)
{
    if (!rootmode->getCheck())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_DISABLE), NULL);
        sudolabel->disable();
        sudocmd->hide();
        sulabel->disable();
        sucmd->hide();
    }
    else
    {
        // Non root user
        if (getuid())
        {
            sender->handle(this, FXSEL(SEL_COMMAND, ID_ENABLE), NULL);

            if (root_auth == 0)
            {
                sudolabel->disable();
                sudocmd->hide();
                sulabel->disable();
                sucmd->hide();
            }
            else if (root_auth == 1)
            {
                sudolabel->enable();
                sudocmd->show();
                sulabel->disable();
                sucmd->hide();
            }
            else if (root_auth == 2)
            {
                sudolabel->disable();
                sudocmd->hide();
                sulabel->enable();
                sucmd->show();
            }
            else
            {
                // Should not happen
            }
        }

        FXSelector updatemessage = FXSEL(SEL_COMMAND, ID_UNCHECK);

        if (FXSELID(sel) == ID_PKEXEC_CMD)
        {
            if (root_auth == 0)
            {
                updatemessage = FXSEL(SEL_COMMAND, ID_CHECK);
            }
            else
            {
                updatemessage = FXSEL(SEL_COMMAND, ID_UNCHECK);
            }
        }
        else if (FXSELID(sel) == ID_SUDO_CMD)
        {
            if (root_auth == 1)
            {
                updatemessage = FXSEL(SEL_COMMAND, ID_CHECK);
            }
            else
            {
                updatemessage = FXSEL(SEL_COMMAND, ID_UNCHECK);
            }
        }
        else if (FXSELID(sel) == ID_SU_CMD)
        {
            if (root_auth == 2)
            {
                updatemessage = FXSEL(SEL_COMMAND, ID_CHECK);
            }
            else
            {
                updatemessage = FXSEL(SEL_COMMAND, ID_UNCHECK);
            }
        }
        else
        {
            // Should not happen
        }

        sender->handle(this, updatemessage, NULL);
    }
    return 1;
}


#if defined(linux) && defined(XFE_AUTOMOUNTER)

// Update auto open window when mounting
long PreferencesBox::onUpdAutoOpen(FXObject* sender, FXSelector, void*)
{
    if (automountbutton->getCheck())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    return 1;
}

#endif


// Set scroll wheel lines (Mathew Robertson <mathew@optushome.com.au>)
long PreferencesBox::onCmdWheelAdjust(FXObject* sender, FXSelector, void*)
{
    FXuint value;

    sender->handle(this, FXSEL(SEL_COMMAND, ID_GETINTVALUE), (void*)&value);
    getApp()->setWheelLines(value);
    getApp()->reg().write();
    return 1;
}


// Update the wheel lines button
long PreferencesBox::onUpdWheelAdjust(FXObject* sender, FXSelector, void*)
{
    FXuint value = getApp()->getWheelLines();

    sender->handle(this, FXSEL(SEL_COMMAND, ID_SETINTVALUE), (void*)&value);
    return 1;
}


// Set scrollbar size
long PreferencesBox::onCmdScrollBarSize(FXObject* sender, FXSelector, void*)
{
    FXuint value;

    sender->handle(this, FXSEL(SEL_COMMAND, ID_GETINTVALUE), (void*)&value);
    getApp()->setScrollBarSize(value);
    getApp()->reg().write();
    return 1;
}


// Update the scrollbar size button
long PreferencesBox::onUpdScrollBarSize(FXObject* sender, FXSelector, void*)
{
    FXuint value = getApp()->getScrollBarSize();

    sender->handle(this, FXSEL(SEL_COMMAND, ID_SETINTVALUE), (void*)&value);
    return 1;
}


// Update mount timeout button
long PreferencesBox::onUpdMountTimeout(FXObject* sender, FXSelector, void*)
{
    if (mountwarn->getCheck())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }

    return 1;
}


// Update single click file open button
long PreferencesBox::onUpdSingleClickFileopen(FXObject* sender, FXSelector, void*)
{
    if (diropen->getCheck())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        fileopen->setCheck(false);
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    return 1;
}


// Update exec text files button
long PreferencesBox::onUpdExecTextFiles(FXObject* sender, FXSelector, void*)
{
    if (script_action != 2)
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_ENABLE), NULL);
    }
    else
    {
        sender->handle(this, FXSEL(SEL_COMMAND, FXWindow::ID_DISABLE), NULL);
    }
    return 1;
}


// Start directory mode
long PreferencesBox::onCmdStartDir(FXObject*, FXSelector sel, void*)
{
    startdirmode = FXSELID(sel);
    return 1;
}


// Update start directory mode radio buttons
long PreferencesBox::onUpdStartDir(FXObject* sender, FXSelector sel, void*)
{
    sender->handle(this, (FXSELID(sel) == startdirmode) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                   (void*)&startdirmode);
    return 1;
}


// New tab directory mode
long PreferencesBox::onCmdNewTabDir(FXObject*, FXSelector sel, void*)
{
    newtabdirmode = FXSELID(sel);
    return 1;
}


// Update new tab directory mode radio buttons
long PreferencesBox::onUpdNewTabDir(FXObject* sender, FXSelector sel, void*)
{
    sender->handle(this, (FXSELID(sel) == newtabdirmode) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                   (void*)&newtabdirmode);
    return 1;
}


// Set copy suffix position
long PreferencesBox::onCmdCopySuffixPos(FXObject*, FXSelector sel, void*)
{
    if (FXSELID(sel) == ID_COPY_SUFFIX_BEFORE)
    {
        copysuffix_pos = 0;
    }
    else if (FXSELID(sel) == ID_COPY_SUFFIX_AFTER)
    {
        copysuffix_pos = 1;
    }
    else
    {
        // Should not happen
    }

    return 1;
}


// Update copy suffix position radio button
long PreferencesBox::onUpdCopySuffixPos(FXObject* sender, FXSelector sel, void*)
{
    if (FXSELID(sel) == ID_COPY_SUFFIX_BEFORE)
    {
        sender->handle(this, (copysuffix_pos == 0) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                       NULL);
    }

    if (FXSELID(sel) == ID_COPY_SUFFIX_AFTER)
    {
        sender->handle(this, (copysuffix_pos == 1) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                       NULL);
    }

    return 1;
}



// Set directory panel mode
long PreferencesBox::onCmdDirPanelMode(FXObject*, FXSelector sel, void*)
{
    if (FXSELID(sel) == ID_DIRPANEL_PLACES_TREE)
    {
        dirpanel_mode = 0;
    }
    else if (FXSELID(sel) == ID_DIRPANEL_PLACES)
    {
        dirpanel_mode = 1;
    }
    else // ID_DIRPANEL_TREE
    {
        dirpanel_mode = 2;
    }

    return 1;
}


// Update radio buttons
long PreferencesBox::onUpdDirPanelMode(FXObject* sender, FXSelector sel, void*)
{
    if (FXSELID(sel) == ID_DIRPANEL_PLACES_TREE)
    {
        sender->handle(this, (dirpanel_mode == 0) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                       NULL);
    }

    if (FXSELID(sel) == ID_DIRPANEL_PLACES)
    {
        sender->handle(this, (dirpanel_mode == 1) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                       NULL);
    }

    if (FXSELID(sel) == ID_DIRPANEL_TREE)
    {
        sender->handle(this, (dirpanel_mode == 2) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                       NULL);
    }

    return 1;
}


// Set directory panel list to open at startup (places or tree)
long PreferencesBox::onCmdDirPanelStartup(FXObject*, FXSelector sel, void*)
{
    if (FXSELID(sel) == ID_DIRPANEL_PLACES_STARTUP)
    {
        dirpanel_list_startup = 0;
    }
    else if (FXSELID(sel) == ID_DIRPANEL_TREE_STARTUP)
    {
        dirpanel_list_startup = 1;
    }
    else
    {
        // Should not happen
    }

    return 1;
}


// Update radio buttons
long PreferencesBox::onUpdDirPanelStartup(FXObject* sender, FXSelector sel, void*)
{
    if (FXSELID(sel) == ID_DIRPANEL_PLACES_STARTUP)
    {
        sender->handle(this,
                       (dirpanel_list_startup == 0) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                       NULL);
    }

    if (FXSELID(sel) == ID_DIRPANEL_TREE_STARTUP)
    {
        sender->handle(this,
                       (dirpanel_list_startup == 1) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                       NULL);
    }

    if (dirpanel_places_tree->getCheck())
    {
        dirpanel_startup->enable();
        dirpanel_placesstartup->enable();
        dirpanel_treestartup->enable();
    }
    else
    {
        dirpanel_startup->disable();
        dirpanel_placesstartup->disable();
        dirpanel_treestartup->disable();
    }

    return 1;
}


// Move column up
long PreferencesBox::onCmdColUp(FXObject*, FXSelector sel, void*)
{
    // Index of selected item
    FXuint index = 0;

    for (int i = 0; i < (int)nbCols; i++)
    {
        if (listcol->isItemSelected(i))
        {
            index = i;
            break;
        }
    }

    // Move item up
    if (index > 1 && index < nbCols)
    {
        FXuint tmp = idCol[index - 1];
        idCol[index - 1] = idCol[index];
        idCol[index] = tmp;

        // Update columns list
        listcol->clearItems();

        for (FXuint i = 0; i < nbCols; i++)
        {
            listcol->appendItem(getHeaderName(idCol[i]));
        }

        // Select moved item
        listcol->selectItem(index - 1);

        // Disable first item
        listcol->disableItem(0);
    }


    return 1;
}


// Move column down
long PreferencesBox::onCmdColDown(FXObject*, FXSelector sel, void*)
{
    // Index of selected item
    FXuint index = 0;

    for (int i = 0; i < (int)nbCols; i++)
    {
        if (listcol->isItemSelected(i))
        {
            index = i;
            break;
        }
    }

    // Move item down
    if (index > 0 && index < nbCols - 1)
    {
        FXuint tmp = idCol[index + 1];
        idCol[index + 1] = idCol[index];
        idCol[index] = tmp;

        // Update columns list
        listcol->clearItems();

        for (FXuint i = 0; i < nbCols; i++)
        {
            listcol->appendItem(getHeaderName(idCol[i]));
        }

        // Select moved item
        listcol->selectItem(index + 1);

        // Disable first item
        listcol->disableItem(0);
    }

    return 1;
}


// Update columns list
long PreferencesBox::onCmdViewCol(FXObject* sender, FXSelector sel, void*)
{
    std::vector<FXuint> previous(idCol, idCol + nbCols);
    idCol[0] = FileList::ID_COL_NAME;

    FXuint i = 1;
    if (sizecol->getCheck())
    {
        idCol[i] = FileList::ID_COL_SIZE;
        i++;
    }
    if (typecol->getCheck())
    {
        idCol[i] = FileList::ID_COL_TYPE;
        i++;
    }
    if (extcol->getCheck())
    {
        idCol[i] = FileList::ID_COL_EXT;
        i++;
    }
    if (datecol->getCheck())
    {
        idCol[i] = FileList::ID_COL_DATE;
        i++;
    }
    if (usercol->getCheck())
    {
        idCol[i] = FileList::ID_COL_USER;
        i++;
    }
    if (groupcol->getCheck())
    {
        idCol[i] = FileList::ID_COL_GROUP;
        i++;
    }
    if (permscol->getCheck())
    {
        idCol[i] = FileList::ID_COL_PERMS;
        i++;
    }
    if (linkcol->getCheck())
    {
        idCol[i] = FileList::ID_COL_LINK;
        i++;
    }

    // Update number of columns
    nbCols = i;
    std::vector<FXuint> visible(idCol, idCol + nbCols);
    FXuint next = 0;
    for (FXuint id : previous)
        if (std::find(visible.begin(), visible.end(), id) != visible.end()) idCol[next++] = id;
    for (FXuint id : visible)
        if (std::find(previous.begin(), previous.end(), id) == previous.end()) idCol[next++] = id;

    // Update columns list
    listcol->clearItems();
    for (FXuint i = 0; i < nbCols; i++)
    {
        listcol->appendItem(getHeaderName(idCol[i]));
    }

    // Disable first item and select second item
    listcol->disableItem(0);
    if (nbCols > 1)
    {
        listcol->selectItem(1);
    }

    return 1;
}


// Update columns up / down buttons
long PreferencesBox::onUpdListColUpDown(FXObject* sender, FXSelector sel, void*)
{
    if (nbCols > 1)
    {
        if (listcol->isItemSelected(1))
        {
            listcol_up->disable();
        }
        else
        {
            listcol_up->enable();
        }

        if (listcol->isItemSelected(nbCols - 1))
        {
            listcol_down->disable();
        }
        else
        {
            listcol_down->enable();
        }
    }
    else
    {
        listcol_up->disable();
        listcol_down->disable();
    }

    return 1;
}


// Display themes list tooltip
long PreferencesBox::onQueryTip(FXObject* sender, FXSelector, void* ptr)
{
    int x, y;
    FXuint state;

    themesList->getCursorPosition(x, y, state);
    int index = themesList->getItemAt(x, y);

    if (index != -1)
    {
        FXString tip = Themes[index].tip;
        sender->handle(themesList, FXSEL(SEL_COMMAND, ID_SETSTRINGVALUE), (void*)&tip);

        return 1;
    }

    return 0;
}
