/*
* Copyright 2025 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
#include <filesystem>
#include <chrono>
#include <fstream>
#include <string>
#include <iostream>
#include <thread>

#include "testwrite3.h"
#include "cc3block.h"
#include "mdf/mdflogstream.h"
#include "mdf/mdfhelper.h"
#include "mdf/idatagroup.h"
#include "mdf/ichannelgroup.h"
#include "mdf/mdfreader.h"
using namespace std::filesystem;
using namespace std::chrono_literals;
using namespace mdf;

namespace {
std::string kTestDir; ///<  <Test Root Dir>/mdf/write3";
bool kSkipTest = false;

/**
 * Function that connect the MDF library to the UTIL library log functionality.
 * @param location Source file and line location
 * @param severity Severity code
 * @param text Log text
 */
void LogToConsole(const MdfLocation& location, mdf::MdfLogSeverity severity,
             const std::string& text) {
  std::cout << "[" << static_cast<int>(severity) << "] " << text << std::endl;
}

} // end namespace

namespace mdf::test {

void TestWrite3::SetUpTestSuite() {
  MdfLogStream::SetLogFunction1(LogToConsole);

  try {
    // Create the root asn log directory. Note that this directory
    // exists in the temp dir of the operating system and is not
    // deleted by this test program. May be deleted at restart
    // of the operating system.
    auto temp_dir = temp_directory_path();
    temp_dir.append("test");
    temp_dir.append("mdf");
    temp_dir.append("write3");
    kTestDir = temp_dir.string();
    // Create the test directory. Note that this directory is deleted before
    // running the test, not after.
    std::error_code err;
    remove_all(temp_dir, err);
    create_directories(temp_dir);

    MDF_TRACE() << "Created the test directory. Dir: " << kTestDir;
    kSkipTest = false;

  } catch (const std::exception& err) {
    MDF_ERROR() << "Failed to create the test directories. Error: "
      << err.what();
    kSkipTest = true;
  }

}

void TestWrite3::TearDownTestSuite() {
  MdfLogStream::SetLogFunction1(nullptr);
}

TEST_F(TestWrite3, Mdf3OddIntegerSizes) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  path test_file(kTestDir);
  test_file.append("odd_integer_sizes.dat");
  auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf3Basic);
  ASSERT_TRUE(writer->Init(test_file.string()));
  auto* cg3 = MdfWriter::CreateChannelGroup(writer->CreateDataGroup());
  ASSERT_TRUE(cg3 != nullptr);
  auto* master = MdfWriter::CreateChannel(cg3);
  master->Name("Time");
  master->Type(ChannelType::Master);
  master->DataType(ChannelDataType::FloatLe);
  master->DataBytes(8);
  auto* u24 = MdfWriter::CreateChannel(cg3);
  u24->Name("U24");
  u24->DataType(ChannelDataType::UnsignedIntegerLe);
  u24->DataBytes(3);
  auto* i48 = MdfWriter::CreateChannel(cg3);
  i48->Name("I48");
  i48->DataType(ChannelDataType::SignedIntegerBe);
  i48->DataBytes(6);

  ASSERT_TRUE(writer->InitMeasurement());
  const uint64_t start = MdfHelper::NowNs();
  writer->StartMeasurement(start);
  u24->SetChannelValue(123456);
  i48->SetChannelValue(-123456789);
  writer->SaveSample(*cg3, start);
  writer->StopMeasurement(start);
  writer->FinalizeMeasurement();

  MdfReader reader(test_file.string());
  ASSERT_TRUE(reader.ReadEverythingButData());
  auto* dg = reader.GetFile()->Header()->LastDataGroup();
  ASSERT_TRUE(dg != nullptr);
  auto u24_observer = CreateChannelObserver(*dg, "U24");
  auto i48_observer = CreateChannelObserver(*dg, "I48");
  ASSERT_TRUE(u24_observer && i48_observer);
  ASSERT_TRUE(reader.ReadData(*dg));
  uint64_t unsigned_value = 0;
  EXPECT_TRUE(u24_observer->GetChannelValue(0, unsigned_value));
  EXPECT_EQ(unsigned_value, 123456);
  int64_t signed_value = 0;
  EXPECT_TRUE(i48_observer->GetChannelValue(0, signed_value));
  EXPECT_EQ(signed_value, -123456789);
}

