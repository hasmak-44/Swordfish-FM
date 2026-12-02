#include "config.h"
#include "i18n.h"
#include <fx.h>
#include <FXPNGIcon.h>
#include <FXIconSource.h>
#include <sys/stat.h>
#include <stdint.h>
#include <string>
#include <dirent.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <map>
#include <set>
#include <vector>
#include <algorithm>
#include "xfeutils.h"
#include "AppLogger.h"
#include "BackgroundEffect.h"
#include "SystemIcons.h"

extern char** environ;
extern FXString execpath;

namespace
{
    enum IconSizeType
    {
        ICON_FIXED,
        ICON_SCALABLE,
        ICON_THRESHOLD
    };

    struct IconFile
    {
        int size;
        int minSize;
        int maxSize;
        int threshold;
        int scale;
        int directoryOrder;
        int rootOrder;
        int formatOrder;
        IconSizeType sizeType;
        bool svg;
        FXString path;
    };

    typedef std::map<std::string, std::vector<IconFile> > ThemeIndex;

    typedef std::map<std::string, FXString> IconContexts;

    IconContexts iconContexts(const FXString& directory)
    {
        IconContexts contexts;
        FILE* file = fopen((directory + "/index.theme").text(), "r");
        if (!file) { return contexts; }
        FXString section;
        char buffer[4096];
        while (fgets(buffer, sizeof(buffer), file))
        {
            FXString line = FXString(buffer).trim();
            if (line.empty() || line[0] == '#') { continue; }
            if (line[0] == '[' && line[line.length() - 1] == ']')
                section = line.mid(1, line.length() - 2);
            else if (!section.empty() && line.before('=').trim() == "Context")
                contexts[section.text()] = line.after('=').trim().lower();
        }
        fclose(file);
        return contexts;
    }

    SystemActionIcon::Category iconCategory(const FXString& directory, const FXString& path,
                                            const IconContexts& contexts)
    {
        FXString parent = FXPath::directory(path);
        FXString relative = parent.mid(directory.length() + 1, parent.length() - directory.length() - 1);
        IconContexts::const_iterator context = contexts.find(relative.text());
        const char* names[] = {"actions", "animations", "applications", "categories", "devices",
                               "emblems", "emotes", "mimetypes", "places", "status", "stock"};
        const char* folders[] = {"actions", "animations", "apps", "categories", "devices",
                                 "emblems", "emotes", "mimetypes", "places", "status", "stock"};
        for (unsigned i = 0; i < ARRAYNUMBER(names); ++i)
        {
            if (context != contexts.end())
            {
                if (context->second == names[i])
                    return static_cast<SystemActionIcon::Category>(i);
            }
            else
            {
                for (int component = 0; component <= relative.contains('/'); ++component)
                    if (relative.section('/', component).lower() == folders[i])
                        return static_cast<SystemActionIcon::Category>(i);
            }
        }
        return SystemActionIcon::UNCATEGORIZED;
    }

    const char* const SUFFIX = "-system";

    void addRoot(std::vector<FXString>& roots, const FXString& dir)
    {
        if (dir.empty() || !xf_isdirectory(dir))
        {
            return;
        }
        FXString real = xf_realpath(dir);
        if (std::find(roots.begin(), roots.end(), real) == roots.end())
        {
            roots.push_back(real);
        }
    }

    // Folders that can contain icon themes
    std::vector<FXString> themeRoots()
    {
        std::vector<FXString> roots;
        FXString home = FXSystem::getHomeDirectory();

        const char* hostdata = getenv("SWORDFISH_HOST_XDG_DATA_HOME");
        if (!hostdata)
        {
            hostdata = getenv("XDG_DATA_HOME");
        }
        if (hostdata && *hostdata)
        {
            addRoot(roots, FXString(hostdata) + "/icons");
        }
        addRoot(roots, home + "/.local/share/icons");
        addRoot(roots, home + "/.icons");

        const char* dirs = getenv("SWORDFISH_HOST_XDG_DATA_DIRS");
        if (!dirs)
        {
            dirs = getenv("XDG_DATA_DIRS");
        }
        FXString list = (dirs && *dirs) ? dirs : "/usr/local/share:/usr/share";
        for (int i = 0; i < list.contains(':') + 1; i++)
        {
            addRoot(roots, list.section(':', i) + "/icons");
        }
        addRoot(roots, "/usr/local/share/icons");
        addRoot(roots, "/usr/share/icons");
        return roots;
    }

    // Read a key from the [Icon Theme] section of an index.theme file
    FXString themeKey(const FXString& indexfile, const char* key)
    {
        FXString value;
        FILE* fp = fopen(indexfile.text(), "r");
        if (!fp)
        {
            return value;
        }
        char line[4096];
        FXString prefix = FXString(key) + "=";
        while (fgets(line, sizeof(line), fp))
        {
            if (line[0] == '[' && !FXString(line).contains("[Icon Theme]"))
            {
                break;
            }
            if (strncmp(line, prefix.text(), prefix.length()) == 0)
            {
                value = FXString(line + prefix.length()).trim();
                break;
            }
        }
        fclose(fp);
        return value;
    }

    bool hasThemeDirectories(const FXString& indexfile)
    {
        return !themeKey(indexfile, "Directories").empty() ||
               !themeKey(indexfile, "ScaledDirectories").empty();
    }

    // Size encoded in a directory name, -1 if none, 0 for scalable
    int sizeFromComponent(const char* name)
    {
        if (strcmp(name, "scalable") == 0)
        {
            return 0;
        }
        if (strchr(name, '@'))
        {
            return -2;
        }
        int w = 0, h = 0;
        if (sscanf(name, "%dx%d", &w, &h) == 2 && w == h)
        {
            return w;
        }
        char* end = NULL;
        long n = strtol(name, &end, 10);
        if (end && *end == '\0' && n > 0)
        {
            return (int)n;
        }
        return -1;
    }

