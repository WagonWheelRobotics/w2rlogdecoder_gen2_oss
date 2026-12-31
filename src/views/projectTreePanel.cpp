#include "projectTreePanel.h"

#include <cstdlib>
#include <filesystem>
#include <map>
#include <wx/menu.h>
#include <wx/sizer.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <wx/msw/winundef.h>
#endif

namespace fs = std::filesystem;

namespace
{

void open_folder(const std::string &filename)
{
    if(filename.empty()) return;
    std::filesystem::path p(filename);
    if(!std::filesystem::exists(p)) return;

    std::string path=p.parent_path().string().c_str();
#ifdef _WIN32
    ShellExecuteA(NULL, "open", path.c_str(), NULL, NULL, SW_SHOWDEFAULT);
#elif defined(__linux__)
    std::string command = "xdg-open \"" + path + "\" > /dev/null 2>&1 &";
    auto r=std::system(command.c_str());
    (void) r;
#else
#endif
}

class treeNodeData : public wxClientData
{
public:
    enum class kind { root, file, protocol, stream };

    kind nodeKind = kind::root;
    size_t fileIndex = 0;
    std::shared_ptr<logFileData> log;
    std::shared_ptr<packetStream> stream;
};

} // namespace

projectTreePanel::projectTreePanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY)
{
    wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
    tree_ = new wxTreeListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTL_SINGLE);
    tree_->AppendColumn("Name", 210, wxALIGN_LEFT, wxCOL_RESIZABLE);
    tree_->AppendColumn("Count", 75, wxALIGN_RIGHT, wxCOL_RESIZABLE);

    sizer->Add(tree_, 1, wxEXPAND);
    SetSizer(sizer);

    tree_->Bind(wxEVT_TREELIST_ITEM_ACTIVATED, &projectTreePanel::onItemActivated, this);
    tree_->Bind(wxEVT_TREELIST_ITEM_CONTEXT_MENU, &projectTreePanel::onItemContextMenu, this);
}

void projectTreePanel::setOnOpenStream(
    std::function<void(std::shared_ptr<logFileData>, std::shared_ptr<packetStream>)> cb)
{
    onOpenStream_ = std::move(cb);
}

void projectTreePanel::setOnAddToMap(
    std::function<void(std::shared_ptr<logFileData>, std::shared_ptr<packetStream>)> cb)
{
    onAddToMap_ = std::move(cb);
}

void projectTreePanel::setOnRemoveLog(std::function<void(size_t)> cb)
{
    onRemoveLog_ = std::move(cb);
}

bool projectTreePanel::streamHasPosition(const packetStream& st)
{
    if (!st.schema)
    {
        return false;
    }
    bool hasLlh = (st.schema->lookupItem(itemType::latitude) >= 0 &&
                   st.schema->lookupItem(itemType::longitude) >= 0);
    bool hasEcef = (st.schema->lookupItem(itemType::ecefX) >= 0 &&
                    st.schema->lookupItem(itemType::ecefY) >= 0 &&
                    st.schema->lookupItem(itemType::ecefZ) >= 0);
    return hasLlh || hasEcef;
}

