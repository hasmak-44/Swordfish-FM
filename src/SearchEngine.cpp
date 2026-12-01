// Background file name search: walks a folder tree without an index and reports matches in batches

#include <glib.h>
#include <atomic>
#include <deque>
#include <mutex>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <regex.h>
#include <sys/stat.h>
#include <unistd.h>

#include "SearchEngine.h"


namespace
{
int (*scanGenerationHook)() = nullptr;
void (*scanBeginHook)() = nullptr;
void (*scanEndHook)() = nullptr;

const size_t MaxUnreadable = 1000;
const size_t FlushEvery = 256;
const gint64 FlushInterval = 25000;  // microseconds


// Case folding: ASCII is folded in place, other text through GLib so accented letters also match
void foldName(const char* name, bool casefold, std::string& out)
{
    out.assign(name);
    if (!casefold)
    {
        return;
    }
    bool ascii = true;
    for (char& c : out)
    {
        if ((unsigned char)c >= 0x80)
        {
            ascii = false;
        }
        if (c >= 'A' && c <= 'Z')
        {
            c = c - 'A' + 'a';
        }
    }
    if (!ascii && g_utf8_validate(name, -1, NULL))
    {
        gchar* folded = g_utf8_casefold(name, -1);
        out.assign(folded);
        g_free(folded);
    }
}


class NameMatcher
{
public:
    ~NameMatcher()
    {
        if (compiled)
        {
            regfree(&re);
        }
    }

    bool init(const SearchQuery& query, std::string& error)
    {
        casefold = !query.matchcase;
        regexmode = query.regex;
        if (regexmode)
        {
            if (query.text.empty())
            {
                regexmode = false;
                return true;
            }
            int flags = REG_EXTENDED | REG_NOSUB | (casefold ? REG_ICASE : 0);
            int rc = regcomp(&re, query.text.c_str(), flags);
            if (rc != 0)
            {
                char message[256];
                regerror(rc, &re, message, sizeof(message));
                error = message;
                return false;
            }
            compiled = true;
            return true;
        }
        const char* p = query.text.c_str();
        while (*p)
        {
            while (*p == ' ' || *p == '\t')
            {
                p++;
            }
            const char* start = p;
            while (*p && *p != ' ' && *p != '\t')
            {
                p++;
            }
            if (p > start)
            {
                Word word;
                foldName(std::string(start, p - start).c_str(), casefold, word.text);
                word.wildcard = word.text.find_first_of("*?[") != std::string::npos;
                words.push_back(word);
            }
        }
        return true;
    }

