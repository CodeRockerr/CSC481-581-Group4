#pragma once

#include "Engine.h"
#include "RaceResults.h"

namespace midnight
{
class RaceView
{
public:
    static constexpr int Width = 1280;
    static constexpr int Height = 720;

    RaceView(Engine &engine, Race &race);
    void draw();
    void toggleHistory() { showHistory = !showHistory; }
    void setResult(RaceResult value) { result = value; }
    void noteEvent(const std::string &label);
    void setNetworkStatus(const char *mode, std::size_t rivals);
    void styleRival(GameObject &object);

private:
    struct TextureDeleter
    {
        void operator()(SDL_Texture *texture) const { SDL_DestroyTexture(texture); }
    };
    using Texture = std::unique_ptr<SDL_Texture, TextureDeleter>;

    Texture load(const char *filename);
    Texture target(int width, int height);
    Texture carAtlas();
    Texture flameAtlas();
    void updateFlame();
    Texture tunnelForeground();
    Texture loadProp(const char *filename, const SDL_FRect &bounds, int width, int height);

    void title();
    void hud();
    void results();
    void gateMarker();
    void minimap();
    void historyPanel();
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
    Texture flameArt;
    Texture tunnel;
    Texture sweeper;
    Texture van;
    Texture barrier;
    Texture overlay;
    Transform &hudTransform;
    Transform &flameTransform;
    Point cameraPosition{};
    std::array<std::string, 5> history{};
    std::string networkMode;
    std::size_t rivalCount = 0;
    bool showHistory = false;
    RaceResult result;
    float zoom = 1;
    float logicalWidth = Width;
    float logicalHeight = Height;
};
}
