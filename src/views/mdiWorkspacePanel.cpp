#include "mdiWorkspacePanel.h"

#include <algorithm>
#include <cmath>

#include <wx/dcbuffer.h>
#include <wx/evtloop.h>
#include <wx/settings.h>

#ifdef __WXMSW__
#include <windows.h>
#endif

namespace
{

void applySiblingClipping(wxWindow* win)
{
#ifdef __WXMSW__
    if (!win) return;
    HWND hwnd = reinterpret_cast<HWND>(win->GetHandle());
    if (!hwnd) return;
    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    LONG_PTR desired = style | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
    if (desired != style)
    {
        SetWindowLongPtr(hwnd, GWL_STYLE, desired);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
#else
    (void)win;
#endif
}

void forceWindowRedraw(wxWindow* win)
{
    if (!win) return;
#ifdef __WXMSW__
    HWND hwnd = reinterpret_cast<HWND>(win->GetHandle());
    if (hwnd)
    {
        // Omit RDW_ERASE to prevent white/background flash on double-buffered child windows
        RedrawWindow(hwnd, nullptr, nullptr,
                     RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        return;
    }
#endif
    win->Refresh(false);
    win->Update();
}

wxColour resolveMdiWorkspaceBgColour()
{
    wxColour col = wxSystemSettings::GetColour(wxSYS_COLOUR_APPWORKSPACE);
    if (!col.IsOk())
    {
        col = wxColour(171, 171, 171);
    }
#ifndef __WXMSW__
    // On Linux GTK light themes, APPWORKSPACE is often nearly white; tone it down into a clean medium gray.
    int luma = (col.Red() * 299 + col.Green() * 587 + col.Blue() * 114) / 1000;
    if (luma > 175)
    {
        col = col.ChangeLightness(78);
    }
#endif
    return col;
}

} // namespace

mdiChildWindow::mdiChildWindow(mdiWorkspacePanel* workspace,
                               wxWindow* content,
                               const wxString& title,
                               const wxPoint& pos,
                               const wxSize& size)
    : wxPanel(workspace, wxID_ANY, pos, size, wxCLIP_CHILDREN),
      workspace_(workspace),
      content_(content),
      title_(title),
      active_(true),
      maximized_(false),
      normalRect_(pos, size),
      hoveredBtn_(hoverButton::none),
      dragMode_(dragMode::none)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetDoubleBuffered(true);
    applySiblingClipping(this);

    if (content_)
    {
        content_->Reparent(this);
        content_->SetDoubleBuffered(true);
        applySiblingClipping(content_);
        content_->Show(true);
    }
    layoutContent();

    Bind(wxEVT_PAINT, &mdiChildWindow::onPaint, this);
    Bind(wxEVT_SIZE, &mdiChildWindow::onSize, this);
    Bind(wxEVT_LEFT_DOWN, &mdiChildWindow::onMouseDown, this);
    Bind(wxEVT_MOTION, &mdiChildWindow::onMouseMove, this);
    Bind(wxEVT_LEFT_UP, &mdiChildWindow::onMouseUp, this);
    Bind(wxEVT_LEAVE_WINDOW, &mdiChildWindow::onMouseLeave, this);
    Bind(wxEVT_LEFT_DCLICK, &mdiChildWindow::onMouseDClick, this);
    Bind(wxEVT_CHILD_FOCUS, &mdiChildWindow::onChildFocus, this);
}

void mdiChildWindow::setTitle(const wxString& title)
{
    title_ = title;
    Refresh(false);
}

void mdiChildWindow::setActive(bool active)
{
    if (active_ != active)
    {
        active_ = active;
        Refresh(false);
    }
}

void mdiChildWindow::layoutContent()
{
    if (!content_) return;
    wxSize sz = GetClientSize();
    int w = std::max(1, sz.GetWidth() - 2 * kBorderWidth);
    int h = std::max(1, sz.GetHeight() - kTitleHeight - kBorderWidth);
    content_->SetSize(kBorderWidth, kTitleHeight, w, h);
}

wxRect mdiChildWindow::closeBtnRect() const
{
    int w = GetClientSize().GetWidth();
    return wxRect(w - kBorderWidth - kBtnWidth, 3, kBtnWidth, kBtnHeight);
}

wxRect mdiChildWindow::maxBtnRect() const
{
    int w = GetClientSize().GetWidth();
    return wxRect(w - kBorderWidth - 2 * kBtnWidth - 2, 3, kBtnWidth, kBtnHeight);
}

wxRect mdiChildWindow::detachBtnRect() const
{
    int w = GetClientSize().GetWidth();
    return wxRect(w - kBorderWidth - 3 * kBtnWidth - 4, 3, kBtnWidth, kBtnHeight);
}

mdiChildWindow::dragMode mdiChildWindow::hitTest(const wxPoint& pt) const
{
    wxSize sz = GetClientSize();
    bool onLeft = (pt.x < kBorderWidth + 2);
    bool onRight = (pt.x >= sz.GetWidth() - kBorderWidth - 2);
    bool onTop = (pt.y < kBorderWidth);
    bool onBottom = (pt.y >= sz.GetHeight() - kBorderWidth - 2);

    if (!maximized_)
    {
        if (onTop && onLeft) return dragMode::resizeTopLeft;
        if (onTop && onRight) return dragMode::resizeTopRight;
        if (onBottom && onLeft) return dragMode::resizeBottomLeft;
        if (onBottom && onRight) return dragMode::resizeBottomRight;
        if (onLeft) return dragMode::resizeLeft;
        if (onRight) return dragMode::resizeRight;
        if (onTop) return dragMode::resizeTop;
        if (onBottom) return dragMode::resizeBottom;
    }

    if (pt.y < kTitleHeight)
    {
        return dragMode::move;
    }
    return dragMode::none;
}

void mdiChildWindow::updateCursorForHit(dragMode mode)
{
    switch (mode)
    {
    case dragMode::resizeLeft:
    case dragMode::resizeRight:
        SetCursor(wxCursor(wxCURSOR_SIZEWE));
        break;
    case dragMode::resizeTop:
    case dragMode::resizeBottom:
        SetCursor(wxCursor(wxCURSOR_SIZENS));
        break;
    case dragMode::resizeTopLeft:
    case dragMode::resizeBottomRight:
        SetCursor(wxCursor(wxCURSOR_SIZENWSE));
        break;
    case dragMode::resizeTopRight:
    case dragMode::resizeBottomLeft:
        SetCursor(wxCursor(wxCURSOR_SIZENESW));
        break;
    default:
        SetCursor(wxNullCursor);
        break;
    }
}

void mdiChildWindow::toggleMaximize()
{
    if (maximized_)
    {
        restoreFromMaximize();
    }
    else
    {
        normalRect_ = GetRect();
        maximized_ = true;
        fitToWorkspace();
        Refresh(false);
    }
}

void mdiChildWindow::restoreFromMaximize()
{
    if (!maximized_) return;
    maximized_ = false;
    SetSize(normalRect_);
    Refresh(false);
}

void mdiChildWindow::fitToWorkspace()
{
    if (!maximized_ || !workspace_) return;
    wxSize ws = workspace_->GetClientSize();
    SetSize(0, 0, std::max(120, ws.GetWidth()), std::max(80, ws.GetHeight()));
}

wxWindow* mdiChildWindow::releaseContent(wxWindow* newParent)
{
    wxWindow* c = content_;
    content_ = nullptr;
    if (c)
    {
        c->Reparent(newParent);
    }
    return c;
}

void mdiChildWindow::onPaint(wxPaintEvent& event)
{
    (void)event;
    wxAutoBufferedPaintDC dc(this);
    wxSize sz = GetClientSize();

    wxColour frameCol = active_ ? wxColour(42, 92, 160) : wxColour(112, 120, 130);
    wxColour borderCol = active_ ? wxColour(30, 70, 125) : wxColour(90, 96, 104);

    // Outer background (border + title bar)
    dc.SetBrush(wxBrush(frameCol));
    dc.SetPen(wxPen(borderCol, 1));
    dc.DrawRectangle(0, 0, sz.GetWidth(), sz.GetHeight());

    // Title text
    dc.SetFont(wxFont(9, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD));
    dc.SetTextForeground(*wxWHITE);
    int maxTitleW = std::max(10, detachBtnRect().GetLeft() - 12);
    dc.SetClippingRegion(8, 0, maxTitleW, kTitleHeight);
    dc.DrawText(title_, 8, 5);
    dc.DestroyClippingRegion();

    // Native-style flat title bar caption buttons with crisp vector icons
    wxColour hoverNeutral = active_ ? wxColour(66, 118, 188) : wxColour(134, 142, 152);
    wxColour hoverClose(196, 43, 28);
    wxColour iconCol = active_ ? wxColour(245, 248, 252) : wxColour(225, 230, 236);

    auto drawBtnBg = [&](const wxRect& rc, bool hovered, const wxColour& hoverCol)
    {
        if (hovered)
        {
            dc.SetBrush(wxBrush(hoverCol));
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.DrawRoundedRectangle(rc, 2);
        }
    };

    // 1. Detach (pop-out external window) icon
    {
        wxRect rc = detachBtnRect();
        drawBtnBg(rc, hoveredBtn_ == hoverButton::detach, hoverNeutral);
        int cx = rc.GetLeft() + rc.GetWidth() / 2;
        int cy = rc.GetTop() + rc.GetHeight() / 2;
        dc.SetPen(wxPen(iconCol, 1));
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.DrawLine(cx - 4, cy - 2, cx - 1, cy - 2);
        dc.DrawLine(cx - 4, cy - 2, cx - 4, cy + 4);
        dc.DrawLine(cx - 4, cy + 4, cx + 2, cy + 4);
        dc.DrawLine(cx + 2, cy + 4, cx + 2, cy + 1);
        dc.DrawLine(cx - 1, cy + 1, cx + 4, cy - 4);
        dc.DrawLine(cx + 1, cy - 4, cx + 4, cy - 4);
        dc.DrawLine(cx + 4, cy - 4, cx + 4, cy - 1);
    }

    // 2. Maximize / Restore icon
    {
        wxRect rc = maxBtnRect();
        drawBtnBg(rc, hoveredBtn_ == hoverButton::maximize, hoverNeutral);
        int cx = rc.GetLeft() + rc.GetWidth() / 2;
        int cy = rc.GetTop() + rc.GetHeight() / 2;
        dc.SetPen(wxPen(iconCol, 1));
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        if (maximized_)
        {
            dc.DrawLine(cx - 2, cy - 4, cx + 4, cy - 4);
            dc.DrawLine(cx + 4, cy - 4, cx + 4, cy + 2);
            dc.DrawLine(cx + 2, cy + 2, cx + 4, cy + 2);
            dc.DrawLine(cx - 2, cy - 4, cx - 2, cy - 2);
            dc.DrawRectangle(cx - 4, cy - 2, 7, 7);
        }
        else
        {
            dc.DrawRectangle(cx - 4, cy - 4, 9, 9);
            dc.DrawLine(cx - 4, cy - 3, cx + 4, cy - 3);
        }
    }

    // 3. Close (X) icon
    {
        wxRect rc = closeBtnRect();
        drawBtnBg(rc, hoveredBtn_ == hoverButton::close, hoverClose);
        int cx = rc.GetLeft() + rc.GetWidth() / 2;
        int cy = rc.GetTop() + rc.GetHeight() / 2;
        dc.SetPen(wxPen(iconCol, 1));
        dc.DrawLine(cx - 4, cy - 4, cx + 5, cy + 5);
        dc.DrawLine(cx + 4, cy - 4, cx - 5, cy + 5);
    }
}

void mdiChildWindow::onSize(wxSizeEvent& event)
{
    layoutContent();
    Refresh(false);
    event.Skip();
}

void mdiChildWindow::onMouseDown(wxMouseEvent& event)
{
    if (workspace_)
    {
        workspace_->activateChild(this);
    }

    wxPoint pt = event.GetPosition();
    if (closeBtnRect().Contains(pt))
    {
        if (workspace_)
        {
            workspace_->closeChild(this);
        }
        return;
    }
    if (maxBtnRect().Contains(pt))
    {
        toggleMaximize();
        return;
    }
    if (detachBtnRect().Contains(pt))
    {
        if (workspace_)
        {
            workspace_->requestDetach(this);
        }
        return;
    }

    dragMode_ = hitTest(pt);
    if (dragMode_ != dragMode::none)
    {
        if (dragMode_ == dragMode::move && maximized_)
        {
            restoreFromMaximize();
        }
        dragStartScreen_ = ClientToScreen(pt);
        dragStartRect_ = GetRect();
        CaptureMouse();
    }
}

void mdiChildWindow::onMouseMove(wxMouseEvent& event)
{
    wxPoint pt = event.GetPosition();
    if (dragMode_ == dragMode::none)
    {
        hoverButton nextHover = hoverButton::none;
        if (closeBtnRect().Contains(pt)) nextHover = hoverButton::close;
        else if (maxBtnRect().Contains(pt)) nextHover = hoverButton::maximize;
        else if (detachBtnRect().Contains(pt)) nextHover = hoverButton::detach;
        if (nextHover != hoveredBtn_)
        {
            hoveredBtn_ = nextHover;
            RefreshRect(wxRect(detachBtnRect().GetLeft() - 2, 0,
                               GetClientSize().GetWidth() - detachBtnRect().GetLeft() + 2, kTitleHeight),
                        false);
        }
        updateCursorForHit(nextHover == hoverButton::none ? hitTest(pt) : dragMode::none);
        return;
    }
    if (!event.Dragging())
    {
        return;
    }

    wxPoint curScreen = ClientToScreen(pt);
    int dx = curScreen.x - dragStartScreen_.x;
    int dy = curScreen.y - dragStartScreen_.y;

    wxRect r = dragStartRect_;
    constexpr int kMinW = 220;
    constexpr int kMinH = 140;

    if (dragMode_ == dragMode::move)
    {
        r.Offset(dx, dy);
        if (r.y < 0) r.y = 0;
        if (r.x < -r.width + 60) r.x = -r.width + 60;
    }
    else
    {
        if (dragMode_ == dragMode::resizeLeft || dragMode_ == dragMode::resizeTopLeft || dragMode_ == dragMode::resizeBottomLeft)
        {
            int newW = std::max(kMinW, r.width - dx);
            r.x += (r.width - newW);
            r.width = newW;
        }
        if (dragMode_ == dragMode::resizeRight || dragMode_ == dragMode::resizeTopRight || dragMode_ == dragMode::resizeBottomRight)
        {
            r.width = std::max(kMinW, r.width + dx);
        }
        if (dragMode_ == dragMode::resizeTop || dragMode_ == dragMode::resizeTopLeft || dragMode_ == dragMode::resizeTopRight)
        {
            int newH = std::max(kMinH, r.height - dy);
            r.y += (r.height - newH);
            r.height = newH;
        }
        if (dragMode_ == dragMode::resizeBottom || dragMode_ == dragMode::resizeBottomLeft || dragMode_ == dragMode::resizeBottomRight)
        {
            r.height = std::max(kMinH, r.height + dy);
        }
    }

    wxRect oldRect = GetRect();
    if (r == oldRect)
    {
        return;
    }

    if (dragMode_ == dragMode::move)
    {
        // Move only: avoid erasing/redrawing interior content; only flush newly exposed regions
        Move(r.GetPosition());
        if (workspace_)
        {
            workspace_->Update();
        }
    }
    else
    {
        // Resize: let double-buffered painting redraw only dirty regions without RDW_ERASE nuke
        SetSize(r);
        Update();
        if (workspace_)
        {
            workspace_->Update();
        }
    }
}

void mdiChildWindow::onMouseUp(wxMouseEvent& event)
{
    (void)event;
    if (dragMode_ != dragMode::none)
    {
        dragMode_ = dragMode::none;
        if (HasCapture())
        {
            ReleaseMouse();
        }
        if (workspace_)
        {
            workspace_->Refresh(false);
        }
    }
}

void mdiChildWindow::onMouseLeave(wxMouseEvent& event)
{
    (void)event;
    if (hoveredBtn_ != hoverButton::none)
    {
        hoveredBtn_ = hoverButton::none;
        RefreshRect(wxRect(0, 0, GetClientSize().GetWidth(), kTitleHeight), false);
    }
}

void mdiChildWindow::onMouseDClick(wxMouseEvent& event)
{
    wxPoint pt = event.GetPosition();
    if (pt.y < kTitleHeight &&
        !closeBtnRect().Contains(pt) &&
        !maxBtnRect().Contains(pt) &&
        !detachBtnRect().Contains(pt))
    {
        toggleMaximize();
    }
}

void mdiChildWindow::onChildFocus(wxChildFocusEvent& event)
{
    if (workspace_ && !active_)
    {
        workspace_->activateChild(this);
    }
    event.Skip();
}

// =========================================================================

mdiWorkspacePanel::mdiWorkspacePanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxCLIP_CHILDREN),
      activeChild_(nullptr),
      cascadeIndex_(0)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetDoubleBuffered(true);
    SetBackgroundColour(resolveMdiWorkspaceBgColour());
    applySiblingClipping(this);
    Bind(wxEVT_PAINT, &mdiWorkspacePanel::onPaint, this);
    Bind(wxEVT_SIZE, &mdiWorkspacePanel::onSize, this);
    wxEvtHandler::AddFilter(this);
}