    bool match(const char* name)
    {
        if (regexmode)
        {
            return regexec(&re, name, 0, NULL, 0) == 0;
        }
        if (words.empty())
        {
            return true;
        }
        foldName(name, casefold, folded);
        for (const Word& word : words)
        {
            if (word.wildcard)
            {
                if (fnmatch(word.text.c_str(), folded.c_str(), 0) != 0)
                {
                    return false;
                }
            }
            else if (folded.find(word.text) == std::string::npos)
            {
                return false;
            }
        }
        return true;
    }
private:
    struct Word
    {
        std::string text;
        bool wildcard = false;
    };
    std::vector<Word> words;
    std::string folded;
    regex_t re;
    bool compiled = false;
    bool regexmode = false;
    bool casefold = true;
};


const std::unordered_map<std::string, unsigned>& extensionTypes()
{
    static const std::unordered_map<std::string, unsigned> table = []()
    {
        std::unordered_map<std::string, unsigned> t;
        const char* documents[] =
        {
            "pdf", "doc", "docx", "odt", "ott", "rtf", "txt", "md", "markdown", "rst", "tex", "epub", "mobi",
            "djvu", "xps", "ods", "ots", "xls", "xlsx", "csv", "tsv", "odp", "otp", "ppt", "pptx", "odg", "odf",
            "abw", "pages", "numbers", "key", "wpd", "wps", "fb2", "org", "html", "htm", "xhtml", "chm", NULL
        };
        const char* images[] =
        {
            "jpg", "jpeg", "jpe", "png", "gif", "bmp", "svg", "svgz", "webp", "tif", "tiff", "ico", "heic", "heif",
            "avif", "jxl", "xcf", "psd", "kra", "ora", "raw", "cr2", "cr3", "nef", "arw", "dng", "orf", "rw2",
            "pef", "srw", "xpm", "xbm", "ppm", "pgm", "pbm", "pcx", "tga", "eps", "ai", "jp2", NULL
        };
        const char* audio[] =
        {
            "mp3", "flac", "ogg", "oga", "opus", "wav", "m4a", "aac", "wma", "aiff", "aif", "ape", "mka", "mid",
            "midi", "alac", "wv", "ac3", "dts", "amr", "au", "spx", "m4b", "mpc", NULL
        };
        const char* video[] =
        {
            "mp4", "mkv", "avi", "mov", "webm", "wmv", "flv", "m4v", "mpg", "mpeg", "ts", "m2ts", "mts", "3gp",
            "3g2", "ogv", "vob", "divx", "rm", "rmvb", "asf", "f4v", NULL
        };
        const char* archives[] =
        {
            "zip", "tar", "gz", "tgz", "bz2", "tbz", "tbz2", "xz", "txz", "zst", "tzst", "lz", "lzma", "tlz",
            "7z", "rar", "iso", "img", "deb", "rpm", "cab", "arj", "lzh", "z", "cpio", "ar", "jar", "war", "apk",
            "appimage", "squashfs", "snap", "dmg", NULL
        };
        struct
        {
            const char** names;
            unsigned type;
        } groups[] =
        {
            { documents, SearchQuery::TYPE_DOCUMENTS }, { images, SearchQuery::TYPE_IMAGES },
            { audio, SearchQuery::TYPE_AUDIO }, { video, SearchQuery::TYPE_VIDEO },
            { archives, SearchQuery::TYPE_ARCHIVES }
        };
        for (auto& group : groups)
        {
            for (const char** n = group.names; *n; n++)
            {
                t[*n] |= group.type;
            }
        }
        return t;
    }();
    return table;
}


std::string lowerExtension(const char* name)
{
    const char* dot = strrchr(name, '.');
    if (!dot || dot == name || !dot[1])
    {
        return std::string();
    }
    std::string ext(dot + 1);
    for (char& c : ext)
    {
        if (c >= 'A' && c <= 'Z')
        {
            c = c - 'A' + 'a';
        }
    }
    return ext;
}


std::string cleanRoot(const std::string& root)
{
    std::string path = root;
    while (path.size() > 1 && path[path.size() - 1] == '/')
    {
        path.erase(path.size() - 1);
    }
    return path;
}


bool resolvePath(const std::string& path, std::string& result)
{
    char* resolved = realpath(path.c_str(), NULL);
    if (!resolved)
    {
        return false;
    }
    result = cleanRoot(resolved);
    free(resolved);
    return true;
}


bool isInside(const std::string& path, const std::string& folder)
{
    if (folder == "/")
    {
        return true;
    }
    return path == folder || (path.size() > folder.size() && path.compare(0, folder.size(), folder) == 0 &&
                              path[folder.size()] == '/');
}
}


struct SearchShared
{
    std::atomic<int> refs{ 2 };                         // Owner + thread
    std::atomic<bool> cancel{ false };
    std::atomic<bool> done{ false };
    std::atomic<bool> aborted{ false };
    std::atomic<bool> limited{ false };
    std::atomic<unsigned long long> checked{ 0 };
    std::atomic<unsigned long long> found{ 0 };
    std::atomic<unsigned long long> unreadableCount{ 0 };
    std::mutex lock;
    std::vector<std::string> pending;
    std::vector<std::string> unreadable;
    SearchQuery query;

};


