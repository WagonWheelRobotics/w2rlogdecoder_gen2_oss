#include "mainFrame.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <sstream>

#include <Eigen/Core>
#include <nlohmann/json.hpp>

#include <wx/aboutdlg.h>
#include <wx/button.h>
#include <wx/filedlg.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stdpaths.h>
#include <wx/version.h>
#include <wx/webrequest.h>

#include "decoders/mpx.h"
#include "userStorage.h"
#include "views/addLogDialog.h"
#include "views/mapTrackDialog.h"
#include "views/postProcessDialog.h"
#include "views/timeSyncDialog.h"

namespace fs = std::filesystem;

class detachedViewFrame : public wxFrame
{
public:
    detachedViewFrame(mainFrame* owner, wxWindow* content, const wxString& title)
        : wxFrame(owner, wxID_ANY, title, wxDefaultPosition, wxSize(900, 600),
                  wxDEFAULT_FRAME_STYLE | wxFRAME_FLOAT_ON_PARENT),
          owner_(owner),
          content_(content),
          title_(title),
          redocking_(false)
    {
        wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

        wxBoxSizer* topBar = new wxBoxSizer(wxHORIZONTAL);
        wxButton* btnDock = new wxButton(this, wxID_ANY, "Dock Back to MDI Workspace");
        topBar->Add(btnDock, 0, wxALL, 4);
        root->Add(topBar, 0, wxEXPAND);

        content_->Reparent(this);
        content_->Show(true);
        root->Add(content_, 1, wxEXPAND);

        SetSizer(root);
        Layout();

        btnDock->Bind(wxEVT_BUTTON, [this](wxCommandEvent&)
        {
            if (owner_)
            {
                owner_->redockExternalFrame(this);
            }
        });

        Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& ev)
        {
            if (!redocking_ && owner_)
            {
                owner_->notifyExternalFrameClosed(this, content_);
            }
            ev.Skip();
        });
    }

    wxWindow* releaseContent(wxWindow* newParent)
    {
        redocking_ = true;
        wxWindow* c = content_;
        content_ = nullptr;
        if (c)
        {
            GetSizer()->Detach(c);
            c->Reparent(newParent);
        }
        return c;
    }

    wxWindow* content() const { return content_; }
    const wxString& viewTitle() const { return title_; }

private:
    mainFrame* owner_;
    wxWindow* content_;
    wxString title_;
    bool redocking_;
};

// =========================================================================

