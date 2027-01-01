/*
* Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */

#include "testappend.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

#include "dg4block.h"
#include "mdf/mdfwriter.h"
#include "mdf/mdfreader.h"
#include "mdf/mdffactory.h"
#include "mdf/ifilehistory.h"
#include "mdf/idatagroup.h"
#include "mdf/ichannelgroup.h"
#include "mdf/mdflogstream.h"


using namespace std::filesystem;

namespace {
std::string kTestDir; ///< Temp Dir/test/mdf/append";
bool kSkipTest = false;

}

namespace mdf::test {

void TestAppend::SetUpTestSuite() {

  try {
    MdfLogStream::SetLogFunction1(MdfLogStream::LogToConsole);

    path temp_dir = temp_directory_path();
    temp_dir.append("test");
    temp_dir.append("mdf");
    temp_dir.append("append");
    std::error_code err;
    remove_all(temp_dir, err);
    if (err) {
      MDF_TRACE() << "Remove error. Message: " << err.message();
    }
    create_directories(temp_dir);
    kTestDir = temp_dir.string();

    MDF_TRACE() << "Created the test directory. Dir: " << kTestDir;
    kSkipTest = false;

  } catch (const std::exception& err) {
    MDF_ERROR() << "Failed to create test directories. Error: " << err.what();
    kSkipTest = true;
  }
}

void TestAppend::TearDownTestSuite() {
  MDF_TRACE() << "Tear down the test suite.";
  MdfLogStream::ResetLogFunction();
}

TEST_F(TestAppend, Mdf3AppendTest) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  uint64_t sample_time = MdfHelper::NowNs();
  path mdf_file(kTestDir);
  mdf_file.append("test.mf3");

  for (size_t measurement = 0; measurement < 10; ++measurement) {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf3Basic);
    ASSERT_TRUE(writer);

    writer->Init(mdf_file.string());

    auto* header = writer->Header();
    ASSERT_TRUE(header != nullptr);
    if (header->Index() == 0) {
      header->Author("Ingemar Hedvall");
      header->Department("Home Alone");
      header->Description("Testing Appending Measurements");
      header->Project("Mdf3AppendTest");
      header->StartTime(sample_time);
      header->Subject("PXY");
    }

    auto* data_group = writer->CreateDataGroup();
    ASSERT_TRUE(data_group != nullptr);
    auto* channel_group = MdfWriter::CreateChannelGroup(data_group);
    ASSERT_TRUE(channel_group != nullptr);
    for (size_t cn_index = 0; cn_index < 3; ++cn_index) {
      auto* channel = MdfWriter::CreateChannel(channel_group);
      ASSERT_TRUE(channel != nullptr);
      std::ostringstream name;
      name << "Channel_" << cn_index + 1;
      channel->Name(name.str());
      channel->Description("Channel description");
      channel->Type(cn_index == 0 ? ChannelType::Master : ChannelType::FixedLength);
      channel->DataType(ChannelDataType::FloatBe);
      channel->DataBytes(4);
      channel->Unit("s");
    }

    writer->InitMeasurement();

    writer->StartMeasurement(sample_time);
    for (size_t sample = 0; sample < 100; ++sample) {
      auto cn_list = channel_group->Channels();
      const auto value = static_cast<double>(sample);
      for(auto* channel : cn_list) {
        if (channel != nullptr && channel->Type() != ChannelType::Master)
        channel->SetChannelValue(value);
      }
      writer->SaveSample(*channel_group, sample_time);
      sample_time += 1'000'000'000; // Sample every second
    }
    writer->StopMeasurement(sample_time);
    writer->FinalizeMeasurement();
  }

  MdfReader reader(mdf_file.string());
  ASSERT_TRUE(reader.IsOk());
  ASSERT_TRUE(reader.ReadEverythingButData());
  const auto* header = reader.GetHeader();
  ASSERT_TRUE(header != nullptr);

  const auto dg_list = header->DataGroups();
  EXPECT_EQ(dg_list.size(), 10);

  for (const auto* data_group : dg_list) {
    ASSERT_TRUE(data_group != nullptr);
  }
}


