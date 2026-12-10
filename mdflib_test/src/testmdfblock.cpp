/*
* Copyright 2024 Ingemar Hedvall
* SPDX-License-Identifier: MIT
 */

#include <gtest/gtest.h>
#include "cc3block.h"
#include "cc4block.h"
#include "mdfblock.h"
#include "mdf/mdfreader.h"
#include "mdf/idatagroup.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string_view>

using namespace std::filesystem;
using namespace mdf::detail;

constexpr std::string_view kTestCommentFile = "k:/test/mdf/test9-19.mf4";

namespace {
  std::string MakeTestFilePath(const std::string_view& name) {
    try {
      path filename = temp_directory_path();
      filename.append("test");
      filename.append("mdf");
      create_directories(filename);
      filename.append(name);
      remove(filename);
      return filename.string();

    } catch (const std::exception& err) {
     std::cout << err.what() << std::endl;
    }
    return {};
  }

  std::wstring WMakeTestFilePath(const std::string_view& name) {
    try {
      path filename = temp_directory_path();
      filename.append("test");
      filename.append("mdf");
      create_directories(filename);
      filename.append(name);
      remove(filename);
      return filename.wstring();

    } catch (const std::exception& err) {
     std::cout << err.what() << std::endl;
    }
    return {};
  }

  bool IsEllipse(const std::string& text) {
    return text.find("..") != std::string::npos;
  }
}

