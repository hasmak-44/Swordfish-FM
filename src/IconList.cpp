// Icon list. Taken from the FOX library and slightly modified.
#include "config.h"
#include "i18n.h"

#include <ctype.h>
#include <time.h>

#include <fx.h>
#include <fxkeys.h>
#include <FXPNGIcon.h>
#include <FXJPGIcon.h>
#include <FXTIFIcon.h>
#include <FXPNGImage.h>
#include <math.h>
#include <fcntl.h>
#include <vector>
#if defined(linux)
#include <mntent.h>
#endif

#include "xfedefs.h"
#include "icons.h"
#include "IconList.h"
#include "FileList.h"
#include "BackgroundImage.h"
#include "Theme.h"
#include "AppLogger.h"

extern FXString execpath;
extern FXString xdgconfighome;


#define SIDE_SPACING           4        // Left or right spacing between items
#define DETAIL_TEXT_SPACING    2        // Spacing between text and icon in detail icon mode
#define MINI_TEXT_SPACING      2        // Spacing between text and icon in mini icon mode
#define BIG_LINE_SPACING       6        // Line spacing in big icon mode
#define BIG_TEXT_SPACING       2        // Spacing between text and icon in big icon mode

#define ITEM_SPACE             192      // Default space for item name

#define ITEM_HEIGHT            1        // Initial item height
#define ITEM_WIDTH             1        // Initial item width

#define SELECT_MASK         (ICONLIST_EXTENDEDSELECT | ICONLIST_SINGLESELECT | ICONLIST_BROWSESELECT | \
                             ICONLIST_MULTIPLESELECT)
#define STYLE_MASK          (SELECT_MASK | ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS | ICONLIST_COLUMNS | \
                             ICONLIST_AUTOSIZE)
#define TYPE_MASK           (ICONLIST_FILELIST | ICONLIST_SEARCH | ICONLIST_STANDARD)

// FXHeaderItem::draw() is protected; this exposes it to the column drag painter.
struct HeaderItemPainter : public FXHeaderItem
{
    static void paint(FXHeaderItem* item, const FXHeader* header, FXDC& dc, FXint x, FXint y, FXint w, FXint h)
    {
        void (FXHeaderItem::*drawItem)(const FXHeader*, FXDC&, FXint, FXint, FXint, FXint) = &HeaderItemPainter::draw;
        (item->*drawItem)(header, dc, x, y, w, h);
    }
};

// Column header whose columns can be dragged to a new position. Like Firefox tabs, the
// grabbed column follows the pointer and the other columns slide aside to show the gap.
class ColumnHeader : public FXHeader
{
    FXDECLARE(ColumnHeader)
protected:
    ColumnHeader() {}
    FXint source = -1;
    FXint start = 0;
    FXint grab = 0;
    FXint dragX = 0;
    FXint target = -1;
    FXbool dragging = false;

    FXbool movable(FXint index)
    {
        if (index < 1 || index >= getNumItems()) return false;
        FileList* list = dynamic_cast<FileList*>(getParent());
        // Trash uses a separate fixed layout, not the normal pane layout.
        if (!list || list->isInTrash()) return false;
        FXuint id = list->getHeaderId(index);
        return id != FileList::ID_COL_ORIGPATH && id != FileList::ID_COL_DELDATE;
    }

    FXint left(FXint index)
    {
        return getPosition() + getItem(index)->getPos();
    }

    // Place the grabbed column under the pointer and find the slot it would drop into
    void track(FXEvent* event)
    {
        FXint result = -1;
        if (event->win_x >= 0 && event->win_x < getWidth() &&
            event->win_y >= -getHeight() && event->win_y < 2 * getHeight())
        {
            FXint first = source, last = source;
            while (movable(first - 1)) first--;
            while (movable(last + 1)) last++;
            FXint width = getItemSize(source);
            dragX = FXCLAMP(left(first), event->win_x - grab, left(last) + getItemSize(last) - width);
            FXint centre = dragX + width / 2;
            result = source;
            while (result > first && centre < left(result - 1) + getItemSize(result - 1) / 2) result--;
            while (result < last && centre > left(result + 1) + getItemSize(result + 1) / 2) result++;
        }
        if (result != target || result >= 0)
        {
            target = result;
            update();
        }
    }

    void finish()
    {
        if (dragging && source >= 0 && source < getNumItems()) setItemPressed(source, false);
        source = -1;
        target = -1;
        dragging = false;
        setDefaultCursor(getApp()->getDefaultCursor(DEF_ARROW_CURSOR));
        update();
    }

public:
    ColumnHeader(IconList* owner) :
        FXHeader(owner, owner, IconList::ID_HEADER_CHANGE,
                 HEADER_TRACKING | HEADER_BUTTON | HEADER_RESIZE | FRAME_GROOVE) {}

    FXbool isDraggingColumn() const
    {
        return dragging && target >= 0;
    }

    FXint getDraggedColumnX() const
    {
        return dragX;
    }

    FXint getDropColumn() const
    {
        return target;
    }

    long onPress(FXObject* sender, FXSelector sel, void* ptr)
    {
        FXEvent* event = static_cast<FXEvent*>(ptr);
        source = getItemAt(event->win_x);
        start = event->win_x;
        dragging = false;
        target = -1;
        if (source < 0 || source >= getNumItems()) source = -1;
        if (source >= 0)
        {
            FXint right = left(source) + getItemSize(source);
            if (event->win_x - left(source) < 6 || right - event->win_x < 6) source = -1;
        }
        if (source >= 0) grab = event->win_x - left(source);
        return FXHeader::onLeftBtnPress(sender, sel, ptr);
    }

    long onMove(FXObject* sender, FXSelector sel, void* ptr)
    {
        FXEvent* event = static_cast<FXEvent*>(ptr);
        if (movable(source) && (event->state & LEFTBUTTONMASK) &&
            (dragging || abs(event->win_x - start) >= getApp()->getDragDelta()))
        {
            dragging = true;
            track(event);
            setDefaultCursor(getApp()->getDefaultCursor(DEF_MOVE_CURSOR));
            return 1;
        }
        return FXHeader::onMotion(sender, sel, ptr);
    }

    long onRelease(FXObject* sender, FXSelector sel, void* ptr)
    {
        FXEvent* event = static_cast<FXEvent*>(ptr);
        FXint from = source, to = -1;
        FXbool moved = dragging;
        if (moved)
        {
            track(event);
            to = target;
        }
        finish();
        FXObject* receiver = getTarget();
        if (moved) setTarget(NULL);
        long result = FXHeader::onLeftBtnRelease(sender, sel, ptr);
        setTarget(receiver);
        if (moved && to >= 0 && to != from)
            static_cast<IconList*>(getParent())->moveColumn(from, to);
        return result;
    }

    long onPaint(FXObject* sender, FXSelector sel, void* ptr)
    {
        long result = paintHeader(sender, sel, ptr);
        if (isDraggingColumn()) return result;
        // FOX outlines the sort arrow in the bevel colours, which stay dark on every theme;
        // repaint it as a solid arrow in the header text colour.
        FXEvent* event = static_cast<FXEvent*>(ptr);
        FXDCWindow dc(this, event);
        dc.setForeground(textColor);
        const FXint margin = border + padleft, size = (font->getFontHeight() - 5) | 1;
        const FXint inner = height - padtop - padbottom - 2 * border;
        for (FXint index = 0; index < getNumItems(); ++index)
        {
            FXbool up = getArrowDir(index) == TRUE, down = getArrowDir(index) == FALSE;
            if (!up && !down) continue;
            FXint width = getItemSize(index) - margin - border - padright;
            if (width < size + 4) continue;
            FXint ax = left(index) + margin + width - size - 2, ay = border + padtop + (inner - size) / 2;
            FXPoint points[3];
            if (up)
            {
                points[0] = FXPoint(ax + size / 2, ay);
                points[1] = FXPoint(ax, ay + size);
                points[2] = FXPoint(ax + size, ay + size);
            }
            else
            {
                points[0] = FXPoint(ax + size / 2, ay + size);
                points[1] = FXPoint(ax, ay);
                points[2] = FXPoint(ax + size, ay);
            }
            dc.fillPolygon(points, 3);
            dc.drawLine(points[0].x, points[0].y, points[1].x, points[1].y);
            dc.drawLine(points[1].x, points[1].y, points[2].x, points[2].y);
            dc.drawLine(points[2].x, points[2].y, points[0].x, points[0].y);
        }
        return result;
    }

    long paintHeader(FXObject* sender, FXSelector sel, void* ptr)
    {
        if (!isDraggingColumn()) return FXHeader::onPaint(sender, sel, ptr);
        FXEvent* event = static_cast<FXEvent*>(ptr);
        FXDCWindow dc(this, event);
        dc.setForeground(backColor);
        dc.fillRectangle(event->rect.x, event->rect.y, event->rect.w, event->rect.h);
        dc.setFont(font);
        FXint width = getItemSize(source);
        for (FXint index = 0; index < getNumItems(); ++index)
        {
            if (index == source) continue;
            FXint x = left(index);
            if (target < source && index >= target && index < source) x += width;
            if (target > source && index > source && index <= target) x -= width;
            drawRaisedRectangle(dc, x, 0, getItemSize(index), height);
            HeaderItemPainter::paint(getItem(index), this, dc, x, 0, getItemSize(index), height);
        }
        // The grabbed column floats above the others in the selection colour.
        FXColor text = textColor;
        IconList* list = static_cast<IconList*>(getParent());
        dc.setForeground(list->getSelBackColor());
        dc.fillRectangle(dragX, 0, width, height);
        dc.setForeground(borderColor);
        dc.drawRectangle(dragX, 0, width - 1, height - 1);
        textColor = list->getSelTextColor();
        HeaderItemPainter::paint(getItem(source), this, dc, dragX, 0, width, height);
        textColor = text;
        return 1;
    }

    long onUngrabbed(FXObject* sender, FXSelector sel, void* ptr)
    {
        finish();
        return FXHeader::onUngrabbed(sender, sel, ptr);
    }

    long onMenu(FXObject*, FXSelector, void* ptr)
    {
        return static_cast<IconList*>(getParent())->showColumnMenu(static_cast<FXEvent*>(ptr));
    }
};

FXDEFMAP(ColumnHeader) ColumnHeaderMap[] =
{
    FXMAPFUNC(SEL_PAINT, 0, ColumnHeader::onPaint),
    FXMAPFUNC(SEL_LEFTBUTTONPRESS, 0, ColumnHeader::onPress),
    FXMAPFUNC(SEL_MOTION, 0, ColumnHeader::onMove),
    FXMAPFUNC(SEL_LEFTBUTTONRELEASE, 0, ColumnHeader::onRelease),
    FXMAPFUNC(SEL_UNGRABBED, 0, ColumnHeader::onUngrabbed),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, 0, ColumnHeader::onMenu),
};
FXIMPLEMENT(ColumnHeader, FXHeader, ColumnHeaderMap, ARRAYNUMBER(ColumnHeaderMap))



// Object implementation
FXIMPLEMENT(IconItem, FXObject, NULL, 0)


// Check if integer is odd (return true) or even (return false)
inline FXbool IconItem::isOdd(int i) const
{
    return (FXbool)(i & 0x1);
}


// Draw item
void IconItem::draw(IconList* list, FXDC& dc, int x, int y, int w, int h) const
{
    FXuint options = list->getListStyle();

    if (options & ICONLIST_BIG_ICONS)
    {
        drawBigIcon(list, dc, x, y, w, h);
    }
    else if (options & ICONLIST_MINI_ICONS)
    {
        drawMiniIcon(list, dc, x, y, w, h);
    }
    else
    {
        drawDetails(list, dc, x, y, w, h);
    }
}


// Draw big icon
void IconItem::drawBigIcon(const IconList* list, FXDC& dc, int x, int y, int w, int h) const
{
    int len, dw, s, space, xt, yt, xi, yi;
    FXFont* font = list->getFont();
    int iw = 0, ih = 0, tw = 0, th = 0, ss = 0;

    if (list->hasThumbnailTiles())
    {
        FXColor back = list->getBackColor();
        FXColor shade = makeShadowColor(back);
        dc.setForeground(FXRGB((FXREDVAL(back) * 7 + FXREDVAL(shade)) / 8,
                               (FXGREENVAL(back) * 7 + FXGREENVAL(shade)) / 8,
                               (FXBLUEVAL(back) * 7 + FXBLUEVAL(shade)) / 8));
        dc.fillRectangle(x + 3, y + 3, w - 6, h - 6);
        dc.setForeground(FXRGB((FXREDVAL(back) * 3 + FXREDVAL(shade)) / 4,
                               (FXGREENVAL(back) * 3 + FXGREENVAL(shade)) / 4,
                               (FXBLUEVAL(back) * 3 + FXBLUEVAL(shade)) / 4));
        dc.drawRectangle(x + 3, y + 3, w - 7, h - 7);
    }

    space = w - SIDE_SPACING;

    if (!label.empty())
    {
        for (len = 0; len < label.length() && label[len] != '\t'; len++)
        {
        }
        tw = 4 + font->getTextWidth(label.text(), len);
        th = 4 + font->getFontHeight();
        yt = y + h - th - BIG_LINE_SPACING / 2;
        dw = 0;
        if (tw > space)
        {
            dw = font->getTextWidth("...", 3);
            s = space - dw;
            while ((tw = 4 + font->getTextWidth(label.text(), len)) > s && len > 1)
            {
                len = label.dec(len);
            }
            if (tw > s)
            {
                dw = 0;
            }
        }
        if (tw <= space) // FIXME as below in drawDetails
        {
            xt = x + (w - tw - dw) / 2;
            if (isSelected())
            {
                dc.setForeground(list->getSelBackColor());
                dc.fillRectangle(xt, yt, tw + dw, th);
            }
            if (!isEnabled())
            {
                dc.setForeground(makeShadowColor(list->getBackColor()));
            }
            else if (isSelected())
            {
                dc.setForeground(list->getSelTextColor());
            }
            else
            {
                dc.setForeground(list->getTextColor());
            }
            dc.drawText(xt + 2, yt + font->getFontAscent() + 2, label.text(), len);
            if (dw)
            {
                dc.drawText(xt + tw - 2, yt + font->getFontAscent() + 2, "...", 3);
            }
            if (hasFocus())
            {
                dc.drawFocusRectangle(xt + 1, yt + 1, tw + dw - 2, th - 2);
            }
        }
        ss = BIG_TEXT_SPACING; // Space between text and icon only added if we have both icon and text
    }
    if (bigIcon)
    {
        iw = bigIcon->getWidth();
        ih = bigIcon->getHeight();
        xi = x + (w - iw) / 2;
        yi = y + BIG_LINE_SPACING / 2 + (h - th - BIG_LINE_SPACING - ss - ih) / 2;
        if (isSelected())
        {
            dc.drawIconShaded(bigIcon, xi, yi);
            if (bigIconBadge != NULL)
            {
                dc.drawIconShaded(bigIconBadge, xi, yi);
            }
        }
        else
        {
            dc.drawIcon(bigIcon, xi, yi);

            if (bigIconBadge != NULL)
            {
                dc.drawIcon(bigIconBadge, xi, yi);
            }
        }
    }
}


// Draw mini icon
void IconItem::drawMiniIcon(const IconList* list, FXDC& dc, int x, int y, int w, int h) const
{
    FXFont* font = list->getFont();
    int iw = 0, ih = 0, tw = 0, th = 0;
    int len, dw, s, space;

    x += SIDE_SPACING / 2;
    space = w - SIDE_SPACING;

    if (miniIcon)
    {
        iw = miniIcon->getWidth();
        ih = miniIcon->getHeight();
        if (isSelected())
        {
            dc.drawIconShaded(miniIcon, x, y + (h - ih) / 2);

            if (miniIconBadge != NULL)
            {
                dc.drawIconShaded(miniIconBadge, x, y + (h - ih) / 2);
            }
        }
        else
        {
            dc.drawIcon(miniIcon, x, y + (h - ih) / 2);

            if (miniIconBadge != NULL)
            {
                dc.drawIcon(miniIconBadge, x, y + (h - ih) / 2);
            }
        }
        x += iw + MINI_TEXT_SPACING;
        space -= iw + MINI_TEXT_SPACING;
    }
    if (!label.empty())
    {
        for (len = 0; len < label.length() && label[len] != '\t'; len++)
        {
        }
        tw = 4 + font->getTextWidth(label.text(), len);
        th = 4 + font->getFontHeight();
        y += (h - th) / 2;
        dw = 0;
        if (tw > space)          // FIXME as below in drawDetails
        {
            dw = font->getTextWidth("...", 3);
            s = space - dw;
            while ((tw = 4 + font->getTextWidth(label.text(), len)) > s && len > 1)
            {
                len = label.dec(len);
            }
            if (tw > s)
            {
                dw = 0;
            }
        }
        if (tw <= space)
        {
            if (isSelected())
            {
                dc.setForeground(list->getSelBackColor());
                dc.fillRectangle(x, y, tw + dw, th);
            }
            if (!isEnabled())
            {
                dc.setForeground(makeShadowColor(list->getBackColor()));
            }
            else if (isSelected())
            {
                dc.setForeground(list->getSelTextColor());
            }
            else
            {
                dc.setForeground(list->getTextColor());
            }
            dc.drawText(x + 2, y + font->getFontAscent() + 2, label.text(), len);
            if (dw)
            {
                dc.drawText(x + tw - 2, y + font->getFontAscent() + 2, "...", 3);
            }
            if (hasFocus())
            {
                dc.drawFocusRectangle(x + 1, y + 1, tw + dw - 2, th - 2);
            }
        }
    }
}


void IconItem::drawDetails(IconList* list, FXDC& dc, int x, int y, int, int h) const
{
    FXHeader* header = list->getHeader();
    FXFont* font = list->getFont();
    int iw = 0, ih = 0, tw = 0, th = 0, yt, beg, end, tbeg, hi, drw, space, used, dw, xx, dx = 0;
    FXbool highlight;

    if (header->getNumItems() == 0)
    {
        return;
    }

    // Display a colored bar in the Filelist, one line over two
    highlight = IconItem::isOdd(list->getItemAt(x, y));
    if (highlight)
    {
        list->fillBackground(dc, x, y, header->getTotalSize(), h, 1, list->getHighlightColor());
    }
    highlight = !highlight;

    // Darken the sorted column
    for (hi = 0; hi < (int)list->getSortHeader(); hi++)
    {
        dx += header->getItemSize(hi);
    }

    if (highlight)
    {
        list->fillBackground(dc, x + dx, y, header->getItemSize(list->getSortHeader()), h, 2, list->getSortColor());
    }
    else
    {
        list->fillBackground(dc, x + dx, y, header->getItemSize(list->getSortHeader()), h, 3,
                             list->getHighlightSortColor());
    }

    // Color the selected items
    if (isSelected())
    {
        dc.setForeground(list->getSelBackColor());
        dc.fillRectangle(x, y, header->getTotalSize(), h);
    }
    if (hasFocus())
    {
        dc.drawFocusRectangle(x + 1, y + 1, header->getTotalSize() - 2, h - 2);
    }
    xx = x + SIDE_SPACING / 2;
    int treeoff = 0;
    if (treeMark >= 0)
    {
        // Expander arrow and indentation, placed before the icon
        int ix = x + SIDE_SPACING / 2 + treeDepth * TREE_INDENT;
        if (treeMark > 0)
        {
            int cy = y + h / 2;
            int ax = ix + 3;
            FXPoint pts[3];
            if (treeMark == 2)
            {
                pts[0].x = ax;      pts[0].y = cy - 2;
                pts[1].x = ax + 8;  pts[1].y = cy - 2;
                pts[2].x = ax + 4;  pts[2].y = cy + 3;
            }
            else
            {
                pts[0].x = ax + 1;  pts[0].y = cy - 4;
                pts[1].x = ax + 1;  pts[1].y = cy + 4;
                pts[2].x = ax + 6;  pts[2].y = cy;
            }
            dc.setForeground(isSelected() ? list->getSelTextColor() : list->getTextColor());
            dc.fillPolygon(pts, 3);
        }
    }
    if (treeMark >= 0)
    {
        treeoff = treeDepth * TREE_INDENT + TREE_MARK_W;
        xx += treeoff;
    }
    if (miniIcon)
    {
        FXColor* tmpdata;
        FXuint w = miniIcon->getWidth();
        FXuint h = miniIcon->getHeight();

        if (isSelected())
        {
            // Save original pixels
            if (!FXMEMDUP(&tmpdata, miniIcon->getData(), FXColor, w * h))
            {
                throw FXMemoryException(_("Unable to load image"));
            }

            // Blend to selection color
            miniIcon->blend(list->getSelBackColor());
            miniIcon->render();

            // Restore original pixels
            miniIcon->setData(tmpdata, IMAGE_KEEP | IMAGE_OWNED, w, h);
        }
        else
        {
            // Save original pixels
            if (!FXMEMDUP(&tmpdata, miniIcon->getData(), FXColor, w * h))
            {
                throw FXMemoryException(_("Unable to load image"));
            }

            // Blend to background color
            miniIcon->blend(list->getIconBlendColor());
            miniIcon->render();

            // Restore original pixels
            miniIcon->setData(tmpdata, IMAGE_KEEP | IMAGE_OWNED, w, h);
        }

        iw = miniIcon->getWidth();
        ih = miniIcon->getHeight();
        dc.setClipRectangle(x, y, header->getItemSize(0), h);
        dc.drawIcon(miniIcon, xx, y + (h - ih) / 2);

        if (miniIconBadge != NULL)
        {
            dc.drawIcon(miniIconBadge, xx, y + (h - ih) / 2);
        }

        int gutter = list->getBackgroundGutter();
        if (gutter)
        {
            dc.setClipRectangle(0, header->getDefaultHeight(), FXMAX(1, list->getViewportWidth() - gutter), list->getViewportHeight());
        }
        else
        {
            dc.clearClipRectangle();
        }
        xx += iw + DETAIL_TEXT_SPACING;
    }
    if (!label.empty())
    {
        th = font->getFontHeight();
        dw = font->getTextWidth("...", 3);
        yt = y + (h - th - 4) / 2;
        if (!isEnabled())
        {
            dc.setForeground(makeShadowColor(list->getBackColor()));
        }
        else if (isSelected())
        {
            dc.setForeground(list->getSelTextColor());
        }
        else
        {
            dc.setForeground(list->getTextColor());
        }
        used = iw + DETAIL_TEXT_SPACING + SIDE_SPACING / 2 + treeoff;

        for (hi = beg = 0; beg < label.length() && hi < header->getNumItems(); hi++, beg = end + 1)
        {
            space = header->getItemSize(hi) - used;
            for (end = beg; end < label.length() && label[end] != '\t'; end++)
            {
            }
            tbeg = beg;
            if (hi == 0 && treeMark >= 0 && treeDepth > 0)
            {
                // Nested rows store their relative path; show the file name only
                for (int k = end; k > beg; k--)
                {
                    if (label[k - 1] == '/')
                    {
                        tbeg = k;
                        break;
                    }
                }
            }
            if (end > beg)
            {
                drw = end - tbeg;
                tw = font->getTextWidth(&label[tbeg], drw);

                if (tw > space - 4)
                {
                    while ((tw = font->getTextWidth(&label[tbeg], drw)) + dw > space - 4 && drw > 1)
                    {
                        drw--;
                    }
                    dc.setClipRectangle(xx, y, space, h);
                    dc.drawText(xx + 2, yt + font->getFontAscent() + 2, &label[tbeg], drw);
                    dc.drawText(xx + tw + 2, yt + font->getFontAscent() + 2, "...", 3);
                    int gutter = list->getBackgroundGutter();
                    if (gutter)
                    {
                        dc.setClipRectangle(0, header->getDefaultHeight(), FXMAX(1, list->getViewportWidth() - gutter), list->getViewportHeight());
                    }
                    else
                    {
                        dc.clearClipRectangle();
                    }
                }
                else
                {
                    dc.drawText(xx + 2, yt + font->getFontAscent() + 2, &label[tbeg], drw);
                }
            }
            xx += space;
            used = 0;
        }
    }
}


