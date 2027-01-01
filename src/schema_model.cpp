#include "schema_model.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <optional>
#include <type_traits>

#include "scalar.hpp"

namespace ImFlatBuffers::detail {
namespace {

Error invalid(std::string detail) { return {ImFbErrorCode_InvalidSchema, std::move(detail)}; }

bool is_deferred_type(reflection::BaseType base) {
  return base == reflection::UType || base == reflection::Union || base == reflection::Array ||
         base == reflection::Vector64;
}

// Reads a BaseType as the byte it is stored in. The generated accessors convert
// to the enum first, which is undefined for the values a broken schema can hold.
std::optional<reflection::BaseType> read_base_type(const reflection::Type& type,
                                                   flatbuffers::voffset_t field) {
  const auto raw =
      reinterpret_cast<const flatbuffers::Table&>(type).GetField<std::int8_t>(field, 0);
  if (raw < 0 || raw >= reflection::MaxBaseType) return std::nullopt;
  return static_cast<reflection::BaseType>(raw);
}

class Compiler {
 public:
  explicit Compiler(const reflection::Schema& schema) : schema_(schema) {}

  Result<SchemaModel> run() {
    read_enums();
    if (auto error = read_objects()) return Result<SchemaModel>::Failure(std::move(*error));
    heights_.assign(model_.objects.size(), 0);
    for (std::size_t i = 0; i < model_.objects.size(); ++i) {
      if (!model_.objects[i].is_struct) continue;
      if (auto error = measure_struct(i, 1)) return Result<SchemaModel>::Failure(std::move(*error));
    }
    if (auto error = read_root()) return Result<SchemaModel>::Failure(std::move(*error));
    if (const auto* identifier = schema_.file_ident();
        identifier && identifier->size() == flatbuffers::kFileIdentifierLength) {
      model_.identifier = identifier->str();
      // FlatBufferBuilder takes the identifier as a C string.
      if (model_.identifier.find('\0') != std::string::npos) {
        return Result<SchemaModel>::Failure(invalid("file_identifier contains a null byte"));
      }
    }
    return Result<SchemaModel>::Success(std::move(model_));
  }

 private:
  void read_enums() {
    for (const auto* source : *schema_.enums()) {
      EnumInfo info;
      info.name = source->name()->str();
      for (const auto* value : *source->values()) {
        info.values.emplace_back(value->name()->str(), value->value());
      }
      model_.enums.push_back(std::move(info));
    }
  }

  std::optional<Error> read_objects() {
    // Layouts first: a field type may refer to an object that comes later.
    for (const auto* source : *schema_.objects()) {
      ObjectInfo info;
      info.name = source->name()->str();
      info.is_struct = source->is_struct();
      if (info.is_struct) {
        const int align = source->minalign();
        const int size = source->bytesize();
        if (align < 1 || align > FLATBUFFERS_MAX_ALIGNMENT || (align & (align - 1)) != 0 ||
            size < 1 || size % align != 0) {
          return invalid("struct " + info.name + " has an invalid layout");
        }
        info.size = static_cast<std::size_t>(size);
        info.align = static_cast<std::size_t>(align);
      }
      model_.objects.push_back(std::move(info));
    }
    for (std::size_t i = 0; i < model_.objects.size(); ++i) {
      const auto* source = schema_.objects()->Get(static_cast<flatbuffers::uoffset_t>(i));
      if (auto error = read_fields(*source, model_.objects[i])) return error;
    }
    return std::nullopt;
  }

  std::optional<Error> read_fields(const reflection::Object& source, ObjectInfo& object) {
    for (const auto* field : *source.fields()) {
      FieldInfo info;
      info.name = field->name()->str();
      info.offset = field->offset();
      info.deprecated = field->deprecated();
      info.required = field->required();
      const std::string where = object.name + "." + info.name;

      const auto base = read_base_type(*field->type(), reflection::Type::VT_BASE_TYPE);
      const auto element = read_base_type(*field->type(), reflection::Type::VT_ELEMENT);
      if (!base || !element) return invalid(where + " has an invalid type");
      if (is_deferred_type(*base) || is_deferred_type(*element) || field->offset64()) {
        return Error{ImFbErrorCode_UnsupportedType,
                     where + " is a union, a fixed-length array, or a 64-bit offset"};
      }
      const int index = field->type()->index();
      if (!resolve_type(*base, index, info.type)) {
        return invalid(where + " has an invalid type");
      }
      if (info.type.kind == ImFbFieldKind_Vector &&
          (!resolve_type(*element, index, info.element) ||
           info.element.kind == ImFbFieldKind_Vector)) {
        return invalid(where + " has an invalid element type");
      }
      if (object.is_struct) {
        if (!info.type.is_inline() || info.offset + info.type.size > object.size) {
          return invalid(where + " does not fit its struct");
        }
      } else if (info.offset != 4 + 2 * static_cast<std::size_t>(field->id())) {
        return invalid(where + " has an invalid vtable offset");
      } else if (info.offset > max_field_offset) {
        return invalid(where + " lies past the largest possible vtable");
      }
      if (info.type.is_inline() && info.type.kind != ImFbFieldKind_Struct) {
        info.optional_scalar = field->optional();
        info.default_bytes = default_bytes(*field, info.type);
      }
      object.fields.push_back(std::move(info));
    }

    // The schema sorts fields by name. Offsets follow declaration order.
    std::sort(object.fields.begin(), object.fields.end(),
              [](const FieldInfo& a, const FieldInfo& b) { return a.offset < b.offset; });
    for (std::size_t i = 1; i < object.fields.size(); ++i) {
      const auto& previous = object.fields[i - 1];
      const std::size_t end = previous.offset + (object.is_struct ? previous.type.size : 2);
      if (object.fields[i].offset < end) {
        return invalid(object.name + "." + object.fields[i].name + " overlaps another field");
      }
    }
    return std::nullopt;
  }

