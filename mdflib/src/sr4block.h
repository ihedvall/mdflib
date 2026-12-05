/*
 * Copyright 2021 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "datalistblock.h"
#include "mdf/isamplereduction.h"
#include "mdf/ichannelgroup.h"


namespace mdf::detail {
class Sr4Block : public DataListBlock, public ISampleReduction {
 public:
  Sr4Block();
  [[nodiscard]] int64_t Index() const override;
  [[nodiscard]] std::string BlockType() const override;
  void NofSamples(uint64_t nof_samples) override;
  [[nodiscard]] uint64_t NofSamples() const override;

  void Interval(double interval) override;
  [[nodiscard]] double Interval() const override;

  void SyncType(SrSyncType type) override;
  [[nodiscard]] SrSyncType SyncType() const override;

  void Flags(uint8_t flags) override;
  [[nodiscard]] uint8_t Flags() const override;

  [[nodiscard]] const IChannelGroup* ChannelGroup() const override;

  void GetBlockProperty(BlockPropertyList& dest) const override;
  uint64_t Read(std::streambuf& buffer) override;

  void ReadData(std::streambuf& buffer) const;  ///< Reads in SR/Rx data
  void ClearData() override;

 protected:
  void GetChannelValueUint( const IChannel& channel, uint64_t sample,
                            uint64_t array_index, SrValue<uint64_t>& value ) const override;
  void GetChannelValueInt( const IChannel& channel, uint64_t sample,
                            uint64_t array_index, SrValue<int64_t>& value ) const override;
  void GetChannelValueDouble( const IChannel& channel, uint64_t sample,
                              uint64_t array_index, SrValue<double>& value ) const override;
 private:
  uint64_t nof_samples_ = 0;
  double interval_ = 0;
  uint8_t type_ = 0;
  uint8_t flags_ = 0;
  /* reserved 6 byte */

  mutable std::vector<uint8_t> data_list_; ///< Typical RD block data


  template <typename T>
  void GetChannelValueT( const IChannel& channel, uint64_t sample,
                               uint64_t array_index, SrValue<T>& value ) const;
  /** \brief Returns the block size of the associated CG block.
   *
   * Returns the block size in bytes of the associated CG block. It also
   * hides some include files that we don't want in this include file.
   * @return Number of bytes of one RD record.
   */
  uint64_t BlockSize() const;
  uint64_t BlockDataSize() const;
  uint64_t BlockInvalidSize() const;
};


/** \brief Returns the channel value for one sample.
 *
 * @tparam T Type of channel value
 * @param channel Reference to the channel object
 * @param sample Sample number (0...N)
 * @param array_index Array index if the channel is an array.
 * @param value Reference to value mean, min and max structure.
 */
template<typename T>
void Sr4Block::GetChannelValueT(const IChannel &channel,
                                uint64_t sample,
                                uint64_t array_index,
                                SrValue<T> &value) const {
  const uint64_t block_size = BlockSize();
  // A record that is larger than all data cannot be read.
  if (block_size == 0 || block_size > data_list_.size()) {
    return;
  }

  // Set up a temporary record buffer. It will be used as temporary
  // buffer. It solves the RD vs RV/RI blocks data storage.
  std::vector<uint8_t> record_buffer(static_cast<size_t>(block_size), 0);

  // Copies bytes from the data_list_ buffer to the record buffer. Nothing is
  // copied if the range is outside the data_list_ buffer. The record buffer
  // has room for the data bytes and the invalidation bytes.
  const auto copy_to_record = [&](uint64_t index, uint64_t length,
                                  uint64_t record_index) {
    if (index <= data_list_.size() && length <= data_list_.size() - index) {
      std::copy_n(data_list_.cbegin() + static_cast<std::ptrdiff_t>(index),
                  static_cast<size_t>(length),
                  record_buffer.begin() +
                      static_cast<std::ptrdiff_t>(record_index));
    }
  };

  // Check if the data_list_ buffer is format as an RD block
  // or as RV/RI blocks. The main idea is to copy to the
  // temporary buffer, so it looks like an "RD" stored record.
  if (IsRdBlock()) {
    copy_to_record(sample * 3 * block_size, block_size, 0);
    value.MeanValid = channel.GetChannelValue(record_buffer, value.MeanValue, array_index);

    copy_to_record((sample * 3 * block_size) + block_size, block_size, 0);
    value.MinValid = channel.GetChannelValue(record_buffer, value.MinValue, array_index);

    copy_to_record((sample * 3 * block_size) + (2 * block_size), block_size, 0);
    value.MaxValid = channel.GetChannelValue(record_buffer, value.MaxValue, array_index);
  } else {
    const uint64_t block_data_size = BlockDataSize();
    const uint64_t block_invalid_size = BlockInvalidSize();
    const uint64_t invalid_index = NofSamples() * 3 * block_data_size;

    copy_to_record(sample * 3 * block_data_size, block_data_size, 0);
    copy_to_record(invalid_index + (sample * 3 * block_invalid_size),
                   block_invalid_size, block_data_size);
    value.MeanValid = channel.GetChannelValue(record_buffer, value.MeanValue, array_index);

    copy_to_record((sample * 3 * block_data_size) + block_data_size,
                   block_data_size, 0);
    copy_to_record(invalid_index + (sample * 3 * block_invalid_size) +
                       block_invalid_size,
                   block_invalid_size, block_data_size);
    value.MinValid = channel.GetChannelValue(record_buffer, value.MinValue, array_index);

    copy_to_record((sample * 3 * block_data_size) + (2 * block_data_size),
                   block_data_size, 0);
    copy_to_record(invalid_index + (sample * 3 * block_invalid_size) +
                       (2 * block_invalid_size),
                   block_invalid_size, block_data_size);
    value.MaxValid = channel.GetChannelValue(record_buffer, value.MaxValue, array_index);
  }
}


}  // namespace mdf::detail
