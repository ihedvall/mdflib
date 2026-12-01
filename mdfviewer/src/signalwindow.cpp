/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */

// ReSharper disable CppUnusedIncludeDirective
// ReSharper disable CppParameterMayBeConstPtrOrRef
// ReSharper disable CppMemberFunctionMayBeConst
#include "signalwindow.h"

#include <vector>
#include <set>

#include <wx/sizer.h>
#include <wx/stattext.h>

#include <plot/configuration.h>
#include "configwindow.h"
#include "mdfdocument.h"
#include "childframe.h"
#include "displaywindow.h"
#include "windowid.h"

using namespace plot;

namespace {
#include "img/right24.cpp"
#include "img/select_none.cpp"
}

namespace mdf::viewer {

SignalWindow::SignalWindow(wxWindow* parent, wxWindowID id)
  : wxPanel(parent, id) {
  CreateBitmaps();
  list_  = new SignalListView(this, kIdSignalList);
  name_ctrl_ = new wxSearchCtrl(this, kIdNameFilter,
    name_filter_, wxDefaultPosition, wxDefaultSize,
    wxTE_PROCESS_ENTER | wxTE_LEFT);
  name_ctrl_->ShowSearchButton(true);
  name_ctrl_->ShowCancelButton(true);
  name_ctrl_->SetDescriptiveText("Filter Name");
  name_ctrl_->SetMinSize(wxSize(150, -1));

  select_button_ = new wxButton(this, kIdSelectButton,
    L"Add Selected Signals");
  select_button_->SetBitmap(select_button_bitmap_);
  select_button_->SetBitmapPosition(wxRIGHT);

  clear_button_ = new wxButton(this, wxID_ANY,
    L"Clear Selected Signals");
  clear_button_->SetBitmap(clear_button_bitmap_);
  clear_button_->SetBitmapPosition(wxRIGHT);

  const std::vector<wxString> unit_list = {L""};
  unit_ctrl_ = new wxChoice(this, kIdUnitFilter,
    wxDefaultPosition, wxDefaultSize, unit_list, wxCB_SORT);
  unit_ctrl_->SetMinSize(wxSize(150, -1));

  hide_no_samples_ = new wxCheckBox(this, wxID_ANY,
    L"Hide Signals With No Samples");
  hide_array_values_ = new wxCheckBox(this, wxID_ANY,
    L"Hide Array && Text Values");
/*
  const std::vector<wxString> source_list = {L""};
  source_ctrl_ = new wxChoice(this, kIdSourceFilter,
    wxDefaultPosition, wxDefaultSize, source_list, wxCB_SORT,
    wxGenericValidator(&source_filter_));
  source_ctrl_->SetMinSize(wxSize(75, -1));

  const std::vector<wxString> lab_list = {L""};
  lab_ctrl_ = new wxChoice(this, kIdLabFilter,
    wxDefaultPosition, wxDefaultSize, lab_list, wxCB_SORT,
    wxGenericValidator(&lab_filter_));
  lab_ctrl_->SetMinSize(wxSize(100, -1));
*/
  auto* button_sizer = new wxBoxSizer(wxHORIZONTAL);
  button_sizer->Add(select_button_, 1, wxALL | wxEXPAND, 2);

  auto* clear_sizer = new wxBoxSizer(wxHORIZONTAL);
  clear_sizer->Add(clear_button_, 1, wxALL | wxEXPAND, 2);

  auto* name_sizer = new wxBoxSizer(wxVERTICAL);
  auto* name_label = new wxStaticText(this, wxID_ANY, L"Name:");
  name_sizer->Add(name_label, 0, wxALL, 2);
  name_sizer->Add(name_ctrl_, 0, wxALL | wxEXPAND, 2);

  auto* unit_sizer = new wxBoxSizer(wxVERTICAL);
  auto* unit_label = new wxStaticText(this, wxID_ANY, L"Unit:");
  unit_sizer->Add(unit_label, 0, wxALL, 2);
  unit_sizer->Add(unit_ctrl_, 0, wxALL, 2);

/*
  auto* source_sizer = new wxBoxSizer(wxVERTICAL);
  auto* source_label = new wxStaticText(this, wxID_ANY, L"Source:");
  source_sizer->Add(source_label, 0, wxALL, 2);
  source_sizer->Add(source_ctrl_, 0, wxALL, 2);
*/
  //auto* lab_sizer = new wxBoxSizer(wxVERTICAL);
  //auto* lab_label = new wxStaticText(this, wxID_ANY, L"Selection List:");
  //lab_sizer->Add(lab_label, 0, wxALL, 2);
  //lab_sizer->Add(lab_ctrl_, 0, wxALL, 2);

  auto* filter_sizer = new wxBoxSizer(wxHORIZONTAL);
  filter_sizer->Add(name_sizer, 1, wxALL | wxEXPAND, 2);
  filter_sizer->Add(unit_sizer, 0, wxALL, 2);
 // filter_sizer->Add(source_sizer, 0, wxALL, 2);
  // filter_sizer->Add(lab_sizer, 1, wxALL | wxEXPAND, 2);

  auto* main_sizer = new wxBoxSizer(wxVERTICAL);
  main_sizer->Add(list_, 1 , wxALL | wxEXPAND,0);
  main_sizer->Add(button_sizer, 0, wxALL | wxEXPAND, 3);
  main_sizer->Add(clear_sizer, 0, wxALL | wxEXPAND, 3);
  main_sizer->Add(filter_sizer, 0, wxALL | wxEXPAND, 3);
  main_sizer->Add(hide_no_samples_, 0, wxALL | wxEXPAND, 5);
  main_sizer->Add(hide_array_values_, 0, wxALL | wxEXPAND, 5);
  SetSizerAndFit(main_sizer);

  name_ctrl_->Bind(wxEVT_SEARCH, &SignalWindow::OnSearch,
    this);
  name_ctrl_->Bind(wxEVT_TEXT, &SignalWindow::OnSearch,
    this);
  unit_ctrl_->Bind(wxEVT_CHOICE, &SignalWindow::OnUnitSelect,
    this);
  hide_no_samples_->Bind(wxEVT_CHECKBOX, &SignalWindow::OnHideNoSamples,
    this);
  hide_array_values_->Bind(wxEVT_CHECKBOX, &SignalWindow::OnHideNoSamples,
    this);
  select_button_->Bind(wxEVT_BUTTON, &SignalWindow::OnSelect,
    this);
  clear_button_->Bind(wxEVT_BUTTON, &SignalWindow::OnClear,
    this);
}

SignalWindow::~SignalWindow() {

}

MdfDocument* SignalWindow::GetDoc() const {
  const auto* notebook = dynamic_cast<ConfigWindow*>(GetParent());
  return notebook != nullptr ? notebook->GetDoc() : nullptr;

}

ConfigWindow* SignalWindow::GetConfigWindow() const {
   return dynamic_cast<ConfigWindow*>(GetParent());
}

ChildFrame* SignalWindow::GetChildFrame() const {
  const auto* notebook = dynamic_cast<ConfigWindow*>(GetParent());
  return notebook != nullptr ? notebook->GetChildFrame() : nullptr;
}

void SignalWindow::Redraw() const {
  if (list_ != nullptr) {
    list_->Redraw();
  }
  // Update the filter unit combobox
  RedrawUnitFilter();
}

void SignalWindow::UpdateSignalListSelection() const {
  if (list_ != nullptr) {
    list_->UpdateSelection();
  }
}

void SignalWindow::UpdateDisplayWindow() const {
  const MdfDocument* doc = GetDoc();
  if (doc == nullptr) {
    return;
  }
  SignalList selected_signals = doc->GetSelectedSignalList();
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

  const ChildFrame* child_frame = GetChildFrame();
  if (child_frame == nullptr) {
    return;
  }
  if (const DisplayWindow* display_window = child_frame->GetDisplayWindow();
      display_window != nullptr) {
    display_window->AddSelectedSignals();
  }

}
std::string SignalWindow::GetUnitFilter() const {
  if (unit_ctrl_ == nullptr) {
    return {};
  }
  const int selection = unit_ctrl_->GetCurrentSelection();
  if (selection == wxNOT_FOUND) {
    return {};
  }
  return unit_ctrl_->GetString(selection).utf8_string();
}

bool SignalWindow::GetHideNoSamples() const {
  return hide_no_samples_ != nullptr ? hide_no_samples_->GetValue() : false;
}

bool SignalWindow::GetHideArrayValues() const {
  return hide_array_values_ != nullptr ? hide_array_values_->GetValue() : false;
}

void SignalWindow::CreateBitmaps() {
  const std::vector<wxBitmap> right_list = {
    wxBITMAP_PNG(right24),
  };
  const std::vector<wxBitmap> select_none_list = {
    wxBITMAP_PNG(select_none),
  };

  select_button_bitmap_ = wxBitmapBundle::FromBitmaps(right_list);
  clear_button_bitmap_ = wxBitmapBundle::FromBitmaps(select_none_list);
}

void SignalWindow::OnSearch(wxCommandEvent& event) {
  name_filter_ = event.GetString();
  if (list_ != nullptr) {
    list_->Redraw();
  }
}

void SignalWindow::OnUnitSelect(wxCommandEvent&) {
  if (list_ != nullptr) {
    list_->Redraw();
  }
}

void SignalWindow::OnHideNoSamples(wxCommandEvent&) {
  if (list_ != nullptr) {
    list_->Redraw();
  }
}

void SignalWindow::OnSelect(wxCommandEvent&) {
  UpdateDisplayWindow();
}

void SignalWindow::OnClear(wxCommandEvent&) {
  if (list_ != nullptr) {
    list_->ClearSelection();
    list_->Redraw();
  }
}

void SignalWindow::RedrawUnitFilter() const {
  const MdfDocument* doc = GetDoc();
  if (doc == nullptr || unit_ctrl_ == nullptr) {
    return;
  }
  wxString selected;
  int selection = unit_ctrl_->GetCurrentSelection();
  if (selection != wxNOT_FOUND) {
    selected = unit_ctrl_->GetString(selection);
  }

  std::set<wxString> units;
  units.insert(L"");
  const SignalList signal_list = doc->GetSignalList();
  for (const ISignal* signal : signal_list) {
    if (signal == nullptr) {
      continue;
    }
    wxString unit = wxString::FromUTF8(signal->Unit());
    if (unit.IsEmpty()) {
      continue;
    }
    if (!units.contains(unit)) {
      units.insert(std::move(unit));
    }
  }
  std::vector<wxString> unit_strings;
  unit_strings.resize(units.size());
  std::ranges::copy(units, unit_strings.begin());
  unit_ctrl_->Set(unit_strings);
  selection = unit_ctrl_->FindString(selected);
  if (selection == wxNOT_FOUND) {
    selection = 0;
  }
  unit_ctrl_->SetSelection(selection);
}

} // mdf::viewer
