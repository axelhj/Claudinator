#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <unordered_map>
#include <utility>

namespace world {

// Both cells and skyline tiles use immutable, shared snapshots. A null
// snapshot is meaningful here: the first strike can rewind to clean ground.
template<class Snapshot, class Mesh>
class DamageHistory {
    using Key = std::uint64_t;
    struct Change {
        double time;
        Key id;
        Snapshot before, after;
    };
    struct Cached {
        Key id;
        int lod;
        Snapshot state;
        Mesh mesh;
    };
    std::unordered_map<Key, Snapshot> live_, overrides_;
    std::deque<Change> changes_;
    std::size_t cursor_ = 0;
    std::optional<double> now_;
    std::deque<Cached> meshes_;
    std::size_t bytes_ = 0, budget_;

    Snapshot live(Key id) const {
        const auto it = live_.find(id);
        return it == live_.end() ? nullptr : it->second;
    }

public:
    explicit DamageHistory(std::size_t budget) : budget_(budget) {}

    Snapshot get(Key id) const {
        if (!overrides_.empty())
            if (const auto it = overrides_.find(id); it != overrides_.end()) return it->second;
        return live(id);
    }
    bool replaying() const { return cursor_ < changes_.size(); }
    bool overridden(Key id) const { return !overrides_.empty() && overrides_.contains(id); }
    void clear() {
        changes_.clear();
        overrides_.clear();
        now_.reset();
        cursor_ = 0;
        meshes_.clear();
        bytes_ = 0;
    }
    void record(double time) {
        if (now_ && time < *now_) clear();
        now_ = time;
        // Leave room for the previous interpolation frame at the 15 s cut.
        while (!changes_.empty() && changes_.front().time < time - 15.5) changes_.pop_front();
        cursor_ = changes_.size();
        if (changes_.empty() && !meshes_.empty()) {
            meshes_.clear();
            bytes_ = 0;
        }
    }
    bool set(Key id, const Snapshot& next) {
        const auto previous = live(id);
        if (previous == next) return false;
        if (now_) {
            changes_.push_back({*now_, id, previous, next});
            ++cursor_;
        }
        if (next) live_[id] = next;
        else live_.erase(id);
        return true;
    }

    // Only visit changes crossed by the playhead. During a long seek several
    // fire stages in one cell should still cause just one replacement.
    template<class Changed>
    void seek(double time, Changed changed) {
        std::unordered_map<Key, Snapshot> target;
        while (cursor_ && changes_[cursor_ - 1].time > time) {
            const auto& change = changes_[--cursor_];
            target[change.id] = change.before;
        }
        while (cursor_ < changes_.size() && changes_[cursor_].time <= time) {
            const auto& change = changes_[cursor_++];
            target[change.id] = change.after;
        }
        for (auto& [id, value] : target) {
            if (get(id) == value) continue;
            if (value == live(id)) overrides_.erase(id);
            else overrides_[id] = std::move(value);
            changed(id);
        }
    }

    // Remember only changed meshes. Dropping one here only means the regular
    // streaming workers will regenerate that version if it is needed again.
    const Mesh* cached(Key id, int lod, const Snapshot& state) const {
        for (const auto& entry : meshes_)
            if (entry.id == id && entry.lod == lod && entry.state == state) return &entry.mesh;
        return nullptr;
    }
    void remember(Key id, int lod, const Snapshot& state, const Mesh& mesh) {
        if (changes_.empty() || mesh.bytes() > budget_ || cached(id, lod, state)) return;
        while (meshes_.size() >= 64 || bytes_ + mesh.bytes() > budget_) {
            bytes_ -= meshes_.front().mesh.bytes();
            meshes_.pop_front();
        }
        meshes_.push_back({id, lod, state, mesh});
        bytes_ += mesh.bytes();
    }
};

}
