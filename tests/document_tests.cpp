#include "imflatbuffers/document.hpp"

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

using namespace imflatbuffers;
using enum Presence;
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
  if (!result) fail(line, std::string(expression) + " failed: " + result.error().detail);
  if constexpr (!std::is_void_v<T>) return std::move(result).value();
}

template <typename T>
void expect_error(const Result<T>& result, ErrorCode code, const char* expression, int line) {
  if (result) fail(line, std::string(expression) + " unexpectedly succeeded");
  if (result.error().code != code) {
    fail(line, std::string(expression) + " returned " +
                   std::to_string(static_cast<int>(result.error().code)) + " (" +
                   result.error().detail + "), expected " + std::to_string(static_cast<int>(code)));
  }
}

#define CHECK(expr) do { if (!(expr)) fail(__LINE__, #expr); } while (false)
#define OK(expr) require((expr), #expr, __LINE__)
#define EXPECT_ERROR(expr, code) expect_error((expr), ErrorCode::code, #expr, __LINE__)

Document empty(std::string_view name, LoadOptions options = {}) {
  auto doc = OK(Document::create_empty(schema(name), options));
  CHECK(!doc.dirty());
  return doc;
}

Document roundtrip(const Document& doc) {
  const auto buffer = OK(doc.rebuild());
  CHECK(buffer.size_prefixed == doc.options().size_prefixed);
  auto loaded = OK(Document::load(doc.schema_bytes(), buffer.bytes, doc.options()));
  CHECK(!loaded.dirty());
  CHECK(std::ranges::equal(loaded.baseline_bytes(), buffer.bytes));
  return loaded;
}

Document demo(LoadOptions options = {}) {
  auto doc = empty("demo", options);
  OK(doc.set_string("title", "Demo"));
  OK(doc.set_uint("revision", 1));
  OK(doc.vector_resize("items", 1));
  OK(doc.set_uint("items[0].id", 1));
  OK(doc.set_string("items[0].name", "Item"));
  OK(doc.set_enum("items[0].kind", "Tool"));
  OK(doc.set_bool("items[0].enabled", true));
  OK(doc.set_int("items[0].quantity", 1));
  OK(doc.set_present("items[0].position"));
  OK(doc.vector_resize("items[0].tags", 1));
  OK(doc.set_string("items[0].tags[0]", "demo"));
  CHECK(doc.dirty());
  return doc;
}

void demo_roundtrip() {
  auto doc = demo();
  const auto buffer = OK(doc.rebuild_and_commit());
  CHECK(!doc.dirty());
  CHECK(std::ranges::equal(doc.baseline_bytes(), buffer.bytes));
  CHECK(!buffer.size_prefixed);
  CHECK(buffer.bytes.size() >= 8);
  CHECK(flatbuffers::BufferHasIdentifier(buffer.bytes.data(), "IMFB"));

  const auto loaded = OK(Document::load(schema("demo"), buffer.bytes, {}));
  CHECK(!loaded.options().size_prefixed);
  CHECK(!loaded.dirty());
  CHECK(OK(loaded.get_string("title")) == "Demo");
  CHECK(OK(loaded.get_uint("revision")) == 1);
  CHECK(OK(loaded.vector_size("items")) == 1);
  CHECK(OK(loaded.get_uint("items[0].id")) == 1);
  CHECK(OK(loaded.get_string("items[0].name")) == "Item");
  CHECK(OK(loaded.get_enum_name("items[0].kind")) == "Tool");
  CHECK(OK(loaded.presence("items[0].enabled")) == Present);
  CHECK(OK(loaded.get_bool("items[0].enabled")));
  CHECK(OK(loaded.presence("items[0].quantity")) == Present);
  CHECK(OK(loaded.get_int("items[0].quantity")) == 1);
  CHECK(OK(loaded.presence("items[0].score")) == Absent);
  CHECK(OK(loaded.presence("items[0].position")) == Present);
  CHECK(OK(loaded.get_real("items[0].position.x")) == 0);
  CHECK(OK(loaded.get_real("items[0].position.y")) == 0);
  CHECK(OK(loaded.vector_size("items[0].tags")) == 1);
  CHECK(OK(loaded.get_string("items[0].tags[0]")) == "demo");
  CHECK(OK(loaded.presence("items[0].children")) == Absent);
}

