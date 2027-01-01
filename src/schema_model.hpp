#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <flatbuffers/reflection.h>

#include "imflatbuffers/document.hpp"
#include "imflatbuffers/error.hpp"

namespace imflatbuffers::detail {

// Values are held in FlatBuffers wire format (little endian). std::string keeps
// scalars in its inline storage, so a scalar costs no allocation.
using Bytes = std::string;

// Tables on one path from the root, counting the root. Matches the default
// max_depth of the FlatBuffers verifier.
inline constexpr std::size_t max_nesting = 64;

// Tables in one buffer, a shared table counting once per reference. Also the
// verifier's default. Writing obeys it too, or the result could not be loaded.
inline constexpr std::size_t max_tables = 1000000;

// A vtable stores its own size, two bytes past its last field offset, in 16
// bits. FlatBufferBuilder wraps around silently beyond that.
inline constexpr std::size_t max_field_offset = 0xFFFF - sizeof(std::uint16_t);

struct ValueType {
  reflection::BaseType base = reflection::None;
  FieldKind kind = FieldKind::Unsupported;
  std::size_t index = 0;  // Into objects (Struct, Table) or enums (Enum).
  std::size_t size = 0;   // Bytes stored inline; an offset for String/Table/Vector.
  std::size_t align = 1;

  // Stored in place rather than behind an offset.
  bool is_inline() const {
    return kind != FieldKind::String && kind != FieldKind::Table && kind != FieldKind::Vector;
  }
};

struct FieldInfo {
  std::string name;
  std::uint16_t offset = 0;  // vtable offset in a table, byte offset in a struct.
  ValueType type;
  ValueType element;  // Only when type.kind is Vector.
  bool deprecated = false;
  bool required = false;
  bool optional_scalar = false;
  Bytes default_bytes;  // Only for scalars and enums.
};

struct ObjectInfo {
  std::string name;
  bool is_struct = false;
  std::size_t size = 0;
  std::size_t align = 1;
  std::vector<FieldInfo> fields;  // Declaration order.
};

struct EnumInfo {
  std::string name;
  std::vector<std::pair<std::string, std::int64_t>> values;
};

struct SchemaModel {
  std::vector<ObjectInfo> objects;
  std::vector<EnumInfo> enums;
  ValueType root;
  std::string identifier;  // Empty unless the schema declares four bytes.
};

// Compiles a schema that already passed VerifySchemaBuffer. That verifier only
// checks memory layout, so this also rejects indices, offsets, and sizes that
// would make flatbuffers::Verify or the codec misbehave.
Result<SchemaModel> compile_schema(const reflection::Schema& schema);

}  // namespace imflatbuffers::detail
