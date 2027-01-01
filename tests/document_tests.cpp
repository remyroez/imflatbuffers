#include "imflatbuffers.h"

#include <flatbuffers/flatbuffers.h>
#include <flatbuffers/reflection.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using namespace ImFlatBuffers;
using Bytes = std::vector<std::uint8_t>;

std::filesystem::path schema_dir;

Bytes schema(std::string_view name) {
  const auto path = schema_dir / (std::string(name) + ".bfbs");
  std::ifstream stream(path, std::ios::binary);
  if (!stream) throw std::runtime_error("Cannot read " + path.string());
  return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

[[noreturn]] void fail(int line, std::string message) {
  throw std::runtime_error("line " + std::to_string(line) + ": " + message);
}

template <typename T>
T require(Result<T> result, const char* expression, int line) {
  if (!result) fail(line, std::string(expression) + " failed: " + result.Error().Detail);
  if constexpr (!std::is_void_v<T>) return std::move(result).Value();
}

template <typename T>
void expect_error(const Result<T>& result, ImFbErrorCode code, const char* expression, int line) {
  if (result) fail(line, std::string(expression) + " unexpectedly succeeded");
  if (result.Error().Code != code) {
    fail(line, std::string(expression) + " returned " +
                   std::to_string(static_cast<int>(result.Error().Code)) + " (" +
                   result.Error().Detail + "), expected " + std::to_string(static_cast<int>(code)));
  }
}

#define CHECK(expr) do { if (!(expr)) fail(__LINE__, #expr); } while (false)
#define OK(expr) require((expr), #expr, __LINE__)
#define EXPECT_ERROR(expr, code) expect_error((expr), ImFbErrorCode_##code, #expr, __LINE__)

Document empty(std::string_view name, LoadOptions options = {}) {
  auto doc = OK(Document::CreateEmpty(schema(name), options));
  CHECK(!doc.IsDirty());
  return doc;
}

Document roundtrip(const Document& doc) {
  const auto buffer = OK(doc.Rebuild());
  CHECK(buffer.SizePrefixed == doc.Options().SizePrefixed);
  auto loaded = OK(Document::Load(doc.SchemaBytes(), buffer.Bytes, doc.Options()));
  CHECK(!loaded.IsDirty());
  CHECK(std::ranges::equal(loaded.BaselineBytes(), buffer.Bytes));
  return loaded;
}

Document demo(LoadOptions options = {}) {
  auto doc = empty("demo", options);
  OK(doc.SetString("title", "Demo"));
  OK(doc.SetUInt("revision", 1));
  OK(doc.VectorResize("items", 1));
  OK(doc.SetUInt("items[0].id", 1));
  OK(doc.SetString("items[0].name", "Item"));
  OK(doc.SetEnum("items[0].kind", "Tool"));
  OK(doc.SetBool("items[0].enabled", true));
  OK(doc.SetInt("items[0].quantity", 1));
  OK(doc.SetPresent("items[0].position"));
  OK(doc.VectorResize("items[0].tags", 1));
  OK(doc.SetString("items[0].tags[0]", "demo"));
  CHECK(doc.IsDirty());
  return doc;
}

void demo_roundtrip() {
  auto doc = demo();
  const auto buffer = OK(doc.RebuildAndCommit());
  CHECK(!doc.IsDirty());
  CHECK(std::ranges::equal(doc.BaselineBytes(), buffer.Bytes));
  CHECK(!buffer.SizePrefixed);
  CHECK(buffer.Bytes.size() >= 8);
  CHECK(flatbuffers::BufferHasIdentifier(buffer.Bytes.data(), "IMFB"));

  const auto loaded = OK(Document::Load(schema("demo"), buffer.Bytes, {}));
  CHECK(!loaded.Options().SizePrefixed);
  CHECK(!loaded.IsDirty());
  CHECK(OK(loaded.GetString("title")) == "Demo");
  CHECK(OK(loaded.GetUInt("revision")) == 1);
  CHECK(OK(loaded.VectorSize("items")) == 1);
  CHECK(OK(loaded.GetUInt("items[0].id")) == 1);
  CHECK(OK(loaded.GetString("items[0].name")) == "Item");
  CHECK(OK(loaded.GetEnumName("items[0].kind")) == "Tool");
  CHECK(OK(loaded.Presence("items[0].enabled")) == ImFbPresence_Present);
  CHECK(OK(loaded.GetBool("items[0].enabled")));
  CHECK(OK(loaded.Presence("items[0].quantity")) == ImFbPresence_Present);
  CHECK(OK(loaded.GetInt("items[0].quantity")) == 1);
  CHECK(OK(loaded.Presence("items[0].score")) == ImFbPresence_Absent);
  CHECK(OK(loaded.Presence("items[0].position")) == ImFbPresence_Present);
  CHECK(OK(loaded.GetReal("items[0].position.x")) == 0);
  CHECK(OK(loaded.GetReal("items[0].position.y")) == 0);
  CHECK(OK(loaded.VectorSize("items[0].tags")) == 1);
  CHECK(OK(loaded.GetString("items[0].tags[0]")) == "demo");
  CHECK(OK(loaded.Presence("items[0].children")) == ImFbPresence_Absent);
}

void demo_nested() {
  auto doc = demo();
  OK(doc.VectorResize("items[0].children", 2));
  OK(doc.SetUInt("items[0].children[0].id", 7));
  OK(doc.SetString("items[0].children[1].name", "child"));
  OK(doc.VectorSwap("items[0].children", 0, 1));
  auto loaded = roundtrip(doc);
  CHECK(OK(loaded.VectorSize("items[0].children")) == 2);
  CHECK(OK(loaded.GetString("items[0].children[0].name")) == "child");
  CHECK(OK(loaded.GetUInt("items[0].children[1].id")) == 7);
  CHECK(OK(loaded.GetUInt("items[0].id")) == 1);
  OK(loaded.VectorErase("items[0].children", 0));
  const auto edited = roundtrip(loaded);
  CHECK(OK(edited.VectorSize("items[0].children")) == 1);
  CHECK(OK(edited.GetUInt("items[0].children[0].id")) == 7);
}

void absent_versus_present_default() {
  auto doc = empty("coverage");
  CHECK(OK(doc.Presence("i32")) == ImFbPresence_Absent);
  CHECK(OK(doc.GetInt("i32")) == -17);
  OK(doc.SetInt("i32", -17));
  OK(doc.SetReal("f32", 1.5));
  OK(doc.SetEnum("mode", "Low"));
  auto loaded = roundtrip(doc);
  for (auto field : {"i32", "f32", "mode"}) CHECK(OK(loaded.Presence(field)) == ImFbPresence_Present);
  CHECK(OK(loaded.GetInt("i32")) == -17);
  CHECK(OK(loaded.GetReal("f32")) == 1.5);
  CHECK(OK(loaded.GetEnumValue("mode")) == -5);
  OK(loaded.Clear("i32"));
  const auto cleared = roundtrip(loaded);
  CHECK(OK(cleared.Presence("i32")) == ImFbPresence_Absent);
  CHECK(OK(cleared.GetInt("i32")) == -17);
}

void empty_string_and_vector() {
  auto doc = empty("coverage");
  OK(doc.SetString("title", ""));
  OK(doc.VectorResize("tags", 0));
  OK(doc.SetPresent("next"));
  const auto loaded = roundtrip(doc);
  CHECK(OK(loaded.GetString("title")).empty());
  CHECK(OK(loaded.GetString("next.title")).empty());
  CHECK(OK(loaded.VectorSize("tags")) == 0);
  CHECK(OK(loaded.VectorSize("next.tags")) == 0);
  CHECK(OK(loaded.Presence("title")) == ImFbPresence_Present);
  CHECK(OK(loaded.Presence("tags")) == ImFbPresence_Present);
  CHECK(OK(loaded.Presence("next.title")) == ImFbPresence_Absent);
  CHECK(OK(loaded.Presence("next.tags")) == ImFbPresence_Absent);
}

void scalar_widths() {
  auto doc = empty("coverage");
  OK(doc.SetBool("flag", false));
  OK(doc.SetInt("i8", INT8_MIN));
  OK(doc.SetUInt("u8", UINT8_MAX));
  OK(doc.SetInt("i16", INT16_MAX));
  OK(doc.SetUInt("u16", UINT16_MAX));
  OK(doc.SetInt("i32", INT32_MIN));
  OK(doc.SetUInt("u32", UINT32_MAX));
  OK(doc.SetInt("i64", INT64_MIN));
  OK(doc.SetUInt("u64", UINT64_MAX));
  OK(doc.SetReal("f32", -0.125));
  OK(doc.SetReal("f64", 1.0 + 0x1p-40));
  auto loaded = roundtrip(doc);
  CHECK(!OK(loaded.GetBool("flag")));
  CHECK(OK(loaded.GetInt("i8")) == INT8_MIN);
  CHECK(OK(loaded.GetUInt("u8")) == UINT8_MAX);
  CHECK(OK(loaded.GetInt("i16")) == INT16_MAX);
  CHECK(OK(loaded.GetUInt("u16")) == UINT16_MAX);
  CHECK(OK(loaded.GetInt("i32")) == INT32_MIN);
  CHECK(OK(loaded.GetUInt("u32")) == UINT32_MAX);
  CHECK(OK(loaded.GetInt("i64")) == INT64_MIN);
  CHECK(OK(loaded.GetUInt("u64")) == UINT64_MAX);
  CHECK(OK(loaded.GetReal("f32")) == -0.125);
  CHECK(OK(loaded.GetReal("f64")) == 1.0 + 0x1p-40);

  const auto before = OK(loaded.Rebuild());
  EXPECT_ERROR(loaded.SetInt("i8", -129), OutOfRange);
  EXPECT_ERROR(loaded.SetInt("i8", 128), OutOfRange);
  EXPECT_ERROR(loaded.SetUInt("u8", 256), OutOfRange);
  EXPECT_ERROR(loaded.SetInt("i16", -32769), OutOfRange);
  EXPECT_ERROR(loaded.SetInt("i16", 32768), OutOfRange);
  EXPECT_ERROR(loaded.SetUInt("u16", 65536), OutOfRange);
  EXPECT_ERROR(loaded.SetInt("i32", -2147483649LL), OutOfRange);
  EXPECT_ERROR(loaded.SetInt("i32", 2147483648LL), OutOfRange);
  EXPECT_ERROR(loaded.SetUInt("u32", 4294967296ULL), OutOfRange);
  EXPECT_ERROR(loaded.SetInt("u64", 1), TypeMismatch);
  EXPECT_ERROR(loaded.SetUInt("i64", 1), TypeMismatch);
  EXPECT_ERROR(loaded.SetInt("f32", 1), TypeMismatch);
  CHECK(!loaded.IsDirty());
  CHECK(OK(loaded.Rebuild()).Bytes == before.Bytes);
}

void enum_by_name() {
  auto doc = empty("coverage");
  CHECK(OK(doc.GetEnumName("mode")) == "Low");
  const std::vector<std::string> names{"Low", "Normal", "High"};
  CHECK(OK(doc.EnumNames("mode")) == names);
  OK(doc.SetEnum("mode", "High"));
  auto loaded = roundtrip(doc);
  CHECK(OK(loaded.GetEnumName("mode")) == "High");
  EXPECT_ERROR(loaded.SetEnum("mode", "Unknown"), TypeMismatch);
  CHECK(!loaded.IsDirty());
  CHECK(OK(loaded.GetEnumValue("mode")) == 300);
}

void struct_presence() {
  auto doc = demo();
  OK(doc.SetReal("items[0].position.x", -1.5));
  OK(doc.SetReal("items[0].position.y", 2.75));
  auto loaded = roundtrip(doc);
  EXPECT_ERROR(loaded.Clear("items[0].position.x"), TypeMismatch);
  CHECK(!loaded.IsDirty());
  CHECK(OK(loaded.GetReal("items[0].position.x")) == -1.5);
  CHECK(OK(loaded.GetReal("items[0].position.y")) == 2.75);
  OK(loaded.Clear("items[0].position"));
  auto cleared = roundtrip(loaded);
  CHECK(OK(cleared.Presence("items[0].position")) == ImFbPresence_Absent);
  OK(cleared.SetReal("items[0].position.y", 3));
  CHECK(OK(cleared.Presence("items[0].position")) == ImFbPresence_Present);
  CHECK(OK(cleared.GetReal("items[0].position.x")) == 0);
}

void deprecated_readonly() {
  auto legacy = empty("legacy");
  OK(legacy.SetInt("number", -73));
  OK(legacy.VectorResize("labels", 2));
  OK(legacy.SetString("labels[0]", "first"));
  OK(legacy.SetString("labels[1]", "second"));
  const auto input = OK(legacy.Rebuild());
  auto doc = OK(Document::Load(schema("current"), input.Bytes, {}));
  const auto fields = OK(doc.Fields(""));
  CHECK(fields.size() == 4);
  CHECK(fields[1].Name == "number" && fields[1].Deprecated);
  CHECK(fields[1].ValueText == "-73" && fields[1].Presence == ImFbPresence_Present);
  EXPECT_ERROR(doc.SetInt("number", 0), ReadOnly);
  EXPECT_ERROR(doc.Clear("number"), ReadOnly);
  EXPECT_ERROR(doc.SetPresent("unused"), ReadOnly);
  EXPECT_ERROR(doc.VectorResize("labels", 0), ReadOnly);
  EXPECT_ERROR(doc.VectorSwap("labels", 0, 1), ReadOnly);
  EXPECT_ERROR(doc.VectorErase("labels", 0), ReadOnly);
  EXPECT_ERROR(doc.SetString("labels[1]", "changed"), ReadOnly);
  CHECK(!doc.IsDirty());
  CHECK(OK(doc.GetInt("number")) == -73);
  CHECK(OK(doc.Presence("unused")) == ImFbPresence_Absent);
  OK(doc.SetUInt("revision", 2));
  const auto output = OK(doc.Rebuild());
  for (auto name : {"current", "legacy"}) {
    const auto loaded = OK(Document::Load(schema(name), output.Bytes, {}));
    CHECK(OK(loaded.GetUInt("revision")) == 2);
    CHECK(OK(loaded.Presence("number")) == ImFbPresence_Present);
    CHECK(OK(loaded.GetInt("number")) == -73);
    CHECK(OK(loaded.VectorSize("labels")) == 2);
    CHECK(OK(loaded.GetString("labels[0]")) == "first");
    CHECK(OK(loaded.GetString("labels[1]")) == "second");
    CHECK(OK(loaded.Presence("unused")) == ImFbPresence_Absent);
  }
}

void required_clear() {
  auto doc = empty("coverage");
  OK(doc.SetString("label.text", "kept"));
  const auto baseline = OK(doc.RebuildAndCommit());
  const auto fields = OK(doc.Fields("label"));
  CHECK(fields.size() == 1 && fields[0].Required);
  EXPECT_ERROR(doc.Clear("label.text"), RequiredField);
  CHECK(!doc.IsDirty());
  CHECK(OK(doc.GetString("label.text")) == "kept");

  OK(doc.VectorResize("labels", 1));
  EXPECT_ERROR(doc.Rebuild(), RequiredField);
  EXPECT_ERROR(doc.RebuildAndCommit(), RequiredField);
  CHECK(doc.IsDirty());
  CHECK(std::ranges::equal(doc.BaselineBytes(), baseline.Bytes));
  CHECK(OK(doc.VectorSize("labels")) == 1);
  OK(doc.SetString("labels[0].text", "added"));
  const auto loaded = roundtrip(doc);
  CHECK(OK(loaded.GetString("labels[0].text")) == "added");
  CHECK(OK(loaded.GetString("label.text")) == "kept");
}

void size_prefix() {
  const LoadOptions prefixed{.SizePrefixed = true};
  const auto bfbs = schema("demo");
  auto buffer = OK(demo(prefixed).Rebuild());
  CHECK(buffer.SizePrefixed);
  CHECK(buffer.Bytes.size() >= 12);
  CHECK(flatbuffers::GetPrefixedSize(buffer.Bytes.data()) == buffer.Bytes.size() - 4);
  CHECK(flatbuffers::BufferHasIdentifier(buffer.Bytes.data(), "IMFB", true));
  const auto loaded = OK(Document::Load(bfbs, buffer.Bytes, prefixed));
  CHECK(loaded.Options().SizePrefixed);
  CHECK(OK(loaded.GetString("items[0].tags[0]")) == "demo");
  CHECK(OK(loaded.Rebuild()).SizePrefixed);
  EXPECT_ERROR(Document::Load(bfbs, buffer.Bytes, {}), InvalidBuffer);
  buffer.Bytes[0] ^= 1;
  EXPECT_ERROR(Document::Load(bfbs, buffer.Bytes, prefixed), InvalidBuffer);
  const auto plain = OK(demo().Rebuild());
  EXPECT_ERROR(Document::Load(bfbs, plain.Bytes, prefixed), InvalidBuffer);
}

void identifier_mismatch() {
  const auto bfbs = schema("coverage");
  auto doc = empty("coverage");
  OK(doc.SetString("title", "test"));
  auto buffer = OK(doc.Rebuild());
  CHECK(buffer.Bytes.size() >= 8);
  CHECK(flatbuffers::BufferHasIdentifier(buffer.Bytes.data(), "COVR"));
  buffer.Bytes[4] = 'X';
  EXPECT_ERROR(Document::Load(bfbs, buffer.Bytes, {}), IdentifierMismatch);
  const auto loaded = OK(Document::Load(bfbs, buffer.Bytes, {.CheckIdentifier = false}));
  CHECK(OK(loaded.GetString("title")) == "test");
  const auto rebuilt = OK(loaded.Rebuild());
  CHECK(rebuilt.Bytes.size() >= 8);
  CHECK(flatbuffers::BufferHasIdentifier(rebuilt.Bytes.data(), "COVR"));
}

void truncated_buffer() {
  const auto bfbs = schema("demo");
  auto buffer = OK(demo().Rebuild());
  buffer.Bytes.resize(buffer.Bytes.size() / 2);
  EXPECT_ERROR(Document::Load(bfbs, buffer.Bytes, {}), InvalidBuffer);
  buffer.Bytes.resize(3);
  EXPECT_ERROR(Document::Load(bfbs, buffer.Bytes, {}), InvalidBuffer);
}

void bad_offset() {
  const auto bfbs = schema("demo");
  auto buffer = OK(demo().Rebuild());
  CHECK(buffer.Bytes.size() >= 8);
  flatbuffers::WriteScalar<flatbuffers::uoffset_t>(buffer.Bytes.data(), 0x7ffffffc);
  EXPECT_ERROR(Document::Load(bfbs, buffer.Bytes, {}), InvalidBuffer);
}

// A single sparse field exercises the last vtable slot without declaring
// thousands of unrelated fields. The slot itself needs two more bytes.
Bytes sparse_schema(std::uint16_t id, std::uint16_t offset) {
  flatbuffers::FlatBufferBuilder builder;
  const auto type = reflection::CreateType(builder, reflection::Int);
  const auto field = reflection::CreateField(builder, builder.CreateString("last"), type, id, offset);
  const auto fields = builder.CreateVector({field});
  const auto root = reflection::CreateObject(builder, builder.CreateString("Sparse"), fields);
  const auto objects = builder.CreateVector({root});
  const auto enums = builder.CreateVector<flatbuffers::Offset<reflection::Enum>>({});
  reflection::FinishSchemaBuffer(builder, reflection::CreateSchema(builder, objects, enums, 0, 0, root));
  return {builder.GetBufferPointer(), builder.GetBufferPointer() + builder.GetSize()};
}

void vtable_offset_limit() {
  const auto valid = sparse_schema(32764, 65532);
  auto doc = OK(Document::CreateEmpty(valid, {}));
  OK(doc.SetInt("last", 73));
  const auto loaded = roundtrip(doc);
  CHECK(OK(loaded.Presence("last")) == ImFbPresence_Present);
  CHECK(OK(loaded.GetInt("last")) == 73);

  const auto oversized = sparse_schema(32765, 65534);
  EXPECT_ERROR(Document::CreateEmpty(oversized, {}), InvalidSchema);
  EXPECT_ERROR(Document::Load(oversized, loaded.BaselineBytes(), {}), InvalidSchema);
}

void table_count_limit() {
  constexpr std::size_t limit = 1'000'000;
  Buffer baseline;
  {
    // Count the root as one table. Release the large tree before decoding it.
    auto doc = empty("coverage");
    OK(doc.VectorResize("entries", limit - 1));
    baseline = OK(doc.Rebuild());
  }
  auto loaded = OK(Document::Load(schema("coverage"), baseline.Bytes, {}));
  CHECK(OK(loaded.VectorSize("entries")) == limit - 1);
  CHECK(!loaded.IsDirty());
  OK(loaded.VectorResize("entries", limit));
  CHECK(loaded.IsDirty());
  CHECK(std::ranges::equal(loaded.BaselineBytes(), baseline.Bytes));
  EXPECT_ERROR(loaded.Rebuild(), OutOfRange);
  CHECK(loaded.IsDirty());
  CHECK(std::ranges::equal(loaded.BaselineBytes(), baseline.Bytes));
  EXPECT_ERROR(loaded.RebuildAndCommit(), OutOfRange);
  CHECK(loaded.IsDirty());
  CHECK(std::ranges::equal(loaded.BaselineBytes(), baseline.Bytes));
  CHECK(OK(loaded.VectorSize("entries")) == limit);
}

void non_root_bad_offsets() {
  const auto bfbs = schema("coverage");
  const auto* fields = reflection::GetSchema(bfbs.data())->root_table()->fields();
  const auto field = [&](const char* name) -> const reflection::Field& {
    const auto* found = fields->LookupByKey(name);
    CHECK(found);
    return *found;
  };

  for (bool prefixed : {false, true}) {
    const LoadOptions options{.SizePrefixed = prefixed};
    auto doc = OK(Document::CreateEmpty(bfbs, options));
    OK(doc.SetString("title", "title"));
    OK(doc.VectorResize("ints", 2));
    OK(doc.VectorResize("tags", 1));
    OK(doc.SetString("tags[0]", "tag"));
    OK(doc.VectorResize("entries", 1));
    OK(doc.VectorResize("next.ints", 1));
    const auto valid = roundtrip(doc);
    const auto bytes = valid.BaselineBytes();
    const auto* root = prefixed ? flatbuffers::GetAnySizePrefixedRoot(bytes.data())
                                : flatbuffers::GetAnyRoot(bytes.data());
    const auto* next = flatbuffers::GetFieldT(*root, field("next"));
    const auto* tags = flatbuffers::GetFieldAnyV(*root, field("tags"));
    const auto* entries = flatbuffers::GetFieldAnyV(*root, field("entries"));
    CHECK(next && tags && tags->size() == 1 && entries && entries->size() == 1);

    // Resolve all addresses on the valid buffer. Corrupt only a fresh copy.
    const auto check = [&](const char* path, const std::uint8_t* slot) {
      CHECK(slot);
      const auto position = static_cast<std::size_t>(slot - bytes.data());
      CHECK(position + sizeof(flatbuffers::uoffset_t) <= bytes.size());
      const auto length = static_cast<flatbuffers::uoffset_t>(bytes.size());
      const auto to_end = static_cast<flatbuffers::uoffset_t>(bytes.size() - position);
      const flatbuffers::uoffset_t offsets[] = {
          0, 0x7ffffffc, 0x80000000, 0xfffffffc, length, to_end, to_end - 1};
      for (auto offset : offsets) {
        Bytes copy(bytes.begin(), bytes.end());
        flatbuffers::WriteScalar(copy.data() + position, offset);
        const auto context = std::string(prefixed ? "prefixed " : "plain ") + path +
                             " offset " + std::to_string(offset);
        expect_error(Document::Load(bfbs, copy, options), ImFbErrorCode_InvalidBuffer,
                     context.c_str(), __LINE__);
      }
    };
    check("title", root->GetAddressOf(field("title").offset()));
    check("ints", root->GetAddressOf(field("ints").offset()));
    check("tags", root->GetAddressOf(field("tags").offset()));
    check("tags[0]", tags->Data());
    check("entries", root->GetAddressOf(field("entries").offset()));
    check("entries[0]", entries->Data());
    check("next", root->GetAddressOf(field("next").offset()));
    check("next.ints", next->GetAddressOf(field("ints").offset()));
  }
}

// Construct data independently of Document so the depth limit can be exceeded.
// Coverage.next is the first field (vtable offset 4). A single empty table
// without an identifier is also valid input for each unsupported schema.
Bytes table_chain(int depth, const char* identifier) {
  flatbuffers::FlatBufferBuilder builder;
  flatbuffers::Offset<flatbuffers::Table> child;
  for (int i = 0; i < depth; ++i) {
    const auto start = builder.StartTable();
    if (!child.IsNull()) builder.AddOffset(4, child);
    child = flatbuffers::Offset<flatbuffers::Table>(builder.EndTable(start));
  }
  builder.Finish(child, identifier);
  return {builder.GetBufferPointer(), builder.GetBufferPointer() + builder.GetSize()};
}

void check_unsupported(std::string_view name) {
  const auto bfbs = schema(name);
  const auto input = table_chain(1, nullptr);
  EXPECT_ERROR(Document::CreateEmpty(bfbs, {}), UnsupportedType);
  EXPECT_ERROR(Document::Load(bfbs, input, {}), UnsupportedType);
}

void union_schema_rejected() { check_unsupported("union"); }
void union_vector_rejected() { check_unsupported("union_vector"); }
void fixed_array_rejected() { check_unsupported("fixed_array"); }

void set_and_clear_table_string_vector() {
  auto doc = empty("coverage");
  for (auto path : {"next", "title", "tags"}) {
    CHECK(OK(doc.Presence(path)) == ImFbPresence_Absent);
    OK(doc.SetPresent(path));
  }
  auto loaded = roundtrip(doc);
  for (auto path : {"next", "title", "tags"}) CHECK(OK(loaded.Presence(path)) == ImFbPresence_Present);
  CHECK(OK(loaded.Presence("next.i32")) == ImFbPresence_Absent);
  CHECK(OK(loaded.GetString("title")).empty());
  CHECK(OK(loaded.VectorSize("tags")) == 0);
  OK(loaded.SetInt("next.i32", 8));
  OK(loaded.SetString("title", "value"));
  OK(loaded.VectorResize("tags", 1));
  for (auto path : {"next", "title", "tags"}) OK(loaded.Clear(path));
  const auto cleared = roundtrip(loaded);
  for (auto path : {"next", "title", "tags"}) CHECK(OK(cleared.Presence(path)) == ImFbPresence_Absent);
  CHECK(OK(cleared.GetInt("next.i32")) == -17);
}

void depth_exceeded() {
  const auto bfbs = schema("coverage");
  auto doc = OK(Document::Load(bfbs, table_chain(64, "COVR"), {}));
  std::string path = "next";
  for (int depth = 3; depth <= 64; ++depth) path += ".next";
  CHECK(OK(doc.Presence(path)) == ImFbPresence_Present);
  EXPECT_ERROR(doc.SetPresent(path + ".next"), DepthExceeded);
  CHECK(!doc.IsDirty());
  EXPECT_ERROR(Document::Load(bfbs, table_chain(65, "COVR"), {}), DepthExceeded);
}

void revert_and_rebuild_no_commit() {
  auto doc = demo();
  const auto initial = OK(doc.RebuildAndCommit());
  OK(doc.SetString("title", "a much longer title than before"));
  const auto preview = OK(doc.Rebuild());
  CHECK(doc.IsDirty());
  CHECK(std::ranges::equal(doc.BaselineBytes(), initial.Bytes));
  const auto loaded = OK(Document::Load(schema("demo"), preview.Bytes, {}));
  CHECK(OK(loaded.GetString("title")) == "a much longer title than before");
  doc.Revert();
  CHECK(!doc.IsDirty());
  CHECK(OK(doc.GetString("title")) == "Demo");
  CHECK(std::ranges::equal(doc.BaselineBytes(), initial.Bytes));
}

void float_out_of_range() {
  auto doc = empty("coverage");
  const double too_large = std::numeric_limits<double>::max();
  EXPECT_ERROR(doc.SetReal("next.f32", too_large), OutOfRange);
  EXPECT_ERROR(doc.SetReal("next.f32", -too_large), OutOfRange);
  CHECK(!doc.IsDirty());
  CHECK(OK(doc.Presence("next")) == ImFbPresence_Absent);
}

void invalid_inputs() {
  const auto bfbs = schema("demo");
  const auto buffer = OK(demo().Rebuild());
  EXPECT_ERROR(Document::CreateEmpty({}, {}), EmptyInput);
  EXPECT_ERROR(Document::Load({}, buffer.Bytes, {}), EmptyInput);
  EXPECT_ERROR(Document::Load(bfbs, {}, {}), EmptyInput);
  const Bytes invalid{1, 2, 3};
  EXPECT_ERROR(Document::CreateEmpty(invalid, {}), InvalidSchema);
  EXPECT_ERROR(Document::Load(invalid, buffer.Bytes, {}), InvalidSchema);
}

void invalid_paths() {
  auto doc = roundtrip(demo());
  for (auto path : {"missing", "items[1].name", "items[-1]", "items[]", "items[0]name",
                    "items[0]..id", "items[0].", "items[18446744073709551616]"}) {
    EXPECT_ERROR(doc.SetPresent(path), UnknownPath);
  }
  for (const auto& result : {doc.VectorSwap("items", 0, 1), doc.VectorErase("items", 1),
                             doc.VectorErase("items[0].children", 0)}) {
    CHECK(!result);
    CHECK(result.Error().Code == ImFbErrorCode_TypeMismatch ||
          result.Error().Code == ImFbErrorCode_UnknownPath);
  }
  CHECK(!doc.IsDirty());
  CHECK(OK(doc.VectorSize("items")) == 1);
  CHECK(OK(doc.Presence("items[0].children")) == ImFbPresence_Absent);
}

void inline_vectors() {
  auto doc = empty("coverage");
  OK(doc.VectorResize("numbers", 3));
  OK(doc.SetInt("numbers[2]", INT64_MIN));
  OK(doc.VectorSwap("numbers", 0, 2));
  OK(doc.VectorErase("numbers", 1));
  OK(doc.VectorResize("modes", 1));
  OK(doc.SetEnum("modes[0]", "Low"));
  OK(doc.VectorResize("points", 2));
  OK(doc.SetReal("points[1].x", -9.5));
  OK(doc.SetInt("points[1].y", INT16_MIN));
  const auto loaded = roundtrip(doc);
  CHECK(OK(loaded.VectorSize("numbers")) == 2);
  CHECK(OK(loaded.GetInt("numbers[0]")) == INT64_MIN);
  CHECK(OK(loaded.GetInt("numbers[1]")) == 0);
  CHECK(OK(loaded.GetEnumName("modes[0]")) == "Low");
  CHECK(OK(loaded.GetReal("points[0].x")) == 0);
  CHECK(OK(loaded.GetReal("points[1].x")) == -9.5);
  CHECK(OK(loaded.GetInt("points[1].y")) == INT16_MIN);
}

struct Test {
  const char* name;
  void (*run)();
};

#define TEST(name) {#name, name}
constexpr Test tests[] = {
    TEST(demo_roundtrip),
    TEST(demo_nested),
    TEST(absent_versus_present_default),
    TEST(empty_string_and_vector),
    TEST(scalar_widths),
    TEST(enum_by_name),
    TEST(struct_presence),
    TEST(deprecated_readonly),
    TEST(required_clear),
    TEST(size_prefix),
    TEST(identifier_mismatch),
    TEST(truncated_buffer),
    TEST(bad_offset),
    TEST(union_schema_rejected),
    TEST(set_and_clear_table_string_vector),
    TEST(union_vector_rejected),
    TEST(fixed_array_rejected),
    TEST(depth_exceeded),
    TEST(revert_and_rebuild_no_commit),
    TEST(float_out_of_range),
    TEST(invalid_inputs),
    TEST(invalid_paths),
    TEST(inline_vectors),
    TEST(vtable_offset_limit),
    TEST(table_count_limit),
    TEST(non_root_bad_offsets),
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cout << "Usage: imfb_tests <schema-directory>\n";
    return 1;
  }
  schema_dir = argv[1];
  std::size_t failures = 0;
  for (const auto& test : tests) {
    // Flush before the call so sanitizer aborts also identify the active case.
    std::cout << "[ RUN ] " << test.name << std::endl;
    try {
      test.run();
    } catch (const std::exception& error) {
      std::cout << "[FAIL ] " << test.name << ": " << error.what() << '\n';
      ++failures;
    }
  }
  std::cout << std::size(tests) - failures << "/" << std::size(tests) << " passed\n";
  return failures == 0 ? 0 : 1;
}
