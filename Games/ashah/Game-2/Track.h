#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace midnight
{
struct Point
{
    float x;
    float y;

    Point operator+(Point rhs) const { return {x + rhs.x, y + rhs.y}; }
    Point operator-(Point rhs) const { return {x - rhs.x, y - rhs.y}; }
    Point operator*(float scale) const { return {x * scale, y * scale}; }
};

inline float dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }
inline float length(Point p) { return std::sqrt(dot(p, p)); }
inline Point unit(Point p) { return p * (1.0f / length(p)); }
inline Point perpendicular(Point p) { return {-p.y, p.x}; }
inline Point direction(float angle) { return {std::cos(angle), std::sin(angle)}; }
inline float heading(Point direction) { return std::atan2(direction.y, direction.x); }

struct Gate
{
    Point center;
    Point forward;

    bool crossed(Point from, Point to) const
    {
        const float before = dot(from - center, forward);
        const float after = dot(to - center, forward);
        if (before >= 0 || after < 0)
            return false;

        const Point crossing = from + (to - from) * (-before / (after - before));
        return std::abs(dot(crossing - center, perpendicular(forward))) <= 46.0f;
    }
};

struct Track
{
    static constexpr int Width = 1670;
    static constexpr int Height = 941;
    static constexpr float CarLimit = 46.0f;
    static constexpr int GateCount = 4;

    static constexpr Point Grid{815, 707};
    static constexpr float GridHeading = 3.14159265f;
    static constexpr std::array<Point, 48> Centerline{{
        {766, 707}, {550, 707}, {350, 706}, {250, 692}, {193, 665}, {151, 621},
        {131, 568}, {129, 509}, {144, 452}, {169, 391}, {202, 332}, {243, 276},
        {295, 235}, {356, 212}, {433, 198}, {510, 198}, {591, 204}, {678, 218},
        {764, 226}, {875, 226}, {990, 226}, {1110, 225}, {1250, 225}, {1340, 227},
        {1420, 243}, {1472, 274}, {1515, 320}, {1544, 375}, {1550, 425}, {1538, 461},
        {1508, 495}, {1462, 510}, {1414, 512}, {1358, 502}, {1302, 493}, {1259, 493},
        {1228, 506}, {1210, 531}, {1213, 557}, {1232, 586}, {1257, 619}, {1270, 651},
        {1260, 678}, {1226, 701}, {1172, 707}, {1080, 707}, {940, 707}, {830, 707}
    }};

    static Gate gate(int index)
    {
        constexpr std::array<int, GateCount> indices{9, 21, 34, 0};
        const auto i = indices[index];
        const auto previous = (i + Centerline.size() - 1) % Centerline.size();
        const auto next = (i + 1) % Centerline.size();
        return {Centerline[i], unit(Centerline[next] - Centerline[previous])};
    }

    static Point nearest(Point position)
    {
        Point nearest = Centerline.front();
        float best = std::numeric_limits<float>::max();
        for (std::size_t i = 0; i < Centerline.size(); ++i)
        {
            const Point from = Centerline[i];
            const Point segment = Centerline[(i + 1) % Centerline.size()] - from;
            const float fraction = std::clamp(dot(position - from, segment) / dot(segment, segment),
                                              0.0f, 1.0f);
            const Point candidate = from + segment * fraction;
            const Point offset = position - candidate;
            const float distance = dot(offset, offset);
            if (distance < best)
            {
                best = distance;
                nearest = candidate;
            }
        }
        return nearest;
    }
};
}
