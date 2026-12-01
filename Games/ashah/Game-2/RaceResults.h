#pragma once

#include "Race.h"

#include <optional>

namespace midnight
{
inline int centiseconds(float seconds)
{
    return static_cast<int>(seconds * 100);
}

struct RaceResult
{
    std::optional<int> best;
    std::optional<int> delta;
    bool newBest = false;
    bool replay = false;
};

class BestTime
{
public:
    RaceResult finish(const RaceState &race, bool replay)
    {
        RaceResult result{best, std::nullopt, false, replay};
        if (race.stage != Stage::Finished || race.practice || replay)
            return result;

        const int time = centiseconds(race.elapsed);
        if (best)
            result.delta = time - *best;
        if (!best || time < *best)
        {
            best = time;
            result.best = best;
            result.newBest = true;
        }
        return result;
    }

private:
    std::optional<int> best;
};
}
