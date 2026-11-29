#include "RaceView.h"
#include "InputSystem.h"

#include <iostream>

int main()
{
    try
    {
        using midnight::Race;
        Engine engine("Midnight City", midnight::RaceView::Width, midnight::RaceView::Height);
        auto &objects = engine.getObjects();
        auto &events = engine.getEvents();
        auto &replay = engine.getReplay();
        auto &timeline = engine.getTimeline(Engine::PlayerTime);
        objects.usePool(Race::PoolCapacity);
        Race race(objects, events, engine.getCamera());
        midnight::RaceView view(engine, race);

        InputSystem::registerChord(Race::BoostAction, {SDL_SCANCODE_W, SDL_SCANCODE_SPACE});
        replay.setStateCallbacks([&]() -> std::any { return race.capture(); },
                                 [&](const std::any &state) { race.restore(std::any_cast<const Race::Snapshot &>(state)); });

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
            if (Input::isKeyJustPressed(SDL_SCANCODE_F5))
                replay.startRecording();
            if (Input::isKeyJustPressed(SDL_SCANCODE_F6))
                replay.stop();
            if (Input::isKeyJustPressed(SDL_SCANCODE_F7))
                replay.startPlayback();

            if (!replay.isPlaying())
            {
                const bool throttle = Input::isKeyPressed(SDL_SCANCODE_W) ||
                                      Input::isKeyPressed(SDL_SCANCODE_UP);
                if (throttle != race.state().throttle)
                    race.input(Race::ThrottleAction, throttle ? 1.0f : 0.0f);
                if (race.state().stage == midnight::Stage::Ready && Input::isKeyJustPressed(SDL_SCANCODE_RETURN))
                {
                    timeline.unpause();
                    race.input(Race::StartAction);
                }
                if (Input::isKeyJustPressed(SDL_SCANCODE_R))
                {
                    timeline.unpause();
                    race.input(Race::RestartAction);
                }
            }

            race.advance(engine.getFrameDelta(Engine::PlayerTime));
            view.draw();
        });
    }
    catch (const std::exception &error)
    {
        std::cerr << "Midnight City: " << error.what() << '\n';
        return 1;
    }
}
