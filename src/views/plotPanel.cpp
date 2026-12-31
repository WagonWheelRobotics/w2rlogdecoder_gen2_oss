#include "plotPanel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>

#include <wx/clipbrd.h>
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/menu.h>

timeSyncBroker::timeSyncBroker()
    : globalAutoSync_(false),
      isSyncing_(false)
{
}

void timeSyncBroker::registerPlot(plotPanel* p)
{
    if (p && std::find(plots_.begin(), plots_.end(), p) == plots_.end())
    {
        plots_.push_back(p);
    }
}

void timeSyncBroker::unregisterPlot(plotPanel* p)
{
    plots_.erase(std::remove(plots_.begin(), plots_.end(), p), plots_.end());
}

void timeSyncBroker::broadcastXRange(plotPanel* source,
                                     const std::string& domain,
                                     double xMin,
                                     double xMax,
                                     bool forceOneShot)
{
    if (isSyncing_ || domain.empty())
    {
        return;
    }
    if (!forceOneShot && !(globalAutoSync_ || (source && source->autoSync())))
    {
        return;
    }

    isSyncing_ = true;
    for (plotPanel* p : plots_)
    {
        if (!p || p == source)
        {
            continue;
        }
        if (p->timeDomain() != domain)
        {
            continue;
        }
        if (forceOneShot || globalAutoSync_ || p->autoSync())
        {
            p->setXRange(xMin, xMax, false);
        }
    }
    isSyncing_ = false;
}

// =========================================================================

plotPanel::plotPanel(wxWindow* parent,
                     const std::string& title,
                     const std::string& timeDomain,
                     timeSyncBroker* broker,
                     const timeMask* mask)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE),
      title_(title),
      timeDomain_(timeDomain),
      broker_(broker),
      mask_(mask),
      autoSync_(true),
      xMin_(0.0),
      xMax_(1.0),
      yLeftMin_(-1.0),
      yLeftMax_(1.0),
      yRightMin_(-1.0),
      yRightMax_(1.0),
      dragging_(false),
      dragMode_(0)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    if (broker_)
    {
        broker_->registerPlot(this);
    }

    Bind(wxEVT_PAINT, &plotPanel::onPaint, this);
    Bind(wxEVT_LEFT_DOWN, &plotPanel::onMouseDown, this);
    Bind(wxEVT_MOTION, &plotPanel::onMouseMove, this);
    Bind(wxEVT_LEFT_UP, &plotPanel::onMouseUp, this);
    Bind(wxEVT_MOUSEWHEEL, &plotPanel::onMouseWheel, this);
    Bind(wxEVT_LEFT_DCLICK, &plotPanel::onMouseDClick, this);
    Bind(wxEVT_RIGHT_UP, &plotPanel::onRightUp, this);
}

plotPanel::~plotPanel()
{
    if (broker_)
    {
        broker_->unregisterPlot(this);
    }
}

wxColour plotPanel::nextSeriesColor() const
{
    static const wxColour palette[] = {
        wxColour(31, 119, 180),
        wxColour(255, 127, 14),
        wxColour(44, 160, 44),
        wxColour(214, 39, 40),
        wxColour(148, 103, 189),
        wxColour(140, 86, 75),
        wxColour(227, 119, 194),
        wxColour(23, 190, 207)
    };
    return palette[series_.size() % (sizeof(palette) / sizeof(palette[0]))];
}

void plotPanel::addSeries(const plotSeries& s)
{
    plotSeries copy = s;
    if (!copy.color.IsOk())
    {
        copy.color = nextSeriesColor();
    }
    bool first = series_.empty();
    series_.push_back(std::move(copy));
    if (first)
    {
        fitAll();
    }
    else
    {
        Refresh();
    }
}

