/*
 * Copyright 2021 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
// ReSharper disable CppMemberFunctionMayBeConst
// ReSharper disable CppMemberFunctionMayBeStatic
// ReSharper disable CppParameterMayBeConstPtrOrRef
#include "mainframe.h"

#include <wx/aboutdlg.h>
#include <wx/config.h>
#include <wx/datetime.h>

#include <filesystem>
#include <string>

#include "mdf/mdfreader.h"
#include "mdf/mdflogstream.h"

#include "mdfviewer.h"
#include "mdfdocument.h"
#include "windowid.h"
#include "mpcolourscheme.h"

using namespace plot;

// ReSharper disable once CppUnusedIncludeDirective
namespace {
#include "img/app.xpm"
}


namespace mdf::viewer {

wxBEGIN_EVENT_TABLE(MainFrame, wxDocMDIParentFrame)
  EVT_UPDATE_UI(kIdSaveAttachment, MainFrame::OnUpdateNoDoc) // Disable the menu if no documents are open
 // EVT_UPDATE_UI(kIdShowGroupData, MainFrame::OnUpdateNoDoc)
 // EVT_UPDATE_UI(kIdShowChannelData, MainFrame::OnUpdateNoDoc)
  EVT_UPDATE_UI(kIdShowSrData, MainFrame::OnUpdateNoDoc)
 // EVT_UPDATE_UI(kIdPlotChannelData, MainFrame::OnUpdateNoDoc)
  EVT_UPDATE_UI_RANGE(kIdAddLinePlot, kIdAddDataGrid, MainFrame::OnUpdateNoDoc)
  EVT_MENU(wxID_ABOUT, MainFrame::OnAbout)
  EVT_CLOSE(MainFrame::OnClose)
  EVT_DROP_FILES(MainFrame::OnDropFiles)
  EVT_TIMER(kIdMainFrameTimer, MainFrame::OnTimer)
  EVT_MENU_RANGE(kIdAppearanceSystem, kIdAppearanceLight, MainFrame::OnAppearance)
  EVT_MENU_RANGE(kIdSystemColor, kIdCaviarColor, MainFrame::OnGraphColor)
wxEND_EVENT_TABLE()

MainFrame::MainFrame(const wxString& title, const wxPoint& start_pos, const wxSize& start_size, bool maximized)
    : wxDocMDIParentFrame(wxDocManager::GetDocumentManager(), nullptr, wxID_ANY, title,
      start_pos, start_size) {

  wxIcon app{wxICON(app)};
  SetIcon(app);

  wxWindow::SetName("MdfTopWindow");

#if (_MSC_VER)
  wxTopLevelWindowMSW::Maximize(maximized);
 #else
  wxTopLevelWindowNative::Maximize(maximized);
#endif
  wxWindow::DragAcceptFiles(true);

  auto* app_config = wxConfig::Get();
  auto* doc_manager = wxDocManager::GetDocumentManager();

    // Config File
  auto* menu_file = new wxMenu;
  menu_file->Append(wxID_NEW);
  menu_file->Append(wxID_OPEN);
  menu_file->Append(wxID_CLOSE);
  menu_file->AppendSeparator();
  menu_file->Append(wxID_SAVE);
  menu_file->Append(wxID_SAVEAS);
  menu_file->AppendSeparator();
  menu_file->Append(wxID_EXIT);

  doc_manager->FileHistoryUseMenu(menu_file);
  doc_manager->FileHistoryLoad(*app_config);

  // LAYER
  auto* menu_layer = new wxMenu;
  menu_layer->Append(kIdAddLinePlot, "Add Line Plot");
  menu_layer->Append(kIdAddAlphaNumeric, "Add Alpha Numeric");
  menu_layer->Append(kIdAddDataGrid, "Add Data Grid");

  // BLOCK_OPERATIONS
  auto* menu_block = new wxMenu;
  //menu_block->Append(kIdShowGroupData, "Show Group Data");
  //menu_block->Append(kIdShowChannelData, "Show Channel Data");
  //menu_block->AppendSeparator();
  //menu_block->Append(kIdPlotChannelData, "Plot Channel Data");
  menu_block->AppendSeparator();
  menu_block->Append(kIdSaveAttachment, "Save Attachment File");

  // SYSTEM COLOR
  auto* menu_system_color = new wxMenu;
  menu_system_color->AppendRadioItem(kIdAppearanceSystem,
    "System Mode","Let the system choose the light or dark mode");
  menu_system_color->AppendRadioItem(kIdAppearanceDark,
    "Dark Mode", "Select the dark mode");
  menu_system_color->AppendRadioItem(kIdAppearanceLight,
    "Light Mode", "Select the light mode");

  auto& main = wxGetApp();
  switch (main.GetAppearance()) {
    case wxApp::Appearance::System:
      menu_system_color->Check(kIdAppearanceSystem, true);
      break;

    case wxApp::Appearance::Dark:
      menu_system_color->Check(kIdAppearanceDark, true);
      break;

    case wxApp::Appearance::Light:
      menu_system_color->Check(kIdAppearanceLight, true);
      break;

    default:
      break;
  }

  // GRAPH COLOR SCHEME
  auto* menu_graph_color = new wxMenu;
  menu_graph_color->AppendRadioItem(kIdSystemColor, "System Colours",
    "Let the system colours define the graph colours.");
  menu_graph_color->AppendRadioItem(kIdLightColor, "Light Colours",
    "Classic Window colour for the graph. Typical outdoor use.");
  menu_graph_color->AppendRadioItem(kIdDarkColor, "Dark Colours",
    "Dark colours for the graphs. Typical developer use.");
  menu_graph_color->AppendRadioItem(kIdNoirColor, "Noir Colours",
    "Dark grey colours for the graph. Easy on the eyes.");
  menu_graph_color->AppendRadioItem(kIdCaviarColor, "Caviar Colours",
    "Dark blue colours for the graph. Best visibility.");

  // ReSharper disable once CppTooWideScope
  const mp_Colour_Scheme mp_scheme = mpColourScheme::Instance().GetColourScheme();

  switch (mp_scheme) {
    case mp_Colour_Scheme::SystemMode:
      menu_graph_color->Check(kIdSystemColor, true);
      break;

    case mp_Colour_Scheme::LightMode:
      menu_graph_color->Check(kIdLightColor, true);
      break;

    case mp_Colour_Scheme::DarkMode:
      menu_graph_color->Check(kIdDarkColor, true);
      break;

    case mp_Colour_Scheme::NoirMode:
      menu_graph_color->Check(kIdNoirColor, true);
      break;

    case mp_Colour_Scheme::CaviarMode:
      menu_graph_color->Check(kIdCaviarColor, true);
      break;

    default:
      break;
  }

  auto* menu_appearance = new wxMenu;
  menu_appearance->AppendSubMenu(menu_system_color, "System Colors");
  menu_appearance->AppendSubMenu(menu_graph_color, "Graph Colors");

  // ABOUT
  auto* menu_about = new wxMenu;
  menu_about->Append(kIdOpenLogFile, "Open Log File");
  //menu_about->Append(kIdGnuPlotDownloadPage, "GnuPlot Download Page");
  menu_about->AppendSeparator();
  menu_about->Append(wxID_ABOUT, wxGetStockLabel(wxID_ABOUT));

  auto* menu_bar = new wxMenuBar;
  menu_bar->Append(menu_file, "Configuration");
  menu_bar->Append(menu_layer, "Layer");
  menu_bar->Append(menu_block, "Data");
  menu_bar->Append(menu_appearance, "Appearance");
  menu_bar->Append(menu_about, wxGetStockLabel(wxID_HELP));
  wxFrameBase::SetMenuBar(menu_bar);

  auto* status_bar = new wxStatusBar(this);
  constexpr int status_bar_widths[2] = {-1, 100};
  status_bar->SetFieldsCount(2, status_bar_widths);
  constexpr int status_bar_styles[2] = {wxSB_NORMAL, wxSB_SUNKEN};
  status_bar->SetStatusStyles(2, status_bar_styles);
  wxDocMDIParentFrame::SetStatusBar(status_bar);

  timer_ = new wxTimer(this, kIdMainFrameTimer);
  const bool start_timer = timer_->Start(1000);
  if (!start_timer) {
    MDF_ERROR() << "Failed to start main frame timer.";
  }
}

MainFrame::~MainFrame() {
  if (timer_ != nullptr && timer_->IsRunning()) {
    timer_->Stop();
  }
  if (timer_ != nullptr) {
    delete timer_;
  }
}

MdfDocument* MainFrame::GetDoc() const {
  auto* man = wxDocManager::GetDocumentManager();
  auto* doc = man != nullptr ? man->GetCurrentDocument() : nullptr;
  return dynamic_cast<MdfDocument*>(doc);
}

void MainFrame::OnClose(wxCloseEvent &event) {

  // If the window is minimized. Do not save as last position

  if (!IsIconized()) {
    bool maximized = IsMaximized();
    wxPoint end_pos = GetPosition();
    wxSize end_size = GetSize();
    auto* app_config = wxConfig::Get();

    if (maximized) {
      app_config->Write("/MainWin/Max",maximized);
    } else {
      app_config->Write("/MainWin/X", end_pos.x);
      app_config->Write("/MainWin/Y", end_pos.y);
      app_config->Write("/MainWin/XWidth", end_size.x);
      app_config->Write("/MainWin/YWidth", end_size.y);
      app_config->Write("/MainWin/Max", maximized);
    }
  }
  if (wxDocManager* man = wxDocManager::GetDocumentManager(); man != nullptr) {
    wxDocVector docs = man->GetDocumentsVector();
    for (wxDocument* doc : docs) {
      auto* mdf_doc = dynamic_cast<MdfDocument*>(doc);
      if (mdf_doc == nullptr) {
        continue;
      }
      auto& config = mdf_doc->GetConfiguration();
      auto& layers = config.GetLayers();
      for (auto& layer : layers) {
        LayerWindow* layer_window = layer.GetLayerWindow();
        if (layer_window != nullptr) {
          layer_window->SetLayer(nullptr);
        }
      }
    }
  }

  event.Skip(true);
  if (timer_ != nullptr && timer_->IsRunning()) {
    timer_->Stop();
  }
}

void MainFrame::OnAbout(wxCommandEvent&) {
  wxAboutDialogInfo info;
  info.SetName("MDF Viewer");
  info.SetVersion("1.0");
  info.SetDescription("Simple MDF file viewer.");

  wxArrayString devs;
  devs.push_back("Ingemar Hedvall");
  info.SetDevelopers(devs);

  info.SetCopyright("(C) 2021 Ingemar Hedvall");
  info.SetLicense("MIT License (https://opensource.org/licenses/MIT)\n"
      "Copyright 2021 Ingemar Hedvall\n"
      "\n"
      "Permission is hereby granted, free of charge, to any person obtaining a copy of this\n"
      "software and associated documentation files (the \"Software\"),\n"
      "to deal in the Software without restriction, including without limitation the rights to use, copy,\n"
      "modify, merge, publish, distribute, sublicense, and/or sell copies of the Software,\n"
      "and to permit persons to whom the Software is furnished to do so, subject to the following conditions:\n"
      "\n"
      "The above copyright notice and this permission notice shall be included in all copies or substantial\n"
      "portions of the Software.\n"
      "\n"
      "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,\n"
      "INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR\n"
      "PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,\n"
      "DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR\n"
      "IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE."
  );
  if (!info.HasIcon()) {
    wxIcon app (wxICON(app));
    info.SetIcon(app);
  }

  wxAboutBox(info);
}

void MainFrame::OnUpdateNoDoc(wxUpdateUIEvent &event) {
  const auto* man = wxDocManager::GetDocumentManager();
  const auto* doc = man != nullptr ? man->GetCurrentDocument() : nullptr;
  event.Enable(doc != nullptr);

}

// ReSharper disable once CppParameterMayBeConstPtrOrRef
void MainFrame::OnDropFiles(wxDropFilesEvent& event) {
  const int count = event.GetNumberOfFiles();
  const auto* list = event.GetFiles();
  auto* man = wxDocManager::GetDocumentManager();
  if (count <= 0 || list == nullptr || man == nullptr)  {
    return;
  }

  for (int ii = 0; ii < count; ++ii) {
    try {
      const auto& file = list[ii];
      std::filesystem::path p(file.ToStdWstring());
      if (!exists(p)) {
        continue;
      }
      const auto& u8str = p.u8string();
      const bool mdf = mdf::IsMdfFile(std::string(u8str.begin(), u8str.end()));
      if (!mdf) {
        continue;
      }
        // Check if the file already is open
      const auto* doc_exist = man->FindDocumentByPath(file);
      if (doc_exist != nullptr) {
        continue;
      }

      man->CreateDocument(file, wxDOC_SILENT);
    }
    catch (const std::exception&) {
      // Not much to do here
      continue;
    }
  }
}

// ReSharper disable once CppParameterMayBeConstPtrOrRef
void MainFrame::OnTimer(wxTimerEvent& event) {
  if (event.GetId() != kIdMainFrameTimer) {
    return;
  }
  const auto now = wxDateTime::Now();
  wxString new_time = now.FormatDate();
  new_time += " ";
  new_time += now.FormatTime();
  size_t count = new_time.size();
  // Removing seconds
  new_time.Truncate(count - 3);

  if (wxStatusBar* status_bar = GetStatusBar(); status_bar != nullptr) {
    const wxString old_time = status_bar->GetStatusText(1);
    if (new_time != old_time) {
      status_bar->SetStatusText(new_time, 1);
    }
  }
}

// ReSharper disable once CppParameterMayBeConstPtrOrRef
void MainFrame::OnAppearance(wxCommandEvent& event) {
  auto& app = wxGetApp();
  wxMenuBar* menu_bar  = GetMenuBar();
  if (menu_bar == nullptr) {
    MDF_ERROR() << "Menu bar is not initialized.";
    return;
  }

  wxApp::Appearance old_appearance = app.GetAppearance();
  wxApp::Appearance new_appearance;
  switch (event.GetId()) {
    case kIdAppearanceDark:
      new_appearance = wxApp::Appearance::Dark;
      break;

    case kIdAppearanceLight:
      new_appearance = wxApp::Appearance::Light;
      break;

    case kIdAppearanceSystem:
    default:
      new_appearance = wxApp::Appearance::System;
      break;
  }
  if (new_appearance != old_appearance) {
    if (auto* app_config = wxConfig::Get(); app_config != nullptr) {
      app_config->Write("MainWin/Appearance",
        static_cast<int>(new_appearance));
    }
    wxMessageBox(
      "You need to restart the application\n"
        "before the changes take effect.",
        "Restart the application",
        wxOK | wxCENTER | wxICON_INFORMATION);
  }
}

void MainFrame::OnGraphColor(wxCommandEvent& event) {
  wxMenuBar* menu_bar = GetMenuBar();
  if (menu_bar == nullptr) {
    PLOT_ERROR() << "Menu bar is not initialized.";
    return;
  }

  mp_Colour_Scheme old_scheme = mpColourScheme::Instance().GetColourScheme();
  mp_Colour_Scheme new_scheme;
  switch (event.GetId()) {
    case kIdLightColor:
      new_scheme = mp_Colour_Scheme::LightMode;
      break;

    case kIdDarkColor:
      new_scheme = mp_Colour_Scheme::DarkMode;
      break;

    case kIdNoirColor:
      new_scheme = mp_Colour_Scheme::NoirMode;
      break;

    case kIdCaviarColor:
      new_scheme = mp_Colour_Scheme::CaviarMode;
      break;

    case kIdSystemColor:
    default:
      new_scheme = mp_Colour_Scheme::SystemMode;
      break;
  }
  if (new_scheme != old_scheme) {
    if (auto* app_config = wxConfig::Get(); app_config != nullptr) {
      app_config->Write("/MainWin/GraphColor", static_cast<int>(new_scheme));
    }
    wxMessageBox(
      "You need to restart the application\n"
        "before the changes take effect.",
        "Restart the application",
        wxOK | wxCENTER | wxICON_INFORMATION);
  }
}


}  // namespace mdf::viewer