namespace
{
void releaseShared(SearchShared* s)
{
    if (s->refs.fetch_sub(1) == 1)
    {
        delete s;
    }
}


void flushResults(SearchShared* s, std::vector<std::string>& local)
{
    if (local.empty())
    {
        return;
    }
    std::unique_lock<std::mutex> guard(s->lock);
    if (s->pending.empty())
    {
        s->pending.swap(local);
    }
    else
    {
        for (std::string& path : local)
        {
            s->pending.push_back(std::move(path));
        }
    }
    local.clear();
}


void addUnreadable(SearchShared* s, const std::string& path)
{
    std::unique_lock<std::mutex> guard(s->lock);
    if (s->unreadable.size() < MaxUnreadable)
    {
        s->unreadable.push_back(path);
    }
    ++s->unreadableCount;
}


void walk(SearchShared* s)
{
    const SearchQuery& q = s->query;
    NameMatcher matcher;
    std::string error;
    if (!matcher.init(q, error))
    {
        return;
    }
    const int generation = scanGenerationHook ? scanGenerationHook() : 0;
    auto stopping = [&]()
    {
        if (s->cancel.load(std::memory_order_relaxed))
        {
            return true;
        }
        if (scanGenerationHook && scanGenerationHook() != generation)
        {
            s->aborted = true;
            return true;
        }
        return false;
    };

    const std::string root = cleanRoot(q.root);
    struct stat rootinfo;
    if (stat(root.c_str(), &rootinfo) != 0)
    {
        addUnreadable(s, root);
        return;
    }

    std::string resolvedRoot;
    if (!resolvePath(root, resolvedRoot))
    {
        addUnreadable(s, root);
        return;
    }

    // Kernel and runtime folders are only searched when the search starts inside them
    std::unordered_set<std::string> skipped;
    const char* system[] = { "/proc", "/sys", "/dev", "/run" };
    for (const char* folder : system)
    {
        if (!isInside(resolvedRoot, folder))
        {
            skipped.insert(folder);
        }
    }
    std::vector<std::string> excluded;
    for (const std::string& folder : q.excluded)
    {
        std::string resolved;
        excluded.push_back(resolvePath(folder, resolved) ? resolved : cleanRoot(folder));
    }
    auto isExcluded = [&](const std::string& path)
    {
        for (const std::string& folder : excluded)
        {
            if (isInside(path, folder))
            {
                return true;
            }
        }
        return false;
    };
    if (isExcluded(resolvedRoot))
    {
        return;
    }
    std::set<std::pair<dev_t, ino_t> > visited;
    visited.insert(std::make_pair(rootinfo.st_dev, rootinfo.st_ino));

    const bool sizefilter = q.minsize >= 0 || q.maxsize >= 0;
    const bool needstat = sizefilter || q.modifiedfrom || q.modifiedto;

    typedef std::pair<std::string, std::string> Folder;
    std::deque<Folder> queue;
    queue.push_back(std::make_pair(root, resolvedRoot));
    std::vector<std::string> local;
    std::string path;
    bool isroot = true;
    gint64 lastFlush = g_get_monotonic_time();

    while (!queue.empty() && !s->limited.load(std::memory_order_relaxed) && !stopping())
    {
        const Folder dir = std::move(queue.front());
        queue.pop_front();

        if (scanBeginHook)
        {
            scanBeginHook();
        }
        int fd = open(dir.first.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOCTTY);
        if (fd < 0)
        {
            if (errno != ENOENT && errno != ENOTDIR)
            {
                addUnreadable(s, dir.first);
            }
            if (scanEndHook)
            {
                scanEndHook();
            }
            continue;
        }
        struct stat dirinfo;
        if (!isroot)
        {
            if (fstat(fd, &dirinfo) != 0)
            {
                addUnreadable(s, dir.first);
                close(fd);
                if (scanEndHook)
                {
                    scanEndHook();
                }
                continue;
            }
            const bool otherdrive = q.samedrive && dirinfo.st_dev != rootinfo.st_dev;
            const bool loop = q.followlinks && !visited.insert(std::make_pair(dirinfo.st_dev, dirinfo.st_ino)).second;
            if (otherdrive || loop)
            {
                close(fd);
                if (scanEndHook)
                {
                    scanEndHook();
                }
                continue;
            }
        }
        isroot = false;
        DIR* d = fdopendir(fd);
        if (!d)
        {
            addUnreadable(s, dir.first);
            close(fd);
            if (scanEndHook)
            {
                scanEndHook();
            }
            continue;
        }

        path = dir.first;
        if (path != "/")
        {
            path += '/';
        }
        const size_t base = path.size();
        unsigned long long counted = 0;
        struct dirent* entry;
        while (!stopping())
        {
            errno = 0;
            entry = readdir(d);
            if (!entry)
            {
                if (errno == EINTR) continue;
                if (errno) addUnreadable(s, dir.first);
                break;
            }
            if (!local.empty() && g_get_monotonic_time() - lastFlush >= FlushInterval)
            {
                flushResults(s, local);
                lastFlush = g_get_monotonic_time();
            }
            const char* name = entry->d_name;
            if (name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2])))
            {
                continue;
            }
            if ((++counted & 1023) == 0)
            {
                s->checked.fetch_add(1024, std::memory_order_relaxed);
            }
            if (!q.hidden && name[0] == '.')
            {
                continue;
            }
            path.resize(base);
            path += name;