mainFrame::mainFrame(wxWindow* parent)
    : mainFrameBase(parent),
      treePanel_(nullptr),
      workspace_(nullptr),
      mapPanel_(nullptr),
      activeLoadStatusPanel_(nullptr),
      loadRunning_(false),
      loadCancelFlag_(false)
{
    userStorage::ensureDirectories();

    auiManager_.SetManagedWindow(this);

    treePanel_ = new projectTreePanel(this);
    treePanel_->setOnOpenStream([this](std::shared_ptr<logFileData> log, std::shared_ptr<packetStream> st)
    {
        openStreamTable(std::move(log), std::move(st));
    });
    treePanel_->setOnAddToMap([this](std::shared_ptr<logFileData> log, std::shared_ptr<packetStream> st)
    {
        if (!log || !st) return;
        mapTrackDialog dlg(this, *st);
        if (dlg.ShowModal() != wxID_OK)
        {
            return;
        }
        mapTrackOptions opts = dlg.options();
        ensureMapView();
        if (mapPanel_)
        {
            if (!mapPanel_->addTrackFromStream(log, st, opts))
            {
                wxMessageBox("No valid position points matched the selected filter/options.",
                             "Add Track to Map", wxOK | wxICON_INFORMATION, this);
            }
        }
    });
    treePanel_->setOnRemoveLog([this](size_t idx)
    {
        if (idx < logs_.size())
        {
            auto removedLog = logs_[idx];
            // Close any MDI child tables associated with the removed log
            auto mdiCopy = workspace_->children();
            for (auto* child : mdiCopy)
            {
                if (!child) continue;
                auto* tbl = dynamic_cast<packetGridPanel*>(child->content());
                if (tbl && tbl->log() == removedLog)
                {
                    workspace_->closeChild(child);
                }
            }
            // Close any detached external windows associated with the removed log
            auto framesCopy = detachedFrames_;
            for (auto* df : framesCopy)
            {
                if (!df) continue;
                auto* tbl = dynamic_cast<packetGridPanel*>(df->content());
                if (tbl && tbl->log() == removedLog)
                {
                    df->Close(true);
                }
            }
            logs_.erase(logs_.begin() + static_cast<ptrdiff_t>(idx));
            recalculateTimeSync();
            treePanel_->rebuild(logs_);
            SetStatusText("Removed log file", 0);
        }
    });

    workspace_ = new mdiWorkspacePanel(this);
    workspace_->setOnChildClosing([this](wxWindow* content)
    {
        unregisterContentWindow(content);
    });
    workspace_->setOnDetachRequested([this](mdiChildWindow* child)
    {
        detachMdiChild(child);
    });

    // Update menu labels for MDI layout actions
    if (m_menuItemTileRight)  m_menuItemTileRight->SetItemLabel("Tile MDI Windows Vertically");
    if (m_menuItemTileBottom) m_menuItemTileBottom->SetItemLabel("Tile MDI Windows Horizontally");
    if (m_menuItemDetachTab)  m_menuItemDetachTab->SetItemLabel("Detach Active Window to External Frame");
    if (m_menuItemDockAll)    m_menuItemDockAll->SetItemLabel("Dock All External Windows to MDI");
    if (m_menuView)
    {
        wxMenuItem* itemCascade = m_menuView->Append(wxID_ANY, "Cascade MDI Windows");
        m_menuView->Bind(wxEVT_COMMAND_MENU_SELECTED, [this](wxCommandEvent&)
        {
            workspace_->cascadeChildren();
        }, itemCascade->GetId());
    }

    auiManager_.AddPane(treePanel_, wxAuiPaneInfo()
                                        .Name("projectTree")
                                        .Caption("Project Explorer")
                                        .Left()
                                        .BestSize(300, -1)
                                        .CloseButton(false));
    auiManager_.AddPane(workspace_, wxAuiPaneInfo()
                                        .Name("workspace")
                                        .CenterPane()
                                        .PaneBorder(false));
    auiManager_.Update();

    loadDefinitions();
    loadPlugins();
}

mainFrame::~mainFrame()
{
    loadCancelFlag_.store(true);
    if (loadWorker_.joinable())
    {
        loadWorker_.join();
    }
    auiManager_.UnInit();
}

void mainFrame::loadDefinitions()
{
    userStorage::ensureDirectories();
    schemaRegistry_.clear();
    std::vector<std::string> warnings;

    fs::path exeDir = fs::path(wxStandardPaths::Get().GetExecutablePath().ToStdString()).parent_path();
    fs::path defDir = exeDir / "definitions";
    if (!fs::exists(defDir))
    {
        defDir = fs::path("definitions");
    }

    // Load exe definitions first, overriding any same-named file from <Documents>/w2rlogdecoder/definitions
    schemaRegistry_.loadDirectoriesWithOverride(defDir.string(), userStorage::definitionsDir(), &warnings);
    SetStatusText("Loaded " + std::to_string(schemaRegistry_.packetCount()) + " packet definitions", 0);
}

void mainFrame::loadPlugins()
{
    std::vector<std::string> errors;
    fs::path exeDir = fs::path(wxStandardPaths::Get().GetExecutablePath().ToStdString()).parent_path();
    fs::path plugDir = exeDir / "plugins";
    if (!fs::exists(plugDir))
    {
        plugDir = fs::path("dist/plugins");
    }
    if (!fs::exists(plugDir))
    {
        plugDir = fs::path("plugins");
    }
    size_t n = pluginManager_.loadFromDirectory(plugDir.string(), &errors);
    SetStatusText("Plugins: " + std::to_string(n), 2);
}

void mainFrame::recalculateTimeSync()
{
    timeSyncGraph_.buildFromLogs(logs_);
    timeSyncGraph_.applyToLogs(logs_);
    for (auto* tbl : openTables_)
    {
        if (tbl) tbl->refreshView();
    }
    SetStatusText("Time sync: " + std::to_string(timeSyncGraph_.edges().size()) +
                      " edges -> " + timeSyncGraph_.targetDomain(),
                  1);
}

