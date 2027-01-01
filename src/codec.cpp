#include "codec.hpp"

#include <algorithm>
#include <numeric>

#include <flatbuffers/flatbuffers.h>

#include "scalar.hpp"

namespace ImFlatBuffers::detail {
namespace {

using flatbuffers::Offset;
using flatbuffers::String;
using flatbuffers::Table;
using flatbuffers::uoffset_t;
using flatbuffers::voffset_t;
using TableVector = flatbuffers::Vector<Offset<Table>>;
using StringVector = flatbuffers::Vector<Offset<String>>;

constexpr std::size_t prefix_size = sizeof(uoffset_t);

// --- Verification ------------------------------------------------------------

enum class Walk { Ok, Invalid, TooDeep };

// Follows every offset of an untrusted buffer before flatbuffers::Verify sees
// it. In v25.12.19 that function reads the offset of a table field before
// checking that the field lies inside the buffer, forms pointers from offsets
// that leave the buffer, and accepts an offset of zero. Its bool result also
// cannot tell a deep buffer from a broken one.
class TableWalker {
 public:
  TableWalker(const SchemaModel& model, std::span<const std::uint8_t> data)
      : model_(model), data_(data), verifier_(data.data(), data.size(), verifier_options()) {}

  Walk run(std::size_t start) { return enter(start, model_.root.index, 1); }

 private:
  static flatbuffers::Verifier::Options verifier_options() {
    flatbuffers::Verifier::Options options;
    options.max_depth = static_cast<uoffset_t>(max_nesting + 1);
    options.max_tables = static_cast<uoffset_t>(max_tables);
    return options;
  }

  // Each of these takes the position of an offset. follow() returns where the
  // offset leads, or 0 when the offset or its destination is out of bounds.
  std::size_t follow(std::size_t position) const {
    const std::size_t offset = verifier_.VerifyOffset<uoffset_t>(position);
    return offset == 0 ? 0 : position + offset;
  }

  template <typename T>
  const T* at(std::size_t position) const {
    return reinterpret_cast<const T*>(data_.data() + position);
  }

  Walk enter(std::size_t position, std::size_t object, std::size_t depth) {
    const std::size_t table_position = follow(position);
    if (table_position == 0) return Walk::Invalid;
    const auto* table = at<Table>(table_position);
    if (!table->VerifyTableStart(verifier_)) return Walk::Invalid;
    // Every vtable holds at least its own size and the table size.
    if (flatbuffers::ReadScalar<voffset_t>(table->GetVTable()) < 2 * sizeof(voffset_t)) {
      return Walk::Invalid;
    }
    if (depth > max_nesting) return Walk::TooDeep;

    for (const auto& field : model_.objects[object].fields) {
      const voffset_t field_offset = table->GetOptionalFieldOffset(field.offset);
      if (field_offset == 0) continue;
      const std::size_t field_position = table_position + field_offset;
      Walk result = Walk::Ok;
      if (field.type.kind == ImFbFieldKind_Table) {
        result = enter(field_position, field.type.index, depth + 1);
      } else if (field.type.kind == ImFbFieldKind_String) {
        result = check_string(field_position);
      } else if (field.type.kind == ImFbFieldKind_Vector) {
        result = enter_vector(field_position, field.element, depth + 1);
      }
      if (result != Walk::Ok) return result;
    }
    verifier_.EndTable();
    return Walk::Ok;
  }

  Walk check_string(std::size_t position) const {
    const std::size_t target = follow(position);
    return target != 0 && verifier_.VerifyString(at<String>(target)) ? Walk::Ok : Walk::Invalid;
  }

  // `depth` is that of the elements, when they are tables.
  Walk enter_vector(std::size_t position, const ValueType& element, std::size_t depth) {
    const std::size_t vector_position = follow(position);
    if (vector_position == 0 ||
        !verifier_.VerifyVectorOrString(at<std::uint8_t>(vector_position), element.size)) {
      return Walk::Invalid;
    }
    if (element.is_inline()) return Walk::Ok;
    const std::size_t count = flatbuffers::ReadScalar<uoffset_t>(at<void>(vector_position));
    for (std::size_t i = 0; i < count; ++i) {
      const std::size_t item = vector_position + (i + 1) * sizeof(uoffset_t);
      const Walk result = element.kind == ImFbFieldKind_String ? check_string(item)
                                                            : enter(item, element.index, depth);
      if (result != Walk::Ok) return result;
    }
    return Walk::Ok;
  }

