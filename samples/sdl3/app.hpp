#pragma once

#include <optional>
#include <string>

#include <SDL3/SDL.h>
#include <imflatbuffers.h>

#include "file_dialogs.hpp"

namespace sample {

// The sample's document and UI. Used on the main thread only.
class App {
 public:
  // Builds the startup Catalog. Call once, before update().
  ImFlatBuffers::Result<void> create_demo_document();

  // Handles a finished file dialog, draws the UI, and commits edits. Call
  // between ImGui::NewFrame and ImGui::Render. Dialog requests are queued so
  // native modal panels never open mid-ImGui-frame.
  void update();

  // Opens any dialog queued during update(). Call outside the ImGui frame
  // (after ImGui::Render / SDL_RenderPresent).
  void present_pending_dialog(SDL_Window* window);

 private:
  void draw_toolbar();
  void draw_status();
  void rebuild();
  void revert();

  void handle(const DialogResult& result);
  // `display_name` is the uploaded file's name when `path` is a staging file.
  void open_schema(const std::string& path, const std::string& display_name = {});
  void open_data(const std::string& path, const std::string& display_name = {});
  void save(DialogKind kind, const std::string& path);
  // Installs a newly opened document, or reports why it could not be opened.
  bool replace_document(ImFlatBuffers::Result<ImFlatBuffers::Document> opened,
                        const std::string& name);
  ImFlatBuffers::LoadOptions load_options() const;

  std::optional<ImFlatBuffers::Document> document_;
  FileDialogs dialogs_;
  std::optional<DialogKind> requested_dialog_;
  bool size_prefixed_ = false;  // Applies to the next file that is opened.
  std::string active_schema_name_ = "demo";
  std::string active_data_name_;  // Uploaded data file's name; empty if none.
  std::string message_;         // Last successful file operation.
  std::string error_;           // Last failed file operation or edit.
  std::string rebuild_error_;   // Set while a rebuild keeps failing.
};

}  // namespace sample
