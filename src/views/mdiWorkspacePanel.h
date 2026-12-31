#ifndef MDI_WORKSPACE_PANEL_H__
#define MDI_WORKSPACE_PANEL_H__

#include <functional>
#include <vector>

#include <wx/eventfilter.h>
#include <wx/panel.h>
#include <wx/string.h>

class mdiWorkspacePanel;

class mdiChildWindow : public wxPanel
{
public:
    mdiChildWindow(mdiWorkspacePanel* workspace,
                   wxWindow* content,
                   const wxString& title,
                   const wxPoint& pos,
                   const wxSize& size);

    wxWindow* content() const { return content_; }
    const wxString& title() const { return title_; }
    void setTitle(const wxString& title);

    bool isActive() const { return active_; }
    void setActive(bool active);

    bool isMaximized() const { return maximized_; }
    void toggleMaximize();
    void restoreFromMaximize();
    void fitToWorkspace();

    wxWindow* releaseContent(wxWindow* newParent);

private:
    static constexpr int kTitleHeight = 26;
    static constexpr int kBorderWidth = 5;
    static constexpr int kBtnWidth = 28;
    static constexpr int kBtnHeight = 20;

    enum class hoverButton
    {
        none,
        detach,
        maximize,
        close
    };

    enum class dragMode
    {
        none,
        move,
        resizeLeft,
        resizeRight,
        resizeTop,
        resizeBottom,
        resizeTopLeft,
        resizeTopRight,
        resizeBottomLeft,
        resizeBottomRight
    };

    void layoutContent();
    wxRect closeBtnRect() const;
    wxRect maxBtnRect() const;
    wxRect detachBtnRect() const;
    dragMode hitTest(const wxPoint& pt) const;
    void updateCursorForHit(dragMode mode);

    void onPaint(wxPaintEvent& event);
    void onSize(wxSizeEvent& event);
    void onMouseDown(wxMouseEvent& event);
    void onMouseMove(wxMouseEvent& event);
    void onMouseUp(wxMouseEvent& event);
    void onMouseLeave(wxMouseEvent& event);
    void onMouseDClick(wxMouseEvent& event);
    void onChildFocus(wxChildFocusEvent& event);

    mdiWorkspacePanel* workspace_;
    wxWindow* content_;
    wxString title_;
    bool active_;
    bool maximized_;
    wxRect normalRect_;

    hoverButton hoveredBtn_;
    dragMode dragMode_;
    wxPoint dragStartScreen_;
    wxRect dragStartRect_;
};

class mdiWorkspacePanel : public wxPanel, public wxEventFilter
{
public:
    explicit mdiWorkspacePanel(wxWindow* parent);
    ~mdiWorkspacePanel() override;

    int FilterEvent(wxEvent& event) override;

    mdiChildWindow* addChildWindow(wxWindow* content,
                                   const wxString& title,
                                   const wxSize& initialSize = wxSize(720, 460));

    mdiChildWindow* activeChild() const { return activeChild_; }
    mdiChildWindow* findChildByContent(wxWindow* content) const;
    const std::vector<mdiChildWindow*>& children() const { return children_; }

    void activateChild(mdiChildWindow* child);
    void closeChild(mdiChildWindow* child);
    void removeChildWindow(mdiChildWindow* child);

    void cascadeChildren();
    void tileChildrenVertical();
    void tileChildrenHorizontal();

    void setOnChildClosing(std::function<void(wxWindow* content)> cb);
    void setOnDetachRequested(std::function<void(mdiChildWindow* child)> cb);

    void requestDetach(mdiChildWindow* child);

private:
    void onPaint(wxPaintEvent& event);
    void onSize(wxSizeEvent& event);

    std::vector<mdiChildWindow*> children_;
    mdiChildWindow* activeChild_;
    int cascadeIndex_;

    std::function<void(wxWindow* content)> onChildClosing_;
    std::function<void(mdiChildWindow* child)> onDetachRequested_;
};

#endif // MDI_WORKSPACE_PANEL_H__
