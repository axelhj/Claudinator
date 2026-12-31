                                                                               
#pragma once

#include "app_window.hpp"
#include "png.hpp"
#include "camera.hpp"
#include "renderer.hpp"
#include "views.hpp"
#include "country_view.hpp"
#include "world.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <vector>

                                                                                         
                                                                                            
                                                                                              
                       
inline constexpr glm::vec3 kFlyFrom{-2400.0f, 160.0f, 1800.0f}, kFlyTo{480.0f, 160.0f, -360.0f};
inline constexpr float kFlySpeed = 180.0f;                               
inline constexpr float kFlyLookAhead = 500.0f;                                       
enum class Fly { Off, Warmup, Flying, Done };

struct FlyoverPath {
    glm::vec3 from, to;
    float speed, ahead, targetY;
    std::optional<glm::vec3> fixedTarget = std::nullopt;
    struct Waypoint { float metres; glm::vec3 position; };
    std::vector<Waypoint> waypoints{};
    float length() const { return waypoints.empty() ? glm::length(to - from) : waypoints.back().metres; }
    glm::vec3 at(float metres) const {
        const auto next = std::upper_bound(waypoints.begin(), waypoints.end(), metres,
            [](float distance, const Waypoint& point) { return distance < point.metres; });
        if (next == waypoints.end()) {
            const auto& end = waypoints.back();
            const auto& before = waypoints[waypoints.size() - 2];
            return end.position + (metres - end.metres) * glm::normalize(end.position - before.position);
        }
        const auto& last = *(next - 1);
        return glm::mix(last.position, next->position, (metres - last.metres) / (next->metres - last.metres));
    }
    bool pose(Camera& cam, float metres) const {
        if (!waypoints.empty()) {
            cam.pos = at(std::min(metres, length()));
            cam.lookAt(fixedTarget.value_or(at(std::min(metres, length()) + ahead) - glm::vec3(0, 68.0f, 0)));
            return metres >= length();
        }
        const float t = std::min(metres / length(), 1.0f);
        cam.pos = glm::mix(from, to, t);
        cam.lookAt(fixedTarget.value_or(glm::vec3(cam.pos.x, targetY, cam.pos.z) + glm::normalize(to - from) * ahead));
        return t >= 1.0f;
    }
};

