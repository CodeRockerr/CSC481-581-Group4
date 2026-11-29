#include "RaceView.h"

#include "Image.h"

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

namespace midnight
{
namespace
{
constexpr SDL_Color White{235, 249, 255, 255};
constexpr SDL_Color Cyan{107, 235, 250, 255};
constexpr SDL_Color Yellow{255, 205, 113, 255};
constexpr SDL_Color BlueGray{162, 190, 207, 255};

std::string timeLabel(float seconds)
{
    char result[24];
    const int hundredths = static_cast<int>(seconds * 100);
    std::snprintf(result, sizeof(result), "%02d:%02d.%02d", hundredths / 6000,
                  hundredths / 100 % 60, hundredths % 100);
    return result;
}
}

RaceView::RaceView(Engine &engine, Race &race)
    : engine(engine), race(race), renderer(engine.getRenderer().getHandle()),
      course(load("circuit.png")), titleArt(load("title.png")), buttonArt(load("button.png")),
      carArt(carAtlas()), overlay(target(Width, Height)),
      hudTransform(engine.getObjects().create("race overlay").add<Transform>(0, 0, Width, Height))
{
    auto &objects = engine.getObjects();
    auto &map = objects.create("neon rainfall circuit");
    map.add<Transform>(0, 0, Track::Width, Track::Height);
    map.add<Sprite>(course.get());
    auto &sprite = *race.car().get<Sprite>();
    sprite.texture = carArt.get();
    sprite.frameCount = Race::CarFrames;

    hudTransform.owner->add<Sprite>(overlay.get()).layer = 10;
    objects.setReferenceResolution(Width, Height);
    objects.setScaleMode(ScaleMode::Percentage);
    draw();
}

RaceView::Texture RaceView::load(const char *filename)
{
    const char *base = SDL_GetBasePath();
    const std::string path = std::string(base ? base : "") + "midnight_city_assets/" + filename;
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(loadImage(path.c_str()),
                                                                      SDL_DestroySurface);
    if (!surface)
        throw std::runtime_error("Could not load " + path + ": " + SDL_GetError());
    Texture texture(SDL_CreateTextureFromSurface(renderer, surface.get()));
    if (!texture)
        throw std::runtime_error(SDL_GetError());
    SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_LINEAR);
    return texture;
}

RaceView::Texture RaceView::target(int width, int height)
{
    Texture texture(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET,
                                      width, height));
    if (!texture)
        throw std::runtime_error(SDL_GetError());
    SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_BLEND);
    return texture;
}

RaceView::Texture RaceView::carAtlas()
{
    const auto texture = load("car.png");
    auto atlas = target(Race::CarFrames * Race::CarSize, Race::CarSize);
    SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_NONE);
    if (!SDL_SetRenderTarget(renderer, atlas.get()))
        throw std::runtime_error(SDL_GetError());
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);
    for (int i = 0; i < Race::CarFrames; ++i)
    {
        SDL_FRect cell{static_cast<float>(i * Race::CarSize + 18), 4, 28, 56};
        SDL_RenderTextureRotated(renderer, texture.get(), nullptr, &cell,
                                 i * 360.0 / Race::CarFrames, nullptr, SDL_FLIP_NONE);
    }
    SDL_SetRenderTarget(renderer, nullptr);
    return atlas;
}

void RaceView::draw()
{
    auto &camera = engine.getCamera();
    const bool fixedPixels = engine.getObjects().getScaleMode() == ScaleMode::Pixel;
    logicalWidth = fixedPixels ? static_cast<float>(engine.getWindow().getWidth()) : Width;
    logicalHeight = fixedPixels ? static_cast<float>(engine.getWindow().getHeight()) : Height;
    zoom = std::max({1.12f, logicalWidth / Track::Width, logicalHeight / Track::Height});
    const Point extent{logicalWidth / zoom, logicalHeight / zoom};
    camera.setViewport(extent.x, extent.y);
    camera.setZoom(zoom);
    camera.setBounds(0, 0, Track::Width, Track::Height);
    camera.setPosition(cameraPosition.x, cameraPosition.y);

    if (!SDL_SetRenderTarget(renderer, overlay.get()))
        throw std::runtime_error(SDL_GetError());

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);
    if (race.state().stage == Stage::Ready)
        title();
    else
    {
        gateMarker();
        hud();
        if (race.state().stage == Stage::Finished)
            results();
    }

    SDL_SetRenderTarget(renderer, nullptr);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    const Point center = race.position();
    cameraPosition.x = std::clamp(center.x - extent.x * 0.5f, 0.0f,
                                  std::max(0.0f, Track::Width - extent.x));
    cameraPosition.y = std::clamp(center.y - extent.y * 0.57f, 0.0f,
                                  std::max(0.0f, Track::Height - extent.y));
    hudTransform.x = cameraPosition.x;
    hudTransform.y = cameraPosition.y;
    hudTransform.width = extent.x;
    hudTransform.height = extent.y;
}

