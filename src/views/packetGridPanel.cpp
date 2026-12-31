#include "packetGridPanel.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

#include <wx/clipbrd.h>
#include <wx/dcclient.h>
#include <wx/filedlg.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>

packetGridTable::packetGridTable(std::shared_ptr<logFileData> log, std::shared_ptr<packetStream> stream)
    : log_(std::move(log)),
      stream_(std::move(stream)),
      mode_(stream_ && stream_->schema ? gridViewMode::normal : gridViewMode::hex),
      align_(mode_ == gridViewMode::hex ? gridCellAlign::center : gridCellAlign::right),
      xAxisGridCol_(0),
      timePrecision_(3),
      hexOffsetMode_(true),
      attrNormal_(new wxGridCellAttr()),
      attrXAxis_(new wxGridCellAttr())
{
    // High-contrast light-blue highlight with explicit dark text for readability on both Windows and Linux GTK themes
    attrXAxis_->SetBackgroundColour(wxColour(206, 228, 252));
    attrXAxis_->SetTextColour(wxColour(15, 25, 45));
    updateCellAttrs();
}

packetGridTable::~packetGridTable()
{
    if (attrNormal_) attrNormal_->DecRef();
    if (attrXAxis_) attrXAxis_->DecRef();
}

void packetGridTable::updateCellAttrs()
{
    int hAlign = wxALIGN_RIGHT;
    if (align_ == gridCellAlign::left) hAlign = wxALIGN_LEFT;
    else if (align_ == gridCellAlign::center) hAlign = wxALIGN_CENTRE;
    attrNormal_->SetAlignment(hAlign, wxALIGN_CENTRE);
    attrXAxis_->SetAlignment(hAlign, wxALIGN_CENTRE);
}

int packetGridTable::GetNumberRows()
{
    if (!stream_)
    {
        return 0;
    }
    if (mode_ == gridViewMode::hex)
    {
        return static_cast<int>(stream_->entries.size());
    }
    return static_cast<int>(stream_->totalRows());
}

int packetGridTable::GetNumberCols()
{
    if (!stream_)
    {
        return 0;
    }
    if (mode_ == gridViewMode::hex || !stream_->schema)
    {
        // Col 0: Offset, Col 1: Time, Col 2: Len, Col 3..: raw bytes
        return 3 + std::max(1, stream_->maxPacketLength);
    }
    // Col 0: Synced Time, Col 1..: schema columns
    return 1 + static_cast<int>(stream_->schema->columns.size());
}

wxGridCellAttr* packetGridTable::GetAttr(int row, int col, wxGridCellAttr::wxAttrKind kind)
{
    (void)row;
    (void)kind;
    if (mode_ != gridViewMode::hex && stream_ && stream_->schema && col == xAxisGridCol_)
    {
        attrXAxis_->IncRef();
        return attrXAxis_;
    }
    attrNormal_->IncRef();
    return attrNormal_;
}

void packetGridTable::setMode(gridViewMode mode)
{
    if (mode != gridViewMode::hex && (!stream_ || !stream_->schema))
    {
        mode = gridViewMode::hex;
    }
    mode_ = mode;
    // Default alignment: Normal/Diff = Right, Hex = Center
    align_ = (mode_ == gridViewMode::hex) ? gridCellAlign::center : gridCellAlign::right;
    updateCellAttrs();
    clearCache();
}

void packetGridTable::setAlignment(gridCellAlign align)
{
    align_ = align;
    updateCellAttrs();
}

void packetGridTable::setXAxisGridCol(int gridCol)
{
    xAxisGridCol_ = gridCol;
}

void packetGridTable::setTimePrecision(int digits)
{
    timePrecision_ = digits;
}

void packetGridTable::setHexOffsetMode(bool isHex)
{
    hexOffsetMode_ = isHex;
}

void packetGridTable::clearCache()
{
    cacheList_.clear();
    cacheMap_.clear();
}

std::string packetGridTable::formatSyncedTime(double t) const
{
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", timePrecision_, t);
    return std::string(buf);
}

