#ifndef POST_PROCESS_DIALOG_H__
#define POST_PROCESS_DIALOG_H__

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "logdecoderGuiBase.h"
#include "packetRepository.h"
#include "pluginManager.h"

struct streamRef
{
    std::shared_ptr<logFileData> log;
    std::shared_ptr<packetStream> stream;
    std::string displayLabel;
};

class postProcessDialog : public postProcessDialogBase
{
public:
    postProcessDialog(wxWindow* parent,
                      const pluginManager& plugins,
                      const std::vector<std::shared_ptr<logFileData>>& logs,
                      std::function<void(const std::string&)> onAddOutputFile,
                      std::function<void(const std::string&)> onAddPlotJson);
    ~postProcessDialog() override;

protected:
    void onPluginSelected(wxCommandEvent& event) override;
    void onClearOptionalSlots(wxCommandEvent& event) override;
    void onConfigureParams(wxCommandEvent& event) override;
    void onRunPlugin(wxCommandEvent& event) override;
    void onCancelPlugin(wxCommandEvent& event) override;
    void onCloseDialog(wxCommandEvent& event) override;

private:
    struct slotRowWidgets
    {
        std::string slotName;
        bool required = false;
        wxChoice* choice = nullptr;
        std::vector<int> candidateStreamIndices; // index 0 = -1 ("(None)"), 1..N = index in allStreams_
    };

    void populatePluginList();
    void refreshSlotsForSelectedPlugin();
    void autoMatchSlots(taskPluginBase* plugin);
    bool showInteractiveParamDialog(taskPluginBase* plugin);
    void computeAssignedOverlapTimeRange(double& outMin, double& outMax, bool& outValid) const;
    static bool streamMatchesSlot(const packetStream& st, const pluginInputSlot& slot);

    const pluginManager& plugins_;
    std::vector<streamRef> allStreams_;
    std::vector<slotRowWidgets> slotRows_;
    std::unordered_map<std::string, int> slotAssignments_; // slotName -> index in allStreams_ (-1 = unassigned)

    std::function<void(const std::string&)> onAddOutputFile_;
    std::function<void(const std::string&)> onAddPlotJson_;

    std::atomic<bool> running_;
    std::atomic<bool> cancelFlag_;
    std::thread worker_;
};

#endif // POST_PROCESS_DIALOG_H__
