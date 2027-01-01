#include "imflatbuffers.h"

#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "document_impl.hpp"
#include "guard.hpp"
#include "scalar.hpp"

namespace ImFlatBuffers {
namespace {

using detail::FieldInfo;
using detail::Node;
using detail::SchemaModel;
using detail::ValueType;

using Edit = std::function<Result<void>(Document&)>;

// Pairs an ImGui Push or Begin with its Pop or End, so an exception while
// drawing does not leave the caller's window with an unbalanced stack.
template <void (*Close)()>
struct Scope {
  Scope() = default;
  Scope(const Scope&) = delete;
  Scope& operator=(const Scope&) = delete;
  ~Scope() { Close(); }
};

struct IdScope : Scope<&ImGui::PopID> {
  explicit IdScope(const char* id) { ImGui::PushID(id); }
};

struct DisabledScope : Scope<&ImGui::EndDisabled> {
  explicit DisabledScope(bool disabled) { ImGui::BeginDisabled(disabled); }
};

// For functions that open a scope only when they return true.
using TreeScope = Scope<&ImGui::TreePop>;
using ComboScope = Scope<&ImGui::EndCombo>;

// Draws the tree and collects edits. They run after the walk, because a setter
// may replace the nodes being drawn.
class Painter {
 public:
  explicit Painter(const SchemaModel& model) : model_(model) {}

  void draw_root(const Node& root) { draw_table(model_.root.index, root, ""); }

  std::vector<Edit>& edits() { return edits_; }

 private:
  void draw_table(std::size_t object, const Node& node, const std::string& path) {
    const auto& fields = model_.objects[object].fields;
    for (std::size_t i = 0; i < fields.size(); ++i) {
      draw_field(fields[i], node.children[i],
                 path.empty() ? fields[i].name : path + '.' + fields[i].name);
    }
  }

  void draw_field(const FieldInfo& field, const Node& node, const std::string& path) {
    const IdScope id(path.c_str());
    const DisabledScope disabled(field.deprecated);
    const bool outer_read_only = read_only_;
    read_only_ = read_only_ || field.deprecated;
    if (node.present) {
      const auto buttons = [&] { field_buttons(field, true, path); };
      if (field.type.kind == ImFbFieldKind_Vector) {
        draw_vector(field, node, path, buttons);
      } else {
        draw_value(field.name, field.type, node, 0, path, buttons);
      }
    } else {
      draw_absent(field, path);
    }
    read_only_ = outer_read_only;
  }

  void draw_absent(const FieldInfo& field, const std::string& path) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(field.name.c_str());
    ImGui::SameLine();
    if (field.type.kind == ImFbFieldKind_String) {
      ImGui::TextDisabled("(absent) default: \"\"");
    } else if (field.default_bytes.empty()) {
      ImGui::TextDisabled("(absent)");
    } else {
      const std::string text =
          field.optional_scalar
              ? "null"
              : detail::format_scalar(model_, field.type, field.default_bytes.data());
      ImGui::TextDisabled("(absent) default: %s", text.c_str());
    }
    field_buttons(field, false, path);
  }

  // Set creates an absent field and Clear removes a present one. Tables,
  // strings, and vectors show both and disable the one that has no effect.
  void field_buttons(const FieldInfo& field, bool present, const std::string& path) {
    if (read_only_) return;
    const bool both = !field.type.is_inline();
    if (!present || both) {
      ImGui::SameLine();
      if (button("Set", !present)) {
        push([path](Document& document) { return document.SetPresent(path); });
      }
    }
    if (!field.required && (present || both)) {
      ImGui::SameLine();
      if (button("Clear", present)) {
        push([path](Document& document) { return document.Clear(path); });
      }
    }
  }

