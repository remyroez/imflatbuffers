#include "app.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include <imgui.h>

#include "demo_bfbs.hpp"

namespace sample {
namespace {

using ImFlatBuffers::Document;
using ImFlatBuffers::Error;
using ImFlatBuffers::ImFbErrorCode;
using ImFlatBuffers::Result;

const char* code_name(ImFbErrorCode code) {
  switch (code) {
    case ImFlatBuffers::ImFbErrorCode_Ok: return "Ok";
    case ImFlatBuffers::ImFbErrorCode_EmptyInput: return "EmptyInput";
    case ImFlatBuffers::ImFbErrorCode_InvalidSchema: return "InvalidSchema";
    case ImFlatBuffers::ImFbErrorCode_InvalidBuffer: return "InvalidBuffer";
    case ImFlatBuffers::ImFbErrorCode_IdentifierMismatch: return "IdentifierMismatch";
    case ImFlatBuffers::ImFbErrorCode_UnsupportedType: return "UnsupportedType";
    case ImFlatBuffers::ImFbErrorCode_UnknownPath: return "UnknownPath";
    case ImFlatBuffers::ImFbErrorCode_TypeMismatch: return "TypeMismatch";
    case ImFlatBuffers::ImFbErrorCode_OutOfRange: return "OutOfRange";
    case ImFlatBuffers::ImFbErrorCode_RequiredField: return "RequiredField";
    case ImFlatBuffers::ImFbErrorCode_ReadOnly: return "ReadOnly";
    case ImFlatBuffers::ImFbErrorCode_DepthExceeded: return "DepthExceeded";
    case ImFlatBuffers::ImFbErrorCode_NoImGuiContext: return "NoImGuiContext";
    case ImFlatBuffers::ImFbErrorCode_Internal: return "Internal";
  }
  return "Unknown";
}

std::string describe(const char* action, const Error& error) {
  return std::string(action) + ": " + code_name(error.Code) + ": " + error.Detail;
}

std::optional<std::vector<std::uint8_t>> read_file(const std::string& path) {
  std::size_t size = 0;
  const std::unique_ptr<void, decltype(&SDL_free)> data(SDL_LoadFile(path.c_str(), &size),
                                                        SDL_free);
  if (!data) return std::nullopt;
  const auto* first = static_cast<const std::uint8_t*>(data.get());
  return std::vector<std::uint8_t>(first, first + size);
}

std::string base_name(const std::string& path) {
  const std::size_t slash = path.find_last_of("/\\");
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string stem_name(const std::string& path) {
  std::string base = base_name(path);
  const std::size_t dot = base.find_last_of('.');
  if (dot != std::string::npos && dot > 0) base.resize(dot);
  return base.empty() ? "schema" : base;
}

// Reduces a file name reported by a browser to one that is safe to show and to
// suggest for a download: no directories, no control characters.
std::string safe_file_name(const std::string& name) {
  std::string base = base_name(name);
  std::erase_if(base, [](unsigned char c) { return c < 0x20 || c == 0x7f; });
  if (base.empty() || base == "." || base == "..") return "upload";
  return base;
}

void error_line(const std::string& text) {
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.0f));
  ImGui::TextWrapped("%s", text.c_str());
  ImGui::PopStyleColor();
}

}  // namespace

Result<void> App::create_demo_document() {
  auto created = Document::CreateEmpty(demo_bfbs, {});
  if (!created) return Result<void>::Failure(created.Error());
  Document& document = created.Value();

  // A braced list is evaluated left to right, so parents come before children.
  // items[0].score and items[0].children stay absent.
  for (const Result<void>& step : {
           document.SetString("title", "Demo"),
           document.SetUInt("revision", 1),
           document.VectorResize("items", 1),
           document.SetUInt("items[0].id", 1),
           document.SetString("items[0].name", "Item"),
           document.SetEnum("items[0].kind", "Tool"),
           document.SetBool("items[0].enabled", true),
           document.SetInt("items[0].quantity", 1),
           document.SetReal("items[0].position.x", 0.0),
           document.SetReal("items[0].position.y", 0.0),
           document.VectorResize("items[0].tags", 1),
           document.SetString("items[0].tags[0]", "demo"),
       }) {
    if (!step) return Result<void>::Failure(step.Error());
  }

  if (auto built = document.RebuildAndCommit(); !built) {
    return Result<void>::Failure(built.Error());
  }
  document_.emplace(std::move(created).Value());
  active_schema_name_ = "demo";
  active_data_name_.clear();
  return Result<void>::Success();
}