    std::vector<std::string> splitCommaSeparated(const FXString& values)
    {
        std::vector<std::string> parts;
        const std::string text = values.text();
        size_t first = 0;
        while (first <= text.size())
        {
            size_t last = text.find(',', first);
            FXString part = text.substr(first, last == std::string::npos ? last : last - first).c_str();
            part = part.trim();
            if (!part.empty())
                parts.push_back(part.text());
            if (last == std::string::npos)
                break;
            first = last + 1;
        }
        return parts;
    }

    // Walk a theme and record the wanted icon names
    void indexTheme(const FXString& dir, int size, bool insize, const std::set<std::string>& wanted,
                    ThemeIndex& index, int depth, bool all = false, bool onlyWanted = false)
    {
        if (depth > 4)
        {
            return;
        }
        DIR* d = opendir(dir.text());
        if (!d)
        {
            return;
        }
        struct dirent* entry;
        while ((entry = readdir(d)) != NULL)
        {
            const char* name = entry->d_name;
            if (name[0] == '.')
            {
                continue;
            }
            FXString path;
            bool isdir = (entry->d_type == DT_DIR);
            if (entry->d_type == DT_UNKNOWN || entry->d_type == DT_LNK)
            {
                path = dir + "/" + name;
                isdir = xf_isdirectory(path);
            }
            if (isdir)
            {
                if (path.empty()) { path = dir + "/" + name; }
                if (strstr(name, "symbolic") || strcmp(name, "cursors") == 0)
                {
                    continue;
                }
                int s = sizeFromComponent(name);
                if (s == -2 || (!all && s > 128))
                {
                    continue;
                }
                if (s >= 0)
                {
                    indexTheme(path, s, true, wanted, index, depth + 1, all, onlyWanted);
                }
                else
                {
                    indexTheme(path, size, insize, wanted, index, depth + 1, all, onlyWanted);
                }
                continue;
            }
            if (!insize && !all)
            {
                continue;
            }
            const char* dot = strrchr(name, '.');
            if (!dot || (strcmp(dot, ".png") != 0 && strcmp(dot, ".svg") != 0 &&
                         !(all && strcmp(dot, ".xpm") == 0)))
            {
                continue;
            }
            std::string base(name, dot - name);
            if ((!all || onlyWanted) && wanted.find(base) == wanted.end())
            {
                continue;
            }
            IconFile file;
            file.size = all && size < 0 ? 48 : size;
            file.minSize = file.maxSize = file.size;
            file.threshold = 2;
            file.scale = 1;
            file.directoryOrder = 0;
            file.rootOrder = 0;
            file.formatOrder = strcmp(dot, ".png") == 0 ? 0 : (strcmp(dot, ".svg") == 0 ? 1 : 2);
            file.sizeType = ICON_THRESHOLD;
            file.svg = (strcmp(dot, ".svg") == 0);
            if (file.svg)
            {
                file.size = 0;
                file.minSize = 1;
                file.maxSize = 512;
                file.sizeType = ICON_SCALABLE;
            }
            file.path = path.empty() ? dir + "/" + name : path;
            if (!xf_existfile(file.path))
            {
                continue;
            }
            index[base].push_back(file);
        }
        closedir(d);
    }

    struct ThemeDirectory
    {
        FXString path;
        FXString relativePath;
        int size;
        int minSize;
        int maxSize;
        int threshold;
        int scale;
        int order;
        IconSizeType sizeType;
    };

    bool parseInteger(const std::string& value, int& number)
    {
        char* end = NULL;
        long parsed = strtol(value.c_str(), &end, 10);
        if (value.empty() || !end || *end != '\0' || parsed < 0 || parsed > 4096)
            return false;
        number = (int)parsed;
        return true;
    }

    bool safeThemeSubdirectory(const std::string& name)
    {
        if (name.empty() || name[0] == '/' || name.find('\\') != std::string::npos)
            return false;
        size_t first = 0;
        while (first <= name.size())
        {
            size_t last = name.find('/', first);
            std::string component = name.substr(first, last == std::string::npos ? last : last - first);
            if (component.empty() || component == "." || component == "..")
                return false;
            if (last == std::string::npos)
                break;
            first = last + 1;
        }
        return true;
    }

    bool readThemeDirectories(const FXString& theme, std::vector<ThemeDirectory>& directories)
    {
        std::map<std::string, std::map<std::string, std::string> > sections;
        FILE* file = fopen((theme + "/index.theme").text(), "r");
        if (!file)
            return false;
        std::string section;
        char buffer[4096];
        while (fgets(buffer, sizeof(buffer), file))
        {
            FXString line = FXString(buffer).trim();
            if (line.empty() || line[0] == '#')
                continue;
            if (line[0] == '[' && line[line.length() - 1] == ']')
            {
                section = line.mid(1, line.length() - 2).text();
                continue;
            }
            if (!section.empty() && line.contains('='))
                sections[section][line.before('=').trim().text()] = line.after('=').trim().text();
        }
        fclose(file);

        std::map<std::string, std::map<std::string, std::string> >::const_iterator iconTheme =
            sections.find("Icon Theme");
        if (iconTheme == sections.end())
            return false;

        std::vector<std::string> listed;
        const char* listKeys[] = {"Directories", "ScaledDirectories"};
        for (size_t key = 0; key < ARRAYNUMBER(listKeys); ++key)
        {
            std::map<std::string, std::string>::const_iterator value = iconTheme->second.find(listKeys[key]);
            if (value == iconTheme->second.end())
                continue;
            const std::vector<std::string> items = splitCommaSeparated(value->second.c_str());
            for (size_t i = 0; i < items.size(); ++i)
            {
                std::string name = items[i];
                if (!name.empty() && std::find(listed.begin(), listed.end(), name) == listed.end())
                    listed.push_back(name);
            }
        }

        for (size_t i = 0; i < listed.size(); ++i)
        {
            if (!safeThemeSubdirectory(listed[i]))
                continue;
            std::map<std::string, std::map<std::string, std::string> >::const_iterator section =
                sections.find(listed[i]);
            if (section == sections.end())
                continue;
            const std::map<std::string, std::string>& values = section->second;
            std::map<std::string, std::string>::const_iterator entry = values.find("Size");
            int size = 0;
            if (entry == values.end() || !parseInteger(entry->second, size) || size < 1)
                continue;

            int scale = 1;
            entry = values.find("Scale");
            if (entry != values.end() && (!parseInteger(entry->second, scale) || scale < 1))
                continue;

            int threshold = 2;
            entry = values.find("Threshold");
            if (entry != values.end() && !parseInteger(entry->second, threshold))
                continue;

            IconSizeType type = ICON_THRESHOLD;
            entry = values.find("Type");
            if (entry != values.end())
            {
                FXString typeName = entry->second.c_str();
                typeName = typeName.lower();
                if (typeName == "fixed")
                    type = ICON_FIXED;
                else if (typeName == "scalable")
                    type = ICON_SCALABLE;
                else if (typeName != "threshold")
                    continue;
            }

            int minSize = size, maxSize = size;
            if (type == ICON_SCALABLE)
            {
                entry = values.find("MinSize");
                if (entry != values.end() && !parseInteger(entry->second, minSize))
                    continue;
                entry = values.find("MaxSize");
                if (entry != values.end() && !parseInteger(entry->second, maxSize))
                    continue;
                if (minSize < 1 || maxSize < minSize)
                    continue;
            }

            ThemeDirectory directory;
            directory.path = theme + "/" + listed[i].c_str();
            directory.relativePath = listed[i].c_str();
            directory.size = size;
            directory.minSize = minSize;
            directory.maxSize = maxSize;
            directory.threshold = threshold;
            directory.scale = scale;
            directory.order = (int)i;
            directory.sizeType = type;
            directories.push_back(directory);
        }
        return !directories.empty();
    }

