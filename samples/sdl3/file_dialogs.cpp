#include "file_dialogs.hpp"

#include <iterator>
#include <utility>

namespace sample {
namespace {

// SDL reads the filters until the callback runs, so they need static storage.
constexpr SDL_DialogFileFilter schema_filters[] = {
    {"FlatBuffers binary schema (*.bfbs)", "bfbs"},
    {"All files", "*"},
};
constexpr SDL_DialogFileFilter data_filters[] = {
    {"FlatBuffers data (*.bin)", "bin"},
    {"All files", "*"},
};

}  // namespace

FileDialogs::FileDialogs() : inbox_(std::make_shared<Inbox>()) {}

void FileDialogs::show(DialogKind kind, SDL_Window* window) {
  if (pending_) return;
  pending_ = true;

  const bool schema = kind == DialogKind::OpenSchema || kind == DialogKind::SaveSchema;
  const SDL_DialogFileFilter* filters = schema ? schema_filters : data_filters;
  const int count = static_cast<int>(schema ? std::size(schema_filters) : std::size(data_filters));

  // on_answer takes ownership. SDL calls it exactly once, also on failure.
  auto* request = new Request{inbox_, kind};
  if (kind == DialogKind::OpenSchema || kind == DialogKind::OpenData) {
    SDL_ShowOpenFileDialog(on_answer, request, window, filters, count, nullptr, false);
  } else {
    SDL_ShowSaveFileDialog(on_answer, request, window, filters, count, nullptr);
  }
}

std::optional<DialogResult> FileDialogs::poll() {
  std::optional<DialogResult> result;
  {
    const std::lock_guard lock(inbox_->mutex);
    result.swap(inbox_->result);
  }
  if (result) pending_ = false;
  return result;
}

void SDLCALL FileDialogs::on_answer(void* userdata, const char* const* files, int /*filter*/) {
  const std::unique_ptr<Request> request(static_cast<Request*>(userdata));
  DialogResult result{request->kind, {}, {}};
  if (!files) {
    result.error = SDL_GetError();
  } else if (files[0]) {
    result.path = files[0];
  }
  const std::lock_guard lock(request->inbox->mutex);
  request->inbox->result = std::move(result);
}

}  // namespace sample