void App::update() {
  if (const auto result = dialogs_.poll()) handle(*result);

  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(viewport->WorkPos);
  ImGui::SetNextWindowSize(viewport->WorkSize);
  ImGui::Begin("ImFlatBuffers", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoSavedSettings);
  draw_toolbar();
  draw_status();
  ImGui::Separator();
  ImGui::BeginChild("fields", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None,
                    ImGuiWindowFlags_HorizontalScrollbar);
  if (const auto drawn = ImFlatBuffers::Draw(*document_); !drawn) {
    error_ = describe("Edit", drawn.Error());
  }
  ImGui::EndChild();
  ImGui::End();

  if (document_->IsDirty()) rebuild();
}

void App::present_pending_dialog(SDL_Window* window) {
  if (!requested_dialog_) return;
  const DialogKind kind = *requested_dialog_;
  requested_dialog_.reset();
  dialogs_.show(kind, window);
}

void App::draw_toolbar() {
#ifdef __EMSCRIPTEN__
  // A browser picker can vanish without an answer, so a pending one must not
  // block the next request.
  ImGui::BeginDisabled(requested_dialog_.has_value());
#else
  ImGui::BeginDisabled(dialogs_.pending() || requested_dialog_.has_value());
#endif
  if (ImGui::Button("Open schema...")) requested_dialog_ = DialogKind::OpenSchema;
  ImGui::SameLine();
  if (ImGui::Button("Open data...")) requested_dialog_ = DialogKind::OpenData;
  ImGui::SameLine();
  if (ImGui::Button("Save schema...")) requested_dialog_ = DialogKind::SaveSchema;
  ImGui::SameLine();
  if (ImGui::Button("Save data...")) requested_dialog_ = DialogKind::SaveData;
  ImGui::EndDisabled();
#ifdef __EMSCRIPTEN__
  ImGui::SameLine();
  ImGui::SetNextItemWidth(190.0f);
  if (ImGui::BeginCombo("##sample_schema", "Load sample schema...")) {
    struct SampleEntry {
      const char* label;
      const char* file;
      const char* stem;
    };
    constexpr SampleEntry entries[] = {
        {"demo.bfbs (Catalog)", "/schemas/demo.bfbs", "demo"},
        {"scalars.bfbs (all widths)", "/schemas/scalars.bfbs", "scalars"},
        {"notes.bfbs (required/deprecated)", "/schemas/notes.bfbs", "notes"},
        {"settings.bfbs (no identifier)", "/schemas/settings.bfbs", "settings"},
        {"unsupported_union.bfbs (error)", "/schemas/unsupported_union.bfbs", "unsupported_union"},
    };
    for (const auto& entry : entries) {
      if (ImGui::Selectable(entry.label)) {
        message_.clear();
        error_.clear();
        if (std::string(entry.stem) == "demo") {
          if (const auto created = create_demo_document(); !created) {
            error_ = describe("Open sample", created.Error());
          } else {
            rebuild_error_.clear();
            message_ = "Loaded built-in demo.bfbs";
          }
        } else {
          open_schema(entry.file);
          if (error_.empty()) active_schema_name_ = entry.stem;
        }
      }
    }
    ImGui::EndCombo();
  }
#endif
  ImGui::SameLine();
  ImGui::Checkbox("Size-prefixed (next open)", &size_prefixed_);

  if (ImGui::Button("Rebuild")) rebuild();
  ImGui::SameLine();
  // Edits are committed at the end of their frame, so there is something to
  // revert only while a rebuild is failing.
  ImGui::BeginDisabled(!document_->IsDirty());
  if (ImGui::Button("Revert")) revert();
  ImGui::EndDisabled();
}

