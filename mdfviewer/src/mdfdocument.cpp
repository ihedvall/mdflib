/*
 * Copyright 2021 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
// ReSharper disable CppMemberFunctionMayBeConst
#include "mdfdocument.h"

#include <sstream>
#include <cstdint>
#include <filesystem>
#include <algorithm>
#include <ranges>


#include <boost/asio.hpp>
#include <boost/process.hpp>
#include <boost/filesystem.hpp>
#include <boost/algorithm/string/predicate.hpp>

#include <wx/msgdlg.h>

#include "util/logstream.h"
#include "util/csvwriter.h"

#include "mdf/isamplereduction.h"
#include "mdf/mdflogstream.h"

#include "mdf3file.h"
#include "mdf4file.h"

#include "windowid.h"
#include "mdfviewer.h"

#include "channelobserverframe.h"
#include "samplereductionframe.h"
#include "cn4block.h"
#include "mainframe.h"
#include "mdfview.h"
#include "childframe.h"
#include "displaywindow.h"

using namespace util::log;

using namespace mdf;
using namespace mdf::detail;
using namespace std::filesystem;
using namespace boost::algorithm;
using namespace plot;

namespace {


/**
 * Creates a CSV file using sample observers as input.
 *
 * The CSV file is created in the applications temporary directory and the file name is unique.
 * Note that if the observer list only have one channel, the file will add the samples as first column.
 * The same applies if the first channel not is a master channel.
 * @param list Sample observer list containing samples.
 * @return Full path (ANSI coding) to the created file or an empty string if the function fails.
 */
std::string CreateCsvFile(const mdf::ChannelObserverList& list) {
  if (list.empty()) {
    LOG_ERROR() << "No observers in the list.";
    return "";
  }

  const auto& app = wxGetApp();
  std::string csv_file;
  try {
    path temp_file(app.GetMyTempDir());
    const auto unique  = boost::filesystem::unique_path();
    temp_file.append(unique.string());
    temp_file.replace_extension(".csv");
    csv_file = temp_file.generic_string();
  } catch (const std::exception& error) {
    LOG_ERROR() << "Failed to create the CSV file. Error: " << error.what();
  }

 util::plot::CsvWriter csv(csv_file);

  const bool master = list.size() > 1 && list[0]->IsMaster();

  // Add the header first
  if (!master) {
    // First column is sample number
    csv.AddColumnHeader("Sample", "");
  }
  for (const auto& channel : list) {
     csv.AddColumnHeader(channel->Name(),channel->Unit());
  }
  csv.AddRow();
  // Add the samples
  for (size_t sample = 0; sample < list[0]->NofSamples(); ++sample) {
    // Add the sample number first
    if (!master) {
      // First column is sample number
      csv.AddColumnValue(sample);
    }
    for (const auto& channel : list) {
      std::string value;
      const bool valid  = channel->GetEngValue(sample, value); // Note that we may lose some digits here
      csv.AddColumnValue(valid ? value : "");
    }
    csv.AddRow();
  }

 return csv_file;
}

std::string CreateGnuPlotFile(const mdf::ChannelObserverList& list, const std::string& csv_file, const std::string& title) {
  if (list.empty() || csv_file.empty()) {
    LOG_ERROR() << "No CSV file or observer list is empty.";
    return "";
  }

  std::string gp_file;
  try {
    std::filesystem::path p(csv_file);
    p.replace_extension(".gp");
    gp_file = p.generic_string();
  } catch(const std::exception&) {
    LOG_ERROR() << "Failed to create gnuplot file. CSV File: " << csv_file;
  }
  const bool master = list.size() > 1 && list[0]->IsMaster();
  std::FILE* file = fopen(gp_file.c_str(), "wt");
  std::ostringstream x_label;
  std::ostringstream y_label;
  if (!master) {
    x_label << "Sample";
    y_label << list[0]->Name();
    if (!list[0]->Unit().empty()) {
      y_label << " [" << list[0]->Unit() << "]";
    }
  } else {
    x_label << list[0]->Name();
    if (!list[0]->Unit().empty()) {
      x_label << " [" << list[0]->Unit() << "]";
    }

    y_label << list[1]->Name();
    if (!list[1]->Unit().empty()) {
      y_label << " [" << list[1]->Unit() << "]";
    }
  }

  if (file != nullptr) {
    fprintf(file, "set terminal wxt noenhanced title \"%s\" size 1200, 1000\n", title.c_str());
    fprintf(file, "set datafile separator comma\n");
    fprintf(file, "set key outside autotitle columnheader\n");
    fprintf(file, "set xlabel \"%s\"\n", x_label.str().c_str());
    fprintf(file, "set ylabel \"%s\"\n", y_label.str().c_str());
    fprintf(file, "set autoscale\n");
    fprintf(file, "plot \"%s\" using 1:2 with lines\n",csv_file.c_str());
    fprintf(file, "exit\n");
    fclose(file);
  }
  return gp_file;
}

} // end namespace

