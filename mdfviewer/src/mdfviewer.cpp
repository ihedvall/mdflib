/*
 * Copyright 2021 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
// ReSharper disable CppMemberFunctionMayBeConst
#include <filesystem>
#include <codecvt>
#include <locale>
#define BOOST_LOCALE_HIDE_AUTO_PTR

#include <util/logconfig.h>
#include <util/logstream.h>
#include <wx/config.h>
#include <wx/docview.h>
#include <wx/utils.h>
#include <wx/wx.h>

#include <boost/asio.hpp>
#include <boost/filesystem.hpp>
#include <boost/process.hpp>

#include "mainframe.h"
#include "mdf/mdflogstream.h"
#include "mdfdocument.h"
#include "mdfview.h"
#include "mdfviewer.h"
#include "mpcolourscheme.h"
#include "plot/plotlogstream.h"
#include "windowid.h"

namespace {


}
using namespace util::log;
using namespace plot;

wxIMPLEMENT_APP(mdf::viewer::MdfViewer);
namespace {

void MdfLogFunc(const MdfLocation& location, mdf::MdfLogSeverity severity,
             const std::string& text) {
  auto &log_config = LogConfig::Instance();
  LogMessage message;
  message.message = text;
  message.severity = static_cast<LogSeverity>(severity);
  message.line = location.line;
  message.column = location.column;
  message.file = location.file;
  message.function = location.function;
  log_config.AddLogMessage(message);
}

void PlotLogFunc(const std::source_location& location, PlotLogSeverity severity,
             const std::string& text) {
  auto &log_config = LogConfig::Instance();
  LogMessage message;
  message.message = text;
  message.severity = static_cast<LogSeverity>(severity);
  message.line = location.line();
  message.column = location.column();
  message.file = location.file_name();
  message.function = location.function_name();

  log_config.AddLogMessage(message);
}

void NoLog(const MdfLocation& location, mdf::MdfLogSeverity severity,
           const std::string& text) {
}

} // end namespace

namespace mdf::viewer {

wxBEGIN_EVENT_TABLE(MdfViewer, wxApp)
  EVT_UPDATE_UI(kIdOpenLogFile,MdfViewer::OnUpdateOpenLogFile)
  EVT_MENU(kIdOpenLogFile, MdfViewer::OnOpenLogFile)
  // EVT_UPDATE_UI(kIdGnuPlotDownloadPage,MdfViewer::OnUpdateGnuPlotDownloadPage)
  // EVT_MENU(kIdGnuPlotDownloadPage, MdfViewer::OnGnuPlotDownloadPage)
wxEND_EVENT_TABLE()

bool MdfViewer::OnInit() {

  if (!wxApp::OnInit()) {
    return false;
  }

  if (wxImage::FindHandler(wxBITMAP_TYPE_PNG) == nullptr) {
    wxImage::AddHandler(new wxPNGHandler);
  }
  if (wxImage::FindHandler(wxBITMAP_TYPE_XPM) == nullptr) {
    wxImage::AddHandler(new wxXPMHandler);
  }
  if (wxImage::FindHandler(wxBITMAP_TYPE_ICO) == nullptr) {
    wxImage::AddHandler(new wxICOHandler);
  }
  // Setup correct localization when formatting date and times
  //boost::locale::generator gen;

  std::locale::global(std::locale(""));
  std::cout.imbue(std::locale::classic());
  std::wcout.imbue(std::locale::classic());

    // Setup system basic configuration
  SetVendorDisplayName("MdfLib");
  SetVendorName("MdfLib");
  SetAppName("MdfViewer");
  SetAppDisplayName("MDF File Viewer");

  // Set up the log file.
  auto& log_config = LogConfig::Instance();
  log_config.Type(LogType::LogToFile);
  log_config.SubDir("mdflib/log");
  log_config.BaseName("mdfviewer");
  log_config.CreateDefaultLogger();
  LOG_INFO() << "Log File created. Path: " << log_config.GetLogFile();

  MdfLogStream::SetLogFunction1(MdfLogFunc);
  PlotLogStream::SetLogFunction(PlotLogFunc);

  notepad_ = FindNotepad();

  // Find the path to the 'gnuplot.exe'
  /*
  try {
    auto gp = boost::process::environment::find_executable("gnuplot");
    gnuplot_ = gp.string();
    LOG_INFO() << "GnuPlot found. Path: " << gnuplot_;
  } catch(const std::exception& ) {
    gnuplot_.clear();
    LOG_INFO() << "GnuPlot was not found.";
  }
*/
  // Create a temporary directory for this app
  try {
    auto temp_dir = std::filesystem::temp_directory_path();
    auto unique = boost::filesystem::unique_path("MdfViewer%%%%");
    temp_dir.append(unique.string());
    remove_all(temp_dir);
    create_directories(temp_dir);
    my_temp_dir_ = temp_dir.string();
    LOG_INFO() << "Create a temporary directory. Path: " << my_temp_dir_;
  } catch (const std::exception& error) {
    LOG_ERROR() << "Error when creating temporary directory. Error:" << error.what();
  }

  int appearance = static_cast<int>(Appearance::System);
  int graph_color = static_cast<int>(mp_Colour_Scheme::SystemMode);
  wxPoint start_pos(wxDefaultPosition);
  wxSize start_size(wxDefaultSize);
  bool maximized = false;
  if (auto* app_config = wxConfig::Get(); app_config != nullptr ) {
    appearance_ = static_cast<Appearance>(app_config->Read(
            "/MainWin/Appearance", appearance));
    graph_color = app_config->Read("/MainWin/GraphColor", graph_color);
    app_config->Read("/MainWin/X",&start_pos.x, wxDefaultPosition.x);
    app_config->Read("/MainWin/Y",&start_pos.y, wxDefaultPosition.x);

    app_config->Read("/MainWin/XWidth",&start_size.x, 1200);
    app_config->Read("/MainWin/YWidth",&start_size.y, 800);

    app_config->Read("/MainWin/Max",&maximized, maximized);
  }

  const AppearanceResult result = SetAppearance(appearance_);
  if (result == AppearanceResult::Failure) {
    LOG_ERROR() << "Failed to set the appearance. Appearance: " << appearance;
  } else if (result == AppearanceResult::CannotChange) {
    LOG_INFO() << "Cannot change appearance. Appearance: " << appearance;
  }
  mpColourScheme::SetColourScheme(static_cast<mp_Colour_Scheme>(graph_color));

  auto* doc_manager = new wxDocManager;
  new wxDocTemplate(doc_manager, "MDF or Config File","*.mdx;*.mf4;*.mdf;*.mf3;*.dat","",
                                         "mdx;mf4;mdf;mf3;dat","MDFViewer","MDF Viewer",
                                         wxCLASSINFO(MdfDocument), wxCLASSINFO(MdfView));
  //doc_manager->SetMaxDocsOpen(1);

  auto* frame = new MainFrame(GetAppDisplayName(), start_pos, start_size, maximized);
  SetTopWindow(frame);
  frame->Show(true);

  return true;
}

