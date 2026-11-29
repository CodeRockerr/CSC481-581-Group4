#include "RaceView.h"

#include "Image.h"

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <initializer_list>

namespace midnight
{
namespace
{
constexpr SDL_Color White{235, 249, 255, 255};
constexpr SDL_Color Cyan{107, 235, 250, 255};
constexpr SDL_Color Yellow{255, 205, 113, 255};
constexpr SDL_Color BlueGray{162, 190, 207, 255};
constexpr int FlameSize = 40;
constexpr int FlameDirections = 24;
constexpr int FlamePhases = 4;
constexpr float Pi = 3.14159265f;
constexpr SDL_FRect TunnelArea{686, 82, 721, 207};

std::string timeLabel(int hundredths)
{
    char result[24];
    std::snprintf(result, sizeof(result), "%02d:%02d.%02d", hundredths / 6000,
                  hundredths / 100 % 60, hundredths % 100);
    return result;
}

std::string timeLabel(float seconds)
{
    return timeLabel(centiseconds(seconds));
}
}

RaceView::RaceView(Engine &engine, Race &race)
    : engine(engine), race(race), renderer(engine.getRenderer().getHandle()),
      course(load("circuit.png")), titleArt(load("title.png")), buttonArt(load("button.png")),
      carArt(carAtlas()), flameArt(flameAtlas()), tunnel(tunnelForeground()),
      sweeper(loadProp("street_sweeper.png", {234, 117, 1306, 648}, 104, 52)),
      van(loadProp("service_van.png", {179, 149, 1251, 721}, 72, 44)),
      barrier(loadProp("road_barricade.png", {147, 105, 1682, 612}, 76, 32)),
      overlay(target(Width, Height)),
      hudTransform(engine.getObjects().create("race overlay").add<Transform>(0, 0, Width, Height)),
      flameTransform(engine.getObjects().create("nitro exhaust").add<Transform>(0, 0, FlameSize, FlameSize))
{
    auto &objects = engine.getObjects();
    auto &backdrop = objects.create("city backdrop");
    backdrop.add<Transform>(0, 0, 8192, 8192);
    backdrop.add<Sprite>(SDL_Color{6, 13, 25, 255}).layer = -1;
    auto &map = objects.create("neon rainfall circuit");
    map.add<Transform>(0, 0, Track::Width, Track::Height);
    map.add<Sprite>(course.get());
    auto &foreground = objects.create("tunnel foreground");
    foreground.add<Transform>(TunnelArea.x, TunnelArea.y, TunnelArea.w, TunnelArea.h);
    foreground.add<Sprite>(tunnel.get()).layer = 6;
    race.sweeper().get<Sprite>()->texture = sweeper.get();
    race.serviceVan().get<Sprite>()->texture = van.get();
    race.barricade().get<Sprite>()->texture = barrier.get();
    auto &sprite = *race.car().get<Sprite>();
    sprite.texture = carArt.get();
    sprite.frameCount = Race::CarFrames;

    auto &flame = flameTransform.owner->add<Sprite>(flameArt.get(), FlameDirections * FlamePhases);
    flame.layer = Race::CarLayer - 1;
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
    const auto drawFrames = [&]
    {
        for (int i = 0; i < Race::CarFrames; ++i)
        {
            SDL_FRect cell{static_cast<float>(i * Race::CarSize + 18), 4, 28, 56};
            SDL_RenderTextureRotated(renderer, texture.get(), nullptr, &cell,
                                     i * 360.0 / Race::CarFrames, nullptr, SDL_FLIP_NONE);
        }
    };
    drawFrames();
    SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_ADD);
    SDL_SetTextureAlphaMod(texture.get(), 108);
    drawFrames();
    SDL_SetRenderTarget(renderer, nullptr);
    return atlas;
}