mdiWorkspacePanel::~mdiWorkspacePanel()
{
    wxEvtHandler::RemoveFilter(this);
}

int mdiWorkspacePanel::FilterEvent(wxEvent& event)
{
    wxEventType type = event.GetEventType();
    if (type == wxEVT_LEFT_DOWN || type == wxEVT_RIGHT_DOWN || type == wxEVT_MIDDLE_DOWN)
    {
        auto* win = dynamic_cast<wxWindow*>(event.GetEventObject());
        while (win && win != this)
        {
            if (win->GetParent() == this)
            {
                auto* child = dynamic_cast<mdiChildWindow*>(win);
                if (child && child != activeChild_)
                {
                    activateChild(child);
                }
                break;
            }
            win = win->GetParent();
        }
    }
    return Event_Skip;
}

mdiChildWindow* mdiWorkspacePanel::addChildWindow(wxWindow* content,
                                                  const wxString& title,
                                                  const wxSize& initialSize)
{
    wxSize ws = GetClientSize();
    int w = std::min(initialSize.GetWidth(), std::max(320, ws.GetWidth() - 40));
    int h = std::min(initialSize.GetHeight(), std::max(220, ws.GetHeight() - 40));

    int step = 28;
    int offset = (cascadeIndex_ % 10) * step;
    ++cascadeIndex_;
    int x = 16 + offset;
    int y = 16 + offset;
    if (x + w > ws.GetWidth() && ws.GetWidth() > w) x = 16;
    if (y + h > ws.GetHeight() && ws.GetHeight() > h) y = 16;

    auto* child = new mdiChildWindow(this, content, title, wxPoint(x, y), wxSize(w, h));
    children_.push_back(child);
    activateChild(child);
    return child;
}