void RaceView::title()
{
    SDL_RenderTexture(renderer, titleArt.get(), nullptr, nullptr);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    for (int x = 0; x < 580; x += 4)
    {
        const auto opacity = static_cast<Uint8>(235 * (1.0f - x / 580.0f));
        rect(static_cast<float>(x), 0, 4, Height, {4, 12, 26, opacity});
    }

    rect(64, 156, 54, 3, Cyan);
    text("NEON RAINFALL CIRCUIT", 64, 177, Cyan, 1.75f);
    text("MIDNIGHT", 59, 235, White, 7.0f);
    text("CITY", 59, 297, Cyan, 7.0f);
    text("One night to qualify.", 64, 394, White, 2.0f);
    const auto target = "3 laps in " + timeLabel(Race::QualifyingTime);
    text(target.c_str(), 64, 425, BlueGray, 1.75f);
    button("ENTER  START RACE", 64, 485);
    text("WASD drive  /  SPACE brake", 64, 581, White, 1.6f);
    text("W + SPACE  nitro", 64, 607, Cyan, 1.6f);
}

void RaceView::hud()
{
    const auto &s = race.state();
    panel(24, 22, 295, 110);
    const std::string lap = "LAP " + std::to_string(std::min(3, s.laps + 1)) + " / 3";
    text(lap.c_str(), 40, 38, Cyan);
    text(timeLabel(s.elapsed).c_str(), 39, 63, White, 3.0f);
    const std::string sector = s.nextGate == Track::GateCount - 1
        ? "NEXT  FINISH LINE"
        : "NEXT  CHECKPOINT " + std::to_string(s.nextGate + 1);
    text(sector.c_str(), 40, 103, BlueGray, 1.25f);

    minimap();

    panel(24, 591, 290, 103);
    char speed[24];
    std::snprintf(speed, sizeof(speed), "%03d", static_cast<int>(race.speed() * .65f));
    text(speed, 40, 607, White, 3.25f);
    text("KM/H", 127, 623, BlueGray, 1.15f);
    text(s.boostTime > 0 ? "NITRO ACTIVE" : s.cooldown > 0 ? "NITRO CHARGING" : "NITRO READY",
         40, 653, s.boostTime > 0 ? Yellow : Cyan, 1.15f);
    rect(40, 672, 258, 5, {38, 62, 83, 255});
    rect(40, 672, 258 * std::clamp(1.0f - s.cooldown / 4.0f, 0.0f, 1.0f), 5, Cyan);

    panel(379, 658, 877, 36);
    text("P Pause   1/2/3 Practice speed   F Scale   R Restart   F5/F6/F7 Replay",
         396, 669, BlueGray, 1.4f);
    const double scale = engine.getTimeline(Engine::PlayerTime).getScale();
    const auto &replay = engine.getReplay();
    const bool paused = engine.getTimeline(Engine::PlayerTime).isPaused();
    if (replay.isRecording() || replay.isPlaying() || scale != 1.0 || paused)
    {
        panel(975, 157, 281, 38);
        char status[36];
        std::snprintf(status, sizeof(status), "%s   %.1fx",
                      replay.isPlaying() ? "REPLAY" : replay.isRecording() ? "REC" : "PRACTICE", scale);
        text(status, 992, 170, replay.isRecording() ? Yellow : Cyan, 1.4f);
    }
    if (s.stage == Stage::Countdown || (paused && s.stage == Stage::Running))
    {
        panel(492, 279, 296, 110);
        if (paused)
            text("PAUSED", 536, 315, Yellow, 4.0f);
        else
        {
            text("GET READY", 583, 300, Cyan, 1.5f);
            text(std::to_string(static_cast<int>(std::ceil(s.countdown))).c_str(), 619, 328, White, 5);
        }
    }
    if (s.recoveryTime > 0.25f)
    {
        panel(429, 188, 425, 40);
        text("GUARDRAIL HIT  +2.5s", 532, 201, Yellow, 1.4f);
    }
}

