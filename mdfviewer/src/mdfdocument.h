/*
 * Copyright 2021 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
#pragma once


#include <wx/docview.h>
#include <wx/timer.h>
#include <plot/configuration.h>

#include "wxreaderthread.h"
#include "mdfblock.h"
#include "configdata.h"

namespace mdf::viewer {
wxDECLARE_EVENT(SAMPLE_UPDATE_EVENT, wxCommandEvent);

class MdfView;
class DisplayWindow;
class ConfigWindow;

class MdfDocument : public wxDocument {
 public:
  MdfDocument();
  ~MdfDocument() override;

  bool OnOpenDocument(const wxString &filename) override;

  const plot::Configuration& GetConfiguration() const {
    return configuration_;
  }

  plot::Configuration& GetConfiguration() {
    return configuration_;
  }

  [[nodiscard]] SignalList GetSignalList() const {
    return reader_thread_.Signals();
  }

  [[nodiscard]] SignalList GetSelectedSignalList() const {
    return reader_thread_.SelectedSignals();
  }

  [[nodiscard]] ReaderList GetReaderList() const {
    return reader_thread_.Readers();
  }

  [[nodiscard]] MdfView* GetMdfView() const;
  [[nodiscard]] DisplayWindow* GetDisplayWindow() const;
  [[nodiscard]] ConfigWindow* GetConfigWindow() const;
  [[nodiscard]] size_t GetNofDocs() const;

  [[nodiscard]] static detail::MdfBlock* GetBlock(const MdfReader* reader,
        int64_t id); ///< Returns a block pointer by block index.

  void SetLastConfigData(const ConfigData& config_data) {
    last_config_data_ = config_data;
  }
  [[nodiscard]] const ConfigData& GetLastConfigData() const {
    return last_config_data_;
  };
  void UpdateDisplayWindow() const;
  void ClearSelection() const;
  void SelectBlockSignals(const detail::MdfBlock& block);
  static void AddSignalValues(plot::Signal& layer_signal,
                            const ISignal& mdf_signal);
  void OnAddLinePlot(wxCommandEvent& event);
  void OnAddAlphaNumeric(wxCommandEvent& event);
  void OnAddDataGrid(wxCommandEvent& event);
  static plot::SignalValueType ChannelDataTypeToSignalValueType(
                                         const IChannel& channel);
 protected:
  bool DoSaveDocument(const wxString& file) override;
  bool DoOpenDocument(const wxString& file) override;
  void SetConfigFilename(const std::wstring& filename);
  void AddMdfFile(const std::wstring& filename, bool add_reader_only);

 private:
  plot::Configuration original_configuration_;;
  plot::Configuration configuration_;
  WxReaderThread reader_thread_;
  std::thread::id main_thread_id_;
  wxTimer modify_timer_;

  int64_t selected_id_ = 64; ///< The selected items block index (file position).
  int64_t parent_id_ = -1; ///< The parent index of the selected block.
  int64_t grand_parent_id_ = -1; ///< The grand parent index of the selected block.

  ConfigData last_config_data_;
  void OnSaveAttachment(wxCommandEvent& event);
  void OnUpdateSaveAttachment(wxUpdateUIEvent& event);

  void OnShowGroupData(wxCommandEvent& event);
  void OnUpdateShowGroupData(wxUpdateUIEvent& event);
/*
  void OnShowChannelData(wxCommandEvent& event);
  void OnUpdateShowChannelData(wxUpdateUIEvent& event);
*/
  void OnShowSrData(wxCommandEvent& event);
  void OnUpdateShowSrData(wxUpdateUIEvent& event);
/*
  void OnPlotChannelData(wxCommandEvent& event);
  void OnUpdatePlotChannelData(wxUpdateUIEvent& event);
*/
  void OnModifyTimer(wxTimerEvent& event);


  void OnSampleUpdate(wxCommandEvent& event);

  void RestoreConfiguration();
  void RestoreLayerSignals();
  static void RestoreSignal(const ISignal& mdf_signal, plot::Signal& layer_signal);

  wxDECLARE_DYNAMIC_CLASS(MdfDocument);
  wxDECLARE_EVENT_TABLE();
};



}



