#pragma once

#include "map_image.hpp"
#include "map_lod.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <future>
#include <map>
#include <memory>
#include <span>

struct MapTileImage {
    virtual ~MapTileImage() = default;
    virtual ImTextureID id() const = 0;
};
std::unique_ptr<MapTileImage> uploadMapTile(std::span<const std::uint8_t> rgba, int size);

class MapTiles {
    static constexpr int kBorder = 2, kSize = town::kMapTilePixels + 2 * kBorder;
    static constexpr int kOverviewSize = 768;
    static constexpr std::size_t kCacheLimit = 160;

    struct Image {
        std::future<std::vector<std::uint8_t>> pending;
        std::unique_ptr<MapTileImage> texture;

        void upload(int size) {
            if (pending.valid() && pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
                texture = uploadMapTile(pending.get(), size);
        }
    };
    struct Job {
        town::MapTileKey key;
        std::vector<town::VillageMarker> villages;
        Image image;
    };
    struct Tile {
        std::vector<town::VillageMarker> villages;
        std::unique_ptr<MapTileImage> texture;
        std::uint64_t used = 0;
    };

public:
    const auto& villages() const { return villages_; }
    bool ready() const { return ready_; }
    bool idle() const {
        const auto done=[](const Image& image) {
            return !image.pending.valid() || image.pending.wait_for(std::chrono::seconds(0))==std::future_status::ready;
        };
        return done(overview_) && done(mini_) &&
               std::all_of(jobs_.begin(),jobs_.end(),[&](const auto& job){return done(job.image);});
    }
    bool overviewReady() const { return bool(overview_.texture); }
    // A retired surface can keep CPU work in flight without retaining any
    // of its Vulkan descriptors. Jobs write only to their own pixel data.
    void releaseImages() {
        cache_.clear();
        overview_.texture.reset();
        mini_.texture.reset();
        miniImage_.reset();
    }

    void requestOverview(const town::Plan& plan) {
        if (!overview_.texture && !overview_.pending.valid())
            overview_.pending = std::async(std::launch::async, [&plan] {
                return town::mapImage(plan, kOverviewSize, plan.bounds().mapHalf());
            });
        overview_.upload(kOverviewSize);
    }

    template<class Screen>
    void draw(const town::Plan& plan, ImDrawList* dl, Screen screen, glm::dvec2 centre,
              glm::dvec2 viewHalf, double metresPerPixel, bool underlay) {
        requestOverview(plan);
        const double half = plan.bounds().mapHalf();
        const auto lo = glm::max(centre - viewHalf, glm::dvec2(-half));
        const auto hi = glm::min(centre + viewHalf, glm::dvec2(half));
        const int level = town::mapTileLevel(metresPerPixel, lo, hi);
        const auto drawImage = [&](const MapTileImage* image, glm::dvec2 a, glm::dvec2 b,
                                   glm::dvec2 origin, double extent) {
            if (!image || glm::any(glm::greaterThanEqual(a, b))) return;
            const auto u = (a - origin) / extent, v = (b - origin) / extent;
            dl->AddImage(image->id(), screen(a), screen(b), {float(u.x), float(u.y)}, {float(v.x), float(v.y)});
        };
        const auto drawOverview = [&](glm::dvec2 a, glm::dvec2 b) {
            if (!underlay) drawImage(overview_.texture.get(), a, b, glm::dvec2(-half), half * 2.0);
        };

        villages_.clear();
        ++frame_;
        for (auto& job : jobs_) {
            job.image.upload(kSize);
            if (job.image.texture)
                cache_.insert_or_assign(job.key, Tile{std::move(job.villages), std::move(job.image.texture), frame_});
        }
        ready_ = true;
        if (level == town::kMapTileLevels) {
            drawOverview(lo, hi);
            ready_ = overviewReady();
        } else {
            const auto range = town::mapTileRange(lo, hi, level);
            const double span = town::mapTileSpan(level);
            std::vector<town::MapTileKey> missing;
            // Fill the view with parents before refining it, using a second
            // preview level only for large viewports.
            const int preview=level+(range.count()>28 ? 2 : 1);
            for (int y = range.first.y; y <= range.last.y; ++y)
                for (int x = range.first.x; x <= range.last.x; ++x) {
                    const town::MapTileKey key{level, x, y};
                    const auto corner = town::mapTileCorner(key), mid = corner + span * 0.5;
                    const auto a = glm::max(lo, corner), b = glm::min(hi, corner + span);
                    if (glm::any(glm::greaterThanEqual(a, b))) continue;
                    bool drawn = false;
                    for (int fallback = level; fallback < town::kMapTileLevels; ++fallback) {
                        const auto tileKey = town::mapTileAt(mid, fallback);
                        const auto it = cache_.find(tileKey);
                        if (it == cache_.end()) {
                            if (fallback<=preview) missing.push_back(tileKey);
                            continue;
                        }
                        it->second.used = frame_;
                        for (const auto& village : it->second.villages)
                            if (glm::all(glm::greaterThanEqual(village.at, a)) && glm::all(glm::lessThan(village.at, b)))
                                villages_.push_back(village);
                        const double texel = town::mapTileTexel(fallback);
                        drawImage(it->second.texture.get(), a, b, town::mapTileCorner(tileKey) - kBorder * texel,
                                  kSize * texel);
                        drawn = true;
                        break;
                    }
                    if (!drawn) drawOverview(a, b);
                }
            ready_ = missing.empty();
            town::prioritizeMapTiles(missing,centre);
            for (auto& job:jobs_) {
                if (job.image.pending.valid()) continue;
                for (auto key:missing)
                    if (start(plan,job,key)) break;
            }
        }
        while (cache_.size() > kCacheLimit) {
            const auto oldest = std::min_element(cache_.begin(), cache_.end(), [](const auto& a, const auto& b) {
                return a.second.used < b.second.used;
            });
            if (oldest->second.used == frame_) break;
            cache_.erase(oldest);
        }
    }