RaceView::Texture RaceView::flameAtlas()
{
    constexpr std::array<int, 16> widths{10, 14, 18, 16, 18, 16, 14, 14, 12, 10, 12, 8, 6, 6, 4, 2};
    constexpr std::array<int, FlamePhases> lengths{13, 16, 14, 15};
    auto flames = target(FlamePhases * FlameSize, FlameSize);
    if (!SDL_SetRenderTarget(renderer, flames.get()))
        throw std::runtime_error(SDL_GetError());
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);

    for (int phase = 0; phase < FlamePhases; ++phase)
    {
        const float center = static_cast<float>(phase * FlameSize + FlameSize / 2);
        const int length = lengths[phase];
        for (int row = 0; row < length; ++row)
        {
            const float y = static_cast<float>(5 + row * 2);
            const float x = center + static_cast<float>(((phase % 3) - 1) * row / 3);
            const float width = static_cast<float>(widths[row]);
            rect(x - width / 2 - 1, y, width + 2, 2, {160, 30, 13, 185});
            rect(x - width / 2, y, width, 2, {244, 65, 18, 255});
            if (width > 4 && row < length - 2)
                rect(x - width / 2 + 2, y, width - 4, 2, {255, 144, 24, 255});
            if (row < 10)
            {
                const float core = static_cast<float>(std::max(2, 8 - row));
                rect(x - core / 2, y, core, 2, row < 5 ? SDL_Color{255, 246, 187, 255}
                                                        : SDL_Color{255, 201, 56, 255});
            }
        }
        rect(center + (phase % 2 == 0 ? 8.0f : -10.0f), 27 + phase * 2.0f, 2, 2,
             {255, 180, 49, 220});
        rect(center - 6 + phase * 4.0f, 35, 2, 2, {255, 95, 28, 180});
    }

    auto atlas = target(FlameDirections * FlamePhases * FlameSize, FlameSize);
    if (!SDL_SetRenderTarget(renderer, atlas.get()))
        throw std::runtime_error(SDL_GetError());
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);
    SDL_SetTextureBlendMode(flames.get(), SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(flames.get(), SDL_SCALEMODE_NEAREST);
    SDL_SetTextureScaleMode(atlas.get(), SDL_SCALEMODE_NEAREST);
    for (int phase = 0; phase < FlamePhases; ++phase)
    {
        const SDL_FRect source{static_cast<float>(phase * FlameSize), 0, FlameSize, FlameSize};
        for (int direction = 0; direction < FlameDirections; ++direction)
        {
            const float x = static_cast<float>((phase * FlameDirections + direction) * FlameSize);
            const SDL_FRect cell{x, 0, FlameSize, FlameSize};
            SDL_RenderTextureRotated(renderer, flames.get(), &source, &cell,
                                     direction * 360.0 / FlameDirections, nullptr, SDL_FLIP_NONE);
        }
    }
    SDL_SetRenderTarget(renderer, nullptr);
    return atlas;
}

void RaceView::updateFlame()
{
    const auto &state = race.state();
    auto &flame = *flameTransform.owner->get<Sprite>();
    flame.visible = state.stage == Stage::Running && state.boostTime > 0;
    if (!flame.visible)
        return;

    const auto &carSprite = *race.car().get<Sprite>();
    const int directionFrame = (carSprite.frame * FlameDirections + Race::CarFrames / 2) /
                               Race::CarFrames % FlameDirections;
    const int phase = static_cast<int>(state.boostTime * 24) % FlamePhases;
    flame.frame = phase * FlameDirections + directionFrame;

    const float rear = carSprite.frame * (2 * Pi / Race::CarFrames) + Pi / 2;
    const Point center = race.position() + direction(rear) * 40;
    flameTransform.x = center.x - FlameSize / 2;
    flameTransform.y = center.y - FlameSize / 2;
}

RaceView::Texture RaceView::tunnelForeground()
{
    auto texture = target(static_cast<int>(TunnelArea.w), static_cast<int>(TunnelArea.h));
    SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST);
    if (!SDL_SetRenderTarget(renderer, texture.get()))
        throw std::runtime_error(SDL_GetError());

    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);
    const auto mask = [&](std::initializer_list<Point> polygon)
    {
        std::vector<SDL_Vertex> vertices;
        std::vector<int> triangles;
        for (Point p : polygon)
            vertices.push_back({{p.x - TunnelArea.x, p.y - TunnelArea.y},
                                {1, 1, 1, 1}, {p.x / Track::Width, p.y / Track::Height}});
        for (int i = 1; i + 1 < static_cast<int>(vertices.size()); ++i)
            triangles.insert(triangles.end(), {0, i, i + 1});
        if (!SDL_RenderGeometry(renderer, course.get(), vertices.data(), static_cast<int>(vertices.size()),
                                triangles.data(), static_cast<int>(triangles.size())))
            throw std::runtime_error(SDL_GetError());
    };
    mask({{688, 167}, {756, 86}, {1338, 86}, {1403, 168}, {1392, 180}, {691, 178}});
    mask({{802, 162}, {867, 162}, {847, 186}, {820, 186}});
    mask({{820, 182}, {849, 182}, {849, 274}, {817, 274}, {817, 267}, {820, 261}});
    mask({{1233, 162}, {1297, 162}, {1278, 186}, {1248, 186}});
    mask({{1248, 183}, {1278, 183}, {1278, 263}, {1281, 274}, {1248, 274}});
    mask({{848, 266}, {1248, 266}, {1248, 279}, {848, 279}});
    SDL_SetRenderTarget(renderer, nullptr);
    return texture;
}

