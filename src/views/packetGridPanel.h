#ifndef PACKET_GRID_PANEL_H__
#define PACKET_GRID_PANEL_H__

#include <functional>
#include <list>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <wx/grid.h>
#include <wx/panel.h>

#include "packetRepository.h"

enum class gridViewMode
{
    normal = 0,
    diff = 1,
    hex = 2
};

enum class gridCellAlign
{
    left = 0,
    center = 1,
    right = 2
};

struct plotSeriesRequest
{
    std::shared_ptr<logFileData> log;
    std::shared_ptr<packetStream> stream;
    int xColumnIndex = -1; // -1 means syncedTime
    int yColumnIndex = 0;
    bool isDiff = false;
    std::string xLabel;
    std::string yLabel;
    std::string timeDomain;
    std::vector<double> xData;
    std::vector<double> yData;
};

class packetGridTable : public wxGridTableBase
{
public:
    packetGridTable(std::shared_ptr<logFileData> log, std::shared_ptr<packetStream> stream);
    ~packetGridTable() override;

    int GetNumberRows() override;
    int GetNumberCols() override;
    wxString GetValue(int row, int col) override;
    void SetValue(int row, int col, const wxString& value) override;
    wxString GetColLabelValue(int col) override;
    wxString GetRowLabelValue(int row) override;
    wxGridCellAttr* GetAttr(int row, int col, wxGridCellAttr::wxAttrKind kind) override;

    void setMode(gridViewMode mode);
    gridViewMode mode() const { return mode_; }

    void setAlignment(gridCellAlign align);
    gridCellAlign alignment() const { return align_; }

    void setXAxisGridCol(int gridCol);
    int xAxisGridCol() const { return xAxisGridCol_; }

    void setTimePrecision(int digits);
    int timePrecision() const { return timePrecision_; }

    void setHexOffsetMode(bool isHex);
    bool hexOffsetMode() const { return hexOffsetMode_; }

    void clearCache();

    std::shared_ptr<logFileData> log() const { return log_; }
    std::shared_ptr<packetStream> stream() const { return stream_; }

private:
    const decodedRow* getCachedRow(uint64_t rowIndex);
    std::string formatSyncedTime(double t) const;
    void updateCellAttrs();

    std::shared_ptr<logFileData> log_;
    std::shared_ptr<packetStream> stream_;
    gridViewMode mode_;
    gridCellAlign align_;
    int xAxisGridCol_; // 0 = Time column (default), >= 1 = selected data column
    int timePrecision_;
    bool hexOffsetMode_;

    wxGridCellAttr* attrNormal_;
    wxGridCellAttr* attrXAxis_;

    // LRU row cache (256 rows)
    static constexpr size_t kMaxCacheSize = 256;
    std::list<std::pair<uint64_t, decodedRow>> cacheList_;
    std::unordered_map<uint64_t, std::list<std::pair<uint64_t, decodedRow>>::iterator> cacheMap_;
};

class packetGridPanel : public wxPanel
{
public:
    packetGridPanel(wxWindow* parent,
                    std::shared_ptr<logFileData> log,
                    std::shared_ptr<packetStream> stream);

    void refreshView();
    void reloadSchema();

    void setOnPlotNew(std::function<void(const std::vector<plotSeriesRequest>&)> cb);
    void setOnPlotAddToExisting(std::function<void(int plotIdx, const std::vector<plotSeriesRequest>&)> cb);
    void setExistingPlotTitlesProvider(std::function<std::vector<std::string>()> cb);

    bool extractColumnSeries(int yCol, plotSeriesRequest& outReq) const;

    std::shared_ptr<logFileData> log() const { return log_; }
    std::shared_ptr<packetStream> stream() const { return stream_; }

private:
    void onContextMenu(wxGridEvent& event);
    void onLabelRightClick(wxGridEvent& event);
    void showContextMenu(int clickedCol, const wxPoint& pt);
    void applyColumnWidths();
    std::vector<int> collectSelectedDataCols(int clickedCol) const;
    void copySelectionToClipboard();
    void exportCsv();

    std::shared_ptr<logFileData> log_;
    std::shared_ptr<packetStream> stream_;
    wxGrid* grid_;
    packetGridTable* table_;
    int xAxisCol_; // -1 = syncedTime (Col 0)

    std::function<void(const std::vector<plotSeriesRequest>&)> onPlotNew_;
    std::function<void(int, const std::vector<plotSeriesRequest>&)> onPlotAddToExisting_;
    std::function<std::vector<std::string>()> existingPlotTitlesProvider_;
};

#endif // PACKET_GRID_PANEL_H__