// See if item got hit and where: 0 is outside, 1 is icon, 2 is text
int IconItem::hitItem(const IconList* list, int rx, int ry, int rw, int rh) const
{
    int iw = 0, tw = 0, ih = 0, th = 0, ss = 0, ix, iy, tx, ty, w, h, sp, tlen;
    FXuint options = list->getListStyle();
    FXFont* font = list->getFont();

    for (tlen = 0; tlen < label.length() && label[tlen] != '\t'; tlen++)
    {
    }
    if (options & ICONLIST_BIG_ICONS)
    {
        w = list->getItemSpace();
        h = list->getItemHeight();
        sp = w - SIDE_SPACING;
        if (!label.empty())
        {
            tw = 4 + font->getTextWidth(label.text(), tlen);
            th = 4 + font->getFontHeight();
            if (tw > sp)
            {
                tw = sp;
            }
            if (bigIcon)
            {
                ss = BIG_TEXT_SPACING;
            }
        }
        if (bigIcon)
        {
            iw = bigIcon->getWidth();
            ih = bigIcon->getHeight();
        }
        ty = h - th - BIG_LINE_SPACING / 2;
        iy = BIG_LINE_SPACING / 2 + (h - th - BIG_LINE_SPACING - ss - ih) / 2;
        ix = (w - iw) / 2;
        tx = (w - tw) / 2;
    }
    else if (options & ICONLIST_MINI_ICONS)
    {
        sp = list->getItemSpace() - SIDE_SPACING;
        ix = SIDE_SPACING / 2;
        tx = SIDE_SPACING / 2;
        if (miniIcon)
        {
            iw = miniIcon->getWidth();
            ih = miniIcon->getHeight();
            tx += iw + MINI_TEXT_SPACING;
            sp = sp - iw - MINI_TEXT_SPACING;
        }
        if (!label.empty())
        {
            tw = 4 + font->getTextWidth(label.text(), tlen);
            th = 4 + font->getFontHeight();
            if (tw > sp)
            {
                tw = sp;
            }
        }
        h = list->getItemHeight();
        iy = (h - ih) / 2;
        ty = (h - th) / 2;
    }
    else
    {
        ix = SIDE_SPACING / 2;
        tx = SIDE_SPACING / 2;
        if (miniIcon)
        {
            iw = miniIcon->getWidth();
            ih = miniIcon->getHeight();
            tx += iw + DETAIL_TEXT_SPACING;
        }
        if (!label.empty())
        {
            tw = 10000000;
            th = 4 + font->getFontHeight();
        }
        h = list->getItemHeight();
        iy = (h - ih) / 2;
        ty = (h - th) / 2;
    }

    // In icon?
    if ((ix <= rx + rw) && (iy <= ry + rh) && (rx < ix + iw) && (ry < iy + ih))
    {
        return 1;
    }

    // In text?
    if ((tx <= rx + rw) && (ty <= ry + rh) && (rx < tx + tw) && (ry < ty + th))
    {
        return 2;
    }

    // Outside
    return 0;
}


// Set or kill focus
void IconItem::setFocus(FXbool focus)
{
    if (focus)
    {
        state |= FOCUS;
    }
    else
    {
        state &= ~FOCUS;
    }
}


// Select or deselect item
void IconItem::setSelected(FXbool selected)
{
    if (selected)
    {
        state |= SELECTED;
    }
    else
    {
        state &= ~SELECTED;
    }
}


// Enable or disable the item
void IconItem::setEnabled(FXbool enabled)
{
    if (enabled)
    {
        state &= ~DISABLED;
    }
    else
    {
        state |= DISABLED;
    }
}


// Icon is draggable
void IconItem::setDraggable(FXbool draggable)
{
    if (draggable)
    {
        state |= DRAGGABLE;
    }
    else
    {
        state &= ~DRAGGABLE;
    }
}


// Change item's text label
void IconItem::setText(const FXString& txt)
{
    label = txt;
}


// Change item's big icon and badge
void IconItem::setBigIcon(FXIcon* icn, FXbool owned, FXIcon* bdg)
{
    if (bigIcon && (state & BIGICONOWNED))
    {
        if (bigIcon != icn)
        {
            delete bigIcon;
        }
        state &= ~BIGICONOWNED;
    }

    bigIcon = icn;

    if (bdg != NULL)
    {
        bigIconBadge = bdg;
    }

    if (bigIcon && owned)
    {
        state |= BIGICONOWNED;
    }
}


// Change item's mini icon and badge
void IconItem::setMiniIcon(FXIcon* icn, FXbool owned, FXIcon* bdg)
{
    if (miniIcon && (state & MINIICONOWNED))
    {
        if (miniIcon != icn)
        {
            delete miniIcon;
        }
        state &= ~MINIICONOWNED;
    }

    miniIcon = icn;

    if (bdg != NULL)
    {
        miniIconBadge = bdg;
    }

    if (miniIcon && owned)
    {
        state |= MINIICONOWNED;
    }
}


// Create icon
void IconItem::create()
{
    // In detail mode, mini icons are blended to background color or to selection color
    // In small icons list mode, mini icons are blended to background color
    // Big icons are always blended to background color

    if (bigIcon)
    {
        // Blend to background color
        bigIcon->blend(app->getBackColor());

        bigIcon->create();
    }
    if (miniIcon)
    {
        miniIcon->setOptions(IMAGE_KEEP | IMAGE_OWNED);   // Use IMAGE_KEEP otherwise pixels are lost
        miniIcon->create();                               // Use IMAGE_OWNED to avoid a memory leak

        FXColor* tmpdata;
        FXuint w = miniIcon->getWidth();
        FXuint h = miniIcon->getHeight();

        // Save original pixels
        if (!FXMEMDUP(&tmpdata, miniIcon->getData(), FXColor, w * h))
        {
            throw FXMemoryException(_("Unable to load image"));
        }

        // Blend to background color
        miniIcon->blend(app->getBackColor());
        miniIcon->render();

        // Restore original pixels
        miniIcon->setData(tmpdata, IMAGE_KEEP | IMAGE_OWNED, w, h);
    }
}


// Destroy icon
void IconItem::destroy()
{
    if ((state & BIGICONOWNED) && bigIcon)
    {
        bigIcon->destroy();
    }
    if ((state & MINIICONOWNED) && miniIcon)
    {
        miniIcon->destroy();
    }
}


// Detach from icon resource
void IconItem::detach()
{
    if (bigIcon)
    {
        bigIcon->detach();
    }
    if (miniIcon)
    {
        miniIcon->detach();
    }
}


// Get item width
int IconItem::getWidth(const IconList* list) const
{
    FXuint options = list->getListStyle();
    FXFont* font = list->getFont();
    int iw = 0, tw = 0, w = 0, tlen;

    for (tlen = 0; tlen < label.length() && label[tlen] != '\t'; tlen++)
    {
    }
    if (options & ICONLIST_BIG_ICONS)
    {
        if (bigIcon)
        {
            iw = bigIcon->getWidth();
        }
        if (!label.empty())
        {
            tw = 4 + font->getTextWidth(label.text(), tlen);
        }
        w = SIDE_SPACING + FXMAX(tw, iw);
    }
    else if (options & ICONLIST_MINI_ICONS)
    {
        if (miniIcon)
        {
            iw = miniIcon->getWidth();
        }
        if (!label.empty())
        {
            tw = 4 + font->getTextWidth(label.text(), tlen);
        }
        if (iw && tw)
        {
            iw += MINI_TEXT_SPACING;
        }
        w = SIDE_SPACING + iw + tw;
    }
    else
    {
        w = SIDE_SPACING;
    }
    return w;
}


// Get item height
int IconItem::getHeight(const IconList* list) const
{
    FXuint options = list->getListStyle();
    int ih = 0, th = 0, h = 0;

    if (options & ICONLIST_BIG_ICONS)
    {
        if (bigIcon)
        {
            ih = bigIcon->getHeight();
        }
        if (!label.empty())
        {
            th = 4 + list->getFont()->getFontHeight();
        }
        if (ih && th)
        {
            ih += BIG_TEXT_SPACING;
        }
        h = BIG_LINE_SPACING + ih + th;
    }
    else if (options & ICONLIST_MINI_ICONS)
    {
        if (miniIcon)
        {
            ih = miniIcon->getHeight();
        }
        if (!label.empty())
        {
            th = 4 + list->getFont()->getFontHeight();
        }
        h = FXMAX(ih, th);
    }
    else
    {
        if (miniIcon)
        {
            ih = miniIcon->getHeight();
        }
        if (!label.empty())
        {
            th = 4 + list->getFont()->getFontHeight();
        }
        h = FXMAX(ih, th);
    }
    return h;
}


// Save data
void IconItem::save(FXStream& store) const
{
    FXObject::save(store);
    store << label;
    store << bigIcon;
    store << miniIcon;
    store << state;
}


// Load data
void IconItem::load(FXStream& store)
{
    FXObject::load(store);
    store >> label;
    store >> bigIcon;
    store >> miniIcon;
    store >> state;
}


// Delete icons if owned
IconItem::~IconItem()
{
    if (state & BIGICONOWNED)
    {
        delete bigIcon;
    }
    if (state & MINIICONOWNED)
    {
        delete miniIcon;
    }
    bigIcon = (FXIcon*)-1L;
    miniIcon = (FXIcon*)-1L;
}


// Map
FXDEFMAP(IconList) IconListMap[] =
{
    FXMAPFUNC(SEL_PAINT, 0, IconList::onPaint),
    FXMAPFUNC(SEL_MOTION, 0, IconList::onMotion),
    FXMAPFUNC(SEL_CONFIGURE, 0, IconList::onConfigure),
    FXMAPFUNC(SEL_LEFTBUTTONPRESS, 0, IconList::onLeftBtnPress),
    FXMAPFUNC(SEL_LEFTBUTTONRELEASE, 0, IconList::onLeftBtnRelease),
    FXMAPFUNC(SEL_RIGHTBUTTONPRESS, 0, IconList::onRightBtnPress),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, 0, IconList::onRightBtnRelease),
    FXMAPFUNC(SEL_TIMEOUT, FXWindow::ID_AUTOSCROLL, IconList::onAutoScroll),
    FXMAPFUNC(SEL_TIMEOUT, IconList::ID_TIPTIMER, IconList::onTipTimer),
    FXMAPFUNC(SEL_TIMEOUT, IconList::ID_LOOKUPTIMER, IconList::onLookupTimer),
    FXMAPFUNC(SEL_TIMEOUT, IconList::ID_REDUCE_SELECTION, IconList::onReduceSelection),
    FXMAPFUNC(SEL_UNGRABBED, 0, IconList::onUngrabbed),
    FXMAPFUNC(SEL_KEYPRESS, 0, IconList::onKeyPress),
    FXMAPFUNC(SEL_KEYRELEASE, 0, IconList::onKeyRelease),
    FXMAPFUNC(SEL_ENTER, 0, IconList::onEnter),
    FXMAPFUNC(SEL_LEAVE, 0, IconList::onLeave),
    FXMAPFUNC(SEL_FOCUSIN, 0, IconList::onFocusIn),
    FXMAPFUNC(SEL_FOCUSOUT, 0, IconList::onFocusOut),
    FXMAPFUNC(SEL_CLICKED, 0, IconList::onClicked),
    FXMAPFUNC(SEL_DOUBLECLICKED, 0, IconList::onDoubleClicked),
    FXMAPFUNC(SEL_TRIPLECLICKED, 0, IconList::onTripleClicked),
    FXMAPFUNC(SEL_QUERY_TIP, 0, IconList::onQueryTip),
    FXMAPFUNC(SEL_QUERY_HELP, 0, IconList::onQueryHelp),
    FXMAPFUNC(SEL_CHANGED, IconList::ID_HEADER_CHANGE, IconList::onHeaderChanged),
    FXMAPFUNC(SEL_CLICKED, IconList::ID_HEADER_CHANGE, IconList::onHeaderResize),
    FXMAPFUNC(SEL_UPDATE, IconList::ID_SHOW_DETAILS, IconList::onUpdShowDetails),
    FXMAPFUNC(SEL_UPDATE, IconList::ID_SHOW_MINI_ICONS, IconList::onUpdShowMiniIcons),
    FXMAPFUNC(SEL_UPDATE, IconList::ID_SHOW_BIG_ICONS, IconList::onUpdShowBigIcons),
    FXMAPFUNC(SEL_UPDATE, IconList::ID_ARRANGE_BY_ROWS, IconList::onUpdArrangeByRows),
    FXMAPFUNC(SEL_UPDATE, IconList::ID_ARRANGE_BY_COLUMNS, IconList::onUpdArrangeByColumns),
    FXMAPFUNC(SEL_COMMAND, IconList::ID_SHOW_DETAILS, IconList::onCmdShowDetails),
    FXMAPFUNC(SEL_COMMAND, IconList::ID_SHOW_MINI_ICONS, IconList::onCmdShowMiniIcons),
    FXMAPFUNC(SEL_COMMAND, IconList::ID_SHOW_BIG_ICONS, IconList::onCmdShowBigIcons),
    FXMAPFUNC(SEL_COMMAND, IconList::ID_ARRANGE_BY_ROWS, IconList::onCmdArrangeByRows),
    FXMAPFUNC(SEL_COMMAND, IconList::ID_ARRANGE_BY_COLUMNS, IconList::onCmdArrangeByColumns),
    FXMAPFUNC(SEL_COMMAND, IconList::ID_SELECT_ALL, IconList::onCmdselectAll),
    FXMAPFUNC(SEL_COMMAND, IconList::ID_DESELECT_ALL, IconList::onCmdDeselectAll),
    FXMAPFUNC(SEL_COMMAND, IconList::ID_SELECT_INVERSE, IconList::onCmdSelectInverse),
    FXMAPFUNC(SEL_COMMAND, FXWindow::ID_SETVALUE, IconList::onCmdSetValue),
    FXMAPFUNC(SEL_COMMAND, FXWindow::ID_SETINTVALUE, IconList::onCmdSetIntValue),
    FXMAPFUNC(SEL_COMMAND, FXWindow::ID_GETINTVALUE, IconList::onCmdGetIntValue),
    FXMAPFUNC(SEL_COMMAND, IconList::ID_AUTOSIZE, IconList::onCmdToggleAutosize),
    FXMAPFUNC(SEL_UPDATE, IconList::ID_AUTOSIZE, IconList::onUpdToggleAutosize),
    FXMAPFUNC(SEL_COMMAND, IconList::ID_HEADER_CHANGE, IconList::onCmdHeaderClicked),
    FXMAPFUNC(SEL_COMMAND, IconList::ID_INLINE_EDITOR, IconList::onInlineEditorCommand),
    FXMAPFUNC(SEL_RIGHTBUTTONRELEASE, IconList::ID_INLINE_EDITOR, IconList::onInlineEditorPopupMenu),
    FXMAPFUNC(SEL_COMMAND, IconList::ID_INLINE_CANCEL, IconList::onInlineEditorCancelCommand),
    FXMAPFUNC(SEL_KEYPRESS, IconList::ID_INLINE_EDITOR, IconList::onInlineEditorKeyPress),
    FXMAPFUNC(SEL_FOCUSOUT, IconList::ID_INLINE_EDITOR, IconList::onInlineEditorFocusOut),
    FXMAPFUNC(SEL_CHORE, IconList::ID_INLINE_COMMIT, IconList::onInlineEditorChore),
    FXMAPFUNC(SEL_CHORE, IconList::ID_INLINE_CANCEL, IconList::onInlineEditorChore),
};


// Object implementation
FXIMPLEMENT(IconList, FXScrollArea, IconListMap, ARRAYNUMBER(IconListMap))



// Construct Icon List
IconList::IconList(FXComposite* p, FXuint *ic, FXuint nc, FXObject* tgt, FXSelector sel, FXuint opts, int x, int y, int w, int h) :
    FXScrollArea(p, opts, x, y, w, h)
{
    flags |= FLAG_ENABLED;

    // Read settings
    single_click = getApp()->reg().readUnsignedEntry("SETTINGS", "single_click", SINGLE_CLICK_NONE);
    file_tooltips = getApp()->reg().readUnsignedEntry("SETTINGS", "file_tooltips", true);
    relative_resize = getApp()->reg().readUnsignedEntry("SETTINGS", "relative_resize", true);

    // Fractional scaling factor
    FXint res = getApp()->reg().readUnsignedEntry("SETTINGS", "screenres", 100);
    scalefrac = FXMAX(1.0, res / 100.0);

    // Columns id and number
    nbCols = nc;
    for (FXuint i = 0; i < nbCols; i++)
    {
        idCol[i] = ic[i];
    }
    idCol[0] = FileList::ID_COL_NAME; // Force first column to name

    // Not in a search list
    if (!(options & ICONLIST_SEARCH))
    {
        // Column ids when in Trash
        idColTrash[0] = FileList::ID_COL_NAME; // Force to name
        idColTrash[1] = FileList::ID_COL_ORIGPATH;
        idColTrash[2] = FileList::ID_COL_DELDATE;
        for (FXuint i = 1; i < nbCols; i++)
        {
            idColTrash[i + 2] = idCol[i];
        }
        nbColsTrash = nbCols + 2;
    }

    // Header
    header = new ColumnHeader(this);
    target = tgt;
    message = sel;
    nrows = 1;
    ncols = 1;
    anchor = -1;
    current = -1;
    extent = -1;
    cursor = -1;
    viewable = -1;
    font = getApp()->getNormalFont();
    sortfunc = NULL;
    textColor = getApp()->getForeColor();
    selbackColor = getApp()->getSelbackColor();
    seltextColor = getApp()->getSelforeColor();
    highlightColor = getApp()->reg().readColorEntry("SETTINGS", "highlightcolor", FXRGB(238, 238, 238));
    backgroundEffect = getApp()->reg().readStringEntry("SETTINGS", "list_background_effect", "");
    backgroundEffect.trim();

    // Sort colors for detailed mode
    FXColor listbackColor = getApp()->reg().readColorEntry("SETTINGS", "listbackcolor", FXRGB(197, 194, 197));
    FXuint R, G, B;
    R = (FXuint)(DARKEN_SORT * FXREDVAL(listbackColor));
    G = (FXuint)(DARKEN_SORT * FXGREENVAL(listbackColor));
    B = (FXuint)(DARKEN_SORT * FXBLUEVAL(listbackColor));
    sortColor = FXRGB(R, G, B);
    R = (FXuint)(DARKEN_SORT * FXREDVAL(highlightColor));
    G = (FXuint)(DARKEN_SORT * FXGREENVAL(highlightColor));
    B = (FXuint)(DARKEN_SORT * FXBLUEVAL(highlightColor));
    highlightSortColor = FXRGB(R, G, B);

    itemSpace = ITEM_SPACE * scalefrac;
    itemWidth = ITEM_WIDTH;
    itemHeight = ITEM_HEIGHT;
    anchorx = 0;
    anchory = 0;
    currentx = 0;
    currenty = 0;
    grabx = 0;
    graby = 0;
    state = false;
    numsortheader = 0;
    count = 0;
    ignorecase = true;
    initheaderpct = true;
    allowTooltip = true;
}


// Used to resize the headers relatively to the list width
long IconList::onConfigure(FXObject*, FXSelector, void*)
{
    // Obtain the main window width
    int width = (this->getShell())->getWidth();

    // Initialize the relative sizes, skipping the first call
    if (count == 1)
    {
        // Initialize the relative header sizes
        for (int hi = 0; hi < getNumHeaders(); hi++)
        {
            headerpct[hi] = (double)getHeaderSize(hi) / (double)width;
        }
    }

    // Update the relative header sizes
    if (relative_resize && (count >= 1) && !applyColumnWidths())
    {
        // If not in a search list, initialize the extra header pcts if necessary
        if ( !(options & ICONLIST_SEARCH) )
        {
           if (initheaderpct && (getNumHeaders() > NMAX_COLS))
            {
                for (int hi = NMAX_COLS; hi < getNumHeaders(); hi++)
                {
                    headerpct[hi] = (double)getHeaderSize(hi) / (double)width;
                }
                initheaderpct = false;
            }            
        }

        int newhsize;
        for (int hi = 0; hi < getNumHeaders(); hi++)
        {
            newhsize = (int)round(headerpct[hi] * width);
            setHeaderSize(hi, newhsize);
        }
    }

    // Update the counter
    applyColumnWidths();
    if (count <= 2)
    {
        count++;
    }

    return 1;
}


// Create window
void IconList::create()
{
    int i;

    FXScrollArea::create();
    for (i = 0; i < items.no(); i++)
    {
        items[i]->create();
    }
    font->create();
    if (backBuffer)
    {
        backBuffer->create();
    }
}


// Detach window
void IconList::detach()
{
    int i;

    if (backBuffer)
    {
        backBuffer->detach();
    }
    FXScrollArea::detach();
    for (i = 0; i < items.no(); i++)
    {
        items[i]->detach();
    }
    font->detach();
}


