#pragma once

#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include <SDL3/SDL.h>

namespace sample {

enum class DialogKind { OpenSchema, OpenData, SaveSchema, SaveData };

struct DialogResult {
  DialogKind kind;
  std::string path;   // Empty when cancelled or failed.
  std::string error;  // Empty unless the dialog failed.
};

// Asynchronous file selection/export, one at a time.
// On native hosts, wraps SDL3's OS file dialogs (callbacks may run on another
// thread, so only strings cross through Inbox).
// On Emscripten, uses a browser <input type="file"> staged into MEMFS for open
// and triggers a Blob download from MEMFS for save.
// All member functions belong to the main thread.
class FileDialogs {
 public:
  FileDialogs();

  // True from show() until poll() returns the answer.
  bool pending() const { return pending_; }
  void show(DialogKind kind, SDL_Window* window);
  std::optional<DialogResult> poll();

  // Emscripten helpers (no-ops on native builds).
  static void after_open_read(const std::string& path);
  static void finish_save(DialogKind kind, const std::string& path,
                          const std::string& suggested_name);

  // Shared with the callback, which can outlive this object when the
  // application quits while a dialog is open.
  struct Inbox {
    std::mutex mutex;
    std::optional<DialogResult> result;
  };

 private:
  struct Request {
    std::shared_ptr<Inbox> inbox;
    DialogKind kind;
  };

#ifndef __EMSCRIPTEN__
  static void SDLCALL on_answer(void* userdata, const char* const* files, int filter);
#endif

  std::shared_ptr<Inbox> inbox_;
  bool pending_ = false;
};

}  // namespace sample
