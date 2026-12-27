#ifndef TABBUTTONS_H
#define TABBUTTONS_H

#include <vector>
#include <map>

#include "xfedefs.h"
#include "xfeutils.h"
#include "DirPanel.h"
#include "FilePanel.h"
#include "BackgroundImage.h"

struct Theme;

class FXAPI TabButtons : public FXHorizontalFrame, public BackgroundImageOwner
{
    FXDECLARE(TabButtons)

protected:
    typedef std::vector<FXButton*> vector_FXButton;
    vector_FXButton tabButtons;                         // Vector of tab buttons
    vector_FXButton closeButtons;                       // Vector of close buttons
    
    FXString* tabPaths = NULL;                          // Vector of tab paths
    FXuint tabViews[NMAX_TABS] = { 0 };
    typedef std::map<FXuint, FXuint> ColumnWidths;
    ColumnWidths tabColumns[NMAX_TABS];
    FXuint tabColumnModes[NMAX_TABS] = {};
    ColumnWidths captureColumns() const;
    void applyColumns(FXuint);
    
    FXuint nbActiveTabs = 0;                            // Number of active tabs
    FXuint currentTab = 0;                              // Index of current tab
    FXuint prevTab = 0;                                 // Index of previous current tab
    FXbool restoringTabs = false;
    
    FilePanel* filepanel = NULL;
    DirPanel* dirpanel = NULL;

    FXFont* normalFont = NULL;
    FXFont* highlightFont = NULL;
    
    FXColor shadecolor = FXRGB(0, 0, 0);                // Base color
    FXColor basecolor = FXRGB(0, 0, 0);                 // Shade color
    FXColor activecolor = FXRGB(0, 0, 0);               // Current tab color
    FXColor textcolor = FXRGB(0, 0, 0);
    FXColor activeTextColor = FXRGB(0, 0, 0);

    void setTabColor(int, FXColor);
    void showTabStates(void);
    
    TabButtons()
    {
    }

private:


public:
    struct State
    {
        std::vector<FXString> paths;
        std::vector<FXuint> views;
        std::vector<ColumnWidths> columns;
        std::vector<FXuint> columnModes;
        std::vector<FXuint> columnOrder;
        FXuint selected = 0;
    };
    State saveState();
    void restoreState(const State&);
    enum
    {
        ID_NEW_TAB = FXHorizontalFrame::ID_LAST,
        ID_REMOVE_ALL_TABS,
        
        ID_START_TAB,
        // Note: Place any additional id's AFTER ID_END_TAB
        ID_END_TAB = ID_START_TAB + NMAX_TABS - 1,

        ID_START_CLOSE,
        // Note: Place any additional id's AFTER ID_END_CLOSE
        ID_END_CLOSE = ID_START_CLOSE + NMAX_TABS - 1,

        ID_START_MOVE_LEFT,
        // Note: Place any additional id's AFTER ID_END_MOVE_LEFT
        ID_END_MOVE_LEFT = ID_START_MOVE_LEFT + NMAX_TABS - 1,

        ID_START_MOVE_RIGHT,
        // Note: Place any additional id's AFTER ID_END_MOVE_RIGHT
        ID_END_MOVE_RIGHT = ID_START_MOVE_RIGHT + NMAX_TABS - 1,

        ID_START_BOOKMARK,
        // Note: Place any additional id's AFTER ID_END_BOOKMARK
        ID_END_BOOKMARK = ID_START_BOOKMARK + NMAX_TABS - 1,

        ID_BOOKMARK_GROUP,
        ID_THEME,
        ID_LAST
    };

    TabButtons(FXComposite*, FilePanel*, DirPanel*, FXuint opts = 0);
    virtual void create();

    virtual ~TabButtons();
    long onCmdPathButton(FXObject*, FXSelector, void*);
    long onCmdCloseButton(FXObject*, FXSelector, void*);
    long onCmdMoveLeft(FXObject*, FXSelector, void*);
    long onCmdMoveRight(FXObject*, FXSelector, void*);
    long onCmdBookmarkTab(FXObject*, FXSelector, void*);
    long onCmdBookmarkGroup(FXObject*, FXSelector, void*);

    void addTab(FXString, FXbool activate = true, FXbool navigate = true);
    FileList::ColumnSizing getColumnSizing(FXuint);
    long onQueryTip(FXObject*, FXSelector, void*);
    long onCmdNewTab(FXObject*, FXSelector, void*);
    long onCmdRemoveAllTabs(FXObject*, FXSelector, void*);
    long onUpdCurrentTab(FXObject*, FXSelector, void*);

    long onCmdPopupMenu(FXObject*, FXSelector, void*);
    long onBlankMenu(FXObject*, FXSelector, void*);
    long onUpdMoveLeft(FXObject* sender, FXSelector sel, void* ptr);
    long onUpdMoveRight(FXObject* sender, FXSelector sel, void* ptr);
    long onTheme(FXObject*, FXSelector, void*);
    long onPaint(FXObject*, FXSelector, void*);
    FXbool allowsBackgroundImage(const FXWindow*) const override;
    
    // Number of active tabs
    FXuint getNumActiveTabs(void)
    {
        return nbActiveTabs;
    }
    
    // Tab label from index
    FXString getLabel(FXuint index)
    {
        FXString label;
        
        if (index >= 0 && index < nbActiveTabs)
        {
            label = tabButtons[index]->getText();
        }
        
        return label;
    }
    
    // Tab path from index
    FXString getPath(FXuint index)
    {
        FXString path;
        
        if (index < nbActiveTabs)
        {
            path = tabPaths[index];
        }
        
        return path;
    }
    
    // Current tab index
    FXuint getCurrentTab(void)
    {
        return currentTab;
    }
    
    FilePanel* getFilePanel() const
    {
        return filepanel;
    }

    // Set current tab from index
    void setCurrentTab(FXuint);
    void moveTab(FXuint, FXuint);
    FXbool canDropFiles(FXuint);
    long dropFiles(FXuint, FXDragAction, void*);
    void clearTabs(void);
    void closeMount(const FXString& mountpoint);
    void saveTabs(const char* section);
    FXbool restoreTabs(const char* section, FXuint selected);

};

// Restore tabs only when an unsuccessful removal leaves the filesystem mounted.
struct UnmountTabRequest
{
    FXString path;
    FXObject* guard = NULL;
};

class UnmountTabGuard : public FXObject
{
    TabButtons* tabs[2] = {NULL, NULL};
    TabButtons::State states[2];
    FXString mountpoint;
    FXbool completed = false;
public:
    UnmountTabGuard(FXMainWindow* window, const FXString& path);
    void commit() { completed = true; }
    long handle(FXObject*, FXSelector, void*) override { commit(); return 1; }
    ~UnmountTabGuard();
};

#endif
