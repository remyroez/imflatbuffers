#include "imflatbuffers/document.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <exception>
#include <iterator>
#include <limits>
#include <new>
#include <type_traits>
#include <utility>

#include "document_impl.hpp"
#include "scalar.hpp"

namespace imflatbuffers {
namespace {

using detail::Bytes;
using detail::FieldInfo;
using detail::Node;
using detail::SchemaModel;
using detail::State;
using detail::ValueType;

// Committing an edit relies on moving nodes without throwing.
static_assert(std::is_nothrow_move_constructible_v<Node> &&
              std::is_nothrow_move_assignable_v<Node>);

// The public API reports every failure as an Error, including allocation.
template <typename R, typename Body>
R guarded(Body&& body) {
  try {
    return body();
  } catch (const std::bad_alloc&) {
    return R::failure({ErrorCode::Internal, "out of memory"});
  } catch (...) {
    return R::failure({ErrorCode::Internal, "exception"});
  }
}

Error path_error(ErrorCode code, std::string_view path, std::string_view reason) {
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
  FieldKind kind() const { return steps.back().type->kind; }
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
    return Result<Target>::success(std::move(target_));
  }

 private:
  Result<Target> fail(std::string_view reason) const {
    return Result<Target>::failure(path_error(ErrorCode::UnknownPath, path_, reason));
  }

