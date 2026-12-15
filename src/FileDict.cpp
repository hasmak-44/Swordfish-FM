// File association tables. Taken from the FOX library and slightly modified.

#include "config.h"
#include "i18n.h"

#include <fx.h>
#include <FXPNGIcon.h>
#include <cstdlib>
#include <vector>
#include <utility>

#include "xfedefs.h"
#include "icons.h"
#include "SystemIcons.h"
#include "xfeutils.h"
#include "FileDict.h"


// Global variables
extern FXString execpath;


#define COMMANDLEN      256
#define EXTENSIONLEN    128
#define MIMETYPELEN     64
#define ICONNAMELEN     256


// Object implementation
FXIMPLEMENT(IconDict, FXDict, NULL, 0)


// Build icon table
IconDict::IconDict(FXApp* a, const FXString& p) : path(p)
{
    app = a;
    source = new FXIconSource(a);

    // Fractional scaling factor
    FXint res = getApp()->reg().readUnsignedEntry("SETTINGS", "screenres", 100);
    scalefrac = FXMAX(1.0, res / 100.0);
}


// Search for the icon name along the search path, and try to load it
void* IconDict::createData(const void* ptr)
{
    const FXString iconname = xf_resolveportablepath((const char*)ptr, true);
    const FXbool iconPath = iconname.contains('/') || iconname.contains('\\');
    if (isFreedesktopIconTheme(path) && !iconPath)
    {
        return xf_loadiconfile(app, path, iconname, scalefrac, app->getBaseColor(), false);
    }

    FXIcon* icon = source->loadIconFile(FXPath::search(path, iconname));
    if (icon) icon->scale(scalefrac * icon->getWidth(), scalefrac * icon->getHeight());
    return icon;
}


// Delete the icon
void IconDict::deleteData(void* ptr)
{
    delete ((FXIcon*)ptr);
}


// Save data
void IconDict::save(FXStream& store) const
{
    FXDict::save(store);
    store << source;
    store << path;
}


// Load data
void IconDict::load(FXStream& store)
{
    FXDict::load(store);
    store >> source;
    store >> path;
}


// Destructor
IconDict::~IconDict()
{
    delete source;
    source = (FXIconSource*)-1L;
    clear();
}


// These registry keys are used for default bindings.
const char FileDict::defaultExecBinding[] = "defaultexecbinding";
const char FileDict::defaultDirBinding[] = "defaultdirbinding";
const char FileDict::defaultFileBinding[] = "defaultfilebinding";

static FXString commandForProgramMode(const FXString& command, FXuint)
{
    return "swordfish-open," + command.section(',', 1) + "," + command.section(',', 2);
}

static const char userAssociationsSection[] = "USER_ASSOCIATIONS";

FXString FileDict::associationIconPaths(const FXString& value, FXbool encode)
{
    FXString result;
    for (FXint i = 0; i <= value.contains(':'); ++i)
    {
        if (i) result += ':';
        FXString path = value.section(':', i);
        result += encode ? xf_portablepathreference(xf_resolveportablepath(path, true), true) :
                           xf_resolveportablepath(path, true);
    }
    return result;
}

void FileDict::migrateAssociationIconPaths(FXSettings& settings)
{
    const char* data = getenv("SWORDFISH_PORTABLE_DATA");
    if (!data || !*data) return;
    FXStringDict* entries = settings.find("FILETYPES");
    if (!entries) return;
    std::vector<std::pair<FXString, FXString>> changes;
    for (FXint i = entries->first(); i < entries->size(); i = entries->next(i))
    {
        FXString value = entries->data(i);
        FXint first = value.find(';');
        FXint second = first < 0 ? -1 : value.find(';', first + 1);
        FXint third = second < 0 ? -1 : value.find(';', second + 1);
        if (third < 0) continue;
        FXint fourth = value.find(';', third + 1);
        FXString big = value.mid(second + 1, third - second - 1);
        FXString mini = fourth < 0 ? value.mid(third + 1, value.length()) :
                                     value.mid(third + 1, fourth - third - 1);
        FXString rewritten = value.left(second + 1) + FileDict::associationIconPaths(big, true) + ";" +
                             FileDict::associationIconPaths(mini, true);
        if (fourth >= 0) rewritten += value.mid(fourth, value.length());
        if (rewritten != value) changes.push_back(std::make_pair(FXString(entries->key(i)), rewritten));
    }
    for (const std::pair<FXString, FXString>& change : changes)
        settings.writeStringEntry("FILETYPES", change.first.text(), change.second.text());
}

