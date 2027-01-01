#include "config.h"
#include "i18n.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <cmath>
#include <set>
#include <string>
#include <glib.h>

#if defined(linux)
#include <mntent.h>
#include <sys/prctl.h>
#endif

#include <fx.h>
#include <fxkeys.h>
#include <FXPNGIcon.h>

#include "xfedefs.h"
#include "xfeutils.h"
#include "MessageBox.h"
#include "Places.h"
#include "DirList.h"
#include "DirPanel.h"
#include "AppLogger.h"
#include "RemoteDirectory.h"
#include "XFileExplorer.h"
#include "TabButtons.h"

static FXString bookmarkColumnSection(const FXString& name)
{
    return "BOOKMARK COLUMNS " + FXURL::encode(name);
}

void BookmarksList::restoreColumnSizing(const FXString& name, FileList* list)
{
    FXString section = bookmarkColumnSection(name);
    if (getApp()->reg().existingEntry(section.text(), "column_mode"))
        list->setColumnSizing(FileList::loadColumnSizing(getApp()->reg(), section.text(), "", list->getColumnSizing()));
}

FXDEFMAP(SidebarTree) SidebarTreeMap[] =
{
    FXMAPFUNC(SEL_MOUSEWHEEL, 0, SidebarTree::onMouseWheel),
    FXMAPFUNC(SEL_COMMAND, SidebarTree::ID_REMOTE_CHANGED, SidebarTree::onRemoteChanged),
    FXMAPFUNC(SEL_COLLAPSED, 0, SidebarTree::onCollapseItem),
    FXMAPFUNC(SEL_EXPANDED, 0, SidebarTree::onExpandItem),
    FXMAPFUNC(SEL_QUERY_TIP, 0, SidebarTree::onQueryTip),
    FXMAPFUNC(SEL_LEFTBUTTONPRESS, 0, SidebarTree::onDevicePress),
    FXMAPFUNC(SEL_LEFTBUTTONRELEASE, 0, SidebarTree::onDeviceRelease),
    FXMAPFUNC(SEL_DND_ENTER, 0, SidebarTree::onDNDEnter),
    FXMAPFUNC(SEL_DND_MOTION, 0, SidebarTree::onDNDMotion),
    FXMAPFUNC(SEL_DND_DROP, 0, SidebarTree::onDNDDrop)
};
FXIMPLEMENT(SidebarTree, FXTreeList, SidebarTreeMap, ARRAYNUMBER(SidebarTreeMap))
FXIMPLEMENT(SidebarFrame, FXPacker, NULL, 0)

long SidebarTree::onMouseWheel(FXObject* sender, FXSelector selector, void* pointer)
{
    FXEvent* event = static_cast<FXEvent*>(pointer);
    if (!(event->state & CONTROLMASK))
        return FXScrollArea::onVMouseWheel(sender, selector, pointer);
    if (getTarget())
    {
        const FXuint command = event->code > 0 ? DirPanel::ID_TREE_ZOOM_IN : DirPanel::ID_TREE_ZOOM_OUT;
        getTarget()->handle(this, FXSEL(SEL_COMMAND, command), NULL);
    }
    return 1;
}

