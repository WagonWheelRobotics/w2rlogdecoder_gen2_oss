#ifndef PROJECT_TREE_PANEL_H__
#define PROJECT_TREE_PANEL_H__

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <wx/panel.h>
#include <wx/treelist.h>

#include "packetRepository.h"

class projectTreePanel : public wxPanel
{
public:
    explicit projectTreePanel(wxWindow* parent);

    void rebuild(const std::vector<std::shared_ptr<logFileData>>& logs);

    void setOnOpenStream(std::function<void(std::shared_ptr<logFileData>, std::shared_ptr<packetStream>)> cb);
    void setOnAddToMap(std::function<void(std::shared_ptr<logFileData>, std::shared_ptr<packetStream>)> cb);
    void setOnRemoveLog(std::function<void(size_t)> cb);

private:
    void onItemActivated(wxTreeListEvent& event);
    void onItemContextMenu(wxTreeListEvent& event);

    static bool streamHasPosition(const packetStream& st);

    wxTreeListCtrl* tree_;
    std::function<void(std::shared_ptr<logFileData>, std::shared_ptr<packetStream>)> onOpenStream_;
    std::function<void(std::shared_ptr<logFileData>, std::shared_ptr<packetStream>)> onAddToMap_;
    std::function<void(size_t)> onRemoveLog_;
};

#endif // PROJECT_TREE_PANEL_H__