void RaceView::results()
{
    const auto &s = race.state();
    panel(357, 152, 566, 365);
    text("MIDNIGHT CITY  /  RACE RESULTS", 395, 180, Cyan, 1.5f);
    text(s.elapsed <= Race::QualifyingTime ? "QUALIFIED" : "RACE COMPLETE", 393, 216, White, 4.0f);
    text(timeLabel(s.elapsed).c_str(), 396, 266, Yellow, 3.0f);
    text(("TARGET " + timeLabel(Race::QualifyingTime)).c_str(), 631, 279, BlueGray, 1.4f);
    for (int i = 0; i < s.laps; ++i)
    {
        const std::string split = "LAP " + std::to_string(i + 1) + "   " + timeLabel(s.splits[i]);
        text(split.c_str(), 396, 321 + i * 27.0f, White);
    }
    text(("RECOVERIES " + std::to_string(s.wrecks)).c_str(), 631, 321, BlueGray);
    button("R  RACE AGAIN", 396, 421);
}

void RaceView::gateMarker()
{
    const auto &s = race.state();
    if (s.stage != Stage::Running)
        return;
    const Gate gate = Track::gate(s.nextGate);
    const Point side = perpendicular(gate.forward);
    const Uint8 opacity = static_cast<Uint8>(171 + 65 * std::sin(s.elapsed * 5));
    const SDL_Color paint{115, 240, 255, opacity};
    for (int i = -39; i <= 34; i += 12)
        line(screen(gate.center + side * static_cast<float>(i)),
             screen(gate.center + side * static_cast<float>(i + 5)), paint);
    const Point tip = gate.center + gate.forward * 16;
    for (float edge : {-7.0f, 7.0f})
        line(screen(gate.center + gate.forward * 8 + side * edge), screen(tip), paint);
    for (float edge : {-43.0f, 43.0f})
    {
        const Point base = gate.center + side * edge;
        line(screen(base - gate.forward * 8), screen(base + gate.forward * 8), Yellow);
    }
}

void RaceView::minimap()
{
    panel(975, 22, 281, 126);
    text("CIRCUIT", 992, 38, BlueGray, 1.25f);
    auto map = [](Point p) { return Point{1000 + p.x * .137f, 44 + p.y * .126f}; };
    for (std::size_t i = 0; i < Track::Centerline.size(); ++i)
        line(map(Track::Centerline[i]), map(Track::Centerline[(i + 1) % Track::Centerline.size()]),
             {91, 135, 154, 255});
    const Point next = map(Track::gate(race.state().nextGate).center);
    const Point car = map(race.position());
    rect(next.x - 3, next.y - 3, 6, 6, Yellow);
    rect(car.x - 2, car.y - 2, 4, 4, Cyan);
}

void RaceView::panel(float x, float y, float width, float height)
{
    rect(x, y, width, height, {7, 20, 35, 226});
    rect(x, y, width, 2, {48, 132, 158, 255});
}

void RaceView::button(const char *label, float x, float y)
{
    SDL_FRect dest{x, y, 280, 60};
    SDL_RenderTexture(renderer, buttonArt.get(), nullptr, &dest);
    constexpr float size = 1.85f;
    const float labelWidth = std::strlen(label) * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE * size;
    text(label, x + (dest.w - labelWidth) * 0.5f, y + 20, {7, 28, 47, 255}, size);
}

void RaceView::text(const char *value, float x, float y, SDL_Color color, float size)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_SetRenderScale(renderer, size, size);
    SDL_RenderDebugText(renderer, x / size, y / size, value);
    SDL_SetRenderScale(renderer, 1, 1);
}

void RaceView::line(Point from, Point to, SDL_Color color)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderLine(renderer, from.x, from.y, to.x, to.y);
}

void RaceView::rect(float x, float y, float width, float height, SDL_Color color)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_FRect rect{x, y, width, height};
    SDL_RenderFillRect(renderer, &rect);
}

Point RaceView::screen(Point world) const
{
    Point screen{};
    engine.getCamera().worldToScreen(world.x, world.y, screen.x, screen.y);
    return {screen.x * Width / logicalWidth, screen.y * Height / logicalHeight};
}
}
