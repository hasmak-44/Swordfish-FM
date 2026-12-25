#include "config.h"

#include <fx.h>
#include "xfedefs.h"
#include "File.h"
#include "MessageBox.h"
#include "xfeutils.h"

#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <errno.h>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#if defined(__linux__)
#include <sys/mount.h>
#endif
#include <unistd.h>

static bool failAncestorOpen = false;
static bool failStatx = false;
static bool failRootProbe = false;
static unsigned int statxFailures = 0;
static bool failTemporarySymlink = false;
static bool temporarySymlinkAttempt = false;

extern "C" int __real_symlink(const char*, const char*);
extern "C" int __wrap_symlink(const char* target, const char* linkpath)
{
    if (failTemporarySymlink && strstr(linkpath, ".swordfish-link-") != NULL)
    {
        failTemporarySymlink = false;
        temporarySymlinkAttempt = true;
        errno = EACCES;
        return -1;
    }
    return __real_symlink(target, linkpath);
}

extern "C" int __real_statx(int, const char*, int, unsigned int, struct statx*);
extern "C" int __wrap_statx(int dirfd, const char* path, int flags, unsigned int mask, struct statx* info)
{
    if (failStatx)
    {
        ++statxFailures;
        errno = ENOSYS;
        return -1;
    }
    return __real_statx(dirfd, path, flags, mask, info);
}

extern "C" ssize_t __real_readlink(const char*, char*, size_t);
extern "C" ssize_t __wrap_readlink(const char* path, char* buffer, size_t size)
{
    if (failRootProbe && strncmp(path, "/proc/self/fd/", 14) == 0)
    {
        failRootProbe = false;
        errno = EACCES;
        return -1;
    }
    return __real_readlink(path, buffer, size);
}

extern "C" int __real_openat(int, const char*, int, ...);
extern "C" int __wrap_openat(int dirfd, const char* path, int flags, ...)
{
    if (failAncestorOpen && strcmp(path, "..") == 0)
    {
        failAncestorOpen = false;
        errno = EACCES;
        return -1;
    }
    if (flags & O_CREAT)
    {
        va_list args;
        va_start(args, flags);
        mode_t mode = va_arg(args, int);
        va_end(args);
        return __real_openat(dirfd, path, flags, mode);
    }
    return __real_openat(dirfd, path, flags);
}

class ErrorNotice : public FXObject
{
    FXApp& app;
public:
    FXbool seen = false;
    FXString text;
    explicit ErrorNotice(FXApp& application) : app(application) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        MessageBox* dialog = dynamic_cast<MessageBox*>(app.getModalWindow());
        if (!dialog)
        {
            app.addTimeout(this, 1, 10);
            return 1;
        }
        seen = true;
        text = dialog->getText();
        text.substitute("\n", "");
        text.substitute(" ", "");
        dialog->handle(this, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        return 1;
    }
};

static void writeFile(const FXString& path, const char* text)
{
    std::ofstream file(path.text());
    assert(file);
    file << text;
    file.close();
    assert(file);
}

