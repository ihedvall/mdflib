/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */

// ReSharper disable CppUnusedIncludeDirective
// ReSharper disable CppParameterMayBeConstPtrOrRef
#include "displaywindow.h"

#include <array>

#include <wx/bitmap.h>

#include <mpcolourscheme.h>

#include <plot/lineplotwindow.h>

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
#include "img/info16.cpp"
#include "img/infod32.cpp"
#include "img/infod24.cpp"
#include "img/infod16.cpp"
#include "img/chart32.cpp"
#include "img/chart24.cpp"
#include "img/chart16.cpp"

constexpr int kBmpInfo = 0;
constexpr int kBmpInfoDisabled = 1;
constexpr int kBmpChart = 2;
constexpr int kBmpChartDisabled = 3;

constexpr size_t kInfoPage = 0;

SignalValueType ChannelDataTypeToSignalValueType(const IChannel& channel) {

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
      return SignalValueType::kUint;

    case ChannelDataType::CanOpenDate:
    case ChannelDataType::CanOpenTime:
      return SignalValueType::kUint;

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

}

namespace mdf::viewer {
DisplayWindow::DisplayWindow(wxWindow* parent, wxWindowID id)
  : wxNotebook(parent, id, wxDefaultPosition, wxDefaultSize,
    wxNB_TOP) {
  CreateImageList();
  SetImages(image_list_);

  info_window_ = new InfoWindow(this, kIdInfoWindow);
  wxNotebook::InsertPage(kInfoPage, info_window_,
    "Information", true, kBmpInfo);
  Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, &DisplayWindow::OnPageChanged, this);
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
  const int selected_page = GetSelection();
  if (selected_page == wxNOT_FOUND) {
    return;
  }

  switch (static_cast<size_t>(selected_page)) {
    case kInfoPage:
      if (info_window_ != nullptr) {
        info_window_->Redraw();
      }
      break;

    default:
      break;
  }
}

void DisplayWindow::AddLinePlot() {
  mpColourScheme& scheme = mpColourScheme::Instance();
  scheme.SetColourScheme(mp_Colour_Scheme::SystemMode);

  MdfDocument* doc = GetDoc();
  if (doc == nullptr) {
    return;
  }
  Configuration& config = doc->GetConfiguration();

  const auto& layers = config.GetLayers();
  std::ostringstream temp;
  if (config.GetName().empty()) {
    temp << "Layer_" << layers.size() + 1;
  } else {
    temp << config.GetName() << "_" << layers.size() + 1;
  }
  const size_t layer_index = layers.size() + kInfoPage + 1;

  Layer layer;
  layer.SetIndex(layer_index);
  layer.SetName(temp.str());

  layer.SetDescription("Line plot display");
  layer.SetUtcBaseTime(0);
  layer.SetLayoutType(LayoutType::kLinePlotLayout);

  Layer& line_plot = config.AddLayer(layer);
  if (ConfigWindow* config_window = doc->GetConfigWindow();
    config_window != nullptr) {
    config_window->RedrawTree();
  }

  auto* page_window = new LinePlotWindow(this);
  page_window->SetProject(&line_plot);

  const size_t page_index = line_plot.GetIndex();
  const wxString page_title = line_plot.GetName();
  InsertPage(page_index, page_window, page_title,
    true, kBmpChart);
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
  const auto page = static_cast<size_t>(selection);
  if (page == kInfoPage) {
    // Cannot add signals to info page
    return;
  }
  wxWindow* page_window = GetPage(page);
  if (page_window == nullptr) {
    return;
  }
  Configuration& config = doc->GetConfiguration();
  Layer* layer = config.GetLayer(page);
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

  SignalValueType type = ChannelDataTypeToSignalValueType(*channel);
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
    if (const IChannelConversion* conversion = channel->ChannelConversion();
        conversion != nullptr) {
      // Todo: Fix enumerate handling
        }
    if (channel->IsDecimalUsed()) {
      layer_signal.SetPrecision(channel->Decimals());
    }
  }

  const ISignal* master = mdf_signal.GetMaster();
  if (master != nullptr) {
    layer_signal.SetMasterName(master->Name());
    layer_signal.SetMasterSource(master->Source());
    if (const IChannel* master_channel = master->Channel();
        master_channel != nullptr ) {
      if (master_channel->IsDecimalUsed()) {
        layer_signal.SetPrecision(master_channel->Decimals());
      }
        }
  }

  if (master == &mdf_signal) {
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
 //   wxBITMAP_PNG(info16),
    wxBITMAP_PNG(info24),
    wxBITMAP_PNG(info32),
  };
  const std::vector<wxBitmap> infod_list = {
 //   wxBITMAP_PNG(infod16),
    wxBITMAP_PNG(infod24),
    wxBITMAP_PNG(infod32),
  };
  const std::vector<wxBitmap> chart_list = {
//    wxBITMAP_PNG(chart16),
    wxBITMAP_PNG(chart24),
    wxBITMAP_PNG(chart32),
  };
  const std::vector<wxBitmap> chartd_list = {
//    wxBITMAP_PNG(chartd16),
    wxBITMAP_PNG(chartd24),
    wxBITMAP_PNG(chartd32),
  };
  image_list_.emplace_back(wxBitmapBundle::FromBitmaps(info_list));
  image_list_.emplace_back(wxBitmapBundle::FromBitmaps(infod_list));
  image_list_.emplace_back(wxBitmapBundle::FromBitmaps(chart_list));
  image_list_.emplace_back(wxBitmapBundle::FromBitmaps(chartd_list));
}

void DisplayWindow::OnPageChanged(wxBookCtrlEvent& event) {
  MdfDocument* doc = GetDoc();
  if (doc == nullptr) {
    return;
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