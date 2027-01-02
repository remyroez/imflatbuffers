#include "imflatbuffers.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <iterator>
#include <limits>
#include <type_traits>
#include <utility>

#include "document_impl.hpp"
#include "guard.hpp"
#include "scalar.hpp"

namespace ImFlatBuffers {
namespace {

using detail::Bytes;
using detail::FieldInfo;
using detail::guarded;
using detail::Node;
using detail::SchemaModel;
using detail::State;
using detail::ValueType;

// Committing an edit relies on moving nodes without throwing.
static_assert(std::is_nothrow_move_constructible_v<Node> &&
              std::is_nothrow_move_assignable_v<Node>);

Error path_error(ImFbErrorCode code, std::string_view path, std::string_view reason) {
  std::string detail = "\"";
  detail.append(path).append("\": ").append(reason);
  return {code, std::move(detail)};
}

// --- Paths -------------------------------------------------------------------

struct Step {
  enum class Kind { Field, Member, Element };

  Kind kind;
  const ValueType* type;      // Type of the value this step reaches.
  const FieldInfo* field;     // Field or Member only.
  std::size_t index;          // Child of the parent table, or element number.
};

struct Target {
  std::vector<Step> steps;  // Never empty.
  // Where the value lives; null while the target or an ancestor is absent.
  const Node* node = nullptr;
  std::size_t offset = 0;  // Into node->bytes, for values inside a struct or vector.
  bool read_only = false;  // The target or an ancestor is deprecated.
  std::size_t tables = 1;  // Tables from the root through the target.

  const Step& last() const { return steps.back(); }
  const ValueType& type() const { return *steps.back().type; }
  ImFbFieldKind kind() const { return steps.back().type->kind; }
  // Element type when the target is a vector. Vectors are always fields.
  const ValueType& element() const { return steps.back().field->element; }
};

class PathResolver {
 public:
  PathResolver(const SchemaModel& model, const Node& root, std::string_view path)
      : model_(model), path_(path), type_(&model.root), node_(&root) {}

  Result<Target> run() {
    std::size_t position = 0;
    while (true) {
      const std::size_t end = std::min(path_.find_first_of(".[", position), path_.size());
      if (!enter_name(path_.substr(position, end - position))) return fail("no such field");
      position = end;
      while (position < path_.size() && path_[position] == '[') {
        std::size_t index = 0;
        const char* const last = path_.data() + path_.size();
        const auto parsed = std::from_chars(path_.data() + position + 1, last, index);
        if (parsed.ec != std::errc{} || parsed.ptr == last || *parsed.ptr != ']') {
          return fail("malformed index");
        }
        if (!enter_element(index)) return fail("no such element");
        position = static_cast<std::size_t>(parsed.ptr - path_.data()) + 1;
      }
      if (position == path_.size()) break;
      if (path_[position] != '.') return fail("malformed path");
      ++position;
    }
    target_.node = node_;
    return Result<Target>::Success(std::move(target_));
  }

 private:
  Result<Target> fail(std::string_view reason) const {
    return Result<Target>::Failure(path_error(ImFbErrorCode_UnknownPath, path_, reason));
  }

  bool enter_name(std::string_view name) {
    if (type_->kind != ImFbFieldKind_Table && type_->kind != ImFbFieldKind_Struct) return false;
    const auto& fields = model_.objects[type_->index].fields;
    const auto found = std::find_if(fields.begin(), fields.end(),
                                    [&](const FieldInfo& field) { return field.name == name; });
    if (found == fields.end()) return false;
    const auto index = static_cast<std::size_t>(found - fields.begin());
    const bool member = type_->kind == ImFbFieldKind_Struct;
    if (member) {
      target_.offset += found->offset;
    } else {
      if (node_) node_ = &node_->children[index];
      if (node_ && !node_->present) node_ = nullptr;
      target_.offset = 0;
    }
    target_.read_only = target_.read_only || found->deprecated;
    push({member ? Step::Kind::Member : Step::Kind::Field, &found->type, &*found, index});
    return true;
  }