void plotPanel::fitAll()
{
    double xmin = std::numeric_limits<double>::max();
    double xmax = std::numeric_limits<double>::lowest();
    double ylmin = std::numeric_limits<double>::max();
    double ylmax = std::numeric_limits<double>::lowest();
    double yrmin = std::numeric_limits<double>::max();
    double yrmax = std::numeric_limits<double>::lowest();

    bool anyX = false;
    bool anyYL = false;
    bool anyYR = false;

    for (const auto& s : series_)
    {
        if (!s.visible) continue;
        size_t n = std::min(s.x.size(), s.y.size());
        for (size_t i = 0; i < n; ++i)
        {
            if (!std::isfinite(s.x[i]) || !std::isfinite(s.y[i])) continue;
            xmin = std::min(xmin, s.x[i]);
            xmax = std::max(xmax, s.x[i]);
            anyX = true;
            if (s.rightAxis)
            {
                yrmin = std::min(yrmin, s.y[i]);
                yrmax = std::max(yrmax, s.y[i]);
                anyYR = true;
            }
            else
            {
                ylmin = std::min(ylmin, s.y[i]);
                ylmax = std::max(ylmax, s.y[i]);
                anyYL = true;
            }
        }
    }

    if (anyX)
    {
        if (xmax <= xmin) { xmin -= 0.5; xmax += 0.5; }
        xMin_ = xmin;
        xMax_ = xmax;
    }
    if (anyYL)
    {
        double pad = (ylmax > ylmin) ? (ylmax - ylmin) * 0.05 : 1.0;
        yLeftMin_ = ylmin - pad;
        yLeftMax_ = ylmax + pad;
    }
    if (anyYR)
    {
        double pad = (yrmax > yrmin) ? (yrmax - yrmin) * 0.05 : 1.0;
        yRightMin_ = yrmin - pad;
        yRightMax_ = yrmax + pad;
    }

    Refresh();
    if (broker_)
    {
        broker_->broadcastXRange(this, timeDomain_, xMin_, xMax_, false);
    }
}

void plotPanel::setXRange(double xMin, double xMax, bool notifyBroker)
{
    if (xMax <= xMin) return;
    xMin_ = xMin;
    xMax_ = xMax;
    Refresh();
    if (notifyBroker && broker_)
    {
        broker_->broadcastXRange(this, timeDomain_, xMin_, xMax_, false);
    }
}

void plotPanel::setYLeftRange(double yMin, double yMax)
{
    if (yMax <= yMin) return;
    yLeftMin_ = yMin;
    yLeftMax_ = yMax;
    Refresh();
}

wxRect plotPanel::plotRect(const wxSize& sz) const
{
    int left = 80;
    int right = 56;
    int top = 28;
    int bottom = 40;
    int w = std::max(10, sz.GetWidth() - left - right);
    int h = std::max(10, sz.GetHeight() - top - bottom);
    return wxRect(left, top, w, h);
}

double plotPanel::screenToX(double sx, const wxRect& rc) const
{
    return xMin_ + ((sx - rc.GetLeft()) / static_cast<double>(rc.GetWidth())) * (xMax_ - xMin_);
}

double plotPanel::screenToY(double sy, const wxRect& rc, bool rightAxis) const
{
    double y0 = rightAxis ? yRightMin_ : yLeftMin_;
    double y1 = rightAxis ? yRightMax_ : yLeftMax_;
    return y1 - ((sy - rc.GetTop()) / static_cast<double>(rc.GetHeight())) * (y1 - y0);
}

double plotPanel::xToScreen(double x, const wxRect& rc) const
{
    return rc.GetLeft() + ((x - xMin_) / (xMax_ - xMin_)) * rc.GetWidth();
}

double plotPanel::yToScreen(double y, const wxRect& rc, bool rightAxis) const
{
    double y0 = rightAxis ? yRightMin_ : yLeftMin_;
    double y1 = rightAxis ? yRightMax_ : yLeftMax_;
    return rc.GetBottom() - ((y - y0) / (y1 - y0)) * rc.GetHeight();
}

void plotPanel::onPaint(wxPaintEvent& event)
{
    (void)event;
    wxAutoBufferedPaintDC dc(this);
    renderToDC(dc, GetClientSize());
}