TEST_F(TestAppend, Mdf3AppendOldHeader) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  path mdf_file(kTestDir);
  mdf_file.append("old_header.mf3");
  const auto write = [&] {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf3Basic);
    ASSERT_TRUE(writer->Init(mdf_file.string()));
    auto* group = MdfWriter::CreateChannelGroup(writer->CreateDataGroup());
    auto* master = MdfWriter::CreateChannel(group);
    master->Name("Time");
    master->Type(ChannelType::Master);
    master->DataType(ChannelDataType::FloatLe);
    master->DataBytes(8);
    const uint64_t start = MdfHelper::NowNs();
    ASSERT_TRUE(writer->InitMeasurement());
    writer->StartMeasurement(start);
    writer->SaveSample(*group, start);
    writer->StopMeasurement(start);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  };
  write();
  // MDF 3.00 and 3.10 have a 164 byte HD block at position 64. Here, the time
  // stamp fields after it become the place of the next block.
  const std::string next_block(44, 'x');
  {
    std::fstream file(mdf_file, std::ios::in | std::ios::out | std::ios::binary);
    const uint16_t block_size = 164;
    file.seekp(64 + 2);
    file.write(reinterpret_cast<const char*>(&block_size), sizeof(block_size));
    file.seekp(64 + 164);
    file << next_block;
  }
  write();

  std::ifstream file(mdf_file, std::ios::binary);
  file.seekg(64 + 164);
  std::string bytes(next_block.size(), '\0');
  file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  EXPECT_EQ(bytes, next_block);
  MdfReader reader(mdf_file.string());
  ASSERT_TRUE(reader.ReadEverythingButData());
  EXPECT_EQ(reader.GetHeader()->DataGroups().size(), 2);
}

TEST_F(TestAppend, Mdf4AppendTest) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  path mdf_file(kTestDir);
  mdf_file.append("test.mf4");
  uint64_t sample_time = MdfHelper::NowNs();

  for (size_t measurement = 0; measurement < 10; ++measurement) {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
    ASSERT_TRUE(writer);

    writer->Init(mdf_file.string());
    auto* header = writer->Header();
    ASSERT_TRUE(header != nullptr);
    if (header->Index() == 0) {
      header->Author("Ingemar Hedvall");
      header->Department("Home Alone");
      header->Description("Testing Appending Measurements");
      header->Project("Mdf4AppendTest");
      header->StartTime(sample_time);
      header->Subject("PXY");
    }

    auto* history = header->CreateFileHistory();
    ASSERT_TRUE(history != nullptr);
    std::ostringstream history_name;
    history_name << "History measurement " << measurement + 1;
    history->Description("Test data types");
    history->ToolName("MdfWrite");
    history->ToolVendor("ACME Road Runner Company");
    history->ToolVersion("1.0");
    history->UserName("Ingemar Hedvall");

    auto* data_group = header->CreateDataGroup();
    ASSERT_TRUE(data_group != nullptr);

    auto* group = data_group->CreateChannelGroup();
    ASSERT_TRUE(group != nullptr);
    group->Name("Float");


    auto* master = group->CreateChannel();
    ASSERT_TRUE(master != nullptr);
    master->Name("Time");
    master->Type(ChannelType::Master);
    master->Sync(ChannelSyncType::Time);
    master->DataType(ChannelDataType::FloatLe);
    master->DataBytes(4);

    auto* channel = group->CreateChannel();
    ASSERT_TRUE(channel != nullptr);
    channel->Name("Intel64");
    channel->Type(ChannelType::FixedLength);
    channel->Sync(ChannelSyncType::None);
    channel->DataType(ChannelDataType::FloatLe);
    channel->DataBytes(8);

    writer->PreTrigTime(0);
    writer->InitMeasurement();

    writer->StartMeasurement(sample_time);

    for (size_t sample = 0; sample < 100; ++sample) {
      const auto value = static_cast<double>(sample);
      channel->SetChannelValue(value);
      writer->SaveSample(*group,sample_time);
      sample_time += 1'000'000'000;
    }
    writer->StopMeasurement(sample_time);
    writer->FinalizeMeasurement();
  }

  MdfReader reader(mdf_file.string());

  ASSERT_TRUE(reader.IsOk());
  ASSERT_TRUE(reader.ReadEverythingButData());

  const auto* file1 = reader.GetFile();
  ASSERT_TRUE(file1 != nullptr);

  const auto* header1 = file1->Header();
  ASSERT_TRUE(header1 != nullptr);

  const auto dg_list = header1->DataGroups();
  EXPECT_EQ(dg_list.size(), 10);

  for (auto* dg4 : dg_list) {
    ASSERT_TRUE(dg4 != nullptr);
    ChannelObserverList observer_list;

    const auto cg_list = dg4->ChannelGroups();
    EXPECT_EQ(cg_list.size(), 1);
    for (auto* cg4 : cg_list) {
      CreateChannelObserverForChannelGroup(*dg4, *cg4, observer_list);
      const auto channel_list = cg4->Channels();
      EXPECT_EQ(channel_list.size(), 2);
    }

    reader.ReadData(*dg4);

    for (auto& observer : observer_list) {
      ASSERT_TRUE(observer);
      if (observer->IsMaster()) {
        continue;
      }
      ASSERT_EQ(observer->NofSamples(), 100);
      for (size_t sample = 0; sample < 100; ++sample) {
        float channel_value = 0;
        const auto valid = observer->GetChannelValue(sample, channel_value);
        EXPECT_TRUE(valid);
        EXPECT_FLOAT_EQ(channel_value, static_cast<float>(sample))
            << observer->Name();
      }
    }
  }
  reader.Close();
}