  bool enter_element(std::size_t index) {
    if (type_->kind != ImFbFieldKind_Vector) return false;
    // The vector itself was the previous step, so its FieldInfo is at hand.
    const ValueType& element = target_.last().field->element;
    if (!node_ || index >= detail::vector_count(*node_, element)) return false;
    if (element.is_inline()) {
      target_.offset = index * element.size;
    } else {
      node_ = &node_->children[index];
      target_.offset = 0;
    }
    push({Step::Kind::Element, &element, nullptr, index});
    return true;
  }

  void push(Step step) {
    type_ = step.type;
    if (type_->kind == ImFbFieldKind_Table) ++target_.tables;
    target_.steps.push_back(step);
  }

  const SchemaModel& model_;
  std::string_view path_;
  const ValueType* type_;
  const Node* node_;
  Target target_;
};

Result<Target> resolve(const State& state, std::string_view path) {
  return PathResolver(state.model, state.root, path).run();
}

Result<Target> require_kind(Result<Target> target, std::string_view path, ImFbFieldKind kind) {
  if (target && target.Value().kind() != kind) {
    return Result<Target>::Failure(
        path_error(ImFbErrorCode_TypeMismatch, path, "the field has another type"));
  }
  return target;
}

Result<Target> resolve(const State& state, std::string_view path, ImFbFieldKind kind) {
  return require_kind(resolve(state, path), path, kind);
}

// For writes. A deprecated field answers ReadOnly even when the type is wrong.
Result<Target> resolve_writable(const State& state, std::string_view path) {
  auto target = resolve(state, path);
  if (target && target.Value().read_only) {
    return Result<Target>::Failure(
        path_error(ImFbErrorCode_ReadOnly, path, "the field is deprecated"));
  }
  return target;
}

Result<Target> resolve_writable(const State& state, std::string_view path, ImFbFieldKind kind) {
  return require_kind(resolve_writable(state, path), path, kind);
}

// --- Values ------------------------------------------------------------------

// Wire bytes of a scalar or enum: the value, or its default while absent.
const char* scalar_source(const Target& target) {
  static constexpr std::array<char, 8> zeros{};
  if (target.node) return target.node->bytes.data() + target.offset;
  const Step& last = target.last();
  return last.kind == Step::Kind::Field ? last.field->default_bytes.data() : zeros.data();
}

template <typename T>
Bytes integer_bytes(const ValueType& type, T value) {
  return detail::visit_scalar(type.base, [&]<typename Wire>() {
    return detail::store_scalar(static_cast<Wire>(value));
  });
}

template <typename T>
bool fits_integer(const ValueType& type, T value) {
  return detail::visit_scalar(type.base, [&]<typename Wire>() {
    if constexpr (std::is_integral_v<Wire> && std::is_signed_v<Wire> == std::is_signed_v<T>) {
      return value >= std::numeric_limits<Wire>::min() && value <= std::numeric_limits<Wire>::max();
    } else {
      return false;
    }
  });
}

// --- Edits -------------------------------------------------------------------

// Makes the target and its absent ancestors present, then runs
// apply(Node&, offset), which returns whether it changed the node. New nodes are
// built aside and moved in last, so nothing changes when an allocation fails.
// `apply` must give the same guarantee. The document becomes dirty only if a node
// was created or changed; an edit never makes a dirty document clean.
template <typename Apply>
Result<void> edit(State& state, std::string_view path, const Target& target, Apply&& apply) {
  if (target.tables > detail::max_nesting) {
    return Result<void>::Failure(
        path_error(ImFbErrorCode_DepthExceeded, path, "tables nest more than 64 levels deep"));
  }
  Node* node = &state.root;
  Node* anchor = nullptr;
  Node fresh;
  for (const Step& step : target.steps) {
    if (step.kind == Step::Kind::Field) {
      Node* child = &node->children[step.index];
      if (child->present) {
        node = child;
      } else if (!anchor) {
        fresh = detail::make_field(state.model, *step.field);
        anchor = child;
        node = &fresh;
      } else {
        *child = detail::make_field(state.model, *step.field);
        node = child;
      }
    } else if (step.kind == Step::Kind::Element && !step.type->is_inline()) {
      node = &node->children[step.index];
    }
  }
  const bool changed = apply(*node, target.offset);
  if (!anchor && !changed) return Result<void>::Success();
  if (anchor) *anchor = std::move(fresh);
  state.dirty = true;
  return Result<void>::Success();
}

// Compares wire bytes, so replacing 0.0 with -0.0 is a change.
Result<void> write_scalar(State& state, std::string_view path, const Target& target,
                          const Bytes& value) {
  return edit(state, path, target, [&](Node& node, std::size_t offset) {
    const auto stored = node.bytes.begin() + static_cast<Bytes::difference_type>(offset);
    if (std::equal(value.begin(), value.end(), stored)) return false;
    std::copy(value.begin(), value.end(), stored);
    return true;
  });
}

Error out_of_range(std::string_view path) {
  return path_error(ImFbErrorCode_OutOfRange, path, "the value does not fit the field");
}

// Checks shared by VectorErase and VectorSwap, which never create a vector.
Result<Target> resolve_elements(const State& state, std::string_view path, std::size_t a,
                                std::size_t b) {
  auto result = resolve_writable(state, path, ImFbFieldKind_Vector);
  if (!result) return result;
  const Target& target = result.Value();
  if (!target.node) {
    return Result<Target>::Failure(
        path_error(ImFbErrorCode_TypeMismatch, path, "the vector is absent"));
  }
  if (std::max(a, b) >= detail::vector_count(*target.node, target.element())) {
    return Result<Target>::Failure(path_error(ImFbErrorCode_UnknownPath, path, "no such element"));
  }
  return result;
}

FieldView make_view(const SchemaModel& model, const FieldInfo& field, const Node* node,
                    std::size_t offset) {
  FieldView view;
  view.Name = field.name;
  view.Kind = field.type.kind;
  view.Presence = node ? ImFbPresence_Present : ImFbPresence_Absent;
  view.Deprecated = field.deprecated;
  view.Required = field.required;
  if (!field.default_bytes.empty()) {
    view.DefaultText = field.optional_scalar
                            ? "null"
                            : format_scalar(model, field.type, field.default_bytes.data());
  }
  if (!node) return view;
  switch (field.type.kind) {
    case ImFbFieldKind_String:
      view.ValueText = node->bytes;
      break;
    case ImFbFieldKind_Vector:
      view.ValueText = '[' + std::to_string(detail::vector_count(*node, field.element)) + ']';
      break;
    case ImFbFieldKind_Struct:
    case ImFbFieldKind_Table:
      break;
    default:
      view.ValueText = format_scalar(model, field.type, node->bytes.data() + offset);
      break;
  }
  return view;
}

Result<Buffer> build(const State& state) {
  if (const std::string missing = detail::find_missing_required(state.model, state.root);
      !missing.empty()) {
    return Result<Buffer>::Failure(
        path_error(ImFbErrorCode_RequiredField, missing, "the required field is absent"));
  }
  auto bytes = detail::encode_buffer(state.model, state.root, state.options.SizePrefixed);
  if (!bytes) return Result<Buffer>::Failure(bytes.Error());
  return Result<Buffer>::Success({std::move(bytes).Value(), state.options.SizePrefixed});
}

// Copies and verifies the schema. Shared by Load and CreateEmpty.
Result<void> open_schema(State& state, std::span<const std::uint8_t> schema_bfbs) {
  const Error broken{ImFbErrorCode_InvalidSchema, "the schema is not a valid .bfbs buffer"};
  // The verifier asserts on larger input. Checked before paying for the copy.
  if (schema_bfbs.size() >= static_cast<std::size_t>(FLATBUFFERS_MAX_BUFFER_SIZE)) {
    return Result<void>::Failure(broken);
  }
  state.schema.assign(schema_bfbs.begin(), schema_bfbs.end());
  flatbuffers::Verifier verifier(state.schema.data(), state.schema.size());
  if (!reflection::VerifySchemaBuffer(verifier)) return Result<void>::Failure(broken);
  auto model = detail::compile_schema(*reflection::GetSchema(state.schema.data()));
  if (!model) return Result<void>::Failure(model.Error());
  state.model = std::move(model).Value();
  return Result<void>::Success();
}

}  // namespace

// --- Lifetime ----------------------------------------------------------------

Document::Document(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
Document::Document(Document&&) noexcept = default;
Document& Document::operator=(Document&&) noexcept = default;
Document::~Document() = default;

Result<Document> Document::Load(std::span<const std::uint8_t> schema_bfbs,
                                std::span<const std::uint8_t> data, LoadOptions options) {
  return guarded<Result<Document>>([&] {
    if (schema_bfbs.empty() || data.empty()) {
      return Result<Document>::Failure(
          {ImFbErrorCode_EmptyInput, schema_bfbs.empty() ? "the schema is empty" : "the data is empty"});
    }
    auto impl = std::make_unique<Impl>();
    impl->options = options;
    if (auto opened = open_schema(*impl, schema_bfbs); !opened) {
      return Result<Document>::Failure(opened.Error());
    }
    // verify_buffer checks this too, but only after the copy.
    if (data.size() >= static_cast<std::size_t>(FLATBUFFERS_MAX_BUFFER_SIZE)) {
      return Result<Document>::Failure({ImFbErrorCode_InvalidBuffer, "the buffer is too large"});
    }
    impl->baseline.assign(data.begin(), data.end());
    const auto& schema = *reflection::GetSchema(impl->schema.data());
    if (auto verified = detail::verify_buffer(schema, impl->model, impl->baseline, options);
        !verified) {
      return Result<Document>::Failure(verified.Error());
    }
    impl->root = detail::decode_buffer(impl->model, impl->baseline, options.SizePrefixed);
    // The reflection verifier lets a missing required string or vector pass.
    if (const std::string missing = detail::find_missing_required(impl->model, impl->root);
        !missing.empty()) {
      return Result<Document>::Failure(
          path_error(ImFbErrorCode_InvalidBuffer, missing, "the required field is absent"));
    }
    return Result<Document>::Success(Document(std::move(impl)));
  });
}

Result<Document> Document::CreateEmpty(std::span<const std::uint8_t> schema_bfbs,
                                        LoadOptions options) {
  return guarded<Result<Document>>([&] {
    if (schema_bfbs.empty()) {
      return Result<Document>::Failure({ImFbErrorCode_EmptyInput, "the schema is empty"});
    }
    auto impl = std::make_unique<Impl>();
    impl->options = options;
    if (auto opened = open_schema(*impl, schema_bfbs); !opened) {
      return Result<Document>::Failure(opened.Error());
    }
    impl->root = detail::make_empty(impl->model, impl->model.root);
    // Not build(): the root of an empty document may lack required fields.
    auto bytes = detail::encode_buffer(impl->model, impl->root, options.SizePrefixed);
    if (!bytes) return Result<Document>::Failure(bytes.Error());
    impl->baseline = std::move(bytes).Value();
    return Result<Document>::Success(Document(std::move(impl)));
  });
}

const LoadOptions& Document::Options() const { return impl_->options; }

bool Document::IsDirty() const noexcept { return impl_->dirty; }

void Document::Revert() {
  if (!impl_->dirty) return;
  try {
    impl_->root =
        detail::decode_buffer(impl_->model, impl_->baseline, impl_->options.SizePrefixed);
    impl_->dirty = false;
  } catch (...) {
    // Out of memory: the edits stay, and IsDirty() still reports them.
  }
}

Result<Buffer> Document::Rebuild() const {
  return guarded<Result<Buffer>>([&] { return build(*impl_); });
}

Result<Buffer> Document::RebuildAndCommit() {
  return guarded<Result<Buffer>>([&] {
    auto buffer = build(*impl_);
    if (!buffer) return buffer;
    std::vector<std::uint8_t> baseline = buffer.Value().Bytes;
    impl_->baseline = std::move(baseline);
    impl_->dirty = false;
    return buffer;
  });
}

std::span<const std::uint8_t> Document::SchemaBytes() const { return impl_->schema; }

std::span<const std::uint8_t> Document::BaselineBytes() const { return impl_->baseline; }

// --- Presence ----------------------------------------------------------------

Result<ImFbPresence> Document::Presence(std::string_view path) const {
  return guarded<Result<ImFbPresence>>([&] {
    auto target = resolve(*impl_, path);
    if (!target) return Result<ImFbPresence>::Failure(target.Error());
    return Result<ImFbPresence>::Success(target.Value().node ? ImFbPresence_Present : ImFbPresence_Absent);
  });
}

Result<void> Document::Clear(std::string_view path) {
  return guarded<Result<void>>([&] {
    auto result = resolve_writable(*impl_, path);
    if (!result) return Result<void>::Failure(result.Error());
    const Target& target = result.Value();
    if (target.last().kind != Step::Kind::Field) {
      return Result<void>::Failure(
          path_error(ImFbErrorCode_TypeMismatch, path, "only a table field can be cleared"));
    }
    if (target.last().field->required) {
      return Result<void>::Failure(
          path_error(ImFbErrorCode_RequiredField, path, "the field is required"));
    }
    if (!target.node) return Result<void>::Success();
    return edit(*impl_, path, target, [](Node& node, std::size_t) {
      node = Node{};
      return true;
    });
  });
}

Result<void> Document::SetPresent(std::string_view path) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path);
    if (!target) return Result<void>::Failure(target.Error());
    if (target.Value().last().kind != Step::Kind::Field) {
      return Result<void>::Failure(
          path_error(ImFbErrorCode_TypeMismatch, path, "only a table field can be absent"));
    }
    return edit(*impl_, path, target.Value(), [](Node&, std::size_t) { return false; });
  });
}

