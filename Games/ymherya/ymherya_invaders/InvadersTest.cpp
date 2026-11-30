// Tests for the Space Invaders helpers and for the way the game uses the pooled GameObjectManager.
#include "InvadersLevel.h"

#include "Components.h"
#include "GameObjectManager.h"

#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <vector>

#define CHECK(cond)                                                                \
    do                                                                             \
    {                                                                              \
        if (!(cond))                                                               \
        {                                                                          \
            std::fprintf(stderr, "FAILED %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            std::exit(1);                                                          \
        }                                                                          \
    } while (0)

using namespace Invaders;

namespace
{
    void testOverlap()
    {
        const SDL_FRect a{0, 0, 10, 10};
        CHECK(overlaps(a, SDL_FRect{5, 5, 10, 10}));
        CHECK(!overlaps(a, SDL_FRect{10, 0, 10, 10})); // touching edges do not count
        CHECK(!overlaps(a, SDL_FRect{20, 20, 5, 5}));
    }

    void testFormationSpeedGrowsAsInvadersDie()
    {
        const float full = formationSpeed(40, 40);
        const float half = formationSpeed(20, 40);
        const float last = formationSpeed(1, 40);
        CHECK(full > 0.0f && half > full && last > half);
        CHECK(formationSpeed(0, 0) == 0.0f);
    }

    void testShotPatterns()
    {
        ShotVelocity v[3];
        CHECK(shotPattern(false, v) == 1);
        CHECK(v[0].vx == 0.0f && v[0].vy < 0.0f);
        CHECK(shotPattern(true, v) == 3);
        CHECK(v[0].vx == 0.0f && v[1].vx == -v[2].vx && v[1].vx != 0.0f); // symmetric spread
        CHECK(v[1].vy < 0.0f && v[2].vy < 0.0f);                          // all go up
    }

    void testPointsPerRow()
    {
        CHECK(pointsForRow(0) > pointsForRow(1) && pointsForRow(1) > pointsForRow(2));
        CHECK(pointsForRow(2) == pointsForRow(3));
    }

    // The same pattern the game uses: usePool, then tryCreate for bullets.
    void testLevelAndBulletsFitThePool()
    {
        GameObjectManager objects;
        objects.usePool(PoolCapacity);

        const std::size_t levelObjects = 1 + Rows * Cols + 1 + MaxLives + 3; // bg, invaders, player, lives, meter
        for (std::size_t i = 0; i < levelObjects; ++i)
            CHECK(objects.tryCreate("level") != nullptr);
        CHECK(objects.poolInUse() == levelObjects);
        CHECK(levelObjects < PoolCapacity); // room is left for bullets

        const std::size_t bulletSlots = PoolCapacity - levelObjects;
        std::vector<std::uint32_t> bullets;
        for (std::size_t i = 0; i < bulletSlots; ++i)
        {
            GameObject *bullet = objects.tryCreate("shot");
            CHECK(bullet != nullptr);
            bullet->add<Transform>(0.0f, 0.0f, BulletW, BulletH);
            bullet->add<Bullet>(true);
            bullets.push_back(bullet->getId());
        }
        CHECK(objects.tryCreate("shot") == nullptr); // pool full: the shot is dropped
        CHECK(objects.poolPeakUsage() == PoolCapacity);

        // Destroy is deferred to the frame end flush, then the slot can be reused.
        objects.destroy(bullets.front());
        CHECK(objects.tryCreate("shot") == nullptr);
        objects.flushDestroyed();
        CHECK(objects.tryCreate("shot") != nullptr);
    }

    // Restarting the game: clear() returns every object, and the same capacity is available again.
    void testRestartReturnsEverything()
    {
        GameObjectManager objects;
        objects.usePool(PoolCapacity);
        for (int round = 0; round < 3; ++round)
        {
            for (std::size_t i = 0; i < PoolCapacity; ++i)
                CHECK(objects.tryCreate("x") != nullptr);
            CHECK(objects.tryCreate("x") == nullptr);
            objects.clear();
            CHECK(objects.poolInUse() == 0 && objects.poolAvailable() == PoolCapacity);
        }
    }
}

int main()
{
    testOverlap();
    testFormationSpeedGrowsAsInvadersDie();
    testShotPatterns();
    testPointsPerRow();
    testLevelAndBulletsFitThePool();
    testRestartReturnsEverything();
    std::puts("InvadersTest: all passed");
    return 0;
}