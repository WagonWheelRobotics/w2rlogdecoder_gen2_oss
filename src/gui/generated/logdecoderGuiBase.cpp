///////////////////////////////////////////////////////////////////////////
// C++ code generated with wxFormBuilder (version 4.2.1)
// http://www.wxformbuilder.org/
//
// PLEASE DO *NOT* EDIT THIS FILE!
///////////////////////////////////////////////////////////////////////////

#include "logdecoderGuiBase.h"

///////////////////////////////////////////////////////////////////////////

mainFrameBase::mainFrameBase( wxWindow* parent, wxWindowID id, const wxString& title, const wxPoint& pos, const wxSize& size, long style )
	: wxFrame( parent, id, title, pos, size, style )
{
	this->SetSizeHints( wxDefaultSize, wxDefaultSize );

	m_menuBar = new wxMenuBar( 0 );

	m_menuFile = new wxMenu();
	m_menuItemAddLog = new wxMenuItem( m_menuFile, wxID_ANY, wxString( wxT("Add Log Files...\tCtrl+O") ), wxEmptyString, wxITEM_NORMAL );
	m_menuFile->Append( m_menuItemAddLog );
	m_menuItemOpenProject = new wxMenuItem( m_menuFile, wxID_ANY, wxString( wxT("Open Project...") ), wxEmptyString, wxITEM_NORMAL );
	m_menuFile->Append( m_menuItemOpenProject );
	m_menuItemSaveProject = new wxMenuItem( m_menuFile, wxID_ANY, wxString( wxT("Save Project...\tCtrl+S") ), wxEmptyString, wxITEM_NORMAL );
	m_menuFile->Append( m_menuItemSaveProject );
	m_menuFile->AppendSeparator();
	m_menuItemReloadDefs = new wxMenuItem( m_menuFile, wxID_ANY, wxString( wxT("Reload Packet Definitions") ), wxEmptyString, wxITEM_NORMAL );
	m_menuFile->Append( m_menuItemReloadDefs );
	m_menuFile->AppendSeparator();
	m_menuItemExit = new wxMenuItem( m_menuFile, wxID_EXIT, wxString( wxT("E&xit\tAlt+F4") ), wxEmptyString, wxITEM_NORMAL );
	m_menuFile->Append( m_menuItemExit );
	m_menuBar->Append( m_menuFile, wxT("&File") );

	m_menuView = new wxMenu();
	m_menuItemTimeSyncSettings = new wxMenuItem( m_menuView, wxID_ANY, wxString( wxT("Time Sync Settings...") ), wxEmptyString, wxITEM_NORMAL );
	m_menuView->Append( m_menuItemTimeSyncSettings );
	m_menuItemAutoTimeSync = new wxMenuItem( m_menuView, wxID_ANY, wxString( wxT("Auto Time Sync (All Plots)") ), wxEmptyString, wxITEM_CHECK );
	m_menuView->Append( m_menuItemAutoTimeSync );
	m_menuItemOpenMap = new wxMenuItem( m_menuView, wxID_ANY, wxString( wxT("Open Map View") ), wxEmptyString, wxITEM_NORMAL );
	m_menuView->Append( m_menuItemOpenMap );
	m_menuView->AppendSeparator();
	m_menuItemTileRight = new wxMenuItem( m_menuView, wxID_ANY, wxString( wxT("Split Active View Right") ), wxEmptyString, wxITEM_NORMAL );
	m_menuView->Append( m_menuItemTileRight );
	m_menuItemTileBottom = new wxMenuItem( m_menuView, wxID_ANY, wxString( wxT("Split Active View Bottom") ), wxEmptyString, wxITEM_NORMAL );
	m_menuView->Append( m_menuItemTileBottom );
	m_menuItemDetachTab = new wxMenuItem( m_menuView, wxID_ANY, wxString( wxT("Detach Active View to External Window") ), wxEmptyString, wxITEM_NORMAL );
	m_menuView->Append( m_menuItemDetachTab );
	m_menuItemDockAll = new wxMenuItem( m_menuView, wxID_ANY, wxString( wxT("Dock All External Windows") ), wxEmptyString, wxITEM_NORMAL );
	m_menuView->Append( m_menuItemDockAll );
	m_menuBar->Append( m_menuView, wxT("&View") );

	m_menuTools = new wxMenu();
	m_menuItemPostProcess = new wxMenuItem( m_menuTools, wxID_ANY, wxString( wxT("Post-Processing Plugins...") ), wxEmptyString, wxITEM_NORMAL );
	m_menuTools->Append( m_menuItemPostProcess );
	m_menuItemLoadTimeMask = new wxMenuItem( m_menuTools, wxID_ANY, wxString( wxT("Load Time Mask...") ), wxEmptyString, wxITEM_NORMAL );
	m_menuTools->Append( m_menuItemLoadTimeMask );
	m_menuItemClearTimeMask = new wxMenuItem( m_menuTools, wxID_ANY, wxString( wxT("Clear Time Mask") ), wxEmptyString, wxITEM_NORMAL );
	m_menuTools->Append( m_menuItemClearTimeMask );
	m_menuBar->Append( m_menuTools, wxT("&Tools") );

	m_menuHelp = new wxMenu();
	m_menuItemAbout = new wxMenuItem( m_menuHelp, wxID_ABOUT, wxString( wxT("&About...") ), wxEmptyString, wxITEM_NORMAL );
	m_menuHelp->Append( m_menuItemAbout );
	m_menuBar->Append( m_menuHelp, wxT("&Help") );

	this->SetMenuBar( m_menuBar );

	m_statusBar = this->CreateStatusBar( 3, wxSTB_SIZEGRIP, wxID_ANY );

	this->Centre( wxBOTH );

	m_menuFile->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuAddLog ), this, m_menuItemAddLog->GetId() );
	m_menuFile->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuOpenProject ), this, m_menuItemOpenProject->GetId() );
	m_menuFile->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuSaveProject ), this, m_menuItemSaveProject->GetId() );
	m_menuFile->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuReloadDefs ), this, m_menuItemReloadDefs->GetId() );
	m_menuFile->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuExit ), this, m_menuItemExit->GetId() );
	m_menuView->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuTimeSyncSettings ), this, m_menuItemTimeSyncSettings->GetId() );
	m_menuView->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuAutoTimeSync ), this, m_menuItemAutoTimeSync->GetId() );
	m_menuView->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuOpenMap ), this, m_menuItemOpenMap->GetId() );
	m_menuView->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuTileRight ), this, m_menuItemTileRight->GetId() );
	m_menuView->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuTileBottom ), this, m_menuItemTileBottom->GetId() );
	m_menuView->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuDetachTab ), this, m_menuItemDetachTab->GetId() );
	m_menuView->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuDockAll ), this, m_menuItemDockAll->GetId() );
	m_menuTools->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuPostProcess ), this, m_menuItemPostProcess->GetId() );
	m_menuTools->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuLoadTimeMask ), this, m_menuItemLoadTimeMask->GetId() );
	m_menuTools->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuClearTimeMask ), this, m_menuItemClearTimeMask->GetId() );
	m_menuHelp->Bind( wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler( mainFrameBase::onMenuAbout ), this, m_menuItemAbout->GetId() );
}