    void indexThemeDirectories(const std::vector<ThemeDirectory>& directories,
                               const std::vector<FXString>& roots, const FXString& id, ThemeIndex& index)
    {
        for (size_t d = 0; d < directories.size(); ++d)
        {
            for (size_t r = 0; r < roots.size(); ++r)
            {
                const FXString pathdir = roots[r] + "/" + id + "/" + directories[d].relativePath;
                DIR* folder = opendir(pathdir.text());
                if (!folder)
                    continue;
                struct dirent* entry;
                while ((entry = readdir(folder)) != NULL)
                {
                    if (entry->d_name[0] == '.')
                        continue;
                    const char* dot = strrchr(entry->d_name, '.');
                    if (!dot || (strcmp(dot, ".png") != 0 && strcmp(dot, ".svg") != 0 &&
                                 strcmp(dot, ".xpm") != 0))
                        continue;
                    FXString path = pathdir + "/" + entry->d_name;
                    struct stat info;
                    if (stat(path.text(), &info) != 0 || !S_ISREG(info.st_mode))
                        continue;
                    IconFile file;
                    file.size = directories[d].size;
                    file.minSize = directories[d].minSize;
                    file.maxSize = directories[d].maxSize;
                    file.threshold = directories[d].threshold;
                    file.scale = directories[d].scale;
                    file.directoryOrder = directories[d].order;
                    file.rootOrder = (int)r;
                    file.formatOrder = strcmp(dot, ".png") == 0 ? 0 : (strcmp(dot, ".svg") == 0 ? 1 : 2);
                    file.sizeType = directories[d].sizeType;
                    file.svg = strcmp(dot, ".svg") == 0;
                    file.path = path;
                    std::string name(entry->d_name, dot - entry->d_name);
                    index[name].push_back(file);
                }
                closedir(folder);
            }
        }
    }

    // Theme folder by id in any root
    FXString locateTheme(const std::vector<FXString>& roots, const FXString& id)
    {
        for (size_t i = 0; i < roots.size(); i++)
        {
            FXString dir = roots[i] + "/" + id;
            if (xf_existfile(dir + "/index.theme"))
            {
                return dir;
            }
        }
        return FXString();
    }

    // The theme followed by everything it inherits
    void inheritanceChain(const std::vector<FXString>& roots, const FXString& id, std::vector<FXString>& chain)
    {
        if (std::find(chain.begin(), chain.end(), id) != chain.end() || chain.size() > 256)
        {
            return;
        }
        FXString dir = locateTheme(roots, id);
        if (dir.empty())
        {
            return;
        }
        chain.push_back(id);
        const std::vector<std::string> parents = splitCommaSeparated(themeKey(dir + "/index.theme", "Inherits"));
        for (size_t i = 0; i < parents.size(); ++i)
        {
            const FXString parent = parents[i].c_str();
            if (!parent.empty())
            {
                inheritanceChain(roots, parent, chain);
            }
        }
    }

    int iconSizeDistance(const IconFile& file, int side)
    {
        const int requested = side;
        int minimum = file.size;
        int maximum = file.size;
        if (file.sizeType == ICON_SCALABLE)
        {
            minimum = file.minSize;
            maximum = file.maxSize;
        }
        else if (file.sizeType == ICON_THRESHOLD)
        {
            minimum = FXMAX(1, file.size - file.threshold);
            maximum = file.size + file.threshold;
        }
        minimum *= file.scale;
        maximum *= file.scale;
        const int nominal = file.size * file.scale;
        if (file.sizeType == ICON_FIXED)
            return abs(nominal - requested);
        if (requested < minimum)
            return minimum - requested;
        if (requested > maximum)
            return requested - maximum;
        return 0;
    }

    // Pick the nearest directory, retaining theme order and PNG/SVG/XPM priority for ties.
    const IconFile* pickFile(const std::vector<IconFile>& files, int side)
    {
        const IconFile* best = NULL;
        int bestDistance = 0x7fffffff;
        for (size_t i = 0; i < files.size(); i++)
        {
            const IconFile& f = files[i];
            const int distance = iconSizeDistance(f, side);
            if (!best || distance < bestDistance ||
                (distance == bestDistance && f.directoryOrder < best->directoryOrder) ||
                (distance == bestDistance && f.directoryOrder == best->directoryOrder &&
                 f.rootOrder < best->rootOrder) ||
                (distance == bestDistance && f.directoryOrder == best->directoryOrder &&
                 f.rootOrder == best->rootOrder &&
                 f.formatOrder < best->formatOrder))
            {
                best = &f;
                bestDistance = distance;
            }
        }
        return best;
    }

