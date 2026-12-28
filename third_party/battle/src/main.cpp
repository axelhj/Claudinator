#include "host.hpp"
#include "draw.hpp"
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <iostream>
#include <cmath>
#include <random>
#include <stdexcept>
#include <string_view>

#ifdef __APPLE__
extern "C" const char* __ubsan_default_options() { return "abort_on_error=0:exitcode=1"; }
#endif

namespace {
constexpr int maxSeed=2147483646;

struct Options {
    int seed=0, frames=0, turn=0, zoom=1;
    const char* sound=nullptr;
    bool headless=false;
    const char* shot=nullptr;

    int mapSeed(int previous=0) const {
        if (seed) return previous ? previous%maxSeed+1 : seed;
        std::random_device source;
        return std::uniform_int_distribution<int>(1,maxSeed)(source);
    }
};

Options parse(int argc, char** argv) {
    Options o;
    for (int i=1;i<argc;++i) {
        std::string_view key=argv[i];
        if (key=="--headless") { o.headless=true; continue; }
        if (++i==argc) throw std::invalid_argument("missing option value");
        std::string_view value=argv[i];
        auto integer = [&](int lo, int hi) {
            int n=0;
            auto [end,ec]=std::from_chars(value.data(),value.data()+value.size(),n);
            if (ec!=std::errc{} || end!=value.data()+value.size() || n<lo || n>hi)
                throw std::invalid_argument("invalid value for "+std::string(key));
            return n;
        };
        if (key=="--seed") o.seed=integer(1,maxSeed);
        else if (key=="--frames") o.frames=integer(1,10000000);
        else if (key=="--turn") o.turn=integer(0,1000000);
        else if (key=="--zoom") o.zoom=integer(1,960);
        else if (key=="--sound") o.sound=argv[i];
        else if (key=="--shot" && value.ends_with(".bmp")) o.shot=argv[i];
        else throw std::invalid_argument("expected --seed N --frames N --turn N --zoom N --sound file.wav --shot file.bmp or --headless");
    }
    if (o.headless && (o.frames || o.shot || o.sound || o.zoom!=1)) throw std::invalid_argument("headless runs have no frames");
    if (o.shot && !o.frames) o.frames=1;
    return o;
}

void check(bool ok) {
    if (!ok) throw std::runtime_error(SDL_GetError());
}

struct Clip {
    SDL_AudioStream* stream=nullptr;
    Uint8* bytes=nullptr;
    Uint32 size=0;
    void load(const char* path, float gain) {
        SDL_AudioSpec format{};
        check(SDL_LoadWAV(path,&format,&bytes,&size));
        if (size==0 || size>16*1024*1024) throw std::invalid_argument("invalid sound size");
        stream=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&format,nullptr,nullptr);
        check(stream!=nullptr);
        check(SDL_SetAudioStreamGain(stream,gain));
        check(SDL_ResumeAudioStreamDevice(stream));
    }
    void play() {
        if (stream && SDL_GetAudioStreamQueued(stream)==0)
            check(SDL_PutAudioStreamData(stream,bytes,static_cast<int>(size)));
    }
    ~Clip() {
        if (stream) SDL_DestroyAudioStream(stream);
        SDL_free(bytes);
    }
};

struct Screen {
    SDL_Window* window=nullptr;
    SDL_Renderer* renderer=nullptr;
    ~Screen() {
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }
};