// If window can have focus
bool IconList::canFocus() const
{
    return true;
}


// Into focus chain
void IconList::setFocus()
{
    FXScrollArea::setFocus();
    setDefault(true);
}


// Out of focus chain
void IconList::killFocus()
{
    FXScrollArea::killFocus();
    setDefault(MAYBE);
}


// Move content
void IconList::moveContents(int x, int y)
{
    int dx = x - pos_x;
    int dy = y - pos_y;
    int top = 0;

    pos_x = x;
    pos_y = y;
    if (!(options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)))
    {
        top = header->getDefaultHeight();
        header->setPosition(x);
    }
    int imageX, imageY;
    FXuint imageSerial;
    if (backgroundEffect.empty() && !imageOverlay(imageX, imageY, imageSerial))
    {
        scroll(0, top, FXMAX(1, viewport_w - getBackgroundGutter()), viewport_h, dx, dy);
    }
    else
    {
        // Effects and images are fixed to the window: blitting scrolled pixels would move them with the items
        update(0, top, viewport_w, viewport_h);
    }
    placeInlineEditor(true);
}


// Propagate size change
void IconList::recalc()
{
    FXScrollArea::recalc();
    flags |= FLAG_RECALC;
    cursor = -1;
}


// Recompute interior
void IconList::recompute()
{
    int w, h, i;

    itemWidth = ITEM_WIDTH;
    itemHeight = ITEM_HEIGHT;

    // Measure the items
    for (i = 0; i < items.no(); i++)
    {
        w = items[i]->getWidth(this);
        h = items[i]->getHeight(this);
        if (w > itemWidth)
        {
            itemWidth = w;
        }
        if (h > itemHeight)
        {
            itemHeight = h;
        }
    }

    // Automatically size item spacing
    if (options & ICONLIST_AUTOSIZE)
    {
        itemSpace = FXMAX(itemWidth, 1);
    }
    else
    {
        itemSpace = ITEM_SPACE * scalefrac;
    }

    if ((options & ICONLIST_FILELIST) && (options & ICONLIST_BIG_ICONS))
    {
        itemSpace = FXMAX((int)(96 * scalefrac), viewIconSize + (int)(24 * scalefrac));
        itemWidth = itemSpace;
        itemHeight = viewIconSize + font->getFontHeight() + (int)(24 * scalefrac);
    }

    // Adjust for detail mode
    if (!(options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)))
    {
        itemWidth = header->getDefaultWidth();
        if (options & ICONLIST_FILELIST)
        {
            itemHeight = FXMAX(itemHeight, detailIconSize + (int)(8 * scalefrac));
        }
    }

    // Get number of rows or columns
    getrowscols(nrows, ncols, width, height);

    // Done
    flags &= ~FLAG_RECALC;
}

void IconList::setViewMetrics(int iconSize, int detailSize, FXbool thumbnails)
{
    viewIconSize = iconSize;
    detailIconSize = detailSize;
    thumbnailTiles = thumbnails;
    recalc();
    update();
}


// Determine number of columns and number of rows
void IconList::getrowscols(int& nr, int& nc, int w, int h) const
{
    if (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS))
    {
        if (options & ICONLIST_COLUMNS)
        {
            nc = w / itemSpace;
            if (nc < 1)
            {
                nc = 1;
            }
            nr = (items.no() + nc - 1) / nc;
            if (nr * itemHeight > h)
            {
                nc = (w - vertical->getDefaultWidth()) / itemSpace;
                if (nc < 1)
                {
                    nc = 1;
                }
                nr = (items.no() + nc - 1) / nc;
            }
            if (nr < 1)
            {
                nr = 1;
            }
        }
        else
        {
            nr = h / itemHeight;
            if (nr < 1)
            {
                nr = 1;
            }
            nc = (items.no() + nr - 1) / nr;
            if (nc * itemSpace > w)
            {
                nr = (h - horizontal->getDefaultHeight()) / itemHeight;
                if (nr < 1)
                {
                    nr = 1;
                }
                nc = (items.no() + nr - 1) / nr;
            }
            if (nc < 1)
            {
                nc = 1;
            }
        }
    }
    else
    {
        nr = items.no();
        nc = 1;
    }
}


// Size of a possible column caption
int IconList::getViewportHeight()
{
    return (options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)) ? height : height - header->getDefaultHeight();
}


// Determine content width of icon list
int IconList::getContentWidth()
{
    if (flags & FLAG_RECALC)
    {
        recompute();
    }
    if (options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS))
    {
        return ncols * itemSpace;
    }
    return header->getDefaultWidth() + getBackgroundGutter();
}

int IconList::getBackgroundGutter() const
{
    return (options & ICONLIST_FILELIST) && !(options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)) ?
        2 * itemHeight : 0;
}


#include "BackgroundEffect.h"
#include "AppLogger.h"
#include <cmath>
#include <fstream>
#include <iterator>
#include <memory>

// Theme background effects
//
// A theme may add one optional line, for example:
//   list_background_effect=fill=gradient colors=#1E3C72,#2A5298 direction=vertical texture=paper strength=30
// fill: solid, gradient or pattern. colors: #RRGGBB list (gradient stops, or pattern colours).
// direction: vertical, horizontal, diagonal or radial. pattern: stripes, vertical-stripes,
// diagonal-stripes, checks, grid, dots, diamonds or crosshatch; size: pattern cell in pixels.
// texture: name of a seamless PNG tile; strength: 0-100. texture_colors: theme (greyscale tint, default) or
// original (the tile's own colours and alpha). pattern_image: PNG pattern; pattern_colors: original
// (default) or theme (the PNG's lightness blends the two colours). rows: on or off (alternate row tint).
// The effect is anchored to the window, so it stays put while the items scroll over it.
namespace
{
enum EffectPattern
{
    PATTERN_NONE, PATTERN_STRIPES, PATTERN_VSTRIPES, PATTERN_DSTRIPES, PATTERN_CHECKS, PATTERN_GRID,
    PATTERN_DOTS, PATTERN_DIAMONDS, PATTERN_CROSSHATCH
};

typedef BackgroundEffect EffectSpec;

FXbool parseEffectColor(const FXString& text, FXColor& color)
{
    if ((text.length() != 7 && text.length() != 9) || text[0] != '#')
    {
        return false;
    }
    for (int i = 1; i < text.length(); i++)
    {
        if (!isxdigit((unsigned char)text[i]))
        {
            return false;
        }
    }
    unsigned long rgb = strtoul(text.text() + 1, NULL, 16);
    if (text.length() == 9)
        color = FXRGBA((rgb >> 24) & 255, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    else
        color = FXRGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    return true;
}

EffectSpec parseEffect(const FXString& spec)
{
    EffectSpec effect;
    FXString text = spec;
    text.simplify();
    for (int i = 0; ; i++)
    {
        FXString token = text.section(' ', i);
        if (token.empty())
        {
            break;
        }
        FXString key = token.before('=').lower(), value = token.after('=');
        if (key == "fill")
        {
            effect.fill = value.lower();
        }
        else if (key == "colors" || key == "colours")
        {
            for (int c = 0; ; c++)
            {
                FXString part = value.section(',', c);
                FXColor color;
                if (part.empty())
                {
                    break;
                }
                if (parseEffectColor(part, color))
                {
                    effect.colors.push_back(color);
                }
            }
        }
        else if (key == "direction")
        {
            effect.direction = value.lower();
        }
        else if (key == "positions")
        {
            std::vector<FXdouble> positions;
            FXbool valid = true;
            for (int p = 0; p <= value.contains(','); ++p)
            {
                FXString part = value.section(',', p);
                double position = 0;
                if (!themeNumberParse(part, position) || position < 0 ||
                    position > 1 || (!positions.empty() && position <= positions.back()))
                    valid = false;
                positions.push_back(position);
            }
            if (valid) effect.positions.swap(positions);
        }
        else if (key == "midpoints")
        {
            std::vector<FXdouble> midpoints;
            FXbool valid = true;
            for (int p = 0; p <= value.contains(','); ++p)
            {
                FXString part = value.section(',', p);
                double middle = 0;
                if (!themeNumberParse(part, middle) || middle <= 0 || middle >= 1)
                    valid = false;
                midpoints.push_back(middle);
            }
            if (valid) effect.midpoints.swap(midpoints);
        }
        else if (key == "angle")
        {
            double angle = 0;
            if (themeNumberParse(value, angle))
            {
                effect.angle = fmod(fmod(angle, 360) + 360, 360);
                effect.angled = true;
            }
        }
        else if (key == "pattern")
        {
            static const char* const names[] = {"", "stripes", "vertical-stripes", "diagonal-stripes", "checks",
                                                 "grid", "dots", "diamonds", "crosshatch"};
            for (int p = 1; p < (int)ARRAYNUMBER(names); p++)
            {
                if (value.lower() == names[p])
                {
                    effect.pattern = p;
                }
            }
        }
        else if (key == "pattern_image")
        {
            FXString relative;
            if (BackgroundEffect::textureRelativePath(value, relative))
                effect.patternImage = BackgroundEffect::textureReference(relative);
        }
        else if (key == "size")
        {
            effect.size = FXCLAMP(4, FXIntVal(value), 256);
        }
        else if (key == "texture")
        {
            // Names only: textures are looked up in known folders, never by arbitrary path
            FXString relative;
            if (BackgroundEffect::textureRelativePath(value, relative))
                effect.texture = BackgroundEffect::textureReference(relative);
        }
        else if (key == "strength")
        {
            effect.strength = FXCLAMP(0, FXIntVal(value), 100);
        }
        else if (key == "texture_colors")
        {
            effect.originalColors = value.lower() == "original";
        }
        else if (key == "pattern_colors")
        {
            effect.patternOriginalColors = value.lower() != "theme";
        }
        else if (key == "rows")
        {
            effect.rows = value.lower() != "off";
        }
    }
    return effect;
}

FXColor mixColor(FXColor a, FXColor b, double t)
{
    return FXRGB((int)(FXREDVAL(a) + (FXREDVAL(b) - (int)FXREDVAL(a)) * t + 0.5),
                 (int)(FXGREENVAL(a) + (FXGREENVAL(b) - (int)FXGREENVAL(a)) * t + 0.5),
                 (int)(FXBLUEVAL(a) + (FXBLUEVAL(b) - (int)FXBLUEVAL(a)) * t + 0.5));
}

FXColor offsetColor(FXColor color, int dr, int dg, int db, double scale)
{
    return FXRGB(FXCLAMP(0, (int)((FXREDVAL(color) + dr) * scale), 255),
                 FXCLAMP(0, (int)((FXGREENVAL(color) + dg) * scale), 255),
                 FXCLAMP(0, (int)((FXBLUEVAL(color) + db) * scale), 255));
}

FXbool patternCovers(int pattern, double x, double y, double s)
{
    const double line = FXMAX(1.0, s / 12.0);
    switch (pattern)
    {
    case PATTERN_STRIPES:
        return fmod(y, 2 * s) < s;
    case PATTERN_VSTRIPES:
        return fmod(x, 2 * s) < s;
    case PATTERN_DSTRIPES:
        return fmod(x + y, 2 * s) < s;
    case PATTERN_CHECKS:
        return (((int)(x / s)) + ((int)(y / s))) & 1;
    case PATTERN_GRID:
        return fmod(x, s) < line || fmod(y, s) < line;
    case PATTERN_DOTS:
    {
        double cx = fmod(x + (((int)(y / s)) & 1 ? s / 2 : 0), s) - s / 2, cy = fmod(y, s) - s / 2;
        return cx * cx + cy * cy < s * s * 0.04;
    }
    case PATTERN_DIAMONDS:
        return fabs(fmod(x, s) - s / 2) + fabs(fmod(y, s) - s / 2) < s * 0.28;
    case PATTERN_CROSSHATCH:
        return fmod(x + y, s) < line || fmod(x - y + 4096 * s, s) < line;
    }
    return false;
}

// A theme's own copy takes precedence; otherwise bundled tiles precede user tiles.
FXString findTile(const FXString& name, const FXString& assetRoot, FXbool pattern)
{
    FXString relative;
    if (!BackgroundEffect::textureRelativePath(name, relative)) return FXString::null;
    FXString kind = pattern ? "patterns" : "textures";
    FXString candidates[] =
    {
        assetRoot.empty() ? FXString::null : assetRoot + PATHSEPSTRING + kind + PATHSEPSTRING + relative,
        assetRoot.empty() || pattern ? FXString::null : assetRoot + PATHSEPSTRING + relative,
        FXPath::directory(execpath) + "/../share/swordfish/" + kind + "/" + relative,
        xf_userdatahome() + PATHSEPSTRING + kind + PATHSEPSTRING + relative,
        pattern ? FXString::null : xdgconfighome + PATHSEPSTRING XFECONFIGPATH "/textures/" + relative
    };
    for (const FXString& candidate : candidates)
    {
        if (candidate.empty()) continue;
        FXString path = candidate + ".png";
        if (xf_existfile(path)) return FXPath::absolute(path);
        FXDir directory;
        if (!directory.open(FXPath::directory(candidate))) continue;
        FXString match;
        while (directory.next())
        {
            FXString entry = directory.name();
            if (FXPath::title(entry) == FXPath::name(candidate) && FXPath::extension(entry).lower() == "png" &&
                (match.empty() || entry < match))
                match = entry;
        }
        if (!match.empty()) return FXPath::absolute(FXPath::directory(candidate) + PATHSEPSTRING + match);
    }
    return "";
}
}

BackgroundEffect BackgroundEffect::parse(const FXString& spec)
{
    return parseEffect(spec);
}

FXString BackgroundEffect::serialize() const
{
    FXString result = "fill=" + fill;
    if (!colors.empty())
    {
        result += " colors=";
        for (size_t i = 0; i < colors.size(); ++i)
        {
            if (i) result += ',';
            FXColor color = colors[i];
            result += FXString().format("#%02X%02X%02X", FXREDVAL(color), FXGREENVAL(color), FXBLUEVAL(color));
            if (FXALPHAVAL(color) != 255) result += FXString().format("%02X", FXALPHAVAL(color));
        }
    }
    if (positions.size() == colors.size() && positions.size() > 1)
    {
        result += " positions=";
        for (size_t i = 0; i < positions.size(); ++i)
        {
            if (i) result += ',';
            result += themeNumberText(positions[i], 6);
        }
    }
    if (midpoints.size() + 1 == colors.size())
    {
        result += " midpoints=";
        for (size_t i = 0; i < midpoints.size(); ++i)
        {
            if (i) result += ',';
            result += themeNumberText(midpoints[i], 6);
        }
    }
    result += " direction=" + direction;
    if (angled || direction == "linear") result += " angle=" + themeNumberText(angle, 2);
    static const char* const names[] = {"", "stripes", "vertical-stripes", "diagonal-stripes", "checks",
                                        "grid", "dots", "diamonds", "crosshatch"};
    if (!patternImage.empty())
        result += " pattern_image=" + patternImage + " pattern_colors=" + (patternOriginalColors ? "original" : "theme");
    else if (pattern > 0 && pattern < static_cast<int>(ARRAYNUMBER(names))) result += " pattern=" + FXString(names[pattern]);
    result += FXString().format(" size=%.0f", size);
    if (!texture.empty()) result += " texture=" + texture;
    result += FXString().format(" strength=%d texture_colors=%s rows=%s", strength,
                                 originalColors ? "original" : "theme", rows ? "on" : "off");
    return result;
}

FXbool BackgroundEffect::validTextureName(const FXString& name)
{
    FXString relative;
    return textureRelativePath(name, relative);
}

FXString BackgroundEffect::textureReference(const FXString& relative)
{
    FXString result;
    for (FXint i = 0; i < relative.length(); ++i)
    {
        unsigned char c = static_cast<unsigned char>(relative[i]);
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '/')
            result += c;
        else
            result += FXString().format("%%%02X", c);
    }
    FXString checked;
    return textureRelativePath(result, checked) ? result : FXString::null;
}

FXbool BackgroundEffect::textureRelativePath(const FXString& reference, FXString& relative)
{
    relative.clear();
    if (reference.empty() || reference.length() > 4096) return false;
    FXString component;
    FXint depth = 0;
    for (FXint i = 0; i <= reference.length(); ++i)
    {
        if (i == reference.length() || reference[i] == '/')
        {
            if (component.empty() || component == "." || component == ".." ||
                component.length() > 255 || ++depth > 9)
                return false;
            if (!relative.empty()) relative += '/';
            relative += component;
            component.clear();
            continue;
        }
        unsigned char c = static_cast<unsigned char>(reference[i]);
        if (c == '%')
        {
            if (i + 2 >= reference.length() || !isxdigit(static_cast<unsigned char>(reference[i + 1])) ||
                !isxdigit(static_cast<unsigned char>(reference[i + 2])))
                return false;
            c = static_cast<unsigned char>(strtoul(reference.mid(i + 1, 2).text(), NULL, 16));
            i += 2;
        }
        else if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                   c == '-' || c == '_' || c == '.'))
            return false;
        if (c < 32 || c == 127 || c == '/' || c == '\\') return false;
        component += static_cast<FXchar>(c);
    }
    return true;
}

enum GraphicKind { TEXTURE_GRAPHIC, PATTERN_GRAPHIC, IMAGE_GRAPHIC };

static FXbool prepareTileDestination(const FXString& base, const FXString& reference,
                                     FXString& destination, FXString& error, GraphicKind kind)
{
    FXString relative;
    if (!BackgroundEffect::textureRelativePath(reference, relative))
    {
        error = kind == IMAGE_GRAPHIC ? _("Invalid image name or category.") :
                kind == PATTERN_GRAPHIC ? _("Invalid pattern name or category.") : _("Invalid texture name or category.");
        return false;
    }
    FXString directory = FXPath::absolute(base);
    if (xf_islink(directory) || xf_mkpath(directory.text(), 0755) != 0 || !xf_isdirectory(directory))
    {
        error = (kind == IMAGE_GRAPHIC ? _("Cannot create image folder: ") :
                 kind == PATTERN_GRAPHIC ? _("Cannot create pattern folder: ") : _("Cannot create texture folder: ")) + directory;
        return false;
    }
    for (FXint i = 0; i < relative.contains('/'); ++i)
    {
        directory += PATHSEPSTRING + relative.section('/', i);
        if (xf_islink(directory) || xf_mkpath(directory.text(), 0755) != 0 || !xf_isdirectory(directory))
        {
            error = (kind == IMAGE_GRAPHIC ? _("Cannot create image folder: ") :
                     kind == PATTERN_GRAPHIC ? _("Cannot create pattern folder: ") : _("Cannot create texture folder: ")) + directory;
            return false;
        }
    }
    destination = directory + PATHSEPSTRING + relative.rafter('/') + (kind == IMAGE_GRAPHIC ? "" : ".png");
    if (xf_islink(destination))
    {
        error = (kind == IMAGE_GRAPHIC ? _("Image destination is a symbolic link: ") :
                 kind == PATTERN_GRAPHIC ? _("Pattern destination is a symbolic link: ") :
                                           _("Texture destination is a symbolic link: ")) + destination;
        return false;
    }
    return true;
}

FXbool BackgroundEffect::prepareTextureDestination(const FXString& base, const FXString& reference,
                                                    FXString& destination, FXString& error)
{
    return prepareTileDestination(base, reference, destination, error, TEXTURE_GRAPHIC);
}

FXbool BackgroundEffect::preparePatternDestination(const FXString& base, const FXString& reference,
                                                    FXString& destination, FXString& error)
{
    return prepareTileDestination(base, reference, destination, error, PATTERN_GRAPHIC);
}

FXbool BackgroundEffect::prepareImageDestination(const FXString& base, const FXString& reference,
                                                  FXString& destination, FXString& error)
{
    return prepareTileDestination(base, reference, destination, error, IMAGE_GRAPHIC);
}

