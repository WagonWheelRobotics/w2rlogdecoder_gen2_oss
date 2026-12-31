#include "postProcessDialog.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <nlohmann/json.hpp>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <wx/filedlg.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/statline.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace
{

class dialogHostContext : public hostContext
{
public:
    dialogHostContext(const std::unordered_map<std::string, streamRef>& boundSlots,
                      const std::atomic<bool>& cancelFlag,
                      std::function<void(int64_t, int64_t)> progressCb,
                      std::function<void(int, const std::string&)> logCb,
                      std::function<void(const std::string&)> addFileCb,
                      std::function<void(const std::string&)> addPlotCb)
        : boundSlots_(boundSlots),
          cancelFlag_(cancelFlag),
          progressCb_(std::move(progressCb)),
          logCb_(std::move(logCb)),
          addFileCb_(std::move(addFileCb)),
          addPlotCb_(std::move(addPlotCb))
    {
    }

    bool hasSlot(const char* slotName) const override
    {
        return slotName && boundSlots_.find(slotName) != boundSlots_.end();
    }

    size_t getSlotSampleCount(const char* slotName) const override
    {
        if (!slotName) return 0;
        auto it = boundSlots_.find(slotName);
        if (it == boundSlots_.end() || !it->second.stream) return 0;
        return it->second.stream->entries.size();
    }

    bool getSlotTime(const char* slotName, double* outBuf, size_t maxCount, size_t* outCount) const override
    {
        if (!slotName || !outBuf || !outCount) return false;
        auto it = boundSlots_.find(slotName);
        if (it == boundSlots_.end() || !it->second.stream) return false;
        const auto& entries = it->second.stream->entries;
        size_t n = std::min(entries.size(), maxCount);
        for (size_t i = 0; i < n; ++i)
        {
            outBuf[i] = entries[i].hasSyncedTime ? entries[i].syncedTime : static_cast<double>(i);
        }
        *outCount = n;
        return true;
    }

    bool getSlotColumn(const char* slotName, int itemTypeId, double* outBuf, size_t maxCount, size_t* outCount) const override
    {
        if (!slotName || !outBuf || !outCount) return false;
        auto it = boundSlots_.find(slotName);
        if (it == boundSlots_.end() || !it->second.stream || !it->second.log || !it->second.stream->schema)
        {
            return false;
        }
        const auto& log = it->second.log;
        const auto& stream = it->second.stream;
        const packetDef& def = *stream->schema;
        int col = def.lookupItem(static_cast<itemType>(itemTypeId));
        if (col < 0)
        {
            return false;
        }

        const uint8_t* fileBuf = log->file().data();
        size_t n = std::min(stream->entries.size(), maxCount);
        decodedRow dr;
        for (size_t i = 0; i < n; ++i)
        {
            const auto& e = stream->entries[i];
            if (packetSchemaDecoder::decodeRow(def, fileBuf + e.fileOffset, e.length, 0, dr, false) &&
                col < static_cast<int>(dr.values.size()))
            {
                outBuf[i] = dr.values[static_cast<size_t>(col)].number;
            }
            else
            {
                outBuf[i] = 0.0;
            }
        }
        *outCount = n;
        return true;
    }

    const char* getSlotFilePath(const char* slotName) const override
    {
        if (!slotName) return "";
        auto it = boundSlots_.find(slotName);
        if (it == boundSlots_.end() || !it->second.log) return "";
        return it->second.log->filePath().c_str();
    }

    void reportProgress(int64_t pos, int64_t total) override
    {
        if (progressCb_) progressCb_(pos, total);
    }

    bool isCancelled() const override
    {
        return cancelFlag_.load();
    }

    void log(int level, const char* msg) override
    {
        if (logCb_ && msg) logCb_(level, std::string(msg));
    }

    void addOutputFile(const char* filePath) override
    {
        if (addFileCb_ && filePath) addFileCb_(std::string(filePath));
    }

    void addPlot(const char* plotSpecJson) override
    {
        if (addPlotCb_ && plotSpecJson) addPlotCb_(std::string(plotSpecJson));
    }

private:
    const std::unordered_map<std::string, streamRef>& boundSlots_;
    const std::atomic<bool>& cancelFlag_;
    std::function<void(int64_t, int64_t)> progressCb_;
    std::function<void(int, const std::string&)> logCb_;
    std::function<void(const std::string&)> addFileCb_;
    std::function<void(const std::string&)> addPlotCb_;
};

} // namespace

