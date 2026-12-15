#include "config.h"

#include <fx.h>
#include "i18n.h"
#include "MessageBox.h"
#include "startupnotification.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/wait.h>
#include <unistd.h>

class Answerer : public FXObject
{
    FXApp& app;
public:
    FXString seen;
    explicit Answerer(FXApp& application) : app(application) {}
    long handle(FXObject*, FXSelector, void*) override
    {
        if (MessageBox* box = dynamic_cast<MessageBox*>(app.getModalWindow()))
        {
            seen += box->getText() + "\n";
            box->handle(this, FXSEL(SEL_COMMAND, MessageBox::ID_CLICKED_OK), NULL);
        }
        app.addTimeout(this, 1, 20);
        return 1;
    }
};

static int launchLogs()
{
    int count = 0;
    DIR* folder = opendir("/tmp");
    assert(folder);
    while (struct dirent* entry = readdir(folder))
    {
        if (strncmp(entry->d_name, "swordfish-launch-", 17) == 0) count++;
    }
    closedir(folder);
    return count;
}

int main(int argc, char** argv)
{
    FXApp app("SwordfishLaunchErrorRegression", "Swordfish");
    app.init(argc, argv);
    app.create();
    FXMainWindow owner(&app, "Launch error regression");
    owner.create();
    Answerer answerer(app);
    app.addTimeout(&answerer, 1, 20);

    const int before = launchLogs();
#ifdef STARTUP_NOTIFICATION
    assert(runcmd("echo launch-error-detail >&2; exit 3", "sh", "/tmp", "/tmp", false, "") == 0);
#else
    assert(runcmd("echo launch-error-detail >&2; exit 3", "/tmp", "/tmp") == 0);
#endif
    assert(launchLogs() == before);
    printf("PASS: the launch error log is not visible in /tmp, so a killed app cannot leave it behind\n");

    int status;
    const pid_t child = wait(&status);
    assert(child > 0);
    handleCommandExit(&owner, child, status);
    assert(answerer.seen.find("launch-error-detail") >= 0 && answerer.seen.find("Exit status: 3") >= 0);
    printf("PASS: the failure dialog shows the command's error output\n");
    assert(answerer.seen.find("echo launch-error-detail >&2; exit 3") >= 0);
    printf("PASS: '&' in the message is shown, not taken as a hotkey\n");
    return 0;
}
