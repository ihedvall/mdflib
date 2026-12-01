/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */

// ReSharper disable CppParameterMayBeConstPtrOrRef
#include "signallistview.h"

#include <algorithm>
#include <ranges>

#include <util/stringutil.h>
#include "mdf/mdflogstream.h"

#include "signalwindow.h"
#include "childframe.h"
#include "mdfdocument.h"
#include "configwindow.h"

using namespace util::string;

namespace mdf::viewer {
SignalListView::SignalListView(wxWindow* parent, wxWindowID id)
: wxListView(parent, id, wxDefaultPosition, wxDefaultSize,
    wxLC_REPORT | wxLC_SINGLE_SEL | wxLC_VIRTUAL) {

  InsertColumn(0, "Name", wxLIST_FORMAT_LEFT, 250);
  InsertColumn(1, "Unit",wxLIST_FORMAT_LEFT, 75);
  InsertColumn(2, "Samples",wxLIST_FORMAT_LEFT, 75);

  wxListCtrl::EnableCheckBoxes(true);
  Bind(wxEVT_LIST_ITEM_CHECKED, &SignalListView::OnItemChecked,
    this);
  Bind(wxEVT_LIST_ITEM_UNCHECKED, &SignalListView::OnItemUnchecked,
    this);
  Bind(wxEVT_LIST_ITEM_SELECTED, &SignalListView::OnItemSelected,
    this);
  Bind(wxEVT_LIST_ITEM_ACTIVATED, &SignalListView::OnItemActivated,
    this);
}

MdfDocument* SignalListView::GetDoc() const {
  const auto* signal_window = dynamic_cast<SignalWindow*>(GetParent());
  return signal_window != nullptr ? signal_window->GetDoc() : nullptr;
}

SignalWindow* SignalListView::GetSignalWindow() const {
  return dynamic_cast<SignalWindow*>(GetParent());
}

ConfigWindow* SignalListView::GetConfigWindow() const {
  const auto* signal_window = dynamic_cast<SignalWindow*>(GetParent());
  return signal_window != nullptr ? signal_window->GetConfigWindow() : nullptr;
}

ChildFrame* SignalListView::GetChildFrame() const {
  const auto* signal_window = dynamic_cast<SignalWindow*>(GetParent());
  return signal_window != nullptr ? signal_window->GetChildFrame() : nullptr;
}

void SignalListView::Redraw() {
  long selected = GetFirstSelected();
  if (selected < 0) {
    selected = 0;
  }

  MdfDocument* doc = GetDoc();
  if (doc == nullptr) {
    return;
  }
  DeleteAllItems();

  CreateFilterList();

  SetItemCount(static_cast<long>(filtered_list_.size()));
  if (selected >= 0 && selected < filtered_list_.size()) {
    Select(selected);
    EnsureVisible(selected);
  }
}

void SignalListView::UpdateSelection() const {
  const long item = GetFirstSelected();
  if (item < 0) {
    return;
  }
  const auto index = static_cast<size_t>(item);
  if (index >= filtered_list_.size()) {
    return;
  }

  ISignal* signal = filtered_list_[index];
  if (signal == nullptr) {
    return;
  }
  MdfDocument* doc = GetDoc();
  if (doc == nullptr) {
    return;
  }
  const ConfigData data(signal->Reader(), signal->BlockIndex());
  doc->SetLastConfigData(data);

  if (ChildFrame* frame = GetChildFrame(); frame != nullptr) {
    frame->RedrawDisplays();
  }

}

void SignalListView::ClearSelection() const {
  const MdfDocument* doc = GetDoc();
  if (doc == nullptr) {
    return;
  }
  SignalList signals = doc->GetSignalList();
  for (ISignal* signal : signals) {
    if (signal == nullptr) {
      continue;
    }
    signal->SetSelected(false);
  }
}

wxString SignalListView::OnGetItemText(long item, long column) const {
  if (item < 0 ) {
    return {};
  }
  const size_t index = static_cast<size_t>(item);
  if (index >= filtered_list_.size()) {
    return {};
  }
  const ISignal* signal = filtered_list_[index];
  if (signal == nullptr) {
    return {};
  }
  switch (column) {
    case 0:
      return wxString::FromUTF8(signal->Name());

    case 1:
      return wxString::FromUTF8(signal->Unit());

    case 2:
      return std::to_wstring(signal->NofSamples());

    default:
      break;
  }
  return {};
}

bool SignalListView::OnGetItemIsChecked(long item) const {
  if (item < 0 ) {
    return {};
  }
  const size_t index = static_cast<size_t>(item);
  if (index >= filtered_list_.size()) {
    return {};
  }
  const ISignal* signal = filtered_list_[index];
  if (signal == nullptr) {
    return {};
  }
  return signal->IsSelected();
}

void SignalListView::CreateFilterList() {
  filtered_list_.clear();

  const MdfDocument* doc = GetDoc();
  const SignalWindow* parent = GetSignalWindow();
  if (doc == nullptr || parent == nullptr) {
    return;
  }
  std::string name_filter = parent->GetNameFilter();
  if (name_filter.empty()) {
    name_filter = "*";
  } else if (name_filter.find_first_of('*') == std::string::npos) {
    name_filter.push_back('*');
  }
  const std::string unit_filter = parent->GetUnitFilter();
  const bool hide_no_samples = parent->GetHideNoSamples();
  const bool hide_array_values = parent->GetHideArrayValues();

  SignalList signal_list = doc->GetSignalList();
  // The signal list is sorted by name, so no sorting is needed.
  for (ISignal* signal : signal_list) {
    if (signal == nullptr) {
      continue;
    }
    const std::string& name = signal->Name();
    const bool name_match = WildcardMatch(name, name_filter, true);
    if (!name_match) {
      continue;
    }
    if (!unit_filter.empty()) {
      const bool unit_match = signal->Unit() == unit_filter;
      if (!unit_match) {
        continue;
      }
    }
    if (hide_no_samples && signal->NofSamples() == 0) {
      continue;
    }
    if (hide_array_values && signal->IsArray()) {
      continue;
    }

    filtered_list_.emplace_back(signal);
  }
}

void SignalListView::OnItemChecked(wxListEvent& event) {
  const long item = event.GetIndex();
  if (item < 0) {
    return;
  }

  const auto index = static_cast<size_t>(item);
  if (index >= filtered_list_.size()) {
    return;
  }

  ISignal* signal = filtered_list_[index];
  if (signal == nullptr) {
    return;
  }
  signal->SetSelected(true);
  Select(item, true);
  RefreshItem(item);
}

void SignalListView::OnItemUnchecked(wxListEvent& event) {
  const long item = event.GetIndex();
  if (item < 0) {
    return;
  }
  const auto index = static_cast<size_t>(item);
  if (index >= filtered_list_.size()) {
    return;
  }

  ISignal* signal = filtered_list_[index];
  if (signal == nullptr) {
    return;
  }
  signal->SetSelected(false);
  Select(item, true);
  RefreshItem(item);
}

// ReSharper disable once CppMemberFunctionMayBeConst
void SignalListView::OnItemSelected(wxListEvent&) {
  if (const ConfigWindow* config_window = GetConfigWindow();
      config_window != nullptr) {
    config_window->UpdateSelection();
  }
}

void SignalListView::OnItemActivated(wxListEvent& event) {
  const long item = event.GetIndex();
  if (item < 0) {
    return;
  }

  const auto index = static_cast<size_t>(item);
  if (index >= filtered_list_.size()) {
    return;
  }

  ISignal* signal = filtered_list_[index];
  if (signal == nullptr) {
    return;
  }
  signal->SetSelected(true);
  Select(item, true);
  RefreshItem(item);

  // Add item to the active display window
  if (SignalWindow* signal_window = GetSignalWindow();
      signal_window != nullptr) {
    signal_window->UpdateDisplayWindow();
  }

}

} // mdf::viewer