postProcessDialog::postProcessDialog(wxWindow* parent,
                                     const pluginManager& plugins,
                                     const std::vector<std::shared_ptr<logFileData>>& logs,
                                     std::function<void(const std::string&)> onAddOutputFile,
                                     std::function<void(const std::string&)> onAddPlotJson)
    : postProcessDialogBase(parent),
      plugins_(plugins),
      onAddOutputFile_(std::move(onAddOutputFile)),
      onAddPlotJson_(std::move(onAddPlotJson)),
      running_(false),
      cancelFlag_(false)
{
    for (const auto& log : logs)
    {
        if (!log) continue;
        std::string fname = fs::path(log->filePath()).filename().string();
        for (const auto& kv : log->streams())
        {
            if (kv.second && kv.second->schema)
            {
                streamRef ref;
                ref.log = log;
                ref.stream = kv.second;
                ref.displayLabel = fname + " :: " + kv.second->key +
                                   " [" + std::to_string(kv.second->entries.size()) + "]";
                allStreams_.push_back(std::move(ref));
            }
        }
    }

    populatePluginList();
}

postProcessDialog::~postProcessDialog()
{
    cancelFlag_.store(true);
    if (worker_.joinable())
    {
        worker_.join();
    }
}

void postProcessDialog::populatePluginList()
{
    m_choicePlugin->Clear();
    for (const auto& lp : plugins_.plugins())
    {
        if (lp && lp->instance)
        {
            m_choicePlugin->Append(lp->instance->name());
        }
    }
    if (m_choicePlugin->GetCount() > 0)
    {
        m_choicePlugin->SetSelection(0);
        refreshSlotsForSelectedPlugin();
    }
    else
    {
        m_txtDescription->SetLabel("No plugins found in plugins/ directory.");
        m_btnRun->Enable(false);
    }
}

bool postProcessDialog::streamMatchesSlot(const packetStream& st, const pluginInputSlot& slot)
{
    if (!st.schema) return false;
    for (size_t i = 0; i < slot.requiredItemCount; ++i)
    {
        if (st.schema->lookupItem(static_cast<itemType>(slot.requiredItems[i])) < 0)
        {
            return false;
        }
    }
    return true;
}

void postProcessDialog::autoMatchSlots(taskPluginBase* plugin)
{
    slotAssignments_.clear();
    if (!plugin) return;

    size_t nSlots = plugin->inputSlotCount();
    std::vector<bool> used(allStreams_.size(), false);
    for (size_t i = 0; i < nSlots; ++i)
    {
        pluginInputSlot slot = plugin->inputSlot(i);
        int matched = -1;
        for (size_t s = 0; s < allStreams_.size(); ++s)
        {
            if (used[s]) continue;
            if (streamMatchesSlot(*allStreams_[s].stream, slot))
            {
                matched = static_cast<int>(s);
                used[s] = true;
                break;
            }
        }
        slotAssignments_[slot.slotName] = matched;
    }
}