void mainFrame::addLogFiles(const std::vector<decodeRequest>& requests,
                            std::function<void()> onCompleted)
{
    if (requests.empty()) return;
    if (loadRunning_.load())
    {
        wxMessageBox("Another log import is already in progress. Please wait or cancel it first.",
                     "Import Busy", wxOK | wxICON_INFORMATION, this);
        return;
    }

    if (loadWorker_.joinable())
    {
        loadWorker_.join();
    }

    loadRunning_.store(true);
    loadCancelFlag_.store(false);

    auto* statusPanel = new logLoadStatusPanel(workspace_);
    activeLoadStatusPanel_ = statusPanel;
    mdiChildWindow* statusChild = workspace_->addChildWindow(statusPanel, "Log Import Progress", wxSize(760, 480));
    statusPanel->setOnCancel([this]()
    {
        loadCancelFlag_.store(true);
    });

    // Gather total file sizes upfront for accurate progress display
    std::vector<uint64_t> fileSizes(requests.size(), 0);
    uint64_t totalAllBytes = 0;
    for (size_t i = 0; i < requests.size(); ++i)
    {
        std::error_code ec;
        uint64_t sz = fs::file_size(requests[i].filePath, ec);
        if (!ec)
        {
            fileSizes[i] = sz;
            totalAllBytes += sz;
        }
        statusPanel->appendLogLine("Queued: " + requests[i].filePath);
    }
    statusPanel->setPhaseText("Decoding " + std::to_string(requests.size()) + " log file(s)...");
    statusPanel->setDecodeProgress(0, totalAllBytes, 0);
    SetStatusText("Decoding " + std::to_string(requests.size()) + " log file(s)...", 0);

    // Snapshot existing logs & timeSync settings for background processing
    std::vector<std::shared_ptr<logFileData>> existingLogs = logs_;
    nlohmann::json savedSyncJson = timeSyncGraph_.toJson();

    loadWorker_ = std::thread([this, requests, fileSizes, totalAllBytes, existingLogs, savedSyncJson,
                               statusPanel, statusChild, onCompleted = std::move(onCompleted)]() mutable
    {
        std::mutex progMtx;
        std::vector<uint64_t> perFileDone(requests.size(), 0);
        auto lastUiUpdate = std::chrono::steady_clock::now() - std::chrono::milliseconds(200);

        logDecoder decoder(schemaRegistry_);
        auto decoded = decoder.decodeFilesParallel(
            requests,
            &loadCancelFlag_,
            [&](size_t fileIdx, uint64_t done, uint64_t total)
            {
                (void)total;
                uint64_t sumDone = 0;
                bool shouldNotify = false;
                {
                    std::lock_guard<std::mutex> lk(progMtx);
                    if (fileIdx < perFileDone.size())
                    {
                        perFileDone[fileIdx] = done;
                    }
                    for (uint64_t v : perFileDone) sumDone += v;

                    auto now = std::chrono::steady_clock::now();
                    if (now - lastUiUpdate >= std::chrono::milliseconds(50) || sumDone >= totalAllBytes)
                    {
                        lastUiUpdate = now;
                        shouldNotify = true;
                    }
                }
                if (shouldNotify)
                {
                    int pct = (totalAllBytes > 0)
                                  ? static_cast<int>((sumDone * 100ULL) / totalAllBytes)
                                  : 100;
                    CallAfter([this, statusPanel, sumDone, totalAllBytes, pct]()
                    {
                        if (activeLoadStatusPanel_ == statusPanel)
                        {
                            statusPanel->setDecodeProgress(sumDone, totalAllBytes, pct);
                        }
                    });
                }
            });

        bool cancelled = loadCancelFlag_.load();
        std::vector<std::shared_ptr<logFileData>> newlyDecoded;
        if (!cancelled)
        {
            for (auto& d : decoded)
            {
                if (d) newlyDecoded.push_back(std::move(d));
            }
        }

        // Phase 2: Time synchronization on worker thread
        timeSyncGraph nextSyncGraph;
        nextSyncGraph.applyOverridesFromJson(savedSyncJson);

        if (!cancelled && !newlyDecoded.empty())
        {
            CallAfter([this, statusPanel]()
            {
                if (activeLoadStatusPanel_ == statusPanel)
                {
                    statusPanel->setPhaseText("Running time synchronization...");
                    statusPanel->setTimeSyncProgress("Detecting clock domains and fitting sync models...", 0);
                }
                SetStatusText("Running time synchronization...", 0);
            });

            std::vector<std::shared_ptr<logFileData>> combinedLogs = existingLogs;
            combinedLogs.insert(combinedLogs.end(), newlyDecoded.begin(), newlyDecoded.end());

            auto syncCb = [this, statusPanel](const std::string& msg, int pct)
            {
                CallAfter([this, statusPanel, msg, pct]()
                {
                    if (activeLoadStatusPanel_ == statusPanel)
                    {
                        statusPanel->setTimeSyncProgress(msg, pct);
                    }
                });
            };

            nextSyncGraph.buildFromLogs(combinedLogs, syncCb);
            nextSyncGraph.applyToLogs(combinedLogs, syncCb);
        }

        // Phase 3: Commit results back to UI thread
        CallAfter([this, statusPanel, statusChild,
                   newlyDecoded = std::move(newlyDecoded),
                   nextSyncGraph = std::move(nextSyncGraph),
                   cancelled,
                   onCompleted = std::move(onCompleted)]() mutable
        {
            loadRunning_.store(false);

            if (!cancelled && !newlyDecoded.empty())
            {
                for (auto& d : newlyDecoded)
                {
                    logs_.push_back(d);
                }
                timeSyncGraph_ = std::move(nextSyncGraph);
                treePanel_->rebuild(logs_);
                for (auto* tbl : openTables_)
                {
                    if (tbl) tbl->refreshView();
                }
                SetStatusText("Decoded " + std::to_string(newlyDecoded.size()) + " file(s)", 0);
                SetStatusText("Time sync: " + std::to_string(timeSyncGraph_.edges().size()) +
                                  " edges -> " + timeSyncGraph_.targetDomain(),
                              1);
            }
            else if (cancelled)
            {
                SetStatusText("Log import cancelled", 0);
            }
            else
            {
                SetStatusText("No log files decoded", 0);
            }

            if (activeLoadStatusPanel_ == statusPanel)
            {
                statusPanel->showSummary(newlyDecoded, timeSyncGraph_, cancelled);
                if (statusChild && workspace_->findChildByContent(statusPanel) == statusChild)
                {
                    statusChild->setTitle(cancelled ? "Log Import (Cancelled)" : "Log Import Summary");
                }
            }

            if (!cancelled && onCompleted)
            {
                onCompleted();
            }
        });
    });
}

