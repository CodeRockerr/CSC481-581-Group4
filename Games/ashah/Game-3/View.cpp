#include "View.h"

#include "Image.h"
#include "EventObjects.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace cape
{
namespace
{
constexpr SDL_Color Cream{248, 247, 236, 255};
constexpr SDL_Color Muted{184, 196, 227, 255};
constexpr SDL_Color Panel{15, 20, 48, 232};
constexpr std::array<SDL_Color, 2> Colors{{{255, 193, 80, 255}, {105, 226, 255, 255}}};
constexpr std::array<const char *, 2> Names{"VOLT", "FROST"};
constexpr std::array<int, 2> EffectFrames{13, 23};
constexpr int GuardFrames = 16;

const char *hitLabel(HitSpot spot)
{
    constexpr std::array<const char *, 9> labels{"", "HEAD HIT", "BODY HIT", "LEG HIT", "MISSED", "TIME IS UP",
                                                "BARRIER HIT", "DRONE HIT", "RING OUT"};
    const auto index = static_cast<std::size_t>(spot);
    return index < labels.size() ? labels[index] : "";
}

std::vector<SDL_FRect> row(int columns, float stride, float left, float top, float width, float height)
{
    std::vector<SDL_FRect> result;
    for (int i = 0; i < columns; ++i)
        result.push_back({left + stride * i, top, width, height});
    return result;
}

std::vector<SDL_FRect> effectCells(int frames, float width, float height)
{
    std::vector<SDL_FRect> result;
    for (int i = 0; i < frames; ++i)
        result.push_back({i % 8 * width, i / 8 * height, width, height});
    return result;
}
}

View::View(Engine &engine)
    : engine(engine), renderer(engine.getRenderer().getHandle()), roof(load("rooftop.png"))
{
    auto walk = row(4, 543, 30, 45, 475, 574);
    auto voltWalk = walk;
    voltWalk.insert(voltWalk.begin(), walk.front());
    heroes[0] = atlas({
        {"volt_walk.png", voltWalk},
        {"volt_fire.png", row(4, 543, 29, 84, 484, 492), true},
        {"volt_hit.png", row(2, 887, 89, 71, 698, 740), true},
        {"volt_ko.png", row(5, 434.4f, 12, 145, 410, 419), true}},
        FighterWidth, FighterHeight, true);

    auto frostWalk = row(4, 280, 29, 21, 236, 240);
    frostWalk.insert(frostWalk.begin(), frostWalk.front());
    heroes[1] = atlas({
        {"frost.png", frostWalk},
        {"frost.png", row(4, 280, 29, 302, 236, 241)},
        {"frost.png", row(2, 280, 24, 588, 240, 233)},
        {"frost.png", row(5, 280, 1, 840, 278, 258)}},
        FighterWidth, FighterHeight, true);

    shots[0] = atlas({{"bolt.png", {{60, 265, 304, 196}, {565, 265, 406, 196},
                                  {1094, 265, 493, 196}, {1651, 265, 497, 196}}}}, 100, 58, false);
    shots[1] = atlas({{"ice.png", {{40, 213, 322, 298}, {489, 213, 423, 298},
                                 {984, 213, 574, 298}, {1602, 213, 566, 298}}}}, 100, 58, false);
    superShots[0] = atlas({{"super_volt.png", effectCells(SuperFrames[0], 72, 32)}}, 72, 32, false);
    superShots[1] = atlas({{"super_frost.png", {{224, 11, 60, 30}, {353, 11, 60, 30},
                                               {480, 11, 60, 30}, {602, 11, 60, 30}}}}, 60, 30, false);
    obstacles[0] = atlas({{"barricade.png", {{106, 325, 1314, 472}}}}, 90, 32, true);
    obstacles[1] = atlas({{"drone.png", {{91, 128, 1714, 574}}}}, 84, 28, false);
    effects[0] = atlas({{"static.png", effectCells(EffectFrames[0], 112, 112)}}, 96, 96, false);
    effects[1] = atlas({{"shatter.png", effectCells(EffectFrames[1], 100, 64)}}, 96, 96, false);
    shields[0] = atlas({{"shield_bubble.png", effectCells(GuardFrames, 72, 88)}}, 140, 152, true);
    shields[1] = atlas({{"frost_armor.png", effectCells(GuardFrames, 60, 64)}}, 140, 152, true);
    hud = target(Width, Height);

    auto &objects = engine.getObjects();
    objects.setReferenceResolution(Width, Height);
    objects.setScaleMode(ScaleMode::Percentage);
    auto &arena = objects.create("twilight rooftop");
    arena.add<Transform>(0, 0, Width, Height);
    arena.add<Sprite>(roof.get()).layer = 0;
    auto &overlay = objects.create("match overlay");
    overlay.add<Transform>(0, 0, Width, Height);
    overlay.add<Sprite>(hud.get()).layer = 12;
    impactSubscription = engine.getEvents().subscribe(Impact, [this](const Event &event) { impact(event); });

    for (int i = 0; i < 2; ++i)
    {
        auto &guard = objects.create("block effect");
        guard.add<Transform>(0, 0, 152, 152);
        auto &sprite = guard.add<Sprite>(shields[i].get(), GuardFrames);
        sprite.layer = 6;
        sprite.visible = false;
        guards[i] = &guard;
    }
}

View::~View() { engine.getEvents().unsubscribe(impactSubscription); }

View::Texture View::load(const char *file, bool whiteBackground)
{
    const char *base = SDL_GetBasePath();
    const std::string path = std::string(base ? base : "") + "cape_clash_assets/" + file;
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(loadImage(path.c_str()), SDL_DestroySurface);
    if (!surface)
        throw std::runtime_error("Could not load " + path + ": " + SDL_GetError());
    if (whiteBackground)
    {
        surface.reset(SDL_ConvertSurface(surface.get(), SDL_PIXELFORMAT_RGBA32));
        if (!surface || !SDL_LockSurface(surface.get()))
            throw std::runtime_error(SDL_GetError());
        for (int y = 0; y < surface->h; ++y)
        {
            auto *pixel = static_cast<uint8_t *>(surface->pixels) + y * surface->pitch;
            for (int x = 0; x < surface->w; ++x, pixel += 4)
            {
                const auto colors = std::minmax({pixel[0], pixel[1], pixel[2]});
                if (colors.first > 150 && colors.second - colors.first < 22)
                    pixel[3] = 0;
            }
        }
        SDL_UnlockSurface(surface.get());
    }
    Texture value(SDL_CreateTextureFromSurface(renderer, surface.get()));
    if (!value)
        throw std::runtime_error(SDL_GetError());
    SDL_SetTextureScaleMode(value.get(), whiteBackground ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    return value;
}

View::Texture View::target(int width, int height)
{
    Texture result(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, width, height));
    if (!result)
        throw std::runtime_error(SDL_GetError());
    SDL_SetTextureScaleMode(result.get(), SDL_SCALEMODE_LINEAR);
    SDL_SetTextureBlendMode(result.get(), SDL_BLENDMODE_BLEND);
    return result;
}

void View::begin(SDL_Texture *texture)
{
    if (!SDL_SetRenderTarget(renderer, texture))
        throw std::runtime_error(SDL_GetError());
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);
}

