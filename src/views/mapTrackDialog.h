#ifndef MAP_TRACK_DIALOG_H__
#define MAP_TRACK_DIALOG_H__

#include <string>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/colour.h>
#include <wx/dialog.h>
#include <wx/spinctrl.h>
#include <wx/textctrl.h>

#include "packetRepository.h"

enum class mapTrackStyle
{
    points = 0,
    line = 1,
    pointsAndLine = 2
};

struct mapTrackOptions
{
    std::string layerName;
    mapTrackStyle style = mapTrackStyle::points;
    int pointRadius = 3;
    int lineWidth = 2;
    int decimate = 1;
    int colorColumnIndex = -1; // -1 = solid color
    wxColour solidColor = wxColour(31, 119, 180, 255);
    bool autoColorRange = true;
    double colorMin = 0.0;
    double colorMax = 4.0;
    bool enableFilter = false;
    int filterColumnIndex = -1;
    double filterMin = 0.0;
    double filterMax = 4.0;
    bool highlightTimeMask = true;
};

class mapTrackDialog : public wxDialog
{
public:
    mapTrackDialog(wxWindow* parent, const packetStream& stream);

    mapTrackOptions options() const;

private:
    void updateEnableStates();
    void updateColorSwatch();
    void onChooseSolidColor();
    void loadProfile();
    void saveProfile();

    std::string packetNameKey_;
    wxColour solidColor_;
    wxTextCtrl* txtLayerName_;
    wxChoice* choiceStyle_;
    wxSpinCtrl* spinPointSize_;
    wxSpinCtrl* spinLineWidth_;
    wxSpinCtrl* spinDecimate_;
    wxChoice* choiceColorCol_;
    wxButton* btnSolidColor_;
    wxSpinCtrl* spinAlpha_;
    wxCheckBox* chkAutoColor_;
    wxTextCtrl* txtColorMin_;
    wxTextCtrl* txtColorMax_;
    wxCheckBox* chkEnableFilter_;
    wxChoice* choiceFilterCol_;
    wxTextCtrl* txtFilterMin_;
    wxTextCtrl* txtFilterMax_;
    wxCheckBox* chkTimeMask_;
};

#endif // MAP_TRACK_DIALOG_H__