static FXdouble linearColorComponent(FXuint component)
{
    const FXdouble value = component / 255.0;
    return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

static FXdouble colorLuminance(FXColor color)
{
    return 0.2126 * linearColorComponent(FXREDVAL(color)) +
           0.7152 * linearColorComponent(FXGREENVAL(color)) +
           0.0722 * linearColorComponent(FXBLUEVAL(color));
}

static FXColor mutedDeviceText(FXColor foreground, FXColor background)
{
    const FXdouble backLuminance = colorLuminance(background);
    // Keep readable contrast, including when the theme's selection colors are inverted.
    for (FXuint amount = 70; amount < 100; amount += 5)
    {
        FXColor muted = FXRGBA((FXREDVAL(foreground) * amount + FXREDVAL(background) * (100 - amount)) / 100,
                               (FXGREENVAL(foreground) * amount + FXGREENVAL(background) * (100 - amount)) / 100,
                               (FXBLUEVAL(foreground) * amount + FXBLUEVAL(background) * (100 - amount)) / 100,
                               FXALPHAVAL(foreground));
        const FXdouble textLuminance = colorLuminance(muted);
        const FXdouble contrast = (FXMAX(textLuminance, backLuminance) + 0.05) /
                                  (FXMIN(textLuminance, backLuminance) + 0.05);
        if (contrast >= 4.5) return muted;
    }
    return foreground;
}

namespace
{
std::map<std::pair<FXIcon*, FXint>, FXIcon*> sidebarScaledIcons;

FXIcon* sidebarIcon(const SidebarItem& item, const FXTreeList* list, FXbool open)
{
    FXIcon* source = open ? item.getOpenIcon() : item.getClosedIcon();
    if (!source) return NULL;
    const FXint size = xf_zoomiconsize(xf_toolbariconsize(list->getApp(), "treepaniconsize"),
                                       list->getApp()->reg().readIntEntry("SETTINGS", "tree_pan_zoom_step", 0));
    if (size <= 16) return source;
    const std::pair<FXIcon*, FXint> key(source, size);
    FXIcon*& scaled = sidebarScaledIcons[key];
    if (!scaled) scaled = xf_toolbaricon(list->getApp(), source, size);
    return scaled ? scaled : source;
}
}


void SidebarTree::clearIconCache()
{
    for (const auto& entry : sidebarScaledIcons) delete entry.second;
    sidebarScaledIcons.clear();
}


FXint SidebarTree::scaledIconCacheSize()
{
    return (FXint)sidebarScaledIcons.size();
}


static FXint sidebarIconWidth(const SidebarItem& item, const FXTreeList* list)
{
    const FXIcon* open = sidebarIcon(item, list, true);
    const FXIcon* closed = sidebarIcon(item, list, false);
    return FXMAX(open ? open->getWidth() : 0, closed ? closed->getWidth() : 0);
}

static FXint sidebarIconHeight(const SidebarItem& item, const FXTreeList* list)
{
    const FXIcon* open = sidebarIcon(item, list, true);
    const FXIcon* closed = sidebarIcon(item, list, false);
    return FXMAX(open ? open->getHeight() : 0, closed ? closed->getHeight() : 0);
}

static FXint sidebarBaseIconWidth(const SidebarItem& item)
{
    const FXIcon* open = item.getOpenIcon();
    const FXIcon* closed = item.getClosedIcon();
    return FXMAX(open ? open->getWidth() : 0, closed ? closed->getWidth() : 0);
}

static FXbool sidebarStackIcon(const SidebarItem& item, const FXTreeList* list)
{
    const FXint width = static_cast<const SidebarTree*>(list)->getWrapWidth();
    return width >= 64 && width < 120 && sidebarIconWidth(item, list) > 0;
}

static const FXint SIDEBAR_DEVICE_BUTTON_HEIGHT = 24;
static const FXint SIDEBAR_DEVICE_BUTTON_GAP = 6;
static const FXint SIDEBAR_MIN_DEVICE_LABEL_WIDTH = 64;

static std::vector<FXString> sidebarLines(const FXString& text, FXFont* font, FXint width)
{
    std::vector<FXString> lines;
    if (text.empty()) return lines;
    if (font->getTextWidth(text.text(), text.length()) <= width && text.find('\n') < 0)
    {
        lines.push_back(text);
        return lines;
    }

    FXint start = 0;
    while (start < text.length())
    {
        FXint end = start, breakAt = -1;
        while (end < text.length() && text[end] != '\n')
        {
            FXint next = text.inc(end);
            if (next <= end || next > text.length()) next = end + 1;
            if (font->getTextWidth(text.text() + start, next - start) > width && end > start) break;
            if (text[end] == ' ' || text[end] == '\t' || text[end] == '-' ||
                text[end] == '_' || text[end] == '/') breakAt = next;
            end = next;
        }
        FXint next = end;
        if (end < text.length() && text[end] == '\n') ++next;
        else if (end < text.length() && breakAt > start) end = next = breakAt;
        lines.push_back(text.mid(start, end - start));
        start = next;
    }
    if (text[text.length() - 1] == '\n') lines.push_back("");
    return lines;
}

static FXString sidebarLayoutText(const SidebarItem& item, const FXTreeList* list)
{
    FXString text = item.getText();
    const FXString suffix = _(" (unmounted)");
    if (item.isEnabled() &&
        ((item.kind == SidebarItem::DEVICE && item.deviceAction == SidebarItem::MOUNT_DEVICE) || item.muted) &&
        text.length() > suffix.length() && text.right(suffix.length()) == suffix &&
        mutedDeviceText(list->getTextColor(), list->getBackColor()) != list->getTextColor() &&
        mutedDeviceText(list->getSelTextColor(), list->getSelBackColor()) != list->getSelTextColor())
        text.trunc(text.length() - suffix.length());
    return text;
}

FXint SidebarItem::textWidth(const FXTreeList* list) const
{
    const SidebarTree* tree = static_cast<const SidebarTree*>(list);
    const FXint viewport = tree->getWrapWidth();
    if (viewport < 64) return 0x7fffffff;
    FXint right = viewport - 4;
    if (!separateDeviceButtons(list))
    {
        if (deviceAction != NO_ACTION) right = viewport - 54;
        else if (canEject) right = viewport - 30;
    }
    const FXint icon = sidebarIconWidth(*this, list);
    return FXMAX(1, right - x - 4 - (icon && !sidebarStackIcon(*this, list) ? icon + 4 : 0));
}

FXbool SidebarItem::separateDeviceButtons(const FXTreeList* list) const
{
    const FXint viewport = static_cast<const SidebarTree*>(list)->getWrapWidth();
    if (viewport < 64 || (deviceAction == NO_ACTION && !canEject)) return false;
    const FXint icon = sidebarIconWidth(*this, list);
    const FXint reserved = deviceAction != NO_ACTION ? 50 : 26;
    return viewport - 8 - x - (icon ? icon + 4 : 0) - reserved < SIDEBAR_MIN_DEVICE_LABEL_WIDTH;
}

FXbool SidebarItem::deviceButtonsContainY(const FXTreeList* list, FXint winY) const
{
    if (!separateDeviceButtons(list)) return true;
    const SidebarTree* tree = static_cast<const SidebarTree*>(list);
    const FXint localY = winY - y - tree->getYPosition();
    return localY >= getHeight(list) - SIDEBAR_DEVICE_BUTTON_HEIGHT - SIDEBAR_DEVICE_BUTTON_GAP &&
           localY < getHeight(list) - SIDEBAR_DEVICE_BUTTON_GAP;
}

const std::vector<FXString>& SidebarItem::wrappedLines(const FXTreeList* list) const
{
    FXFont* font = list->getFont();
    const FXint width = textWidth(list);
    const FXint fontHeight = font->getFontHeight();
    const FXString text = sidebarLayoutText(*this, list);
    const FXint fullWidth = font->getTextWidth(text.text(), text.length());
    if (width != cachedWidth || font != cachedFont || fontHeight != cachedFontHeight ||
        fullWidth != cachedTextWidth || text != cachedText)
    {
        cachedWidth = width;
        cachedFont = font;
        cachedFontHeight = fontHeight;
        cachedTextWidth = fullWidth;
        cachedText = text;
        cachedLines = sidebarLines(text, font, width);
    }
    return cachedLines;
}

FXint SidebarItem::getWidth(const FXTreeList* list) const
{
    const std::vector<FXString>& lines = wrappedLines(list);
    if (lines.size() <= 1 && cachedText == label && !sidebarStackIcon(*this, list))
        return FXTreeItem::getWidth(list) + sidebarIconWidth(*this, list) - sidebarBaseIconWidth(*this);
    FXint width = 0;
    for (const FXString& line : lines)
        width = FXMAX(width, list->getFont()->getTextWidth(line.text(), line.length()));
    const FXint icon = sidebarIconWidth(*this, list);
    if (sidebarStackIcon(*this, list)) return 8 + FXMAX(width, icon);
    return 8 + width + (icon ? icon + 4 : 0);
}

FXint SidebarItem::getHeight(const FXTreeList* list) const
{
    const std::vector<FXString>& lines = wrappedLines(list);
    FXint height = FXTreeItem::getHeight(list);
    height = FXMAX(height, sidebarIconHeight(*this, list) + 4);
    if (sidebarStackIcon(*this, list))
        height = FXMAX(height, sidebarIconHeight(*this, list) + 6 +
                              static_cast<FXint>(lines.size()) * list->getFont()->getFontHeight());
    else if (lines.size() > 1)
        height = FXMAX(height, 4 + static_cast<FXint>(lines.size()) * list->getFont()->getFontHeight());
    return height + (separateDeviceButtons(list) ? SIDEBAR_DEVICE_BUTTON_HEIGHT + SIDEBAR_DEVICE_BUTTON_GAP : 0);
}

static FXString sidebarDisplayText(const SidebarItem& item, const FXTreeList* list, FXColor& foreground)
{
    foreground = item.isSelected() ? list->getSelTextColor() : list->getTextColor();
    FXString text = item.getText();
    if (((item.kind == SidebarItem::DEVICE && item.deviceAction == SidebarItem::MOUNT_DEVICE) || item.muted) &&
        item.isEnabled())
    {
        const FXColor background = item.isSelected() ? list->getSelBackColor() : list->getBackColor();
        const FXColor muted = mutedDeviceText(foreground, background);
        const FXString suffix = _(" (unmounted)");
        if (muted != foreground && text.length() > suffix.length() && text.right(suffix.length()) == suffix)
            text.trunc(text.length() - suffix.length());
        foreground = muted;
    }
    else if (!item.isEnabled())
    {
        foreground = makeShadowColor(list->getBackColor());
    }
    return text;
}

static void drawUnmountedDevice(const SidebarItem& item, const FXTreeList* list, FXDC& dc,
                               FXint x, FXint y, FXint h)
{
    // Match FOX tree-item spacing while keeping the item enabled and clickable.
    FXint labelX = x + 2;
    FXIcon* image = sidebarIcon(item, list, item.isOpened());
    if (image)
    {
        dc.drawIcon(image, labelX, y + (h - image->getHeight()) / 2);
        labelX += image->getWidth() + 4;
    }
    if (item.getText().empty()) return;

    const FXColor background = item.isSelected() ? list->getSelBackColor() : list->getBackColor();
    const FXColor foreground = item.isSelected() ? list->getSelTextColor() : list->getTextColor();
    const FXColor muted = mutedDeviceText(foreground, background);
    // Dimming already shows the state; keep the "(unmounted)" suffix only if the theme cannot dim it.
    FXString label = item.getText();
    const FXString suffix = _(" (unmounted)");
    if (muted != foreground && label.length() > suffix.length() &&
        label.right(suffix.length()) == suffix)
        label.trunc(label.length() - suffix.length());
    FXFont* font = list->getFont();
    const FXint textWidth = font->getTextWidth(label.text(), label.length()) + 4;
    const FXint textHeight = font->getFontHeight() + 4;
    const FXint labelY = y + (h - textHeight) / 2;
    if (item.isSelected())
    {
        dc.setForeground(background);
        dc.fillRectangle(labelX, labelY, textWidth, textHeight);
    }
    if (item.hasFocus()) dc.drawFocusRectangle(labelX + 1, labelY + 1, textWidth - 2, textHeight - 2);
    dc.setForeground(muted);
    dc.drawText(labelX + 2, labelY + font->getFontAscent() + 2, label);
}

void SidebarItem::draw(const FXTreeList* list, FXDC& dc, FXint x, FXint y, FXint w, FXint h) const
{
    FXColor foreground;
    const FXString text = sidebarDisplayText(*this, list, foreground);
    const std::vector<FXString> lines = sidebarLines(text, list->getFont(), textWidth(list));
    const FXint contentHeight = h -
                                (separateDeviceButtons(list) ?
                                 SIDEBAR_DEVICE_BUTTON_HEIGHT + SIDEBAR_DEVICE_BUTTON_GAP : 0);
    const FXbool stacked = sidebarStackIcon(*this, list);
    if (lines.size() <= 1 && !stacked)
    {
        if (((kind == DEVICE && deviceAction == MOUNT_DEVICE) || muted) && isEnabled())
            drawUnmountedDevice(*this, list, dc, x, y, contentHeight);
        else
        {
            SidebarItem* item = const_cast<SidebarItem*>(this);
            FXIcon* originalOpen = item->openIcon;
            FXIcon* originalClosed = item->closedIcon;
            item->openIcon = sidebarIcon(*this, list, true);
            item->closedIcon = sidebarIcon(*this, list, false);
            FXTreeItem::draw(list, dc, x, y, w, contentHeight);
            item->openIcon = originalOpen;
            item->closedIcon = originalClosed;
        }
    }
    else
    {
        FXint labelX = x + 2;
        FXIcon* icon = sidebarIcon(*this, list, isOpened());
        if (icon)
        {
            dc.drawIcon(icon, labelX, stacked ? y + 2 : y + (contentHeight - icon->getHeight()) / 2);
            if (!stacked) labelX += icon->getWidth() + 4;
        }
        FXFont* font = list->getFont();
        FXint widest = 0;
        for (const FXString& line : lines)
            widest = FXMAX(widest, font->getTextWidth(line.text(), line.length()));
        const FXint textHeight = 4 + static_cast<FXint>(lines.size()) * font->getFontHeight();
        const FXint labelY = stacked ? y + sidebarIconHeight(*this, list) + 2 : y + (contentHeight - textHeight) / 2;
        if (isSelected())
        {
            dc.setForeground(list->getSelBackColor());
            dc.fillRectangle(labelX, labelY, widest + 4, textHeight);
        }
        if (hasFocus()) dc.drawFocusRectangle(labelX + 1, labelY + 1, widest + 2, textHeight - 2);
        dc.setForeground(foreground);
        for (size_t i = 0; i < lines.size(); ++i)
            dc.drawText(labelX + 2, labelY + 2 + font->getFontAscent() +
                        static_cast<FXint>(i) * font->getFontHeight(), lines[i]);
    }
    if (deviceAction != NO_ACTION || canEject)
    {
        const SidebarTree* tree = static_cast<const SidebarTree*>(list);
        const FXint buttonY = separateDeviceButtons(list) ? y + contentHeight : y;
        const FXint buttonHeight = separateDeviceButtons(list) ? SIDEBAR_DEVICE_BUTTON_HEIGHT : h;
        for (int button = 0; button < 2; ++button)
        {
            if (button == 0 ? deviceAction == NO_ACTION : !canEject) continue;
            FXint left = tree->deviceButtonLeft(button == 1);
            dc.setForeground(isSelected() ? list->getSelBackColor() : list->getBackColor());
            dc.fillRectangle(left, buttonY, 24, buttonHeight);
            const FXColor background = isSelected() ? list->getSelBackColor() : list->getBackColor();
            const DeviceSymbol symbol = button == 1 ? DEVICE_SYMBOL_EJECT :
                                        deviceAction == MOUNT_DEVICE ? DEVICE_SYMBOL_MOUNT : DEVICE_SYMBOL_UNMOUNT;
            const FXint size = FXMIN(16, buttonHeight - 4);
            drawDeviceSymbol(dc, list->getApp(), symbol, left + (24 - size) / 2,
                             buttonY + (buttonHeight - size) / 2, size,
                             background);
        }
    }
}

FXint SidebarItem::hitItem(const FXTreeList* list, FXint px, FXint py) const
{
    FXColor foreground;
    const FXString text = sidebarDisplayText(*this, list, foreground);
    const std::vector<FXString> lines = sidebarLines(text, list->getFont(), textWidth(list));
    const FXint height = getHeight(list) -
                         (separateDeviceButtons(list) ?
                          SIDEBAR_DEVICE_BUTTON_HEIGHT + SIDEBAR_DEVICE_BUTTON_GAP : 0);
    const FXbool stacked = sidebarStackIcon(*this, list);
    if (!stacked && !separateDeviceButtons(list) && lines.size() <= 1 && height == FXTreeItem::getHeight(list))
        return FXTreeItem::hitItem(list, px, py);
    const FXint iconWidth = sidebarIconWidth(*this, list);
    const FXint iconHeight = sidebarIconHeight(*this, list);
    const FXint iconTop = stacked ? 2 : (height - iconHeight) / 2;
    if (px >= 2 && px < 2 + iconWidth && py >= iconTop && py < iconTop + iconHeight) return 1;
    FXint widest = 0;
    for (const FXString& line : lines)
        widest = FXMAX(widest, list->getFont()->getTextWidth(line.text(), line.length()));
    const FXint textHeight = 4 + static_cast<FXint>(lines.size()) * list->getFont()->getFontHeight();
    const FXint left = 2 + (iconWidth && !stacked ? iconWidth + 4 : 0);
    const FXint top = stacked ? iconHeight + 2 : (height - textHeight) / 2;
    return !lines.empty() && px >= left && px < left + widest + 4 &&
           py >= top && py < top + textHeight ? 2 : 0;
}

FXint SidebarTree::deviceButtonLeft(FXbool eject) const
{
    return FXMAX(0, viewport_w - (eject ? 26 : 50));
}

SidebarItem* SidebarTree::deviceButtonAt(FXint x, FXint y) const
{
    SidebarItem* item = static_cast<SidebarItem*>(getItemAt(x, y));
    return deviceActionAt(x, y) != SidebarItem::NO_ACTION ? item : NULL;
}

SidebarItem::DeviceAction SidebarTree::deviceActionAt(FXint x, FXint y) const
{
    SidebarItem* item = static_cast<SidebarItem*>(getItemAt(x, y));
    if (!item || !item->deviceButtonsContainY(this, y)) return SidebarItem::NO_ACTION;
    if (item->canEject && x >= deviceButtonLeft() && x < deviceButtonLeft() + 24)
        return SidebarItem::EJECT_DEVICE;
    if (x >= deviceButtonLeft(false) && x < deviceButtonLeft(false) + 24)
        return item->deviceAction;
    return SidebarItem::NO_ACTION;
}

long SidebarTree::onDevicePress(FXObject* sender, FXSelector sel, void* ptr)
{
    FXEvent* event = static_cast<FXEvent*>(ptr);
    SidebarItem* item = deviceButtonAt(event->win_x, event->win_y);
    if (!item) return FXTreeList::onLeftBtnPress(sender, sel, ptr);
    pressedDevice = item->path;
    pressedAction = deviceActionAt(event->win_x, event->win_y);
    setFocus();
    grab();
    return 1;
}

long SidebarTree::onDeviceRelease(FXObject* sender, FXSelector sel, void* ptr)
{
    if (pressedDevice.empty()) return FXTreeList::onLeftBtnRelease(sender, sel, ptr);
    FXString path = pressedDevice;
    SidebarItem::DeviceAction action = pressedAction;
    pressedDevice.clear();
    pressedAction = SidebarItem::NO_ACTION;
    if (grabbed()) ungrab();
    getApp()->flush();
    FXEvent* event = static_cast<FXEvent*>(ptr);
    SidebarItem* item = deviceButtonAt(event->win_x, event->win_y);
    if (item && item->path == path && deviceActionAt(event->win_x, event->win_y) == action &&
        target && deviceActionSelector)
    {
        SidebarDeviceRequest request = {item, action};
        target->handle(this, FXSEL(SEL_COMMAND, deviceActionSelector), &request);
    }
    return 1;
}

SidebarTree::SidebarTree(FXComposite* parent, FXObject* target, FXSelector selector, FXuint opts) :
    FXTreeList(parent, target, selector, opts | TREELIST_BROWSESELECT | TREELIST_SHOWS_BOXES |
               TREELIST_ROOT_BOXES | TREELIST_SHOWS_LINES)
{
    dropEnable();
}

FXint SidebarTree::getContentHeight()
{
    return FXTreeList::getContentHeight() + clearance;
}

void SidebarTree::layout()
{
    if (layoutWidth != width)
    {
        layoutWidth = width;
        wrapWidth = width;
        FXTreeList::recalc();
    }
    for (int pass = 0; pass < 3; ++pass)
    {
        FXTreeList::layout();
        if (wrapWidth == viewport_w) break;
        wrapWidth = viewport_w;
        FXTreeList::recalc();
    }
}

void SidebarTree::setClearance(FXint value)
{
    if (clearance != value)
    {
        clearance = value;
        recalc();
    }
}

// Items with their own tooltip text (discovered servers) show it instead of their label
long SidebarTree::onQueryTip(FXObject* sender, FXSelector sel, void* ptr)
{
    if (FXWindow::onQueryTip(sender, sel, ptr))
    {
        return 1;
    }
    if ((flags & FLAG_TIP) && !(flags & FLAG_PRESSED))
    {
        FXint x, y;
        FXuint buttons;
        getCursorPosition(x, y, buttons);
        SidebarItem* item = static_cast<SidebarItem*>(getItemAt(x, y));
        if (item && deviceButtonAt(x, y))
        {
            SidebarItem::DeviceAction action = deviceActionAt(x, y);
            FXString tip = action == SidebarItem::EJECT_DEVICE ? _("Eject (Safely Remove)") :
                           action == SidebarItem::MOUNT_DEVICE ? _("Mount") : _("Unmount");
            sender->handle(this, FXSEL(SEL_COMMAND, ID_SETSTRINGVALUE), (void*)&tip);
            return 1;
        }
        if (item && !item->tip.empty())
        {
            FXString tip = item->tip;
            sender->handle(this, FXSEL(SEL_COMMAND, ID_SETSTRINGVALUE), (void*)&tip);
            return 1;
        }
    }
    return FXTreeList::onQueryTip(sender, sel, ptr);
}

long SidebarTree::onExpandItem(FXObject*, FXSelector, void* ptr)
{
    const FXlong started = FXThread::time();
    SidebarItem* item = static_cast<SidebarItem*>(ptr);
    if (item && item->kind == SidebarItem::DEVICE &&
        (item->path.left(5) == "/dev/" || item->deviceAction == SidebarItem::MOUNT_DEVICE)) return 1;
    if (grabbed())
    {
        // A slow filesystem must not keep the desktop's pointer grabbed.
        ungrab();
        getApp()->flush();
    }
    xf_setwaitcursor(getApp(), BEGIN_CURSOR);
    if (item && RemoteDirectory::handles(item->path))
    {
        RemoteDirectory::entries(getApp(), item->path, this, ID_REMOTE_CHANGED);
        item->loaded = true;
        onRemoteChanged(NULL, 0, NULL);
        xf_setwaitcursor(getApp(), END_CURSOR);
        return 1;
    }
    FXStat info;
    if (item && !item->path.empty() && item->kind != SidebarItem::SERVER && item->kind != SidebarItem::SERVICE &&
        (!item->loaded || (FXStat::statFile(item->path, info) && info.modified() != item->modified)))
    {
        FXDir directory;
        if (!directory.open(item->path))
        {
            xf_setwaitcursor(getApp(), END_CURSOR);
            MessageBox::error(this, BOX_OK, _("Error"), _("Can't open folder %s: %s"),
                              item->path.text(), strerror(errno));
            return 1;
        }
        while (item->getFirst())
        {
            removeItem(item->getFirst());
        }
        while (directory.next())
        {
            FXString name = directory.name();
            if (name.empty() || name[0] == '.')
            {
                continue;
            }
            FXString path = FXPath::absolute(item->path, name);
            if (FXStat::isDirectory(path))
            {
                SidebarItem* child = new SidebarItem(name, minifoldericon, SidebarItem::DIRECTORY, path);
                child->setHasItems(true);
                appendItem(item, child);
            }
        }
        directory.close();
        item->loaded = true;
        if (FXStat::statFile(item->path, info))
        {
            item->modified = info.modified();
        }
        sortChildItems(item);
        recalc();
    }
    xf_setwaitcursor(getApp(), END_CURSOR);
    const FXlong elapsed = FXThread::time() - started;
    if (item && elapsed >= 1000000000LL)
    {
        appLog(APP_LOG_FILE_OPERATIONS, "slow-sidebar-expansion",
               FXString("path=\"") + item->path + "\" elapsed_ms=" +
               FXStringVal((FXlong)(elapsed / 1000000)) + " children=" + FXStringVal(item->getNumChildren()));
    }
    return 1;
}

SidebarTree::~SidebarTree()
{
    RemoteDirectory::release(this);
    if (remoteBusy) xf_setwaitcursor(getApp(), END_CURSOR);
}

long SidebarTree::onCollapseItem(FXObject*, FXSelector, void* ptr)
{
    SidebarItem* item = static_cast<SidebarItem*>(ptr);
    if (item && !item->path.empty()) RemoteDirectory::release(this, item->path);
    if (item)
        for (FXTreeItem* child = item->getFirst(); child; child = child->getNext())
        {
            SidebarItem* directory = static_cast<SidebarItem*>(child);
            if (!directory->path.empty()) RemoteDirectory::release(this, directory->path);
        }
    if (remoteBusy && !RemoteDirectory::loading(this))
    {
        xf_setwaitcursor(getApp(), END_CURSOR);
        remoteBusy = false;
    }
    return 1;
}

long SidebarTree::onRemoteChanged(FXObject*, FXSelector, void*)
{
    FXbool busy = false;
    FXString failure;
    for (FXTreeItem* node = getFirstItem(); node; node = node->getBelow())
    {
        SidebarItem* item = static_cast<SidebarItem*>(node);
        if (!item->loaded || !item->isExpanded() || !RemoteDirectory::handles(item->path)) continue;
        const auto& rows = RemoteDirectory::entries(getApp(), item->path, this, ID_REMOTE_CHANGED);
        std::set<std::string> names;
        for (const auto& row : rows)
        {
            if (!S_ISDIR(row.info.st_mode) || row.name[0] == '.') continue;
            names.insert(row.name.text());
            FXTreeItem* child = item->getFirst();
            while (child && child->getText() != row.name) child = child->getNext();
            if (!child)
            {
                SidebarItem* added = new SidebarItem(row.name, minifoldericon, SidebarItem::DIRECTORY,
                                                     FXPath::absolute(item->path, row.name));
                added->setHasItems(true);
                appendItem(item, added);
            }
        }
        const FXbool pending = RemoteDirectory::loading(item->path);
        busy |= pending;
        FXString diagnostic = RemoteDirectory::error(item->path);
        if (!diagnostic.empty()) failure = diagnostic;
        if (!pending && diagnostic.empty())
        {
            for (FXTreeItem* child = item->getFirst(); child;)
            {
                FXTreeItem* next = child->getNext();
                if (names.find(child->getText().text()) == names.end()) removeItem(child);
                child = next;
            }
            item->setHasItems(item->getFirst() != NULL);
        }
        sortChildItems(item);
    }
    if (remoteBusy != busy)
    {
        xf_setwaitcursor(getApp(), busy ? BEGIN_CURSOR : END_CURSOR);
        remoteBusy = busy;
    }
    recalc();
    if (!busy && !failure.empty() && remoteError != failure)
    {
        remoteError = failure;
        MessageBox::error(this, BOX_OK, _("Error"), _("Remote folder loading failed: %s"), failure.text());
    }
    if (failure.empty()) remoteError.clear();
    return 1;
}
long SidebarTree::onDNDEnter(FXObject*, FXSelector, void*)
{
    tabType = getApp()->registerDragType(TABBUTTONS_DRAG_TYPE);
    uriType = getApp()->registerDragType("text/uri-list");
    return 1;
}

long SidebarTree::onDNDMotion(FXObject*, FXSelector, void* ptr)
{
    // Drop events carry window coordinates of the drag source, so locate the item from root coordinates
    FXEvent* event = static_cast<FXEvent*>(ptr);
    FXint x, y;
    getRoot()->translateCoordinatesTo(x, y, this, event->root_x, event->root_y);
    SidebarItem* item = static_cast<SidebarItem*>(getItemAt(x, y));
    while (item && item->getParent())
    {
        item = static_cast<SidebarItem*>(item->getParent());
    }
    if (bookmarks && item && item->key == "bookmarks" &&
        (offeredDNDType(FROM_DRAGNDROP, tabType) || offeredDNDType(FROM_DRAGNDROP, uriType)))
    {
        acceptDrop(DRAG_COPY);
        return 1;
    }
    acceptDrop(DRAG_REJECT);
    return 0;
}

long SidebarTree::onDNDDrop(FXObject*, FXSelector, void* ptr)
{
    if (!onDNDMotion(NULL, 0, ptr))
    {
        return 0;
    }
    FXuchar* data = NULL;
    FXuint length = 0;
    if (getDNDData(FROM_DRAGNDROP, tabType, data, length))
    {
        FXString path(reinterpret_cast<FXchar*>(data), length);
        FXFREE(&data);
        bookmarks->bookmarkFolder(path);
    }
    else if (getDNDData(FROM_DRAGNDROP, uriType, data, length))
    {
        FXString uris(reinterpret_cast<FXchar*>(data), length);
        FXFREE(&data);
        uris.substitute("\r", "");
        for (int i = 0; i <= uris.contains('\n'); ++i)
        {
            FXString uri = uris.section('\n', i);
            if (uri.left(7) == "file://")
            {
                bookmarks->bookmarkFolder(FXURL::decode(FXURL::fileFromURL(uri)));
            }
        }
    }
    else
    {
        return 0;
    }
    return 1;
}

SidebarFrame::SidebarFrame(FXComposite* parent) :
    FXPacker(parent, FRAME_NONE | LAYOUT_FILL_X | LAYOUT_FILL_Y, 0, 0, 0, 0, 0, 0, 0, 0) {}

FXint SidebarFrame::getDefaultWidth() { return 220; }
FXint SidebarFrame::getDefaultHeight() { return 300; }

// The preview overlay is sized so its image label can host the 512 px image ceiling plus
// the header row and frame padding, while the tree keeps a usable minimum height (T-03).
#define PREVIEW_OVERLAY_MAX   552
#define PREVIEW_TREE_MIN      120

void SidebarFrame::layout()
{
    if (content)
    {
        content->position(0, 0, width, height);
    }
    else if (tree)
    {
        tree->position(0, 0, width, height);
    }
    if (overlay && overlay->shown() && tree)
    {
        FXint overlayHeight = FXMIN(PREVIEW_OVERLAY_MAX, FXMAX(60, height - PREVIEW_TREE_MIN));
        FXScrollArea* active = (tabs && tabs->getCurrent() == 1) || !tree->getParent()->shown() ?
                               static_cast<FXScrollArea*>(directoryTree) : tree;
        FXint scrollbar = active && active->horizontalScrollBar()->shown() ?
                          active->horizontalScrollBar()->getHeight() : 0;
        FXint vertical = active && active->verticalScrollBar()->shown() ?
                        active->verticalScrollBar()->getWidth() : 0;
        overlay->position(3, FXMAX(0, height - scrollbar - overlayHeight - 3),
                          FXMAX(1, width - vertical - 6), overlayHeight);
        tree->setClearance(overlayHeight + 6);
        if (directoryTree)
        {
            directoryTree->setPreviewClearance(overlayHeight + 6);
        }
        overlay->raise();
    }
    else if (overlay && tree)
    {
        tree->setClearance(0);
        if (directoryTree)
        {
            directoryTree->setPreviewClearance(0);
        }
    }
    flags &= ~FLAG_DIRTY;
}


// mtab polling interval (ms)
#define MTAB_POLL_INTERVAL    1000

// Restart phone discovery if it stays silent this long (ms); it reports every 10 s
#ifndef USB_MONITOR_WATCHDOG
#define USB_MONITOR_WATCHDOG    35000
#endif


// Margin for places list height (in number of items)
#define PLACES_HEIGHT_MARGIN    2


// Obtain directory path from XDG directory name and user-dirs.dirs file contents
FXString getXDGDirPath(FXString xdgdirname, FXString contents)
{
    int pos1 = contents.find(xdgdirname) + xdgdirname.length() + 2;
    int pos2 = contents.find("\n", pos1) - 1;

    FXString xdgdirpath = contents.mid(pos1, pos2 - pos1);

    xdgdirpath.substitute("$HOME", FXSystem::getHomeDirectory());

    return xf_cleanpath(xdgdirpath);
}


// Map
FXDEFMAP(PlacesList) PlacesListMap[] =
{
    FXMAPFUNC(SEL_QUERY_TIP, 0, PlacesList::onQueryTip)
};


// Object implementation
FXIMPLEMENT(PlacesList, FXList, PlacesListMap, ARRAYNUMBER(PlacesListMap))


// Construct places list
PlacesList::PlacesList(FXWindow* owner, FXComposite* p, FXObject* tgt, FXSelector sel, FXColor listbackcolor,
                       FXColor listforecolor, FXuint opts, int x, int y, int w, int h) :
    FXList(p, tgt, sel, opts | LIST_SINGLESELECT, x, y, w, h)
{
    // Colors
    setTextColor(listforecolor);
    setBackColor(listbackcolor);

    // Dictionary of places
    places = new FXStringDict();

    FXString name, pathname;
    desktopDirectory = FXSystem::getHomeDirectory() + PATHSEPSTRING + "Desktop";

    // Number of displayed items
    FXuint num = 0;

    // Home directory
    name = _("Home");
    pathname = FXSystem::getHomeDirectory();
    places->insert(name.text(), pathname.text());
    FXList::appendItem(name, minifolderhomeicon);
    num++;

    // Read user-dir.dirs file
    FXString userdirsfile = FXSystem::getHomeDirectory() + PATHSEPSTRING + ".config/user-dirs.dirs";
    FILE* file = fopen(userdirsfile.text(), "r");

    if (file)  // File exists
    {
        FXString str;

        char* line = NULL;
        size_t len = 0;
        ssize_t nread;

        while ((nread = getline(&line, &len, file)) != -1)
        {
            str += line;
        }

        fclose(file);
        free(line);

        // Desktop directory
        FXString xdgdirname = "XDG_DESKTOP_DIR";
        pathname = getXDGDirPath(xdgdirname, str);
        if (str.find(xdgdirname + "=") >= 0 && !pathname.empty())
        {
            desktopDirectory = pathname;
        }

        if (pathname != FXSystem::getHomeDirectory())
        {
            name = _("Desktop");
            places->insert(name.text(), pathname.text());
            FXList::appendItem(name, minidesktopicon);
            num++;
        }

        // Downloads directory
        xdgdirname = "XDG_DOWNLOAD_DIR";
        pathname = getXDGDirPath(xdgdirname, str);

        if (pathname != FXSystem::getHomeDirectory())
        {
            name = _("Downloads");
            places->insert(name.text(), pathname.text());
            FXList::appendItem(name, minifolderdownloadicon);
            num++;
        }

        // Documents directory
        xdgdirname = "XDG_DOCUMENTS_DIR";
        pathname = getXDGDirPath(xdgdirname, str);

        if (pathname != FXSystem::getHomeDirectory())
        {
            name = _("Documents");
            places->insert(name.text(), pathname.text());
            FXList::appendItem(name, minifolderdocumentsicon);
            num++;
        }

        // Music directory
        xdgdirname = "XDG_MUSIC_DIR";
        pathname = getXDGDirPath(xdgdirname, str);

        if (pathname != FXSystem::getHomeDirectory())
        {
            name = _("Music");
            places->insert(name.text(), pathname.text());
            FXList::appendItem(name, minifoldermusicicon);
            num++;
        }

        // Images directory
        xdgdirname = "XDG_PICTURES_DIR";
        pathname = getXDGDirPath(xdgdirname, str);

        if (pathname != FXSystem::getHomeDirectory())
        {
            name = _("Images");
            places->insert(name.text(), pathname.text());
            FXList::appendItem(name, minifolderimagesicon);
            num++;
        }

        // Videos directory
        xdgdirname = "XDG_VIDEOS_DIR";
        pathname = getXDGDirPath(xdgdirname, str);

        if (pathname != FXSystem::getHomeDirectory())
        {
            name = _("Videos");
            places->insert(name.text(), pathname.text());
            FXList::appendItem(name, minifoldervideosicon);
            num++;
        }
    }

    // Trash
    name = _("Trash can");
    pathname = xf_trashdatahome() + PATHSEPSTRING TRASHFILESPATH;
    places->insert(name.text(), pathname.text());
    FXList::appendItem(name, minideleteicon);
    num++;

    // Resize list to the number of items (including a margin)
    FXList::setNumVisible(num + PLACES_HEIGHT_MARGIN);
}


// Create X window
void PlacesList::create()
{
    FXList::create();
}


// Destructor
PlacesList::~PlacesList()
{
    delete places;
}


// Select item from key and set it current
void PlacesList::setPlace(FXString& key)
{
    for (int i = 0; i < getNumItems(); i++)
    {
        if (getItemText(i) == key)
        {
            selectItem(i);
            setCurrentItem(i);
            break;
        }
    }
}


// Display bookmark location tooltip
long PlacesList::onQueryTip(FXObject* sender, FXSelector, void* ptr)
{
    int x, y;
    FXuint state;

    getCursorPosition(x, y, state);
    int index = getItemAt(x, y);

    if (index != -1)
    {
        FXString key = getItemText(index);
        FXString tip = getItemPathname(key);

        sender->handle(this, FXSEL(SEL_COMMAND, ID_SETSTRINGVALUE), (void*)&tip);

        return 1;
    }

    return 0;
}



// Map
FXDEFMAP(MountsList) MountsListMap[] =
{
#if defined(linux)
    FXMAPFUNC(SEL_TIMEOUT, MountsList::ID_MOUNTS_REFRESH, MountsList::onMountsRefresh),
    FXMAPFUNC(SEL_CHORE, MountsList::ID_MOUNTS_REFRESH, MountsList::onMountsRefresh),
    FXMAPFUNC(SEL_IO_READ, MountsList::ID_USB_READ, MountsList::onUsbRead),
    FXMAPFUNC(SEL_TIMEOUT, MountsList::ID_USB_RESTART, MountsList::onUsbRestart),
    FXMAPFUNC(SEL_TIMEOUT, MountsList::ID_USB_WATCHDOG, MountsList::onUsbWatchdog),
#endif
    FXMAPFUNC(SEL_QUERY_TIP, 0, MountsList::onQueryTip)
};


// Object implementation
FXIMPLEMENT(MountsList, FXList, MountsListMap, ARRAYNUMBER(MountsListMap))


// Construct mount points list
MountsList::MountsList(FXWindow* owner, FXComposite* p, FXObject* tgt, FXSelector sel, FXColor listbackcolor,
                       FXColor listforecolor, FXuint opts, int x, int y, int w, int h) :
    FXList(p, tgt, sel, opts | LIST_SINGLESELECT, x, y, w, h)
{
    // Colors
    setTextColor(listforecolor);
    setBackColor(listbackcolor);

    // Dictionary of mount points
    mounts = new FXStringDict();

    // Devices are first scanned once the window is idle: lsblk must not delay startup
}


// Create X window
void MountsList::create()
{
#if defined(linux)
    getApp()->addChore(this, ID_MOUNTS_REFRESH);
    startUsbMonitor();
#endif
    FXList::create();
}


// Destructor
MountsList::~MountsList()
{
#if defined(linux)
    getApp()->removeChore(this, ID_MOUNTS_REFRESH);
    getApp()->removeTimeout(this, ID_MOUNTS_REFRESH);
    getApp()->removeTimeout(this, ID_USB_RESTART);
    getApp()->removeTimeout(this, ID_USB_WATCHDOG);
    stopUsbMonitor();
#endif
    delete mounts;
}


// Select item from key and set it current
void MountsList::setMount(FXString& key)
{
    for (int i = 0; i < getNumItems(); i++)
    {
        if (getItemText(i) == key)
        {
            selectItem(i);
            setCurrentItem(i);
            break;
        }
    }
}


#if defined(linux)

void MountsList::startUsbMonitor()
{
    if (usbFd >= 0) return;
    int pipefd[2];
    if (pipe2(pipefd, O_CLOEXEC) != 0)
    {
        appLog(APP_LOG_ERRORS, "usb-monitor-start-failed", strerror(errno));
        setUsbStatus(FXString(_("Unable to start device discovery: ")) + strerror(errno));
        getApp()->addTimeout(this, ID_USB_RESTART, 10000);
        return;
    }
    char executable[4096];
    ssize_t length = readlink("/proc/self/exe", executable, sizeof(executable) - 1);
    FXString helper = "swordfish-network";
    if (length > 0)
    {
        executable[length] = '\0';
        helper = FXPath::directory(executable) + "/swordfish-network";
    }
    FXString command = "exec " + xf_hostcommand(xf_quote(helper) + " --usb-monitor");
    const pid_t parent = getpid();
    usbPid = fork();
    if (usbPid == 0)
    {
        ::close(pipefd[0]);
        if (prctl(PR_SET_PDEATHSIG, SIGTERM) != 0 || getppid() != parent) _exit(126);
        if (dup2(pipefd[1], STDOUT_FILENO) < 0) _exit(126);
        ::close(pipefd[1]);
        execl("/bin/sh", "sh", "-c", command.text(), static_cast<char*>(NULL));
        _exit(127);
    }
    ::close(pipefd[1]);
    if (usbPid < 0)
    {
        appLog(APP_LOG_ERRORS, "usb-monitor-start-failed", strerror(errno));
        setUsbStatus(FXString(_("Unable to start device discovery: ")) + strerror(errno));
        ::close(pipefd[0]);
        getApp()->addTimeout(this, ID_USB_RESTART, 10000);
        return;
    }
    usbFd = pipefd[0];
    getApp()->addInput(usbFd, INPUT_READ, this, ID_USB_READ);
    getApp()->addTimeout(this, ID_USB_WATCHDOG, USB_MONITOR_WATCHDOG);
}

void MountsList::stopUsbMonitor()
{
    getApp()->removeTimeout(this, ID_USB_WATCHDOG);
    if (usbFd >= 0)
    {
        getApp()->removeInput(usbFd, INPUT_READ);
        ::close(usbFd);
        usbFd = -1;
    }
    if (usbPid > 0)
    {
        pid_t result = waitpid(usbPid, NULL, WNOHANG);
        if (result == 0 && kill(usbPid, SIGTERM) != 0 && errno != ESRCH)
            appLog(APP_LOG_ERRORS, "usb-monitor-stop-failed", strerror(errno));
        else if (result < 0 && errno != ECHILD)
            appLog(APP_LOG_ERRORS, "usb-monitor-stop-failed", strerror(errno));
        usbPid = -1;
    }
    usbBuffer.clear();
    pendingUsbVolumes.clear();
    pendingMountedUsbVolumes.clear();
    pendingUsbStatus.clear();
    usbSnapshotInvalid = false;
}

void MountsList::setUsbStatus(const FXString& status)
{
    usbStatus = status;
}

long MountsList::onUsbRestart(FXObject*, FXSelector, void*)
{
    startUsbMonitor();
    return 1;
}

// The helper reports at least every 10 s; silence means it is stuck, so restart it.
// The last known devices stay listed meanwhile.
long MountsList::onUsbWatchdog(FXObject*, FXSelector, void*)
{
    appLog(APP_LOG_ERRORS, "usb-monitor-unresponsive", "restarting device discovery");
    stopUsbMonitor();
    startUsbMonitor();
    return 1;
}

long MountsList::onUsbRead(FXObject*, FXSelector, void*)
{
    char buffer[4096];
    ssize_t count = read(usbFd, buffer, sizeof(buffer));
    if (count <= 0)
    {
        if (count < 0 && errno == EINTR) return 1;
        appLog(APP_LOG_ERRORS, "usb-monitor-stopped", count < 0 ? strerror(errno) : "unexpected end of output");
        setUsbStatus(_("Device discovery stopped; retrying."));
        stopUsbMonitor();
        getApp()->addTimeout(this, ID_USB_RESTART, 10000);
        return 1;
    }
    usbBuffer.append(buffer, count);
    if (usbBuffer.length() > 65536)
    {
        appLog(APP_LOG_ERRORS, "usb-monitor-invalid-output", "record too long");
        setUsbStatus(_("Device discovery returned invalid data; retrying."));
        stopUsbMonitor();
        getApp()->addTimeout(this, ID_USB_RESTART, 10000);
        return 1;
    }
    FXint newline;
    while ((newline = usbBuffer.find('\n')) >= 0)
    {
        FXString line = usbBuffer.left(newline);
        usbBuffer = usbBuffer.mid(newline + 1, usbBuffer.length());
        if (line == "DONE")
        {
            getApp()->addTimeout(this, ID_USB_WATCHDOG, USB_MONITOR_WATCHDOG);
            setUsbStatus(pendingUsbStatus);
            pendingUsbStatus.clear();
            if (!usbSnapshotInvalid &&
                (usbVolumes != pendingUsbVolumes || mountedUsbVolumes != pendingMountedUsbVolumes))
            {
                usbVolumes.swap(pendingUsbVolumes);
                mountedUsbVolumes.swap(pendingMountedUsbVolumes);
                scan();
            }
            pendingUsbVolumes.clear();
            pendingMountedUsbVolumes.clear();
            usbSnapshotInvalid = false;
        }
        else if (line.left(7) == "STATUS\t")
        {
            FXString message = line.mid(7, line.length());
            appLog(APP_LOG_ERRORS, "usb-monitor-status", message);
            if (!pendingUsbStatus.empty()) pendingUsbStatus += "\n";
            pendingUsbStatus += message;
        }
        else if (line.left(6) == "ERROR\t")
        {
            appLog(APP_LOG_ERRORS, "usb-monitor-error", line.mid(6, line.length()));
            if (!pendingUsbStatus.empty()) pendingUsbStatus += "\n";
            pendingUsbStatus += line.mid(6, line.length());
            usbSnapshotInvalid = true;
        }
        else if (line.left(7) == "DEVICE\t" && (line.contains('\t') == 3 || line.contains('\t') == 4))
        {
            gsize nameLength = 0, uriLength = 0, pathLength = 0;
            guchar* name = g_base64_decode(line.section('\t', 1).text(), &nameLength);
            guchar* uri = g_base64_decode(line.section('\t', 2).text(), &uriLength);
            guchar* path = g_base64_decode(line.section('\t', 4).text(), &pathLength);
            FXString label(reinterpret_cast<char*>(name), nameLength);
            FXString location(reinterpret_cast<char*>(uri), uriLength);
            FXString localpath(reinterpret_cast<char*>(path), pathLength);
            // Only a GVFS FUSE folder can be browsed; anything else means "mounted, not reachable".
            if (strlen(localpath.text()) != pathLength || xf_gvfsmount(localpath) != localpath)
                localpath.clear();
            if (!label.empty() && (location.left(6) == "mtp://" || location.left(6) == "afc://") &&
                strlen(label.text()) == nameLength && strlen(location.text()) == uriLength)
            {
                pendingUsbVolumes[location] = label;
                if (line.section('\t', 3) == "mounted")
                    pendingMountedUsbVolumes[location] = localpath;
                else if (line.section('\t', 3) != "unmounted")
                {
                    if (!pendingUsbStatus.empty()) pendingUsbStatus += "\n";
                    pendingUsbStatus += _("Device monitor returned invalid data; previous results were retained.");
                    usbSnapshotInvalid = true;
                }
            }
            else
            {
                appLog(APP_LOG_ERRORS, "usb-monitor-invalid-output", line);
                if (!pendingUsbStatus.empty()) pendingUsbStatus += "\n";
                pendingUsbStatus += _("Device monitor returned invalid data; previous results were retained.");
                usbSnapshotInvalid = true;
            }
            g_free(name);
            g_free(uri);
            g_free(path);
        }
        else
        {
            appLog(APP_LOG_ERRORS, "usb-monitor-invalid-output", line);
            if (!pendingUsbStatus.empty()) pendingUsbStatus += "\n";
            pendingUsbStatus += _("Device monitor returned invalid data; previous results were retained.");
            usbSnapshotInvalid = true;
        }
    }
    return 1;
}

// Names in a directory, concatenated (cheap change detection)
static FXString directoryNames(const FXString& path)
{
    FXString names;
    DIR* dirp = opendir(path.text());
    if (dirp)
    {
        struct dirent* dp;
        while ((dp = readdir(dirp)) != NULL)
        {
            names += dp->d_name;
            names += "\n";
        }
        closedir(dirp);
    }
    return names;
}


FXString MountsList::gvfsMounts()
{
    return directoryNames("/run/user/" + FXStringVal(FXSystem::user()) + "/gvfs");
}


FXString MountsList::blockDevices()
{
    return directoryNames("/sys/class/block") + "\n" + directoryNames("/dev") +
           "\n" + directoryNames("/dev/mapper");
}


// Add a row, keeping labels unique because they are the dictionary keys
void MountsList::addMount(FXString name, const FXString& pathname, FXIcon* icon)
{
    if (mounts->find(name.text()))
    {
        name += " (" + FXPath::name(pathname) + ")";
    }
    FXString base = name;
    for (FXint number = 2; mounts->find(name.text()); ++number)
        name = base + " " + FXStringVal(number);
    mounts->insert(name.text(), pathname.text());
    FXList::appendItem(name, icon);
}


// Rebuild the list from mtab, unmounted drives and GVFS mounts
void MountsList::scan()
{
    // Labels are not unique keys: remove every old row, including duplicates.
    clearItems();
    mounts->clear();
    mountedRemotes.clear();

    struct mntent* mnt;
    std::set<FXString> mountedDevices;
    FILE* mtab = setmntent(MTAB_PATH, "r");
    if (mtab)
    {
        while ((mnt = getmntent(mtab)))
        {
            if (strncmp(mnt->mnt_fsname, "/dev/", 5) == 0)
                mountedDevices.insert(xf_realpath(mnt->mnt_fsname));
            // Filter out some file systems
            if (!xf_keepmount(mnt->mnt_dir, mnt->mnt_fsname))
            {
                continue;
            }
            FXString pathname = mnt->mnt_dir;

            // Root file system
            if (pathname == ROOTDIR)
            {
                addMount(_("File system"), pathname, miniharddriveicon);
            }
            else if (strncmp(mnt->mnt_type, "cifs", 4) == 0 || strncmp(mnt->mnt_type, "nfs", 3) == 0)
            {
                addMount(pathname, pathname, mininetdriveicon);
            }
            else if (pathname.left(7) == "/media/" || pathname.left(11) == "/run/media/")
            {
                // Desktop mounts are named after their volume, like other file managers
                if (strncmp(mnt->mnt_fsname, "/dev/", 5) == 0)
                {
                    knownDevices.insert(mnt->mnt_fsname, FXPath::name(pathname).text());
                }
                addMount(FXPath::name(pathname), pathname,
                         strncmp(mnt->mnt_type, "iso", 3) == 0 ? minicdromicon : miniremovabledeviceicon);
            }
        }
        endmntent(mtab);
    }

    // Plugged-in drives that are not mounted, plus any drive mounted earlier in this session.
    // Their path is the device node; activating them mounts them.
    vector_FXString volumes;
    if (xf_unmountedvolumes(volumes))
        previousVolumes = volumes;
    else
        volumes = previousVolumes;
    for (FXuint i = 0; i < volumes.size(); i++)
    {
        FXString device = volumes[i].section('\t', 0);
        if (mountedDevices.find(xf_realpath(device)) != mountedDevices.end()) continue;
        struct stat info;
        if (stat(device.text(), &info) < 0)
        {
            if (errno == ENOENT) continue;
            appLog(APP_LOG_ERRORS, "device-node-inspection-failed", device + ": " + strerror(errno));
        }
        FXString label = volumes[i].section('\t', 1);
        const char* previousLabel = knownDevices.find(device.text());
        if (volumes[i].section('\t', 3).empty() && !previousLabel) continue;
        if (label.empty() && previousLabel) label = previousLabel;
        addMount(label.empty() ? FXPath::name(device) : label, device, miniremovabledeviceicon);
    }

    // GVFS mount points
    std::map<FXString, FXString> portableMounts;    // GVFS folder -> device URI
    FXString gvfspath = "/run/user/" + FXStringVal(FXSystem::user()) + "/gvfs";
    DIR* dirp = opendir(gvfspath.text());
    if (dirp)
    {
        struct dirent* dp;
        while ((dp = readdir(dirp)) != NULL)
        {
            FXString gvfsname = dp->d_name;
            FXString mounttype = gvfsname.before(':');
            FXString pathname = gvfspath + PATHSEPSTRING + gvfsname;

            // Samba share
            if (mounttype == "smb-share")
            {
                addMount(RemoteDirectory::mountLabel(gvfsname), pathname, mininetdriveicon);
            }

            // SSH, FTP and WebDAV mounts
            if (mounttype == "sftp" || mounttype == "ftp" || mounttype == "ftps" || mounttype == "dav" ||
                mounttype == "davs")
            {
                addMount(RemoteDirectory::mountLabel(gvfsname), pathname, mininetdriveicon);
            }
            if (!xf_gvfsmounturi(pathname).empty() && mounttype != "mtp" && mounttype != "afc")
            {
                knownRemotes[pathname] = RemoteDirectory::mountLabel(gvfsname);
                mountedRemotes.insert(pathname);
            }

            // MTP device
            if (mounttype == "mtp" || mounttype == "afc")
            {
                portableMounts[pathname] = xf_gvfsmounturi(pathname);
            }
        }
        closedir(dirp);
    }

    // A phone keeps one row while it is plugged in: its GVFS folder when that can be browsed,
    // otherwise its device URI, shown dimmed and mountable. Hiding it while mounted made it
    // vanish whenever the GVFS folder was missing or the state was out of date.
    for (const auto& device : usbVolumes)
    {
        FXString pathname;
        auto mounted = mountedUsbVolumes.find(device.first);
        if (mounted != mountedUsbVolumes.end() && portableMounts.find(mounted->second) != portableMounts.end())
            pathname = mounted->second;
        for (auto entry = portableMounts.begin(); pathname.empty() && entry != portableMounts.end(); ++entry)
            if (entry->second == device.first) pathname = entry->first;
        if (!pathname.empty()) portableMounts.erase(pathname);
        addMount(device.second, pathname.empty() ? device.first : pathname, miniremovabledeviceicon);
    }
    for (const auto& entry : portableMounts)
    {
        FXString mounttype = FXPath::name(entry.first).before(':');
        addMount(mounttype == "afc" ? _("iOS device") : _("MTP device"), entry.first, miniremovabledeviceicon);
    }
    for (const auto& remote : knownRemotes)
    {
        if (mountedRemotes.find(remote.first) == mountedRemotes.end())
            addMount(remote.second, remote.first, mininetdriveicon);
    }
}

FXbool MountsList::disconnected(const FXString& path) const
{
    // Phone rows that use the device URI are never browsable: activating them mounts the phone
    if (usbVolumes.find(path) != usbVolumes.end()) return true;
    return knownRemotes.find(path) != knownRemotes.end() &&
           mountedRemotes.find(path) == mountedRemotes.end();
}

void MountsList::forgetRemote(const FXString& path)
{
    knownRemotes.erase(path);
    mountedRemotes.erase(path);
    scan();
    invalidate();
}


// Refresh mount points
long MountsList::onMountsRefresh(FXObject* sender, FXSelector, void* ptr)
{
    FXulong hash = xf_hashfile(MTAB_PATH);
    FXString blocks = blockDevices();
    FXString gvfsmounts = gvfsMounts();

    // Mount points, plugged-in drives or GVFS mounts have changed
    if (hash != hash_prev || blocks != blocks_prev || gvfsmounts != gvfsmounts_prev)
    {
        hash_prev = hash;
        blocks_prev = blocks;
        gvfsmounts_prev = gvfsmounts;
        scan();
    }

    // Restart timer
    getApp()->addTimeout(this, ID_MOUNTS_REFRESH, MTAB_POLL_INTERVAL);

    return 1;
}


// Force a rescan on the next timer tick (after mounting or ejecting)
void MountsList::invalidate()
{
    hash_prev = 0;
    blocks_prev.clear();
}

#endif


// Display bookmark location tooltip
long MountsList::onQueryTip(FXObject* sender, FXSelector, void* ptr)
{
    int x, y;
    FXuint state;

    getCursorPosition(x, y, state);
    int index = getItemAt(x, y);

    if (index != -1)
    {
        FXString key = getItemText(index);
        FXString tip = getItemPathname(key);

        sender->handle(this, FXSEL(SEL_COMMAND, ID_SETSTRINGVALUE), (void*)&tip);

        return 1;
    }

    return 0;
}


// Map
FXDEFMAP(BookmarksList) BookmarksListMap[] =
{
    FXMAPFUNC(SEL_QUERY_TIP, 0, BookmarksList::onQueryTip),
    FXMAPFUNC(SEL_DND_ENTER, 0, BookmarksList::onDNDEnter),
    FXMAPFUNC(SEL_DND_MOTION, 0, BookmarksList::onDNDMotion),
    FXMAPFUNC(SEL_DND_DROP, 0, BookmarksList::onDNDDrop),
};


// Object implementation
FXIMPLEMENT(BookmarksList, FXList, BookmarksListMap, ARRAYNUMBER(BookmarksListMap))

FXString BookmarksList::portableBookmarkData(const FXString& data)
{
    const char* portable = getenv("SWORDFISH_PORTABLE_DATA");
    if (!portable || !*portable || data.contains(';') != 2) return data;
    FXString name = data.before(';', 1);
    FXString path = data.rbefore(';', 1).after(';', 1);
    FXString icon = data.after(';', 2);
    return name + ";" + xf_portablepathreference(xf_resolveportablepath(path)) + ";" +
           xf_portablepathreference(xf_resolveportablepath(icon, true), true);
}


// Construct bookmarks list
BookmarksList::BookmarksList(FXWindow* owner, FXComposite* p, FXObject* tgt, FXSelector sel, FXColor listbackcolor,
                             FXColor listforecolor, FXuint opts, int x, int y, int w, int h) :
    FXList(p, tgt, sel, opts | LIST_SINGLESELECT, x, y, w, h)
{
    // Fractional scaling factor
    FXint res = getApp()->reg().readUnsignedEntry("SETTINGS", "screenres", 100);
    scalefrac = FXMAX(1.0, res / 100.0);

    // Colors
    setTextColor(listforecolor);
    setBackColor(listbackcolor);

    // Tabs and folders can be dropped to bookmark them
    dropEnable();

    // Read bookmark keys from registry
    if (getApp()->reg().readStringEntry("BOOKMARKS", "bookmark0", NULL))
    {
        associations = new FileDict(getApp());

        FXuint i = 0;
        while (1)
        {
            FXString regkey = "bookmark" + FXStringVal(i);
            FXString data = getApp()->reg().readStringEntry("BOOKMARKS", regkey.text(), NULL);

            if (data != "")
            {
                FXString normalized = portableBookmarkData(data);
                if (normalized != data)
                {
                    data = normalized;
                    getApp()->reg().writeStringEntry("BOOKMARKS", regkey.text(), data.text());
                }
                FXString name = getBookmarkName(data);
                FXString iconpathname = getBookmarkIconPathname(data);

                // Append to vector
                bookmarks.push_back(data);

                // Append to list
                if (iconpathname == "" || !xf_existfile(iconpathname))
                {
                    FXList::appendItem(name, minibookmarkicon);   // Default icon
                }
                else
                {
                    FXIcon* icon = xf_loadiconfile(getApp(), FXPath::directory(iconpathname),
                                                FXPath::name(iconpathname), scalefrac, this->getBackColor());
                    if (icon)
                    {
                        icon->create();
                    }

                    FXList::appendItem(name, icon);  // Dedicated icon
                }

                i++;
            }
            else
            {
                break;
            }
        }

        nbBookmarks = bookmarks.size();
    }

    // Check if there are legacy bookmarks
    FXbool legacy_bookmarks = getApp()->reg().readUnsignedEntry("OPTIONS", "legacy_bookmarks", true);
    if (legacy_bookmarks && getApp()->reg().readStringEntry("bookmarks", "BOOKMARK1", NULL))
    {
        FXuint i = 1;
        FXuint j = bookmarks.size();
        while (1)
        {
            FXString regkey = "BOOKMARK" + FXStringVal(i);
            FXString pathname = getApp()->reg().readStringEntry("bookmarks", regkey.text(), NULL);

            if (pathname != "")
            {
                // Append bookmark to vector if directory exists
                FXString resolved = xf_resolveportablepath(pathname);
                if (xf_existfile(resolved))
                {
                    // Append to vector
                    FXString data = pathname + ";" + xf_portablepathreference(resolved) + ";";
                    bookmarks.push_back(data);

                    // Append to list with default icon
                    FXList::appendItem(pathname, minibookmarkicon);

                    // Add registry key
                    regkey = "bookmark" + FXStringVal(j);
                    getApp()->reg().writeStringEntry("BOOKMARKS", regkey.text(), data.text());

                    j++;
                }

                i++;
            }
            else
            {
                break;
            }
        }

        nbBookmarks = bookmarks.size();

        // Remove legacy bookmarks section
        getApp()->reg().deleteSection("bookmarks");
    }

    if (legacy_bookmarks)
    {
        getApp()->reg().writeUnsignedEntry("OPTIONS", "legacy_bookmarks", false);
        getApp()->reg().write();
    }
}


// Create X window
void BookmarksList::create()
{
    FXList::create();
}


// Destructor
BookmarksList::~BookmarksList()
{
    if (associations)
    {
        delete associations;
    }
}


// Select item from key and set it current
void BookmarksList::setBookmark(FXString& key)
{
    for (int i = 0; i < getNumItems(); i++)
    {
        if (getItemText(i) == key)
        {
            selectItem(i);
            setCurrentItem(i);
            break;
        }
    }
}


// Modify bookmark (name or icon)
// Return 1 if success else return 0
int BookmarksList::modifyBookmark(FXString& oldname, FXString& newname, FXString& oldiconpathname,
                                  FXString& newiconpathname, FXString& pathname)
{
    // Check new name
    if (newname == "" || (newname == oldname && newiconpathname == oldiconpathname))
    {
        return 0;
    }

    if (newname.contains(';'))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Bookmark name must not contain the character ';'"));
        return 0;
    }

    if (newiconpathname.contains(';'))
    {
        MessageBox::error(this, BOX_OK, _("Error"), _("Bookmark icon path name must not contain the character ';'"));
        return 0;
    }

    // Bookmark position
    FXuint index = FXList::getCurrentItem();

    // Check if an item with the same name already exists
    for (FXuint i = 0; i < nbBookmarks; i++)
    {
        if ((getBookmarkName(i) == newname) && (i != index))
        {
            MessageBox::error(this, BOX_OK, _("Error"), _("Bookmark %s already exists"), newname.text());
            return 0;
        }
    }

    // Modify bookmark
    FXString bookmarkPath = xf_portablepathreference(getBookmarkPathname(index));
    if (newiconpathname == "" || !xf_existfile(newiconpathname))
    {
        FXList::setItem(index, newname, minibookmarkicon);   // Default icon
        bookmarks[index] = newname + ";" + bookmarkPath + ";" + "";
    }
    else
    {
        FXIcon* icon = xf_loadiconfile(getApp(), FXPath::directory(newiconpathname),
                                    FXPath::name(newiconpathname), scalefrac, this->getBackColor());
        if (icon)
        {
            icon->create();
        }

        FXList::setItem(index, newname, icon);   // Dedicated icon

        bookmarks[index] = newname + ";" + bookmarkPath + ";" + xf_portablepathreference(newiconpathname);
    }

    // Write registry key
    FXString regkey = "bookmark" + FXStringVal(index);
    getApp()->reg().writeStringEntry("BOOKMARKS", regkey.text(), bookmarks[index].text());

    if (oldname != newname)
    {
        FXString oldsection = bookmarkColumnSection(oldname);
        if (getApp()->reg().existingEntry(oldsection.text(), "column_mode"))
        {
            FileList::ColumnSizing sizing = FileList::loadColumnSizing(getApp()->reg(), oldsection.text(), "",
                                                                      FileList::ColumnSizing());
            FileList::saveColumnSizing(getApp()->reg(), bookmarkColumnSection(newname).text(), "", sizing);
            getApp()->reg().deleteSection(oldsection.text());
        }
    }
    // Update registry
    getApp()->reg().write();

    return 1;
}