void demo_nested() {
  auto doc = demo();
  OK(doc.vector_resize("items[0].children", 2));
  OK(doc.set_uint("items[0].children[0].id", 7));
  OK(doc.set_string("items[0].children[1].name", "child"));
  OK(doc.vector_swap("items[0].children", 0, 1));
  auto loaded = roundtrip(doc);
  CHECK(OK(loaded.vector_size("items[0].children")) == 2);
  CHECK(OK(loaded.get_string("items[0].children[0].name")) == "child");
  CHECK(OK(loaded.get_uint("items[0].children[1].id")) == 7);
  CHECK(OK(loaded.get_uint("items[0].id")) == 1);
  OK(loaded.vector_erase("items[0].children", 0));
  const auto edited = roundtrip(loaded);
  CHECK(OK(edited.vector_size("items[0].children")) == 1);
  CHECK(OK(edited.get_uint("items[0].children[0].id")) == 7);
}

void absent_versus_present_default() {
  auto doc = empty("coverage");
  CHECK(OK(doc.presence("i32")) == Absent);
  CHECK(OK(doc.get_int("i32")) == -17);
  OK(doc.set_int("i32", -17));
  OK(doc.set_real("f32", 1.5));
  OK(doc.set_enum("mode", "Low"));
  auto loaded = roundtrip(doc);
  for (auto field : {"i32", "f32", "mode"}) CHECK(OK(loaded.presence(field)) == Present);
  CHECK(OK(loaded.get_int("i32")) == -17);
  CHECK(OK(loaded.get_real("f32")) == 1.5);
  CHECK(OK(loaded.get_enum_value("mode")) == -5);
  OK(loaded.clear("i32"));
  const auto cleared = roundtrip(loaded);
  CHECK(OK(cleared.presence("i32")) == Absent);
  CHECK(OK(cleared.get_int("i32")) == -17);
}

void empty_string_and_vector() {
  auto doc = empty("coverage");
  OK(doc.set_string("title", ""));
  OK(doc.vector_resize("tags", 0));
  OK(doc.set_present("next"));
  const auto loaded = roundtrip(doc);
  CHECK(OK(loaded.get_string("title")).empty());
  CHECK(OK(loaded.get_string("next.title")).empty());
  CHECK(OK(loaded.vector_size("tags")) == 0);
  CHECK(OK(loaded.vector_size("next.tags")) == 0);
  CHECK(OK(loaded.presence("title")) == Present);
  CHECK(OK(loaded.presence("tags")) == Present);
  CHECK(OK(loaded.presence("next.title")) == Absent);
  CHECK(OK(loaded.presence("next.tags")) == Absent);
}

void scalar_widths() {
  auto doc = empty("coverage");
  OK(doc.set_bool("flag", false));
  OK(doc.set_int("i8", INT8_MIN));
  OK(doc.set_uint("u8", UINT8_MAX));
  OK(doc.set_int("i16", INT16_MAX));
  OK(doc.set_uint("u16", UINT16_MAX));
  OK(doc.set_int("i32", INT32_MIN));
  OK(doc.set_uint("u32", UINT32_MAX));
  OK(doc.set_int("i64", INT64_MIN));
  OK(doc.set_uint("u64", UINT64_MAX));
  OK(doc.set_real("f32", -0.125));
  OK(doc.set_real("f64", 1.0 + 0x1p-40));
  auto loaded = roundtrip(doc);
  CHECK(!OK(loaded.get_bool("flag")));
  CHECK(OK(loaded.get_int("i8")) == INT8_MIN);
  CHECK(OK(loaded.get_uint("u8")) == UINT8_MAX);
  CHECK(OK(loaded.get_int("i16")) == INT16_MAX);
  CHECK(OK(loaded.get_uint("u16")) == UINT16_MAX);
  CHECK(OK(loaded.get_int("i32")) == INT32_MIN);
  CHECK(OK(loaded.get_uint("u32")) == UINT32_MAX);
  CHECK(OK(loaded.get_int("i64")) == INT64_MIN);
  CHECK(OK(loaded.get_uint("u64")) == UINT64_MAX);
  CHECK(OK(loaded.get_real("f32")) == -0.125);
  CHECK(OK(loaded.get_real("f64")) == 1.0 + 0x1p-40);

  const auto before = OK(loaded.rebuild());
  EXPECT_ERROR(loaded.set_int("i8", -129), OutOfRange);
  EXPECT_ERROR(loaded.set_int("i8", 128), OutOfRange);
  EXPECT_ERROR(loaded.set_uint("u8", 256), OutOfRange);
  EXPECT_ERROR(loaded.set_int("i16", -32769), OutOfRange);
  EXPECT_ERROR(loaded.set_int("i16", 32768), OutOfRange);
  EXPECT_ERROR(loaded.set_uint("u16", 65536), OutOfRange);
  EXPECT_ERROR(loaded.set_int("i32", -2147483649LL), OutOfRange);
  EXPECT_ERROR(loaded.set_int("i32", 2147483648LL), OutOfRange);
  EXPECT_ERROR(loaded.set_uint("u32", 4294967296ULL), OutOfRange);
  EXPECT_ERROR(loaded.set_int("u64", 1), TypeMismatch);
  EXPECT_ERROR(loaded.set_uint("i64", 1), TypeMismatch);
  EXPECT_ERROR(loaded.set_int("f32", 1), TypeMismatch);
  CHECK(!loaded.dirty());
  CHECK(OK(loaded.rebuild()).bytes == before.bytes);
}