inline FlyoverPath flyoverPath(const town::Plan& plan, std::string_view view, bool descent) {
    const auto& land = plan.island();
    if (view == "country-lane") {
        const auto lane = views::countryLane({"country-lane", {}, {}}, plan);
        const glm::dvec2 end(lane.target.x, lane.target.z);
        const auto dir = glm::normalize(end - glm::dvec2(lane.pos.x, lane.pos.z));
        FlyoverPath path{{}, {}, 410.0f, 245.0f, 0.0f};
        for (int i = 0; i <= 56; ++i) {
            const auto p = end + dir * (125.0 * i - 7000.0);
            path.to = {float(p.x), float(std::max(0.0, land.ground(p)) + 125.0), float(p.y)};
            if (i == 0) path.from = path.to;
            const float distance = i == 0 ? 0.0f : path.length() + glm::distance(path.waypoints.back().position, path.to);
            path.waypoints.push_back({distance, path.to});
        }
        return path;
    }
    if (view == "beach") {
        const auto shore = land.beachDir()*terrain::kBeachInland;
        const auto rise = [&](double x, double z) { return land.shore(shore+glm::dvec2(x,z)); };
        const auto inland = glm::normalize(glm::dvec2(rise(1,0)-rise(-1,0), rise(0,1)-rise(0,-1)));
        const auto along = glm::dvec2(-inland.y,inland.x);
        const auto eye = [&](double x) {
            const auto p = shore + inland*9. + along*x;
            return glm::vec3(float(p.x),3.7f,float(p.y));
        };
        return {eye(-18.),eye(18.),3.f,0.f,0.f,glm::vec3(float(shore.x),.03f,float(shore.y))};
    }
    if (view == "warehouse-seam") {
        const auto near = views::warehouseView(views::kWarehouseSeam, plan);
        const glm::dvec2 focus(near.target.x, near.target.z), eye(near.pos.x, near.pos.z);
        const auto outside = focus + glm::normalize(eye - focus) * 2250.0;
        const glm::vec3 aim(near.target.x, float(land.ground(focus)) + near.target.y, near.target.z);
        const glm::vec3 from(float(outside.x), float(land.ground(outside)) + 650.0f, float(outside.y));
        const glm::vec3 to(near.pos.x, float(land.ground(eye)) + near.pos.y, near.pos.z);
        const float distance = glm::distance(from, to);
        return {from, from, 205.0f, 0.0f, 0.0f, aim, {{0.0f, from}, {distance, to}, {2.0f * distance, from}}};
    }
    if (view == "clouds-in")
        return {{450, 1510, -520}, {450, 1510, 420}, 95.0f, 0.0f, 0.0f, glm::vec3(-440, 1480, 50)};
    if (view.starts_with("mountain-") && land.massif().placed) {
        Camera a, b;
        views::placeView(a, views::mountainView({"mountain-approach", {}, {}}, land), land);
        const auto face = views::mountainView({"mountain-face", {}, {}}, land);
        views::placeView(b, face, land);
        const auto aim = face.target + glm::vec3(0, float(land.ground({face.target.x, face.target.z})), 0);
        return {a.pos, b.pos, 420.0f, 0.0f, 0.0f, aim};
    }
    if (view.starts_with("river-") && !land.watershed().reaches().empty()) {
        FlyoverPath path{{}, {}, 420.0f, 230.0f, 0.0f};
        const auto position = [&land](const terrain::RiverPoint& point) {
            return glm::vec3(float(point.position.x),
                             float(std::max(point.surface, land.ground(point.position)) + 95.0), float(point.position.y));
        };


        const auto network=land.watershed().reaches();
        std::size_t end=0;
        while (end<network.size() && network[end].kind==terrain::Watercourse::River &&
               (!end || network[end-1].to.position==network[end].from.position)) ++end;
        const std::size_t first=view=="river-lowland" ? end*3/4 : 0;
        path.from = position(network[first].from);
        path.waypoints.push_back({0.0f, path.from});
        for (const auto& reach : network.subspan(first,end-first)) {
            path.to = position(reach.to);
            const auto& last = path.waypoints.back();
            path.waypoints.push_back({last.metres + glm::distance(last.position, path.to), path.to});
        }
        if (path.waypoints.size() >= 2) return path;
    }
    const bool metroView = views::isMegacity(view);
    const auto& metros = plan.metro().metros();
    const auto centre=plan.island().planetary() ? plan.startCentre() : grid::kTownCentre;
    const float plaza = float(plan.island().ground(centre));
    const glm::vec3 offset(centre.x,plaza,centre.y);
    if (descent && !metros.empty()) {
        const glm::dvec2 end = metros.front().centre;
        const glm::dvec2 begin = end + glm::dvec2(-4200.0, 1700.0);
        const float ground = float(plan.island().ground(end));
        return {{float(begin.x), ground + 1550.0f, float(begin.y)},
                {float(end.x), ground + 120.0f, float(end.y)}, 520.0f, 600.0f, ground};
    }
    if (metros.empty() || (plan.frame().home() && !metroView)) return {kFlyFrom+offset,kFlyTo+offset,
                                kFlySpeed, kFlyLookAhead, plaza};
    const auto& metro = metros.front();
    const glm::dvec2 axis = glm::normalize(glm::dvec2(0.93, -0.37));
    const auto a = metro.centre - axis * (0.82 * metro.radius), b = metro.centre + axis * (0.82 * metro.radius);
    double ground = 0.0;
    for (double t = 0.0; t <= 1.0; t += 0.025) ground = std::max(ground, plan.island().ground(glm::mix(a, b, t)));
    const float height = float(ground + 540.0);
    return {{float(a.x), height, float(a.y)}, {float(b.x), height, float(b.y)},
            std::min(650.0f, float(glm::distance(a, b) / 20.0)), 3000.0f, float(plan.island().ground(metro.centre))};
}

