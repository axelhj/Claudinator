                                                                                                      
#pragma once

#include "aircraft.hpp"
#include "play.hpp"
#include "options.hpp"
#include "weather.hpp"
#include "camera.hpp"
#include "player.hpp"
#include "vehicle.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <cmath>
#include <string_view>

inline const char* cycleWeather(weather::Mode& mode) {
    mode = weather::nextMode(mode);
    if (mode == weather::Mode::Rain) return "Weather   Rain";
    if (mode == weather::Mode::Snow) return "Weather   Snow";
    if (mode == weather::Mode::Sunshine) return "Weather   Sunshine";
    if (mode == weather::Mode::Scattered) return "Weather   Sun with scattered clouds";
    if (mode == weather::Mode::Overcast) return "Weather   Overcast";
    return "Weather   Automatic";
}

inline int roadDemoSpeedStep(SDL_Keycode key) {
    switch(key) {
        case SDLK_PLUS: case SDLK_EQUALS: case SDLK_KP_PLUS: return 1;
        case SDLK_MINUS: case SDLK_KP_MINUS: return -1;
        default: return 0;
    }
}

inline void spawnWatcher(Play& play,const Camera& camera,const Options& opt) {
    const auto eye=camera.precisePosition();
    const auto ray=camera.forward();
    const glm::dvec2 back(-ray.x,-ray.z);
    const auto at=glm::dvec2(eye.x,eye.z) + (glm::length(back)>.01 ? glm::normalize(back) : glm::dvec2(0,1))
                     * ((opt.view=="costa-paseo" || opt.view=="boardwalk") ? 3. : 50.);
    play.spawn(at,camera.yaw);
}

inline CameraInput readCameraInput(bool looking, glm::vec2 mouseDelta) {
    CameraInput in;
    if (ImGui::GetIO().WantCaptureKeyboard) return in;
    const bool* k = SDL_GetKeyboardState(nullptr);
    in.move.x = float(k[SDL_SCANCODE_D]) - float(k[SDL_SCANCODE_A]);
    in.move.y = float(k[SDL_SCANCODE_E]) - float(k[SDL_SCANCODE_Q]);
    in.move.z = float(k[SDL_SCANCODE_W]) - float(k[SDL_SCANCODE_S]);
    in.fast = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT];
    in.faster = k[SDL_SCANCODE_LCTRL] || k[SDL_SCANCODE_RCTRL];
    if (looking) in.look = mouseDelta;
    return in;
}

                                                        
inline phys::PlayerInput readPlayerInput(float cameraYaw, bool descending=false) {
    phys::PlayerInput in;
    if (ImGui::GetIO().WantCaptureKeyboard) return in;
    const bool* k = SDL_GetKeyboardState(nullptr);
    if (descending) {
        in.move = phys::descentArrows(k[SDL_SCANCODE_LEFT],k[SDL_SCANCODE_RIGHT],
                                      k[SDL_SCANCODE_UP],k[SDL_SCANCODE_DOWN]);
        return in;
    }
    const glm::vec2 forward(std::sin(cameraYaw), -std::cos(cameraYaw));
    const glm::vec2 right(std::cos(cameraYaw), std::sin(cameraYaw));
    const glm::vec2 m = forward * (float(k[SDL_SCANCODE_W]) - float(k[SDL_SCANCODE_S])) +
                        right * (float(k[SDL_SCANCODE_D]) - float(k[SDL_SCANCODE_A]));
    in.move = glm::length(m) > 1.0f ? glm::normalize(m) : m;
    in.jump = k[SDL_SCANCODE_SPACE];
    in.sprint = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT];
    in.walk = k[SDL_SCANCODE_LCTRL] || k[SDL_SCANCODE_RCTRL];
    return in;
}

                                                            
inline phys::DriveInput readDriveInput() {
    phys::DriveInput in;
    if (ImGui::GetIO().WantCaptureKeyboard) return in;
    const bool* k = SDL_GetKeyboardState(nullptr);
    in.throttle = float(k[SDL_SCANCODE_W]) - float(k[SDL_SCANCODE_S]);
    in.steer = float(k[SDL_SCANCODE_D]) - float(k[SDL_SCANCODE_A]);
    in.handbrake = k[SDL_SCANCODE_SPACE];
    in.pitch = phys::bikePitch(k[SDL_SCANCODE_UP], k[SDL_SCANCODE_DOWN]);
    in.leanSide = float(k[SDL_SCANCODE_LEFT]) - float(k[SDL_SCANCODE_RIGHT]);
    in.keys = true;
    return in;
}
                                                                                                     
inline phys::FlightInput readFlightInput() {
    phys::FlightInput in;
    if (ImGui::GetIO().WantCaptureKeyboard) return in;
    const bool* k = SDL_GetKeyboardState(nullptr);
    in.throttle = float(k[SDL_SCANCODE_W]) - float(k[SDL_SCANCODE_S]);
    in.pitch = float(k[SDL_SCANCODE_DOWN]) - float(k[SDL_SCANCODE_UP]);
    in.roll = float(k[SDL_SCANCODE_RIGHT]) - float(k[SDL_SCANCODE_LEFT]);
    in.rudder = float(k[SDL_SCANCODE_D]) - float(k[SDL_SCANCODE_A]);
    in.aerobatic = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT];
    in.brake = k[SDL_SCANCODE_SPACE];
    return in;
}