// --- Scalars, enums, and strings ---------------------------------------------

Result<bool> Document::GetBool(std::string_view path) const {
  return guarded<Result<bool>>([&] {
    auto target = resolve(*impl_, path, ImFbFieldKind_Bool);
    if (!target) return Result<bool>::Failure(target.Error());
    return Result<bool>::Success(*scalar_source(target.Value()) != 0);
  });
}

Result<void> Document::SetBool(std::string_view path, bool value) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path, ImFbFieldKind_Bool);
    if (!target) return Result<void>::Failure(target.Error());
    return write_scalar(*impl_, path, target.Value(), Bytes(1, value ? '\1' : '\0'));
  });
}

Result<std::int64_t> Document::GetInt(std::string_view path) const {
  return guarded<Result<std::int64_t>>([&] {
    auto target = resolve(*impl_, path, ImFbFieldKind_Int);
    if (!target) return Result<std::int64_t>::Failure(target.Error());
    return Result<std::int64_t>::Success(
        detail::load_integer(target.Value().type(), scalar_source(target.Value())));
  });
}

Result<void> Document::SetInt(std::string_view path, std::int64_t value) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path, ImFbFieldKind_Int);
    if (!target) return Result<void>::Failure(target.Error());
    const ValueType& type = target.Value().type();
    if (!fits_integer(type, value)) return Result<void>::Failure(out_of_range(path));
    return write_scalar(*impl_, path, target.Value(), integer_bytes(type, value));
  });
}