    const MapTileImage* minimap(const town::Plan& plan, glm::dvec2 player, double range,
                                glm::dvec2& origin, double& half) {
        mini_.upload(kMiniSize);
        if (mini_.texture) {
            miniImage_ = std::move(mini_.texture);
            miniCentre_ = miniTarget_;
            miniHalf_ = miniTargetHalf_;
        }
        const auto covers = [&](glm::dvec2 at, double extent) {
            return glm::all(glm::lessThanEqual(glm::abs(player - at) + range, glm::dvec2(extent)));
        };
        if (!mini_.pending.valid() &&
            (!miniImage_ || !covers(miniCentre_, miniHalf_ * 0.75) || range < miniHalf_ * 0.16)) {
            miniTarget_ = player;
            miniTargetHalf_ = 2.5 * range;
            mini_.pending = std::async(std::launch::async, [&plan, at = miniTarget_, extent = miniTargetHalf_] {
                return town::mapImage(plan, kMiniSize, extent, at);
            });
        }
        if (miniImage_ && covers(miniCentre_, miniHalf_)) {
            origin = miniCentre_;
            half = miniHalf_;
            return miniImage_.get();
        }
        origin = glm::dvec2(0);
        half = plan.bounds().mapHalf();
        return covers(origin, half) ? overview_.texture.get() : nullptr;
    }

private:
    bool start(const town::Plan& plan, Job& job, town::MapTileKey key) {
        if (cache_.contains(key) || std::any_of(jobs_.begin(), jobs_.end(), [&](const Job& other) {
                return other.image.pending.valid() && other.key == key;
            })) return false;
        job.key = key;
        const double texel = town::mapTileTexel(key.level);
        const auto at = town::mapTileCorner(key) + town::mapTileSpan(key.level) * 0.5;
        job.image.pending = std::async(std::launch::async, [&plan, at, texel, &job] {
            auto pixels = town::mapImage(plan, kSize, kSize * texel * 0.5, at);
            job.villages.clear();
            if (texel <= 72.0) {
                const double half = town::kMapTilePixels * texel * 0.5;
                job.villages = town::villageMarkers(plan, at - half, at + half);
            }
            return pixels;
        });
        return true;
    }

    std::vector<town::VillageMarker> villages_;
    Image overview_, mini_;
    std::array<Job, 4> jobs_;
    std::map<town::MapTileKey, Tile> cache_;
    std::uint64_t frame_ = 0;
    bool ready_ = false;
    static constexpr int kMiniSize = 256;
    std::unique_ptr<MapTileImage> miniImage_;
    glm::dvec2 miniCentre_{}, miniTarget_{};
    double miniHalf_ = 0.0, miniTargetHalf_ = 0.0;
};