    // Width and height of a PNG file
    bool pngSize(const FXString& path, int& w, int& h)
    {
        FILE* fp = fopen(path.text(), "rb");
        if (!fp)
        {
            return false;
        }
        unsigned char head[24];
        size_t n = fread(head, 1, sizeof(head), fp);
        fclose(fp);
        if (n != sizeof(head) || memcmp(head + 1, "PNG", 3) != 0)
        {
            return false;
        }
        w = (head[16] << 24) | (head[17] << 16) | (head[18] << 8) | head[19];
        h = (head[20] << 24) | (head[21] << 16) | (head[22] << 8) | head[23];
        return w > 0 && h > 0;
    }

    bool runConverter(const FXString& converter, const FXString& svg, const FXString& out, int side, bool aspect = false)
    {
        FXString size = FXStringVal(side);
        char* argv[] = {(char*)converter.text(), (char*)"-w", (char*)size.text(), (char*)"-h", (char*)size.text(),
                        (char*)"-o", (char*)out.text(), (char*)svg.text(), aspect ? (char*)"-a" : NULL, NULL};
        pid_t pid;
        if (posix_spawn(&pid, converter.text(), NULL, NULL, argv, environ) != 0)
        {
            return false;
        }
        int status = 0;
        if (waitpid(pid, &status, 0) < 0)
        {
            return false;
        }
        return WIFEXITED(status) && WEXITSTATUS(status) == 0 && xf_existfile(out);
    }

    // Copy a PNG, resizing it when it does not already have the target size
    bool resizePng(FXApp* app, const FXString& src, const FXString& out, int side, int srcsize)
    {
        if (srcsize == side)
        {
            return FXFile::copy(src, out, true);
        }
        FXPNGIcon icon(app);
        FXFileStream in;
        if (!in.open(src, FXStreamLoad))
        {
            return false;
        }
        bool ok = icon.loadPixels(in);
        in.close();
        if (!ok)
        {
            return false;
        }
        icon.scale(side, side, 1);
        FXFileStream outstream;
        if (!outstream.open(out, FXStreamSave))
        {
            return false;
        }
        ok = icon.savePixels(outstream);
        outstream.close();
        return ok;
    }

    struct ActionIconCache
    {
        FXString key;
        bool initialized = false;
        bool catalogReady = false;
        std::vector<SystemActionIcon> catalog;
        std::map<std::string, FXString> resolved;
    };

    struct IndexedTheme
    {
        FXString key;
        ThemeIndex icons;
        std::vector<FXString> stampedPaths;
        std::vector<time_t> modified;
        std::vector<off_t> sizes;
        std::vector<bool> exists;
        uint64_t used = 0;
    };

    void themeIndexStamps(const FXString& metadataDirectory, const std::vector<FXString>& roots,
                          const FXString& id, const std::vector<ThemeDirectory>& directories,
                          std::vector<FXString>& paths, std::vector<time_t>& modified,
                          std::vector<off_t>& sizes, std::vector<bool>& exists)
    {
        paths.clear();
        paths.push_back(metadataDirectory + "/index.theme");
        for (size_t r = 0; r < roots.size(); ++r)
        {
            const FXString theme = roots[r] + "/" + id;
            paths.push_back(theme);
            for (size_t i = 0; i < directories.size(); ++i)
                paths.push_back(theme + "/" + directories[i].relativePath);
        }
        modified.resize(paths.size());
        sizes.resize(paths.size());
        exists.resize(paths.size());
        for (size_t i = 0; i < paths.size(); ++i)
        {
            struct stat info;
            exists[i] = stat(paths[i].text(), &info) == 0;
            modified[i] = exists[i] ? info.st_mtime : 0;
            sizes[i] = exists[i] ? info.st_size : 0;
        }
    }

    bool sameThemeIndexStamps(const IndexedTheme& theme, const std::vector<FXString>& paths,
                              const std::vector<time_t>& modified, const std::vector<off_t>& sizes,
                              const std::vector<bool>& exists)
    {
        if (theme.stampedPaths != paths || theme.modified != modified ||
            theme.sizes != sizes || theme.exists != exists)
            return false;
        for (size_t i = 0; i < paths.size(); ++i)
        {
            struct stat info;
            const bool existsNow = stat(paths[i].text(), &info) == 0;
            if (existsNow != theme.exists[i] ||
                (existsNow && (info.st_mtime != theme.modified[i] || info.st_size != theme.sizes[i])))
                return false;
        }
        return true;
    }

    const ThemeIndex* indexedTheme(const std::vector<FXString>& roots, const FXString& id)
    {
        static std::vector<IndexedTheme> cache;
        static uint64_t clock = 0;
        const FXString metadataDirectory = locateTheme(roots, id);
        if (metadataDirectory.empty())
            return NULL;
        std::vector<ThemeDirectory> directories;
        if (!readThemeDirectories(metadataDirectory, directories))
            return NULL;
        FXString key = id;
        for (size_t i = 0; i < roots.size(); ++i)
            key += "\n" + roots[i];
        std::vector<FXString> paths;
        std::vector<time_t> modified;
        std::vector<off_t> sizes;
        std::vector<bool> exists;
        themeIndexStamps(metadataDirectory, roots, id, directories, paths, modified, sizes, exists);
        for (size_t i = 0; i < cache.size(); ++i)
        {
            if (cache[i].key == key)
            {
                if (!sameThemeIndexStamps(cache[i], paths, modified, sizes, exists))
                {
                    cache.erase(cache.begin() + i);
                    break;
                }
                cache[i].used = ++clock;
                return &cache[i].icons;
            }
        }

        IndexedTheme entry;
        entry.key = key;
        entry.used = ++clock;
        entry.stampedPaths = paths;
        entry.modified = modified;
        entry.sizes = sizes;
        entry.exists = exists;
        indexThemeDirectories(directories, roots, id, entry.icons);
        if (cache.size() >= 4)
        {
            size_t oldest = 0;
            for (size_t i = 1; i < cache.size(); ++i)
                if (cache[i].used < cache[oldest].used) oldest = i;
            cache.erase(cache.begin() + oldest);
        }
        cache.push_back(entry);
        return &cache.back().icons;
    }