mdiChildWindow* mdiWorkspacePanel::findChildByContent(wxWindow* content) const
{
    for (auto* c : children_)
    {
        if (c && c->content() == content)
        {
            return c;
        }
    }
    return nullptr;
}

void mdiWorkspacePanel::activateChild(mdiChildWindow* child)
{
    if (!child) return;

    mdiChildWindow* prevActive = activeChild_;
    activeChild_ = child;

    // Keep children_ ordered back-to-front to match Z-order
    auto it = std::find(children_.begin(), children_.end(), child);
    if (it != children_.end())
    {
        children_.erase(it);
        children_.push_back(child);
    }

    for (auto* c : children_)
    {
        if (c)
        {
            c->setActive(c == child);
        }
    }

#ifdef __WXMSW__
    HWND hwnd = reinterpret_cast<HWND>(child->GetHandle());
    if (hwnd)
    {
        SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
#else
    child->Raise();
#endif

    if (prevActive && prevActive != child)
    {
        forceWindowRedraw(prevActive);
    }
    forceWindowRedraw(child);
}

void mdiWorkspacePanel::closeChild(mdiChildWindow* child)
{
    if (!child) return;
    auto it = std::find(children_.begin(), children_.end(), child);
    if (it == children_.end())
    {
        // Already closing
        return;
    }

    wxWindow* content = child->content();
    if (onChildClosing_)
    {
        onChildClosing_(content);
    }
    removeChildWindow(child);
    child->Hide();
    Refresh(false);
    Update();

    // Defer destruction until after the current mouse event handler unwinds
    CallAfter([child]()
    {
        if (child)
        {
            child->Destroy();
        }
    });
}

void mdiWorkspacePanel::removeChildWindow(mdiChildWindow* child)
{
    children_.erase(std::remove(children_.begin(), children_.end(), child), children_.end());
    if (activeChild_ == child)
    {
        activeChild_ = children_.empty() ? nullptr : children_.back();
        if (activeChild_)
        {
            activateChild(activeChild_);
        }
    }
}

void mdiWorkspacePanel::cascadeChildren()
{
    wxSize ws = GetClientSize();
    int w = std::max(320, static_cast<int>(ws.GetWidth() * 0.72));
    int h = std::max(220, static_cast<int>(ws.GetHeight() * 0.72));
    int idx = 0;
    for (auto* c : children_)
    {
        if (!c) continue;
        c->restoreFromMaximize();
        int off = (idx % 10) * 28;
        c->SetSize(16 + off, 16 + off, w, h);
        c->Raise();
        ++idx;
    }
    if (!children_.empty())
    {
        activateChild(children_.back());
    }
}

void mdiWorkspacePanel::tileChildrenVertical()
{
    if (children_.empty()) return;
    wxSize ws = GetClientSize();
    int n = static_cast<int>(children_.size());
    int colW = std::max(120, ws.GetWidth() / n);
    for (int i = 0; i < n; ++i)
    {
        auto* c = children_[static_cast<size_t>(i)];
        c->restoreFromMaximize();
        int w = (i == n - 1) ? (ws.GetWidth() - i * colW) : colW;
        c->SetSize(i * colW, 0, w, ws.GetHeight());
    }
}

void mdiWorkspacePanel::tileChildrenHorizontal()
{
    if (children_.empty()) return;
    wxSize ws = GetClientSize();
    int n = static_cast<int>(children_.size());
    int rowH = std::max(100, ws.GetHeight() / n);
    for (int i = 0; i < n; ++i)
    {
        auto* c = children_[static_cast<size_t>(i)];
        c->restoreFromMaximize();
        int h = (i == n - 1) ? (ws.GetHeight() - i * rowH) : rowH;
        c->SetSize(0, i * rowH, ws.GetWidth(), h);
    }
}

void mdiWorkspacePanel::setOnChildClosing(std::function<void(wxWindow* content)> cb)
{
    onChildClosing_ = std::move(cb);
}

void mdiWorkspacePanel::setOnDetachRequested(std::function<void(mdiChildWindow* child)> cb)
{
    onDetachRequested_ = std::move(cb);
}

void mdiWorkspacePanel::requestDetach(mdiChildWindow* child)
{
    if (onDetachRequested_ && child)
    {
        onDetachRequested_(child);
    }
}

void mdiWorkspacePanel::onPaint(wxPaintEvent& event)
{
    (void)event;
    wxAutoBufferedPaintDC dc(this);
    wxSize sz = GetClientSize();
    dc.SetBrush(wxBrush(resolveMdiWorkspaceBgColour()));
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.DrawRectangle(0, 0, sz.GetWidth(), sz.GetHeight());
}

void mdiWorkspacePanel::onSize(wxSizeEvent& event)
{
    for (auto* c : children_)
    {
        if (c && c->isMaximized())
        {
            c->fitToWorkspace();
        }
    }
    event.Skip();
}