void plotPanel::renderToDC(wxDC& dc, const wxSize& sz)
{
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();

    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::CreateFromUnknownDC(dc));
    if (!gc)
    {
        return;
    }

    wxRect rc = plotRect(sz);

    // Draw background and border
    gc->SetBrush(wxBrush(wxColour(250, 250, 252)));
    gc->SetPen(wxPen(wxColour(180, 180, 180), 1));
    gc->DrawRectangle(rc.GetLeft(), rc.GetTop(), rc.GetWidth(), rc.GetHeight());

    // QCustomPlot-style nice tick step & world-anchored tick generation
    auto computeNiceStep = [](double span, int targetCount) -> double
    {
        if (!std::isfinite(span) || span <= 0.0) return 1.0;
        double exactStep = span / std::max(1, targetCount);
        double magnitude = std::pow(10.0, std::floor(std::log10(exactStep)));
        if (!std::isfinite(magnitude) || magnitude <= 0.0) return 1.0;
        double mantissa = exactStep / magnitude;
        double cleanMantissa = 1.0;
        if (mantissa < 1.4)
        {
            cleanMantissa = 1.0;
        }
        else if (mantissa < 2.25)
        {
            cleanMantissa = 2.0;
        }
        else if (mantissa < 3.5)
        {
            cleanMantissa = 2.5;
        }
        else if (mantissa < 7.0)
        {
            cleanMantissa = 5.0;
        }
        else
        {
            cleanMantissa = 10.0;
        }
        return cleanMantissa * magnitude;
    };

    auto generateNiceTicks = [&](double vMin, double vMax, int targetCount, double& outStep) -> std::vector<double>
    {
        std::vector<double> ticks;
        double span = vMax - vMin;
        if (!std::isfinite(span) || span <= 0.0)
        {
            outStep = 1.0;
            return ticks;
        }
        double step = computeNiceStep(span, targetCount);
        outStep = step;
        double firstIdx = std::ceil(vMin / step - 1e-9);
        double lastIdx = std::floor(vMax / step + 1e-9);
        if (lastIdx - firstIdx > 200.0)
        {
            return ticks;
        }
        for (double idx = firstIdx; idx <= lastIdx + 0.5; idx += 1.0)
        {
            double val = idx * step;
            if (std::fabs(val) < step * 1e-9)
            {
                val = 0.0;
            }
            if (val >= vMin - step * 1e-9 && val <= vMax + step * 1e-9)
            {
                ticks.push_back(val);
            }
        }
        return ticks;
    };

    auto formatTickLabel = [](double val, double step) -> std::string
    {
        if (std::fabs(val) < step * 1e-9)
        {
            val = 0.0;
        }
        char buf[64];
        if ((std::fabs(val) >= 1e9) || (step < 1e-6 && val != 0.0))
        {
            std::snprintf(buf, sizeof(buf), "%.6g", val);
            return std::string(buf);
        }
        int decimals = 0;
        if (step < 1.0)
        {
            decimals = static_cast<int>(std::ceil(-std::log10(step) - 1e-9));
            // Preserve trailing .5 for 2.5 * 10^k steps
            double scaled = step * std::pow(10.0, decimals);
            if (std::fabs(scaled - std::round(scaled)) > 1e-6)
            {
                decimals += 1;
            }
            decimals = std::max(0, std::min(9, decimals));
        }
        else
        {
            // Check if step itself has a fractional part (e.g. step = 2.5)
            if (std::fabs(step - std::round(step)) > 1e-6)
            {
                decimals = 1;
            }
        }
        std::snprintf(buf, sizeof(buf), "%.*f", decimals, val);
        std::string s(buf);
        if (decimals > 0 && s.find('.') != std::string::npos)
        {
            while (!s.empty() && s.back() == '0') s.pop_back();
            if (!s.empty() && s.back() == '.') s.pop_back();
        }
        if (s == "-0") s = "0";
        return s;
    };

    // Draw grid lines & tick labels (world-anchored so grid & labels move with waveform during pan)
    gc->SetFont(wxFont(8, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL), *wxBLACK);
    wxPen gridPen(wxColour(225, 225, 230), 1, wxPENSTYLE_DOT);
    wxPen tickPen(wxColour(120, 120, 125), 1);

    int targetXTicks = std::max(3, std::min(12, rc.GetWidth() / 95));
    double xStep = 1.0;
    std::vector<double> xTickVals = generateNiceTicks(xMin_, xMax_, targetXTicks, xStep);
    double lastLabelRight = -1e9;
    for (double xv : xTickVals)
    {
        double sx = xToScreen(xv, rc);
        if (sx < rc.GetLeft() - 0.5 || sx > rc.GetRight() + 0.5) continue;

        gc->SetPen(gridPen);
        gc->StrokeLine(sx, rc.GetTop(), sx, rc.GetBottom());
        gc->SetPen(tickPen);
        gc->StrokeLine(sx, rc.GetBottom(), sx, rc.GetBottom() + 4);

        std::string lbl = formatTickLabel(xv, xStep);
        double tw = 0, th = 0;
        gc->GetTextExtent(lbl, &tw, &th);
        double lx = sx - tw * 0.5;
        if (lx >= lastLabelRight + 6.0)
        {
            gc->DrawText(lbl, lx, rc.GetBottom() + 5);
            lastLabelRight = lx + tw;
        }
    }

    int targetYTicks = std::max(3, std::min(10, rc.GetHeight() / 50));
    double yStep = 1.0;
    std::vector<double> yTickVals = generateNiceTicks(yLeftMin_, yLeftMax_, targetYTicks, yStep);
    for (double yv : yTickVals)
    {
        double sy = yToScreen(yv, rc, false);
        if (sy < rc.GetTop() - 0.5 || sy > rc.GetBottom() + 0.5) continue;

        gc->SetPen(gridPen);
        gc->StrokeLine(rc.GetLeft(), sy, rc.GetRight(), sy);
        gc->SetPen(tickPen);
        gc->StrokeLine(rc.GetLeft() - 4, sy, rc.GetLeft(), sy);

        std::string lbl = formatTickLabel(yv, yStep);
        double tw = 0, th = 0;
        gc->GetTextExtent(lbl, &tw, &th);
        double lx = std::max(2.0, rc.GetLeft() - tw - 7.0);
        gc->DrawText(lbl, lx, sy - th * 0.5);
    }

    // Draw clip region for mask & series
    gc->Clip(rc.GetLeft(), rc.GetTop(), rc.GetWidth(), rc.GetHeight());

    // Time mask translucent overlay
    if (mask_ && !mask_->empty())
    {
        gc->SetBrush(wxBrush(wxColour(255, 80, 80, 48)));
        gc->SetPen(*wxTRANSPARENT_PEN);
        for (const auto& iv : mask_->intervals())
        {
            if (iv.end() < xMin_ || iv.start > xMax_) continue;
            double sx0 = xToScreen(std::max(iv.start, xMin_), rc);
            double sx1 = xToScreen(std::min(iv.end(), xMax_), rc);
            gc->DrawRectangle(sx0, rc.GetTop(), std::max(1.0, sx1 - sx0), rc.GetHeight());
        }
    }

    // Helper: Liang-Barsky 2D segment clipping against plot rectangle (prevents GDI+ overflow & disappearing lines)
    auto clipSegmentToRect = [](double& x0, double& y0, double& x1, double& y1,
                                double rxMin, double ryMin, double rxMax, double ryMax) -> bool
    {
        double dx = x1 - x0;
        double dy = y1 - y0;
        double t0 = 0.0;
        double t1 = 1.0;

        auto clipEdge = [&](double p, double q) -> bool
        {
            if (p == 0.0)
            {
                return q >= 0.0;
            }
            double r = q / p;
            if (p < 0.0)
            {
                if (r > t1) return false;
                if (r > t0) t0 = r;
            }
            else
            {
                if (r < t0) return false;
                if (r < t1) t1 = r;
            }
            return true;
        };

        if (!clipEdge(-dx, x0 - rxMin)) return false;
        if (!clipEdge( dx, rxMax - x0)) return false;
        if (!clipEdge(-dy, y0 - ryMin)) return false;
        if (!clipEdge( dy, ryMax - y0)) return false;

        double nx0 = x0 + t0 * dx;
        double ny0 = y0 + t0 * dy;
        double nx1 = x0 + t1 * dx;
        double ny1 = y0 + t1 * dy;
        x0 = nx0; y0 = ny0; x1 = nx1; y1 = ny1;
        return true;
    };

    // Draw each visible series: exact segments when sparse, Min-Max decimation when dense
    const int plotW = std::max(1, rc.GetWidth());
    const double clipLeft   = static_cast<double>(rc.GetLeft());
    const double clipRight  = static_cast<double>(rc.GetRight());
    const double clipTop    = static_cast<double>(rc.GetTop());
    const double clipBottom = static_cast<double>(rc.GetBottom());

    auto clipDataSegmentX = [&](double& x0, double& y0, double& x1, double& y1) -> bool
    {
        if ((x0 < xMin_ && x1 < xMin_) || (x0 > xMax_ && x1 > xMax_))
        {
            return false;
        }
        double dx = x1 - x0;
        if (std::fabs(dx) < 1e-15)
        {
            return (x0 >= xMin_ && x0 <= xMax_);
        }
        if (x0 < xMin_)
        {
            double t = (xMin_ - x0) / dx;
            y0 = y0 + t * (y1 - y0);
            x0 = xMin_;
        }
        else if (x0 > xMax_)
        {
            double t = (xMax_ - x0) / dx;
            y0 = y0 + t * (y1 - y0);
            x0 = xMax_;
        }
        dx = x1 - x0;
        if (std::fabs(dx) >= 1e-15)
        {
            if (x1 < xMin_)
            {
                double t = (xMin_ - x0) / dx;
                y1 = y0 + t * (y1 - y0);
                x1 = xMin_;
            }
            else if (x1 > xMax_)
            {
                double t = (xMax_ - x0) / dx;
                y1 = y0 + t * (y1 - y0);
                x1 = xMax_;
            }
        }
        return true;
    };

    for (const auto& s : series_)
    {
        if (!s.visible) continue;
        size_t n = std::min(s.x.size(), s.y.size());
        if (n == 0) continue;

        gc->SetPen(wxPen(s.color, 1));

        // Count points inside visible X range to decide exact vs Min-Max decimated rendering
        size_t visibleCount = 0;
        const size_t decimateThreshold = static_cast<size_t>(plotW) * 2;
        for (size_t i = 0; i < n && visibleCount <= decimateThreshold; ++i)
        {
            if (std::isfinite(s.x[i]) && std::isfinite(s.y[i]) &&
                s.x[i] >= xMin_ && s.x[i] <= xMax_)
            {
                ++visibleCount;
            }
        }

        wxGraphicsPath path = gc->CreatePath();
        bool hasAnySegment = false;

        auto emitClippedSegment = [&](double sx0, double sy0, double sx1, double sy1)
        {
            double cx0 = sx0, cy0 = sy0, cx1 = sx1, cy1 = sy1;
            if (clipSegmentToRect(cx0, cy0, cx1, cy1, clipLeft, clipTop, clipRight, clipBottom))
            {
                path.MoveToPoint(cx0, cy0);
                path.AddLineToPoint(cx1, cy1);
                hasAnySegment = true;
            }
        };

        auto emitDataSegment = [&](double x0, double y0, double x1, double y1)
        {
            if (!clipDataSegmentX(x0, y0, x1, y1)) return;
            emitClippedSegment(xToScreen(x0, rc), yToScreen(y0, rc, s.rightAxis),
                               xToScreen(x1, rc), yToScreen(y1, rc, s.rightAxis));
        };

        if (visibleCount <= decimateThreshold)
        {
            // Exact sub-pixel segment rendering with full 2D clipping (zero border artifacts)
            bool hasPrev = false;
            double prevX = 0.0;
            double prevY = 0.0;
            for (size_t i = 0; i < n; ++i)
            {
                double xv = s.x[i];
                double yv = s.y[i];
                if (!std::isfinite(xv) || !std::isfinite(yv))
                {
                    hasPrev = false;
                    continue;
                }
                if (hasPrev)
                {
                    emitDataSegment(prevX, prevY, xv, yv);
                }
                if (s.showMarkers && xv >= xMin_ && xv <= xMax_)
                {
                    double sx = xToScreen(xv, rc);
                    double sy = yToScreen(yv, rc, s.rightAxis);
                    if (sy >= clipTop && sy <= clipBottom)
                    {
                        gc->SetBrush(wxBrush(s.color));
                        gc->DrawEllipse(sx - 2.0, sy - 2.0, 4.0, 4.0);
                    }
                }
                prevX = xv;
                prevY = yv;
                hasPrev = true;
            }
        }
        else
        {
            // High-density Min-Max decimation per pixel column
            struct binState
            {
                bool used = false;
                bool breakBefore = false;
                double yMin = 0.0;
                double yMax = 0.0;
                double yFirst = 0.0;
                double yLast = 0.0;
            };
            std::vector<binState> bins(static_cast<size_t>(plotW));

            double invSpan = 1.0 / (xMax_ - xMin_);
            bool hasPrev = false;
            double prevX = 0.0;
            double prevY = 0.0;
            bool hadGap = false;

            for (size_t i = 0; i < n; ++i)
            {
                double xv = s.x[i];
                double yv = s.y[i];
                if (!std::isfinite(xv) || !std::isfinite(yv))
                {
                    hasPrev = false;
                    hadGap = true;
                    continue;
                }

                bool curInside = (xv >= xMin_ && xv <= xMax_);
                bool prevInside = (hasPrev && prevX >= xMin_ && prevX <= xMax_);

                // Emit boundary-crossing segments directly without polluting edge bins
                if (hasPrev && (!prevInside || !curInside))
                {
                    emitDataSegment(prevX, prevY, xv, yv);
                }

                if (curInside)
                {
                    int px = static_cast<int>((xv - xMin_) * invSpan * (plotW - 1));
                    if (px < 0) px = 0;
                    if (px >= plotW) px = plotW - 1;
                    auto& b = bins[static_cast<size_t>(px)];
                    if (!b.used)
                    {
                        b.used = true;
                        b.breakBefore = hadGap || !prevInside;
                        b.yMin = b.yMax = b.yFirst = b.yLast = yv;
                    }
                    else
                    {
                        if (yv < b.yMin) b.yMin = yv;
                        if (yv > b.yMax) b.yMax = yv;
                        b.yLast = yv;
                    }
                    hadGap = false;
                }

                prevX = xv;
                prevY = yv;
                hasPrev = true;
            }

            bool hasCursor = false;
            double curSx = 0.0;
            double curSy = 0.0;

            for (int px = 0; px < plotW; ++px)
            {
                const auto& b = bins[static_cast<size_t>(px)];
                if (!b.used) continue;
                double sx = rc.GetLeft() + px;
                double syFirst = yToScreen(b.yFirst, rc, s.rightAxis);
                double syMin   = yToScreen(b.yMin,   rc, s.rightAxis);
                double syMax   = yToScreen(b.yMax,   rc, s.rightAxis);
                double syLast  = yToScreen(b.yLast,  rc, s.rightAxis);

                if (hasCursor && !b.breakBefore)
                {
                    emitClippedSegment(curSx, curSy, sx, syFirst);
                }
                if (syMin != syFirst) emitClippedSegment(sx, syFirst, sx, syMin);
                if (syMax != syMin)   emitClippedSegment(sx, syMin,   sx, syMax);
                if (syLast != syMax)  emitClippedSegment(sx, syMax,   sx, syLast);

                curSx = sx;
                curSy = syLast;
                hasCursor = true;

                if (s.showMarkers && syFirst >= clipTop && syFirst <= clipBottom)
                {
                    gc->SetBrush(wxBrush(s.color));
                    gc->DrawEllipse(sx - 2.0, syFirst - 2.0, 4.0, 4.0);
                }
            }
        }

        if (hasAnySegment)
        {
            gc->StrokePath(path);
        }
    }

    gc->ResetClip();

    // Title and domain header
    std::string hdr = title_ + "  [" + timeDomain_ + "]" + (autoSync_ ? " [AutoSync]" : "");
    gc->SetFont(wxFont(9, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD), *wxBLACK);
    gc->DrawText(hdr, rc.GetLeft(), 6);

    // Legend box (top-right inside plot area)
    legendHitRects_.clear();
    gc->SetFont(wxFont(8, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL), *wxBLACK);
    int ly = rc.GetTop() + 6;
    for (size_t i = 0; i < series_.size(); ++i)
    {
        const auto& s = series_[i];
        double tw = 0, th = 0;
        gc->GetTextExtent(s.label, &tw, &th);
        int boxW = static_cast<int>(tw) + 28;
        int boxH = static_cast<int>(th) + 4;
        int lx = rc.GetRight() - boxW - 6;

        wxRect hit(lx, ly, boxW, boxH);
        legendHitRects_.push_back(hit);

        gc->SetBrush(wxBrush(wxColour(255, 255, 255, 210)));
        gc->SetPen(wxPen(wxColour(200, 200, 200), 1));
        gc->DrawRectangle(lx, ly, boxW, boxH);

        gc->SetPen(wxPen(s.visible ? s.color : wxColour(180, 180, 180), 2));
        gc->StrokeLine(lx + 4, ly + boxH / 2, lx + 18, ly + boxH / 2);
        gc->DrawText(s.label, lx + 22, ly + 2);

        ly += boxH + 3;
    }
}

