#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ImFlatBuffers {

inline constexpr std::uint32_t VersionMajor = 0;
inline constexpr std::uint32_t VersionMinor = 1;
inline constexpr std::uint32_t VersionPatch = 0;

inline constexpr std::string_view VersionString() noexcept { return "0.1.0"; }

enum ImFbErrorCode_ {
  ImFbErrorCode_Ok = 0,
  ImFbErrorCode_EmptyInput,
  ImFbErrorCode_InvalidSchema,
  ImFbErrorCode_InvalidBuffer,
  ImFbErrorCode_IdentifierMismatch,
  ImFbErrorCode_UnsupportedType,
  ImFbErrorCode_UnknownPath,
  ImFbErrorCode_TypeMismatch,
  ImFbErrorCode_OutOfRange,
  ImFbErrorCode_RequiredField,
  ImFbErrorCode_ReadOnly,
  ImFbErrorCode_DepthExceeded,
  ImFbErrorCode_NoImGuiContext,
  ImFbErrorCode_Internal,
};
using ImFbErrorCode = ImFbErrorCode_;

struct Error {
  ImFbErrorCode Code = ImFbErrorCode_Ok;
  std::string Detail;
};

// Either a value or an Error. Calling Value() on a failure is a contract
// violation: it prints a diagnostic and aborts instead of throwing.
template <typename T>
class Result {
 public:
  static Result Success(T value) {
    Result result;
    result.value_.emplace(std::move(value));
    return result;
  }
  static Result Failure(ImFlatBuffers::Error error) {
    Result result;
    result.error_ = std::move(error);
    return result;
  }

  explicit operator bool() const noexcept { return value_.has_value(); }

  T& Value() & {
    RequireValue();
    return *value_;
  }
  const T& Value() const& {
    RequireValue();
    return *value_;
  }
  // By value, so that `for (auto& x : f().Value())` does not dangle.
  T Value() && {
    RequireValue();
    return std::move(*value_);
  }

  // ImFbErrorCode_Ok with an empty Detail when the result is a success.
  const ImFlatBuffers::Error& Error() const { return error_; }

 private:
  Result() = default;

  void RequireValue() const noexcept {
    if (!value_.has_value()) {
      std::fputs("ImFlatBuffers: Result::Value() called on a failure\n", stderr);
      std::abort();
    }
  }

  std::optional<T> value_;
  ImFlatBuffers::Error error_;
};

template <>
class Result<void> {
 public:
  static Result Success() { return Result(true, ImFlatBuffers::Error{}); }
  static Result Failure(ImFlatBuffers::Error error) {
    return Result(false, std::move(error));
  }

  explicit operator bool() const noexcept { return ok_; }

  // ImFbErrorCode_Ok with an empty Detail when the result is a success.
  const ImFlatBuffers::Error& Error() const { return error_; }

 private:
  Result(bool ok, ImFlatBuffers::Error error) : ok_(ok), error_(std::move(error)) {}

  bool ok_;
  ImFlatBuffers::Error error_;
};

namespace detail {
struct DocumentAccess;
}

struct LoadOptions {
  // Whether the data buffer starts with a 32-bit size prefix. Never detected
  // automatically. Rebuild() writes the same form.
  bool SizePrefixed = false;
  // Reject a buffer whose identifier differs from the schema's. Has no effect
  // when the schema declares no 4-byte file_identifier.
  bool CheckIdentifier = true;
};

struct Buffer {
  std::vector<std::uint8_t> Bytes;
  bool SizePrefixed = false;
};

enum ImFbPresence_ {
  ImFbPresence_Absent = 0,
  ImFbPresence_Present,
};
using ImFbPresence = ImFbPresence_;

enum ImFbFieldKind_ {
  ImFbFieldKind_Bool = 0,
  ImFbFieldKind_Int,
  ImFbFieldKind_UInt,
  ImFbFieldKind_Float,
  ImFbFieldKind_Enum,
  ImFbFieldKind_String,
  ImFbFieldKind_Struct,
  ImFbFieldKind_Table,
  ImFbFieldKind_Vector,
  ImFbFieldKind_Unsupported,
};
using ImFbFieldKind = ImFbFieldKind_;

