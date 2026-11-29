#pragma once

#include "Engine.h"
#include "Race.h"

namespace midnight
{
class RaceView
{
public:
    static constexpr int Width = 1280;
    static constexpr int Height = 720;

    RaceView(Engine &engine, Race &race);
    void draw();

private:
    struct TextureDeleter
    {
        void operator()(SDL_Texture *texture) const { SDL_DestroyTexture(texture); }
    };
    using Texture = std::unique_ptr<SDL_Texture, TextureDeleter>;

    Texture load(const char *filename);
    Texture target(int width, int height);
    Texture carAtlas();

    void title();
    void hud();
    void results();
    void gateMarker();
    void minimap();
    void panel(float x, float y, float width, float height);
    void button(const char *label, float x, float y);
    void text(const char *value, float x, float y, SDL_Color color, float size = 1.5f);
    void line(Point from, Point to, SDL_Color color);
    void rect(float x, float y, float width, float height, SDL_Color color);
    Point screen(Point world) const;

    Engine &engine;
    Race &race;
    SDL_Renderer *renderer;
    Texture course;
    Texture titleArt;
    Texture buttonArt;
    Texture carArt;
    Texture overlay;
    Transform &hudTransform;
    Point cameraPosition{};
    float zoom = 1;
    float logicalWidth = Width;
    float logicalHeight = Height;
};
}