void plotPanel::onMouseDown(wxMouseEvent& event)
{
    wxPoint pt = event.GetPosition();
    // Legend click toggles series visibility
    for (size_t i = 0; i < legendHitRects_.size() && i < series_.size(); ++i)
    {
        if (legendHitRects_[i].Contains(pt))
        {
            series_[i].visible = !series_[i].visible;
            Refresh();
            return;
        }
    }

    wxRect rc = plotRect(GetClientSize());
    const bool onYAxisLabel = ((pt.x < rc.GetLeft() || pt.x > rc.GetRight()) &&
                               pt.y >= rc.GetTop() && pt.y <= rc.GetBottom());
    const bool onXAxisLabel = (pt.y > rc.GetBottom() &&
                               pt.x >= rc.GetLeft() && pt.x <= rc.GetRight());

    dragging_ = true;
    dragMode_ = onXAxisLabel ? 1 : (onYAxisLabel ? 2 : 0);
    dragStart_ = pt;
    dragXMin_ = xMin_;
    dragXMax_ = xMax_;
    dragYLeftMin_ = yLeftMin_;
    dragYLeftMax_ = yLeftMax_;
    dragYRightMin_ = yRightMin_;
    dragYRightMax_ = yRightMax_;
    CaptureMouse();
}

void plotPanel::onMouseMove(wxMouseEvent& event)
{
    if (!dragging_ || !event.Dragging())
    {
        return;
    }
    wxRect rc = plotRect(GetClientSize());
    wxPoint cur = event.GetPosition();
    double dxFrac = static_cast<double>(cur.x - dragStart_.x) / static_cast<double>(rc.GetWidth());
    double dyFrac = static_cast<double>(cur.y - dragStart_.y) / static_cast<double>(rc.GetHeight());

    bool movedX = false;
    if (dragMode_ == 0 || dragMode_ == 1)
    {
        double dx = -dxFrac * (dragXMax_ - dragXMin_);
        xMin_ = dragXMin_ + dx;
        xMax_ = dragXMax_ + dx;
        movedX = true;
    }
    if (dragMode_ == 0 || dragMode_ == 2)
    {
        double dyL = dyFrac * (dragYLeftMax_ - dragYLeftMin_);
        double dyR = dyFrac * (dragYRightMax_ - dragYRightMin_);
        yLeftMin_ = dragYLeftMin_ + dyL;
        yLeftMax_ = dragYLeftMax_ + dyL;
        yRightMin_ = dragYRightMin_ + dyR;
        yRightMax_ = dragYRightMax_ + dyR;
    }

    Refresh();
    if (movedX && broker_)
    {
        broker_->broadcastXRange(this, timeDomain_, xMin_, xMax_, false);
    }
}

