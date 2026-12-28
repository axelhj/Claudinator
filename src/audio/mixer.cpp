#include "audio/mixer.hpp"

#include <algorithm>
#include <cmath>

namespace audio {

float distanceGain(float d, float reach, float radius) {
    const float fall = radius / std::max(d, radius);
    const float fade = std::clamp((reach - d) / (0.25f * reach), 0.0f, 1.0f);
    return fall * fade;
}

int Mixer::play(std::unique_ptr<Source> s, float gain) {
    Voice v;
    v.id = next_++;
    v.src = std::move(s);
    v.gain = gain;
    voices_.push_back(std::move(v));
    return voices_.back().id;
}

int Mixer::playHeadset(std::unique_ptr<Source> s) {
    if (headset_) stop(headset_);
    headset_ = play(std::move(s));
    return headset_;
}

int Mixer::play(std::unique_ptr<Source> s, glm::dvec3 pos, float gain, float reach, float radius) {
    const int id = play(std::move(s), gain);
    Voice& v = voices_.back();
    v.positioned = true, v.pos = pos, v.reach = reach, v.radius = radius;
    return id;
}

Mixer::Voice* Mixer::find(int id) const {
    for (const Voice& v : voices_)
        if (v.id == id) return const_cast<Voice*>(&v);
    return nullptr;
}

void Mixer::move(int id, glm::dvec3 pos) {
    if (Voice* v = find(id)) v->pos = pos;
}

void Mixer::setGain(int id, float gain) {
    if (Voice* v = find(id)) v->gain = gain;
}

void Mixer::stop(int id) {
    if (id == headset_) headset_ = 0;
    std::erase_if(voices_, [&](const Voice& v) { return v.id == id; });
}

Source* Mixer::source(int id) const {
    const Voice* v = find(id);
    return v ? v->src.get() : nullptr;
}

void Mixer::targets(const Voice& v, float& l, float& r) const {
    if (!v.positioned) {
        l = r = v.gain;
        return;
    }
    const glm::vec3 to(v.pos - listener_.pos);
    const float d = glm::length(to);
    const float g = v.gain * distanceGain(d, v.reach, v.radius);
                                                                                        
    const float side = d > 0.5f ? std::clamp(glm::dot(to / d, listener_.right), -1.0f, 1.0f) : 0.0f;
    const float a = (side + 1.0f) * 0.25f * 3.14159265f;
    l = g * std::cos(a) * 1.41421356f;
    r = g * std::sin(a) * 1.41421356f;
}

void Mixer::render(float* stereo, int frames) {
    if (frames <= 0) return;
    std::fill(stereo, stereo + 2 * frames, 0.0f);
    scratch_.resize(std::size_t(frames));
    Voice* headset = nullptr;
    for (Voice& v : voices_) {
        if (v.id == headset_) {
            headset = &v;
            continue;
        }
        float l1 = 0.0f, r1 = 0.0f;
        targets(v, l1, r1);
        if (v.fresh) v.l = l1, v.r = r1, v.fresh = false;
        std::fill(scratch_.begin(), scratch_.end(), 0.0f);
        v.src->render(scratch_.data(), frames);
        const float dl = (l1 - v.l) / float(frames), dr = (r1 - v.r) / float(frames);
        float l = v.l, r = v.r;
        for (int i = 0; i < frames; ++i) {
            l += dl, r += dr;
            stereo[2 * i] += scratch_[std::size_t(i)] * l;
            stereo[2 * i + 1] += scratch_[std::size_t(i)] * r;
        }
        v.l = l1, v.r = r1;
    }
    for (int i = 0; i < 2 * frames; ++i) {                           
        const float x = stereo[i], a = std::abs(x);
        if (a > 0.8f) stereo[i] = std::copysign(0.8f + 0.2f * std::tanh((a - 0.8f) / 0.2f), x);
    }
    // Insert the pilot's feed after the world limiter so loud engines cannot
    // flatten it. Follow the actual pulses with a fast attack and 50 ms decay.
    if (headset || duck_ > 0.f) {
        std::fill(scratch_.begin(), scratch_.end(), 0.f);
        if (headset) headset->src->render(scratch_.data(), frames);
        const float gain = headset ? headset->gain : 0.f;
        for (int i = 0; i < frames; ++i) {
            const float tone = std::clamp(scratch_[i] * gain, -1.f, 1.f);
            const float level = std::min(1.f, std::abs(tone) * 12.f);
            duck_ += (level - duck_) * (level > duck_ ? .014f : .00042f);
            if (duck_ < .00001f) duck_ = 0.f;
            const float world = 1.f - std::max(.56f * duck_, std::abs(tone));
            stereo[2 * i] = stereo[2 * i] * world + tone;
            stereo[2 * i + 1] = stereo[2 * i + 1] * world + tone;
        }
        if (headset && headset->src->done()) headset_ = 0;
    }
    std::erase_if(voices_, [](const Voice& v) { return v.src->done(); });
}

}                    
