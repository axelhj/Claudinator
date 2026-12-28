#include "draw.hpp"
#define STB_TRUETYPE_IMPLEMENTATION
#if __has_include(<stb_truetype.h>)
#include <stb_truetype.h>
#else
#include <imstb_truetype.h>
#endif

#include <cmath>
#include <fstream>
#include <stdexcept>
#include <vector>

struct Font::Atlas {
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    stbtt_bakedchar glyphs[95]{};
    static constexpr int side = 512;
    float cap = 0;
    ~Atlas() { SDL_DestroyTexture(texture); }
};

Font::Font(SDL_Renderer* renderer) : atlas_(std::make_unique<Atlas>()) {
    auto& a = *atlas_;
    a.renderer = renderer;
    std::vector<unsigned char> data;
    for (const char* path : {"/System/Library/Fonts/Supplemental/Arial Bold.ttf",
                             "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                             "/usr/share/fonts/truetype/liberation2/LiberationSans-Bold.ttf",
                             "C:/Windows/Fonts/arialbd.ttf"}) {
        std::ifstream file(path, std::ios::binary);
        if (!file) continue;
        data.assign(std::istreambuf_iterator<char>(file), {});
        if (!data.empty()) break;
    }
    if (data.empty()) return; // SDL's built-in font is always available.
    std::vector<unsigned char> bitmap(a.side*a.side);
    if (stbtt_BakeFontBitmap(data.data(), 0, 42, bitmap.data(), a.side, a.side, 32, 95, a.glyphs)<=0)
        throw std::runtime_error("Cannot rasterize font");
    a.cap = -a.glyphs['H'-32].yoff;
    std::vector<Uint32> pixels;
    pixels.reserve(bitmap.size());
    for (Uint32 alpha : bitmap) pixels.push_back(0xffffffu | (alpha<<24));
    a.texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                  SDL_TEXTUREACCESS_STATIC, a.side, a.side);
    if (!a.texture || !SDL_UpdateTexture(a.texture, nullptr, pixels.data(), a.side*4)
        || !SDL_SetTextureBlendMode(a.texture, SDL_BLENDMODE_BLEND))
        throw std::runtime_error(SDL_GetError());
}

Font::~Font() = default;

bool Font::draw(float x, float y, float size, const char* text, SDL_Color color, bool right) {
    auto& a = *atlas_;
    if (!a.texture) {
        if (right) x -= 8 * SDL_strlen(text);
        return SDL_SetRenderDrawColor(a.renderer, color.r, color.g, color.b, color.a)
            && SDL_RenderDebugText(a.renderer, x, y, text);
    }
    if (!SDL_SetTextureColorMod(a.texture, color.r, color.g, color.b)) return false;
    const float scale = size/a.cap;
    const auto glyph = [&](unsigned char c) -> const stbtt_bakedchar& {
        return a.glyphs[(c>=32 && c<127 ? c : '?')-32];
    };
    if (right) for (auto p = text; *p; ++p) x -= glyph(*p).xadvance * scale;
    for (; *text; ++text) {
        auto& ch = glyph(*text);
        if (ch.x1>ch.x0) {
            SDL_FRect src{float(ch.x0), float(ch.y0), float(ch.x1-ch.x0), float(ch.y1-ch.y0)};
            SDL_FRect dest{std::round(x+ch.xoff*scale), std::round(y+size+ch.yoff*scale),
                           src.w*scale, src.h*scale};
            if (!SDL_RenderTexture(a.renderer, a.texture, &src, &dest)) return false;
        }
        x += ch.xadvance * scale;
    }
    return true;
}
