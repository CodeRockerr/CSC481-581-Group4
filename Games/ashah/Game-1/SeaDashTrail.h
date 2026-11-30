#pragma once
#include "Components.h"
#include "GameObjectManager.h"
#include <algorithm>

namespace Sea
{
    class DashTrail
    {
    public:
        explicit DashTrail(std::size_t capacity = 32)
        {
            objects.usePool(capacity);
            objects.setScaleMode(ScaleMode::Percentage);
        }

        void emit(const Transform &diver, int direction, SDL_Texture *bubbles)
        {
            for (int i = 0; i < 8; ++i)
            {
                auto *particle = objects.tryCreate("current-dash");
                if (!particle) break;
                const float size = 14.f + 3.f * (i % 3);
                const float x = diver.x + diver.width * .5f - direction * (12.f + i * 6.f);
                const float y = diver.y + diver.height * .58f + (i % 4 - 2) * 9.f;
                particle->add<Transform>(x - size / 2, y - size / 2, size, size);
                auto &sprite = particle->add<Sprite>(bubbles, 3);
                sprite.color = {128, 246, 255, 225};
                auto &puff = particle->add<Puff>();
                puff.drift = -direction * (45.f + i * 5.f);
            }
        }

        void update(float dt)
        {
            if (dt <= 0) return;
            objects.forEach<Transform, Sprite, Puff>([&](GameObject &object, Transform &t, Sprite &sprite, Puff &puff)
            {
                puff.remaining -= dt;
                if (puff.remaining <= 0)
                {
                    objects.destroy(object.getId());
                    return;
                }
                t.x += puff.drift * dt;
                t.y -= 34.f * dt;
                const float fade = puff.remaining / Lifetime;
                sprite.color.a = static_cast<Uint8>(225 * fade);
                sprite.frame = std::min(2, static_cast<int>(3 * (1 - fade)));
            });
            objects.flushDestroyed();
        }

        void draw(SDL_Renderer *renderer, int width, int height, const Camera &camera)
        {
            if (inUse() == 0) return;
            objects.setReferenceResolution(static_cast<int>(camera.getViewportWidth()),
                                           static_cast<int>(camera.getViewportHeight()));
            objects.copySnapshot(snapshot);
            objects.drawSnapshot(snapshot, renderer, width, height, camera);
        }

        void clear() { objects.clear(); }
        std::size_t inUse() const { return objects.poolInUse(); }
        std::size_t capacity() const { return objects.poolCapacity(); }
        std::size_t peak() const { return objects.poolPeakUsage(); }

    private:
        static constexpr float Lifetime = .36f;
        struct Puff : Component
        {
            float remaining = Lifetime;
            float drift = 0;
        };

        GameObjectManager objects;
        std::vector<RenderItem> snapshot;
    };
}
