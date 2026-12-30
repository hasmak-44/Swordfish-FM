#include "config.h"

#include <fx.h>
#include "i18n.h"
#include "MessageBox.h"
#include "startupnotification.h"
#include "xfeutils.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cstdlib>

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

    // H-45: a flooding child must not block and only a bounded diagnostic may be
    // kept. The capture is a bounded pipe whose read end is drained when the child
    // is harvested and whose write end is non-blocking, so this case finishes and
    // the retained text stays small.
    {
        const int beforeFlood = launchLogs();
        const FXString flood = "i=0; while [ $i -lt 400 ]; do printf '%01000d\\n' 0 >&2; i=$((i+1)); done; exit 4";
#ifdef STARTUP_NOTIFICATION
        assert(runcmd(flood, "sh", "/tmp", "/tmp", false, "") == 0);
#else
        assert(runcmd(flood, "/tmp", "/tmp") == 0);
#endif
        int floodStatus = 0;
        pid_t floodChild = 0;
        for (int spins = 0; spins < 2000 && floodChild <= 0; ++spins)
        {
            floodChild = waitpid(-1, &floodStatus, WNOHANG);
            if (floodChild <= 0)
            {
                app.runOneEvent(false);
                usleep(1000);
            }
        }
        assert(floodChild > 0);
        answerer.seen.clear();
        handleCommandExit(&owner, floodChild, floodStatus);
        assert(answerer.seen.find("Exit status: 4") >= 0);
        assert(answerer.seen.length() < 10000);
        assert(launchLogs() == beforeFlood);
        printf("PASS: a flooding child is drained and its captured output stays bounded (H-45)\n");
    }

    // H-25: a place or mount folder name with shell metacharacters must reach the
    // second window as a single argument
    {
        char scratchTemplate[] = "/tmp/swordfish-h25-XXXXXX";
        char* scratch = mkdtemp(scratchTemplate);
        assert(scratch);
        const FXString folder = FXString(scratch) + "/place dir;touch " + FXString(scratch) + "/pwned";
        const FXString stub = FXString(scratch) + "/stub";
        const FXString recorded = FXString(scratch) + "/argv";
        const FXString marker = FXString(scratch) + "/pwned";
        FILE* script = fopen(stub.text(), "w");
        assert(script);
        fprintf(script, "#!/bin/sh\nprintf '%%s\\n' \"$@\" > '%s'\n", recorded.text());
        assert(fclose(script) == 0);
        assert(chmod(stub.text(), 0755) == 0);

        auto runAndRead = [&](const FXString& command) -> FXString
        {
            assert(system(command.text()) == 0);
            FXFile file;
            assert(file.open(recorded, FXIO::Reading));
            char buffer[1024];
            FXival count = file.readBlock(buffer, sizeof(buffer) - 1);
            assert(count > 0);
            buffer[count] = '\0';
            file.close();
            return FXString(buffer);
        };

        assert(runAndRead(xf_newwindowcommand(stub, folder, FXString::null)) == folder + "\n");
        assert(!xf_existfile(marker));
        printf("PASS: a folder name with spaces and shell metacharacters arrives as one argument (H-25)\n");

        assert(runAndRead(xf_newwindowcommand(stub, folder, "book mark")) ==
               "--bookmark\nbook mark\n" + folder + "\n");
        printf("PASS: the bookmark name and folder stay separate arguments (H-25)\n");
        unlink(stub.text());
        unlink(recorded.text());
        rmdir(scratch);
    }
    return 0;
}