inline void rightClick(Play& play, bool& aimOn) {
    if (play.armedAircraft()) play.fireAircraft(weapons::AirWeapon::Missile);
    else if (play.onFoot()) aimOn = !aimOn;
}

inline void updateTrigger(Play& play, const Camera& camera, bool captured, bool aimOn, std::string_view action) {
    if (play.armedAircraft()) {
        const auto buttons = captured ? SDL_GetMouseState(nullptr, nullptr) : 0u;
        const auto* keys = SDL_GetKeyboardState(nullptr);
        const bool keyboard = !ImGui::GetIO().WantCaptureKeyboard;
        if ((buttons & SDL_BUTTON_LMASK) || (keyboard && keys[SDL_SCANCODE_Z])) play.fireAircraft(weapons::AirWeapon::Cannon);
        if (keyboard && keys[SDL_SCANCODE_C]) play.firePayload();
        else if ((buttons & SDL_BUTTON_RMASK) || (keyboard && keys[SDL_SCANCODE_X])) play.fireAircraft(weapons::AirWeapon::Missile);
        play.trigger(false);
        play.setAiming(false);
        return;
    }
    const bool scripted = action == "flame";
    if (scripted && !play.inventory().owns(weapons::Id::Flame)) play.equipFlamethrower();
    play.setAiming((captured && aimOn) || action == "aim" || action == "shoot" || scripted);
    const bool held = scripted || (captured && (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK));
    play.trigger(held);
    if (held) play.shoot(camera, true);
}

inline void setFlightControls(Play& play, const Options& opt) {
    auto flight = readFlightInput();
    if (opt.act == "eyes" || opt.act == "knife") play.cameraKey(CarCamera::View::FirstPerson);
    if (opt.act == "fly-cockpit") play.setCarView(CarCamera::View::FirstPerson);
    if (opt.act.starts_with("knife") && play.inventory().selected() != weapons::Id::Knife) play.selectWeapon(1);
    if (opt.act.starts_with("fly")) {
        if (!play.flying() && play.settled() && opt.act!="fly-hold") play.toggleCar();
        flight.throttle = 1.0f;
        const phys::Aircraft* a = play.plane();
        if (a && a->heli()) {
            // Fly the scripted capture with the same controls as the pilot.
            const bool hover=opt.act=="fly-hover";
            if (hover && (a->altitude()>35.f || a->flightHold())) {
                if (!a->flightHold()) play.toggleFlightHold();
                flight.throttle=0.f;
            }
            flight.pitch = std::clamp(-2.f * (a->forward().y + (!hover && a->altitude()>40.f ? .35f : 0.f)), -1.f, 1.f);
            flight.roll = std::clamp(-2.f * a->body(1.f)[0].y, -1.f, 1.f);
        } else if (a) {
            flight.pitch = a->altitude() < 60.f && glm::length(a->velocity()) > 60.f ? .6f : 0.f;
            if (opt.act=="fly-replay" && glm::length(a->velocity())>65.f) {
                const float climb=std::clamp((115.f-a->altitude())*.003f,-.08f,.23f);
                flight.pitch=std::clamp(2.f*(climb-a->forward().y),-.7f,.7f);
            }
            flight.roll = std::clamp(-3.f * a->body(1.f)[0].y, -1.f, 1.f);
            if (opt.act=="fly-hold") {
                flight={};
                if (!a->flightHold() && a->altitude()>=170.f) {
                    // Accelerate in a shallow climb before engaging the
                    // same hold that H applies to manual flight.
                    if (glm::length(a->velocity())<a->spec().vTakeoff*2.35f) {
                        flight.throttle=1.f;
                        flight.pitch=std::clamp(2.f*(.105f-a->forward().y),-.45f,.45f);
                        flight.roll=std::clamp(.17f-a->body(1.f)[0].y,-.25f,.25f);
                    } else play.toggleFlightHold();
                }
            }
        }
    }
    play.setFlight(flight);
}

inline void setDriveControls(Play& play, const Options& opt) {
    auto drive = readDriveInput();
    if (opt.carAction() || opt.act == "boat") {
        if (!play.driving() && !play.boating() && play.settled() && play.toggleCar(40.0f)) {
            using View = CarCamera::View;
            if (opt.act == "drive-far") play.setCarView(View::BehindFar);
            if (opt.act == "roadside") play.setCarView(View::Roadside);
            if (opt.act == "cockpit") play.setCarView(View::FirstPerson);
            if (opt.act == "side") play.setCarView(View::Side);
        }
        drive.throttle = 1.0f;
    }
    play.setDrive(drive);
}
