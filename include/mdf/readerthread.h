/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <string>
#include <memory>
#include <deque>
#include <vector>
#include <unordered_map>
#include <thread>
#include <mutex>

#include "mdf/mdfreader.h"
#include "mdf/isignal.h"

namespace mdf {

using SignalList = std::vector<ISignal*>;
using ReaderList = std::vector<MdfReader*>;

class ReaderThread {
public:
  ReaderThread();
  virtual ~ReaderThread();

  bool AddMdfFile(const std::wstring& filename);
  void DeleteMdfFile(const std::wstring& filename);

  void SetProgressInfo(size_t progress_value, std::string progress_info) const;
  void GetProgressInfo(size_t& progress_value, std::string& progress_info) const;

  [[nodiscard]] SignalList Signals() const;
  [[nodiscard]] SignalList SelectedSignals() const;

  [[nodiscard]] ReaderList Readers() const;
  [[nodiscard]] ISignal* GetSignal(const IChannel* channel) const;

  void StopThread();
protected:
  mutable std::string progress_info_;
  mutable size_t progress_value_ = 0;
  mutable std::mutex progress_mutex_;

  std::deque<std::unique_ptr<MdfReader>> reader_list_;
  std::unordered_map<const IChannel*, std::unique_ptr<ISignal>> signal_list_;

  /**
   * @brief Notify observers that some value/samples are updated.
   *
   * This function should be implemented to notify observers of value updates.
   * This functionality is dependent on the user application.
   * This base function does nothing.
   */
  virtual void FireValueUpdateEvent();
private:
  std::thread read_thread_;
  mutable std::mutex signal_mutex_;
  std::atomic<bool> stop_thread_ = false;

  /**
   * @brief Internal structure for managing data reading and processing.
   *
   * Holds the reader, target data group, and observers required by the reader
   * thread when preparing and processing channel data.
   */
  struct ReadInfo {
    MdfReader* reader = nullptr;
    IDataGroup* data_group = nullptr;
    std::deque<ChannelObserverPtr> observer_list;
  };

  /**
   * @brief List of reader/datagroup that should be read.
   */
  std::deque<ReadInfo> read_info_list_;

  /**
   * @brief Fetch map for signals.
   *
   * The map hold the IChannel to ISignal relation as well as what
   * signal data that should be fetched
   */
  std::unordered_map<const IChannel*, ISignal*> fetch_map_;

  void CreateUniqueName(MdfReader& reader) const;
  bool CreateSignals(MdfReader& reader);
  void DeleteSignals(const MdfReader& reader);
  void WorkerThread();
  void CreateFetchList();
  void CreateReadList();
  void FetchData();


};

}  // namespace mdf


