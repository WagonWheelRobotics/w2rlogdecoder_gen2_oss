#include "addLogDialog.h"

#include <wx/filedlg.h>
#include "decoders/decoderRegistry.h"

addLogDialog::addLogDialog(wxWindow* parent)
    : addLogDialogBase(parent),
      hiddenDefaultMask_(0)
{
    for (const auto& desc : decoderRegistry::instance().decoders())
    {
        if (desc.showInDialog)
        {
            auto* chk = new wxCheckBox(m_sbDecoders->GetStaticBox(), wxID_ANY, desc.displayLabel);
            chk->SetValue(desc.defaultEnabled);
            m_sbDecoders->Add(chk, 0, wxALL, 5);
            decoderChecks_.push_back({desc.maskBit, chk});
        }
        else if (desc.defaultEnabled)
        {
            hiddenDefaultMask_ |= desc.maskBit;
        }
    }
    Layout();
}

void addLogDialog::onBrowseFiles(wxCommandEvent& event)
{
    (void)event;
    wxFileDialog dlg(this,
                     "Select Log Files",
                     wxEmptyString,
                     wxEmptyString,
                     "All files (*.*)|*.*|Binary logs (*.bin;*.ubx;*.w2;*.sbf;*.gps;*.log)|*.bin;*.ubx;*.w2;*.sbf;*.gps;*.log",
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
    if (dlg.ShowModal() == wxID_OK)
    {
        wxArrayString paths;
        dlg.GetPaths(paths);
        for (const auto& p : paths)
        {
            if (m_listFiles->FindString(p) == wxNOT_FOUND)
            {
                m_listFiles->Append(p);
            }
        }
    }
}

void addLogDialog::onRemoveFile(wxCommandEvent& event)
{
    (void)event;
    wxArrayInt selections;
    m_listFiles->GetSelections(selections);
    for (int i = static_cast<int>(selections.GetCount()) - 1; i >= 0; --i)
    {
        m_listFiles->Delete(static_cast<unsigned int>(selections[i]));
    }
}

std::vector<std::string> addLogDialog::selectedFiles() const
{
    std::vector<std::string> files;
    unsigned int count = m_listFiles->GetCount();
    files.reserve(count);
    for (unsigned int i = 0; i < count; ++i)
    {
        files.push_back(m_listFiles->GetString(i).ToStdString());
    }
    return files;
}

uint32_t addLogDialog::decoderMask() const
{
    uint32_t mask = hiddenDefaultMask_;
    for (const auto& item : decoderChecks_)
    {
        if (item.checkBox && item.checkBox->IsChecked())
        {
            mask |= item.maskBit;
        }
    }
    return mask;
}