  const SchemaModel& model_;
  std::span<const std::uint8_t> data_;
  flatbuffers::Verifier verifier_;
};

// --- Decoding ----------------------------------------------------------------

const char* as_chars(const void* data) { return static_cast<const char*>(data); }

Node decode_table(const SchemaModel& model, std::size_t object, const Table& table);

Node decode_string(const String& source) {
  Node node;
  node.present = true;
  node.bytes.assign(source.c_str(), source.size());
  return node;
}

Node decode_field(const SchemaModel& model, const FieldInfo& field, const Table& table) {
  Node node;
  if (!table.CheckField(field.offset)) return node;
  node.present = true;
  switch (field.type.kind) {
    case ImFbFieldKind_String:
      return decode_string(*table.GetPointer<const String*>(field.offset));
    case ImFbFieldKind_Table:
      return decode_table(model, field.type.index, *table.GetPointer<const Table*>(field.offset));
    case ImFbFieldKind_Vector:
      if (field.element.kind == ImFbFieldKind_String) {
        const auto& source = *table.GetPointer<const StringVector*>(field.offset);
        node.children.reserve(source.size());
        for (const auto* element : source) node.children.push_back(decode_string(*element));
      } else if (field.element.kind == ImFbFieldKind_Table) {
        const auto& source = *table.GetPointer<const TableVector*>(field.offset);
        node.children.reserve(source.size());
        for (const auto* element : source) {
          node.children.push_back(decode_table(model, field.element.index, *element));
        }
      } else {
        const auto& source = *table.GetPointer<const flatbuffers::VectorOfAny*>(field.offset);
        node.bytes.assign(as_chars(source.Data()), source.size() * field.element.size);
      }
      return node;
    default:
      node.bytes.assign(as_chars(table.GetAddressOf(field.offset)), field.type.size);
      return node;
  }
}

Node decode_table(const SchemaModel& model, std::size_t object, const Table& table) {
  const auto& fields = model.objects[object].fields;
  Node node;
  node.present = true;
  node.children.reserve(fields.size());
  for (const auto& field : fields) node.children.push_back(decode_field(model, field, table));
  return node;
}

// --- Encoding ----------------------------------------------------------------

// FlatBufferBuilder asserts when a buffer or a table outgrows the format, so
// the size is bounded from above before building anything. Tables are counted
// because the verifier limits them.
class LimitCheck {
 public:
  explicit LimitCheck(const SchemaModel& model) : model_(model) {}

  bool fits(const Node& root) {
    add_table(model_.root.index, root);
    return fits_;
  }

 private:
  void add(std::size_t bytes) {
    total_ += bytes;
    if (total_ >= static_cast<std::size_t>(FLATBUFFERS_MAX_BUFFER_SIZE) - reserve) fits_ = false;
  }

  void add_string(const Node& node) { add(node.bytes.size() + 12); }

  void add_table(std::size_t object, const Node& node) {
    if (++tables_ > max_tables) fits_ = false;
    const auto& fields = model_.objects[object].fields;
    // Offset to the vtable, and padding around the largest field and the end.
    std::size_t inline_size = sizeof(flatbuffers::soffset_t) + FLATBUFFERS_MAX_ALIGNMENT + 4;
    for (std::size_t i = 0; i < fields.size() && fits_; ++i) {
      const Node& child = node.children[i];
      if (!child.present) continue;
      inline_size += fields[i].type.size;
      switch (fields[i].type.kind) {
        case ImFbFieldKind_String:
          add_string(child);
          break;
        case ImFbFieldKind_Table:
          add_table(fields[i].type.index, child);
          break;
        case ImFbFieldKind_Vector:
          add_vector(fields[i].element, child);
          break;
        default:
          break;
      }
    }
    if (inline_size >= 0x10000) fits_ = false;
    add(inline_size + 2 * sizeof(voffset_t) + sizeof(voffset_t) * (fields.size() + 1));
    // Unused ids still take vtable slots, but never more than 64 KiB in all.
    if (!fields.empty()) add(fields.back().offset);
  }

  void add_vector(const ValueType& element, const Node& node) {
    add(node.bytes.size() + node.children.size() * sizeof(uoffset_t) +
        FLATBUFFERS_MAX_ALIGNMENT + 8);
    for (const auto& child : node.children) {
      if (!fits_) return;
      if (element.kind == ImFbFieldKind_String) {
        add_string(child);
      } else {
        add_table(element.index, child);
      }
    }
  }

  // Root offset, identifier, size prefix, and final alignment.
  static constexpr std::size_t reserve = 128;