View::Texture View::atlas(const std::vector<Frames> &strips, int width, int height, bool bottom)
{
    int count = 0;
    for (const auto &strip : strips)
        count += static_cast<int>(strip.cells.size());
    auto output = target(count * width, height);
    begin(output.get());
    int index = 0;
    for (const auto &strip : strips)
    {
        auto texture = load(strip.file, strip.whiteBackground);
        SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_NONE);
        for (const auto &cell : strip.cells)
        {
            const float factor = std::min(width / cell.w, height / cell.h);
            const float w = cell.w * factor, h = cell.h * factor;
            const SDL_FRect at{index++ * width + (width - w) / 2, bottom ? height - h : (height - h) / 2, w, h};
            SDL_RenderTexture(renderer, texture.get(), &cell, &at);
        }
    }
    SDL_SetRenderTarget(renderer, nullptr);
    return output;
}

void View::dress(GameObject &object, uint16_t kind)
{
    auto &sprite = *object.get<Sprite>();
    if (kind >= BarrierKind)
    {
        const bool moving = kind == DroneKind;
        sprite.texture = obstacles[moving].get();
        sprite.frameCount = 1;
        sprite.layer = 3;
    }
    else if (kind >= SuperKind)
    {
        const int hero = kind - SuperKind;
        sprite.texture = superShots[hero].get();
        sprite.frameCount = SuperFrames[hero];
        sprite.layer = 5;
    }
    else if (kind >= ShotKind)
    {
        sprite.texture = shots[kind - ShotKind].get();
        sprite.frameCount = 4;
        sprite.layer = 5;
    }
    else
    {
        sprite.texture = heroes[kind - FighterKind].get();
        sprite.frameCount = 16;
        sprite.layer = 4;
    }
}