const decodedRow* packetGridTable::getCachedRow(uint64_t rowIndex)
{
    auto it = cacheMap_.find(rowIndex);
    if (it != cacheMap_.end())
    {
        cacheList_.splice(cacheList_.begin(), cacheList_, it->second);
        return &it->second->second;
    }

    if (!stream_ || !stream_->schema || !log_ || !log_->file().isOpen())
    {
        return nullptr;
    }

    size_t pktIdx = 0;
    int recIdx = 0;
    if (!stream_->mapRowToPacket(rowIndex, pktIdx, recIdx))
    {
        return nullptr;
    }

    const auto& entry = stream_->entries[pktIdx];
    const uint8_t* raw = log_->file().data() + entry.fileOffset;

    decodedRow dr;
    packetSchemaDecoder::decodeRow(*stream_->schema, raw, entry.length, recIdx, dr, true);

    cacheList_.emplace_front(rowIndex, std::move(dr));
    cacheMap_[rowIndex] = cacheList_.begin();
    if (cacheList_.size() > kMaxCacheSize)
    {
        auto last = std::prev(cacheList_.end());
        cacheMap_.erase(last->first);
        cacheList_.pop_back();
    }
    return &cacheList_.front().second;
}

wxString packetGridTable::GetColLabelValue(int col)
{
    if (!stream_)
    {
        return "";
    }
    if (mode_ == gridViewMode::hex || !stream_->schema)
    {
        if (col == 0) return "Offset";
        if (col == 1)
        {
            std::string dom = stream_->syncedTimeDomain.empty() ? "Time" : ("Time (" + stream_->syncedTimeDomain + ") [s]");
            return dom;
        }
        if (col == 2) return "Len";
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%02X", col - 3);
        return buf;
    }

    if (col == 0)
    {
        std::string dom = stream_->syncedTimeDomain.empty() ? "Time" : ("Time (" + stream_->syncedTimeDomain + ")");
        return dom + "\n[s]";
    }
    int sCol = col - 1;
    if (sCol >= 0 && sCol < static_cast<int>(stream_->schema->columns.size()))
    {
        const auto& cm = stream_->schema->columns[static_cast<size_t>(sCol)];
        if (cm.unit.empty())
        {
            return cm.name;
        }
        return cm.name + "\n[" + cm.unit + "]";
    }
    return "";
}

wxString packetGridTable::GetRowLabelValue(int row)
{
    return std::to_string(row);
}

wxString packetGridTable::GetValue(int row, int col)
{
    if (!stream_ || !log_ || !log_->file().isOpen() || row < 0)
    {
        return "";
    }

    if (mode_ == gridViewMode::hex || !stream_->schema)
    {
        if (static_cast<size_t>(row) >= stream_->entries.size())
        {
            return "";
        }
        const auto& entry = stream_->entries[static_cast<size_t>(row)];
        if (col == 0)
        {
            char buf[32];
            if (hexOffsetMode_)
            {
                std::snprintf(buf, sizeof(buf), "0x%08llX", static_cast<unsigned long long>(entry.fileOffset));
            }
            else
            {
                std::snprintf(buf, sizeof(buf), "%llu", static_cast<unsigned long long>(entry.fileOffset));
            }
            return buf;
        }
        if (col == 1)
        {
            return entry.hasSyncedTime ? formatSyncedTime(entry.syncedTime) : "";
        }
        if (col == 2)
        {
            return std::to_string(entry.length);
        }
        int byteIdx = col - 3;
        if (byteIdx >= 0 && byteIdx < static_cast<int>(entry.length))
        {
            uint8_t b = log_->file().data()[entry.fileOffset + static_cast<size_t>(byteIdx)];
            char buf[8];
            std::snprintf(buf, sizeof(buf), "%02X", b);
            return buf;
        }
        return "";
    }

    uint64_t rIdx = static_cast<uint64_t>(row);
    size_t pktIdx = 0;
    int recIdx = 0;
    if (!stream_->mapRowToPacket(rIdx, pktIdx, recIdx))
    {
        return "";
    }

    if (col == 0)
    {
        const auto& e = stream_->entries[pktIdx];
        if (!e.hasSyncedTime) return "";
        if (mode_ == gridViewMode::diff)
        {
            if (row == 0) return "0.0";
            size_t prevPkt = 0;
            int prevRec = 0;
            if (stream_->mapRowToPacket(rIdx - 1, prevPkt, prevRec) && stream_->entries[prevPkt].hasSyncedTime)
            {
                return formatSyncedTime(e.syncedTime - stream_->entries[prevPkt].syncedTime);
            }
            return "";
        }
        return formatSyncedTime(e.syncedTime);
    }

    int sCol = col - 1;
    const decodedRow* cur = getCachedRow(rIdx);
    if (!cur || sCol < 0 || sCol >= static_cast<int>(cur->formatted.size()))
    {
        return "";
    }
    if (mode_ == gridViewMode::diff)
    {
        if (row == 0) return "";
        exprValue curVal = cur->values[static_cast<size_t>(sCol)];
        const decodedRow* prev = getCachedRow(rIdx - 1);
        if (!prev || sCol >= static_cast<int>(prev->values.size()))
        {
            return "";
        }
        if (curVal.isString)
        {
            return curVal.text;
        }
        double diffVal = curVal.number - prev->values[static_cast<size_t>(sCol)].number;
        return packetSchemaDecoder::formatValue(stream_->schema->columns[static_cast<size_t>(sCol)].format,
                                                exprValue::fromNumber(diffVal));
    }
    return cur->formatted[static_cast<size_t>(sCol)];
}