TEST_F(TestWrite3, Mdf3WriteHD) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  path mdf_file(kTestDir);
  mdf_file.append("hd3.mf3");

  auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf3Basic);

  writer->Init(mdf_file.string());

  auto* header = writer->Header();
  ASSERT_TRUE(header != nullptr);
  header->Author("Ingemar Hedvall");
  header->Department("Home Alone");
  header->Description("Testing Header");
  header->Project("Mdf3WriteHD");
  header->StartTime(MdfHelper::NowNs());
  header->Subject("PXY");

  for (size_t dg_index = 0; dg_index < 2; ++dg_index) {
    auto* dg3 = writer->CreateDataGroup();
    ASSERT_TRUE(dg3 != nullptr);
    dg3->Description("First Measurement");
    for (size_t cg_index = 0; cg_index < 2; ++cg_index) {
      auto* cg3 = mdf::MdfWriter::CreateChannelGroup(dg3);
      ASSERT_TRUE(cg3 != nullptr);
      cg3->Description("CG description");
      for (size_t cn_index = 0; cn_index < 3; ++cn_index) {
        auto* cn3 = mdf::MdfWriter::CreateChannel(cg3);
        ASSERT_TRUE(cn3 != nullptr);
        std::ostringstream name;
        name << "Channel" << cn_index;
        cn3->Name(name.str());
        cn3->Description("Channel description");
        cn3->Type(cn_index == 0 ? ChannelType::Master
                                : ChannelType::FixedLength);
        cn3->DataType(ChannelDataType::FloatBe);
        cn3->DataBytes(4);
        cn3->Unit("s");
      }
    }
  }
  writer->InitMeasurement();
  writer->FinalizeMeasurement();
}

