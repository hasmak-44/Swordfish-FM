#include "config.h"

#include <fx.h>
#include <X11/Xlib.h>
#include "i18n.h"
#include "xfedefs.h"
#include "File.h"
#include "xfeutils.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static File* activeCopy = NULL;
static FXString watchedTarget;
static std::string expectedTarget;
static FXbool partSeen = false;
static FXbool cancelAtPart = false;

static void captureProgressDialog(FXApp& app, File& progress)
{
    const char* path = getenv("SWORDFISH_TEST_DELETE_DIALOG_SCREENSHOT");
    if (!path) return;

    for (FXint i = 0; i < 10; ++i)
    {
        app.runOneEvent(false);
        usleep(10000);
    }
    app.repaint();
    app.flush();
    char window[32];
    snprintf(window, sizeof(window), "0x%lx", (unsigned long)progress.id());
    XSync(static_cast<Display*>(app.getDisplay()), False);
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0)
    {
        execlp("import", "import", "-window", window, path, static_cast<char*>(NULL));
        _exit(127);
    }
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static void writeFile(const FXString& path, const std::string& data)
{
    std::ofstream file(path.text(), std::ios::binary | std::ios::trunc);
    assert(file);
    file.write(data.data(), data.size());
    file.close();
    assert(file);
}

static std::string readFile(const FXString& path)
{
    std::ifstream file(path.text(), std::ios::binary);
    assert(file);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

static void observeCopy(void*, const FXString& changed)
{
    FXString part = watchedTarget + ".part";
    if (changed != part || access(part.text(), F_OK) != 0) return;

    partSeen = true;
    if (!expectedTarget.empty()) assert(readFile(watchedTarget) == expectedTarget);
    if (cancelAtPart)
    {
        cancelAtPart = false;
        activeCopy->onCmdCancel(NULL, 0, NULL);
    }
}

static int copyFile(FXApp* app, const FXString& source, const FXString& target,
                    FXulong size, FXbool cancel)
{
    File transfer(app, _("Copy regression"), COPY);
    transfer.create();
    activeCopy = &transfer;
    transfer.setChangeCallback(observeCopy, NULL);
    watchedTarget = target;
    partSeen = false;
    cancelAtPart = cancel;
    return transfer.copy(source, target, "", size, xf_getcurrenttime(), false, false);
}

int main(int argc, char* argv[])
{
    FXApp app("SwordfishCopyRegression", "Swordfish");
    app.init(argc, argv);
    app.create();
    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_ALWAYS);

    FXMainWindow owner(&app, _("Copy regression"));
    owner.create();
    if (getenv("SWORDFISH_TEST_DELETE_DIALOG_SCREENSHOT")) owner.show(PLACEMENT_SCREEN);
    File progress(&owner, _("Move to Trash"), DELETE);
    progress.create();
    progress.onTimeout(NULL, 0, NULL);
    assert(progress.getWidth() >= FXMIN(500, FXMAX(1, progress.getRoot()->getWidth() - 20)));
    captureProgressDialog(app, progress);
    progress.hide();

    char directory[] = "/tmp/swordfish-file-copy-XXXXXX";
    assert(mkdtemp(directory));
    FXString root(directory);
    FXString source = root + "/source.bin";
    FXString target = root + "/destination.bin";
    FXString part = target + ".part";

    const std::string original = "keep this destination until the replacement is complete";
    const std::string replacement(4 * 1024 * 1024, 'R');
    writeFile(source, replacement);

    expectedTarget.clear();
    assert(copyFile(&app, source, target, replacement.size(), false) == true);
    assert(partSeen);
    assert(readFile(target) == replacement);
    assert(access(part.text(), F_OK) != 0);

    writeFile(target, original);
    expectedTarget = original;
    assert(copyFile(&app, source, target, replacement.size(), false) == true);
    assert(partSeen);
    assert(readFile(target) == replacement);
    assert(access(part.text(), F_OK) != 0);

    writeFile(target, original);
    expectedTarget = original;
    assert(copyFile(&app, source, target, replacement.size(), true) == false);
    assert(partSeen);
    assert(readFile(target) == original);
    assert(access(part.text(), F_OK) != 0);

    FXString oldTarget = root + "/old-target";
    writeFile(oldTarget, original);
    assert(unlink(target.text()) == 0);
    assert(symlink(oldTarget.text(), target.text()) == 0);
    app.reg().writeUnsignedEntry("OPTIONS", "copy_intermediate", COPY_INTERMEDIATE_NEVER);
    expectedTarget = original;
    assert(copyFile(&app, source, target, replacement.size(), true) == false);
    struct stat targetInfo;
    assert(partSeen && lstat(target.text(), &targetInfo) == 0 && S_ISLNK(targetInfo.st_mode));
    assert(readFile(target) == original);
    assert(access(part.text(), F_OK) != 0);

    unlink(source.text());
    unlink(target.text());
    unlink(oldTarget.text());
    rmdir(root.text());
    return 0;
}
