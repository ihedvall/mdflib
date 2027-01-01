/*
* Copyright 2026 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */

#include "testmdftask.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <string_view>
#include <map>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

#include "mdf/mdftask.h"
#include "mdf/mdflogstream.h"
#include "mdf/mdffactory.h"

using namespace std::filesystem;
using MdfList = std::map<std::string, std::string>;

namespace {
constexpr std::string_view kMdfDir = "k:/test/mdf";  // Where all source MDF files exist
constexpr std::string_view kDemoFile = "dSPACE_RealTypes.mf4";
MdfList kMdfList; // List of all MDF files

std::string kTestDir; ///< Temp Dir/test/mdf/task";
bool kSkipTest = false;
/*
std::string GetMdfFile(const std::string& name) {
  auto itr = kMdfList.find(name);
  return itr == kMdfList.cend() ? std::string() : itr->second;
}
*/
}

namespace mdf::test {

TestSampleRecordObserver::TestSampleRecordObserver(
    const IDataGroup& data_group, const IChannelGroup& channel_group,
    uint64_t base_time)
: SampleRecordObserver(data_group, channel_group,base_time) {

}

void TestSampleRecordObserver::OnSampleRecord() {
  SampleRecord record;
  GetSampleRecord(record);
  ++nof_samples_;
}

void TestMdfTask::SetUpTestSuite() {

  try {
    MdfLogStream::SetLogFunction1(MdfLogStream::LogToConsole);

    path temp_dir = temp_directory_path();
    temp_dir.append("test");
    temp_dir.append("mdf");
    temp_dir.append("task");
    std::error_code err;
    remove_all(temp_dir, err);
    if (err) {
      MDF_TRACE() << "Remove error. Message: " << err.message();
    }
    create_directories(temp_dir);
    kTestDir = temp_dir.string();

    MDF_TRACE() << "Created the test directory. Dir: " << kTestDir;

    kMdfList.clear();

    for (const auto &entry : recursive_directory_iterator(kMdfDir)) {
      if (!entry.is_regular_file()) {
        continue;
      }
      const auto &fullname = entry.path();
      if (const auto stem = fullname.stem().string();
          !kMdfList.contains(stem) && IsMdfFile(fullname.string())) {
        kMdfList.emplace(stem, fullname.string());
      }
    }

    MDF_INFO() << "Found " << kMdfList.size() << " MDF files";
    kSkipTest = kMdfList.empty();

  } catch (const std::exception& err) {
    MDF_ERROR() << "Failed to create test directories. Error: " << err.what();
    kSkipTest = true;
  }
}

void TestMdfTask::TearDownTestSuite() {
  MDF_TRACE() << "Tear down the test suite.";
  MdfLogStream::ResetLogFunction();
}

TEST_F(TestMdfTask, TestProperties) {


  auto task = MdfFactory::CreateTask(MdfTaskType::MdfValidatingTask);
  ASSERT_TRUE(task);

  path source_file(kMdfDir);
  source_file.append(kDemoFile);
  const std::string source = source_file.string();
  task->SourceFile(source);
  EXPECT_EQ(task->SourceFile(), source);

  path dest_file(kTestDir);
  dest_file.append(kDemoFile);
  const std::string destination = dest_file.string();
  task->DestinationFile(destination);
  EXPECT_EQ(task->DestinationFile(), destination);

  path temp_file(temp_directory_path());
  temp_file.append(kDemoFile);
  const std::string temporary = temp_file.string();
  task->TempFile(temporary);
  EXPECT_EQ(task->TempFile(), temporary);

  for (auto storage = static_cast<size_t>(MdfStorageType::FixedLengthStorage);
       storage <= static_cast<size_t>(MdfStorageType::MlsdStorage); ++storage) {
    auto type = static_cast<MdfStorageType>(storage);
    task->StorageType(type);
    EXPECT_EQ(task->StorageType(), type);
  }

  task->CompressData(true);
  EXPECT_TRUE(task->CompressData());
  task->CompressData(false);
  EXPECT_FALSE(task->CompressData());

  task->OverwriteFile(true);
  EXPECT_TRUE(task->OverwriteFile());
  task->OverwriteFile(false);
  EXPECT_FALSE(task->OverwriteFile());

  for (auto version = static_cast<size_t>(MdfVersion::Mdf3);
       version <= static_cast<size_t>(MdfVersion::Mdf4_2); ++version) {
    auto ver = static_cast<MdfVersion>(version);
    task->Version(ver);
    EXPECT_EQ(task->Version(), ver);
  }

  EXPECT_FALSE(task->Result());
  task->Result(true);
  EXPECT_TRUE(task->Result());
  task->Result(false);
  EXPECT_FALSE(task->Result());

  EXPECT_FALSE(task->Error());
  task->Error(true);
  EXPECT_TRUE(task->Error());
  task->Error(false);
  EXPECT_FALSE(task->Error());

  constexpr std::string_view kErrorText =
    "All work and no play makes Jack a dull boy";
  task->SaveMessage(std::string(kErrorText));
  ASSERT_EQ(task->MessageList().size(), 1);
  EXPECT_EQ(task->MessageList()[0], kErrorText);

  task->SetMdf4File(true);
  EXPECT_TRUE(task->IsMdf4File());
  task->SetMdf4File(false);
  EXPECT_FALSE(task->IsMdf4File());
}

TEST_F(TestMdfTask, TestValidatingTask) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  MdfLogStream::SetLogLevel(MdfLogSeverity::kError);
  size_t nof_valid = 0;
  size_t nof_invalid = 0;

