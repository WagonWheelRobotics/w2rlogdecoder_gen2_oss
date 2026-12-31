#include "mapTrackDialog.h"

#include <cstdio>
#include <fstream>
#include <nlohmann/json.hpp>

#include <wx/button.h>
#include <wx/colordlg.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>

#include "userStorage.h"

using json = nlohmann::json;

mapTrackDialog::mapTrackDialog(wxWindow* parent, const packetStream& stream)
    : wxDialog(parent, wxID_ANY, "Add Track to Map View", wxDefaultPosition, wxSize(460, 520),
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      packetNameKey_(stream.schema ? stream.schema->name : stream.key),
      solidColor_(31, 119, 180, 255)
{
    wxBoxSizer* root = new wxBoxSizer(wxVERTICAL);

    // Layer name & style
    wxFlexGridSizer* fgTop = new wxFlexGridSizer(2, 6, 8);
    fgTop->AddGrowableCol(1, 1);

    fgTop->Add(new wxStaticText(this, wxID_ANY, "Layer Name:"), 0, wxALIGN_CENTER_VERTICAL);
    txtLayerName_ = new wxTextCtrl(this, wxID_ANY, stream.key);
    fgTop->Add(txtLayerName_, 1, wxEXPAND);

    fgTop->Add(new wxStaticText(this, wxID_ANY, "Display Style:"), 0, wxALIGN_CENTER_VERTICAL);
    choiceStyle_ = new wxChoice(this, wxID_ANY);
    choiceStyle_->Append("Points");
    choiceStyle_->Append("Line");
    choiceStyle_->Append("Points + Line");
    choiceStyle_->SetSelection(0);
    fgTop->Add(choiceStyle_, 1, wxEXPAND);

    fgTop->Add(new wxStaticText(this, wxID_ANY, "Point Radius (px):"), 0, wxALIGN_CENTER_VERTICAL);
    spinPointSize_ = new wxSpinCtrl(this, wxID_ANY, "3", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 12, 3);
    fgTop->Add(spinPointSize_, 1, wxEXPAND);

    fgTop->Add(new wxStaticText(this, wxID_ANY, "Line Width (px):"), 0, wxALIGN_CENTER_VERTICAL);
    spinLineWidth_ = new wxSpinCtrl(this, wxID_ANY, "2", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 10, 2);
    fgTop->Add(spinLineWidth_, 1, wxEXPAND);

    fgTop->Add(new wxStaticText(this, wxID_ANY, "Decimation (step):"), 0, wxALIGN_CENTER_VERTICAL);
    spinDecimate_ = new wxSpinCtrl(this, wxID_ANY, "1", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 10000, 1);
    fgTop->Add(spinDecimate_, 1, wxEXPAND);

    root->Add(fgTop, 0, wxALL | wxEXPAND, 10);

    // Colorization box
    wxStaticBoxSizer* sbColor = new wxStaticBoxSizer(wxVERTICAL, this, "Color Mapping");
    wxFlexGridSizer* fgColor = new wxFlexGridSizer(2, 6, 8);
    fgColor->AddGrowableCol(1, 1);

    fgColor->Add(new wxStaticText(sbColor->GetStaticBox(), wxID_ANY, "Color By Field:"), 0, wxALIGN_CENTER_VERTICAL);
    choiceColorCol_ = new wxChoice(sbColor->GetStaticBox(), wxID_ANY);
    choiceColorCol_->Append("(Solid Color)");
    int defaultColorSel = 0;
    if (stream.schema)
    {
        for (size_t i = 0; i < stream.schema->columns.size(); ++i)
        {
            const auto& cm = stream.schema->columns[i];
            choiceColorCol_->Append(cm.name);
            if (cm.item == itemType::solStatus && defaultColorSel == 0)
            {
                defaultColorSel = static_cast<int>(i) + 1;
            }
        }
    }
    choiceColorCol_->SetSelection(defaultColorSel);
    fgColor->Add(choiceColorCol_, 1, wxEXPAND);

    fgColor->Add(new wxStaticText(sbColor->GetStaticBox(), wxID_ANY, "Solid Color (RGBA):"), 0, wxALIGN_CENTER_VERTICAL);
    wxBoxSizer* bSolidCol = new wxBoxSizer(wxHORIZONTAL);
    btnSolidColor_ = new wxButton(sbColor->GetStaticBox(), wxID_ANY, "Choose Color...");
    spinAlpha_ = new wxSpinCtrl(sbColor->GetStaticBox(), wxID_ANY, "255", wxDefaultPosition, wxSize(70, -1), wxSP_ARROW_KEYS, 0, 255, 255);
    bSolidCol->Add(btnSolidColor_, 1, wxRIGHT, 6);
    bSolidCol->Add(new wxStaticText(sbColor->GetStaticBox(), wxID_ANY, "A:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    bSolidCol->Add(spinAlpha_, 0);
    fgColor->Add(bSolidCol, 1, wxEXPAND);

    chkAutoColor_ = new wxCheckBox(sbColor->GetStaticBox(), wxID_ANY, "Auto Min / Max");
    chkAutoColor_->SetValue(true);
    fgColor->Add(new wxStaticText(sbColor->GetStaticBox(), wxID_ANY, ""), 0);
    fgColor->Add(chkAutoColor_, 0);

    fgColor->Add(new wxStaticText(sbColor->GetStaticBox(), wxID_ANY, "Color Range [Min, Max]:"), 0, wxALIGN_CENTER_VERTICAL);
    wxBoxSizer* bColorRange = new wxBoxSizer(wxHORIZONTAL);
    txtColorMin_ = new wxTextCtrl(sbColor->GetStaticBox(), wxID_ANY, "0.0");
    txtColorMax_ = new wxTextCtrl(sbColor->GetStaticBox(), wxID_ANY, "4.0");
    bColorRange->Add(txtColorMin_, 1, wxRIGHT, 6);
    bColorRange->Add(txtColorMax_, 1);
    fgColor->Add(bColorRange, 1, wxEXPAND);

    sbColor->Add(fgColor, 1, wxALL | wxEXPAND, 6);
    root->Add(sbColor, 0, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 10);

    // Filter box
    wxStaticBoxSizer* sbFilter = new wxStaticBoxSizer(wxVERTICAL, this, "Value Filter");
    chkEnableFilter_ = new wxCheckBox(sbFilter->GetStaticBox(), wxID_ANY, "Enable Value Range Filter");
    chkEnableFilter_->SetValue(false);
    sbFilter->Add(chkEnableFilter_, 0, wxALL, 6);

    wxFlexGridSizer* fgFilter = new wxFlexGridSizer(2, 6, 8);
    fgFilter->AddGrowableCol(1, 1);

    fgFilter->Add(new wxStaticText(sbFilter->GetStaticBox(), wxID_ANY, "Filter Field:"), 0, wxALIGN_CENTER_VERTICAL);
    choiceFilterCol_ = new wxChoice(sbFilter->GetStaticBox(), wxID_ANY);
    int defaultFilterSel = 0;
    if (stream.schema)
    {
        for (size_t i = 0; i < stream.schema->columns.size(); ++i)
        {
            const auto& cm = stream.schema->columns[i];
            choiceFilterCol_->Append(cm.name);
            if (cm.item == itemType::solStatus && defaultFilterSel == 0)
            {
                defaultFilterSel = static_cast<int>(i);
            }
        }
    }
    if (choiceFilterCol_->GetCount() > 0)
    {
        choiceFilterCol_->SetSelection(defaultFilterSel);
    }
    fgFilter->Add(choiceFilterCol_, 1, wxEXPAND);

    fgFilter->Add(new wxStaticText(sbFilter->GetStaticBox(), wxID_ANY, "Keep Range [Min, Max]:"), 0, wxALIGN_CENTER_VERTICAL);
    wxBoxSizer* bFilterRange = new wxBoxSizer(wxHORIZONTAL);
    txtFilterMin_ = new wxTextCtrl(sbFilter->GetStaticBox(), wxID_ANY, "1.0");
    txtFilterMax_ = new wxTextCtrl(sbFilter->GetStaticBox(), wxID_ANY, "4.0");
    bFilterRange->Add(txtFilterMin_, 1, wxRIGHT, 6);
    bFilterRange->Add(txtFilterMax_, 1);
    fgFilter->Add(bFilterRange, 1, wxEXPAND);

    sbFilter->Add(fgFilter, 1, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 6);
    root->Add(sbFilter, 0, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 10);

    // Time mask
    chkTimeMask_ = new wxCheckBox(this, wxID_ANY, "Highlight Time Mask Intervals");
    chkTimeMask_->SetValue(true);
    root->Add(chkTimeMask_, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);

    // Save / OK / Cancel
    wxBoxSizer* bFooter = new wxBoxSizer(wxHORIZONTAL);
    wxButton* btnSave = new wxButton(this, wxID_SAVE, "Save Profile");
    bFooter->Add(btnSave, 0, wxRIGHT, 12);
    bFooter->AddStretchSpacer(1);
    bFooter->Add(new wxButton(this, wxID_OK), 0, wxRIGHT, 6);
    bFooter->Add(new wxButton(this, wxID_CANCEL), 0);
    root->Add(bFooter, 0, wxALL | wxEXPAND, 10);

    SetSizerAndFit(root);
    Centre(wxBOTH);

    btnSave->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { saveProfile(); });
    btnSolidColor_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onChooseSolidColor(); });
    spinAlpha_->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&)
    {
        solidColor_.Set(solidColor_.Red(), solidColor_.Green(), solidColor_.Blue(),
                        static_cast<unsigned char>(spinAlpha_->GetValue()));
        updateColorSwatch();
    });
    choiceStyle_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { updateEnableStates(); });
    chkAutoColor_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { updateEnableStates(); });
    chkEnableFilter_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { updateEnableStates(); });
    choiceColorCol_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { updateEnableStates(); });

    loadProfile();
    updateColorSwatch();
    updateEnableStates();
}