// Appends a measurement with five samples and only a time channel
static void AppendTimeChannel(const path& mdf_file) {
  auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
  ASSERT_TRUE(writer->Init(mdf_file.string()));
  auto* group = writer->Header()->CreateDataGroup()->CreateChannelGroup();
  auto* master = group->CreateChannel();
  master->Name("Time");
  master->Type(ChannelType::Master);
  master->Sync(ChannelSyncType::Time);
  master->DataType(ChannelDataType::FloatLe);
  master->DataBytes(8);
  writer->PreTrigTime(0);
  ASSERT_TRUE(writer->InitMeasurement());
  writer->StartMeasurement(0);
  for (uint64_t sample = 0; sample < 5; ++sample) {
    writer->SaveSample(*group, sample * 1'000'000'000);
  }
  writer->StopMeasurement(5'000'000'000);
  ASSERT_TRUE(writer->FinalizeMeasurement());
}

TEST_F(TestAppend, Mdf4AppendUnfinalized) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  path mdf_file(kTestDir);
  mdf_file.append("unfinalized.mf4");
  ASSERT_NO_FATAL_FAILURE(AppendTimeChannel(mdf_file));
  {
    // Mark the file as not finalized, like a logger file with the CG and DT
    // block flagged for an update.
    std::fstream file(mdf_file, std::ios::in | std::ios::out | std::ios::binary);
    ASSERT_TRUE(file.is_open());
    file.write("UnFinMF ", 8);
    file.seekp(60);
    file.write("\x05\x00", 2);
  }
  const auto read_bytes = [&mdf_file] {
    std::ifstream file(mdf_file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
  };
  const std::string before = read_bytes();
  auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
  ASSERT_TRUE(writer->Init(mdf_file.string()));
  auto* group = writer->Header()->CreateDataGroup()->CreateChannelGroup();
  auto* master = group->CreateChannel();
  master->Name("Time");
  master->Type(ChannelType::Master);
  master->Sync(ChannelSyncType::Time);
  master->DataType(ChannelDataType::FloatLe);
  master->DataBytes(8);
  EXPECT_FALSE(writer->InitMeasurement());
  // A caller that goes on anyway shall not change the file.
  writer->StartMeasurement(0);
  writer->SaveSample(*group, 0);
  writer->StopMeasurement(1);
  EXPECT_FALSE(writer->FinalizeMeasurement());
  writer.reset();
  EXPECT_EQ(read_bytes(), before);
}

TEST_F(TestAppend, Mdf4AppendColumnData) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  path mdf_file(kTestDir);
  mdf_file.append("column_data.mf4");

  // mdflib writes no column data. With one channel the DT block holds the same
  // bytes as a DV block, which the DG block links directly or through an LD.
  for (const bool use_ld : {false, true}) {
    remove(mdf_file);
    ASSERT_NO_FATAL_FAILURE(AppendTimeChannel(mdf_file));
    int64_t dg_position = 0;
    int64_t data_position = 0;
    {
      MdfReader reader(mdf_file.string());
      ASSERT_TRUE(reader.ReadEverythingButData());
      const auto* dg4 = dynamic_cast<const detail::Dg4Block*>(
          reader.GetFile()->Header()->DataGroups().front());
      ASSERT_TRUE(dg4 != nullptr);
      dg_position = dg4->FilePosition();
      data_position = dg4->Link(2);
      ASSERT_GT(data_position, 0);
    }
    {
      std::fstream file(mdf_file,
                        std::ios::in | std::ios::out | std::ios::binary);
      file.seekp(data_position);
      file.write("##DV", 4);
      if (use_ld) {
        file.seekp(0, std::ios::end);
        const int64_t ld_position = file.tellp();
        // Length, number of links, next LD, data block, flag equal sample
        // count with one data block and the sample count
        const int64_t ld_block[] = {56, 2, 0, data_position, 0x1'0000'0001, 5};
        file.write("##LD\0\0\0\0", 8);
        file.write(reinterpret_cast<const char*>(ld_block), sizeof(ld_block));
        file.seekp(dg_position + 24 + 2 * 8);
        file.write(reinterpret_cast<const char*>(&ld_position), 8);
      }
      ASSERT_TRUE(file.good());
    }
    ASSERT_NO_FATAL_FAILURE(AppendTimeChannel(mdf_file));

    MdfReader reader(mdf_file.string());
    ASSERT_TRUE(reader.ReadEverythingButData());
    const auto dg_list = reader.GetFile()->Header()->DataGroups();
    ASSERT_EQ(dg_list.size(), 2);
    for (auto* dg4 : dg_list) {
      ChannelObserverList observer_list;
      CreateChannelObserverForChannelGroup(*dg4, *dg4->ChannelGroups().front(),
                                           observer_list);
      ASSERT_TRUE(reader.ReadData(*dg4)) << use_ld;
      for (uint64_t sample = 0; sample < 5; ++sample) {
        double value = -1;
        EXPECT_TRUE(observer_list.front()->GetEngValue(sample, value));
        EXPECT_DOUBLE_EQ(value, static_cast<double>(sample)) << use_ld;
      }
    }
  }
}

TEST_F(TestAppend, Mdf4AppendStartTimeZero) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  path mdf_file(kTestDir);
  mdf_file.append("start_zero.mf4");

  // Files with header time 0 keep relative sample times from 0.
  for (size_t measurement = 0; measurement < 2; ++measurement) {
    ASSERT_NO_FATAL_FAILURE(AppendTimeChannel(mdf_file));
  }

  MdfReader reader(mdf_file.string());
  ASSERT_TRUE(reader.ReadEverythingButData());
  const auto dg_list = reader.GetFile()->Header()->DataGroups();
  ASSERT_EQ(dg_list.size(), 2);
  for (auto* dg4 : dg_list) {
    EXPECT_EQ(dg4->ChannelGroups().front()->NofSamples(), 5);
  }
}