  const SchemaModel& model_;
  std::size_t total_ = 0;
  std::size_t tables_ = 0;
  bool fits_ = true;
};

class Encoder {
 public:
  explicit Encoder(const SchemaModel& model) : model_(model) { builder_.ForceDefaults(true); }

  std::vector<std::uint8_t> run(const Node& root, bool size_prefixed) {
    const Offset<Table> table(add_table(model_.root.index, root));
    const char* identifier = model_.identifier.empty() ? nullptr : model_.identifier.c_str();
    if (size_prefixed) {
      builder_.FinishSizePrefixed(table, identifier);
    } else {
      builder_.Finish(table, identifier);
    }
    const auto bytes = builder_.GetBufferSpan();
    return {bytes.data(), bytes.data() + bytes.size()};
  }

 private:
  uoffset_t add_table(std::size_t object, const Node& node) {
    const auto& fields = model_.objects[object].fields;

    // Out-of-line values must be complete before the table starts.
    std::vector<uoffset_t> offsets(fields.size(), 0);
    for (std::size_t i = 0; i < fields.size(); ++i) {
      if (!node.children[i].present) continue;
      switch (fields[i].type.kind) {
        case ImFbFieldKind_String:
          offsets[i] = add_string(node.children[i]).o;
          break;
        case ImFbFieldKind_Table:
          offsets[i] = add_table(fields[i].type.index, node.children[i]);
          break;
        case ImFbFieldKind_Vector:
          offsets[i] = add_vector(fields[i].element, node.children[i]);
          break;
        default:
          break;
      }
    }

    // Widest alignment first keeps padding out of the table, as flatc does.
    std::vector<std::size_t> order(fields.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
      return fields[a].type.align > fields[b].type.align;
    });

    const uoffset_t start = builder_.StartTable();
    for (const std::size_t i : order) {
      if (node.children[i].present) add_field(fields[i], node.children[i], offsets[i]);
    }
    return builder_.EndTable(start);
  }

  void add_field(const FieldInfo& field, const Node& node, uoffset_t offset) {
    if (!field.type.is_inline()) {
      builder_.AddOffset(field.offset, Offset<void>(offset));
    } else if (field.type.kind == ImFbFieldKind_Struct) {
      builder_.Align(field.type.align);
      push_bytes(node.bytes);
      builder_.AddStructOffset(field.offset, builder_.GetSize());
    } else {
      visit_scalar(field.type.base, [&]<typename T>() {
        builder_.AddElement<T>(field.offset, load_scalar<T>(node.bytes.data()),
                               load_scalar<T>(field.default_bytes.data()));
      });
    }
  }

  Offset<String> add_string(const Node& node) {
    return builder_.CreateString(node.bytes.data(), node.bytes.size());
  }

  uoffset_t add_vector(const ValueType& element, const Node& node) {
    if (element.is_inline()) {
      const std::size_t count = node.bytes.size() / element.size;
      builder_.StartVector(count, element.size, element.align);
      push_bytes(node.bytes);
      return builder_.EndVector(count);
    }
    std::vector<Offset<void>> offsets;
    offsets.reserve(node.children.size());
    for (const auto& child : node.children) {
      offsets.emplace_back(element.kind == ImFbFieldKind_String ? add_string(child).o
                                                             : add_table(element.index, child));
    }
    return builder_.CreateVector(offsets).o;
  }

  void push_bytes(const Bytes& bytes) {
    builder_.PushBytes(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size());
  }

  const SchemaModel& model_;
  flatbuffers::FlatBufferBuilder builder_;
};

// --- Required fields ---------------------------------------------------------

// Appends to `path` and returns true when a required field is absent. A
// deprecated field is skipped: generated code ignores it and it cannot be set.
bool missing_required(const SchemaModel& model, std::size_t object, const Node& node,
                      std::string& path) {
  const auto& fields = model.objects[object].fields;
  const std::size_t length = path.size();
  for (std::size_t i = 0; i < fields.size(); ++i) {
    const FieldInfo& field = fields[i];
    const Node& child = node.children[i];
    if (!child.present && (!field.required || field.deprecated)) continue;
    const bool holds_tables = field.type.kind == ImFbFieldKind_Table ||
                              (field.type.kind == ImFbFieldKind_Vector &&
                               field.element.kind == ImFbFieldKind_Table);
    if (child.present && !holds_tables) continue;

    if (length > 0) path += '.';
    path += field.name;
    if (!child.present) return true;
    if (field.type.kind == ImFbFieldKind_Table) {
      if (missing_required(model, field.type.index, child, path)) return true;
    } else {
      const std::size_t base = path.size();
      for (std::size_t j = 0; j < child.children.size(); ++j) {
        path += '[' + std::to_string(j) + ']';
        if (missing_required(model, field.element.index, child.children[j], path)) return true;
        path.resize(base);
      }
    }
    path.resize(length);
  }
  return false;
}

}  // namespace