  // Draws a present value of any type but vector. `buttons` adds controls to
  // the value's own row.
  template <typename Buttons>
  void draw_value(const std::string& label, const ValueType& type, const Node& node,
                  std::size_t offset, const std::string& path, const Buttons& buttons) {
    switch (type.kind) {
      case ImFbFieldKind_String: {
        std::string text = node.bytes;
        if (ImGui::InputText(label.c_str(), &text)) {
          push([path, text](Document& document) { return document.SetString(path, text); });
        }
        buttons();
        return;
      }
      case ImFbFieldKind_Struct:
      case ImFbFieldKind_Table: {
        const auto tree = tree_node(label);
        buttons();
        if (!tree) return;
        if (type.kind == ImFbFieldKind_Table) {
          draw_table(type.index, node, path);
        } else {
          draw_struct(type.index, node, offset, path);
        }
        return;
      }
      default:
        draw_scalar(label, type, node.bytes.data() + offset, path);
        buttons();
        return;
    }
  }

  void draw_struct(std::size_t object, const Node& node, std::size_t offset,
                   const std::string& path) {
    for (const auto& member : model_.objects[object].fields) {
      const std::string member_path = path + '.' + member.name;
      const IdScope id(member_path.c_str());
      draw_value(member.name, member.type, node, offset + member.offset, member_path, [] {});
    }
  }

  void draw_scalar(const std::string& label, const ValueType& type, const char* source,
                   const std::string& path) {
    if (type.kind == ImFbFieldKind_Bool) {
      bool value = *source != 0;
      if (ImGui::Checkbox(label.c_str(), &value)) {
        push([path, value](Document& document) { return document.SetBool(path, value); });
      }
      return;
    }
    if (type.kind == ImFbFieldKind_Enum) {
      draw_enum(label, type, source, path);
      return;
    }
    detail::visit_scalar(type.base, [&]<typename T>() {
      T value = detail::load_scalar<T>(source);
      if (!ImGui::InputScalar(label.c_str(), data_type<T>(), &value)) return;
      push([path, value](Document& document) {
        if constexpr (std::is_floating_point_v<T>) {
          return document.SetReal(path, static_cast<double>(value));
        } else if constexpr (std::is_signed_v<T>) {
          return document.SetInt(path, value);
        } else {
          return document.SetUInt(path, value);
        }
      });
    });
  }

  void draw_enum(const std::string& label, const ValueType& type, const char* source,
                 const std::string& path) {
    const std::string preview = detail::format_scalar(model_, type, source);
    if (!ImGui::BeginCombo(label.c_str(), preview.c_str())) return;
    const ComboScope combo;
    const std::int64_t current = detail::load_integer(type, source);
    for (const auto& [name, value] : model_.enums[type.index].values) {
      const bool selected = value == current;
      if (ImGui::Selectable(name.c_str(), selected) && !selected) {
        push([path, name](Document& document) { return document.SetEnum(path, name); });
      }
      if (selected) ImGui::SetItemDefaultFocus();
    }
  }

  template <typename Buttons>
  void draw_vector(const FieldInfo& field, const Node& node, const std::string& path,
                   const Buttons& buttons) {
    const std::size_t count = detail::vector_count(node, field.element);
    const auto tree = tree_node(field.name + " [" + std::to_string(count) + ']');
    buttons();
    if (!tree) return;

    const bool one_row_each =
        field.element.kind != ImFbFieldKind_Struct && field.element.kind != ImFbFieldKind_Table;
    if (one_row_each && count <= static_cast<std::size_t>(std::numeric_limits<int>::max())) {
      // A long vector of plain values only draws its visible rows.
      ImGuiListClipper clipper;
      clipper.Begin(static_cast<int>(count));
      while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
          draw_element(field, node, static_cast<std::size_t>(i), count, path);
        }
      }
    } else {
      for (std::size_t i = 0; i < count; ++i) draw_element(field, node, i, count, path);
    }

