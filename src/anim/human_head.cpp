// The head of humanMesh: a shaped ellipsoid (narrower jaw, flatter face, nape), a nose, ears,
// eyes, brows and mouth, then hair (cap, curtain, ponytail, bun), a beard, or a hat. The chin,
// the lower lip and a beard follow the Jaw bone (blended into the face above), and a dark
// mouth between the lips stretches open with it. Up close (SkinBuilder::detail > 1) the head is
// three times finer each way and the face is sculpted into it (nose, brow, sockets, cheekbones,
// temples, jaw, mouth, chin; relief()), with round lips, eyeballs under lids and lashes, and
// hair in strands (human_hair.cpp) over a darker shell.
#include "anim/human_hair.hpp"
#include "anim/human_mesh.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace anim {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

class Head {
public:
    Head(SkinBuilder& b, const Look& look) : b_(b), look_(look) {
        const float h = look.build.height;
        s_ = h / 1.8f;
        female_ = look.build.sex == Sex::Female;
        fine_ = b.detail > 1;
        c_ = {0.0f, 0.935f * h, -0.005f * s_};
        r_ = (female_ ? glm::vec3(0.072f, 0.108f, 0.093f) : glm::vec3(0.077f, 0.115f, 0.098f)) * s_;
    }

    void build() {
        skull();
        face();
        hair();
        if (look_.beard) beard();
        hat();
    }

private:
    // A point on the head: theta round (0 = front, + toward +x), phi up from the equator.
    glm::vec3 at(float theta, float phi, float lift = 0.0f) const {
        glm::vec3 d(std::cos(phi) * std::sin(theta), std::sin(phi), -std::cos(phi) * std::cos(theta));
        glm::vec3 p = d * r_;
        if (d.y < 0.0f) {  // jaw narrows, the nape tucks in
            const float t = -d.y;
            p.x *= 1.0f - 0.3f * t * t;
            if (d.z > 0.0f) p.z *= 1.0f - 0.4f * t * d.z;
            if (d.z < 0.0f) p.z *= 1.0f - 0.1f * t;
        }
        if (d.z < 0.0f) p.z *= 0.93f;               // flatter face
        if (d.z > 0.0f && d.y > 0.0f) p.z *= 1.05f;  // the back of the skull
        const float len = glm::length(p);
        return c_ + p * (len > 0.0f ? (len + lift + relief(theta, phi)) / len : 1.0f);
    }
    static float lump(float x, float c, float w) {
        const float d = (x - c) / w;
        return std::exp(-d * d);
    }
    // The face sculpted up close: m out from the plain head at (theta, phi).
    float relief(float th, float ph) const {
        th = std::remainder(th, 2.0f * kPi);  // patches run theta 0 .. 2 pi: the face's left half is near 2 pi
        if (!fine_ || std::abs(th) > 1.4f) return 0.0f;
        const float a = std::abs(th), along = std::clamp((0.08f - ph) / 0.2f, 0.0f, 1.0f);
        const float bridge = ph > 0.08f ? 0.004f * lump(ph, 0.08f, 0.05f) : ph > -0.12f ? 0.004f + 0.022f * along * along
                                                                                         : 0.026f * lump(ph, -0.12f, 0.028f);
        float r = bridge * lump(th, 0.0f, 0.03f + 0.05f * along);               // the nose (narrow at the bridge)
        r += 0.007f * lump(a, 0.12f, 0.05f) * lump(ph, -0.13f, 0.035f);       // its wings
        r += 0.004f * lump(ph, 0.2f, 0.06f) * lump(a, 0.35f, 0.3f);           // the brow ridge
        r -= 0.006f * lump(a, 0.38f, 0.14f) * lump(ph, 0.07f, 0.09f);         // eye sockets
        r += 0.004f * lump(a, 0.62f, 0.18f) * lump(ph, -0.08f, 0.1f);         // cheekbones
        r += 0.004f * lump(th, 0.0f, 0.35f) * lump(ph, -0.43f, 0.1f);         // the mouth
        r += 0.006f * lump(th, 0.0f, 0.22f) * lump(ph, -0.66f, 0.08f);        // the chin
        r -= 0.0025f * lump(a, 1.05f, 0.15f) * lump(ph, 0.2f, 0.12f);         // temples
        r += 0.004f * lump(a, 1.05f, 0.2f) * lump(ph, -0.62f, 0.1f);          // the jaw's angle
        r -= 0.0014f * lump(th, 0.0f, 0.025f) * lump(ph, -0.33f, 0.04f);      // the philtrum
        r -= 0.0015f * lump(a, 0.75f, 0.15f) * lump(ph, -0.32f, 0.1f) * (female_ ? 0.5f : 1.0f);  // under the cheekbones
        return r * s_ * (female_ ? 0.88f : 1.0f);
    }
    Paint skin() const { return {look_.skin, Material::Skin}; }
    Paint hairPaint() const { return {look_.hairColor, Material::Cloth}; }
    Bind head() const { return bind(bone::Head); }
    // The lower front of the face follows the jaw, blended in over the mouth line.
    Bind bindAt(glm::vec3 p) const {
        const glm::vec3 q = (p - c_) / r_;
        const float low = std::clamp((-q.y - 0.36f) / 0.2f, 0.0f, 1.0f), front = std::clamp((-q.z - 0.1f) / 0.3f, 0.0f, 1.0f);
        const float t = low * front;
        return t > 0.0f ? bind(bone::Head, bone::Jaw, t) : head();
    }

