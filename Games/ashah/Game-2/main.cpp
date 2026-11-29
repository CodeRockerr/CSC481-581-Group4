#include "RaceNetwork.h"
#include "RaceView.h"

#include <iostream>

int main(int argc, char **argv)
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
        midnight::BestTime bestTime;
        bool replayedRun = false;
        midnight::RaceNetwork network(events, race.car(), argc, argv);

        Race::bindInput();
        replay.setStateCallbacks([&]() -> std::any { return race.capture(); }, [&](const std::any &state)
        {
            race.restore(std::any_cast<const Race::Snapshot &>(state));
            replayedRun = true;
            if (race.state().stage == midnight::Stage::Finished)
                view.setResult(bestTime.finish(race.state(), true));
        });
        events.subscribe(EventTypes::Input, [&](const Event &event)
        {
            if (!replayedRun || event.origin != EventOrigin::Local ||
                !(event.target == EventObjects::of(race.car())) ||
                race.state().stage != midnight::Stage::Countdown)
                return;
            const auto *input = std::get_if<InputEvent>(&event.payload);
            if (input && (input->action == Race::StartAction || input->action == Race::RestartAction))
                replayedRun = false;
        });
        events.subscribe(Race::CheckpointEvent, [&](const Event &event)
        {
            if (!midnight::acceptCheckpoint(event, event.source.ownerId))
                return;
            const auto &fields = std::get<EventFields>(event.payload);
            const auto lap = std::get<int64_t>(fields.at("lap"));
            const auto gate = std::get<int64_t>(fields.at("gate"));
            const std::string driver = event.origin == EventOrigin::Network
                ? "Rival " + std::to_string(event.source.ownerId)
                : "You";
            const std::string checkpoint = gate == midnight::Track::GateCount
                ? " finished lap " + std::to_string(lap)
                : " cleared gate " + std::to_string(gate);
            view.noteEvent(driver + checkpoint);
        });
        events.subscribe(EventTypes::Death, [&](const Event &event)
        {
            const auto *source = EventObjects::resolve(objects, event.source);
            if (source == &race.sweeper())
                view.noteEvent("Sweeper hit  +2.5s");
            else if (source == &race.serviceVan())
                view.noteEvent("Service van hit  +2.5s");
            else if (source == &race.barricade())
                view.noteEvent("Barricade hit  +2.5s");
            else
                view.noteEvent("Guardrail hit  +2.5s");
        });
        events.subscribe(EventTypes::Spawn, [&](const Event &)
        {
            view.noteEvent("Recovered at last checkpoint");
        });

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

            if (!network.online())
            {
                if (Input::isKeyJustPressed(SDL_SCANCODE_F5))
                    replay.startRecording();
                if (Input::isKeyJustPressed(SDL_SCANCODE_F6))
                    replay.stop();
                if (Input::isKeyJustPressed(SDL_SCANCODE_F7))
                    replay.startPlayback();
            }

            if (!replay.isPlaying())
            {
                const bool reverse = Input::isKeyPressed(SDL_SCANCODE_S) ||
                                     Input::isKeyPressed(SDL_SCANCODE_DOWN);
                if (reverse != race.state().reverse)
                    race.input(Race::ReverseAction, reverse ? 1.0f : 0.0f);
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

            const auto previousStage = race.state().stage;
            race.advance(engine.getFrameDelta(Engine::PlayerTime), timeline.getScale());
            if (previousStage != midnight::Stage::Finished && race.state().stage == midnight::Stage::Finished)
                view.setResult(bestTime.finish(race.state(), replayedRun));

            const auto rivals = network.update(objects, timeline.getScale(),
                                               [&](GameObject &object, const ObjectState &) { view.styleRival(object); });
            network.publish(objects);
            view.setNetworkStatus(network.mode(), rivals);
            view.draw();
        });
    }
    catch (const std::exception &error)
    {
        std::cerr << "Midnight City: " << error.what() << '\n';
        return 1;
    }
}
