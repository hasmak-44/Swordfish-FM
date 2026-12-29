// Focused regression for WP-08: fixed-size buffers and in-place C string edits.
#include "config.h"
#include "i18n.h"
#include <fx.h>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include "xfeutils.h"
#include "icons.h"
#include "XFileExplorer.h"
#include "xfedefs.h"

extern FXString execpath, homedir, xdgdatahome, xdgconfighome;
extern FXMainWindow* mainWindow;
extern char RunHistory[RUN_HIST_SIZE][MAX_COMMAND_SIZE];

// H-31: xf_pathsize must build child paths internally, never writing into the
// caller's buffer. The path is placed in a heap buffer sized to hold it exactly,
// with a canary immediately after, so any append is caught.
static void testPathSizeBuffer(const FXString& fixture)
{
    const FXString dir = fixture + "/h31dir";
    assert(mkdir(dir.text(), 0700) == 0);
    const FXString child = dir + "/x";
    FILE* fp = fopen(child.text(), "w");
    assert(fp);
    assert(fclose(fp) == 0);

    const std::string path(dir.text());
    const size_t bufSize = path.size() + 1;
    char* buf = (char*)malloc(bufSize + 32);
    assert(buf);
    char* canary = buf + bufSize;
    memset(canary, 0xAA, 32);
    memcpy(buf, path.c_str(), path.size() + 1);

    FXuint files = 0, dirs = 0;
    FXulong total = 0;
    xf_pathsize(buf, &files, &dirs, &total);

    for (int i = 0; i < 32; ++i)
    {
        assert((unsigned char)canary[i] == 0xAA);
    }
    assert(files == 2);
    free(buf);
    puts("PASS: xf_pathsize never writes into the caller's buffer (H-31)");
}

// H-32: a replacement longer than the match must grow the result, not write past
// the source string's storage.
static void testSubstitutecase()
{
    const std::string original = "abcABCabc";
    const std::string replacement(4000, 'Z');
    const std::string expected = replacement + replacement + replacement;

    FXString all = xf_substitutecase(FXString(original.c_str()), FXString("abc"),
                                     FXString(replacement.c_str()), true);
    assert(all.length() == (FXint)expected.size());
    assert(std::string(all.text()) == expected);
    puts("PASS: a longer case-insensitive replacement grows the string safely (H-32)");

    FXString one = xf_substitutecase(FXString(original.c_str()), FXString("ABC"),
                                     FXString(replacement.c_str()), false);
    assert(std::string(one.text()) == replacement + "ABCabc");
    puts("PASS: a single case-insensitive replacement keeps the tail (H-32)");
}

// M-080: a formatted string longer than the old fixed 8 KiB margin is sized to
// the actual output instead of relying on the margin.
static void testFormatLong()
{
    const std::string big(10000, 'Q');
    FXString s;
    s.format("%s", big.c_str());
    assert(s.length() == 10000);
    assert(std::string(s.text()) == big);
    puts("PASS: a formatted string beyond the old 8 KiB margin is sized exactly (M-080)");
}

// H-33: an overlong saved history entry must be truncated to its own row and
// never overwrite the following row (the sentinel), while the following row is
// preserved.
static void testHistoryRows()
{
    assert(strlen(RunHistory[0]) == (size_t)(MAX_COMMAND_SIZE - 1));
    assert(RunHistory[0][MAX_COMMAND_SIZE - 1] == '\0');
    assert(strcmp(RunHistory[1], "sentinel") == 0);
    assert(RunHistory[2][0] == '\0');
    puts("PASS: an overlong history entry is truncated to its own row (H-33)");
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, NULL, _IOLBF, 0);
    assert(argc == 4);
    const FXString fixture = argv[1];
    const FXString executable = FXPath::absolute(argv[2]);
    const FXString icons = argv[3];

    FXApp app("SwordfishBufferSafetyTest", "SwordfishBufferSafetyTest");
    int appArgc = 1;
    char* appArgv[] = {argv[0], NULL};
    app.init(appArgc, appArgv);
    homedir = FXSystem::getHomeDirectory();
    xdgconfighome = homedir + "/config";
    xdgdatahome = homedir + "/data";
    execpath = executable;
    app.reg().writeStringEntry("SETTINGS", "iconpath", icons.text());
    // H-33: seed an overlong saved command then a sentinel. The main window
    // restores history in create(), so this must be written first.
    const std::string longEntry(600, 'A');
    app.reg().writeStringEntry("HISTORY", "run", (longEntry + ":sentinel").c_str());
    FXuint status;
    assert(loadAppIcons(&app, &status));

    vector_FXString paths;
    paths.push_back(fixture);
    XFileExplorer* explorer = new XFileExplorer(&app, paths, -1);
    mainWindow = explorer;
    app.create();
    explorer->show();

    // The history-row case first, then the pure buffer cases.
    testHistoryRows();
    testPathSizeBuffer(fixture);
    testSubstitutecase();
    testFormatLong();

    puts("OK");
    std::fflush(stdout);
    std::_Exit(0);
}