namespace mdf::viewer {
wxDEFINE_EVENT(SAMPLE_UPDATE_EVENT, wxCommandEvent);
wxIMPLEMENT_DYNAMIC_CLASS(MdfDocument, wxDocument) // NOLINT

wxBEGIN_EVENT_TABLE(MdfDocument, wxDocument) // NOLINT
  EVT_UPDATE_UI(kIdSaveAttachment, MdfDocument::OnUpdateSaveAttachment)
  EVT_MENU(kIdSaveAttachment, MdfDocument::OnSaveAttachment)
  // EVT_UPDATE_UI(kIdShowGroupData, MdfDocument::OnUpdateShowGroupData)
  // EVT_MENU(kIdShowGroupData, MdfDocument::OnShowGroupData)
  // EVT_UPDATE_UI(kIdShowChannelData, MdfDocument::OnUpdateShowChannelData)
  // EVT_MENU(kIdShowChannelData, MdfDocument::OnShowChannelData)
  EVT_UPDATE_UI(kIdShowSrData, MdfDocument::OnUpdateShowSrData)
  EVT_MENU(kIdShowSrData, MdfDocument::OnShowSrData)
  // EVT_UPDATE_UI(kIdPlotChannelData, MdfDocument::OnUpdatePlotChannelData)
  // EVT_MENU(kIdPlotChannelData, MdfDocument::OnPlotChannelData)
  EVT_MENU(kIdAddLinePlot, MdfDocument::OnAddLinePlot)
  EVT_MENU(kIdAddAlphaNumeric, MdfDocument::OnAddAlphaNumeric)
  EVT_MENU(kIdAddDataGrid, MdfDocument::OnAddDataGrid)
wxEND_EVENT_TABLE()

MdfDocument::MdfDocument()
  : reader_thread_(this),
    main_thread_id_(std::this_thread::get_id()) {
  modify_timer_.Bind(wxEVT_TIMER, &MdfDocument::OnModifyTimer, this);
  modify_timer_.Start(1000);
  Bind(SAMPLE_UPDATE_EVENT, &MdfDocument::OnSampleUpdate, this);
}

MdfDocument::~MdfDocument() {
  modify_timer_.Stop();
  modify_timer_.Unbind(wxEVT_TIMER, &MdfDocument::OnModifyTimer, this);

  // Close all ObserverFrame
  wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst();
  std::vector<wxWindow*>  win_list;
  while (node)
  {
    wxWindow* win = node->GetData();
    // do something with "win"
    if (auto* obs_win = dynamic_cast<ChannelObserverFrame*>(win);obs_win != nullptr) {
      win_list.push_back(win);
    }
    if (auto* sr_win = dynamic_cast<SampleReductionFrame*>(win);sr_win != nullptr) {
      win_list.push_back(win);
    }
    node = node->GetNext();
  }
  for (auto* obs : win_list) {
    if (obs != nullptr) {
      obs->Close(true);
    }
  }
}
bool MdfDocument::OnOpenDocument(const wxString &filename) {
  std::wstring config_file;
  std::wstring mdf_file;
  bool config_exists = false;

  try {
      // Check file type
    const path fullname(filename.ToStdWstring());
    const std::wstring extension = fullname.extension().wstring();
    const bool mdf = iequals(extension, L".mdf") ||
                     iequals(extension, L".mf4") ||
                     iequals(extension, L".mf3") ||
                     iequals(extension, L".dat");

    if (iequals(extension, L".mdx") ) {
      // Configuration file. Assume XML format
      config_file = fullname.wstring();
      config_exists = exists(fullname);
    } else if (mdf) {
      // Create a configuration file with the MDF file name with mdx extension.
      path mdx_file = fullname.parent_path();
      mdx_file /= fullname.stem();
      mdx_file += path(".mdx");
      config_file = mdx_file.wstring();

      mdf_file = fullname.wstring();
    } else {
      throw std::runtime_error("The file is not an MDF nor MDX file");
    }
  } catch (const std::exception &error) {

    LOG_ERROR() << "File extension error. Error: " << error.what()
                << ", File: " << filename;
    wxMessageBox(wxString("The file is not an MDF nor an MDX file"),
             wxString("Error Open File"),
             wxOK | wxCENTRE | wxICON_ERROR);
    return false;
  }

  const bool ok = config_exists ? wxDocument::OnOpenDocument(config_file) :
          wxDocument::OnNewDocument();
  SetConfigFilename(config_file);
  if (!mdf_file.empty()) {
    AddMdfFile(mdf_file, false);
    // If it is a new config file, treat it as a temporary configuration.
    // Only save if it if any layouts are added.
    if (!config_exists) {
      original_configuration_ = configuration_;
    }

    UpdateAllViews();
  }

  return ok;
}

void MdfDocument::SetConfigFilename(const std::wstring& filename) {
  try {
    const path old_name(configuration_.GetFilename());
    const std::string old_stem = old_name.stem().string();

    const path fullname(filename);
    const std::string stem = fullname.stem().string();
    configuration_.SetFilename(filename);
    const std::string& name = configuration_.GetName();
    if (name.empty()) {
      configuration_.SetName(stem);
    } else if (iequals(name, old_stem)) {
      // If the name is the same as the old stem,
      // change the name to the new stem.
      configuration_.SetName(stem);
    }
    SetFilename(filename); // Update wxDocument
    SetTitle(configuration_.GetName());
  } catch (const std::exception& error) {
    const wxString file(filename);
    LOG_ERROR() << "Failed to set file name. Error: " << error.what()
       << ", File: " << file;
  }
}

void MdfDocument::AddMdfFile(const std::wstring& filename,
  bool add_reader_only) {
  [[maybe_unused]] wxBusyCursor wait;
  const std::wstring fname = Configuration::FindFile(filename);
  const bool add = reader_thread_.AddMdfFile(fname);
  if (!add_reader_only && add) {
    configuration_.AddFile(fname);
  }
}

MdfView* MdfDocument::GetMdfView() const {
  return dynamic_cast<MdfView*>(GetFirstView());
}

DisplayWindow* MdfDocument::GetDisplayWindow() const {
  MdfView* view = GetMdfView();
  if (view == nullptr) {
    return nullptr;
  }
  ChildFrame* frame = view->GetChildFrame();
  return frame->GetDisplayWindow();
}

ConfigWindow* MdfDocument::GetConfigWindow() const {
  MdfView* view = GetMdfView();
  if (view == nullptr) {
    return nullptr;
  }
  ChildFrame* frame = view->GetChildFrame();
  return frame->GetConfigWindow();
}

size_t MdfDocument::GetNofDocs() const {
  const wxDocManager* manager = GetDocumentManager();
  if (manager == nullptr) {
    return 0;
  }
  const std::vector<wxDocument*> doc_list = manager->GetDocumentsVector();
  return doc_list.size();
}

MdfBlock* MdfDocument::GetBlock(const MdfReader* reader, int64_t id) {
  if (reader == nullptr) {
    return nullptr;
  }
  const MdfFile *file = reader->GetFile();
  if (file == nullptr || id < 0) {
    return nullptr;
  }

  MdfBlock* block = nullptr;
  if (file->IsMdf4()) {
    const auto *file4 = dynamic_cast<const Mdf4File *>(file);
    if (file4 != nullptr) {
      block = file4->Find(id);
    }
  } else {
    const auto *file3 = dynamic_cast<const Mdf3File *>(file);
    if (file3 != nullptr) {
      block = file3->Find(id);
    }
  }
  return block;
}

bool MdfDocument::DoSaveDocument(const wxString& file) {
  try {
    if (file.empty()) {
      throw std::runtime_error("File name is not defined (empy)");
    }

    const path fullname(file.ToStdWstring());
    const path directory = fullname.parent_path();
    create_directories(directory);
    configuration_.SetFilename(file.ToStdWstring());
    const bool save = configuration_.SaveXmlFile();
    if (!save) {
      throw std::runtime_error("Error saving configuration file");
    }
    original_configuration_ = configuration_;
  } catch (const std::exception& error) {
    LOG_ERROR() << "Error saving configuration. Error: " << error.what()
      << " .File: " << file;
    return false;
  }
  return true;
}

bool MdfDocument::DoOpenDocument(const wxString& file) {
  try {
    if (file.empty()) {
      throw std::runtime_error("File name is not defined (empy)");
    }
    const path fullname(file.ToStdWstring());
    if (!exists(fullname)) {
      throw std::runtime_error("File does not exist");
    }
    configuration_.SetFilename(file.ToStdWstring());
    const bool read = configuration_.ReadXmlFile();
    if (!read) {
      throw std::runtime_error("Error reading configuration file");
    }
    original_configuration_ = configuration_;

    RestoreConfiguration();

  } catch (const std::exception& error) {
    LOG_ERROR() << "Error opening document. Error: " << error.what()
      << " .File: " << file;
    return false;
  }
  return true;
}

void MdfDocument::OnSaveAttachment(wxCommandEvent &) {
  const ConfigData& data = GetLastConfigData();
  const int64_t block_index = data.BlockIndex();
  MdfReader* reader = data.Reader();
  if (reader == nullptr) {
    return;
  }
  const MdfBlock *block = GetBlock(reader, block_index);
  if (block == nullptr) {
    return;
  }
  const auto* at4 = dynamic_cast<const At4Block*>(block);
  if (at4 == nullptr) {
    return;
  }

  wxFileDialog save_dialog(wxGetActiveWindow(), "Select the file name for the attachment",
                           "",
                           wxString::FromUTF8(at4->FileName()),
                           "All Files (*.*)|*.*",
                           wxFD_OVERWRITE_PROMPT | wxFD_SAVE);
  auto ret = save_dialog.ShowModal();
  if (ret != wxID_OK) {
    return;
  }

  std::string filename = std::string(save_dialog.GetPath().mb_str(wxConvUTF8));
  const auto ok = reader->ExportAttachmentData(*at4, filename);
  if (!ok) {
    wxMessageBox("Failed to create the file.\nMore information in the log file.",
                 "File Save Error",
                 wxOK | wxCENTRE | wxICON_ERROR);
    return;
  }

  std::ostringstream open;
  open << "Do you want to open the file ?" << std::endl
    << "File: " << filename;
  auto o = wxMessageBox(wxString::FromUTF8(open.str()),"Open File",
                 wxYES_NO | wxNO_DEFAULT | wxCENTRE | wxICON_QUESTION);
  if (o == wxYES) {
    auto& app = wxGetApp();
    app.OpenFile(filename);
  }
}

void MdfDocument::OnUpdateSaveAttachment(wxUpdateUIEvent &event) {
  const ConfigData& data = GetLastConfigData();
  const int64_t block_index = data.BlockIndex();
  const MdfReader* reader = data.Reader();
  if (reader == nullptr) {
    return;
  }

  if (reader == nullptr) {
    event.Enable(false);
    return;
  }

  const MdfBlock *block = GetBlock(reader, block_index);
  if (block == nullptr) {
    event.Enable(false);
    return;
  }
  event.Enable(block->BlockType() == "AT");
}
/*
void MdfDocument::OnShowGroupData(wxCommandEvent &) {
  const ConfigData& data = GetLastConfigData();
  const int64_t block_index = data.BlockIndex();
  MdfReader* reader = data.Reader();
  MdfBlock *selected_block = GetBlock(reader, block_index);
  if (selected_block == nullptr || reader == nullptr) {
    return;
  }
  IDataGroup* dg = nullptr;
  IChannelGroup* cg = nullptr;
  if (selected_block->BlockType() == "DG") {
    dg = dynamic_cast<IDataGroup*>(selected_block);
    if (dg != nullptr) {
     auto cg_list = dg->ChannelGroups();
     if (!cg_list.empty()) {
       cg = cg_list[0];
     }
    }
  } else if (selected_block->BlockType() == "CG") {
    cg = dynamic_cast<IChannelGroup*>(selected_block);
    dg = const_cast<IDataGroup*>(cg->DataGroup());
  }
  if (dg == nullptr || cg == nullptr) {
    return;
  }

  auto* view = GetFirstView();
  if (view == nullptr) {
    return;
  }

  auto* parent = view->GetFrame();
  if (parent == nullptr) {
    return;
  }

  std::ostringstream title;
  if (!cg->Name().empty()) {
    title << cg->Name();
  }

  if (!dg->Description().empty()) {
    if (!title.str().empty()) {
      title << "/";
    }
    title << dg->Description();
  }

  if (!title.str().empty()) {
    title << "/";
  }
  title << reader->ShortName();

  auto observer_list = std::make_unique<mdf::ChannelObserverList>();
  CreateChannelObserverForChannelGroup(*dg, *cg, *observer_list);
  const bool read = reader->ReadData(*dg);
  if (!read) {
    wxMessageBox("The read failed.\nMore information in the log file.",
                 "Failed to Read Data Block", wxCENTRE | wxICON_ERROR);
    return;
  }
  auto data_frame = new ChannelObserverFrame(observer_list, parent, wxID_ANY, title.str());
  data_frame->Show();
}

void MdfDocument::OnUpdateShowGroupData(wxUpdateUIEvent &event) {
  const ConfigData& data = GetLastConfigData();
  const int64_t block_index = data.BlockIndex();
  const MdfReader* reader = data.Reader();
  event.Enable(false);
  if (reader == nullptr) {
    return;
  }


  const auto selected_block = GetBlock(reader, block_index);
  if (selected_block == nullptr) {
    return;
  }

  if (selected_block->BlockType() == "DG") {
    const auto* dg = dynamic_cast<const IDataGroup*>(selected_block);
    if (dg == nullptr) {
      return;
    }
    const auto cg_list = dg->ChannelGroups();
    event.Enable(cg_list.size() == 1);
  } else if (selected_block->BlockType() == "CG") {
    const auto* cg_block = dynamic_cast<const IChannelGroup*>(selected_block);
    if (cg_block == nullptr) {
      return;
    }
    bool enable = !cg_block->Channels().empty(); // No channels == VLSD CG block
    const auto channel_list = cg_block->Channels();
    for (const auto* channel : channel_list) {
      const auto* cn4 = dynamic_cast<const detail::Cn4Block*>(channel);
      if (cn4 == nullptr || cn4->DataLink() == 0) {
        continue;
      }
      const auto* block = GetBlock(reader, cn4->DataLink());
      if ( const auto* data_block_list = dynamic_cast<const DataListBlock*>(block);
           data_block_list != nullptr && data_block_list->DataSize() > 100'000'000) {
        enable = false;
        break;
      }
      if (const auto* data_block = dynamic_cast<const DataBlock*>(block);
          data_block != nullptr && data_block->DataSize() > 100'000'000) {
        enable = false;
        break;
      }
      if (const auto* vlsd_block = dynamic_cast<const Cg4Block*>(block);
          vlsd_block != nullptr && vlsd_block->NofDataBytes() > 100'000'000) {
        enable = false;
        break;
      }
    }

    event.Enable(enable);
  }

}

void MdfDocument::OnShowChannelData(wxCommandEvent &) {
  const ConfigData& data = GetLastConfigData();
  const int64_t block_index = data.BlockIndex();
  MdfReader* reader = data.Reader();
  if (reader == nullptr) {
    return;
  }
  const MdfFile* mdf_file = reader->GetFile();
  if (mdf_file == nullptr) {
    return;
  }

  const IChannel* channel = nullptr;
  const auto *selected_block = GetBlock(reader, block_index);
  if (selected_block != nullptr && selected_block->BlockType() == "CN") {
    channel = dynamic_cast<const IChannel*>(selected_block);
  }
  if (channel == nullptr) {
    return;
  }

  auto *data_group = mdf_file->FindParentDataGroup(*channel);
  if (data_group == nullptr) {
    return;
  }

  const auto *channel_group = data_group->FindParentChannelGroup(*channel);
  if (channel_group == nullptr) {
    return;
  }

  // Need to show the master channel as well as the data channel
  const auto* x_axis = channel_group->GetXChannel(*channel);
  // Need to show the master channel as well as the data channel

  auto* view = GetFirstView();
  if (view == nullptr) {
    return;
  }

  auto* parent = view->GetFrame();
  if (parent == nullptr) {
    return;
  }

  std::ostringstream title;
  if (!channel->Name().empty()) {
    title << channel->Name();
  }

  if (!channel_group->Name().empty()) {
    if (!title.str().empty()) {
      title << "/";
    }
    title << channel_group->Name();
  }

  if (!data_group->Description().empty()) {
    if (!title.str().empty()) {
      title << "/";
    }
    title << data_group->Description();
  }

  if (!title.str().empty()) {
    title << "/";
  }
  title << reader->ShortName();

  auto observer_list = std::make_unique<mdf::ChannelObserverList>();
  if (x_axis != nullptr && x_axis->Index() != channel->Index()) {
    observer_list->emplace_back(std::move(mdf::CreateChannelObserver(
        *data_group, *channel_group, *x_axis)));
  }
  observer_list->emplace_back(std::move(mdf::CreateChannelObserver(
      *data_group, *channel_group, *channel)));

  const bool read = reader->ReadData(*data_group);
  if (!read) {
    wxMessageBox("The read failed.\nMore information in the log file.",
                 "Failed to Read Data Block", wxCENTRE | wxICON_ERROR);
    return;
  }

  auto data_frame = new ChannelObserverFrame(observer_list, parent, wxID_ANY, title.str());
  data_frame->Show();
}

void MdfDocument::OnUpdateShowChannelData(wxUpdateUIEvent &event) {
  const ConfigData& data = GetLastConfigData();
  const int64_t block_index = data.BlockIndex();
  const MdfReader* reader = data.Reader();
  event.Enable(false);
  if (reader == nullptr) {
    return;
  }

  const auto* selected_block = GetBlock(reader, block_index);
  if (selected_block == nullptr) {
    return;
  }

  if (selected_block->BlockType() == "CN") {
    event.Enable(true);
  }
}
*/
void MdfDocument::OnShowSrData(wxCommandEvent &) {
  const ConfigData& data = GetLastConfigData();
  const int64_t block_index = data.BlockIndex();
  MdfReader* reader = data.Reader();
  if (reader == nullptr) {
    return;
  }
  const auto* mdf_file = reader->GetFile();
  if (mdf_file == nullptr) {
    return;
  }

  ISampleReduction* sr_block = nullptr;
  auto *selected_block = GetBlock(reader, block_index);
  if (selected_block != nullptr && selected_block->BlockType() == "SR") {
    sr_block = dynamic_cast<ISampleReduction*>(selected_block);
  }
  if (sr_block == nullptr) {
    return;
  }
  const auto* channel_group = sr_block->ChannelGroup();
  if (channel_group == nullptr) {
    return;
  }
  const auto *data_group = channel_group->DataGroup();
  if (data_group == nullptr) {
    return;
  }

  auto* view = GetFirstView();
  if (view == nullptr) {
    return;
  }

  auto* parent = view->GetFrame();
  if (parent == nullptr) {
    return;
  }

  std::ostringstream title;
  title << "SR (Samples: " << sr_block << ")";

  if (!channel_group->Name().empty()) {
    if (!title.str().empty()) {
      title << "/";
    }
    title << channel_group->Name();
  }
  if (!data_group->Description().empty()) {
    if (!title.str().empty()) {
      title << "/";
    }
    title << data_group->Description();
  }

  if (!title.str().empty()) {
    title << "/";
  }
  title << reader->ShortName();

  const bool read = reader->ReadSrData(*sr_block);
  if (!read) {
    wxMessageBox("The read failed.\nMore information in the log file.",
                 "Failed to Read Data Block", wxCENTRE | wxICON_ERROR);
    return;
  }

  auto data_frame = new SampleReductionFrame(*sr_block, parent, wxID_ANY, title.str());
  data_frame->Show();
}

void MdfDocument::OnUpdateShowSrData(wxUpdateUIEvent &event) {
  const ConfigData& data = GetLastConfigData();
  const int64_t block_index = data.BlockIndex();
  const MdfReader* reader = data.Reader();
  event.Enable(false);
  if (reader == nullptr) {
    return;
  }
  const auto selected_block = GetBlock(reader, block_index);
  if (selected_block == nullptr) {
    return;
  }

  if (selected_block->BlockType() == "SR") {
    event.Enable(true);
  }
}
/*
void MdfDocument::OnPlotChannelData(wxCommandEvent &) {
  auto& app = wxGetApp();
  if (app.GnuPlot().empty()) {
    MDF_ERROR() << "No gnuplot application available";
    return;
  }
  const ConfigData& data = GetLastConfigData();
  const int64_t block_index = data.BlockIndex();
  MdfReader* reader = data.Reader();
  if (reader == nullptr) {
    MDF_ERROR() << "No reader found";
    return;
  }

  auto *selected_block = GetBlock(reader, block_index);
  if (selected_block == nullptr) {
    MDF_ERROR() << "No selected block found";
    return;
  }

  const IChannel* cn = nullptr;
  if (selected_block->BlockType() == "CN") {
    cn = dynamic_cast<IChannel*>(selected_block);
  }
  if (cn == nullptr) {
    MDF_ERROR() << "The selected block is not a channel. Block Type: "
        << selected_block->BlockType();
    return;
  }

  const IChannelGroup* cg = cn->ChannelGroup();
  if (cg == nullptr) {
    MDF_ERROR() << "No channel group found. Channel: " << cn->Name();
    return;
  }

  auto* dg = const_cast<IDataGroup*>(cg->DataGroup());
  if (dg == nullptr) {
    return;
  }

  const auto* x_axis = cg->GetXChannel(*cn); // Need to show the master channel as well as the data channel

  std::ostringstream title;
  if (!cn->Name().empty()) {
    title << cn->Name();
  }

  if (!cg->Name().empty()) {
    if (!title.str().empty()) {
      title << "/";
    }
    title << cg->Name();
  }

  if (!dg->Description().empty()) {
    if (!title.str().empty()) {
      title << "/";
    }
    title << dg->Description();
  }

  if (!title.str().empty()) {
    title << "/";
  }
  title << reader->ShortName();

  // Create the observer list
  auto observer_list = std::make_unique<mdf::ChannelObserverList>();
  if (x_axis != nullptr) {
    observer_list->emplace_back(std::move(mdf::CreateChannelObserver(*dg, *cg, *x_axis)));
  }
  observer_list->emplace_back(std::move(mdf::CreateChannelObserver(*dg, *cg, *cn)));

  // Read in the values from the MDF file
  const bool read = reader->ReadData(*dg);
  if (!read) {
    wxMessageBox("The read failed.\nMore information in the log file.",
                 "Failed to Read Data Block", wxCENTRE | wxICON_ERROR);
    return;
  }

  // Produce a CSV file with the data for later use with the gnuplot script
  const auto csv_file = CreateCsvFile(*observer_list);
  const auto gp_file = CreateGnuPlotFile(*observer_list, csv_file, title.str());
  if (csv_file.empty() || gp_file.empty()) {
    wxMessageBox("Failed to create CSV or GP files.\nMore information in log file.");
    return;
  }

  std::vector<std::string> args {"--persist", gp_file};
  boost::process::process proc(app.ctx_, app.GnuPlot(), args);
  proc.detach();
}

void MdfDocument::OnUpdatePlotChannelData(wxUpdateUIEvent &event) {
  const ConfigData& data = GetLastConfigData();
  const int64_t block_index = data.BlockIndex();
  MdfReader* reader = data.Reader();
  event.Enable(false);
  auto& app = wxGetApp();

  if (reader == nullptr || app.GnuPlot().empty()) {
    return;
  }

  const auto* selected_block = GetBlock(reader, block_index);
  if (selected_block == nullptr) {
    return;
  }

  if (selected_block->BlockType() != "CN") {
    return;
  }
  const auto* cn = dynamic_cast<const IChannel*>(selected_block);
  if (cn == nullptr) {
    return;
  }

  // Note that plotting of strings and absolute times are tricky.
  // The timestamp (CAN Open Date/Time) is possible but labeling the tics is
  // almost impossible.
  // If channel data is an array, the more complex plots are required.
  if (!cn->IsNumber() || cn->ChannelArray(0) != nullptr)  {
    return;
  }
  event.Enable(true);
}
*/
void MdfDocument::OnModifyTimer(wxTimerEvent&) {
  Modify(configuration_ != original_configuration_);
}

void MdfDocument::OnAddLinePlot(wxCommandEvent&) {
  if (DisplayWindow* display_window = GetDisplayWindow();
     display_window != nullptr) {
    Layer layer;
    layer.SetName(configuration_.CreateUniqueLayerName());

    layer.SetDescription("Line plot display");
    layer.SetUtcBaseTime(0);
    layer.SetLayoutType(LayoutType::kLinePlotLayout);

    Layer& line_plot = configuration_.AddLayer(layer);


    display_window->AddLinePlot(line_plot);
    if (ConfigWindow* config_window = GetConfigWindow();
        config_window != nullptr) {
      config_window->RedrawTree();
    }

  }
}

void MdfDocument::OnAddAlphaNumeric(wxCommandEvent&) {

  if (DisplayWindow* display_window = GetDisplayWindow();
      display_window != nullptr) {
    Layer layer;
    layer.SetName(configuration_.CreateUniqueLayerName());

    layer.SetDescription("Alpha numeric display");
    layer.SetUtcBaseTime(0);
    layer.SetLayoutType(LayoutType::kAlphaNumericLayout);

    Layer& alpha_numeric = configuration_.AddLayer(layer);
    display_window->AddAlphaNumeric(alpha_numeric);
    if (ConfigWindow* config_window = GetConfigWindow();
        config_window != nullptr) {
      config_window->RedrawTree();
    }
  }
}

void MdfDocument::OnAddDataGrid(wxCommandEvent& ) {
  if (DisplayWindow* display_window = GetDisplayWindow();
   display_window != nullptr) {
    Layer layer;
    layer.SetName(configuration_.CreateUniqueLayerName());

    layer.SetDescription("Data grid display");
    layer.SetUtcBaseTime(0);
    layer.SetLayoutType(LayoutType::kDataGridLayout);

    Layer& data_grid = configuration_.AddLayer(layer);
    display_window->AddDataGrid(data_grid);
    if (ConfigWindow* config_window = GetConfigWindow();
        config_window != nullptr) {
      config_window->RedrawTree();
    }
  }
}

void MdfDocument::OnSampleUpdate(wxCommandEvent& event) {
  // Update the sample data values in all layers.
  [[maybe_unused]] wxBusyCursor busy_cursor;
  MDF_DEBUG() << "OnSampleUpdate Begin" ;

  Configuration& config = GetConfiguration();
  auto& layers = config.GetLayers();
  for (auto& layer : layers) {
    // const size_t page = layer.GetIndex();
    MDF_DEBUG() << "OnSampleUpdate Add Signals Begin";
    auto& layer_signals = layer.GetSignals();
    for (Signal& layer_signal : layer_signals) {

      const IChannel* channel = layer_signal.GetUserObject<IChannel>();
      if (channel == nullptr) {
        continue;
      }

      const ISignal* mdf_signal = reader_thread_.GetSignal(channel);
      if (mdf_signal == nullptr) {
        continue;
      }

      AddSignalValues(layer_signal, *mdf_signal);

    }
    MDF_DEBUG() << "OnSampleUpdate Add Signals End";

    MDF_DEBUG() << "OnSampleUpdate Process Event Begin";
    wxCommandEvent event1(PROJECT_CHANGED);
    layer.ProcessEventLocally(event1);
    MDF_DEBUG() << "OnSampleUpdate Process Event End";
  }
  MDF_DEBUG() << "OnSampleUpdate End";
}

void MdfDocument::RestoreConfiguration() {
  DisplayWindow* display_window = GetDisplayWindow();
  if (display_window == nullptr) {
    return;
  }
  // Add MDF readers to each data file
  const FileList& file_list = configuration_.GetDataFiles();
  for (const std::wstring& filename : file_list) {
    AddMdfFile(filename, true);
  }

  // Todo: Add all DBC files
  // The ISignal list should be complete now.
  // Its time to assign Layers Signals to its ISignal/IChannel object and
  // set the ISignal::Active property so data is fetched.
  // Restore layer windows as well as its ISignal::Active property.
  RestoreLayerSignals();
  LayerList& layer_list = configuration_.GetLayers();
  size_t first_layer = 0;
  for (Layer& layer : layer_list) {
    if (first_layer == 0) {
      first_layer = layer.GetIndex();
    }
    switch (layer.GetLayoutType()) {
      case LayoutType::kLinePlotLayout:
        display_window->AddLinePlot(layer);
        break;

      case LayoutType::kAlphaNumericLayout:
        display_window->AddAlphaNumeric(layer);
        break;

      case LayoutType::kDataGridLayout:
        display_window->AddDataGrid(layer);
        break;

      default:
        break;
    }
  }

  if (first_layer != 0) {
    display_window->SelectLayer(first_layer);
  }

}
void MdfDocument::RestoreLayerSignals() {
  SignalList mdf_signals = GetSignalList();
  for (ISignal* mdf_signal : mdf_signals) {
    if (mdf_signal == nullptr) {
      continue;
    }
    const std::string& name = mdf_signal->Name();
    const std::string source = mdf_signal->Source();
    auto* channel = const_cast<IChannel*>(mdf_signal->Channel());
    if (channel == nullptr) {
      continue;
    }
    LayerList& layer_list = configuration_.GetLayers();
    for (Layer& layer : layer_list) {
      long index = layer.GetSignalByName(name, source);
      if (index < 0) {
        continue;
      }
      Signal* layer_signal = layer.GetSignalByRow(index);
      if (layer_signal == nullptr) {
        continue;
      }
      if (layer_signal->GetUserObject<IChannel>() != nullptr) {
        continue;
      }
      mdf_signal->SetActive(true);
      RestoreSignal(*mdf_signal, *layer_signal);
      layer_signal->SetUserObject(channel);
    }
  }
}

void MdfDocument::RestoreSignal(const ISignal& mdf_signal,
                                Signal& layer_signal) {
  IChannel* channel = const_cast<IChannel*>(mdf_signal.Channel());
  if (channel == nullptr) {

  }
  SignalValueType type = ChannelDataTypeToSignalValueType(*channel);
  layer_signal.SetType(type);
  layer_signal.SetUserObject(channel);
  std::string name = channel->DisplayName();
  if (name.empty()) {
    name = channel->Name();
  }
  layer_signal.SetName(name);
  layer_signal.SetDescription(mdf_signal.Description());
  layer_signal.SetUnit(mdf_signal.Unit());
  layer_signal.SetSource(mdf_signal.Source());
  layer_signal.SetMin(mdf_signal.Min());
  layer_signal.SetMax(mdf_signal.Max());
  if (const auto limit = channel->Limit();
      limit.has_value()) {
    layer_signal.SetHighWarning(limit.value().second);
  }
  const IChannelConversion* conversion = channel->ChannelConversion();
  if (conversion != nullptr) {
        // Todo: Fix enumerate handling
  }
  if (conversion != nullptr && conversion->IsDecimalUsed()) {
    layer_signal.SetPrecision(conversion->Decimals());
  } else if (channel->IsDecimalUsed()) {
    layer_signal.SetPrecision(channel->Decimals());
  }

  const ISignal* master = mdf_signal.GetMaster();
  if (master != nullptr) {
    layer_signal.SetMasterName(master->Name());
    layer_signal.SetMasterSource(master->Source());
  }

  if (master == &mdf_signal) {
    layer_signal.SetMaster(true);
  }
}

void MdfDocument::UpdateDisplayWindow() const {
  SignalList selected_signals = GetSelectedSignalList();
  for (ISignal* signal : selected_signals) {
    if (signal == nullptr) {
      continue;
    }
    signal->SetActive(true);
    ISignal* master = signal->GetMaster();
    if (master != nullptr) {
      master->SetSelected(true);
      master->SetActive(true);
    }
  }
  if (const DisplayWindow* display_window = GetDisplayWindow();
      display_window != nullptr) {
    display_window->AddSelectedSignals();
  }

}

void MdfDocument::ClearSelection() const {
  SignalList signals = GetSignalList();
  for (ISignal* signal : signals) {
    if (signal == nullptr) {
      continue;
    }
    signal->SetSelected(false);
  }
}

void MdfDocument::SelectBlockSignals(const MdfBlock& block) {
  if (block.BlockType() == "DG") {
    const auto* data_group = dynamic_cast<const IDataGroup*>(&block);
    if (data_group == nullptr) {
      return;
    }
    const auto channel_groups = data_group->ChannelGroups();
    if (channel_groups.size() != 1) {
      return;
    }
    ClearSelection();
    for (const auto& channel_group : channel_groups) {
      if (channel_group == nullptr) {
        continue;
      }
      auto channel_list = channel_group->Channels();
      for (const auto& channel : channel_list) {
        if (channel == nullptr) {
          continue;
        }
        ISignal* signal = reader_thread_.GetSignal(channel);
        if (signal == nullptr) {
          continue;
        }
        signal->SetSelected(true);
        signal->SetActive(true);
      }
    }
  } else if (block.BlockType() == "CG") {
    const auto* channel_group = dynamic_cast<const IChannelGroup*>(&block);
    if (channel_group == nullptr) {
      return;
    }
    auto channel_list = channel_group->Channels();
    if (channel_list.empty()) {
      return;
    }
    ClearSelection();
    for (const auto& channel : channel_list) {
      if (channel == nullptr) {
        continue;
      }
      ISignal* signal = reader_thread_.GetSignal(channel);
      if (signal == nullptr) {
        continue;
      }
      signal->SetSelected(true);
      signal->SetActive(true);
    }
  } else if (block.BlockType() == "CN") {
    const auto* channel = dynamic_cast<const IChannel*>(&block);
    if (channel == nullptr) {
      return;
    }
    ISignal* signal = reader_thread_.GetSignal(channel);
    if (signal == nullptr) {
      return;
    }
    signal->SetSelected(true);
    signal->SetActive(true);
 }
}

void MdfDocument::AddSignalValues(Signal& layer_signal,
                                    const ISignal& mdf_signal) {
  const ISignal* master = mdf_signal.GetMaster();
  const SignalValueType data_type = layer_signal.GetType();

  if (!mdf_signal.HaveData() || (master != nullptr && !master->HaveData())) {
    // Cannot assigning any values
    return;
  }
  const IChannelObserver* value_observer = mdf_signal.Data();
  if (value_observer == nullptr) {
    return;
  }
  const size_t current_count = layer_signal.SignalValues().GetSize();
  const IChannelObserver* master_observer = master != nullptr ?
                                            master->Data() : nullptr;
  const size_t sample_count = value_observer->NofSamples();
  if (current_count >= sample_count) {
    // It is already filled with values
    return;
  }
  SignalValueList& signal_values = layer_signal.SignalValues();

  try {
    std::vector<double> x_values;
    if (master_observer == nullptr) {
      x_values.resize(sample_count);
      for (size_t sample = 0; sample < sample_count; ++sample) {
        x_values[sample] = static_cast<double>(sample);
      }
    } else {
      master_observer->GetEngSamples(x_values);
    }
    std::vector<bool> y_valid_list;
    switch (data_type) {
      case SignalValueType::kInt: {
        std::vector<int64_t> y_values;
        y_valid_list = value_observer->GetEngSamples(y_values);
        signal_values.AttachValues(y_values, x_values,
          y_valid_list);
        break;
      }

      case SignalValueType::kUInt: {
        std::vector<uint64_t> y_values;
        y_valid_list = value_observer->GetEngSamples(y_values);
        signal_values.AttachValues(y_values, x_values,
          y_valid_list);
        break;
      }

      case SignalValueType::kString: {
        std::vector<std::string> y_values;
        y_valid_list = value_observer->GetEngSamples(y_values);
        signal_values.AttachValues(y_values, x_values,
          y_valid_list);
        break;
      }

      case SignalValueType::kByteArray: {
        std::vector<std::vector<uint8_t>> y_values;
        y_valid_list = value_observer->GetEngSamples(y_values);
        signal_values.AttachValues(y_values, x_values,
          y_valid_list);
        break;
      }

      case SignalValueType::kFloat:
      default: {
        std::vector<double> y_values;
        y_valid_list = value_observer->GetEngSamples(y_values);
        signal_values.AttachValues(y_values, x_values,
          y_valid_list);
        break;
      }
    }
  } catch (const std::exception& err) {
    MDF_ERROR() << "Failed to add signal values. Error: " << err.what();
  }

}

SignalValueType MdfDocument::ChannelDataTypeToSignalValueType(
                                const IChannel& channel) {

  const ChannelDataType channeL_data_type = channel.DataType();
  const IChannelConversion* channel_conversion = channel.ChannelConversion();
  bool cc_float = true;
  bool cc_string = false;
  if (channel_conversion != nullptr) {
    switch (channel_conversion->Type()) {
      case ConversionType::NoConversion:;
        cc_float = false;
        break;

      case ConversionType::Linear:
        if (channel_conversion->Parameter(0) == 0.0 &&
            channel_conversion->Parameter(1) == 1.0) {
          cc_float = false;
        }
        break;

      case ConversionType::ValueToText:
      case ConversionType::ValueRangeToText:
        cc_string = true;
        break;

      default:
        break;
    }
  }

  switch (channeL_data_type) {
    case ChannelDataType::UnsignedIntegerLe:
    case ChannelDataType::UnsignedIntegerBe:
      if (cc_float) {
        return SignalValueType::kFloat;
      }
      if (cc_string) {
        return SignalValueType::kString;
      }
      return SignalValueType::kUInt;

    case ChannelDataType::CanOpenDate:
    case ChannelDataType::CanOpenTime:
      return SignalValueType::kUInt;

    case ChannelDataType::SignedIntegerLe:
    case ChannelDataType::SignedIntegerBe:
      if (cc_float) {
        return SignalValueType::kFloat;
      }
      if (cc_string) {
        return SignalValueType::kString;
      }
      return SignalValueType::kInt;

    case ChannelDataType::FloatLe:
    case ChannelDataType::FloatBe:
      if (cc_string) {
        return SignalValueType::kString;
      }
      return SignalValueType::kFloat;

    case ChannelDataType::StringAscii:
    case ChannelDataType::StringUTF8:
    case ChannelDataType::StringUTF16Le:
    case ChannelDataType::StringUTF16Be:
      return SignalValueType::kString;

    case ChannelDataType::ByteArray:
    case ChannelDataType::MimeSample:
    case ChannelDataType::MimeStream:
      return SignalValueType::kByteArray;

    default:
      break;
  }
  return SignalValueType::kUndefined;
}

} // namespace mdf::viewer