// Append bookmark
// Return 1 if success else return 0
int BookmarksList::appendBookmark(FXString& name, FXString& pathname, FXString& iconpathname,
                                  const FileList::ColumnSizing* sizing)
{
    // Check name
    if (name == "")
    {
        return 0;
    }
    else
    {
        for (FXuint i = 0; i < nbBookmarks; i++)
        {
            if (getBookmarkName(i) == name)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Bookmark %s already exists"), name.text());
                return 0;
            }

            if (getBookmarkPathname(i) == pathname)
            {
                MessageBox::error(this, BOX_OK, _("Error"), _("Bookmark location %s already exists"), pathname.text());
                return 0;
            }
        }
    }

    // Append bookmark
    appendItem(name, pathname, iconpathname);
    FileList::ColumnSizing snapshot;
    if (sizing) snapshot = *sizing;
    else if (XFileExplorer* explorer = dynamic_cast<XFileExplorer*>(getShell()))
        snapshot = explorer->getCurrentPanel()->getList()->getColumnSizing();
    FileList::saveColumnSizing(getApp()->reg(), bookmarkColumnSection(name).text(), "", snapshot);
    getApp()->reg().write();

    return 1;
}


// Append an item
void BookmarksList::appendItem(FXString& name, FXString& pathname, FXString& iconpathname)
{
    // Append item to vector
    FXString data;

    if (xf_existfile(iconpathname))
    {
        data = name + ";" + xf_portablepathreference(pathname) + ";" + xf_portablepathreference(iconpathname);
    }
    else
    {
        data = name + ";" + xf_portablepathreference(pathname) + ";";
    }
    bookmarks.push_back(data);
    nbBookmarks = bookmarks.size();

    // Write registry key
    FXString regkey = "bookmark" + FXStringVal(nbBookmarks - 1);
    getApp()->reg().writeStringEntry("BOOKMARKS", regkey.text(), data.text());


    // Append item to list
    if (xf_existfile(iconpathname))
    {
        FXIcon* icon = xf_loadiconfile(getApp(), FXPath::directory(iconpathname),
                                    FXPath::name(iconpathname), scalefrac, this->getBackColor());
        if (icon)
        {
            icon->create();
        }

        FXList::appendItem(name, icon);  // Dedicated icon
    }
    else
    {
        FXList::appendItem(name, minibookmarkicon);   // Default icon
    }

    // Update registry
    getApp()->reg().write();
}


