#include <wx/wx.h>
#include "views/mainFrame.h"

class logDecoderApp : public wxApp
{
public:
    bool OnInit() override
    {
        wxInitAllImageHandlers();
        mainFrame* frame = new mainFrame(nullptr);
        frame->Show(true);
        return true;
    }
};

wxIMPLEMENT_APP(logDecoderApp);
