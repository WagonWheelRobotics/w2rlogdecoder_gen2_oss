#ifndef MAIN_FRAME_H__
#define MAIN_FRAME_H__

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <wx/aui/aui.h>

#include "logDecoder.h"
#include "logdecoderGuiBase.h"
#include "packetRepository.h"
#include "pluginManager.h"
#include "projectManager.h"
#include "schema/packetSchema.h"
#include "time/timeMask.h"
#include "time/timeSyncGraph.h"
#include "views/logLoadStatusPanel.h"
#include "views/mapPanel.h"
#include "views/mdiWorkspacePanel.h"
#include "views/packetGridPanel.h"
#include "views/plotPanel.h"
#include "views/projectTreePanel.h"

class detachedViewFrame;

class mainFrame : public mainFrameBase
{
public:
    explicit mainFrame(wxWindow* parent);
    ~mainFrame() override;

    void addLogFiles(const std::vector<decodeRequest>& requests,
                     std::function<void()> onCompleted = nullptr);
    void openPlotFromSpec(const std::string& title,
                          const std::string& timeDomain,
                          const std::vector<plotSeries>& seriesList);

    void redockExternalFrame(detachedViewFrame* frame);
    void notifyExternalFrameClosed(detachedViewFrame* frame, wxWindow* content);

protected:
    void onMenuAddLog(wxCommandEvent& event) override;
    void onMenuOpenProject(wxCommandEvent& event) override;
    void onMenuSaveProject(wxCommandEvent& event) override;
    void onMenuReloadDefs(wxCommandEvent& event) override;
    void onMenuExit(wxCommandEvent& event) override;
    void onMenuTimeSyncSettings(wxCommandEvent& event) override;
    void onMenuAutoTimeSync(wxCommandEvent& event) override;
    void onMenuOpenMap(wxCommandEvent& event) override;
    void onMenuTileRight(wxCommandEvent& event) override;
    void onMenuTileBottom(wxCommandEvent& event) override;
    void onMenuDetachTab(wxCommandEvent& event) override;
    void onMenuDockAll(wxCommandEvent& event) override;
    void onMenuPostProcess(wxCommandEvent& event) override;
    void onMenuLoadTimeMask(wxCommandEvent& event) override;
    void onMenuClearTimeMask(wxCommandEvent& event) override;
    void onMenuAbout(wxCommandEvent& event) override;

private:
    void loadDefinitions();
    void loadPlugins();
    void recalculateTimeSync();
    void openStreamTable(std::shared_ptr<logFileData> log, std::shared_ptr<packetStream> stream);
    void openNewPlot(const std::vector<plotSeriesRequest>& reqs);
    void addSeriesToPlot(int plotIdx, const std::vector<plotSeriesRequest>& reqs);
    std::vector<std::string> existingPlotTitles() const;
    void ensureMapView();
    void detachMdiChild(mdiChildWindow* child);
    void unregisterContentWindow(wxWindow* page);

    wxAuiManager auiManager_;
    projectTreePanel* treePanel_;
    mdiWorkspacePanel* workspace_;
    mapPanel* mapPanel_;

    schemaRegistry schemaRegistry_;
    pluginManager pluginManager_;
    timeSyncGraph timeSyncGraph_;
    timeMask timeMask_;
    timeSyncBroker timeSyncBroker_;

    std::vector<std::shared_ptr<logFileData>> logs_;
    std::vector<packetGridPanel*> openTables_;
    std::vector<plotPanel*> openPlots_;
    std::vector<detachedViewFrame*> detachedFrames_;

    logLoadStatusPanel* activeLoadStatusPanel_;
    std::atomic<bool> loadRunning_;
    std::atomic<bool> loadCancelFlag_;
    std::thread loadWorker_;
};

#endif // MAIN_FRAME_H__
