#pragma once
#include "app_window.hpp"
#include "camera.hpp"
#include "renderer.hpp"
#include "mesh.hpp"
#include "png.hpp"
#include <imgui.h>
#include <filesystem>
#include <fstream>

struct StudyCapture {
    SDL_Window* window{};
    Renderer renderer;
    std::filesystem::path dir;
    std::ofstream csv;
    int w{}, h{};
    double now = 0.;

    bool init(SDL_Window* window, const std::string& path, const char* shaders) {
        this->window = window;
        dir = path;
        std::filesystem::create_directories(dir);
        SDL_GetWindowSizeInPixels(window, &w, &h);
        csv.open(dir / "frames.csv");
        csv << "image,time_s,triangles,eye_x,eye_y,eye_z\n";
        csv.precision(12);
        return csv && renderer.init(shaders, {}, Renderer::kNoCloudShadows);
    }

    bool capture(const Camera& c, const std::string& name, double time) {
        const auto eye = c.precisePosition();
        now = time;
        renderer.stream(256u << 20, now, {eye.x, eye.z});
        if (renderer.busy()) return false;
        for (int i = 0; i < 3; ++i) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) if (e.type == SDL_EVENT_QUIT) return false;
            beginUiFrame();
            ImGui::Render();
            renderer.draw(c, w, h, false, now, 0.);
            if (i == 2) requestFrameCapture();
            presentWindow(window);
            renderer.collectGpuTimes();
        }
        const auto rgb = readFramePixels(w, h);
        if (rgb.empty() || !writeRgbPng((dir / (name + ".png")).string(), w, h, rgb.data())) return false;
        csv << name << ',' << time << ',' << renderer.stats().triangles[0] << ','
            << eye.x << ',' << eye.y << ',' << eye.z << std::endl;
        return bool(csv);
    }
};
