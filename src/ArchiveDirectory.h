#ifndef ARCHIVEDIRECTORY_H
#define ARCHIVEDIRECTORY_H

#include <fx.h>
#include <vector>

#include "RemoteDirectory.h"

// Read-only archive folders, listed and extracted in process with libarchive.
// Archive contents use natural paths: the archive file is a folder component,
// e.g. /home/u/a.zip/docs/x.txt or /home/u/b.deb/data.tar.xz/usr.
// Nothing is mounted, so other programs never see the archive contents.
namespace ArchiveDirectory
{
// "View archives as folders" preference
FXbool enabled();
void setEnabled(FXbool);
// Archive names that open as folders (zip, 7z, rar, tar.*, iso, deb, rpm, ...)
FXbool isArchiveName(const FXString& name);
// True for an archive file shown as a folder and for every path inside it
FXbool handles(const FXString& path);
// True only for paths strictly inside an archive
FXbool contains(const FXString& path);
// True when a drag and drop uri list names a path inside an archive
FXbool containsAny(const FXString& uris);
// Uncompressed size of an archive already read in this session
FXbool knownSize(const FXString& path, FXulong& size);
// Uncompressed size and item counts below a folder inside an archive that has been read
FXbool folderTotals(const FXString& path, FXulong& size, FXuint& dirs, FXuint& files);
// Real folder that holds the outermost archive file of a handled path
FXString realFolder(const FXString& path);

// Listing interface shared with RemoteDirectory; selector is sent to object when rows change
const std::vector<RemoteDirectory::Entry>& entries(FXApp*, const FXString&, FXObject*, FXSelector);
FXbool loading(const FXString&);
FXbool loading(FXObject*);
FXString error(const FXString&);
void refresh(const FXString&);
void release(FXObject*, const FXString& subtree = FXString::null);

// Copies archive members to a real folder with a progress window. Existing items are never
// overwritten. A target that is not an existing folder names the single copied item.
FXbool extract(FXWindow* owner, const std::vector<FXString>& sources, const FXString& target);
// Extracts one file into a private read-only cache and returns its path ("" on failure)
FXString cacheCopy(FXWindow* owner, const FXString& path);
}

#endif
