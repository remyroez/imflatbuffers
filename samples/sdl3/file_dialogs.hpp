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

// SDL's asynchronous file dialogs, one at a time. SDL may call back on another
// thread, so the callback only hands over strings. All member functions belong
// to the main thread.
class FileDialogs {
 public:
  FileDialogs();

  // True from show() until poll() returns the answer.
  bool pending() const { return pending_; }
  void show(DialogKind kind, SDL_Window* window);
  std::optional<DialogResult> poll();

 private:
  // Shared with the callback, which can outlive this object when the
  // application quits while a dialog is open.
  struct Inbox {
    std::mutex mutex;
    std::optional<DialogResult> result;
  };
  struct Request {
    std::shared_ptr<Inbox> inbox;
    DialogKind kind;
  };

  static void SDLCALL on_answer(void* userdata, const char* const* files, int filter);

  std::shared_ptr<Inbox> inbox_;
  bool pending_ = false;
};

}  // namespace sample