Result<std::uint64_t> Document::GetUInt(std::string_view path) const {
  return guarded<Result<std::uint64_t>>([&] {
    auto target = resolve(*impl_, path, ImFbFieldKind_UInt);
    if (!target) return Result<std::uint64_t>::Failure(target.Error());
    return Result<std::uint64_t>::Success(static_cast<std::uint64_t>(
        detail::load_integer(target.Value().type(), scalar_source(target.Value()))));
  });
}

Result<void> Document::SetUInt(std::string_view path, std::uint64_t value) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path, ImFbFieldKind_UInt);
    if (!target) return Result<void>::Failure(target.Error());
    const ValueType& type = target.Value().type();
    if (!fits_integer(type, value)) return Result<void>::Failure(out_of_range(path));
    return write_scalar(*impl_, path, target.Value(), integer_bytes(type, value));
  });
}

Result<double> Document::GetReal(std::string_view path) const {
  return guarded<Result<double>>([&] {
    auto target = resolve(*impl_, path, ImFbFieldKind_Float);
    if (!target) return Result<double>::Failure(target.Error());
    const char* source = scalar_source(target.Value());
    return Result<double>::Success(target.Value().type().base == reflection::Float
                                       ? static_cast<double>(detail::load_scalar<float>(source))
                                       : detail::load_scalar<double>(source));
  });
}