void enum_by_name() {
  auto doc = empty("coverage");
  CHECK(OK(doc.get_enum_name("mode")) == "Low");
  const std::vector<std::string> names{"Low", "Normal", "High"};
  CHECK(OK(doc.enum_names("mode")) == names);
  OK(doc.set_enum("mode", "High"));
  auto loaded = roundtrip(doc);
  CHECK(OK(loaded.get_enum_name("mode")) == "High");
  EXPECT_ERROR(loaded.set_enum("mode", "Unknown"), TypeMismatch);
  CHECK(!loaded.dirty());
  CHECK(OK(loaded.get_enum_value("mode")) == 300);
}

void struct_presence() {
  auto doc = demo();
  OK(doc.set_real("items[0].position.x", -1.5));
  OK(doc.set_real("items[0].position.y", 2.75));
  auto loaded = roundtrip(doc);
  EXPECT_ERROR(loaded.clear("items[0].position.x"), TypeMismatch);
  CHECK(!loaded.dirty());
  CHECK(OK(loaded.get_real("items[0].position.x")) == -1.5);
  CHECK(OK(loaded.get_real("items[0].position.y")) == 2.75);
  OK(loaded.clear("items[0].position"));
  auto cleared = roundtrip(loaded);
  CHECK(OK(cleared.presence("items[0].position")) == Absent);
  OK(cleared.set_real("items[0].position.y", 3));
  CHECK(OK(cleared.presence("items[0].position")) == Present);
  CHECK(OK(cleared.get_real("items[0].position.x")) == 0);
}

void deprecated_readonly() {
  auto legacy = empty("legacy");
  OK(legacy.set_int("number", -73));
  OK(legacy.vector_resize("labels", 2));
  OK(legacy.set_string("labels[0]", "first"));
  OK(legacy.set_string("labels[1]", "second"));
  const auto input = OK(legacy.rebuild());
  auto doc = OK(Document::load(schema("current"), input.bytes, {}));
  const auto fields = OK(doc.fields(""));
  CHECK(fields.size() == 4);
  CHECK(fields[1].name == "number" && fields[1].deprecated);
  CHECK(fields[1].value_text == "-73" && fields[1].presence == Present);
  EXPECT_ERROR(doc.set_int("number", 0), ReadOnly);
  EXPECT_ERROR(doc.clear("number"), ReadOnly);
  EXPECT_ERROR(doc.set_present("unused"), ReadOnly);
  EXPECT_ERROR(doc.vector_resize("labels", 0), ReadOnly);
  EXPECT_ERROR(doc.vector_swap("labels", 0, 1), ReadOnly);
  EXPECT_ERROR(doc.vector_erase("labels", 0), ReadOnly);
  EXPECT_ERROR(doc.set_string("labels[1]", "changed"), ReadOnly);
  CHECK(!doc.dirty());
  CHECK(OK(doc.get_int("number")) == -73);
  CHECK(OK(doc.presence("unused")) == Absent);
  OK(doc.set_uint("revision", 2));
  const auto output = OK(doc.rebuild());
  for (auto name : {"current", "legacy"}) {
    const auto loaded = OK(Document::load(schema(name), output.bytes, {}));
    CHECK(OK(loaded.get_uint("revision")) == 2);
    CHECK(OK(loaded.presence("number")) == Present);
    CHECK(OK(loaded.get_int("number")) == -73);
    CHECK(OK(loaded.vector_size("labels")) == 2);
    CHECK(OK(loaded.get_string("labels[0]")) == "first");
    CHECK(OK(loaded.get_string("labels[1]")) == "second");
    CHECK(OK(loaded.presence("unused")) == Absent);
  }
}

