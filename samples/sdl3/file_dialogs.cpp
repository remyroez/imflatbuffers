#include "file_dialogs.hpp"

#include <iterator>
#include <utility>

#ifdef __EMSCRIPTEN__
#include <cstdio>
#include <unordered_map>

#include <emscripten.h>
#endif

namespace sample {

#ifdef __EMSCRIPTEN__
namespace {

struct PendingWebRequest {
  std::weak_ptr<FileDialogs::Inbox> inbox;
  DialogKind kind;
};

int next_request_id = 1;
std::unordered_map<int, PendingWebRequest> web_requests;

EM_JS(void, imfb_open_browser_file_picker, (int request_id, const char* accept,
                                            const char* memfs_path), {
  const acceptStr = UTF8ToString(accept);
  const pathStr = UTF8ToString(memfs_path);
  const input = document.createElement("input");
  input.type = "file";
  input.dataset.imfbPicker = "";
  if (acceptStr.length > 0) {
    input.accept = acceptStr;
  }
  input.style.display = "none";

  let settled = false;
  const finish = (path, err, name) => {
    if (settled) return;
    settled = true;
    input.remove();
    Module.ccall("imfb_dialog_complete", null, ["number", "string", "string", "string"],
                 [request_id, path, err, name]);
  };

  input.addEventListener("change", async () => {
    const file = input.files && input.files[0];
    if (!file) {
      finish("", "", "");
      return;
    }
    // A demo limit that keeps a wrongly chosen large file from hanging the
    // browser tab. It is not a bound on the memory that decoding can use, such
    // as the expansion of shared strings.
    if (file.size > 16 * 1024 * 1024) {
      finish("", "Selected file exceeds the 16 MiB Web demo limit", "");
      return;
    }
    try {
      const buffer = await file.arrayBuffer();
      const bytes = new Uint8Array(buffer);
      try {
        FS.mkdir("/tmp");
      } catch (_e) {
        // Already exists.
      }
      FS.writeFile(pathStr, bytes);
      finish(pathStr, "", file.name || "upload");
    } catch (e) {
      finish("", String(e), "");
    }
  });

  input.addEventListener("cancel", () => finish("", "", ""));
  document.body.appendChild(input);
  input.click();
});

// A removed input can still fire "change"; imfb_dialog_complete ignores it.
EM_JS(void, imfb_remove_browser_file_pickers, (), {
  document.querySelectorAll("input[data-imfb-picker]").forEach((input) => input.remove());
});

EM_JS(void, imfb_download_memfs_file, (const char* memfs_path, const char* download_name), {
  const pathStr = UTF8ToString(memfs_path);
  const nameStr = UTF8ToString(download_name);
  const bytes = FS.readFile(pathStr);
  const blob = new Blob([bytes], { type: "application/octet-stream" });
  const url = URL.createObjectURL(blob);
  const anchor = document.createElement("a");
  anchor.href = url;
  anchor.download = nameStr;
  anchor.style.display = "none";
  document.body.appendChild(anchor);
  anchor.click();
  anchor.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
});

}  // namespace

extern "C" EMSCRIPTEN_KEEPALIVE void imfb_dialog_complete(int request_id, const char* path,
                                                          const char* error,
                                                          const char* display_name) {
  std::shared_ptr<FileDialogs::Inbox> inbox;
  DialogKind kind{};
  if (const auto it = web_requests.find(request_id); it != web_requests.end()) {
    kind = it->second.kind;
    inbox = it->second.inbox.lock();
    web_requests.erase(it);
  }
  if (!inbox) {
    // Replaced or abandoned request: nobody will read what it staged.
    if (path && *path) std::remove(path);
    return;
  }

  DialogResult result{kind, path ? path : "", error ? error : "",
                      display_name ? display_name : ""};
  const std::lock_guard lock(inbox->mutex);
  inbox->result = std::move(result);
}

FileDialogs::FileDialogs() : inbox_(std::make_shared<Inbox>()) {}

void FileDialogs::show(DialogKind kind, SDL_Window* /*window*/) {
  // An unfinished picker may never answer (no "cancel" event, or click() was
  // refused), so drop it instead of waiting. This also keeps a late upload from
  // overwriting the answer to this request.
  web_requests.clear();
  imfb_remove_browser_file_pickers();
  pending_ = true;

  if (kind == DialogKind::SaveSchema || kind == DialogKind::SaveData) {
    const std::string path = kind == DialogKind::SaveSchema ? "/tmp/imfb_download_schema.bfbs"
                                                            : "/tmp/imfb_download_data.bin";
    const std::lock_guard lock(inbox_->mutex);
    inbox_->result = DialogResult{kind, path, {}, {}};
    return;
  }

  const int request_id = next_request_id++;
  const char* accept = kind == DialogKind::OpenSchema ? ".bfbs" : ".bin,*/*";
  const std::string path = kind == DialogKind::OpenSchema
                               ? "/tmp/imfb_upload_" + std::to_string(request_id) + ".bfbs"
                               : "/tmp/imfb_upload_" + std::to_string(request_id) + ".bin";
  web_requests.emplace(request_id, PendingWebRequest{inbox_, kind});
  imfb_open_browser_file_picker(request_id, accept, path.c_str());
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

void FileDialogs::after_open_read(const std::string& path) {
  if (path.rfind("/tmp/imfb_upload_", 0) == 0) {
    std::remove(path.c_str());
  }
}

void FileDialogs::finish_save(DialogKind /*kind*/, const std::string& path,
                              const std::string& suggested_name) {
  imfb_download_memfs_file(path.c_str(), suggested_name.c_str());
  std::remove(path.c_str());
}

#else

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

void FileDialogs::after_open_read(const std::string& /*path*/) {}

void FileDialogs::finish_save(DialogKind /*kind*/, const std::string& /*path*/,
                              const std::string& /*suggested_name*/) {}

void SDLCALL FileDialogs::on_answer(void* userdata, const char* const* files, int /*filter*/) {
  const std::unique_ptr<Request> request(static_cast<Request*>(userdata));
  DialogResult result{request->kind, {}, {}, {}};
  if (!files) {
    result.error = SDL_GetError();
  } else if (files[0]) {
    result.path = files[0];
  }
  const std::lock_guard lock(request->inbox->mutex);
  request->inbox->result = std::move(result);
}

#endif

}  // namespace sample