void mapTrackDialog::updateColorSwatch()
{
    btnSolidColor_->SetBackgroundColour(solidColor_);
    int luma = (solidColor_.Red() * 299 + solidColor_.Green() * 587 + solidColor_.Blue() * 114) / 1000;
    btnSolidColor_->SetForegroundColour(luma < 128 ? *wxWHITE : *wxBLACK);
    char buf[48];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X (A:%u)",
                  solidColor_.Red(), solidColor_.Green(), solidColor_.Blue(), solidColor_.Alpha());
    btnSolidColor_->SetLabel(buf);
    btnSolidColor_->Refresh();
}

void mapTrackDialog::onChooseSolidColor()
{
    wxColourData data;
    data.SetChooseFull(true);
    data.SetChooseAlpha(true);
    data.SetColour(solidColor_);
    wxColourDialog dlg(this, &data);
    if (dlg.ShowModal() == wxID_OK)
    {
        wxColour chosen = dlg.GetColourData().GetColour();
        unsigned char alpha = static_cast<unsigned char>(spinAlpha_->GetValue());
        solidColor_.Set(chosen.Red(), chosen.Green(), chosen.Blue(), alpha);
        updateColorSwatch();
    }
}

void mapTrackDialog::loadProfile()
{
    std::ifstream ifs(userStorage::mapTrackProfilesPath());
    if (!ifs.is_open())
    {
        return;
    }

    try
    {
        json root = json::parse(ifs, nullptr, true, true);
        if (!root.is_object() || !root.contains(packetNameKey_) || !root[packetNameKey_].is_object())
        {
            return;
        }
        const json& p = root[packetNameKey_];

        int style = p.value("style", 0);
        if (style >= 0 && style < static_cast<int>(choiceStyle_->GetCount()))
        {
            choiceStyle_->SetSelection(style);
        }
        spinPointSize_->SetValue(p.value("pointRadius", 3));
        spinLineWidth_->SetValue(p.value("lineWidth", 2));
        spinDecimate_->SetValue(std::max(1, p.value("decimate", 1)));

        if (p.contains("colorColumnName") && p["colorColumnName"].is_string())
        {
            std::string colName = p["colorColumnName"].get<std::string>();
            int idx = choiceColorCol_->FindString(colName);
            if (idx != wxNOT_FOUND)
            {
                choiceColorCol_->SetSelection(idx);
            }
        }
        if (p.contains("solidColor") && p["solidColor"].is_array() && p["solidColor"].size() >= 4)
        {
            int r = std::max(0, std::min(255, p["solidColor"][0].get<int>()));
            int g = std::max(0, std::min(255, p["solidColor"][1].get<int>()));
            int b = std::max(0, std::min(255, p["solidColor"][2].get<int>()));
            int a = std::max(0, std::min(255, p["solidColor"][3].get<int>()));
            solidColor_.Set(static_cast<unsigned char>(r),
                            static_cast<unsigned char>(g),
                            static_cast<unsigned char>(b),
                            static_cast<unsigned char>(a));
            spinAlpha_->SetValue(a);
        }
        chkAutoColor_->SetValue(p.value("autoColorRange", true));
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.6g", p.value("colorMin", 0.0));
        txtColorMin_->SetValue(buf);
        std::snprintf(buf, sizeof(buf), "%.6g", p.value("colorMax", 4.0));
        txtColorMax_->SetValue(buf);

        chkEnableFilter_->SetValue(p.value("enableFilter", false));
        if (p.contains("filterColumnName") && p["filterColumnName"].is_string())
        {
            std::string fColName = p["filterColumnName"].get<std::string>();
            int idx = choiceFilterCol_->FindString(fColName);
            if (idx != wxNOT_FOUND)
            {
                choiceFilterCol_->SetSelection(idx);
            }
        }
        std::snprintf(buf, sizeof(buf), "%.6g", p.value("filterMin", 1.0));
        txtFilterMin_->SetValue(buf);
        std::snprintf(buf, sizeof(buf), "%.6g", p.value("filterMax", 4.0));
        txtFilterMax_->SetValue(buf);

        chkTimeMask_->SetValue(p.value("highlightTimeMask", true));
    }
    catch (...)
    {
    }
}