  bool enter_name(std::string_view name) {
    if (type_->kind != FieldKind::Table && type_->kind != FieldKind::Struct) return false;
    const auto& fields = model_.objects[type_->index].fields;
    const auto found = std::find_if(fields.begin(), fields.end(),
                                    [&](const FieldInfo& field) { return field.name == name; });
    if (found == fields.end()) return false;
    const auto index = static_cast<std::size_t>(found - fields.begin());
    const bool member = type_->kind == FieldKind::Struct;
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
    if (type_->kind != FieldKind::Vector) return false;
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
    if (type_->kind == FieldKind::Table) ++target_.tables;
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

Result<Target> require_kind(Result<Target> target, std::string_view path, FieldKind kind) {
  if (target && target.value().kind() != kind) {
    return Result<Target>::failure(
        path_error(ErrorCode::TypeMismatch, path, "the field has another type"));
  }
  return target;
}

Result<Target> resolve(const State& state, std::string_view path, FieldKind kind) {
  return require_kind(resolve(state, path), path, kind);
}

// For writes. A deprecated field answers ReadOnly even when the type is wrong.
Result<Target> resolve_writable(const State& state, std::string_view path) {
  auto target = resolve(state, path);
  if (target && target.value().read_only) {
    return Result<Target>::failure(
        path_error(ErrorCode::ReadOnly, path, "the field is deprecated"));
  }
  return target;
}

Result<Target> resolve_writable(const State& state, std::string_view path, FieldKind kind) {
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
// apply(Node&, offset). New nodes are built aside and moved in last, so nothing
// changes when an allocation fails. `apply` must give the same guarantee.
template <typename Apply>
Result<void> edit(State& state, std::string_view path, const Target& target, Apply&& apply) {
  if (target.tables > detail::max_nesting) {
    return Result<void>::failure(
        path_error(ErrorCode::DepthExceeded, path, "tables nest more than 64 levels deep"));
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
  apply(*node, target.offset);
  if (anchor) *anchor = std::move(fresh);
  state.dirty = true;
  return Result<void>::success();
}

Result<void> write_scalar(State& state, std::string_view path, const Target& target,
                          const Bytes& value) {
  return edit(state, path, target, [&](Node& node, std::size_t offset) {
    std::copy(value.begin(), value.end(),
              node.bytes.begin() + static_cast<Bytes::difference_type>(offset));
  });
}

Error out_of_range(std::string_view path) {
  return path_error(ErrorCode::OutOfRange, path, "the value does not fit the field");
}

// Checks shared by vector_erase and vector_swap, which never create a vector.
Result<Target> resolve_elements(const State& state, std::string_view path, std::size_t a,
                                std::size_t b) {
  auto result = resolve_writable(state, path, FieldKind::Vector);
  if (!result) return result;
  const Target& target = result.value();
  if (!target.node) {
    return Result<Target>::failure(
        path_error(ErrorCode::TypeMismatch, path, "the vector is absent"));
  }
  if (std::max(a, b) >= detail::vector_count(*target.node, target.element())) {
    return Result<Target>::failure(path_error(ErrorCode::UnknownPath, path, "no such element"));
  }
  return result;
}

FieldView make_view(const SchemaModel& model, const FieldInfo& field, const Node* node,
                    std::size_t offset) {
  FieldView view;
  view.name = field.name;
  view.kind = field.type.kind;
  view.presence = node ? Presence::Present : Presence::Absent;
  view.deprecated = field.deprecated;
  view.required = field.required;
  if (!field.default_bytes.empty()) {
    view.default_text = field.optional_scalar
                            ? "null"
                            : format_scalar(model, field.type, field.default_bytes.data());
  }
  if (!node) return view;
  switch (field.type.kind) {
    case FieldKind::String:
      view.value_text = node->bytes;
      break;
    case FieldKind::Vector:
      view.value_text = '[' + std::to_string(detail::vector_count(*node, field.element)) + ']';
      break;
    case FieldKind::Struct:
    case FieldKind::Table:
      break;
    default:
      view.value_text = format_scalar(model, field.type, node->bytes.data() + offset);
      break;
  }
  return view;
}

Result<Buffer> build(const State& state) {
  if (const std::string missing = detail::find_missing_required(state.model, state.root);
      !missing.empty()) {
    return Result<Buffer>::failure(
        path_error(ErrorCode::RequiredField, missing, "the required field is absent"));
  }
  auto bytes = detail::encode_buffer(state.model, state.root, state.options.size_prefixed);
  if (!bytes) return Result<Buffer>::failure(bytes.error());
  return Result<Buffer>::success({std::move(bytes).value(), state.options.size_prefixed});
}

// Copies and verifies the schema. Shared by load and create_empty.
Result<void> open_schema(State& state, std::span<const std::uint8_t> schema_bfbs) {
  state.schema.assign(schema_bfbs.begin(), schema_bfbs.end());
  const Error broken{ErrorCode::InvalidSchema, "the schema is not a valid .bfbs buffer"};
  // The verifier asserts on larger input.
  if (state.schema.size() >= static_cast<std::size_t>(FLATBUFFERS_MAX_BUFFER_SIZE)) {
    return Result<void>::failure(broken);
  }
  flatbuffers::Verifier verifier(state.schema.data(), state.schema.size());
  if (!reflection::VerifySchemaBuffer(verifier)) return Result<void>::failure(broken);
  auto model = detail::compile_schema(*reflection::GetSchema(state.schema.data()));
  if (!model) return Result<void>::failure(model.error());
  state.model = std::move(model).value();
  return Result<void>::success();
}

}  // namespace

// --- Lifetime ----------------------------------------------------------------

Document::Document(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
Document::Document(Document&&) noexcept = default;
Document& Document::operator=(Document&&) noexcept = default;
Document::~Document() = default;

Result<Document> Document::load(std::span<const std::uint8_t> schema_bfbs,
                                std::span<const std::uint8_t> data, LoadOptions options) {
  return guarded<Result<Document>>([&] {
    if (schema_bfbs.empty() || data.empty()) {
      return Result<Document>::failure(
          {ErrorCode::EmptyInput, schema_bfbs.empty() ? "the schema is empty" : "the data is empty"});
    }
    auto impl = std::make_unique<Impl>();
    impl->options = options;
    if (auto opened = open_schema(*impl, schema_bfbs); !opened) {
      return Result<Document>::failure(opened.error());
    }
    impl->baseline.assign(data.begin(), data.end());
    const auto& schema = *reflection::GetSchema(impl->schema.data());
    if (auto verified = detail::verify_buffer(schema, impl->model, impl->baseline, options);
        !verified) {
      return Result<Document>::failure(verified.error());
    }
    impl->root = detail::decode_buffer(impl->model, impl->baseline, options.size_prefixed);
    // The reflection verifier lets a missing required string or vector pass.
    if (const std::string missing = detail::find_missing_required(impl->model, impl->root);
        !missing.empty()) {
      return Result<Document>::failure(
          path_error(ErrorCode::InvalidBuffer, missing, "the required field is absent"));
    }
    return Result<Document>::success(Document(std::move(impl)));
  });
}

Result<Document> Document::create_empty(std::span<const std::uint8_t> schema_bfbs,
                                        LoadOptions options) {
  return guarded<Result<Document>>([&] {
    if (schema_bfbs.empty()) {
      return Result<Document>::failure({ErrorCode::EmptyInput, "the schema is empty"});
    }
    auto impl = std::make_unique<Impl>();
    impl->options = options;
    if (auto opened = open_schema(*impl, schema_bfbs); !opened) {
      return Result<Document>::failure(opened.error());
    }
    impl->root = detail::make_empty(impl->model, impl->model.root);
    // Not build(): the root of an empty document may lack required fields.
    auto bytes = detail::encode_buffer(impl->model, impl->root, options.size_prefixed);
    if (!bytes) return Result<Document>::failure(bytes.error());
    impl->baseline = std::move(bytes).value();
    return Result<Document>::success(Document(std::move(impl)));
  });
}

const LoadOptions& Document::options() const { return impl_->options; }

bool Document::dirty() const noexcept { return impl_->dirty; }

void Document::revert() {
  if (!impl_->dirty) return;
  try {
    impl_->root =
        detail::decode_buffer(impl_->model, impl_->baseline, impl_->options.size_prefixed);
    impl_->dirty = false;
  } catch (...) {
    // Out of memory: the edits stay, and dirty() still reports them.
  }
}

Result<Buffer> Document::rebuild() const {
  return guarded<Result<Buffer>>([&] { return build(*impl_); });
}

Result<Buffer> Document::rebuild_and_commit() {
  return guarded<Result<Buffer>>([&] {
    auto buffer = build(*impl_);
    if (!buffer) return buffer;
    std::vector<std::uint8_t> baseline = buffer.value().bytes;
    impl_->baseline = std::move(baseline);
    impl_->dirty = false;
    return buffer;
  });
}

std::span<const std::uint8_t> Document::schema_bytes() const { return impl_->schema; }

std::span<const std::uint8_t> Document::baseline_bytes() const { return impl_->baseline; }

// --- Presence ----------------------------------------------------------------

Result<Presence> Document::presence(std::string_view path) const {
  return guarded<Result<Presence>>([&] {
    auto target = resolve(*impl_, path);
    if (!target) return Result<Presence>::failure(target.error());
    return Result<Presence>::success(target.value().node ? Presence::Present : Presence::Absent);
  });
}

Result<void> Document::clear(std::string_view path) {
  return guarded<Result<void>>([&] {
    auto result = resolve_writable(*impl_, path);
    if (!result) return Result<void>::failure(result.error());
    const Target& target = result.value();
    if (target.last().kind != Step::Kind::Field) {
      return Result<void>::failure(
          path_error(ErrorCode::TypeMismatch, path, "only a table field can be cleared"));
    }
    if (target.last().field->required) {
      return Result<void>::failure(
          path_error(ErrorCode::RequiredField, path, "the field is required"));
    }
    if (target.node) {
      return edit(*impl_, path, target, [](Node& node, std::size_t) { node = Node{}; });
    }
    impl_->dirty = true;
    return Result<void>::success();
  });
}

Result<void> Document::set_present(std::string_view path) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path);
    if (!target) return Result<void>::failure(target.error());
    if (target.value().last().kind != Step::Kind::Field) {
      return Result<void>::failure(
          path_error(ErrorCode::TypeMismatch, path, "only a table field can be absent"));
    }
    return edit(*impl_, path, target.value(), [](Node&, std::size_t) {});
  });
}

// --- Scalars, enums, and strings ---------------------------------------------

Result<bool> Document::get_bool(std::string_view path) const {
  return guarded<Result<bool>>([&] {
    auto target = resolve(*impl_, path, FieldKind::Bool);
    if (!target) return Result<bool>::failure(target.error());
    return Result<bool>::success(*scalar_source(target.value()) != 0);
  });
}

Result<void> Document::set_bool(std::string_view path, bool value) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path, FieldKind::Bool);
    if (!target) return Result<void>::failure(target.error());
    return write_scalar(*impl_, path, target.value(), Bytes(1, value ? '\1' : '\0'));
  });
}