            bool isdir = false, islink = false;
            if (entry->d_type == DT_UNKNOWN)
            {
                struct stat info;
                if (fstatat(fd, name, &info, AT_SYMLINK_NOFOLLOW) == 0)
                {
                    isdir = S_ISDIR(info.st_mode);
                    islink = S_ISLNK(info.st_mode);
                }
            }
            else
            {
                isdir = entry->d_type == DT_DIR;
                islink = entry->d_type == DT_LNK;
            }
            bool linkdir = false;
            if (islink && q.followlinks)
            {
                struct stat target;
                linkdir = fstatat(fd, name, &target, 0) == 0 && S_ISDIR(target.st_mode);
            }

            if (isdir || linkdir)
            {
                std::string resolved = dir.second == "/" ? "/" + std::string(name) : dir.second + "/" + name;
                if (linkdir && !resolvePath(path, resolved))
                {
                    addUnreadable(s, path);
                    continue;
                }
                if (isExcluded(resolved))
                {
                    continue;
                }
                bool skipSystem = false;
                for (const std::string& folder : skipped)
                {
                    if (isInside(resolved, folder) &&
                        !(folder == "/run" && isInside(resolved, "/run/media")))
                    {
                        skipSystem = true;
                        break;
                    }
                }
                if (!skipSystem)
                {
                    queue.push_back(std::make_pair(path, resolved));
                }
                else if (resolved == "/run" && !isExcluded(resolved + "/media"))
                {
                    // Removable drives are mounted under /run/media on some systems
                    queue.push_back(std::make_pair(path + "/media", resolved + "/media"));
                }
            }

            if (q.types && !(SearchEngine::typeOfName(name, isdir || linkdir, q.otherexts) & q.types))
            {
                continue;
            }
            if (!matcher.match(name))
            {
                continue;
            }
            if (needstat)
            {
                struct stat info;
                if (fstatat(fd, name, &info, q.followlinks ? 0 : AT_SYMLINK_NOFOLLOW) != 0)
                {
                    continue;
                }
                if (sizefilter && (S_ISDIR(info.st_mode) ||
                                   (q.minsize >= 0 && (long long)info.st_size < q.minsize) ||
                                   (q.maxsize >= 0 && (long long)info.st_size > q.maxsize)))
                {
                    continue;
                }
                if ((q.modifiedfrom && info.st_mtime < q.modifiedfrom) ||
                    (q.modifiedto && info.st_mtime > q.modifiedto))
                {
                    continue;
                }
            }
            local.push_back(path);
            const unsigned long long previous = s->found.fetch_add(1, std::memory_order_relaxed);
            if (previous + 1 >= SearchEngine::MaxResults)
            {
                s->limited = true;
                break;
            }
            if (previous == 0 || local.size() >= FlushEvery)
            {
                flushResults(s, local);
                lastFlush = g_get_monotonic_time();
            }
        }
        s->checked.fetch_add(counted & 1023, std::memory_order_relaxed);
        closedir(d);
        if (scanEndHook)
        {
            scanEndHook();
        }
        flushResults(s, local);
        lastFlush = g_get_monotonic_time();
    }
    flushResults(s, local);
}


