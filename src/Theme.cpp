#include "config.h"
#include "Theme.h"
#include "AppLogger.h"
#include "xfedefs.h"
#include "IconList.h"
#include "BackgroundImage.h"
#include "ComboBox.h"
#include "TextLabel.h"
#include "TabButtons.h"
#include "PathLinker.h"
#include "XFileExplorer.h"
#include "xfeutils.h"
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <array>
#include <iomanip>
#include <locale>
#include <sstream>

namespace
{
const char* const settingsKeys[NUM_COLORS] = {
    "basecolor", "bordercolor", "backcolor", "forecolor", "selbackcolor", "selforecolor",
    "listbackcolor", "listforecolor", "highlightcolor", "pbarcolor", "attentioncolor", "scrollbarcolor"
};

FXString encode(const FXString& text)
{
    FXString result;
    for (FXint i = 0; i < text.length(); ++i)
    {
        unsigned char c = text[i];
        if (isalnum(c) || c == '.' || c == '-' || c == '_' || c == '#')
            result += c;
        else
            result += FXString().format("%%%02X", c);
    }
    return result;
}

FXbool decode(const FXString& text, FXString& result)
{
    result.clear();
    for (FXint i = 0; i < text.length(); ++i)
    {
        if (text[i] != '%')
        {
            if (!text[i] || text[i] == '\r' || text[i] == '\n') return false;
            result += text[i];
            continue;
        }
        if (i + 2 >= text.length() || !isxdigit(static_cast<unsigned char>(text[i + 1])) ||
            !isxdigit(static_cast<unsigned char>(text[i + 2]))) return false;
        unsigned long c = strtoul(text.mid(i + 1, 2).text(), NULL, 16);
        if (!c || c == '\n' || c == '\r') return false;
        result += static_cast<FXchar>(c);
        i += 2;
    }
    return true;
}

FXFont* widgetFont(FXWindow* window)
{
    if (IconList* list = dynamic_cast<IconList*>(window)) return list->getFont();
    if (FXTreeList* list = dynamic_cast<FXTreeList*>(window)) return list->getFont();
    if (FXLabel* label = dynamic_cast<FXLabel*>(window)) return label->getFont();
    if (FXMenuCaption* menu = dynamic_cast<FXMenuCaption*>(window)) return menu->getFont();
    if (FXHeader* header = dynamic_cast<FXHeader*>(window)) return header->getFont();
    if (FXTextField* field = dynamic_cast<FXTextField*>(window)) return field->getFont();
    if (TextLabel* label = dynamic_cast<TextLabel*>(window)) return label->getFont();
    return NULL;
}

void setWidgetFont(FXWindow* window, FXFont* font)
{
    if (IconList* list = dynamic_cast<IconList*>(window)) list->setFont(font);
    if (FXTreeList* list = dynamic_cast<FXTreeList*>(window)) list->setFont(font);
    if (FXLabel* label = dynamic_cast<FXLabel*>(window)) label->setFont(font);
    if (FXMenuCaption* menu = dynamic_cast<FXMenuCaption*>(window)) menu->setFont(font);
    if (FXHeader* header = dynamic_cast<FXHeader*>(window)) header->setFont(font);
    if (FXTextField* field = dynamic_cast<FXTextField*>(window)) field->setFont(font);
    if (TextLabel* label = dynamic_cast<TextLabel*>(window)) label->setFont(font);
}

void apply(FXWindow* window, const Theme& theme, const FXString& parentArea,
           std::map<FXString, FXFont*>& fonts)
{
    FXString area = themeWidgetArea(window, parentArea);
    FXColor background = theme.colorFor(area, "background");
    FXColor foreground = theme.colorFor(area, "foreground");
    FXColor border = theme.colorFor(area, "border");
    FXColor selected = theme.colorFor(area, "selection_background");
    FXColor selectedText = theme.colorFor(area, "selection_foreground");
    FXColor field = area == "address" && !theme.overrides(area, "background") ?
                        theme.colorFor("main", "field") : background;
    xf_widgetcolors(window, background, field, foreground, border, selected, selectedText);
    // Tree lines and expander boxes use the border colour; keep them visible when it matches the background
    if (FXTreeList* tree = dynamic_cast<FXTreeList*>(window))
        if (themeContrast(border, field) < 2.5) tree->setLineColor(themeBlend(field, foreground, 0.55));
    if (DialogTabItem* item = dynamic_cast<DialogTabItem*>(window)) item->setHighlightColor(selected);
    if (IconList* list = dynamic_cast<IconList*>(window))
    {
        list->setHighlightColor(theme.colorFor("list", "alternate"));
        list->setBackgroundEffect(theme.effect, theme.assetRoot);
    }
    if (FXScrollBar* scrollbar = dynamic_cast<FXScrollBar*>(window))
        scrollbar->setBackColor(theme.colorFor("scrollbars", "background"));
    if (FXFont* current = widgetFont(window))
    {
        FXString description = theme.fontFor(area, window->getApp()->getNormalFont()->getFont());
        if (description != current->getFont() || theme.overrides(area, "font") || theme.overrides("main", "font"))
        {
            FXFont*& font = fonts[description];
            if (!font)
            {
                font = new FXFont(window->getApp(), description);
                font->create();
            }
            setWidgetFont(window, font);
        }
    }
    for (FXWindow* child = window->getFirst(); child; child = child->getNext())
        apply(child, theme, area, fonts);
    if (FXString(window->getClassName()) == "TabButtons")
        window->handle(window, FXSEL(SEL_COMMAND, TabButtons::ID_THEME), const_cast<Theme*>(&theme));
    if (FXString(window->getClassName()) == "PathLinker")
        window->handle(window, FXSEL(SEL_COMMAND, PathLinker::ID_THEME), NULL);
    FXPopup* popup = NULL;
    if (FXMenuButton* button = dynamic_cast<FXMenuButton*>(window)) popup = button->getMenu();
    if (FXMenuTitle* title = dynamic_cast<FXMenuTitle*>(window)) popup = title->getMenu();
    if (FXMenuCascade* cascade = dynamic_cast<FXMenuCascade*>(window)) popup = cascade->getMenu();
    if (popup)
    {
        apply(popup, theme, "menus", fonts);
        // Check box and radio outlines use the shadow colour, which can vanish on dark menus
        if (FXMenuPane* pane = dynamic_cast<FXMenuPane*>(popup)) themeImproveMenuContrast(pane);
    }
    window->update();
}
}

