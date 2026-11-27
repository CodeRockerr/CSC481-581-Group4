#pragma once
#include <SDL3/SDL.h>
#include "Window.h"

class Renderer
{
public:
    explicit Renderer(Window &window);
    ~Renderer();

    void clear();
    void present();

    // Background colour used by clear(). Defaults to the original sky blue so existing games
    // look the same; a game with a different setting (e.g. space) sets its own.
    void setClearColor(SDL_Color color) { clearColor = color; }
    SDL_Color getClearColor() const { return clearColor; }

    SDL_Renderer *getHandle() const { return renderer; }

private:
    SDL_Renderer *renderer = nullptr;
    SDL_Color clearColor{0, 90, 180, 255};
};