static std::string readFile(const FXString& path)
{
    std::ifstream file(path.text());
    assert(file);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

int main(int argc, char* argv[])
{
    assert(argc == 4);
    FXString root(argv[1]);
    FXString operation(argv[2]);
    FXString variant(argv[3]);
    assert(mkdir(root.text(), 0700) == 0);
    FXString parent = root + "/parent";
    FXString victim = parent + "/item";
    FXString source = victim + "/item";
    assert(mkdir(parent.text(), 0700) == 0);
    assert(mkdir(victim.text(), 0700) == 0);
    if (variant == "directory-source")
    {
        assert(mkdir(source.text(), 0700) == 0);
        writeFile(source + "/child", "original");
    }
    else if (variant == "symlink-source")
    {
        writeFile(root + "/referent", "original");
        assert(::symlink((root + "/referent").text(), source.text()) == 0);
    }
    else
    {
        writeFile(source, "original");
    }
    writeFile(victim + "/sibling", "other data");
    if (variant == "alias" || variant == "alias-dotdot")
    {
        FXString aliasTarget = victim;
        if (variant == "alias-dotdot")
        {
            aliasTarget += "/subfolder";
            assert(mkdir(aliasTarget.text(), 0700) == 0);
        }
        assert(::symlink(aliasTarget.text(), (root + "/alias").text()) == 0);
        source = root + (variant == "alias" ? "/alias/item" : "/alias/../item");
    }
    if (variant == "bind-alias" || variant == "bind-alias-fallback")
    {
#if defined(__linux__)
        FXString inner = victim + "/inner";
        assert(mkdir(inner.text(), 0700) == 0);
        assert(mkdir((inner + "/recurse").text(), 0700) == 0);
        writeFile(inner + "/item", "original");
        assert(mount(inner.text(), (inner + "/recurse").text(), NULL, MS_BIND, NULL) == 0);
        source = inner + "/recurse/item";
#else
        abort();
#endif
    }
    if (variant == "open-error" || variant == "unrelated" ||
        variant == "statx-fallback" || variant == "statx-error")
    {
        assert(mkdir((root + "/other").text(), 0700) == 0);
        source = root + "/other/item";
        writeFile(source, "original");
    }

    FXApp app("SwordfishContainmentRegression", "Swordfish");
    int foxargc = 1;
    app.init(foxargc, argv);
    app.create();
    app.reg().writeUnsignedEntry("OPTIONS", "confirm_overwrite", false);
    if (operation == "link" && variant == "symlink-failure")
    {
        FXString source = root + "/source";
        FXString destination = root + "/destination";
        writeFile(source, "incoming");
        writeFile(destination, "existing");
        failTemporarySymlink = true;
        temporarySymlinkAttempt = false;
        ErrorNotice notice(app);
        app.addTimeout(&notice, 1, 10);
        File transfer(&app, "Symlink replacement regression", SYMLINK);
        transfer.create();
        int result = transfer.symlink(source, destination);
        app.removeTimeout(&notice, 1);
        assert(result != true && notice.seen && failTemporarySymlink == false && temporarySymlinkAttempt);
        assert(readFile(source) == "incoming");
        assert(readFile(destination) == "existing");
        struct stat info;
        assert(lstat(destination.text(), &info) == 0 && S_ISREG(info.st_mode));
        puts("PASS: failed temporary symlink creation preserves the existing destination");
        return 0;
    }
    ErrorNotice notice(app);
    app.addTimeout(&notice, 1, 10);
    int result;
    {
        File transfer(&app, "Containment regression",
                      operation == "move" ? MOVE : operation == "link" ? SYMLINK : COPY);
        transfer.create();
        failAncestorOpen = variant == "open-error";
        failStatx = variant == "statx-fallback" || variant == "statx-error" ||
                    variant == "bind-alias-fallback";
        failRootProbe = variant == "statx-error";
        if (operation == "copy")
            result = transfer.copy(source, parent, "", 8, xf_getcurrenttime(), false, false);
        else if (operation == "move")
            result = transfer.fmove(source, parent, "", 8, xf_getcurrenttime());
        else
        {
            assert(operation == "link");
            result = transfer.symlink(source, parent);
        }
    }
    app.removeTimeout(&notice, 1);
#if defined(__linux__) && defined(STATX_MNT_ID) && defined(AT_EMPTY_PATH)
    if (failStatx) assert(statxFailures > 0);
#endif
    struct stat info;
    if (variant == "unrelated" || variant == "statx-fallback")
    {
        assert(result == true && !notice.seen);
        assert(lstat(victim.text(), &info) == 0);
        assert((operation == "link") == static_cast<bool>(S_ISLNK(info.st_mode)));
        assert(readFile(victim) == "original");
        if (operation == "move") assert(lstat(source.text(), &info) != 0 && errno == ENOENT);
        else assert(readFile(source) == "original");
        printf("PASS: %s still replaces an unrelated directory (%s)\n",
               operation.text(), variant.text());
        return 0;
    }
    assert(result != true);
    assert(notice.seen);
    bool checkError = variant == "open-error" || variant == "statx-error";
    assert(notice.text.contains(checkError ? "Can'tchecksource" : "containsthesource"));
    if (variant == "open-error") assert(!failAncestorOpen);
    if (variant == "statx-error") assert(!failRootProbe);
    assert(lstat(source.text(), &info) == 0);
    assert((variant == "symlink-source") == static_cast<bool>(S_ISLNK(info.st_mode)));
    assert((variant == "directory-source") == static_cast<bool>(S_ISDIR(info.st_mode)));
    assert(readFile(variant == "directory-source" ? source + "/child" : source) == "original");
    assert(readFile(victim + "/sibling") == "other data");
    printf("PASS: %s rejects %s (%s)\n", operation.text(),
           checkError ? "an uncheckable destination" : "a containing destination", variant.text());
    return 0;
}