struct FrameTimeReport {
    std::vector<float> ms;
    std::array<double, 3> cpu{};
    std::array<std::vector<float>, Renderer::kGpuSections + 1> gpu;                            
    long long cells = 0, shadowCells = 0, triangles = 0, treeDraws = 0, rootDraws = 0;
    double treeSetup = 0, treeBake = 0;
    int maxPending = 0;
    std::size_t peakBytes = 0, peakFar = 0, uploaded = 0, peakUpload = 0, peakGpuUpload = 0;
    void add(float frameMs, const Renderer::Stats& rs, const World::Stats& ws, float workMs = 0.0f,
             std::array<float, 2> presentMs = {}) {
        cpu[0] += workMs;
        cpu[1] += presentMs[0];
        cpu[2] += presentMs[1];
        ms.push_back(frameMs);
        float total = 0.0f;
        for (float t : rs.gpuMs) total += t;
        if (total > 0.0f) {                                               
            for (std::size_t k = 0; k < rs.gpuMs.size(); ++k) gpu[k].push_back(rs.gpuMs[k]);
            gpu.back().push_back(total);
        }
        cells += rs.meshes[0];
        for (int p = 1; p < Renderer::kPasses; ++p) shadowCells += rs.meshes[p];
        triangles += rs.triangles[0];
        treeDraws += rs.treeDraws;
        rootDraws += rs.rootDraws;
        treeSetup = rs.treeSetupMs;
        treeBake = rs.treeBakeMs;
        maxPending = std::max(maxPending, ws.pending);
        peakBytes = std::max(peakBytes, ws.bytes);
        peakFar = std::max(peakFar, ws.farBytes);
        uploaded += ws.uploaded;
        peakUpload = std::max(peakUpload, ws.uploaded);
        peakGpuUpload = std::max(peakGpuUpload, rs.streamedBytes);
    }
    void print(const char* label) {
        if (ms.empty()) return;
        const double n = double(ms.size());
        double sum = 0.0;
        for (float v : ms) sum += v;
        std::sort(ms.begin(), ms.end());
        std::printf("%s: %zu frames  avg %.2f ms (%.0f fps)  p99 %.2f ms  max %.2f ms\n"
                    "         avg drawn %.0f cells, %.2f Mtri, shadow casters %.0f; max pending %d; peak cell memory %.1f MiB\n",
                    label, ms.size(), sum / n, 1000.0 * n / sum, ms[std::size_t(n * 0.99)], ms.back(),
                    double(cells) / n, double(triangles) / n * 1e-6, double(shadowCells) / n,
                    maxPending, double(peakBytes) / (1 << 20));
        std::printf("         peak far terrain memory %.1f MiB (resident tiles and fallback)\n", double(peakFar) / (1 << 20));
        std::printf("         mesh handoff %.2f MiB/frame avg, %.2f MiB peak\n",
                    double(uploaded) / (n * (1 << 20)), double(peakUpload) / (1 << 20));
        std::printf("         GPU streaming upload %.2f MiB peak\n", double(peakGpuUpload) / (1 << 20));
                                                                                 
        std::printf("         avg tree draws %.0f + %.0f footprints/frame; tree atlas setup %.2f ms, bake and wait %.2f ms per load\n",
                    treeDraws / n, rootDraws / n, treeSetup, treeBake);
        if (cpu[0] > 0.0)
            std::printf("         CPU update %.2f ms, command recording %.2f ms, submit/present/wait %.2f ms avg\n",
                        cpu[0] / n, cpu[1] / n, cpu[2] / n);
        if (!gpu.back().empty() && gpu.back().size()!=ms.size())
            std::printf("         GPU section timings sampled on %zu frames\n",gpu.back().size());
        for (int k = 0; k <= Renderer::kGpuSections; ++k) {
            std::vector<float>& v = gpu[std::size_t(k)];
            if (v.empty()) continue;
            double s = 0.0;
            for (float x : v) s += x;
            std::sort(v.begin(), v.end());
            if (s == 0.0) continue;
            std::printf("         gpu %-16s avg %6.2f ms  p99 %6.2f ms\n",
                        k < Renderer::kGpuSections ? Renderer::kGpuNames[k] : "measured passes",
                        s / double(v.size()), v[std::size_t(double(v.size()) * 0.99)]);
        }
        std::fflush(stdout);
    }
};

struct FlyoverReport {
    FrameTimeReport route, finalKm;
    float flown = 0.0f;
    bool advance(const FlyoverPath& path, Camera& camera, float dt, const Renderer::Stats& renderer,
                 const World::Stats& world, bool descent, float workMs, std::array<float, 2> presentationMs) {
        flown += path.speed * dt;
        route.add(dt * 1000.0f, renderer, world, workMs, presentationMs);
        if (descent && path.length() - flown <= 1000.0f) finalKm.add(dt * 1000.0f, renderer, world, workMs, presentationMs);
        return path.pose(camera, flown);
    }
    void print() {
        route.print("flyover");
        finalKm.print("descent final kilometre");
    }
};

                                                                           
class FadeCapture {
public:
    void sample(double now, int width, int height, const Renderer& renderer) {
        if (!renderer.fadingCells() || frames_.size() >= 8 || now < next_) return;
        frames_.push_back({width, height, readFramePixels(width, height)});
        next_ = now + .13;
    }

    void sampleRoute(float progress, int width, int height, const Camera& camera) {
        constexpr std::array<float, 8> checkpoints{0.12f, 0.30f, 0.44f, 0.50f, 0.56f, 0.70f, 0.88f, 0.98f};
        if (frames_.size() == checkpoints.size() || progress < checkpoints[frames_.size()]) return;
        const auto eye = camera.precisePosition();
        std::printf("motion sample %zu at %.4f, eye %.2f %.2f %.2f, yaw %.4f, pitch %.4f\n",
                    frames_.size() + 1, progress, eye.x, eye.y, eye.z, camera.yaw, camera.pitch);
        frames_.push_back({width, height, readFramePixels(width, height)});
    }

    bool save(const std::string& output) const {
        const auto base = output.substr(0, output.find_last_of('.'));
        bool ok = true;
        for (std::size_t i = 0; i < frames_.size(); ++i) {
            const auto& frame = frames_[i];
            const auto path = base + "-fade-" + std::to_string(i + 1) + ".png";
            const bool saved = writeRgbPng(path, frame.width, frame.height, frame.pixels.data());
            std::printf(saved ? "saved %s\n" : "FAILED to save %s\n", path.c_str());
            ok = ok && saved;
        }
        return ok;
    }

private:
    struct Image {
        int width, height;
        std::vector<unsigned char> pixels;
    };
    std::vector<Image> frames_;
    double next_ = 0.0;
};
