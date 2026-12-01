/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <wx/notebook.h>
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
  void AddLinePlot();
  void AddSelectedSignals() const;
private:
  wxVector<wxBitmapBundle> image_list_;
  InfoWindow* info_window_ = nullptr;

  static void AddLayerSignal(plot::Layer& layer, const ISignal& mdf_signal);
  void CreateImageList();
  void OnPageChanged(wxNotebookEvent& event);

};

}  // namespace mdf::viewer


