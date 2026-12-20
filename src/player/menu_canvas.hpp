#pragma once
#define NOMINMAX
#include <windows.h>
#include <gdiplus.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace ui {
struct GraphicsRuntime {
    ULONG_PTR token{};
    GraphicsRuntime() {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&token, &input, nullptr);
    }
    ~GraphicsRuntime() { if (token) Gdiplus::GdiplusShutdown(token); }
};

// Read SDL's original 8x8 lettering once. Keep the masks independent of
// the renderer so rebuilding a panel never requires another font install.
struct PixelFont {
    static constexpr int first = 32, count = 95;
    struct Run { int left, right, y; };
    std::array<std::vector<Run>, count> glyphs;
    bool ready = false;

    PixelFont() {
        auto surface = SDL_CreateSurface(count * 8, 8, SDL_PIXELFORMAT_ARGB8888);
        if (!surface) return;
        auto renderer = SDL_CreateSoftwareRenderer(surface);
        if (renderer) {
            std::string chars;
            for (int i = 0; i < count; ++i) chars += char(first + i);
            ready = SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) && SDL_RenderClear(renderer) &&
                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255) &&
                SDL_RenderDebugText(renderer, 0, 0, chars.c_str()) && SDL_RenderPresent(renderer);
            for (int y = 0; y < 8; ++y) {
                auto pixels = reinterpret_cast<Uint32*>(static_cast<BYTE*>(surface->pixels) + y * surface->pitch);
                for (int c = 0; c < count; ++c) {
                    int x = 0;
                    while (x < 8) {
                        if (!(pixels[c*8+x] & 255)) { ++x; continue; }
                        int left = x++;
                        while (x < 8 && (pixels[c*8+x] & 255)) ++x;
                        glyphs[c].push_back({left, x, y});
                    }
                }
            }
            SDL_DestroyRenderer(renderer);
        }
        SDL_DestroySurface(surface);
    }
};

// Coordinates are layout units. Rasterize directly into the output pixels.
class Canvas {
    Gdiplus::Bitmap bitmap;
    Gdiplus::Graphics graphics;
    float scale;
    std::vector<Gdiplus::Rect> spans;
    Gdiplus::Font fallback{Gdiplus::FontFamily::GenericSansSerif(), 11.f,
                           Gdiplus::FontStyleRegular, Gdiplus::UnitPixel};
    Gdiplus::Color ink{255,241,245,249};
public:
    Canvas(int width, int height, int pitch, void* pixels, float scale)
        : bitmap(width, height, pitch, PixelFormat32bppPARGB, static_cast<BYTE*>(pixels)),
          graphics(&bitmap), scale(scale) {
        graphics.SetPageUnit(Gdiplus::UnitPixel);
        graphics.ScaleTransform(scale, scale);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        clear();
    }
    void clear() { graphics.Clear(Gdiplus::Color(255,16,21,31)); }
    void color(BYTE r, BYTE g, BYTE b) { ink = Gdiplus::Color(255,r,g,b); }
    void fill(SDL_FRect rect) {
        Gdiplus::SolidBrush brush(ink);
        graphics.FillRectangle(&brush, rect.x, rect.y, rect.w, rect.h);
    }
    void outline(SDL_FRect rect) {
        Gdiplus::Pen pen(ink, 0.8f);
        graphics.DrawRectangle(&pen, rect.x, rect.y, rect.w, rect.h);
    }
    void line(float x, float y, float endX, float endY) {
        Gdiplus::Pen pen(ink, 1.25f);
        graphics.DrawLine(&pen, x, y, endX, endY);
    }
    void circle(float x, float y) {
        Gdiplus::Pen pen(ink, 1.25f);
        graphics.DrawEllipse(&pen, x, y, 12.f, 12.f);
    }
    void text(float x, float y, const std::string& value) {
        if (value.empty()) return;
        static const PixelFont font;
        if (font.ready && std::all_of(value.begin(), value.end(), [](unsigned char c) {
                return c >= PixelFont::first && c < PixelFont::first + PixelFont::count;
            })) {
            spans.clear();
            // Round stroke boundaries once in output space, including at fractional scales.
            auto snap = [&](float v) { return int(SDL_roundf(v * scale)); };
            for (char c : value) {
                for (auto run : font.glyphs[c - PixelFont::first]) {
                    int left = snap(x + run.left), top = snap(y + run.y);
                    spans.emplace_back(left, top, snap(x + run.right) - left,
                                       snap(y + run.y + 1) - top);
                }
                x += 8;
            }
            if (!spans.empty()) {
                auto state = graphics.Save();
                graphics.ResetTransform();
                graphics.SetSmoothingMode(Gdiplus::SmoothingModeNone);
                Gdiplus::SolidBrush brush(ink);
                graphics.FillRectangles(&brush, spans.data(), int(spans.size()));
                graphics.Restore(state);
            }
            return;
        }
        std::wstring wide(value.size(), L'\0');
        int count = MultiByteToWideChar(CP_UTF8, 0, value.data(), int(value.size()),
                                        wide.data(), int(wide.size()));
        Gdiplus::SolidBrush brush(ink);
        graphics.DrawString(wide.data(), count, &fallback, Gdiplus::PointF(x,y-3.5f),
                            Gdiplus::StringFormat::GenericTypographic(), &brush);
    }
    bool ok() {
        graphics.Flush(Gdiplus::FlushIntentionSync);
        return graphics.GetLastStatus() == Gdiplus::Ok;
    }
};

template<class Paint>
bool paint(SDL_Texture* texture, float scale, Paint draw) {
    static GraphicsRuntime runtime;
    if (!runtime.token) return SDL_SetError("Could not initialize Windows graphics");
    void* pixels;
    int pitch;
    if (!SDL_LockTexture(texture, nullptr, &pixels, &pitch)) return false;
    bool ok;
    {
        Canvas canvas(int(texture->w), int(texture->h), pitch, pixels, scale);
        draw(canvas);
        ok = canvas.ok();
    }
    SDL_UnlockTexture(texture);
    return ok || SDL_SetError("Could not draw menu");
}
}