void packetGridTable::SetValue(int row, int col, const wxString& value)
{
    (void)row;
    (void)col;
    (void)value;
}

// =========================================================================

packetGridPanel::packetGridPanel(wxWindow* parent,
                                 std::shared_ptr<logFileData> log,
                                 std::shared_ptr<packetStream> stream)
    : wxPanel(parent, wxID_ANY),
      log_(std::move(log)),
      stream_(std::move(stream)),
      xAxisCol_(-1)
{
    SetDoubleBuffered(true);
    wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
    grid_ = new wxGrid(this, wxID_ANY);
    grid_->SetDoubleBuffered(true);
    if (grid_->GetGridWindow()) grid_->GetGridWindow()->SetDoubleBuffered(true);
    if (grid_->GetGridColLabelWindow()) grid_->GetGridColLabelWindow()->SetDoubleBuffered(true);
    if (grid_->GetGridRowLabelWindow()) grid_->GetGridRowLabelWindow()->SetDoubleBuffered(true);
    table_ = new packetGridTable(log_, stream_);
    grid_->SetTable(table_, true);
    grid_->EnableEditing(false);
    grid_->SetColLabelSize(36);
    grid_->SetRowLabelSize(64);
    applyColumnWidths();

    sizer->Add(grid_, 1, wxEXPAND);
    SetSizer(sizer);

    grid_->Bind(wxEVT_GRID_CELL_RIGHT_CLICK, &packetGridPanel::onContextMenu, this);
    grid_->Bind(wxEVT_GRID_LABEL_RIGHT_CLICK, &packetGridPanel::onLabelRightClick, this);
}

void packetGridPanel::applyColumnWidths()
{
    int cols = table_->GetNumberCols();
    if (table_->mode() == gridViewMode::hex || !stream_ || !stream_->schema)
    {
        if (cols > 0) grid_->SetColSize(0, 96);  // Offset
        if (cols > 1) grid_->SetColSize(1, 115); // Time
        if (cols > 2) grid_->SetColSize(2, 52);  // Len

        // Fit hex byte columns tightly to 2 hex characters ("FF")
        wxClientDC dc(grid_);
        dc.SetFont(grid_->GetDefaultCellFont());
        int charW = 0, charH = 0;
        dc.GetTextExtent("FF", &charW, &charH);
        int hexColW = std::max(28, charW + 12);
        for (int c = 3; c < cols; ++c)
        {
            grid_->SetColSize(c, hexColW);
        }
    }
    else
    {
        if (cols > 0) grid_->SetColSize(0, 115); // Synced Time
        for (int c = 1; c < cols; ++c)
        {
            grid_->SetColSize(c, 95);
        }
    }
}

void packetGridPanel::refreshView()
{
    table_->clearCache();
    grid_->ForceRefresh();
}

