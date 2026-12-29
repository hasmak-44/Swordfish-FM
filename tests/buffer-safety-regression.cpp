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

int main(int argc, char** argv)
{
    std::setvbuf(stdout, NULL, _IOLBF, 0);
    assert(argc == 4);
    const FXString fixture = argv[1];

    // These are pure buffer tests; no window or FXApp is required.
    testPathSizeBuffer(fixture);
    testSubstitutecase();
    testFormatLong();

    puts("OK");
    std::fflush(stdout);
    std::_Exit(0);
}
