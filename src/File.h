#ifndef FILE_H
#define FILE_H


#include <fx.h>
#include <functional>
#include <map>
#include <vector>
#include "DialogBox.h"
#include "OverwriteBox.h"
#include "MessageBox.h"


// File operations
enum
{
    COPY,
    RENAME,
    MOVE,
    SYMLINK,
    DELETE,
    CHMOD,
    CHOWN,
    EXTRACT,
    ARCHIVE,
#if defined(linux)
    PKG_INSTALL,
    PKG_UNINSTALL,
    MOUNT,
    UNMOUNT
#endif
};

// How a permission change is applied (H-07). The same mask must be applied
// against each item's own mode so a recursive Add or Clear keeps the bits it
// was not asked to touch, and only Set assigns an identical mode to all.
enum ChmodOp
{
    CHMOD_OP_SET,   // assign the given mode to every item
    CHMOD_OP_ADD,   // set the masked bits, keep the rest of each item's mode
    CHMOD_OP_CLEAR  // clear the masked bits, keep the rest of each item's mode
};

// Destination directory identities used to prevent recursive self-copy
struct inodelist
{
    dev_t st_dev = 0;
    ino_t st_ino = 0;
    inodelist* next = NULL;
};


// Single-line label that keeps long values readable by eliding their middle
class TransferPathLabel : public FXLabel
{
private:
    FXString value;

    void fit()
    {
        if (!id()) return;
        FXString shown = value;
        shown.substitute('\n', ' ');
        shown.substitute('\r', ' ');
        FXint available = FXMAX(0, getWidth() - getPadLeft() - getPadRight());
        FXFont* font = getFont();
        if (font->getTextWidth(shown) > available)
        {
            FXint count = shown.count(), low = 0, high = count;
            while (low < high)
            {
                FXint keep = (low + high + 1) / 2;
                FXint left = (keep + 1) / 2, right = keep / 2;
                FXString candidate = shown.left(shown.offset(left)) + "..." +
                                     shown.right(shown.length() - shown.offset(count - right));
                if (font->getTextWidth(candidate) <= available) low = keep;
                else high = keep - 1;
            }
            FXint left = (low + 1) / 2, right = low / 2;
            shown = shown.left(shown.offset(left)) + "..." +
                    shown.right(shown.length() - shown.offset(count - right));
        }
        FXLabel::setText(shown);
    }

public:
    TransferPathLabel(FXComposite* parent, const FXString& text) :
        FXLabel(parent, text, NULL, JUSTIFY_LEFT | LAYOUT_FILL_X), value(text) {}

    virtual FXint getDefaultWidth() { return 1; }
    virtual void position(FXint x, FXint y, FXint width, FXint height)
    {
        FXLabel::position(x, y, width, height);
        fit();
    }
    virtual void resize(FXint width, FXint height)
    {
        FXLabel::resize(width, height);
        fit();
    }
    void setValue(const FXString& text)
    {
        value = text;
        setTipText(text);
        fit();
    }
};


class File : public DialogBox
{
    FXDECLARE(File)

private:
    FXuint op = 0;
    FXWindow* ownerwin = NULL;
    FXulong totalsourcesize = 0;
    FXString copysuffix;
    FXuint copysuffix_pos = 0;
    FXlong totaldataread = 0;
    FXlong prevTotaldataread = 0;
    FXulong copyspeedSourcesize = 0;
    FXString copyspeedHsourcesize;
    FXuint numsel = 0;
    FXdouble vecCopyspeed[NMAX_COPY_SPEED];
    FXuint numcopyspeed = 0;
    FXlong lastUiUpdate = 0;
    FXbool independent = false;
    FXbool paused = false;
    FXbool skipped = false;
    FXbool warned = false;
    FXbool finished = false;
    pid_t activeChild = -1;
    FXButton* pauseButton = NULL;
    void (*changeCallback)(void*, const FXString&) = NULL;
    void* changeData = NULL;
    std::map<FXString, FXulong> sourceSizes;
    FXbool removingDirectory = false;


    void initialize(FXWindow*, const FXuint, const FXuint);
    void notifyChange(const FXString&);
    void setPathLabel(FXLabel*, const FXString&);
    void setInfoLabel(FXLabel*, const FXString&);
    FXbool runHostCopy(const FXString&, FXString&, const std::function<void()>& observe = std::function<void()>());

protected:

    // Inline function
    // Force check of timeout for progress dialog (to avoid latency problems)
    int checkProgressBarTimeout(void)
    {
        if (getApp()->hasTimeout(this, File::ID_PROGRESSBAR))
        {
            if (getApp()->remainingTimeout(this, File::ID_PROGRESSBAR) == 0)
            {
                getApp()->removeTimeout(this, File::ID_PROGRESSBAR);
                show(PLACEMENT_OWNER);

                getApp()->forceRefresh();
                getApp()->flush();
                return 1;
            }
        }
        return 0;
    }

    void forceTimeout(void);
    void restartTimeout(void);
    FXlong fullread(int, FXuchar*, FXlong);
    FXlong fullwrite(int, const FXuchar*, FXlong);