    // A patch of the head between theta0..theta1 and phi from lo(theta) to hi, `lift` above it.
    void patch(float t0, float t1, const std::function<float(float)>& lo, float hi, float lift, const Paint& p, int nu, int nv) {
        const int m = fine_ ? 3 : 1;
        b_.surface([&](float u, float v) {
            const float t = glm::mix(t0, t1, u);
            return at(t, glm::mix(lo(t), hi, v), lift * (1.0f + 0.5f * v));
        }, nu * m, nv * m, c_, p, [&](glm::vec3 q) { return bindAt(q); });
    }

    void skull() {
        patch(0.0f, 2.0f * kPi, [](float) { return -0.5f * kPi; }, 0.5f * kPi, 0.0f, skin(), fine_ ? 24 : 18, fine_ ? 18 : 14);
    }

    // A small flat triangle facing away from the head's centre.
    void facet(glm::vec3 a, glm::vec3 b, glm::vec3 c, const Paint& p) {
        glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
        if (glm::dot(n, (a + b + c) / 3.0f - c_) < 0.0f) n = -n;
        SkinVertex v;
        v.normal = n;
        v.color = p.color;
        v.material = p.material;
        v.joints = head().joints;
        v.weights = head().weights;
        SkinVertex va = v, vb = v, vc = v;
        va.pos = a, vb.pos = b, vc.pos = c;
        b_.tri(va, vb, vc);
    }