void View::impact(const Event &event)
{
    if (activeEffects.size() >= 12 || (event.origin == EventOrigin::Network && event.id.ownerId != 0))
        return;
    const auto *data = std::get_if<EventFields>(&event.payload);
    if (!data)
        return;
    const auto hero = integer(*data, "hero");
    const auto round = integer(*data, "round");
    const double x = number(*data, "x"), y = number(*data, "y");
    if (hero < 0 || hero > 1 || round != visibleRound || !std::isfinite(x) || !std::isfinite(y) ||
        x < -40 || x > Width + 40 || y < 0 || y > Height)
        return;
    auto *effect = engine.getObjects().tryCreate("power impact");
    if (!effect)
        return;
    const float size = integer(*data, "super") == 1 ? 154 : 96;
    effect->add<Transform>(x - size / 2, y - size / 2, size, size);
    effect->add<Sprite>(effects[hero].get(), EffectFrames[hero]).layer = 7;
    activeEffects.push_back({effect->getId(), static_cast<int>(hero)});
}

void View::clearEffects()
{
    for (const auto &effect : activeEffects)
        engine.getObjects().destroy(effect.id);
    activeEffects.clear();
}

const GameObject *View::fighterObject(int hero, bool online) const
{
    auto &objects = engine.getObjects();
    return online ? EventObjects::resolve(objects, {0, static_cast<uint32_t>(hero + 1)})
                  : objects.findByName(hero ? "Frost" : "Volt");
}

void View::updateGuards(const Round &round, bool online, float dt)
{
    const bool guarding = round.phase == Phase::Fighting && round.turn.guarding;
    guardAge = guarding ? guardAge + dt : 0;
    for (int i = 0; i < 2; ++i)
    {
        auto &sprite = *guards[i]->get<Sprite>();
        const auto *hero = fighterObject(i, online);
        sprite.visible = hero && guarding && i != round.turn.hero;
        if (sprite.visible)
        {
            const auto &fighter = *hero->get<Transform>();
            auto &guard = *guards[i]->get<Transform>();
            guard.x = fighter.x + (fighter.width - guard.width) / 2;
            guard.y = fighter.y + fighter.height - guard.height;
            sprite.frame = static_cast<int>(guardAge * GuardFrames) % GuardFrames;
        }
    }
}