Result<void> Document::SetReal(std::string_view path, double value) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path, ImFbFieldKind_Float);
    if (!target) return Result<void>::Failure(target.Error());
    if (target.Value().type().base == reflection::Double) {
      return write_scalar(*impl_, path, target.Value(), detail::store_scalar(value));
    }
    if (!detail::fits_float(value)) return Result<void>::Failure(out_of_range(path));
    return write_scalar(*impl_, path, target.Value(),
                        detail::store_scalar(static_cast<float>(value)));
  });
}

Result<std::string> Document::GetString(std::string_view path) const {
  return guarded<Result<std::string>>([&] {
    auto target = resolve(*impl_, path, ImFbFieldKind_String);
    if (!target) return Result<std::string>::Failure(target.Error());
    const Node* node = target.Value().node;
    return Result<std::string>::Success(node ? node->bytes : std::string());
  });
}

Result<void> Document::SetString(std::string_view path, std::string_view value) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path, ImFbFieldKind_String);
    if (!target) return Result<void>::Failure(target.Error());
    Bytes bytes(value);
    return edit(*impl_, path, target.Value(), [&](Node& node, std::size_t) {
      if (node.bytes == bytes) return false;
      node.bytes = std::move(bytes);
      return true;
    });
  });
}

Result<std::string> Document::GetEnumName(std::string_view path) const {
  return guarded<Result<std::string>>([&] {
    auto target = resolve(*impl_, path, ImFbFieldKind_Enum);
    if (!target) return Result<std::string>::Failure(target.Error());
    return Result<std::string>::Success(detail::format_scalar(
        impl_->model, target.Value().type(), scalar_source(target.Value())));
  });
}