mainFrameBase::~mainFrameBase()
{
}

///////////////////////////////////////////////////////////////////////////

addLogDialogBase::addLogDialogBase( wxWindow* parent, wxWindowID id, const wxString& title, const wxPoint& pos, const wxSize& size, long style )
	: wxDialog( parent, id, title, pos, size, style )
{
	this->SetSizeHints( wxDefaultSize, wxDefaultSize );

	wxBoxSizer* bSizerRoot = new wxBoxSizer( wxVERTICAL );

	wxStaticBoxSizer* sbFiles = new wxStaticBoxSizer( new wxStaticBox( this, wxID_ANY, wxT("Log Files") ), wxVERTICAL );
	m_listFiles = new wxListBox( sbFiles->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, NULL, wxLB_EXTENDED );
	sbFiles->Add( m_listFiles, 1, wxALL|wxEXPAND, 5 );

	wxBoxSizer* bSizerFileBtns = new wxBoxSizer( wxHORIZONTAL );
	m_btnBrowse = new wxButton( sbFiles->GetStaticBox(), wxID_ANY, wxT("Add Files...") );
	m_btnRemove = new wxButton( sbFiles->GetStaticBox(), wxID_ANY, wxT("Remove Selected") );
	bSizerFileBtns->Add( m_btnBrowse, 0, wxALL, 5 );
	bSizerFileBtns->Add( m_btnRemove, 0, wxALL, 5 );
	sbFiles->Add( bSizerFileBtns, 0, wxEXPAND, 0 );

	bSizerRoot->Add( sbFiles, 1, wxALL|wxEXPAND, 5 );

	m_sbDecoders = new wxStaticBoxSizer( new wxStaticBox( this, wxID_ANY, wxT("Enabled Stream Decoders") ), wxHORIZONTAL );
	bSizerRoot->Add( m_sbDecoders, 0, wxALL|wxEXPAND, 5 );

	m_sdbSizer = new wxStdDialogButtonSizer();
	m_sdbSizerOK = new wxButton( this, wxID_OK );
	m_sdbSizer->AddButton( m_sdbSizerOK );
	m_sdbSizerCancel = new wxButton( this, wxID_CANCEL );
	m_sdbSizer->AddButton( m_sdbSizerCancel );
	m_sdbSizer->Realize();

	bSizerRoot->Add( m_sdbSizer, 0, wxALL|wxEXPAND, 5 );

	this->SetSizer( bSizerRoot );
	this->Layout();
	this->Centre( wxBOTH );

	m_btnBrowse->Connect( wxEVT_COMMAND_BUTTON_CLICKED, wxCommandEventHandler( addLogDialogBase::onBrowseFiles ), NULL, this );
	m_btnRemove->Connect( wxEVT_COMMAND_BUTTON_CLICKED, wxCommandEventHandler( addLogDialogBase::onRemoveFile ), NULL, this );
}

