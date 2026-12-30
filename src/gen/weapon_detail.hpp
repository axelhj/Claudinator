#pragma once

#include "mesh.hpp"
#include "weapons.hpp"

namespace gen {

// Shared cosmetic meshes for wall stock, held items and the shop preview.
// Preserve each model's grip origin, tip distance and animated parts.
inline void weaponFinish(MeshBuilder& m,weapons::Id id) {
    using weapons::Id;
    constexpr Surface dark{Material::Rubber,{.14f,.155f,.17f}};
    constexpr Surface black{Material::Aluminum,{.075f,.096f,.118f}};
    constexpr Surface steel{Material::Aluminum,{.54f,.61f,.64f}};
    constexpr Surface brass{Material::Aluminum,{.89f,.52f,.13f}};
    constexpr Surface walnut{Material::Aluminum,{.52f,.19f,.065f}};
    constexpr Surface green{Material::Aluminum,{.20f,.30f,.16f}};
    const auto box=[&](Surface s,glm::vec3 at,glm::vec3 half) {
        m.surface=s;
        m.box(at,half);
    };
    if (id==Id::Pistol || id==Id::HeavyPistol) {
        const bool heavy=id==Id::HeavyPistol;
        if (heavy) box(steel,{0,.056f,-.062f},{.029f,.024f,.12f});
        else box(black,{0,.064f,-.073f},{.022f,.005f,.113f});
        for (float side:{-1.f,1.f}) {
            box(heavy ? walnut : black,{.024f*side,-.063f,.012f},{.005f,.041f,.023f});
            for (float h:{-.039f,-.086f})
                box(heavy ? brass : steel,{.030f*side,h,.013f},{.0018f,.004f,.004f});
            for (int i=0;i<5;++i)
                box(black,{side*(heavy ? .029f : .022f),.041f,.014f-i*.009f},{.002f,.015f,.002f});
        }
        box(black,{0,-.116f,.013f},{.028f,.007f,.033f});
        box(heavy ? brass : steel,{0,heavy ? .084f : .074f,-.155f},{.005f,.006f,.009f});
        box(black,{0,-.031f,-.078f},{.006f,.025f,.005f});
        box(black,{0,-.052f,-.045f},{.006f,.004f,.034f});
    } else if (id==Id::Compact) {
        box(black,{0,-.06f,-.132f},{.023f,.108f,.036f});
        box(steel,{0,-.148f,-.132f},{.025f,.006f,.039f});
        box(black,{0,.031f,-.178f},{.037f,.043f,.089f});
        for (int i=0;i<5;++i) box(dark,{0,.031f,-.112f-.033f*i},{.042f,.047f,.008f});
        box(brass,{0,.075f,-.016f},{.011f,.013f,.04f});
        box(black,{0,-.006f,.142f},{.017f,.012f,.106f});
        box(black,{0,-.042f,.235f},{.018f,.061f,.013f});
    } else if (id==Id::Pump || id==Id::Auto) {
        const bool pump=id==Id::Pump;
        const auto s=pump ? walnut : black;
        box(s,{0,-.03f,.25f},{.051f,.071f,.105f});
        box(dark,{0,-.031f,.364f},{.055f,.077f,.011f});
        box(black,{0,-.03f,-.367f},{.024f,.023f,.143f});
        for (int j=0;j<7;++j)
            box(s,{0,-.035f,-.268f-.021f*j},{.043f,.032f,.009f});
        if (!pump) {
            box(green,{0,-.088f,-.115f},{.032f,.103f,.068f});
            box(black,{0,.067f,-.08f},{.019f,.011f,.158f});
            box(steel,{0,.098f,-.018f},{.025f,.024f,.038f});
        }
        box(brass,{0,.069f,-.526f},{.004f,.007f,.009f});
    } else if (id==Id::Machine) {
        box(green,{0,-.105f,-.129f},{.086f,.095f,.095f});
        box(black,{0,-.041f,-.135f},{.097f,.015f,.101f});
        box(black,{0,.105f,-.12f},{.012f,.016f,.105f});
        for (float z:{-.218f,-.022f}) box(black,{0,.077f,z},{.016f,.031f,.012f});
        for (int i=0;i<7;++i) box(brass,{.043f,.022f-i*.017f,-.22f},{.049f,.006f,.009f});
        for (int i=0;i<5;++i) box(black,{0,.024f,-.282f-.044f*i},{.055f,.049f,.012f});
    } else if (id==Id::Rocket) {
        box(green,{0,.027f,-.20f},{.078f,.075f,.412f});
        for (float z:{-.601f,-.472f,.182f}) box(brass,{0,.027f,z},{.08f,.077f,.011f});
        box(dark,{0,.027f,.265f},{.078f,.084f,.05f});
        box(steel,{0,.152f,-.23f},{.024f,.065f,.035f});
    } else if (id==Id::Flame) {
        for (float z:{-.65f,-.19f}) box(black,{0,-.08f,z},{.094f,.095f,.014f});
        box(brass,{0,.081f,-.13f},{.03f,.041f,.042f});
    } else if (id==Id::Rotary) {
        box(steel,{0,.153f,.013f},{.029f,.02f,.135f});
        for (float z:{-.101f,.116f}) box(steel,{0,.10f,z},{.022f,.067f,.018f});
        for (int i=0;i<4;++i)
            box(brass,{0,-.03f,.052f*i},{.129f,.115f,.014f});
    }
}

}