TEST_F(TestWrite3, Mdf3PartialReadRecordId) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  path test_file(kTestDir);
  test_file.append("partial_read_record_id.mdf");
  {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf3Basic);
    ASSERT_TRUE(writer->Init(test_file.string()));
    auto* dg3 = writer->CreateDataGroup();
    auto* cg3 = MdfWriter::CreateChannelGroup(dg3);
    ASSERT_TRUE(cg3 != nullptr);
    cg3->RecordId(1);  // A single group stores no record ID bytes
    auto* master = MdfWriter::CreateChannel(cg3);
    master->Name("Time");
    master->Type(ChannelType::Master);
    master->DataType(ChannelDataType::FloatLe);
    master->DataBytes(4);

    constexpr uint64_t start = 1'700'000'000'000'000'000;
    ASSERT_TRUE(writer->InitMeasurement());
    writer->StartMeasurement(start);
    writer->SaveSample(*cg3, start + 1'000'000'000);
    writer->SaveSample(*cg3, start + 2'000'000'000);
    writer->StopMeasurement(start + 3'000'000'000);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }

  MdfReader reader(test_file.string());
  ASSERT_TRUE(reader.ReadEverythingButData());
  auto* dg = reader.GetHeader()->LastDataGroup();
  ASSERT_TRUE(dg != nullptr);
  const auto* cg = dg->ChannelGroups().front();
  ASSERT_EQ(cg->RecordId(), 1);
  auto observer = CreateChannelObserver(*dg, *cg, *cg->Channels().front());
  ASSERT_TRUE(observer);
  ASSERT_TRUE(reader.ReadPartialData(*dg, 0, 1));

  double value = 0;
  EXPECT_TRUE(observer->GetChannelValue(0, value));
  EXPECT_DOUBLE_EQ(value, 1.0);
}

TEST_F(TestWrite3, TestManyChannel) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  constexpr uint16_t channelNum = 900;

  path test_file(kTestDir);
  test_file.append("test_many_channels.dat");
  auto writer = MdfFactory::CreateMdfWriterEx(MdfWriterType::Mdf3Basic);
  writer->Init(test_file.string());

  auto *header = writer->Header();
  ASSERT_TRUE(header != nullptr);

  auto *dg3 = writer->CreateDataGroup();
  ASSERT_TRUE(dg3 != nullptr);

  auto *cg3 = mdf::MdfWriter::CreateChannelGroup(dg3);
  ASSERT_TRUE(cg3 != nullptr);
  {
      auto *master = mdf::MdfWriter::CreateChannel(cg3);
      master->Name("Time");
      master->Description("Time channel");
      master->Type(ChannelType::Master);
      master->DataType(ChannelDataType::FloatLe);
      master->DataBytes(4);
      master->Unit("s");
  }
  for (uint32_t index = 0; index < channelNum; ++index) {
    auto *channel = MdfWriter::CreateChannel(cg3);
    ASSERT_TRUE(channel != nullptr);
    channel->Name("channel_double_" + std::to_string(index));
    channel->Description("float");
    channel->Type(ChannelType::FixedLength);
    channel->DataType(ChannelDataType::FloatLe);
    channel->DataBytes(4);
  }

  for (uint32_t index = 0; index < channelNum; ++index) {
      auto *channel = MdfWriter::CreateChannel(cg3);
      channel->Name("channel_string_" + std::to_string(index));
      channel->Description("string");
      channel->Type(ChannelType::FixedLength);
      channel->DataType(ChannelDataType::StringAscii);
      channel->DataBytes(64);
  }


  uint64_t sample_time = MdfHelper::NowNs();
  ASSERT_TRUE(writer->InitMeasurement());
  writer->StartMeasurement(sample_time);
  auto cn_list = cg3->Channels();
  for (size_t sample = 0; sample < 10; ++sample) {

      // Master channel value set by the SaveSample function
      // cn_list[0]->SetChannelValue(0.01 * static_cast<double>(sample));
      for (uint32_t index = 0; index < channelNum; ++index) {
        cn_list[index + 1]->SetChannelValue(11.1F * static_cast<float>(sample));
      }

      for (uint32_t index = 0; index < channelNum; ++index) {
        cn_list[index + 1 + channelNum]->SetChannelValue(std::to_string(sample));
      }

      sample_time = MdfHelper::NowNs();

      writer->SaveSample(*cg3, sample_time);
      std::this_thread::sleep_for(10ms);
  }
  writer->StopMeasurement(MdfHelper::NowNs());
  writer->FinalizeMeasurement();

  MdfReader oRead(test_file.string());
  oRead.ReadEverythingButData();
  const auto *file = oRead.GetFile();
  ASSERT_TRUE(file != nullptr);

  DataGroupList dg_list;
  file->DataGroups(dg_list);
  for (auto *dg: dg_list) {
      ChannelObserverList observer_list;
      auto cg_list = dg->ChannelGroups();
      for (const auto *cg: cg_list) {
        EXPECT_EQ(cg->NofSamples(), 10);
        CreateChannelObserverForChannelGroup(*dg, *cg, observer_list);
      }
      oRead.ReadData(*dg);

      double value = 0;
      uint32_t count = 0;

      std::vector<double> values_exp{};
      std::vector<double> values_read{};
      for (const auto &channel: observer_list) {
          if (count == 0) {
              count++;
              continue;
          } else if (count < channelNum + 1) {
              size_t samples = channel->NofSamples();
              values_exp.clear();
              values_read.clear();
              bool fail = false;
              for (size_t sample = 0; sample < samples; ++sample) {
                  values_exp.push_back(11.1 * static_cast<double>(sample));
                  channel->GetEngValue(sample, value);
                  values_read.push_back(value);
                  if(11.1 * static_cast<double>(sample) - value > 0.00001)
                      fail = true;
              }
              if(fail)
                  EXPECT_EQ(values_read, values_exp);

          } else {
              size_t samples = channel->NofSamples();
              values_exp.clear();
              values_read.clear();
              bool fail = false;
              for (size_t sample = 0; sample < samples; ++sample) {
                  values_exp.push_back(static_cast<double>(sample));
                  channel->GetEngValue(sample, value);
                  values_read.push_back(value);
                  if (value == static_cast<double>(sample))
                      fail = true;
              }
              if (fail)
                  EXPECT_EQ(values_read, values_exp);
          }
          count++;
      }
  }
}

TEST_F(TestWrite3, Mdf3LinearConversion) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  path test_file(kTestDir);
  test_file.append("linear_conversion.dat");
  auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf3Basic);
  ASSERT_TRUE(writer->Init(test_file.string()));
  auto* cg3 = MdfWriter::CreateChannelGroup(writer->CreateDataGroup());
  ASSERT_TRUE(cg3 != nullptr);
  auto* master = MdfWriter::CreateChannel(cg3);
  master->Name("Time");
  master->Type(ChannelType::Master);
  master->DataType(ChannelDataType::FloatLe);
  master->DataBytes(8);
  auto* pressure = MdfWriter::CreateChannel(cg3);
  pressure->Name("Pressure");
  pressure->DataType(ChannelDataType::UnsignedIntegerLe);
  pressure->DataBytes(2);
  auto* linear = pressure->CreateChannelConversion();
  linear->Type(ConversionType::Linear);
  linear->Parameter(0, 10.0);  // Offset
  linear->Parameter(1, 0.5);   // Factor

  ASSERT_TRUE(writer->InitMeasurement());
  const uint64_t start = MdfHelper::NowNs();
  writer->StartMeasurement(start);
  for (const uint64_t raw : {100, 150}) {
    pressure->SetChannelValue(raw);
    writer->SaveSample(*cg3, start);
  }
  writer->StopMeasurement(start);
  writer->FinalizeMeasurement();

  MdfReader reader(test_file.string());
  ASSERT_TRUE(reader.ReadEverythingButData());
  auto* dg = reader.GetFile()->Header()->LastDataGroup();
  ASSERT_TRUE(dg != nullptr);
  const auto* time = dg->ChannelGroups().front()->GetMasterTimeChannel();
  ASSERT_TRUE(time != nullptr);
  EXPECT_EQ(time->Name(), "Time");
  auto observer = CreateChannelObserver(*dg, "Pressure");
  ASSERT_TRUE(observer);
  ASSERT_TRUE(reader.ReadData(*dg));
  double value = 0.0;
  EXPECT_TRUE(observer->GetEngValue(0, value));
  EXPECT_DOUBLE_EQ(value, 60.0);
  EXPECT_TRUE(observer->GetEngValue(1, value));
  EXPECT_DOUBLE_EQ(value, 85.0);
}

