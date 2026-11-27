#include "Renderer.h"
#include <stdexcept>

Renderer::Renderer(Window &window)
{
    renderer = SDL_CreateRenderer(window.getHandle(), nullptr);
    if (!renderer)
    {
        throw std::runtime_error(std::string("Failed to create renderer: ") + SDL_GetError());
    }
    SDL_SetRenderVSync(renderer, 0);
}

Renderer::~Renderer()
{
    if (renderer)
        SDL_DestroyRenderer(renderer);
}

void Renderer::clear()
{
    SDL_SetRenderDrawColor(renderer, clearColor.r, clearColor.g, clearColor.b, clearColor.a);
    SDL_RenderClear(renderer);
}

void Renderer::present()
{
    SDL_RenderPresent(renderer);
}
