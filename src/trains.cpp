#include "trains.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

Trains::Trains(const town::Railway& rail) : rail_(rail) {
    if (rail_.empty() || rail_.stations.empty()) return;
    build(1), build(-1);
    for (const int dir : {1, -1}) {
        const Timetable& tt = table_[dir > 0 ? 0 : 1];
        count_[dir > 0 ? 0 : 1] = std::max(1, int(std::lround(tt.period / kHeadway)));
    }
    trains_.resize(std::size_t(count_[0] + count_[1]));
    update(0.0);
}

void Trains::build(int dir) {
    Timetable& tt = table_[dir > 0 ? 0 : 1];
    const std::size_t n = rail_.pts.size();
    const double step = rail_.step;
    // Where the nose stops: the train's middle at the platforms' middle.
    std::vector<int> stopAt(n, -1);
    for (std::size_t k = 0; k < rail_.stations.size(); ++k) {
        const double s = rail_.wrap(rail_.stations[k].s + dir * kLength * 0.5);
        stopAt[std::size_t(std::lround(s / step)) % n] = int(k);
    }
    std::size_t first = 0;  // the order starts at a stop, so the speed there is 0 both ways round
    while (stopAt[first] < 0) ++first;
    tt.point.resize(n + 1), tt.v.assign(n + 1, 0.0), tt.station.assign(n + 1, -1);
    std::vector<double> most(n + 1);
    for (std::size_t k = 0; k <= n; ++k) {
        const std::size_t p = dir > 0 ? (first + k) % n : (first + n - k % n) % n;
        tt.point[k] = p;
        tt.station[k] = k < n ? stopAt[p] : stopAt[first];
        const glm::dvec2 a = rail_.pts[(p + n - 3) % n], b = rail_.pts[p], c = rail_.pts[(p + 3) % n];
        const double turn = std::acos(std::clamp(glm::dot(glm::normalize(b - a), glm::normalize(c - b)), -1.0, 1.0));
        const double radius = 3.0 * step / std::max(turn, 1e-6);
        most[k] = tt.station[k] >= 0 ? 0.0 : std::min(kTop, std::sqrt(kLateral * radius));
    }
    for (std::size_t k = 1; k <= n; ++k) tt.v[k] = std::min(most[k], std::sqrt(tt.v[k - 1] * tt.v[k - 1] + 2.0 * kAccel * step));
    for (std::size_t k = n; k-- > 0;) tt.v[k] = std::min({tt.v[k], most[k], std::sqrt(tt.v[k + 1] * tt.v[k + 1] + 2.0 * kBrake * step)});
    tt.arrive.assign(n + 1, 0.0), tt.leave.assign(n + 1, 0.0);
    for (std::size_t k = 0; k <= n; ++k) {
        if (k > 0) tt.arrive[k] = tt.leave[k - 1] + 2.0 * step / std::max(tt.v[k - 1] + tt.v[k], 0.05);
        tt.leave[k] = tt.arrive[k] + (tt.station[k] >= 0 && k < n ? kDwell : 0.0);
    }
    tt.period = tt.arrive[n];
}

double Trains::arcOf(const Timetable& tt, int dir, double tau, double& speed, int& stopped) const {
    const std::size_t n = rail_.pts.size();
    const std::size_t k = std::size_t(std::upper_bound(tt.arrive.begin(), tt.arrive.end(), tau) - tt.arrive.begin()) - 1;
    double along = double(k) * rail_.step;
    speed = 0.0, stopped = -1;
    if (tau < tt.leave[k]) {
        stopped = tt.station[k];
    } else if (k < n) {  // moving at a steady rate of change of speed from point k to k + 1
        const double t = tau - tt.leave[k], v0 = tt.v[k], v1 = tt.v[k + 1];
        const double a = (v1 * v1 - v0 * v0) / (2.0 * rail_.step);
        along += std::min(rail_.step, v0 * t + 0.5 * a * t * t);
        speed = std::max(0.0, v0 + a * t);
    }
    return rail_.wrap(double(tt.point[0]) * rail_.step + dir * along);
}

void Trains::update(double time) {
    std::size_t i = 0;
    for (const int dir : {1, -1}) {
        const int d = dir > 0 ? 0 : 1;
        const Timetable& tt = table_[d];
        for (int j = 0; j < count_[d]; ++j, ++i) {
            Train& t = trains_[i];
            t.dir = dir;
            const double tau = std::fmod(time + double(j) * tt.period / count_[d], tt.period);
            t.head = arcOf(tt, dir, tau < 0.0 ? tau + tt.period : tau, t.speed, t.stopped);
        }
    }
}

// The rail top over the middle of a train's track (the right-hand one as it runs) at arc s.
glm::dvec3 Trains::trackAt(double s, int dir) const {
    const glm::dvec2 p = rail_.track(s, dir);
    return {p.x, rail_.heightAt(s) + kRailTop, p.y};
}