TEST_F(TestWrite3, Mdf3TextAsUtf8) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  // The writer stores the bytes as they are, here ISO 8859-1 and UTF-8
  for (const std::string degree : {"\xB0", "\xC2\xB0"}) {
    path test_file(kTestDir);
    test_file.append("text.dat");
    remove(test_file);
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf3Basic);
    ASSERT_TRUE(writer->Init(test_file.string()));
    auto* cg3 = MdfWriter::CreateChannelGroup(writer->CreateDataGroup());
    auto* oil = MdfWriter::CreateChannel(cg3);
    oil->Name("Oil" + degree);
    oil->DisplayName("Engine oil" + degree);
    oil->Description("Oil in " + degree);
    oil->Unit(degree + "C");
    oil->DataType(ChannelDataType::UnsignedIntegerLe);
    oil->DataBytes(2);
    // The unit field has 20 bytes, so the last UTF-8 character is cut
    auto* cut = MdfWriter::CreateChannel(cg3);
    cut->Name("Cut");
    cut->Unit("\xC2\xB0" "C" "1234567890123456" "\xC2\xB0");
    cut->DataType(ChannelDataType::UnsignedIntegerLe);
    cut->DataBytes(2);
    ASSERT_TRUE(writer->InitMeasurement());
    const uint64_t start = MdfHelper::NowNs();
    writer->StartMeasurement(start);
    writer->SaveSample(*cg3, start);
    writer->StopMeasurement(start);
    writer->FinalizeMeasurement();

    MdfReader reader(test_file.string());
    ASSERT_TRUE(reader.ReadEverythingButData());
    auto* dg = reader.GetFile()->Header()->LastDataGroup();
    const auto* group = dg->ChannelGroups().front();
    const auto* channel = group->GetChannel("Oil");
    ASSERT_TRUE(channel != nullptr);
    EXPECT_EQ(channel->Name(), "Oil\xC2\xB0");
    EXPECT_EQ(channel->DisplayName(), "Engine oil\xC2\xB0");
    EXPECT_EQ(channel->Description(), "Oil in \xC2\xB0");
    EXPECT_EQ(channel->Unit(), "\xC2\xB0" "C");
    EXPECT_EQ(group->GetChannel("Cut")->Unit(), "\xC2\xB0" "C1234567890123456");
  }
}