gpointer searchThread(gpointer data)
{
    SearchShared* s = (SearchShared*)data;
    walk(s);
    s->done = true;
    releaseShared(s);
    return NULL;
}
}


bool SearchQuery::hasCriteria() const
{
    for (char c : text)
    {
        if (c != ' ' && c != '\t')
        {
            return true;
        }
    }
    return types || modifiedfrom || modifiedto || minsize >= 0 || maxsize >= 0;
}


SearchEngine::SearchEngine()
{
}


SearchEngine::~SearchEngine()
{
    release();
}


void SearchEngine::setScanHooks(int (*generation)(), void (*begin)(), void (*end)())
{
    scanGenerationHook = generation;
    scanBeginHook = begin;
    scanEndHook = end;
}


bool SearchEngine::start(const SearchQuery& query, std::string& error)
{
    release();
    NameMatcher check;
    if (!check.init(query, error))
    {
        return false;
    }
    struct stat info;
    if (query.root.empty() || query.root[0] != '/' || stat(query.root.c_str(), &info) != 0 || !S_ISDIR(info.st_mode))
    {
        error = "not-a-folder";
        return false;
    }
    SearchShared* s = new SearchShared();
    s->query = query;
    GError* threaderror = NULL;
    GThread* thread = g_thread_try_new("file-search", searchThread, s, &threaderror);
    if (!thread)
    {
        error = threaderror ? threaderror->message : "thread";
        if (threaderror)
        {
            g_error_free(threaderror);
        }
        delete s;
        return false;
    }
    g_thread_unref(thread);
    shared = s;
    return true;
}


// Results and unreadable folders found so far stay available until the next start
void SearchEngine::stop()
{
    if (shared)
    {
        shared->cancel = true;
    }
}


void SearchEngine::release()
{
    if (shared)
    {
        shared->cancel = true;
        releaseShared(shared);
        shared = nullptr;
    }
}


bool SearchEngine::running() const
{
    return shared && !shared->done;
}


SearchProgress SearchEngine::take(std::vector<std::string>& out)
{
    SearchProgress progress;
    if (!shared)
    {
        progress.finished = true;
        return progress;
    }
    // Read "done" before taking the results so nothing found after it is left behind
    progress.finished = shared->done;
    std::unique_lock<std::mutex> guard(shared->lock);
    if (out.empty())
    {
        out.swap(shared->pending);
    }
    else
    {
        for (std::string& path : shared->pending)
        {
            out.push_back(std::move(path));
        }
        shared->pending.clear();
    }
    progress.checked = shared->checked;
    progress.found = shared->found;
    progress.aborted = shared->aborted;
    progress.limited = shared->limited;
    return progress;
}


std::vector<std::string> SearchEngine::unreadable() const
{
    std::vector<std::string> folders;
    if (shared)
    {
        std::unique_lock<std::mutex> guard(shared->lock);
        folders = shared->unreadable;
    }
    return folders;
}


unsigned long long SearchEngine::unreadableCount() const
{
    return shared ? shared->unreadableCount.load() : 0;
}


unsigned SearchEngine::typeOfName(const char* name, bool isdir, const std::vector<std::string>& otherexts)
{
    if (isdir)
    {
        return SearchQuery::TYPE_FOLDERS;
    }
    const std::string ext = lowerExtension(name);
    if (ext.empty())
    {
        return 0;
    }
    unsigned type = 0;
    const auto& table = extensionTypes();
    auto found = table.find(ext);
    if (found != table.end())
    {
        type = found->second;
    }
    for (const std::string& other : otherexts)
    {
        if (other == ext)
        {
            type |= SearchQuery::TYPE_OTHER;
        }
    }
    return type;
}


bool SearchEngine::matchName(const SearchQuery& query, const char* name, bool& result, std::string& error)
{
    NameMatcher matcher;
    if (!matcher.init(query, error))
    {
        return false;
    }
    result = matcher.match(name);
    return true;
}