void packetGridPanel::reloadSchema()
{
    int oldRows = grid_->GetNumberRows();
    int oldCols = grid_->GetNumberCols();

    if (!stream_ || !stream_->schema)
    {
        table_->setMode(gridViewMode::hex);
    }
    else
    {
        table_->clearCache();
    }

    int newRows = table_->GetNumberRows();
    int newCols = table_->GetNumberCols();

    if (newRows != oldRows)
    {
        wxGridTableMessage msg(table_,
                               newRows > oldRows ? wxGRIDTABLE_NOTIFY_ROWS_APPENDED : wxGRIDTABLE_NOTIFY_ROWS_DELETED,
                               newRows > oldRows ? (newRows - oldRows) : 0,
                               newRows > oldRows ? 0 : (oldRows - newRows));
        grid_->ProcessTableMessage(msg);
    }
    if (newCols != oldCols)
    {
        wxGridTableMessage msg(table_,
                               newCols > oldCols ? wxGRIDTABLE_NOTIFY_COLS_APPENDED : wxGRIDTABLE_NOTIFY_COLS_DELETED,
                               newCols > oldCols ? (newCols - oldCols) : 0,
                               newCols > oldCols ? 0 : (oldCols - newCols));
        grid_->ProcessTableMessage(msg);
    }

    applyColumnWidths();
    grid_->ForceRefresh();
}

void packetGridPanel::setOnPlotNew(std::function<void(const std::vector<plotSeriesRequest>&)> cb)
{
    onPlotNew_ = std::move(cb);
}

void packetGridPanel::setOnPlotAddToExisting(std::function<void(int, const std::vector<plotSeriesRequest>&)> cb)
{
    onPlotAddToExisting_ = std::move(cb);
}

void packetGridPanel::setExistingPlotTitlesProvider(std::function<std::vector<std::string>()> cb)
{
    existingPlotTitlesProvider_ = std::move(cb);
}

std::vector<int> packetGridPanel::collectSelectedDataCols(int clickedCol) const
{
    std::set<int> cols;

    wxArrayInt selCols = grid_->GetSelectedCols();
    for (size_t i = 0; i < selCols.GetCount(); ++i)
    {
        if (selCols[i] >= 1) cols.insert(selCols[i]);
    }

    const auto& tl = grid_->GetSelectionBlockTopLeft();
    const auto& br = grid_->GetSelectionBlockBottomRight();
    for (size_t i = 0; i < tl.GetCount() && i < br.GetCount(); ++i)
    {
        int c0 = std::max(1, tl[i].GetCol());
        int c1 = br[i].GetCol();
        for (int c = c0; c <= c1; ++c)
        {
            cols.insert(c);
        }
    }

    const auto& selCells = grid_->GetSelectedCells();
    for (size_t i = 0; i < selCells.GetCount(); ++i)
    {
        if (selCells[i].GetCol() >= 1) cols.insert(selCells[i].GetCol());
    }

    if (cols.empty() && clickedCol >= 1)
    {
        cols.insert(clickedCol);
    }

    return std::vector<int>(cols.begin(), cols.end());
}