FXbool BackgroundEffect::copyGraphic(const FXString& source, const FXString& destination,
                                     FXbool replace, FXString& error)
{
    error.clear();
    int input = open(source.text(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (input < 0)
    {
        error = source + ": " + strerror(errno);
        return false;
    }
    struct stat status;
    if (fstat(input, &status) != 0 || !S_ISREG(status.st_mode))
    {
        error = _("Cannot read graphic source: ") + source;
        if (close(input) != 0) error += "\n" + FXString(strerror(errno));
        return false;
    }
    FXString staged = destination;
    std::vector<char> directory;
    if (replace)
    {
        FXString pattern = FXPath::directory(destination) + "/.swordfish-graphic-XXXXXX";
        directory.assign(pattern.text(), pattern.text() + pattern.length() + 1);
        if (!mkdtemp(directory.data()))
        {
            error = _("Cannot create graphic staging folder: ") + FXString(strerror(errno));
            if (close(input) != 0) error += "\n" + FXString(strerror(errno));
            return false;
        }
        staged = FXString(directory.data()) + "/graphic";
    }
    int output = open(staged.text(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, status.st_mode & 0777);
    FXbool created = output >= 0;
    int failure = output < 0 ? errno : 0;
    char buffer[65536];
    while (!failure)
    {
        ssize_t count = read(input, buffer, sizeof(buffer));
        if (count < 0)
        {
            if (errno == EINTR) continue;
            failure = errno;
            break;
        }
        if (!count) break;
        ssize_t offset = 0;
        while (offset < count)
        {
            ssize_t written = write(output, buffer + offset, count - offset);
            if (written < 0 && errno == EINTR) continue;
            if (written <= 0) { failure = written < 0 ? errno : EIO; break; }
            offset += written;
        }
    }
    if (close(input) != 0 && !failure) failure = errno;
    if (output >= 0 && close(output) != 0 && !failure) failure = errno;
    if (!failure && replace && rename(staged.text(), destination.text()) != 0) failure = errno;
    if (failure) error = _("Cannot copy graphic: ") + destination + ": " + strerror(failure);
    if (created && (failure || replace) && unlink(staged.text()) != 0 && errno != ENOENT)
    {
        if (!error.empty()) error += "\n";
        error += _("Cannot remove temporary graphic: ") + staged + ": " + strerror(errno);
    }
    if (replace && rmdir(directory.data()) != 0)
    {
        if (!error.empty()) error += "\n";
        error += _("Cannot remove graphic staging folder: ") + FXString(directory.data()) + ": " + strerror(errno);
    }
    return error.empty();
}

FXString BackgroundEffect::texturePath(const FXString& name, const FXString& assetRoot)
{
    return validTextureName(name) ? findTile(name, assetRoot, false) : FXString::null;
}

FXString BackgroundEffect::patternPath(const FXString& name, const FXString& assetRoot)
{
    return validTextureName(name) ? findTile(name, assetRoot, true) : FXString::null;
}

static FXbool validTileHeader(const FXString& path, FXString& error, FXbool pattern)
{
    FILE* file = fopen(path.text(), "rb");
    if (!file)
    {
        error = path + ": " + strerror(errno);
        return false;
    }
    unsigned char header[24];
    size_t read = fread(header, 1, sizeof(header), file);
    FXbool failed = ferror(file);
    fclose(file);
    FXbool png = read == sizeof(header) && memcmp(header, "\x89PNG\r\n\x1a\n", 8) == 0 &&
                  memcmp(header + 12, "IHDR", 4) == 0;
    FXuint width = png ? (static_cast<FXuint>(header[16]) << 24 | static_cast<FXuint>(header[17]) << 16 |
                          static_cast<FXuint>(header[18]) << 8 | header[19]) : 0;
    FXuint height = png ? (static_cast<FXuint>(header[20]) << 24 | static_cast<FXuint>(header[21]) << 16 |
                           static_cast<FXuint>(header[22]) << 8 | header[23]) : 0;
    struct stat status;
    if (failed || stat(path.text(), &status) != 0 || !S_ISREG(status.st_mode) || status.st_size > 16 * 1024 * 1024 ||
        !png || !width || !height || width > 1024 || height > 1024)
    {
        error = pattern ? _("A pattern must be a PNG image of at most 1024 x 1024 pixels and 16 MB.") :
                          _("A texture must be a PNG image of at most 1024 x 1024 pixels and 16 MB.");
        return false;
    }
    return true;
}

FXbool BackgroundEffect::validateTextureHeader(const FXString& path, FXString& error)
{
    return validTileHeader(path, error, false);
}

FXbool BackgroundEffect::validatePatternHeader(const FXString& path, FXString& error)
{
    return validTileHeader(path, error, true);
}

static FXbool validateTile(FXApp* app, const FXString& path, FXString& error, FXbool pattern)
{
    if (!validTileHeader(path, error, pattern)) return false;
    FXFileStream stream;
    FXPNGImage image(app, NULL, IMAGE_KEEP);
    if (!stream.open(path, FXStreamLoad) || !image.loadPixels(stream) || !image.getData())
    {
        error = (pattern ? _("The PNG pattern could not be decoded: ") :
                           _("The PNG texture could not be decoded: ")) + path;
        return false;
    }
    return true;
}

FXbool BackgroundEffect::validateTexture(FXApp* app, const FXString& path, FXString& error)
{
    return validateTile(app, path, error, false);
}

FXbool BackgroundEffect::validatePattern(FXApp* app, const FXString& path, FXString& error)
{
    return validateTile(app, path, error, true);
}

static FXbool importTile(FXApp* app, const FXString& source, const FXString& name,
                         FXbool allowIdentical, FXString& error, FXbool pattern, FXbool replaceExisting)
{
    if (!BackgroundEffect::validTextureName(name))
    {
        error = pattern ? _("Invalid pattern name or category.") : _("Invalid texture name or category.");
        return false;
    }
    if (!validateTile(app, source, error, pattern)) return false;
    FXString existing = pattern ? BackgroundEffect::patternPath(name) : BackgroundEffect::texturePath(name);
    if (!existing.empty())
    {
        FXbool same = allowIdentical;
        if (same)
        {
            std::ifstream a(source.text(), std::ios::binary), b(existing.text(), std::ios::binary);
            same = a && b;
            if (same)
            {
                std::istreambuf_iterator<char> ia(a), ib(b), end;
                while (ia != end && ib != end && *ia == *ib) { ++ia; ++ib; }
                same = ia == end && ib == end;
            }
            if (a.bad() || b.bad())
            {
                error = (pattern ? _("Cannot read pattern: ") : _("Cannot read texture: ")) + existing;
                return false;
            }
        }
        if (same) return true;
        if (replaceExisting)
        {
            FXString directory = xf_userdatahome() + PATHSEPSTRING + (pattern ? "patterns" : "textures");
            FXString destination;
            FXbool prepared = pattern ?
                prepareTileDestination(directory, name, destination, error, PATTERN_GRAPHIC) :
                prepareTileDestination(directory, name, destination, error, TEXTURE_GRAPHIC);
            if (!prepared) return false;
            if (FXPath::absolute(existing) != FXPath::absolute(destination))
            {
                error = pattern ? _("Built-in or theme patterns cannot be replaced here. Please use another name.") :
                                  _("Built-in or theme textures cannot be replaced here. Please use another name.");
                return false;
            }
            if (!BackgroundEffect::copyGraphic(source, destination, true, error)) return false;
            appLog(APP_LOG_SETTINGS, pattern ? "theme-pattern-imported" : "theme-texture-imported",
                   name + " from \"" + source + "\"");
            return true;
        }
        error = pattern ? _("Pattern name already exists. Please use another name.") :
                          _("Texture name already exists. Please use another name.");
        return false;
    }
    FXString directory = xf_userdatahome() + PATHSEPSTRING + (pattern ? "patterns" : "textures");
    FXString destination;
    if (!prepareTileDestination(directory, name, destination, error, pattern ? PATTERN_GRAPHIC : TEXTURE_GRAPHIC)) return false;
    if (!BackgroundEffect::copyGraphic(source, destination, false, error)) return false;
    appLog(APP_LOG_SETTINGS, pattern ? "theme-pattern-imported" : "theme-texture-imported",
           name + " from \"" + source + "\"");
    return true;
}

FXbool BackgroundEffect::importTexture(FXApp* app, const FXString& source, const FXString& name,
                                       FXbool allowIdentical, FXString& error, FXbool replaceExisting)
{
    return importTile(app, source, name, allowIdentical, error, false, replaceExisting);
}

FXbool BackgroundEffect::importPattern(FXApp* app, const FXString& source, const FXString& name,
                                      FXbool allowIdentical, FXString& error, FXbool replaceExisting)
{
    return importTile(app, source, name, allowIdentical, error, true, replaceExisting);
}


void IconList::setBackgroundEffect(const FXString& spec, const FXString& assetRoot)
{
    backgroundEffect = spec;
    backgroundEffect.trim();
    effectAssetRoot = assetRoot;
    clearBackgroundEffect();
    update();
}

const BackgroundOverlay* IconList::imageOverlay(int& x, int& y, FXuint& serial) const
{
    if (previewOverlay)
    {
        x = previewOverlayX;
        y = previewOverlayY;
        serial = 0;
        return previewOverlay->pixels.empty() ? NULL : previewOverlay;
    }
    return windowBackground(this, x, y, &serial);
}


void IconList::clearBackgroundEffect()
{
    for (int i = 0; i < 4; i++)
    {
        delete effectLayers[i];
        effectLayers[i] = NULL;
    }
    FXFREE(&effectBase);
    effectWidth = effectHeight = 0;
}

void IconList::setHighlightColor(FXColor color)
{
    if (highlightColor != color)
    {
        highlightColor = color;
        highlightSortColor = offsetColor(color, 0, 0, 0, DARKEN_SORT);
        clearBackgroundEffect();
        update();
    }
}

void IconList::setBackColor(FXColor color)
{
    sortColor = offsetColor(color, 0, 0, 0, DARKEN_SORT);
    FXScrollArea::setBackColor(color);
}


// Compute the plain effect pixels for the current window size
void IconList::buildBackgroundEffect()
{
    clearBackgroundEffect();
    const int w = FXMAX(1, getWidth()), h = FXMAX(1, getHeight());
    if (!FXMALLOC(&effectBase, FXColor, w * h))
    {
        return;
    }
    effectWidth = w;
    effectHeight = h;
    effectBackColor = backColor;

    EffectSpec effect = parseEffect(backgroundEffect);
    effectRows = effect.rows;
    std::vector<FXColor> stops = effect.colors;
    if (stops.empty())
    {
        stops.push_back(backColor);
    }
    if (stops.size() < 2)
    {
        stops.push_back(effect.fill == "pattern" ? makeShadowColor(stops[0]) : stops[0]);
    }
    for (FXColor& stop : stops)
        stop = mixColor(backColor, stop, FXALPHAVAL(stop) / 255.0);
    std::vector<FXdouble> positions = effect.positions;
    if (positions.size() != stops.size() || positions.front() != 0 || positions.back() != 1)
    {
        positions.clear();
        for (size_t i = 0; i < stops.size(); ++i) positions.push_back(i / static_cast<double>(stops.size() - 1));
    }

    std::unique_ptr<FXPNGImage> patternImage;
    FXint patternWidth = 0, patternHeight = 0;
    if (effect.fill == "pattern" && !effect.patternImage.empty())
    {
        FXString path = findTile(effect.patternImage, effectAssetRoot, true), error;
        if (path.empty())
            appLog(APP_LOG_ERRORS, "theme-pattern-missing", effect.patternImage);
        else if (!validTileHeader(path, error, true))
            appLog(APP_LOG_ERRORS, "theme-pattern-invalid", path + ": " + error);
        else
        {
            std::unique_ptr<FXPNGImage> image(new FXPNGImage(getApp(), NULL, IMAGE_KEEP));
            FXFileStream stream;
            if (!stream.open(path, FXStreamLoad) || !image->loadPixels(stream) || !image->getData())
                appLog(APP_LOG_ERRORS, "theme-pattern-invalid", path);
            else
            {
                patternWidth = FXMAX(1, static_cast<FXint>(effect.size));
                patternHeight = FXMAX(1, static_cast<FXint>(effect.size * image->getHeight() / image->getWidth() + 0.5));
                patternImage = std::move(image);
            }
        }
    }

    const double radians = effect.angle * 3.14159265358979323846 / 180.0;
    const double angleX = cos(radians), angleY = sin(radians);
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            FXColor color = stops[0];
            if (effect.fill == "gradient")
            {
                double t;
                if (effect.angled || effect.direction == "linear")
                {
                    double span = fabs(angleX) + fabs(angleY);
                    t = 0.5 + (((double)x / FXMAX(1, w - 1) - 0.5) * angleX +
                                ((double)y / FXMAX(1, h - 1) - 0.5) * angleY) / span;
                    t = FXCLAMP(0.0, t, 1.0);
                }
                else if (effect.direction == "horizontal")
                {
                    t = (double)x / FXMAX(1, w - 1);
                }
                else if (effect.direction == "diagonal")
                {
                    t = ((double)x / FXMAX(1, w - 1) + (double)y / FXMAX(1, h - 1)) / 2;
                }
                else if (effect.direction == "radial")
                {
                    double dx = (x - w / 2.0) / (w / 2.0), dy = (y - h / 2.0) / (h / 2.0);
                    t = FXMIN(1.0, sqrt(dx * dx + dy * dy) / sqrt(2.0));
                }
                else
                {
                    t = (double)y / FXMAX(1, h - 1);
                }
                size_t stop = 0;
                while (stop + 2 < stops.size() && t > positions[stop + 1]) ++stop;
                double position = (t - positions[stop]) / (positions[stop + 1] - positions[stop]);
                if (effect.midpoints.size() + 1 == stops.size())
                {
                    double middle = effect.midpoints[stop];
                    position = position <= middle ? 0.5 * position / middle :
                               0.5 + 0.5 * (position - middle) / (1 - middle);
                }
                color = mixColor(stops[stop], stops[stop + 1], position);
            }
            else if (effect.fill == "pattern" && patternImage)
            {
                FXint px = (x % patternWidth) * patternImage->getWidth() / patternWidth;
                FXint py = (y % patternHeight) * patternImage->getHeight() / patternHeight;
                FXColor mask = patternImage->getData()[py * patternImage->getWidth() + px];
                if (effect.patternOriginalColors)
                    color = mixColor(stops[0], mask, FXALPHAVAL(mask) / 255.0);
                else
                {
                    double luminance = (FXREDVAL(mask) * 299 + FXGREENVAL(mask) * 587 + FXBLUEVAL(mask) * 114) /
                                       255000.0;
                    color = mixColor(stops[0], stops[1], luminance * FXALPHAVAL(mask) / 255.0);
                }
            }
            else if (effect.fill == "pattern" && effect.patternImage.empty() && effect.pattern != PATTERN_NONE)
            {
                // 4x supersampling keeps diagonal and round edges smooth
                int hits = 0;
                for (int s = 0; s < 4; s++)
                {
                    hits += patternCovers(effect.pattern, x + 0.25 + 0.5 * (s & 1), y + 0.25 + 0.5 * (s >> 1),
                                          effect.size);
                }
                color = mixColor(stops[0], stops[1], hits / 4.0);
            }
            effectBase[y * w + x] = color;
        }
    }

    // Tinted tiles modulate brightness around their own average, keeping the colours underneath
    FXString path = effect.texture.empty() ? FXString() : findTile(effect.texture, effectAssetRoot, false);
    if (!effect.texture.empty() && effect.strength > 0 && path.empty())
        appLog(APP_LOG_ERRORS, "theme-texture-missing", effect.texture);
    if (!path.empty() && effect.strength > 0)
    {
        FXFileStream stream;
        FXPNGImage tile(getApp(), NULL, IMAGE_KEEP);
        FXString error;
        if (!validTileHeader(path, error, false))
            appLog(APP_LOG_ERRORS, "theme-texture-invalid", path + ": " + error);
        else if (stream.open(path, FXStreamLoad) && tile.loadPixels(stream) && tile.getData() &&
            tile.getWidth() > 0 && tile.getHeight() > 0 && tile.getWidth() <= 1024 && tile.getHeight() <= 1024)
        {
            const int tw = tile.getWidth(), th = tile.getHeight();
            const double amount = effect.strength / 100.0;
            if (effect.originalColors)
            {
                // The tile's own colours are painted over the fill; its alpha keeps transparent areas plain
                for (int y = 0; y < h; y++)
                {
                    for (int x = 0; x < w; x++)
                    {
                        FXColor c = tile.getData()[(y % th) * tw + (x % tw)];
                        effectBase[y * w + x] = mixColor(effectBase[y * w + x], c, amount * FXALPHAVAL(c) / 255.0);
                    }
                }
            }
            else
            {
                std::vector<int> luma(tw * th);
                double total = 0;
                for (int i = 0; i < tw * th; i++)
                {
                    FXColor c = tile.getData()[i];
                    luma[i] = (FXREDVAL(c) * 299 + FXGREENVAL(c) * 587 + FXBLUEVAL(c) * 114) / 1000;
                    total += luma[i];
                }
                const int mean = (int)(total / (tw * th) + 0.5);
                for (int y = 0; y < h; y++)
                {
                    for (int x = 0; x < w; x++)
                    {
                        int index = (y % th) * tw + (x % tw);
                        int delta = (int)((luma[index] - mean) * amount * FXALPHAVAL(tile.getData()[index]) / 255.0);
                        effectBase[y * w + x] = offsetColor(effectBase[y * w + x], delta, delta, delta, 1.0);
                    }
                }
            }
        }
        else
            appLog(APP_LOG_ERRORS, "theme-texture-invalid", path);
    }

    effectOverlay = imageOverlay(effectOverlayX, effectOverlayY, effectOverlaySerial);
    if (effectOverlay)
    {
        effectOverlay->blend(effectBase, w, h, effectOverlayX, effectOverlayY);
    }

    double r = 0, g = 0, b = 0;
    for (int i = 0; i < w * h; i++)
    {
        r += FXREDVAL(effectBase[i]);
        g += FXGREENVAL(effectBase[i]);
        b += FXBLUEVAL(effectBase[i]);
    }
    effectAverage = FXRGB((int)(r / (w * h)), (int)(g / (w * h)), (int)(b / (w * h)));
}


// Server-side image for a layer, derived from the plain effect on first use
FXIcon* BackgroundEffect::preview(FXComposite* parent, const FXString& spec, FXColor background, FXint size,
                                  const FXString& assetRoot)
{
    FXuint column = FileList::ID_COL_NAME;
    IconList list(parent, &column, 1, NULL, 0, FRAME_NONE, 0, 0, size, size);
    list.hide();
    list.setBackColor(background);
    list.setBackgroundEffect(spec, assetRoot);
    list.buildBackgroundEffect();
    FXColor* pixels = NULL;
    if (!list.effectBase || !FXMEMDUP(&pixels, list.effectBase, FXColor, size * size))
        throw FXMemoryException(_("Unable to create texture preview"));
    FXIcon* icon = new FXIcon(parent->getApp(), pixels, 0, IMAGE_KEEP | IMAGE_OWNED, size, size);
    icon->create();
    return icon;
}

FXImage* IconList::getEffectLayer(int layer)
{
    int overlayX = 0, overlayY = 0;
    FXuint overlaySerial = 0;
    const BackgroundOverlay* overlay = imageOverlay(overlayX, overlayY, overlaySerial);
    if (!effectBase || effectWidth != FXMAX(1, getWidth()) || effectHeight != FXMAX(1, getHeight()) ||
        effectBackColor != backColor || overlay != effectOverlay || (overlay && (overlayX != effectOverlayX ||
        overlayY != effectOverlayY || overlaySerial != effectOverlaySerial)))
    {
        buildBackgroundEffect();
    }
    if (!effectBase || layer < 0 || layer > 3)
    {
        return NULL;
    }
    if (!effectLayers[layer])
    {
        // Alternate rows keep the theme's own highlight step; sorted columns darken as usual
        FXbool row = (layer & 1) && effectRows;
        int dr = row ? (int)FXREDVAL(highlightColor) - (int)FXREDVAL(backColor) : 0;
        int dg = row ? (int)FXGREENVAL(highlightColor) - (int)FXGREENVAL(backColor) : 0;
        int db = row ? (int)FXBLUEVAL(highlightColor) - (int)FXBLUEVAL(backColor) : 0;
        double scale = (layer & 2) ? DARKEN_SORT : 1.0;
        FXColor* data;
        if (!FXMALLOC(&data, FXColor, effectWidth * effectHeight))
        {
            return NULL;
        }
        for (int i = 0; i < effectWidth * effectHeight; i++)
        {
            data[i] = layer ? offsetColor(effectBase[i], dr, dg, db, scale) : effectBase[i];
        }
        effectLayers[layer] = new FXImage(getApp(), data, IMAGE_OWNED, effectWidth, effectHeight);
        effectLayers[layer]->create();
    }
    return effectLayers[layer];
}


void IconList::fillBackground(FXDC& dc, int x, int y, int w, int h, int layer, FXColor solid)
{
    if (w <= 0 || h <= 0)
    {
        return;
    }
    int overlayX, overlayY;
    FXuint overlaySerial;
    FXImage* image = backgroundEffect.empty() && !imageOverlay(overlayX, overlayY, overlaySerial) ?
                     NULL : getEffectLayer(layer);
    if (!image)
    {
        dc.setForeground(layer ? solid : backColor);
        dc.fillRectangle(x, y, w, h);
        return;
    }
    int x0 = FXMAX(0, x), y0 = FXMAX(0, y);
    int x1 = FXMIN(effectWidth, x + w), y1 = FXMIN(effectHeight, y + h);
    if (x1 > x0 && y1 > y0)
    {
        dc.drawArea(image, x0, y0, x1 - x0, y1 - y0, x0, y0);
    }
}


// Determine content height of icon list
int IconList::getContentHeight()
{
    if (flags & FLAG_RECALC)
    {
        recompute();
    }
    return nrows * itemHeight + getBackgroundGutter();
}


// Recalculate layout
void IconList::layout()
{
    applyColumnWidths();
    // Update scroll bars
    FXScrollArea::layout();

    // In detail mode
    if (!(options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)))
    {
        header->position(0, 0, FXMAX(1, viewport_w - getBackgroundGutter()), header->getDefaultHeight());
        header->show();
    }
    else
    {
        header->hide();
    }

    // Set line size
    vertical->setLine(itemHeight);
    horizontal->setLine(itemSpace);

    // We were supposed to make this item viewable
    if (0 <= viewable)
    {
        makeItemVisible(viewable);
    }

    placeInlineEditor(true);

    // Force repaint
    update();

    flags &= ~FLAG_DIRTY;
}


// Changed size:- this is a bit tricky, because
// we don't want to re-measure the items, but the content
// size has changed because the number of rows/columns has...
void IconList::resize(int w, int h)
{
    int nr = nrows;
    int nc = ncols;

    if ((w != width) || (h != height))
    {
        getrowscols(nrows, ncols, w, h);
        if ((nr != nrows) || (nc != ncols))
        {
            update();
        }
    }
    FXScrollArea::resize(w, h);
}


// Changed size and/or pos:- this is a bit tricky, because
// we don't want to re-measure the items, but the content
// size has changed because the number of rows/columns has...
void IconList::position(int x, int y, int w, int h)
{
    int nr = nrows;
    int nc = ncols;

    if ((w != width) || (h != height))
    {
        getrowscols(nrows, ncols, w, h);
        if ((nr != nrows) || (nc != ncols))
        {
            update();
        }
    }
    FXScrollArea::position(x, y, w, h);
}


// A header button was clicked : pass the message to the target
long IconList::onCmdHeaderClicked(FXObject*, FXSelector, void* ptr)
{
    if (target && target->tryHandle(this, FXSEL(SEL_COMMAND, message), ptr))
    {
    }
    return 1;
}


// Header subdivision has changed:- this is a bit tricky,
// we want to update the content size w/o re-measuring the items...
long IconList::onHeaderChanged(FXObject*, FXSelector, void* ptr)
{
    applyColumnWidths();
    // Obtain the main window width
    int width = (this->getShell())->getWidth();

    // Update the header relative sizes
    for (int hi = 0; hi < getNumHeaders(); hi++)
    {
        headerpct[hi] = (double)getHeaderSize(hi) / (double)width;
    }

    flags &= ~FLAG_RECALC;
    return 1;
}


// Header subdivision resize has been requested;
// we want to set the width of the header column
// to that of the widest item.
long IconList::onHeaderResize(FXObject*, FXSelector, void* ptr)
{
    int hi = (int)(FXival)ptr;
    // For detailed icon list
    if (!(options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)))
    {
        FXint nw = getHeaderFitWidth(hi);
        // Set new header width
        if ((nw > 0) && (nw != header->getItemSize(hi)))
        {
            header->setItemSize(hi, nw);
            flags &= ~FLAG_RECALC;
        }
    }
    applyColumnWidths();
    return 1;
}

