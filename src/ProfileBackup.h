#ifndef PROFILEBACKUP_H
#define PROFILEBACKUP_H

#include <vector>

// Copies of the settings folder (config/swordfish): settings, bookmarks, tab groups and theme choices.
//
// A backup is a folder in the backup folder named "<number> <date> <time>" with an optional label.
// Numbers increase with every backup, so manual and automatic backups form one sequence and the newest
// backup is always the highest number. Keeping a count of backups prunes the oldest ones, and only the
// folders this application made are pruned, so a copy made by hand in the file manager is never deleted.
namespace ProfileBackup
{
enum { DEFAULT_KEEP = 5, MAX_KEEP = 100 };

// What a backup attempt did
enum class Outcome
{
    Created,          // a verified backup was published
    NothingToBackUp,  // the settings folder is empty or missing, so nothing was published
    Failed            // the copy failed; "error" says why, and nothing was published or pruned
};

// Folder holding the backups: portable-data/Backup, or ~/.local/share/swordfish/Backup when installed
FXString folder();

// Backup folders, newest first. A folder counts as a backup when it holds the settings file or the
// marker, so a copy made by hand appears in the list and can be restored.
std::vector<FXString> list();

// Copy the settings folder into a new numbered backup, verify the copy, and only then keep the newest
// "keep" backups. "name" is set when a backup was created.
Outcome create(FXuint keep, FXString& name, FXString& error, const FXString& label = FXString::null);

// Replace the settings folder with a backup; the caller must restart without saving settings
FXbool restore(const FXString& name, FXString& error);

// Start a backup in the background and return its request id. False means a backup is already running
// ("error" says so) or the worker could not start.
FXbool startBackground(FXuint keep, FXuint& request, FXString& error);

// Collect the result of one request: true once that request has finished
FXbool finished(FXuint request, Outcome& outcome, FXString& name, FXString& error);

// True while a backup is being made
FXbool busy();

// Wait up to "milliseconds" for a running backup; the application's shutdown path uses this so a quick
// exit does not leave an accepted backup half written (S9-053)
void waitForPending(FXuint milliseconds);

// Number of backups to keep, from the settings
FXuint keepCount(FXApp*);
}

#endif
