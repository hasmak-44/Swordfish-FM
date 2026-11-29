#ifndef EXTRACTPROGRESS_H
#define EXTRACTPROGRESS_H

#include <sys/types.h>
#include "DialogBox.h"

class TransferPathLabel;

// Progress window for one archive extraction run by an external tool
class ExtractProgress : public DialogBox
{
    FXDECLARE(ExtractProgress)
public:
    enum Result
    {
        EXTRACT_SUCCEEDED,
        EXTRACT_FAILED,
        EXTRACT_CANCELLED
    };

private:
    FXString archive;
    FXString directory;
    FXString command;
    FXString output;
    FXString pending;
    TransferPathLabel* statusLabel = NULL;
    TransferPathLabel* fileLabel = NULL;
    FXProgressBar* progressbar = NULL;
    FXButton* cancelButton = NULL;
    FXulong archiveSize = 0;
    dev_t archiveDevice = 0;
    ino_t archiveInode = 0;
    pid_t child = -1;
    int channel = -1;
    int exitStatus = 0;
    FXint cancelPolls = 0;
    FXbool exited = false;
    FXbool cancelled = false;
    FXbool finished = false;
    Result result = EXTRACT_FAILED;

    ExtractProgress() {}
    void readOutput();
    void closeChannel();
    void updateProgress();
    void finish();

public:
    enum
    {
        ID_CANCEL_BUTTON = DialogBox::ID_LAST,
        ID_READ,
        ID_POLL,
        ID_COMPLETE,
        ID_LAST
    };

    ExtractProgress(FXWindow* owner, const FXString& archive, const FXString& directory, const FXString& command);
    virtual ~ExtractProgress();

    // Run the command in directory and keep the window open until it has finished
    Result run();
    const FXString& getOutput() const { return output; }

    // Record the status of a child reaped by the application SIGCHLD handler
    static FXbool harvest(int child, int status);

    long onCmdCancel(FXObject*, FXSelector, void*);
    long onRead(FXObject*, FXSelector, void*);
    long onPoll(FXObject*, FXSelector, void*);
    long onComplete(FXObject*, FXSelector, void*);
};

#endif
