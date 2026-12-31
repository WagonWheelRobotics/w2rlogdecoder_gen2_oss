#include "timeSyncDialog.h"

#include <cstdio>

timeSyncDialog::timeSyncDialog(wxWindow* parent,
                               timeSyncGraph& graph,
                               std::function<void()> onRecalculateCb)
    : timeSyncDialogBase(parent),
      graph_(graph),
      onRecalculateCb_(std::move(onRecalculateCb))
{
    m_listEdges->AppendColumn("Local Domain", wxLIST_FORMAT_LEFT, 100);
    m_listEdges->AppendColumn("Global Domain", wxLIST_FORMAT_LEFT, 100);
    m_listEdges->AppendColumn("Sync Packet", wxLIST_FORMAT_LEFT, 240);
    m_listEdges->AppendColumn("Samples", wxLIST_FORMAT_RIGHT, 80);
    m_listEdges->AppendColumn("Enabled", wxLIST_FORMAT_CENTER, 70);
    m_listEdges->AppendColumn("Manual Offset (s)", wxLIST_FORMAT_RIGHT, 120);

    populateUi();
}

void timeSyncDialog::populateUi()
{
    m_choiceTargetDomain->Clear();
    auto doms = graph_.domains();
    if (doms.empty())
    {
        doms.push_back("GPS");
    }
    int selIdx = 0;
    for (size_t i = 0; i < doms.size(); ++i)
    {
        m_choiceTargetDomain->Append(doms[i]);
        if (doms[i] == graph_.targetDomain())
        {
            selIdx = static_cast<int>(i);
        }
    }
    m_choiceTargetDomain->SetSelection(selIdx);

    m_listEdges->DeleteAllItems();
    const auto& edges = graph_.edges();
    for (size_t i = 0; i < edges.size(); ++i)
    {
        const auto& e = edges[i];
        long idx = m_listEdges->InsertItem(static_cast<long>(i), e.localDomain);
        m_listEdges->SetItem(idx, 1, e.globalDomain);
        m_listEdges->SetItem(idx, 2, e.packetKey);
        m_listEdges->SetItem(idx, 3, std::to_string(e.sampleCount));
        m_listEdges->SetItem(idx, 4, e.enabled ? "YES" : "NO");
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.6f", e.manualOffset);
        m_listEdges->SetItem(idx, 5, buf);
    }
}

long timeSyncDialog::selectedEdgeIndex() const
{
    return m_listEdges->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
}

void timeSyncDialog::onToggleEdge(wxCommandEvent& event)
{
    (void)event;
    long idx = selectedEdgeIndex();
    if (idx < 0 || idx >= static_cast<long>(graph_.edges().size()))
    {
        return;
    }
    auto& e = graph_.edges()[static_cast<size_t>(idx)];
    e.enabled = !e.enabled;
    populateUi();
    m_listEdges->SetItemState(idx, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
}

void timeSyncDialog::onApplyManualOffset(wxCommandEvent& event)
{
    (void)event;
    long idx = selectedEdgeIndex();
    if (idx < 0 || idx >= static_cast<long>(graph_.edges().size()))
    {
        return;
    }
    double val = 0.0;
    if (m_txtManualOffset->GetValue().ToDouble(&val))
    {
        graph_.edges()[static_cast<size_t>(idx)].manualOffset = val;
        populateUi();
        m_listEdges->SetItemState(idx, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    }
}

void timeSyncDialog::onRecalculate(wxCommandEvent& event)
{
    (void)event;
    int sel = m_choiceTargetDomain->GetSelection();
    if (sel != wxNOT_FOUND)
    {
        graph_.setTargetDomain(m_choiceTargetDomain->GetString(sel).ToStdString());
    }
    if (onRecalculateCb_)
    {
        onRecalculateCb_();
    }
}
