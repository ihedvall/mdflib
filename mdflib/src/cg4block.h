/*
 * Copyright 2021 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <memory>
#include <string>
#include <vector>


#include "mdf/ichannelgroup.h"

#include "mdfblock.h"
#include "si4block.h"
#include "cn4block.h"
#include "sr4block.h"
namespace mdf::detail {

class Cg4Block : public MdfBlock, public IChannelGroup {

 public:
  /** \brief Creates a data writer for this channel group (CG4 only).
   *  返回内部持有的 Cg4DataWriter 指针。
   */
  // [[nodiscard]] IDataWriter* CreateDataWriter() const override;
  using Cn4List = std::vector<std::unique_ptr<Cn4Block>>;
  using Sr4List = std::vector<std::unique_ptr<Sr4Block>>;

  Cg4Block();
  void GetBlockProperty(BlockPropertyList& dest) const override;
  MdfBlock* Find(int64_t index) const override;

  void AddCn4(std::unique_ptr<Cn4Block>& cn3);
  [[nodiscard]] const Cn4List& Cn4() const { return cn_list_; }

  [[nodiscard]] const Sr4List& Sr4() const { return sr_list_; }

  [[nodiscard]] int64_t Index() const override;
  [[nodiscard]] std::string BlockType() const override {
    return MdfBlock::BlockType();
  }
  void Name(const std::string& name) override;

  [[nodiscard]] std::string Name() const override;

  void Description(const std::string& description) override;
  [[nodiscard]] std::string Description() const override;

  [[nodiscard]] uint64_t NofSamples() const override;
  void NofSamples(uint64_t nof_samples) override;

  [[nodiscard]] uint64_t RecordId() const override;
  void RecordId(uint64_t record_id) override;

    [[nodiscard]] uint16_t Flags() const override;
  void Flags(uint16_t flags) override;

  [[nodiscard]] char16_t PathSeparator() const override;
  void PathSeparator(char16_t path_separator) override;

  [[nodiscard]] std::vector<IChannel*> Channels() const override;
  [[nodiscard]] std::vector<IChannel*> TopLevelChannels() const override;

  [[nodiscard]] IChannel* CreateChannel() override;

  [[nodiscard]] const IChannel* GetXChannel(
      const IChannel& reference) const override;

  const Si4Block* Source() const { return si_block_.get(); }

  uint64_t Read(std::streambuf& buffer) override;
  void ReadCnList(std::streambuf& buffer);
  void ReadSrList(std::streambuf& buffer);

  uint64_t ReadDataRecord(std::streambuf& buffer, const IDataGroup& notifier) const;

  uint64_t Write(std::streambuf& buffer) override;

  ISourceInformation* CreateSourceInformation() override;
  ISourceInformation* SourceInformation() const override;

  void UpdateCycleCounter(uint64_t nof_samples);
  void UpdateVlsdSize(uint64_t nof_data_bytes);
  uint64_t StepRecord(std::streambuf& buffer) const;

  [[nodiscard]] IMetaData* CreateMetaData() override {
    return MdfBlock::CreateMetaData();
  }
  [[nodiscard]] IMetaData* MetaData() const override {
    return MdfBlock::MetaData();
  }
  void PrepareForWriting();

  // Both sizes are 32-bit values. They are returned as 64-bit values, so
  // that their sum (the record size) cannot overflow.
  uint64_t NofDataBytes() const {
    return nof_data_bytes_;
  }
  uint64_t NofInvalidBytes() const {
    return nof_invalid_bytes_;
  }
  void  WriteSample(std::streambuf& buffer, uint8_t record_id_size,
                   const std::vector<uint8_t>& source);

  void  WriteCompressedSample(std::vector<uint8_t>& dest,
                              uint8_t record_id_size,
                              const std::vector<uint8_t>& buffer);
  [[nodiscard]] uint64_t WriteVlsdSample(std::streambuf& buffer, uint8_t record_id_size,
                                 const std::vector<uint8_t>& source);

  [[nodiscard]] uint64_t WriteCompressedVlsdSample(std::vector<uint8_t>& dest,
                                                   uint8_t record_id_size,
                                         const std::vector<uint8_t>& buffer);
  Cn4Block* FindSdChannel() const;
  Cn4Block* FindVlsdChannel(uint64_t record_id) const;

  [[nodiscard]] const IDataGroup* DataGroup() const override;

  void CopyFrom(const IChannelGroup& source) override;
 private:
  uint64_t record_id_ = 0;
  uint64_t nof_samples_ = 0;
  uint16_t flags_ = 0;
  uint16_t path_separator_ = u'/';
  /* 4 byte reserved */
  uint32_t nof_data_bytes_ = 0;
  uint32_t nof_invalid_bytes_ = 0;

  std::string acquisition_name_;
  std::unique_ptr<Si4Block> si_block_;
  Cn4List cn_list_;
  Sr4List sr_list_;

  int64_t nof_samples_position_ = 0; ///< Nof samples file position
  int64_t nof_data_position_ = 0; ///< File position for lower VLSD 32-bit
  int64_t nof_invalid_position_ = 0;///< File position for higher VLSD 32-bit
  uint64_t vlsd_index_ = 0; ///< Index Counter that holds the next free VLSD index

};

}  // namespace mdf::detail