    FXString preferredActionTheme(FXApp* app)
    {
        FXString preferred = FXPath::name(app->reg().readStringEntry("SETTINGS", "iconpath", ""));
        if (preferred.right(strlen(SUFFIX)) == SUFFIX)
            return preferred.left(preferred.length() - strlen(SUFFIX));

        preferred.clear();
        const char* config = getenv("SWORDFISH_HOST_XDG_CONFIG_HOME");
        if (!config) { config = getenv("XDG_CONFIG_HOME"); }
        FXString base = config && *config ? FXString(config) : FXSystem::getHomeDirectory() + "/.config";
        const FXString files[] = {base + "/gtk-3.0/settings.ini", base + "/gtk-4.0/settings.ini",
                                  FXSystem::getHomeDirectory() + "/.gtkrc-2.0"};
        for (unsigned f = 0; f < sizeof(files) / sizeof(files[0]) && preferred.empty(); ++f)
        {
            FILE* input = fopen(files[f].text(), "r");
            if (!input) { continue; }
            char line[4096];
            while (fgets(line, sizeof(line), input))
            {
                FXString text = FXString(line).trim();
                if (text.before('=').trim() == "gtk-icon-theme-name")
                {
                    preferred = text.after('=').trim();
                    if (preferred.length() >= 2 && preferred[0] == '"' && preferred[preferred.length() - 1] == '"')
                        preferred = preferred.mid(1, preferred.length() - 2);
                    break;
                }
            }
            fclose(input);
        }
        return preferred;
    }

    ActionIconCache& actionIconCache(FXApp* app, std::vector<FXString>& roots, FXString& preferred)
    {
        roots = themeRoots();
        preferred = preferredActionTheme(app);
        FXString key = preferred;
        for (size_t r = 0; r < roots.size(); ++r) { key += "\n" + roots[r]; }
        static ActionIconCache cache;
        if (!cache.initialized || key != cache.key)
        {
            cache.key = key;
            cache.initialized = true;
            cache.catalogReady = false;
            cache.catalog.clear();
            cache.resolved.clear();
        }
        return cache;
    }

    std::vector<FXString> actionIconThemeChain(const std::vector<FXString>& roots, const FXString& preferred)
    {
        std::vector<FXString> chain;
        inheritanceChain(roots, preferred, chain);
        inheritanceChain(roots, "Adwaita", chain);
        inheritanceChain(roots, "hicolor", chain);
        std::set<std::string> available;
        for (size_t r = 0; r < roots.size(); ++r)
        {
            DIR* dir = opendir(roots[r].text());
            if (!dir) { continue; }
            struct dirent* entry;
            while ((entry = readdir(dir)))
            {
                if (entry->d_name[0] != '.' && xf_existfile(roots[r] + "/" + entry->d_name + "/index.theme"))
                    available.insert(entry->d_name);
            }
            closedir(dir);
        }
        for (std::set<std::string>::const_iterator it = available.begin(); it != available.end(); ++it)
            inheritanceChain(roots, it->c_str(), chain);
        return chain;
    }

    FXString actionIconPath(const std::vector<IconFile>& files)
    {
        std::vector<IconFile> raster;
        for (size_t f = 0; f < files.size(); ++f)
            if (!files[f].svg) { raster.push_back(files[f]); }
        const IconFile* file = pickFile(raster.empty() ? files : raster, 48);
        return file ? file->path : FXString::null;
    }

    void cacheActionIconNames(ActionIconCache& cache, const std::vector<FXString>& roots,
                              const FXString& preferred, const std::vector<FXString>& names)
    {
        if (cache.catalogReady) { return; }
        std::set<std::string> wanted;
        for (size_t i = 0; i < names.size(); ++i)
        {
            const FXString& name = names[i];
            if (!name.empty() && !name.contains('/') && !name.contains('\\') &&
                !cache.resolved.count(name.text()))
                wanted.insert(name.text());
        }
        if (wanted.empty()) { return; }

        std::vector<FXString> chain = actionIconThemeChain(roots, preferred);
        for (size_t t = 0; t < chain.size() && !wanted.empty(); ++t)
        {
            for (size_t r = 0; r < roots.size() && !wanted.empty(); ++r)
            {
                ThemeIndex index;
                indexTheme(roots[r] + "/" + chain[t], -1, false, wanted, index, 0, true, true);
                for (ThemeIndex::const_iterator it = index.begin(); it != index.end(); ++it)
                {
                    FXString path = actionIconPath(it->second);
                    if (!path.empty())
                    {
                        cache.resolved[it->first] = path;
                        wanted.erase(it->first);
                    }
                }
            }
        }
        for (size_t r = 0; r < roots.size() && !wanted.empty(); ++r)
        {
            ThemeIndex index;
            indexTheme(FXPath::directory(roots[r]) + "/pixmaps", 48, true, wanted, index, 0, true, true);
            for (ThemeIndex::const_iterator it = index.begin(); it != index.end(); ++it)
            {
                if (!it->second.empty())
                {
                    cache.resolved[it->first] = it->second[0].path;
                    wanted.erase(it->first);
                }
            }
        }
        for (std::set<std::string>::const_iterator it = wanted.begin(); it != wanted.end(); ++it)
            cache.resolved[*it] = FXString::null;
    }
}


const char* systemThemeSuffix()
{
    return SUFFIX;
}


