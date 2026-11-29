// A person's look and skinned body mesh (pure, unit-tested), bound to humanRig(look.build):
// torso, limbs, hands and shoes as tubes of elliptic rings blended across the joints; a head
// with nose, ears, eyes, brows and mouth (or, up close, a finer body with muscles and fingers and
// a sculpted face); hair or a hat; clothes as painted regions (crisp per
// triangle) plus collars, buttons, belts, skirts. Materials: Skin, Cloth, Denim, Plaid.
#pragma once

#include "anim/human.hpp"
#include "anim/skin_builder.hpp"

#include <cstdint>
#include <vector>

namespace anim {

enum class Hair : std::uint8_t { Bald, Buzz, Short, Bob, Long, Ponytail, Bun };
enum class Hat : std::uint8_t { None, Cap, Beanie };
enum class Top : std::uint8_t { Tee, Polo, Flannel, TrackJacket, Blazer, Blouse, Dress };
enum class Bottom : std::uint8_t { Jeans, Chinos, TrackPants, Shorts, Skirt };
enum class Shoes : std::uint8_t { Sneakers, Boots, Smart };

struct Look {
    Build build;
    glm::vec3 skin{0.6f, 0.4f, 0.3f}, hairColor{0.05f}, eyes{0.03f, 0.02f, 0.01f};
    Hair hair = Hair::Short;
    Hat hat = Hat::None;
    glm::vec3 hatColor{0.1f};
    bool beard = false;
    Top top = Top::Tee;
    glm::vec3 topColor{0.5f}, accent{1.0f};  // accent: stripes, the shirt under a blazer, a tie
    Bottom bottom = Bottom::Jeans;
    glm::vec3 bottomColor{0.1f, 0.15f, 0.3f};
    Shoes shoes = Shoes::Sneakers;
    glm::vec3 shoeColor{0.8f};
};

// A plausible everyday look for `sex` (sporty, casual, smart) from the seed.
Look randomLook(std::uint64_t seed, Sex sex);
// detail > 1: the close-up body (SkinBuilder::detail): smooth, muscles shaped, fingers, a
// sculpted face.
std::vector<SkinVertex> humanMesh(const Look& look, int detail = 1);
// The head, face, hair and hat (human_head.cpp).
void humanHead(SkinBuilder& b, const Look& look);

}  // namespace anim
