/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */

// ReSharper disable CppUnusedIncludeDirective
// ReSharper disable CppParameterMayBeConstPtrOrRef
#include "displaywindow.h"

#include <array>

#include <wx/bitmap.h>
#include <wx/settings.h>

#include <mpcolourscheme.h>

#include <plot/lineplotwindow.h>
#include <plot/alphanumericwindow.h>
#include <plot/datagridwindow.h>
#include <plot/datagriddisplay.h>

#include "mdf/mdflogstream.h"

#include "childframe.h"
#include "infowindow.h"
#include "mdfdocument.h"
#include "windowid.h"

using namespace plot;
using namespace mdf;

namespace {
#include "img/info32.cpp"
#include "img/info24.cpp"
#include "img/infod32.cpp"
#include "img/infod24.cpp"

#include "img/chart32.cpp"
#include "img/chart24.cpp"
#include "img/chartd32.cpp"
#include "img/chartd24.cpp"

#include "img/alpha32.cpp"
#include "img/alpha24.cpp"
#include "img/alpha32d.cpp"
#include "img/alpha24d.cpp"

#include "img/cell32.cpp"
#include "img/cell24.cpp"
#include "img/cell32d.cpp"
#include "img/cell24d.cpp"

constexpr size_t kBmpInfo = 0;
constexpr size_t kBmpInfoDisabled = 1;
constexpr size_t kBmpChart = 2;
constexpr size_t kBmpChartDisabled = 3;
constexpr size_t kBmpAlphaNumeric = 4;
constexpr size_t kBmpAlphaNumericDisabled = 5;
constexpr size_t kBmpDataGrid = 6;
constexpr size_t kBmpDataGridDisabled = 7;

}

namespace mdf::viewer {
DisplayWindow::DisplayWindow(wxWindow* parent, wxWindowID id)
  : wxNotebook(parent, id, wxDefaultPosition, wxDefaultSize,
    wxNB_TOP) {
  CreateImageList();
  SetImages(image_list_);

  info_window_ = new InfoWindow(this, kIdInfoWindow);
  wxNotebook::AddPage(info_window_, "Information",
    true, kBmpInfo);
  Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, &DisplayWindow::OnPageChanged,
    this);
}

MdfDocument* DisplayWindow::GetDoc() const {
  wxWindow* parent = GetParent();
  if (parent == nullptr) {
    return nullptr;
  }
  wxWindow* panel = parent->GetParent();
  if (panel == nullptr) {
    return nullptr;
  }
  if (auto* frame =  dynamic_cast<ChildFrame*>(panel->GetParent());
    frame != nullptr) {
    return frame->GetDoc();
  }
  return nullptr;
}

void DisplayWindow::Redraw() const {
  //const int selected_page = GetSelection();
  //if (selected_page == wxNOT_FOUND) {
  //  return;
  //}
  const size_t pages = GetPageCount();
  for (size_t page = 0; page < pages; ++page) {
    wxWindow* page_window = GetPage(page);
    if (page_window == nullptr) {
      continue;
    }
    if (auto* info_win = dynamic_cast<InfoWindow*>(page_window);
      info_win != nullptr) {
      info_win->Redraw();
    } else if (auto* layer_win = dynamic_cast<LayerWindow*>(page_window);
      layer_win != nullptr) {
      layer_win->Redraw();
    }
  }
}

void DisplayWindow::AddLinePlot(Layer& line_plot) {
  auto* page_window = new LinePlotWindow(this);
  page_window->SetLayer(&line_plot);
  line_plot.SetLayerWindow(page_window);

  const wxString page_title = line_plot.GetName();
  AddPage(page_window, page_title,
    true, kBmpChart);
  Redraw();
  Refresh();
}

void DisplayWindow::AddAlphaNumeric(Layer& alpha_numeric) {
  auto* page_window = new AlphaNumericWindow(this);
  page_window->SetLayer(&alpha_numeric);
  alpha_numeric.SetLayerWindow(page_window);

  const wxString page_title = alpha_numeric.GetName();
  AddPage(page_window, page_title, true, kBmpAlphaNumeric);
  Redraw();
  Refresh();
}

void DisplayWindow::AddDataGrid(Layer& data_grid) {
  auto* page_window = new DataGridWindow(this);
  page_window->SetLayer(&data_grid);
  data_grid.SetLayerWindow(page_window);

  const wxString page_title = data_grid.GetName();
  AddPage(page_window, page_title, true, kBmpDataGrid);
  Redraw();
  Refresh();
}

