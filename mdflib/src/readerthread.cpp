/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */

#include "mdf/readerthread.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <memory>


#include "mdf/ichannelgroup.h"
#include "mdf/idatagroup.h"
#include "mdf/mdflogstream.h"
#include "mdfsignal.h"

using namespace std::filesystem;
using namespace std::chrono_literals;

namespace mdf {

ReaderThread::ReaderThread() {
  read_thread_ = std::thread(&ReaderThread::WorkerThread, this);
}

ReaderThread::~ReaderThread() {
  StopThread();
}

void ReaderThread::StopThread() {
  stop_thread_ = true;
  if (read_thread_.joinable()) {
    read_thread_.join();
  }
}

bool ReaderThread::AddMdfFile(const std::wstring& filename) {
  std::string fname;
  bool add = false;
  std::lock_guard lock(signal_mutex_);
  try {
    path fullname(filename);
    fname = fullname.string();
    if (filename.empty()) {
      throw std::invalid_argument("The filename cannot be empty");
    }
    if (!exists(fullname)) {
      throw std::runtime_error("The file does not exist");
    }
    auto reader = std::make_unique<MdfReader>(fullname);
    if ( !reader->IsOk()) {
      throw std::runtime_error("The file is not a valid MDF file");
    }
    const bool info = reader->ReadEverythingButData();
    if (!info) {
      throw std::runtime_error("Failed to read the configuration");
    }
    reader->Close();
    CreateUniqueName(*reader);
    const bool signals = CreateSignals(*reader);
    if (!signals) {
      throw std::runtime_error("Failed to create signals");
    }
    reader_list_.emplace_back(std::move(reader));
    add = true;
  } catch (const std::exception& error) {
    MDF_ERROR() << "Failed to add MDF file. Error: " << error.what()
      << ", File: " << fname;
  }
  return add;
}

void ReaderThread::DeleteMdfFile(const std::wstring& filename) {
  std::string fname;
  std::lock_guard lock(signal_mutex_);
  try {
    path fullname(filename);
    fname = fullname.filename().string();
    auto itr = reader_list_.begin();
    MdfReader* reader = nullptr;
    for (; itr != reader_list_.end(); ++itr) {
      const auto& read = *itr;
      if (read && read->WFilename() == filename) {
        reader = read.get();
        break;;
      }
    }
    if (reader == nullptr || itr == reader_list_.end()) {
      return;;
    }
    DeleteSignals(*reader);
    reader_list_.erase(itr);

  } catch (const std::exception& error) {
    MDF_ERROR() << "Failed to delete MDF file. Error: " << error.what()
      << ", File: " << fname;
  }
}

void ReaderThread::SetProgressInfo(size_t progress_value,
                                   std::string progress_info) const {
  std::lock_guard lock(progress_mutex_);
  progress_value_ = progress_value;
  progress_info_ = std::move(progress_info);
}

void ReaderThread::GetProgressInfo(size_t& progress_value,
                                   std::string& progress_info) const {
  std::lock_guard lock(progress_mutex_);
  progress_value = progress_value_;
  progress_info = progress_info_;
}

std::vector<ISignal*> ReaderThread::Signals() const {
  std::vector<ISignal*> signals;
  std::lock_guard lock(signal_mutex_);

  try {
    signals.resize(signal_list_.size(), nullptr);
    size_t index = 0;
    for (const auto& [channel, signal] :
      signal_list_) {
      signals[index] = signal.get();
      ++index;
    }
    std::sort(signals.begin(), signals.end(),
      [] (const ISignal* lhs, const ISignal* rhs) -> bool {
        if (lhs == nullptr || rhs == nullptr) {
          return false;
        }
        return lhs->Name() < rhs->Name();
    });

  } catch (const std::exception& error) {
    MDF_ERROR() << "Failed to get signals. Error: " << error.what();
  }
  return signals;
}

std::vector<ISignal*> ReaderThread::SelectedSignals() const {
  std::vector<ISignal*> signals;
  std::lock_guard lock(signal_mutex_);

  try {
    signals.reserve(signal_list_.size());
    for (const auto& [channel, signal] :
      signal_list_) {
      if (!signal || !signal->IsSelected()) {
        continue;
      }
      signals.push_back(signal.get());
    }
    std::sort(signals.begin(), signals.end(),
      [] (const ISignal* lhs, const ISignal* rhs) -> bool {
        if (lhs == nullptr || rhs == nullptr) {
          return false;
        }
        return lhs->Name() < rhs->Name();
    });
  } catch (const std::exception& error) {
    MDF_ERROR() << "Failed to get selected signals. Error: " << error.what();
  }
  return signals;
}


ReaderList ReaderThread::Readers() const {
  ReaderList readers;
  std::lock_guard lock(signal_mutex_);
  try {
    readers.resize(reader_list_.size(), nullptr);
    for (size_t index = 0; index < reader_list_.size(); ++index) {
      MdfReader* reader = reader_list_[index].get();
      readers[index] = reader;
    }
  } catch (const std::exception& error) {
    MDF_ERROR() << "Failed to get files. Error: " << error.what();
  }
  return readers;
}

ISignal* ReaderThread::GetSignal(const IChannel* channel) const {
  std::lock_guard lock(signal_mutex_);
  const auto itr = signal_list_.find(channel);
  return itr == signal_list_.cend() ? nullptr : itr->second.get();
}

void ReaderThread::FireValueUpdateEvent() {
  // This function should be implemented to notify observers of value updates.
  // This functionality is dependent on the user application.
}

void ReaderThread::CreateUniqueName(MdfReader& reader) const {
  try {
    const path fullname(reader.WFilename());
    const std::wstring base_name = fullname.stem().wstring();
    std::wstring name = base_name;
    bool unique = false;
    for (size_t index = 1; index < 100; ++index) {
      const auto itr = std::find_if(
        reader_list_.cbegin(), reader_list_.cend(),
        [name] (const auto& reader1) -> bool {
          const MdfReader* reader2 = reader1.get();
          if (reader2 == nullptr) {
            return false;
          }
          return reader2->GetName() == name;
      });

      if (itr == reader_list_.cend()) {
        unique = true;
        break;
      }
      name = base_name + L"_" + std::to_wstring(index);
    }
    if (!unique) {
      throw std::runtime_error("Failed to create an unique name for the MDF file.");
    }
    reader.SetName(name);
  } catch (const std::exception& error) {
    const std::string fname = reader.Filename();
    MDF_ERROR() << "Failed to create an unique name for the MDF file. Error:  "
      << error.what() << ", File: " << fname;
  }
}

bool ReaderThread::CreateSignals(MdfReader& reader) {
  bool create = false;
  try {
    const MdfFile* file = reader.GetFile();
    if (file == nullptr) {
      throw std::runtime_error("Missing file");
    }
    const IHeader* header = file->Header();
    if (header == nullptr) {
      throw std::runtime_error("Missing header block (HD)");
    }
    const auto dg_list = header->DataGroups();
    for (IDataGroup* data_group : dg_list) {
      if (data_group == nullptr) {
        continue;
      }
      const auto cg_list = data_group->ChannelGroups();
      for (const IChannelGroup* channel_group : cg_list) {
        if (channel_group == nullptr) {
          continue;
        }
        const auto cn_list = channel_group->Channels();
        for (const IChannel* channel : cn_list) {
          if (channel == nullptr) {
            continue;
          }
          auto signal = std::make_unique<MdfSignal>(&reader, data_group,
            channel_group, channel);
          signal_list_.emplace(channel, std::move(signal));
        }
      }
    }

    // Attach the master signals to all of the signal in the signal list
    for (const auto& [channel, signal] : signal_list_) {
      if (channel == nullptr || !signal) {
        continue;
      }
      if (channel->Type() == ChannelType::Master ||
          channel->Type() == ChannelType::VirtualMaster) {
        signal->SetMaster(signal.get());
      }
      const IChannelGroup* channel_group = signal->ChannelGroup();
      if (channel_group == nullptr) {
        continue;
      }
      const IChannel* master = channel_group->GetMasterChannel();
      if (master == nullptr) {
        continue;
      }
      const auto itr = signal_list_.find(master);
      if (itr != signal_list_.cend()) {
        signal->SetMaster(itr->second.get());
      }
    }

    create = true;
  } catch (const std::exception& error) {
    MDF_ERROR() << "Failed to create signals. Error: " << error.what();
  }
  return create;
}

void ReaderThread::DeleteSignals(const MdfReader& reader) {
  for (auto itr = signal_list_.begin(); itr != signal_list_.end();
    /* No ++itr here */) {
    const ISignal* signal = itr->second.get();
    if (signal == nullptr) {
      itr = signal_list_.erase(itr);
      continue;
    }
    const MdfReader* read = signal->Reader();
    if (read == &reader) {
      itr = signal_list_.erase(itr);
      continue;
    }
    ++itr;
  }
}

void ReaderThread::WorkerThread() {
  bool fetch_value = false;
  while(!stop_thread_) {
    // Check if any active channels should be fetched.
    // Activate the master channel as well in this scan
    if (fetch_value) {
      std::this_thread::yield();
    } else {
      std::this_thread::sleep_for(100ms);
    }

    fetch_value = false;
    {
      std::lock_guard lock(signal_mutex_);
      CreateFetchList();
      if (fetch_map_.empty()) {
        continue;
      }
      MDF_DEBUG() << "Fetch list created";
      CreateReadList();
      if (stop_thread_) {
        continue;
      }

      FetchData();
      if (stop_thread_) {
        continue;
      }
    }
    MDF_DEBUG() << "Update GUI Event";
    FireValueUpdateEvent();
    fetch_value = true;
  }
}

void ReaderThread::CreateFetchList() {
  fetch_map_.clear();
  {

    for (const auto& [channel, signal] : signal_list_) {
      if (!signal || channel == nullptr) {
        continue;
      }
      if (signal->IsActive() && !signal->HaveData()) {
        fetch_map_.emplace(channel, signal.get());
      }
    }
  }

  std::set<const IChannel*> master_channels;
  for (const auto& [channel, signal] : fetch_map_) {
    if (signal == nullptr) {
      continue;
    }
    const IChannelGroup* channel_group = signal->ChannelGroup();
    if (channel_group == nullptr) {
      continue;
    }
    const IChannel* master = channel_group->GetMasterChannel();
    if (master == nullptr || master == channel) {
      continue;
    }
    master_channels.emplace(master);
  }

  for (const auto& [channel, signal] : signal_list_) {
    if (!signal || signal->HaveData() || signal->IsActive()
        || channel == nullptr) {
      continue;
    }
    const auto itr_master = master_channels.find(channel);
    if (itr_master == master_channels.cend()) {
      continue;
    }
    signal->SetActive(true);
    fetch_map_.emplace(channel, signal.get());
  }
}

void ReaderThread::CreateReadList() {
  read_info_list_.clear();
  // Create a list that is sorted on reader, DG to minimize the read.
  for (const auto& [channel, signal] : fetch_map_) {
    if (signal == nullptr || channel == nullptr) {
      continue;
    }
    MdfReader* reader = signal->Reader();
    IDataGroup* data_group = signal->DataGroup();
    const IChannelGroup* channel_group = signal->ChannelGroup();
    if (reader == nullptr || data_group == nullptr || channel_group == nullptr) {
      continue;
    }
    auto itr = std::find_if(read_info_list_.begin(),
           read_info_list_.end(),
      [&] (const auto& read_info)->bool {
         return read_info.reader == reader &&
                read_info.data_group == data_group;
    });
    if (itr == read_info_list_.end()) {
      ReadInfo read_info;
      read_info.reader = reader;
      read_info.data_group = data_group;
      auto observer = CreateChannelObserver(
        *data_group,*channel_group, *channel);
      read_info.observer_list.emplace_back(std::move(observer));
      read_info_list_.emplace_back(std::move(read_info));
    } else {
      ReadInfo& read_info = *itr;
      read_info.reader = reader;
      read_info.data_group = data_group;
      auto observer = CreateChannelObserver(
        *data_group,*channel_group, *channel);

      read_info.observer_list.emplace_back(std::move(observer));
    }
  }
}

void ReaderThread::FetchData() {
  if (read_info_list_.empty()) {
    return;
  }

  size_t read_count = 0;
  for (auto& read_info : read_info_list_) {
    MdfReader* reader = read_info.reader;
    IDataGroup* data_group = read_info.data_group;
    if (reader == nullptr || data_group == nullptr) {
      continue;
    }
    const size_t progress = read_count * 100U / read_info_list_.size();
    SetProgressInfo(progress, reader->ShortName());
    const bool read_data = reader->ReadData(*data_group);
    if (!read_data) {
      const std::string filename = reader->Filename();
      MDF_ERROR() << "Failed to read data from file. File: " << filename;
    }
    for (auto& observer : read_info.observer_list) {
      if (!observer) {
        continue;
      }
      const IChannel& channel = observer->Channel();
      auto itr = fetch_map_.find(&channel);
      if (itr == fetch_map_.end()) {
        continue;
      }
      ISignal* signal = itr->second;
      if (signal == nullptr) {
        continue;
      }
      signal->SetData(std::move(observer));
      signal->SetHaveData(true);
    }
    ++read_count;
  }
  if (!fetch_map_.empty()) {
    SetProgressInfo(100, "Ready");

  }
  fetch_map_.clear();
  read_info_list_.clear();
}

} // mdf