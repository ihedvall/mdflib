/*
 * Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */


#pragma once

#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include "mdf/mdfenumerates.h"
#include "mdf/mdfhelper.h"
#include "mdf/mdfreader.h"
#include "mdf/mdfwriter.h"

namespace mdf {
class MdfTask {
public:
  virtual ~MdfTask();

  // A std::string file name is UTF-8, as in MdfReader and MdfWriter
  void SourceFile(const std::string& source_file) {
    source_file_ = MdfHelper::Utf8ToUtf16(source_file);
  }
  void SourceFile(std::wstring source_file) {
    source_file_ = std::move(source_file);
  }
  [[nodiscard]] std::string SourceFile() const {
    return MdfHelper::Utf16ToUtf8(source_file_);
  }
  [[nodiscard]] const std::wstring& WSourceFile() const { return source_file_; }

  void DestinationFile(const std::string& dest_file) {
    destination_file_ = MdfHelper::Utf8ToUtf16(dest_file);
  }
  void DestinationFile(std::wstring dest_file) {
    destination_file_ = std::move(dest_file);
  }
  [[nodiscard]] std::string DestinationFile() const {
    return MdfHelper::Utf16ToUtf8(destination_file_);
  }
  [[nodiscard]] const std::wstring& WDestinationFile() const { return destination_file_; }

  void TempFile(const std::string& temp_file) {
    temp_file_ = MdfHelper::Utf8ToUtf16(temp_file);
  }
  void TempFile(std::wstring temp_file) {
    temp_file_ = std::move(temp_file);
  }
  [[nodiscard]] std::string TempFile() const {
    return MdfHelper::Utf16ToUtf8(temp_file_);
  }
  [[nodiscard]] const std::wstring& WTempFile() const { return temp_file_; }

  void StorageType(MdfStorageType storage_type) { storage_type_ = storage_type; }
  [[nodiscard]] MdfStorageType StorageType() const { return storage_type_; }

  void CompressData(bool compress) { compress_data_ = compress; }
  [[nodiscard]] bool CompressData() const { return compress_data_; }

  void OverwriteFile(bool overwrite) { overwrite_file_ = overwrite; }
  [[nodiscard]] bool OverwriteFile() const { return overwrite_file_; }

  void SkipIfNoSamples(bool skip) { skip_if_no_samples_ = skip; }
  [[nodiscard]] bool SkipIfNoSamples() const { return skip_if_no_samples_; }
  
  void Version(MdfVersion version) { version_ = version; }
  [[nodiscard]] MdfVersion Version() const { return version_; }

  void MinTime(double min_time) { min_time_ = min_time; }
  [[nodiscard]] double MinTime() const { return min_time_; }

  void MaxTime(double max_time) { max_time_ = max_time; }
  [[nodiscard]] double MaxTime() const { return max_time_; }

  void RecalculateTime(bool recalculate) {
    recalculate_time_ = recalculate;
  }
  [[nodiscard]] bool RecalculateTime() const {
    return recalculate_time_;
  }

  virtual void Run() = 0;

  void Result(bool result) const { result_ = result; }
  [[nodiscard]] bool Result() const { return result_; }

  void Error(bool error) const { error_ = error; }
  [[nodiscard]] bool Error() const { return error_; }

  void SaveMessage(std::string message) const;
  [[nodiscard]] const std::vector<std::string>& MessageList() const {
    return message_list_;
  }

  [[nodiscard]] bool IsMdf4File() const { return is_mdf4_file_; }
  void SetMdf4File(bool is_mdf4_file) { is_mdf4_file_ = is_mdf4_file; }

protected:
  std::unique_ptr<MdfReader> reader_;
  std::unique_ptr<MdfWriter> writer_;

  MdfTask() = default;
  void CheckSourceFile() const;
  void CheckDestinationFile() const;
  void CheckSourceAndDestinationDiff() const;

  void CreateSourceTempFile();
  void CreateDestinationTempFile();
  void CreateWriter();

  static void CreateObserverForTopLevelChannels(const IDataGroup& data_group,
                                         const IChannelGroup& channel_group,
                                         ChannelObserverList& observer_list);

  void CopyTempFile() const;
  void CopyMainConfig() const;
  static IChannelGroup* CopyChannelConfig(const IChannelGroup& source_cg,
                         IDataGroup& dest_dg);

  void DeleteTempFile();
  [[nodiscard]] bool ValidateAllValues();
  void AddValidationResult();

  void ReadConfig();

  
private:
  std::wstring source_file_;
  std::wstring destination_file_;
  std::wstring temp_file_;

  mutable bool result_ = false;
  mutable bool error_ = false;
  mutable std::vector<std::string> message_list_;
  bool is_mdf4_file_ = true;

  MdfStorageType storage_type_ = MdfStorageType::FixedLengthStorage;
  bool compress_data_ = false;
  bool overwrite_file_ = false;
  bool skip_if_no_samples_ = false;
  MdfVersion version_ = MdfVersion::Mdf4_2;
  double min_time_ = 0.0;
  double max_time_ = 0.0;
  bool recalculate_time_ = false;
};

}  // namespace mdf