void DisplayWindow::DeleteLayer(size_t layer_index) {
  MdfDocument* doc = GetDoc();
  if (doc == nullptr) {
    return;
  }
  Configuration& config = doc->GetConfiguration();
  const Layer* layer = config.GetLayer(layer_index);
  if (layer == nullptr) {
    return;
  }
  const std::string& name = layer->GetName();
  const wxString title = wxString::FromUTF8(name);
  const size_t page_count = GetPageCount();
  for (size_t page = 0; page < page_count; ++page) {
    wxString page_title = GetPageText(page);
    if (page_title == title) {
      DeletePage(page);
      break;
    }
  }

  config.DeleteLayer(name);

  Redraw();
  Refresh();
}

void DisplayWindow::AddSelectedSignals() const {
  MdfDocument* doc = GetDoc();
  if (doc == nullptr) {
    return;
  }

  const int selection = GetSelection();
  if (selection == wxNOT_FOUND) {
    return;
  }
  const auto page_index = static_cast<size_t>(selection);
  auto* layer_window = dynamic_cast<LayerWindow*>(GetPage(page_index));
  if (layer_window == nullptr) {
    return;
  }
  const wxString name = GetPageText(page_index);
  Configuration& config = doc->GetConfiguration();
  Layer* layer = config.GetLayer(name.utf8_string());
  if (layer == nullptr) {
    return;
  }
  SignalList mdf_signals = doc->GetSelectedSignalList();
  for (const ISignal* mdf_signal : mdf_signals) {
    if (mdf_signal == nullptr) {
      continue;
    }
    AddLayerSignal(*layer, *mdf_signal);
  }
  wxCommandEvent event(PROJECT_CHANGED);
  layer->ProcessEventLocally(event);
}

void DisplayWindow::SelectLayer(size_t layer_index) {
  MdfDocument* doc = GetDoc();
  if (doc == nullptr) {
    return;
  }
  Configuration& config = doc->GetConfiguration();
  const Layer* layer = config.GetLayer(layer_index);
  if (layer == nullptr) {
    return;
  }
  const std::string& name = layer->GetName();
  const wxString title = wxString::FromUTF8(name);
  const size_t page_count = GetPageCount();
  for (size_t page = 0; page < page_count; ++page) {
    wxString page_title = GetPageText(page);
    if (page_title == title) {
      SetSelection(page);
      break;
    }
  }
}

void DisplayWindow::ChangePageTitle(size_t layer_index) {
  const size_t page_count = GetPageCount();
  for (size_t page = 0; page < page_count; ++page) {
    auto* layer_window = dynamic_cast<LayerWindow*>(GetPage(page));

    if (layer_window == nullptr ||
       layer_window->GetLayerIndex() != layer_index) {
      continue;
    }
    if (const Layer* layer = layer_window->GetLayer(); layer != nullptr) {
      const auto name = wxString::FromUTF8(layer->GetName());
      SetPageText(page, name);
    }
  }
}

void DisplayWindow::AddLayerSignal(Layer& layer, const ISignal& mdf_signal) {
  IChannel* channel = const_cast<IChannel*>(mdf_signal.Channel());
  if (channel == nullptr) {
    return;
  }

  const Signal* exist_signal = layer.GetSignalByUserObject(channel);
  if (exist_signal != nullptr) {
    // Already added to the layer
    return;
  }

  SignalValueType type = MdfDocument::ChannelDataTypeToSignalValueType(*channel);
  Signal layer_signal;
  layer_signal.SetType(type);
  layer_signal.SetUserObject(channel);
  std::string display_name = channel->DisplayName();
  if (display_name.empty()) {
    display_name = mdf_signal.Name();
  }
  layer_signal.SetName(std::move(display_name));
  layer_signal.SetDescription(mdf_signal.Description());
  layer_signal.SetUnit(mdf_signal.Unit());
  layer_signal.SetSource(mdf_signal.Source());
  layer_signal.SetMin(mdf_signal.Min());
  layer_signal.SetMax(mdf_signal.Max());
  if (channel != nullptr) {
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
  }

  const ISignal* master = mdf_signal.GetMaster();
  if (master != nullptr) {
    layer_signal.SetMasterName(master->Name());
    layer_signal.SetMasterSource(master->Source());
  }

  if (master == &mdf_signal) {
    layer_signal.SetMaster(true);
    layer_signal.SetActive(false);
  } else if (layer.GetSignals().size() < 4) {
    layer_signal.SetActive(true);
  } else {
    layer_signal.SetActive(false);
  }

  // Attach signal values
  MdfDocument::AddSignalValues(layer_signal, mdf_signal);
  layer.AddSignal(layer_signal);
}