    void face() {
        const float s = s_ * (female_ ? 0.88f : 1.0f);
        // Nose: a wedge from the brow line to a tip ahead of the face.
        const glm::vec3 top = at(0.0f, 0.06f), base = at(0.0f, -0.14f);
        const glm::vec3 tip = base + glm::vec3(0.0f, -0.004f, -0.026f) * s;
        const glm::vec3 l = at(-0.2f, -0.2f), r = at(0.2f, -0.2f), under = base + glm::vec3(0.0f, -0.012f, -0.008f) * s;
        const Paint nose{look_.skin * glm::vec3(1.0f, 0.93f, 0.9f), Material::Skin};
        if (!fine_) {  // up close the nose is sculpted (relief)
            facet(top, l, tip, nose);
            facet(top, tip, r, nose);
            facet(l, under, tip, nose);
            facet(tip, under, r, nose);
        }
        const int e = fine_ ? 2 : 1;  // sides and rings of the eyes and ears
        for (float x : {-1.0f, 1.0f}) {
            if (fine_) {
                eye(x);
                b_.ellipsoid(at(x * 0.5f * kPi, -0.05f, 0.002f), glm::vec3(0.012f, 0.03f, 0.02f) * s_, 16, 12, skin(), head());
                continue;
            }
            // Eyes: white with a dark iris, a brow above.
            const glm::vec3 eye = at(x * 0.38f, 0.07f, -0.004f * s_);
            b_.ellipsoid(eye, glm::vec3(0.012f, 0.008f, 0.006f) * s_, 8 * e, 6 * e, {{0.7f, 0.68f, 0.64f}, Material::TrimPaint}, head());
            b_.ellipsoid(eye + glm::vec3(0.0f, 0.0f, -0.0045f) * s_, glm::vec3(0.0055f, 0.0055f, 0.003f) * s_, 8 * e, 6 * e,
                         {look_.eyes, Material::Glass}, head());
            const glm::mat3 tilt = glm::mat3(glm::rotate(glm::mat4(1.0f), x * -0.12f, glm::vec3(0, 0, 1)));
            b_.box(at(x * 0.37f, 0.21f, 0.001f), glm::vec3(0.017f, 0.0035f, 0.004f) * s_, tilt,
                   {look_.hairColor, Material::Cloth}, head());
            // Ears: flat ovals on the sides.
            b_.ellipsoid(at(x * 0.5f * kPi, -0.05f, 0.002f), glm::vec3(0.012f, 0.03f, 0.02f) * s_, 8 * e, 6 * e, skin(), head());
        }
        // Lips: the upper on the head, the lower on the jaw; the mouth between them stretches
        // from one to the other, so it shows only when the jaw opens.
        const Paint lips{look_.skin * glm::vec3(0.8f, 0.55f, 0.55f), Material::Skin};
        const glm::vec3 upper = at(0.0f, -0.42f, -0.001f), lower = at(0.0f, -0.465f, -0.001f);
        if (fine_) {
            const glm::vec3 in(0.0f, 0.0f, 0.0025f * s);  // half sunk into the face
            b_.ellipsoid(upper + in, glm::vec3(0.02f, 0.0035f, 0.004f) * s, 16, 8, lips, head());
            b_.ellipsoid(lower + in, glm::vec3(0.019f, 0.0042f, 0.0045f) * s, 16, 8, lips, bind(bone::Jaw));
        } else {
            b_.box(upper, glm::vec3(0.02f, 0.003f, 0.004f) * s, glm::mat3(1.0f), lips, head());
            b_.box(lower, glm::vec3(0.019f, 0.0035f, 0.004f) * s, glm::mat3(1.0f), lips, bind(bone::Jaw));
        }
        SkinVertex v;
        v.normal = {0.0f, 0.0f, -1.0f};
        v.color = look_.skin * glm::vec3(0.25f, 0.08f, 0.08f);
        v.material = Material::Skin;
        const auto corner = [&](glm::vec3 c, float x, int bone) {
            SkinVertex w = v;
            w.pos = c + glm::vec3(x * 0.017f * s, 0.0f, -0.0015f * s);
            w.joints = bind(bone).joints, w.weights = bind(bone).weights;
            return w;
        };
        const SkinVertex a = corner(upper, -1.0f, bone::Head), b = corner(upper, 1.0f, bone::Head);
        const SkinVertex c = corner(lower, 1.0f, bone::Jaw), d = corner(lower, -1.0f, bone::Jaw);
        b_.tri(a, b, c);
        b_.tri(a, c, d);
    }

