#pragma once
// Pieces shared by the Milestone 5 arcade games (Space Invaders, Brick Breaker): the HUD,
// the chord binding, and test helpers. Everything is built from ordinary engine
// GameObjects (Transform + Sprite), so it is allocated from the same pool as the gameplay.
// The pieces keep object ids, never pointers: a pooled slot can be reused by a new object,
// but an id is never handed out twice during one level.

#include "Components.h"
#include "common/ArcadeArt.h"
#include "EventManager.h"
#include "EventObjects.h"
#include "GameObjectManager.h"
#include "Input.h"
#include "InputSystem.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace Arcade
{
    constexpr int HudLayer = 10;

    inline GameObject &makeRect(GameObjectManager &objects, const char *name, float x, float y,
                                float width, float height, SDL_Color color, int layer = 0)
    {
        GameObject &object = objects.create(name);
        object.add<Transform>(x, y, width, height);
        object.add<Sprite>(color).layer = layer;
        return object;
    }

    // The HUD both arcade games share: score, lives, one ability gauge, a live pool gauge,
    // a pause label, a fading controls hint and an end-of-game panel. Built from pooled
    // GameObjects (text glyphs and quads), so it costs pool slots like everything else.
    class Hud
    {
    public:
        struct Setup
        {
            float viewWidth = 1280.0f;
            float bottom = 62.0f;            // y of the rule under the HUD strip
            float hintY = 700.0f;
            float panelY = 280.0f;           // top of the end-of-game panel
            int lives = 3;
            SDL_Texture *lifeIcon = nullptr; // drawn once per life
            float lifeIconW = 30.0f, lifeIconH = 16.0f;
            const char *hint = "";
        };

        void build(GameObjectManager &objects, SDL_Texture *font, SDL_Texture *solid, const Setup &setup)
        {
            view = setup.viewWidth;
            const int hud = HudLayer;
            Art::quad(objects, "hud-rule", solid, 24.0f, setup.bottom, view - 48.0f, 1.0f, Art::Color::Line, hud);
            scoreLabel.build(objects, font, 24.0f, 14.0f, 5, 2.0f, Art::Color::TextDim, hud);
            scoreLabel.set(objects, "SCORE");
            scoreText.build(objects, font, 24.0f, 32.0f, 5, 3.0f, Art::Color::Text, hud);
            livesLabel.build(objects, font, 200.0f, 14.0f, 5, 2.0f, Art::Color::TextDim, hud);
            livesLabel.set(objects, "LIVES");
            lifeIcons.clear();
            for (int i = 0; i < setup.lives; ++i)
                lifeIcons.push_back(Art::quad(objects, "hud-life", setup.lifeIcon ? setup.lifeIcon : solid,
                                              200.0f + static_cast<float>(i) * (setup.lifeIconW + 6.0f), 36.0f,
                                              setup.lifeIconW, setup.lifeIconH, setup.lifeIcon ? SDL_Color{255, 255, 255, 255} : Art::Color::Accent, hud)
                                        .getId());
            abilityLabel.build(objects, font, 340.0f, 14.0f, 16, 2.0f, Art::Color::TextDim, hud);
            abilityGauge.build(objects, solid, 340.0f, 40.0f, 190.0f, 4.0f, Art::Color::Accent, hud);
            poolLabel.build(objects, font, view - 24.0f - 154.0f, 14.0f, 13, 2.0f, Art::Color::TextDim, hud);
            poolGauge.build(objects, solid, view - 24.0f - 154.0f, 40.0f, 154.0f, 4.0f, Art::withAlpha(Art::Color::Text, 200), hud);

            const float px = view * 0.5f - 300.0f, py = setup.panelY;
            panelIds = {Art::quad(objects, "panel", solid, px, py, 600.0f, 150.0f, Art::Color::Panel, hud + 2).getId(),
                        Art::quad(objects, "panel-top", solid, px, py, 600.0f, 2.0f, Art::Color::Accent, hud + 3).getId(),
                        Art::quad(objects, "panel-bottom", solid, px, py + 148.0f, 600.0f, 2.0f, Art::Color::Accent, hud + 3).getId()};
            for (std::uint32_t id : panelIds)
                objects.find(id)->get<Sprite>()->visible = false;
            titleText.build(objects, font, 0.0f, py + 26.0f, 12, 6.0f, Art::Color::Text, hud + 4);
            subText.build(objects, font, 0.0f, py + 104.0f, 30, 2.0f, Art::Color::TextDim, hud + 4);
            pausedText.build(objects, font, 0.0f, py - 50.0f, 6, 4.0f, Art::Color::Text, hud + 4);
            pausedText.centre(objects, "PAUSED", view * 0.5f);
            pausedText.set(objects, "");
            hintText.build(objects, font, 0.0f, setup.hintY, static_cast<int>(std::strlen(setup.hint)), 2.0f, Art::Color::TextDim, hud);
            hintText.centre(objects, setup.hint, view * 0.5f);
        }

        // Per-frame values. `abilityReady` lights the label; `abilityFill` is 0..1.
        void update(GameObjectManager &objects, int score, int lives, const char *ability, bool abilityReady,
                    float abilityFill, bool paused, float playTime) const
        {
            scoreText.set(objects, padded(score, 5));
            for (std::size_t i = 0; i < lifeIcons.size(); ++i)
                if (GameObject *icon = objects.find(lifeIcons[i]))
                    icon->get<Sprite>()->visible = static_cast<int>(i) < lives;
            abilityLabel.set(objects, std::string(ability) + (abilityReady ? "  READY" : "  A+D"));
            abilityLabel.setColor(objects, abilityReady ? Art::Color::Accent : Art::Color::TextDim);
            abilityGauge.set(objects, abilityFill);
            char pool[32];
            std::snprintf(pool, sizeof(pool), "POOL %3zu/%zu", objects.poolInUse(), objects.poolCapacity());
            poolLabel.set(objects, pool);
            poolGauge.set(objects, objects.poolCapacity() ? static_cast<float>(objects.poolInUse()) / static_cast<float>(objects.poolCapacity()) : 0.0f);
            pausedText.set(objects, paused ? "PAUSED" : "");
            hintText.setColor(objects, Art::withAlpha(Art::Color::TextDim, static_cast<Uint8>(255.0f * std::clamp(6.0f - playTime, 0.0f, 1.0f))));
        }

        void showResult(GameObjectManager &objects, bool won, const char *title, int score)
        {
            const SDL_Color edge = won ? Art::Color::Accent : Art::Color::Danger;
            for (std::size_t i = 0; i < panelIds.size(); ++i)
                if (GameObject *o = objects.find(panelIds[i]))
                {
                    o->get<Sprite>()->visible = true;
                    if (i > 0)
                        o->get<Sprite>()->color = edge;
                }
            titleText.centre(objects, title, view * 0.5f);
            titleText.setColor(objects, edge);
            subText.centre(objects, "SCORE " + padded(score, 5) + "   ENTER TO REPLAY", view * 0.5f);
        }

        static std::string padded(int value, int digits)
        {
            std::string s = std::to_string(std::max(0, value));
            return s.size() >= static_cast<std::size_t>(digits) ? s : std::string(static_cast<std::size_t>(digits) - s.size(), '0') + s;
        }

    private:
        float view = 1280.0f;
        Art::TextLine scoreLabel, scoreText, livesLabel, abilityLabel, poolLabel, titleText, subText, pausedText, hintText;
        Art::Gauge abilityGauge, poolGauge;
        std::vector<std::uint32_t> lifeIcons;
        std::vector<std::uint32_t> panelIds;
    };

    // Ends Engine::run() the same way closing the window does.
    inline void requestQuit()
    {
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
    }

    // Saves the last presented frame as a BMP. Used by the --verify runs to leave evidence.
    inline bool saveScreenshot(SDL_Renderer *renderer, const std::string &path)
    {
        SDL_Surface *surface = SDL_RenderReadPixels(renderer, nullptr);
        if (!surface)
            return false;
        const bool saved = SDL_SaveBMP(surface, path.c_str());
        SDL_DestroySurface(surface);
        return saved;
    }
}

