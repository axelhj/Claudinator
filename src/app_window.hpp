                                                                                              
                                                                          
#pragma once

#include "options.hpp"

#include <SDL3/SDL.h>

                                                                                        
struct Teardown {
    SDL_Window* window = nullptr;
    SDL_GLContext context = nullptr;
    bool imgui = false;
    ~Teardown();
};

                                                                                           
                                                                 
SDL_Window* openWindow(const Options& opt, Teardown& teardown);
