/*
* Copyright 2024 Ingemar Hedvall
* SPDX-License-Identifier: MIT
 */

#pragma once

#include <filesystem>
#include <string>
#include <fstream>

#include <mdf/mdfreader.h>

namespace mdf {

class CsvWriter final {
 public:
  CsvWriter() = delete;
  explicit CsvWriter(const std::string& filename); ///< UTF-8 file name
  explicit CsvWriter(const std::wstring& filename);
  ~CsvWriter();
  [[nodiscard]] bool IsOk() const { return is_ok_; }

  /** \brief Writes the CSV file. Returns true if the file was saved. */
  bool Convert( mdf::ChannelObserverList& observer_list );

 protected:
  std::filesystem::path dest_filename_;
  std::filesystem::path temp_filename_;
  bool is_ok_ = false;
  std::ofstream file_;
  char delimiter_ = ';';

  std::string CsvText(std::string& csv_text) const;
};

}  // namespace mdf


