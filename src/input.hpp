// Keyboard state read into the inputs of the free camera, the player, a driven car and a flown plane.
#pragma once

#include "aircraft.hpp"
#include "camera.hpp"
#include "player.hpp"
#include "vehicle.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <cmath>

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

// WASD relative to where the camera looks, in world xz.
inline phys::PlayerInput readPlayerInput(float cameraYaw) {
    phys::PlayerInput in;
    if (ImGui::GetIO().WantCaptureKeyboard) return in;
    const bool* k = SDL_GetKeyboardState(nullptr);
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

// W / S throttle and reverse, A / D steer, Space handbrake.
inline phys::DriveInput readDriveInput() {
    phys::DriveInput in;
    if (ImGui::GetIO().WantCaptureKeyboard) return in;
    const bool* k = SDL_GetKeyboardState(nullptr);
    in.throttle = float(k[SDL_SCANCODE_W]) - float(k[SDL_SCANCODE_S]);
    in.steer = float(k[SDL_SCANCODE_D]) - float(k[SDL_SCANCODE_A]);
    in.handbrake = k[SDL_SCANCODE_SPACE];
    in.keys = true;
    return in;
}
// W / S throttle up and down, the arrows pitch (up: nose down) and roll, A / D rudder, Space brakes.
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
