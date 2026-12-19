/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <wx/aui/auibook.h>
#include <wx/bmpbndl.h>
#include <wx/vector.h>

#include <plot/layer.h>
#include <mdf/isignal.h>

namespace mdf::viewer {

class MdfDocument;
class InfoWindow;


class DisplayWindow : public wxNotebook {
public:
  DisplayWindow(wxWindow* parent, wxWindowID id);
  [[nodiscard]] MdfDocument* GetDoc() const;
  void Redraw() const;
  void AddLinePlot(plot::Layer& lineplot);
  void AddAlphaNumeric(plot::Layer& alpha_numeric);
  void AddDataGrid(plot::Layer& data_grid);
  void DeleteLayer(size_t layer_index);
  void AddSelectedSignals() const;
  void SelectLayer(size_t layer_index);
  void ChangePageTitle(size_t layer_index);

private:
  wxVector<wxBitmapBundle> image_list_;
  InfoWindow* info_window_ = nullptr;

  static void AddLayerSignal(plot::Layer& layer, const ISignal& mdf_signal);
  void CreateImageList();
  void OnPageChanged(wxNotebookEvent& event);

};

}  // namespace mdf::viewer


