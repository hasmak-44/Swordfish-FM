// Input dialog for the add to archive command

#include "config.h"
#include "i18n.h"

#include <fx.h>
#include <fxkeys.h>
#include <cstring>
#include <strings.h>

#include "icons.h"
#include "xfeutils.h"
#include "FileDialog.h"
#include "ArchInputDialog.h"



FXDEFMAP(ArchInputDialog) ArchInputDialogMap[] =
{
    FXMAPFUNC(SEL_KEYPRESS, 0, ArchInputDialog::onCmdKeyPress),
    FXMAPFUNC(SEL_COMMAND, ArchInputDialog::ID_BROWSE_PATH, ArchInputDialog::onCmdBrowsePath),
    FXMAPFUNCS(SEL_COMMAND, ArchInputDialog::ID_FORMAT_TAR_GZ, ArchInputDialog::ID_FORMAT_Z,
               ArchInputDialog::onCmdOption),
    FXMAPFUNCS(SEL_UPDATE, ArchInputDialog::ID_FORMAT_TAR_GZ, ArchInputDialog::ID_FORMAT_Z,
               ArchInputDialog::onUpdOption),
};


// Object implementation
FXIMPLEMENT(ArchInputDialog, DialogBox, ArchInputDialogMap, ARRAYNUMBER(ArchInputDialogMap))