RaceView::Texture RaceView::loadProp(const char *filename, const SDL_FRect &bounds, int width, int height)
{
    auto source = load(filename);
    auto texture = target(width, height);
    SDL_SetTextureBlendMode(source.get(), SDL_BLENDMODE_NONE);
    if (!SDL_SetRenderTarget(renderer, texture.get()))
        throw std::runtime_error(SDL_GetError());
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);
    if (!SDL_RenderTexture(renderer, source.get(), &bounds, nullptr))
        throw std::runtime_error(SDL_GetError());
    SDL_SetRenderTarget(renderer, nullptr);
    return texture;
}

void RaceView::styleRival(GameObject &object)
{
    auto &sprite = *object.get<Sprite>();
    sprite.texture = carArt.get();
    sprite.frameCount = Race::CarFrames;
    sprite.layer = Race::RemoteCarLayer;
    sprite.color = {183, 196, 255, 155};
}

void RaceView::setNetworkStatus(const char *mode, std::size_t rivals)
{
    networkMode = mode;
    rivalCount = rivals;
}

void RaceView::noteEvent(const std::string &label)
{
    std::move_backward(history.begin(), history.end() - 1, history.end());
    history.front() = label;
}

void RaceView::draw()
{
    updateFlame();
    auto &serviceVan = race.serviceVan();
    const auto &path = *serviceVan.get<MovementPath>();
    serviceVan.get<Sprite>()->flipHorizontal = std::cos(path.elapsedTime * path.speed) < 0;

    auto &camera = engine.getCamera();
    const bool fixedPixels = engine.getObjects().getScaleMode() == ScaleMode::Pixel;
    logicalWidth = fixedPixels ? static_cast<float>(engine.getWindow().getWidth()) : Width;
    logicalHeight = fixedPixels ? static_cast<float>(engine.getWindow().getHeight()) : Height;
    zoom = fixedPixels ? 1.0f : 1.12f;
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
        if (showHistory)
            historyPanel();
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
    text("Keep the garage in the league.", 64, 394, White, 2.0f);
    const auto target = "3 laps in " + timeLabel(Race::QualifyingTime);
    text(target.c_str(), 64, 425, BlueGray, 1.75f);
    button("ENTER  START RACE", 64, 485);
    text("WASD drive  /  SPACE brake", 64, 581, White, 1.6f);
    text("W / UP + SPACE  nitro", 64, 607, Cyan, 1.6f);
    text(zoom == 1.0f ? "F  FIXED PIXELS" : "F  PROPORTIONAL", 64, 655, BlueGray, 1.3f);
    if (!networkMode.empty())
        text((networkMode + " / " + std::to_string(rivalCount) + " rivals").c_str(), 64, 633, Yellow, 1.5f);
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

    panel(349, 658, 907, 36);
    text("P Pause   1/2/3 Speed   F View   H Events   R Restart   F5/F6/F7 Replay",
         366, 669, BlueGray, 1.4f);
    panel(975, 157, 281, 34);
    text(zoom == 1.0f ? "VIEW  FIXED PIXELS" : "VIEW  PROPORTIONAL", 992, 169, Cyan, 1.25f);
    if (!networkMode.empty())
    {
        panel(975, 200, 281, 34);
        text((networkMode + "  " + std::to_string(rivalCount) + " RIVALS").c_str(), 992, 212, Yellow, 1.25f);
    }
    const double scale = engine.getTimeline(Engine::PlayerTime).getScale();
    const auto &replay = engine.getReplay();
    const bool paused = engine.getTimeline(Engine::PlayerTime).isPaused();
    if (replay.isRecording() || replay.isPlaying() || s.practice || paused)
    {
        panel(975, 243, 281, 38);
        char status[36];
        std::snprintf(status, sizeof(status), "%s   %.1fx",
                      replay.isPlaying() ? "REPLAY" : replay.isRecording() ? "REC" : "PRACTICE", scale);
        text(status, 992, 256, replay.isRecording() ? Yellow : Cyan, 1.4f);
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
    else if (s.stage == Stage::Running && s.elapsed < 0.65f)
    {
        panel(530, 290, 220, 76);
        text("GO!", 582, 309, Cyan, 5.0f);
    }
    if (s.recoveryTime > 0.25f)
    {
        panel(429, 188, 425, 40);
        const char *warning = s.recoveryCause == Recovery::Sweeper ? "SWEEPER HIT  +2.5s"
            : s.recoveryCause == Recovery::ServiceVan ? "SERVICE VAN HIT  +2.5s"
            : s.recoveryCause == Recovery::Barricade ? "BARRICADE HIT  +2.5s" : "GUARDRAIL HIT  +2.5s";
        text(warning, 502, 201, Yellow, 1.4f);
    }
}

void RaceView::results()
{
    const auto &s = race.state();
    panel(357, 152, 566, 365);
    text("MIDNIGHT CITY  /  RACE RESULTS", 395, 180, Cyan, 1.5f);
    const char *heading = result.replay ? "RACE REPLAY" : s.practice ? "PRACTICE COMPLETE" :
        s.elapsed <= Race::QualifyingTime ? "QUALIFIED" : "RACE COMPLETE";
    text(heading, 393, 216, White, 3.5f);
    text(timeLabel(s.elapsed).c_str(), 396, 266, Yellow, 3.0f);
    text(("TARGET " + timeLabel(Race::QualifyingTime)).c_str(), 631, 279, BlueGray, 1.4f);
    for (int i = 0; i < s.laps; ++i)
    {
        const std::string split = "LAP " + std::to_string(i + 1) + "   " + timeLabel(s.splits[i]);
        text(split.c_str(), 396, 321 + i * 27.0f, White);
    }
    text(("RECOVERIES " + std::to_string(s.wrecks)).c_str(), 631, 321, BlueGray);
    if (result.best)
        text(("BEST  " + timeLabel(*result.best)).c_str(), 631, 348, Cyan);
    if (result.delta && *result.delta != 0)
    {
        char comparison[36];
        const int delta = *result.delta;
        std::snprintf(comparison, sizeof(comparison), "%.2fs %s", std::abs(delta) / 100.0,
                      delta < 0 ? "FASTER" : "SLOWER");
        text(comparison, 631, 375, result.newBest ? Yellow : BlueGray);
    }
    else if (result.newBest)
        text("NEW PERSONAL BEST", 631, 375, Yellow);
    else if (result.delta)
        text("MATCHED BEST", 631, 375, BlueGray);

    const char *outcome = result.replay ? "Start a fresh run for a personal best."
        : s.practice ? "Start at 1x for a league qualifier."
        : s.elapsed <= Race::QualifyingTime ? "Your garage earns a spot on the grid."
        : "Beat the target to keep the garage in the league.";
    text(outcome, 396, 404, BlueGray, 1.15f);
    button("R  RACE AGAIN", 396, 432);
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
    for (const auto *vehicle : {&race.sweeper(), &race.serviceVan()})
    {
        const auto &truck = *vehicle->get<Transform>();
        const Point traffic = map({truck.x + truck.width / 2, truck.y + truck.height / 2});
        rect(traffic.x - 2, traffic.y - 2, 4, 4, {255, 136, 65, 255});
    }
    const auto &block = *race.barricade().get<Transform>();
    const Point barricade = map({block.x + block.width / 2, block.y + block.height / 2});
    rect(barricade.x - 2, barricade.y - 2, 4, 4, {255, 91, 51, 255});
    rect(next.x - 3, next.y - 3, 6, 6, Yellow);
    rect(car.x - 2, car.y - 2, 4, 4, Cyan);
}

void RaceView::historyPanel()
{
    panel(24, 145, 330, 146);
    text("RACE EVENTS", 40, 159, Cyan, 1.4f);
    for (std::size_t i = 0; i < history.size(); ++i)
        text(history[i].c_str(), 40, 186 + static_cast<float>(i) * 18.0f, White, 1.1f);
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