namespace Arcade
{
    // --verify only: "presses" A+D for this frame through the engine's real chord detector
    // (InputSystem::poll with a scripted key source), so the scripted runs exercise the same
    // chord path a player does. The engine's own poll this frame sees the real keyboard, where
    // the keys are up, so the chord re-arms between scripted presses.
    inline void pressMoveChordForTest(EventManager &events, GameObjectManager &objects)
    {
        auto held = [](SDL_Scancode key) { return key == SDL_SCANCODE_A || key == SDL_SCANCODE_D; };
        InputSystem::poll(events, objects, InputSystem::KeySource{held, held});
    }

    // The games' chord: move-left and move-right held together, using the engine's chord system
    // (InputSystem::registerChord, Milestone 5). Registered twice, for A+D and for the arrow keys;
    // either one raises one Input event per press, and the keys still move the player on their own.
    inline const std::string ArrowsSuffix = "_arrows";

    inline void registerMoveChord(const std::string &action)
    {
        InputSystem::registerChord(action, {SDL_SCANCODE_A, SDL_SCANCODE_D});
        InputSystem::registerChord(action + ArrowsSuffix, {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT});
    }

    inline bool isMoveChord(const std::string &received, const std::string &action)
    {
        return received == action || received == action + ArrowsSuffix;
    }
}
