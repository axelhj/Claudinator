#include "showcase.hpp"

#include <imgui.h>

#include <algorithm>

namespace {

// Combo over a uint8_t enum with `n` named values.
template <class E>
bool comboEnum(const char* label, E& value, const char* const* names, int n) {
    int i = static_cast<int>(value);
    if (!ImGui::Combo(label, &i, names, n)) return false;
    value = static_cast<E>(i);
    return true;
}

}  // namespace

Showcase::Showcase(const gen::BuildingType* type, std::uint64_t seed, int lod)
    : shown_(type != nullptr), seed_(seed), lod_(lod) {
    if (type) type_ = *type;
    reroll();
}

void Showcase::reroll() { params_ = gen::randomBuilding(type_, seed_, gen::kShowcaseLot, 0); }

std::vector<Vertex> Showcase::mesh() {
    std::vector<Vertex> v;
    if (shown_) {
        MeshBuilder m(v);
        gen::generateBuilding(m, params_, lod_);
    }
    vertices_ = v.size();
    return v;
}

bool Showcase::drawPanel() {
    ImGui::SetNextWindowPos({10, 230}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowCollapsed(!shown_, ImGuiCond_FirstUseEver);
    bool changed = false;
    if (ImGui::Begin("showcase", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        changed |= ImGui::Checkbox("show (plaza west, view 'building')", &shown_);
        const char* names[gen::kBuildingTypes];
        for (int i = 0; i < gen::kBuildingTypes; ++i)
            names[i] = gen::buildingTypeName(gen::BuildingType(i));
        bool reseed = comboEnum("type", type_, names, gen::kBuildingTypes);
        ImGui::SetNextItemWidth(120);
        reseed |= ImGui::InputScalar("seed", ImGuiDataType_U64, &seed_);
        ImGui::SameLine();
        if (ImGui::Button("reroll")) ++seed_, reseed = true;
        if (reseed) reroll();
        changed |= reseed;
        changed |= ImGui::SliderInt("LOD", &lod_, 0, 2);
        ImGui::Separator();
        changed |= editParams();
        ImGui::Text("%zu vertices (%.2f MB)", vertices_,
                    double(vertices_ * sizeof(Vertex)) / (1 << 20));
    }
    ImGui::End();
    return changed;
}

bool Showcase::editParams() {
    bool c = false;
    switch (params_.type) {
        case gen::BuildingType::Office:
        case gen::BuildingType::Loft: {
            static const char* kStyles[] = {"curtain", "ribbon", "punched", "loft"};
            gen::OfficeParams& p = params_.office;
            bool restyle = comboEnum("style", p.style, kStyles, 4);
            restyle |= ImGui::SliderInt("floors", &p.facade.floors, 2, 8);
            if (restyle) {  // the facade follows the style and floor count
                Rng r(rng::hash(p.seed, 7));
                styleOffice(r, p);
            }
            c |= restyle;
            c |= ImGui::SliderFloat("parapet", &p.parapet, 0.2f, 2.5f);
            c |= ImGui::SliderInt("hvac units", &p.hvac, 0, 6);
            c |= ImGui::Checkbox("canopy", &p.canopy);
            c |= ImGui::Checkbox("water tank", &p.waterTank);
            break;
        }
        case gen::BuildingType::HighRise: {
            static const char* kCrowns[] = {"flat", "spire", "pyramid", "stepped", "mast"};
            gen::HighRiseParams& p = params_.highRise;
            c |= ImGui::SliderInt("floors", &p.floors, 10, 60);
            c |= ImGui::SliderInt("tiers", &p.tiers, 1, 3);
            c |= ImGui::SliderFloat("setback", &p.setback, 0.5f, 4.0f);
            c |= ImGui::Checkbox("podium", &p.podium);
            c |= ImGui::SliderFloat("tower inset", &p.towerInset, 0.0f, 6.0f);
            c |= comboEnum("crown", p.crown, kCrowns, 5);
            c |= ImGui::SliderFloat("crown height", &p.crownHeight, 4.0f, 30.0f);
            break;
        }
        case gen::BuildingType::Victorian: {
            static const char* kRoofs[] = {"side gable", "front gable", "hip"};
            gen::VictorianParams& p = params_.victorian;
            c |= ImGui::SliderInt("floors", &p.facade.floors, 2, 3);
            c |= comboEnum("roof", p.roof, kRoofs, 3);
            c |= ImGui::SliderFloat("pitch", &p.pitch, 0.5f, 1.6f);
            if (p.roof == gen::VictorianRoof::FrontGable) p.dormers = 0;  // no front slope
            else c |= ImGui::SliderInt("dormers", &p.dormers, 0, 3);
            c |= ImGui::Checkbox("turret", &p.turret);
            ImGui::SameLine();
            c |= ImGui::SliderInt("corner", &p.turretCorner, 0, 1);
            c |= ImGui::Checkbox("porch", &p.porch);
            break;
        }
        case gen::BuildingType::Barn: {
            gen::BarnParams& p = params_.barn;
            c |= ImGui::Checkbox("gambrel", &p.gambrel);
            c |= ImGui::SliderFloat("eave", &p.eave, 3.5f, 7.0f);
            c |= ImGui::SliderFloat("pitch", &p.pitch, 0.5f, 1.4f);
            c |= ImGui::SliderInt("side windows", &p.sideWindows, 1, 5);
            c |= ImGui::Checkbox("cupola", &p.cupola);
            break;
        }
        case gen::BuildingType::Shed: c |= ImGui::Checkbox("garage", &params_.shed.garage); break;
        case gen::BuildingType::Flex: {
            gen::FlexParams& p = params_.flex;
            c |= ImGui::SliderFloat("hall height", &p.hallHeight, 6.0f, 11.0f);
            c |= ImGui::SliderInt("doors", &p.doors, 1, 3);
            break;
        }
        case gen::BuildingType::Villa: {
            gen::VillaParams& p = params_.villa;
            c |= ImGui::SliderInt("floors", &p.facade.floors, 1, 2);
            c |= ImGui::Checkbox("hip roof", &p.hip);
            c |= ImGui::SliderFloat("pitch", &p.pitch, 0.2f, 0.7f);
            c |= ImGui::Checkbox("chimney", &p.chimney);
            c |= ImGui::SliderInt("garage side", &p.garageSide, -1, 1);
            if (p.garageSide == 0) p.garageSide = 1;
            break;
        }
        case gen::BuildingType::Civic: {
            gen::CivicParams& p = params_.civic;
            c |= ImGui::SliderInt("floors", &p.facade.floors, 1, 3);
            c |= ImGui::SliderFloat("plinth", &p.plinth, 0.4f, 2.0f);
            c |= ImGui::SliderFloat("portico depth", &p.porticoDepth, 2.5f, 5.0f);
            c |= ImGui::Checkbox("cupola", &p.cupola);
            ImGui::SameLine();
            c |= ImGui::Checkbox("clock", &p.clock);
            break;
        }
        default: {
            gen::WarehouseParams& p = params_.warehouse;
            c |= ImGui::SliderFloat("height", &p.height, 5.0f, 12.0f);
            // At least 4.5 m per door along the front (as randomWarehouse).
            const int maxDocks = std::clamp(int((p.hall.size().x - 2.0f) / 4.5f), 1, 4);
            c |= ImGui::SliderInt("docks", &p.docks, 1, maxDocks);
            c |= ImGui::Checkbox("skylights", &p.skylights);
            break;
        }
    }
    return c;
}