Theme::Theme(const char* n, const char* t, FXColor base, FXColor border, FXColor background, FXColor foreground,
             FXColor selection, FXColor selectedText, FXColor list, FXColor listText, FXColor alternate,
             FXColor progress, FXColor attention, FXColor scrollbar) : name(n), tip(t)
{
    const FXColor colors[NUM_COLORS] = {base, border, background, foreground, selection, selectedText,
                                       list, listText, alternate, progress, attention, scrollbar};
    for (FXint i = 0; i < NUM_COLORS; ++i) color[i] = colors[i];
}

FXbool Theme::operator!=(const Theme& other) const
{
    for (FXint i = 0; i < NUM_COLORS; ++i)
        if (color[i] != other.color[i]) return true;
    return effect != other.effect || assetRoot != other.assetRoot || properties != other.properties ||
           deferred != other.deferred;
}

Theme Theme::libraryReference() const
{
    Theme reference;
    reference.name = name;
    reference.tip = tip;
    reference.assetRoot = assetRoot;
    reference.deferred = true;
    return reference;
}

FXString Theme::property(const FXString& area, const FXString& key) const
{
    auto found = properties.find(area + "." + key);
    return found == properties.end() ? FXString::null : found->second;
}

FXbool Theme::overrides(const FXString& area, const FXString& key) const
{
    return properties.find(area + "." + key) != properties.end();
}

void Theme::setProperty(const FXString& area, const FXString& key, const FXString& value)
{
    if (value.empty())
        properties.erase(area + "." + key);
    else
        properties[area + "." + key] = value;
}

void Theme::resetElement(const FXString& area)
{
    FXString prefix = area + ".";
    for (auto item = properties.begin(); item != properties.end(); )
    {
        if (item->first.left(prefix.length()) == prefix)
            item = properties.erase(item);
        else
            ++item;
    }
    if (area == "list") effect.clear();
}