void projectTreePanel::rebuild(const std::vector<std::shared_ptr<logFileData>>& logs)
{
    tree_->Freeze();
    tree_->DeleteAllItems();

    wxTreeListItem rootId = tree_->GetRootItem();
    for (size_t i = 0; i < logs.size(); ++i)
    {
        const auto& log = logs[i];
        if (!log)
        {
            continue;
        }
        std::string fname = fs::path(log->filePath()).filename().string();
        auto* fileData = new treeNodeData();
        fileData->nodeKind = treeNodeData::kind::file;
        fileData->fileIndex = i;
        fileData->log = log;

        wxTreeListItem fileId = tree_->AppendItem(rootId, fname, -1, -1, fileData);

        size_t fileTotalPackets = 0;
        std::map<std::string, wxTreeListItem> protoNodes;
        std::map<std::string, size_t> protoCounts;

        for (const auto& kv : log->streams())
        {
            const auto& st = kv.second;
            std::string protoLabel = st->protocol + " (dev " + std::to_string(st->deviceId) + ")";
            auto it = protoNodes.find(protoLabel);
            wxTreeListItem protoId;
            if (it == protoNodes.end())
            {
                auto* pData = new treeNodeData();
                pData->nodeKind = treeNodeData::kind::protocol;
                protoId = tree_->AppendItem(fileId, protoLabel, -1, -1, pData);
                protoNodes[protoLabel] = protoId;
                protoCounts[protoLabel] = 0;
            }
            else
            {
                protoId = it->second;
            }

            std::string pktName = st->schema ? st->schema->name : st->key;
            size_t cnt = st->entries.size();
            fileTotalPackets += cnt;
            protoCounts[protoLabel] += cnt;

            auto* sData = new treeNodeData();
            sData->nodeKind = treeNodeData::kind::stream;
            sData->fileIndex = i;
            sData->log = log;
            sData->stream = st;

            wxTreeListItem leafId = tree_->AppendItem(protoId, pktName, -1, -1, sData);
            tree_->SetItemText(leafId, 1, std::to_string(cnt));
        }

        for (const auto& pkv : protoNodes)
        {
            tree_->SetItemText(pkv.second, 1, std::to_string(protoCounts[pkv.first]));
        }
        tree_->SetItemText(fileId, 1, std::to_string(fileTotalPackets));
        tree_->Expand(fileId);
    }

    tree_->Thaw();
}

void projectTreePanel::onItemActivated(wxTreeListEvent& event)
{
    wxTreeListItem item = event.GetItem();
    if (!item.IsOk())
    {
        return;
    }
    auto* data = dynamic_cast<treeNodeData*>(tree_->GetItemData(item));
    if (!data)
    {
        return;
    }

    if (data->nodeKind == treeNodeData::kind::stream)
    {
        if (onOpenStream_)
        {
            onOpenStream_(data->log, data->stream);
        }
    }
    else
    {
        // Support double-click on label text to expand or collapse parent nodes
        if (tree_->IsExpanded(item))
        {
            tree_->Collapse(item);
        }
        else
        {
            tree_->Expand(item);
        }
    }
}

void projectTreePanel::onItemContextMenu(wxTreeListEvent& event)
{
    wxTreeListItem item = event.GetItem();
    if (!item.IsOk())
    {
        return;
    }
    tree_->Select(item);
    auto* data = dynamic_cast<treeNodeData*>(tree_->GetItemData(item));
    if (!data)
    {
        return;
    }

    // Snapshot metadata before entering the popup menu modal loop
    const treeNodeData::kind nodeKind = data->nodeKind;
    const size_t fileIndex = data->fileIndex;
    std::shared_ptr<logFileData> logRef = data->log;
    std::shared_ptr<packetStream> streamRef = data->stream;

    wxMenu menu;
    enum { idOpenTable = 1001, idAddToMap, idShowFolder, idRemoveLog };

    if (nodeKind == treeNodeData::kind::stream)
    {
        menu.Append(idOpenTable, "Open Table View");
        if (streamRef && streamHasPosition(*streamRef))
        {
            menu.Append(idAddToMap, "Add Track to Map View");
        }
    }
    else if (nodeKind == treeNodeData::kind::file)
    {
        menu.Append(idShowFolder, "Show File Folder");
        menu.AppendSeparator();
        menu.Append(idRemoveLog, "Remove Log File");
    }
    else
    {
        return;
    }

    int sel = GetPopupMenuSelectionFromUser(menu);
    if (sel == idOpenTable && onOpenStream_)
    {
        onOpenStream_(logRef, streamRef);
    }
    else if (sel == idAddToMap && onAddToMap_)
    {
        onAddToMap_(logRef, streamRef);
    }
    else if (sel == idShowFolder && logRef)
    {
        open_folder(logRef->filePath());
    }
    else if (sel == idRemoveLog && onRemoveLog_)
    {
        CallAfter([this, fileIndex]()
        {
            if (onRemoveLog_)
            {
                onRemoveLog_(fileIndex);
            }
        });
    }
}
