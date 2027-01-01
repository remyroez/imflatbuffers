#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "schema_model.hpp"

namespace imflatbuffers::detail {

// Editable copy of one value.
//   scalar, enum, struct             -> bytes: the inline representation
//   string                           -> bytes: the characters
//   vector of scalar, enum, struct   -> bytes: the packed elements
//   vector of string, table          -> children: one per element
//   table                            -> children: one per FieldInfo, in order
// Only a table field can be absent. An absent node is empty.
struct Node {
  bool present = false;
  Bytes bytes;
  std::vector<Node> children;
};

// A present value with nothing set: zero, empty, or a table of absent fields.
Node make_empty(const SchemaModel& model, const ValueType& type);

// The same for a table field, where a scalar starts from its schema default.
Node make_field(const SchemaModel& model, const FieldInfo& field);

std::size_t vector_count(const Node& vector, const ValueType& element);

// Checks untrusted bytes against the schema. Everything after this may read the
// buffer without bounds checks.
Result<void> verify_buffer(const reflection::Schema& schema, const SchemaModel& model,
                           std::span<const std::uint8_t> data, const LoadOptions& options);

// Requires bytes that passed verify_buffer or came from encode_buffer.
Node decode_buffer(const SchemaModel& model, std::span<const std::uint8_t> data,
                   bool size_prefixed);

// Path of the first required field that is absent from a present table, or "".
std::string find_missing_required(const SchemaModel& model, const Node& root);

// Serializes the tree with a fresh FlatBufferBuilder. Fails with OutOfRange
// when the result would exceed a size or table count that verify_buffer accepts.
Result<std::vector<std::uint8_t>> encode_buffer(const SchemaModel& model, const Node& root,
                                                bool size_prefixed);

}  // namespace imflatbuffers::detail