    int checkTargetOutsideSource(const FXString&, const FXString&);
    int resolveConflict(const FXString&, FXString&, FXbool merge = true,
                        FXbool restart_timeout = true, FXbool confirm = true);
    int copyfile(const FXString&, const FXString&, const FXString&, const FXulong, const FXulong, const FXbool,
                 const FXbool syncBeforeRemoval);
    int md5file(const FXString&, FXString&, int&);
    int verifycopy(const FXString&, const FXString&, const FXString&);
    int copyrec(const FXString&, const FXString&, const FXString&, const FXulong, const FXulong, inodelist*,
                const FXbool, const FXbool confirm = true, const FXbool syncBeforeRemoval = false);
    int copydir(const FXString&, const FXString&, const FXString&, const FXulong, const FXulong, struct stat&,
                inodelist*, const FXbool, const FXbool moving = false);
    int rchmod(char*, char*, mode_t, const FXbool, const FXbool, const ChmodOp);
    int rchown(char*, char*, uid_t, gid_t, const FXbool, const FXbool);

    FXLabel* uplabel = NULL;
    FXLabel* downlabel = NULL;
    FXLabel* datalabel = NULL;
    FXLabel* timelabel = NULL;
    FXLabel* statusLabel = NULL;
    FXString activityStatus;
    FXString datatext;
    FXString timetext;
    FXProgressBar* progressbar = NULL;
    FXButton* cancelButton = NULL;
    FXbool confirmOverwrite = true;
    FXuint conflictAnswers[16] = {};
    FXString displayPrefix;
    FXString displayShown;
    FXbool cancelled = false;
    MessageBox* mbox = NULL;

public:
    File()
    {
    }
    ~File();
    void create();
    FXbool uiUpdateDue(void);

    File(FXWindow* owner, FXString title, const FXuint operation, const FXuint num = 1);
    File(FXApp* app, FXString title, const FXuint operation, const FXuint num = 1);

    enum
    {
        ID_CANCEL_BUTTON=DialogBox::ID_LAST,
        ID_PAUSE_BUTTON,
        ID_PROGRESSBAR,
        ID_SOURCESIZE,
        ID_COPYSPEED,
        ID_COMPLETE,
        ID_LAST
    };

    void startIndependent();
    void setIndependentStatus(const FXString&);
    void setIndependentPaths(const FXString&, const FXString&);
    void beginTransfer();
    void finishIndependent(FXbool errors);
    void processProgressEvents();
    void setChangeCallback(void (*callback)(void*, const FXString&), void* data)
    {
        changeCallback = callback;
        changeData = data;
    }
    FXbool hasSkipped() const { return skipped; }
    // Conflict questions show sources below prefix under shown instead, e.g. staged archive items
    void setSourceDisplay(const FXString& prefix, const FXString& shown)
    {
        displayPrefix = prefix;
        displayShown = shown;
    }
    FXbool hasWarnings() const { return warned; }
    void rememberSourceSize(const FXString& path, FXulong size)
    {
        if (independent) sourceSizes[path] = size;
    }
    FXulong sourceSize(const FXString& path) const;


    FXbool isCancelled()
    {
        return cancelled;
    }

    void hideProgressDialog()
    {
        forceTimeout();
    }

    void showProgressDialog()
    {
        restartTimeout();
    }

    FXulong getTotalSourceSize() const
    {
        return totalsourcesize;
    }

    void setTotalSourceSize(FXulong size)
    {
        totalsourcesize = size;
    }

    int copy(const FXString&, const FXString&, const FXString&, const FXulong, const FXulong,
             const FXbool confirm_dialog = true, const FXbool preserve_date = true);
    // On a true result, resolvedTarget is empty for Skip and holds the chosen name otherwise.
    int fmove(const FXString&, const FXString&, const FXString& hsourcesize = "",
              const FXulong sourcesize = 0, const FXulong tstart = 0, const FXbool restore = false,
              FXString* resolvedTarget = NULL);
    int frestore(const FXString& source, const FXString& target, FXString* resolvedTarget = NULL)
    {
        return fmove(source, target, "", 0, 0, true, resolvedTarget);
    }
    // On a true result, resolvedTarget is empty for Skip and holds the chosen
    // destination otherwise (a numbered name when the conflict dialog renamed it).
    int rename(const FXString&, const FXString&, FXString* resolvedTarget = NULL);
    int symlink(const FXString&, const FXString&);
    int remove(const FXString&);

    FXString sourcesize(const FXString, FXulong*, const FXbool url = false);
    FXString sourcesize(const std::vector<FXString>&, FXulong*);

    int chmod(char*, char*, mode_t, const FXbool, const FXbool dironly = false, const FXbool fileonly = false,
              const ChmodOp op = CHMOD_OP_SET);
    int chown(char*, char*, uid_t, gid_t, const FXbool, const FXbool dironly = false, const FXbool fileonly = false);
    int extract(const FXString, const FXString, const FXString);
    int archive(const FXString, const FXString, const std::vector<FXString>& items = std::vector<FXString>());

#if defined(linux)
    int mount(const FXString, const FXString, const FXString, FXString* output = NULL, int* status = NULL);
    int pkgInstall(const FXString, const FXString);
    int pkgUninstall(const FXString, FXuint format);

#endif
    long onCmdCancel(FXObject*, FXSelector, void*);
    long onDialogCancel(FXObject*, FXSelector, void*);
    long onCmdPause(FXObject*, FXSelector, void*);
    long onTimeout(FXObject*, FXSelector, void*);
    long onComplete(FXObject*, FXSelector, void*);
    long onSourceSizeRefresh(FXObject*, FXSelector, void*);
    long onCopySpeed(FXObject*, FXSelector, void*);
};
#endif