static FXbool isRetiredHelper(FXString command)
{
    const FXString program = FXPath::name(xf_commandprogram(command.trim()));
    return program == "swfa" || program == "swfi" || program == "swfp" || program == "swfw" || program == "run-swfw" ||
           program == "xfa" || program == "xfi" || program == "xfp" || program == "xfw";
}

// Rewrites each open,view,edit command field that names a retired helper; returns true when the value changed
static FXbool replaceRetiredHelperFields(FXString& value, FXint fields, const FXString& replacement)
{
    FXint end = value.find(';');
    if (end < 0)
    {
        end = value.length();
    }
    const FXString commands = value.left(end);
    FXString rewritten;
    FXbool changed = false;
    for (FXint i = 0; i < fields; i++)
    {
        FXString part = commands.section(',', i);
        if (isRetiredHelper(part))
        {
            part = replacement;
            changed = true;
        }
        rewritten += (i ? "," : "") + part;
    }
    if (changed)
    {
        value = rewritten + value.mid(end, value.length());
    }
    return changed;
}

void FileDict::migrateRetiredHelpers(FXSettings& settings)
{
    std::vector<std::pair<FXString, FXString>> changes;
    FXStringDict* entries = settings.find("FILETYPES");
    for (FXint i = entries ? entries->first() : 0; entries && i < entries->size(); i = entries->next(i))
    {
        FXString value = entries->data(i);
        if (replaceRetiredHelperFields(value, 3, "swordfish-open"))
        {
            changes.push_back(std::make_pair(FXString(entries->key(i)), value));
        }
    }
    for (const std::pair<FXString, FXString>& change : changes)
    {
        settings.writeStringEntry("FILETYPES", change.first.text(), change.second.text());
    }

    // Empty fields of a user command fall back to the association
    changes.clear();
    entries = settings.find(userAssociationsSection);
    for (FXint i = entries ? entries->first() : 0; entries && i < entries->size(); i = entries->next(i))
    {
        FXString value = entries->data(i);
        if (replaceRetiredHelperFields(value, 3, FXString::null))
        {
            changes.push_back(std::make_pair(FXString(entries->key(i)), value));
        }
    }
    for (const std::pair<FXString, FXString>& change : changes)
    {
        FXString fields = change.second;
        if (fields.section(',', 0).trim().empty() && fields.section(',', 1).trim().empty() &&
            fields.section(',', 2).trim().empty())
        {
            settings.deleteEntry(userAssociationsSection, change.first.text());
        }
        else
        {
            settings.writeStringEntry(userAssociationsSection, change.first.text(), change.second.text());
        }
    }

    std::vector<FXString> stale;
    entries = settings.find("EDIT_ASSOCIATIONS");
    for (FXint i = entries ? entries->first() : 0; entries && i < entries->size(); i = entries->next(i))
    {
        if (isRetiredHelper(entries->data(i)))
        {
            stale.push_back(entries->key(i));
        }
    }
    for (const FXString& key : stale)
    {
        settings.deleteEntry("EDIT_ASSOCIATIONS", key.text());
    }

    stale.clear();
    entries = settings.find("PROGS");
    for (FXint i = entries ? entries->first() : 0; entries && i < entries->size(); i = entries->next(i))
    {
        if (isRetiredHelper(entries->data(i)))
        {
            stale.push_back(entries->key(i));
        }
    }
    for (const FXString& key : stale)
    {
        settings.writeStringEntry("PROGS", key.text(), "swordfish-open");
    }
}