Result<std::int64_t> Document::GetEnumValue(std::string_view path) const {
  return guarded<Result<std::int64_t>>([&] {
    auto target = resolve(*impl_, path, ImFbFieldKind_Enum);
    if (!target) return Result<std::int64_t>::Failure(target.Error());
    return Result<std::int64_t>::Success(
        detail::load_integer(target.Value().type(), scalar_source(target.Value())));
  });
}

Result<void> Document::SetEnum(std::string_view path, std::string_view enumerator_name) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path, ImFbFieldKind_Enum);
    if (!target) return Result<void>::Failure(target.Error());
    const ValueType& type = target.Value().type();
    const auto& values = impl_->model.enums[type.index].values;
    const auto found = std::find_if(values.begin(), values.end(), [&](const auto& value) {
      return value.first == enumerator_name;
    });
    if (found == values.end()) {
      return Result<void>::Failure(
          path_error(ImFbErrorCode_TypeMismatch, path, "no such enumerator"));
    }
    return write_scalar(*impl_, path, target.Value(), integer_bytes(type, found->second));
  });
}

Result<std::vector<std::string>> Document::EnumNames(std::string_view path) const {
  using Names = std::vector<std::string>;
  return guarded<Result<Names>>([&] {
    auto target = resolve(*impl_, path, ImFbFieldKind_Enum);
    if (!target) return Result<Names>::Failure(target.Error());
    const ValueType& type = target.Value().type();
    Names names;
    for (const auto& value : impl_->model.enums[type.index].values) names.push_back(value.first);
    return Result<Names>::Success(std::move(names));
  });
}

// --- Vectors -----------------------------------------------------------------

Result<std::size_t> Document::VectorSize(std::string_view path) const {
  return guarded<Result<std::size_t>>([&] {
    auto target = resolve(*impl_, path, ImFbFieldKind_Vector);
    if (!target) return Result<std::size_t>::Failure(target.Error());
    const Node* node = target.Value().node;
    return Result<std::size_t>::Success(
        node ? detail::vector_count(*node, target.Value().element()) : 0);
  });
}

