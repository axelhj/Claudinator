#pragma once

#include "gen/motorcycle_pose.hpp"
#include "gen/motorcycle_study.hpp"
#include "gen/motorcycle_detail.hpp"

namespace gen::bike {

inline CarSpec spec(Model model, glm::vec3 paint = {}) {
    const bool sport = model == Model::CafeBike && (paint == kScarlet || paint == kCrimson);
    const bool low = model == Model::CruiserBike;
    const float base = low ? 1.59f : 1.44f;
    const float length = base + .67f;
    if (model == Model::SuperBike) {
        // The broad map carries 90% torque at redline, where shaft power peaks.
        constexpr float rpm = 13800.f;
        constexpr float torque = 160.f * 745.699872f * 60.f / (.9f * 2.f * study::pi * rpm);
        return {length, .88f, .335f, base, .25f, .07f, 190.f, {.44f, .69f, length * .5f},
                torque, rpm, .262f, .012f, true, model};
    }
    // The paired suspension rays are a narrow virtual track for low-speed balance.
    return {length, .88f, .335f, base, .25f, .07f, low ? 355.f : 288.f,
            {.44f, .69f, length * .5f}, low ? 86.f : sport ? 95.f : 74.f,
            low ? 6700.f : sport ? 12400.f : 10200.f,
            low ? .64f : sport ? .35f : .40f, .012f, true, model};
}

inline std::array<std::vector<glm::vec3>, 3> hull(Model model, float bottom) {
    std::array<std::vector<glm::vec3>, 3> parts;
    const float end = spec(model).half.z - .03f;
    for (float sign : {-1.f,1.f}) for (float dir : {-1.f,1.f}) {
        parts[0].push_back({sign*.12f, bottom, dir*end});
        parts[0].push_back({sign*.24f, bottom, dir*.51f});
        parts[0].push_back({sign*.28f, .91f, dir*.50f});
        parts[0].push_back({sign*.12f, .56f, dir*end});
    }
    return parts;
}

inline Out mesh(Model model, bool wheels, bool detailed = false, study::BikeFront* parts = nullptr) {
    const bool low = model == Model::CruiserBike;
    auto out = study::motorcycle(low ? 1 : model == Model::SuperBike ? 4 : 0, wheels && !detailed, detailed, parts);
    if (detailed) {
        auto& axle=parts ? parts->axle : out;
        detail::bars(parts ? parts->bars : out,out,model,wheels);
        detail::frontFork(parts ? parts->fork : out,axle,model);
        detail::engine(out,model);
        detail::mudguard(axle,model,true);
        detail::mudguard(out,model,false);
        detail::saddleTrim(out,model);
        if (wheels) {
            detail::wheel(out,model,{0,.335f,low ? .87f : .72f},false);
            detail::wheel(out,model,{0,.335f,-.72f},true);
        }
    }
    const auto finish=[&](Out& part) {
        for (auto& v : part) {
            if (low) v.pos.z -= .075f; // Centre the raked fork and rear axle on the cruiser.
            if (v.material == std::uint32_t(Material::CarPaint)) {
                v.color = glm::vec3(1.f);
                v.windowId = 0x4D455441u;
            }
        }
    };
    finish(out);
    if (parts) {
        finish(parts->bars);
        finish(parts->fork);
        finish(parts->axle);
    }
    return out;
}

inline Out wheel(Model model, bool rear = false, bool detailed = false) {
    Out out;
    if (detailed) {
        detail::wheel(out,model,{},rear);
        return out;
    }
    const float width = rear ? (model == Model::CruiserBike ? .091f : .079f) : .064f;
    const bool race = model == Model::SuperBike;
    study::bikeWheel(out, {}, .335f, width, !race, false, race,
                     model == Model::CruiserBike ? study::steel : study::dark);
    return out;
}

inline void fullFace(Out& helmet,glm::vec3 head,Surface enamel,Surface visor) {
    // Continuous full-face shell. Horizontal rings let the tinted visor wrap
    // around both temples without a second intersecting lens.
    const auto start = helmet.size();
    tube(helmet,{{-.157f,-.062f,.073f,.09f},{-.125f,-.044f,.122f,.142f},
              {-.052f,-.018f,.14f,.155f},{-.026f,-.013f,.146f,.158f},
              {.032f,-.008f,.146f,.167f},{.079f,.0f,.139f,.15f},
              {.113f,.012f,.119f,.13f},{.147f,.017f,.081f,.098f},
              {.163f,.021f,.034f,.046f}},enamel,24);
    for (auto i=start;i<helmet.size();++i) {
        auto& v=helmet[i];
        v.pos = head+glm::vec3(v.pos.x,v.pos.z,-v.pos.y);
        v.normal = {v.normal.x,v.normal.z,-v.normal.y};
    }
    for (auto i=start;i<helmet.size();i+=3) {
        const auto mid=(helmet[i].pos+helmet[i+1].pos+helmet[i+2].pos)/3.f-head;
        const bool glass=mid.z>.021f && mid.y>-.026f && mid.y<.079f;
        const bool trim=(mid.z>.152f && mid.y<-.062f && std::abs(mid.x)<.064f) || mid.y<-.125f;
        if (glass || trim) for (int j=0;j<3;++j) {
            auto& v=helmet[i+j];
            v.color=glass ? visor.tint * (1.f+3.1f*(v.pos.y-head.y)) : study::dark.tint;
        }
    }
    for (float s : {-1.f,1.f}) {
        const auto pivot=head+glm::vec3(s*.142f,.018f,.016f);
        study::axle(helmet,pivot,.028f,.007f,study::dark);
        study::axle(helmet,pivot,.013f,.009f,study::steel);
    }
}

struct RiderArms {
    Out hands,torso;
    std::array<Out,2> upper, lower;
};

// Split the arms only for animated riders. The gloves turn rigidly with the grips.
inline Out rider(Model model, bool cockpit = false, RiderArms* arms = nullptr) {
    const bool low = model == Model::CruiserBike;
    const Surface jacket{Material::Cloth,low ? glm::vec3(.205f,.09f,.048f) : glm::vec3(.047f,.066f,.084f)};
    const Surface jeans{Material::Cloth,{.09f,.118f,.164f}};
    const Surface boot{Material::Rubber,{.048f,.041f,.039f}};
    const Surface stripe{Material::Cloth,{.86f,.77f,.58f}};
    const Surface enamel{Material::TrimPaint, low ? glm::vec3(.09f,.084f,.078f) : glm::vec3(.91f,.87f,.73f)};
    const Surface visor{Material::TrimPaint, low ? glm::vec3(.39f,.245f,.108f) : glm::vec3(.058f,.113f,.147f)};
    Out out;
    // Revolve tapered sleeves and trousers around the actual line between joints.
    Out* target=&out;
    const auto limb = [&](glm::vec3 a, glm::vec3 b, float r, float end, Surface finish, float depth=1.f) {
        auto& mesh=*target;
        const auto first = mesh.size();
        const auto z = glm::normalize(b-a);
        const auto y = glm::normalize(glm::cross(z,glm::vec3(1,0,0)));
        const glm::mat3 frame(glm::cross(y,z),y,z);
        const float h = glm::distance(a,b);
        tube(mesh,{{-.38f*r,0,.68f*r,.68f*r*depth},{0,0,r,r*depth},
                  {h,0,end,end*depth},{h+.36f*end,0,.74f*end,.74f*end*depth}},finish,9);
        for (auto i=first;i<mesh.size();++i) {
            mesh[i].pos = a+frame*mesh[i].pos;
            mesh[i].normal = frame*mesh[i].normal;
        }
    };
    const auto seat = saddle(model);
    const auto head = riderHead(model);
    const auto neck = riderNeck(model);
    const auto hips = seat + glm::vec3(0,.103f,0);
    limb(hips-glm::vec3(0,.035f,0),hips+glm::vec3(0,.07f,.02f),.157f,.15f,jeans,.84f);
    if (arms) target=&arms->torso;
    if (!cockpit) limb(hips+glm::vec3(0,.051f,0),neck,.158f,.21f,jacket,.72f);
    if (!cockpit) limb(neck,head,.105f,.091f,boot);
    for (float s : {-1.f,1.f}) {
        target=&out;
        const glm::vec3 knee(s*.262f, low ? .693f : .72f, low ? .076f : .094f);
        const glm::vec3 ankle(s*.264f,.447f,low ? -.167f : -.232f);
        limb(hips+glm::vec3(s*.088f,0,0),knee,.111f,.081f,jeans);
        limb(knee,ankle,.083f,.057f,jeans);
        limb(knee-glm::vec3(0,0,.042f),knee+glm::vec3(0,0,.048f),.088f,.071f,jeans);
        limb(ankle+glm::vec3(0,.095f,0),ankle,.069f,.065f,boot);
        limb(ankle+glm::vec3(0,-.015f,-.047f),ankle+glm::vec3(0,-.039f,.174f),.072f,.058f,boot,.77f);

        const auto [shoulder,elbow,grip]=arm(model,cockpit,s);
        const int side=s>0.f;
        if (!cockpit) {
            if (arms) target=&arms->upper[side];
            limb(shoulder,elbow,.089f,.069f,jacket);
            limb(glm::mix(shoulder,elbow,.25f),glm::mix(shoulder,elbow,.33f),.086f,.085f,stripe);
        }
        if (arms) target=&arms->lower[side];
        if (!cockpit) {
            limb(elbow,glm::mix(elbow,grip,.84f),.073f,.048f,jacket);
            if (arms) target=&arms->hands;
            limb(glm::mix(elbow,grip,.76f),grip+glm::vec3(0,.01f,.019f),.058f,.06f,boot);
            continue;
        }
        // A tapered gauntlet and individually curled fingers leave a clear
        // gap to the lever. Knuckle pads sit on the back of the hand.
        const auto along=[&](float t){return glm::mix(elbow,grip,t);};
        const Surface glove{Material::Rubber,{.114f,.123f,.13f}};
        const Surface pad{Material::TrimPaint,{.216f,.224f,.24f}};
        limb(elbow,along(.74f),.073f,.05f,jacket);
        limb(along(.65f),along(.84f),.060f,.045f,glove);
        limb(along(.66f),along(.684f),.061f,.06f,stripe);
        limb(along(.77f),along(.80f),.054f,.052f,boot);
        if (arms) target=&arms->hands;
        limb(along(.82f),grip+glm::vec3(0,.023f,.003f),.043f,.055f,glove,.58f);
        limb(along(.85f)+glm::vec3(-s*.024f,.005f,0),
             grip+glm::vec3(-s*.048f,-.015f,-.01f),.022f,.016f,glove);
        for (int j=0;j<4;++j) {
            const float dx=(j-1.5f)*.023f;
            const auto p=grip+glm::vec3(s*dx,.044f-.20f*std::abs(dx),.006f-.31f*dx);
            const auto tip=p+glm::vec3(0,-.016f,.035f);
            limb(p,tip,.014f,.012f,glove);
            limb(tip,tip+glm::vec3(0,-.041f,-.004f),.012f,.011f,glove);
            limb(p+glm::vec3(0,-.004f,-.037f),p,.011f,.013f,pad);
        }
    }
    if (cockpit) return out;
    fullFace(arms ? arms->torso : out,head,enamel,visor);
    return out;
}

} // namespace gen::bike
