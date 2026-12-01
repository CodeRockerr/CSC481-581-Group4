#pragma once

#include "Engine.h"
#include "Online.h"

namespace cape
{
class View
{
public:
    explicit View(Engine &engine);
    ~View();

    void dress(GameObject &object, uint16_t kind);
    void draw(const Round &round, const Client *client, int selected, float dt);
    void clearEffects();
    void toggleHistory() { showHistory = !showHistory; }
    bool historyOpen() const { return showHistory; }

private:
    struct TextureDeleter
    {
        void operator()(SDL_Texture *value) const { SDL_DestroyTexture(value); }
    };
    using Texture = std::unique_ptr<SDL_Texture, TextureDeleter>;

    struct Frames
    {
        const char *file;
        std::vector<SDL_FRect> cells;
        bool whiteBackground = false;
    };

    struct Effect
    {
        uint32_t id;
        int hero;
        float age = 0;
    };

    Texture load(const char *file, bool whiteBackground = false);
    Texture target(int width, int height);
    Texture atlas(const std::vector<Frames> &strips, int width, int height, bool bottom);
    void begin(SDL_Texture *texture);
    void impact(const Event &event);
    void updateGuards(const Round &round, bool online, float dt);
    const GameObject *fighterObject(int hero, bool online) const;
    void drawTurn(const Round &round, int localHero, bool online);
    void picker(int selected, int taken, bool locked, bool online, float top = 278);
    void drawHistory(const Round &round);
    void drawScorecard(const Round &round);
    void score(const Fighter &fighter, int hero, bool guarding);
    void message(const char *title, const char *detail, SDL_Color color, float y);
    void emblem(int hero, float x, float y, float size);
    void text(const char *value, float x, float y, SDL_Color color, float size = 2);
    void center(const char *value, float y, SDL_Color color, float size = 2);
    void rect(float x, float y, float width, float height, SDL_Color color);

    Engine &engine;
    SDL_Renderer *renderer;
    Texture roof;
    std::array<Texture, 2> heroes, shots, superShots, effects, shields, obstacles;
    std::array<GameObject *, 2> guards{};
    Texture hud;
    EventManager::Subscription impactSubscription;
    std::vector<Effect> activeEffects;
    float guardAge = 0;
    bool showHistory = false;
    int visibleRound = -1;
};
}
