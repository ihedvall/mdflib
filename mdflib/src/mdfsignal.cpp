/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */

#include "mdfsignal.h"

#include "mdf/mdfreader.h"

namespace mdf {
MdfSignal::MdfSignal(MdfReader* reader, IDataGroup* data_group,
        const IChannelGroup* channel_group, const IChannel* channel)
: ISignal(),
  reader_(reader),
  data_group_(data_group),
  channel_group_(channel_group),
  channel_(channel) {
  if (channel_ != nullptr) {
    name_ = channel->DisplayName();
    if (name_.empty()) {
      name_ = channel->Name();
    }
  }
}

void MdfSignal::SetSelected(bool selected) {
  selected_ = selected;
}

void MdfSignal::SetActive(bool active) {
  active_ = active;
}

void MdfSignal::SetHaveData(bool have_data) {
  have_data_ = have_data;
}

SignalDataSource MdfSignal::DataSource() const {
  return SignalDataSource::kMdf;
}

std::string MdfSignal::Description() const {
  return channel_ != nullptr ? channel_->Description() : std::string();
}

std::string MdfSignal::Unit() const {
  return channel_ != nullptr ? channel_->Unit() : std::string();
}

size_t MdfSignal::NofSamples() const {
   return channel_group_ != nullptr ? channel_group_->NofSamples() : 0;
}

std::string MdfSignal::Source() const {
  // Filename|DG Name|CG Name|Channel Name

  std::ostringstream temp;
  if (reader_ != nullptr) {
    temp << reader_->Filename() << "|";
  }
  if (data_group_ != nullptr) {
    temp << data_group_->Name() << "|";
  }
  if (channel_group_ != nullptr) {
    temp << channel_group_->Name() << "|";
  }
  if (channel_ != nullptr) {
    temp << channel_->Name();
  }
  return temp.str();
}

MdfReader* MdfSignal::Reader() const {
  return reader_;
}
IDataGroup* MdfSignal::DataGroup() const {
  return data_group_;
}

const IChannelGroup* MdfSignal::ChannelGroup() const {
  return channel_group_;
}

const IChannel* MdfSignal::Channel() const {
  return channel_;
}

double MdfSignal::Min() const {
  double min = 0.0;
  if (channel_ != nullptr) {
    if (const auto range = channel_->Range();
        range.has_value() ) {
      min = range.value().first;
    }
  }
  return min;
}

double MdfSignal::Max() const {
  double max = 0.0;
  if (channel_ != nullptr) {
    if (const auto range = channel_->Range();
        range.has_value() ) {
      max = range.value().second;
    }
  }
  return max;
}

int64_t MdfSignal::BlockIndex() const {
  return channel_ != nullptr ? channel_->Index() : -1;
}

bool MdfSignal::IsArrayValue() const {
  if (channel_ == nullptr) {
    return false;
  }
  switch (channel_->Type()) {
    case ChannelType::VariableLength:
    case ChannelType::MaxLength:
      return true;

    default:
      break;
  }
  switch (channel_->DataType()) {
    case ChannelDataType::StringAscii:
    case ChannelDataType::StringUTF8:
    case ChannelDataType::StringUTF16Be:
    case ChannelDataType::StringUTF16Le:
    case ChannelDataType::ByteArray:
    case ChannelDataType::MimeSample:
    case ChannelDataType::MimeStream:
      return true;

    default:
      break;
  }
  return false;

}
bool MdfSignal::IsBusValue() const {
  if (channel_ == nullptr || channel_group_ == nullptr) {
    return false;
  }

  // Note, that the CgFlag::BusEvent flagged group, may contain non bus
  // channels. Plain bus event do only contain bus channels.
  if ((channel_group_->Flags() & CgFlag::PlainBusEvent) != 0) {
    return true;
  }
  if ((channel_->Flags() & CnFlag::BusEvent) != 0) {
    return true;
  }
  return false;
}
} // mdf