void App::draw_status() {
  ImGui::Text("dirty: %s | %zu bytes | size prefix: %s", document_->IsDirty() ? "yes" : "no",
              document_->BaselineBytes().size(),
              document_->Options().SizePrefixed ? "yes" : "no");
  if (!message_.empty()) ImGui::TextWrapped("%s", message_.c_str());
  if (!rebuild_error_.empty()) error_line(rebuild_error_);
  if (!error_.empty()) {
    error_line(error_);
    if (ImGui::SmallButton("Dismiss")) error_.clear();
  }
}

void App::rebuild() {
  if (const auto built = document_->RebuildAndCommit(); !built) {
    rebuild_error_ = describe("Rebuild", built.Error());
  } else {
    rebuild_error_.clear();
  }
}

void App::revert() {
  document_->Revert();
  if (!document_->IsDirty()) rebuild_error_.clear();
}

void App::handle(const DialogResult& result) {
  if (!result.error.empty()) {
    error_ = "File dialog: " + result.error;
    return;
  }
  if (result.path.empty()) return;  // Cancelled.

  message_.clear();
  error_.clear();
  switch (result.kind) {
    case DialogKind::OpenSchema: open_schema(result.path, result.display_name); break;
    case DialogKind::OpenData: open_data(result.path, result.display_name); break;
    case DialogKind::SaveSchema:
    case DialogKind::SaveData: save(result.kind, result.path); break;
  }
}

void App::open_schema(const std::string& path, const std::string& display_name) {
  const auto schema = read_file(path);
  FileDialogs::after_open_read(path);
  if (!schema) {
    error_ = std::string("Open schema: ") + SDL_GetError();
    return;
  }
  const std::string name = display_name.empty() ? path : safe_file_name(display_name);
  if (!replace_document(Document::CreateEmpty(*schema, load_options()), name)) return;
  active_schema_name_ = stem_name(name);
  active_data_name_.clear();
}

void App::open_data(const std::string& path, const std::string& display_name) {
  const auto data = read_file(path);
  FileDialogs::after_open_read(path);
  if (!data) {
    error_ = std::string("Open data: ") + SDL_GetError();
    return;
  }
  const std::string uploaded =
      display_name.empty() ? std::string() : safe_file_name(display_name);
  if (!replace_document(Document::Load(document_->SchemaBytes(), *data, load_options()),
                        uploaded.empty() ? path : uploaded)) {
    return;
  }
  active_data_name_ = uploaded;
}

bool App::replace_document(Result<Document> opened, const std::string& name) {
  if (!opened) {
    error_ = describe("Open", opened.Error());
    return false;
  }
  document_.emplace(std::move(opened).Value());
  rebuild_error_.clear();
  message_ = "Opened " + name;
  return true;
}

void App::save(DialogKind kind, const std::string& path) {
  if (document_->IsDirty()) {
    rebuild();
    if (document_->IsDirty()) return;  // rebuild_error_ says why.
  }

  std::span<const std::uint8_t> bytes = document_->SchemaBytes();
  if (kind == DialogKind::SaveData) {
    // The baseline of a document from CreateEmpty can lack required fields,
    // which Load() would reject.
    if (const auto check = document_->Rebuild(); !check) {
      error_ = describe("Save data", check.Error());
      return;
    }
    bytes = document_->BaselineBytes();
  }

  if (!SDL_SaveFile(path.c_str(), bytes.data(), bytes.size())) {
    error_ = std::string("Save: ") + SDL_GetError();
    return;
  }
  std::string suggested = active_schema_name_ + ".bfbs";
  if (kind == DialogKind::SaveData) {
    suggested = active_data_name_.empty() ? active_schema_name_ + ".bin" : active_data_name_;
  }
  FileDialogs::finish_save(kind, path, suggested);
#ifdef __EMSCRIPTEN__
  message_ = "Download started: " + suggested;
#else
  message_ = "Saved " + path;
#endif
}

ImFlatBuffers::LoadOptions App::load_options() const {
  ImFlatBuffers::LoadOptions options;
  options.SizePrefixed = size_prefixed_;
  return options;
}

}  // namespace sample
