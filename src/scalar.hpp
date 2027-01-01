#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>

#include <flatbuffers/reflection.h>

#include "schema_model.hpp"

namespace imflatbuffers::detail {

// Unaligned wire-format access.
template <typename T>
T load_scalar(const char* source) {
  T value;
  std::memcpy(&value, source, sizeof(T));
  return flatbuffers::EndianScalar(value);
}

template <typename T>
Bytes store_scalar(T value) {
  const T wire = flatbuffers::EndianScalar(value);
  Bytes bytes(sizeof(T), '\0');
  std::memcpy(bytes.data(), &wire, sizeof(T));
  return bytes;
}

// Calls visitor.operator()<T>() with the wire type of a scalar base type.
template <typename Visitor>
decltype(auto) visit_scalar(reflection::BaseType base, Visitor&& visitor) {
  switch (base) {
    case reflection::Byte:
      return visitor.template operator()<std::int8_t>();
    case reflection::Short:
      return visitor.template operator()<std::int16_t>();
    case reflection::UShort:
      return visitor.template operator()<std::uint16_t>();
    case reflection::Int:
      return visitor.template operator()<std::int32_t>();
    case reflection::UInt:
      return visitor.template operator()<std::uint32_t>();
    case reflection::Long:
      return visitor.template operator()<std::int64_t>();
    case reflection::ULong:
      return visitor.template operator()<std::uint64_t>();
    case reflection::Float:
      return visitor.template operator()<float>();
    case reflection::Double:
      return visitor.template operator()<double>();
    default:  // Bool and UByte; compile_schema admits no other scalar.
      return visitor.template operator()<std::uint8_t>();
  }
}

// Converting a finite double outside float's range is undefined.
inline bool fits_float(double value) {
  return !std::isfinite(value) ||
         std::fabs(value) <= static_cast<double>(std::numeric_limits<float>::max());
}

// Display text of a Bool, Int, UInt, Float, or Enum value.
std::string format_scalar(const SchemaModel& model, const ValueType& type, const char* source);

// Value of an integer or enum as 64 bits. An unsigned value above INT64_MAX
// wraps, as enumerator values do in the reflection schema.
inline std::int64_t load_integer(const ValueType& type, const char* source) {
  return visit_scalar(type.base, [&]<typename T>() {
    return static_cast<std::int64_t>(load_scalar<T>(source));
  });
}

}  // namespace imflatbuffers::detail