Result<void> Document::VectorResize(std::string_view path, std::size_t size) {
  return guarded<Result<void>>([&] {
    auto result = resolve_writable(*impl_, path, ImFbFieldKind_Vector);
    if (!result) return Result<void>::Failure(result.Error());
    Target& target = result.Value();
    const ValueType& element = target.element();
    if (size > static_cast<std::size_t>(FLATBUFFERS_MAX_BUFFER_SIZE) / element.size) {
      return Result<void>::Failure(out_of_range(path));
    }
    // New elements sit one table deeper than the vector.
    if (element.kind == ImFbFieldKind_Table && size > 0) ++target.tables;
    return edit(*impl_, path, target, [&](Node& node, std::size_t) {
      if (size == detail::vector_count(node, element)) return false;
      if (element.is_inline()) {
        node.bytes.resize(size * element.size, '\0');
      } else if (size <= node.children.size()) {
        node.children.erase(
            node.children.begin() + static_cast<std::ptrdiff_t>(size), node.children.end());
      } else {
        // Everything that may throw happens before the vector changes.
        std::vector<Node> added(size - node.children.size(),
                                detail::make_empty(impl_->model, element));
        node.children.reserve(size);
        std::move(added.begin(), added.end(), std::back_inserter(node.children));
      }
      return true;
    });
  });
}

Result<void> Document::VectorErase(std::string_view path, std::size_t index) {
  return guarded<Result<void>>([&] {
    auto target = resolve_elements(*impl_, path, index, index);
    if (!target) return Result<void>::Failure(target.Error());
    const ValueType& element = target.Value().element();
    return edit(*impl_, path, target.Value(), [&](Node& node, std::size_t) {
      if (element.is_inline()) {
        node.bytes.erase(index * element.size, element.size);
      } else {
        node.children.erase(node.children.begin() + static_cast<std::ptrdiff_t>(index));
      }
      return true;
    });
  });
}

Result<void> Document::VectorSwap(std::string_view path, std::size_t a, std::size_t b) {
  return guarded<Result<void>>([&] {
    auto target = resolve_elements(*impl_, path, a, b);
    if (!target) return Result<void>::Failure(target.Error());
    const ValueType& element = target.Value().element();
    return edit(*impl_, path, target.Value(), [&](Node& node, std::size_t) {
      if (a == b) return false;
      if (element.is_inline()) {
        char* const bytes = node.bytes.data();
        std::swap_ranges(bytes + a * element.size, bytes + (a + 1) * element.size,
                         bytes + b * element.size);
      } else {
        std::swap(node.children[a], node.children[b]);
      }
      return true;
    });
  });
}

// --- Listing -----------------------------------------------------------------

Result<std::vector<FieldView>> Document::Fields(std::string_view object_path) const {
  using Views = std::vector<FieldView>;
  return guarded<Result<Views>>([&] {
    const ValueType* type = &impl_->model.root;
    const Node* node = &impl_->root;
    std::size_t offset = 0;
    if (!object_path.empty()) {
      auto target = resolve(*impl_, object_path);
      if (!target) return Result<Views>::Failure(target.Error());
      type = &target.Value().type();
      node = target.Value().node;
      offset = target.Value().offset;
    }
    if (type->kind != ImFbFieldKind_Table && type->kind != ImFbFieldKind_Struct) {
      return Result<Views>::Failure(path_error(ImFbErrorCode_TypeMismatch, object_path,
                                               "the field is not a table or struct"));
    }
    const auto& fields = impl_->model.objects[type->index].fields;
    Views views;
    views.reserve(fields.size());
    for (std::size_t i = 0; i < fields.size(); ++i) {
      if (type->kind == ImFbFieldKind_Struct) {
        views.push_back(make_view(impl_->model, fields[i], node, offset + fields[i].offset));
      } else {
        const Node* child = node && node->children[i].present ? &node->children[i] : nullptr;
        views.push_back(make_view(impl_->model, fields[i], child, 0));
      }
    }
    return Result<Views>::Success(std::move(views));
  });
}

}  // namespace ImFlatBuffers