void DisplayWindow::CreateImageList() {
  const std::vector<wxBitmap> info_list = {
    wxBITMAP_PNG(info24),
    wxBITMAP_PNG(info32),
  };
  const std::vector<wxBitmap> infod_list = {
    wxBITMAP_PNG(infod24),
    wxBITMAP_PNG(infod32),
  };

  const std::vector<wxBitmap> chart_list = {
    wxBITMAP_PNG(chart24),
    wxBITMAP_PNG(chart32),
  };
  const std::vector<wxBitmap> chartd_list = {
    wxBITMAP_PNG(chartd24),
    wxBITMAP_PNG(chartd32),
  };

  const std::vector<wxBitmap> alpha_list = {
    wxBITMAP_PNG(alpha24),
    wxBITMAP_PNG(alpha32),
  };
  const std::vector<wxBitmap> alphad_list = {
    wxBITMAP_PNG(alpha24d),
    wxBITMAP_PNG(alpha32d),
  };

  const std::vector<wxBitmap> cell_list = {
    wxBITMAP_PNG(cell24),
    wxBITMAP_PNG(cell32),
  };
  const std::vector<wxBitmap> celld_list = {
    wxBITMAP_PNG(cell24d),
    wxBITMAP_PNG(cell32d),
  };
  image_list_.emplace_back(wxBitmapBundle::FromBitmaps(info_list));
  image_list_.emplace_back(wxBitmapBundle::FromBitmaps(infod_list));
  image_list_.emplace_back(wxBitmapBundle::FromBitmaps(chart_list));
  image_list_.emplace_back(wxBitmapBundle::FromBitmaps(chartd_list));
  image_list_.emplace_back(wxBitmapBundle::FromBitmaps(alpha_list));
  image_list_.emplace_back(wxBitmapBundle::FromBitmaps(alphad_list));
  image_list_.emplace_back(wxBitmapBundle::FromBitmaps(cell_list));
  image_list_.emplace_back(wxBitmapBundle::FromBitmaps(celld_list));
}

void DisplayWindow::OnPageChanged(wxNotebookEvent& event) {
  MdfDocument* doc = GetDoc();
  if (doc == nullptr) {
    return;
  }
  const int page_count = GetPageCount();
  const int page_selected = event.GetSelection();
  for (int page = 0; page < page_count; ++page) {
    const bool selected = page == page_selected;
    const auto* layer_window = dynamic_cast<LayerWindow*>(GetPage(page));
    if (layer_window == nullptr) {
       SetPageImage(page, selected ? kBmpInfo : kBmpInfoDisabled);
    } else if (const Layer* layer = layer_window->GetLayer();
               layer != nullptr) {
      switch (layer->GetLayoutType()) {
        case LayoutType::kLinePlotLayout:
          SetPageImage(page, selected ? kBmpChart : kBmpChartDisabled);
          break;

        case LayoutType::kAlphaNumericLayout:
          SetPageImage(page, selected ?
            kBmpAlphaNumeric : kBmpAlphaNumericDisabled);
          break;

        case LayoutType::kDataGridLayout:
          SetPageImage(page, selected ? kBmpDataGrid : kBmpDataGridDisabled);
          break;

        default:
          break;
      }
    }

  }
  const Configuration& config = doc->GetConfiguration();
  {
    const int old_page = event.GetOldSelection();
    if (old_page == 0) {
      SetPageImage(old_page, kBmpInfoDisabled);
    } else if (old_page > 0) {
      if (const Layer* layer = config.GetLayer(old_page); layer != nullptr) {
        switch (layer->GetLayoutType()) {
          case LayoutType::kLinePlotLayout:
            SetPageImage(old_page, kBmpChartDisabled);
            break;

          default:
            break;
        }
      }
    }
  }
  {
    const int new_page = event.GetSelection();
    if (new_page == 0) {
      SetPageImage(new_page, kBmpInfo);
    } else if (new_page > 0) {
      if (const Layer* layer = config.GetLayer(new_page); layer != nullptr) {
        switch (layer->GetLayoutType()) {
          case LayoutType::kLinePlotLayout:
            SetPageImage(new_page, kBmpChart);
            break;

          default:
            break;
        }
      }
    }
  }
}

} // mdf::viewer