void mapTrackDialog::saveProfile()
{
    userStorage::ensureDirectories();
    std::string path = userStorage::mapTrackProfilesPath();

    json root = json::object();
    {
        std::ifstream ifs(path);
        if (ifs.is_open())
        {
            try
            {
                json existing = json::parse(ifs, nullptr, true, true);
                if (existing.is_object())
                {
                    root = std::move(existing);
                }
            }
            catch (...)
            {
            }
        }
    }

    mapTrackOptions opt = options();
    json p;
    p["style"] = static_cast<int>(opt.style);
    p["pointRadius"] = opt.pointRadius;
    p["lineWidth"] = opt.lineWidth;
    p["decimate"] = opt.decimate;
    int cSel = choiceColorCol_->GetSelection();
    p["colorColumnName"] = (cSel != wxNOT_FOUND) ? choiceColorCol_->GetString(static_cast<unsigned int>(cSel)).ToStdString() : "(Solid Color)";
    p["solidColor"] = {
        static_cast<int>(opt.solidColor.Red()),
        static_cast<int>(opt.solidColor.Green()),
        static_cast<int>(opt.solidColor.Blue()),
        static_cast<int>(opt.solidColor.Alpha())
    };
    p["autoColorRange"] = opt.autoColorRange;
    p["colorMin"] = opt.colorMin;
    p["colorMax"] = opt.colorMax;
    p["enableFilter"] = opt.enableFilter;
    int fSel = choiceFilterCol_->GetSelection();
    p["filterColumnName"] = (fSel != wxNOT_FOUND) ? choiceFilterCol_->GetString(static_cast<unsigned int>(fSel)).ToStdString() : "";
    p["filterMin"] = opt.filterMin;
    p["filterMax"] = opt.filterMax;
    p["highlightTimeMask"] = opt.highlightTimeMask;

    root[packetNameKey_] = p;

    std::ofstream ofs(path);
    if (ofs.is_open())
    {
        ofs << root.dump(2) << "\n";
        wxMessageBox("Saved Map Track profile for '" + packetNameKey_ + "'.",
                     "Profile Saved", wxOK | wxICON_INFORMATION, this);
    }
    else
    {
        wxMessageBox("Failed to save profile to:\n" + path,
                     "Save Error", wxOK | wxICON_ERROR, this);
    }
}