addLogDialogBase::~addLogDialogBase()
{
}

///////////////////////////////////////////////////////////////////////////

timeSyncDialogBase::timeSyncDialogBase( wxWindow* parent, wxWindowID id, const wxString& title, const wxPoint& pos, const wxSize& size, long style )
	: wxDialog( parent, id, title, pos, size, style )
{
	this->SetSizeHints( wxDefaultSize, wxDefaultSize );
	wxBoxSizer* bSizerRoot = new wxBoxSizer( wxVERTICAL );

	wxBoxSizer* bSizerTop = new wxBoxSizer( wxHORIZONTAL );
	bSizerTop->Add( new wxStaticText( this, wxID_ANY, wxT("Target Clock Domain:") ), 0, wxALIGN_CENTER_VERTICAL|wxALL, 5 );
	m_choiceTargetDomain = new wxChoice( this, wxID_ANY );
	bSizerTop->Add( m_choiceTargetDomain, 0, wxALL, 5 );
	bSizerRoot->Add( bSizerTop, 0, wxEXPAND, 0 );

	m_listEdges = new wxListCtrl( this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT|wxLC_SINGLE_SEL );
	bSizerRoot->Add( m_listEdges, 1, wxALL|wxEXPAND, 5 );

	wxBoxSizer* bSizerActions = new wxBoxSizer( wxHORIZONTAL );
	m_btnToggleEdge = new wxButton( this, wxID_ANY, wxT("Enable / Disable Edge") );
	bSizerActions->Add( m_btnToggleEdge, 0, wxALL, 5 );
	bSizerActions->Add( new wxStaticText( this, wxID_ANY, wxT("Manual Offset (s):") ), 0, wxALIGN_CENTER_VERTICAL|wxLEFT, 10 );
	m_txtManualOffset = new wxTextCtrl( this, wxID_ANY, wxT("0.0"), wxDefaultPosition, wxSize( 100, -1 ) );
	bSizerActions->Add( m_txtManualOffset, 0, wxALL, 5 );
	m_btnApplyOffset = new wxButton( this, wxID_ANY, wxT("Apply Offset") );
	bSizerActions->Add( m_btnApplyOffset, 0, wxALL, 5 );
	m_btnRecalculate = new wxButton( this, wxID_ANY, wxT("Recalculate All") );
	bSizerActions->Add( m_btnRecalculate, 0, wxALL, 5 );
	bSizerRoot->Add( bSizerActions, 0, wxEXPAND, 0 );

	m_sdbSizer = new wxStdDialogButtonSizer();
	m_sdbSizerOK = new wxButton( this, wxID_OK );
	m_sdbSizer->AddButton( m_sdbSizerOK );
	m_sdbSizerCancel = new wxButton( this, wxID_CANCEL );
	m_sdbSizer->AddButton( m_sdbSizerCancel );
	m_sdbSizer->Realize();
	bSizerRoot->Add( m_sdbSizer, 0, wxALL|wxEXPAND, 5 );

	this->SetSizer( bSizerRoot );
	this->Layout();
	this->Centre( wxBOTH );

	m_btnToggleEdge->Connect( wxEVT_COMMAND_BUTTON_CLICKED, wxCommandEventHandler( timeSyncDialogBase::onToggleEdge ), NULL, this );
	m_btnApplyOffset->Connect( wxEVT_COMMAND_BUTTON_CLICKED, wxCommandEventHandler( timeSyncDialogBase::onApplyManualOffset ), NULL, this );
	m_btnRecalculate->Connect( wxEVT_COMMAND_BUTTON_CLICKED, wxCommandEventHandler( timeSyncDialogBase::onRecalculate ), NULL, this );
}