FXColor Theme::colorFor(const FXString& area, const FXString& key) const
{
    FXint role = 0;
    if (key == "foreground") role = area == "list" || area == "tree" || area == "places" ? 7 : 3;
    else if (key == "border") role = 1;
    else if (key == "selection_background") role = 4;
    else if (key == "selection_foreground") role = 5;
    else if (key == "alternate") role = 8;
    else if (key == "progress") role = 9;
    else if (key == "attention") role = 10;
    else if (key == "field") role = 2;
    else if (key == "background")
    {
        if (area == "list" || area == "tree" || area == "places") role = 6;
        else if (area == "scrollbars") role = 11;
    }
    FXColor inherited = color[role];
    FXColor value;
    FXString parentKey;
    if (role == 0) parentKey = "background";
    else if (role == 1) parentKey = "border";
    else if (role == 2) parentKey = "field";
    else if (role == 3) parentKey = "foreground";
    else if (role == 4) parentKey = "selection_background";
    else if (role == 5) parentKey = "selection_foreground";
    if (area != "main" && !parentKey.empty() && themeColorParse(property("main", parentKey), value))
        inherited = themeBlend(inherited, value, FXALPHAVAL(value) / 255.0);
    if (key == "background" && (area == "toolbars" || area == "status" || area == "address" || area == "tabs"))
    {
        FXint level = area == "tabs" ? 2 : 1;
        FXint percent = property("main", "shading").empty() ? 7 : FXCLAMP(0, FXIntVal(property("main", "shading")), 20);
        FXColor tint = (FXREDVAL(inherited) * 299 + FXGREENVAL(inherited) * 587 + FXBLUEVAL(inherited) * 114) / 1000 >= 96 ?
                           FXRGB(0, 0, 0) : FXRGB(255, 255, 255);
        inherited = themeBlend(inherited, tint, FXMIN(60, level * percent) / 100.0);
    }
    FXString text = property(area, key);
    if (!text.empty() && themeColorParse(text, value))
        return themeBlend(inherited, value, FXALPHAVAL(value) / 255.0);
    return inherited;
}

FXString Theme::fontFor(const FXString& area, const FXString& fallback) const
{
    FXString font = property(area, "font");
    if (font.empty()) font = property("main", "font");
    return font.empty() ? fallback : font;
}

FXString Theme::encodeProperties() const
{
    FXString result;
    for (const auto& entry : properties)
    {
        if (!result.empty()) result += '&';
        result += encode(entry.first) + "=" + encode(entry.second);
    }
    return result;
}

FXbool Theme::decodeProperties(const FXString& text, FXString& error)
{
    std::map<FXString, FXString> parsed;
    for (FXint start = 0; start < text.length(); )
    {
        FXint end = text.find('&', start);
        FXString pair = text.mid(start, end < 0 ? text.length() - start : end - start), key, value;
        if (pair.find('=') < 0 || !decode(pair.before('='), key) || !decode(pair.after('='), value) ||
            key.empty() || key.find('.') < 0 || key.find_first_of(";\t\r\n") >= 0)
        {
            error = "Invalid theme properties";
            return false;
        }
        FXString area = key.before('.'), property = key.after('.');
        if (key.contains('=') && area != "palette" && area != "gradient")
        {
            error = "Invalid theme properties";
            return false;
        }
        FXbool valid = false;
        if (area == "palette" || area == "gradient") valid = !property.empty() && value.length() <= 32768;
        else
        {
            const char* areas[] = {"main", "list", "tree", "places", "headers", "tabs", "toolbars",
                                     "address", "status", "menus", "controls", "scrollbars"};
            for (const char* name : areas) if (area == name) valid = true;
            if (property == "background_image" || property == "image_mode" || property == "image_scope")
            {
                // Images used to be set per area; those keys are still read and moved to the main window
                FXbool supported = area == "main" || area == "list" || area == "tree" || area == "places" ||
                                   area == "tabs" || area == "toolbars";
                valid = valid && supported && (property == "background_image" ?
                    BackgroundImage::validReference(value) : property == "image_mode" ?
                    value == "fit" || value == "fill" || value == "tile" :
                    area == "main" && (value == "window" || value == "files" || value == "panels"));
            }
            else if (property == "font") valid = valid && !value.empty() && value.length() <= 512;
            else if (area == "main" && (property == "shading" || property == "opacity" || property == "image_opacity"))
            {
                char* end = NULL;
                long number = strtol(value.text(), &end, 10);
                valid = valid && !value.empty() && end && !*end &&
                        number >= (property == "opacity" ? 20 : 0) && number <= (property == "shading" ? 20 : 100);
            }
            else
            {
                FXColor color;
                const char* colors[] = {"background", "foreground", "field", "border", "selection_background",
                                           "selection_foreground", "alternate"};
                FXbool known = false;
                for (const char* name : colors) if (property == name) known = true;
                valid = valid && known && themeColorParse(value, color);
            }
        }
        if (!valid)
        {
            error = "Invalid theme property: " + key;
            return false;
        }
        parsed[key] = value;
        if (end < 0) break;
        start = end + 1;
        if (start == text.length())
        {
            error = "Invalid theme properties";
            return false;
        }
    }
    const char* legacyAreas[] = {"list", "tree", "places", "tabs", "toolbars"};
    for (const char* legacy : legacyAreas)
    {
        FXString image = FXString(legacy) + ".background_image", mode = FXString(legacy) + ".image_mode";
        if (!parsed.count("main.background_image") && parsed.count(image))
        {
            parsed["main.background_image"] = parsed[image];
            if (parsed.count(mode)) parsed["main.image_mode"] = parsed[mode];
        }
        parsed.erase(image);
        parsed.erase(mode);
    }
    properties.swap(parsed);
    return true;
}