void mainFrame::openStreamTable(std::shared_ptr<logFileData> log, std::shared_ptr<packetStream> stream)
{
    if (!log || !stream) return;

    auto* panel = new packetGridPanel(workspace_, log, stream);
    panel->setOnPlotNew([this](const std::vector<plotSeriesRequest>& reqs)
    {
        openNewPlot(reqs);
    });
    panel->setOnPlotAddToExisting([this](int idx, const std::vector<plotSeriesRequest>& reqs)
    {
        addSeriesToPlot(idx, reqs);
    });
    panel->setExistingPlotTitlesProvider([this]()
    {
        return existingPlotTitles();
    });

    openTables_.push_back(panel);
    std::string title = stream->schema ? stream->schema->name : stream->key;
    workspace_->addChildWindow(panel, title, wxSize(760, 480));
}

static plotSeries buildPlotSeriesFromRequest(const plotSeriesRequest& req)
{
    plotSeries s;
    s.label = req.yLabel;
    s.filePath = req.log ? req.log->filePath() : "";
    s.packetKey = req.stream ? req.stream->key : "";
    if (req.stream && req.stream->schema &&
        req.yColumnIndex >= 0 && req.yColumnIndex < static_cast<int>(req.stream->schema->columns.size()))
    {
        s.columnName = req.stream->schema->columns[static_cast<size_t>(req.yColumnIndex)].name;
    }
    s.x = req.xData;
    s.y = req.yData;
    return s;
}

