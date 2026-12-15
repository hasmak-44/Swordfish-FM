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
typedef FXbool (*ExternalArchiveOpener)(FXWindow*, const FXString&);

// "View archives as folders" preference
FXbool enabled();
void setEnabled(FXbool);
// Format groups that open as folders, as a mask of FORMAT_* bits ("archive_folder_formats" preference)
enum
{
    FORMAT_ZIP = 1 << 0,
    FORMAT_7Z = 1 << 1,
    FORMAT_RAR = 1 << 2,
    FORMAT_TAR = 1 << 3,
    FORMAT_ISO = 1 << 4,
    FORMAT_PACKAGE = 1 << 5,
    FORMAT_OTHER = 1 << 6,
    FORMAT_COMPRESSED = 1 << 7,
    FORMAT_ALL = (1 << 8) - 1
};
FXuint formats();
void setFormats(FXuint);
void setExternalArchiveOpener(ExternalArchiveOpener);
// Explicitly selected files may be treated as archives regardless of their extension.
FXbool forceArchive(const FXString& path);
void forgetForcedArchive(const FXString& path);
// Archive names that open as folders (zip, 7z, rar, tar.*, iso, deb, rpm, ...) in an enabled format group
FXbool isArchiveName(const FXString& name);
// True for an archive file shown as a folder and for every path inside it
FXbool handles(const FXString& path);
// True only for paths strictly inside an archive
FXbool contains(const FXString& path);
// True when a real path exists or an archive folder path can still be opened. A folder inside an
// archive that has not been read yet counts as present until reading shows otherwise.
FXbool exists(const FXString& path);
// True when a drag and drop uri list names a path inside an archive
FXbool containsAny(const FXString& uris);
// Virtual archive paths are offered only to Swordfish drop targets.
FXDragType dragType(FXApp*);
// Uncompressed size of an archive already read in this session
FXbool knownSize(const FXString& path, FXulong& size);
// Uncompressed size and item counts below a folder inside an archive that has been read
FXbool folderTotals(const FXString& path, FXulong& size, FXuint& dirs, FXuint& files);
// Real folder that holds the outermost archive file of a handled path
FXString realFolder(const FXString& path);
// Outermost archive file that contains a handled path
FXString outerArchiveFile(const FXString& path);

// Listing interface shared with RemoteDirectory; selector is sent to object when rows change
const std::vector<RemoteDirectory::Entry>& entries(FXApp*, const FXString&, FXObject*, FXSelector);
FXbool loading(const FXString&);
FXbool loading(FXObject*);
FXString error(const FXString&);
FXbool encryptionUnsupported(const FXString&);
FXbool offerExternalArchiveManager(FXWindow*, const FXString&, const FXString&);
// Returns the external archiver's entry volume, or "" when this is not a split archive.
FXString splitArchiveTarget(const FXString&);
// Offers external handling and returns true when the file was recognized as a split archive.
FXbool offerSplitArchive(FXWindow*, const FXString&);
void refresh(const FXString&);
void release(FXObject*, const FXString& subtree = FXString::null);

// Copies archive members to a real folder with a progress window. Names that already exist get the
// regular Replace/Rename/Skip/Merge question. A target that is not an existing folder names the single copied item.
// For one item, savedPath receives its actual destination on success (including a numbered Rename).
FXbool extract(FXWindow* owner, const std::vector<FXString>& sources, const FXString& target, FXString* savedPath = NULL);
// Extracts all top-level items from an explicitly selected archive file.
FXbool extractAll(FXWindow* owner, const FXString& archive, const FXString& target);
// Extracts one file into a private read-only cache and returns its path ("" on failure)
FXString cacheCopy(FXWindow* owner, const FXString& path);
}

#endif