Node make_empty(const SchemaModel& model, const ValueType& type) {
  Node node;
  node.present = true;
  if (type.kind == ImFbFieldKind_Table) {
    node.children.resize(model.objects[type.index].fields.size());
  } else if (type.is_inline()) {
    node.bytes.assign(type.size, '\0');
  }
  return node;
}

Node make_field(const SchemaModel& model, const FieldInfo& field) {
  Node node = make_empty(model, field.type);
  if (!field.default_bytes.empty()) node.bytes = field.default_bytes;
  return node;
}

std::size_t vector_count(const Node& vector, const ValueType& element) {
  return element.is_inline() ? vector.bytes.size() / element.size : vector.children.size();
}

Result<void> verify_buffer(const reflection::Schema& schema, const SchemaModel& model,
                           std::span<const std::uint8_t> data, const LoadOptions& options) {
  const auto fail = [](ImFbErrorCode code, std::string detail) {
    return Result<void>::Failure({code, std::move(detail)});
  };

  const std::size_t start = options.SizePrefixed ? prefix_size : 0;
  if (data.size() < start + FLATBUFFERS_MIN_BUFFER_SIZE) {
    return fail(ImFbErrorCode_InvalidBuffer, "the buffer is too short");
  }
  if (data.size() >= static_cast<std::size_t>(FLATBUFFERS_MAX_BUFFER_SIZE)) {
    return fail(ImFbErrorCode_InvalidBuffer, "the buffer is too large");
  }
  // VerifySizePrefixed skips the prefix without looking at it.
  if (options.SizePrefixed &&
      flatbuffers::ReadScalar<uoffset_t>(data.data()) != data.size() - prefix_size) {
    return fail(ImFbErrorCode_InvalidBuffer, "the size prefix does not match the buffer length");
  }

  switch (TableWalker(model, data).run(start)) {
    case Walk::Invalid:
      return fail(ImFbErrorCode_InvalidBuffer, "the buffer has a broken offset or too many tables");
    case Walk::TooDeep:
      return fail(ImFbErrorCode_DepthExceeded, "tables nest more than 64 levels deep");
    case Walk::Ok:
      break;
  }
  const auto& root = *schema.objects()->Get(static_cast<uoffset_t>(model.root.index));
  const auto verify =
      options.SizePrefixed ? &flatbuffers::VerifySizePrefixed : &flatbuffers::Verify;
  const bool valid =
      verify(schema, root, data.data(), data.size(), static_cast<uoffset_t>(max_nesting),
             static_cast<uoffset_t>(max_tables));
  if (!valid) return fail(ImFbErrorCode_InvalidBuffer, "the buffer does not match the schema");

  if (options.CheckIdentifier && !model.identifier.empty() &&
      (data.size() < start + sizeof(uoffset_t) + flatbuffers::kFileIdentifierLength ||
       !flatbuffers::BufferHasIdentifier(data.data(), model.identifier.c_str(),
                                         options.SizePrefixed))) {
    return fail(ImFbErrorCode_IdentifierMismatch,
                "the buffer identifier is not \"" + model.identifier + "\"");
  }
  return Result<void>::Success();
}

Node decode_buffer(const SchemaModel& model, std::span<const std::uint8_t> data,
                   bool size_prefixed) {
  const Table& root = size_prefixed ? *flatbuffers::GetAnySizePrefixedRoot(data.data())
                                    : *flatbuffers::GetAnyRoot(data.data());
  return decode_table(model, model.root.index, root);
}

std::string find_missing_required(const SchemaModel& model, const Node& root) {
  std::string path;
  missing_required(model, model.root.index, root, path);
  return path;
}

Result<std::vector<std::uint8_t>> encode_buffer(const SchemaModel& model, const Node& root,
                                                bool size_prefixed) {
  using Encoded = Result<std::vector<std::uint8_t>>;
  if (!LimitCheck(model).fits(root)) {
    return Encoded::Failure(
        {ImFbErrorCode_OutOfRange, "the document exceeds the FlatBuffers size or table limits"});
  }
  return Encoded::Success(Encoder(model).run(root, size_prefixed));
}

}  // namespace ImFlatBuffers::detail