FXbool Theme::validName(const FXString& name, FXString& error)
{
    FXString trimmed = name;
    trimmed.trim();
    if (trimmed.empty())
    {
        error = "Enter a non-empty theme name.";
        return false;
    }
    if (trimmed == "." || trimmed == ".." || trimmed[0] == '.' ||
        trimmed.find_first_of(";\r\n") >= 0)
    {
        error = "Enter a theme name without a leading dot, semicolons or newlines.";
        return false;
    }
    return true;
}

FXbool Theme::validateLibrary(FXString& error) const
{
    if (!validName(name, error)) return false;
    if (tip.find_first_of("\r\n") >= 0)
    {
        error = "The theme description cannot contain newlines.";
        return false;
    }
    FXString details = encodeProperties();
    if (details.length() > 65536)
    {
        error = "The theme is too large to save as a readable theme file.";
        return false;
    }
    Theme decoded;
    FXString decodeError;
    if (!decoded.decodeProperties(details, decodeError))
    {
        error = "The theme cannot be reloaded: " + decodeError;
        return false;
    }
    return true;
}

Theme Theme::current(FXApp* app)
{
    Theme theme;
    const FXColor defaults[NUM_COLORS] = {app->getBaseColor(), app->getBorderColor(), app->getBackColor(),
        app->getForeColor(), app->getSelbackColor(), app->getSelforeColor(), app->getBackColor(),
        app->getForeColor(), app->getBackColor(), app->getSelbackColor(), FXRGB(255, 0, 0), app->getBaseColor()};
    for (FXint i = 0; i < NUM_COLORS; ++i)
        theme.color[i] = app->reg().readColorEntry("SETTINGS", settingsKeys[i], defaults[i]);
    theme.effect = app->reg().readStringEntry("SETTINGS", "list_background_effect",
                                               "fill=gradient colors=#135563,#0A2A33,#05141A direction=vertical");
    FXString folder = app->reg().readStringEntry("SETTINGS", "theme_asset_folder", "");
    if (!folder.empty())
    {
        FXString root = FXPath::absolute(xf_userdatahome() + PATHSEPSTRING "themes" PATHSEPSTRING
                                         "colors" PATHSEPSTRING + folder);
        if (folder != "." && folder != ".." && folder.find_first_of("/\\\r\n") < 0 &&
            !xf_islink(root) && xf_isdirectory(root))
            theme.assetRoot = root;
        else
            appLog(APP_LOG_ERRORS, "theme-asset-folder-invalid", folder);
    }
    FXString details;
    for (FXint i = 0; i < 128; ++i)
    {
        FXString key = FXStringFormat("theme_details_%03d", i);
        FXString chunk = app->reg().readStringEntry("SETTINGS", key.text(), "");
        if (chunk.empty()) break;
        details += chunk;
    }
    if (details.empty()) details = app->reg().readStringEntry("SETTINGS", "theme_details", "");
    FXString error;
    if (!theme.decodeProperties(details, error))
        appLog(APP_LOG_ERRORS, "theme-properties-invalid", error);
    if (theme.property("main", "shading").empty())
        theme.setProperty("main", "shading", FXStringVal(app->reg().readUnsignedEntry("SETTINGS", "bar_shading", 7)));
    if (theme.property("main", "font").empty())
        theme.setProperty("main", "font", app->getNormalFont()->getFont());
    return theme;
}

