#ifndef TIME_SYNC_DIALOG_H__
#define TIME_SYNC_DIALOG_H__

#include <functional>
#include "logdecoderGuiBase.h"
#include "time/timeSyncGraph.h"

class timeSyncDialog : public timeSyncDialogBase
{
public:
    timeSyncDialog(wxWindow* parent,
                   timeSyncGraph& graph,
                   std::function<void()> onRecalculateCb = nullptr);

protected:
    void onToggleEdge(wxCommandEvent& event) override;
    void onApplyManualOffset(wxCommandEvent& event) override;
    void onRecalculate(wxCommandEvent& event) override;

private:
    void populateUi();
    long selectedEdgeIndex() const;

    timeSyncGraph& graph_;
    std::function<void()> onRecalculateCb_;
};

#endif // TIME_SYNC_DIALOG_H__
