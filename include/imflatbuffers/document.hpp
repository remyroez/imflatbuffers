#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "imflatbuffers/error.hpp"

namespace imflatbuffers {

namespace detail {
struct DocumentAccess;
}

struct LoadOptions {
  // Whether the data buffer starts with a 32-bit size prefix. Never detected
  // automatically. rebuild() writes the same form.
  bool size_prefixed = false;
  // Reject a buffer whose identifier differs from the schema's. Has no effect
  // when the schema declares no 4-byte file_identifier.
  bool check_identifier = true;
};

struct Buffer {
  std::vector<std::uint8_t> bytes;
  bool size_prefixed = false;
};

enum class Presence { Absent, Present };

enum class FieldKind {
  Bool,
  Int,
  UInt,
  Float,
  Enum,
  String,
  Struct,
  Table,
  Vector,
  Unsupported
};

struct FieldView {
  std::string name;
  FieldKind kind = FieldKind::Unsupported;
  Presence presence = Presence::Absent;
  bool deprecated = false;
  bool required = false;
  // Schema default of a scalar or enum ("null" for an optional scalar). Empty
  // for string, struct, table, and vector.
  std::string default_text;
  // Current value of a present scalar, enum, or string, and "[n]" for a present
  // vector of n elements. Empty when absent, and for struct and table.
  std::string value_text;
};

struct DrawResult {
  bool edited = false;
};

// A FlatBuffer opened through its binary schema. Edits are kept in memory and
// written by building a new buffer; the input bytes are never modified.
//
// Paths join field names with '.' and index vectors with a decimal "[n]", as in
// "items[0].position.x". A name that exists in the schema is a valid path even
// below an absent table or struct: reads return the default, and writes make
// the absent ancestors present.
//
// No member throws. A failed call leaves the document unchanged. A moved-from
// document may only be destroyed or assigned to.
class Document {
 public:
  Document(Document&&) noexcept;
  Document& operator=(Document&&) noexcept;
  ~Document();
  Document(const Document&) = delete;
  Document& operator=(const Document&) = delete;

  static Result<Document> load(std::span<const std::uint8_t> schema_bfbs,
                               std::span<const std::uint8_t> data,
                               LoadOptions options);
  // Starts from a present root table whose fields are all absent.
  static Result<Document> create_empty(std::span<const std::uint8_t> schema_bfbs,
                                       LoadOptions options);

  const LoadOptions& options() const;
  bool dirty() const noexcept;
  // Discards edits made since load, create_empty, or the last successful
  // rebuild_and_commit.
  void revert();

  // Builds a new buffer without touching the baseline or the dirty flag. Fails
  // with RequiredField while a present table lacks a required field, and with
  // OutOfRange when load() could not read the result back: 2 GiB, 64 KiB inline
  // in one table, or 1,000,000 tables.
  Result<Buffer> rebuild() const;
  // Same, and on success the new bytes become the baseline and dirty clears.
  Result<Buffer> rebuild_and_commit();

  std::span<const std::uint8_t> schema_bytes() const;
  std::span<const std::uint8_t> baseline_bytes() const;

  Result<Presence> presence(std::string_view path) const;
  Result<void> clear(std::string_view path);
  Result<void> set_present(std::string_view path);

  Result<bool> get_bool(std::string_view path) const;
  Result<void> set_bool(std::string_view path, bool value);
  Result<std::int64_t> get_int(std::string_view path) const;
  Result<void> set_int(std::string_view path, std::int64_t value);
  Result<std::uint64_t> get_uint(std::string_view path) const;
  Result<void> set_uint(std::string_view path, std::uint64_t value);
  Result<double> get_real(std::string_view path) const;
  Result<void> set_real(std::string_view path, double value);
  Result<std::string> get_string(std::string_view path) const;
  Result<void> set_string(std::string_view path, std::string_view value);
  // A value that matches no enumerator is returned as decimal text.
  Result<std::string> get_enum_name(std::string_view path) const;
  Result<std::int64_t> get_enum_value(std::string_view path) const;
  Result<void> set_enum(std::string_view path, std::string_view enumerator_name);
  Result<std::vector<std::string>> enum_names(std::string_view path) const;

  Result<std::size_t> vector_size(std::string_view path) const;
  Result<void> vector_resize(std::string_view path, std::size_t size);
  Result<void> vector_erase(std::string_view path, std::size_t index);
  Result<void> vector_swap(std::string_view path, std::size_t a, std::size_t b);

  // Fields of a table or struct in declaration order. "" is the root table.
  Result<std::vector<FieldView>> fields(std::string_view object_path) const;

 private:
  struct Impl;
  friend struct detail::DocumentAccess;

  explicit Document(std::unique_ptr<Impl> impl) noexcept;

  std::unique_ptr<Impl> impl_;
};

}  // namespace imflatbuffers
