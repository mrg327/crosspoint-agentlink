#include "SdlView.h"

#include <SDL.h>
#include <SimHost.h>

#include <cstdio>
#include <string>
#include <vector>

namespace sim {
namespace {

// A full or half refresh flashes the panel; a fast one does not.
constexpr unsigned kFlashMs = 120;

bool buttonForKey(SDL_Keycode k, Button& b) {
  switch (k) {
    case SDLK_UP:
      b = Button::Up;
      return true;
    case SDLK_DOWN:
      b = Button::Down;
      return true;
    case SDLK_LEFT:
      b = Button::Left;
      return true;
    case SDLK_RIGHT:
      b = Button::Right;
      return true;
    case SDLK_h:
    case SDLK_HOME:
      b = Button::Home;
      return true;
    case SDLK_p:
    case SDLK_END:
      b = Button::Power;
      return true;
    case SDLK_ESCAPE:
    case SDLK_BACKSPACE:
      b = Button::Back;
      return true;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
      b = Button::Confirm;
      return true;
    default:
      return false;
  }
}

}  // namespace

SdlView::~SdlView() {
  if (texture_) SDL_DestroyTexture(static_cast<SDL_Texture*>(texture_));
  if (renderer_) SDL_DestroyRenderer(static_cast<SDL_Renderer*>(renderer_));
  if (window_) SDL_DestroyWindow(static_cast<SDL_Window*>(window_));
  if (window_) SDL_Quit();
}

bool SdlView::open(int scale, const char* title) {
  w_ = logicalW();
  h_ = logicalH();
  if (w_ <= 0 || h_ <= 0) return false;
  scale_ = scale < 1 ? 1 : scale;
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return false;
  }
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
  auto* win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w_ * scale_, h_ * scale_, 0);
  if (!win) {
    fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
    SDL_Quit();
    return false;
  }
  window_ = win;
  auto* r = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!r) r = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
  if (!r) {
    fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
    return false;
  }
  renderer_ = r;
  texture_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w_, h_);
  if (!texture_) {
    fprintf(stderr, "SDL_CreateTexture: %s\n", SDL_GetError());
    return false;
  }
  return true;
}

bool SdlView::poll() {
  SDL_Event e;
  while (SDL_PollEvent(&e)) {
    switch (e.type) {
      case SDL_QUIT:
        return false;
      case SDL_MOUSEBUTTONDOWN:
        if (e.button.button == SDL_BUTTON_LEFT) {
          mouseDown_ = true;
          setTouchLogical(true, e.button.x / scale_, e.button.y / scale_);
        }
        break;
      case SDL_MOUSEMOTION:
        if (mouseDown_) setTouchLogical(true, e.motion.x / scale_, e.motion.y / scale_);
        break;
      case SDL_MOUSEBUTTONUP:
        if (e.button.button == SDL_BUTTON_LEFT && mouseDown_) {
          mouseDown_ = false;
          setTouchLogical(false, e.button.x / scale_, e.button.y / scale_);
        }
        break;
      case SDL_KEYDOWN:
      case SDL_KEYUP: {
        const bool down = e.type == SDL_KEYDOWN;
        Button b;
        if (buttonForKey(e.key.keysym.sym, b)) {
          if (!e.key.repeat) setButton(b, down);
        } else if (down && !e.key.repeat && e.key.keysym.sym == SDLK_SPACE) {
          paused_ = !paused_;
          std::string t = paused_ ? "CrossPoint sim (paused: space resumes, . steps 100 ms)" : "CrossPoint sim";
          SDL_SetWindowTitle(static_cast<SDL_Window*>(window_), t.c_str());
        } else if (down && e.key.keysym.sym == SDLK_PERIOD && paused_) {
          ++steps_;
        }
        break;
      }
      default:
        break;
    }
  }
  return true;
}

void SdlView::present() {
  const unsigned now = SDL_GetTicks();
  const bool flashing = flashUntilMs_ && now < flashUntilMs_;
  if (flashUntilMs_ && !flashing) {
    flashUntilMs_ = 0;
    dirty_ = true;
  }
  const Frame& f = lastFrame();
  if (f.seq != seq_) {
    seq_ = f.seq;
    dirty_ = true;
    if (f.refreshMode != 2) flashUntilMs_ = now + kFlashMs;
  }
  if (!dirty_) return;
  dirty_ = false;
  std::string gray;
  int w = 0, h = 0;
  if (!logicalGray(gray, w, h) || w != w_ || h != h_) return;
  const bool invert = flashUntilMs_ && now < flashUntilMs_;
  std::vector<uint32_t> px(size_t(w) * h);
  for (size_t i = 0; i < px.size(); ++i) {
    const uint32_t g = invert ? 255 - static_cast<uint8_t>(gray[i]) : static_cast<uint8_t>(gray[i]);
    px[i] = 0xFF000000u | (g << 16) | (g << 8) | g;
  }
  auto* r = static_cast<SDL_Renderer*>(renderer_);
  SDL_UpdateTexture(static_cast<SDL_Texture*>(texture_), nullptr, px.data(), w * 4);
  SDL_RenderClear(r);
  SDL_RenderCopy(r, static_cast<SDL_Texture*>(texture_), nullptr, nullptr);
  SDL_RenderPresent(r);
}

}  // namespace sim