Result<std::int64_t> Document::get_int(std::string_view path) const {
  return guarded<Result<std::int64_t>>([&] {
    auto target = resolve(*impl_, path, FieldKind::Int);
    if (!target) return Result<std::int64_t>::failure(target.error());
    return Result<std::int64_t>::success(
        detail::load_integer(target.value().type(), scalar_source(target.value())));
  });
}

Result<void> Document::set_int(std::string_view path, std::int64_t value) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path, FieldKind::Int);
    if (!target) return Result<void>::failure(target.error());
    const ValueType& type = target.value().type();
    if (!fits_integer(type, value)) return Result<void>::failure(out_of_range(path));
    return write_scalar(*impl_, path, target.value(), integer_bytes(type, value));
  });
}

Result<std::uint64_t> Document::get_uint(std::string_view path) const {
  return guarded<Result<std::uint64_t>>([&] {
    auto target = resolve(*impl_, path, FieldKind::UInt);
    if (!target) return Result<std::uint64_t>::failure(target.error());
    return Result<std::uint64_t>::success(static_cast<std::uint64_t>(
        detail::load_integer(target.value().type(), scalar_source(target.value()))));
  });
}

Result<void> Document::set_uint(std::string_view path, std::uint64_t value) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path, FieldKind::UInt);
    if (!target) return Result<void>::failure(target.error());
    const ValueType& type = target.value().type();
    if (!fits_integer(type, value)) return Result<void>::failure(out_of_range(path));
    return write_scalar(*impl_, path, target.value(), integer_bytes(type, value));
  });
}