// Commands set with "Open with... / Associate" or the Properties dialog win over the program mode
static FXString applyUserCommand(FXSettings* settings, const char* key, const FXString& command)
{
    FXString user = settings->readStringEntry(userAssociationsSection, key, "");
    if (user.empty())
    {
        return command;
    }

    FXString result;
    for (int i = 0; i < 3; i++)
    {
        FXString part = user.section(',', i).trim();
        if (part.empty())
        {
            part = command.section(',', i);
        }
        result += (i ? "," : "") + part;
    }
    return result;
}


void FileDict::setUserCommand(FXSettings& settings, const FXString& key, const FXString& command)
{
    FXString lowkey = key;
    lowkey.lower();
    if (lowkey.empty())
    {
        return;
    }

    FXString trimmed = command;
    if (trimmed.trim().empty())
    {
        settings.deleteEntry(userAssociationsSection, lowkey.text());
    }
    else
    {
        settings.writeStringEntry(userAssociationsSection, lowkey.text(), command.text());
    }
}

FXString FileDict::associationExtension(const FXString& pathname)
{
    FXString filename = FXPath::name(pathname).lower();
    const char* compounds[] = {"tar.gz", "tar.bz2", "tar.xz", "tar.zst", "tar.z", "tar.lz", "tar.lzma"};
    for (FXuint i = 0; i < sizeof(compounds) / sizeof(compounds[0]); i++)
    {
        FXString suffix = FXString(".") + compounds[i];
        if (filename.length() > suffix.length() && filename.right(suffix.length()) == suffix)
        {
            return compounds[i];
        }
    }
    if (filename.find('.', 1) < 0)
    {
        return FXString::null;
    }
    return FXPath::extension(filename);
}

// Object implementation
FXIMPLEMENT(FileDict, FXDict, NULL, 0)


// Construct an file-extension association table
FileDict::FileDict(FXApp* a) : app(a), settings(&a->reg())
{
    migrateAssociationIconPaths(*settings);
    // Set icon path if it exists, otherwise set icon path to default
    FXString defaulticonpath = xf_realpath(FXPath::directory(execpath) + "/../share/swordfish/icons/default-theme");
    FXString iconpath = getIconThemePath(*settings, defaulticonpath);

    if (!xf_existfile(iconpath))
    {
        iconpath = defaulticonpath;
    }
    icons = new IconDict(a, iconpath);
}


// Construct an file-extension association table, and alternative settings database
FileDict::FileDict(FXApp* a, FXSettings* db) : app(a), settings(db)
{
    // Set icon path if it exists, otherwise set icon path to default
    FXString defaulticonpath = xf_realpath(FXPath::directory(execpath) + "/../share/swordfish/icons/default-theme");
    FXString iconpath = getIconThemePath(*settings, defaulticonpath);

    if (!xf_existfile(iconpath))
    {
        iconpath = defaulticonpath;
    }
    icons = new IconDict(a, iconpath);
}


