#ifndef SEARCHENGINE_H
#define SEARCHENGINE_H

#include <string>
#include <vector>
#include <ctime>

// What to look for; built by the search window, read only by the worker thread
struct SearchQuery
{
    enum
    {
        TYPE_FOLDERS = 1,
        TYPE_DOCUMENTS = 2,
        TYPE_IMAGES = 4,
        TYPE_AUDIO = 8,
        TYPE_VIDEO = 16,
        TYPE_ARCHIVES = 32,
        TYPE_OTHER = 64
    };

    std::string root;
    std::string text;                       // Words in any order; words with * ? [ are wildcards
    bool regex = false;
    bool matchcase = false;
    bool hidden = false;
    bool followlinks = false;
    bool samedrive = true;
    unsigned types = 0;                     // 0 = any type
    std::vector<std::string> otherexts;     // Lower case, without the dot
    time_t modifiedfrom = 0;                // 0 = no lower limit
    time_t modifiedto = 0;                  // 0 = no upper limit
    long long minsize = -1;                 // Bytes, -1 = no limit; size limits leave folders out
    long long maxsize = -1;
    std::vector<std::string> excluded;      // Folders never searched (absolute paths)

    // True when there is something to search for (text or at least one filter)
    bool hasCriteria() const;
};

struct SearchProgress
{
    unsigned long long checked = 0;         // Folder entries examined
    unsigned long long found = 0;
    bool finished = false;
    bool aborted = false;                   // Stopped because a drive is being removed
    bool limited = false;                   // Stopped after reaching the result cap
    std::string error;                      // Set when the query cannot run (e.g. invalid regex)
};

struct SearchShared;

// Walks a folder tree in a background thread and collects matching paths
class SearchEngine
{
public:
    static const int MaxResults = 200000;

    SearchEngine();
    ~SearchEngine();

    // Lets the walker join an external abort mechanism (FileList folder scans); call once before searching
    static void setScanHooks(int (*generation)(), void (*begin)(), void (*end)());

    // Starts a new search, cancelling any running one; returns false and sets error if the query is invalid
    bool start(const SearchQuery& query, std::string& error);
    void stop();
    bool running() const;

    // Moves newly found paths into out and returns the current progress
    SearchProgress take(std::vector<std::string>& out);

    // Folders that could not be read during the last search
    std::vector<std::string> unreadable() const;
    unsigned long long unreadableCount() const;

    // Folder categories used by the type filter, exposed for tests
    static unsigned typeOfName(const char* name, bool isdir, const std::vector<std::string>& otherexts);

    // Name matching rules, exposed for tests; returns false and sets error if the text is an invalid regex
    static bool matchName(const SearchQuery& query, const char* name, bool& result, std::string& error);
private:
    SearchShared* shared = nullptr;

    void release();

    SearchEngine(const SearchEngine&);
    SearchEngine& operator=(const SearchEngine&);
};

#endif
