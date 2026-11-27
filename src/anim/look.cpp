// randomLook: everyday outfits for a sunny coastal town, sporty, casual and smart.
#include "anim/human_mesh.hpp"

#include "rng.hpp"

#include <array>
#include <cmath>
#include <initializer_list>

namespace anim {

namespace {

glm::vec3 lin(int r, int g, int b) {  // sRGB bytes -> linear
    const auto f = [](int c) { return std::pow(float(c) / 255.0f, 2.2f); };
    return {f(r), f(g), f(b)};
}

glm::vec3 skinTone(Rng& r) {
    static const glm::vec3 kTones[] = {lin(250, 218, 190), lin(238, 196, 160), lin(222, 172, 130),
                                       lin(196, 140, 100), lin(160, 104, 70),  lin(120, 76, 50),
                                       lin(88, 56, 38)};
    return r.pick(kTones);
}

glm::vec3 hairColor(Rng& r, bool grey) {
    static const glm::vec3 kHair[] = {lin(20, 16, 14), lin(40, 28, 20), lin(70, 45, 28), lin(110, 74, 42),
                                      lin(170, 130, 80), lin(205, 170, 110), lin(120, 50, 24)};
    return grey ? lin(150, 148, 145) : r.pick(kHair);
}

glm::vec3 colour(Rng& r, std::initializer_list<glm::vec3> from) {
    const std::size_t i = r.below(std::uint32_t(from.size()));
    return *(from.begin() + i);
}

}  // namespace

Look randomLook(std::uint64_t seed, Sex sex) {
    Rng r(seed);
    Look l;
    const bool f = sex == Sex::Female;
    l.build.sex = sex;
    l.build.height = f ? r.uniform(1.6f, 1.76f) : r.uniform(1.7f, 1.93f);
    l.build.girth = r.uniform(0.9f, 1.0f) + (r.chance(0.25f) ? r.uniform(0.05f, 0.25f) : 0.0f);
    l.skin = skinTone(r);
    const bool old = r.chance(0.15f);
    l.hairColor = hairColor(r, old);
    l.eyes = colour(r, {lin(40, 26, 16), lin(70, 45, 25), lin(50, 80, 110), lin(60, 80, 50)});
    std::array womens{Hair::Long, Hair::Long, Hair::Bob, Hair::Ponytail, Hair::Bun, Hair::Short};
    std::array mens{Hair::Short, Hair::Short, Hair::Buzz, Hair::Bald, Hair::Short, Hair::Long};
    l.hair = f ? r.pick(womens) : r.pick(mens);
    if (!f && old && r.chance(0.5f)) l.hair = Hair::Bald;
    l.beard = !f && r.chance(0.25f);

    const glm::vec3 white = lin(235, 235, 230), black = lin(25, 25, 28), navy = lin(25, 35, 70);
    const glm::vec3 khaki = lin(190, 165, 120), grey = lin(120, 120, 125), denim = lin(62, 82, 118);
    const glm::vec3 darkDenim = lin(36, 44, 68), red = lin(170, 30, 35), green = lin(40, 110, 60);
    const glm::vec3 sky = lin(140, 180, 220), coral = lin(240, 120, 100), mustard = lin(215, 170, 50);
    const glm::vec3 brown = lin(95, 60, 35), pink = lin(235, 160, 180), teal = lin(40, 140, 140);
    const glm::vec3 lilac = lin(170, 140, 200), cream = lin(240, 230, 205), olive = lin(100, 105, 55);
    const int style = int(r.below(f ? 7 : 6));
    l.shoes = Shoes::Sneakers;
    l.shoeColor = colour(r, {white, white, black, grey});
    switch (style) {
        case 0:  // sporty: track jacket and pants with stripes
            l.top = Top::TrackJacket, l.bottom = Bottom::TrackPants;
            l.topColor = l.bottomColor = colour(r, {black, navy, red, green, teal, grey});
            l.accent = colour(r, {white, white, mustard});
            if (r.chance(0.4f)) l.bottomColor = black;
            break;
        case 1:  // jeans and a buttoned flannel shirt
            l.top = Top::Flannel, l.bottom = Bottom::Jeans;
            l.topColor = colour(r, {red, green, navy, lin(130, 40, 30), lin(60, 70, 110)});
            l.bottomColor = colour(r, {denim, darkDenim});
            l.shoes = r.chance(0.6f) ? Shoes::Boots : Shoes::Sneakers;
            if (l.shoes == Shoes::Boots) l.shoeColor = colour(r, {brown, lin(70, 45, 25), black});
            break;
        case 2: {  // casual: tee or polo with jeans, chinos or shorts
            l.top = r.chance(0.5f) ? Top::Tee : Top::Polo;
            if (f && r.chance(0.4f)) l.top = Top::Blouse;
            l.topColor = colour(r, {white, black, sky, coral, mustard, grey, teal, pink, lilac, olive});
            std::array bottoms{Bottom::Jeans, Bottom::Chinos, Bottom::Shorts};
            l.bottom = r.pick(bottoms);
            l.bottomColor = l.bottom == Bottom::Jeans ? colour(r, {denim, darkDenim, black})
                                                      : colour(r, {khaki, navy, grey, cream, olive});
            break;
        }
        case 3:  // smart: blazer over a shirt, trousers, leather shoes
            l.top = Top::Blazer, l.bottom = Bottom::Chinos;
            l.topColor = colour(r, {navy, black, grey, lin(70, 70, 75), lin(95, 75, 55)});
            l.bottomColor = r.chance(0.7f) ? l.topColor : colour(r, {khaki, grey, black});
            l.accent = colour(r, {white, white, sky});
            l.shoes = Shoes::Smart, l.shoeColor = colour(r, {black, brown});
            break;
        case 4:  // summer: tee and shorts
            l.top = Top::Tee, l.bottom = Bottom::Shorts;
            l.topColor = colour(r, {white, coral, sky, mustard, teal, red, green});
            l.bottomColor = colour(r, {khaki, navy, denim, olive, grey});
            break;
        case 5:  // chinos and a polo, or a blouse
            l.top = f ? Top::Blouse : Top::Polo, l.bottom = Bottom::Chinos;
            l.topColor = colour(r, {white, cream, sky, pink, navy, lilac});
            l.bottomColor = colour(r, {khaki, navy, cream, black});
            l.shoes = r.chance(0.5f) ? Shoes::Smart : Shoes::Sneakers;
            if (l.shoes == Shoes::Smart) l.shoeColor = colour(r, {brown, black});
            break;
        default:  // a dress, or a skirt with a blouse
            l.top = r.chance(0.6f) ? Top::Dress : Top::Blouse;
            l.bottom = Bottom::Skirt;
            l.topColor = colour(r, {coral, sky, lilac, white, mustard, teal, red, navy, pink});
            l.bottomColor = l.top == Top::Dress ? l.topColor : colour(r, {navy, black, khaki, denim, grey});
            l.shoes = Shoes::Smart, l.shoeColor = colour(r, {black, brown, white, red});
            break;
    }
    if (r.chance(f ? 0.08f : 0.2f)) {
        l.hat = (style == 0 || r.chance(0.6f)) ? Hat::Cap : Hat::Beanie;
        l.hatColor = colour(r, {black, navy, red, white, khaki, l.topColor});
    }
    return l;
}

}  // namespace anim
