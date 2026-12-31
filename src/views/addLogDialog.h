#ifndef ADD_LOG_DIALOG_H__
#define ADD_LOG_DIALOG_H__

#include <cstdint>
#include <string>
#include <vector>

#include "logdecoderGuiBase.h"

class addLogDialog : public addLogDialogBase
{
public:
    explicit addLogDialog(wxWindow* parent);

    std::vector<std::string> selectedFiles() const;
    uint32_t decoderMask() const;

protected:
    void onBrowseFiles(wxCommandEvent& event) override;
    void onRemoveFile(wxCommandEvent& event) override;

private:
    struct decoderCheckItem
    {
        uint32_t maskBit = 0;
        wxCheckBox* checkBox = nullptr;
    };

    std::vector<decoderCheckItem> decoderChecks_;
    uint32_t hiddenDefaultMask_;
};

#endif // ADD_LOG_DIALOG_H__
