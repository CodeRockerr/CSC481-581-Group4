#include "View.h"

#include "ShotControls.h"

#include <iostream>
#include <stdexcept>
#include <string_view>

int main(int argc, char **argv)
{
    try
    {
        const bool online = argc >= 3 && std::string_view(argv[1]) == "--client";
        const auto format = argc == 5 && std::string_view(argv[4]) == "text" ? WireFormat::Text : WireFormat::Binary;
        const bool solo = argc == 1 || (argc == 2 &&
            (std::string_view(argv[1]) == "--solo" || std::string_view(argv[1]) == "--practice"));
        if ((!online && !solo) || (online && (argc > 5 ||
            (argc == 5 && std::string_view(argv[4]) != "binary" && format != WireFormat::Text))))
            throw std::invalid_argument("Usage: cape_clash [--solo | --client HOST [PORT [binary|text]]]");

        Engine engine("Cape Clash", cape::Width, cape::Height);
        auto &objects = engine.getObjects();
        auto &events = engine.getEvents();
        auto &replay = engine.getReplay();
        auto &camera = engine.getCamera();
        objects.usePool(cape::PoolSize);
        cape::ShotControls controls(objects, events);

        std::unique_ptr<cape::Match> local;
        std::unique_ptr<GameplayEvents> onlineInput;
        std::unique_ptr<cape::Client> client;
        if (online)
        {
            onlineInput = std::make_unique<GameplayEvents>(events, objects, camera);
            client = std::make_unique<cape::Client>(events, argv[2],
                argc >= 4 ? cape::portFrom(argv[3]) : cape::Port, format);
        }
        else
            local = std::make_unique<cape::Match>(objects, events, camera);

        cape::View view(engine);
        if (local)
            replay.setStateCallbacks([&]() -> std::any { return local->capture(); }, [&](const std::any &snapshot)
            {
                view.clearEffects();
                local->restore(std::any_cast<const cape::Match::Snapshot &>(snapshot));
                controls.reset();
            });

        int selected = 0;
        view.draw(client ? client->round() : local->round(), client.get(), selected, 0);
        engine.run([&](float)
        {
            if (Input::isKeyJustPressed(SDL_SCANCODE_ESCAPE))
            {
                SDL_Event quit{};
                quit.type = SDL_EVENT_QUIT;
                SDL_PushEvent(&quit);
            }
            if (Input::isKeyJustPressed(SDL_SCANCODE_F))
                objects.toggleScaleMode();
            if (Input::isKeyJustPressed(SDL_SCANCODE_H))
                view.toggleHistory();
            const bool enter = Input::isKeyJustPressed(SDL_SCANCODE_RETURN);
            const bool tab = Input::isKeyJustPressed(SDL_SCANCODE_TAB);
            if (!replay.isPlaying())
                controls.action(cape::ChargeAction, Input::isKeyPressed(SDL_SCANCODE_SPACE) ? 1 : 0);
            const auto control = controls.read();
            if (client)
            {
                const float dt = engine.getFrameRealDelta();
                const auto phase = client->round().phase;
                const bool choosing = !view.historyOpen() && (phase == cape::Phase::Waiting || phase == cape::Phase::Finished) &&
                                      client->isPlayer() && client->hero() < 0;
                if (client->hero() >= 0)
                    selected = client->hero();
                if (choosing && tab)
                    selected = 1 - selected;
                if (choosing && selected == client->takenHero())
                    selected = 1 - selected;
                client->update(dt, control, choosing && enter ? selected : -1);
                client->sync(objects, [&](GameObject &object, const ObjectState &state) { view.dress(object, state.kind); });
                view.draw(client->round(), client.get(), selected, dt);
                return;
            }

            if (Input::isKeyJustPressed(SDL_SCANCODE_F5))
                replay.startRecording();
            if (Input::isKeyJustPressed(SDL_SCANCODE_F6))
                replay.stop();
            if (Input::isKeyJustPressed(SDL_SCANCODE_F7))
                replay.startPlayback();

            const int hero = local->round().soloHero;
            const auto phase = local->round().phase;
            if (!replay.isPlaying() && !view.historyOpen() && (phase == cape::Phase::Ready || phase == cape::Phase::Finished))
            {
                if (tab)
                    controls.action(cape::SelectAction, static_cast<float>(1 - hero));
                if (enter)
                {
                    engine.getTimeline(Engine::PlayerTime).unpause();
                    controls.action(cape::StartAction, 1);
                }
            }
            std::array<cape::Control, 2> fighters;
            fighters[hero] = control;
            fighters[1 - hero] = local->rival(1 - hero);
            const float dt = engine.getFrameDelta(Engine::PlayerTime);
            local->advance(dt, fighters);
            view.draw(local->round(), nullptr, local->round().soloHero, dt);
        });
    }
    catch (const std::exception &error)
    {
        std::cerr << "Cape Clash: " << error.what() << '\n';
        return 1;
    }
}