TEST_F(TestAppend, Mdf4AppendKeepsEmptyGroups) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  path mdf_file(kTestDir);
  mdf_file.append("empty_groups.mf4");

  // The first measurement leaves DG 0 and DG 2 without samples. DG 0 then
  // gets an empty DT block, like files from older versions have. The append
  // shall keep this DT block and leave DG 2 without a data block.
  int64_t dt_position = 0;
  for (size_t measurement = 0; measurement < 2; ++measurement) {
    if (measurement == 1) {
      MdfReader reader(mdf_file.string());
      ASSERT_TRUE(reader.ReadEverythingButData());
      auto* dg4 = dynamic_cast<detail::Dg4Block*>(
          reader.GetFile()->Header()->DataGroups().front());
      ASSERT_TRUE(dg4 != nullptr);
      std::filebuf file;
      ASSERT_TRUE(file.open(mdf_file.string(), std::ios_base::in |
                            std::ios_base::out | std::ios_base::binary) !=
                  nullptr);
      const auto* dt4 = dg4->CreateOrGetDt4(file);
      file.close();
      ASSERT_TRUE(dt4 != nullptr);
      ASSERT_EQ(dt4->BlockLength(), 24);
      dt_position = dt4->FilePosition();
      ASSERT_GT(dt_position, 0);
    }

    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
    ASSERT_TRUE(writer->Init(mdf_file.string()));
    const size_t nof_groups = measurement == 0 ? 4 : 1;
    std::vector<IChannelGroup*> group_list;
    for (size_t group = 0; group < nof_groups; ++group) {
      auto* channel_group =
          writer->Header()->CreateDataGroup()->CreateChannelGroup();
      auto* master = channel_group->CreateChannel();
      master->Name("Time");
      master->Type(ChannelType::Master);
      master->Sync(ChannelSyncType::Time);
      master->DataType(ChannelDataType::FloatLe);
      master->DataBytes(8);
      group_list.push_back(channel_group);
    }

    writer->PreTrigTime(0);
    ASSERT_TRUE(writer->InitMeasurement());
    writer->StartMeasurement(0);
    for (size_t group = 0; group < nof_groups; ++group) {
      if (measurement == 0 && group % 2 == 0) {
        continue;
      }
      for (uint64_t sample = 0; sample < 5; ++sample) {
        writer->SaveSample(*group_list[group], sample * 1'000'000'000);
      }
    }
    writer->StopMeasurement(5'000'000'000);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }

  MdfReader reader(mdf_file.string());
  ASSERT_TRUE(reader.ReadEverythingButData());
  const auto dg_list = reader.GetFile()->Header()->DataGroups();
  ASSERT_EQ(dg_list.size(), 5);
  for (size_t index = 0; index < dg_list.size(); ++index) {
    const auto* dg4 = dynamic_cast<const detail::Dg4Block*>(dg_list[index]);
    ASSERT_TRUE(dg4 != nullptr);
    const bool empty = index == 0 || index == 2;
    const auto& block_list = dg4->DataBlockList();
    EXPECT_EQ(dg4->ChannelGroups().front()->NofSamples(), empty ? 0 : 5);
    EXPECT_EQ(dg4->DataSize(), empty ? 0 : 5 * 8) << "DG " << index;
    if (index == 0) {
      ASSERT_EQ(block_list.size(), 1);
      EXPECT_EQ(block_list.front()->FilePosition(), dt_position);
      EXPECT_EQ(block_list.front()->BlockLength(), 24);
    } else {
      EXPECT_EQ(block_list.empty(), empty) << "DG " << index;
    }
  }
}

}  // namespace test