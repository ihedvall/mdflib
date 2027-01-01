/*
 * Copyright 2021 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
#include "cc3block.h"

#include <limits>
#include <locale>
#include <sstream>
#include <string_view>

#include "mdf/mdfhelper.h"
#include "tx3block.h"

namespace {

// The default text of a text range table may hold a linear conversion,
// for example {LINEAR_CONV "0.4*{X}-204"}. Returns false if the text
// is something else.
bool ReadLinearDefault(const std::string& text, double& factor,
                       double& offset) {
  constexpr std::string_view kStart = "{LINEAR_CONV \"";
  constexpr std::string_view kEnd = "\"}";
  if (text.size() < kStart.size() + kEnd.size() ||
      text.compare(0, kStart.size(), kStart) != 0 ||
      text.compare(text.size() - kEnd.size(), kEnd.size(), kEnd) != 0) {
    return false;
  }
  std::istringstream formula(text.substr(
      kStart.size(), text.size() - kStart.size() - kEnd.size()));
  formula.imbue(std::locale::classic());
  std::string x;
  if (!(formula >> factor) || !std::getline(formula, x, '}') ||
      formula.eof() || x != "*{X") {
    return false;
  }
  offset = 0.0;
  const auto sign = formula.peek();
  if (sign == std::char_traits<char>::eof()) {
    return true;
  }
  return (sign == '+' || sign == '-') && (formula >> offset) && formula.eof();
}

std::string MakeConversionTypeString(uint16_t type) {
  switch (type) {
    case 0:
      return "Linear";
    case 1:
      return "Tabular Interpolation";
    case 2:
      return "Tabular";
    case 6:
      return "Polynomial";
    case 7:
      return "Exponential";
    case 8:
      return "Logarithmic";
    case 9:
      return "Rational";
    case 10:
      return "Formula";
    case 11:
      return "Text Table";
    case 12:
      return "Text Range Table";
    case 132:
      return "Date";
    case 133:
      return "Time";
    case 0xFFFF:
      return "No Conversion";

    default:
      break;
  }
  return "Unknown";
}

}  // namespace
namespace mdf::detail {

int64_t Cc3Block::Index() const { return FilePosition(); }

bool Cc3Block::IsUnitValid() const { return true; }

std::string Cc3Block::Unit() const { return unit_; }

void Cc3Block::Unit(const std::string &unit) { unit_ = unit; }

void Cc3Block::Type(ConversionType type) {
  switch (type) {
    case ConversionType::Linear:
      conversion_type_ = 0;
      break;

    case ConversionType::ValueToValueInterpolation:
      conversion_type_ = 1;
      break;

    case ConversionType::ValueToValue:
      conversion_type_ = 2;
      break;

    case ConversionType::Polynomial:
      conversion_type_ = 6;
      break;

    case ConversionType::Exponential:
      conversion_type_ = 7;
      break;

    case ConversionType::Logarithmic:
      conversion_type_ = 8;
      break;

    case ConversionType::Rational:
      conversion_type_ = 9;
      break;

    case ConversionType::Algebraic:
      conversion_type_ = 10;
      break;

    case ConversionType::ValueToText:
      conversion_type_ = 11;
      break;

    case ConversionType::ValueRangeToText:
      conversion_type_ = 12;
      break;

    case ConversionType::DateConversion:
      conversion_type_ = 132;
      break;

    case ConversionType::TimeConversion:
      conversion_type_ = 133;
      break;

    case ConversionType::NoConversion:
    default:
      conversion_type_ = 0xFFFF;
      break;
  }
}

ConversionType Cc3Block::Type() const {
  switch (conversion_type_) {
    case 0:
      return ConversionType::Linear;
    case 1:
      return ConversionType::ValueToValueInterpolation;
    case 2:
      return ConversionType::ValueToValue;
    case 6:
      return ConversionType::Polynomial;
    case 7:
      return ConversionType::Exponential;
    case 8:
      return ConversionType::Logarithmic;
    case 9:
      return ConversionType::Rational;
    case 10:
      return ConversionType::Algebraic;
    case 11:
      return ConversionType::ValueToText;
    case 12:
      return ConversionType::ValueRangeToText;
    case 132:
      return ConversionType::DateConversion;
    case 133:
      return ConversionType::TimeConversion;

    case 65535:
    default:
      break;
  }
  return ConversionType::NoConversion;
}

bool Cc3Block::IsDecimalUsed() const { return false; }

uint8_t Cc3Block::Decimals() const {
  auto max = static_cast<uint8_t>(std::numeric_limits<double>::max_digits10);
  return max;
}

void Cc3Block::GetBlockProperty(BlockPropertyList &dest) const {
  MdfBlock::GetBlockProperty(dest);

  dest.emplace_back("Information", "", "", BlockItemType::HeaderItem);
  dest.emplace_back("Range Valid", range_valid_ ? "True" : "False");
  dest.emplace_back("Range Min", MdfHelper::FormatDouble(min_, 6));
  dest.emplace_back("Range Max", MdfHelper::FormatDouble(max_, 6));
  dest.emplace_back("Unit", unit_);

  dest.emplace_back("Conversion Type", std::to_string(conversion_type_),
                    MakeConversionTypeString(conversion_type_));
  dest.emplace_back("Nof Values", std::to_string(nof_values_));
  if (!formula_.empty()) {
    dest.emplace_back("Formula", formula_);
  }
  for (const auto& par : value_list_) {
    dest.emplace_back("Parameter",
                      MdfHelper::FormatDouble(std::get<double>(par), 6));
  }
  for (const auto &conv : text_conversion_list_) {
    dest.emplace_back("Parameter", MdfHelper::FormatDouble(conv.value, 6));
    dest.emplace_back("Text", conv.text);
  }
  for (const auto &range : text_range_conversion_list_) {
    dest.emplace_back("Lower", MdfHelper::FormatDouble(range.lower, 6));
    dest.emplace_back("Upper", MdfHelper::FormatDouble(range.upper, 6));
    dest.emplace_back("Text", range.text);
  }
}

uint64_t Cc3Block::Read(std::streambuf& buffer) {
  uint64_t bytes = ReadHeader3(buffer);
  bytes += ReadBool(buffer, range_valid_);
  bytes += ReadNumber(buffer, min_);
  bytes += ReadNumber(buffer, max_);
  bytes += ReadText3(buffer, unit_, 20);
  bytes += ReadNumber(buffer, conversion_type_);
  if (bytes < block_size_) {
    bytes += ReadNumber(buffer, nof_values_);
  }

  value_list_.clear();
  value_list_.shrink_to_fit();

  formula_.clear();
  text_conversion_list_.clear();
  text_conversion_list_.shrink_to_fit();

  text_range_conversion_list_.clear();
  text_range_conversion_list_.shrink_to_fit();

  if (nof_values_ > 0) {
    switch (conversion_type_) {
      case 0:  // Parametric
      case 6:  // Polynomial
      case 7:  // Exponential
      case 8:  // Logarithmic
      case 9:  // Rational
        for (uint16_t par = 0; par < nof_values_; ++par) {
          double temp = 0;
          bytes += ReadNumber(buffer, temp);
          value_list_.emplace_back(temp);
        }
        break;

      case 1:  // Tabular interpolation
      case 2:  // Tabular
        for (uint16_t par = 0; par < nof_values_; ++par) {
          double temp1 = 0;
          bytes += ReadNumber(buffer, temp1);
          value_list_.emplace_back(temp1);
          double temp2 = 0;
          bytes += ReadNumber(buffer, temp2);
          value_list_.emplace_back(temp2);
        }
        break;

      case 10:  // Text formula
        bytes += ReadStr(buffer, formula_, nof_values_);
        break;

      case 11:  // Text Table
        for (uint16_t par = 0; par < nof_values_; ++par) {
          TextConversion cc;
          bytes += ReadNumber(buffer, cc.value);
          bytes += ReadText3(buffer, cc.text, 32);
          text_conversion_list_.emplace_back(cc);
        }
        break;

      case 12:  // Text Range Table
        for (uint16_t par = 0; par < nof_values_; ++par) {
          TextRangeConversion cc;
          bytes += ReadNumber(buffer, cc.lower);
          bytes += ReadNumber(buffer, cc.upper);
          bytes += ReadNumber(buffer, cc.link_text);
          text_range_conversion_list_.emplace_back(cc);
        }
        break;

      case 132:    // Date
      case 133:    // Time
      case 65535:  // 1:1 conversion (used to set unit to a CN block)
      default:
        break;
    }
  }
  for (TextRangeConversion &conv : text_range_conversion_list_) {
    if (conv.link_text > 0) {
      Tx3Block temp;
      temp.Init(*this);
      SetFilePosition(buffer, conv.link_text);
      temp.Read(buffer);
      conv.text = temp.Text();
    }
  }
  linear_default_ = !text_range_conversion_list_.empty() &&
                    ReadLinearDefault(text_range_conversion_list_[0].text,
                                      linear_factor_, linear_offset_);
  return bytes;
}

uint64_t Cc3Block::Write(std::streambuf& buffer) {
  const bool update =
      FilePosition() > 0;  // Write or update the values inside the block
  if (update) {
    return block_size_;
  }
  // If text range conversion is in use, save the TX blocks first before writing
  // the links to them.
  for (auto &range : text_range_conversion_list_) {
    uint32_t link = 0;
    if (!range.text.empty()) {
      Tx3Block temp(range.text);
      temp.Init(*this);
      temp.Write(buffer);
      link = static_cast<uint32_t>(temp.FilePosition());
    }
    range.link_text = link;
  }
  block_type_ = "CC";
  block_size_ = (2 + 2) + 2 + 2 * 8 + 20 + 2 +
                2;  // Will be updated at the end of the block write
  link_list_.clear();
  link_list_.shrink_to_fit();

  uint64_t bytes = MdfBlock::Write(buffer);
  bytes += WriteBool(buffer, range_valid_);
  bytes += WriteNumber(buffer, min_);
  bytes += WriteNumber(buffer, max_);
  bytes += WriteStr(buffer, unit_, 20);
  bytes += WriteNumber(buffer, conversion_type_);

  switch (conversion_type_) {
    case 0:  // Parametric
    case 6:  // Polynomial
    case 7:  // Exponential
    case 8:  // Logarithmic
    case 9:  // Rational
      nof_values_ = static_cast<uint16_t>(value_list_.size());
      bytes += WriteNumber(buffer, nof_values_);
      for (auto par : value_list_) {
        bytes += WriteNumber(buffer, std::get<double>(par));
      }
      break;

    case 1:  // Tabular interpolation
    case 2:  // Tabular
      nof_values_ = static_cast<uint16_t>(value_list_.size() / 2);
      bytes += WriteNumber(buffer, nof_values_);
      for (auto par : value_list_) {
        bytes += WriteNumber(buffer, std::get<double>(par));
      }
      break;

    case 10:  // Text formula
      nof_values_ = static_cast<uint16_t>(formula_.size());
      bytes += WriteNumber(buffer, nof_values_);
      bytes += WriteStr(buffer, formula_, formula_.size());
      break;

    case 11:  // Text Table
      nof_values_ = static_cast<uint16_t>(text_conversion_list_.size());
      bytes += WriteNumber(buffer, nof_values_);
      for (const auto &conv : text_conversion_list_) {
        bytes += WriteNumber(buffer, conv.value);
        bytes += WriteStr(buffer, conv.text, 32);
      }
      break;

    case 12:  // Text Range Table
      nof_values_ = static_cast<uint16_t>(text_range_conversion_list_.size());
      bytes += WriteNumber(buffer, nof_values_);
      for (const auto &conv : text_range_conversion_list_) {
        bytes += WriteNumber(buffer, conv.lower);
        bytes += WriteNumber(buffer, conv.upper);
        bytes += WriteNumber(buffer, conv.link_text);
      }
      break;

    case 132:    // Date
    case 133:    // Time
    case 65535:  // 1:1 conversion (used to set unit to a CN block)
    default:
      nof_values_ = 0;
      bytes += WriteNumber(buffer, nof_values_);
      break;
  }
  UpdateBlockSize(buffer, bytes);
  return bytes;
}

void Cc3Block::CopyFrom(const IChannelConversion &source) {
  IChannelConversion::CopyFrom(source);

  const auto* source_cc = dynamic_cast<const Cc3Block*>(&source);
  if (source_cc == nullptr) {
    return;
  }
  range_valid_ = source_cc->range_valid_;
  min_ = source_cc->min_;
  max_ = source_cc->max_;
  unit_ = source_cc->unit_;
  conversion_type_ = source_cc->conversion_type_;
  linear_default_ = source_cc->linear_default_;
  linear_factor_ = source_cc->linear_factor_;
  linear_offset_ = source_cc->linear_offset_;
}

bool Cc3Block::ConvertValueToText(double channel_value,
                                  std::string &eng_value) const {
  for (const auto &conv : text_conversion_list_) {
    if (channel_value == conv.value) {
      eng_value = conv.text;
      return true;
    }
  }
  return false;
}

const TextRangeConversion *Cc3Block::FindRange(double channel_value) const {
  for (size_t index = 1; index < text_range_conversion_list_.size(); ++index) {
    const auto &range = text_range_conversion_list_[index];
    const double key_min = range.lower;
    const double key_max = range.upper;
    if (IsChannelInteger() && channel_value >= key_min &&
        channel_value <= key_max) {
      return &range;
    }

    if (IsChannelFloat() && channel_value >= key_min &&
        channel_value < key_max) {
      return &range;
    }
  }
  return nullptr;
}

bool Cc3Block::ConvertValueRangeToText(double channel_value,
                                       std::string &eng_value) const {
  if (text_range_conversion_list_.empty()) {
    return false;
  }
  const auto *range = FindRange(channel_value);
  if (range != nullptr) {
    eng_value = range->text;
  } else if (linear_default_) {
    eng_value = MdfHelper::FormatDouble(
        linear_factor_ * channel_value + linear_offset_, 6);
  } else {
    eng_value = text_range_conversion_list_[0].text;
  }
  return true;
}

bool Cc3Block::ConvertValueRangeToNumber(double channel_value,
                                         double &eng_value) const {
  if (!linear_default_ || FindRange(channel_value) != nullptr) {
    return false;
  }
  eng_value = linear_factor_ * channel_value + linear_offset_;
  return true;
}

}  // namespace mdf::detail
