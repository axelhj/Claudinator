#pragma once

#include "gen/building.hpp"
#include "showrooms.hpp"
#include "precinct.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <array>

namespace gen {

                                                                                              
                                                                                                  
                                                              
struct Approach {
    glm::vec3 start{0};
    int count = 0;
    float rise = 0;
    LocalBox step(int i) const {
        const float y = start.y - i*rise;
        return {{start.x-.76f,start.y-count*rise-.32f,start.z+i*.3f},
                {start.x+.76f,y,start.z+(i+1)*.3f}};
    }
};


struct FrontWalk {
    glm::vec2 front{0, 1};
    glm::vec2 start{}, gate{};
    float width = 0, mouth = 0, verge = 0;
    bool truck = false;

    glm::vec2 right() const { return {front.y, -front.x}; }
    glm::vec2 at(float t, float side = 0) const {
        const float u = glm::smoothstep(0.f, 1.f, t);
        const float x = glm::mix(start.x, gate.x, u) + side * glm::mix(width, mouth, u);
        return x * right() + glm::mix(start.y, gate.y, t) * front;
    }
    bool covers(glm::vec2 d, float clearance) const {
        if (width <= 0.f) return false;
        const float z = glm::dot(d, front);
        if (z < start.y-clearance || z > gate.y+verge+clearance) return false;
        const float t = glm::smoothstep(start.y, gate.y, z);
        return std::abs(glm::dot(d,right()) - glm::mix(start.x,gate.x,t)) < glm::mix(width,mouth,t) + clearance;
    }
};

struct Patio {
    Footprint bounds{};
    float top=0, bottom=0;
    bool pool=false;
    int steps=0;
    float rise=0;
    bool present() const { return bounds.max.x>bounds.min.x; }
    float distance(glm::vec2 p) const {
        return glm::length(glm::max(glm::max(bounds.min-p,p-bounds.max),glm::vec2(0.f)));
    }
};

struct Placement {
    BuildingType type = BuildingType::Office;
    // Signed side and relative index of an opposite-street partner.
    // The pair is local to one cell and stable in its placement order.
    std::int8_t mewsSide=0;
    std::int16_t mewsStep=0;
    Footprint lot;                                                                       
    Footprint footprint;                                            
    glm::vec2 centre{0.0f}, forward{0.0f, 1.0f};
    std::uint64_t seed = 0;
    float base = 0.0f, footing = 0.0f;
    Approach entry{};
    FrontWalk walk{}, drive{};
    float apron = 0.f;
    town::Showroom showroom = town::Showroom::None;
    bool dealership() const { return showroom != town::Showroom::None; }
    bool fuel = false, garage = false, services=false;
    std::array<float,4> joins{};
    bool worksParking() const { return type==BuildingType::Warehouse && drive.width>0; }
    bool gatehouse() const { return worksParking() && rng::hash(seed,0xCE11)%4==0; }
    Material driveSurface() const {
        if (worksParking()) return Material::Asphalt;
        const auto choice = rng::hash(seed, 0xD817) % 10;
        if (!garage && (drive.verge == 0.f || type == BuildingType::Barn ||
                        choice < (drive.verge > 1.8f ? 5u : 2u))) return Material::DirtTrack;
        return choice < (mediterranean ? 8u : 6u) ? Material::Paving : Material::Asphalt;
    }
    Patio patio{};
    bool mediterranean=false, avenue=false;
    std::uint8_t rowFloors=0, apartments=0;
    StreetLevel street=StreetLevel::Housing;
    bool cottage = false, desert = false, riverside = false;
    Facility facility = Facility::None;
    Carport carport=Carport::None;
    Footprint grounds() const {
        auto area=footprint;
        if (carport!=Carport::None) area.max.x+=town::Precinct::laneWidth;
        return area;
    }
    RowHouse rowHouse=RowHouse::None;
    RowDetails row{};
    StoneHouse stone = StoneHouse::None;
    std::uint8_t partyWalls = 0; // One bit per face in footprintWalls order.
    bool cornerShop = false; // Cut-back entrance facing the two adjacent pavements.
    town::Outline outline{};
    std::uint8_t alleyWalls=0; // Footprint face bits, separate from shared walls.
    BuildingParams model() const;
    bool mownLawn() const { return !cottage && !desert && type == BuildingType::Villa && rng::hash(seed, 0x7A4F) % 4 == 0; }
    glm::vec2 lawnHalf() const { return lot.size() * .5f - 1.25f; }
    int plot = -1;                                                     
};

}                  