void mapTrackDialog::updateEnableStates()
{
    bool hasColorField = (choiceColorCol_->GetSelection() > 0);
    bool usesLine = (choiceStyle_->GetSelection() != 0);
    btnSolidColor_->Enable(!hasColorField || usesLine);
    spinAlpha_->Enable(!hasColorField || usesLine);
    chkAutoColor_->Enable(hasColorField);
    bool manualColor = hasColorField && !chkAutoColor_->IsChecked();
    txtColorMin_->Enable(manualColor);
    txtColorMax_->Enable(manualColor);

    bool filterOn = chkEnableFilter_->IsChecked();
    choiceFilterCol_->Enable(filterOn);
    txtFilterMin_->Enable(filterOn);
    txtFilterMax_->Enable(filterOn);
}

mapTrackOptions mapTrackDialog::options() const
{
    mapTrackOptions opt;
    opt.layerName = txtLayerName_->GetValue().ToStdString();
    opt.style = static_cast<mapTrackStyle>(std::max(0, choiceStyle_->GetSelection()));
    opt.pointRadius = spinPointSize_->GetValue();
    opt.lineWidth = spinLineWidth_->GetValue();
    opt.decimate = std::max(1, spinDecimate_->GetValue());
    opt.colorColumnIndex = choiceColorCol_->GetSelection() - 1;
    opt.solidColor = wxColour(solidColor_.Red(), solidColor_.Green(), solidColor_.Blue(),
                              static_cast<unsigned char>(spinAlpha_->GetValue()));
    opt.autoColorRange = chkAutoColor_->IsChecked();
    txtColorMin_->GetValue().ToDouble(&opt.colorMin);
    txtColorMax_->GetValue().ToDouble(&opt.colorMax);
    opt.enableFilter = chkEnableFilter_->IsChecked();
    opt.filterColumnIndex = choiceFilterCol_->GetSelection();
    txtFilterMin_->GetValue().ToDouble(&opt.filterMin);
    txtFilterMax_->GetValue().ToDouble(&opt.filterMax);
    opt.highlightTimeMask = chkTimeMask_->IsChecked();
    return opt;
}