bool packetGridPanel::extractColumnSeries(int yCol, plotSeriesRequest& outReq) const
{
    if (!stream_ || !stream_->schema || !log_ || !log_->file().isOpen())
    {
        return false;
    }
    int ySchemaCol = yCol - 1;
    if (ySchemaCol < 0 || ySchemaCol >= static_cast<int>(stream_->schema->columns.size()))
    {
        return false;
    }

    const bool isDiff = (table_->mode() == gridViewMode::diff);

    outReq.log = log_;
    outReq.stream = stream_;
    outReq.xColumnIndex = xAxisCol_;
    outReq.yColumnIndex = ySchemaCol;
    outReq.isDiff = isDiff;
    outReq.timeDomain = stream_->syncedTimeDomain.empty() ? "INDEX" : stream_->syncedTimeDomain;
    outReq.xLabel = (xAxisCol_ < 0)
                        ? ("Time (" + outReq.timeDomain + ") [s]")
                        : stream_->schema->columns[static_cast<size_t>(xAxisCol_)].name;
    outReq.yLabel = stream_->schema->name + "." + stream_->schema->columns[static_cast<size_t>(ySchemaCol)].name;
    if (!stream_->schema->columns[static_cast<size_t>(ySchemaCol)].unit.empty())
    {
        outReq.yLabel += " [" + stream_->schema->columns[static_cast<size_t>(ySchemaCol)].unit + "]";
    }
    if (isDiff)
    {
        outReq.yLabel += " (diff)";
    }

    uint64_t totalRows = stream_->totalRows();
    outReq.xData.clear();
    outReq.yData.clear();
    outReq.xData.reserve(static_cast<size_t>(totalRows));
    outReq.yData.reserve(static_cast<size_t>(totalRows));

    const uint8_t* fileBuf = log_->file().data();
    decodedRow dr;
    bool hasPrev = false;
    double prevY = 0.0;

    for (uint64_t r = 0; r < totalRows; ++r)
    {
        size_t pktIdx = 0;
        int recIdx = 0;
        if (!stream_->mapRowToPacket(r, pktIdx, recIdx))
        {
            continue;
        }
        const auto& e = stream_->entries[pktIdx];
        if (!packetSchemaDecoder::decodeRow(*stream_->schema, fileBuf + e.fileOffset, e.length, recIdx, dr, false))
        {
            continue;
        }
        if (ySchemaCol >= static_cast<int>(dr.values.size()) || dr.values[static_cast<size_t>(ySchemaCol)].isString)
        {
            continue;
        }
        double xv = 0.0;
        if (xAxisCol_ < 0)
        {
            xv = e.hasSyncedTime ? e.syncedTime : static_cast<double>(r);
        }
        else if (xAxisCol_ < static_cast<int>(dr.values.size()))
        {
            xv = dr.values[static_cast<size_t>(xAxisCol_)].number;
        }
        double yv = dr.values[static_cast<size_t>(ySchemaCol)].number;

        if (isDiff)
        {
            if (hasPrev)
            {
                outReq.xData.push_back(xv);
                outReq.yData.push_back(yv - prevY);
            }
            prevY = yv;
            hasPrev = true;
        }
        else
        {
            outReq.xData.push_back(xv);
            outReq.yData.push_back(yv);
        }
    }
    return !outReq.xData.empty();
}

void packetGridPanel::onContextMenu(wxGridEvent& event)
{
    showContextMenu(event.GetCol(), event.GetPosition());
}

void packetGridPanel::onLabelRightClick(wxGridEvent& event)
{
    showContextMenu(event.GetCol(), event.GetPosition());
}

