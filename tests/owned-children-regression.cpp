// Focused regression for WP-09 M-043: the SIGCHLD harvester reaps only the children the
// application registered, so a child another owner waits for keeps its exit status.
#include "config.h"
#include "i18n.h"
#include <fx.h>
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>
#include "xfeutils.h"
#include "icons.h"
#include "XFileExplorer.h"
#include "xfedefs.h"

extern FXString execpath, homedir, xdgdatahome, xdgconfighome;
extern FXMainWindow* mainWindow;

// Forks a child that exits with the given status immediately.
static pid_t forkExiting(int code)
{
    const pid_t child = fork();
    assert(child >= 0);
    if (child == 0)
    {
        _exit(code);
    }
    return child;
}

// Waits until the child is a zombie without reaping it.
static void waitForZombie(pid_t child)
{
    for (int waited = 0; waited < 300; ++waited)
    {
        siginfo_t info;
        memset(&info, 0, sizeof(info));
        if (waitid(P_PID, child, &info, WEXITED | WNOHANG | WNOWAIT) == 0 && info.si_pid == child)
        {
            return;
        }
        usleep(10000);
    }
    assert(!"child never exited");
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, NULL, _IOLBF, 0);
    assert(argc == 4);
    const FXString fixture = argv[1];
    const FXString executable = FXPath::absolute(argv[2]);
    const FXString icons = argv[3];

    FXApp app("SwordfishOwnedChildrenTest", "SwordfishOwnedChildrenTest");
    int appArgc = 1;
    char* appArgv[] = {argv[0], NULL};
    app.init(appArgc, appArgv);
    homedir = FXSystem::getHomeDirectory();
    xdgconfighome = homedir + "/config";
    xdgdatahome = homedir + "/data";
    execpath = executable;
    app.reg().writeStringEntry("SETTINGS", "iconpath", icons.text());
    FXuint status = 0;
    assert(loadAppIcons(&app, &status));

    vector_FXString paths;
    paths.push_back(fixture);
    XFileExplorer* window = new XFileExplorer(&app, paths, -1);
    mainWindow = window;
    app.create();
    window->show();
    app.addSignal(SIGCHLD, window, XFileExplorer::ID_HARVEST);

    // 1. A child whose owner waits for it itself (popen/pclose style, or any direct
    //    waitpid) must keep its exit status: the harvest must not consume it (M-043).
    {
        const pid_t child = forkExiting(7);
        waitForZombie(child);
        window->onSigHarvest(NULL, 0, NULL);
        int childStatus = 0;
        const pid_t reaped = waitpid(child, &childStatus, WNOHANG);
        assert(reaped == child);
        assert(WIFEXITED(childStatus) && WEXITSTATUS(childStatus) == 7);
        puts("PASS: a child another owner waits for keeps its exit status across a harvest");
    }

#ifdef XF_OWNED_CHILDREN_API
    // 2. A registered child is reaped by the harvester exactly once.
    {
        const pid_t child = forkExiting(9);
        assert(xf_ownchild(child));
        assert(xf_isownchild(child));
        waitForZombie(child);
        window->onSigHarvest(NULL, 0, NULL);
        int childStatus = 0;
        assert(waitpid(child, &childStatus, WNOHANG) < 0 && errno == ECHILD);
        assert(!xf_isownchild(child));
        puts("PASS: the harvester reaps a registered child exactly once");
    }

    // 3. An entry whose owner reaped the child first is dropped, not reported twice.
    {
        const pid_t child = forkExiting(3);
        assert(xf_ownchild(child));
        waitForZombie(child);
        int childStatus = 0;
        assert(waitpid(child, &childStatus, 0) == child);
        window->onSigHarvest(NULL, 0, NULL);
        assert(!xf_isownchild(child));
        puts("PASS: a child reaped by its owner leaves no stale registry entry");
    }

    // 4. One harvest with both kinds of child: the registered one is reaped, the other
    //    keeps its status.
    {
        const pid_t owned = forkExiting(11);
        const pid_t kept = forkExiting(13);
        assert(xf_ownchild(owned));
        waitForZombie(owned);
        waitForZombie(kept);
        window->onSigHarvest(NULL, 0, NULL);
        int childStatus = 0;
        assert(waitpid(kept, &childStatus, WNOHANG) == kept);
        assert(WIFEXITED(childStatus) && WEXITSTATUS(childStatus) == 13);
        assert(waitpid(owned, &childStatus, WNOHANG) < 0 && errno == ECHILD);
        assert(!xf_isownchild(owned));
        puts("PASS: one harvest reaps the registered child and leaves the other alone");
    }

    // 5. The registry is bounded and duplicate registration is idempotent.
    {
        assert(!xf_ownchild(0) && !xf_ownchild(-1));
        const pid_t child = forkExiting(0);
        waitForZombie(child);
        assert(xf_ownchild(child));
        assert(xf_ownchild(child));
        assert(xf_disownchild(child));
        assert(!xf_disownchild(child));
        assert(waitpid(child, NULL, 0) == child);
        puts("PASS: the owned-child registry rejects invalid PIDs and is idempotent");
    }

    // 6. The registry is bounded: a registration beyond XF_MAX_OWNED_CHILDREN is refused instead of
    //    overwriting a live entry, and a released slot becomes reusable (M-043, RA-05).
    {
        // Placeholder pids we can never be the parent of: waitpid on them answers ECHILD, which is the
        // registry's own stale-entry path, so filling the table with them is safe.
        std::vector<pid_t> filled;
        for (int i = 0; i < XF_MAX_OWNED_CHILDREN; ++i)
        {
            const pid_t placeholder = (pid_t)(400000 + i);
            if (!xf_ownchild(placeholder)) break;
            filled.push_back(placeholder);
        }
        assert(!filled.empty());
        assert(!xf_ownchild((pid_t)499999));
        assert(xf_disownchild(filled.front()));
        assert(xf_ownchild((pid_t)499998));
        assert(xf_disownchild((pid_t)499998));
        for (pid_t placeholder : filled) xf_disownchild(placeholder);
        puts("PASS: the owned-child registry refuses a registration beyond its capacity and reuses a freed slot");
    }
#else
    puts("SKIP: the owned-child registry is not present in this build (baseline)");
#endif

    puts("OK");
    std::fflush(stdout);
    std::_Exit(0);
}