TEST_F(TestWrite3, Mdf3TextConversionsKeepTheirText) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  // A text range table as read from an MDF 3 file. The first entry is the
  // default text.
  const auto add = [](std::string& dest, const auto& value) {
    dest.append(reinterpret_cast<const char*>(&value), sizeof(value));
  };
  const std::vector<std::string> texts = {"Unknown", "Low", "High"};
  constexpr uint16_t kCcSize = 4 + 2 + 2 * 8 + 20 + 2 + 2 + 3 * 20;
  std::string bytes = "CC";
  add(bytes, kCcSize);
  add(bytes, static_cast<uint16_t>(0));
  add(bytes, 0.0);
  add(bytes, 0.0);
  bytes.append(20, '\0');
  add(bytes, static_cast<uint16_t>(12));
  add(bytes, static_cast<uint16_t>(texts.size()));
  const std::vector<std::pair<double, double>> ranges = {
      {0.0, 0.0}, {0.0, 10.0}, {10.0, 20.0}};
  auto tx_position = static_cast<uint32_t>(kCcSize);
  for (size_t index = 0; index < texts.size(); ++index) {
    add(bytes, ranges[index].first);
    add(bytes, ranges[index].second);
    add(bytes, tx_position);
    tx_position += static_cast<uint32_t>(4 + texts[index].size() + 1);
  }
  for (const auto& text : texts) {
    bytes.append("TX");
    add(bytes, static_cast<uint16_t>(4 + text.size() + 1));
    bytes.append(text);
    bytes.push_back('\0');
  }
  path source_file(kTestDir);
  source_file.append("text_range_source.bin");
  {
    std::ofstream file(source_file, std::ios_base::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }
  detail::Cc3Block source;
  {
    std::filebuf buffer;
    ASSERT_TRUE(buffer.open(source_file.string(),
                            std::ios_base::in | std::ios_base::binary));
    source.Read(buffer);
  }

  path test_file(kTestDir);
  test_file.append("text_conversions.dat");
  auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf3Basic);
  ASSERT_TRUE(writer->Init(test_file.string()));
  auto* cg3 = MdfWriter::CreateChannelGroup(writer->CreateDataGroup());
  ASSERT_TRUE(cg3 != nullptr);
  auto* master = MdfWriter::CreateChannel(cg3);
  master->Name("Time");
  master->Type(ChannelType::Master);
  master->DataType(ChannelDataType::FloatLe);
  master->DataBytes(8);
  auto* gear = MdfWriter::CreateChannel(cg3);
  gear->Name("Gear");
  gear->DataType(ChannelDataType::UnsignedIntegerLe);
  gear->DataBytes(2);
  gear->CreateChannelConversion()->CopyFrom(source);
  auto* speed = MdfWriter::CreateChannel(cg3);
  speed->Name("Speed");
  speed->DataType(ChannelDataType::UnsignedIntegerLe);
  speed->DataBytes(2);
  auto* formula = speed->CreateChannelConversion();
  formula->Type(ConversionType::Algebraic);
  formula->Formula("X1/10");

  ASSERT_TRUE(writer->InitMeasurement());
  const uint64_t start = MdfHelper::NowNs();
  writer->StartMeasurement(start);
  for (const uint64_t raw : {5, 15, 25}) {
    gear->SetChannelValue(raw);
    speed->SetChannelValue(raw);
    writer->SaveSample(*cg3, start);
  }
  writer->StopMeasurement(start);
  writer->FinalizeMeasurement();

  MdfReader reader(test_file.string());
  ASSERT_TRUE(reader.ReadEverythingButData());
  auto* dg = reader.GetFile()->Header()->LastDataGroup();
  ASSERT_TRUE(dg != nullptr);
  auto gear_observer = CreateChannelObserver(*dg, "Gear");
  auto speed_observer = CreateChannelObserver(*dg, "Speed");
  ASSERT_TRUE(gear_observer && speed_observer);
  ASSERT_TRUE(reader.ReadData(*dg));
  std::string text;
  EXPECT_TRUE(gear_observer->GetEngValue(0, text));
  EXPECT_EQ(text, "Low");
  EXPECT_TRUE(gear_observer->GetEngValue(1, text));
  EXPECT_EQ(text, "High");
  EXPECT_TRUE(gear_observer->GetEngValue(2, text));
  EXPECT_EQ(text, "Unknown");

  // The block size of the formula CC block includes the formula.
  const auto* speed_cc = speed_observer->Channel().ChannelConversion();
  ASSERT_TRUE(speed_cc != nullptr);
  EXPECT_EQ(speed_cc->Formula(), "X1/10");
  std::ifstream file(test_file, std::ios_base::binary);
  file.seekg(speed_cc->Index() + 2);
  uint16_t block_size = 0;
  file.read(reinterpret_cast<char*>(&block_size), sizeof(block_size));
  EXPECT_EQ(block_size, 46 + std::string("X1/10").size());
}
}  // namespace mdf