    // An eyeball whose front stands just out of the socket, a coloured iris and a pupil, an upper
    // and a lower lid over it with a dark lash line, and a brow of hair above.
    void eye(float x) {
        const float re = 0.0118f * s_;
        const glm::vec3 g(0.0f, 0.0f, -1.0f), side(1.0f, 0.0f, 0.0f), up(0.0f, 1.0f, 0.0f);
        const glm::vec3 c = at(x * 0.36f, 0.075f) - g * (re - 0.0015f * s_);
        b_.ellipsoid(c, glm::vec3(re), 16, 12, {{0.74f, 0.7f, 0.66f}, Material::TrimPaint}, head());
        b_.ellipsoid(c + g * (re - 0.0013f * s_), glm::vec3(0.0054f, 0.0054f, 0.0017f) * s_, 16, 8, {look_.eyes, Material::Glass}, head());
        b_.ellipsoid(c + g * (re - 0.0005f * s_), glm::vec3(0.0022f, 0.0022f, 0.0009f) * s_, 12, 6, {glm::vec3(0.008f), Material::Glass}, head());
        const auto lid = [&](float e0, float e1, float grow, const Paint& p) {
            b_.surface([&](float u, float v) {
                const float a = glm::mix(-1.25f, 1.25f, u), el = glm::mix(e0, e1, v);
                return c + (re + grow) * (std::sin(a) * std::cos(el) * side + std::sin(el) * up + std::cos(a) * std::cos(el) * g);
            }, 14, 6, c, p, [&](glm::vec3) { return head(); });
        };
        const Paint lidSkin{look_.skin * glm::vec3(0.92f, 0.86f, 0.84f), Material::Skin};
        lid(0.3f, 1.35f, 0.0009f * s_, lidSkin);                                   // upper lid
        lid(-1.35f, -0.42f, 0.0008f * s_, lidSkin);                                // lower lid
        lid(0.27f, 0.42f, 0.0013f * s_, {glm::vec3(0.02f, 0.015f, 0.012f), Material::Cloth});  // lashes
        // The brow: a band of hair along the brow ridge, thinning outward.
        b_.surface([&](float u, float v) {
            const float t = x * glm::mix(0.17f, 0.56f, u), mid = 0.2f + 0.025f * std::sin(u * kPi) - 0.02f * u;
            const float half = 0.022f * (1.0f - 0.55f * u);
            return at(t, mid + (v - 0.5f) * 2.0f * half, 0.0012f * s_);
        }, 10, 3, c_, {look_.hairColor * 0.9f, Material::Cloth}, [&](glm::vec3) { return head(); });
    }