timeSyncDialogBase::~timeSyncDialogBase()
{
}

///////////////////////////////////////////////////////////////////////////

postProcessDialogBase::postProcessDialogBase( wxWindow* parent, wxWindowID id, const wxString& title, const wxPoint& pos, const wxSize& size, long style )
	: wxDialog( parent, id, title, pos, size, style )
{
	this->SetSizeHints( wxDefaultSize, wxDefaultSize );
	wxBoxSizer* bSizerRoot = new wxBoxSizer( wxVERTICAL );

	wxBoxSizer* bSizerPlugin = new wxBoxSizer( wxHORIZONTAL );
	bSizerPlugin->Add( new wxStaticText( this, wxID_ANY, wxT("Plugin:") ), 0, wxALIGN_CENTER_VERTICAL|wxALL, 5 );
	m_choicePlugin = new wxChoice( this, wxID_ANY );
	bSizerPlugin->Add( m_choicePlugin, 1, wxALL, 5 );
	bSizerRoot->Add( bSizerPlugin, 0, wxEXPAND, 0 );

	m_txtDescription = new wxStaticText( this, wxID_ANY, wxT("") );
	bSizerRoot->Add( m_txtDescription, 0, wxALL|wxEXPAND, 5 );

	wxStaticBoxSizer* sbSlots = new wxStaticBoxSizer( new wxStaticBox( this, wxID_ANY, wxT("Input Packet Mapping") ), wxVERTICAL );
	m_scrollSlots = new wxScrolledWindow( sbSlots->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize( -1, 150 ), wxBORDER_SUNKEN|wxVSCROLL );
	m_scrollSlots->SetScrollRate( 0, 10 );
	sbSlots->Add( m_scrollSlots, 1, wxALL|wxEXPAND, 5 );

	wxBoxSizer* bSizerSlotAssign = new wxBoxSizer( wxHORIZONTAL );
	m_btnClearOptional = new wxButton( sbSlots->GetStaticBox(), wxID_ANY, wxT("Clear Optional") );
	bSizerSlotAssign->Add( m_btnClearOptional, 0, wxALL, 5 );
	sbSlots->Add( bSizerSlotAssign, 0, wxEXPAND, 0 );
	bSizerRoot->Add( sbSlots, 0, wxALL|wxEXPAND, 5 );

	wxStaticBoxSizer* sbParams = new wxStaticBoxSizer( new wxStaticBox( this, wxID_ANY, wxT("Parameters (JSON)") ), wxVERTICAL );
	wxBoxSizer* bSizerParamTools = new wxBoxSizer( wxHORIZONTAL );
	m_btnConfigParams = new wxButton( sbParams->GetStaticBox(), wxID_ANY, wxT("Configure Parameters...") );
	bSizerParamTools->Add( m_btnConfigParams, 0, wxLEFT|wxRIGHT|wxTOP, 5 );
	sbParams->Add( bSizerParamTools, 0, wxEXPAND, 0 );
	m_txtParamsJson = new wxTextCtrl( sbParams->GetStaticBox(), wxID_ANY, wxT("{}"), wxDefaultPosition, wxSize( -1, 110 ), wxTE_MULTILINE );
	sbParams->Add( m_txtParamsJson, 1, wxALL|wxEXPAND, 5 );
	bSizerRoot->Add( sbParams, 0, wxALL|wxEXPAND, 5 );

	m_gaugeProgress = new wxGauge( this, wxID_ANY, 100 );
	bSizerRoot->Add( m_gaugeProgress, 0, wxALL|wxEXPAND, 5 );

	m_txtLog = new wxTextCtrl( this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE|wxTE_READONLY );
	bSizerRoot->Add( m_txtLog, 1, wxALL|wxEXPAND, 5 );

	wxBoxSizer* bSizerButtons = new wxBoxSizer( wxHORIZONTAL );
	m_btnRun = new wxButton( this, wxID_ANY, wxT("Run") );
	m_btnCancel = new wxButton( this, wxID_ANY, wxT("Cancel") );
	m_btnCancel->Enable( false );
	m_btnClose = new wxButton( this, wxID_CLOSE, wxT("Close") );
	bSizerButtons->AddStretchSpacer( 1 );
	bSizerButtons->Add( m_btnRun, 0, wxALL, 5 );
	bSizerButtons->Add( m_btnCancel, 0, wxALL, 5 );
	bSizerButtons->Add( m_btnClose, 0, wxALL, 5 );
	bSizerRoot->Add( bSizerButtons, 0, wxEXPAND, 0 );

	this->SetSizer( bSizerRoot );
	this->Layout();
	this->Centre( wxBOTH );

	m_choicePlugin->Connect( wxEVT_COMMAND_CHOICE_SELECTED, wxCommandEventHandler( postProcessDialogBase::onPluginSelected ), NULL, this );
	m_btnClearOptional->Connect( wxEVT_COMMAND_BUTTON_CLICKED, wxCommandEventHandler( postProcessDialogBase::onClearOptionalSlots ), NULL, this );
	m_btnConfigParams->Connect( wxEVT_COMMAND_BUTTON_CLICKED, wxCommandEventHandler( postProcessDialogBase::onConfigureParams ), NULL, this );
	m_btnRun->Connect( wxEVT_COMMAND_BUTTON_CLICKED, wxCommandEventHandler( postProcessDialogBase::onRunPlugin ), NULL, this );
	m_btnCancel->Connect( wxEVT_COMMAND_BUTTON_CLICKED, wxCommandEventHandler( postProcessDialogBase::onCancelPlugin ), NULL, this );
	m_btnClose->Connect( wxEVT_COMMAND_BUTTON_CLICKED, wxCommandEventHandler( postProcessDialogBase::onCloseDialog ), NULL, this );
}

postProcessDialogBase::~postProcessDialogBase()
{
}
