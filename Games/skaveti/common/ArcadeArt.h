#pragma once
// Art for the Milestone 5 arcade games, generated in code at startup (no image files).
// Everything is drawn through the engine's normal path: a GameObject with a Transform and a
// Sprite whose texture is one of these. Animated sprites and the font are horizontal strips,
// selected with Sprite::frame / Sprite::frameCount, which the engine already supports.

#include "Components.h"
#include "GameObjectManager.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace Art
{
    // One palette for both games: dark navy, ice-cyan accent, amber for danger, soft white text.
    namespace Color
    {
        constexpr SDL_Color Text{230, 237, 243, 255};
        constexpr SDL_Color TextDim{110, 124, 153, 255};
        constexpr SDL_Color Accent{125, 211, 252, 255};  // ice cyan
        constexpr SDL_Color Danger{251, 176, 95, 255};   // amber
        constexpr SDL_Color Panel{8, 12, 24, 225};
        constexpr SDL_Color Line{40, 52, 82, 255};
    }

    inline SDL_Color withAlpha(SDL_Color c, Uint8 a) { return SDL_Color{c.r, c.g, c.b, a}; }

    inline SDL_Color mix(SDL_Color a, SDL_Color b, float t)
    {
        t = std::clamp(t, 0.0f, 1.0f);
        auto lerp = [t](Uint8 x, Uint8 y)
        { return static_cast<Uint8>(std::lround(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t)); };
        return SDL_Color{lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), lerp(a.a, b.a)};
    }

    // Owns every texture made here and frees them when the game ends.
    class TextureBank
    {
    public:
        explicit TextureBank(SDL_Renderer *renderer) : renderer(renderer) {}
        ~TextureBank()
        {
            for (SDL_Texture *t : textures)
                SDL_DestroyTexture(t);
        }
        TextureBank(const TextureBank &) = delete;
        TextureBank &operator=(const TextureBank &) = delete;

        // Paints a w x h texture one pixel at a time. `smooth` picks linear filtering (gradients)
        // instead of nearest (crisp pixel art).
        SDL_Texture *paint(int w, int h, bool smooth, const std::function<SDL_Color(int, int)> &pixel)
        {
            SDL_Surface *surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
            if (!surface)
                return nullptr;
            auto *pixels = static_cast<Uint8 *>(surface->pixels);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const SDL_Color c = pixel(x, y);
                    Uint8 *p = pixels + y * surface->pitch + x * 4;
                    p[0] = c.r;
                    p[1] = c.g;
                    p[2] = c.b;
                    p[3] = c.a;
                }
            SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
            SDL_DestroySurface(surface);
            if (!texture)
                return nullptr;
            SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(texture, smooth ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
            textures.push_back(texture);
            return texture;
        }

        // Pixel art from text rows. Each frame is a list of equal-length rows; frames are laid out
        // left to right. Characters map to colours through `palette`; '.' is transparent.
        SDL_Texture *pixelArt(const std::vector<std::vector<const char *>> &frames,
                              const std::vector<std::pair<char, SDL_Color>> &palette)
        {
            const int fw = static_cast<int>(std::strlen(frames[0][0]));
            const int fh = static_cast<int>(frames[0].size());
            return paint(fw * static_cast<int>(frames.size()), fh, false, [&](int x, int y)
                         {
                const char ch = frames[static_cast<std::size_t>(x / fw)][static_cast<std::size_t>(y)][x % fw];
                for (const auto &[key, color] : palette)
                    if (key == ch)
                        return color;
                return SDL_Color{0, 0, 0, 0}; });
        }

        // Soft round light: white centre fading to transparent. Tint it with Sprite::color.
        SDL_Texture *glow(int size = 64)
        {
            return paint(size, size, true, [size](int x, int y)
                         {
                const float c = (static_cast<float>(size) - 1.0f) * 0.5f;
                const float d = std::hypot(static_cast<float>(x) - c, static_cast<float>(y) - c) / c;
                const float a = std::clamp(1.0f - d, 0.0f, 1.0f);
                return SDL_Color{255, 255, 255, static_cast<Uint8>(255.0f * a * a)}; });
        }

        SDL_Texture *solid() { return paint(1, 1, false, [](int, int) { return SDL_Color{255, 255, 255, 255}; }); }

        SDL_Renderer *handle() const { return renderer; }

    private:
        SDL_Renderer *renderer;
        std::vector<SDL_Texture *> textures;
    };

    // ------------------------------------------------------------------ pixel font
    // A 5x7 font drawn for these games, one glyph per 6x8 cell (1 px spacing built in).
    namespace Font
    {
        constexpr int CellW = 6;
        constexpr int CellH = 8;
        inline const char *const Chars = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ:/-.+!";

        inline const char *const Glyphs[][7] = {
            {".....", ".....", ".....", ".....", ".....", ".....", "....."},  // space
            {".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."},  // 0
            {"..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."},  // 1
            {".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"},  // 2
            {"####.", "....#", "....#", ".###.", "....#", "....#", "####."},  // 3
            {"...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."},  // 4
            {"#####", "#....", "####.", "....#", "....#", "#...#", ".###."},  // 5
            {"..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###."},  // 6
            {"#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."},  // 7
            {".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."},  // 8
            {".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.."},  // 9
            {".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"},  // A
            {"####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."},  // B
            {".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."},  // C
            {"###..", "#..#.", "#...#", "#...#", "#...#", "#..#.", "###.."},  // D
            {"#####", "#....", "#....", "####.", "#....", "#....", "#####"},  // E
            {"#####", "#....", "#....", "####.", "#....", "#....", "#...."},  // F
            {".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####"},  // G
            {"#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"},  // H
            {".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."},  // I
            {"..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."},  // J
            {"#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"},  // K
            {"#....", "#....", "#....", "#....", "#....", "#....", "#####"},  // L
            {"#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"},  // M
            {"#...#", "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#"},  // N
            {".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."},  // O
            {"####.", "#...#", "#...#", "####.", "#....", "#....", "#...."},  // P
            {".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"},  // Q
            {"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"},  // R
            {".####", "#....", "#....", ".###.", "....#", "....#", "####."},  // S
            {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."},  // T
            {"#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."},  // U
            {"#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."},  // V
            {"#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#."},  // W
            {"#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"},  // X
            {"#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."},  // Y
            {"#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"},  // Z
            {".....", "..#..", "..#..", ".....", "..#..", "..#..", "....."},  // :
            {"....#", "....#", "...#.", "..#..", ".#...", "#....", "#...."},  // /
            {".....", ".....", ".....", "#####", ".....", ".....", "....."},  // -
            {".....", ".....", ".....", ".....", ".....", ".##..", ".##.."},  // .
            {".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."},  // +
            {"..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.."},  // !
        };

        inline int count() { return static_cast<int>(std::strlen(Chars)); }

        inline int frameOf(char c)
        {
            if (c >= 'a' && c <= 'z')
                c = static_cast<char>(c - 'a' + 'A');
            const char *at = std::strchr(Chars, c);
            return (at && c != '\0') ? static_cast<int>(at - Chars) : 0;
        }

        // White glyph strip; tint with Sprite::color.
        inline SDL_Texture *make(TextureBank &bank)
        {
            return bank.paint(CellW * count(), CellH, false, [](int x, int y)
                              {
                const int glyph = x / CellW, gx = x % CellW;
                const bool on = gx < 5 && y < 7 && Glyphs[glyph][y][gx] == '#';
                return on ? SDL_Color{255, 255, 255, 255} : SDL_Color{0, 0, 0, 0}; });
        }
    }

    // A line of text with a fixed number of character slots, each slot a pooled GameObject.
    // Holds object ids only (slots in the pool are reused; ids are not).
    class TextLine
    {
    public:
        // `pixel` is the size of one font pixel on screen.
        void build(GameObjectManager &objects, SDL_Texture *font, float x, float y, int slots, float pixel,
                   SDL_Color color, int layer)
        {
            ids.clear();
            originX = x;
            cell = Font::CellW * pixel;
            for (int i = 0; i < slots; ++i)
            {
                GameObject &glyph = objects.create("text");
                glyph.add<Transform>(x + static_cast<float>(i) * cell, y, cell, Font::CellH * pixel);
                Sprite &sprite = glyph.add<Sprite>(font, Font::count());
                sprite.color = color;
                sprite.layer = layer;
                sprite.visible = false;
                ids.push_back(glyph.getId());
            }
        }

        void set(GameObjectManager &objects, const std::string &text) const
        {
            for (std::size_t i = 0; i < ids.size(); ++i)
                if (GameObject *glyph = objects.find(ids[i]))
                {
                    Sprite *sprite = glyph->get<Sprite>();
                    const bool used = i < text.size() && text[i] != ' ';
                    sprite->visible = used;
                    if (used)
                        sprite->frame = Font::frameOf(text[i]);
                }
        }

        // Places the text so it is centred on `centerX` (uses the length of `text`).
        void centre(GameObjectManager &objects, const std::string &text, float centerX)
        {
            originX = centerX - cell * static_cast<float>(text.size()) * 0.5f;
            for (std::size_t i = 0; i < ids.size(); ++i)
                if (GameObject *glyph = objects.find(ids[i]))
                    glyph->get<Transform>()->x = originX + static_cast<float>(i) * cell;
            set(objects, text);
        }

        void setColor(GameObjectManager &objects, SDL_Color color) const
        {
            for (std::uint32_t id : ids)
                if (GameObject *glyph = objects.find(id))
                    glyph->get<Sprite>()->color = color;
        }

        float width(std::size_t chars) const { return cell * static_cast<float>(chars); }

    private:
        std::vector<std::uint32_t> ids;
        float originX = 0.0f;
        float cell = 0.0f;
    };

    // Thin horizontal gauge: a dim track and a fill whose width follows a 0..1 value.
    class Gauge
    {
    public:
        void build(GameObjectManager &objects, SDL_Texture *solid, float x, float y, float width, float height,
                   SDL_Color fill, int layer)
        {
            fullWidth = width;
            GameObject &track = objects.create("gauge-track");
            track.add<Transform>(x, y, width, height);
            Sprite &t = track.add<Sprite>(solid);
            t.color = Color::Line;
            t.layer = layer;
            GameObject &bar = objects.create("gauge-fill");
            bar.add<Transform>(x, y, 0.0f, height);
            Sprite &b = bar.add<Sprite>(solid);
            b.color = fill;
            b.layer = layer + 1;
            fillId = bar.getId();
        }

        void set(GameObjectManager &objects, float value) const
        {
            if (GameObject *bar = objects.find(fillId))
                bar->get<Transform>()->width = fullWidth * std::clamp(value, 0.0f, 1.0f);
        }

        void setColor(GameObjectManager &objects, SDL_Color color) const
        {
            if (GameObject *bar = objects.find(fillId))
                bar->get<Sprite>()->color = color;
        }

    private:
        std::uint32_t fillId = 0;
        float fullWidth = 0.0f;
    };

    // A plain textured quad (backgrounds, panels, glows).
    inline GameObject &quad(GameObjectManager &objects, const char *name, SDL_Texture *texture, float x, float y,
                            float w, float h, SDL_Color tint, int layer)
    {
        GameObject &object = objects.create(name);
        object.add<Transform>(x, y, w, h);
        Sprite &sprite = object.add<Sprite>(texture);
        sprite.color = tint;
        sprite.layer = layer;
        return object;
    }

    // Short-lived pooled particle. Games move it (PhysicsBody) and fade it out.
    struct Particle : Component
    {
        Particle(float life, Uint8 startAlpha) : life(life), maxLife(life), startAlpha(startAlpha) {}
        float life;
        float maxLife;
        Uint8 startAlpha;
    };

    // Ages every Particle; fades it and returns it to the pool when it expires.
    inline void updateParticles(GameObjectManager &objects, float dt, float killBelowY)
    {
        objects.forEach<Transform, Sprite, Particle>([&](GameObject &object, Transform &t, Sprite &s, Particle &p)
                                                     {
            p.life -= dt;
            const float k = std::clamp(p.life / p.maxLife, 0.0f, 1.0f);
            s.color.a = static_cast<Uint8>(static_cast<float>(p.startAlpha) * k);
            if (p.life <= 0.0f || t.y > killBelowY)
            {
                object.active = false;
                objects.destroy(object.getId());
            } });
    }
}