void postProcessDialog::refreshSlotsForSelectedPlugin()
{
    int sel = m_choicePlugin->GetSelection();
    if (sel == wxNOT_FOUND || sel >= static_cast<int>(plugins_.plugins().size()))
    {
        return;
    }
    taskPluginBase* plugin = plugins_.plugins()[static_cast<size_t>(sel)]->instance;
    if (!plugin) return;

    m_txtDescription->SetLabel(plugin->description());
    m_txtParamsJson->SetValue(plugin->defaultParamsJson() ? plugin->defaultParamsJson() : "{}");

    autoMatchSlots(plugin);

    m_scrollSlots->Freeze();
    m_scrollSlots->DestroyChildren();
    slotRows_.clear();

    auto* grid = new wxFlexGridSizer(3, 4, 10);
    grid->AddGrowableCol(2, 1);

    wxFont hdrFont = m_scrollSlots->GetFont();
    hdrFont.MakeBold();

    auto* lblHdrSlot = new wxStaticText(m_scrollSlots, wxID_ANY, "Slot");
    auto* lblHdrReq = new wxStaticText(m_scrollSlots, wxID_ANY, "Required");
    auto* lblHdrStream = new wxStaticText(m_scrollSlots, wxID_ANY, "Assigned Packet Stream");
    lblHdrSlot->SetFont(hdrFont);
    lblHdrReq->SetFont(hdrFont);
    lblHdrStream->SetFont(hdrFont);

    grid->Add(lblHdrSlot, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(lblHdrReq, 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(lblHdrStream, 1, wxALIGN_CENTER_VERTICAL | wxEXPAND);

    grid->Add(new wxStaticLine(m_scrollSlots, wxID_ANY), 0, wxEXPAND);
    grid->Add(new wxStaticLine(m_scrollSlots, wxID_ANY), 0, wxEXPAND);
    grid->Add(new wxStaticLine(m_scrollSlots, wxID_ANY), 1, wxEXPAND);

    size_t nSlots = plugin->inputSlotCount();
    bool hasOptional = false;
    for (size_t i = 0; i < nSlots; ++i)
    {
        pluginInputSlot slot = plugin->inputSlot(i);
        if (!slot.required) hasOptional = true;

        auto* lblSlot = new wxStaticText(m_scrollSlots, wxID_ANY, slot.slotName);
        auto* lblReq = new wxStaticText(m_scrollSlots, wxID_ANY, slot.required ? "Required" : "Optional");
        auto* choice = new wxChoice(m_scrollSlots, wxID_ANY);

        slotRowWidgets row;
        row.slotName = slot.slotName;
        row.required = slot.required;
        row.choice = choice;

        // First option is always unassign ("(None)")
        choice->Append("(None)");
        row.candidateStreamIndices.push_back(-1);

        int assignedStreamIdx = slotAssignments_.count(slot.slotName) ? slotAssignments_[slot.slotName] : -1;
        int selectedChoiceIdx = 0;

        for (size_t s = 0; s < allStreams_.size(); ++s)
        {
            if (streamMatchesSlot(*allStreams_[s].stream, slot))
            {
                int choiceIdx = static_cast<int>(row.candidateStreamIndices.size());
                choice->Append(allStreams_[s].displayLabel);
                row.candidateStreamIndices.push_back(static_cast<int>(s));
                if (static_cast<int>(s) == assignedStreamIdx)
                {
                    selectedChoiceIdx = choiceIdx;
                }
            }
        }

        choice->SetSelection(selectedChoiceIdx);
        slotAssignments_[slot.slotName] = row.candidateStreamIndices[static_cast<size_t>(selectedChoiceIdx)];

        size_t rowIdx = slotRows_.size();
        choice->Bind(wxEVT_CHOICE, [this, rowIdx](wxCommandEvent&)
        {
            if (rowIdx >= slotRows_.size()) return;
            const auto& r = slotRows_[rowIdx];
            int selIdx = r.choice ? r.choice->GetSelection() : 0;
            if (selIdx >= 0 && selIdx < static_cast<int>(r.candidateStreamIndices.size()))
            {
                slotAssignments_[r.slotName] = r.candidateStreamIndices[static_cast<size_t>(selIdx)];
            }
            else
            {
                slotAssignments_[r.slotName] = -1;
            }
        });

        slotRows_.push_back(std::move(row));

        grid->Add(lblSlot, 0, wxALIGN_CENTER_VERTICAL);
        grid->Add(lblReq, 0, wxALIGN_CENTER_VERTICAL);
        grid->Add(choice, 1, wxALIGN_CENTER_VERTICAL | wxEXPAND);
    }

    auto* outerSizer = new wxBoxSizer(wxVERTICAL);
    outerSizer->Add(grid, 0, wxALL | wxEXPAND, 6);
    m_scrollSlots->SetSizer(outerSizer);
    m_scrollSlots->FitInside();
    m_scrollSlots->Layout();
    m_scrollSlots->Thaw();

    m_btnClearOptional->Enable(hasOptional);
}

void postProcessDialog::onPluginSelected(wxCommandEvent& event)
{
    (void)event;
    refreshSlotsForSelectedPlugin();
}

void postProcessDialog::onClearOptionalSlots(wxCommandEvent& event)
{
    (void)event;
    for (auto& row : slotRows_)
    {
        if (!row.required)
        {
            slotAssignments_[row.slotName] = -1;
            if (row.choice && row.choice->GetCount() > 0)
            {
                row.choice->SetSelection(0);
            }
        }
    }
}

void postProcessDialog::computeAssignedOverlapTimeRange(double& outMin, double& outMax, bool& outValid) const
{
    outMin = std::numeric_limits<double>::lowest();
    outMax = std::numeric_limits<double>::max();
    outValid = false;

    for (const auto& kv : slotAssignments_)
    {
        if (kv.second < 0 || kv.second >= static_cast<int>(allStreams_.size())) continue;
        const auto& st = allStreams_[static_cast<size_t>(kv.second)].stream;
        if (!st || st->entries.empty()) continue;

        double sMin = std::numeric_limits<double>::max();
        double sMax = std::numeric_limits<double>::lowest();
        bool any = false;
        for (const auto& e : st->entries)
        {
            if (e.hasSyncedTime)
            {
                sMin = std::min(sMin, e.syncedTime);
                sMax = std::max(sMax, e.syncedTime);
                any = true;
            }
        }
        if (any)
        {
            outMin = std::max(outMin, sMin);
            outMax = std::min(outMax, sMax);
            outValid = true;
        }
    }
    if (outValid && outMax < outMin)
    {
        outValid = false;
    }
}

bool postProcessDialog::showInteractiveParamDialog(taskPluginBase* plugin)
{
    if (!plugin) return true;

    json params = json::object();
    try
    {
        std::string curText = m_txtParamsJson->GetValue().ToStdString();
        if (!curText.empty()) params = json::parse(curText, nullptr, true, true);
    }
    catch (...)
    {
    }

    // 1. Comparison plugins: Time Range Selection dialog
    if (params.contains("useTimeRange") && params.contains("timeStart") && params.contains("timeEnd"))
    {
        double ovMin = 0.0, ovMax = 0.0;
        bool hasOv = false;
        computeAssignedOverlapTimeRange(ovMin, ovMax, hasOv);

        double curStart = params.value("timeStart", 0.0);
        double curEnd = params.value("timeEnd", 0.0);
        if (hasOv && curStart == 0.0 && curEnd == 0.0)
        {
            curStart = ovMin;
            curEnd = ovMax;
        }

        wxDialog dlg(this, wxID_ANY, std::string(plugin->name()) + " — Time Range Settings",
                     wxDefaultPosition, wxSize(420, 290), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
        wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

        if (hasOv)
        {
            char hint[128];
            std::snprintf(hint, sizeof(hint), "Detected overlap range: %.3f .. %.3f s", ovMin, ovMax);
            root->Add(new wxStaticText(&dlg, wxID_ANY, hint), 0, wxALL, 8);
        }

        wxCheckBox* chkRange = new wxCheckBox(&dlg, wxID_ANY, "Restrict comparison to selected time range");
        chkRange->SetValue(params.value("useTimeRange", hasOv));
        root->Add(chkRange, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

        wxFlexGridSizer* fg = new wxFlexGridSizer(2, 6, 8);
        fg->AddGrowableCol(1, 1);

        char b0[64], b1[64], b2[64], b3[64];
        std::snprintf(b0, sizeof(b0), "%.3f", curStart);
        std::snprintf(b1, sizeof(b1), "%.3f", curEnd);
        std::snprintf(b2, sizeof(b2), "%.6f", params.value("timeOffsetTarget", 0.0));
        std::snprintf(b3, sizeof(b3), "%.4f", params.value("maxTimeDiffSec", 0.1));

        fg->Add(new wxStaticText(&dlg, wxID_ANY, "Start Time [s]:"), 0, wxALIGN_CENTER_VERTICAL);
        wxTextCtrl* txtStart = new wxTextCtrl(&dlg, wxID_ANY, b0);
        fg->Add(txtStart, 1, wxEXPAND);

        fg->Add(new wxStaticText(&dlg, wxID_ANY, "End Time [s]:"), 0, wxALIGN_CENTER_VERTICAL);
        wxTextCtrl* txtEnd = new wxTextCtrl(&dlg, wxID_ANY, b1);
        fg->Add(txtEnd, 1, wxEXPAND);

        fg->Add(new wxStaticText(&dlg, wxID_ANY, "Target Time Offset [s]:"), 0, wxALIGN_CENTER_VERTICAL);
        wxTextCtrl* txtOff = new wxTextCtrl(&dlg, wxID_ANY, b2);
        fg->Add(txtOff, 1, wxEXPAND);

        fg->Add(new wxStaticText(&dlg, wxID_ANY, "Max Time Diff [s]:"), 0, wxALIGN_CENTER_VERTICAL);
        wxTextCtrl* txtMaxDt = new wxTextCtrl(&dlg, wxID_ANY, b3);
        fg->Add(txtMaxDt, 1, wxEXPAND);

        root->Add(fg, 0, wxALL | wxEXPAND, 8);

        wxCheckBox* chkPlot = new wxCheckBox(&dlg, wxID_ANY, "Generate Result Plots");
        chkPlot->SetValue(params.value("generatePlot", true));
        root->Add(chkPlot, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

        wxStdDialogButtonSizer* btns = new wxStdDialogButtonSizer();
        btns->AddButton(new wxButton(&dlg, wxID_OK));
        btns->AddButton(new wxButton(&dlg, wxID_CANCEL));
        btns->Realize();
        root->Add(btns, 0, wxALL | wxEXPAND, 8);

        dlg.SetSizerAndFit(root);
        dlg.Centre(wxBOTH);

        if (dlg.ShowModal() != wxID_OK) return false;

        double vStart = curStart, vEnd = curEnd, vOff = 0.0, vMaxDt = 0.1;
        txtStart->GetValue().ToDouble(&vStart);
        txtEnd->GetValue().ToDouble(&vEnd);
        txtOff->GetValue().ToDouble(&vOff);
        txtMaxDt->GetValue().ToDouble(&vMaxDt);

        params["useTimeRange"] = chkRange->IsChecked();
        params["timeStart"] = vStart;
        params["timeEnd"] = vEnd;
        params["timeOffsetTarget"] = vOff;
        params["maxTimeDiffSec"] = vMaxDt;
        params["generatePlot"] = chkPlot->IsChecked();
        m_txtParamsJson->SetValue(params.dump(2));
        return true;
    }

    // 2. insReproj: Lever Arm input dialog
    if (params.contains("leverArmX") && params.contains("leverArmY") && params.contains("leverArmZ"))
    {
        wxDialog dlg(this, wxID_ANY, "insReproj — Lever Arm Settings",
                     wxDefaultPosition, wxSize(380, 240), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
        wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

        root->Add(new wxStaticText(&dlg, wxID_ANY, "Body-frame Lever Arm from INS to target point [m]:"), 0, wxALL, 8);
        wxFlexGridSizer* fg = new wxFlexGridSizer(2, 6, 8);
        fg->AddGrowableCol(1, 1);

        char bx[64], by[64], bz[64];
        std::snprintf(bx, sizeof(bx), "%.4f", params.value("leverArmX", 0.0));
        std::snprintf(by, sizeof(by), "%.4f", params.value("leverArmY", 0.0));
        std::snprintf(bz, sizeof(bz), "%.4f", params.value("leverArmZ", 0.0));

        fg->Add(new wxStaticText(&dlg, wxID_ANY, "Lever Arm X [m]:"), 0, wxALIGN_CENTER_VERTICAL);
        wxTextCtrl* txtX = new wxTextCtrl(&dlg, wxID_ANY, bx);
        fg->Add(txtX, 1, wxEXPAND);

        fg->Add(new wxStaticText(&dlg, wxID_ANY, "Lever Arm Y [m]:"), 0, wxALIGN_CENTER_VERTICAL);
        wxTextCtrl* txtY = new wxTextCtrl(&dlg, wxID_ANY, by);
        fg->Add(txtY, 1, wxEXPAND);

        fg->Add(new wxStaticText(&dlg, wxID_ANY, "Lever Arm Z [m]:"), 0, wxALIGN_CENTER_VERTICAL);
        wxTextCtrl* txtZ = new wxTextCtrl(&dlg, wxID_ANY, bz);
        fg->Add(txtZ, 1, wxEXPAND);

        root->Add(fg, 0, wxALL | wxEXPAND, 8);

        wxCheckBox* chkPlot = new wxCheckBox(&dlg, wxID_ANY, "Generate Result Plots");
        chkPlot->SetValue(params.value("generatePlot", true));
        root->Add(chkPlot, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

        wxStdDialogButtonSizer* btns = new wxStdDialogButtonSizer();
        btns->AddButton(new wxButton(&dlg, wxID_OK));
        btns->AddButton(new wxButton(&dlg, wxID_CANCEL));
        btns->Realize();
        root->Add(btns, 0, wxALL | wxEXPAND, 8);

        dlg.SetSizerAndFit(root);
        dlg.Centre(wxBOTH);

        if (dlg.ShowModal() != wxID_OK) return false;

        double lx = 0.0, ly = 0.0, lz = 0.0;
        txtX->GetValue().ToDouble(&lx);
        txtY->GetValue().ToDouble(&ly);
        txtZ->GetValue().ToDouble(&lz);

        params["leverArmX"] = lx;
        params["leverArmY"] = ly;
        params["leverArmZ"] = lz;
        params["generatePlot"] = chkPlot->IsChecked();
        m_txtParamsJson->SetValue(params.dump(2));
        return true;
    }

    // 3. imuCor: Calibration JSON file picker dialog
    if (params.contains("tempCalibJson") || params.contains("scaleCalibJson"))
    {
        wxDialog dlg(this, wxID_ANY, "imuCor — Calibration Files",
                     wxDefaultPosition, wxSize(520, 230), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
        wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

        wxFlexGridSizer* fg = new wxFlexGridSizer(3, 6, 6);
        fg->AddGrowableCol(1, 1);

        fg->Add(new wxStaticText(&dlg, wxID_ANY, "Temp Calib JSON:"), 0, wxALIGN_CENTER_VERTICAL);
        wxTextCtrl* txtTemp = new wxTextCtrl(&dlg, wxID_ANY, params.value("tempCalibJson", ""));
        wxButton* btnTemp = new wxButton(&dlg, wxID_ANY, "Browse...");
        fg->Add(txtTemp, 1, wxEXPAND);
        fg->Add(btnTemp, 0);

        fg->Add(new wxStaticText(&dlg, wxID_ANY, "Scale Calib JSON:"), 0, wxALIGN_CENTER_VERTICAL);
        wxTextCtrl* txtScale = new wxTextCtrl(&dlg, wxID_ANY, params.value("scaleCalibJson", ""));
        wxButton* btnScale = new wxButton(&dlg, wxID_ANY, "Browse...");
        fg->Add(txtScale, 1, wxEXPAND);
        fg->Add(btnScale, 0);

        root->Add(fg, 0, wxALL | wxEXPAND, 10);

        wxCheckBox* chkDcm = new wxCheckBox(&dlg, wxID_ANY, "Apply imu2body DCM");
        chkDcm->SetValue(params.value("applyDcm", true));
        root->Add(chkDcm, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

        wxCheckBox* chkPlot = new wxCheckBox(&dlg, wxID_ANY, "Generate Result Plots");
        chkPlot->SetValue(params.value("generatePlot", true));
        root->Add(chkPlot, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

        wxStdDialogButtonSizer* btns = new wxStdDialogButtonSizer();
        btns->AddButton(new wxButton(&dlg, wxID_OK));
        btns->AddButton(new wxButton(&dlg, wxID_CANCEL));
        btns->Realize();
        root->Add(btns, 0, wxALL | wxEXPAND, 8);

        btnTemp->Bind(wxEVT_BUTTON, [&](wxCommandEvent&)
        {
            wxFileDialog fd(&dlg, "Select Temp Calibration JSON", wxEmptyString, wxEmptyString,
                            "JSON files (*.json)|*.json|All files (*.*)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
            if (fd.ShowModal() == wxID_OK) txtTemp->SetValue(fd.GetPath());
        });
        btnScale->Bind(wxEVT_BUTTON, [&](wxCommandEvent&)
        {
            wxFileDialog fd(&dlg, "Select Scale Calibration JSON", wxEmptyString, wxEmptyString,
                            "JSON files (*.json)|*.json|All files (*.*)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
            if (fd.ShowModal() == wxID_OK) txtScale->SetValue(fd.GetPath());
        });

        dlg.SetSizerAndFit(root);
        dlg.Centre(wxBOTH);

        if (dlg.ShowModal() != wxID_OK) return false;

        params["tempCalibJson"] = txtTemp->GetValue().ToStdString();
        params["scaleCalibJson"] = txtScale->GetValue().ToStdString();
        params["applyDcm"] = chkDcm->IsChecked();
        params["generatePlot"] = chkPlot->IsChecked();
        m_txtParamsJson->SetValue(params.dump(2));
        return true;
    }

    return true;
}

void postProcessDialog::onConfigureParams(wxCommandEvent& event)
{
    (void)event;
    int sel = m_choicePlugin->GetSelection();
    if (sel == wxNOT_FOUND || sel >= static_cast<int>(plugins_.plugins().size())) return;
    taskPluginBase* plugin = plugins_.plugins()[static_cast<size_t>(sel)]->instance;
    showInteractiveParamDialog(plugin);
}

void postProcessDialog::onRunPlugin(wxCommandEvent& event)
{
    (void)event;
    if (running_.load()) return;

    int sel = m_choicePlugin->GetSelection();
    if (sel == wxNOT_FOUND || sel >= static_cast<int>(plugins_.plugins().size())) return;
    taskPluginBase* plugin = plugins_.plugins()[static_cast<size_t>(sel)]->instance;
    if (!plugin) return;

    std::unordered_map<std::string, streamRef> bound;
    for (size_t i = 0; i < plugin->inputSlotCount(); ++i)
    {
        pluginInputSlot slot = plugin->inputSlot(i);
        int assigned = slotAssignments_.count(slot.slotName) ? slotAssignments_[slot.slotName] : -1;
        if (assigned >= 0 && assigned < static_cast<int>(allStreams_.size()))
        {
            bound[slot.slotName] = allStreams_[static_cast<size_t>(assigned)];
        }
        else if (slot.required)
        {
            wxMessageBox(std::string("Required slot '") + slot.slotName + "' is not assigned.",
                         "Missing Input", wxOK | wxICON_WARNING, this);
            return;
        }
    }

    // Prompt interactive configuration dialog (Time Range / Lever Arm / Calibration files) before run
    if (!showInteractiveParamDialog(plugin))
    {
        return;
    }

    std::string params = m_txtParamsJson->GetValue().ToStdString();
    m_txtLog->Clear();
    m_gaugeProgress->SetValue(0);
    m_btnRun->Enable(false);
    m_btnCancel->Enable(true);
    running_.store(true);
    cancelFlag_.store(false);

    if (worker_.joinable()) worker_.join();
    worker_ = std::thread([this, plugin, bound = std::move(bound), params]()
    {
        dialogHostContext ctx(
            bound,
            cancelFlag_,
            [this](int64_t pos, int64_t total)
            {
                int pct = (total > 0) ? static_cast<int>((pos * 100) / total) : 0;
                pct = std::max(0, std::min(100, pct));
                CallAfter([this, pct]() { m_gaugeProgress->SetValue(pct); });
            },
            [this](int level, const std::string& msg)
            {
                const char* prefix = (level >= 2) ? "[ERR] " : (level == 1 ? "[WARN] " : "[INFO] ");
                std::string line = std::string(prefix) + msg + "\n";
                CallAfter([this, line]() { m_txtLog->AppendText(line); });
            },
            [this](const std::string& path)
            {
                CallAfter([this, path]()
                {
                    if (onAddOutputFile_) onAddOutputFile_(path);
                });
            },
            [this](const std::string& plotJson)
            {
                CallAfter([this, plotJson]()
                {
                    if (onAddPlotJson_) onAddPlotJson_(plotJson);
                });
            });

        int rc = plugin->run(&ctx, params.c_str());
        CallAfter([this, rc]()
        {
            running_.store(false);
            m_btnRun->Enable(true);
            m_btnCancel->Enable(false);
            m_gaugeProgress->SetValue(rc == 0 ? 100 : 0);
            m_txtLog->AppendText(rc == 0 ? "\n[DONE] Plugin finished successfully.\n"
                                         : "\n[DONE] Plugin finished with code " + std::to_string(rc) + ".\n");
        });
    });
}

void postProcessDialog::onCancelPlugin(wxCommandEvent& event)
{
    (void)event;
    cancelFlag_.store(true);
}

void postProcessDialog::onCloseDialog(wxCommandEvent& event)
{
    (void)event;
    if (running_.load())
    {
        cancelFlag_.store(true);
        if (worker_.joinable()) worker_.join();
    }
    EndModal(wxID_OK);
}
