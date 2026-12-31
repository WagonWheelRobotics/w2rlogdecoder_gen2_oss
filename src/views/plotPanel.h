#ifndef PLOT_PANEL_H__
#define PLOT_PANEL_H__

#include <string>
#include <vector>

#include <wx/colour.h>
#include <wx/panel.h>

#include "time/timeMask.h"

class plotPanel;

class timeSyncBroker
{
public:
    timeSyncBroker();

    void registerPlot(plotPanel* p);
    void unregisterPlot(plotPanel* p);

    bool globalAutoSync() const { return globalAutoSync_; }
    void setGlobalAutoSync(bool enabled) { globalAutoSync_ = enabled; }

    void broadcastXRange(plotPanel* source, const std::string& domain, double xMin, double xMax, bool forceOneShot = false);

private:
    std::vector<plotPanel*> plots_;
    bool globalAutoSync_;
    bool isSyncing_;
};

struct plotSeries
{
    std::string label;
    std::string filePath;
    std::string packetKey;
    std::string columnName;
    std::vector<double> x;
    std::vector<double> y;
    wxColour color;
    bool rightAxis = false;
    bool visible = true;
    bool showMarkers = false;
};

class plotPanel : public wxPanel
{
public:
    plotPanel(wxWindow* parent,
              const std::string& title,
              const std::string& timeDomain,
              timeSyncBroker* broker,
              const timeMask* mask);
    ~plotPanel() override;

    void addSeries(const plotSeries& series);
    void fitAll();
    void setXRange(double xMin, double xMax, bool notifyBroker = false);
    void setYLeftRange(double yMin, double yMax);

    const std::string& title() const { return title_; }
    const std::string& timeDomain() const { return timeDomain_; }
    bool autoSync() const { return autoSync_; }
    void setAutoSync(bool enabled) { autoSync_ = enabled; }

    double xMin() const { return xMin_; }
    double xMax() const { return xMax_; }
    double yLeftMin() const { return yLeftMin_; }
    double yLeftMax() const { return yLeftMax_; }
    const std::vector<plotSeries>& series() const { return series_; }

    void copyImageToClipboard();

private:
    void onPaint(wxPaintEvent& event);
    void onMouseDown(wxMouseEvent& event);
    void onMouseMove(wxMouseEvent& event);
    void onMouseUp(wxMouseEvent& event);
    void onMouseWheel(wxMouseEvent& event);
    void onMouseDClick(wxMouseEvent& event);
    void onRightUp(wxMouseEvent& event);

    void renderToDC(wxDC& dc, const wxSize& sz);
    wxRect plotRect(const wxSize& sz) const;
    double screenToX(double sx, const wxRect& rc) const;
    double screenToY(double sy, const wxRect& rc, bool rightAxis) const;
    double xToScreen(double x, const wxRect& rc) const;
    double yToScreen(double y, const wxRect& rc, bool rightAxis) const;
    wxColour nextSeriesColor() const;

    std::string title_;
    std::string timeDomain_;
    timeSyncBroker* broker_;
    const timeMask* mask_;
    bool autoSync_;

    std::vector<plotSeries> series_;
    std::vector<wxRect> legendHitRects_;

    double xMin_;
    double xMax_;
    double yLeftMin_;
    double yLeftMax_;
    double yRightMin_;
    double yRightMax_;

    bool dragging_;
    int dragMode_; // 0 = XY, 1 = X only, 2 = Y only
    wxPoint dragStart_;
    double dragXMin_;
    double dragXMax_;
    double dragYLeftMin_;
    double dragYLeftMax_;
    double dragYRightMin_;
    double dragYRightMax_;
};

#endif // PLOT_PANEL_H__