Result<double> Document::get_real(std::string_view path) const {
  return guarded<Result<double>>([&] {
    auto target = resolve(*impl_, path, FieldKind::Float);
    if (!target) return Result<double>::failure(target.error());
    const char* source = scalar_source(target.value());
    return Result<double>::success(target.value().type().base == reflection::Float
                                       ? static_cast<double>(detail::load_scalar<float>(source))
                                       : detail::load_scalar<double>(source));
  });
}

Result<void> Document::set_real(std::string_view path, double value) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path, FieldKind::Float);
    if (!target) return Result<void>::failure(target.error());
    if (target.value().type().base == reflection::Double) {
      return write_scalar(*impl_, path, target.value(), detail::store_scalar(value));
    }
    if (!detail::fits_float(value)) return Result<void>::failure(out_of_range(path));
    return write_scalar(*impl_, path, target.value(),
                        detail::store_scalar(static_cast<float>(value)));
  });
}

Result<std::string> Document::get_string(std::string_view path) const {
  return guarded<Result<std::string>>([&] {
    auto target = resolve(*impl_, path, FieldKind::String);
    if (!target) return Result<std::string>::failure(target.error());
    const Node* node = target.value().node;
    return Result<std::string>::success(node ? node->bytes : std::string());
  });
}

Result<void> Document::set_string(std::string_view path, std::string_view value) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path, FieldKind::String);
    if (!target) return Result<void>::failure(target.error());
    Bytes bytes(value);
    return edit(*impl_, path, target.value(),
                [&](Node& node, std::size_t) { node.bytes = std::move(bytes); });
  });
}

Result<std::string> Document::get_enum_name(std::string_view path) const {
  return guarded<Result<std::string>>([&] {
    auto target = resolve(*impl_, path, FieldKind::Enum);
    if (!target) return Result<std::string>::failure(target.error());
    return Result<std::string>::success(detail::format_scalar(
        impl_->model, target.value().type(), scalar_source(target.value())));
  });
}

Result<std::int64_t> Document::get_enum_value(std::string_view path) const {
  return guarded<Result<std::int64_t>>([&] {
    auto target = resolve(*impl_, path, FieldKind::Enum);
    if (!target) return Result<std::int64_t>::failure(target.error());
    return Result<std::int64_t>::success(
        detail::load_integer(target.value().type(), scalar_source(target.value())));
  });
}

Result<void> Document::set_enum(std::string_view path, std::string_view enumerator_name) {
  return guarded<Result<void>>([&] {
    auto target = resolve_writable(*impl_, path, FieldKind::Enum);
    if (!target) return Result<void>::failure(target.error());
    const ValueType& type = target.value().type();
    const auto& values = impl_->model.enums[type.index].values;
    const auto found = std::find_if(values.begin(), values.end(), [&](const auto& value) {
      return value.first == enumerator_name;
    });
    if (found == values.end()) {
      return Result<void>::failure(
          path_error(ErrorCode::TypeMismatch, path, "no such enumerator"));
    }
    return write_scalar(*impl_, path, target.value(), integer_bytes(type, found->second));
  });
}