FXbool Theme::writeActive(FXSettings& settings) const
{
    FXString details = encodeProperties();
    if (details.length() > 128000)
        return false;
    for (FXint i = 0; i < NUM_COLORS; ++i) settings.writeColorEntry("SETTINGS", settingsKeys[i], color[i]);
    settings.writeColorEntry("SETTINGS", "hilitecolor", makeHiliteColor(color[0]));
    settings.writeColorEntry("SETTINGS", "shadowcolor", makeShadowColor(color[0]));
    settings.writeStringEntry("SETTINGS", "list_background_effect", effect.text());
    settings.deleteEntry("SETTINGS", "theme_details");
    for (FXint i = 0; i < 128; ++i)
        settings.deleteEntry("SETTINGS", FXStringFormat("theme_details_%03d", i).text());
    for (FXint start = 0; start < details.length(); start += 1000)
    {
        FXString key = FXStringFormat("theme_details_%03d", start / 1000);
        settings.writeStringEntry("SETTINGS", key.text(), details.mid(start, 1000).text());
    }
    FXString library = FXPath::absolute(xf_userdatahome() + PATHSEPSTRING "themes" PATHSEPSTRING "colors");
    if (!assetRoot.empty() && FXPath::directory(assetRoot) == library && !xf_islink(assetRoot))
        settings.writeStringEntry("SETTINGS", "theme_asset_folder", FXPath::name(assetRoot).text());
    else
        settings.deleteEntry("SETTINGS", "theme_asset_folder");
    FXString font = property("main", "font");
    if (!font.empty()) settings.writeStringEntry("SETTINGS", "font", font.text());
    FXString shading = property("main", "shading");
    if (!shading.empty()) settings.writeUnsignedEntry("SETTINGS", "bar_shading", FXUIntVal(shading));
    return true;
}

FXString themeNumberText(FXdouble number, FXint precision)
{
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::fixed << std::setprecision(precision) << number;
    return output.str().c_str();
}

FXbool themeNumberParse(const FXString& text, FXdouble& number)
{
    std::istringstream input(text.text());
    input.imbue(std::locale::classic());
    input >> std::noskipws >> number;
    return !input.fail() && input.peek() == std::char_traits<char>::eof() && std::isfinite(number);
}

FXString themeColorText(FXColor color, FXbool alpha)
{
    FXString text;
    text.format("#%02X%02X%02X", FXREDVAL(color), FXGREENVAL(color), FXBLUEVAL(color));
    if (alpha) text += FXString().format("%02X", FXALPHAVAL(color));
    return text;
}

FXbool themeColorParse(const FXString& text, FXColor& color)
{
    FXString value = FXString(text).trim();
    if ((value.length() != 7 && value.length() != 9) || value[0] != '#') return false;
    for (FXint i = 1; i < value.length(); ++i)
        if (!isxdigit(static_cast<unsigned char>(value[i]))) return false;
    unsigned long number = strtoul(value.text() + 1, NULL, 16);
    if (value.length() == 7)
        color = FXRGB((number >> 16) & 255, (number >> 8) & 255, number & 255);
    else
        color = FXRGBA((number >> 24) & 255, (number >> 16) & 255, (number >> 8) & 255, number & 255);
    return true;
}

FXColor themeBlend(FXColor background, FXColor foreground, double alpha)
{
    return FXRGB(static_cast<int>(FXREDVAL(background) * (1 - alpha) + FXREDVAL(foreground) * alpha + 0.5),
                 static_cast<int>(FXGREENVAL(background) * (1 - alpha) + FXGREENVAL(foreground) * alpha + 0.5),
                 static_cast<int>(FXBLUEVAL(background) * (1 - alpha) + FXBLUEVAL(foreground) * alpha + 0.5));
}

double themeLuminance(FXColor color)
{
    static const std::array<double, 256> values = [] {
        std::array<double, 256> result;
        for (size_t i = 0; i < result.size(); ++i)
        {
            double normalized = i / 255.0;
            result[i] = normalized <= 0.04045 ? normalized / 12.92 : pow((normalized + 0.055) / 1.055, 2.4);
        }
        return result;
    }();
    return 0.2126 * values[FXREDVAL(color)] + 0.7152 * values[FXGREENVAL(color)] + 0.0722 * values[FXBLUEVAL(color)];
}

double themeContrast(FXColor foreground, FXColor background)
{
    if (FXALPHAVAL(foreground) != 255) foreground = themeBlend(background, foreground, FXALPHAVAL(foreground) / 255.0);
    double a = themeLuminance(foreground), b = themeLuminance(background);
    return (FXMAX(a, b) + 0.05) / (FXMIN(a, b) + 0.05);
}

