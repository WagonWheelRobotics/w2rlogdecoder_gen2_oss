#ifndef LOG_LOAD_STATUS_PANEL_H__
#define LOG_LOAD_STATUS_PANEL_H__

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <wx/button.h>
#include <wx/gauge.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "packetRepository.h"
#include "time/timeSyncGraph.h"

class logLoadStatusPanel : public wxPanel
{
public:
    explicit logLoadStatusPanel(wxWindow* parent);

    void setOnCancel(std::function<void()> cb);

    void setPhaseText(const std::string& phase);
    void setDecodeProgress(uint64_t bytesDone, uint64_t totalBytes, int percent);
    void setTimeSyncProgress(const std::string& message, int percent);
    void appendLogLine(const std::string& line);
    void showSummary(const std::vector<std::shared_ptr<logFileData>>& loadedLogs,
                     const timeSyncGraph& syncGraph,
                     bool cancelled);

private:
    static std::string formatBytes(uint64_t bytes);

    wxStaticText* lblPhase_;
    wxStaticText* lblDetail_;
    wxGauge* gaugeProgress_;
    wxButton* btnCancel_;
    wxTextCtrl* txtLog_;

    std::function<void()> onCancel_;
};

#endif // LOG_LOAD_STATUS_PANEL_H__