// Remove an item
void BookmarksList::removeItem(const FXString& name)
{
    // Remove item from list
    FXList::removeItem(FXList::findItem(name));

    // Remove item from vector
    for (FXuint i = 0; i < nbBookmarks; i++)
    {
        if (getBookmarkName(i) == name)
        {
            bookmarks.erase(bookmarks.begin() + i);
            break;
        }
    }
    nbBookmarks = bookmarks.size();

    // Delete bookmarks section
    getApp()->reg().read();
    getApp()->reg().deleteSection("BOOKMARKS");
    getApp()->reg().deleteSection(bookmarkColumnSection(name).text());

    // Add bookmarks to registry
    for (FXuint i = 0; i < nbBookmarks; i++)
    {
        FXString regkey = "bookmark" + FXStringVal(i);
        getApp()->reg().writeStringEntry("BOOKMARKS", regkey.text(), bookmarks[i].text());
    }

    // Update registry
    getApp()->reg().write();
}


// Remove all items
void BookmarksList::removeAllItems(void)
{
    getApp()->reg().read();
    for (FXuint i = 0; i < nbBookmarks; ++i)
        getApp()->reg().deleteSection(bookmarkColumnSection(getBookmarkName(i)).text());
    // Remove all bookmarks from list
    FXList::clearItems();

    // Clear bookmarks vector
    bookmarks.clear();
    nbBookmarks = 0;

    // Remove registry section
    getApp()->reg().deleteSection("BOOKMARKS");

    // Update registry
    getApp()->reg().write();
}


