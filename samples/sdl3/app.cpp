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

using imflatbuffers::Document;
using imflatbuffers::Error;
using imflatbuffers::ErrorCode;
using imflatbuffers::Result;

const char* code_name(ErrorCode code) {
  switch (code) {
    case ErrorCode::Ok: return "Ok";
    case ErrorCode::EmptyInput: return "EmptyInput";
    case ErrorCode::InvalidSchema: return "InvalidSchema";
    case ErrorCode::InvalidBuffer: return "InvalidBuffer";
    case ErrorCode::IdentifierMismatch: return "IdentifierMismatch";
    case ErrorCode::UnsupportedType: return "UnsupportedType";
    case ErrorCode::UnknownPath: return "UnknownPath";
    case ErrorCode::TypeMismatch: return "TypeMismatch";
    case ErrorCode::OutOfRange: return "OutOfRange";
    case ErrorCode::RequiredField: return "RequiredField";
    case ErrorCode::ReadOnly: return "ReadOnly";
    case ErrorCode::DepthExceeded: return "DepthExceeded";
    case ErrorCode::NoImGuiContext: return "NoImGuiContext";
    case ErrorCode::Internal: return "Internal";
  }
  return "Unknown";
}

std::string describe(const char* action, const Error& error) {
  return std::string(action) + ": " + code_name(error.code) + ": " + error.detail;
}

std::optional<std::vector<std::uint8_t>> read_file(const std::string& path) {
  std::size_t size = 0;
  const std::unique_ptr<void, decltype(&SDL_free)> data(SDL_LoadFile(path.c_str(), &size),
                                                        SDL_free);
  if (!data) return std::nullopt;
  const auto* first = static_cast<const std::uint8_t*>(data.get());
  return std::vector<std::uint8_t>(first, first + size);
}

void error_line(const std::string& text) {
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.0f));
  ImGui::TextWrapped("%s", text.c_str());
  ImGui::PopStyleColor();
}

}  // namespace

Result<void> App::create_demo_document() {
  auto created = Document::create_empty(demo_bfbs, {});
  if (!created) return Result<void>::failure(created.error());
  Document& document = created.value();

  // A braced list is evaluated left to right, so parents come before children.
  // items[0].score and items[0].children stay absent.
  for (const Result<void>& step : {
           document.set_string("title", "Demo"),
           document.set_uint("revision", 1),
           document.vector_resize("items", 1),
           document.set_uint("items[0].id", 1),
           document.set_string("items[0].name", "Item"),
           document.set_enum("items[0].kind", "Tool"),
           document.set_bool("items[0].enabled", true),
           document.set_int("items[0].quantity", 1),
           document.set_real("items[0].position.x", 0.0),
           document.set_real("items[0].position.y", 0.0),
           document.vector_resize("items[0].tags", 1),
           document.set_string("items[0].tags[0]", "demo"),
       }) {
    if (!step) return Result<void>::failure(step.error());
  }

  if (auto built = document.rebuild_and_commit(); !built) {
    return Result<void>::failure(built.error());
  }
  document_.emplace(std::move(created).value());
  return Result<void>::success();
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
  if (const auto drawn = imflatbuffers::draw(*document_); !drawn) {
    error_ = describe("Edit", drawn.error());
  }
  ImGui::EndChild();
  ImGui::End();

  if (document_->dirty()) rebuild();
}

void App::present_pending_dialog(SDL_Window* window) {
  if (!requested_dialog_) return;
  const DialogKind kind = *requested_dialog_;
  requested_dialog_.reset();
  dialogs_.show(kind, window);
}

void App::draw_toolbar() {
  ImGui::BeginDisabled(dialogs_.pending() || requested_dialog_.has_value());
  if (ImGui::Button("Open schema...")) requested_dialog_ = DialogKind::OpenSchema;
  ImGui::SameLine();
  if (ImGui::Button("Open data...")) requested_dialog_ = DialogKind::OpenData;
  ImGui::SameLine();
  if (ImGui::Button("Save schema...")) requested_dialog_ = DialogKind::SaveSchema;
  ImGui::SameLine();
  if (ImGui::Button("Save data...")) requested_dialog_ = DialogKind::SaveData;
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::Checkbox("Size-prefixed (next open)", &size_prefixed_);

  if (ImGui::Button("Rebuild")) rebuild();
  ImGui::SameLine();
  // Edits are committed at the end of their frame, so there is something to
  // revert only while a rebuild is failing.
  ImGui::BeginDisabled(!document_->dirty());
  if (ImGui::Button("Revert")) revert();
  ImGui::EndDisabled();
}

void App::draw_status() {
  ImGui::Text("dirty: %s | %zu bytes | size prefix: %s", document_->dirty() ? "yes" : "no",
              document_->baseline_bytes().size(),
              document_->options().size_prefixed ? "yes" : "no");
  if (!message_.empty()) ImGui::TextWrapped("%s", message_.c_str());
  if (!rebuild_error_.empty()) error_line(rebuild_error_);
  if (!error_.empty()) {
    error_line(error_);
    if (ImGui::SmallButton("Dismiss")) error_.clear();
  }
}

void App::rebuild() {
  if (const auto built = document_->rebuild_and_commit(); !built) {
    rebuild_error_ = describe("Rebuild", built.error());
  } else {
    rebuild_error_.clear();
  }
}

void App::revert() {
  document_->revert();
  if (!document_->dirty()) rebuild_error_.clear();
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
    case DialogKind::OpenSchema: open_schema(result.path); break;
    case DialogKind::OpenData: open_data(result.path); break;
    case DialogKind::SaveSchema:
    case DialogKind::SaveData: save(result.kind, result.path); break;
  }
}

void App::open_schema(const std::string& path) {
  const auto schema = read_file(path);
  if (!schema) {
    error_ = std::string("Open schema: ") + SDL_GetError();
    return;
  }
  replace_document(Document::create_empty(*schema, load_options()), path);
}

void App::open_data(const std::string& path) {
  const auto data = read_file(path);
  if (!data) {
    error_ = std::string("Open data: ") + SDL_GetError();
    return;
  }
  replace_document(Document::load(document_->schema_bytes(), *data, load_options()), path);
}

void App::replace_document(Result<Document> opened, const std::string& path) {
  if (!opened) {
    error_ = describe("Open", opened.error());
    return;
  }
  document_.emplace(std::move(opened).value());
  rebuild_error_.clear();
  message_ = "Opened " + path;
}

void App::save(DialogKind kind, const std::string& path) {
  if (document_->dirty()) {
    rebuild();
    if (document_->dirty()) return;  // rebuild_error_ says why.
  }

  std::span<const std::uint8_t> bytes = document_->schema_bytes();
  if (kind == DialogKind::SaveData) {
    // The baseline of a document from create_empty can lack required fields,
    // which load() would reject.
    if (const auto check = document_->rebuild(); !check) {
      error_ = describe("Save data", check.error());
      return;
    }
    bytes = document_->baseline_bytes();
  }

  if (!SDL_SaveFile(path.c_str(), bytes.data(), bytes.size())) {
    error_ = std::string("Save: ") + SDL_GetError();
    return;
  }
  message_ = "Saved " + path;
}

imflatbuffers::LoadOptions App::load_options() const {
  imflatbuffers::LoadOptions options;
  options.size_prefixed = size_prefixed_;
  return options;
}

}  // namespace sample
