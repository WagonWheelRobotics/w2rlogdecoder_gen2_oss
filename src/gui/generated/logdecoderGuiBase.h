///////////////////////////////////////////////////////////////////////////
// C++ code generated with wxFormBuilder (version 4.2.1)
// http://www.wxformbuilder.org/
//
// PLEASE DO *NOT* EDIT THIS FILE!
///////////////////////////////////////////////////////////////////////////

#ifndef LOGDECODER_GUI_BASE_H__
#define LOGDECODER_GUI_BASE_H__

#include <wx/artprov.h>
#include <wx/xrc/xmlres.h>
#include <wx/string.h>
#include <wx/menu.h>
#include <wx/gdicmn.h>
#include <wx/font.h>
#include <wx/colour.h>
#include <wx/settings.h>
#include <wx/statusbr.h>
#include <wx/frame.h>
#include <wx/listbox.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/statbox.h>
#include <wx/sizer.h>
#include <wx/dialog.h>
#include <wx/choice.h>
#include <wx/listctrl.h>
#include <wx/scrolwin.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/gauge.h>

///////////////////////////////////////////////////////////////////////////////
/// Class mainFrameBase
///////////////////////////////////////////////////////////////////////////////
class mainFrameBase : public wxFrame
{
protected:
	wxMenuBar* m_menuBar;
	wxMenu* m_menuFile;
	wxMenuItem* m_menuItemAddLog;
	wxMenuItem* m_menuItemOpenProject;
	wxMenuItem* m_menuItemSaveProject;
	wxMenuItem* m_menuItemReloadDefs;
	wxMenuItem* m_menuItemExit;
	wxMenu* m_menuView;
	wxMenuItem* m_menuItemTimeSyncSettings;
	wxMenuItem* m_menuItemAutoTimeSync;
	wxMenuItem* m_menuItemOpenMap;
	wxMenuItem* m_menuItemTileRight;
	wxMenuItem* m_menuItemTileBottom;
	wxMenuItem* m_menuItemDetachTab;
	wxMenuItem* m_menuItemDockAll;
	wxMenu* m_menuTools;
	wxMenuItem* m_menuItemPostProcess;
	wxMenuItem* m_menuItemLoadTimeMask;
	wxMenuItem* m_menuItemClearTimeMask;
	wxMenu* m_menuHelp;
	wxMenuItem* m_menuItemAbout;
	wxStatusBar* m_statusBar;

	// Virtual event handlers, override them in your derived class
	virtual void onMenuAddLog( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuOpenProject( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuSaveProject( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuReloadDefs( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuExit( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuTimeSyncSettings( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuAutoTimeSync( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuOpenMap( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuTileRight( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuTileBottom( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuDetachTab( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuDockAll( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuPostProcess( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuLoadTimeMask( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuClearTimeMask( wxCommandEvent& event ) { event.Skip(); }
	virtual void onMenuAbout( wxCommandEvent& event ) { event.Skip(); }

public:
	mainFrameBase( wxWindow* parent, wxWindowID id = wxID_ANY, const wxString& title = wxT("w2rLogDecoder Gen2"), const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxSize( 1280, 800 ), long style = wxDEFAULT_FRAME_STYLE|wxTAB_TRAVERSAL );
	~mainFrameBase();
};

///////////////////////////////////////////////////////////////////////////////
/// Class addLogDialogBase
///////////////////////////////////////////////////////////////////////////////
class addLogDialogBase : public wxDialog
{
protected:
	wxListBox* m_listFiles;
	wxButton* m_btnBrowse;
	wxButton* m_btnRemove;
	wxStaticBoxSizer* m_sbDecoders;
	wxStdDialogButtonSizer* m_sdbSizer;
	wxButton* m_sdbSizerOK;
	wxButton* m_sdbSizerCancel;

	virtual void onBrowseFiles( wxCommandEvent& event ) { event.Skip(); }
	virtual void onRemoveFile( wxCommandEvent& event ) { event.Skip(); }

public:
	addLogDialogBase( wxWindow* parent, wxWindowID id = wxID_ANY, const wxString& title = wxT("Add Log Files"), const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxSize( 600, 420 ), long style = wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER );
	~addLogDialogBase();
};

///////////////////////////////////////////////////////////////////////////////
/// Class timeSyncDialogBase
///////////////////////////////////////////////////////////////////////////////
class timeSyncDialogBase : public wxDialog
{
protected:
	wxChoice* m_choiceTargetDomain;
	wxListCtrl* m_listEdges;
	wxButton* m_btnToggleEdge;
	wxTextCtrl* m_txtManualOffset;
	wxButton* m_btnApplyOffset;
	wxButton* m_btnRecalculate;
	wxStdDialogButtonSizer* m_sdbSizer;
	wxButton* m_sdbSizerOK;
	wxButton* m_sdbSizerCancel;

	virtual void onToggleEdge( wxCommandEvent& event ) { event.Skip(); }
	virtual void onApplyManualOffset( wxCommandEvent& event ) { event.Skip(); }
	virtual void onRecalculate( wxCommandEvent& event ) { event.Skip(); }

public:
	timeSyncDialogBase( wxWindow* parent, wxWindowID id = wxID_ANY, const wxString& title = wxT("Time Synchronization Settings"), const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxSize( 760, 480 ), long style = wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER );
	~timeSyncDialogBase();
};

///////////////////////////////////////////////////////////////////////////////
/// Class postProcessDialogBase
///////////////////////////////////////////////////////////////////////////////
class postProcessDialogBase : public wxDialog
{
protected:
	wxChoice* m_choicePlugin;
	wxStaticText* m_txtDescription;
	wxScrolledWindow* m_scrollSlots;
	wxButton* m_btnClearOptional;
	wxButton* m_btnConfigParams;
	wxTextCtrl* m_txtParamsJson;
	wxGauge* m_gaugeProgress;
	wxTextCtrl* m_txtLog;
	wxButton* m_btnRun;
	wxButton* m_btnCancel;
	wxButton* m_btnClose;

	virtual void onPluginSelected( wxCommandEvent& event ) { event.Skip(); }
	virtual void onClearOptionalSlots( wxCommandEvent& event ) { event.Skip(); }
	virtual void onConfigureParams( wxCommandEvent& event ) { event.Skip(); }
	virtual void onRunPlugin( wxCommandEvent& event ) { event.Skip(); }
	virtual void onCancelPlugin( wxCommandEvent& event ) { event.Skip(); }
	virtual void onCloseDialog( wxCommandEvent& event ) { event.Skip(); }

public:
	postProcessDialogBase( wxWindow* parent, wxWindowID id = wxID_ANY, const wxString& title = wxT("Post-Processing Plugins"), const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxSize( 820, 620 ), long style = wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER );
	~postProcessDialogBase();
};

#endif // LOGDECODER_GUI_BASE_H__
