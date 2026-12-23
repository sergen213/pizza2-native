#include <cstdlib>
#include <SDL3/SDL.h>
#include "core/log.h"
#include "renderer/canvas_core.h"

namespace pc2 {
namespace {
SDL_DisplayID display_at(int index) {
    int count = 0;
    SDL_DisplayID* ids = SDL_GetDisplays(&count);
    const SDL_DisplayID id = ids && index >= 0 && index < count ? ids[index] : SDL_GetPrimaryDisplay();
    SDL_free(ids);
    return id;
}

SDL_Window* make_window(const WindowRequest& r, SDL_WindowFlags api) {
    const SDL_PropertiesID p = SDL_CreateProperties();
    const int position = int(SDL_WINDOWPOS_CENTERED_DISPLAY(display_at(r.display)));
    SDL_SetStringProperty(p, SDL_PROP_WINDOW_CREATE_TITLE_STRING, r.title.c_str());
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_X_NUMBER, position);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_Y_NUMBER, position);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, r.w);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, r.h);
    // Shown only once a canvas exists, so a failed backend never flashes a window.
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER,
                          Sint64(api | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN));
    SDL_Window* window = SDL_CreateWindowWithProperties(p);
    SDL_DestroyProperties(p);
    return window;
}

void gl_attributes(bool reset_notification) {
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    int flags = SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG;
    if (const char* debug = std::getenv("PC2_GL_DEBUG"); debug && *debug == '1') flags |= SDL_GL_CONTEXT_DEBUG_FLAG;
    if (reset_notification) {
        flags |= SDL_GL_CONTEXT_ROBUST_ACCESS_FLAG;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_RESET_NOTIFICATION, SDL_GL_CONTEXT_RESET_LOSE_CONTEXT);
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, flags);
    for (const auto channel : {SDL_GL_RED_SIZE, SDL_GL_GREEN_SIZE, SDL_GL_BLUE_SIZE}) SDL_GL_SetAttribute(channel, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
}

WindowCanvas try_vulkan(const WindowRequest& r, bool allow_software) {
    WindowCanvas out;
    out.window = make_window(r, SDL_WINDOW_VULKAN);
    if (!out.window) out.error = SDL_GetError();
    else out.canvas = render::make_vulkan_canvas(out.window, r.vsync, allow_software, out.error);
    return out;
}

WindowCanvas try_opengl(const WindowRequest& r) {
    WindowCanvas out;
    for (const bool reset_notification : {true, false}) { // drivers may refuse a robust context
        gl_attributes(reset_notification);
        out.error.clear();
        out.window = make_window(r, SDL_WINDOW_OPENGL);
        if (!out.window) out.error = SDL_GetError();
        else out.canvas = render::make_opengl_canvas(out.window, r.vsync, out.error);
        if (out.canvas) break;
        if (out.window) SDL_DestroyWindow(out.window);
        out.window = nullptr;
    }
    return out;
}
} // namespace

void set_window_mode(SDL_Window* window, WindowMode mode, int display) {
    if (mode == WindowMode::Windowed) {
        SDL_SetWindowFullscreen(window, false);
        return;
    }
    const SDL_DisplayID id = display_at(display);
    if (SDL_GetDisplayForWindow(window) != id) {
        const int position = int(SDL_WINDOWPOS_CENTERED_DISPLAY(id));
        SDL_SetWindowPosition(window, position, position);
    }
    SDL_SetWindowFullscreenMode(window, mode == WindowMode::Fullscreen ? SDL_GetDesktopDisplayMode(id) : nullptr);
    SDL_SetWindowFullscreen(window, true);
}

WindowCanvas create_window_and_canvas(const WindowRequest& request, Backend backend) {
    WindowCanvas out;
    if (!SDL_WasInit(SDL_INIT_VIDEO) && !SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        out.error = std::string("no display: ") + SDL_GetError();
        return out;
    }
    std::string reasons;
    const auto attempt = [&](const char* name, WindowCanvas result) {
        if (result.canvas) {
            out = std::move(result);
            return true;
        }
        if (result.window) SDL_DestroyWindow(result.window);
        log::warn(log::Cat::Renderer, "{} is not usable: {}", name, result.error);
        reasons += (reasons.empty() ? "" : "; ") + std::string(name) + ": " + result.error;
        return false;
    };
    // Auto prefers a real OpenGL driver over a software Vulkan device, which many systems install by default.
    const bool found = backend == Backend::OpenGL ? attempt("OpenGL", try_opengl(request))
                       : backend == Backend::Vulkan ? attempt("Vulkan", try_vulkan(request, true))
                       : attempt("Vulkan", try_vulkan(request, false)) || attempt("OpenGL", try_opengl(request)) ||
                             attempt("software Vulkan", try_vulkan(request, true));
    out.error = std::move(reasons);
    if (!found) return out;
    if (request.mode != WindowMode::Windowed) set_window_mode(out.window, request.mode, request.display);
    if (!request.hidden) SDL_ShowWindow(out.window);
    const RendererStats s = out.canvas->stats();
    log::info(log::Cat::Renderer, "{} on {} ({})", s.backend, s.device, SDL_GetCurrentVideoDriver());
    return out;
}
} // namespace pc2