void packetGridPanel::showContextMenu(int clickedCol, const wxPoint& pt)
{
    wxMenu menu;
    enum
    {
        idSetX = 2001,
        idResetX,
        idPlotNew,
        idCopyTsv,
        idExportCsv,
        idModeNormal,
        idModeDiff,
        idModeHex,
        idAlignLeft,
        idAlignCenter,
        idAlignRight,
        idPrec3,
        idPrec6,
        idPrec10,
        idToggleHexOff,
        idAddPlotBase = 3000
    };

    std::vector<int> plotCols = collectSelectedDataCols(clickedCol);

    if (table_->mode() != gridViewMode::hex && stream_ && stream_->schema && !plotCols.empty())
    {
        std::string plotLabel = (plotCols.size() > 1)
                                    ? ("Plot " + std::to_string(plotCols.size()) + " Selected Columns in New Window")
                                    : "Plot in New Window";
        menu.Append(idPlotNew, plotLabel);
        if (existingPlotTitlesProvider_)
        {
            auto titles = existingPlotTitlesProvider_();
            if (!titles.empty())
            {
                wxMenu* sub = new wxMenu();
                for (size_t i = 0; i < titles.size(); ++i)
                {
                    sub->Append(idAddPlotBase + static_cast<int>(i), titles[i]);
                }
                menu.AppendSubMenu(sub, "Add to Existing Plot");
            }
        }
        menu.AppendSeparator();
        if (clickedCol >= 1)
        {
            menu.Append(idSetX, "Set Column as X Axis");
        }
        menu.Append(idResetX, "Reset X Axis to Synced Time");
        menu.AppendSeparator();
    }

    menu.Append(idCopyTsv, "Copy Selection (TSV)");
    menu.Append(idExportCsv, "Export CSV...");
    menu.AppendSeparator();

    wxMenu* modeMenu = new wxMenu();
    modeMenu->AppendRadioItem(idModeNormal, "Normal")->Check(table_->mode() == gridViewMode::normal);
    modeMenu->AppendRadioItem(idModeDiff, "Diff")->Check(table_->mode() == gridViewMode::diff);
    modeMenu->AppendRadioItem(idModeHex, "Hex Dump")->Check(table_->mode() == gridViewMode::hex);
    menu.AppendSubMenu(modeMenu, "Display Mode");

    wxMenu* alignMenu = new wxMenu();
    alignMenu->AppendRadioItem(idAlignLeft, "Left")->Check(table_->alignment() == gridCellAlign::left);
    alignMenu->AppendRadioItem(idAlignCenter, "Center")->Check(table_->alignment() == gridCellAlign::center);
    alignMenu->AppendRadioItem(idAlignRight, "Right")->Check(table_->alignment() == gridCellAlign::right);
    menu.AppendSubMenu(alignMenu, "Cell Alignment");

    wxMenu* precMenu = new wxMenu();
    precMenu->AppendRadioItem(idPrec3, "3 digits")->Check(table_->timePrecision() == 3);
    precMenu->AppendRadioItem(idPrec6, "6 digits")->Check(table_->timePrecision() == 6);
    precMenu->AppendRadioItem(idPrec10, "10 digits")->Check(table_->timePrecision() == 10);
    menu.AppendSubMenu(precMenu, "Time Precision");

    if (table_->mode() == gridViewMode::hex)
    {
        menu.AppendCheckItem(idToggleHexOff, "Hex Offset Format")->Check(table_->hexOffsetMode());
    }

    int sel = grid_->GetPopupMenuSelectionFromUser(menu, pt);
    if (sel == wxID_NONE) return;

    auto switchMode = [&](gridViewMode m)
    {
        int oldRows = table_->GetNumberRows();
        int oldCols = table_->GetNumberCols();
        table_->setMode(m);
        int newRows = table_->GetNumberRows();
        int newCols = table_->GetNumberCols();
        if (newRows != oldRows)
        {
            wxGridTableMessage msg(table_,
                                   newRows > oldRows ? wxGRIDTABLE_NOTIFY_ROWS_APPENDED : wxGRIDTABLE_NOTIFY_ROWS_DELETED,
                                   newRows > oldRows ? (newRows - oldRows) : 0,
                                   newRows > oldRows ? 0 : (oldRows - newRows));
            grid_->ProcessTableMessage(msg);
        }
        if (newCols != oldCols)
        {
            wxGridTableMessage msg(table_,
                                   newCols > oldCols ? wxGRIDTABLE_NOTIFY_COLS_APPENDED : wxGRIDTABLE_NOTIFY_COLS_DELETED,
                                   newCols > oldCols ? (newCols - oldCols) : 0,
                                   newCols > oldCols ? 0 : (oldCols - newCols));
            grid_->ProcessTableMessage(msg);
        }
        applyColumnWidths();
        grid_->ForceRefresh();
    };

    if (sel == idSetX && clickedCol >= 1)
    {
        xAxisCol_ = clickedCol - 1;
        table_->setXAxisGridCol(clickedCol);
        grid_->ForceRefresh();
    }
    else if (sel == idResetX)
    {
        xAxisCol_ = -1;
        table_->setXAxisGridCol(0);
        grid_->ForceRefresh();
    }
    else if (sel == idPlotNew && onPlotNew_)
    {
        std::vector<plotSeriesRequest> reqs;
        for (int c : plotCols)
        {
            plotSeriesRequest req;
            if (extractColumnSeries(c, req))
            {
                reqs.push_back(std::move(req));
            }
        }
        if (!reqs.empty())
        {
            onPlotNew_(reqs);
        }
    }
    else if (sel >= idAddPlotBase && onPlotAddToExisting_)
    {
        std::vector<plotSeriesRequest> reqs;
        for (int c : plotCols)
        {
            plotSeriesRequest req;
            if (extractColumnSeries(c, req))
            {
                reqs.push_back(std::move(req));
            }
        }
        if (!reqs.empty())
        {
            onPlotAddToExisting_(sel - idAddPlotBase, reqs);
        }
    }
    else if (sel == idCopyTsv)
    {
        copySelectionToClipboard();
    }
    else if (sel == idExportCsv)
    {
        exportCsv();
    }
    else if (sel == idModeNormal)  switchMode(gridViewMode::normal);
    else if (sel == idModeDiff)    switchMode(gridViewMode::diff);
    else if (sel == idModeHex)     switchMode(gridViewMode::hex);
    else if (sel == idAlignLeft)   { table_->setAlignment(gridCellAlign::left);   grid_->ForceRefresh(); }
    else if (sel == idAlignCenter) { table_->setAlignment(gridCellAlign::center); grid_->ForceRefresh(); }
    else if (sel == idAlignRight)  { table_->setAlignment(gridCellAlign::right);  grid_->ForceRefresh(); }
    else if (sel == idPrec3)       { table_->setTimePrecision(3); grid_->ForceRefresh(); }
    else if (sel == idPrec6)       { table_->setTimePrecision(6); grid_->ForceRefresh(); }
    else if (sel == idPrec10)      { table_->setTimePrecision(10); grid_->ForceRefresh(); }
    else if (sel == idToggleHexOff)
    {
        table_->setHexOffsetMode(!table_->hexOffsetMode());
        grid_->ForceRefresh();
    }
}