Result<std::vector<std::string>> Document::enum_names(std::string_view path) const {
  using Names = std::vector<std::string>;
  return guarded<Result<Names>>([&] {
    auto target = resolve(*impl_, path, FieldKind::Enum);
    if (!target) return Result<Names>::failure(target.error());
    const ValueType& type = target.value().type();
    Names names;
    for (const auto& value : impl_->model.enums[type.index].values) names.push_back(value.first);
    return Result<Names>::success(std::move(names));
  });
}

// --- Vectors -----------------------------------------------------------------

Result<std::size_t> Document::vector_size(std::string_view path) const {
  return guarded<Result<std::size_t>>([&] {
    auto target = resolve(*impl_, path, FieldKind::Vector);
    if (!target) return Result<std::size_t>::failure(target.error());
    const Node* node = target.value().node;
    return Result<std::size_t>::success(
        node ? detail::vector_count(*node, target.value().element()) : 0);
  });
}

Result<void> Document::vector_resize(std::string_view path, std::size_t size) {
  return guarded<Result<void>>([&] {
    auto result = resolve_writable(*impl_, path, FieldKind::Vector);
    if (!result) return Result<void>::failure(result.error());
    Target& target = result.value();
    const ValueType& element = target.element();
    if (size > static_cast<std::size_t>(FLATBUFFERS_MAX_BUFFER_SIZE) / element.size) {
      return Result<void>::failure(out_of_range(path));
    }
    // New elements sit one table deeper than the vector.
    if (element.kind == FieldKind::Table && size > 0) ++target.tables;
    return edit(*impl_, path, target, [&](Node& node, std::size_t) {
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
    });
  });
}

Result<void> Document::vector_erase(std::string_view path, std::size_t index) {
  return guarded<Result<void>>([&] {
    auto target = resolve_elements(*impl_, path, index, index);
    if (!target) return Result<void>::failure(target.error());
    const ValueType& element = target.value().element();
    return edit(*impl_, path, target.value(), [&](Node& node, std::size_t) {
      if (element.is_inline()) {
        node.bytes.erase(index * element.size, element.size);
      } else {
        node.children.erase(node.children.begin() + static_cast<std::ptrdiff_t>(index));
      }
    });
  });
}

Result<void> Document::vector_swap(std::string_view path, std::size_t a, std::size_t b) {
  return guarded<Result<void>>([&] {
    auto target = resolve_elements(*impl_, path, a, b);
    if (!target) return Result<void>::failure(target.error());
    const ValueType& element = target.value().element();
    return edit(*impl_, path, target.value(), [&](Node& node, std::size_t) {
      if (a == b) return;
      if (element.is_inline()) {
        char* const bytes = node.bytes.data();
        std::swap_ranges(bytes + a * element.size, bytes + (a + 1) * element.size,
                         bytes + b * element.size);
      } else {
        std::swap(node.children[a], node.children[b]);
      }
    });
  });
}

// --- Listing -----------------------------------------------------------------

Result<std::vector<FieldView>> Document::fields(std::string_view object_path) const {
  using Views = std::vector<FieldView>;
  return guarded<Result<Views>>([&] {
    const ValueType* type = &impl_->model.root;
    const Node* node = &impl_->root;
    std::size_t offset = 0;
    if (!object_path.empty()) {
      auto target = resolve(*impl_, object_path);
      if (!target) return Result<Views>::failure(target.error());
      type = &target.value().type();
      node = target.value().node;
      offset = target.value().offset;
    }
    if (type->kind != FieldKind::Table && type->kind != FieldKind::Struct) {
      return Result<Views>::failure(path_error(ErrorCode::TypeMismatch, object_path,
                                               "the field is not a table or struct"));
    }
    const auto& fields = impl_->model.objects[type->index].fields;
    Views views;
    views.reserve(fields.size());
    for (std::size_t i = 0; i < fields.size(); ++i) {
      if (type->kind == FieldKind::Struct) {
        views.push_back(make_view(impl_->model, fields[i], node, offset + fields[i].offset));
      } else {
        const Node* child = node && node->children[i].present ? &node->children[i] : nullptr;
        views.push_back(make_view(impl_->model, fields[i], child, 0));
      }
    }
    return Result<Views>::success(std::move(views));
  });
}

}  // namespace imflatbuffers
