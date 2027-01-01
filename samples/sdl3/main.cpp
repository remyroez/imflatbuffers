// SDL3 main-callback host: window, renderer, and Dear ImGui backends.

#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <memory>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include "app.hpp"

namespace {

struct Host {
  SDL_Window* window = nullptr;
  SDL_Renderer* renderer = nullptr;
  bool context_ready = false;
  bool platform_ready = false;
  bool renderer_ready = false;
  bool in_iterate = false;
  sample::App app;
};

struct IterateGuard {
  bool& flag;
  explicit IterateGuard(bool& f) : flag(f) { flag = true; }
  ~IterateGuard() { flag = false; }
};

SDL_AppResult fail(const char* what) {
  SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s: %s", what, SDL_GetError());
  return SDL_APP_FAILURE;
}

}  // namespace

SDL_AppResult SDL_AppInit(void** appstate, int /*argc*/, char** /*argv*/) {
  if (!SDL_Init(SDL_INIT_VIDEO)) return fail("SDL_Init");

  // SDL_AppQuit releases whatever exists, also after a failure below.
  Host* host = new Host;
  *appstate = host;

  if (const auto created = host->app.create_demo_document(); !created) {
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "demo document: %s",
                 created.Error().Detail.c_str());
    return SDL_APP_FAILURE;
  }

  float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
  if (scale <= 0.0f) scale = 1.0f;
  if (!SDL_CreateWindowAndRenderer(
          "ImFlatBuffers sample", static_cast<int>(1024 * scale), static_cast<int>(720 * scale),
          SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &host->window, &host->renderer)) {
    return fail("SDL_CreateWindowAndRenderer");
  }
  // Without VSync the loop still works, only busier.
  SDL_SetRenderVSync(host->renderer, 1);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  host->context_ready = true;
  ImGuiIO& io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  io.IniFilename = nullptr;  // Do not write imgui.ini into the working directory.
  ImGui::StyleColorsDark();
  ImGui::GetStyle().ScaleAllSizes(scale);
  ImGui::GetStyle().FontScaleDpi = scale;

  host->platform_ready = ImGui_ImplSDL3_InitForSDLRenderer(host->window, host->renderer);
  if (!host->platform_ready) return fail("ImGui_ImplSDL3_InitForSDLRenderer");
  host->renderer_ready = ImGui_ImplSDLRenderer3_Init(host->renderer);
  if (!host->renderer_ready) return fail("ImGui_ImplSDLRenderer3_Init");
  return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
  const Host* host = static_cast<Host*>(appstate);
  ImGui_ImplSDL3_ProcessEvent(event);
  if (event->type == SDL_EVENT_QUIT) return SDL_APP_SUCCESS;
  if (event->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
      event->window.windowID == SDL_GetWindowID(host->window)) {
    return SDL_APP_SUCCESS;
  }
  return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate) {
  Host* host = static_cast<Host*>(appstate);
  // AppKit modal sheet animations and Cocoa live resize can pump nested run
  // loops that re-enter SDL_AppIterate before the outer frame finishes.
  if (host->in_iterate) return SDL_APP_CONTINUE;
  const IterateGuard guard(host->in_iterate);

  if (SDL_GetWindowFlags(host->window) & SDL_WINDOW_MINIMIZED) {
    // Dialog answers wait until the window is restored.
    SDL_Delay(10);
    return SDL_APP_CONTINUE;
  }

  ImGui_ImplSDLRenderer3_NewFrame();
  ImGui_ImplSDL3_NewFrame();
  ImGui::NewFrame();
  host->app.update();
  ImGui::Render();

  const ImVec2 framebuffer_scale = ImGui::GetIO().DisplayFramebufferScale;
  SDL_SetRenderScale(host->renderer, framebuffer_scale.x, framebuffer_scale.y);
  SDL_SetRenderDrawColor(host->renderer, 30, 30, 30, SDL_ALPHA_OPAQUE);
  SDL_RenderClear(host->renderer);
  ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), host->renderer);
  SDL_RenderPresent(host->renderer);

  // Open any queued file dialog outside the ImGui frame.
  host->app.present_pending_dialog(host->window);
  return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult /*result*/) {
  const std::unique_ptr<Host> host(static_cast<Host*>(appstate));
  if (!host) return;
  if (host->renderer_ready) ImGui_ImplSDLRenderer3_Shutdown();
  if (host->platform_ready) ImGui_ImplSDL3_Shutdown();
  if (host->context_ready) ImGui::DestroyContext();
  if (host->renderer) SDL_DestroyRenderer(host->renderer);
  if (host->window) SDL_DestroyWindow(host->window);
}