  for (const auto& [name,file_path] : kMdfList) {
    auto task = MdfFactory::CreateTask(MdfTaskType::MdfValidatingTask);
    ASSERT_TRUE(task);

    task->SourceFile(file_path);
    path dest_file(kTestDir);
    std::string filename = name + "_valid.mf4";
    dest_file.append(filename);
    task->DestinationFile(dest_file.string());

    task->Run();

    std::cout << "File: " << name <<
      (task->Result() ? " OK" : " ERROR") << std::endl;
    if (!task->Result()) {
      ++nof_invalid;
      for ( const auto& msg : task->MessageList() ) {
        std::cout << "Error: " << msg << std::endl;
      }
    } else {
      ++nof_valid;
    }
  }
  MdfLogStream::SetLogLevel(MdfLogSeverity::kTrace);
  EXPECT_GT(nof_invalid, 0);
  EXPECT_GT(nof_valid, 0);

}

TEST_F(TestMdfTask, TestTempFileKeepsSource) {
  // Source file directly in the temp directory
  const path temp_dir = temp_directory_path();
  path source_file(temp_dir);
  source_file.append("temp_file_" + std::to_string(MdfHelper::NowNs()) +
                     ".mf4");
  {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
    ASSERT_TRUE(writer->Init(source_file.string()));
    auto* group = writer->Header()->CreateDataGroup()->CreateChannelGroup();
    auto* master = group->CreateChannel("Time");
    master->Type(ChannelType::Master);
    master->Sync(ChannelSyncType::Time);
    master->DataType(ChannelDataType::FloatLe);
    master->DataBytes(8);
    ASSERT_TRUE(writer->InitMeasurement());
    const uint64_t start = MdfHelper::NowNs();
    writer->StartMeasurement(start);
    writer->SaveSample(*group, start);
    writer->StopMeasurement(start);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }

  // The destination file has the same name as the source file
  {
    auto task = MdfFactory::CreateTask(MdfTaskType::MdfSortingTask);
    ASSERT_TRUE(task);
    task->SourceFile(source_file.string());
    path dest_file(kTestDir);
    dest_file.append(source_file.filename().string());
    task->DestinationFile(dest_file.string());
    task->Run();
    EXPECT_TRUE(task->Result());
    EXPECT_TRUE(exists(dest_file));
  }
  EXPECT_TRUE(exists(source_file));

  // A path to the source file relative to the temp directory
  {
    auto task = MdfFactory::CreateTask(MdfTaskType::MdfValidatingTask);
    ASSERT_TRUE(task);
    task->SourceFile(source_file.filename().string());
    const path current_dir = current_path();
    current_path(temp_dir);
    task->Run();
    current_path(current_dir);
    EXPECT_TRUE(task->Result());
  }
  EXPECT_TRUE(exists(source_file));
  remove(source_file);
}

TEST_F(TestMdfTask, TestSampleRecordObserver) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  MdfLogStream::SetLogLevel(MdfLogSeverity::kError);
  for (const auto& [name,file_path] : kMdfList) {
    const auto filesize = file_size(file_path);
    if (filesize > 1'000'000'000) {
      continue;
    }
    MdfReader reader(file_path);
    ASSERT_TRUE(reader.ReadEverythingButData());
    const auto* file = reader.GetFile();
    ASSERT_TRUE(file != nullptr);
    const auto* header = file->Header();
    ASSERT_TRUE(header != nullptr);
    uint64_t base_time = header->StartTime();
    auto dg_list = header->DataGroups();
    for (IDataGroup* data_group : dg_list) {
      ASSERT_TRUE(data_group != nullptr);
      auto cg_list = data_group->ChannelGroups();
      for (IChannelGroup* channel_group : cg_list) {
        ASSERT_TRUE(channel_group != nullptr);

        if (channel_group->NofSamples() <= 0 ||
          (channel_group->Flags() & CgFlag::VlsdChannel) != 0) {
          continue;
        }
        TestSampleRecordObserver observer(*data_group, *channel_group, base_time);
        reader.ReadData(*data_group);
        EXPECT_EQ(observer.GetSampleIndex() + 1, channel_group->NofSamples());
        std::cout << "File: " << name  << "/" << channel_group->Name() << " OK" << std::endl;
      }
    }
  }

  MdfLogStream::SetLogLevel(MdfLogSeverity::kTrace);
}

TEST_F(TestMdfTask, TestMdf3Source) {
  path source_file(kTestDir);
  source_file.append("task_source.mdf");
  {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf3Basic);
    ASSERT_TRUE(writer->Init(source_file.string()));
    auto* group = writer->Header()->CreateDataGroup()->CreateChannelGroup();
    auto* master = group->CreateChannel("Time");
    master->Type(ChannelType::Master);
    master->DataType(ChannelDataType::FloatLe);
    master->DataBytes(8);
    auto* speed = group->CreateChannel("Speed");
    speed->DataType(ChannelDataType::FloatLe);
    speed->DataBytes(8);
    ASSERT_TRUE(writer->InitMeasurement());
    const uint64_t start = MdfHelper::NowNs();
    writer->StartMeasurement(start);
    for (uint64_t sample = 0; sample < 10; ++sample) {
      speed->SetChannelValue(static_cast<double>(sample));
      writer->SaveSample(*group, start + sample * 1'000'000);
    }
    writer->StopMeasurement(start + 10'000'000);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }

  // The tasks write MF4 and cannot copy an MDF 3 configuration
  for (const auto type : {MdfTaskType::MdfSortingTask,
                          MdfTaskType::MdfCuttingTask}) {
    auto task = MdfFactory::CreateTask(type);
    ASSERT_TRUE(task);
    task->SourceFile(source_file.string());
    path dest_file(kTestDir);
    dest_file.append("task_source_" + std::to_string(static_cast<int>(type))
                     + ".mf4");
    task->DestinationFile(dest_file.string());
    task->Run();
    EXPECT_FALSE(task->Result());
    const auto& messages = task->MessageList();
    EXPECT_TRUE(!messages.empty() && messages.front().find(
        "MDF 3 source files are not supported.") != std::string::npos);
    EXPECT_FALSE(exists(dest_file));
  }
}