// Move bookmark up
void BookmarksList::moveUp(FXString& name)
{
    FXuint index = FXList::getCurrentItem();

    if (index > 0)
    {
        FXString tmp = bookmarks[index - 1];
        bookmarks[index - 1] = bookmarks[index];
        bookmarks[index] = tmp;

        FXList::clearItems();

        getApp()->reg().deleteSection("BOOKMARKS");

        for (FXuint i = 0; i < nbBookmarks; i++)
        {
            // Append item to list
            FXString iconpathname = getItemIconPathname(getBookmarkName(i));
            if (xf_existfile(iconpathname))
            {
                FXIcon* icon = xf_loadiconfile(getApp(), FXPath::directory(iconpathname),
                                            FXPath::name(iconpathname), scalefrac, this->getBackColor());
                if (icon)
                {
                    icon->create();
                }

                FXList::appendItem(getBookmarkName(i), icon);  // Dedicated icon
            }
            else
            {
                FXList::appendItem(getBookmarkName(i), minibookmarkicon);   // Default icon
            }

            FXString regkey = "bookmark" + FXStringVal(i);
            getApp()->reg().writeStringEntry("BOOKMARKS", regkey.text(), bookmarks[i].text());
        }
        getApp()->reg().write();
    }
}

// Move bookmark down
void BookmarksList::moveDown(FXString& name)
{
    FXuint index = FXList::getCurrentItem();

    if (index < nbBookmarks - 1)
    {
        FXString tmp = bookmarks[index + 1];
        bookmarks[index + 1] = bookmarks[index];
        bookmarks[index] = tmp;

        FXList::clearItems();

        getApp()->reg().deleteSection("BOOKMARKS");

        for (FXuint i = 0; i < nbBookmarks; i++)
        {
            // Append item to list
            FXString iconpathname = getItemIconPathname(getBookmarkName(i));
            if (xf_existfile(iconpathname))
            {
                FXIcon* icon = xf_loadiconfile(getApp(), FXPath::directory(iconpathname),
                                            FXPath::name(iconpathname), scalefrac, this->getBackColor());
                if (icon)
                {
                    icon->create();
                }

                FXList::appendItem(getBookmarkName(i), icon);  // Dedicated icon
            }
            else
            {
                FXList::appendItem(getBookmarkName(i), minibookmarkicon);       // Default icon
            }

            FXString regkey = "bookmark" + FXStringVal(i);
            getApp()->reg().writeStringEntry("BOOKMARKS", regkey.text(), bookmarks[i].text());
        }
        getApp()->reg().write();
    }
}