void View::draw(const Round &round, const Client *client, int selected, float dt)
{
    const bool online = client != nullptr;
    visibleRound = round.id;
    auto &objects = engine.getObjects();
    if (!online)
        objects.forEach<Sprite>([&](GameObject &object, Sprite &sprite)
        {
            if (sprite.texture)
                return;
            const auto &name = object.getName();
            if (name == "Volt" || name == "Frost")
                dress(object, FighterKind + (name == "Frost"));
            if (name == "volt bolt" || name == "ice blast")
                dress(object, ShotKind + (name == "ice blast"));
            if (name == "volt super shot" || name == "frost super shot")
                dress(object, SuperKind + (name == "frost super shot"));
            if (name == "roof barrier" || name == "patrol drone")
                dress(object, name == "patrol drone" ? DroneKind : BarrierKind);
        });

    updateGuards(round, online, dt);
    activeEffects.erase(std::remove_if(activeEffects.begin(), activeEffects.end(), [&](Effect &effect)
    {
        effect.age += dt;
        const auto frame = static_cast<int>(effect.age * EffectFrames[effect.hero] / .42f);
        if (frame >= EffectFrames[effect.hero])
        {
            objects.destroy(effect.id);
            return true;
        }
        objects.find(effect.id)->get<Sprite>()->frame = frame;
        return false;
    }), activeEffects.end());

    const int hero = online ? client->hero() : round.soloHero;
    const auto phase = round.phase;
    begin(hud.get());
    if (phase == Phase::Fighting)
        drawTurn(round, hero, online);
    rect(0, 0, Width, 3, {153, 142, 255, 220});
    const bool guarding = phase == Phase::Fighting && round.turn.guarding;
    score(round.fighters[0], 0, guarding && round.turn.hero == 1);
    score(round.fighters[1], 1, guarding && round.turn.hero == 0);
    center("CAPE CLASH", 32, Cream, 2.7f);
    center(online ? "MULTIPLAYER" : "SOLO", 64, Muted, 1.4f);

    const auto &replay = engine.getReplay();
    if (replay.isPlaying())
        center("REPLAY", 102, Colors[1]);
    else if (replay.isRecording())
        center("RECORDING", 102, Colors[0]);

    if (phase == Phase::Fighting || phase == Phase::Knockout)
        center(hero == 0 ? "YOU ARE VOLT" : hero == 1 ? "YOU ARE FROST" : "WATCHING", 130, Cream, 1.5f);

    if (!showHistory && phase == Phase::Finished)
        drawScorecard(round);
    else if (!showHistory && phase == Phase::Knockout)
    {
        const int winner = std::clamp(round.winner, 0, 1);
        const std::string title = std::string(Names[winner]) + " WINS THE ROUND";
        const std::string detail = round.cause == Cause::Ringout ? "RING OUT" :
            std::string(round.turn.guardHit ? "BLOCKED  /  -" : "KNOCKOUT  /  -") +
                std::to_string(round.turn.damage) + " HP";
        message(title.c_str(), detail.c_str(), Colors[winner], 243);
    }

    if (!showHistory && (phase == Phase::Ready || phase == Phase::Waiting || phase == Phase::Finished))
    {
        if (!online || client->isPlayer())
        {
            if (phase != Phase::Finished)
                message("CHOOSE YOUR FIGHTER", "First to 3 wins.", Cream, 195);
            picker(selected, online ? client->takenHero() : -1, online && hero >= 0, online,
                   phase == Phase::Finished ? 412 : 278);
        }
        else if (phase == Phase::Waiting)
            message(round.id == 0 ? "JOINING GAME" : "WAITING FOR A SPOT",
                    "Two people can play at a time.", Cream, 243);
    }
    if (!online && engine.getTimeline(Engine::PlayerTime).isPaused())
        message("PAUSED", "Press P to resume.", Cream, 492);

    if (showHistory)
        drawHistory(round);
    rect(0, 664, Width, 56, {11, 15, 37, 240});
    center("A/D  MOVE   UP/DOWN  AIM   ENTER  LOCK   HOLD/RELEASE SPACE  SHOOT   SHIFT  BLOCK   S  SUPER", 675, Cream, 1.45f);
    center(online ? "F  DISPLAY MODE    H  HISTORY    ESC  QUIT" :
           "P  PAUSE  1/2/3  SPEED  F  DISPLAY  H  HISTORY  F5/F6/F7  RECORD / STOP / PLAY  ESC  QUIT",
           698, Muted, 1.4f);
    SDL_SetRenderTarget(renderer, nullptr);
}

void View::drawTurn(const Round &round, int localHero, bool online)
{
    const auto &turn = round.turn;
    if (turn.hero < 0 || turn.hero > 1)
        return;
    const auto &fighter = round.fighters[turn.hero];
    const auto color = Colors[turn.hero];
    if (turn.phase == ShotPhase::Aim)
    {
        if (const auto *object = fighterObject(turn.hero, online))
        {
            const auto from = muzzle(*object->get<Transform>(), fighter.facing);
            const auto velocity = shotVelocity(turn.hero, fighter.facing, fighter.aim, .60f);
            for (int i = 1; i <= 36; ++i)
            {
                const auto dot = shotPosition(from, velocity, i * .13f);
                if (dot.x < 0 || dot.x > Width || (dot.y >= Roof && dot.x >= LeftEdge && dot.x <= RightEdge))
                    break;
                if (dot.y > 0 && dot.y < Height)
                {
                    rect(dot.x - 3, dot.y - 3, 6, 6, {15, 20, 48, 220});
                    rect(dot.x - 2, dot.y - 2, 4, 4, turn.super ? Cream : color);
                }
            }
        }
    }

    rect(426, 156, 428, 106, Panel);
    rect(426, 156, 428, 3, color);
    const std::string title = localHero == turn.hero ? "YOUR TURN" : std::string(Names[turn.hero]) + "'S TURN";
    center(title.c_str(), 173, color, 2);
    const char *guard = turn.guarding ? "SHIELD UP" :
        round.fighters[1 - turn.hero].shields == 0 ? "NO SHIELDS LEFT" : "PRESS SHIFT TO GUARD";
    if (turn.phase == ShotPhase::Aim)
    {
        const auto time = static_cast<int>(std::ceil(turn.time));
        const auto angle = static_cast<int>(std::lround(fighter.aim));
        const std::string detail = std::to_string(time) + " SEC   AIM " + std::to_string(angle) +
                                   (turn.locked ? " DEG   LOCKED" : " DEG");
        center(detail.c_str(), 201, Cream, 1.45f);
        rect(445, 233, 145, 10, {55, 62, 93, 255});
        rect(445, 233, 145 * turn.charge, 10, turn.super ? Cream : color);
        const auto percent = static_cast<int>(std::lround(turn.charge * 100));
        const std::string power = turn.charging ? "POWER " + std::to_string(percent) + "%" :
                                  turn.locked ? "SPACE TO CHARGE" : "PATH AT 60% POWER";
        text(power.c_str(), 609, 232, Cream, 1.35f);
        if (localHero == 1 - turn.hero)
        {
            rect(475, 270, 330, 29, Panel);
            center(guard, 278, Cream, 1.4f);
        }
    }
    else if (turn.phase == ShotPhase::Flight)
    {
        const char *hint = turn.super ? "SUPER SHOT" : "SHOT IN THE AIR";
        if (localHero == 1 - turn.hero)
            hint = guard;
        center(hint, 217, Cream, 1.6f);
    }
    else
    {
        std::string label = hitLabel(turn.spot);
        if (turn.guardHit)
            label += " / BLOCKED";
        if (turn.damage)
            label += "   -" + std::to_string(turn.damage) + " HP";
        center(label.c_str(), 217, Cream, 1.7f);
    }
}

