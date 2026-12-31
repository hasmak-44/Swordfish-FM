#ifndef EXTRACTPROGRESS_H
#define EXTRACTPROGRESS_H

#include <sys/types.h>
#include "DialogBox.h"

class TransferPathLabel;

// Progress window for one archive extraction or creation run by an external tool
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
    FXString created;
    FXbool creating = false;
    FXbool createdExisted = false;
    FXuint expectedItems = 0;
    FXuint seenItems = 0;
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
    void build();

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
    // Creates archive with command; items is the number of entries the archiver reports, for the progress bar.
    // output is the file the command writes, if not archive. A new output left by a cancelled or failed
    // command is removed.
    ExtractProgress(FXWindow* owner, const FXString& archive, const FXString& directory, const FXString& command,
                    FXuint items, const FXString& output = FXString::null);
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

// The file name an extraction tool printed on one progress line, with the verb prefix and the
// trailing " OK" marker removed. Declared here so the archive regression suite can pin the accepted
// output forms: the marker has to be separated from the name by a space or a tab, because a name that
// merely ends in the letters OK must keep them (L-004).
FXString itemName(FXString line);

#endif