    void hair() {
        const Hair h = look_.hair;
        if (h == Hair::Bald) return;
        const bool covers = h == Hair::Bob || h == Hair::Long;  // over the ears
        const float side = covers ? -0.35f : h == Hair::Buzz ? 0.24f : 0.2f;
        const float front = h == Hair::Buzz ? 0.48f : female_ ? 0.4f : 0.44f;
        const float nape = covers ? -0.9f : -0.7f;
        const bool strands = fine_ && h != Hair::Buzz;  // up close: strands over a darker, lower shell
        const float lift = (h == Hair::Buzz ? 0.004f : strands ? 0.003f : h == Hair::Short ? 0.011f : covers ? 0.015f : 0.009f) * s_;
        const auto hairline = [=](float t) {
            const float c = std::cos(t);
            return c >= 0.0f ? glm::mix(side, front, c) : glm::mix(side, nape, -c);
        };
        const Paint under{look_.hairColor * (strands ? 0.55f : 1.0f), Material::Cloth};
        patch(0.0f, 2.0f * kPi, hairline, 0.5f * kPi, lift, under, 20, 8);
        if (strands) {
            Scalp sc;
            sc.at = [this](float t, float p, float l) { return at(t, p, l); };
            sc.bindAt = [this](glm::vec3 p) { return bindAt(p); };
            sc.hairline = hairline;
            sc.centre = c_, sc.radii = r_, sc.scale = s_;
            sc.hatLine = look_.hat == Hat::Cap ? 0.3f : look_.hat == Hat::Beanie ? 0.12f : 2.0f;
            sc.tie = h == Hair::Bun ? at(kPi, 0.6f, 0.02f * s_) : at(kPi, 0.15f, 0.01f * s_);
            hairStrands(b_, look_, sc);
        }
        if (covers) {  // a curtain down the back and sides
            const float bottom = (h == Hair::Long ? 0.835f : 0.875f) * look_.build.height;
            const float top = c_.y - 0.02f * s_;
            b_.surface([&](float u, float v) {
                const float t = glm::mix(0.3f * kPi, 1.7f * kPi, u);
                const float y = glm::mix(top, bottom, v);
                const float grow = (0.017f + 0.015f * v) * s_;
                return glm::vec3(std::sin(t) * (r_.x + grow), y, c_.z + 0.01f * s_ - std::cos(t) * (r_.z * 0.95f + grow));
            }, 16, 6, glm::vec3(c_.x, (top + bottom) * 0.5f, c_.z), under, [&](glm::vec3 p) {
                const float t = std::clamp((c_.y - 0.05f * s_ - p.y) / (0.1f * s_), 0.0f, 1.0f);
                return bind(bone::Head, bone::Chest, 0.7f * t);
            }, true);
        }
        if (h == Hair::Ponytail) {
            const glm::vec3 p0 = at(kPi, 0.15f, 0.01f * s_);
            b_.tube({{p0, 0.022f * s_, 0.022f * s_, head()},
                     {p0 + glm::vec3(0.0f, -0.05f, 0.03f) * s_, 0.022f * s_, 0.02f * s_, head()},
                     {p0 + glm::vec3(0.0f, -0.15f, 0.045f) * s_, 0.017f * s_, 0.015f * s_, bind(bone::Head, bone::Neck, 0.5f)},
                     {p0 + glm::vec3(0.0f, -0.22f, 0.04f) * s_, 0.006f * s_, 0.006f * s_, bind(bone::Neck)}},
                    glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), 8, [&](glm::vec3, float) { return hairPaint(); }, true, true);
        }
        if (h == Hair::Bun)
            b_.ellipsoid(at(kPi, 0.6f, 0.025f * s_), glm::vec3(0.038f, 0.034f, 0.036f) * s_, 10, 8, hairPaint(), head());
    }

    void beard() {
        patch(-0.5f * kPi, 0.5f * kPi, [](float) { return -1.25f; }, -0.3f, 0.005f * s_, hairPaint(), 14, 5);
        b_.box(at(0.0f, -0.34f, 0.003f * s_), glm::vec3(0.022f, 0.005f, 0.005f) * s_, glm::mat3(1.0f), hairPaint(), head());
    }

    void hat() {
        if (look_.hat == Hat::None) return;
        const Paint p{look_.hatColor, Material::Cloth};
        if (look_.hat == Hat::Cap) {
            patch(0.0f, 2.0f * kPi, [](float) { return 0.3f; }, 0.5f * kPi, 0.02f * s_, p, 18, 6);
            const glm::mat3 down = glm::mat3(glm::rotate(glm::mat4(1.0f), -0.12f, glm::vec3(1, 0, 0)));
            b_.box(at(0.0f, 0.3f, 0.02f * s_) + glm::vec3(0.0f, 0.0f, -0.045f) * s_, glm::vec3(0.07f, 0.004f, 0.05f) * s_,
                   down, p, head());
        } else {
            patch(0.0f, 2.0f * kPi, [](float) { return 0.12f; }, 0.5f * kPi, 0.024f * s_, p, 18, 7);
            patch(0.0f, 2.0f * kPi, [](float) { return 0.12f; }, 0.38f, 0.032f * s_, p, 18, 2);  // the fold
        }
    }

    SkinBuilder& b_;
    const Look& look_;
    float s_ = 1.0f;
    bool female_ = false, fine_ = false;
    glm::vec3 c_{0.0f}, r_{0.1f};
};

}  // namespace

void humanHead(SkinBuilder& b, const Look& look) { Head(b, look).build(); }

}  // namespace anim