void plotPanel::onMouseUp(wxMouseEvent& event)
{
    (void)event;
    if (dragging_)
    {
        dragging_ = false;
        if (HasCapture())
        {
            ReleaseMouse();
        }
    }
}

void plotPanel::onMouseWheel(wxMouseEvent& event)
{
    wxRect rc = plotRect(GetClientSize());
    wxPoint pt = event.GetPosition();
    double factor = (event.GetWheelRotation() > 0) ? 0.85 : (1.0 / 0.85);

    const bool onYAxisLabel = ((pt.x < rc.GetLeft() || pt.x > rc.GetRight()) &&
                               pt.y >= rc.GetTop() && pt.y <= rc.GetBottom());
    const bool onXAxisLabel = (pt.y > rc.GetBottom() &&
                               pt.x >= rc.GetLeft() && pt.x <= rc.GetRight());
    const bool onPlotArea = rc.Contains(pt);

    bool zoomedX = false;

    if (onYAxisLabel)
    {
        // Wheel over Y-axis labels: zoom Y only around mouse cursor Y position (do not zoom X)
        double cyL = screenToY(pt.y, rc, false);
        yLeftMin_ = cyL + (yLeftMin_ - cyL) * factor;
        yLeftMax_ = cyL + (yLeftMax_ - cyL) * factor;
        double cyR = screenToY(pt.y, rc, true);
        yRightMin_ = cyR + (yRightMin_ - cyR) * factor;
        yRightMax_ = cyR + (yRightMax_ - cyR) * factor;
    }
    else if (onXAxisLabel)
    {
        // Wheel over X-axis labels: zoom X only around mouse cursor X position (do not zoom Y)
        double cx = screenToX(pt.x, rc);
        xMin_ = cx + (xMin_ - cx) * factor;
        xMax_ = cx + (xMax_ - cx) * factor;
        zoomedX = true;
    }
    else if (onPlotArea)
    {
        // Wheel over plot area: zoom both X and Y centered at mouse cursor position
        double cx = screenToX(pt.x, rc);
        xMin_ = cx + (xMin_ - cx) * factor;
        xMax_ = cx + (xMax_ - cx) * factor;

        double cyL = screenToY(pt.y, rc, false);
        yLeftMin_ = cyL + (yLeftMin_ - cyL) * factor;
        yLeftMax_ = cyL + (yLeftMax_ - cyL) * factor;

        double cyR = screenToY(pt.y, rc, true);
        yRightMin_ = cyR + (yRightMin_ - cyR) * factor;
        yRightMax_ = cyR + (yRightMax_ - cyR) * factor;
        zoomedX = true;
    }
    else
    {
        return;
    }

    Refresh();
    if (zoomedX && broker_)
    {
        broker_->broadcastXRange(this, timeDomain_, xMin_, xMax_, false);
    }
}