void mainFrame::openNewPlot(const std::vector<plotSeriesRequest>& reqs)
{
    if (reqs.empty()) return;
    std::vector<plotSeries> list;
    list.reserve(reqs.size());
    for (const auto& r : reqs)
    {
        list.push_back(buildPlotSeriesFromRequest(r));
    }
    std::string title = (reqs.size() == 1)
                            ? reqs[0].yLabel
                            : (reqs[0].yLabel + " (+" + std::to_string(reqs.size() - 1) + ")");
    openPlotFromSpec(title, reqs[0].timeDomain, list);
}

void mainFrame::openPlotFromSpec(const std::string& title,
                                 const std::string& timeDomain,
                                 const std::vector<plotSeries>& seriesList)
{
    auto* plot = new plotPanel(workspace_, title, timeDomain, &timeSyncBroker_, &timeMask_);
    for (const auto& s : seriesList)
    {
        plot->addSeries(s);
    }
    if (seriesList.size() > 1)
    {
        plot->fitAll();
    }
    openPlots_.push_back(plot);
    workspace_->addChildWindow(plot, title, wxSize(720, 440));
}

void mainFrame::addSeriesToPlot(int plotIdx, const std::vector<plotSeriesRequest>& reqs)
{
    if (plotIdx < 0 || plotIdx >= static_cast<int>(openPlots_.size()))
    {
        return;
    }
    plotPanel* target = openPlots_[static_cast<size_t>(plotIdx)];
    if (!target) return;

    for (const auto& req : reqs)
    {
        target->addSeries(buildPlotSeriesFromRequest(req));
    }
}

std::vector<std::string> mainFrame::existingPlotTitles() const
{
    std::vector<std::string> titles;
    titles.reserve(openPlots_.size());
    for (const auto* p : openPlots_)
    {
        titles.push_back(p ? p->title() : "Plot");
    }
    return titles;
}

void mainFrame::ensureMapView()
{
    if (!mapPanel_)
    {
        mapPanel_ = new mapPanel(workspace_, &timeMask_);
        workspace_->addChildWindow(mapPanel_, "Map View", wxSize(760, 520));
    }
    else
    {
        mdiChildWindow* child = workspace_->findChildByContent(mapPanel_);
        if (child)
        {
            workspace_->activateChild(child);
        }
        else
        {
            wxWindow* top = wxGetTopLevelParent(mapPanel_);
            if (top) top->Raise();
        }
    }
}

void mainFrame::unregisterContentWindow(wxWindow* page)
{
    if (!page) return;
    openTables_.erase(std::remove(openTables_.begin(), openTables_.end(), page), openTables_.end());
    openPlots_.erase(std::remove(openPlots_.begin(), openPlots_.end(), page), openPlots_.end());
    if (page == mapPanel_)
    {
        mapPanel_->cancelAllRequests();
        mapPanel_ = nullptr;
    }
    if (page == activeLoadStatusPanel_)
    {
        activeLoadStatusPanel_ = nullptr;
    }
}

void mainFrame::detachMdiChild(mdiChildWindow* child)
{
    if (!child) return;
    wxString title = child->title();
    wxWindow* content = child->releaseContent(this);
    workspace_->removeChildWindow(child);
    child->Hide();
    workspace_->Refresh(false);
    CallAfter([child]()
    {
        if (child) child->Destroy();
    });

    if (content)
    {
        auto* frame = new detachedViewFrame(this, content, title);
        detachedFrames_.push_back(frame);
        frame->Show(true);
    }
}

void mainFrame::redockExternalFrame(detachedViewFrame* frame)
{
    if (!frame) return;
    wxString title = frame->viewTitle();
    wxWindow* content = frame->releaseContent(workspace_);
    detachedFrames_.erase(std::remove(detachedFrames_.begin(), detachedFrames_.end(), frame), detachedFrames_.end());
    if (content)
    {
        workspace_->addChildWindow(content, title);
    }
    frame->Destroy();
}