  bool resolve_type(reflection::BaseType base, int index, ValueType& type) const {
    type.base = base;
    if (base == reflection::Obj) {
      if (index < 0 || static_cast<std::size_t>(index) >= model_.objects.size()) return false;
      type.index = static_cast<std::size_t>(index);
      const ObjectInfo& object = model_.objects[type.index];
      type.kind = object.is_struct ? ImFbFieldKind_Struct : ImFbFieldKind_Table;
      type.size = object.is_struct ? object.size : sizeof(flatbuffers::uoffset_t);
      type.align = object.is_struct ? object.align : sizeof(flatbuffers::uoffset_t);
      return true;
    }
    switch (base) {
      case reflection::Bool:
        type.kind = ImFbFieldKind_Bool;
        break;
      case reflection::Byte:
      case reflection::Short:
      case reflection::Int:
      case reflection::Long:
        type.kind = ImFbFieldKind_Int;
        break;
      case reflection::UByte:
      case reflection::UShort:
      case reflection::UInt:
      case reflection::ULong:
        type.kind = ImFbFieldKind_UInt;
        break;
      case reflection::Float:
      case reflection::Double:
        type.kind = ImFbFieldKind_Float;
        break;
      case reflection::String:
        type.kind = ImFbFieldKind_String;
        break;
      case reflection::Vector:
        type.kind = ImFbFieldKind_Vector;
        break;
      default:
        return false;
    }
    type.size = type.align = flatbuffers::GetTypeSize(base);
    if (flatbuffers::IsInteger(base) && index >= 0) {
      if (static_cast<std::size_t>(index) >= model_.enums.size()) return false;
      type.index = static_cast<std::size_t>(index);
      type.kind = ImFbFieldKind_Enum;
    }
    return true;
  }

  static Bytes default_bytes(const reflection::Field& field, const ValueType& type) {
    return visit_scalar(type.base, [&]<typename T>() {
      if constexpr (std::is_same_v<T, float>) {
        const double value = field.default_real();
        if (!fits_float(value)) {
          return store_scalar(std::copysign(std::numeric_limits<float>::infinity(),
                                            value < 0 ? -1.0F : 1.0F));
        }
        return store_scalar(static_cast<float>(value));
      } else if constexpr (std::is_same_v<T, double>) {
        return store_scalar(field.default_real());
      } else {
        return store_scalar(static_cast<T>(field.default_integer()));
      }
    });
  }

  // Rejects structs that contain themselves, and bounds later recursion.
  std::optional<Error> measure_struct(std::size_t index, std::size_t level) {
    if (heights_[index] > 0) return std::nullopt;
    const ObjectInfo& object = model_.objects[index];
    if (heights_[index] < 0) return invalid("struct " + object.name + " contains itself");
    if (level > max_nesting) return too_deep(object);
    heights_[index] = -1;
    int height = 1;
    for (const auto& field : object.fields) {
      if (field.type.kind != ImFbFieldKind_Struct) continue;
      if (auto error = measure_struct(field.type.index, level + 1)) return error;
      height = std::max(height, heights_[field.type.index] + 1);
    }
    if (static_cast<std::size_t>(height) > max_nesting) return too_deep(object);
    heights_[index] = height;
    return std::nullopt;
  }

  static Error too_deep(const ObjectInfo& object) {
    return {ImFbErrorCode_DepthExceeded, "struct " + object.name + " nests too deeply"};
  }

  std::optional<Error> read_root() {
    const auto* root = schema_.root_table();
    if (!root) return invalid("the schema has no root_type");
    // root_table is a reference into objects, but a hand-made schema could point
    // elsewhere, so match it by name.
    const std::string name = root->name()->str();
    for (std::size_t i = 0; i < model_.objects.size(); ++i) {
      if (model_.objects[i].name != name) continue;
      if (model_.objects[i].is_struct) return invalid("the root type is a struct");
      model_.root.base = reflection::Obj;
      model_.root.kind = ImFbFieldKind_Table;
      model_.root.index = i;
      model_.root.size = model_.root.align = sizeof(flatbuffers::uoffset_t);
      return std::nullopt;
    }
    return invalid("the root type is not among the schema objects");
  }

  const reflection::Schema& schema_;
  SchemaModel model_;
  std::vector<int> heights_;  // 0 unvisited, -1 in progress.
};

template <typename T>
std::string to_text(T value) {
  std::array<char, 64> buffer;
  const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
  return std::string(buffer.data(), result.ptr);
}

}  // namespace

Result<SchemaModel> compile_schema(const reflection::Schema& schema) {
  return Compiler(schema).run();
}

std::string format_scalar(const SchemaModel& model, const ValueType& type, const char* source) {
  if (type.kind == ImFbFieldKind_Bool) return *source != 0 ? "true" : "false";
  if (type.kind == ImFbFieldKind_Enum) {
    const std::int64_t value = load_integer(type, source);
    for (const auto& [name, candidate] : model.enums[type.index].values) {
      if (candidate == value) return name;
    }
  }
  return visit_scalar(type.base,
                      [&]<typename T>() { return to_text(load_scalar<T>(source)); });
}

}  // namespace ImFlatBuffers::detail
