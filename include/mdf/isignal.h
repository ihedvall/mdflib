/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <string>
#include <atomic>
#include <cstdint>
#include <memory>

#include "mdf/ichannelobserver.h"

namespace mdf {

enum class SignalDataSource : int {
  kMdf = 0,
  kDbc = 1,
  kA2l = 2,
};

class MdfReader;
class IDataGroup;
class IChannelGroup;
class IChannel;

class ISignal {
public:
  ISignal() = default;
  virtual ~ISignal() = default;

  virtual void SetSelected(bool selected) = 0;
  [[nodiscard]] bool IsSelected() const { return selected_; }

  virtual void SetActive(bool active) = 0;
  [[nodiscard]] bool IsActive() const { return active_; }

  [[nodiscard]] virtual bool IsArrayValue() const = 0;
  [[nodiscard]] virtual bool IsBusValue() const = 0;
  virtual void SetHaveData(bool have_data) = 0;
  [[nodiscard]] bool HaveData() const { return have_data_; }

  [[nodiscard]] const std::string& Name() const { return name_; }
  [[nodiscard]] virtual SignalDataSource DataSource() const = 0;
  [[nodiscard]] virtual std::string Description() const = 0;
  [[nodiscard]] virtual std::string Unit() const = 0;
  [[nodiscard]] virtual size_t NofSamples() const = 0;
  [[nodiscard]] virtual std::string Source() const = 0;
  [[nodiscard]] virtual double Min() const = 0;
  [[nodiscard]] virtual double Max() const = 0;

  [[nodiscard]] virtual MdfReader* Reader() const = 0;
  [[nodiscard]] virtual IDataGroup* DataGroup() const = 0;
  [[nodiscard]] virtual const IChannelGroup* ChannelGroup() const = 0;
  [[nodiscard]] virtual const IChannel* Channel() const = 0;
  [[nodiscard]] virtual int64_t BlockIndex() const = 0;

  void SetMaster(ISignal* master) { master_ = master; };
  [[nodiscard]] ISignal* GetMaster() const { return master_; };

  void SetData(std::unique_ptr<IChannelObserver> data) {
    data_ = std::move(data);
  }
  [[nodiscard]] IChannelObserver* Data() const {
    return data_.get();
  }

protected:
  std::atomic<bool> selected_ = false;
  std::atomic<bool> active_ = false;
  std::atomic<bool> have_data_ = false;
  std::string name_;
  std::unique_ptr<IChannelObserver> data_;
  ISignal* master_ = nullptr;
};

}  // namespace mdf