TEST_F(TestMdfTask, TestUnicodePath) {
  path test_dir(kTestDir);
  test_dir.append(L"\u6e2c\u5b9a");  // Japanese for measurement
  create_directories(test_dir);
  const std::string source_file =
      MdfHelper::Utf16ToUtf8((test_dir / L"\u8eca\u4e21.mf4").wstring());
  {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
    ASSERT_TRUE(writer->Init(source_file));
    auto* data_group = writer->Header()->CreateDataGroup();
    std::vector<IChannelGroup*> group_list;
    for (const std::wstring name : {L"\u901f\u5ea6", L"Speed"}) {
      auto* group = data_group->CreateChannelGroup(
          MdfHelper::Utf16ToUtf8(name));
      auto* master = group->CreateChannel("Time");
      master->Type(ChannelType::Master);
      master->Sync(ChannelSyncType::Time);
      master->DataType(ChannelDataType::FloatLe);
      master->DataBytes(8);
      group_list.push_back(group);
    }
    ASSERT_TRUE(writer->InitMeasurement());
    const uint64_t start = MdfHelper::NowNs();
    writer->StartMeasurement(start);
    for (auto* group : group_list) {
      writer->SaveSample(*group, start);
    }
    writer->StopMeasurement(start);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }

  for (const auto type : {MdfTaskType::MdfValidatingTask,
                          MdfTaskType::MdfSortingTask,
                          MdfTaskType::MdfCuttingTask,
                          MdfTaskType::MdfConvertToCsvTask}) {
    const bool csv = type == MdfTaskType::MdfConvertToCsvTask;
    const path dest_file = test_dir / (csv ? L"\u7d50\u679c.csv"
                                           : L"\u7d50\u679c.mf4");
    auto task = MdfFactory::CreateTask(type);
    ASSERT_TRUE(task);
    task->MaxTime(1.0);
    task->SourceFile(source_file);
    task->DestinationFile(MdfHelper::Utf16ToUtf8(dest_file.wstring()));
    task->Run();
    EXPECT_TRUE(task->Result());
    // The CSV task adds the group name
    EXPECT_TRUE(remove(csv ? test_dir / L"\u7d50\u679c_\u901f\u5ea6.csv"
                           : dest_file));
  }

  // A destination file without folder is saved in the current directory
  auto task = MdfFactory::CreateTask(MdfTaskType::MdfSortingTask);
  ASSERT_TRUE(task);
  task->SourceFile(source_file);
  task->DestinationFile("mdflib_task_without_folder.mf4");
  task->Run();
  ASSERT_TRUE(task->Result());
  EXPECT_TRUE(remove(path("mdflib_task_without_folder.mf4")));
}