// Create new association from extension
void* FileDict::createData(const void* ptr)
{
    const char* p = (const char*)ptr;
    char* q;
    char command[COMMANDLEN];
    char extension[EXTENSIONLEN];
    char mimetype[MIMETYPELEN];
    char bigname[ICONNAMELEN];
    char bignameopen[ICONNAMELEN];
    char mininame[ICONNAMELEN];
    char mininameopen[ICONNAMELEN];
    FileAssoc* fileassoc;

    // Make association record
    fileassoc = new FileAssoc;

    // Parse command
    for (q = command; *p && *p != ';' && q < command + COMMANDLEN - 1; *q++ = *p++)
    {
    }
    *q = '\0';

    // Skip section separator
    if (*p == ';')
    {
        p++;
    }

    // Parse extension type
    for (q = extension; *p && *p != ';' && q < extension + EXTENSIONLEN - 1; *q++ = *p++)
    {
    }
    *q = '\0';

    // Skip section separator
    if (*p == ';')
    {
        p++;
    }

    // Parse big icon name
    for (q = bigname; *p && *p != ';' && *p != ':' && q < bigname + ICONNAMELEN - 1; *q++ = *p++)
    {
    }
    *q = '\0';

    // Skip icon separator
    if (*p == ':')
    {
        p++;
    }

    // Parse big open icon name
    for (q = bignameopen; *p && *p != ';' && q < bignameopen + ICONNAMELEN - 1; *q++ = *p++)
    {
    }
    *q = '\0';

    // Skip section separator
    if (*p == ';')
    {
        p++;
    }

    // Parse mini icon name
    for (q = mininame; *p && *p != ';' && *p != ':' && q < mininame + ICONNAMELEN - 1; *q++ = *p++)
    {
    }
    *q = '\0';

    // Skip icon separator
    if (*p == ':')
    {
        p++;
    }

    // Parse mini open icon name
    for (q = mininameopen; *p && *p != ';' && q < mininameopen + ICONNAMELEN - 1; *q++ = *p++)
    {
    }
    *q = '\0';

    // Skip section separator
    if (*p == ';')
    {
        p++;
    }

    // Parse mime type
    for (q = mimetype; *p && *p != ';' && q < mimetype + MIMETYPELEN - 1; *q++ = *p++)
    {
    }
    *q = '\0';

    // Initialize association data
    fileassoc->originalCommand = command;
    fileassoc->command = command;
    fileassoc->extension = extension;
    fileassoc->bigicon = NULL;
    fileassoc->miniicon = NULL;
    fileassoc->bigiconopen = NULL;
    fileassoc->miniiconopen = NULL;
    fileassoc->mimetype = mimetype;
    fileassoc->dragtype = 0;
    fileassoc->flags = 0;

    // Insert icons into icon dictionary
    if (bigname[0])
    {
        fileassoc->bigicon = fileassoc->bigiconopen = icons->insert(bigname);
    }
    if (mininame[0])
    {
        fileassoc->miniicon = fileassoc->miniiconopen = icons->insert(mininame);
    }

    // Add open icons also; we will fall back on the regular icons in needed
    if (bignameopen[0])
    {
        fileassoc->bigiconopen = icons->insert(bignameopen);
    }
    if (mininameopen[0])
    {
        fileassoc->miniiconopen = icons->insert(mininameopen);
    }

    // Return the binding
    return fileassoc;
}


// Delete association
void FileDict::deleteData(void* ptr)
{
    delete ((FileAssoc*)ptr);
}


// Set icon search path
void FileDict::setIconPath(const FXString& path)
{
    // Replace iconpath setting in registry
    setIconThemePath(*settings, path);

    // Change it in icon dictionary
    icons->setIconPath(path);
}


// Return current icon search path
FXString FileDict::getIconPath() const
{
    return icons->getIconPath();
}


// Replace or add file association
FileAssoc* FileDict::replace(const char* ext, const char* str)
{
    // Replace entry in registry
    settings->writeStringEntry("FILETYPES", ext, str);

    // Replace record
    return (FileAssoc*)FXDict::replace(ext, str);
}


// Remove file association
FileAssoc* FileDict::remove(const char* ext)
{
    // Delete registry entry for this type
    settings->deleteEntry("FILETYPES", ext);

    // Remove record
    FXDict::remove(ext);

    return NULL;
}


FileAssoc* FileDict::systemDefaultBinding()
{
    systemDefault.key = defaultFileBinding;
    systemDefault.command = "swordfish-open,swordfish-open,swordfish-open";
    systemDefault.extension = _("File");
    systemDefault.mimetype = "";
    systemDefault.bigicon = NULL;
    systemDefault.bigiconopen = NULL;
    systemDefault.miniicon = NULL;
    systemDefault.miniiconopen = NULL;
    systemDefault.dragtype = 0;
    systemDefault.flags = 0;
    systemDefault.userCommand = false;
    return &systemDefault;
}