Trains::Pose Trains::car(const Train& t, int c) const {
    const double mid = t.head - t.dir * (c * double(gen::kCarLength + gen::kCarGap) + gen::kCarLength * 0.5);
    const glm::dvec3 f = trackAt(mid + t.dir * gen::kBogie, t.dir), r = trackAt(mid - t.dir * gen::kBogie, t.dir);
    Pose p;
    p.pos = (f + r) * 0.5;
    glm::vec3 fwd = glm::normalize(glm::vec3(f - r));
    glm::vec3 left = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), fwd));
    const glm::vec3 up = glm::cross(fwd, left);
    if (c == gen::kTrainCars - 1) fwd = -fwd, left = -left;  // the tail: a head car turned round
    p.rot = glm::mat3(left, up, fwd);
    return p;
}

void Trains::draws(glm::dvec3 near, double reach, std::vector<TrainDraw>& out) const {
    for (const Train& t : trains_) {
        const glm::dvec2 mid = rail_.at(t.head - t.dir * kLength * 0.5);
        if (glm::length(mid - glm::dvec2(near.x, near.z)) > reach + kLength) continue;
        TrainDraw d;
        for (int c = 0; c < gen::kTrainCars; ++c) {
            const Pose p = car(t, c);
            if (c == 0) d.origin = p.pos;
            glm::mat4 m(p.rot);
            m[3] = glm::vec4(glm::vec3(p.pos - d.origin), 1.0f);
            d.joints[std::size_t(c)] = m;
        }
        out.push_back(d);
    }
}

std::optional<std::pair<int, glm::vec3>> Trains::doorNear(glm::vec3 feet, float reach) const {
    std::optional<std::pair<int, glm::vec3>> best;
    float bestD = reach;
    for (std::size_t i = 0; i < trains_.size(); ++i) {
        const Train& t = trains_[i];
        if (t.stopped < 0) continue;
        if (glm::length(rail_.at(t.head) - glm::dvec2(feet.x, feet.z)) > kLength + 50.0) continue;
        for (int c = 0; c < gen::kTrainCars; ++c) {
            const Pose p = car(t, c);
            for (const float z : {-gen::kDoorZ, gen::kDoorZ}) {
                // The platform side: away from the line's middle (each track's platform is outside it).
                const glm::vec3 side = glm::normalize(glm::vec3(p.rot[0]));
                const glm::dvec2 centre = rail_.at(t.head);
                const glm::vec3 base = glm::vec3(p.pos) + p.rot * glm::vec3(0.0f, 0.0f, z);
                const glm::vec2 out(base.x - float(centre.x), base.z - float(centre.y));
                const float s = glm::dot(glm::vec2(side.x, side.z), out) >= 0.0f ? 1.0f : -1.0f;
                const glm::vec3 foot = base + side * (s * (gen::kCarHalfWidth + 0.6f)) + glm::vec3(0.0f, 0.6f, 0.0f);
                const float d = glm::length(foot - feet);
                if (d < bestD) bestD = d, best = std::pair{int(i), foot};
            }
        }
    }
    return best;
}

glm::vec3 Trains::door(int train) const {
    const Train& t = trains_[std::size_t(train)];
    const Pose p = car(t, 0);
    const glm::vec3 side = glm::normalize(glm::vec3(p.rot[0]));
    const glm::vec3 base = glm::vec3(p.pos) + p.rot * glm::vec3(0.0f, 0.0f, gen::kDoorZ);
    const glm::dvec2 centre = rail_.at(t.head);
    const float s = glm::dot(glm::vec2(side.x, side.z), glm::vec2(base.x - float(centre.x), base.z - float(centre.y))) >= 0.0f ? 1.0f : -1.0f;
    return base + side * (s * (gen::kCarHalfWidth + 0.6f)) + glm::vec3(0.0f, 0.6f, 0.0f);
}

std::optional<glm::vec3> Trains::hit(glm::vec3 p, float margin) const {
    for (const Train& t : trains_) {
        if (t.speed < 1.0) continue;
        if (glm::length(rail_.at(t.head - t.dir * kLength * 0.5) - glm::dvec2(p.x, p.z)) > kLength * 0.5 + 30.0) continue;
        for (int c = 0; c < gen::kTrainCars; ++c) {
            const Pose q = car(t, c);
            const glm::vec3 l = glm::transpose(q.rot) * (p - glm::vec3(q.pos));
            if (std::abs(l.x) < gen::kCarHalfWidth + margin && l.y > -0.5f && l.y < 4.2f && std::abs(l.z) < gen::kCarLength * 0.5f + margin)
                return glm::vec3(q.rot[2]) * float(t.speed * (c == gen::kTrainCars - 1 ? -1.0 : 1.0));
        }
    }
    return std::nullopt;
}