    if (!read_only_ && button("Add", true)) {
      push([path, count](Document& document) { return document.VectorResize(path, count + 1); });
    }
  }

  void draw_element(const FieldInfo& field, const Node& vector, std::size_t index,
                    std::size_t count, const std::string& vector_path) {
    const std::string label = '[' + std::to_string(index) + ']';
    const std::string path = vector_path + label;
    const ValueType& element = field.element;
    const Node& node = element.is_inline() ? vector : vector.children[index];
    const std::size_t offset = element.is_inline() ? index * element.size : 0;

    const IdScope id(path.c_str());
    draw_value(label, element, node, offset, path, [&] {
      if (read_only_) return;
      ImGui::SameLine();
      if (button("Up", index > 0)) {
        push([vector_path, index](Document& document) {
          return document.VectorSwap(vector_path, index - 1, index);
        });
      }
      ImGui::SameLine();
      if (button("Down", index + 1 < count)) {
        push([vector_path, index](Document& document) {
          return document.VectorSwap(vector_path, index, index + 1);
        });
      }
      ImGui::SameLine();
      if (button("Remove", true)) {
        push([vector_path, index](Document& document) {
          return document.VectorErase(vector_path, index);
        });
      }
    });
  }

  // Holds a scope while the node is open.
  std::optional<TreeScope> tree_node(const std::string& label) const {
    // A disabled node cannot be opened, so deprecated contents start open.
    const ImGuiTreeNodeFlags flags =
        ImGuiTreeNodeFlags_FramePadding |
        (read_only_ ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None);
    // A fixed ID keeps a vector open while the count in its label changes.
    if (!ImGui::TreeNodeEx("node", flags, "%s", label.c_str())) return std::nullopt;
    return std::optional<TreeScope>(std::in_place);
  }

  // Buttons get an ID scope of their own: a value widget is labelled with its
  // field name, and a schema may well name a field "Set" or "Clear".
  static bool button(const char* label, bool enabled) {
    const IdScope id("button");
    const DisabledScope disabled(!enabled);
    return ImGui::Button(label);
  }

  template <typename T>
  static constexpr ImGuiDataType data_type() {
    if constexpr (std::is_same_v<T, std::int8_t>) return ImGuiDataType_S8;
    if constexpr (std::is_same_v<T, std::uint8_t>) return ImGuiDataType_U8;
    if constexpr (std::is_same_v<T, std::int16_t>) return ImGuiDataType_S16;
    if constexpr (std::is_same_v<T, std::uint16_t>) return ImGuiDataType_U16;
    if constexpr (std::is_same_v<T, std::int32_t>) return ImGuiDataType_S32;
    if constexpr (std::is_same_v<T, std::uint32_t>) return ImGuiDataType_U32;
    if constexpr (std::is_same_v<T, std::int64_t>) return ImGuiDataType_S64;
    if constexpr (std::is_same_v<T, std::uint64_t>) return ImGuiDataType_U64;
    if constexpr (std::is_same_v<T, float>) return ImGuiDataType_Float;
    if constexpr (std::is_same_v<T, double>) return ImGuiDataType_Double;
  }

  void push(Edit edit) { edits_.push_back(std::move(edit)); }

  const SchemaModel& model_;
  std::vector<Edit> edits_;
  bool read_only_ = false;  // Inside a deprecated field.
};

// Nothing here throws once an edit has succeeded: setters report through their
// result, and failures are only moved until then.
Result<DrawResult> apply(detail::State& state, Document& document, const std::vector<Edit>& edits) {
  DrawResult drawn;
  for (const Edit& edit : edits) {
    auto applied = edit(document);
    if (applied) {
      drawn.Edited = true;
    } else if (state.unreported) {
      state.unreported = std::move(applied);
    }
  }
  if (drawn.Edited || state.unreported) return Result<DrawResult>::Success(drawn);
  Error error = state.unreported.Error();
  state.unreported = Result<void>::Success();
  return Result<DrawResult>::Failure(std::move(error));
}

}  // namespace

Result<DrawResult> Draw(Document& document) {
  return detail::guarded<Result<DrawResult>>([&] {
    if (!ImGui::GetCurrentContext()) {
      return Result<DrawResult>::Failure({ImFbErrorCode_NoImGuiContext, "no current ImGui context"});
    }
    auto& state = detail::DocumentAccess::state(document);
    Painter painter(state.model);
    painter.draw_root(state.root);
    return apply(state, document, painter.edits());
  });
}

}  // namespace ImFlatBuffers