int play(const Options& o) {
    Screen screen;
    check(SDL_Init(SDL_INIT_VIDEO));
    auto& r=screen.renderer;
    check(SDL_CreateWindowAndRenderer("Battle  /  River Sector", 1280,800,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &screen.window, &r));
    check(SDL_SetRenderLogicalPresentation(r,1440,900,SDL_LOGICAL_PRESENTATION_LETTERBOX));
    check(SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND));
    if (!o.frames) SDL_SetRenderVSync(r,1);
    Host host(r);
    std::array<Clip,5> clips;
    const char* files[]={o.sound ? o.sound : BATTLE_AUDIO "impact.wav", BATTLE_AUDIO "rifle.wav",
        BATTLE_AUDIO "launch.wav", BATTLE_AUDIO "rotor.wav", BATTLE_AUDIO "flyby.wav"};
    constexpr float gains[]={0.26f,0.16f,0.18f,0.08f,0.21f};
    bool muted=false;
    try {
        check(SDL_InitSubSystem(SDL_INIT_AUDIO));
        for (size_t i=0;i<clips.size();++i) clips[i].load(files[i],gains[i]);
    } catch (const std::runtime_error& e) {
        if (o.sound) throw;
        std::cerr << "Audio unavailable: " << e.what() << '\n';
        muted=true;
    }
    host.zoom(560,460,std::log(float(o.zoom))/std::log(1.16f));
    int seed=0,rate=3;
    auto startMap=[&](int turn) {
        seed=o.mapSeed(seed);
        std::cout << "Seed " << seed << std::endl;
        host.start(seed,turn);
    };
    startMap(o.turn);
    bool paused=false, dragged=false, follow=false;
    float dragDistance=0;
    Uint64 last=SDL_GetTicksNS();
    int previousRate=rate;
    for (int frame=1; !o.frames || frame<=o.frames; ++frame) {
        SDL_Event e;
        const bool wasPaused=paused;
        bool select=false;
        while (SDL_PollEvent(&e)) {
            if (e.type==SDL_EVENT_QUIT) return 0;
            if (e.type==SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                switch (e.key.key) {
                    case SDLK_ESCAPE: return 0;
                    case SDLK_M:
                        muted=!muted;
                        if (muted) for (auto& clip: clips) if (clip.stream) SDL_ClearAudioStream(clip.stream);
                        break;
                    case SDLK_SPACE: paused=!paused; break;
                    case SDLK_1: rate=1; break;
                    case SDLK_2: rate=2; break;
                    case SDLK_3: rate=3; break;
                    case SDLK_4: rate=4; break;
                    case SDLK_F: follow=!follow; break;
                    case SDLK_0: follow=false; host.resetCamera(); break;
                    case SDLK_N:
                        startMap(0);
                        follow=paused=false;
                        host.resetCamera();
                        break;
                }
            }
            if (e.type==SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button==SDL_BUTTON_LEFT) {
                dragged=false;
                dragDistance=0;
            }
            if (e.type==SDL_EVENT_MOUSE_BUTTON_UP && e.button.button==SDL_BUTTON_LEFT)
                select=!dragged;
            if (e.type==SDL_EVENT_MOUSE_WHEEL || e.type==SDL_EVENT_MOUSE_MOTION) {
                check(SDL_ConvertEventToRenderCoordinates(r,&e));
                if (e.type==SDL_EVENT_MOUSE_WHEEL) {
                    float sign=e.wheel.direction==SDL_MOUSEWHEEL_FLIPPED ? -1.f : 1.f;
                    host.zoom(e.wheel.mouse_x,e.wheel.mouse_y,sign*e.wheel.y);
                } else if (e.motion.state & SDL_BUTTON_LMASK) {
                    dragDistance+=std::hypot(e.motion.xrel,e.motion.yrel);
                    dragged=dragDistance>3;
                    if (dragged) follow=false;
                    if (dragged) host.pan(e.motion.xrel,e.motion.yrel);
                }
            }
        }
        const Uint64 now=SDL_GetTicksNS();
        const double dt=o.frames ? 1./60 : std::min((now-last)*1e-9,host.frameRate()==1 ? 1.0 : 0.2);
        last=now;
        check(SDL_SetRenderDrawColor(r,24,38,45,255));
        check(SDL_RenderClear(r));
        const bool* keys=SDL_GetKeyboardState(nullptr);
        const float distance=static_cast<float>(std::min(dt,1./30))*720;
        const bool panning=keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_RIGHT] ||
            keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_DOWN];
        if (panning) follow=false;
        host.pan(distance*(keys[SDL_SCANCODE_LEFT]-keys[SDL_SCANCODE_RIGHT]),
                 distance*(keys[SDL_SCANCODE_UP]-keys[SDL_SCANCODE_DOWN]));
        const int currentRate=keys[SDL_SCANCODE_TAB] ? rate+4 : rate;
        // A speed change after a long quiet wait applies to future time.
        const bool changed=currentRate!=previousRate;
        const int sounds=host.frame(wasPaused ? 0 : dt,previousRate,paused,select,follow);
        previousRate=currentRate;
        if (!muted) for (size_t i=0;i<clips.size();++i)
            if (sounds & (1<<i)) clips[i].play();
        if (o.shot && frame==o.frames) {
            auto* pixels=SDL_RenderReadPixels(r,nullptr);
            check(pixels!=nullptr);
            const bool saved=SDL_SaveBMP(pixels,o.shot);
            SDL_DestroySurface(pixels);
            check(saved);
        }
        check(SDL_RenderPresent(r));
        // Offline captures keep their fixed time step and never sleep.
        if (o.frames) continue;
        constexpr Uint64 interval=(SDL_NS_PER_SECOND+29)/30;
        const Uint64 spent=SDL_GetTicksNS()-now;
        if (spent<interval) SDL_DelayNS(interval-spent);
        // Selection changes after drawing. Paint it before blocking.
        if (panning || select || changed) continue;
        const int fps=host.frameRate();
        if (fps==0) {
            check(SDL_WaitEvent(nullptr));
            last=SDL_GetTicksNS()-interval;
        } else if (fps<30) {
            const Uint64 elapsed=SDL_GetTicksNS()-now;
            const Uint64 period=SDL_NS_PER_SECOND/fps;
            if (elapsed<period) SDL_WaitEventTimeout(nullptr, int((period-elapsed)/SDL_NS_PER_MS));
        }
    }
    return 0;
}
}

int main(int argc, char** argv) {
    try {
        const Options o=parse(argc,argv);
        if (!o.headless) return play(o);
        Host host;
        host.start(o.mapSeed(),o.turn);
        std::cout << host.finish() << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "battle: " << e.what() << '\n';
        return 1;
    }
}