void scanSystemThemes(std::vector<SystemTheme>& themes)
{
    std::vector<FXString> roots = themeRoots();
    std::set<std::string> seen;
    for (size_t r = 0; r < roots.size(); r++)
    {
        DIR* d = opendir(roots[r].text());
        if (!d)
        {
            continue;
        }
        std::vector<SystemTheme> found;
        struct dirent* entry;
        while ((entry = readdir(d)) != NULL)
        {
            if (entry->d_name[0] == '.' || seen.count(entry->d_name))
            {
                continue;
            }
            FXString id = entry->d_name;
            if (id == "hicolor" || id == "locolor" || id == "default")
            {
                continue;
            }
            FXString index = roots[r] + "/" + id + "/index.theme";
            if (!xf_existfile(index) || themeKey(index, "Hidden") == "true" || !hasThemeDirectories(index))
            {
                continue;
            }
            SystemTheme theme;
            theme.id = id;
            theme.name = themeKey(index, "Name");
            if (theme.name.empty())
            {
                theme.name = id;
            }
            theme.dir = roots[r] + "/" + id;
            seen.insert(entry->d_name);
            found.push_back(theme);
        }
        closedir(d);
        themes.insert(themes.end(), found.begin(), found.end());
    }
    std::sort(themes.begin(), themes.end(), [](const SystemTheme& a, const SystemTheme& b)
              { return FXString(a.name).lower() < FXString(b.name).lower(); });
}


FXbool isFreedesktopIconTheme(const FXString& directory)
{
    const FXString index = directory + "/index.theme";
    return xf_existfile(index) && hasThemeDirectories(index);
}

FXbool isHiddenFreedesktopIconTheme(const FXString& directory)
{
    const FXString index = directory + "/index.theme";
    return xf_existfile(index) && themeKey(index, "Hidden") == "true";
}


FXString resolveFreedesktopIcon(const FXString& directory, const FXString& name, FXint size)
{
    if (name.empty() || name.contains('/') || name.contains('\\') || size < 1 ||
        !isFreedesktopIconTheme(directory))
        return FXString::null;

    std::vector<FXString> roots;
    addRoot(roots, FXPath::directory(xf_realpath(directory)));
    const std::vector<FXString> hostRoots = themeRoots();
    for (size_t i = 0; i < hostRoots.size(); ++i) addRoot(roots, hostRoots[i]);

    std::vector<FXString> chain;
    inheritanceChain(roots, FXPath::name(xf_realpath(directory)), chain);
    inheritanceChain(roots, "hicolor", chain);
    for (size_t i = 0; i < chain.size(); ++i)
    {
        const ThemeIndex* index = indexedTheme(roots, chain[i]);
        if (!index)
            continue;
        ThemeIndex::const_iterator icon = index->find(name.text());
        if (icon == index->end())
            continue;
        std::vector<IconFile> usable;
        for (size_t f = 0; f < icon->second.size(); ++f)
        {
            struct stat info;
            if (stat(icon->second[f].path.text(), &info) == 0 && S_ISREG(info.st_mode))
                usable.push_back(icon->second[f]);
        }
        const IconFile* file = pickFile(usable, size);
        if (file) return file->path;
    }
    return FXString::null;
}


FXString resolveMappedFreedesktopIcon(const FXString& directory, const FXString& legacyName, FXint size,
                                      const FXString& mapfile)
{
    typedef std::map<std::string, std::vector<std::string> > LegacyIconMap;
    static std::map<std::string, LegacyIconMap> cache;
    const FXString realMap = xf_realpath(mapfile);
    std::map<std::string, LegacyIconMap>::iterator cached = cache.find(realMap.text());
    if (cached == cache.end())
    {
        LegacyIconMap mappings;
        FILE* file = fopen(realMap.text(), "r");
        if (file)
        {
            char buffer[4096];
            while (fgets(buffer, sizeof(buffer), file))
            {
                FXString line = FXString(buffer).trim();
                if (line.empty() || line[0] == '#' || !line.contains('=')) continue;
                FXString key = line.before('=').trim();
                std::vector<std::string>& names = mappings[key.text()];
                const std::vector<std::string> alternatives = splitCommaSeparated(line.after('='));
                for (size_t i = 0; i < alternatives.size(); ++i)
                {
                    names.push_back(alternatives[i]);
                }
            }
            fclose(file);
        }
        cached = cache.insert(std::make_pair(realMap.text(), mappings)).first;
    }

    FXString key = FXPath::name(legacyName);
    const FXint extension = key.rfind('.');
    if (extension >= 0) key = key.left(extension);
    LegacyIconMap::const_iterator mapped = cached->second.find(key.text());
    if (mapped == cached->second.end()) return FXString::null;
    for (size_t i = 0; i < mapped->second.size(); ++i)
    {
        FXString path = resolveFreedesktopIcon(directory, mapped->second[i].c_str(), size);
        if (!path.empty()) return path;
    }
    return FXString::null;
}


FXString systemThemeFolder(const FXString& id)
{
    FXString base;
    const char* portabledata = getenv("SWORDFISH_PORTABLE_DATA");
    if (portabledata && *portabledata)
    {
        base = FXString(portabledata) + "/icons";
    }
    else
    {
        const char* config = getenv("XDG_CONFIG_HOME");
        base = ((config && *config) ? FXString(config) : FXSystem::getHomeDirectory() + "/.config") + "/swordfish/icons";
    }
    return base + "/" + id + SUFFIX;
}


FXString findIconConverter()
{
    FXString local = FXPath::directory(execpath) + "/rsvg-convert";
    if (xf_existfile(local))
    {
        return local;
    }
    const char* path = getenv("PATH");
    FXString list = path ? path : "";
    for (int i = 0; i < list.contains(':') + 1; i++)
    {
        FXString candidate = list.section(':', i) + "/rsvg-convert";
        if (!list.section(':', i).empty() && xf_existfile(candidate))
        {
            return candidate;
        }
    }
    return FXString();
}