// Display bookmark location tooltip
long BookmarksList::onQueryTip(FXObject* sender, FXSelector, void* ptr)
{
    int x, y;
    FXuint state;

    getCursorPosition(x, y, state);
    int index = getItemAt(x, y);

    if (index != -1)
    {
        FXString name = getItemText(index);

        FXString tip;
        for (FXuint i = 0; i < nbBookmarks; i++)
        {
            if (getBookmarkName(i) == name)
            {
                tip = getBookmarkPathname(i);
                break;
            }
        }

        sender->handle(this, FXSEL(SEL_COMMAND, ID_SETSTRINGVALUE), (void*)&tip);

        return 1;
    }

    return 0;
}


long BookmarksList::onDNDEnter(FXObject* sender, FXSelector sel, void* ptr)
{
    FXList::onDNDEnter(sender, sel, ptr);
    if (!tabType)
    {
        tabType = getApp()->registerDragType(TABBUTTONS_DRAG_TYPE);
        uriType = getApp()->registerDragType(FXString("text/uri-list"));
    }
    return 1;
}


long BookmarksList::onDNDMotion(FXObject* sender, FXSelector sel, void* ptr)
{
    if (FXList::onDNDMotion(sender, sel, ptr))
    {
        return 1;
    }
    if (offeredDNDType(FROM_DRAGNDROP, tabType) || offeredDNDType(FROM_DRAGNDROP, uriType))
    {
        acceptDrop(DRAG_COPY);
        return 1;
    }
    return 0;
}