void plotPanel::onMouseDClick(wxMouseEvent& event)
{
    (void)event;
    fitAll();
}

void plotPanel::onRightUp(wxMouseEvent& event)
{
    wxMenu menu;
    enum
    {
        idFit = 4001,
        idToggleAutoSync,
        idSyncNow,
        idToggleMarkers,
        idCopyImage,
        idRemoveBase = 4100
    };

    menu.Append(idFit, "Fit All Data");
    menu.AppendCheckItem(idToggleAutoSync, "Participate in Auto Time Sync")->Check(autoSync_);
    menu.Append(idSyncNow, "Sync Other Plots to This X Range");
    menu.Append(idToggleMarkers, "Toggle Point Markers");
    menu.Append(idCopyImage, "Copy Plot Image to Clipboard");

    if (!series_.empty())
    {
        menu.AppendSeparator();
        wxMenu* remMenu = new wxMenu();
        for (size_t i = 0; i < series_.size(); ++i)
        {
            remMenu->Append(idRemoveBase + static_cast<int>(i), series_[i].label);
        }
        menu.AppendSubMenu(remMenu, "Remove Series");
    }

    int sel = GetPopupMenuSelectionFromUser(menu, event.GetPosition());
    if (sel == idFit)
    {
        fitAll();
    }
    else if (sel == idToggleAutoSync)
    {
        autoSync_ = !autoSync_;
        Refresh();
    }
    else if (sel == idSyncNow && broker_)
    {
        broker_->broadcastXRange(this, timeDomain_, xMin_, xMax_, true);
    }
    else if (sel == idToggleMarkers)
    {
        for (auto& s : series_) s.showMarkers = !s.showMarkers;
        Refresh();
    }
    else if (sel == idCopyImage)
    {
        copyImageToClipboard();
    }
    else if (sel >= idRemoveBase)
    {
        size_t idx = static_cast<size_t>(sel - idRemoveBase);
        if (idx < series_.size())
        {
            series_.erase(series_.begin() + static_cast<ptrdiff_t>(idx));
            Refresh();
        }
    }
}

void plotPanel::copyImageToClipboard()
{
    wxSize sz = GetClientSize();
    if (sz.GetWidth() <= 0 || sz.GetHeight() <= 0) return;
    wxBitmap bmp(sz.GetWidth(), sz.GetHeight());
    wxMemoryDC mdc(bmp);
    renderToDC(mdc, sz);
    mdc.SelectObject(wxNullBitmap);

    if (wxTheClipboard->Open())
    {
        wxTheClipboard->SetData(new wxBitmapDataObject(bmp));
        wxTheClipboard->Close();
    }
}