const std::vector<SystemActionIcon>& systemActionIcons(FXApp* app)
{
    std::vector<FXString> roots;
    FXString preferred;
    ActionIconCache& cache = actionIconCache(app, roots, preferred);
    if (cache.catalogReady) { return cache.catalog; }

    std::vector<FXString> chain = actionIconThemeChain(roots, preferred);
    std::map<std::string, FXString> chosen;
    std::map<std::string, SystemActionIcon::Category> categories;
    const std::set<std::string> wanted;
    for (size_t t = 0; t < chain.size(); ++t)
    {
        // A theme may be split across ~/.icons and several XDG roots.
        for (size_t r = 0; r < roots.size(); ++r)
        {
            ThemeIndex index;
            FXString directory = roots[r] + "/" + chain[t];
            IconContexts contexts = iconContexts(directory);
            indexTheme(directory, -1, false, wanted, index, 0, true);
            for (ThemeIndex::const_iterator it = index.begin(); it != index.end(); ++it)
            {
                if (chosen.count(it->first)) { continue; }
                FXString path = actionIconPath(it->second);
                if (!path.empty())
                {
                    chosen[it->first] = path;
                    categories[it->first] = iconCategory(directory, path, contexts);
                }
            }
        }
    }
    for (size_t r = 0; r < roots.size(); ++r)
    {
        ThemeIndex index;
        indexTheme(FXPath::directory(roots[r]) + "/pixmaps", 48, true, wanted, index, 0, true);
        for (ThemeIndex::const_iterator it = index.begin(); it != index.end(); ++it)
            if (!chosen.count(it->first) && !it->second.empty()) { chosen[it->first] = it->second[0].path; }
    }
    for (std::map<std::string, FXString>::const_iterator it = chosen.begin(); it != chosen.end(); ++it)
    {
        SystemActionIcon item; item.name = it->first.c_str(); item.path = it->second;
        std::map<std::string, SystemActionIcon::Category>::const_iterator category = categories.find(it->first);
        if (category != categories.end()) { item.category = category->second; }
        cache.catalog.push_back(item);
    }
    cache.catalogReady = true;
    return cache.catalog;
}

void prefetchSystemActionIcons(FXApp* app, const std::vector<FXString>& names)
{
    if (names.empty()) { return; }
    std::vector<FXString> roots;
    FXString preferred;
    ActionIconCache& cache = actionIconCache(app, roots, preferred);
    cacheActionIconNames(cache, roots, preferred, names);
}

FXString resolveSystemActionIcon(FXApp* app, const FXString& name)
{
    if (name.empty() || name.contains('/') || name.contains('\\')) { return FXString::null; }
    std::vector<FXString> roots;
    FXString preferred;
    ActionIconCache& cache = actionIconCache(app, roots, preferred);
    if (cache.catalogReady)
    {
        size_t first = 0, last = cache.catalog.size();
        while (first < last)
        {
            size_t mid = first + (last - first) / 2;
            if (cache.catalog[mid].name < name) { first = mid + 1; }
            else { last = mid; }
        }
        return first < cache.catalog.size() && cache.catalog[first].name == name ?
               cache.catalog[first].path : FXString::null;
    }
    if (!cache.resolved.count(name.text()))
        cacheActionIconNames(cache, roots, preferred, std::vector<FXString>(1, name));
    std::map<std::string, FXString>::const_iterator it = cache.resolved.find(name.text());
    return it != cache.resolved.end() ? it->second : FXString::null;
}

FXString portableCustomActionIconReference(const FXString& relative)
{
    FXString encoded = BackgroundEffect::textureReference(relative);
    return encoded.empty() ? FXString::null : FXString("portable-action:") + encoded;
}

FXString customActionIconPath(const FXString& value)
{
    const FXString prefix = "portable-action:";
    if (value.left(prefix.length()) != prefix) { return value; }
    const char* root = getenv("SWORDFISH_PORTABLE_DATA");
    FXString relative;
    if (!root || !*root ||
        !BackgroundEffect::textureRelativePath(value.mid(prefix.length(), value.length() - prefix.length()), relative))
        return FXString::null;

    FXString path = FXPath::absolute(root);
    struct stat info;
    if (stat(path.text(), &info) != 0 || !S_ISDIR(info.st_mode)) { return FXString::null; }
    for (const char* component : {"icons", "custom-actions"})
    {
        path += PATHSEPSTRING + FXString(component);
        if (lstat(path.text(), &info) != 0 || !S_ISDIR(info.st_mode)) { return FXString::null; }
    }
    const FXint last = relative.contains('/');
    for (FXint i = 0; i <= last; ++i)
    {
        path += PATHSEPSTRING + relative.section('/', i);
        if (lstat(path.text(), &info) != 0 ||
            (i == last ? !S_ISREG(info.st_mode) : !S_ISDIR(info.st_mode)))
            return FXString::null;
    }
    return path;
}

FXIcon* loadCustomActionIcon(FXApp* app, const FXString& value, FXint side, bool cacheSvg, bool upscale)
{
    if (value.empty() || side < 1) { return NULL; }
    FXString path = value.left(6) == "theme:" ? resolveSystemActionIcon(app, value.mid(6, value.length() - 6)) :
                                               customActionIconPath(value);
    if (path.empty() || !xf_existfile(path)) { return NULL; }
    FXString extension = FXPath::extension(path).lower();
    FXString temporary;
    if (extension == "svg")
    {
        FXString converter = findIconConverter();
        if (converter.empty()) { return NULL; }
        FXString output;
        if (cacheSvg)
        {
            const char* cache = getenv("XDG_CACHE_HOME");
            FXString directory = (cache && *cache ? FXString(cache) : FXSystem::getHomeDirectory() + "/.cache") +
                                 "/swordfish/action-icons";
            if (!xf_isdirectory(directory) && xf_mkpath(directory.text(), 0700) != 0) { return NULL; }
            struct stat info;
            if (stat(path.text(), &info) != 0) { return NULL; }
            FXString signature = path + ":" + FXStringVal((FXlong)info.st_mtime) + ":" +
                                 FXStringVal((FXlong)info.st_size) + ":" + FXStringVal(side);
            uint64_t hash = 1469598103934665603ULL;
            for (int i = 0; i < signature.length(); ++i)
                { hash = (hash ^ (unsigned char)signature[i]) * 1099511628211ULL; }
            char filename[32];
            snprintf(filename, sizeof(filename), "%016llx.png", (unsigned long long)hash);
            output = directory + "/" + filename;
            if (!xf_existfile(output))
            {
                FXString pending = output + "." + FXStringVal((FXint)getpid()) + ".png";
                if (!runConverter(converter, path, pending, side, true))
                { FXFile::remove(pending); return NULL; }
                if (!FXFile::rename(pending, output)) { FXFile::remove(pending); return NULL; }
            }
        }
        else
        {
            char directory[] = "/tmp/swordfish-icon-XXXXXX";
            if (!mkdtemp(directory)) { return NULL; }
            temporary = FXString(directory) + "/icon.png";
            output = temporary;
            if (!runConverter(converter, path, output, side, true))
            {
                unlink(temporary.text());
                rmdir(directory);
                return NULL;
            }
        }
        path = output;
    }
    else if (extension != "png" && extension != "jpg" && extension != "jpeg" && extension != "xpm")
    { return NULL; }
    FXIconSource source(app);
    FXIcon* image = source.loadScaledIconFile(path, side, 1);
    if (!temporary.empty())
    {
        unlink(temporary.text());
        rmdir(FXPath::directory(temporary).text());
    }
    if (!image) { return NULL; }
    FXint width = image->getWidth(), height = image->getHeight();
    if (width < 1 || height < 1) { delete image; return NULL; }
    if (width > side || height > side || (upscale && width < side && height < side))
    {
        if (width >= height) { height = FXMAX(1, (FXlong)height * side / width); width = side; }
        else { width = FXMAX(1, (FXlong)width * side / height); height = side; }
        image->scale(width, height);
    }
    image->create();
    return image;
}


