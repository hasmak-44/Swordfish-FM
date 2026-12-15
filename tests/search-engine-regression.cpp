// Regression checks for the background file name search engine
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <string>
#include <vector>
#include <algorithm>
#include <unistd.h>
#include <fcntl.h>
#include <ctime>
#include <sys/stat.h>
#include <sys/time.h>
#include <glib.h>
#include "SearchEngine.h"
#include "lib/TestDeadline.h"

static int failures = 0;

#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static std::string root;
static std::atomic<bool> scanBlocked(false), resumeScan(false);

static void blockScan()
{
    TestDeadline deadline(15000);
    scanBlocked = true;
    while (!resumeScan)
    {
        deadline.check("test to release the search worker");
        g_usleep(1000);
    }
}

static void waitForBlockedScan()
{
    TestDeadline deadline(10000);
    while (!scanBlocked)
    {
        deadline.check("search worker to reach the scan hook");
        g_usleep(1000);
    }
}

static SearchProgress finish(SearchEngine& engine, std::vector<std::string>& found)
{
    TestDeadline deadline(60000);
    for (;;)
    {
        SearchProgress progress = engine.take(found);
        if (progress.finished) return progress;
        deadline.check("search completion");
        g_usleep(2000);
    }
}

static void touch(const std::string& rel, size_t size = 0, time_t mtime = 0)
{
    std::string path = root + "/" + rel;
    int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
    {
        perror(path.c_str());
        exit(EXIT_FAILURE);
    }
    if (size) CHECK(ftruncate(fd, (off_t)size) == 0);
    CHECK(close(fd) == 0);
    if (mtime)
    {
        struct timeval tv[2] = { { mtime, 0 }, { mtime, 0 } };
        CHECK(utimes(path.c_str(), tv) == 0);
    }
}

static void folder(const std::string& rel)
{
    CHECK(mkdir((root + "/" + rel).c_str(), 0755) == 0);
}

static std::vector<std::string> run(SearchQuery q, std::string* error = NULL)
{
    if (q.root.empty())
    {
        q.root = root;
    }
    SearchEngine engine;
    std::string err;
    std::vector<std::string> found;
    if (!engine.start(q, err))
    {
        if (error)
        {
            *error = err;
        }
        else
        {
            fprintf(stderr, "Search failed to start: %s\n", err.c_str());
            ++failures;
        }
        return found;
    }
    SearchProgress progress = finish(engine, found);
    if (error) *error = progress.error;
    else CHECK(progress.error.empty());
    for (std::string& path : found)
    {
        path = path.substr(root.size() + 1);
    }
    std::sort(found.begin(), found.end());
    return found;
}

static std::string join(const std::vector<std::string>& v)
{
    std::string s;
    for (const std::string& x : v)
    {
        s += (s.empty() ? "" : ",") + x;
    }
    return s;
}

#define EXPECT(query, expected) do { std::string got = join(run(query)); if (got != (expected)) { \
    fprintf(stderr, "FAIL %s:%d: got [%s] expected [%s]\n", __FILE__, __LINE__, got.c_str(), (expected)); failures++; } } while (0)