void View::picker(int selected, int taken, bool locked, bool online, float top)
{
    for (int i = 0; i < 2; ++i)
    {
        const float x = i ? 662 : 318;
        const auto color = i == selected ? Colors[i] : Muted;
        rect(x, top, 300, 130, Panel);
        rect(x, top, 300, i == selected ? 4 : 2, color);
        const SDL_FRect source{0, 0, FighterWidth, FighterHeight};
        const SDL_FRect dest{x + 9, top + 8, 109, 109};
        SDL_RenderTexture(renderer, heroes[i].get(), &source, &dest);
        text(Names[i], x + 120, top + 24, color, 2.4f);
        text(i ? "SNOW GODDESS" : "GOD OF THUNDER", x + 120, top + 57, Cream, 1.3f);
        if (taken == i)
            text("TAKEN", x + 120, top + 93, Muted, 1.4f);
        else if (i == selected)
            text(locked ? "READY" : "SELECTED", x + 120, top + 93, color, 1.4f);
    }
    const char *hint = locked ? "WAITING FOR THE OTHER PLAYER" :
                          online ? "TAB TO SWITCH    ENTER WHEN READY" : "TAB TO SWITCH    ENTER TO PLAY";
    rect(365, top + 140, 550, 34, Panel);
    center(hint, top + 152, Cream, 1.65f);
}

void View::drawHistory(const Round &round)
{
    rect(265, 156, 750, 365, Panel);
    rect(265, 156, 750, 3, Muted);
    center("MATCH HISTORY", 176, Cream, 2.4f);
    center(round.history.empty() ? "NO TURNS RECORDED YET" : "LAST 8 TURN RESULTS", 213, Muted, 1.4f);
    float y = 241;
    for (auto it = round.history.rbegin(); it != round.history.rend(); ++it)
    {
        const auto &entry = *it;
        const auto turn = "R" + std::to_string(entry.round) + " T" + std::to_string(entry.turn);
        text(turn.c_str(), 289, y, Muted, 1.45f);
        text(Names[entry.hero], 415, y, Colors[entry.hero], 1.45f);
        std::string result = hitLabel(entry.spot);
        if (entry.super)
            result += " / SUPER";
        if (entry.blocked)
            result += " / BLOCKED";
        text(result.c_str(), 530, y, Cream, 1.45f);
        if (entry.damage)
            text(("-" + std::to_string(entry.damage) + " HP").c_str(), 891, y, Cream, 1.45f);
        y += 28;
    }
    center("H  CLOSE HISTORY", 491, Muted, 1.4f);
}