// Find file association using the lower case file extension
FileAssoc* FileDict::associate(const char* key)
{
    const char* association;
    FileAssoc* record;
    char lowkey[MAXPATHLEN];

    // Convert the association key to lower case
    // Uses these functions because they seem to be faster than FXString
    xf_strlcpy(lowkey, key, strlen(key) + 1);
    xf_tolowercase(lowkey);

    // See if we have an existing record already and stores the key extension
    if ((record = find(lowkey)) != NULL)
    {
        record->key = lowkey;
        FXuint programMode =
            settings->readUnsignedEntry("OPTIONS", "program_mode", PROGRAM_MODE_SYSTEM_DEFAULTS);
        record->command = applyUserCommand(settings, lowkey,
                                           commandForProgramMode(record->originalCommand, programMode));
        record->userCommand = !FXString(settings->readStringEntry(userAssociationsSection, lowkey, "")).empty();
        return record;
    }

    // See if this entry is known in FILETYPES
    association = settings->readStringEntry("FILETYPES", lowkey, "");

    // If not an empty string, make a record for it now and stores the key extension
    if (association[0])
    {
        record = (FileAssoc*)FXDict::insert(lowkey, association);
        record->key = lowkey;
        FXuint programMode =
            settings->readUnsignedEntry("OPTIONS", "program_mode", PROGRAM_MODE_SYSTEM_DEFAULTS);
        record->command = applyUserCommand(settings, lowkey,
                                           commandForProgramMode(record->originalCommand, programMode));
        record->userCommand = !FXString(settings->readStringEntry(userAssociationsSection, lowkey, "")).empty();
        return record;
    }

    // Not a known file type
    return NULL;
}


// Find file association from registry
FileAssoc* FileDict::findFileBinding(const char* pathname)
{
    const char* filename = pathname;
    const char* p = pathname;
    FileAssoc* record;
    FXString extension = associationExtension(pathname);
    FXString user = extension.empty() ? FXString::null :
                    settings->readStringEntry(userAssociationsSection, extension.text(), "");
    if (!user.empty())
    {
        record = associate(extension.text());
        if (!record)
        {
            record = (FileAssoc*)FXDict::insert(extension.text(), "swordfish-open,swordfish-open,swordfish-open;File;;;;");
        }
        record->key = extension;
        record->command = applyUserCommand(settings, extension.text(),
                                          commandForProgramMode(record->originalCommand, 0));
        record->userCommand = true;
        return record;
    }

    while (*p)
    {
        if (ISPATHSEP(*p))
        {
            filename = p + 1;
        }
        p++;
    }

    if (strlen(filename) == 0)
    {
        record = associate(defaultFileBinding);
        if (record)
        {
            return record;
        }

        return systemDefaultBinding();
    }

    record = associate(filename);

    if (record)
    {
        record->userCommand = false;
        record->command = commandForProgramMode(record->originalCommand, 0);
        return record;
    }

    filename = strchr(filename, '.');

    while (filename)
    {
        if (strlen(filename) > 1)
        {
            record = associate(filename + 1);
        }
        if (record)
        {
            record->userCommand = false;
            record->command = commandForProgramMode(record->originalCommand, 0);
            return record;
        }
        filename = strchr(filename + 1, '.');
    }

    record = associate(defaultFileBinding);
    if (record)
    {
        record->userCommand = false;
        record->command = commandForProgramMode(record->originalCommand, 0);
        return record;
    }

    return systemDefaultBinding();
}


// Find directory association from registry
FileAssoc* FileDict::findDirBinding(const char* pathname)
{
    const char* path = pathname;
    FileAssoc* record;

    while (*path)
    {
        record = associate(path);
        if (record)
        {
            return record;
        }
        path++;
        while (*path && !ISPATHSEP(*path))
        {
            path++;
        }
    }
    return associate(defaultDirBinding);
}


// Find executable association from registry
FileAssoc* FileDict::findExecBinding(const char* pathname)
{
    return associate(defaultExecBinding);
}


// Destructor
FileDict::~FileDict()
{
    delete icons;
    clear();
    app = (FXApp*)-1;
    icons = (IconDict*)-1;
}