// Add a folder as a bookmark named after it (a number is appended if the name is taken)
int BookmarksList::bookmarkFolder(const FXString& folder, const FileList::ColumnSizing* sizing)
{
    FXString pathname = folder;
    if (!xf_isdirectory(pathname))
    {
        return 0;
    }
    FXString base = (pathname == PATHSEPSTRING) ? pathname : FXPath::name(pathname);
    FXString name = base;
    for (int n = 2; ; n++)
    {
        FXbool taken = false;
        for (FXuint i = 0; i < nbBookmarks; i++)
        {
            if (getBookmarkPathname(i) == pathname)
            {
                FXString existing = getBookmarkName(i);
                setBookmark(existing);
                return 0;
            }
            if (getBookmarkName(i) == name)
            {
                taken = true;
            }
        }
        if (!taken)
        {
            break;
        }
        name = base + " (" + FXStringVal(n) + ")";
    }
    FXString icon = "";
    FileList::ColumnSizing draggedSizing;
    FXWindow* source = getApp()->getDragWindow();
    for (FXWindow* parent = source; !sizing && parent; parent = parent->getParent())
        if (TabButtons* tabs = dynamic_cast<TabButtons*>(parent))
        {
            FXuint index = source->getSelector() - TabButtons::ID_START_TAB;
            if (index < tabs->getNumActiveTabs() && tabs->getPath(index) == folder)
            {
                draggedSizing = tabs->getColumnSizing(index);
                sizing = &draggedSizing;
            }
            break;
        }
    return appendBookmark(name, pathname, icon, sizing);
}


long BookmarksList::onDNDDrop(FXObject* sender, FXSelector sel, void* ptr)
{
    if (FXList::onDNDDrop(sender, sel, ptr))
    {
        return 1;
    }
    FXuchar* data = NULL;
    FXuint len = 0;
    int added = 0;
    if (getDNDData(FROM_DRAGNDROP, tabType, data, len))
    {
        FXString path((FXchar*)data, len);
        FXFREE(&data);
        added += bookmarkFolder(path);
    }
    else if (getDNDData(FROM_DRAGNDROP, uriType, data, len))
    {
        FXString list((FXchar*)data, len);
        FXFREE(&data);
        list.substitute("\r", "");
        for (int i = 0; i < list.contains('\n') + 1; i++)
        {
            FXString uri = list.section('\n', i);
            if (!uri.empty())
            {
                added += bookmarkFolder(FXURL::decode(FXURL::fileFromURL(uri)));
            }
        }
    }
    else
    {
        return 0;
    }
    if (added)
    {
        setCurrentItem(getNumItems() - 1);
        selectItem(getNumItems() - 1);
    }
    return 1;
}