FXint IconList::getHeaderFitWidth(FXint column) const
{
    FXString title = getHeaderText(column);
    FXint widest = header->getFont()->getTextWidth(title.text(), title.length()) + SIDE_SPACING + 20;
    for (FXint i = 0; i < items.no(); ++i)
    {
        FXString text = items[i]->label.section('\t', column);
        FXint size = font->getTextWidth(text.text(), text.length()) + SIDE_SPACING + 2;
        if (column == 0)
        {
            if (items[i]->miniIcon)
                size += items[i]->miniIcon->getWidth() + DETAIL_TEXT_SPACING + SIDE_SPACING / 2;
            if (items[i]->treeMark >= 0)
                size += items[i]->treeDepth * TREE_INDENT + TREE_MARK_W;
        }
        widest = FXMAX(widest, size);
    }
    return widest;
}


// Autosize name header in detailed mode
// Adjust width to longest file name size within min and max limits
// Note: name header has always index 0
void IconList::autosizeNameHeader(void)
{
    if (applyColumnWidths()) return;
    // Only apply in detailed list and when autosize is enabled
    if (!(options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)) && (options & ICONLIST_AUTOSIZE))
    {
        FXint nw = getHeaderFitWidth(0);
        // Set new header width
        if ((nw > 0) && (nw != header->getItemSize(0)))
        {
            // Limit header size
            if (nw < MIN_NAME_SIZE)
            {
                nw = MIN_NAME_SIZE;
            }
            if (nw > MAX_NAME_SIZE)
            {
                nw = MAX_NAME_SIZE;
            }
            header->setItemSize(0, nw);
            int width = (this->getShell())->getWidth();
            if (width > 0)
            {
                headerpct[0] = (double)nw / (double)width;
            }
        }
    }
}


// Set headers from array of strings
void IconList::setHeaders(const char** strings, int size)
{
    header->clearItems();
    header->fillItems(strings, NULL, size);
}


// Set headers from newline separated strings
void IconList::setHeaders(const FXString& strings, int size)
{
    header->clearItems();
    header->fillItems(strings, NULL, size);
}


// Append header caption
void IconList::appendHeader(const FXString& text, FXIcon* icon, int size)
{
    header->appendItem(text, icon, size);
}


// Remove header caption
void IconList::removeHeader(int index)
{
    if ((index < 0) || (header->getNumItems() <= index))
    {
        fprintf(stderr, "%s::removeHeader: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    header->removeItem(index);
}


// Change header caption
void IconList::setHeaderText(int index, const FXString& text)
{
    if ((index < 0) || (header->getNumItems() <= index))
    {
        fprintf(stderr, "%s::setHeaderText: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    header->setItemText(index, text);
}


// Get header caption
FXString IconList::getHeaderText(int index) const
{
    if ((index < 0) || (header->getNumItems() <= index))
    {
        fprintf(stderr, "%s::getHeaderText: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return header->getItemText(index);
}


// Change header icon
void IconList::setHeaderIcon(int index, FXIcon* icon)
{
    if ((index < 0) || (header->getNumItems() <= index))
    {
        fprintf(stderr, "%s::setHeaderIcon: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    header->setItemIcon(index, icon);
}


// Get header icon
FXIcon* IconList::getHeaderIcon(int index) const
{
    if ((index < 0) || (header->getNumItems() <= index))
    {
        fprintf(stderr, "%s::getHeaderIcon: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return header->getItemIcon(index);
}


// Change header size
void IconList::setHeaderSize(int index, int size)
{
    if ((index < 0) || (header->getNumItems() <= index))
    {
        appLog(APP_LOG_ERRORS, "icon-list-header-index-invalid",
               FXString(getClassName()) + "::setHeaderSize: " + FXStringVal(index));
        return;
    }
    header->setItemSize(index, size);
}


// Get header size
int IconList::getHeaderSize(int index) const
{
    if ((index < 0) || (header->getNumItems() <= index))
    {
        appLog(APP_LOG_ERRORS, "icon-list-header-index-invalid",
               FXString(getClassName()) + "::getHeaderSize: " + FXStringVal(index));
        return 0;
    }
    return header->getItemSize(index);
}


// Return number of headers
int IconList::getNumHeaders() const
{
    return header->getNumItems();
}


// Change item text
void IconList::setItemText(int index, const FXString& text)
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::setItemText: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    if (items[index]->getText() != text)
    {
        items[index]->setText(text);
        ++itemRevision;
        recalc();
    }
}


// Get item text
FXString IconList::getItemText(int index) const
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::getItemText: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return items[index]->getText();
}


// Set item icon
void IconList::setItemBigIcon(int index, FXIcon* icon, FXbool owned)
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::setItemBigIcon: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    if (items[index]->getBigIcon() != icon)
    {
        recalc();
    }
    items[index]->setBigIcon(icon, owned);
}


// Get item icon
FXIcon* IconList::getItemBigIcon(int index) const
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::getItemBigIcon: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return items[index]->getBigIcon();
}


// Set item icon
void IconList::setItemMiniIcon(int index, FXIcon* icon, FXbool owned)
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::setItemMiniIcon: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    if (items[index]->getMiniIcon() != icon)
    {
        recalc();
    }
    items[index]->setMiniIcon(icon, owned);
}


// Get item icon
FXIcon* IconList::getItemMiniIcon(int index) const
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::getItemMiniIcon: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return items[index]->getMiniIcon();
}


// Set item data
void IconList::setItemData(int index, void* ptr)
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::setItemData: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    items[index]->setData(ptr);
}


// Get item data
void* IconList::getItemData(int index) const
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::getItemData: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return items[index]->getData();
}


// True if item is current
FXbool IconList::isItemCurrent(int index) const
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::isItemCurrent: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return index == current;
}


// True if item is enabled
FXbool IconList::isItemEnabled(int index) const
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::isItemEnabled: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return items[index]->isEnabled();
}


// True if item (partially) visible
FXbool IconList::isItemVisible(int index) const
{
    FXbool vis = false;
    int x, y, hh;

    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::isItemVisible: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    if (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS))
    {
        if (options & ICONLIST_COLUMNS)
        {
            FXASSERT(ncols > 0);
            x = pos_x + itemSpace * (index % ncols);
            y = pos_y + itemHeight * (index / ncols);
        }
        else
        {
            FXASSERT(nrows > 0);
            x = pos_x + itemSpace * (index / nrows);
            y = pos_y + itemHeight * (index % nrows);
        }
        if ((0 < x + itemSpace) && (x < viewport_w) && (0 < y + itemHeight) && (y < viewport_h))
        {
            vis = true;
        }
    }
    else
    {
        hh = header->getDefaultHeight();
        y = pos_y + hh + index * itemHeight;
        if ((hh < y + itemHeight) && (y < viewport_h))
        {
            vis = true;
        }
    }
    return vis;
}


// Make item fully visible
void IconList::makeItemVisible(int index)
{
    int x, y, hh, px, py;

    if ((0 <= index) && (index < items.no()))
    {
        // Remember for later
        viewable = index;

        // Was realized
        if (xid)
        {
            // Force layout if dirty
            if (flags & FLAG_RECALC)
            {
                layout();
            }

            px = pos_x;
            py = pos_y;

            // Showing icon view
            if (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS))
            {
                if (options & ICONLIST_COLUMNS)
                {
                    FXASSERT(ncols > 0);
                    x = itemSpace * (index % ncols);
                    y = itemHeight * (index / ncols);
                }
                else
                {
                    FXASSERT(nrows > 0);
                    x = itemSpace * (index / nrows);
                    y = itemHeight * (index % nrows);
                }
                if (px + x + itemSpace >= viewport_w)
                {
                    px = viewport_w - x - itemSpace;
                }
                if (px + x <= 0)
                {
                    px = -x;
                }
                if (py + y + itemHeight >= viewport_h)
                {
                    py = viewport_h - y - itemHeight;
                }
                if (py + y <= 0)
                {
                    py = -y;
                }
            }
            // Showing list view
            else
            {
                hh = header->getDefaultHeight();
                y = hh + index * itemHeight;
                if (py + y + itemHeight >= viewport_h + hh)
                {
                    py = hh + viewport_h - y - itemHeight;
                }
                if (py + y <= hh)
                {
                    py = hh - y;
                }
            }

            // Scroll into view
            setPosition(px, py);

            // Done it
            viewable = -1;
        }
    }
}


// Hack to avoid displaying the allowTooltip in detailed mode when the mouse is not on the first column
// Get item at position x,y
int IconList::getItemAt(int x, int y, int state)
{
    int ix, iy;
    int r, c, index;

    if (getBackgroundGutter() &&
        (x >= viewport_w - getBackgroundGutter() || x - pos_x >= header->getDefaultWidth()))
    {
        allowTooltip = false;
        setDefaultCursor(getApp()->getDefaultCursor(DEF_ARROW_CURSOR));
        return -1;
    }
    y -= pos_y;
    x -= pos_x;

    // Update the allowTooltip variable
    allowTooltip = true;
    if (options & ICONLIST_STANDARD)
    {
        allowTooltip = false;
    }

    if (!(options & ICONLIST_STANDARD) && (single_click == SINGLE_CLICK_DIR_FILE))
    {
        // Don't change cursor while the wait cursor is displayed
        if (xf_setwaitcursor(getApp(), QUERY_CURSOR) == 0)
        {
            // Set arrow cursor if control or shift key is pressed
            if (state & (SHIFTMASK | CONTROLMASK))
            {
                setDefaultCursor(getApp()->getDefaultCursor(DEF_ARROW_CURSOR));
            }
            else
            {
                setDefaultCursor(getApp()->getDefaultCursor(DEF_HAND_CURSOR));
            }
        }
    }

    if (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS))
    {
        c = x / itemSpace;
        r = y / itemHeight;

        if ((c < 0) || (c >= ncols) || (r < 0) || (r >= nrows))
        {
            return -1;
        }

        index = (options & ICONLIST_COLUMNS) ? ncols * r + c : nrows * c + r;

        if ((index < 0) || (index >= items.no()))
        {
            return -1;
        }

        ix = itemSpace * c;
        iy = itemHeight * r;

        if (items[index]->hitItem(this, x - ix, y - iy) == 0)
        {
            return -1;
        }
    }
    else
    {
        // Update the allowTooltip variable
        if ((x == 0) || (x > header->getItemSize(0)))
        {
            allowTooltip = false;

            // Don't change cursor while the wait cursor is displayed
            if (xf_setwaitcursor(getApp(), QUERY_CURSOR) == 0)
            {
                setDefaultCursor(getApp()->getDefaultCursor(DEF_ARROW_CURSOR));
            }
        }

        y -= header->getDefaultHeight();
        if (y < 0)
        {
            return -1;
        }
        index = y / itemHeight;


        if ((index < 0) || (index >= items.no()))
        {
            return -1;
        }
    }
    return index;
}


// Compare strings up to n
static int comp(const FXString& s1, const FXString& s2, int n)
{
    const FXuchar* p1 = (const FXuchar*)s1.text();
    const FXuchar* p2 = (const FXuchar*)s2.text();
    int c1, c2;

    if (0 < n)
    {
        do
        {
            c1 = *p1++;
            if (c1 == '\t')
            {
                c1 = 0;
            }
            c2 = *p2++;
            if (c2 == '\t')
            {
                c2 = 0;
            }
        }
        while (--n && c1 && (c1 == c2));
        return c1 - c2;
    }
    return 0;
}


// Compare strings case insensitive up to n
static int compcase(const FXString& s1, const FXString& s2, int n)
{
    const FXuchar* p1 = (const FXuchar*)s1.text();
    const FXuchar* p2 = (const FXuchar*)s2.text();
    int c1, c2;

    if (0 < n)
    {
        do
        {
            c1 = Ascii::toLower(*p1++);
            if (c1 == '\t')
            {
                c1 = 0; // FIXME UTF8 version
            }
            c2 = Ascii::toLower(*p2++);
            if (c2 == '\t')
            {
                c2 = 0;
            }
        }
        while (--n && c1 && (c1 == c2));
        return c1 - c2;
    }
    return 0;
}


typedef int (*FXCompareFunc)(const FXString&, const FXString&, int);


// Get item by name
int IconList::findItem(const FXString& text, int start, FXuint flgs) const
{
    FXCompareFunc comparefunc;
    int index, len;

    if (0 < items.no())
    {
        comparefunc = (flgs & SEARCH_IGNORECASE) ? (FXCompareFunc)compcase : (FXCompareFunc)comp;
        len = (flgs & SEARCH_PREFIX) ? text.length() : 2147483647;
        if (flgs & SEARCH_BACKWARD)
        {
            if (start < 0)
            {
                start = items.no() - 1;
            }
            for (index = start; 0 <= index; index--)
            {
                if ((*comparefunc)(items[index]->getText(), text, len) == 0)
                {
                    return index;
                }
            }
            if (!(flgs & SEARCH_WRAP))
            {
                return -1;
            }
            for (index = items.no() - 1; start < index; index--)
            {
                if ((*comparefunc)(items[index]->getText(), text, len) == 0)
                {
                    return index;
                }
            }
        }
        else
        {
            if (start < 0)
            {
                start = 0;
            }
            for (index = start; index < items.no(); index++)
            {
                if ((*comparefunc)(items[index]->getText(), text, len) == 0)
                {
                    return index;
                }
            }
            if (!(flgs & SEARCH_WRAP))
            {
                return -1;
            }
            for (index = 0; index < start; index++)
            {
                if ((*comparefunc)(items[index]->getText(), text, len) == 0)
                {
                    return index;
                }
            }
        }
    }
    return -1;
}


// Type-to-find match: rows of expanded sub folders are labelled "sub/name", so compare the name only
static FXbool lookupMatches(const FXString& label, const FXString& text, FXbool ignorecase)
{
    FXString name = label.section('\t', 0);
    int slash = name.rfind(PATHSEPCHAR);
    if (slash >= 0)
    {
        name = name.mid(slash + 1, name.length());
    }
    return ignorecase ? (compcase(name, text, text.length()) == 0) : (comp(name, text, text.length()) == 0);
}


// Get item by data
int IconList::findItemByData(const void* ptr, int start, FXuint flgs) const
{
    int index;

    if (0 < items.no())
    {
        if (flgs & SEARCH_BACKWARD)
        {
            if (start < 0)
            {
                start = items.no() - 1;
            }
            for (index = start; 0 <= index; index--)
            {
                if (items[index]->getData() == ptr)
                {
                    return index;
                }
            }
            if (!(flgs & SEARCH_WRAP))
            {
                return -1;
            }
            for (index = items.no() - 1; start < index; index--)
            {
                if (items[index]->getData() == ptr)
                {
                    return index;
                }
            }
        }
        else
        {
            if (start < 0)
            {
                start = 0;
            }
            for (index = start; index < items.no(); index++)
            {
                if (items[index]->getData() == ptr)
                {
                    return index;
                }
            }
            if (!(flgs & SEARCH_WRAP))
            {
                return -1;
            }
            for (index = 0; index < start; index++)
            {
                if (items[index]->getData() == ptr)
                {
                    return index;
                }
            }
        }
    }
    return -1;
}


// Did we hit the item, and which part of it did we hit
int IconList::hitItem(int index, int x, int y, int ww, int hh) const
{
    int ix, iy, r, c, hit = 0;

    if ((0 <= index) && (index < items.no()))
    {
        x -= pos_x;
        y -= pos_y;
        if (!(options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS)))
        {
            y -= header->getDefaultHeight();
        }
        if (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS))
        {
            if (options & ICONLIST_COLUMNS)
            {
                r = index / ncols;
                c = index % ncols;
            }
            else
            {
                c = index / nrows;
                r = index % nrows;
            }
        }
        else
        {
            r = index;
            c = 0;
        }
        ix = itemSpace * c;
        iy = itemHeight * r;
        hit = items[index]->hitItem(this, x - ix, y - iy, ww, hh);
    }
    return hit;
}


// Repaint
void IconList::updateItem(int index) const
{
    if (xid && (0 <= index) && (index < items.no()))
    {
        if (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS))
        {
            if (options & ICONLIST_COLUMNS)
            {
                FXASSERT(ncols > 0);
                update(pos_x + itemSpace * (index % ncols), pos_y + itemHeight * (index / ncols), itemSpace,
                       itemHeight);
            }
            else
            {
                FXASSERT(nrows > 0);
                update(pos_x + itemSpace * (index / nrows), pos_y + itemHeight * (index % nrows), itemSpace,
                       itemHeight);
            }
        }
        else
        {
            update(0, pos_y + header->getDefaultHeight() + index * itemHeight, width, itemHeight);
        }
    }
}


// Enable one item
FXbool IconList::enableItem(int index)
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::enableItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    if (!items[index]->isEnabled())
    {
        items[index]->setEnabled(true);
        updateItem(index);
        return true;
    }
    return false;
}


// Disable one item
FXbool IconList::disableItem(int index)
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::disableItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    if (items[index]->isEnabled())
    {
        items[index]->setEnabled(false);
        updateItem(index);
        return true;
    }
    return false;
}


// Select one item
FXbool IconList::selectItem(int index, FXbool notify)
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::selectItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    if (!items[index]->isSelected())
    {
        switch (options & SELECT_MASK)
        {
        case ICONLIST_SINGLESELECT:
        case ICONLIST_BROWSESELECT:

            killSelection(notify);

        case ICONLIST_EXTENDEDSELECT:
        case ICONLIST_MULTIPLESELECT:
            items[index]->setSelected(true);
            updateItem(index);
            if (notify && target)
            {
                target->tryHandle(this, FXSEL(SEL_SELECTED, message), (void*)(FXival)index);
            }
            break;
        }
        return true;
    }
    return false;
}


// Deselect one item
FXbool IconList::deselectItem(int index, FXbool notify)
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::deselectItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    if (items[index]->isSelected())
    {
        switch (options & SELECT_MASK)
        {
        case ICONLIST_EXTENDEDSELECT:
        case ICONLIST_MULTIPLESELECT:
        case ICONLIST_SINGLESELECT:
            items[index]->setSelected(false);
            updateItem(index);
            if (notify && target)
            {
                target->tryHandle(this, FXSEL(SEL_DESELECTED, message), (void*)(FXival)index);
            }
            break;
        }
        return true;
    }
    return false;
}


// Toggle one item
FXbool IconList::toggleItem(int index, FXbool notify)
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::toggleItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    switch (options & SELECT_MASK)
    {
    case ICONLIST_BROWSESELECT:
        if (!items[index]->isSelected())
        {
            killSelection(notify);
            items[index]->setSelected(true);
            updateItem(index);
            if (notify && target)
            {
                target->tryHandle(this, FXSEL(SEL_SELECTED, message), (void*)(FXival)index);
            }
        }
        break;

    case ICONLIST_SINGLESELECT:
        if (!items[index]->isSelected())
        {
            killSelection(notify);
            items[index]->setSelected(true);
            updateItem(index);
            if (notify && target)
            {
                target->tryHandle(this, FXSEL(SEL_SELECTED, message), (void*)(FXival)index);
            }
        }
        else
        {
            items[index]->setSelected(false);
            updateItem(index);
            if (notify && target)
            {
                target->tryHandle(this, FXSEL(SEL_DESELECTED, message), (void*)(FXival)index);
            }
        }
        break;

    case ICONLIST_EXTENDEDSELECT:
    case ICONLIST_MULTIPLESELECT:
        if (!items[index]->isSelected())
        {
            items[index]->setSelected(true);
            updateItem(index);
            if (notify && target)
            {
                target->tryHandle(this, FXSEL(SEL_SELECTED, message), (void*)(FXival)index);
            }
        }
        else
        {
            items[index]->setSelected(false);
            updateItem(index);
            if (notify && target)
            {
                target->tryHandle(this, FXSEL(SEL_DESELECTED, message), (void*)(FXival)index);
            }
        }
        break;
    }
    return true;
}


// Select items in rectangle
FXbool IconList::selectInRectangle(int x, int y, int w, int h, FXbool notify)
{
    int r, c, index;
    FXbool changed = false;

    if (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS))
    {
        for (r = 0; r < nrows; r++)
        {
            for (c = 0; c < ncols; c++)
            {
                index = (options & ICONLIST_COLUMNS) ? ncols * r + c : nrows * c + r;
                if (index < items.no())
                {
                    if (hitItem(index, x, y, w, h))
                    {
                        changed |= selectItem(index, notify);
                    }
                }
            }
        }
    }
    else
    {
        for (index = 0; index < items.no(); index++)
        {
            if (hitItem(index, x, y, w, h))
            {
                changed |= selectItem(index, notify);
            }
        }
    }
    return changed;
}


// Extend selection
FXbool IconList::extendSelection(int index, FXbool notify)
{
    FXbool changes = false;
    int i1, i2, i3, i;

    if ((0 <= index) && (0 <= anchor) && (0 <= extent))
    {
        // Find segments
        i1 = index;
        if (anchor < i1)
        {
            i2 = i1;
            i1 = anchor;
        }
        else
        {
            i2 = anchor;
        }
        if (extent < i1)
        {
            i3 = i2;
            i2 = i1;
            i1 = extent;
        }
        else if (extent < i2)
        {
            i3 = i2;
            i2 = extent;
        }
        else
        {
            i3 = extent;
        }

        // First segment
        for (i = i1; i < i2; i++)
        {
            // item===extent---anchor
            // item===anchor---extent
            if (i1 == index)
            {
                if (!items[i]->isSelected())
                {
                    items[i]->setSelected(true);
                    updateItem(i);
                    changes = true;
                    if (notify && target)
                    {
                        target->tryHandle(this, FXSEL(SEL_SELECTED, message), (void*)(FXival)i);
                    }
                }
            }
            // extent===anchor---item
            // extent===item-----anchor
            else if (i1 == extent)
            {
                if (items[i]->isSelected())
                {
                    items[i]->setSelected(false);
                    updateItem(i);
                    changes = true;
                    if (notify && target)
                    {
                        target->tryHandle(this, FXSEL(SEL_DESELECTED, message), (void*)(FXival)i);
                    }
                }
            }
        }

        // Second segment
        for (i = i2 + 1; i <= i3; i++)
        {
            // extent---anchor===item
            // anchor---extent===item
            if (i3 == index)
            {
                if (!items[i]->isSelected())
                {
                    items[i]->setSelected(true);
                    updateItem(i);
                    changes = true;
                    if (notify && target)
                    {
                        target->tryHandle(this, FXSEL(SEL_SELECTED, message), (void*)(FXival)i);
                    }
                }
            }
            // item-----anchor===extent
            // anchor---item=====extent
            else if (i3 == extent)
            {
                if (items[i]->isSelected())
                {
                    items[i]->setSelected(false);
                    updateItem(i);
                    changes = true;
                    if (notify && target)
                    {
                        target->tryHandle(this, FXSEL(SEL_DESELECTED, message), (void*)(FXival)i);
                    }
                }
            }
        }
        extent = index;
    }
    return changes;
}