TEST_F(TestMdfTask, TestSdText) {
  path source_file(kTestDir);
  source_file.append("sd_text.mf4");
  const std::vector<std::string> text_list = {"ready", "run", "pause",
                                              "bereit", "end"};
  {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
    ASSERT_TRUE(writer->Init(source_file.string()));
    auto* group = writer->Header()->CreateDataGroup()->CreateChannelGroup(
        "Group");
    auto* master = group->CreateChannel("Time");
    master->Type(ChannelType::Master);
    master->Sync(ChannelSyncType::Time);
    master->DataType(ChannelDataType::FloatLe);
    master->DataBytes(8);
    auto* state = group->CreateChannel("State");
    state->Type(ChannelType::VariableLength);  // Text in an SD block
    state->DataType(ChannelDataType::StringUTF8);
    state->DataBytes(8);
    ASSERT_TRUE(writer->InitMeasurement());
    const uint64_t start = MdfHelper::NowNs();
    writer->StartMeasurement(start);
    for (size_t sample = 0; sample < text_list.size(); ++sample) {
      state->SetChannelValue(text_list[sample]);
      writer->SaveSample(*group, start + sample * 1'000'000'000);
    }
    writer->StopMeasurement(start + 5'000'000'000);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }

  for (const auto type : {MdfTaskType::MdfSortingTask,
                          MdfTaskType::MdfCuttingTask}) {
    const bool cut = type == MdfTaskType::MdfCuttingTask;
    auto task = MdfFactory::CreateTask(type);
    ASSERT_TRUE(task);
    task->SourceFile(source_file.string());
    path dest_file(kTestDir);
    dest_file.append(cut ? "sd_text_cut.mf4" : "sd_text_sort.mf4");
    task->DestinationFile(dest_file.string());
    if (cut) {
      task->MinTime(1.0);
      task->MaxTime(3.0);
    }
    task->Run();
    ASSERT_TRUE(task->Result());

    MdfReader reader(dest_file.string());
    ASSERT_TRUE(reader.ReadEverythingButData());
    auto* data_group = reader.GetFile()->Header()->LastDataGroup();
    ASSERT_TRUE(data_group != nullptr);
    const auto* group = data_group->GetChannelGroup("Group");
    ASSERT_TRUE(group != nullptr);
    const auto* state = group->GetChannel("State");
    ASSERT_TRUE(state != nullptr);
    auto observer = CreateChannelObserver(*data_group, *group, *state);
    ASSERT_TRUE(reader.ReadData(*data_group));
    const size_t first = cut ? 1 : 0;
    const size_t nof_samples = cut ? 3 : text_list.size();
    ASSERT_EQ(observer->NofSamples(), nof_samples);
    for (size_t sample = 0; sample < nof_samples; ++sample) {
      std::string value;
      EXPECT_TRUE(observer->GetEngValue(sample, value));
      EXPECT_EQ(value, text_list[first + sample]);
    }
  }
}

TEST_F(TestMdfTask, TestRemoteMaster) {
  path source_file(kTestDir);
  source_file.append("remote_master.mf4");
  {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
    ASSERT_TRUE(writer->Init(source_file.string()));
    auto* group = writer->Header()->CreateDataGroup()->CreateChannelGroup(
        "Group");
    group->Flags(CgFlag::RemoteMaster);  // Master in another channel group
    auto* value = group->CreateChannel("Value");
    value->DataType(ChannelDataType::FloatLe);
    value->DataBytes(8);
    ASSERT_TRUE(writer->InitMeasurement());
    const uint64_t start = MdfHelper::NowNs();
    writer->StartMeasurement(start);
    value->SetChannelValue(1.0);
    writer->SaveSample(*group, start);
    writer->StopMeasurement(start);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }

  for (const auto type : {MdfTaskType::MdfSortingTask,
                          MdfTaskType::MdfCuttingTask}) {
    auto task = MdfFactory::CreateTask(type);
    ASSERT_TRUE(task);
    task->SourceFile(source_file.string());
    path dest_file(kTestDir);
    dest_file.append(type == MdfTaskType::MdfCuttingTask
                         ? "remote_master_cut.mf4" : "remote_master_sort.mf4");
    task->DestinationFile(dest_file.string());
    task->Run();
    EXPECT_FALSE(task->Result());
    const auto& messages = task->MessageList();
    EXPECT_TRUE(!messages.empty() && messages.front().find(
        "Remote master channel groups are not supported.") !=
        std::string::npos);
    EXPECT_FALSE(exists(dest_file));
  }
}

TEST_F(TestMdfTask, TestArrayWithAxisChannel) {
  for (const bool with_curve : {true, false}) {
    const path source_file = path(kTestDir) / "array_axis_channel.mf4";
    remove(source_file);
    {
      auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
      ASSERT_TRUE(writer->Init(source_file.string()));
      auto* data_group = writer->Header()->CreateDataGroup();
      auto* group = data_group->CreateChannelGroup("Group");
      auto* master = group->CreateChannel("Time");
      master->Type(ChannelType::Master);
      master->Sync(ChannelSyncType::Time);
      master->DataType(ChannelDataType::FloatLe);
      master->DataBytes(8);
      if (with_curve) {
        auto* axis = group->CreateChannel("Axis");
        axis->DataType(ChannelDataType::FloatLe);
        axis->DataBytes(8);
        axis->CreateChannelArray()->Shape({3});
        auto* curve = group->CreateChannel("Curve");
        curve->DataType(ChannelDataType::FloatLe);
        curve->DataBytes(8);
        auto* array = curve->CreateChannelArray();
        array->Type(ArrayType::LookUp);
        array->Shape({3});
        array->Flags(CaFlag::Axis);  // The axis values are in the channel above
        array->AxisList()[0] = {data_group, group, axis};
      }
      auto* fixed = group->CreateChannel("Fixed")->CreateChannelArray();
      fixed->Shape({3});
      fixed->Flags(CaFlag::Axis | CaFlag::FixedAxis);  // No links
      fixed->AxisValues() = {10.0, 20.0, 30.0};
      ASSERT_TRUE(writer->InitMeasurement());
      const uint64_t start = MdfHelper::NowNs();
      writer->StartMeasurement(start);
      writer->SaveSample(*group, start);
      writer->StopMeasurement(start);
      ASSERT_TRUE(writer->FinalizeMeasurement());
    }

    for (const auto type : {MdfTaskType::MdfSortingTask,
                            MdfTaskType::MdfCuttingTask}) {
      auto task = MdfFactory::CreateTask(type);
      ASSERT_TRUE(task);
      task->SourceFile(source_file.string());
      const path dest_file = path(kTestDir) /
          (type == MdfTaskType::MdfCuttingTask ? "array_axis_channel_cut.mf4"
                                               : "array_axis_channel_sort.mf4");
      remove(dest_file);
      task->DestinationFile(dest_file.string());
      task->Run();
      if (with_curve) {
        EXPECT_FALSE(task->Result());
        const auto& messages = task->MessageList();
        EXPECT_TRUE(!messages.empty() && messages.front().find(
            "Channel arrays with references to other blocks are not "
            "supported. Channel: Curve") != std::string::npos);
        EXPECT_FALSE(exists(dest_file));
        continue;
      }
      ASSERT_TRUE(task->Result());

      MdfReader reader(dest_file.string());
      ASSERT_TRUE(reader.ReadEverythingButData());
      const auto* data_group = reader.GetFile()->Header()->LastDataGroup();
      ASSERT_TRUE(data_group != nullptr);
      const auto* group = data_group->GetChannelGroup("Group");
      ASSERT_TRUE(group != nullptr);
      const auto* fixed = group->GetChannel("Fixed");
      ASSERT_TRUE(fixed != nullptr && fixed->ChannelArray(0) != nullptr);
      EXPECT_EQ(fixed->ChannelArray(0)->AxisValues(),
                (std::vector<double>{10.0, 20.0, 30.0}));
    }
  }
}

TEST_F(TestMdfTask, TestIntegerMasterTicks) {
  constexpr uint64_t kNofSamples = 1'000;
  path source_file(kTestDir);
  source_file.append("integer_master.mf4");
  {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
    ASSERT_TRUE(writer->Init(source_file.string()));
    auto* group = writer->Header()->CreateDataGroup()->CreateChannelGroup(
        "Group");
    auto* master = group->CreateChannel("Time");
    master->Type(ChannelType::Master);
    master->Sync(ChannelSyncType::Time);
    master->DataType(ChannelDataType::UnsignedIntegerLe);
    master->DataBytes(8);
    auto* tick = master->CreateChannelConversion();  // 3.1 ms ticks
    tick->Type(ConversionType::Linear);
    tick->Parameter(0, 0.0);
    tick->Parameter(1, 0.0031);
    ASSERT_TRUE(writer->InitMeasurement());
    const uint64_t start = MdfHelper::NowNs();
    writer->StartMeasurement(start);
    for (uint64_t sample = 0; sample < kNofSamples; ++sample) {
      writer->SaveSample(*group, start + sample * 3'100'000);
    }
    writer->StopMeasurement(start + kNofSamples * 3'100'000);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }

  for (const auto type : {MdfTaskType::MdfSortingTask,
                          MdfTaskType::MdfCuttingTask}) {
    auto task = MdfFactory::CreateTask(type);
    ASSERT_TRUE(task);
    task->SourceFile(source_file.string());
    path dest_file(kTestDir);
    dest_file.append(type == MdfTaskType::MdfCuttingTask
                         ? "integer_master_cut.mf4" : "integer_master_sort.mf4");
    task->DestinationFile(dest_file.string());
    task->Run();
    ASSERT_TRUE(task->Result());

    MdfReader reader(dest_file.string());
    ASSERT_TRUE(reader.ReadEverythingButData());
    auto* data_group = reader.GetFile()->Header()->LastDataGroup();
    ASSERT_TRUE(data_group != nullptr);
    const auto* group = data_group->GetChannelGroup("Group");
    ASSERT_TRUE(group != nullptr);
    auto observer = CreateChannelObserver(*data_group, *group,
                                          *group->GetChannel("Time"));
    ASSERT_TRUE(reader.ReadData(*data_group));
    ASSERT_EQ(observer->NofSamples(), kNofSamples);
    size_t nof_moved = 0;
    for (uint64_t sample = 0; sample < kNofSamples; ++sample) {
      uint64_t ticks = 0;
      observer->GetChannelValue(sample, ticks);
      if (ticks != sample) {
        ++nof_moved;
      }
    }
    EXPECT_EQ(nof_moved, 0);
  }
}

TEST_F(TestMdfTask, TestTimeAfterOtherMaster) {
  path source_file(kTestDir);
  source_file.append("time_after_other_master.mf4");
  {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
    ASSERT_TRUE(writer->Init(source_file.string()));
    auto* group = writer->Header()->CreateDataGroup()->CreateChannelGroup(
        "Group");
    auto* distance = group->CreateChannel("Distance");
    distance->Type(ChannelType::Master);
    distance->Sync(ChannelSyncType::Distance);
    distance->DataType(ChannelDataType::FloatLe);
    distance->DataBytes(8);
    auto* master = group->CreateChannel("Time");
    master->Type(ChannelType::Master);
    master->Sync(ChannelSyncType::Time);
    master->DataType(ChannelDataType::FloatLe);
    master->DataBytes(8);
    ASSERT_TRUE(writer->InitMeasurement());
    const uint64_t start = MdfHelper::NowNs();
    writer->StartMeasurement(start);
    writer->SaveSample(*group, start);
    writer->SaveSample(*group, start + 1'000'000'000);
    writer->StopMeasurement(start + 1'000'000'000);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }

  for (const auto type : {MdfTaskType::MdfSortingTask,
                          MdfTaskType::MdfCuttingTask}) {
    auto task = MdfFactory::CreateTask(type);
    ASSERT_TRUE(task);
    task->SourceFile(source_file.string());
    path dest_file(kTestDir);
    dest_file.append(type == MdfTaskType::MdfCuttingTask
                         ? "time_after_other_master_cut.mf4"
                         : "time_after_other_master_sort.mf4");
    task->DestinationFile(dest_file.string());
    task->Run();
    ASSERT_TRUE(task->Result());

    MdfReader reader(dest_file.string());
    ASSERT_TRUE(reader.ReadEverythingButData());
    auto* data_group = reader.GetFile()->Header()->LastDataGroup();
    ASSERT_TRUE(data_group != nullptr);
    const auto* group = data_group->GetChannelGroup("Group");
    ASSERT_TRUE(group != nullptr);
    const auto* time_channel = group->GetChannel("Time");
    ASSERT_NE(time_channel, nullptr);
    auto observer = CreateChannelObserver(*data_group, *group, *time_channel);
    ASSERT_TRUE(reader.ReadData(*data_group));
    ASSERT_EQ(observer->NofSamples(), 2U);
    double time = -1.0;
    EXPECT_TRUE(observer->GetEngValue(1, time));
    EXPECT_DOUBLE_EQ(time, 1.0);
  }
}

TEST_F(TestMdfTask, TestSortingTask) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  MdfLogStream::SetLogLevel(MdfLogSeverity::kError);
  size_t nof_sorted = 0;

  for (const auto& [name,file_path] : kMdfList) {
    if (const auto filesize = file_size(file_path);
      filesize > 1'000'000'000) {
      continue;
    }

    const uint64_t test_start = MdfHelper::NowNs();

    auto task = MdfFactory::CreateTask(MdfTaskType::MdfSortingTask);
    ASSERT_TRUE(task);

    task->SourceFile(file_path);
    path dest_file(kTestDir);
    std::string filename = name + "_sorting.mf4";
    dest_file.append(filename);
    task->DestinationFile(dest_file.string());
    task->SkipIfNoSamples(true);

    task->Run();
    const uint64_t test_stop = MdfHelper::NowNs();
    const double test_time = static_cast<double>(test_stop - test_start) / 1'000'000'000.0;

    std::cout << "File: " << name <<
      (task->Result() ? " OK (" : " ERROR (")
       << test_time << "s)" << std::endl;
    if (!task->Result()) {
      for ( const auto& msg : task->MessageList() ) {
        std::cout << "Error: " << msg << std::endl;
      }
    } else {
      ++nof_sorted;
    }

  }
  MdfLogStream::SetLogLevel(MdfLogSeverity::kTrace);
  EXPECT_GT(nof_sorted, 0);
}


TEST_F(TestMdfTask, TestCutTask) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  MdfLogStream::SetLogLevel(MdfLogSeverity::kError);
  size_t nof_cut = 0;

  for (const auto& [name,file_path] : kMdfList) {
    if (const auto filesize = file_size(file_path);
      filesize > 1'000'000'000) {
      continue;
    }

    MdfReader reader(file_path);
    if (!reader.IsOk()) {
      continue;
    }

    const bool read_config = reader.ReadEverythingButData();
    if (!read_config) {
      continue;
    }
    const auto* file = reader.GetFile();
    if (file == nullptr) {
      continue;
    }
    const IHeader* header = file->Header();
    if (header == nullptr) {
      continue;
    }
    const auto dg_list = header->DataGroups();
    if (dg_list.size()!= 1) {
      continue;
    }
    IDataGroup* data_group = dg_list.front();
    if (data_group == nullptr) {
      continue;
    }
    const auto cg_list = data_group->ChannelGroups();
    if (cg_list.size() != 1) {
      continue;
    }
    const IChannelGroup* channel_group = cg_list.front();
    if (channel_group == nullptr) {
      continue;
    }
    const IChannel* master = channel_group->GetMasterTimeChannel();
    if (master == nullptr) {
      continue;
    }
    auto time_observer = CreateChannelObserver(*data_group,
      *channel_group, *master);
    if (!time_observer) {
      continue;
    }
    const bool read_time = reader.ReadData(*data_group);
    if (!read_time) {
      continue;
    }
    std::vector<double> time_list;
    time_observer->GetEngSamples(time_list);
    const auto nof_samples = time_list.size();
    if (nof_samples < 10) {
      continue;
    }
    // Remove first and last 2 sample i.e. 4 samples
    const double min_time = time_list[2];
    const double max_time = time_list[nof_samples - 3];

    const uint64_t test_start = MdfHelper::NowNs();

    auto task = MdfFactory::CreateTask(MdfTaskType::MdfCuttingTask);
    ASSERT_TRUE(task);

    task->MinTime(min_time);
    task->MaxTime(max_time);
    task->RecalculateTime(true);
    task->SourceFile(file_path);
    path dest_file(kTestDir);
    std::string filename = name + "_cut.mf4";
    dest_file.append(filename);
    task->DestinationFile(dest_file.string());
    task->SkipIfNoSamples(true);

    task->Run();
    const uint64_t test_stop = MdfHelper::NowNs();
    const double test_time = static_cast<double>(test_stop - test_start) / 1'000'000'000.0;

    std::cout << "File: " << name << (task->Result() ? " OK (" : " ERROR (")
       << test_time << "s)" << std::endl;
    if (!task->Result()) {
      for ( const auto& msg : task->MessageList() ) {
        std::cout << "Error: " << msg << std::endl;
      }
    } else {
      ++nof_cut;
    }
  }
  MdfLogStream::SetLogLevel(MdfLogSeverity::kTrace);
  EXPECT_GT(nof_cut, 0);
}

TEST_F(TestMdfTask, TestTaskKeepsTimeZone) {
  // Mdf4Timestamp::SetTime(uint64_t) only writes a DST offset of 0 or 60 minutes
  constexpr int16_t kTimezoneMin = 345;
  constexpr int16_t kDstMin = 30;
  constexpr uint64_t kStartTime = 1'689'489'600'000'000'000;

  for (const bool local : {false, true}) {
    path source_file(kTestDir);
    source_file.append(local ? "local_time.mf4" : "time_zone.mf4");
    {
      auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
      ASSERT_TRUE(writer->Init(source_file.string()));
      auto* data_group = writer->Header()->CreateDataGroup();
      auto* group = data_group->CreateChannelGroup();
      auto* master = group->CreateChannel();
      master->Name("Time");
      master->Type(ChannelType::Master);
      master->Sync(ChannelSyncType::Time);
      master->DataType(ChannelDataType::FloatLe);
      master->DataBytes(8);

      ASSERT_TRUE(writer->InitMeasurement());
      if (local) {
        writer->StartMeasurement(kStartTime);
        LocalTimestamp start(kStartTime);
        writer->Header()->StartTime(start);
      } else {
        TimezoneTimestamp start(kStartTime, kTimezoneMin, kDstMin);
        writer->StartMeasurement(start);
      }
      writer->SaveSample(*group, kStartTime + 1'000'000'000);
      writer->StopMeasurement(kStartTime + 1'000'000'000);
      ASSERT_TRUE(writer->FinalizeMeasurement());
    }

    for (const auto type : {MdfTaskType::MdfCuttingTask,
                            MdfTaskType::MdfSortingTask}) {
      auto task = MdfFactory::CreateTask(type);
      ASSERT_TRUE(task);
      task->SourceFile(source_file.string());
      path dest_file(kTestDir);
      dest_file.append(type == MdfTaskType::MdfCuttingTask ? "time_zone_cut.mf4"
                                                           : "time_zone_sort.mf4");
      task->DestinationFile(dest_file.string());
      task->MaxTime(2.0);
      task->OverwriteFile(true);
      task->Run();
      ASSERT_TRUE(task->Result());

      MdfReader reader(dest_file.string());
      ASSERT_TRUE(reader.ReadEverythingButData());
      const auto* timestamp = reader.GetHeader()->StartTimestamp();
      ASSERT_TRUE(timestamp != nullptr);
      if (local) {
        EXPECT_EQ(timestamp->GetTimeType(), timetype::kLocalTime);
        EXPECT_EQ(reader.GetHeader()->StartTime(), kStartTime);
      } else {
        EXPECT_EQ(timestamp->GetTzOffsetMin(), kTimezoneMin);
        EXPECT_EQ(timestamp->GetDstOffsetMin(), kDstMin);
      }

      auto* data_group = reader.GetHeader()->LastDataGroup();
      ASSERT_TRUE(data_group != nullptr);
      ChannelObserverList observer_list;
      CreateChannelObserverForDataGroup(*data_group, observer_list);
      ASSERT_TRUE(reader.ReadData(*data_group));
      ASSERT_EQ(observer_list.size(), 1);
      double time = 0;
      EXPECT_TRUE(observer_list[0]->GetEngValue(0, time));
      EXPECT_DOUBLE_EQ(time, 1.0);
    }
  }
}

TEST_F(TestMdfTask, TestMdfToCsvTask) {
  if (kSkipTest) {
    GTEST_SKIP();
  }
  MdfLogStream::SetLogLevel(MdfLogSeverity::kError);
  size_t nof_sorted = 0;

  for (const auto& [name,file_path] : kMdfList) {
    if (const auto filesize = file_size(file_path);
      filesize > 1'000'000'000) {
      continue; // We don't convert large files due to test time
    }

    const uint64_t test_start = MdfHelper::NowNs();

    auto task = MdfFactory::CreateTask(MdfTaskType::MdfConvertToCsvTask);
    ASSERT_TRUE(task);

    task->SourceFile(file_path);
    path dest_file(kTestDir);
    std::string filename = name + ".csv";
    dest_file.append(filename);
    task->DestinationFile(dest_file.string());

    task->Run();
    const uint64_t test_stop = MdfHelper::NowNs();
    const double test_time = static_cast<double>(test_stop - test_start) / 1'000'000'000.0;

    std::cout << "File: " << name <<
      (task->Result() ? " OK (" : " ERROR (")
       << test_time << "s)" << std::endl;
    if (!task->Result()) {
      for ( const auto& msg : task->MessageList() ) {
        std::cout << "Error: " << msg << std::endl;
      }
    } else {
      ++nof_sorted;
    }

  }
  MdfLogStream::SetLogLevel(MdfLogSeverity::kTrace);
  EXPECT_GT(nof_sorted, 0);
}

TEST_F(TestMdfTask, TestCsvPrecision) {
  path source_file(kTestDir);
  source_file.append("csv_precision.mf4");
  {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
    ASSERT_TRUE(writer->Init(source_file.string()));
    auto* group = writer->Header()->CreateDataGroup()->CreateChannelGroup();
    auto* master = group->CreateChannel("Time");
    master->Type(ChannelType::Master);
    master->Sync(ChannelSyncType::Time);
    master->DataType(ChannelDataType::FloatLe);
    master->DataBytes(8);
    auto* current = group->CreateChannel("Current");
    current->DataType(ChannelDataType::FloatLe);
    current->DataBytes(8);
    auto* voltage = group->CreateChannel("Voltage");
    voltage->DataType(ChannelDataType::FloatLe);
    voltage->DataBytes(8);
    voltage->Decimals(3);
    auto* speed = group->CreateChannel("Speed");
    speed->DataType(ChannelDataType::FloatLe);
    speed->DataBytes(4);
    ASSERT_TRUE(writer->InitMeasurement());
    const uint64_t start = MdfHelper::NowNs();
    writer->StartMeasurement(start);
    current->SetChannelValue(1.25e-7);
    voltage->SetChannelValue(12.3456789);
    speed->SetChannelValue(1.8137907F);
    writer->SaveSample(*group, start + 183'096);
    writer->StopMeasurement(start + 183'096);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }

  auto task = MdfFactory::CreateTask(MdfTaskType::MdfConvertToCsvTask);
  ASSERT_TRUE(task);
  task->SourceFile(source_file.string());
  path dest_file(kTestDir);
  dest_file.append("csv_precision.csv");
  task->DestinationFile(dest_file.string());
  task->Run();
  ASSERT_TRUE(task->Result());

  std::ifstream csv(dest_file);
  std::string row;
  std::getline(csv, row);  // Header
  std::getline(csv, row);
  std::vector<std::string> fields;
  std::istringstream line(row);
  for (std::string field; std::getline(line, field, ';');) {
    fields.emplace_back(field);
  }
  ASSERT_EQ(fields.size(), 4) << row;
  // The CSV keeps all digits, also when the channel has a display precision
  EXPECT_EQ(std::stod(fields[0]), 183'096 / 1e9) << row;
  EXPECT_EQ(std::stod(fields[1]), 1.25e-7) << row;
  EXPECT_EQ(std::stod(fields[2]), 12.3456789) << row;
  EXPECT_EQ(fields[3], "1.8137907") << row;
}

TEST_F(TestMdfTask, TestChannelOutsideRecord) {
  // The tasks write the time and the VLSD index into a copy of the source
  // record, at the byte offset of the source channel.
  const std::vector<uint32_t> expected = {1, 2, 3};
  // Writes a source file and sets the byte offset of one channel
  const auto make_source = [&](const path& file, bool text,
                               const std::string& name, uint32_t offset) {
    std::error_code err;
    std::filesystem::remove(file, err);  // A writer appends to a file
    {
      auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
      ASSERT_TRUE(writer && writer->Init(file.string()));
      auto* group = writer->Header()->CreateDataGroup()->CreateChannelGroup(
          "Group");
      auto* master = group->CreateChannel("Time");
      master->Type(ChannelType::Master);
      master->DataType(ChannelDataType::UnsignedIntegerLe);
      master->DataBytes(8);
      auto* value = group->CreateChannel("Value");
      value->DataType(ChannelDataType::UnsignedIntegerLe);
      value->DataBytes(4);
      IChannel* sd = nullptr;
      if (text) {
        sd = group->CreateChannel("Text");
        sd->Type(ChannelType::VariableLength);
        sd->DataType(ChannelDataType::StringUTF8);
        sd->DataBytes(8);
      }
      ASSERT_TRUE(writer->InitMeasurement());
      const uint64_t start = MdfHelper::NowNs();
      writer->StartMeasurement(start);
      for (size_t sample = 0; sample < expected.size(); ++sample) {
        value->SetChannelValue(expected[sample]);
        if (sd != nullptr) {
          sd->SetChannelValue(std::string("text"));
        }
        writer->SaveSample(*group, start + sample * 1'000'000);
      }
      writer->StopMeasurement(start + expected.size() * 1'000'000);
      ASSERT_TRUE(writer->FinalizeMeasurement());
    }
    int64_t position = 0;
    {
      MdfReader reader(file.string());
      ASSERT_TRUE(reader.ReadEverythingButData());
      position = reader.GetDataGroup(0)->ChannelGroups()[0]
                     ->GetChannel(name)->Index();
    }
    // cn_byte_offset follows the links and 4 bytes of the CN block
    std::fstream mdf_file(file, std::ios::in | std::ios::out |
                                std::ios::binary);
    uint64_t links = 0;
    mdf_file.seekg(position + 16);
    mdf_file.read(reinterpret_cast<char*>(&links), sizeof(links));
    mdf_file.seekp(position + 24 + static_cast<int64_t>(8 * links) + 4);
    mdf_file.write(reinterpret_cast<const char*>(&offset), sizeof(offset));
    ASSERT_TRUE(mdf_file.good());
  };

  // Runs the task and returns the values of the copy
  const auto run_task = [](MdfTaskType type, const path& source) {
    const path dest = source.parent_path() /
                      ("task_" + source.filename().string());
    std::vector<uint32_t> value_list;
    auto task = MdfFactory::CreateTask(type);
    task->SourceFile(source.string());
    task->DestinationFile(dest.string());
    task->OverwriteFile(true);  // Both tasks write the same copy
    task->Run();
    MdfReader reader(dest.string());
    if (!task->Result() || !reader.ReadEverythingButData()) {
      return value_list;
    }
    auto* data_group = reader.GetFile()->Header()->LastDataGroup();
    const auto* group = data_group->GetChannelGroup("Group");
    auto observer = CreateChannelObserver(*data_group, *group,
                                          *group->GetChannel("Value"));
    reader.ReadData(*data_group);
    for (uint64_t sample = 0; sample < observer->NofSamples(); ++sample) {
      uint32_t channel_value = 0;
      observer->GetChannelValue(sample, channel_value);
      value_list.push_back(channel_value);
    }
    // The time of the source cannot be read, so the order may change
    std::sort(value_list.begin(), value_list.end());
    return value_list;
  };

  const path time_file = path(kTestDir) / "outside_record_time.mf4";
  const path vlsd_file = path(kTestDir) / "outside_record_vlsd.mf4";
  for (const auto type : {MdfTaskType::MdfSortingTask,
                          MdfTaskType::MdfCuttingTask}) {
    // Time in the bytes 8 to 15 of a 12 byte record overwrote the value and
    // 4 bytes after the record
    ASSERT_NO_FATAL_FAILURE(make_source(time_file, false, "Time", 8));
    EXPECT_EQ(run_task(type, time_file), expected);
    // A VLSD index at 0xFFFFFFF8 passed the 32-bit check index + 8 <= size
    // and ended the process, so the task runs in a child process
    ASSERT_NO_FATAL_FAILURE(make_source(vlsd_file, true, "Text", 0xFFFFFFF8));
    EXPECT_EXIT(std::exit(run_task(type, vlsd_file) == expected ? 0 : 1),
                testing::ExitedWithCode(0), "");
  }
}

TEST_F(TestMdfTask, TestCsvQuotes) {
  path source_file(kTestDir);
  source_file.append("csv_quotes.mf4");
  {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
    ASSERT_TRUE(writer->Init(source_file.string()));
    auto* group = writer->Header()->CreateDataGroup()->CreateChannelGroup();
    auto* master = group->CreateChannel("Time");
    master->Type(ChannelType::Master);
    master->Sync(ChannelSyncType::Time);
    master->DataType(ChannelDataType::FloatLe);
    master->DataBytes(8);
    auto* state = group->CreateChannel("State \"A\"");
    state->DataType(ChannelDataType::StringUTF8);
    state->DataBytes(16);
    state->Unit("V \"rms\"");
    ASSERT_TRUE(writer->InitMeasurement());
    const uint64_t start = MdfHelper::NowNs();
    writer->StartMeasurement(start);
    state->SetChannelValue(std::string("said \"on\""));
    writer->SaveSample(*group, start);
    writer->StopMeasurement(start);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }

  auto task = MdfFactory::CreateTask(MdfTaskType::MdfConvertToCsvTask);
  ASSERT_TRUE(task);
  task->SourceFile(source_file.string());
  path dest_file(kTestDir);
  dest_file.append("csv_quotes.csv");
  task->DestinationFile(dest_file.string());
  task->Run();
  ASSERT_TRUE(task->Result());

  std::ifstream csv(dest_file);
  std::string header;
  std::string row;
  std::getline(csv, header);
  std::getline(csv, row);
  // A quote inside a quoted field is written twice
  EXPECT_NE(header.find("\"State \"\"A\"\" [V \"\"rms\"\"]\""), std::string::npos)
      << header;
  EXPECT_NE(row.find("\"said \"\"on\"\"\""), std::string::npos) << row;
}

TEST_F(TestMdfTask, TestCsvGroupNameWithPath) {
  path test_dir(kTestDir);
  test_dir.append("csv_group_name");
  const path dest_dir = test_dir / "out";
  create_directories(dest_dir);
  // A file outside the destination folder that the export may not replace
  const path outside_file = test_dir / "slash.csv";
  std::ofstream(outside_file) << "keep";

  // One data group with two channel groups, so the names are used
  const path mdf_file = test_dir / "names.mf4";
  {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
    ASSERT_TRUE(writer->Init(mdf_file.string()));
    auto* data_group = writer->Header()->CreateDataGroup();
    for (const std::string name : {"a/../../slash", "b"}) {
      auto* master =
          data_group->CreateChannelGroup(name)->CreateChannel("Time");
      master->Type(ChannelType::Master);
      master->DataType(ChannelDataType::FloatLe);
      master->DataBytes(8);
    }
    ASSERT_TRUE(writer->InitMeasurement());
    const uint64_t start = MdfHelper::NowNs();
    writer->StartMeasurement(start);
    for (auto* group : data_group->ChannelGroups()) {
      writer->SaveSample(*group, start);
    }
    writer->StopMeasurement(start);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }

  auto task = MdfFactory::CreateTask(MdfTaskType::MdfConvertToCsvTask);
  ASSERT_TRUE(task);
  task->SourceFile(mdf_file.string());
  task->DestinationFile((dest_dir / "names.csv").string());
  task->OverwriteFile(true);
  task->Run();
  EXPECT_TRUE(task->Result());
  EXPECT_TRUE(exists(dest_dir / "names_CG_1.csv"));
  EXPECT_TRUE(exists(dest_dir / "names_CG_2.csv"));
  std::string text;
  std::getline(std::ifstream(outside_file), text);
  EXPECT_EQ(text, "keep");
}
}  // namespace mdf::test