void themeImproveMenuContrast(FXMenuPane* menu)
{
    for (FXWindow* child = menu->getFirst(); child; child = child->getNext())
    {
        FXMenuCaption* caption = dynamic_cast<FXMenuCaption*>(child);
        if (!caption) continue;
        const FXColor selected = caption->getSelBackColor();
        if (themeContrast(caption->getSelTextColor(), selected) < 4.5)
        {
            FXColor text = caption->getTextColor();
            if (themeContrast(text, selected) < 4.5)
            {
                const FXColor black = FXRGB(0, 0, 0), white = FXRGB(255, 255, 255);
                text = themeContrast(black, selected) >= themeContrast(white, selected) ? black : white;
            }
            caption->setSelTextColor(text);
        }
        const FXbool dimShadow = themeContrast(caption->getShadowColor(), caption->getBackColor()) < 3.0;
        const FXbool dimHilite = themeContrast(caption->getHiliteColor(), caption->getBackColor()) < 3.0;
        if (dimShadow || dimHilite)
        {
            FXColor muted = themeBlend(caption->getBackColor(), caption->getTextColor(), 0.65);
            if (themeContrast(muted, caption->getBackColor()) < 3.0) muted = caption->getTextColor();
            if (dimShadow) caption->setShadowColor(muted);
            if (dimHilite) caption->setHiliteColor(muted);
        }
        if (FXMenuCascade* cascade = dynamic_cast<FXMenuCascade*>(child))
        {
            FXMenuPane* submenu = dynamic_cast<FXMenuPane*>(cascade->getMenu());
            if (submenu && submenu != menu) themeImproveMenuContrast(submenu);
        }
    }
}

FXString themeWidgetArea(FXWindow* window, const FXString& parent)
{
    FXString name = window->getClassName();
    if (dynamic_cast<FXScrollBar*>(window)) return "scrollbars";
    if (dynamic_cast<IconList*>(window)) return "list";
    if (name == "Places" || name == "SidebarTree") return "places";
    if (dynamic_cast<FXTreeList*>(window)) return "tree";
    if (dynamic_cast<FXHeader*>(window)) return "headers";
    if (name == "TabButtons" || name == "TabDragButton" || name == "TabCloseButton") return "tabs";
    if (dynamic_cast<FXTabItem*>(window) || dynamic_cast<FXTabBook*>(window)) return "tabs";
    if (name == "PathLinker" || dynamic_cast<ComboBox*>(window)) return "address";
    if (dynamic_cast<FXStatusBar*>(window) || dynamic_cast<FXStatusLine*>(window)) return "status";
    if (dynamic_cast<FXMenuCaption*>(window) || dynamic_cast<FXMenuPane*>(window) ||
        dynamic_cast<FXMenuBar*>(window)) return "menus";
    if (dynamic_cast<FXToolBar*>(window)) return "toolbars";
    if (dynamic_cast<FXTextField*>(window) || dynamic_cast<TextLabel*>(window))
        return parent == "toolbars" ? FXString("address") : parent;
    if (dynamic_cast<FXButton*>(window) && parent == "main") return "controls";
    for (FXWindow* ancestor = window->getParent(); ancestor; ancestor = ancestor->getParent())
        if (FXString(ancestor->getClassName()) == "FilePanel")
        {
            FXString area = static_cast<FilePanel*>(ancestor)->themeArea(window);
            if (!area.empty()) return area;
            break;
        }
    return parent;
}

void applyThemeWidgets(FXWindow* window, const Theme& theme, std::vector<FXFont*>& ownedFonts)
{
    std::map<FXString, FXFont*> fonts;
    for (FXFont* font : ownedFonts) fonts[font->getFont()] = font;
    apply(window, theme, "main", fonts);
    ownedFonts.clear();
    for (const auto& entry : fonts) ownedFonts.push_back(entry.second);
}

void xf_windowcolors(FXWindow* window)
{
    FXWindow* shell = window->getShell();
    while (dynamic_cast<FXPopup*>(shell))
    {
        FXWindow* owner = shell->getOwner();
        if (!owner || owner->getShell() == shell) break;
        shell = owner->getShell();
    }
    if (FXString(shell->getClassName()) == "XFileExplorer")
        shell->handle(window, FXSEL(SEL_COMMAND, XFileExplorer::ID_THEME_REQUEST), window);
    else
        xf_dialogcolors(window);
    // Standalone popups need the same disabled-text contrast as menus opened from buttons
    if (FXMenuPane* pane = dynamic_cast<FXMenuPane*>(window)) themeImproveMenuContrast(pane);
}
