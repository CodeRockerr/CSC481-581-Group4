#pragma once

#include "EventObjects.h"
#include "InputSystem.h"
#include "Match.h"

#include <utility>

namespace cape
{
class ShotControls
{
public:
    ShotControls(GameObjectManager &objects, EventManager &events)
        : events(events), keys(objects.create("fighter controls")), input(keys.add<PlayerInput>()),
          intent(keys.add<PlayerIntent>())
    {
        input.jump[2] = SDL_SCANCODE_UNKNOWN;
        input.down[0] = SDL_SCANCODE_UNKNOWN;
        InputSystem::registerChord(ChargeStartAction, {SDL_SCANCODE_SPACE});
        InputSystem::registerChord(BraceAction, {SDL_SCANCODE_LSHIFT});
        InputSystem::registerChord(RightBraceAction, {SDL_SCANCODE_RSHIFT});
        InputSystem::registerChord(SuperAction, {SDL_SCANCODE_S});
        InputSystem::registerChord(LockAction, {SDL_SCANCODE_RETURN});
        InputSystem::registerChord(AimChordAction, {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN});
        binding = events.subscribe(EventTypes::Input, [&](const Event &event)
        {
            const auto *action = std::get_if<InputEvent>(&event.payload);
            if (!action || !(event.target == EventObjects::of(keys)))
                return;
            if (action->action == ChargeAction || action->action == ChargeStartAction)
                charge = action->value != 0;
            else if (action->action == BraceAction || action->action == RightBraceAction)
                block = true;
            else if (action->action == SuperAction)
                super = true;
            else if (action->action == LockAction || action->action == AimChordAction)
                lock = true;
        });
    }

    ~ShotControls()
    {
        events.unsubscribe(binding);
        InputSystem::removeChord(ChargeStartAction);
        InputSystem::removeChord(BraceAction);
        InputSystem::removeChord(RightBraceAction);
        InputSystem::removeChord(SuperAction);
        InputSystem::removeChord(LockAction);
        InputSystem::removeChord(AimChordAction);
    }

    void action(const char *name, float value)
    {
        Event event;
        event.type = EventTypes::Input;
        event.target = EventObjects::of(keys);
        event.payload = InputEvent{name, value};
        events.raise(std::move(event));
    }

    Control read()
    {
        return {static_cast<int>(input.horizontalAxis()),
                static_cast<int>(input.jumpPressed()) - static_cast<int>(input.downPressed()),
                charge, std::exchange(block, false), std::exchange(super, false),
                false, std::exchange(lock, false)};
    }

    void reset()
    {
        intent.reset();
        charge = block = super = lock = false;
    }

private:
    EventManager &events;
    GameObject &keys;
    PlayerInput &input;
    PlayerIntent &intent;
    EventManager::Subscription binding;
    bool charge = false, block = false, super = false, lock = false;
};
}