void packetGridPanel::copySelectionToClipboard()
{
    std::ostringstream oss;
    int r0 = 0, r1 = std::min(table_->GetNumberRows() - 1, 999);
    int c0 = 0, c1 = table_->GetNumberCols() - 1;
    if (!grid_->GetSelectionBlockTopLeft().empty() && !grid_->GetSelectionBlockBottomRight().empty())
    {
        auto tl = grid_->GetSelectionBlockTopLeft()[0];
        auto br = grid_->GetSelectionBlockBottomRight()[0];
        r0 = tl.GetRow();
        c0 = tl.GetCol();
        r1 = br.GetRow();
        c1 = br.GetCol();
    }
    else
    {
        r0 = r1 = grid_->GetGridCursorRow();
        c0 = c1 = grid_->GetGridCursorCol();
    }
    for (int r = r0; r <= r1; ++r)
    {
        for (int c = c0; c <= c1; ++c)
        {
            if (c > c0) oss << '\t';
            oss << table_->GetValue(r, c).ToStdString();
        }
        oss << '\n';
    }
    if (wxTheClipboard->Open())
    {
        wxTheClipboard->SetData(new wxTextDataObject(oss.str()));
        wxTheClipboard->Close();
    }
}

void packetGridPanel::exportCsv()
{
    wxFileDialog dlg(this, "Export CSV", wxEmptyString,
                     (stream_ && stream_->schema ? stream_->schema->name : "packets") + ".csv",
                     "CSV files (*.csv)|*.csv", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK)
    {
        return;
    }
    std::ofstream ofs(dlg.GetPath().ToStdString());
    if (!ofs.is_open())
    {
        wxMessageBox("Failed to open output CSV file.", "Export Error", wxOK | wxICON_ERROR, this);
        return;
    }
    int cols = table_->GetNumberCols();
    int rows = table_->GetNumberRows();
    for (int c = 0; c < cols; ++c)
    {
        if (c > 0) ofs << ',';
        std::string hdr = table_->GetColLabelValue(c).ToStdString();
        std::replace(hdr.begin(), hdr.end(), '\n', ' ');
        ofs << '"' << hdr << '"';
    }
    ofs << '\n';
    for (int r = 0; r < rows; ++r)
    {
        for (int c = 0; c < cols; ++c)
        {
            if (c > 0) ofs << ',';
            ofs << table_->GetValue(r, c).ToStdString();
        }
        ofs << '\n';
    }
}
