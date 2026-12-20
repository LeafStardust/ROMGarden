#pragma once
#define NOMINMAX
#include <windows.h>
#include <gdiplus.h>
#include <SDL3/SDL.h>
#include <string>

namespace ui {
struct GraphicsRuntime {
    ULONG_PTR token{};
    GraphicsRuntime() {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&token, &input, nullptr);
    }
    ~GraphicsRuntime() { if (token) Gdiplus::GdiplusShutdown(token); }
};

// Coordinates are layout units. Rasterize directly into the output pixels.
class Canvas {
    Gdiplus::Bitmap bitmap;
    Gdiplus::Graphics graphics;
    Gdiplus::FontFamily preferred{L"Consolas"};
    Gdiplus::Font font{preferred.IsAvailable() ? &preferred : Gdiplus::FontFamily::GenericMonospace(),
                       12.8f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel};
    Gdiplus::Color ink{255,241,245,249};
public:
    Canvas(int width, int height, int pitch, void* pixels, float scale)
        : bitmap(width, height, pitch, PixelFormat32bppPARGB, static_cast<BYTE*>(pixels)),
          graphics(&bitmap) {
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
        std::wstring wide(value.size(), L'\0');
        int count = MultiByteToWideChar(CP_UTF8, 0, value.data(), int(value.size()),
                                        wide.data(), int(wide.size()));
        Gdiplus::SolidBrush brush(ink);
        graphics.DrawString(wide.data(), count, &font, Gdiplus::PointF(x,y-3.5f),
                            Gdiplus::StringFormat::GenericTypographic(), &brush);
    }
    bool ok() {
        graphics.Flush(Gdiplus::FlushIntentionSync);
        return graphics.GetLastStatus() == Gdiplus::Ok && font.GetLastStatus() == Gdiplus::Ok;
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