void View::drawScorecard(const Round &round)
{
    const int winner = std::clamp(round.winner, 0, 1);
    const auto title = std::string(Names[winner]) + " WINS THE MATCH";
    rect(318, 155, 644, 240, Panel);
    rect(318, 155, 644, 3, Colors[winner]);
    center(title.c_str(), 174, Colors[winner], 2.6f);
    text(Names[0], 664, 216, Colors[0], 1.7f);
    text(Names[1], 803, 216, Colors[1], 1.7f);
    const auto &a = round.fighters[0];
    const auto &b = round.fighters[1];
    auto stat = [&](const char *label, float y, int volt, int frost)
    {
        text(label, 347, y, Muted, 1.55f);
        text(std::to_string(volt).c_str(), 670, y, Cream, 1.55f);
        text(std::to_string(frost).c_str(), 810, y, Cream, 1.55f);
    };
    stat("ROUNDS WON", 246, a.wins, b.wins);
    stat("SHOTS FIRED", 273, a.shots, b.shots);
    stat("HITS", 300, a.hits, b.hits);
    stat("DAMAGE DEALT", 327, a.damageDealt, b.damageDealt);
    stat("SHIELDS USED", 354, ShieldCharges - a.shields, ShieldCharges - b.shields);
}

void View::score(const Fighter &fighter, int hero, bool guarding)
{
    const bool reverse = hero == 1;
    constexpr float box = 346;
    const float x = reverse ? Width - box - 28 : 28;
    const auto color = Colors[hero];
    rect(x, 20, box, 99, Panel);
    rect(x, 20, box, 3, color);
    emblem(hero, x + 29, 48, 18);
    text(Names[hero], x + 55, 37, color, 2.4f);
    text((std::to_string(fighter.hp) + " HP").c_str(), x + 263, 40, Cream, 1.65f);
    rect(x + 16, 66, 314, 13, {55, 62, 93, 255});
    const float health = 314 * std::clamp(fighter.hp / 100.0f, 0.0f, 1.0f);
    if (health > 0)
        rect(reverse ? x + 330 - health : x + 16, 66, health, 13, color);
    for (int n = 0; n < WinsNeeded; ++n)
        rect(x + 17 + n * 18, 93, 12, 10, n < fighter.wins ? color : SDL_Color{72, 79, 114, 255});
    const char *badge = guarding ? "SHIELD UP" : fighter.superReady ? "SUPER READY" : "SUPER USED";
    text(("SHIELDS " + std::to_string(fighter.shields) + "/2").c_str(), x + 80, 92, Cream, 1.15f);
    text(badge, x + 218, 92, guarding || fighter.superReady ? color : Muted, 1.15f);
}

void View::message(const char *title, const char *detail, SDL_Color color, float y)
{
    rect(312, y - 13, 656, 83, Panel);
    rect(312, y - 13, 656, 2, color);
    center(title, y + 1, color, 3);
    center(detail, y + 37, Cream, 1.35f);
}

void View::emblem(int hero, float x, float y, float size)
{
    const auto c = Colors[hero];
    if (hero == 0)
    {
        const SDL_FColor fill{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 1};
        const SDL_Vertex vertices[]{{{x + .10f * size, y - size / 2}, fill, {}},
                                    {{x - .42f * size, y + .07f * size}, fill, {}},
                                    {{x - .04f * size, y + .07f * size}, fill, {}},
                                    {{x - .10f * size, y + size / 2}, fill, {}},
                                    {{x + .44f * size, y - .09f * size}, fill, {}},
                                    {{x + .08f * size, y - .09f * size}, fill, {}}};
        constexpr int indices[]{0, 1, 2, 0, 2, 5, 2, 3, 4, 2, 4, 5};
        SDL_RenderGeometry(renderer, nullptr, vertices, 6, indices, 12);
        return;
    }
    SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, 255);
    for (int n = 0; n < 6; ++n)
    {
        const float angle = 1.04719755f * n;
        const float dx = std::cos(angle), dy = std::sin(angle);
        const float tipX = x + dx * size / 2, tipY = y + dy * size / 2;
        SDL_RenderLine(renderer, x, y, tipX, tipY);
        SDL_RenderLine(renderer, tipX, tipY, tipX - (dx - dy) * size / 6, tipY - (dy + dx) * size / 6);
        SDL_RenderLine(renderer, tipX, tipY, tipX - (dx + dy) * size / 6, tipY - (dy - dx) * size / 6);
    }
}

void View::text(const char *value, float x, float y, SDL_Color color, float size)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_SetRenderScale(renderer, size, size);
    SDL_RenderDebugText(renderer, x / size, y / size, value);
    SDL_SetRenderScale(renderer, 1, 1);
}

void View::center(const char *value, float y, SDL_Color color, float size)
{
    text(value, (Width - std::strlen(value) * SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE * size) / 2, y, color, size);
}

void View::rect(float x, float y, float width, float height, SDL_Color color)
{
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    const SDL_FRect area{x, y, width, height};
    SDL_RenderFillRect(renderer, &area);
}
}
