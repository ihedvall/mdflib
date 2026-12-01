/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <deque>

#include <wx/listctrl.h>

#include "mdf/isignal.h"

namespace mdf::viewer {

class MdfDocument;
class ChildFrame;
class ConfigWindow;
class SignalWindow;

class SignalListView : public wxListView {
public:
  SignalListView(wxWindow* parent, wxWindowID id = wxID_ANY);
  [[nodiscard]] MdfDocument* GetDoc() const;
  [[nodiscard]] SignalWindow* GetSignalWindow() const;
  [[nodiscard]] ConfigWindow* GetConfigWindow() const;
  [[nodiscard]] ChildFrame* GetChildFrame() const;
  void Redraw();
  void UpdateSelection() const;
  void ClearSelection() const;
protected:
  [[nodiscard]] wxString OnGetItemText(long item, long column) const override;
  [[nodiscard]] bool OnGetItemIsChecked (long item) const override;
private:
  std::deque<ISignal*> filtered_list_;
  void CreateFilterList();
  void OnItemChecked(wxListEvent& event);
  void OnItemUnchecked(wxListEvent& event);
  void OnItemSelected(wxListEvent& event);
  void OnItemActivated(wxListEvent& event);
};

}  // namespace mdf::viewer