// Kill selection
FXbool IconList::killSelection(FXbool notify)
{
    FXbool changes = false;
    int i;

    for (i = 0; i < items.no(); i++)
    {
        if (items[i]->isSelected())
        {
            items[i]->setSelected(false);
            updateItem(i);
            changes = true;
            if (notify && target)
            {
                target->tryHandle(this, FXSEL(SEL_DESELECTED, message), (void*)(FXival)i);
            }
        }
    }
    return changes;
}


// Lasso changed, so select/unselect items based on difference between new and old lasso box
void IconList::lassoChanged(int ox, int oy, int ow, int oh, int nx, int ny, int nw, int nh, FXbool notify)
{
    int r, c;
    int ohit, nhit, index;

    if (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS))
    {
        for (r = 0; r < nrows; r++)
        {
            for (c = 0; c < ncols; c++)
            {
                index = (options & ICONLIST_COLUMNS) ? ncols * r + c : nrows * c + r;
                if (index < items.no())
                {
                    ohit = hitItem(index, ox, oy, ow, oh);
                    nhit = hitItem(index, nx, ny, nw, nh);
                    if (ohit && !nhit) // In old rectangle and not in new rectangle
                    {
                        deselectItem(index, notify);
                    }
                    else if (!ohit && nhit) // Not in old rectangle and in new rectangle
                    {
                        selectItem(index, notify);
                    }
                }
            }
        }
    }
    else
    {
        for (index = 0; index < items.no(); index++)
        {
            ohit = hitItem(index, ox, oy, ow, oh);
            nhit = hitItem(index, nx, ny, nw, nh);
            if (ohit && !nhit) // Was in old, not in new
            {
                deselectItem(index, notify);
            }
            else if (!ohit && nhit) // Not in old, but in new
            {
                selectItem(index, notify);
            }
        }
    }
}


// Update value from a message
long IconList::onCmdSetValue(FXObject*, FXSelector, void* ptr)
{
    setCurrentItem((int)(FXival)ptr);
    return 1;
}


// Obtain value from list
long IconList::onCmdGetIntValue(FXObject*, FXSelector, void* ptr)
{
    *((int*)ptr) = getCurrentItem();
    return 1;
}


// Update value from a message
long IconList::onCmdSetIntValue(FXObject*, FXSelector, void* ptr)
{
    setCurrentItem(*((int*)ptr));
    return 1;
}


// Start motion timer while in this window
long IconList::onEnter(FXObject* sender, FXSelector sel, void* ptr)
{
    FXScrollArea::onEnter(sender, sel, ptr);
    FXEvent* event = static_cast<FXEvent*>(ptr);
    cursor = getItemAt(event->win_x, event->win_y, event->state);
    getApp()->addTimeout(this, ID_TIPTIMER, getApp()->getTooltipPause());
    return 1;
}


// Stop motion timer when leaving window
long IconList::onLeave(FXObject* sender, FXSelector sel, void* ptr)
{
    FXScrollArea::onLeave(sender, sel, ptr);
    getApp()->removeTimeout(this, ID_TIPTIMER);
    flags &= ~FLAG_TIP;
    cursor = -1;
    return 1;
}


// We timed out, i.e. the user didn't move for a while
long IconList::onTipTimer(FXObject*, FXSelector, void*)
{
    flags |= FLAG_TIP;
    return 1;
}


// Hack to display more informations in the tool tip
long IconList::onQueryTip(FXObject* sender, FXSelector sel, void* ptr)
{
    if (FXWindow::onQueryTip(sender, sel, ptr))
    {
        return 1;
    }

    // File tooltips are optional
    if (file_tooltips)
    {
        // In detailed mode, avoid displaying the tooltip when the mouse is not on the first column
        if (allowTooltip && (flags & FLAG_TIP) && (0 <= cursor) && cursor < items.no())
        {
            FXString tooltip;

            // Get items text
            FXString str = items[cursor]->getText();

            // Name is always first item and pathname last
            FXString name = str.section('\t', 0);
            FXString pathname = str.section('\t', NMAX_COLS + 2);

            // Don't display tooltip for the dotdot directory
            if (name == "..")
            {
                tooltip = "";
            }
            else
            {
                FXuint nbItems;

                // In trash directory
                if (inTrash)
                {
                    nbItems = nbColsTrash;
                }
                else
                {
                    nbItems = nbCols;
                }

                // Tooltip text
                for (FXuint i = 0; i < nbItems - 1; i++)
                {
                    tooltip += getHeaderName(getHeaderId(i)) + " : " + str.section('\t', i) + "\n";
                }
                tooltip += getHeaderName(getHeaderId(nbItems - 1)) + " : " + str.section('\t', nbItems - 1);
            }

            sender->handle(this, FXSEL(SEL_COMMAND, ID_SETSTRINGVALUE), (void*)&tooltip);
            return 1;
        }
        else if (!allowTooltip)
        {
            // Don't change cursor while the wait cursor is displayed
            if (xf_setwaitcursor(getApp(), QUERY_CURSOR) == 0)
            {
                setDefaultCursor(getApp()->getDefaultCursor(DEF_ARROW_CURSOR));
            }
        }
    }

    return 0;
}


// We were asked about status text
long IconList::onQueryHelp(FXObject* sender, FXSelector sel, void* ptr)
{
    if (FXWindow::onQueryHelp(sender, sel, ptr))
    {
        return 1;
    }
    if ((flags & FLAG_HELP) && !help.empty())
    {
        sender->handle(this, FXSEL(SEL_COMMAND, ID_SETSTRINGVALUE), (void*)&help);
        return 1;
    }
    return 0;
}


// Gained focus
long IconList::onFocusIn(FXObject* sender, FXSelector sel, void* ptr)
{
    FXScrollArea::onFocusIn(sender, sel, ptr);
    if (0 <= current)
    {
        FXASSERT(current < items.no());
        items[current]->setFocus(true);
        updateItem(current);
    }
    return 1;
}


// Lost focus
long IconList::onFocusOut(FXObject* sender, FXSelector sel, void* ptr)
{
    FXScrollArea::onFocusOut(sender, sel, ptr);
    if (0 <= current)
    {
        FXASSERT(current < items.no());
        items[current]->setFocus(false);
        updateItem(current);
    }
    return 1;
}


// Draw item list
long IconList::onPaint(FXObject*, FXSelector, void* ptr)
{
    static unsigned long paintCounter = 0;
    paintCounter++;
    FXEvent* event = (FXEvent*)ptr;
    FileList* fl = dynamic_cast<FileList*>(this);
    FXString listId = fl ? (FXString("FileList[") + fl->getDirectory() + "]") : FXString("IconList");
    appLog(APP_LOG_UI, "paint-event",
           listId + " count=" + FXStringVal((FXlong)paintCounter) +
           " rect=(" + FXStringVal(event->rect.x) + "," + FXStringVal(event->rect.y) +
           " " + FXStringVal(event->rect.w) + "x" + FXStringVal(event->rect.h) + ")");

    // Ensure double-buffer is sized to viewport
    ensureBackBuffer(width, height);

    int rlo, rhi, clo, chi, yy, xx;
    int x, y, r, c, index;
    FXDCWindow dc(backBuffer);
    dc.setClipRectangle(event->rect.x, event->rect.y, event->rect.w, event->rect.h);

    // Only draw the rectangle background if item height hasn't been computed yet
    // This avoids an ugly transient drawing on older hardware
    if (itemHeight == ITEM_HEIGHT)
    {
        fillBackground(dc, event->rect.x, event->rect.y, event->rect.w, event->rect.h);
        FXDCWindow screenDc(this, event);
        screenDc.drawArea(backBuffer, event->rect.x, event->rect.y, event->rect.w, event->rect.h, event->rect.x, event->rect.y);
        return 0;
    }

    // Set font
    dc.setFont(font);

    // Icon mode
    if (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS))
    {
        // Exposed rows
        rlo = (event->rect.y - pos_y) / itemHeight;
        rhi = (event->rect.y + event->rect.h - pos_y) / itemHeight;
        if (rlo < 0)
        {
            rlo = 0;
        }
        if (rhi >= nrows)
        {
            rhi = nrows - 1;
        }

        // Exposed columns
        clo = (event->rect.x - pos_x) / itemSpace;
        chi = (event->rect.x + event->rect.w - pos_x) / itemSpace;
        if (clo < 0)
        {
            clo = 0;
        }
        if (chi >= ncols)
        {
            chi = ncols - 1;
        }

        // Big Icons
        if (options & ICONLIST_BIG_ICONS)
        {
            for (r = rlo; r <= rhi; r++)
            {
                y = pos_y + r * itemHeight;
                for (c = clo; c <= chi; c++)
                {
                    x = pos_x + c * itemSpace;
                    index = (options & ICONLIST_COLUMNS) ? ncols * r + c : nrows * c + r;
                    fillBackground(dc, x, y, itemSpace, itemHeight);
                    if (index < items.no())
                    {
                        items[index]->draw(this, dc, x, y, itemSpace, itemHeight);
                    }
                }
            }
        }
        // Mini icons (same code as above, strange!)
        else
        {
            for (r = rlo; r <= rhi; r++)
            {
                y = pos_y + r * itemHeight;
                for (c = clo; c <= chi; c++)
                {
                    x = pos_x + c * itemSpace;
                    index = (options & ICONLIST_COLUMNS) ? ncols * r + c : nrows * c + r;
                    fillBackground(dc, x, y, itemSpace, itemHeight);
                    if (index < items.no())
                    {
                        items[index]->draw(this, dc, x, y, itemSpace, itemHeight);
                    }
                }
            }
        }

        // Repaint left-over background
        yy = (rhi + 1) * itemHeight;
        if (yy < event->rect.y + event->rect.h)
        {
            fillBackground(dc, event->rect.x, yy, event->rect.w, event->rect.y + event->rect.h - yy);
        }
        xx = (chi + 1) * itemSpace;
        if (xx < event->rect.x + event->rect.w)
        {
            fillBackground(dc, xx, event->rect.y, event->rect.x + event->rect.w - xx, event->rect.h);
        }
    }
    // Detailed mode
    else
    {
        int gutter = getBackgroundGutter();
        if (gutter)
        {
            dc.setClipRectangle(0, header->getDefaultHeight(), FXMAX(1, viewport_w - gutter), viewport_h);
        }
        // Exposed rows
        rlo = (event->rect.y - pos_y - header->getDefaultHeight()) / itemHeight;
        rhi = (event->rect.y + event->rect.h - pos_y - header->getDefaultHeight()) / itemHeight;
        if (rlo < 0)
        {
            rlo = 0;
        }
        if (rhi >= items.no())
        {
            rhi = items.no() - 1;
        }

        // Repaint the items
        y = pos_y + rlo * itemHeight + header->getDefaultHeight();
        for (index = rlo; index <= rhi; index++, y += itemHeight)
        {
            fillBackground(dc, 0, y, width, itemHeight);
            items[index]->draw(this, dc, pos_x, y, width, itemHeight);
        }

        // Repaint left-over background
        if (y < event->rect.y + event->rect.h)
        {
            fillBackground(dc, event->rect.x, y, event->rect.w, event->rect.y + event->rect.h - y);
        }
        if (gutter)
        {
            dc.setClipRectangle(FXMAX(0, viewport_w - gutter), 0, gutter, height);
            fillBackground(dc, FXMAX(0, viewport_w - gutter), 0, gutter, height);
        }
    }

    // Atomically blit back-buffer to screen
    FXDCWindow screenDc(this, event);
    screenDc.drawArea(backBuffer, event->rect.x, event->rect.y, event->rect.w, event->rect.h, event->rect.x, event->rect.y);

    return 1;
}


// Draw Lasso rectangle
void IconList::drawLasso(int x0, int y0, int x1, int y1)
{
    FXDCWindow dc(this);

    dc.setFunction(BLT_NOT_DST);
    x0 += pos_x;
    x1 += pos_x;
    y0 += pos_y;
    y1 += pos_y;
    dc.drawLine(x0, y0, x1, y0);
    dc.drawLine(x1, y0, x1, y1);
    dc.drawLine(x1, y1, x0, y1);
    dc.drawLine(x0, y1, x0, y0);
}


// Arrange by columns
long IconList::onCmdArrangeByColumns(FXObject*, FXSelector, void*)
{
    if (options & ICONLIST_FILELIST)
    {
        options |= ICONLIST_COLUMNS;
    }
    else
    {
        options &= ~ICONLIST_COLUMNS;
    }
    recalc();
    return 1;
}


// Update sender
long IconList::onUpdArrangeByColumns(FXObject* sender, FXSelector, void*)
{
    sender->handle(this, (options & ICONLIST_COLUMNS) ? FXSEL(SEL_COMMAND, ID_UNCHECK) : FXSEL(SEL_COMMAND, ID_CHECK),
                   NULL);
    sender->handle(this,
                   (options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)) ? FXSEL(SEL_COMMAND,
                                                                                    ID_ENABLE) : FXSEL(SEL_COMMAND,
                                                                                                       ID_DISABLE),
                   NULL);
    return 1;
}


// Arrange by rows
long IconList::onCmdArrangeByRows(FXObject*, FXSelector, void*)
{
    options |= ICONLIST_COLUMNS;
    recalc();
    return 1;
}


// Update sender
long IconList::onUpdArrangeByRows(FXObject* sender, FXSelector, void*)
{
    sender->handle(this, (options & ICONLIST_COLUMNS) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                   NULL);
    sender->handle(this,
                   (options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)) ? FXSEL(SEL_COMMAND,
                                                                                    ID_ENABLE) : FXSEL(SEL_COMMAND,
                                                                                                       ID_DISABLE),
                   NULL);
    return 1;
}


// Toggle autosize items
long IconList::onCmdToggleAutosize(FXObject*, FXSelector, void*)
{
    if (options & ICONLIST_AUTOSIZE)
    {
        options &= ~ICONLIST_AUTOSIZE;
    }
    else
    {
        options |= ICONLIST_AUTOSIZE;
    }
    recalc();
    return 1;
}


// Update sender
long IconList::onUpdToggleAutosize(FXObject* sender, FXSelector, void*)
{
    sender->handle(this, (options & ICONLIST_AUTOSIZE) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                   NULL);
    //~ sender->handle(this, (options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)) ? FXSEL(SEL_COMMAND, ID_ENABLE) : FXSEL(SEL_COMMAND, ID_DISABLE), NULL);
    return 1;
}


// Show detailed list
long IconList::onCmdShowDetails(FXObject*, FXSelector, void*)
{
    options &= ~ICONLIST_MINI_ICONS;
    options &= ~ICONLIST_BIG_ICONS;
    recalc();
    return 1;
}


// Update sender
long IconList::onUpdShowDetails(FXObject* sender, FXSelector, void*)
{
    sender->handle(this,
                   (options & (ICONLIST_MINI_ICONS | ICONLIST_BIG_ICONS)) ? FXSEL(SEL_COMMAND,
                                                                                    ID_UNCHECK) : FXSEL(SEL_COMMAND,
                                                                                                        ID_CHECK),
                   NULL);
    return 1;
}


// Show big icons
long IconList::onCmdShowBigIcons(FXObject*, FXSelector, void*)
{
    options &= ~ICONLIST_MINI_ICONS;
    options |= ICONLIST_BIG_ICONS;
    recalc();
    return 1;
}


// Update sender
long IconList::onUpdShowBigIcons(FXObject* sender, FXSelector, void*)
{
    sender->handle(this,
                   (options & ICONLIST_BIG_ICONS) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                   NULL);
    return 1;
}


// Show small icons
long IconList::onCmdShowMiniIcons(FXObject*, FXSelector, void*)
{
    options |= ICONLIST_MINI_ICONS;
    options &= ~ICONLIST_BIG_ICONS;
    recalc();
    return 1;
}


// Update sender
long IconList::onUpdShowMiniIcons(FXObject* sender, FXSelector, void*)
{
    sender->handle(this,
                   (options & ICONLIST_MINI_ICONS) ? FXSEL(SEL_COMMAND, ID_CHECK) : FXSEL(SEL_COMMAND, ID_UNCHECK),
                   NULL);
    return 1;
}


// Select all items
long IconList::onCmdselectAll(FXObject*, FXSelector, void*)
{
    for (int i = 0; i < items.no(); i++)
    {
        selectItem(i, true);
    }
    if (!(options & ICONLIST_SEARCH) && !(options & ICONLIST_STANDARD))
    {
        deselectItem(0, true);
    }
    return 1;
}


// Deselect all items
long IconList::onCmdDeselectAll(FXObject*, FXSelector, void*)
{
    for (int i = 0; i < items.no(); i++)
    {
        deselectItem(i, true);
    }
    return 1;
}


// Select inverse of current selection
long IconList::onCmdSelectInverse(FXObject*, FXSelector, void*)
{
    for (int i = 0; i < items.no(); i++)
    {
        toggleItem(i, true);
    }
    if (!(options & ICONLIST_SEARCH) && !(options & ICONLIST_STANDARD))
    {
        deselectItem(0, true);
    }
    return 1;
}


// Compare sectioned strings
int IconList::compareSection(const char* p, const char* q, int s)
{
    int c1, c2, x;

    for (x = s; x && *p; x -= (*p++ == '\t'))
    {
    }
    for (x = s; x && *q; x -= (*q++ == '\t'))
    {
    }
    do
    {
        c1 = (FXuchar)(*p++);
        c2 = (FXuchar)(*q++);
    }
    while ('\t' < c1 && (c1 == c2));
    return c1 - c2;
}


// Compare sectioned strings, case-insensitive
int IconList::compareSectionCase(const char* p, const char* q, int s)
{
    int c1, c2, x;

    for (x = s; x && *p; x -= (*p++ == '\t'))
    {
    }
    for (x = s; x && *q; x -= (*q++ == '\t'))
    {
    }
    do
    {
        if ((*p & 0x80) && (*q & 0x80))
        {
            c1 = Unicode::toLower(wc(p));
            p += wclen(p);
            c2 = Unicode::toLower(wc(q));
            q += wclen(q);
        }
        else
        {
            c1 = Ascii::toLower(*p);
            p += 1;
            c2 = Ascii::toLower(*q);
            q += 1;
        }
    }
    while ('\t' < c1 && (c1 == c2));
    return c1 - c2;
}


// Sort items in ascending order
int IconList::ascending(const IconItem* a, const IconItem* b)
{
    return compareSection(a->getText().text(), b->getText().text(), 0);
}


// Sort items in descending order
int IconList::descending(const IconItem* a, const IconItem* b)
{
    return compareSection(b->getText().text(), a->getText().text(), 0);
}


// Sort items in ascending order, case insensitive
int IconList::ascendingCase(const IconItem* a, const IconItem* b)
{
    return compareSectionCase(a->getText().text(), b->getText().text(), 0);
}


// Sort items in descending order, case insensitive
int IconList::descendingCase(const IconItem* a, const IconItem* b)
{
    return compareSectionCase(b->getText().text(), a->getText().text(), 0);
}


// Sort the items based on the sort function
void IconList::sortItems()
{
    IconItem* v, * c = 0;
    FXbool exch = false;
    int i, j, h;

    if (sortfunc)
    {
        if (0 <= current)
        {
            c = items[current];
        }
        for (h = 1; h <= items.no() / 9; h = 3 * h + 1)
        {
        }
        for ( ; h > 0; h /= 3)
        {
            for (i = h + 1; i <= items.no(); i++)
            {
                v = items[i - 1];
                j = i;
                while (j > h && sortfunc(items[j - h - 1], v) > 0)
                {
                    items[j - 1] = items[j - h - 1];
                    exch = true;
                    j -= h;
                }
                items[j - 1] = v;
            }
        }
        if (0 <= current)
        {
            for (i = 0; i < items.no(); i++)
            {
                if (items[i] == c)
                {
                    current = i;
                    break;
                }
            }
        }
        if (exch)
        {
            recalc();
        }
    }
}


