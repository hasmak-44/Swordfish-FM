// Read-only archive folders: in-process listing and safe extraction with libarchive

#include "config.h"
#include "i18n.h"

#include <archive.h>
#include <archive_entry.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include <glib.h>
#include <fx.h>
#include <fxkeys.h>

#include "xfedefs.h"
#include "icons.h"
#include "xfeutils.h"
#include "AppLogger.h"
#include "DialogBox.h"
#include "File.h"
#include "MessageBox.h"
#include "ArchiveDirectory.h"

#ifndef RENAME_NOREPLACE
#define RENAME_NOREPLACE (1 << 0)
#endif

namespace
{
// One archive member; implicit folders (only implied by deeper paths) have ordinal -1
struct Member
{
    la_int64_t ordinal = -1;
    mode_t mode = S_IFDIR | 0755;
    FXlong size = 0;
    time_t mtime = 0;
    uid_t uid = 0;
    gid_t gid = 0;
    std::string symlink;
    std::string hardlink;
    FXbool encrypted = false;
};

struct Index
{
    std::map<std::string, Member> members;
    std::map<std::string, std::vector<RemoteDirectory::Entry>> dirs;
    FXString diagnostic;
    int format = 0;
};

// Background preparation of one archive: extract a nested archive to the cache, then read its headers
struct Job
{
    std::string source;
    std::string name;
    std::string parentSource;
    la_int64_t parentOrdinal = -1;
    std::atomic<bool> done{false};
    std::atomic<bool> cancel{false};
    Index index;
    FXString diagnostic;
    FXbool unsupportedEncryption = false;
};

struct Archive
{
    std::string root;      // Path shown to the user, e.g. /home/u/a.zip or /home/u/a.deb/data.tar.xz
    std::string source;    // Real file that libarchive reads
    std::string parent;    // Root of the containing archive (empty for a real archive file)
    std::string member;    // Member path inside the parent
    FXbool owned = false;  // Source is a private cache copy
    enum State { IDLE, LOADING, READY, FAILED } state = IDLE;
    std::shared_ptr<Job> job;
    Index index;
    FXString diagnostic;
    FXbool unsupportedEncryption = false;
    struct stat stamp;
    FXlong used = 0;
};

struct Watch
{
    FXObject* object;
    FXSelector selector;
    std::string path;
};

const size_t KEEP_UNWATCHED = 6;
const FXuint POLL_DELAY = 50;
// Archives have no item or size limits; writes stop before the target drive has less than this free
const FXulong FREE_SPACE_RESERVE = 512ULL * 1024 * 1024;

FXString spaceError(int file, FXulong bytes)
{
    struct statvfs space;
    if (fstatvfs(file, &space) != 0)
        return FXString(_("Can't check free space: ")) + strerror(errno);
    const FXulong block = space.f_frsize ? space.f_frsize : space.f_bsize;
    if (!block) return _("Can't determine the filesystem's available space.");
    const FXulong needed = bytes + FREE_SPACE_RESERVE;
    if (space.f_bavail < needed / block + (needed % block != 0))
        return _("Not enough free space. Swordfish keeps 512 MiB free on the target drive.");
    return FXString::null;
}

FXString spaceError(const std::string& folder, FXulong bytes)
{
    int file = open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (file < 0) return FXString(_("Can't check free space: ")) + strerror(errno);
    FXString error = spaceError(file, bytes);
    if (::close(file) != 0 && error.empty()) error = strerror(errno);
    return error;
}

int enabledState = -1;
FXint formatState = -1;
std::map<std::string, Archive> archives;
std::vector<Watch> watches;
std::string cacheRoot;
// The process that created the cache; only it may remove it (M-201).
pid_t cacheOwner = 0;

// Uncompressed sizes of archives read in this session, kept after their index is evicted
struct KnownSize
{
    struct stat stamp;     // Outermost archive file when the size was measured
    FXulong size;
};
std::map<std::string, KnownSize> knownSizes;
std::map<std::string, std::string> zipPassphrases;
std::set<std::string> forcedArchives;
ArchiveDirectory::ExternalArchiveOpener externalArchiveOpener = NULL;

FXbool sameStamp(const struct stat& a, const struct stat& b)
{
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino && a.st_size == b.st_size &&
           a.st_mtim.tv_sec == b.st_mtim.tv_sec && a.st_mtim.tv_nsec == b.st_mtim.tv_nsec &&
           a.st_ctim.tv_sec == b.st_ctim.tv_sec && a.st_ctim.tv_nsec == b.st_ctim.tv_nsec;
}

FXbool currentStamp(const Archive& archive)
{
    struct stat now;
    return stat(archive.source.c_str(), &now) == 0 && sameStamp(now, archive.stamp);
}

const Archive& outermost(const Archive& archive)
{
    const Archive* top = &archive;
    while (!top->parent.empty()) top = &archives.at(top->parent);
    return *top;
}

std::string archivePath(const FXString& path)
{
    std::string text(path.text());
    while (text.size() > 1 && text.back() == '/') text.pop_back();
    return text;
}

FXbool within(const std::string& path, const std::string& root)
{
    return path == root || (path.size() > root.size() && path.compare(0, root.size(), root) == 0 &&
                            path[root.size()] == '/');
}

std::string baseName(const std::string& path)
{
    size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string parentOf(const std::string& path)
{
    size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

// Archive member names become safe relative paths: leading slashes are dropped and ".." is refused
FXbool sanitize(const char* raw, std::string& out)
{
    out.clear();
    if (!raw) return false;
    const char* p = raw;
    while (*p)
    {
        const char* end = strchr(p, '/');
        size_t length = end ? (size_t)(end - p) : strlen(p);
        if (length == 2 && p[0] == '.' && p[1] == '.') return false;
        if (length > 0 && !(length == 1 && p[0] == '.'))
        {
            if (!out.empty()) out += '/';
            out.append(p, length);
        }
        if (!end) break;
        p = end + 1;
    }
    return !out.empty();
}

// Resolves a member symlink inside the archive; absolute and escaping targets are not followed
FXbool resolveLink(const Index& index, std::string path, const Member*& result, std::string* target = NULL)
{
    for (int depth = 0; depth < 8; ++depth)
    {
        auto found = index.members.find(path);
        if (found == index.members.end()) return false;
        const Member& member = found->second;
        if (!S_ISLNK(member.mode))
        {
            result = &member;
            if (target) *target = path;
            return true;
        }
        if (member.symlink.empty() || member.symlink[0] == '/') return false;
        std::vector<std::string> parts;
        std::string base = parentOf(path);
        std::string combined = base.empty() ? member.symlink : base + "/" + member.symlink;
        size_t start = 0;
        while (start <= combined.size())
        {
            size_t end = combined.find('/', start);
            if (end == std::string::npos) end = combined.size();
            std::string part = combined.substr(start, end - start);
            if (part == "..")
            {
                if (parts.empty()) return false;
                parts.pop_back();
            }
            else if (!part.empty() && part != ".") parts.push_back(part);
            start = end + 1;
        }
        path.clear();
        for (const std::string& part : parts) path += (path.empty() ? "" : "/") + part;
        if (path.empty()) return false;
    }
    return false;
}

const Member* hardlinkTarget(const Index& index, const Member& member)
{
    const Member* current = &member;
    for (int depth = 0; depth < 8 && !current->hardlink.empty(); ++depth)
    {
        auto found = index.members.find(current->hardlink);
        if (found == index.members.end()) return NULL;
        current = &found->second;
    }
    return current->hardlink.empty() && current->ordinal >= 0 ? current : NULL;
}

void addMember(Index& index, const std::string& path, const Member& member, time_t folderTime, size_t& conflicts)
{
    // Every parent must be a folder; a file in the way becomes a folder too
    for (size_t slash = path.find('/'); slash != std::string::npos; slash = path.find('/', slash + 1))
    {
        std::string parent = path.substr(0, slash);
        auto found = index.members.find(parent);
        if (found == index.members.end())
        {
            Member folder;
            folder.mtime = folderTime;
            folder.uid = member.uid;
            folder.gid = member.gid;
            index.members[parent] = folder;
        }
        else if (!S_ISDIR(found->second.mode))
        {
            Member folder;
            folder.mtime = found->second.mtime;
            folder.uid = found->second.uid;
            folder.gid = found->second.gid;
            found->second = folder;
            ++conflicts;
        }
    }
    auto found = index.members.find(path);
    if (found != index.members.end())
    {
        if (S_ISDIR(found->second.mode) && !S_ISDIR(member.mode))
        {
            // A folder that already holds items stays a folder
            FXbool children = false;
            auto next = index.members.lower_bound(path + "/");
            if (next != index.members.end() && within(next->first, path)) children = true;
            if (children)
            {
                ++conflicts;
                return;
            }
        }
        else if (!S_ISDIR(found->second.mode) || found->second.ordinal >= 0)
        {
            ++conflicts;
        }
    }
    index.members[path] = member;
}

void buildRows(Index& index)
{
    index.dirs[""];
    for (const auto& pair : index.members)
    {
        const Member& member = pair.second;
        if (S_ISDIR(member.mode)) index.dirs[pair.first];
        RemoteDirectory::Entry entry;
        memset(&entry.info, 0, sizeof(entry.info));
        entry.name = baseName(pair.first).c_str();
        const Member* shown = &member;
        if (!member.hardlink.empty())
        {
            const Member* target = hardlinkTarget(index, member);
            if (target) shown = target;
        }
        entry.info.st_mode = shown->mode;
        entry.info.st_size = S_ISREG(shown->mode) ? shown->size : 0;
        entry.info.st_mtime = entry.info.st_ctime = entry.info.st_atime = member.mtime;
        entry.info.st_uid = member.uid;
        entry.info.st_gid = member.gid;
        entry.info.st_nlink = 1;
        entry.readable = 1;
        entry.executable = S_ISDIR(shown->mode) || (shown->mode & 0111) ? 1 : 0;
        if (S_ISLNK(member.mode))
        {
            entry.symlink = true;
            entry.link = member.symlink.c_str();
            const Member* target = NULL;
            if (resolveLink(index, pair.first, target))
            {
                entry.info.st_mode = target->mode;
                entry.info.st_size = S_ISREG(target->mode) ? target->size : 0;
                entry.executable = S_ISDIR(target->mode) || (target->mode & 0111) ? 1 : 0;
            }
            else
            {
                entry.info.st_mode = S_IFLNK | 0777;
            }
        }
        index.dirs[parentOf(pair.first)].push_back(entry);
    }
}

FXbool carriesOwnership(int format)
{
    switch (format & ARCHIVE_FORMAT_BASE_MASK)
    {
    case ARCHIVE_FORMAT_TAR:
    case ARCHIVE_FORMAT_CPIO:
    case ARCHIVE_FORMAT_AR:
    case ARCHIVE_FORMAT_XAR:
        return true;
    default:
        return false;
    }
}

std::string compressedMemberName(const std::string& path)
{
    const std::string name = baseName(path);
    const size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot == 0) return "";
    const char* suffix = name.c_str() + dot;
    if (strcasecmp(suffix, ".gz") && strcasecmp(suffix, ".bz2") && strcasecmp(suffix, ".xz") &&
        strcasecmp(suffix, ".zst") && strcasecmp(suffix, ".z")) return "";
    const std::string member = name.substr(0, dot);
    if (member.size() >= 4 && !strcasecmp(member.c_str() + member.size() - 4, ".tar")) return "";
    return member;
}

struct archive* openReader(const std::string& file, FXString& diagnostic, const std::string& passphrase = "",
                           FXbool allowRaw = false)
{
    struct stat info;
    if (stat(file.c_str(), &info) != 0)
    {
        diagnostic = strerror(errno);
        return NULL;
    }
    if (!ArchiveDirectory::splitArchiveTarget(file.c_str()).empty())
    {
        diagnostic = _("Multi-part archives must be opened with an external archiver.");
        return NULL;
    }
    struct archive* reader = archive_read_new();
    if (!reader)
    {
        diagnostic = strerror(ENOMEM);
        return NULL;
    }
    archive_read_support_filter_all(reader);
    // Mtree accepts plain text; raw is only allowed for recognized compressed streams.
    archive_read_support_format_7zip(reader);
    archive_read_support_format_ar(reader);
    archive_read_support_format_cab(reader);
    archive_read_support_format_cpio(reader);
    archive_read_support_format_empty(reader);
    archive_read_support_format_iso9660(reader);
    archive_read_support_format_lha(reader);
    archive_read_support_format_rar(reader);
    archive_read_support_format_rar5(reader);
    archive_read_support_format_tar(reader);
    archive_read_support_format_warc(reader);
    archive_read_support_format_xar(reader);
    archive_read_support_format_zip(reader);
    if (allowRaw) archive_read_support_format_raw(reader);
    if (!passphrase.empty() && archive_read_add_passphrase(reader, passphrase.c_str()) != ARCHIVE_OK)
    {
        const char* message = archive_error_string(reader);
        diagnostic = message ? message : _("The archive password could not be used.");
        archive_read_free(reader);
        return NULL;
    }
    if (archive_read_open_filename(reader, file.c_str(), 65536) != ARCHIVE_OK)
    {
        const char* message = archive_error_string(reader);
        diagnostic = message ? message : _("The archive can't be read.");
        archive_read_free(reader);
        return NULL;
    }
    return reader;
}

FXbool requestZipPassphrase(FXWindow* owner, const std::string& archive, std::string& passphrase,
                            FXbool incorrect = false)
{
    for (;;)
    {
        DialogBox dialog(owner, _("Archive password"), DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE);
        FXVerticalFrame* contents = new FXVerticalFrame(&dialog, LAYOUT_FILL_X | LAYOUT_FILL_Y);
        if (incorrect)
            new FXLabel(contents, _("The password was incorrect. Try again."), NULL, JUSTIFY_LEFT);
        new FXLabel(contents, FXString(_("Enter the password for ")) + FXPath::name(archive.c_str()),
                    NULL, JUSTIFY_LEFT);
        FXTextField* field = new FXTextField(contents, 36, NULL, 0,
                                             TEXTFIELD_NORMAL | TEXTFIELD_PASSWD | LAYOUT_FILL_X);
        DialogButtonBox* buttons = new DialogButtonBox(&dialog, LAYOUT_SIDE_BOTTOM | LAYOUT_FILL_X);
        new FXButton(buttons, _("&Open"), NULL, &dialog, DialogBox::ID_ACCEPT, BUTTON_NORMAL | LAYOUT_RIGHT);
        new FXButton(buttons, _("&Cancel"), NULL, &dialog, DialogBox::ID_CANCEL, BUTTON_NORMAL | LAYOUT_RIGHT);
        field->setFocus();
        if (!dialog.execute(PLACEMENT_OWNER)) return false;
        FXString entered = field->getText();
        field->setText("");
        if (!entered.empty())
        {
            passphrase.assign(entered.text(), entered.length());
            return true;
        }
        MessageBox::error(owner, BOX_OK, _("Archive password"), "%s", _("Enter a password to continue."));
    }
}

void buildIndex(Job& job)
{
    struct stat archiveInfo;
    time_t folderTime = stat(job.source.c_str(), &archiveInfo) == 0 ? archiveInfo.st_mtime : 0;
    const std::string streamName = compressedMemberName(job.name);
    struct archive* reader = openReader(job.source, job.diagnostic, "", !streamName.empty());
    if (!reader) return;
    struct archive_entry* entry;
    la_int64_t ordinal = 0;
    size_t refused = 0, conflicts = 0;
    int result;
    while ((result = archive_read_next_header(reader, &entry)) == ARCHIVE_OK || result == ARCHIVE_WARN)
    {
        if (job.cancel) break;
        const la_int64_t current = ordinal++;
        const FXbool rawStream = archive_format(reader) == ARCHIVE_FORMAT_RAW;
        la_int64_t declaredSize = archive_entry_size_is_set(entry) ? archive_entry_size(entry) : 0;
        if (rawStream)
        {
            if (archive_filter_code(reader, 0) == ARCHIVE_FILTER_NONE)
            {
                job.diagnostic = _("The file is not a compressed stream.");
                break;
            }
            const void* buffer;
            size_t size;
            la_int64_t offset;
            while (!job.cancel && (result = archive_read_data_block(reader, &buffer, &size, &offset)) == ARCHIVE_OK)
                if (offset >= 0) declaredSize = std::max(declaredSize, offset + (la_int64_t)size);
            if (job.cancel || !job.diagnostic.empty()) break;
            if (result != ARCHIVE_EOF)
            {
                const char* message = archive_error_string(reader);
                job.diagnostic = message ? message : _("The compressed stream is damaged.");
                break;
            }
        }
        // A missing or negative size counts as unknown; writes still check free space as they go
        if (declaredSize < 0) declaredSize = 0;
        const char* raw = rawStream ? streamName.c_str() : archive_entry_pathname(entry);
        if (!raw) raw = archive_entry_pathname_utf8(entry);
        std::string path;
        if (!sanitize(raw, path))
        {
            if (raw && strcmp(raw, ".") != 0 && strcmp(raw, "./") != 0) ++refused;
            continue;
        }
        Member member;
        member.ordinal = current;
        mode_t type = archive_entry_filetype(entry);
        member.mode = rawStream ? AE_IFREG | 0644 : (type ? type : AE_IFREG) | (archive_entry_perm(entry) & 07777);
        member.size = declaredSize;
        member.mtime = archive_entry_mtime_is_set(entry) ? archive_entry_mtime(entry) : folderTime;
        if (carriesOwnership(archive_format(reader)))
        {
            member.uid = (uid_t)archive_entry_uid(entry);
            member.gid = (gid_t)archive_entry_gid(entry);
        }
        else
        {
            member.uid = getuid();
            member.gid = getgid();
        }
        member.encrypted = archive_entry_is_encrypted(entry) != 0;
        const char* hardlink = archive_entry_hardlink(entry);
        if (hardlink)
        {
            std::string target;
            if (!sanitize(hardlink, target) || target == path)
            {
                ++refused;
                continue;
            }
            member.hardlink = target;
            member.mode = AE_IFREG | (member.mode & 07777);
        }
        else if (S_ISLNK(member.mode))
        {
            const char* link = archive_entry_symlink(entry);
            member.symlink = link ? link : "";
        }
        if (S_ISDIR(member.mode)) member.size = 0;
        addMember(job.index, path, member, folderTime, conflicts);
    }
    job.index.format = archive_format(reader) & ARCHIVE_FORMAT_BASE_MASK;
    if (result == ARCHIVE_EOF && !job.cancel && job.index.format == ARCHIVE_FORMAT_EMPTY && !streamName.empty())
    {
        std::string path;
        if (archive_filter_code(reader, 0) == ARCHIVE_FILTER_NONE)
            job.diagnostic = _("The file is not a compressed stream.");
        else if (sanitize(streamName.c_str(), path))
        {
            Member member;
            member.ordinal = 0;
            member.mode = AE_IFREG | 0644;
            member.mtime = folderTime;
            member.uid = getuid();
            member.gid = getgid();
            addMember(job.index, path, member, folderTime, conflicts);
        }
    }
    if (job.index.format != ARCHIVE_FORMAT_ZIP)
        for (const auto& member : job.index.members)
            if (member.second.encrypted)
            {
                job.unsupportedEncryption = true;
                break;
            }
    if (result == ARCHIVE_RETRY)
    {
        // A transient header failure is not an end-of-archive or a salvageable damaged archive.
        job.index.members.clear();
        const char* message = archive_error_string(reader);
        job.diagnostic = message && *message ? message : _("Can't read the next archive entry. Refresh and try again.");
    }
    else if (result == ARCHIVE_FATAL || result == ARCHIVE_FAILED)
    {
        const char* message = archive_error_string(reader);
        job.diagnostic = message ? message : _("The archive is damaged.");
        if (archive_read_has_encrypted_entries(reader) > 0 && job.index.format != ARCHIVE_FORMAT_ZIP)
        {
            job.unsupportedEncryption = true;
            job.diagnostic = _("This archive's encryption isn't supported by Swordfish. Open it with an external archive manager.");
        }
    }
    archive_read_free(reader);
    if (refused)
        appLog(APP_LOG_ERRORS, "archive-unsafe-entries",
               FXString(job.source.c_str()) + ": " + FXStringVal((FXlong)refused) + " entries refused");
    if (conflicts)
        appLog(APP_LOG_FILE_OPERATIONS, "archive-duplicate-entries",
               FXString(job.source.c_str()) + ": " + FXStringVal((FXlong)conflicts) + " duplicate paths, last kept");
    buildRows(job.index);
    job.index.diagnostic = job.diagnostic;
}

// Copies the data of one member to an open file; returns an error message or ""
FXString copyData(struct archive* reader, const std::vector<int>& files, std::atomic<FXulong>* counter,
                  const std::atomic<bool>* cancel, FXbool* safetyFailed = NULL)
{
    const void* buffer;
    size_t size;
    la_int64_t offset;
    la_int64_t end = 0;
    int result;
    while ((result = archive_read_data_block(reader, &buffer, &size, &offset)) == ARCHIVE_OK ||
           result == ARCHIVE_WARN)
    {
        if (cancel && *cancel) return _("Cancelled");
        if (offset < 0) return _("The archive is damaged.");
        const la_int64_t nextEnd = std::max(end, offset + (la_int64_t)size);
        const FXulong added = (FXulong)(nextEnd - end) * files.size();
        if (!files.empty())
        {
            FXString error = spaceError(files.front(), std::max(added, (FXulong)size * files.size()));
            if (!error.empty())
            {
                if (safetyFailed) *safetyFailed = true;
                return error;
            }
        }
        for (int file : files)
        {
            size_t written = 0;
            while (written < size)
            {
                ssize_t count = pwrite(file, static_cast<const char*>(buffer) + written, size - written,
                                       offset + written);
                if (count < 0 && errno == EINTR) continue;
                if (count <= 0) return strerror(count < 0 ? errno : EIO);
                written += count;
            }
        }
        end = nextEnd;
        if (counter) *counter += size;
    }
    if (result != ARCHIVE_EOF)
    {
        const char* message = archive_error_string(reader);
        return message ? message : _("The archive is damaged.");
    }
    for (int file : files)
    {
        // Sparse members end with a hole that has no data block
        struct stat info;
        if (fstat(file, &info) == 0 && info.st_size < end && ftruncate(file, end) != 0) return strerror(errno);
    }
    return FXString::null;
}

void runJob(std::shared_ptr<Job> job)
{
    if (job->parentOrdinal >= 0)
    {
        FXString diagnostic;
        struct archive* reader = openReader(job->parentSource, diagnostic);
        FXbool copied = false;
        if (reader)
        {
            struct archive_entry* entry;
            la_int64_t ordinal = 0;
            int result;
            while (!job->cancel && ((result = archive_read_next_header(reader, &entry)) == ARCHIVE_OK ||
                                    result == ARCHIVE_WARN))
            {
                if (ordinal++ != job->parentOrdinal) continue;
                if (archive_entry_is_data_encrypted(entry))
                {
                    diagnostic = _("The archive is encrypted.");
                    break;
                }
                int file = open(job->source.c_str(), O_WRONLY | O_TRUNC | O_NOFOLLOW | O_CLOEXEC);
                if (file < 0)
                {
                    diagnostic = strerror(errno);
                    break;
                }
                diagnostic = copyData(reader, std::vector<int>(1, file), NULL, &job->cancel);
                if (::close(file) != 0 && diagnostic.empty()) diagnostic = strerror(errno);
                copied = diagnostic.empty();
                break;
            }
            if (!copied && diagnostic.empty())
            {
                const char* message = archive_error_string(reader);
                diagnostic = message ? message : _("The archive is damaged.");
            }
            archive_read_free(reader);
        }
        if (!copied)
        {
            job->diagnostic = diagnostic;
            job->done = true;
            return;
        }
    }
    buildIndex(*job);
    job->done = true;
}

FXbool removeTreeAt(int parent, const char* name)
{
    if (unlinkat(parent, name, 0) == 0 || errno == ENOENT) return true;
    if (errno != EISDIR && errno != EPERM) return false;
    int folder = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (folder < 0) return false;
    // Search permission may have been restored from the archive
    fchmod(folder, 0700);
    DIR* stream = fdopendir(folder);
    if (!stream)
    {
        ::close(folder);
        return false;
    }
    FXbool ok = true;
    while (struct dirent* item = readdir(stream))
    {
        if (!strcmp(item->d_name, ".") || !strcmp(item->d_name, "..")) continue;
        ok &= removeTreeAt(dirfd(stream), item->d_name);
    }
    closedir(stream);
    return ok && unlinkat(parent, name, AT_REMOVEDIR) == 0;
}

FXbool removeTree(const std::string& path)
{
    std::string parent = parentOf(path);
    int folder = open(parent.empty() ? "/" : parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (folder < 0) return false;
    FXbool ok = removeTreeAt(folder, baseName(path).c_str());
    ::close(folder);
    return ok;
}

void removeOwnCache()
{
    // Only the process that created the cache may remove it (M-201): a forked child that
    // runs the application exit handlers, for example the internal terminal started by
    // xf_runst, must not delete the live cache of its parent.
    if (!cacheRoot.empty() && cacheOwner == getpid()) removeTree(cacheRoot);
}


// Private per-process cache for nested archives and opened files
const std::string& cacheDirectory()
{
    if (!cacheRoot.empty()) return cacheRoot;
    std::string base = std::string(g_get_user_cache_dir()) + "/swordfish";
    g_mkdir_with_parents(base.c_str(), 0700);
    base += "/archives";
    mkdir(base.c_str(), 0700);
    struct stat info;
    if (lstat(base.c_str(), &info) != 0 || !S_ISDIR(info.st_mode) || info.st_uid != getuid())
    {
        appLog(APP_LOG_ERRORS, "archive-cache-unsafe", base.c_str());
        return cacheRoot;
    }
    chmod(base.c_str(), 0700);
    // Remove what earlier sessions left behind
    if (DIR* stream = opendir(base.c_str()))
    {
        while (struct dirent* item = readdir(stream))
        {
            char* end;
            long pid = strtol(item->d_name, &end, 10);
            if (pid <= 0 || *end) continue;
            if (pid == getpid() || (kill((pid_t)pid, 0) != 0 && errno == ESRCH))
                removeTree(base + "/" + item->d_name);
        }
        closedir(stream);
    }
    std::string own = base + "/" + std::to_string(getpid());
    if (mkdir(own.c_str(), 0700) != 0)
    {
        appLog(APP_LOG_ERRORS, "archive-cache-failed", FXString(own.c_str()) + ": " + strerror(errno));
        return cacheRoot;
    }
    cacheRoot = own;
    cacheOwner = getpid();
    atexit(removeOwnCache);
    return cacheRoot;
}

class ArchiveQueue : public FXObject
{
    FXDECLARE(ArchiveQueue)
public:
    FXApp* app = NULL;
    FXbool armed = false;
    enum { ID_POLL = 1 };
    void arm()
    {
        if (app && !armed)
        {
            armed = true;
            app->addTimeout(this, ID_POLL, POLL_DELAY);
        }
    }
    long onPoll(FXObject*, FXSelector, void*);
};

FXDEFMAP(ArchiveQueue) ArchiveQueueMap[] =
{
    FXMAPFUNC(SEL_TIMEOUT, ArchiveQueue::ID_POLL, ArchiveQueue::onPoll),
};
FXIMPLEMENT(ArchiveQueue, FXObject, ArchiveQueueMap, ARRAYNUMBER(ArchiveQueueMap))

ArchiveQueue queue;

void forget(Archive& archive)
{
    if (archive.job) archive.job->cancel = true;
    if (archive.owned && !archive.source.empty()) unlink(archive.source.c_str());
}

// Drops an archive and every archive nested in it
void drop(std::string root)
{
    for (auto it = archives.begin(); it != archives.end();)
    {
        if (within(it->first, root))
        {
            forget(it->second);
            it = archives.erase(it);
        }
        else ++it;
    }
}

// Archives that failed before a job could start; the next poll tells their watchers
std::vector<std::string> failedEarly;

FXbool failJob(Archive& archive, const std::string& diagnostic)
{
    archive.state = Archive::FAILED;
    archive.diagnostic = diagnostic.c_str();
    appLog(APP_LOG_ERRORS, "archive-index-failed", FXString(archive.root.c_str()) + ": " + diagnostic.c_str());
    failedEarly.push_back(archive.root);
    queue.arm();
    return false;
}

template<typename T>
FXString startWorker(void (*run)(std::shared_ptr<T>), const std::shared_ptr<T>& job)
{
    std::thread worker;
    try
    {
        worker = std::thread(run, job);
    }
    catch (const std::system_error& error)
    {
        return FXString(_("Can't start archive worker: ")) + error.what();
    }
    worker.detach();
    return FXString::null;
}

FXbool startJob(Archive& archive)
{
    std::shared_ptr<Job> job = std::make_shared<Job>();
    if (!archive.parent.empty())
    {
        auto parent = archives.find(archive.parent);
        if (parent == archives.end() || parent->second.state != Archive::READY) return false;
        auto member = parent->second.index.members.find(archive.member);
        const Member* data = member == parent->second.index.members.end() ? NULL :
                             hardlinkTarget(parent->second.index, member->second);
        const std::string& cache = cacheDirectory();
        if (!data || cache.empty())
            return failJob(archive, cache.empty() ? _("No private cache folder is available.") :
                                                    _("The archive member can't be found."));
        FXString error = spaceError(cache, data->size > 0 ? (FXulong)data->size : 0);
        if (!error.empty()) return failJob(archive, error.text());
        if (archive.source.empty())
        {
            std::string name = cache + "/nested-XXXXXX";
            std::vector<char> buffer(name.begin(), name.end());
            buffer.push_back(0);
            int file = mkstemp(buffer.data());
            if (file < 0) return failJob(archive, strerror(errno));
            ::close(file);
            archive.source = buffer.data();
            archive.owned = true;
        }
        job->parentSource = parent->second.source;
        job->parentOrdinal = data->ordinal;
    }
    else if (stat(archive.source.c_str(), &archive.stamp) != 0)
    {
        return failJob(archive, strerror(errno));
    }
    job->source = archive.source;
    job->name = archive.root;
    FXString error = startWorker(runJob, job);
    if (!error.empty())
    {
        if (archive.owned)
        {
            if (unlink(archive.source.c_str()) != 0 && errno != ENOENT)
                error += FXString("\n") + archive.source.c_str() + ": " + strerror(errno);
            else
            {
                archive.owned = false;
                archive.source.clear();
            }
        }
        return failJob(archive, error.text());
    }
    archive.job = job;
    archive.state = Archive::LOADING;
    archive.diagnostic.clear();
    appLog(APP_LOG_FILE_OPERATIONS, "archive-index-started", archive.root.c_str());
    queue.arm();
    return true;
}

// Finds the real archive file that a path starts with
FXbool findTop(const std::string& path, std::string& root)
{
    if (path.empty() || path[0] != '/') return false;
    size_t start = 1;
    while (start < path.size())
    {
        size_t slash = path.find('/', start);
        std::string prefix = path.substr(0, slash);
        std::string name = prefix.substr(start);
        if (forcedArchives.count(prefix))
        {
            root = prefix;
            return true;
        }
        if (ArchiveDirectory::isArchiveName(name.c_str()))
        {
            auto known = archives.find(prefix);
            if (known != archives.end() && known->second.parent.empty())
            {
                root = prefix;
                return true;
            }
            struct stat info;
            if (stat(prefix.c_str(), &info) != 0) return false;
            if (S_ISREG(info.st_mode))
            {
                root = prefix;
                return true;
            }
            if (!S_ISDIR(info.st_mode)) return false;
        }
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return false;
}

// Deepest archive that holds path, and path relative to it. Nested archives are created as they are reached.
Archive* resolve(const std::string& path, std::string& rel, FXbool startIfIdle)
{
    std::string root;
    if (!findTop(path, root)) return NULL;
    Archive* archive = &archives[root];
    if (archive->root.empty())
    {
        archive->root = root;
        archive->source = root;
    }
    rel = path.size() > root.size() ? path.substr(root.size() + 1) : std::string();
    for (;;)
    {
        archive->used = FXThread::time();
        if (archive->state != Archive::READY)
        {
            if (startIfIdle && archive->state == Archive::IDLE) startJob(*archive);
            return archive;
        }
        if (rel.empty() || archive->index.dirs.count(rel)) return archive;
        // Walk the components, following links that stay inside the archive
        std::string canonical, nested, rest;
        FXbool walked = true;
        size_t start = 0;
        while (start <= rel.size())
        {
            size_t slash = rel.find('/', start);
            if (slash == std::string::npos) slash = rel.size();
            std::string candidate = rel.substr(start, slash - start);
            if (!canonical.empty()) candidate = canonical + "/" + candidate;
            start = slash + 1;
            const Member* member = NULL;
            std::string target;
            if (!resolveLink(archive->index, candidate, member, &target)) return archive;
            if (S_ISDIR(member->mode))
            {
                canonical = target;
                continue;
            }
            if (S_ISREG(member->mode) && ArchiveDirectory::isArchiveName(baseName(target).c_str()))
            {
                nested = target;
                rest = start <= rel.size() ? rel.substr(start) : std::string();
            }
            walked = false;
            break;
        }
        if (nested.empty())
        {
            if (walked && archive->index.dirs.count(canonical)) rel = canonical;
            return archive;
        }
        std::string key = archive->root + "/" + nested;
        Archive* child = &archives[key];
        if (child->root.empty())
        {
            child->root = key;
            child->parent = archive->root;
            child->member = nested;
        }
        rel = rest;
        archive = child;
    }
}

FXbool watched(const Archive& archive)
{
    for (const Watch& watch : watches)
        if (within(watch.path, archive.root)) return true;
    return false;
}

// Keeps a few recently closed archives so moving between their folders does not read them again
void evict()
{
    std::vector<std::pair<FXlong, std::string>> idle;
    for (const auto& pair : archives)
        if (pair.second.parent.empty() && pair.second.state != Archive::LOADING && !watched(pair.second))
            idle.push_back(std::make_pair(pair.second.used, pair.first));
    if (idle.size() <= KEEP_UNWATCHED) return;
    std::sort(idle.begin(), idle.end());
    for (size_t i = 0; i + KEEP_UNWATCHED < idle.size(); ++i) drop(idle[i].second);
}

long ArchiveQueue::onPoll(FXObject*, FXSelector, void*)
{
    armed = false;
    FXbool pending = false;
    std::vector<std::string> finished;
    finished.swap(failedEarly);
    for (auto& pair : archives)
    {
        Archive& archive = pair.second;
        if (archive.state != Archive::LOADING || !archive.job) continue;
        if (!archive.job->done)
        {
            pending = true;
            continue;
        }
        std::shared_ptr<Job> job = archive.job;
        archive.job.reset();
        const Archive& top = outermost(archive);
        FXString failure;
        if (job->index.members.empty()) failure = job->diagnostic;
        if (failure.empty() && !currentStamp(top))
            failure = _("The archive changed since it was opened. Refresh the folder and try again.");
        if (failure.empty() && archive.owned && stat(archive.source.c_str(), &archive.stamp) != 0)
            failure = strerror(errno);
        if (!failure.empty())
        {
            archive.state = Archive::FAILED;
            archive.diagnostic = failure;
            archive.unsupportedEncryption = job->unsupportedEncryption;
            appLog(APP_LOG_ERRORS, "archive-index-failed", FXString(archive.root.c_str()) + ": " + failure);
        }
        else
        {
            archive.state = Archive::READY;
            archive.unsupportedEncryption = job->unsupportedEncryption;
            archive.index = std::move(job->index);
            KnownSize known;
            known.stamp = top.stamp;
            known.size = 0;
            for (const auto& member : archive.index.members)
                if (S_ISREG(member.second.mode) && member.second.hardlink.empty() && member.second.size > 0)
                    known.size += member.second.size;
            knownSizes[archive.root] = known;
            appLog(APP_LOG_FILE_OPERATIONS, "archive-index-completed",
                   FXString(archive.root.c_str()) + " entries=" + FXStringVal((FXlong)archive.index.members.size()));
        }
        finished.push_back(archive.root);
    }
    std::vector<Watch> notify;
    for (const Watch& watch : watches)
        for (const std::string& root : finished)
            if (within(watch.path, root))
            {
                notify.push_back(watch);
                break;
            }
    std::set<std::pair<FXObject*, FXSelector>> delivered;
    for (const Watch& watch : notify)
    {
        if (!delivered.insert(std::make_pair(watch.object, watch.selector)).second) continue;
        FXbool subscribed = false;
        for (const Watch& current : watches)
            if (current.object == watch.object && current.selector == watch.selector) subscribed = true;
        if (subscribed) watch.object->handle(this, FXSEL(SEL_COMMAND, watch.selector), NULL);
    }
    if (pending) arm();
    return 1;
}

// Locates a member for copying: the archive holding its folder and its path inside that archive
Archive* locateMember(const std::string& path, std::string& member, FXbool start)
{
    std::string rel;
    Archive* archive = resolve(parentOf(path), rel, start);
    if (!archive) return NULL;
    member = rel.empty() ? baseName(path) : rel + "/" + baseName(path);
    return archive;
}


// One extraction: plan made in the window thread, data written by a worker thread
struct Extraction
{
    std::string source;
    FXbool rawStream = false;
    FXbool emptyStream = false;
    std::string passphrase;
    std::string staging;
    FXString cleanupError;
    std::string destination;
    std::vector<std::pair<std::string, std::string>> tops;   // staged name, final name
    std::vector<std::pair<std::string, Member>> dirs;
    std::vector<std::pair<std::string, std::string>> links;
    std::map<la_int64_t, std::vector<std::string>> files;
    std::map<la_int64_t, Member> data;
    FXulong total = 0;
    size_t special = 0;
    mode_t mask = 022;
    std::atomic<FXulong> done{0};
    std::atomic<bool> cancel{false};
    std::atomic<bool> badPassphrase{false};
    std::atomic<bool> finished{false};
    std::mutex lock;
    std::string current;
    std::vector<std::string> errors;
    std::vector<std::string> placed;
    // Staged items whose final names were taken; resolved by the regular move engine afterwards
    std::vector<std::pair<std::string, std::string>> conflicts;
    std::map<std::string, std::string> origins;   // staged name -> archive path shown to the user

    void fail(const std::string& path, const FXString& message)
    {
        std::lock_guard<std::mutex> guard(lock);
        if (errors.size() < 200) errors.push_back(path + ": " + message.text());
    }

    void cleanup()
    {
        if (!removeTree(staging))
            cleanupError.format(_("Can't remove the temporary extraction folder: %s\n"), staging.c_str());
    }
};

// Like bsdtar and unzip for normal users: no set-id bits, and the umask applies
mode_t safeMode(mode_t mode, mode_t mask)
{
    return mode & 0777 & ~mask;
}

void runExtraction(std::shared_ptr<Extraction> job)
{
    Extraction& x = *job;
    int staging = open(x.staging.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (staging < 0)
    {
        x.fail(x.staging, strerror(errno));
        x.finished = true;
        return;
    }
    std::set<std::string> failedDirs;
    FXbool safetyFailed = false;
    FXString space = spaceError(staging, 0);
    if (!space.empty())
    {
        x.fail(x.destination, space);
        safetyFailed = true;
    }
    for (const auto& dir : x.dirs)
    {
        if (safetyFailed || x.cancel) break;
        space = spaceError(staging, 0);
        if (!space.empty())
        {
            x.fail(x.destination, space);
            safetyFailed = true;
            break;
        }
        if (mkdirat(staging, dir.first.c_str(), 0700) != 0)
        {
            x.fail(dir.first, strerror(errno));
            failedDirs.insert(dir.first);
        }
    }
    if (!x.files.empty() && !x.cancel && !safetyFailed)
    {
        FXString diagnostic;
        struct archive* reader = openReader(x.source, diagnostic, x.passphrase, x.rawStream);
        if (!reader) x.fail(x.source, diagnostic);
        else
        {
            const la_int64_t last = x.files.rbegin()->first;
            struct archive_entry* entry;
            la_int64_t ordinal = 0;
            int result = ARCHIVE_OK;
            while (!x.cancel && !safetyFailed && ordinal <= last)
            {
                result = archive_read_next_header(reader, &entry);
                const FXbool emptyStream = x.emptyStream && result == ARCHIVE_EOF &&
                    archive_format(reader) == ARCHIVE_FORMAT_EMPTY &&
                    archive_filter_code(reader, 0) != ARCHIVE_FILTER_NONE;
                if (result != ARCHIVE_OK && result != ARCHIVE_WARN && !emptyStream) break;
                auto wanted = x.files.find(ordinal++);
                if (wanted == x.files.end()) continue;
                const Member& member = x.data[wanted->first];
                {
                    std::lock_guard<std::mutex> guard(x.lock);
                    x.current = wanted->second.front();
                }
                if (archive_entry_is_data_encrypted(entry) && x.passphrase.empty())
                {
                    for (const std::string& out : wanted->second) x.fail(out, _("The file is encrypted."));
                    x.done += member.size;
                    continue;
                }
                std::vector<int> outputs;
                std::vector<std::string> names;
                for (const std::string& out : wanted->second)
                {
                    int file = openat(staging, out.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
                    if (file < 0) x.fail(out, strerror(errno));
                    else
                    {
                        outputs.push_back(file);
                        names.push_back(out);
                    }
                }
                const FXulong before = x.done;
                FXString error = outputs.empty() || emptyStream ? FXString::null :
                    copyData(reader, outputs, &x.done, &x.cancel, &safetyFailed);
                x.done = before + member.size;
                FXString lowerError = error;
                lowerError.lower();
                if (lowerError.contains("passphrase") || lowerError.contains("password"))
                    x.badPassphrase = true;
                for (size_t i = 0; i < outputs.size(); ++i)
                {
                    if (error.empty())
                    {
                        struct timespec times[2];
                        times[0].tv_sec = times[1].tv_sec = member.mtime;
                        times[0].tv_nsec = times[1].tv_nsec = 0;
                        if (fchmod(outputs[i], safeMode(member.mode, x.mask)) != 0 || futimens(outputs[i], times) != 0)
                            x.fail(names[i], strerror(errno));
                    }
                    if (::close(outputs[i]) != 0 && error.empty()) error = strerror(errno);
                    if (!error.empty())
                    {
                        unlinkat(staging, names[i].c_str(), 0);
                        if (!x.cancel) x.fail(names[i], error);
                    }
                }
            }
            if (!x.cancel && result != ARCHIVE_OK && result != ARCHIVE_WARN && ordinal <= last)
            {
                const char* message = archive_error_string(reader);
                x.fail(x.source, message ? message : _("The archive ended before all items were read."));
            }
            archive_read_free(reader);
        }
    }
    if (!x.cancel && !x.badPassphrase && !safetyFailed)
    {
        for (const auto& link : x.links)
        {
            if (x.cancel) break;
            space = spaceError(staging, 0);
            if (!space.empty())
            {
                x.fail(x.destination, space);
                safetyFailed = true;
                break;
            }
            if (symlinkat(link.second.c_str(), staging, link.first.c_str()) != 0) x.fail(link.first, strerror(errno));
        }
    }
    if (!x.cancel && !x.badPassphrase && !safetyFailed)
    {
        space = spaceError(staging, 0);
        if (!space.empty())
        {
            x.fail(x.destination, space);
            safetyFailed = true;
        }
    }
    if (!x.cancel && !x.badPassphrase && !safetyFailed)
    {
        // Deepest folders first, so their times are not changed by later work
        for (auto it = x.dirs.rbegin(); it != x.dirs.rend(); ++it)
        {
            if (x.cancel) break;
            if (failedDirs.count(it->first)) continue;
            struct timespec times[2];
            times[0].tv_sec = times[1].tv_sec = it->second.mtime;
            times[0].tv_nsec = times[1].tv_nsec = 0;
            if (fchmodat(staging, it->first.c_str(), safeMode(it->second.mode, x.mask) | S_IRWXU, 0) != 0)
                x.fail(it->first, strerror(errno));
            if (utimensat(staging, it->first.c_str(), times, AT_SYMLINK_NOFOLLOW) != 0)
                x.fail(it->first, strerror(errno));
        }
        int destination = open(x.destination.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (destination < 0) x.fail(x.destination, strerror(errno));
        for (const auto& top : x.tops)
        {
            if (destination < 0 || x.cancel) break;
            struct stat info;
            if (fstatat(staging, top.first.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0) continue;
            int moved = (int)syscall(SYS_renameat2, staging, top.first.c_str(), destination, top.second.c_str(),
                                     RENAME_NOREPLACE);
            if (moved != 0 && (errno == EINVAL || errno == ENOSYS || errno == EOPNOTSUPP))
            {
                // linkat cannot replace another writer's file. Cleanup removes the staged link.
                struct stat existing;
                if (fstatat(destination, top.second.c_str(), &existing, AT_SYMLINK_NOFOLLOW) == 0) errno = EEXIST;
                else if (errno == ENOENT)
                {
                    if (x.cancel) break;
                    if (S_ISDIR(info.st_mode))
                    {
                        x.fail(top.first, _("This file system cannot safely publish a new folder. "
                                            "Choose another destination."));
                        continue;
                    }
                    moved = linkat(staging, top.first.c_str(), destination, top.second.c_str(), 0);
                }
            }
            if (moved == 0) x.placed.push_back(top.second);
            else if (errno == EEXIST) x.conflicts.push_back(top);
            else x.fail(top.first, strerror(errno));
        }
        if (destination >= 0) ::close(destination);
    }
    ::close(staging);
    if (x.cancel) x.conflicts.clear();
    if (x.conflicts.empty()) x.cleanup();
    x.finished = true;
}


// Progress window for one extraction; waits for the archive index first when needed
class ArchiveProgress : public DialogBox
{
    FXDECLARE(ArchiveProgress)
public:
    enum Result { SUCCEEDED, FAILED, CANCELLED };
    enum
    {
        ID_CANCEL_BUTTON = DialogBox::ID_LAST,
        ID_POLL,
        ID_SHOW,
        ID_LAST
    };

    std::vector<FXString> sources;
    std::vector<FXString> extractionSources;
    FXString target;
    FXString destination;
    std::vector<FXString> names;
    std::shared_ptr<Extraction> job;
    Result result = FAILED;
    FXString message;
    std::string passwordKey;
    FXbool extractAllItems = false;

    ArchiveProgress(FXWindow* owner, const FXString& title, const std::vector<FXString>& from, const FXString& to,
                    FXbool allItems = false);
    virtual ~ArchiveProgress();
    Result run();
    long onCmdCancel(FXObject*, FXSelector, void*);
    long onPoll(FXObject*, FXSelector, void*);
    long onShow(FXObject*, FXSelector, void*);

private:
    TransferPathLabel* statusLabel = NULL;
    TransferPathLabel* fileLabel = NULL;
    FXProgressBar* progressbar = NULL;
    FXButton* cancelButton = NULL;
    ArchiveProgress() {}
    void stop(Result);
    FXbool begin();
};

FXDEFMAP(ArchiveProgress) ArchiveProgressMap[] =
{
    FXMAPFUNC(SEL_COMMAND, ArchiveProgress::ID_CANCEL_BUTTON, ArchiveProgress::onCmdCancel),
    FXMAPFUNC(SEL_COMMAND, DialogBox::ID_CANCEL, ArchiveProgress::onCmdCancel),
    FXMAPFUNC(SEL_TIMEOUT, ArchiveProgress::ID_POLL, ArchiveProgress::onPoll),
    FXMAPFUNC(SEL_TIMEOUT, ArchiveProgress::ID_SHOW, ArchiveProgress::onShow),
};

FXIMPLEMENT(ArchiveProgress, DialogBox, ArchiveProgressMap, ARRAYNUMBER(ArchiveProgressMap))

ArchiveProgress::ArchiveProgress(FXWindow* owner, const FXString& title, const std::vector<FXString>& from,
                                 const FXString& to, FXbool allItems) :
    DialogBox(owner, title, DECOR_TITLE | DECOR_BORDER | DECOR_STRETCHABLE | DECOR_CLOSE), sources(from), target(to),
    extractAllItems(allItems)
{
    setIcon(miniarchexticon);
    DialogButtonBox* buttons = new DialogButtonBox(this, LAYOUT_SIDE_BOTTOM | LAYOUT_FILL_X, 0, 0, 0, 0, 10, 10, 5, 5);
    cancelButton = new FXButton(buttons, _("&Cancel"), NULL, this, ID_CANCEL_BUTTON,
                                FRAME_GROOVE | LAYOUT_RIGHT, 0, 0, 0, 0, 20, 20);
    cancelButton->setFocus();
    cancelButton->addHotKey(KEY_Escape);
    FXVerticalFrame* contents = new FXVerticalFrame(this, LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    statusLabel = new TransferPathLabel(contents, _("Reading archive..."));
    std::string root;
    findTop(archivePath(sources.front()), root);
    (new TransferPathLabel(contents, ""))->setValue(_("Archive: ") + FXString(root.c_str()));
    (new TransferPathLabel(contents, ""))->setValue(_("Target: ") + target);
    progressbar = new FXProgressBar(contents, NULL, 0, LAYOUT_FILL_X | TEXTFIELD_NORMAL | PROGRESSBAR_PERCENTAGE,
                                    0, 0, 0, 0, 0, 0, 0, 0);
    progressbar->setBarColor(getApp()->reg().readColorEntry("SETTINGS", "pbarcolor", FXRGB(10, 36, 106)));
    progressbar->setTotal(1000);
    fileLabel = new TransferPathLabel(contents, " ");
}

ArchiveProgress::~ArchiveProgress()
{
    getApp()->removeTimeout(this, ID_POLL);
    getApp()->removeTimeout(this, ID_SHOW);
    // A worker that is still running owns its copy of the job; it removes its staging folder itself
    if (job && !job->finished) job->cancel = true;
}

ArchiveProgress::Result ArchiveProgress::run()
{
    create();
    FXint width = FXMIN(FXMAX(1, getRoot()->getWidth() - 20), 560);
    resize(width, getDefaultHeight());
    getApp()->addTimeout(this, ID_POLL, 1);
    // Quick work finishes without a window flashing up
    getApp()->addTimeout(this, ID_SHOW, 400);
    getApp()->runModalFor(this);
    return result;
}

void ArchiveProgress::stop(Result value)
{
    result = value;
    getApp()->removeTimeout(this, ID_POLL);
    getApp()->removeTimeout(this, ID_SHOW);
    getApp()->stopModal(this, value == SUCCEEDED);
    hide();
}

long ArchiveProgress::onShow(FXObject*, FXSelector, void*)
{
    if (!shown()) show(PLACEMENT_OWNER);
    return 1;
}

// Plans the extraction once the archive index is ready; returns false when the run is over
FXbool ArchiveProgress::begin()
{
    extractionSources = sources;
    if (extractAllItems)
    {
        std::string rel;
        Archive* archive = resolve(archivePath(sources.front()), rel, false);
        if (!archive || archive->state != Archive::READY || !rel.empty())
        {
            message = _("The selected file is not a readable archive.");
            stop(FAILED);
            return false;
        }
        extractionSources.clear();
        for (const auto& member : archive->index.members)
            if (member.first.find('/') == std::string::npos)
                extractionSources.push_back((archive->root + "/" + member.first).c_str());
        if (extractionSources.empty())
        {
            message = _("The archive is empty.");
            stop(FAILED);
            return false;
        }
        if (!xf_isdirectory(target))
        {
            message = FXString(_("Folder ")) + target + _(" doesn't exist");
            stop(FAILED);
            return false;
        }
    }

    // Destination folder and the final names
    destination = target;
    names.clear();
    if (xf_isdirectory(target))
    {
        for (const FXString& source : extractionSources) names.push_back(FXPath::name(source));
    }
    else if (!extractAllItems && extractionSources.size() == 1 && xf_isdirectory(FXPath::directory(target)))
    {
        destination = FXPath::directory(target);
        names.push_back(FXPath::name(target));
    }
    else
    {
        message.format(_("Folder %s doesn't exist"), target.text());
        stop(FAILED);
        return false;
    }
    if (ArchiveDirectory::handles(destination) || access(destination.text(), W_OK | X_OK) != 0)
    {
        message.format(_("Can't write to %s: Permission denied"), destination.text());
        stop(FAILED);
        return false;
    }
    for (const FXString& name : names)
        if (name.empty() || name == "." || name == ".." || name.contains('/'))
        {
            message = FXString(_("Invalid name: ")) + name;
            stop(FAILED);
            return false;
        }

    std::string member;
    Archive* archive = locateMember(archivePath(extractionSources.front()), member, false);
    if (!archive || archive->state != Archive::READY)
    {
        message = _("The archive was closed. Open the folder again and retry.");
        stop(FAILED);
        return false;
    }
    std::vector<std::string> members;
    for (const FXString& source : extractionSources)
    {
        std::string name;
        if (locateMember(archivePath(source), name, false) != archive)
        {
            message = _("Items from different archives can't be copied together.");
            stop(FAILED);
            return false;
        }
        if (!archive->index.members.count(name))
        {
            message = FXString(_("Item not found in the archive: ")) + source;
            stop(FAILED);
            return false;
        }
        members.push_back(name);
    }
    const Archive& outer = outermost(*archive);
    if (!currentStamp(outer) || (archive->owned && !currentStamp(*archive)))
    {
        drop(outer.root);
        message = _("The archive changed since it was opened. Refresh the folder and try again.");
        stop(FAILED);
        return false;
    }

    job = std::make_shared<Extraction>();
    Extraction& x = *job;
    x.source = archive->source;
    x.destination = destination.text();
    x.mask = umask(0);
    umask(x.mask);
    const Index& index = archive->index;
    x.rawStream = index.format == ARCHIVE_FORMAT_RAW;
    x.emptyStream = index.format == ARCHIVE_FORMAT_EMPTY;
    auto classify = [&](const std::string& out, const Member& item)
    {
        if (S_ISDIR(item.mode)) x.dirs.push_back(std::make_pair(out, item));
        else if (S_ISLNK(item.mode)) x.links.push_back(std::make_pair(out, item.symlink));
        else if (S_ISREG(item.mode))
        {
            const Member* data = item.hardlink.empty() ? &item : hardlinkTarget(index, item);
            if (!data || !S_ISREG(data->mode))
            {
                x.fail(out, _("The linked file is missing from the archive."));
                return;
            }
            Member copy = *data;
            copy.mode = item.hardlink.empty() ? item.mode : data->mode;
            copy.mtime = item.mtime;
            x.files[data->ordinal].push_back(out);
            if (!x.data.count(data->ordinal))
            {
                x.data[data->ordinal] = copy;
                x.total += data->size;
            }
        }
        else ++x.special;
    };
    for (size_t i = 0; i < members.size(); ++i)
    {
        const std::string& name = members[i];
        const std::string top = std::string("item") + std::to_string(i);
        x.tops.push_back(std::make_pair(top, std::string(names[i].text())));
        x.origins[top] = extractionSources[i].text();
        const Member& item = index.members.at(name);
        classify(top, item);
        if (S_ISDIR(item.mode))
            for (auto it = index.members.lower_bound(name + "/"); it != index.members.end() && within(it->first, name); ++it)
                classify(top + it->first.substr(name.size()), it->second);
    }
    FXulong required = 0;
    for (const auto& data : x.data)
    {
        const FXulong bytes = data.second.size > 0 ? (FXulong)data.second.size : 0;
        const size_t copies = x.files.at(data.first).size();
        required = bytes && copies > ~required / bytes ? ~0ULL : required + bytes * copies;
    }
    // Archives can understate their unpacked sizes; the writes recheck free space as they go
    const FXulong margin = required / 10;
    message = spaceError(x.destination, required > ~margin ? ~0ULL : required + margin);
    if (!message.empty())
    {
        FXString needed = xf_humansize(FXStringVal((FXlong)(required + margin)).text());
        message = FXString(_("Not enough free space in ")) + x.destination.c_str() + _(" for about ") + needed +
                  _(" (unpacked size plus a 10% margin) while keeping 512 MiB free.");
        stop(FAILED);
        return false;
    }
    FXbool encrypted = false;
    for (const auto& data : x.data)
        if (data.second.encrypted) encrypted = true;
    if (encrypted && archive->index.format != ARCHIVE_FORMAT_ZIP)
    {
        message = _("This archive's encryption isn't supported by Swordfish. Open it with an external archive manager.");
        stop(FAILED);
        return false;
    }
    if (encrypted)
    {
        passwordKey = archive->root;
        auto saved = zipPassphrases.find(passwordKey);
        if (saved == zipPassphrases.end())
        {
            std::string passphrase;
            getApp()->removeTimeout(this, ID_SHOW);
            hide();
            if (!requestZipPassphrase(getOwner() ? getOwner() : this, passwordKey, passphrase))
            {
                stop(CANCELLED);
                return false;
            }
            getApp()->addTimeout(this, ID_SHOW, 400);
            saved = zipPassphrases.insert(std::make_pair(passwordKey, passphrase)).first;
        }
        x.passphrase = saved->second;
    }
    std::sort(x.dirs.begin(), x.dirs.end(), [](const std::pair<std::string, Member>& a,
                                               const std::pair<std::string, Member>& b) { return a.first < b.first; });
    std::string pattern = x.destination + "/.swordfish-extract-XXXXXX";
    std::vector<char> buffer(pattern.begin(), pattern.end());
    buffer.push_back(0);
    if (!mkdtemp(buffer.data()))
    {
        message.format(_("Can't write to %s: %s"), destination.text(), strerror(errno));
        stop(FAILED);
        return false;
    }
    x.staging = buffer.data();
    statusLabel->setValue(_("Copying from archive..."));
    message = startWorker(runExtraction, job);
    if (!message.empty())
    {
        if (rmdir(x.staging.c_str()) != 0)
            message += FXString("\n") + x.staging.c_str() + ": " + strerror(errno);
        job.reset();
        stop(FAILED);
        return false;
    }
    return true;
}

long ArchiveProgress::onPoll(FXObject*, FXSelector, void*)
{
    if (!job)
    {
        std::string member;
        Archive* archive;
        if (extractAllItems)
        {
            std::string rel;
            archive = resolve(archivePath(sources.front()), rel, true);
        }
        else
        {
            archive = locateMember(archivePath(sources.front()), member, true);
        }
        if (!archive)
        {
            message = _("The archive can't be found.");
            stop(FAILED);
            return 1;
        }
        if (archive->state == Archive::FAILED)
        {
            message = archive->diagnostic;
            stop(FAILED);
            return 1;
        }
        if (archive->state == Archive::READY)
        {
            if (extractAllItems)
            {
                if (!begin()) return 1;
            }
            else
            {
                // A path that still resolves to a nested archive which is not ready keeps waiting
                std::string rel;
                Archive* folder = resolve(archivePath(FXPath::directory(sources.front())), rel, true);
                if (folder != archive || (!rel.empty() && !archive->index.dirs.count(rel)))
                {
                    if (folder && folder->state == Archive::FAILED)
                    {
                        message = folder->diagnostic;
                        stop(FAILED);
                        return 1;
                    }
                    if (folder && folder->state == Archive::READY)
                    {
                        message = FXString(_("Item not found in the archive: ")) + sources.front();
                        stop(FAILED);
                        return 1;
                    }
                }
                else if (!begin()) return 1;
            }
        }
        getApp()->addTimeout(this, ID_POLL, 100);
        return 1;
    }
    Extraction& x = *job;
    if (x.total > 0)
        progressbar->setProgress((FXuint)FXMIN((FXulong)1000, (FXulong)x.done * 1000 / x.total));
    {
        std::lock_guard<std::mutex> guard(x.lock);
        if (!x.current.empty())
        {
            std::string shown = x.current;
            for (const auto& top : x.tops)
                if (within(shown, top.first)) shown = top.second + shown.substr(top.first.size());
            fileLabel->setValue(shown.c_str());
        }
    }
    if (!x.finished)
    {
        getApp()->addTimeout(this, ID_POLL, 100);
        return 1;
    }
    message = x.cleanupError;
    if (x.cancel)
    {
        stop(CANCELLED);
        return 1;
    }
    if (x.badPassphrase && x.cleanupError.empty())
    {
        zipPassphrases.erase(passwordKey);
        hide();
        getApp()->removeTimeout(this, ID_SHOW);
        std::string passphrase;
        if (!requestZipPassphrase(getOwner() ? getOwner() : this, passwordKey, passphrase, true))
        {
            stop(CANCELLED);
            return 1;
        }
        zipPassphrases[passwordKey] = passphrase;
        getApp()->addTimeout(this, ID_SHOW, 400);
        job.reset();
        if (begin()) getApp()->addTimeout(this, ID_POLL, 100);
        return 1;
    }
    std::lock_guard<std::mutex> guard(x.lock);
    if (!x.errors.empty())
    {
        for (size_t i = 0; i < x.errors.size() && i < 12; ++i)
        {
            // Staged names (item0/...) are shown with their final names
            std::string line = x.errors[i];
            for (const auto& top : x.tops)
                if (line.compare(0, top.first.size(), top.first) == 0 && line.size() > top.first.size() &&
                    (line[top.first.size()] == '/' || line[top.first.size()] == ':'))
                {
                    line = top.second + line.substr(top.first.size());
                    break;
                }
            message += FXString(line.c_str()) + "\n";
        }
        if (x.errors.size() > 12) message += "...\n";
    }
    if (x.special)
    {
        FXString text;
        text.format(_("%lu special files (devices, pipes) were not copied.\n"), (unsigned long)x.special);
        message += text;
    }
    const FXbool ok = x.errors.empty() && x.cleanupError.empty();
    appLog(ok ? APP_LOG_FILE_OPERATIONS : APP_LOG_ERRORS, "archive-extract-finished",
           FXString(x.source.c_str()) + " -> " + destination + " placed=" + FXStringVal((FXlong)x.placed.size()) +
           " conflicts=" + FXStringVal((FXlong)x.conflicts.size()) + " errors=" + FXStringVal((FXlong)x.errors.size()));
    stop(ok && (!x.placed.empty() || !x.conflicts.empty()) ? SUCCEEDED : FAILED);
    return 1;
}

long ArchiveProgress::onCmdCancel(FXObject*, FXSelector, void*)
{
    if (!job)
    {
        stop(CANCELLED);
        return 1;
    }
    job->cancel = true;
    statusLabel->setValue(_("Cancelling..."));
    cancelButton->disable();
    return 1;
}

// Staged items whose names already exist go through the regular move engine, which offers
// Replace, Rename, Skip and Merge like any other copy.
ArchiveProgress::Result moveConflicts(FXWindow* owner, Extraction& x, FXbool& changed)
{
    File mover(owner, _("Copy from Archive"), MOVE, (FXuint)x.conflicts.size());
    mover.create();
    // A cancelled folder merge can already have moved some children.
    mover.setChangeCallback([](void* data, const FXString&) { *static_cast<FXbool*>(data) = true; }, &changed);
    FXbool failed = false;
    for (size_t i = 0; i < x.conflicts.size(); ++i)
    {
        // Each item waits in its own folder under its final name, so the move keeps that name
        const std::string holder = x.staging + "/conflict" + std::to_string(i);
        const std::string staged = holder + "/" + x.conflicts[i].second;
        if (mkdir(holder.c_str(), 0700) != 0 ||
            rename((x.staging + "/" + x.conflicts[i].first).c_str(), staged.c_str()) != 0)
        {
            MessageBox::error(owner, BOX_OK, _("Error"), _("Can't copy %s: %s"), x.conflicts[i].second.c_str(),
                              strerror(errno));
            failed = true;
            continue;
        }
        mover.setSourceDisplay(staged.c_str(), x.origins[x.conflicts[i].first].c_str());
        mover.showProgressDialog();
        FXString resolved;
        int result = mover.fmove(staged.c_str(), x.destination.c_str(), "", 0, 0, false, &resolved);
        mover.hideProgressDialog();
        if (mover.isCancelled()) return ArchiveProgress::CANCELLED;
        if (result != true)
        {
            if (result == false)
                MessageBox::error(owner, BOX_OK, _("Error"), _("Unable to copy %s"), x.conflicts[i].second.c_str());
            failed = true;
        }
        else if (!resolved.empty()) x.placed.push_back(FXPath::name(resolved).text());
    }
    return failed || mover.hasWarnings() || x.placed.empty() ? ArchiveProgress::FAILED : ArchiveProgress::SUCCEEDED;
}

FXbool askOpenWithExternalArchiveManager(FXWindow* owner, const FXString& archive, const FXString& detail,
                                       const FXString& title = _("Encrypted archive"))
{
    DialogBox dialog(owner, title, DECOR_TITLE | DECOR_BORDER | DECOR_CLOSE);
    FXVerticalFrame* contents = new FXVerticalFrame(&dialog, LAYOUT_FILL_X | LAYOUT_FILL_Y);
    new FXLabel(contents, detail, NULL, JUSTIFY_LEFT | LAYOUT_FILL_X);
    DialogButtonBox* buttons = new DialogButtonBox(&dialog, LAYOUT_SIDE_BOTTOM | LAYOUT_FILL_X);
    new FXButton(buttons, _("Open with Archiver"), NULL, &dialog, DialogBox::ID_ACCEPT, BUTTON_NORMAL | LAYOUT_RIGHT);
    new FXButton(buttons, _("Cancel"), NULL, &dialog, DialogBox::ID_CANCEL, BUTTON_NORMAL | LAYOUT_RIGHT);
    if (!dialog.execute(PLACEMENT_OWNER)) return false;

    if (!externalArchiveOpener || !externalArchiveOpener(owner, archive))
    {
        MessageBox::error(owner, BOX_OK, _("Error"), "%s",
                          _("The external archive manager can't be opened from this window."));
        return false;
    }
    return true;
}

FXbool runCopy(FXWindow* owner, ArchiveProgress& progress, FXString* savedPath = NULL)
{
    ArchiveProgress::Result result = progress.run();
    if (progress.job && progress.job->finished)
    {
        Extraction& x = *progress.job;
        FXbool changed = !x.placed.empty();
        if (!x.conflicts.empty())
        {
            if (result != ArchiveProgress::CANCELLED)
            {
                ArchiveProgress::Result outcome = moveConflicts(owner, x, changed);
                if (outcome != ArchiveProgress::SUCCEEDED) result = outcome;
            }
            x.cleanup();
            if (!x.cleanupError.empty())
            {
                progress.message += x.cleanupError;
                if (result != ArchiveProgress::CANCELLED) result = ArchiveProgress::FAILED;
            }
        }
        if (result == ArchiveProgress::CANCELLED && changed)
            MessageBox::information(owner, BOX_OK, _("Extraction cancelled"),
                                    _("Extraction cancelled. Some items were already copied to:\n%s"), x.destination.c_str());
        if (savedPath && result == ArchiveProgress::SUCCEEDED && x.placed.size() == 1)
            *savedPath = FXPath::absolute(progress.destination, x.placed.front().c_str());
    }
    if (result != ArchiveProgress::SUCCEEDED && !progress.message.empty())
    {
        const FXString& source = progress.sources.front();
        if (result == ArchiveProgress::FAILED && ArchiveDirectory::encryptionUnsupported(source))
            askOpenWithExternalArchiveManager(owner, ArchiveDirectory::outerArchiveFile(source), progress.message);
        else
            MessageBox::error(owner, BOX_OK, _("Error"), "%s", progress.message.text());
    }
    return result == ArchiveProgress::SUCCEEDED;
}

// Longer suffixes come before the shorter ones they end with, so the first match picks the group
const struct
{
    const char* suffix;
    FXuint group;
} archiveSuffixes[] =
{
    {".zip", ArchiveDirectory::FORMAT_ZIP}, {".7z", ArchiveDirectory::FORMAT_7Z}, {".rar", ArchiveDirectory::FORMAT_RAR},
    {".tar", ArchiveDirectory::FORMAT_TAR}, {".tgz", ArchiveDirectory::FORMAT_TAR}, {".tbz", ArchiveDirectory::FORMAT_TAR},
    {".tbz2", ArchiveDirectory::FORMAT_TAR}, {".txz", ArchiveDirectory::FORMAT_TAR}, {".tzst", ArchiveDirectory::FORMAT_TAR},
    {".taz", ArchiveDirectory::FORMAT_TAR}, {".tlz", ArchiveDirectory::FORMAT_TAR}, {".tz2", ArchiveDirectory::FORMAT_TAR},
    {".tar.gz", ArchiveDirectory::FORMAT_TAR}, {".tar.bz2", ArchiveDirectory::FORMAT_TAR},
    {".tar.xz", ArchiveDirectory::FORMAT_TAR}, {".tar.zst", ArchiveDirectory::FORMAT_TAR},
    {".tar.lz", ArchiveDirectory::FORMAT_TAR}, {".tar.lzma", ArchiveDirectory::FORMAT_TAR},
    {".tar.lz4", ArchiveDirectory::FORMAT_TAR}, {".tar.lzo", ArchiveDirectory::FORMAT_TAR},
    {".tar.z", ArchiveDirectory::FORMAT_TAR}, {".iso", ArchiveDirectory::FORMAT_ISO},
    {".deb", ArchiveDirectory::FORMAT_PACKAGE}, {".rpm", ArchiveDirectory::FORMAT_PACKAGE},
    {".cpio", ArchiveDirectory::FORMAT_OTHER}, {".cab", ArchiveDirectory::FORMAT_OTHER},
    {".lzh", ArchiveDirectory::FORMAT_OTHER}, {".lha", ArchiveDirectory::FORMAT_OTHER},
    {".xar", ArchiveDirectory::FORMAT_OTHER}, {".ar", ArchiveDirectory::FORMAT_OTHER},
    {".gz", ArchiveDirectory::FORMAT_COMPRESSED}, {".bz2", ArchiveDirectory::FORMAT_COMPRESSED},
    {".xz", ArchiveDirectory::FORMAT_COMPRESSED}, {".zst", ArchiveDirectory::FORMAT_COMPRESSED},
    {".z", ArchiveDirectory::FORMAT_COMPRESSED}
};
}

FXbool ArchiveDirectory::offerExternalArchiveManager(FXWindow* owner, const FXString& archive, const FXString& detail)
{
    return askOpenWithExternalArchiveManager(owner, archive, detail);
}

FXString ArchiveDirectory::splitArchiveTarget(const FXString& path)
{
    const FXString name = FXPath::name(path);
    FXString lowerName = name;
    lowerName.lower();
    const std::string lower(lowerName.text());
    const std::string original(name.text());
    const FXString folder = FXPath::directory(path);
    auto sibling = [&](const std::string& filename)
    {
        return folder + "/" + filename.c_str();
    };
    auto regular = [](const FXString& file)
    {
        struct stat info;
        return stat(file.text(), &info) == 0 && S_ISREG(info.st_mode);
    };
    auto digits = [&](size_t begin, size_t end)
    {
        if (begin == end) return false;
        for (size_t i = begin; i < end; ++i)
            if (lower[i] < '0' || lower[i] > '9') return false;
        return true;
    };
    const size_t dot = lower.rfind('.');
    if (dot == std::string::npos) return FXString::null;
    const std::string extension = lower.substr(dot + 1);
    if (extension == "rar")
    {
        const size_t part = lower.rfind(".part", dot);
        if (part != std::string::npos && digits(part + 5, dot))
        {
            std::string first(dot - part - 5, '0');
            first.back() = '1';
            return sibling(original.substr(0, part + 5) + first + original.substr(dot));
        }
    }
    if (lower.size() - dot - 1 >= 3 && lower.size() - dot - 1 <= 4 && digits(dot + 1, lower.size()) &&
        isArchiveName(original.substr(0, dot).c_str()))
    {
        std::string first(lower.size() - dot - 1, '0');
        first.back() = '1';
        return sibling(original.substr(0, dot + 1) + first);
    }
    if (extension.size() >= 3 && extension.size() <= 4 &&
        (extension[0] == 'r' || extension[0] == 'z') && digits(dot + 2, lower.size()))
    {
        const char* suffix = extension[0] == 'r' ? "rar" : "zip";
        const FXString first = sibling(original.substr(0, dot + 1) + suffix);
        if (regular(first)) return first;
        FXString upperSuffix = FXString(suffix).upper();
        const FXString upperFirst = sibling(original.substr(0, dot + 1) + upperSuffix.text());
        // Without the .rar/.zip entry volume, .rNN/.zNN is an ordinary file rather than a split set
        return regular(upperFirst) ? upperFirst : FXString::null;
    }
    if (extension == "rar" || extension == "zip")
    {
        const char* suffix = extension == "rar" ? "r00" : "z01";
        if (regular(sibling(original.substr(0, dot + 1) + suffix)) ||
            regular(sibling(original.substr(0, dot + 1) + FXString(suffix).upper().text())))
            return path;
    }
    return FXString::null;
}

FXbool ArchiveDirectory::offerSplitArchive(FXWindow* owner, const FXString& path)
{
    const FXString target = splitArchiveTarget(path);
    if (target.empty()) return false;
    struct stat info;
    if (stat(target.text(), &info) != 0 || !S_ISREG(info.st_mode))
    {
        appLog(APP_LOG_ERRORS, "archive-split-entry-missing", target);
        MessageBox::error(owner, BOX_OK, _("Multi-part archive"), "%s\n\n%s",
                          _("The entry volume for this archive is missing or unreadable. "
                            "Keep all volumes together and use an external archiver."),
                          target.text());
        return true;
    }
    appLog(APP_LOG_FILE_OPERATIONS, "archive-split-external-offer", target);
    askOpenWithExternalArchiveManager(owner, target,
        _("Multi-part archives aren't browsed inside Swordfish.\n"
          "Keep all volumes together and open this set with an external archiver."),
        _("Multi-part archive"));
    return true;
}

void ArchiveDirectory::setExternalArchiveOpener(ExternalArchiveOpener opener)
{
    externalArchiveOpener = opener;
}

FXbool ArchiveDirectory::enabled()
{
    if (enabledState < 0)
        enabledState = FXApp::instance() ?
                       FXApp::instance()->reg().readUnsignedEntry("OPTIONS", "view_archives_as_folders", true) != 0 : 1;
    return enabledState != 0;
}

void ArchiveDirectory::setEnabled(FXbool value)
{
    enabledState = value ? 1 : 0;
}

FXuint ArchiveDirectory::formats()
{
    if (formatState < 0)
        formatState = FXApp::instance() ?
                      FXApp::instance()->reg().readUnsignedEntry("OPTIONS", "archive_folder_formats", FORMAT_ALL) &
                      FORMAT_ALL : FORMAT_ALL;
    return formatState;
}

void ArchiveDirectory::setFormats(FXuint mask)
{
    formatState = mask & FORMAT_ALL;
}

FXbool ArchiveDirectory::forceArchive(const FXString& path)
{
    const std::string root = archivePath(path);
    struct stat info;
    if (root.empty() || stat(root.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) return false;
    queue.app = FXApp::instance();
    forcedArchives.insert(root);
    return true;
}

void ArchiveDirectory::forgetForcedArchive(const FXString& path)
{
    const std::string root = archivePath(path);
    if (forcedArchives.erase(root)) drop(root);
}

FXbool ArchiveDirectory::knownSize(const FXString& path, FXulong& size)
{
    std::string root, norm = archivePath(path);
    auto found = knownSizes.find(norm);
    struct stat now;
    if (found == knownSizes.end() || !findTop(norm, root) || stat(root.c_str(), &now) != 0) return false;
    if (!sameStamp(now, found->second.stamp))
    {
        knownSizes.erase(found);
        return false;
    }
    size = found->second.size;
    return true;
}

FXbool ArchiveDirectory::isArchiveName(const FXString& name)
{
    const FXint length = name.length();
    for (const auto& entry : archiveSuffixes)
    {
        const FXint size = strlen(entry.suffix);
        if (length > size && strcasecmp(name.text() + length - size, entry.suffix) == 0)
            return (formats() & entry.group) != 0;
    }
    return false;
}

FXbool ArchiveDirectory::handles(const FXString& path)
{
    std::string root;
    return findTop(archivePath(path), root) && (enabled() || forcedArchives.count(root));
}

FXbool ArchiveDirectory::contains(const FXString& path)
{
    std::string root, norm = archivePath(path);
    return findTop(norm, root) && norm != root && (enabled() || forcedArchives.count(root));
}

FXbool ArchiveDirectory::exists(const FXString& path)
{
    std::string root, rel, norm = archivePath(path);
    struct stat info;
    if (!findTop(norm, root) || !(enabled() || forcedArchives.count(root)))
        return !path.empty() && stat(path.text(), &info) == 0;
    // A cached index may outlive a deleted or replaced archive file
    if (stat(root.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) return false;
    const Archive* archive = resolve(norm, rel, false);
    return !archive || archive->state != Archive::READY || rel.empty() || archive->index.dirs.count(rel);
}

FXbool ArchiveDirectory::containsAny(const FXString& uris)
{
    for (FXint start = 0; start < uris.length();)
    {
        FXint end = uris.find('\n', start);
        if (end < 0) end = uris.length();
        FXString uri = uris.mid(start, end - start);
        if (uri.right(1) == "\r") uri.trunc(uri.length() - 1);
        if (!uri.empty() && uri[0] != '#' && contains(FXURL::decode(FXURL::fileFromURL(uri)))) return true;
        start = end + 1;
    }
    return false;
}

FXString ArchiveDirectory::realFolder(const FXString& path)
{
    std::string root;
    if (!findTop(archivePath(path), root)) return FXPath::directory(path);
    std::string folder = parentOf(root);
    return folder.empty() ? FXString("/") : FXString(folder.c_str());
}

FXString ArchiveDirectory::outerArchiveFile(const FXString& path)
{
    std::string root;
    return findTop(archivePath(path), root) ? FXString(root.c_str()) : FXString::null;
}

const std::vector<RemoteDirectory::Entry>& ArchiveDirectory::entries(FXApp* app, const FXString& path,
                                                                     FXObject* object, FXSelector selector)
{
    static const std::vector<RemoteDirectory::Entry> empty;
    queue.app = app;
    const std::string norm = archivePath(path);
    FXbool found = false;
    for (const Watch& watch : watches)
        if (watch.object == object && watch.selector == selector && watch.path == norm) found = true;
    if (!found) watches.push_back({object, selector, norm});
    std::string rel;
    Archive* archive = resolve(norm, rel, true);
    if (!archive || archive->state != Archive::READY) return empty;
    auto rows = archive->index.dirs.find(rel);
    return rows == archive->index.dirs.end() ? empty : rows->second;
}

FXbool ArchiveDirectory::folderTotals(const FXString& path, FXulong& size, FXuint& dirs, FXuint& files)
{
    std::string rel;
    Archive* archive = resolve(archivePath(path), rel, false);
    if (!archive || archive->state != Archive::READY || rel.empty() || !archive->index.dirs.count(rel)) return false;
    size = 0;
    dirs = files = 0;
    // Members are sorted, so everything below the folder is one contiguous range
    const std::string prefix = rel + "/";
    for (auto it = archive->index.members.lower_bound(prefix);
         it != archive->index.members.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it)
    {
        if (S_ISDIR(it->second.mode))
            dirs++;
        else
        {
            files++;
            if (S_ISREG(it->second.mode)) size += (FXulong)FXMAX(it->second.size, (FXlong)0);
        }
    }
    return true;
}

FXbool ArchiveDirectory::loading(const FXString& path)
{
    std::string rel;
    Archive* archive = resolve(archivePath(path), rel, false);
    return archive && archive->state == Archive::LOADING;
}

FXbool ArchiveDirectory::loading(FXObject* object)
{
    for (const Watch& watch : watches)
    {
        if (watch.object != object) continue;
        std::string rel;
        Archive* archive = resolve(watch.path, rel, false);
        if (archive && archive->state == Archive::LOADING) return true;
    }
    return false;
}

FXString ArchiveDirectory::error(const FXString& path)
{
    std::string rel;
    Archive* archive = resolve(archivePath(path), rel, false);
    if (!archive) return FXString::null;
    if (archive->state == Archive::FAILED) return archive->diagnostic;
    if (archive->state != Archive::READY) return FXString::null;
    if (!rel.empty() && !archive->index.dirs.count(rel)) return FXString(_("Folder not found in the archive: ")) + rel.c_str();
    return archive->index.diagnostic;
}

FXbool ArchiveDirectory::encryptionUnsupported(const FXString& path)
{
    std::string rel;
    Archive* archive = resolve(archivePath(path), rel, false);
    return archive && archive->unsupportedEncryption;
}

void ArchiveDirectory::refresh(const FXString& path)
{
    std::string root;
    if (!findTop(archivePath(path), root)) return;
    auto found = archives.find(root);
    if (found == archives.end() || found->second.state == Archive::LOADING) return;
    if (found->second.state == Archive::FAILED || !currentStamp(found->second))
    {
        drop(root);
        return;
    }
    // A nested worker can fail without changing the outer file.
    std::string rel;
    Archive* nested = resolve(archivePath(path), rel, false);
    if (nested && nested->state == Archive::FAILED) drop(nested->root);
}

void ArchiveDirectory::release(FXObject* object, const FXString& subtree)
{
    const std::string root = subtree.empty() ? std::string() : archivePath(subtree);
    for (auto it = watches.begin(); it != watches.end();)
        if (it->object == object && (root.empty() || within(it->path, root))) it = watches.erase(it);
        else ++it;
    evict();
}

FXDragType ArchiveDirectory::dragType(FXApp* app)
{
    return app->registerDragType("application/x-swordfish-archive-members");
}

FXbool ArchiveDirectory::extract(FXWindow* owner, const std::vector<FXString>& sources, const FXString& target,
                                 FXString* savedPath)
{
    if (savedPath) savedPath->clear();
    if (sources.empty()) return false;
    for (const FXString& source : sources)
        if (!contains(source))
        {
            MessageBox::error(owner, BOX_OK, _("Error"), "%s",
                              _("Items inside an archive can't be copied together with other items."));
            return false;
        }

    queue.app = owner->getApp();
    appLog(APP_LOG_FILE_OPERATIONS, "archive-extract-requested",
           FXString("items=") + FXStringVal((FXlong)sources.size()) + " source=\"" + sources.front() +
           "\" target=\"" + target + "\"");
    ArchiveProgress progress(owner, _("Copy from Archive"), sources, target);
    return runCopy(owner, progress, savedPath);
}

FXbool ArchiveDirectory::extractAll(FXWindow* owner, const FXString& archive, const FXString& target)
{
    if (offerSplitArchive(owner, archive)) return false;
    if (!forceArchive(archive))
    {
        MessageBox::error(owner, BOX_OK, _("Error"), "%s", _("The selected file can't be opened as an archive."));
        return false;
    }
    appLog(APP_LOG_FILE_OPERATIONS, "archive-extract-all-requested",
           FXString("archive=\"") + archive + "\" target=\"" + target + "\"");
    ArchiveProgress progress(owner, _("Extract Archive"), std::vector<FXString>(1, archive), target, true);
    return runCopy(owner, progress);
}

FXString ArchiveDirectory::cacheCopy(FXWindow* owner, const FXString& path)
{
    const std::string& cache = cacheDirectory();
    if (cache.empty()) return FXString::null;
    std::string pattern = cache + "/open-XXXXXX";
    std::vector<char> buffer(pattern.begin(), pattern.end());
    buffer.push_back(0);
    if (!mkdtemp(buffer.data())) return FXString::null;
    FXString folder = buffer.data();
    // A link inside the archive opens its target
    FXString source = path;
    std::string member;
    Archive* archive = locateMember(archivePath(path), member, false);
    const Member* resolved = NULL;
    std::string target;
    if (archive && archive->state == Archive::READY && resolveLink(archive->index, member, resolved, &target) &&
        target != member)
        source = FXString(archive->root.c_str()) + "/" + target.c_str();
    ArchiveProgress progress(owner, _("Open from Archive"), std::vector<FXString>(1, source), folder);
    ArchiveProgress::Result result = progress.run();
    FXString copy = folder + "/" + FXPath::name(source);
    struct stat info;
    if (result != ArchiveProgress::SUCCEEDED || lstat(copy.text(), &info) != 0 || !S_ISREG(info.st_mode))
    {
        if (result == ArchiveProgress::FAILED)
        {
            if (encryptionUnsupported(path))
                askOpenWithExternalArchiveManager(owner, outerArchiveFile(path),
                    progress.message.empty() ? _("This archive's encryption isn't supported by Swordfish.") :
                                               progress.message);
            else
                MessageBox::error(owner, BOX_OK, _("Error"), "%s",
                                  progress.message.empty() ? _("The file can't be opened from the archive.") :
                                                             progress.message.text());
        }
        removeTree(folder.text());
        return FXString::null;
    }
    // The copy is a snapshot; it is read-only so changes are not mistaken for archive edits
    chmod(copy.text(), 0444);
    chmod(folder.text(), 0500);
    return copy;
}
