
#include "mdf/ichannel.h"

#include <cmath>
#include <limits>
#include <ctime>
#include <string>
#include <typeinfo>

#include "bigbuffer.h"
#include "cn4block.h"
// #include "half.hpp"
#include "dbchelper.h"
#include "littlebuffer.h"
#include "mdf/ichannelarray.h"
#include "mdf/ichannelgroup.h"
#include "mdf/ievent.h"
#include "mdf/mdflogstream.h"

namespace {

struct NumericLayout {
  uint32_t bit_count;
  size_t bit_offset;
};

// An MDF 4 channel gives bit count and offset in one call, which also takes
// the byte offset base of a channel array into account.
NumericLayout GetNumericLayout(const mdf::IChannel& channel,
                               uint64_t array_index) {
  NumericLayout layout{};
  if (typeid(channel) == typeid(mdf::detail::Cn4Block)) {
    static_cast<const mdf::detail::Cn4Block&>(channel).NumericBitLayout(
        array_index, layout.bit_count, layout.bit_offset);
    return layout;
  }
  layout.bit_count = channel.BitCount();
  layout.bit_offset = (channel.ByteOffset() * 8 + channel.BitOffset())
      + static_cast<size_t>(array_index * layout.bit_count);
  return layout;
}

}  // namespace