void required_clear() {
  auto doc = empty("coverage");
  OK(doc.set_string("label.text", "kept"));
  const auto baseline = OK(doc.rebuild_and_commit());
  const auto fields = OK(doc.fields("label"));
  CHECK(fields.size() == 1 && fields[0].required);
  EXPECT_ERROR(doc.clear("label.text"), RequiredField);
  CHECK(!doc.dirty());
  CHECK(OK(doc.get_string("label.text")) == "kept");

  OK(doc.vector_resize("labels", 1));
  EXPECT_ERROR(doc.rebuild(), RequiredField);
  EXPECT_ERROR(doc.rebuild_and_commit(), RequiredField);
  CHECK(doc.dirty());
  CHECK(std::ranges::equal(doc.baseline_bytes(), baseline.bytes));
  CHECK(OK(doc.vector_size("labels")) == 1);
  OK(doc.set_string("labels[0].text", "added"));
  const auto loaded = roundtrip(doc);
  CHECK(OK(loaded.get_string("labels[0].text")) == "added");
  CHECK(OK(loaded.get_string("label.text")) == "kept");
}

void size_prefix() {
  const LoadOptions prefixed{.size_prefixed = true};
  const auto bfbs = schema("demo");
  auto buffer = OK(demo(prefixed).rebuild());
  CHECK(buffer.size_prefixed);
  CHECK(buffer.bytes.size() >= 12);
  CHECK(flatbuffers::GetPrefixedSize(buffer.bytes.data()) == buffer.bytes.size() - 4);
  CHECK(flatbuffers::BufferHasIdentifier(buffer.bytes.data(), "IMFB", true));
  const auto loaded = OK(Document::load(bfbs, buffer.bytes, prefixed));
  CHECK(loaded.options().size_prefixed);
  CHECK(OK(loaded.get_string("items[0].tags[0]")) == "demo");
  CHECK(OK(loaded.rebuild()).size_prefixed);
  EXPECT_ERROR(Document::load(bfbs, buffer.bytes, {}), InvalidBuffer);
  buffer.bytes[0] ^= 1;
  EXPECT_ERROR(Document::load(bfbs, buffer.bytes, prefixed), InvalidBuffer);
  const auto plain = OK(demo().rebuild());
  EXPECT_ERROR(Document::load(bfbs, plain.bytes, prefixed), InvalidBuffer);
}

void identifier_mismatch() {
  const auto bfbs = schema("coverage");
  auto doc = empty("coverage");
  OK(doc.set_string("title", "test"));
  auto buffer = OK(doc.rebuild());
  CHECK(buffer.bytes.size() >= 8);
  CHECK(flatbuffers::BufferHasIdentifier(buffer.bytes.data(), "COVR"));
  buffer.bytes[4] = 'X';
  EXPECT_ERROR(Document::load(bfbs, buffer.bytes, {}), IdentifierMismatch);
  const auto loaded = OK(Document::load(bfbs, buffer.bytes, {.check_identifier = false}));
  CHECK(OK(loaded.get_string("title")) == "test");
  const auto rebuilt = OK(loaded.rebuild());
  CHECK(rebuilt.bytes.size() >= 8);
  CHECK(flatbuffers::BufferHasIdentifier(rebuilt.bytes.data(), "COVR"));
}

void truncated_buffer() {
  const auto bfbs = schema("demo");
  auto buffer = OK(demo().rebuild());
  buffer.bytes.resize(buffer.bytes.size() / 2);
  EXPECT_ERROR(Document::load(bfbs, buffer.bytes, {}), InvalidBuffer);
  buffer.bytes.resize(3);
  EXPECT_ERROR(Document::load(bfbs, buffer.bytes, {}), InvalidBuffer);
}