void mainFrame::notifyExternalFrameClosed(detachedViewFrame* frame, wxWindow* content)
{
    detachedFrames_.erase(std::remove(detachedFrames_.begin(), detachedFrames_.end(), frame), detachedFrames_.end());
    unregisterContentWindow(content);
}

void mainFrame::onMenuAddLog(wxCommandEvent& event)
{
    (void)event;
    addLogDialog dlg(this);
    if (dlg.ShowModal() == wxID_OK)
    {
        auto files = dlg.selectedFiles();
        uint32_t mask = dlg.decoderMask();
        std::vector<decodeRequest> reqs;
        for (const auto& f : files)
        {
            reqs.push_back({f, mask});
        }
        addLogFiles(reqs);
    }
}

void mainFrame::onMenuOpenProject(wxCommandEvent& event)
{
    (void)event;
    wxFileDialog dlg(this, "Open Project", wxEmptyString, wxEmptyString,
                     "Project JSON (*.json)|*.json", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;

    projectState state;
    if (!projectManager::loadFromFile(dlg.GetPath().ToStdString(), state))
    {
        wxMessageBox("Failed to load project file.", "Error", wxOK | wxICON_ERROR, this);
        return;
    }

    logs_.clear();
    if (!state.timeMaskPath.empty())
    {
        timeMask_.load(state.timeMaskPath);
    }
    timeSyncGraph_.applyOverridesFromJson(state.timeSync);

    std::vector<decodeRequest> reqs;
    for (const auto& f : state.files)
    {
        reqs.push_back({f.path, f.decoderMask});
    }

    auto plotsToRestore = state.plots;
    addLogFiles(reqs, [this, plotsToRestore = std::move(plotsToRestore)]()
    {
        // Restore plots once async decoding & time sync complete
        for (const auto& ps : plotsToRestore)
        {
            std::vector<plotSeries> restoredSeries;
            for (const auto& ss : ps.series)
            {
                for (const auto& log : logs_)
                {
                    if (log->filePath() != ss.file) continue;
                    auto st = log->findStream(ss.packetKey);
                    if (!st || !st->schema) continue;
                    int yCol = -1;
                    for (int c = 0; c < static_cast<int>(st->schema->columns.size()); ++c)
                    {
                        if (st->schema->columns[static_cast<size_t>(c)].name == ss.column)
                        {
                            yCol = c;
                            break;
                        }
                    }
                    if (yCol < 0) continue;

                    plotSeries s;
                    s.label = st->schema->name + "." + ss.column;
                    s.filePath = ss.file;
                    s.packetKey = ss.packetKey;
                    s.columnName = ss.column;
                    s.rightAxis = (ss.yAxis == "right");

                    const uint8_t* fileBuf = log->file().data();
                    decodedRow dr;
                    uint64_t total = st->totalRows();
                    for (uint64_t r = 0; r < total; ++r)
                    {
                        size_t pktIdx = 0;
                        int recIdx = 0;
                        if (!st->mapRowToPacket(r, pktIdx, recIdx)) continue;
                        const auto& e = st->entries[pktIdx];
                        if (!packetSchemaDecoder::decodeRow(*st->schema, fileBuf + e.fileOffset, e.length, recIdx, dr, false)) continue;
                        s.x.push_back(e.hasSyncedTime ? e.syncedTime : static_cast<double>(r));
                        s.y.push_back(dr.values[static_cast<size_t>(yCol)].number);
                    }
                    restoredSeries.push_back(std::move(s));
                }
            }
            if (!restoredSeries.empty())
            {
                openPlotFromSpec(ps.title, ps.timeDomain, restoredSeries);
                auto* p = openPlots_.back();
                p->setAutoSync(ps.autoSync);
                if (ps.hasXRange) p->setXRange(ps.xMin, ps.xMax, false);
                if (ps.hasYLeftRange) p->setYLeftRange(ps.yLeftMin, ps.yLeftMax);
            }
        }
    });
}

void mainFrame::onMenuSaveProject(wxCommandEvent& event)
{
    (void)event;
    wxFileDialog dlg(this, "Save Project", wxEmptyString, "project.json",
                     "Project JSON (*.json)|*.json", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;

    projectState state;
    for (const auto& log : logs_)
    {
        state.files.push_back({log->filePath(), log->decoderMask()});
    }
    state.timeMaskPath = timeMask_.filePath();
    state.timeSync = timeSyncGraph_.toJson();

    for (const auto* p : openPlots_)
    {
        if (!p) continue;
        projectPlotSpec ps;
        ps.title = p->title();
        ps.timeDomain = p->timeDomain();
        ps.autoSync = p->autoSync();
        ps.xMin = p->xMin();
        ps.xMax = p->xMax();
        ps.hasXRange = true;
        ps.yLeftMin = p->yLeftMin();
        ps.yLeftMax = p->yLeftMax();
        ps.hasYLeftRange = true;
        for (const auto& s : p->series())
        {
            ps.series.push_back({s.filePath, s.packetKey, s.columnName, s.rightAxis ? "right" : "left"});
        }
        state.plots.push_back(std::move(ps));
    }

    if (!projectManager::saveToFile(dlg.GetPath().ToStdString(), state))
    {
        wxMessageBox("Failed to save project file.", "Error", wxOK | wxICON_ERROR, this);
    }
    else
    {
        SetStatusText("Saved project: " + dlg.GetPath().ToStdString(), 0);
    }
}

void mainFrame::onMenuReloadDefs(wxCommandEvent& event)
{
    (void)event;
    loadDefinitions();

    // Rebind schema pointers on all loaded streams so no dangling pointers remain
    for (auto& log : logs_)
    {
        if (!log || !log->file().isOpen()) continue;
        const uint8_t* fileBuf = log->file().data();
        for (auto& kv : log->streams())
        {
            auto& st = kv.second;
            if (!st) continue;
            const packetDef* newSchema = schemaRegistry_.find(st->protocol, st->classId, st->packetId);
            st->schema = newSchema;
            if (newSchema && newSchema->hasRepeatBlocks())
            {
                for (auto& e : st->entries)
                {
                    e.repeatRows = static_cast<uint32_t>(
                        packetSchemaDecoder::countRepeatRows(*newSchema, fileBuf + e.fileOffset, e.length));
                }
            }
            else
            {
                for (auto& e : st->entries)
                {
                    e.repeatRows = 1;
                }
            }
            st->rebuildRowIndex();
        }
    }

    recalculateTimeSync();
    for (auto* tbl : openTables_)
    {
        if (tbl) tbl->reloadSchema();
    }
    treePanel_->rebuild(logs_);
}

void mainFrame::onMenuExit(wxCommandEvent& event)
{
    (void)event;
    Close(true);
}

void mainFrame::onMenuTimeSyncSettings(wxCommandEvent& event)
{
    (void)event;
    timeSyncDialog dlg(this, timeSyncGraph_, [this]()
    {
        timeSyncGraph_.applyToLogs(logs_);
        for (auto* tbl : openTables_)
        {
            if (tbl) tbl->refreshView();
        }
        SetStatusText("Time sync updated -> " + timeSyncGraph_.targetDomain(), 1);
    });
    if (dlg.ShowModal() == wxID_OK)
    {
        timeSyncGraph_.applyToLogs(logs_);
        for (auto* tbl : openTables_)
        {
            if (tbl) tbl->refreshView();
        }
    }
}

void mainFrame::onMenuAutoTimeSync(wxCommandEvent& event)
{
    timeSyncBroker_.setGlobalAutoSync(event.IsChecked());
    SetStatusText(event.IsChecked() ? "Auto Time Sync: ON" : "Auto Time Sync: OFF", 2);
}

void mainFrame::onMenuOpenMap(wxCommandEvent& event)
{
    (void)event;
    ensureMapView();
}

void mainFrame::onMenuTileRight(wxCommandEvent& event)
{
    (void)event;
    workspace_->tileChildrenVertical();
}

void mainFrame::onMenuTileBottom(wxCommandEvent& event)
{
    (void)event;
    workspace_->tileChildrenHorizontal();
}

void mainFrame::onMenuDetachTab(wxCommandEvent& event)
{
    (void)event;
    mdiChildWindow* active = workspace_->activeChild();
    if (active)
    {
        detachMdiChild(active);
    }
}

void mainFrame::onMenuDockAll(wxCommandEvent& event)
{
    (void)event;
    auto framesCopy = detachedFrames_;
    for (auto* df : framesCopy)
    {
        redockExternalFrame(df);
    }
}

void mainFrame::onMenuPostProcess(wxCommandEvent& event)
{
    (void)event;
    postProcessDialog dlg(
        this,
        pluginManager_,
        logs_,
        [this](const std::string& filePath)
        {
            SetStatusText("Plugin output: " + filePath, 0);
            std::string ext = fs::path(filePath).extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".w2" || ext == ".bin" || ext == ".log")
            {
                addLogFiles({{filePath, mpx::defaultMask()}});
            }
        },
        [this](const std::string& plotSpecJson)
        {
            try
            {
                auto j = nlohmann::json::parse(plotSpecJson);
                std::string title = j.value("title", "Plugin Result");
                std::string domain = j.value("timeDomain", "GPS");
                std::vector<plotSeries> list;
                if (j.contains("series") && j["series"].is_array())
                {
                    for (const auto& js : j["series"])
                    {
                        plotSeries s;
                        s.label = js.value("label", "series");
                        s.x = js.value("x", std::vector<double>{});
                        s.y = js.value("y", std::vector<double>{});
                        list.push_back(std::move(s));
                    }
                }
                if (!list.empty())
                {
                    openPlotFromSpec(title, domain, list);
                }
            }
            catch (...)
            {
            }
        });
    dlg.ShowModal();
}

void mainFrame::onMenuLoadTimeMask(wxCommandEvent& event)
{
    (void)event;
    wxFileDialog dlg(this, "Load Time Mask", wxEmptyString, wxEmptyString,
                     "JSON files (*.json)|*.json", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_OK)
    {
        int cnt = timeMask_.load(dlg.GetPath().ToStdString());
        SetStatusText("Loaded time mask (" + std::to_string(cnt) + " intervals)", 2);
        for (auto* p : openPlots_)
        {
            if (p) p->Refresh();
        }
        if (mapPanel_) mapPanel_->Refresh();
    }
}

void mainFrame::onMenuClearTimeMask(wxCommandEvent& event)
{
    (void)event;
    timeMask_.clear();
    SetStatusText("Time mask cleared", 2);
    for (auto* p : openPlots_)
    {
        if (p) p->Refresh();
    }
    if (mapPanel_) mapPanel_->Refresh();
}

void mainFrame::onMenuAbout(wxCommandEvent& event)
{
    (void)event;
    wxAboutDialogInfo info;
    info.SetName("w2rLogDecoder Gen2");
    info.SetVersion("2.0.0");

    std::ostringstream oss;
    oss << "Multi-protocol GPS / IMU / INS Binary Log Decoder & Analyzer\n"
        << "Built: " << __DATE__ << " " << __TIME__ << "\n";
#ifdef __GNUC__
    oss << "Compiler: GCC " << __GNUC__ << "." << __GNUC_MINOR__ << "." << __GNUC_PATCHLEVEL__ << " (C++17)\n";
#endif
    oss << "User Storage: " << userStorage::baseDir() << "\n"
        << "\nThird-Party Libraries:\n"
        << "  - wxWidgets: " << wxVERSION_NUM_DOT_STRING << " (" << wxGetLibraryVersionInfo().GetVersionString().ToStdString() << ")\n"
        << "  - nlohmann/json: " << NLOHMANN_JSON_VERSION_MAJOR << "." << NLOHMANN_JSON_VERSION_MINOR << "." << NLOHMANN_JSON_VERSION_PATCH << "\n"
        << "  - Eigen: " << EIGEN_WORLD_VERSION << "." << EIGEN_MAJOR_VERSION << "." << EIGEN_MINOR_VERSION << " (MPL2-only)\n";

    wxVersionInfo webVer = wxWebSession::GetDefault().GetLibraryVersionInfo();
    if (!webVer.GetName().empty())
    {
        oss << "  - Web Backend: " << webVer.GetVersionString().ToStdString() << "\n";
    }

    info.SetDescription(oss.str());
    wxAboutBox(info, this);
}
