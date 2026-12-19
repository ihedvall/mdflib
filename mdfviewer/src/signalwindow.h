/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <wx/choice.h>
#include <wx/listctrl.h>
#include <wx/panel.h>
#include <wx/srchctrl.h>
#include <wx/button.h>
#include <wx/checkbox.h>

#include "signallistview.h"

namespace mdf::viewer {

class MdfDocument;
class ChildFrame;
class ConfigWindow;

class SignalWindow : public wxPanel {
public:
  SignalWindow(wxWindow* parent, wxWindowID id = wxID_ANY);
  ~SignalWindow() override;
  [[nodiscard]] MdfDocument* GetDoc() const;
  [[nodiscard]] ConfigWindow* GetConfigWindow() const;
  [[nodiscard]] ChildFrame* GetChildFrame() const;
  void Redraw() const;
  void UpdateSignalListSelection() const;

  [[nodiscard]] std::string GetNameFilter() const { return name_filter_.utf8_string(); }
  [[nodiscard]] std::string GetUnitFilter() const;
  [[nodiscard]] std::string GetSourceFilter() const { return source_filter_.utf8_string(); }
  [[nodiscard]] std::string GetLabFilter() const { return lab_filter_.utf8_string(); }
  [[nodiscard]] bool GetHideNoSamples() const;
  [[nodiscard]] bool GetHideArrayValues() const;
  [[nodiscard]] bool GetHideBusValues() const;
 private:
  wxBitmapBundle select_button_bitmap_;
  wxBitmapBundle clear_button_bitmap_;

  SignalListView* list_ = nullptr;
  wxSearchCtrl* name_ctrl_ = nullptr;
  wxChoice* unit_ctrl_ = nullptr;
  wxCheckBox* hide_no_samples_ = nullptr;
  wxCheckBox* hide_array_values_ = nullptr;
  wxCheckBox* hide_bus_values_ = nullptr;
  
  // wxChoice* source_ctrl_ = nullptr;
  // wxChoice* lab_ctrl_ = nullptr;

  wxButton* select_button_ = nullptr;
  wxButton* clear_button_ = nullptr;
  wxString name_filter_ = L"*";

  wxString source_filter_;
  wxString lab_filter_;

  void CreateBitmaps();
  void OnSearch(wxCommandEvent& event);
  void OnUnitSelect(wxCommandEvent& event);
  void OnHideNoSamples(wxCommandEvent& event);
  void OnSelect(wxCommandEvent& event);
  void OnClear(wxCommandEvent& event);
  void RedrawUnitFilter() const;

};

}  // namespace mdf::viewer