namespace mdf::test {

TEST(TestMdfBlock, TestStatic) {
  std::string test_file = MakeTestFilePath("static.mf4");
  std::filebuf file_buffer;
  std::filebuf* write = file_buffer.open(test_file,
                              std::ios_base::out
                              | std::ios_base::trunc
                              | std::ios_base::binary );
  ASSERT_TRUE(write != nullptr);
  EXPECT_TRUE(file_buffer.is_open());

  EXPECT_EQ(GetFilePosition(file_buffer), 0);
  EXPECT_EQ(GetLastFilePosition(file_buffer), 0);

  std::vector<uint8_t> orig_array = {0,1,2,3,4,5,6,7,8,9};
  const uint64_t orig_size = WriteByte(file_buffer, orig_array);
  EXPECT_EQ(orig_size, 10);

  const uint64_t empty_size = WriteBytes(file_buffer, 10);
  EXPECT_EQ(empty_size, 10);

  const uint64_t text_size = WriteStr(file_buffer, "Hello", 10);
  EXPECT_EQ(text_size, 10);

  file_buffer.close();
  EXPECT_FALSE(file_buffer.is_open());

  std::filebuf* read = file_buffer.open(test_file,
                 std::ios_base::in | std::ios_base::binary);
  ASSERT_TRUE(read != nullptr);
  EXPECT_TRUE(file_buffer.is_open());

  EXPECT_EQ(GetFilePosition(file_buffer), 0);
  EXPECT_GT(GetLastFilePosition(file_buffer), 0);
  SetFirstFilePosition(file_buffer);

  std::vector<uint8_t> dest_array;
  const uint64_t dest_size = ReadByte(file_buffer, dest_array, 10);
  EXPECT_EQ(dest_array, orig_array);
  EXPECT_EQ(dest_size, 10);

  const uint64_t step_size = StepFilePosition(file_buffer, 10);
  EXPECT_EQ(step_size, 10);

  std::string dest_text;
  const uint64_t read_size = ReadStr(file_buffer, dest_text, 10);
  EXPECT_STREQ(dest_text.c_str(), "Hello");
  EXPECT_EQ(read_size, 10 );

  file_buffer.close();
  EXPECT_FALSE(file_buffer.is_open());

}

TEST(TestMdfBlock, TestOpenMdf) {
  std::wstring test_file = WMakeTestFilePath("open.mf4");
  std::filebuf file_buffer;
  const bool write = OpenMdfFile(file_buffer, test_file,
                                         std::ios_base::out
                                             | std::ios_base::trunc
                                             | std::ios_base::binary );
  ASSERT_TRUE(write);
  EXPECT_TRUE(file_buffer.is_open());
  std::vector<uint8_t> orig_array = {0,1,2,3,4,5,6,7,8,9};
  WriteByte(file_buffer, orig_array);

  file_buffer.close();
  EXPECT_FALSE(file_buffer.is_open());

  const bool read = OpenMdfFile(file_buffer, test_file,
                                        std::ios_base::in | std::ios_base::binary);
  ASSERT_TRUE(read);
  EXPECT_TRUE(file_buffer.is_open());

  std::vector<uint8_t> dest_array;
  ReadByte(file_buffer, dest_array, 10);
  EXPECT_EQ(dest_array, orig_array);

  file_buffer.close();
  EXPECT_FALSE(file_buffer.is_open());

}

TEST(TestMdfBlock, TestEllipseComment) {
  try {
    const path filename(kTestCommentFile);
    if (!exists(filename)) {
      throw std::runtime_error("File does not exist");
    }
  } catch (const std::exception& err) {
    GTEST_SKIP_(err.what());
  }

  MdfReader reader{std::string(kTestCommentFile)};
  ASSERT_TRUE(reader.ReadEverythingButData());

  const MdfFile* mdf_file = reader.GetFile();
  ASSERT_TRUE(mdf_file != nullptr);

  const IHeader* header = reader.GetHeader();
  ASSERT_TRUE(header != nullptr);

  const std::string desc_header = header->Description();
  EXPECT_FALSE(IsEllipse(desc_header)) << desc_header;

  const auto dg_list = header->DataGroups();
  EXPECT_FALSE(dg_list.empty());
  for (const auto* data_group : dg_list) {
    const std::string desc_dg = data_group->Description();
    EXPECT_FALSE(IsEllipse(desc_dg)) << desc_dg;
  }
}

TEST(TestMdfBlock, ReadStrWithPaddingAndTruncation) {
  const std::string test_file = MakeTestFilePath("readstr_single.bin");
  {
    std::ofstream out(test_file, std::ios::binary | std::ios::trunc);
    const char data[13] = {'H', 'e', 'l', 'l', 'o', '\0', 'x', 'x', 'x', 'x',
                           'a', 'b', 'c'};
    out.write(data, sizeof(data));
  }

  std::filebuf buf;
  ASSERT_TRUE(buf.open(test_file, std::ios::in | std::ios::binary) != nullptr);
  std::string out_text;
  EXPECT_EQ(ReadStr(buf, out_text, 10), 10U);
  EXPECT_EQ(out_text, "Hello");

  // Truncated field at EOF must not append 0xFF bytes.
  EXPECT_EQ(ReadStr(buf, out_text, 10), 10U);
  EXPECT_EQ(out_text, "abc");

  buf.close();
  remove(test_file);
}

TEST(TestMdfBlock, ReadStrImpossibleLength) {
  std::stringbuf buf("abc");
  std::string out_text;
  EXPECT_THROW(ReadStr(buf, out_text, UINT64_MAX), std::runtime_error);
}

TEST(TestMdfBlock, Mdf3TextRangeLinearDefault) {
  // MDF 3 text range table where the default text holds a
  // linear conversion for all values outside the ranges.
  const auto add = [](std::string& dest, const auto& value) {
    dest.append(reinterpret_cast<const char*>(&value), sizeof(value));
  };
  const auto add_tx = [&add](std::string& dest, const std::string& text) {
    dest.append("TX");
    add(dest, static_cast<uint16_t>(4 + text.size() + 1));
    dest.append(text);
    dest.push_back('\0');
  };
  const std::string linear = R"({LINEAR_CONV "0.00390625*{X}-40"})";
  constexpr uint16_t kCcSize = 4 + 2 + 2 * 8 + 20 + 2 + 2 + 2 * 20;
  std::string bytes = "CC";
  add(bytes, kCcSize);
  add(bytes, static_cast<uint16_t>(0));  // Range valid
  add(bytes, 0.0);
  add(bytes, 0.0);
  bytes.append(20, '\0');  // Unit
  add(bytes, static_cast<uint16_t>(12));  // Text range table
  add(bytes, static_cast<uint16_t>(2));
  add(bytes, 0.0);  // Default, the range is not used
  add(bytes, 0.0);
  add(bytes, static_cast<uint32_t>(kCcSize));
  add(bytes, 4095.0);
  add(bytes, 4095.0);
  add(bytes, static_cast<uint32_t>(kCcSize + 4 + linear.size() + 1));
  add_tx(bytes, linear);
  add_tx(bytes, "SNA");

  const std::string filename = MakeTestFilePath("linear_default.bin");
  {
    std::ofstream file(filename, std::ios_base::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }
  std::filebuf buffer;
  ASSERT_TRUE(buffer.open(filename, std::ios_base::in | std::ios_base::binary));
  Cc3Block conversion;
  conversion.Read(buffer);
  conversion.ChannelDataType(0);  // Unsigned integer

  double value = 0.0;
  EXPECT_TRUE(conversion.Convert(1003U, value));
  EXPECT_DOUBLE_EQ(value, -36.08203125);
  uint64_t unsigned_value = 0;
  EXPECT_FALSE(conversion.Convert(1003U, unsigned_value));  // Negative
  std::string text;
  EXPECT_TRUE(conversion.Convert(1003U, text));
  EXPECT_NEAR(std::stod(text), -36.08203125, 1e-6);
  EXPECT_TRUE(conversion.Convert(4095U, text));
  EXPECT_EQ(text, "SNA");
  EXPECT_FALSE(conversion.Convert(4095U, value));
}

TEST(TestMdfBlock, Mdf4ScaledEnumerate) {
  // J1939 scaled enumerate as MDF 4 value to text and value range to text
  // tables. 254 and 255 are error texts, all other values go through the
  // default linear conversion, which shows one decimal.
  const auto add = [](std::string& dest, const auto& value) {
    dest.append(reinterpret_cast<const char*>(&value), sizeof(value));
  };
  const auto add_header = [&add](std::string& dest, const char* id,
                                 uint64_t length, uint64_t nof_links) {
    dest.append(id, 4);
    dest.append(4, '\0');
    add(dest, length);
    add(dest, nof_links);
  };
  const auto add_tx = [&](std::string& dest, const std::string& text) {
    add_header(dest, "##TX", 24 + text.size() + 1, 0);
    dest.append(text);
    dest.push_back('\0');
  };
  const auto add_cc = [&](std::string& dest, uint8_t type, uint16_t flags,
                          const std::vector<int64_t>& refs,
                          const std::vector<double>& values) {
    add_header(dest, "##CC", 48 + (4 + refs.size() + values.size()) * 8,
               4 + refs.size());
    dest.append(4 * 8, '\0');  // Name, unit, comment and inverse
    for (const auto ref : refs) {
      add(dest, ref);
    }
    add(dest, type);
    add(dest, static_cast<uint8_t>(1));  // Decimals
    add(dest, flags);
    add(dest, static_cast<uint16_t>(refs.size()));
    add(dest, static_cast<uint16_t>(values.size()));
    add(dest, 0.0);
    add(dest, 0.0);
    for (const auto value : values) {
      add(dest, value);
    }
  };
  constexpr int64_t kRange = 120;
  constexpr int64_t kError = kRange + 136;
  constexpr int64_t kNotAvailable = kError + 30;
  constexpr int64_t kLinear = kNotAvailable + 37;
  const std::vector refs = {kError, kNotAvailable, kLinear};
  std::string bytes;
  add_cc(bytes, 7, CcFlag::StatusString, refs, {254, 255});
  add_cc(bytes, 8, CcFlag::StatusString, refs, {254, 254, 255, 255});
  add_tx(bytes, "Error");
  add_tx(bytes, "NotAvailable");
  add_cc(bytes, 1, CcFlag::PrecisionValid, {}, {0.0, 0.125});

  const std::string filename = MakeTestFilePath("scaled_enumerate.bin");
  {
    std::ofstream file(filename, std::ios_base::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }
  std::filebuf buffer;
  ASSERT_TRUE(buffer.open(filename, std::ios_base::in | std::ios_base::binary));
  Cc4Block value_to_text;
  value_to_text.ChannelDataType(0);  // Unsigned integer
  value_to_text.Read(buffer);
  buffer.pubseekpos(kRange);
  Cc4Block range_to_text;
  range_to_text.ChannelDataType(0);
  range_to_text.Read(buffer);

  for (const auto* conversion : {&value_to_text, &range_to_text}) {
    double value = 0.0;
    EXPECT_TRUE(conversion->Convert(1003U, value));
    EXPECT_DOUBLE_EQ(value, 125.375);
    std::string text;
    EXPECT_TRUE(conversion->Convert(1003U, text));
    EXPECT_EQ(text, "125.4");
    EXPECT_TRUE(conversion->Convert(254U, text));
    EXPECT_EQ(text, "Error");
    EXPECT_FALSE(conversion->Convert(254U, value));
    EXPECT_TRUE(conversion->Convert(255U, text));
    EXPECT_EQ(text, "NotAvailable");
  }
}


}
