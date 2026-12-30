/*
* Copyright 2025 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
#include <chrono>
#include <string>
#include <filesystem>
#include <iostream>

#include <gtest/gtest.h>
#include "samplequeue.h"
#include "writecache.h"
#include <mdf/mdfwriter.h>
#include "mdf/ichannelgroup.h"
#include "mdf/idatagroup.h"
#include "mdf/mdffactory.h"
#include "mdf/mdfreader.h"

using namespace std::filesystem;

namespace {
  std::string CreateTestFile(const std::string& filename) {
    try {
      path fullname = temp_directory_path();
      fullname.append("test");
      fullname.append("mdf");
      fullname.append("writer");
      create_directories(fullname);
      fullname.append(filename);
      remove(fullname);
      return fullname.string();
    } catch (const std::exception& err) {
      std::cout << "Filename error. File: " << filename
        << ", Error: " << err.what() << std::endl;

    }
    return {};
  }
}

namespace mdf::test {
TEST(MdfWriter, StopMeasurementDiscardsSamplesAfterStopTime) {
  const std::string test_file = CreateTestFile("mdfwriter_stop_time.mf4");
  constexpr uint64_t start = 1'700'000'000'000'000'000ULL;
  {
    auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
    ASSERT_TRUE(writer && writer->Init(test_file));
    writer->CompressData(false);
    writer->SavePeriodic(false);
    auto* cg = writer->Header()->CreateDataGroup()->CreateChannelGroup();
    auto* master = cg->CreateChannel("Time");
    master->Type(ChannelType::Master);
    master->Sync(ChannelSyncType::Time);
    master->DataType(ChannelDataType::FloatLe);
    master->DataBytes(8);
    ASSERT_TRUE(writer->InitMeasurement());
    writer->StartMeasurement(start);
    for (uint64_t i = 0; i < 5; ++i) {
      writer->SaveSample(*cg, start + i * 1'000'000ULL);
    }
    writer->StopMeasurement(start + 2'000'000ULL);
    ASSERT_TRUE(writer->FinalizeMeasurement());
  }
  MdfReader reader(test_file);
  ASSERT_TRUE(reader.ReadEverythingButData());
  const auto* dg = reader.GetDataGroup(0);
  ASSERT_NE(dg, nullptr);
  ASSERT_FALSE(dg->ChannelGroups().empty());
  EXPECT_EQ(dg->ChannelGroups().front()->NofSamples(), 3U);
}

TEST(MdfWriter, WriteCacheStopsWithoutDelay) {
  auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
  ASSERT_TRUE(writer);
  ASSERT_TRUE(writer->Init(CreateTestFile("write_cache_stop.mf4")));
  detail::WriteCache cache(*writer);
  // Stop 0 to 100 us after the start, when the thread begins to wait
  for (int i = 0; i < 5000; ++i) {
    cache.Init();
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - start <
           std::chrono::nanoseconds(100 * (i % 1000))) {
    }
    cache.Exit();
    ASSERT_LT(std::chrono::steady_clock::now() - start,
              std::chrono::seconds(5));
  }
}

TEST(MdfWriter, TestProperties) {
  auto writer = MdfFactory::CreateMdfWriter(
    MdfWriterType::MdfConverter);
  ASSERT_TRUE(writer);
  const std::string test_file = CreateTestFile("mdfwriter_prop.mf4");

  writer->PreTrigTime(1.23);
  EXPECT_FLOAT_EQ(writer->PreTrigTime(), 1.23);

  writer->PreTrigTime(1.0);
  EXPECT_EQ(writer->PreTrigTimeNs(), 1'000'000'000);

  writer->BusType(MdfBusType::FlexRay);
  EXPECT_EQ(writer->BusType(), MdfBusType::FlexRay);

  writer->StorageType(MdfStorageType::MlsdStorage);
  EXPECT_EQ(writer->StorageType(), MdfStorageType::MlsdStorage);

  writer->MaxLength(11);
  EXPECT_EQ(writer->MaxLength(), 11);

  writer->CompressData(true);
  EXPECT_EQ(writer->CompressData(), true);
  writer->CompressData(false);
  EXPECT_EQ(writer->CompressData(), false);

  writer->SavePeriodic(false);
  EXPECT_FALSE(writer->IsSavePeriodic());
  writer->SavePeriodic(true);
  EXPECT_TRUE(writer->IsSavePeriodic());

  writer->MandatoryMembersOnly(true);
  EXPECT_TRUE(writer->MandatoryMembersOnly());
  writer->MandatoryMembersOnly(false);
  EXPECT_FALSE(writer->MandatoryMembersOnly());

  ASSERT_TRUE(writer->Init(test_file));
  EXPECT_EQ(writer->Name(), "mdfwriter_prop");
  EXPECT_EQ(writer->TypeOfWriter(), MdfWriterType::MdfConverter);
  EXPECT_EQ(writer->State(), WriteState::Create);
  EXPECT_TRUE(writer->IsFileNew());

  EXPECT_EQ(writer->StartTime(), 0);
  EXPECT_EQ(writer->StopTime(), 0);

  EXPECT_TRUE(writer->GetFile() != nullptr);
  EXPECT_TRUE(writer->Header() != nullptr);


}

TEST(MdfWriter, SampleQueuePopSampleUpdatesSize) {
  struct TestQueue : detail::SampleQueue {
    using SampleQueue::SampleQueue;
    using SampleQueue::AddSample;
    using SampleQueue::IsEmpty;
    using SampleQueue::PopSample;
  };
  auto writer = MdfFactory::CreateMdfWriter(MdfWriterType::Mdf4Basic);
  ASSERT_TRUE(writer);
  ASSERT_TRUE(writer->Init(CreateTestFile("samplequeue_pop.mf4")));
  auto* dg = writer->CreateDataGroup();
  ASSERT_NE(dg, nullptr);
  TestQueue queue(*writer, *dg);

  constexpr size_t kCount = 128;
  for (size_t i = 0; i < kCount; ++i) {
    SampleRecord rec;
    rec.timestamp = i;
    rec.record_buffer.assign(64, static_cast<uint8_t>(i));
    rec.vlsd_buffer.assign(16, 1);
    queue.AddSample(std::move(rec));
  }
  for (size_t i = 0; i < kCount; ++i) {
    queue.PopSample();
  }
  EXPECT_TRUE(queue.IsEmpty());
  EXPECT_EQ(queue.QueueSize(), 0U);
}

}