namespace mdf {

bool IChannel::GetUnsignedValue(const std::vector<uint8_t> &record_buffer,
                                uint64_t &dest,
                                uint64_t array_index) const {

  const auto [bit_count, bit_offset] = GetNumericLayout(*this, array_index);
  size_t range_check = (bit_offset + bit_count) / 8;
  if ((bit_offset + bit_count) % 8 != 0) {
    ++range_check;
  }
  if (range_check > record_buffer.size()) {
    MDF_ERROR() << "Range check error. Byte Index: "
      << range_check << "(" << record_buffer.size() << "). "
      << "Channel: " << Name();
    return false;
  }

  if (Type() == ChannelType::VariableLength) {
     dest = detail::DbcHelper::RawToUnsigned(true,
                                            bit_offset,
                                            bit_count,
                                            record_buffer.data());
    return true;
  }

  switch (DataType()) {
    // Note that the string actual returns the first 4 bytes
    //
    case ChannelDataType::StringUTF16Le:
    case ChannelDataType::StringUTF16Be:
    case ChannelDataType::StringUTF8:
    case ChannelDataType::StringAscii:
    case ChannelDataType::UnsignedIntegerLe:
      dest = detail::DbcHelper::RawToUnsigned(true,
                                              bit_offset,
                                              bit_count,
                                              record_buffer.data());
      break;

    case ChannelDataType::UnsignedIntegerBe:
      dest = detail::DbcHelper::RawToUnsigned(false,
                                              bit_offset,
                                              bit_count,
                                              record_buffer.data());
      break;

    default: {
      MDF_ERROR() << "Not a valid conversion. Channel: " << Name();
      return false;  // Not valid conversion
    }
  }
  return true;
}

bool IChannel::GetSignedValue(const std::vector<uint8_t> &record_buffer,
                              int64_t &dest,
                              uint64_t array_index) const {
  // Copy to a temp data buffer, so we can get rid of the bit offset nonsense
  // std::vector<uint8_t> data_buffer;
  // CopyToDataBuffer(record_buffer, data_buffer, array_index);
  const auto [bit_count, bit_offset] = GetNumericLayout(*this, array_index);

  size_t range_check = (bit_offset + bit_count) / 8;
  if ((bit_offset + bit_count) % 8 != 0) {
    ++range_check;
  }
  if (range_check > record_buffer.size()) {
    MDF_ERROR() << "Range check error. Byte Index: "
      << range_check << "(" << record_buffer.size() << "). "
      << "Channel: " << Name();
    return false;
  }

  const bool little_endian = DataType() == ChannelDataType::SignedIntegerLe;
  dest = detail::DbcHelper::RawToSigned(little_endian,
                                                   bit_offset,
                                                  bit_count,
                                                    record_buffer.data());
  return true;
}

bool IChannel::GetFloatValue(const std::vector<uint8_t> &record_buffer,
                             double &dest,
                             uint64_t array_index ) const {
  const auto [bit_count, bit_offset] = GetNumericLayout(*this, array_index);

  size_t range_check = (bit_offset + bit_count) / 8;
  if ((bit_offset + bit_count) % 8 != 0) {
    ++range_check;
  }
  if (range_check > record_buffer.size()) {
    MDF_ERROR() << "Range check error. Byte Index: "
      << range_check << "(" << record_buffer.size() << "). "
      << "Channel: " << Name();
    return false;
  }

  const bool little_endian = DataType() == ChannelDataType::FloatLe;
  bool valid = true;
  switch (bit_count) {
    case 16:
      dest = detail::DbcHelper::RawToHalf(little_endian,
                                          bit_offset,
                                         bit_count,
                                           record_buffer.data());
      break;

    case 32:
      dest = detail::DbcHelper::RawToFloat(little_endian,
                                          bit_offset,
                                          bit_count,
                                          record_buffer.data());
      break;

    case 64:
      dest = detail::DbcHelper::RawToDouble(little_endian,
                                          bit_offset,
                                          bit_count,
                                          record_buffer.data());
      break;

    default:
      valid = false;
      break;
  }
  return valid;
}

bool IChannel::GetTextValue(const std::vector<uint8_t> &record_buffer,
                            std::string &dest) const {
  const auto offset = ByteOffset();
  const size_t nof_bytes = BitCount() / 8 + ((BitCount() % 8) != 0 ? 1 : 0);
  bool valid = true;
  dest.clear();

  switch (DataType()) {
    case ChannelDataType::StringAscii: {
      // Convert ASCII to UTF8
      std::ostringstream s;
      for (size_t ii = 0;
           ii < nof_bytes && ii + offset < record_buffer.size();
           ++ii) {
        char in = static_cast<char>(record_buffer[ii + offset]);
        if (in == '\0') {
          break;
        }
        s << in;
      }
      try {
        dest = MdfHelper::Latin1ToUtf8(s.str());
      } catch (const std::exception &) {
        valid = false;  // Conversion error
        dest = s.str();
      }
      break;
    }

    case ChannelDataType::StringUTF8: {
      // No conversion needed
      std::ostringstream s;
      for (size_t ii = offset; ii < record_buffer.size(); ++ii) {
        char in = static_cast<char>(record_buffer[ii]);
        if (in == '\0') {
          break;
        }
        s << in;
      }
      dest = s.str();
      break;
    }

    case ChannelDataType::StringUTF16Le: {
      std::wostringstream s;
      for (size_t ii = offset; (ii + 2) <= record_buffer.size(); ii += 2) {
        const LittleBuffer<uint16_t> data(record_buffer, ii);
        if (data.value() == 0) {
          break;
        }
        s << static_cast<wchar_t>(data.value());
      }
      try {
        dest = MdfHelper::Utf16ToUtf8(s.str());
      } catch (const std::exception &) {
        valid = false;  // Conversion error
      }
      break;
    }

    case ChannelDataType::StringUTF16Be: {
      std::wostringstream s;
      for (size_t ii = offset; (ii + 2) <= record_buffer.size(); ii += 2) {
        const BigBuffer<uint16_t> data(record_buffer, ii);
        if (data.value() == 0) {
          break;
        }
        s << static_cast<wchar_t>(data.value());
      }
      try {
        dest = MdfHelper::Utf16ToUtf8(s.str());
      } catch (const std::exception &) {
        valid = false;  // Conversion error
      }
      break;
    }
    default:
      break;
  }
  return valid;
}

bool IChannel::GetByteArrayValue(const std::vector<uint8_t> &record_buffer,
                                 std::vector<uint8_t> &dest) const {
  try {
    dest.resize(static_cast<size_t>(DataBytes()), 0);
  } catch (const std::exception&) {
    return false;
  }
  if (Type() == ChannelType::VariableLength && VlsdRecordId() > 0) {
    dest = record_buffer;
  } else {
    if (dest.size() != DataBytes()) {
      try {
        dest.resize(static_cast<size_t>(DataBytes()) );
      } catch (const std::exception&) {
        return false;
      }
    }
    if (dest.empty()) {
      return true;
    }
    if (ByteOffset() + static_cast<size_t>(DataBytes()) <= record_buffer.size()) {
      memcpy(dest.data(), record_buffer.data() + ByteOffset(), static_cast<size_t>(DataBytes()) );
    } else {
      return false;
    }
  }
  return true;
}

bool IChannel::GetCanOpenDate(const std::vector<uint8_t> &record_buffer,
                              uint64_t &dest) const {
  std::vector<uint8_t> date_array(7, 0);
  if (ByteOffset() + date_array.size() <= record_buffer.size()) {
    memcpy(date_array.data(), record_buffer.data() + ByteOffset(),
           date_array.size());
  } else {
    return false;
  }
  dest = MdfHelper::CanOpenDateArrayToNs(date_array);
  return true;
}

bool IChannel::GetCanOpenTime(const std::vector<uint8_t> &record_buffer,
                              uint64_t &dest) const {
  std::vector<uint8_t> time_array(6, 0);
  if (ByteOffset() + time_array.size() <= record_buffer.size()) {
    memcpy(time_array.data(), record_buffer.data() + ByteOffset(),
           time_array.size());
  } else {
    return false;
  }
  dest = MdfHelper::CanOpenTimeArrayToNs(time_array);
  return true;
}

void IChannel::SetValid(bool, uint64_t) {
  // Only MDF 4 have this functionality;
}
bool IChannel::GetValid(const std::vector<uint8_t> &, uint64_t index) const {
  return true; // Only MDF 4 have this functionality;
}

void IChannel::SetUnsignedValueLe(uint64_t value, bool valid,
                                  uint64_t array_index) {
  auto &buffer = SampleBuffer();
  if (buffer.empty()) {
    MDF_ERROR() << "Sample buffer not sized. Invalid use of function.";
    return; // Invalid use of function
  }

  const auto bytes = static_cast<size_t>(DataBytes());
  const auto max_bytes = ByteOffset() +
                         (bytes * (array_index + 1));
  if (max_bytes > buffer.size()) {
    SetValid(false, array_index);
    return;
  }

  SetValid(valid,array_index);
  const uint64_t byte_offset = ByteOffset() + (bytes * array_index);
  switch (bytes) {
    case 1: {
      const LittleBuffer data(static_cast<uint8_t>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 2: {
      const LittleBuffer data(static_cast<uint16_t>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 4: {
      const LittleBuffer data(static_cast<uint32_t>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 3:  // The low bytes of the 64-bit value
    case 5:
    case 6:
    case 7:
    case 8: {
      const LittleBuffer data(value);
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    default:
      SetValid(false, array_index);
      break;
  }
}

void IChannel::SetUnsignedValueBe(uint64_t value, bool valid, uint64_t array_index) {
  auto &buffer = SampleBuffer();
  if (buffer.empty()) {
    MDF_ERROR() << "Sample buffer not sized. Invalid use of function.";
    return; // Invalid use of function
  }
  const auto bytes = static_cast<size_t>(DataBytes());
  const auto max_bytes = ByteOffset() +
                         (bytes * (array_index + 1));
  if (max_bytes > buffer.size()) {
    SetValid(false, array_index);
    return;
  }
  SetValid(valid, array_index);
  const uint64_t byte_offset = ByteOffset() + (bytes * array_index);
  switch (bytes) {
    case 1: {
      const BigBuffer data(static_cast<uint8_t>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 2: {
      const BigBuffer data(static_cast<uint16_t>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 4: {
      const BigBuffer data(static_cast<uint32_t>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 3:  // The low bytes of the 64-bit value
    case 5:
    case 6:
    case 7:
    case 8: {
      const BigBuffer data(value);
      memcpy(buffer.data() + byte_offset, data.data() + 8 - bytes, bytes);
      break;
    }

    default:
      SetValid(false, array_index);
      break;
  }
}

void IChannel::SetSignedValueLe(int64_t value, bool valid,
                                uint64_t array_index) {
  auto &buffer = SampleBuffer();
  if (buffer.empty()) {
    MDF_ERROR() << "Sample buffer not sized. Invalid use of function.";
    return; // Invalid use of function
  }
  const auto bytes = static_cast<size_t>(DataBytes());
  const auto max_bytes = ByteOffset() +
                         (bytes * (array_index + 1));
  if (max_bytes > buffer.size()) {
    SetValid(false, array_index);
    return;
  }
  SetValid(valid, array_index);
  const uint64_t byte_offset = ByteOffset() + (bytes * array_index);

  switch (bytes) {
    case 1: {
      const LittleBuffer data(static_cast<int8_t>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 2: {
      const LittleBuffer data(static_cast<int16_t>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 4: {
      const LittleBuffer data(static_cast<int32_t>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 3:  // The low bytes of the 64-bit value
    case 5:
    case 6:
    case 7:
    case 8: {
      const LittleBuffer data(value);
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    default:
      SetValid(false, array_index);
      break;
  }
}

void IChannel::SetSignedValueBe(int64_t value, bool valid,
                                uint64_t array_index) {
  auto &buffer = SampleBuffer();
  if (buffer.empty()) {
    MDF_ERROR() << "Sample buffer not sized. Invalid use of function.";
    return; // Invalid use of function
  }
  const auto bytes = static_cast<size_t>( DataBytes() );
  const auto max_bytes = ByteOffset() +
                         (bytes * (array_index + 1));
  if (max_bytes > buffer.size()) {
    SetValid(false, array_index);
    return;
  }
  SetValid(valid, array_index);
  const uint64_t byte_offset = ByteOffset() + (bytes * array_index);
  switch (bytes) {
    case 1: {
      const BigBuffer data(static_cast<int8_t>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 2: {
      const BigBuffer data(static_cast<int16_t>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 4: {
      const BigBuffer data(static_cast<int32_t>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 3:  // The low bytes of the 64-bit value
    case 5:
    case 6:
    case 7:
    case 8: {
      const BigBuffer data(value);
      memcpy(buffer.data() + byte_offset, data.data() + 8 - bytes, bytes);
      break;
    }

    default:
      SetValid(false, array_index);
      break;
  }
}

void IChannel::SetFloatValueLe(double value, bool valid, uint64_t array_index) {
  auto &buffer = SampleBuffer();
  if (buffer.empty()) {
    MDF_ERROR() << "Sample buffer not sized. Invalid use of function.";
    return; // Invalid use of function
  }
  const auto bytes = static_cast<size_t>(DataBytes());
  const auto max_bytes = ByteOffset() +
                         (bytes * (array_index + 1));
  if (max_bytes > buffer.size()) {
    SetValid(false, array_index);
    return;
  }
  SetValid(valid, array_index);

  const uint64_t byte_offset = ByteOffset() + (bytes * array_index);
  switch (bytes) {
    case 4: {
      const LittleBuffer data(static_cast<float>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 8: {
      const LittleBuffer data(value);
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    default:
      SetValid(false, array_index);
      break;
  }
}

void IChannel::SetFloatValueBe(double value, bool valid, uint64_t array_index) {
  auto &buffer = SampleBuffer();
  if (buffer.empty()) {
    MDF_ERROR() << "Sample buffer not sized. Invalid use of function.";
    return; // Invalid use of function
  }
  const auto bytes = static_cast<size_t>( DataBytes() );
  const auto max_bytes = ByteOffset() +
                         (bytes * (array_index + 1));
  if (max_bytes > buffer.size()) {
    SetValid(false, array_index);
    return;
  }
  SetValid(valid, array_index);
  const uint64_t byte_offset = ByteOffset() + (bytes * array_index);
  switch (bytes) {
    case 4: {
      const BigBuffer data(static_cast<float>(value));
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    case 8: {
      const BigBuffer data(value);
      memcpy(buffer.data() + byte_offset, data.data(), bytes);
      break;
    }

    default:
      SetValid(false, array_index);
      break;
  }
}

void IChannel::SetTextValue(const std::string &value, bool valid) {
  auto &buffer = SampleBuffer();
  if (buffer.empty()) {
    MDF_ERROR() << "Sample buffer not sized. Invalid use of function.";
    return; // Invalid use of function
  }
  const size_t bytes = BitCount() / 8;
  if (bytes == 0 || ByteOffset() + bytes > buffer.size()) {
    SetValid(false,0);
    return;
  }
  SetValid(valid,0);
  // The string shall be null terminated
  memset(buffer.data() + ByteOffset(), '\0', bytes);
  if (value.size() < bytes) {
    memcpy(buffer.data() + ByteOffset(), value.data(), value.size());
  } else {
    memcpy(buffer.data() + ByteOffset(), value.data(), bytes - 1);
  }
}

void IChannel::SetByteArray(const std::vector<uint8_t> &value, bool valid) {
  auto &buffer = SampleBuffer();
  if (buffer.empty()) {
    MDF_ERROR() << "Sample buffer not sized. Invalid use of function.";
    return; // Invalid use of function
  }
  const size_t bytes = BitCount() / 8;
  if (bytes == 0 || ByteOffset() + bytes > buffer.size()) {
    SetValid(false, 0);
    return;
  }
  SetValid(valid,0);
  // The string shall be null terminated
  memset(buffer.data() + ByteOffset(), '\0', bytes);
  if (value.size() <= bytes) {
    memcpy(buffer.data() + ByteOffset(), value.data(), value.size());
  } else {
    memcpy(buffer.data() + ByteOffset(), value.data(), bytes);
  }
}

template <>
bool IChannel::GetChannelValue(const std::vector<uint8_t> &record_buffer,
                               std::vector<uint8_t> &dest,
                               uint64_t array_index) const {
  bool valid = false;
  switch (DataType()) {
    case ChannelDataType::UnsignedIntegerLe:
    case ChannelDataType::UnsignedIntegerBe: {
      uint64_t value = 0;
      valid = GetUnsignedValue(record_buffer, value, array_index);
      dest.resize(1);
      dest[0] = static_cast<uint8_t>(value);
      break;
    }

    case ChannelDataType::SignedIntegerLe:
    case ChannelDataType::SignedIntegerBe: {
      int64_t value = 0;
      valid = GetSignedValue(record_buffer, value, array_index);
      dest.resize(1);
      dest[0] = static_cast<uint8_t>(value);
      break;
    }

    case ChannelDataType::FloatLe:
    case ChannelDataType::FloatBe: {
      double value = 0;
      valid = GetFloatValue(record_buffer, value, array_index);
      dest.resize(1);
      dest[0] = static_cast<uint8_t>(value);
      break;
    }

    case ChannelDataType::StringUTF16Le:
    case ChannelDataType::StringUTF16Be:
    case ChannelDataType::StringUTF8:
    case ChannelDataType::StringAscii: {
      std::string text;
      // Only MDF 4 channels have channel arrays.
      valid = typeid(*this) == typeid(detail::Cn4Block)
          ? static_cast<const detail::Cn4Block&>(*this).GetTextValue(
                record_buffer, text, array_index)
          : GetTextValue(record_buffer, text);
      dest.resize(text.size());
      memcpy(dest.data(), text.data(), text.size());
      break;
    }

    case ChannelDataType::MimeStream:
    case ChannelDataType::MimeSample:
    case ChannelDataType::ByteArray: {
      valid = typeid(*this) == typeid(detail::Cn4Block)
          ? static_cast<const detail::Cn4Block&>(*this).GetByteArrayValue(
                record_buffer, dest, array_index)
          : GetByteArrayValue(record_buffer, dest);
      break;
    }

    case ChannelDataType::CanOpenDate: {
      uint64_t ms_since_1970 = 0;
      valid = GetCanOpenDate(record_buffer, ms_since_1970);
      dest.resize(1);
      dest[0] = static_cast<uint8_t>(ms_since_1970);
      break;
    }

    case ChannelDataType::CanOpenTime: {
      uint64_t ms_since_1970 = 0;
      valid = GetCanOpenTime(record_buffer, ms_since_1970);
      dest.resize(1);
      dest[0] = static_cast<uint8_t>(ms_since_1970);
      break;
    }

    default:
      break;
  }
  if (valid) {
    valid = GetValid(record_buffer, array_index);
  }
  return valid;
}

template <>
bool IChannel::GetChannelValue(const std::vector<uint8_t> &record_buffer,
                               std::string &dest,
                               uint64_t array_index) const {
  bool valid = false;
  switch (DataType()) {
    case ChannelDataType::UnsignedIntegerLe:
    case ChannelDataType::UnsignedIntegerBe: {
      uint64_t value = 0;
      valid = GetUnsignedValue(record_buffer, value, array_index);
      std::ostringstream s;
      s << value;
      dest = s.str();
      break;
    }

    case ChannelDataType::SignedIntegerLe:
    case ChannelDataType::SignedIntegerBe: {
      int64_t value = 0;
      valid = GetSignedValue(record_buffer, value, array_index);
      dest = std::to_string(value);
      break;
    }
    case ChannelDataType::FloatLe:
    case ChannelDataType::FloatBe: {
      double value = 0;
      valid = GetFloatValue(record_buffer, value, array_index);
      dest = IsDecimalUsed() ? MdfHelper::FormatDouble(value, Decimals())
                             : std::to_string(value);
      break;
    }

    case ChannelDataType::StringUTF16Le:
    case ChannelDataType::StringUTF16Be:
    case ChannelDataType::StringUTF8:
    case ChannelDataType::StringAscii: {
      // Only MDF 4 channels have channel arrays.
      valid = typeid(*this) == typeid(detail::Cn4Block)
          ? static_cast<const detail::Cn4Block&>(*this).GetTextValue(
                record_buffer, dest, array_index)
          : GetTextValue(record_buffer, dest);
      break;
    }

    case ChannelDataType::MimeStream:
    case ChannelDataType::MimeSample:
    case ChannelDataType::ByteArray: {
      if (Type() == ChannelType::VariableLength && VlsdRecordId() != 0) {
        // This is an offset.
        uint64_t offset = 0;
        valid = GetUnsignedValue(record_buffer, offset);
        dest = std::to_string(offset);
      } else {
        std::vector<uint8_t> list;
        valid = typeid(*this) == typeid(detail::Cn4Block)
            ? static_cast<const detail::Cn4Block&>(*this).GetByteArrayValue(
                  record_buffer, list, array_index)
            : GetByteArrayValue(record_buffer, list);
        std::ostringstream s;
        for (const auto byte : list) {
          s << std::setfill('0') << std::setw(2) << std::hex << std::uppercase
            << static_cast<uint16_t>(byte);
        }
        dest = s.str();
      }

      break;
    }

    case ChannelDataType::CanOpenDate: {
      // The value is ns since 1970, shown as local time like a channel observer.
      uint64_t ns_since_1970 = 0;
      valid = GetCanOpenDate(record_buffer, ns_since_1970);
      dest = MdfHelper::NsToLocalIsoTime(ns_since_1970);
      break;
    }

    case ChannelDataType::CanOpenTime: {
      uint64_t ns_since_1970 = 0;
      valid = GetCanOpenTime(record_buffer, ns_since_1970);
      dest = MdfHelper::NsToLocalIsoTime(ns_since_1970);
      break;
    }

    default:
      break;
  }
  if (valid) {
    valid = GetValid(record_buffer, array_index);
  }
  return valid;
}

template <>
void IChannel::SetChannelValue(const std::string &value, bool valid,
                               uint64_t array_index) {
  switch (DataType()) {
    case ChannelDataType::UnsignedIntegerLe:
      SetUnsignedValueLe(std::stoull(value), valid, array_index);
      break;

    case ChannelDataType::UnsignedIntegerBe:
      SetUnsignedValueBe(std::stoull(value), valid, array_index);
      break;

    case ChannelDataType::SignedIntegerLe:
      SetSignedValueLe(std::stoll(value), valid, array_index);
      break;

    case ChannelDataType::SignedIntegerBe:
      SetSignedValueBe(std::stoll(value), valid, array_index);
      break;

    case ChannelDataType::FloatLe:
      SetFloatValueLe(std::stod(value), valid, array_index);
      break;

    case ChannelDataType::FloatBe:
      SetFloatValueBe(std::stod(value), valid, array_index);
      break;

    case ChannelDataType::StringUTF8:
    case ChannelDataType::StringAscii:
    case ChannelDataType::StringUTF16Le:
    case ChannelDataType::StringUTF16Be:
      SetTextValue(value, valid);
      break;

    case ChannelDataType::MimeStream:
    case ChannelDataType::MimeSample:
    case ChannelDataType::ByteArray:      {
        // The input string needs to be copied to a byte array.
        auto byte_array = MdfHelper::TextToByteArray(value);
        SetByteArray(byte_array, valid);
        break;
      }

    case ChannelDataType::CanOpenDate:
    case ChannelDataType::CanOpenTime:
    default:
        // Cannot find any good text to date/time
      SetValid(false, array_index);
      break;
  }
}

template <>
void IChannel::SetChannelValue(const std::vector<uint8_t> &value, bool valid,
                               uint64_t array_index) {
  switch (DataType()) {
    case ChannelDataType::StringUTF8:
    case ChannelDataType::StringAscii:
    case ChannelDataType::StringUTF16Le:
    case ChannelDataType::StringUTF16Be:
    case ChannelDataType::MimeStream:
    case ChannelDataType::MimeSample:
    case ChannelDataType::ByteArray:
      SetByteArray(value, valid);
      break;

    case ChannelDataType::CanOpenTime:
    case ChannelDataType::CanOpenDate:
      if (value.size() == DataBytes()) {
        SetByteArray(value, valid);
      } else {
        SetValid(false, array_index);
      }
      break;

    case ChannelDataType::UnsignedIntegerLe:
    case ChannelDataType::UnsignedIntegerBe:
    case ChannelDataType::SignedIntegerLe:
    case ChannelDataType::SignedIntegerBe:
    case ChannelDataType::FloatLe:
    case ChannelDataType::FloatBe:
    default:
      // Conversion to byte array is suspicious
      SetValid(false, array_index);
      break;
  }
}

void IChannel::Sync(ChannelSyncType type) {}

ChannelSyncType IChannel::Sync() const { return ChannelSyncType::None; }

void IChannel::Range(double min, double max) {}

std::optional<std::pair<double, double>> IChannel::Range() const { return {}; }

void IChannel::Limit(double min, double max) {}

std::optional<std::pair<double, double>> IChannel::Limit() const { return {}; }

void IChannel::ExtLimit(double min, double max) {}

std::optional<std::pair<double, double>> IChannel::ExtLimit() const {
  return {};
}
IMetaData *IChannel::CreateMetaData() { return nullptr; }
IMetaData *IChannel::MetaData() const { return nullptr; }

ISourceInformation *IChannel::SourceInformation() const {
  // Only supported by MDF4
  return nullptr;
}

ISourceInformation *IChannel::CreateSourceInformation() {
  // Only supported by MDF4
  return nullptr;
}

IChannelArray *IChannel::ChannelArray(size_t index) const {
  // Only supported for MDF 4 files
  return nullptr;
}

std::vector<IChannelArray*> IChannel::ChannelArrays() const {
  // Default behaviour is reurning no arrays as in MDF 3
  return {};
}

IChannelArray *IChannel::CreateChannelArray() {
  // Only supported by MDF4
  return nullptr;
}

void IChannel::Flags(uint32_t flags) {}
uint32_t IChannel::Flags() const { return 0; }

double IChannel::GetTimestamp(uint64_t sample, const std::vector<uint8_t> &record_buffer) const {
  double timestamp = 0.0;
  if (Type() != ChannelType::Master && Type() != ChannelType::VirtualMaster) {
    return timestamp;
  }
  if (Sync() != ChannelSyncType::Time) {
    return timestamp;
  }
  const auto* conversion = ChannelConversion();

  if (Type() == ChannelType::VirtualMaster) {
    // This is the sample index * CC
    if (conversion != nullptr) {
      conversion->Convert(sample, timestamp) ;
    } else {
      timestamp = static_cast<double>(sample);
    }
    return timestamp;
  }

  switch (DataType()) {
    case ChannelDataType::UnsignedIntegerBe:
    case ChannelDataType::UnsignedIntegerLe: {
      uint64_t value = 0;
      GetChannelValue(record_buffer, value, 0);
      if (conversion != nullptr) {
        conversion->Convert(value, timestamp) ;
      } else {
        timestamp = static_cast<double>(value);
      }
      break;
    }

    case ChannelDataType::SignedIntegerBe:
    case ChannelDataType::SignedIntegerLe: {
      int64_t value = 0;
      GetChannelValue(record_buffer, value, 0);
      if (conversion != nullptr) {
        conversion->Convert(value, timestamp) ;
      } else {
        timestamp = static_cast<double>(value);
      }
      break;
    }

    case ChannelDataType::FloatBe:
    case ChannelDataType::FloatLe: {
      double value = 0;
      GetChannelValue(record_buffer, value, 0);
      if (conversion != nullptr) {
        conversion->Convert(value, timestamp) ;
      } else {
        timestamp = value;
      }
      break;
    }

    default:
      break;
  }
  return timestamp;
}

void IChannel::SetTimestamp(double timestamp,
                            std::vector<uint8_t> &record_buffer) const {
  // A record read from a file can be shorter than its channels
  if (uint64_t{ByteOffset()} + (BitCount() / 8) > record_buffer.size()) {
    return;
  }
  // If conversion is in use, reverse convert to channel value
  const auto* conversion = ChannelConversion();
  if (conversion != nullptr &&
      conversion->Type() == ConversionType::Linear &&
      conversion->Parameter(1) != 0.0) {
    timestamp -= conversion->Parameter(0);
    timestamp /= conversion->Parameter(1);
  } else if (conversion != nullptr && conversion->Type() != ConversionType::NoConversion) {
    return;
  }
  // The byte offset and the bit count may come from a source file (sorting
  // and cut task), so only a value that fits in the record is written.
  const size_t bytes = BitCount() / 8;
  if (bytes == 0 || bytes > 8 ||
      static_cast<uint64_t>(ByteOffset()) + bytes > record_buffer.size()) {
    return;
  }
  // The division can put a whole tick just below the integer, and the casts
  // below truncate. Only such rounding errors snap to the whole tick.
  if (DataType() <= ChannelDataType::SignedIntegerBe) {
    const double tick = std::round(timestamp);
    // Far from zero the quotient itself is coarse, so the window stays small.
    const double tolerance =
        std::fmin(2 * std::numeric_limits<double>::epsilon() *
                      std::fmax(1.0, std::fabs(tick)), 0.0625);
    const bool is_signed = DataType() >= ChannelDataType::SignedIntegerLe;
    const double limit = std::ldexp(1.0, static_cast<int>(8 * bytes) - (is_signed ? 1 : 0));
    if (std::fabs(timestamp - tick) <= tolerance && tick < limit &&
        tick >= (is_signed ? -limit : 0.0)) {
      timestamp = tick;
    }
  }

  switch (DataType()) {
    case ChannelDataType::UnsignedIntegerBe:
      if (timestamp < 0) {
        timestamp = 0;
      }
      if (bytes == 1) {
        const BigBuffer data(static_cast<uint8_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 2) {
          const BigBuffer data(static_cast<uint16_t>(timestamp));
          memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 4) {
          const BigBuffer data(static_cast<uint32_t>(timestamp));
          memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 8) {
        const BigBuffer data(static_cast<uint64_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes > 0) {  // 3, 5, 6 or 7 bytes, to the nearest tick
        const BigBuffer data(static_cast<uint64_t>(std::round(timestamp)));
        memcpy(record_buffer.data() + ByteOffset(), data.data() + 8 - bytes, bytes);
      }
      break;

    case ChannelDataType::UnsignedIntegerLe:
      if (timestamp < 0) {
        timestamp = 0;
      }
      if (bytes == 1) {
        const LittleBuffer data(static_cast<uint8_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 2) {
        const LittleBuffer data(static_cast<uint16_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 4) {
        const LittleBuffer data(static_cast<uint32_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 8) {
        const LittleBuffer data(static_cast<uint64_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes > 0) {  // 3, 5, 6 or 7 bytes, to the nearest tick
        const LittleBuffer data(static_cast<uint64_t>(std::round(timestamp)));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      }
      break;

    case ChannelDataType::SignedIntegerBe:
      if (bytes == 1) {
        const BigBuffer data(static_cast<int8_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 2) {
        const BigBuffer data(static_cast<int16_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 4) {
        const BigBuffer data(static_cast<int32_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 8) {
        const BigBuffer data(static_cast<int64_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes > 0) {  // 3, 5, 6 or 7 bytes, to the nearest tick
        const BigBuffer data(static_cast<int64_t>(std::round(timestamp)));
        memcpy(record_buffer.data() + ByteOffset(), data.data() + 8 - bytes, bytes);
      }
      break;

    case ChannelDataType::SignedIntegerLe:
      if (bytes == 1) {
        const LittleBuffer data(static_cast<int8_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 2) {
        const LittleBuffer data(static_cast<int16_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 4) {
        const LittleBuffer data(static_cast<int32_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 8) {
        const LittleBuffer data(static_cast<int64_t>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes > 0) {  // 3, 5, 6 or 7 bytes, to the nearest tick
        const LittleBuffer data(static_cast<int64_t>(std::round(timestamp)));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      }
      break;

    case ChannelDataType::FloatLe:
      if (bytes == 4) {
        const LittleBuffer data(static_cast<float>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 8) {
        const LittleBuffer data(static_cast<double>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      }
      break;

    case ChannelDataType::FloatBe:
      if (bytes == 4) {
        const BigBuffer data(static_cast<float>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      } else if (bytes == 8) {
        const BigBuffer data(static_cast<double>(timestamp));
        memcpy(record_buffer.data() + ByteOffset(), data.data(), bytes);
      }
      break;

    default:
      break;
  }
}

IChannel *IChannel::CreateChannelComposition(const std::string_view &name) {
  auto list = ChannelCompositions();
  auto itr = std::find_if(list.begin(), list.end(), [&] (auto* channel) {
    return channel != nullptr && channel->Name() == name;
  });
  if (itr != list.end()) {
    return *itr;
  }
  auto* new_channel = CreateChannelComposition();
  if (new_channel != nullptr) {
    new_channel->Name(name.data());
  }
  return new_channel;
}

void IChannel::Decimals(uint8_t precision) {
  // Only used by MDF 4
}
uint64_t IChannel::RecordId() const {
  const auto* channel_group = ChannelGroup();
  return channel_group != nullptr ? channel_group->RecordId() : 0;
}

void IChannel::AddAttachmentReference(const IAttachment *) {
  // Implements the MDF 3 functionality that doesn't support attachments
}

std::vector<const IAttachment *> IChannel::AttachmentList() const {
  // Returns an empty list as MDF 3 doesn't support attachments.
  return {};
}

IBlock *IChannel::GetVlsdBlock() const {
  // This is the MDF 3 functionality. No VLSD data support
  return nullptr;
}

uint64_t IChannel::ArraySize() const {
  const auto array_list = ChannelArrays();
  if (array_list.empty()) {
    return 1;
  }

  uint64_t count = 1;
  for (const auto* array : array_list) {
    if (array != nullptr) {
      count *= array->NofArrayValues();
    }
  }
  return count;
}

void IChannel::SetCnComment(const CnComment &cn_comment) {
  if (IMetaData* meta_data = CreateMetaData();
      meta_data != nullptr ) {
    meta_data->XmlSnippet(cn_comment.ToXml());
  }
}

void IChannel::GetCnComment(CnComment &cn_comment) const {
  if (const IMetaData* meta_data = MetaData();
      meta_data != nullptr) {
    cn_comment.FromXml(meta_data->XmlSnippet());
  }
}

void IChannel::SetCnUnit(const CnUnit &unit) {
  // MDF 3 can only use the TX tag
  Unit(unit.Comment());
}

void IChannel::GetCnUnit(CnUnit& unit) const {
  unit.Comment(MdString(Unit()));
}

}  // end namespace mdf