struct FieldView {
  std::string Name;
  ImFbFieldKind Kind = ImFbFieldKind_Unsupported;
  ImFbPresence Presence = ImFbPresence_Absent;
  bool Deprecated = false;
  bool Required = false;
  // Schema default of a scalar or enum ("null" for an optional scalar). Empty
  // for string, struct, table, and vector.
  std::string DefaultText;
  // Current value of a present scalar, enum, or string, and "[n]" for a present
  // vector of n elements. Empty when absent, and for struct and table.
  std::string ValueText;
};

struct DrawResult {
  // An edit was applied successfully. Independent of Document::IsDirty(): the
  // edit may have left the value as it was.
  bool Edited = false;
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

  static Result<Document> Load(std::span<const std::uint8_t> schema_bfbs,
                               std::span<const std::uint8_t> data,
                               LoadOptions options);
  // Starts from a present root table whose fields are all absent.
  static Result<Document> CreateEmpty(std::span<const std::uint8_t> schema_bfbs,
                                      LoadOptions options);

  const LoadOptions& Options() const;
  // Whether there are edits that Revert() would discard. A successful call that
  // changes nothing, such as setting the value a present field already has, does
  // not set this. Undoing an edit by hand does not clear it.
  bool IsDirty() const noexcept;
  // Discards edits made since Load, CreateEmpty, or the last successful
  // RebuildAndCommit.
  void Revert();

  // Builds a new buffer without touching the baseline or the dirty flag. Fails
  // with ImFbErrorCode_RequiredField while a present table lacks a required
  // field, and with ImFbErrorCode_OutOfRange when Load() could not read the
  // result back: 2 GiB, 64 KiB inline in one table, or 1,000,000 tables.
  Result<Buffer> Rebuild() const;
  // Same, and on success the new bytes become the baseline and dirty clears.
  Result<Buffer> RebuildAndCommit();

  std::span<const std::uint8_t> SchemaBytes() const;
  // The bytes of the last Load, CreateEmpty, or successful RebuildAndCommit.
  // Right after CreateEmpty() every root field is absent, so Load() rejects these
  // bytes if the root table has a (required) field. To save a document, use the
  // buffer returned by Rebuild() or RebuildAndCommit() instead.
  std::span<const std::uint8_t> BaselineBytes() const;

  Result<ImFbPresence> Presence(std::string_view path) const;
  Result<void> Clear(std::string_view path);
  Result<void> SetPresent(std::string_view path);

  // An absent optional scalar (`= null`) reads as zero; Presence() tells it apart.
  Result<bool> GetBool(std::string_view path) const;
  Result<void> SetBool(std::string_view path, bool value);
  Result<std::int64_t> GetInt(std::string_view path) const;
  Result<void> SetInt(std::string_view path, std::int64_t value);
  Result<std::uint64_t> GetUInt(std::string_view path) const;
  Result<void> SetUInt(std::string_view path, std::uint64_t value);
  Result<double> GetReal(std::string_view path) const;
  Result<void> SetReal(std::string_view path, double value);
  Result<std::string> GetString(std::string_view path) const;
  Result<void> SetString(std::string_view path, std::string_view value);
  // A value that matches no enumerator is returned as decimal text.
  Result<std::string> GetEnumName(std::string_view path) const;
  Result<std::int64_t> GetEnumValue(std::string_view path) const;
  Result<void> SetEnum(std::string_view path, std::string_view enumerator_name);
  Result<std::vector<std::string>> EnumNames(std::string_view path) const;

  Result<std::size_t> VectorSize(std::string_view path) const;
  Result<void> VectorResize(std::string_view path, std::size_t size);
  Result<void> VectorErase(std::string_view path, std::size_t index);
  Result<void> VectorSwap(std::string_view path, std::size_t a, std::size_t b);

  // Fields of a table or struct in declaration order. "" is the root table.
  Result<std::vector<FieldView>> Fields(std::string_view object_path) const;

 private:
  struct Impl;
  friend struct detail::DocumentAccess;

  explicit Document(std::unique_ptr<Impl> impl) noexcept;

  std::unique_ptr<Impl> impl_;
};

// Draws the field tree of `document` into the current ImGui window and applies
// edits through the Document setters. The caller owns the frame and the window:
// this function never calls NewFrame, Render, Begin, or End. Fails with
// ImFbErrorCode_NoImGuiContext when no ImGui context is current.
//
// A failed edit leaves the document as it was and is returned as the error. If
// another edit succeeded in the same call, that call returns Edited = true and
// the error comes from the next call that applies no edit.
Result<DrawResult> Draw(Document& document);

}  // namespace ImFlatBuffers