void bad_offset() {
  const auto bfbs = schema("demo");
  auto buffer = OK(demo().rebuild());
  CHECK(buffer.bytes.size() >= 8);
  flatbuffers::WriteScalar<flatbuffers::uoffset_t>(buffer.bytes.data(), 0x7ffffffc);
  EXPECT_ERROR(Document::load(bfbs, buffer.bytes, {}), InvalidBuffer);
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
  auto doc = OK(Document::create_empty(valid, {}));
  OK(doc.set_int("last", 73));
  const auto loaded = roundtrip(doc);
  CHECK(OK(loaded.presence("last")) == Present);
  CHECK(OK(loaded.get_int("last")) == 73);

  const auto oversized = sparse_schema(32765, 65534);
  EXPECT_ERROR(Document::create_empty(oversized, {}), InvalidSchema);
  EXPECT_ERROR(Document::load(oversized, loaded.baseline_bytes(), {}), InvalidSchema);
}

void table_count_limit() {
  constexpr std::size_t limit = 1'000'000;
  Buffer baseline;
  {
    // Count the root as one table. Release the large tree before decoding it.
    auto doc = empty("coverage");
    OK(doc.vector_resize("entries", limit - 1));
    baseline = OK(doc.rebuild());
  }
  auto loaded = OK(Document::load(schema("coverage"), baseline.bytes, {}));
  CHECK(OK(loaded.vector_size("entries")) == limit - 1);
  CHECK(!loaded.dirty());
  OK(loaded.vector_resize("entries", limit));
  CHECK(loaded.dirty());
  CHECK(std::ranges::equal(loaded.baseline_bytes(), baseline.bytes));
  EXPECT_ERROR(loaded.rebuild(), OutOfRange);
  CHECK(loaded.dirty());
  CHECK(std::ranges::equal(loaded.baseline_bytes(), baseline.bytes));
  EXPECT_ERROR(loaded.rebuild_and_commit(), OutOfRange);
  CHECK(loaded.dirty());
  CHECK(std::ranges::equal(loaded.baseline_bytes(), baseline.bytes));
  CHECK(OK(loaded.vector_size("entries")) == limit);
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
    const LoadOptions options{.size_prefixed = prefixed};
    auto doc = OK(Document::create_empty(bfbs, options));
    OK(doc.set_string("title", "title"));
    OK(doc.vector_resize("ints", 2));
    OK(doc.vector_resize("tags", 1));
    OK(doc.set_string("tags[0]", "tag"));
    OK(doc.vector_resize("entries", 1));
    OK(doc.vector_resize("next.ints", 1));
    const auto valid = roundtrip(doc);
    const auto bytes = valid.baseline_bytes();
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
        expect_error(Document::load(bfbs, copy, options), ErrorCode::InvalidBuffer,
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
  EXPECT_ERROR(Document::create_empty(bfbs, {}), UnsupportedType);
  EXPECT_ERROR(Document::load(bfbs, input, {}), UnsupportedType);
}

void union_schema_rejected() { check_unsupported("union"); }
void union_vector_rejected() { check_unsupported("union_vector"); }
void fixed_array_rejected() { check_unsupported("fixed_array"); }

void set_and_clear_table_string_vector() {
  auto doc = empty("coverage");
  for (auto path : {"next", "title", "tags"}) {
    CHECK(OK(doc.presence(path)) == Absent);
    OK(doc.set_present(path));
  }
  auto loaded = roundtrip(doc);
  for (auto path : {"next", "title", "tags"}) CHECK(OK(loaded.presence(path)) == Present);
  CHECK(OK(loaded.presence("next.i32")) == Absent);
  CHECK(OK(loaded.get_string("title")).empty());
  CHECK(OK(loaded.vector_size("tags")) == 0);
  OK(loaded.set_int("next.i32", 8));
  OK(loaded.set_string("title", "value"));
  OK(loaded.vector_resize("tags", 1));
  for (auto path : {"next", "title", "tags"}) OK(loaded.clear(path));
  const auto cleared = roundtrip(loaded);
  for (auto path : {"next", "title", "tags"}) CHECK(OK(cleared.presence(path)) == Absent);
  CHECK(OK(cleared.get_int("next.i32")) == -17);
}

void depth_exceeded() {
  const auto bfbs = schema("coverage");
  auto doc = OK(Document::load(bfbs, table_chain(64, "COVR"), {}));
  std::string path = "next";
  for (int depth = 3; depth <= 64; ++depth) path += ".next";
  CHECK(OK(doc.presence(path)) == Present);
  EXPECT_ERROR(doc.set_present(path + ".next"), DepthExceeded);
  CHECK(!doc.dirty());
  EXPECT_ERROR(Document::load(bfbs, table_chain(65, "COVR"), {}), DepthExceeded);
}

void revert_and_rebuild_no_commit() {
  auto doc = demo();
  const auto initial = OK(doc.rebuild_and_commit());
  OK(doc.set_string("title", "a much longer title than before"));
  const auto preview = OK(doc.rebuild());
  CHECK(doc.dirty());
  CHECK(std::ranges::equal(doc.baseline_bytes(), initial.bytes));
  const auto loaded = OK(Document::load(schema("demo"), preview.bytes, {}));
  CHECK(OK(loaded.get_string("title")) == "a much longer title than before");
  doc.revert();
  CHECK(!doc.dirty());
  CHECK(OK(doc.get_string("title")) == "Demo");
  CHECK(std::ranges::equal(doc.baseline_bytes(), initial.bytes));
}

void float_out_of_range() {
  auto doc = empty("coverage");
  const double too_large = std::numeric_limits<double>::max();
  EXPECT_ERROR(doc.set_real("next.f32", too_large), OutOfRange);
  EXPECT_ERROR(doc.set_real("next.f32", -too_large), OutOfRange);
  CHECK(!doc.dirty());
  CHECK(OK(doc.presence("next")) == Absent);
}

void invalid_inputs() {
  const auto bfbs = schema("demo");
  const auto buffer = OK(demo().rebuild());
  EXPECT_ERROR(Document::create_empty({}, {}), EmptyInput);
  EXPECT_ERROR(Document::load({}, buffer.bytes, {}), EmptyInput);
  EXPECT_ERROR(Document::load(bfbs, {}, {}), EmptyInput);
  const Bytes invalid{1, 2, 3};
  EXPECT_ERROR(Document::create_empty(invalid, {}), InvalidSchema);
  EXPECT_ERROR(Document::load(invalid, buffer.bytes, {}), InvalidSchema);
}

void invalid_paths() {
  auto doc = roundtrip(demo());
  for (auto path : {"missing", "items[1].name", "items[-1]", "items[]", "items[0]name",
                    "items[0]..id", "items[0].", "items[18446744073709551616]"}) {
    EXPECT_ERROR(doc.set_present(path), UnknownPath);
  }
  for (const auto& result : {doc.vector_swap("items", 0, 1), doc.vector_erase("items", 1),
                             doc.vector_erase("items[0].children", 0)}) {
    CHECK(!result);
    CHECK(result.error().code == ErrorCode::TypeMismatch ||
          result.error().code == ErrorCode::UnknownPath);
  }
  CHECK(!doc.dirty());
  CHECK(OK(doc.vector_size("items")) == 1);
  CHECK(OK(doc.presence("items[0].children")) == Absent);
}

void inline_vectors() {
  auto doc = empty("coverage");
  OK(doc.vector_resize("numbers", 3));
  OK(doc.set_int("numbers[2]", INT64_MIN));
  OK(doc.vector_swap("numbers", 0, 2));
  OK(doc.vector_erase("numbers", 1));
  OK(doc.vector_resize("modes", 1));
  OK(doc.set_enum("modes[0]", "Low"));
  OK(doc.vector_resize("points", 2));
  OK(doc.set_real("points[1].x", -9.5));
  OK(doc.set_int("points[1].y", INT16_MIN));
  const auto loaded = roundtrip(doc);
  CHECK(OK(loaded.vector_size("numbers")) == 2);
  CHECK(OK(loaded.get_int("numbers[0]")) == INT64_MIN);
  CHECK(OK(loaded.get_int("numbers[1]")) == 0);
  CHECK(OK(loaded.get_enum_name("modes[0]")) == "Low");
  CHECK(OK(loaded.get_real("points[0].x")) == 0);
  CHECK(OK(loaded.get_real("points[1].x")) == -9.5);
  CHECK(OK(loaded.get_int("points[1].y")) == INT16_MIN);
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
