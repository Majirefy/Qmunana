// Can SDL2 KMSDRM drive both panels at once?  Run from a Ports entry (needs DRM master).
#include <SDL.h>
#include <cstdio>

static void show(const char* tag, SDL_Window* w, SDL_Renderer* r) {
  if (!w) { std::fprintf(stderr, "%s: window FAILED: %s\n", tag, SDL_GetError()); return; }
  int x = 0, y = 0, ww = 0, wh = 0, disp = SDL_GetWindowDisplayIndex(w);
  SDL_GetWindowPosition(w, &x, &y);
  SDL_GetWindowSize(w, &ww, &wh);
  std::fprintf(stderr, "%s: display=%d pos=%d,%d size=%dx%d renderer=%s\n", tag, disp, x, y, ww,
               wh, r ? "yes" : "NO");
}

int main() {
  SDL_Init(SDL_INIT_VIDEO);
  std::fprintf(stderr, "driver=%s displays=%d\n", SDL_GetCurrentVideoDriver(),
               SDL_GetNumVideoDisplays());
  for (int i = 0; i < SDL_GetNumVideoDisplays(); ++i) {
    SDL_Rect b{};
    SDL_GetDisplayBounds(i, &b);
    std::fprintf(stderr, "display %d: %s %dx%d at %d,%d\n", i, SDL_GetDisplayName(i), b.w, b.h,
                 b.x, b.y);
  }
  SDL_Window* a = SDL_CreateWindow("top", SDL_WINDOWPOS_UNDEFINED_DISPLAY(0), 0, 1024, 768,
                                   SDL_WINDOW_SHOWN);
  SDL_Renderer* ra = a ? SDL_CreateRenderer(a, -1, SDL_RENDERER_ACCELERATED) : nullptr;
  show("top", a, ra);
  SDL_Window* b = SDL_CreateWindow("bottom", SDL_WINDOWPOS_UNDEFINED_DISPLAY(1), 0, 1024, 768,
                                   SDL_WINDOW_SHOWN);
  SDL_Renderer* rb = b ? SDL_CreateRenderer(b, -1, SDL_RENDERER_ACCELERATED) : nullptr;
  show("bottom", b, rb);
  if (ra) { SDL_SetRenderDrawColor(ra, 180, 20, 20, 255); SDL_RenderClear(ra); SDL_RenderPresent(ra); }
  if (rb) { SDL_SetRenderDrawColor(rb, 20, 20, 180, 255); SDL_RenderClear(rb); SDL_RenderPresent(rb); }
  SDL_Delay(5000);
  if (rb) SDL_DestroyRenderer(rb);
  if (b) SDL_DestroyWindow(b);
  if (ra) SDL_DestroyRenderer(ra);
  if (a) SDL_DestroyWindow(a);
  SDL_Quit();
  return 0;
}