// Set current item
void IconList::setCurrentItem(int index, FXbool notify)
{
    if ((index < -1) || (items.no() <= index))
    {
        fprintf(stderr, "%s::setCurrentItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    if (index != current)
    {
        // Deactivate old item
        if (0 <= current)
        {
            // No visible change if it doen't have the focus
            if (hasFocus())
            {
                items[current]->setFocus(false);
                updateItem(current);
            }
        }

        current = index;

        // Activate new item
        if (0 <= current)
        {
            // No visible change if it doen't have the focus
            if (hasFocus())
            {
                items[current]->setFocus(true);
                updateItem(current);
            }
        }

        // Notify item change
        if (notify && target)
        {
            target->tryHandle(this, FXSEL(SEL_CHANGED, message), (void*)(FXival)current);
        }
    }

    // In browse selection mode, select item
    if (((options & SELECT_MASK) == ICONLIST_BROWSESELECT) && (0 <= current) && items[current]->isEnabled())
    {
        selectItem(current, notify);
    }
}


// Set anchor item
void IconList::setAnchorItem(int index)
{
    if ((index < -1) || (items.no() <= index))
    {
        fprintf(stderr, "%s::setAnchorItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    anchor = index;
    extent = index;
}


// Zero out lookup string
long IconList::onLookupTimer(FXObject*, FXSelector, void*)
{
    lookup = FXString::null;
    return 1;
}


long IconList::onKeyPress(FXObject*, FXSelector, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    flushSelectionReduce();
    int index = current;

    flags &= ~FLAG_TIP;
    if (!isEnabled())
    {
        return 0;
    }
    if (target && target->tryHandle(this, FXSEL(SEL_KEYPRESS, message), ptr))
    {
        return 1;
    }
    switch (event->code)
    {
    case KEY_Control_L:
    case KEY_Control_R:
    case KEY_Shift_L:
    case KEY_Shift_R:
    case KEY_Alt_L:
    case KEY_Alt_R:
        if (flags & FLAG_DODRAG)
        {
            handle(this, FXSEL(SEL_DRAGGED, 0), ptr);
        }
        return 1;

    case KEY_Page_Up:
    case KEY_KP_Page_Up:
        lookup = FXString::null;
        setPosition(pos_x, pos_y + verticalScrollBar()->getPage());
        // To select an item in the current page
        index -= (int)(verticalScrollBar()->getPage() / verticalScrollBar()->getLine());
        goto hop;
        return 1;

    case KEY_Page_Down:
    case KEY_KP_Page_Down:
        lookup = FXString::null;
        setPosition(pos_x, pos_y - verticalScrollBar()->getPage());
        // To select an item in the current page
        index += (int)(verticalScrollBar()->getPage() / verticalScrollBar()->getLine());
        goto hop;
        return 1;

    case KEY_Right:
    case KEY_KP_Right:
        if (!(options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS)))
        {
            setPosition(pos_x - 10, pos_y);
            return 1;
        }
        if (options & ICONLIST_COLUMNS)
        {
            index += 1;
        }
        else
        {
            index += nrows;
        }
        goto hop;

    case KEY_Left:
    case KEY_KP_Left:
        if (!(options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS)))
        {
            setPosition(pos_x + 10, pos_y);
            return 1;
        }
        if (options & ICONLIST_COLUMNS)
        {
            index -= 1;
        }
        else
        {
            index -= nrows;
        }
        goto hop;

    case KEY_Up:
    case KEY_KP_Up:
        if (options & ICONLIST_COLUMNS)
        {
            index -= ncols;
        }
        else
        {
            index -= 1;
        }
        goto hop;

    case KEY_Down:
    case KEY_KP_Down:
        if (options & ICONLIST_COLUMNS)
        {
            index += ncols;
        }
        else
        {
            index += 1;
        }
        goto hop;

    case KEY_Home:
    case KEY_KP_Home:
        index = 0;
        goto hop;

    case KEY_End:
    case KEY_KP_End:
        index = items.no() - 1;
hop:
        lookup = FXString::null;
        if ((0 <= index) && (index < items.no()))
        {
            setCurrentItem(index, true);
            makeItemVisible(index);
            if (items[index]->isEnabled())
            {
                if ((options & SELECT_MASK) == ICONLIST_EXTENDEDSELECT)
                {
                    if (event->state & SHIFTMASK)
                    {
                        if (0 <= anchor)
                        {
                            selectItem(anchor, true);
                            extendSelection(index, true);
                        }
                        else
                        {
                            selectItem(index, true);
                        }
                    }
                    else if (!(event->state & CONTROLMASK))
                    {
                        killSelection(true);
                        selectItem(index, true);
                        setAnchorItem(index);
                    }
                }
            }
        }

        // Commented out to allow single click navigation in the FileList
        //handle(this,FXSEL(SEL_CLICKED,0),(void*)(FXival)current);

        if ((0 <= current) && items[current]->isEnabled())
        {
            handle(this, FXSEL(SEL_COMMAND, 0), (void*)(FXival)current);
        }
        return 1;

    case KEY_space:
    case KEY_KP_Space:
        // While typing a name, a plain space is part of the name
        if (!lookup.empty() && !(event->state & (SHIFTMASK | CONTROLMASK | ALTMASK)))
        {
            goto typed;
        }
        lookup = FXString::null;

        if ((0 <= current) && items[current]->isEnabled())
        {
            switch (options & SELECT_MASK)
            {
            case ICONLIST_EXTENDEDSELECT:
                if (event->state & SHIFTMASK)
                {
                    if (0 <= anchor)
                    {
                        selectItem(anchor, true);
                        extendSelection(current, true);
                    }
                    else
                    {
                        selectItem(current, true);
                    }
                }
                else if (event->state & CONTROLMASK)
                {
                    toggleItem(current, true);
                }
                else
                {
                    killSelection(true);
                    selectItem(current, true);
                }
                break;

            case ICONLIST_MULTIPLESELECT:
            case ICONLIST_SINGLESELECT:
                toggleItem(current, true);
                break;
            }
            setAnchorItem(current);
        }
        // Commented out to select the current item with space
        //handle(this,FXSEL(SEL_CLICKED,0),(void*)(FXival)current);
        if ((0 <= current) && items[current]->isEnabled())
        {
            handle(this, FXSEL(SEL_COMMAND, 0), (void*)(FXival)current);
        }
        return 1;

    case KEY_Return:
    case KEY_KP_Enter:
        lookup = FXString::null;
        handle(this, FXSEL(SEL_DOUBLECLICKED, 0), (void*)(FXival)(current));
        if ((0 <= current) && items[current]->isEnabled())
        {
            handle(this, FXSEL(SEL_COMMAND, 0), (void*)(FXival)current);
        }
        return 1;

    default:
        if ((FXuchar)event->text[0] < ' ')
        {
            return 0;
        }
        if (event->state & (CONTROLMASK | ALTMASK))
        {
            return 0;
        }
        if (!Ascii::isPrint(event->text[0]))
        {
            return 0;
        }
typed:
        lookup.append(event->text);
        getApp()->addTimeout(this, ID_LOOKUPTIMER, getApp()->getTypingSpeed());

        // Search forward from the current item and wrap, including rows of expanded sub folders
        index = -1;
        for (int n = 0; n < items.no(); n++)
        {
            int i = ((current < 0 ? 0 : current) + n) % items.no();
            if (lookupMatches(items[i]->getText(), lookup, ignorecase))
            {
                index = i;
                break;
            }
        }

        if (0 <= index)
        {
            setCurrentItem(index, true);
            makeItemVisible(index);
            if (items[index]->isEnabled())
            {
                if ((options & SELECT_MASK) == ICONLIST_EXTENDEDSELECT)
                {
                    killSelection(true);
                    selectItem(index, true);
                }
                setAnchorItem(index);
            }
        }
        handle(this, FXSEL(SEL_FOCUSIN, 0), (void*)(FXival)current);
        if ((0 <= current) && items[current]->isEnabled())
        {
            handle(this, FXSEL(SEL_COMMAND, 0), (void*)(FXival)current);
        }
        return 1;
    }
    return 0;
}


// Key Release
long IconList::onKeyRelease(FXObject*, FXSelector, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;

    if (!isEnabled())
    {
        return 0;
    }
    if (target && target->tryHandle(this, FXSEL(SEL_KEYRELEASE, message), ptr))
    {
        return 1;
    }
    switch (event->code)
    {
    case KEY_Shift_L:
    case KEY_Shift_R:
    case KEY_Control_L:
    case KEY_Control_R:
    case KEY_Alt_L:
    case KEY_Alt_R:
        if (flags & FLAG_DODRAG)
        {
            handle(this, FXSEL(SEL_DRAGGED, 0), ptr);
        }
        return 1;
    }
    return 0;
}


// Autoscrolling timer
long IconList::onAutoScroll(FXObject* sender, FXSelector sel, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    int olx, orx, oty, oby, nlx, nrx, nty, nby;

    // Lasso mode
    if (flags & FLAG_LASSO)
    {
        // Hide the lasso before scrolling
        drawLasso(anchorx, anchory, currentx, currenty);

        // Scroll the content
        FXScrollArea::onAutoScroll(sender, sel, ptr);

        // Select items in lasso
        FXMINMAX(olx, orx, anchorx, currentx);
        FXMINMAX(oty, oby, anchory, currenty);
        currentx = event->win_x - pos_x;
        currenty = event->win_y - pos_y;
        FXMINMAX(nlx, nrx, anchorx, currentx);
        FXMINMAX(nty, nby, anchory, currenty);
        lassoChanged(pos_x + olx, pos_y + oty, orx - olx + 1, oby - oty + 1, pos_x + nlx, pos_y + nty, nrx - nlx + 1,
                     nby - nty + 1, true);

        // Force repaint on this window
        repaint();

        // Show lasso again
        drawLasso(anchorx, anchory, currentx, currenty);
        return 1;
    }

    // Scroll the content
    FXScrollArea::onAutoScroll(sender, sel, ptr);

    // Content scrolled, so perhaps something else under cursor
    if (flags & FLAG_DODRAG)
    {
        handle(this, FXSEL(SEL_DRAGGED, 0), ptr);
        return 1;
    }

    return 0;
}


// Mouse moved
long IconList::onMotion(FXObject*, FXSelector, void* ptr)
{
    int olx, orx, oty, oby, nlx, nrx, nty, nby;
    FXEvent* event = (FXEvent*)ptr;
    int oldcursor = cursor;
    FXbool oldTooltip = allowTooltip;

    // Right mouse scrolling
    if (flags & FLAG_SCROLLING)
    {
        flags &= ~FLAG_TIP;
        getApp()->removeTimeout(this, ID_TIPTIMER);
        setPosition(event->win_x - grabx, event->win_y - graby);
        return 1;
    }

    // Lasso selection mode
    if (flags & FLAG_LASSO)
    {
        flags &= ~FLAG_TIP;
        getApp()->removeTimeout(this, ID_TIPTIMER);
        if (startAutoScroll(event, false))
        {
            return 1;
        }

        // Hide lasso
        drawLasso(anchorx, anchory, currentx, currenty);

        // Select items in lasso
        FXMINMAX(olx, orx, anchorx, currentx);
        FXMINMAX(oty, oby, anchory, currenty);
        currentx = event->win_x - pos_x;
        currenty = event->win_y - pos_y;
        FXMINMAX(nlx, nrx, anchorx, currentx);
        FXMINMAX(nty, nby, anchory, currenty);
        lassoChanged(pos_x + olx, pos_y + oty, orx - olx + 1, oby - oty + 1, pos_x + nlx, pos_y + nty, nrx - nlx + 1,
                     nby - nty + 1, true);

        // Force repaint on this window
        repaint();

        // Show lasso again
        drawLasso(anchorx, anchory, currentx, currenty);
        return 1;
    }

    // Drag and drop mode
    if (flags & FLAG_DODRAG)
    {
        flags &= ~FLAG_TIP;
        getApp()->removeTimeout(this, ID_TIPTIMER);
        if (startAutoScroll(event, true))
        {
            return 1;
        }
        handle(this, FXSEL(SEL_DRAGGED, 0), ptr);
        return 1;
    }

    // Tentative drag and drop
    if (flags & FLAG_TRYDRAG)
    {
        flags &= ~FLAG_TIP;
        getApp()->removeTimeout(this, ID_TIPTIMER);
        if (event->moved)
        {
            flags &= ~FLAG_TRYDRAG;
            if (handle(this, FXSEL(SEL_BEGINDRAG, 0), ptr))
            {
                flags |= FLAG_DODRAG;
            }
        }
        return 1;
    }

    // Get item we're over
    cursor = getItemAt(event->win_x, event->win_y, event->state);
    FXbool changed = cursor != oldcursor || allowTooltip != oldTooltip;
    if (changed)
    {
        flags &= ~FLAG_TIP;
        getApp()->removeTimeout(this, ID_TIPTIMER);
    }
    if (cursor >= 0 && allowTooltip && !(flags & FLAG_TIP) && !getApp()->hasTimeout(this, ID_TIPTIMER))
    {
        getApp()->addTimeout(this, ID_TIPTIMER, getApp()->getTooltipPause());
    }

    // Force GUI update only when needed
    return changed;
}


// Pressed a button
long IconList::onLeftBtnPress(FXObject*, FXSelector, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    int index, code;

    // A second click opens the whole selection, so keep it
    cancelSelectionReduce();
    flags &= ~FLAG_TIP;
    handle(this, FXSEL(SEL_FOCUS_SELF, 0), ptr);
    if (isEnabled())
    {
        grab();
        flags &= ~FLAG_UPDATE;

        // First change callback
        if (target && target->tryHandle(this, FXSEL(SEL_LEFTBUTTONPRESS, message), ptr))
        {
            return 1;
        }

        // Locate item
        index = getItemAt(event->win_x, event->win_y, event->state);

        // No item
        if (index < 0)
        {
            // Start lasso
            if ((options & SELECT_MASK) == ICONLIST_EXTENDEDSELECT)
            {
                // Kill selection
                if (!(event->state & (SHIFTMASK | CONTROLMASK)))
                {
                    killSelection(true);
                }

                anchorx = currentx = event->win_x - pos_x;
                anchory = currenty = event->win_y - pos_y;
                drawLasso(anchorx, anchory, currentx, currenty);
                flags |= FLAG_LASSO;
            }

            return 1;
        }


        // Find out where hit
        code = hitItem(index, event->win_x, event->win_y);

        // Change current item
        setCurrentItem(index, true);

        // Change item selection
        state = items[index]->isSelected();
        switch (options & SELECT_MASK)
        {
        case ICONLIST_EXTENDEDSELECT:
            if (event->state & SHIFTMASK)
            {
                if (0 <= anchor)
                {
                    if (items[anchor]->isEnabled())
                    {
                        selectItem(anchor, true);
                    }
                    extendSelection(index, true);
                }
                else
                {
                    if (items[index]->isEnabled())
                    {
                        selectItem(index, true);
                    }
                    setAnchorItem(index);
                }
            }
            else if (event->state & CONTROLMASK)
            {
                if (items[index]->isEnabled() && !state)
                {
                    selectItem(index, true);
                }
                setAnchorItem(index);
            }
            else
            {
                if (items[index]->isEnabled() && !state)
                {
                    killSelection(true);
                    selectItem(index, true);
                }
                setAnchorItem(index);
            }
            break;

        case ICONLIST_MULTIPLESELECT:
        case ICONLIST_SINGLESELECT:
            if (items[index]->isEnabled() && !state)
            {
                selectItem(index, true);
            }
            break;
        }

        // Are we dragging?
        if (code && items[index]->isSelected() && items[index]->isDraggable())
        {
            flags |= FLAG_TRYDRAG;
        }

        flags |= FLAG_PRESSED;
        return 1;
    }
    return 0;
}


// Released button
long IconList::onLeftBtnRelease(FXObject*, FXSelector, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    FXuint flg = flags;

    if (isEnabled())
    {
        ungrab();
        stopAutoScroll();
        flags |= FLAG_UPDATE;
        flags &= ~(FLAG_PRESSED | FLAG_TRYDRAG | FLAG_LASSO | FLAG_DODRAG);

        // First chance callback
        if (target && target->tryHandle(this, FXSEL(SEL_LEFTBUTTONRELEASE, message), ptr))
        {
            return 1;
        }

        // Was lassoing
        if (flg & FLAG_LASSO)
        {
            drawLasso(anchorx, anchory, currentx, currenty);
            return 1;
        }

        // Was dragging
        if (flg & FLAG_DODRAG)
        {
            handle(this, FXSEL(SEL_ENDDRAG, 0), ptr);
            return 1;
        }

        // Must have pressed
        if (flg & FLAG_PRESSED)
        {
            // Selection change
            switch (options & SELECT_MASK)
            {
            case ICONLIST_EXTENDEDSELECT:
                if ((0 <= current) && items[current]->isEnabled())
                {
                    if (event->state & CONTROLMASK)
                    {
                        if (state)
                        {
                            deselectItem(current, true);
                        }
                    }
                    else if (!(event->state & SHIFTMASK))
                    {
                        // A plain click on an item of a multiple selection selects only that item, once it is
                        // clear that it is not the first click of a double click
                        if (state && (event->click_count == 1) && hasMultipleSelection())
                        {
                            reduceitem = items[current];
                            getApp()->addTimeout(this, ID_REDUCE_SELECTION, getApp()->getClickSpeed());
                        }
                        else if (state)
                        {
                            selectItem(current, true);
                        }
                    }
                }
                break;

            case ICONLIST_MULTIPLESELECT:
            case ICONLIST_SINGLESELECT:
                if ((0 <= current) && items[current]->isEnabled())
                {
                    if (state)
                    {
                        deselectItem(current, true);
                    }
                }
                break;
            }

            // Scroll to make item visible
            makeItemVisible(current);

            // Update anchor
            setAnchorItem(current);

            // Generate clicked callbacks
            if (event->click_count == 1)
            {
                handle(this, FXSEL(SEL_CLICKED, 0), (void*)(FXival)current);
            }
            else if (event->click_count == 2)
            {
                handle(this, FXSEL(SEL_DOUBLECLICKED, 0), (void*)(FXival)current);
            }
            else if (event->click_count == 3)
            {
                handle(this, FXSEL(SEL_TRIPLECLICKED, 0), (void*)(FXival)current);
            }

            // Command callback only when clicked on item
            if ((0 <= current) && items[current]->isEnabled())
            {
                handle(this, FXSEL(SEL_COMMAND, 0), (void*)(FXival)current);
            }
        }
        return 1;
    }
    return 0;
}


// Pressed right button
long IconList::onRightBtnPress(FXObject*, FXSelector, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    flushSelectionReduce();

    endInlineEdit(true);
    flags &= ~FLAG_TIP;
    handle(this, FXSEL(SEL_FOCUS_SELF, 0), ptr);
    if (isEnabled())
    {
        grab();
        flags &= ~FLAG_UPDATE;
        if (target && target->tryHandle(this, FXSEL(SEL_RIGHTBUTTONPRESS, message), ptr))
        {
            return 1;
        }
        flags |= FLAG_SCROLLING;
        grabx = event->win_x - pos_x;
        graby = event->win_y - pos_y;
        return 1;
    }
    return 0;
}


// Released right button
long IconList::onRightBtnRelease(FXObject*, FXSelector, void* ptr)
{
    if (isEnabled())
    {
        ungrab();
        flags &= ~FLAG_SCROLLING;
        flags |= FLAG_UPDATE;
        if (target && target->tryHandle(this, FXSEL(SEL_RIGHTBUTTONRELEASE, message), ptr))
        {
        }
        return 1;
    }
    return 0;
}


// The widget lost the grab for some reason
long IconList::onUngrabbed(FXObject* sender, FXSelector sel, void* ptr)
{
    FXScrollArea::onUngrabbed(sender, sel, ptr);
    flags &= ~(FLAG_DODRAG | FLAG_LASSO | FLAG_TRYDRAG | FLAG_PRESSED | FLAG_CHANGED | FLAG_SCROLLING);
    flags |= FLAG_UPDATE;
    stopAutoScroll();
    return 1;
}


// Command message
long IconList::onCommand(FXObject*, FXSelector, void* ptr)
{
    return target && target->tryHandle(this, FXSEL(SEL_COMMAND, message), ptr);
}


// Clicked in list
long IconList::onClicked(FXObject*, FXSelector, void* ptr)
{
    return target && target->tryHandle(this, FXSEL(SEL_CLICKED, message), ptr);
}


// Double Clicked in list; ptr may or may not point to an item
long IconList::onDoubleClicked(FXObject*, FXSelector, void* ptr)
{
    return target && target->tryHandle(this, FXSEL(SEL_DOUBLECLICKED, message), ptr);
}


// Triple Clicked in list; ptr may or may not point to an item
long IconList::onTripleClicked(FXObject*, FXSelector, void* ptr)
{
    return target && target->tryHandle(this, FXSEL(SEL_TRIPLECLICKED, message), ptr);
}


// Label text rectangle of an item and the room available to edit it
FXbool IconList::getItemLabelRect(int index, int& tx, int& ty, int& tw, int& th, int& ax, int& aw) const
{
    if ((index < 0) || (index >= items.no()))
    {
        return false;
    }
    const IconItem* item = items[index];
    const FXString& label = item->label;
    int end = 0, beg = 0;
    while (end < label.length() && label[end] != '\t')
    {
        end++;
    }
    th = font->getFontHeight() + 4;
    if (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS))
    {
        int r, c;
        if (options & ICONLIST_COLUMNS)
        {
            r = index / FXMAX(ncols, 1);
            c = index % FXMAX(ncols, 1);
        }
        else
        {
            c = index / FXMAX(nrows, 1);
            r = index % FXMAX(nrows, 1);
        }
        int ix = pos_x + itemSpace * c;
        int iy = pos_y + itemHeight * r;
        tw = 4 + font->getTextWidth(label.text(), end);
        if (options & ICONLIST_BIG_ICONS)
        {
            aw = itemSpace - SIDE_SPACING;
            tw = FXMIN(tw, aw);
            tx = ix + (itemSpace - tw) / 2;
            ty = iy + itemHeight - th - BIG_LINE_SPACING / 2;
            ax = ix + SIDE_SPACING / 2;
        }
        else
        {
            int iw = item->miniIcon ? item->miniIcon->getWidth() + MINI_TEXT_SPACING : 0;
            tx = ix + SIDE_SPACING / 2 + iw;
            aw = itemSpace - SIDE_SPACING - iw;
            tw = FXMIN(tw, aw);
            ty = iy + (itemHeight - th) / 2;
            ax = tx;
        }
        return true;
    }

    // Detail mode: the name is always in the first column; nested rows show the file name only
    if ((item->treeMark >= 0) && (item->treeDepth > 0))
    {
        for (int k = end; k > 0; k--)
        {
            if (label[k - 1] == '/')
            {
                beg = k;
                break;
            }
        }
    }
    int x = pos_x + SIDE_SPACING / 2;
    if (item->treeMark >= 0)
    {
        x += item->treeDepth * TREE_INDENT + TREE_MARK_W;
    }
    if (item->miniIcon)
    {
        x += item->miniIcon->getWidth() + DETAIL_TEXT_SPACING;
    }
    tx = x;
    ty = pos_y + header->getDefaultHeight() + index * itemHeight + (itemHeight - th) / 2;
    ax = x;
    aw = pos_x + header->getItemSize(0) - x;
    tw = FXMIN(4 + font->getTextWidth(&label[beg], end - beg), aw);
    return true;
}


// Return true if the inline editor is in the focus chain of the window
FXbool IconList::inlineEditorHasFocus() const
{
    if (!inlineEditor)
    {
        return false;
    }
    const FXWindow* w = getShell();
    while (w && w->getFocus())
    {
        w = w->getFocus();
    }
    return w == inlineEditor;
}


// Place the inline editor over the label of the edited item
void IconList::placeInlineEditor(FXbool endIfHidden)
{
    if (!isInlineEditing() || !inlineEditor || inlineClosing)
    {
        return;
    }

    // The list may have been refreshed or sorted: find the item again
    if ((inlineIndex >= items.no()) || (items[inlineIndex]->label.section('\t', 0) != inlineLabel))
    {
        int found = -1;
        for (int i = 0; i < items.no(); i++)
        {
            if (items[i]->label.section('\t', 0) == inlineLabel)
            {
                found = i;
                break;
            }
        }
        if (found < 0)
        {
            getApp()->addChore(this, ID_INLINE_CANCEL);
            return;
        }
        inlineIndex = found;
    }

    int tx, ty, tw, th, ax, aw;
    if (!getItemLabelRect(inlineIndex, tx, ty, tw, th, ax, aw))
    {
        return;
    }
    int top = (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS)) ? 0 : header->getDefaultHeight();
    int h = FXMAX(th, inlineEditor->getDefaultHeight());
    int y = ty + (th - h) / 2;
    int w = FXMAX(aw, font->getTextWidth(inlineEditor->getText()) + 16);
    int room = viewport_w - getBackgroundGutter() - ax;
    w = FXMAX(FXMIN(w, room), 40);
    if (endIfHidden && ((ty < top) || (ty + th > viewport_h)))
    {
        getApp()->addChore(this, ID_INLINE_COMMIT);
    }
    inlineEditor->position(ax, y, w, h);
}