int convertSystemTheme(FXApp* app, const SystemTheme& theme, const FXString& mapfile,
                       const FXString& defaultdir, const FXString& dest, FXString& error,
                       SystemIconProgress progress, void* userdata)
{
    // Parse the mapping file: swordfish name = freedesktop name, alternatives...
    std::vector<std::pair<std::string, std::vector<std::string> > > mapping;
    std::set<std::string> wanted;
    FILE* fp = fopen(mapfile.text(), "r");
    if (!fp)
    {
        error = "Icon mapping file not found: " + mapfile;
        return -1;
    }
    char line[4096];
    while (fgets(line, sizeof(line), fp))
    {
        FXString text = FXString(line).trim();
        if (text.empty() || text[0] == '#' || !text.contains('='))
        {
            continue;
        }
        std::string name = text.before('=').trim().text();
        std::vector<std::string> names = splitCommaSeparated(text.after('='));
        for (size_t i = 0; i < names.size(); ++i)
            wanted.insert(names[i]);
        mapping.push_back(std::make_pair(name, names));
    }
    fclose(fp);

    // Index the theme and what it inherits
    std::vector<FXString> roots = themeRoots();
    std::vector<FXString> chain;
    inheritanceChain(roots, theme.id, chain);
    if (chain.empty())
    {
        error = "Icon theme not found: " + theme.id;
        return -1;
    }
    std::vector<ThemeIndex> indexes(chain.size());
    for (size_t i = 0; i < chain.size(); i++)
    {
        indexTheme(locateTheme(roots, chain[i]), -1, false, wanted, indexes[i], 0);
    }

    FXString converter = findIconConverter();

    // Build in a temporary folder and rename when complete
    FXString tmp = dest + ".tmp";
    FXFile::removeFiles(tmp, true);
    FXString parent = FXPath::directory(dest);
    if (!xf_isdirectory(parent) && !FXDir::create(parent))
    {
        error = "Cannot create folder: " + parent;
        return -1;
    }
    if (!FXDir::create(tmp))
    {
        error = "Cannot create folder: " + tmp;
        return -1;
    }

    // Start with a complete copy of the default theme
    DIR* d = opendir(defaultdir.text());
    if (!d)
    {
        error = "Default icons not found: " + defaultdir;
        FXFile::removeFiles(tmp, true);
        return -1;
    }
    struct dirent* entry;
    while ((entry = readdir(d)) != NULL)
    {
        const char* dot = strrchr(entry->d_name, '.');
        if (dot && strcmp(dot, ".png") == 0)
        {
            FXFile::copy(defaultdir + "/" + entry->d_name, tmp + "/" + entry->d_name, true);
        }
    }
    closedir(d);

    int converted = 0, failedsvg = 0;
    int total = (int)mapping.size();
    for (int m = 0; m < total; m++)
    {
        const std::string& name = mapping[m].first;
        const std::vector<std::string>& alts = mapping[m].second;
        FXString reference = defaultdir + "/" + name.c_str() + ".png";
        int w, h;
        if (progress && (m % 3) == 0)
        {
            progress(m, total, userdata);
        }
        if (!pngSize(reference, w, h))
        {
            continue;
        }
        int side = FXMIN(w, h);
        FXString out = tmp + "/" + name.c_str() + ".png";
        bool done = false;
        for (size_t a = 0; a < alts.size() && !done; a++)
        {
            for (size_t t = 0; t < indexes.size() && !done; t++)
            {
                ThemeIndex::const_iterator it = indexes[t].find(alts[a]);
                if (it == indexes[t].end())
                {
                    continue;
                }
                const IconFile* file = pickFile(it->second, side);
                if (!file)
                {
                    continue;
                }
                if (file->svg)
                {
                    if (converter.empty())
                    {
                        failedsvg++;
                        continue;
                    }
                    done = runConverter(converter, file->path, out, side);
                }
                else
                {
                    done = resizePng(app, file->path, out, side, file->size);
                }
            }
        }
        if (done)
        {
            converted++;
        }
        else if (!xf_existfile(out))
        {
            FXFile::copy(reference, out, true);
        }
    }
    if (progress)
    {
        progress(total, total, userdata);
    }

    if (converted == 0)
    {
        error = converter.empty() && failedsvg > 0 ? "The SVG converter (rsvg-convert) is not available" : "No matching icons were found in this theme";
        FXFile::removeFiles(tmp, true);
        return -1;
    }

    FXFile::removeFiles(dest, true);
    if (!FXDir::rename(tmp, dest))
    {
        error = "Cannot store the converted theme in " + dest;
        FXFile::removeFiles(tmp, true);
        return -1;
    }
    appLog(APP_LOG_SETTINGS, "system-icons-converted",
           "theme=\"" + theme.id + "\" icons=" + FXStringVal(converted) + "/" + FXStringVal(total) + " dest=\"" + dest + "\"");
    return converted;
}