static bool nameMatches(const char* text, const char* name, bool matchcase = false, bool regex = false)
{
    SearchQuery q;
    q.text = text;
    q.matchcase = matchcase;
    q.regex = regex;
    bool result = false;
    std::string error;
    CHECK(SearchEngine::matchName(q, name, result, error));
    return result;
}

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        fprintf(stderr, "Expected the private search fixture directory\n");
        return 2;
    }
    root = argv[1];

    // Name matching: words in any order, wildcards, case folding (also non-ASCII) and regex
    CHECK(nameMatches("report", "Annual Report 2024.pdf"));
    CHECK(nameMatches("2024 annual", "Annual Report 2024.pdf"));
    CHECK(!nameMatches("2024 budget", "Annual Report 2024.pdf"));
    CHECK(!nameMatches("report", "Annual Report.pdf", true));
    CHECK(nameMatches("*.PDF", "notes.pdf"));
    CHECK(!nameMatches("*.pdf", "notes.pdf.bak"));
    CHECK(nameMatches("rep?rt", "report"));
    CHECK(nameMatches("\xc3\x89T\xc3\x89", "photos \xc3\xa9t\xc3\xa9.jpg"));
    CHECK(nameMatches("report", "\xff" "REPORT.txt"));
    CHECK(!nameMatches("report", "\xff" "REPORT.txt", true));
    CHECK(nameMatches("^a.*z$", "abcz", false, true));
    CHECK(!nameMatches("^a.*z$", "abczy", false, true));
    {
        SearchQuery q;
        q.text = "([";
        q.regex = true;
        bool result;
        std::string error;
        CHECK(!SearchEngine::matchName(q, "x", result, error) && !error.empty());
    }

    // Type detection
    std::vector<std::string> none, others = { "blend" };
    CHECK(SearchEngine::typeOfName("A.JPG", false, none) == SearchQuery::TYPE_IMAGES);
    CHECK(SearchEngine::typeOfName("song.flac", false, none) == SearchQuery::TYPE_AUDIO);
    CHECK(SearchEngine::typeOfName("x.tar.gz", false, none) == SearchQuery::TYPE_ARCHIVES);
    CHECK(SearchEngine::typeOfName("dir.pdf", true, none) == SearchQuery::TYPE_FOLDERS);
    CHECK(SearchEngine::typeOfName("scene.blend", false, others) == SearchQuery::TYPE_OTHER);
    CHECK(SearchEngine::typeOfName("Makefile", false, none) == 0);
    CHECK(SearchEngine::typeOfName(".bashrc", false, none) == 0);

    // Tree
    const time_t now = time(NULL);
    folder("docs");
    folder("docs/old");
    folder(".hidden");
    folder("photos");
    folder("locked");
    touch("docs/report.pdf", 2000000, now - 3600);
    touch("docs/old/report-2019.pdf", 10, now - 400 * 86400);
    touch("docs/notes.txt", 100, now - 60);
    touch(".hidden/report.txt");
    touch("photos/Report.JPG", 5000);
    touch("photos/beach.png");
    touch("locked/report.doc");
    CHECK(symlink((root + "/docs").c_str(), (root + "/photos/docs-link").c_str()) == 0);
    CHECK(symlink(root.c_str(), (root + "/docs/loop").c_str()) == 0);

    SearchQuery q;
    q.text = "report";
    EXPECT(q, "docs/old/report-2019.pdf,docs/report.pdf,locked/report.doc,photos/Report.JPG");
    q.matchcase = true;
    EXPECT(q, "docs/old/report-2019.pdf,docs/report.pdf,locked/report.doc");
    q.matchcase = false;
    q.hidden = true;
    EXPECT(q, ".hidden/report.txt,docs/old/report-2019.pdf,docs/report.pdf,locked/report.doc,photos/Report.JPG");

    // Types: OR between checked types; folders count as folders
    SearchQuery t;
    t.types = SearchQuery::TYPE_IMAGES;
    EXPECT(t, "photos/Report.JPG,photos/beach.png");
    t.types = SearchQuery::TYPE_IMAGES | SearchQuery::TYPE_FOLDERS;
    t.text = "o";
    EXPECT(t, "docs,docs/old,locked,photos,photos/Report.JPG");

    // Size and date (size limits leave folders out)
    SearchQuery s;
    s.minsize = 1000;
    EXPECT(s, "docs/report.pdf,photos/Report.JPG");
    s.maxsize = 10000;
    EXPECT(s, "photos/Report.JPG");
    SearchQuery d;
    d.text = "report";
    d.modifiedfrom = now - 86400 * 30;
    EXPECT(d, "docs/report.pdf,locked/report.doc,photos/Report.JPG");
    d.modifiedfrom = 0;
    d.modifiedto = now - 86400 * 30;
    EXPECT(d, "docs/old/report-2019.pdf");

    // Excluded folders (trailing slash allowed), followed links with loop protection, empty query
    SearchQuery x;
    x.text = "report";
    x.excluded.push_back(root + "/docs/");
    EXPECT(x, "locked/report.doc,photos/Report.JPG");
    x.text = "docs";
    EXPECT(x, "photos/docs-link");
    x.root = root + "/docs/old";
    x.text = "report";
    EXPECT(x, "");
    CHECK(symlink((root + "/docs/old").c_str(), (root + "/photos/old-link").c_str()) == 0);
    x.root = root + "/photos";
    x.followlinks = true;
    EXPECT(x, "photos/Report.JPG");
    SearchQuery l;
    l.text = "notes";
    l.followlinks = true;
    // A folder reached through a link is searched once, so results are not duplicated
    EXPECT(l, "docs/notes.txt");
    l.text = "docs";
    EXPECT(l, "docs,photos/docs-link");
    CHECK(access("/proc/sys/kernel/hostname", R_OK) == 0);
    {
        folder("system-links");
        CHECK(symlink("/proc/sys/kernel", (root + "/system-links/kernel").c_str()) == 0);
        SearchQuery system;
        system.root = root + "/system-links";
        system.text = "^hostname$";
        system.regex = true;
        system.followlinks = true;
        system.samedrive = false;
        std::vector<std::string> found = run(system);
        const std::string hostname = "system-links/kernel/hostname";
        CHECK(std::find(found.begin(), found.end(), hostname) == found.end());
        system.root += "/kernel";
        found = run(system);
        CHECK(std::find(found.begin(), found.end(), hostname) != found.end());
    }
    SearchQuery e;
    CHECK(!e.hasCriteria());
    e.text = "  ";
    CHECK(!e.hasCriteria());
    e.types = SearchQuery::TYPE_AUDIO;
    CHECK(e.hasCriteria());

    // Unreadable folders are reported (the runner requires an unprivileged user).
    {
        CHECK(chmod((root + "/locked").c_str(), 0) == 0);
        SearchEngine engine;
        std::string err;
        SearchQuery u;
        u.root = root;
        u.text = "report";
        CHECK(engine.start(u, err));
        std::vector<std::string> found;
        finish(engine, found);
        std::vector<std::string> bad = engine.unreadable();
        CHECK(engine.unreadableCount() == 1 && bad.size() == 1 && bad[0] == root + "/locked");
        CHECK(chmod((root + "/locked").c_str(), 0755) == 0);

        folder("denied");
        for (int i = 0; i < 1003; ++i)
        {
            std::string path = "denied/dir-" + std::to_string(i);
            folder(path);
            CHECK(chmod((root + "/" + path).c_str(), 0) == 0);
        }
        u.root = root + "/denied";
        CHECK(engine.start(u, err));
        found.clear();
        finish(engine, found);
        CHECK(engine.unreadableCount() == 1003);
        CHECK(engine.unreadable().size() == 1000);
        for (int i = 0; i < 1003; ++i)
        {
            std::string path = root + "/denied/dir-" + std::to_string(i);
            CHECK(chmod(path.c_str(), 0755) == 0);
        }
    }

    // Invalid input
    std::string error;
    SearchQuery bad;
    bad.text = "(";
    bad.regex = true;
    run(bad, &error);
    CHECK(!error.empty());
    error.clear();
    SearchQuery missing;
    missing.root = root + "/nothing";
    missing.text = "a";
    run(missing, &error);
    CHECK(error == "not-a-folder");

    // A single match is available before the walker finishes a large or slow folder
    folder("early");
    touch("early/needle");
    {
        SearchEngine::setScanHooks(NULL, NULL, blockScan);
        SearchEngine engine;
        SearchQuery early;
        early.root = root + "/early";
        early.text = "needle";
        std::string err;
        CHECK(engine.start(early, err));
        waitForBlockedScan();
        std::vector<std::string> found;
        SearchProgress progress = engine.take(found);
        CHECK(!progress.finished && found.size() == 1 && found[0] == root + "/early/needle");
        resumeScan = true;
        finish(engine, found);
        CHECK(!engine.running());
        SearchEngine::setScanHooks(NULL, NULL, NULL);
    }

    // Results arrive complete and counted on a larger tree
    for (int i = 0; i < 200; i++)
    {
        std::string dir = "big" + std::to_string(i);
        folder(dir);
        for (int j = 0; j < 50; j++)
        {
            touch(dir + "/f" + std::to_string(j));
        }
    }
    {
        SearchEngine engine;
        SearchQuery big;
        big.root = root;
        big.text = "f*";
        std::string err;
        CHECK(engine.start(big, err));
        std::vector<std::string> found;
        SearchProgress p = finish(engine, found);
        CHECK(found.size() == 10000);
        CHECK(p.found == 10000);
        CHECK(p.checked >= 10200);
    }

    // The worker itself must stop at the result cap, not queue unbounded paths for the UI
    {
        folder("limit");
        const std::string directory = root + "/limit";
        int dir = open(directory.c_str(), O_RDONLY | O_DIRECTORY);
        CHECK(dir >= 0);
        for (int i = 0; dir >= 0 && i < 200003; ++i)
        {
            std::string name = "hit-" + std::to_string(i);
            int fd = openat(dir, name.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);
            if (fd < 0)
            {
                perror("create result-limit fixture");
                ++failures;
                break;
            }
            CHECK(close(fd) == 0);
        }
        if (dir >= 0) CHECK(close(dir) == 0);
        SearchEngine engine;
        SearchQuery query;
        query.root = directory;
        query.text = "hit-";
        std::string err;
        CHECK(engine.start(query, err));
        std::vector<std::string> found;
        SearchProgress progress = finish(engine, found);
        CHECK(found.size() == 200000 && progress.found == 200000 && progress.limited);
    }

    // Both subfolders have been counted and queued, but neither has been opened.
    {
        folder("queued");
        folder("queued/needle-gone");
        folder("queued/needle-denied");
        touch("queued/needle-gone/needle");
        touch("queued/needle-denied/needle");
        scanBlocked = false;
        resumeScan = false;
        SearchEngine::setScanHooks(NULL, NULL, blockScan);
        SearchEngine engine;
        SearchQuery query;
        query.root = root + "/queued";
        query.text = "needle";
        std::string err;
        CHECK(engine.start(query, err));
        waitForBlockedScan();
        std::vector<std::string> found;
        SearchProgress queued = engine.take(found);
        CHECK(!queued.finished && queued.checked == 2 && queued.found == 2);
        const std::string gone = query.root + "/needle-gone";
        const std::string denied = query.root + "/needle-denied";
        CHECK(unlink((gone + "/needle").c_str()) == 0);
        CHECK(rmdir(gone.c_str()) == 0);
        CHECK(chmod(denied.c_str(), 0) == 0);
        resumeScan = true;
        SearchProgress completed = finish(engine, found);
        CHECK(chmod(denied.c_str(), 0755) == 0);
        CHECK(!completed.aborted && completed.error.empty() && completed.checked == 2);
        std::sort(found.begin(), found.end());
        CHECK(found.size() == 2 && found[0] == denied && found[1] == gone);
        CHECK(engine.unreadableCount() == 1 && engine.unreadable() == std::vector<std::string>{denied});
        SearchEngine::setScanHooks(NULL, NULL, NULL);
        puts("PASS: a removed queued directory is ignored and only the inaccessible one is reported");
    }

    // stop() must return while the scan is still blocked.
    {
        scanBlocked = false;
        resumeScan = false;
        SearchEngine::setScanHooks(NULL, blockScan, NULL);
        SearchEngine engine;
        SearchQuery all;
        all.root = root + "/early";
        all.text = "needle";
        std::string err;
        CHECK(engine.start(all, err));
        waitForBlockedScan();
        engine.stop();
        CHECK(engine.running());
        resumeScan = true;
        std::vector<std::string> found;
        SearchProgress completed = finish(engine, found);
        CHECK(!engine.running() && completed.error.empty() && found.empty());
        CHECK(completed.checked == 0);
        SearchEngine::setScanHooks(NULL, NULL, NULL);
    }

    if (failures)
    {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("search engine regression: ok\n");
    return 0;
}