// Start editing the label of an item in place
FXbool IconList::startInlineEdit(int index, const FXString& text, int selstart, int selend)
{
    if (!inlineTarget || (index < 0) || (index >= items.no()) || inlineClosing)
    {
        return false;
    }
    if (isInlineEditing())
    {
        endInlineEdit(false);
    }
    if (!inlineEditor)
    {
        inlineEditor = new FXTextField(this, 1, this, ID_INLINE_EDITOR, TEXTFIELD_ENTER_ONLY | FRAME_LINE, 0, 0, 0, 0,
                                       2, 2, 0, 0);
        if (id())
        {
            inlineEditor->create();
        }
    }
    inlineIndex = index;
    inlineLabel = items[index]->label.section('\t', 0);
    inlineEditor->setFont(font);
    inlineEditor->setText(text);
    makeItemVisible(index);
    placeInlineEditor(false);
    inlineEditor->show();
    inlineEditor->raise();
    inlineEditor->setFocus();
    inlineEditor->setCursorPos(selend);
    inlineEditor->setSelection(selstart, selend - selstart);
    return true;
}


// Stop editing; when committing, the new text is sent to the inline edit target
void IconList::endInlineEdit(FXbool commit)
{
    if (!isInlineEditing() || inlineClosing)
    {
        return;
    }
    inlineClosing = true;
    getApp()->removeChore(this, ID_INLINE_COMMIT);
    getApp()->removeChore(this, ID_INLINE_CANCEL);
    FXString text = inlineEditor->getText();
    FXbool hadFocus = inlineEditorHasFocus();
    inlineEditor->killFocus();
    inlineEditor->hide();
    inlineCommitIndex = inlineIndex;
    inlineIndex = -1;
    if (hadFocus)
    {
        setFocus();
    }
    update();
    if (commit && inlineTarget)
    {
        inlineTarget->tryHandle(this, FXSEL(SEL_COMMAND, inlineMessage), (void*)&text);
    }
    inlineCommitIndex = -1;
    inlineLabel = "";
    inlineClosing = false;
}


// Pass a key event to the inline editor; other keys are swallowed while editing
FXbool IconList::forwardInlineEditorKey(FXObject* sender, FXSelector sel, void* ptr)
{
    if (!isInlineEditing() || !inlineEditor)
    {
        return false;
    }
    inlineEditor->handle(sender, sel, ptr);
    return true;
}


// Enter pressed in the inline editor
long IconList::onInlineEditorCommand(FXObject*, FXSelector, void*)
{
    endInlineEdit(true);
    return 1;
}


long IconList::onInlineEditorPopupMenu(FXObject*, FXSelector, void* ptr)
{
    if (!isInlineEditing() || !inlineEditor)
    {
        return 0;
    }

    FXEvent* event = (FXEvent*)ptr;
    getApp()->removeChore(this, ID_INLINE_COMMIT);
    inlinePopupActive = true;

    FXMenuPane menu(this);
    new FXMenuCommand(&menu, _("C&ut"), minicuticon, inlineEditor, FXTextField::ID_CUT_SEL);
    new FXMenuCommand(&menu, _("&Copy"), minicopyicon, inlineEditor, FXTextField::ID_COPY_SEL);
    new FXMenuCommand(&menu, _("&Paste"), minipasteicon, inlineEditor, FXTextField::ID_PASTE_SEL);
    new FXMenuSeparator(&menu);
    new FXMenuCommand(&menu, _("Cancel"), NULL, this, ID_INLINE_CANCEL);
    new FXMenuCommand(&menu, _("Rename"), minirenameicon, this, ID_INLINE_EDITOR);
    menu.create();
    menu.popup(NULL, event->root_x, event->root_y);
    getApp()->runModalWhileShown(&menu);

    inlinePopupActive = false;
    if (isInlineEditing())
    {
        inlineEditor->setFocus();
    }
    return 1;
}


long IconList::onInlineEditorCancelCommand(FXObject*, FXSelector, void*)
{
    endInlineEdit(false);
    return 1;
}


// Escape cancels inline editing
long IconList::onInlineEditorKeyPress(FXObject*, FXSelector, void* ptr)
{
    FXEvent* event = (FXEvent*)ptr;
    if (event->code == KEY_Escape)
    {
        endInlineEdit(false);
        return 1;
    }
    return 0;
}


// The editor lost the focus: commit once the focus has settled elsewhere
long IconList::onInlineEditorFocusOut(FXObject*, FXSelector, void*)
{
    if (isInlineEditing() && !inlineClosing && !inlinePopupActive)
    {
        getApp()->addChore(this, ID_INLINE_COMMIT);
    }
    return 0;
}


long IconList::onInlineEditorChore(FXObject*, FXSelector sel, void*)
{
    if (inlinePopupActive)
    {
        return 1;
    }
    if (FXSELID(sel) == ID_INLINE_CANCEL)
    {
        endInlineEdit(false);
    }
    // Switching to another application keeps the focus chain: keep editing then
    else if (isInlineEditing() && !inlineEditorHasFocus())
    {
        endInlineEdit(true);
    }
    else if (isInlineEditing())
    {
        int tx, ty, tw, th, ax, aw;
        int top = (options & (ICONLIST_BIG_ICONS | ICONLIST_MINI_ICONS)) ? 0 : header->getDefaultHeight();
        if (getItemLabelRect(inlineIndex, tx, ty, tw, th, ax, aw) && ((ty < top) || (ty + th > viewport_h)))
        {
            endInlineEdit(true);
        }
    }
    return 1;
}


// Create custom item
IconItem* IconList::createItem(const FXString& text, FXIcon* big, FXIcon* mini, void* ptr)
{
    return new IconItem(getApp(), text, big, mini, ptr);
}


// Retrieve item
IconItem* IconList::getItem(int index) const
{
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::getItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    return items[index];
}


// Replace item with another
int IconList::setItem(int index, IconItem* item, FXbool notify)
{
    // Must have item
    if (!item)
    {
        fprintf(stderr, "%s::setItem: item is NULL.\n", getClassName());
        exit(EXIT_FAILURE);
    }

    // Must be in range
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::setItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }

    // Notify item will be replaced
    if (notify && target)
    {
        target->tryHandle(this, FXSEL(SEL_REPLACED, message), (void*)(FXival)index);
    }

    // Copy the state over
    item->state = items[index]->state;

    // Delete old
    delete items[index];

    // Add new
    items[index] = item;
    ++itemRevision;

    // Redo layout
    recalc();
    return index;
}


// Replace item with another
int IconList::setItem(int index, const FXString& text, FXIcon* big, FXIcon* mini, void* ptr, FXbool notify)
{
    return setItem(index, createItem(text, big, mini, ptr), notify);
}


// Insert item
int IconList::insertItem(int index, IconItem* item, FXbool notify)
{
    cancelSelectionReduce();
    int old = current;

    // Must have item
    if (!item)
    {
        fprintf(stderr, "%s::insertItem: item is NULL.\n", getClassName());
        exit(EXIT_FAILURE);
    }

    // Must be in range
    if ((index < 0) || (items.no() < index))
    {
        fprintf(stderr, "%s::insertItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }

    // Add item to list
    items.insert(index, item);
    ++itemRevision;

    // Adjust indices
    if (anchor >= index)
    {
        anchor++;
    }
    if (extent >= index)
    {
        extent++;
    }
    if (current >= index)
    {
        current++;
    }
    if (viewable >= index)
    {
        viewable++;
    }
    if ((current < 0) && (items.no() == 1))
    {
        current = 0;
    }

    // Notify item has been inserted
    if (notify && target)
    {
        target->tryHandle(this, FXSEL(SEL_INSERTED, message), (void*)(FXival)index);
    }

    // Current item may have changed
    if (old != current)
    {
        if (notify && target)
        {
            target->tryHandle(this, FXSEL(SEL_CHANGED, message), (void*)(FXival)current);
        }
    }

    // Was new item
    if ((0 <= current) && (current == index))
    {
        if (hasFocus())
        {
            items[current]->setFocus(true);
        }
        if (((options & SELECT_MASK) == ICONLIST_BROWSESELECT) && items[current]->isEnabled())
        {
            selectItem(current, notify);
        }
    }

    // Redo layout
    recalc();
    return index;
}


// Insert item
int IconList::insertItem(int index, const FXString& text, FXIcon* big, FXIcon* mini, void* ptr, FXbool notify)
{
    return insertItem(index, createItem(text, big, mini, ptr), notify);
}


// Append item
int IconList::appendItem(IconItem* item, FXbool notify)
{
    return insertItem(items.no(), item, notify);
}


// Append item
int IconList::appendItem(const FXString& text, FXIcon* big, FXIcon* mini, void* ptr, FXbool notify)
{
    return insertItem(items.no(), createItem(text, big, mini, ptr), notify);
}


// Prepend item
int IconList::prependItem(IconItem* item, FXbool notify)
{
    return insertItem(0, item, notify);
}


// Prepend item
int IconList::prependItem(const FXString& text, FXIcon* big, FXIcon* mini, void* ptr, FXbool notify)
{
    return insertItem(0, createItem(text, big, mini, ptr), notify);
}


// Fill list by appending items from array of strings
int IconList::fillItems(const char** strings, FXIcon* big, FXIcon* mini, void* ptr, FXbool notify)
{
    int n = 0;

    if (strings)
    {
        while (strings[n])
        {
            appendItem(strings[n++], big, mini, ptr, notify);
        }
    }
    return n;
}


// Fill list by appending items from newline separated strings
int IconList::fillItems(const FXString& strings, FXIcon* big, FXIcon* mini, void* ptr, FXbool notify)
{
    int n = 0;
    FXString text;

    while (!(text = strings.section('\n', n)).empty())
    {
        appendItem(text, big, mini, ptr, notify);
        n++;
    }
    return n;
}


// Move item from oldindex to newindex
int IconList::moveItem(int newindex, int oldindex, FXbool notify)
{
    int old = current;
    IconItem* item;

    // Must be in range
    if ((newindex < 0) || (oldindex < 0) || (items.no() <= newindex) || (items.no() <= oldindex))
    {
        fprintf(stderr, "%s::moveItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }

    // Did it change?
    if (oldindex != newindex)
    {
        // Move item
        item = items[oldindex];
        items.erase(oldindex);
        items.insert(newindex, item);
        ++itemRevision;

        // Move item down
        if (newindex < oldindex)
        {
            if ((newindex <= anchor) && (anchor < oldindex))
            {
                anchor++;
            }
            if ((newindex <= extent) && (extent < oldindex))
            {
                extent++;
            }
            if ((newindex <= current) && (current < oldindex))
            {
                current++;
            }
            if ((newindex <= viewable) && (viewable < oldindex))
            {
                viewable++;
            }
        }
        // Move item up
        else
        {
            if ((oldindex < anchor) && (anchor <= newindex))
            {
                anchor--;
            }
            if ((oldindex < extent) && (extent <= newindex))
            {
                extent--;
            }
            if ((oldindex < current) && (current <= newindex))
            {
                current--;
            }
            if ((oldindex < viewable) && (viewable <= newindex))
            {
                viewable--;
            }
        }

        // Adjust if it was equal
        if (anchor == oldindex)
        {
            anchor = newindex;
        }
        if (extent == oldindex)
        {
            extent = newindex;
        }
        if (current == oldindex)
        {
            current = newindex;
        }
        if (viewable == oldindex)
        {
            viewable = newindex;
        }

        // Current item may have changed
        if (old != current)
        {
            if (notify && target)
            {
                target->tryHandle(this, FXSEL(SEL_CHANGED, message), (void*)(FXival)current);
            }
        }

        // Redo layout
        recalc();
    }
    return newindex;
}


// Extract node from list
IconItem* IconList::extractItem(int index, FXbool notify)
{
    IconItem* result;
    int old = current;

    // Must be in range
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::extractItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }

    // Notify item will be deleted
    if (notify && target)
    {
        target->tryHandle(this, FXSEL(SEL_DELETED, message), (void*)(FXival)index);
    }

    // Extract item
    result = items[index];

    // Remove from list
    items.erase(index);
    ++itemRevision;

    // Adjust indices
    if ((anchor > index) || (anchor >= items.no()))
    {
        anchor--;
    }
    if ((extent > index) || (extent >= items.no()))
    {
        extent--;
    }
    if ((current > index) || (current >= items.no()))
    {
        current--;
    }
    if ((viewable > index) || (viewable >= items.no()))
    {
        viewable--;
    }

    // Current item has changed
    if (index <= old)
    {
        if (notify && target)
        {
            target->tryHandle(this, FXSEL(SEL_CHANGED, message), (void*)(FXival)current);
        }
    }

    // Deleted current item
    if ((0 <= current) && (index == old))
    {
        if (hasFocus())
        {
            items[current]->setFocus(true);
        }
        if (((options & SELECT_MASK) == ICONLIST_BROWSESELECT) && items[current]->isEnabled())
        {
            selectItem(current, notify);
        }
    }

    // Redo layout
    recalc();

    // Return item
    return result;
}


// Remove node from list
void IconList::removeItem(int index, FXbool notify)
{
    cancelSelectionReduce();
    int old = current;

    // Must be in range
    if ((index < 0) || (items.no() <= index))
    {
        fprintf(stderr, "%s::removeItem: index out of range.\n", getClassName());
        exit(EXIT_FAILURE);
    }

    // Notify item will be deleted
    if (notify && target)
    {
        target->tryHandle(this, FXSEL(SEL_DELETED, message), (void*)(FXival)index);
    }

    // Delete item
    delete items[index];

    // Remove from list
    items.erase(index);
    ++itemRevision;

    // Adjust indices
    if ((anchor > index) || (anchor >= items.no()))
    {
        anchor--;
    }
    if ((extent > index) || (extent >= items.no()))
    {
        extent--;
    }
    if ((current > index) || (current >= items.no()))
    {
        current--;
    }
    if ((viewable > index) || (viewable >= items.no()))
    {
        viewable--;
    }

    // Current item has changed
    if (index <= old)
    {
        if (notify && target)
        {
            target->tryHandle(this, FXSEL(SEL_CHANGED, message), (void*)(FXival)current);
        }
    }

    // Deleted current item
    if ((0 <= current) && (index == old))
    {
        if (hasFocus())
        {
            items[current]->setFocus(true);
        }
        if (((options & SELECT_MASK) == ICONLIST_BROWSESELECT) && items[current]->isEnabled())
        {
            selectItem(current, notify);
        }
    }

    // Redo layout
    recalc();
}


// Remove all items
void IconList::clearItems(FXbool notify)
{
    cancelSelectionReduce();
    int old = current;

    // Delete items
    for (int index = items.no() - 1; 0 <= index; index--)
    {
        if (notify && target)
        {
            target->tryHandle(this, FXSEL(SEL_DELETED, message), (void*)(FXival)index);
        }
        delete items[index];
    }

    // Free array
    items.clear();
    ++itemRevision;

    // Adjust indices
    current = -1;
    anchor = -1;
    extent = -1;
    viewable = -1;

    // Current item has changed
    if (old != -1)
    {
        if (notify && target)
        {
            target->tryHandle(this, FXSEL(SEL_CHANGED, message), (void*)(FXival) - 1);
        }
    }

    // Redo layout
    recalc();
}


// Change the font
void IconList::setFont(FXFont* fnt)
{
    if (!fnt)
    {
        fprintf(stderr, "%s::setFont: NULL font specified.\n", getClassName());
        exit(EXIT_FAILURE);
    }
    if (font != fnt)
    {
        font = fnt;
        recalc();
        update();
    }
}


// Set text color
void IconList::setTextColor(FXColor clr)
{
    if (clr != textColor)
    {
        textColor = clr;
        update();
    }
}


// Set select background color
void IconList::setSelBackColor(FXColor clr)
{
    if (clr != selbackColor)
    {
        selbackColor = clr;
        update();
    }
}


// Set selected text color
void IconList::setSelTextColor(FXColor clr)
{
    if (clr != seltextColor)
    {
        seltextColor = clr;
        update();
    }
}


// Set text width
void IconList::setItemSpace(int s)
{
    if (s < 1)
    {
        s = 1;
    }
    if (itemSpace != s)
    {
        itemSpace = s;
        recalc();
    }
}


// Change list style
void IconList::setListStyle(FXuint style)
{
    FXuint opts = (options & ~STYLE_MASK) | (style & STYLE_MASK);

    if (options != opts)
    {
        options = opts;
        recalc();
    }
}


// Get list style
FXuint IconList::getListStyle() const
{
    return options & STYLE_MASK;
}


// Get list type
FXuint IconList::getListType() const
{
    return options & TYPE_MASK;
}


// Change help text
void IconList::setHelpText(const FXString& text)
{
    help = text;
}


// Set ignore case flag
void IconList::setIgnoreCase(FXbool icase)
{
    ignorecase = icase;
}


// Get column id from header position
// Return 0 when position is not valid
FXuint IconList::getHeaderId(int index)
{
    if (index < 0 || index >= getNumHeaders())
    {
        appLog(APP_LOG_ERRORS, "icon-list-header-index-invalid",
               FXString(getClassName()) + ": " + FXStringVal(index));
        return 0;
    }

    int id = 0;

    // In a search list
    if (options & ICONLIST_SEARCH)
    {
        if (index < (int)nbCols)
        {
            id = idCol[index];
        }
    }
    // In a normal list
    else
    {
        // In trash
        if (inTrash)
        {
            if (index < (int)nbColsTrash)
            {
                id = idColTrash[index];
            }
        }
        // Not in trash
        else
        {
            if (index < (int)nbCols)
            {
                id = idCol[index];
            }
        }
    }

    return id;
}


// Get header name from column id
FXString IconList::getHeaderName(FXuint id)
{
    FXString name;

    switch (id)
    {
    case FileList::ID_COL_NAME:
        name = _("Name");
        break;

    case FileList::ID_COL_DIRNAME:
        name = _("Folder Name");
        break;

    case FileList::ID_COL_ORIGPATH:
        name = _("Original Path");
        break;

    case FileList::ID_COL_SIZE:
        name = _("Size");
        break;

    case FileList::ID_COL_TYPE:
        name = _("Type");
        break;

    case FileList::ID_COL_EXT:
        name = _("Extension");
        break;

    case FileList::ID_COL_DATE:
        name = _("Modified Date");
        break;

    case FileList::ID_COL_DELDATE:
        name = _("Deletion Date");
        break;

    case FileList::ID_COL_USER:
        name = _("User");
        break;

    case FileList::ID_COL_GROUP:
        name = _("Group");
        break;

    case FileList::ID_COL_PERMS:
        name = _("Permissions");
        break;

    case FileList::ID_COL_LINK:
        name = _("Link");
        break;
    }
    return name;
}




// Save data
void IconList::save(FXStream& store) const
{
    FXScrollArea::save(store);
    store << header;
    items.save(store);
    store << nrows;
    store << ncols;
    store << anchor;
    store << current;
    store << extent;
    store << font;
    store << textColor;
    store << selbackColor;
    store << seltextColor;
    store << itemSpace;
    store << itemWidth;
    store << itemHeight;
    store << help;
}


// Load data
void IconList::load(FXStream& store)
{
    FXScrollArea::load(store);
    store >> header;
    items.load(store);
    store >> nrows;
    store >> ncols;
    store >> anchor;
    store >> current;
    store >> extent;
    store >> font;
    store >> textColor;
    store >> selbackColor;
    store >> seltextColor;
    store >> itemSpace;
    store >> itemWidth;
    store >> itemHeight;
    store >> help;
}


void IconList::cancelSelectionReduce()
{
    getApp()->removeTimeout(this, ID_REDUCE_SELECTION);
    reduceitem = NULL;
}


// Keys and the context menu act on what the pending plain click selected
void IconList::flushSelectionReduce()
{
    if (reduceitem)
    {
        getApp()->removeTimeout(this, ID_REDUCE_SELECTION);
        onReduceSelection(this, FXSEL(SEL_TIMEOUT, ID_REDUCE_SELECTION), NULL);
    }
}


FXbool IconList::hasMultipleSelection() const
{
    int n = 0;
    for (int i = 0; i < items.no(); i++)
    {
        if (items[i]->isSelected() && (++n > 1))
        {
            return true;
        }
    }
    return false;
}


// Plain click on a multiple selection was not followed by a second click
long IconList::onReduceSelection(FXObject*, FXSelector, void*)
{
    int item = (reduceitem != NULL) ? items.find(reduceitem) : -1;
    reduceitem = NULL;
    if ((0 <= item) && items[item]->isSelected() && hasMultipleSelection())
    {
        killSelection(true);
        selectItem(item, true);
        setCurrentItem(item, true);
        setAnchorItem(item);
    }
    return 1;
}


void IconList::ensureBackBuffer(int w, int h)
{
    w = FXMAX(1, w);
    h = FXMAX(1, h);
    if (!backBuffer || backBufferWidth < w || backBufferHeight < h)
    {
        freeBackBuffer();
        backBufferWidth = FXMAX(w, backBufferWidth);
        backBufferHeight = FXMAX(h, backBufferHeight);
        backBuffer = new FXImage(getApp(), NULL, IMAGE_OWNED, backBufferWidth, backBufferHeight);
        if (xid)
        {
            backBuffer->create();
        }
    }
}

void IconList::freeBackBuffer()
{
    if (backBuffer)
    {
        delete backBuffer;
        backBuffer = NULL;
    }
    backBufferWidth = 0;
    backBufferHeight = 0;
}

// Cleanup
IconList::~IconList()
{
    freeBackBuffer();
    clearBackgroundEffect();
    getApp()->removeTimeout(this, ID_TIPTIMER);
    getApp()->removeTimeout(this, ID_LOOKUPTIMER);
    getApp()->removeTimeout(this, ID_REDUCE_SELECTION);
    getApp()->removeChore(this, ID_INLINE_COMMIT);
    getApp()->removeChore(this, ID_INLINE_CANCEL);
    clearItems(false);
    header = (FXHeader*)-1L;
    font = (FXFont*)-1L;
}