int MdfViewer::OnExit() {
  LOG_INFO() << "Closing application";

  auto* app_config = wxConfig::Get();
  auto* doc_manager = wxDocManager::GetDocumentManager();
  doc_manager->FileHistorySave(*app_config);
  delete doc_manager;
  LOG_INFO() << "Saved file history.";

  try {
    std::filesystem::remove_all(my_temp_dir_);
    LOG_INFO() << "Removed temporary directory. Path: " << my_temp_dir_;
  } catch (const std::exception&) {
    LOG_ERROR() << "Failed to remove temporary directory. Path: " << my_temp_dir_;
  }

  MdfLogStream::SetLogFunction1(NoLog);
  auto& log_config = LogConfig::Instance();
  log_config.DeleteLogChain();
  return wxApp::OnExit();
}

void MdfViewer::OnOpenLogFile(wxCommandEvent& event) {
  auto& log_config = LogConfig::Instance();
  std::string logfile = log_config.GetLogFile();
  OpenFile(logfile);

}

void MdfViewer::OnUpdateOpenLogFile(wxUpdateUIEvent &event) {
  if (notepad_.empty()) {
    event.Enable(false);
    return;
  }

  auto& log_config = LogConfig::Instance();
  std::string logfile = log_config.GetLogFile();
  try {
    std::filesystem::path p(logfile);
    const bool exist = exists(p);
    event.Enable(exist);
  } catch (const std::exception&) {
    event.Enable(false);
  }
}

// ReSharper disable once CppMemberFunctionMayBeStatic
void MdfViewer::OnGnuPlotDownloadPage(wxCommandEvent& event) {
  wxLaunchDefaultBrowser("http://www.gnuplot.info/",
                         wxBROWSER_NEW_WINDOW);
}

// ReSharper disable once CppMemberFunctionMayBeStatic
void MdfViewer::OnUpdateGnuPlotDownloadPage(wxUpdateUIEvent &event) {
   event.Enable( true /* gnuplot_.empty() */ );
}


void MdfViewer::OpenFile(const std::string& filename) {
  if (!notepad_.empty()) {
     std::vector<std::string> args = { filename };
     boost::process::process proc(ctx_, notepad_, args);
     proc.detach();
  }
}

}


