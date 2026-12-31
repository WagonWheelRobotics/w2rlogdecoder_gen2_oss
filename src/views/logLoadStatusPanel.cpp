#include "logLoadStatusPanel.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <sstream>

#include <wx/settings.h>
#include <wx/sizer.h>

namespace fs = std::filesystem;

logLoadStatusPanel::logLoadStatusPanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY),
      lblPhase_(nullptr),
      lblDetail_(nullptr),
      gaugeProgress_(nullptr),
      btnCancel_(nullptr),
      txtLog_(nullptr)
{
    SetDoubleBuffered(true);
    SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
    auto* root = new wxBoxSizer(wxVERTICAL);

    auto* topRow = new wxBoxSizer(wxHORIZONTAL);
    lblPhase_ = new wxStaticText(this, wxID_ANY, "Preparing log import...");
    wxFont boldFont = lblPhase_->GetFont();
    boldFont.MakeBold();
    lblPhase_->SetFont(boldFont);
    topRow->Add(lblPhase_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);

    btnCancel_ = new wxButton(this, wxID_ANY, "Cancel");
    topRow->Add(btnCancel_, 0, wxALIGN_CENTER_VERTICAL);
    root->Add(topRow, 0, wxALL | wxEXPAND, 8);

    gaugeProgress_ = new wxGauge(this, wxID_ANY, 100);
    root->Add(gaugeProgress_, 0, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 8);

    lblDetail_ = new wxStaticText(this, wxID_ANY, "0 / 0 B (0%)");
    root->Add(lblDetail_, 0, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 8);

    txtLog_ = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                             wxTE_MULTILINE | wxTE_READONLY | wxHSCROLL);
    txtLog_->SetFont(wxFont(9, wxFONTFAMILY_TELETYPE, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL));
    root->Add(txtLog_, 1, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 8);

    SetSizer(root);

    btnCancel_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
    {
        btnCancel_->Enable(false);
        lblPhase_->SetLabel("Cancelling...");
        if (onCancel_)
        {
            onCancel_();
        }
    });
}

void logLoadStatusPanel::setOnCancel(std::function<void()> cb)
{
    onCancel_ = std::move(cb);
}

std::string logLoadStatusPanel::formatBytes(uint64_t bytes)
{
    char buf[64];
    if (bytes >= 1024ULL * 1024ULL * 1024ULL)
    {
        std::snprintf(buf, sizeof(buf), "%.2f GB (%llu B)",
                      static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0),
                      static_cast<unsigned long long>(bytes));
    }
    else if (bytes >= 1024ULL * 1024ULL)
    {
        std::snprintf(buf, sizeof(buf), "%.2f MB (%llu B)",
                      static_cast<double>(bytes) / (1024.0 * 1024.0),
                      static_cast<unsigned long long>(bytes));
    }
    else if (bytes >= 1024ULL)
    {
        std::snprintf(buf, sizeof(buf), "%.2f KB (%llu B)",
                      static_cast<double>(bytes) / 1024.0,
                      static_cast<unsigned long long>(bytes));
    }
    else
    {
        std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
    }
    return std::string(buf);
}

void logLoadStatusPanel::setPhaseText(const std::string& phase)
{
    lblPhase_->SetLabel(phase);
}

void logLoadStatusPanel::setDecodeProgress(uint64_t bytesDone, uint64_t totalBytes, int percent)
{
    int clamped = std::max(0, std::min(100, percent));
    gaugeProgress_->SetValue(clamped);
    char buf[160];
    std::snprintf(buf, sizeof(buf), "Decoded: %s / %s (%d%%)",
                  formatBytes(bytesDone).c_str(),
                  formatBytes(totalBytes).c_str(),
                  clamped);
    lblDetail_->SetLabel(buf);
}

void logLoadStatusPanel::setTimeSyncProgress(const std::string& message, int percent)
{
    int clamped = std::max(0, std::min(100, percent));
    gaugeProgress_->SetValue(clamped);
    lblDetail_->SetLabel(message);
    if (!message.empty())
    {
        appendLogLine("[TimeSync] " + message);
    }
}

void logLoadStatusPanel::appendLogLine(const std::string& line)
{
    txtLog_->AppendText(line + "\n");
}

