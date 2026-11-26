#ifndef PROFILEBACKUP_H
#define PROFILEBACKUP_H

#include <vector>

// Copies of the settings folder (config/swordfish): settings, bookmarks, tab groups and theme choices
namespace ProfileBackup
{
enum { DEFAULT_KEEP = 5, MAX_KEEP = 100 };

// Folder holding the backups: portable-data/Backup, or ~/.local/share/swordfish/Backup when installed
FXString folder();

// Backup names, newest first
std::vector<FXString> list();

// Copy the settings folder into a new backup named after the current date and time, then keep the newest backups
FXbool create(FXuint keep, FXString& name, FXString& error, const FXString& label = FXString::null);

// Replace the settings folder with a backup; the caller must restart without saving settings
FXbool restore(const FXString& name, FXString& error);

// Start a backup in the background; returns false if one is already running
FXbool startBackground(FXuint keep);

// Poll a background backup: true once it has finished, with its result
FXbool finished(FXbool& success, FXString& name, FXString& error);

// True while a backup is being made
FXbool busy();

// Number of backups to keep, from the settings
FXuint keepCount(FXApp*);
}

#endif