// Construct a dialog box
ArchInputDialog::ArchInputDialog(FXWindow* win, FXString inp) :
    DialogBox(win, _("Add To Archive"), DECOR_TITLE | DECOR_BORDER | DECOR_STRETCHABLE | DECOR_MAXIMIZE | DECOR_CLOSE)
{
    // Buttons
    FXHorizontalFrame* buttons = new DialogButtonBox(this, PACK_UNIFORM_WIDTH | LAYOUT_SIDE_BOTTOM | LAYOUT_FILL_X,
                                                       0, 0, 0, 0, 10, 10, 5, 5);

    // Accept
    new FXButton(buttons, _("&Accept"), NULL, this, ID_ACCEPT, FRAME_GROOVE | LAYOUT_RIGHT, 0, 0, 0, 0, 20, 20);

    // Cancel
    new FXButton(buttons, _("&Cancel"), NULL, this, ID_CANCEL, FRAME_GROOVE | LAYOUT_RIGHT, 0, 0, 0, 0, 20, 20);

    // Vertical frame
    FXVerticalFrame* contents = new FXVerticalFrame(this, LAYOUT_SIDE_TOP | FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y);

    // Icon and message line
    FXMatrix* matrix = new FXMatrix(contents, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    new FXLabel(matrix, "", bigarchaddicon, LAYOUT_LEFT);
    new FXLabel(matrix, _("New archive name:"), NULL,
                JUSTIFY_LEFT | LAYOUT_CENTER_Y | LAYOUT_FILL_COLUMN | LAYOUT_FILL_ROW);

    // Label and input field
    FXMatrix* matrix3 = new FXMatrix(contents, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    input = new FXTextField(matrix3, 40, 0, 0,
                            LAYOUT_CENTER_Y | LAYOUT_CENTER_X | TEXTFIELD_NORMAL | LAYOUT_FILL_COLUMN |
                            LAYOUT_FILL_ROW | LAYOUT_FILL_X);
    input->setText(inp);
    if (!xf_isutf8(inp.text(), inp.length()))
    {
        new FXLabel(contents, _("=> Warning: file name is not UTF-8 encoded!"), NULL,
                    LAYOUT_LEFT | LAYOUT_CENTER_Y | LAYOUT_FILL_ROW);
    }
    new FXButton(matrix3, _("\tSelect Destination..."), minifiledialogicon, this, ID_BROWSE_PATH,
                 FRAME_GROOVE | LAYOUT_RIGHT |
                 LAYOUT_CENTER_Y, 0, 0, 0, 0, 20, 20);

    // Select archive format
    FXMatrix* matrix4 = new FXMatrix(contents, 2, MATRIX_BY_COLUMNS | LAYOUT_SIDE_TOP | LAYOUT_FILL_X | LAYOUT_FILL_Y);
    new FXLabel(matrix4, _("Format:"), NULL, LAYOUT_LEFT | LAYOUT_CENTER_Y | LAYOUT_FILL_ROW);
    popup = new FXPopup(this);
    option_tgz = new FXOption(popup, _("tar.gz\tArchive format tar.gz"), NULL, this, ID_FORMAT_TAR_GZ,
                              JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
    option_zip = new FXOption(popup, _("zip\tArchive format zip"), NULL, this, ID_FORMAT_ZIP,
                              JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
    option_7zip = new FXOption(popup, _("7z\tArchive format 7z"), NULL, this, ID_FORMAT_7ZIP,
                               JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
    option_rar = new FXOption(popup, _("rar\tArchive format rar"), NULL, this, ID_FORMAT_RAR,
                              JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
    option_tbz2 = new FXOption(popup, _("tar.bz2\tArchive format tar.bz2"), NULL, this, ID_FORMAT_TAR_BZ2,
                               JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
    option_txz = new FXOption(popup, _("tar.xz\tArchive format tar.xz"), NULL, this, ID_FORMAT_TAR_XZ,
                              JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
    option_tzst = new FXOption(popup, _("tar.zst\tArchive format tar.zst"), NULL, this, ID_FORMAT_TAR_ZST,
                               JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
    option_tar = new FXOption(popup, _("tar\tArchive format tar"), NULL, this, ID_FORMAT_TAR,
                              JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
    option_gz = new FXOption(popup, _("gz\tArchive format gz"), NULL, this, ID_FORMAT_GZ,
                             JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
    option_bz2 = new FXOption(popup, _("bz2\tArchive format bz2"), NULL, this, ID_FORMAT_BZ2,
                              JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
    option_xz = new FXOption(popup, _("xz\tArchive format xz"), NULL, this, ID_FORMAT_XZ,
                             JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
    option_zst = new FXOption(popup, _("zst\tArchive format zst"), NULL, this, ID_FORMAT_ZST,
                              JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
    optionmenu = new FXOptionMenu(matrix4, popup, LAYOUT_TOP | FRAME_GROOVE | JUSTIFY_HZ_APART | ICON_AFTER_TEXT);
}


void ArchInputDialog::create()
{
    DialogBox::create();
    input->setFocus();
}


ArchInputDialog::~ArchInputDialog()
{
    delete popup;
}


long ArchInputDialog::onCmdKeyPress(FXObject* sender, FXSelector sel, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;

    switch (event->code)
    {
    case KEY_Escape:
        handle(this, FXSEL(SEL_COMMAND, ID_CANCEL), NULL);
        return 1;

    case KEY_KP_Enter:
    case KEY_Return:
        handle(this, FXSEL(SEL_COMMAND, ID_ACCEPT), NULL);
        return 1;

    default:
        FXTopWindow::onKeyPress(sender, sel, ptr);
        return 1;
    }
    return 0;
}


long ArchInputDialog::onCmdBrowsePath(FXObject* sender, FXSelector sel, void* ptr)
{
    // File dialog
    FileDialog browse(this, _("Select a Destination Folder"));

    const char* patterns[] =
    {
        _("All Files"), "*", NULL
    };
    FXString archname = FXPath::name(input->getText());

    browse.setPatternList(patterns);

    // Browse files in mixed mode
    browse.setSelectMode(SELECT_FILE_DIRECTORY);
    if (browse.execute())
    {
        FXString path = browse.getFilename();
        input->setText(path + PATHSEPSTRING + archname);
    }

    return 1;
}


namespace
{
// Match compound suffixes before standalone streams. The first spelling of a format is used for new names.
const struct ArchiveSuffix
{
    const char* suffix;
    FXuint selector;
} suffixes[] =
{
    {".tar.gz", ArchInputDialog::ID_FORMAT_TAR_GZ},   {".tgz", ArchInputDialog::ID_FORMAT_TAR_GZ},
    {".tar.bz2", ArchInputDialog::ID_FORMAT_TAR_BZ2}, {".tbz2", ArchInputDialog::ID_FORMAT_TAR_BZ2},
    {".tbz", ArchInputDialog::ID_FORMAT_TAR_BZ2},
    {".tar.xz", ArchInputDialog::ID_FORMAT_TAR_XZ},   {".txz", ArchInputDialog::ID_FORMAT_TAR_XZ},
    {".tar.zst", ArchInputDialog::ID_FORMAT_TAR_ZST}, {".tzst", ArchInputDialog::ID_FORMAT_TAR_ZST},
    {".tar.Z", ArchInputDialog::ID_FORMAT_TAR_Z},     {".taz", ArchInputDialog::ID_FORMAT_TAR_Z},
    {".tar", ArchInputDialog::ID_FORMAT_TAR},         {".zip", ArchInputDialog::ID_FORMAT_ZIP},
    {".7z", ArchInputDialog::ID_FORMAT_7ZIP},         {".rar", ArchInputDialog::ID_FORMAT_RAR},
    {".gz", ArchInputDialog::ID_FORMAT_GZ},           {".bz2", ArchInputDialog::ID_FORMAT_BZ2},
    {".xz", ArchInputDialog::ID_FORMAT_XZ},           {".zst", ArchInputDialog::ID_FORMAT_ZST},
    {".Z", ArchInputDialog::ID_FORMAT_Z}
};

const ArchiveSuffix* archiveSuffix(const FXString& path)
{
    // For multiple selected files the initial name is just ".tar.gz".
    for (const auto& entry : suffixes)
    {
        const FXint size = strlen(entry.suffix);
        if (path.length() >= size && strcasecmp(path.text() + path.length() - size, entry.suffix) == 0)
            return &entry;
    }
    return NULL;
}
}


long ArchInputDialog::onCmdOption(FXObject*, FXSelector sel, void*)
{
    FXString path = input->getText();
    const ArchiveSuffix* current = archiveSuffix(path);
    if (current && current->selector == FXSELID(sel)) return 1;
    for (const auto& entry : suffixes)
    {
        if (entry.selector != FXSELID(sel)) continue;
        if (current) path.trunc(path.length() - strlen(current->suffix));
        input->setText(path + entry.suffix);
        return 1;
    }
    return 0;
}


long ArchInputDialog::onUpdOption(FXObject*, FXSelector, void*)
{
    const ArchiveSuffix* current = archiveSuffix(input->getText());
    FXOption* selected = option_tgz;
    if (current)
    {
        switch (current->selector)
        {
        case ID_FORMAT_TAR_BZ2: selected = option_tbz2; break;
        case ID_FORMAT_TAR_XZ:  selected = option_txz; break;
        case ID_FORMAT_TAR_ZST: selected = option_tzst; break;
        case ID_FORMAT_TAR_Z:   selected = option_taz; break;
        case ID_FORMAT_TAR:     selected = option_tar; break;
        case ID_FORMAT_GZ:      selected = option_gz; break;
        case ID_FORMAT_BZ2:     selected = option_bz2; break;
        case ID_FORMAT_XZ:      selected = option_xz; break;
        case ID_FORMAT_ZST:     selected = option_zst; break;
        case ID_FORMAT_Z:       selected = option_z; break;
        case ID_FORMAT_ZIP:     selected = option_zip; break;
        case ID_FORMAT_7ZIP:    selected = option_7zip; break;
        case ID_FORMAT_RAR:     selected = option_rar; break;
        }
    }
    optionmenu->setCurrent(selected);
    return 1;
}