void logLoadStatusPanel::showSummary(const std::vector<std::shared_ptr<logFileData>>& loadedLogs,
                                     const timeSyncGraph& syncGraph,
                                     bool cancelled)
{
    btnCancel_->Enable(false);
    if (cancelled)
    {
        lblPhase_->SetLabel("Log import cancelled.");
        lblDetail_->SetLabel("Cancelled by user.");
        appendLogLine("\n=== Import Cancelled ===");
        return;
    }

    lblPhase_->SetLabel("Log import completed (" + std::to_string(loadedLogs.size()) + " file(s))");
    gaugeProgress_->SetValue(100);
    lblDetail_->SetLabel("Done.");

    std::ostringstream oss;
    oss << "\n========================================================================\n"
        << "  IMPORT & TIME SYNCHRONIZATION SUMMARY\n"
        << "========================================================================\n";

    size_t totalSyncedStreams = 0;
    size_t totalUnsyncedStreams = 0;
    size_t totalPacketsAll = 0;

    for (const auto& log : loadedLogs)
    {
        if (!log) continue;
        uint64_t totalSize = static_cast<uint64_t>(log->file().size());
        uint64_t decodedB = log->decodedBytes();
        uint64_t unusedB = log->unusedBytes();
        double decodedPct = (totalSize > 0) ? (100.0 * static_cast<double>(decodedB) / static_cast<double>(totalSize)) : 0.0;
        double unusedPct = (totalSize > 0) ? (100.0 * static_cast<double>(unusedB) / static_cast<double>(totalSize)) : 0.0;

        size_t filePkts = 0;
        for (const auto& kv : log->streams())
        {
            if (kv.second) filePkts += kv.second->entries.size();
        }
        totalPacketsAll += filePkts;

        oss << "\n[File] " << log->filePath() << "\n"
            << "  File Size     : " << formatBytes(totalSize) << "\n"
            << "  Decoded Bytes : " << formatBytes(decodedB) << " (" << std::fixed << std::setprecision(2) << decodedPct << "%)\n"
            << "  Unused Bytes  : " << formatBytes(unusedB) << " (" << std::fixed << std::setprecision(2) << unusedPct << "%)\n"
            << "  Streams/Pkts  : " << log->streams().size() << " stream(s), " << filePkts << " packet(s)\n\n"
            << "  Packet Stream                                 Count      Time Sync Status\n"
            << "  ----------------------------------------------------------------------\n";

        for (const auto& kv : log->streams())
        {
            const auto& st = kv.second;
            if (!st) continue;

            size_t syncedCount = 0;
            for (const auto& e : st->entries)
            {
                if (e.hasSyncedTime) ++syncedCount;
            }
            bool isSynced = (syncedCount > 0 && st->syncedTimeDomain == syncGraph.targetDomain());
            if (isSynced)
            {
                ++totalSyncedStreams;
            }
            else
            {
                ++totalUnsyncedStreams;
            }

            std::string statusStr;
            if (isSynced)
            {
                statusStr = "SYNCED -> " + st->syncedTimeDomain +
                            " (" + std::to_string(syncedCount) + "/" + std::to_string(st->entries.size()) + ")";
            }
            else if (!st->nativeTimeDomain.empty())
            {
                statusStr = "UNSYNCED (native: " + st->nativeTimeDomain + ")";
            }
            else if (!st->schema)
            {
                statusStr = "UNSYNCED (no schema)";
            }
            else
            {
                statusStr = "UNSYNCED (no time field)";
            }

            char line[256];
            std::snprintf(line, sizeof(line), "  %-44.44s %8zu    %s\n",
                          st->key.c_str(), st->entries.size(), statusStr.c_str());
            oss << line;
        }
    }

    oss << "\n------------------------------------------------------------------------\n"
        << "[Time Synchronization]\n"
        << "  Target Domain : " << syncGraph.targetDomain() << "\n"
        << "  Synced Streams: " << totalSyncedStreams << " / " << (totalSyncedStreams + totalUnsyncedStreams)
        << "  (Unsynced: " << totalUnsyncedStreams << ")\n"
        << "  Total Packets : " << totalPacketsAll << "\n"
        << "  Sync Edges    : " << syncGraph.edges().size() << "\n";

    for (const auto& e : syncGraph.edges())
    {
        double outlierPct = (e.sampleCount > 0)
                                ? (100.0 * static_cast<double>(e.outlierCount) / static_cast<double>(e.sampleCount))
                                : 0.0;
        char ebuf[256];
        std::snprintf(ebuf, sizeof(ebuf),
                      "    - %s -> %s [%s] (%s): samples=%zu, inliers=%zu, outliers=%zu (%.2f%%)\n",
                      e.localDomain.c_str(), e.globalDomain.c_str(), e.packetKey.c_str(),
                      e.enabled ? "ON" : "OFF",
                      e.sampleCount, e.inlierCount, e.outlierCount, outlierPct);
        oss << ebuf;
    }

    oss << "========================================================================\n";
    txtLog_->AppendText(oss.str());
}
