#include "gen/interior.hpp"
#include "gen/tower_massing.hpp"
#include "gen/apartment_layout.hpp"
#include "gen/interior_core.hpp"
#include "gen/parcel_interior.hpp"
#include "gen/parcel_windows.hpp"
#include "gen/outbuilding_preview.hpp"
#include "gen/facility_interior.hpp"
#include "gen/police_station.hpp"
#include "gen/lobby_tree.hpp"
#include "gen/workplace.hpp"
#include "gen/windows.hpp"
#include "gen/roof_plan.hpp"
#include "gen/roof_damage.hpp"
#include "rng.hpp"
#include <algorithm>
#include <array>
#include <cmath>
namespace gen {
namespace {
Surface floorFinish(const InteriorPlan& plan) {
    const auto finish = rng::hash(plan.seed, 0xF1002) % 12u;
    if (plan.use == InteriorUse::House || (finish >= 9u && plan.use != InteriorUse::Tower))
        return {Material::FloorBoards, glm::vec3(0.82f + 0.04f * float(finish))};
    if (finish < 4u) return {Material::Concrete, {.77f, .78f, .78f}};
    return {Material::FloorTile, {.94f, .93f, .9f}};
}
Rect paneRect(const InteriorFloor& f, float edge, Repeat bays, int face, int bay,
              town::Outline outline, bool broken = false) {
    const float a = edge + bays.step * float(bay);
    const bool store=!f.storey && parcel::service(outline,face);
    auto spec = store ? parcel::servicePane(outline) : windowAt(f.facade, f.storey, bay, bays.count, face == 0);
    if (broken && !store && !spec.door && !f.facade.frenchBalconies) {
        spec.sill = std::min(spec.sill, .34f);
        spec.height = std::max(spec.height, 2.92f - spec.sill);
    }
    Rect rect = openingIn({{a, 0.0f}, {a + bays.step, f.top - f.base}}, spec);
    rect.min += glm::vec2(.08f,.05f);
    rect.max -= glm::vec2(.08f,.06f);
    rect.min.y = std::max(.22f,rect.min.y);
    rect.max.y = std::min(f.top-f.base-.18f,rect.max.y);
    return rect;
}
}              
bool InteriorPlan::breakWindow(glm::dvec3 hit) {
    if (broken.size() + std::size_t(hall.has_value()) >= kMaxBrokenPanes) return false;
    const auto at = local(hit);
    const int level = floorAt(at.y);
    const auto& floor = floors[std::size_t(level)];
    const auto walls=parcel::walls(floor.bounds,outline,floor.base);
    for (int face=0;face<walls.count;++face) {
        if ((partyWalls|floor.facade.alleyWalls) & (1u << face)) continue;
        if (hall && (hall->officeFace == -1 || hall->officeFace == face)) continue;
        const Wall& wall = walls[std::size_t(face)];
        const auto d = at - wall.frame.origin;
        const float distance = glm::dot(d,wall.frame.out);
        if (distance < -kInteriorWallDepth-.025f || distance > .01f) continue;
        const float edge = std::min(floor.facade.corner,wall.width*.25f);
        const auto bays = repeatAlong(wall.width-2.f*edge,floor.facade.bay);
        const float x = glm::dot(d,wall.frame.right);
        const int bay = int(std::floor((x-edge)/bays.step));
        if (bay<0 || bay>=bays.count) continue;
        if (!level && !face && (bay==bays.count/2 || shopDoor(floor.facade.street,bay,bays.count))) continue;
        const auto rect = paneRect(floor,edge,bays,face,bay,outline);
        if (rect.w() < .45f || rect.h() < .42f || x < rect.min.x || x > rect.max.x ||
            d.y < rect.min.y || d.y > rect.max.y) continue;
        for (const auto& pane : broken)
            if (pane.floor == level && pane.face == face && pane.opening.min.x == rect.min.x) return false;
        broken.push_back({level,face,paneRect(floor,edge,bays,face,bay,outline,true)});
        return true;
    }
    return false;
}
// Render geometry and collision must cut through the same walls, stair
// landings, damaged floors and glazing. Physics callers skip surface detail.
static InteriorGeometry assemble(const InteriorPlan& p, int detail, bool render) {
    InteriorGeometry out;
    out.collision.cell = grid::cellAt(p.origin.x, p.origin.z);
    const glm::dvec2 begin = grid::cellOrigin(out.collision.cell);
    MeshBuilder m(out.mesh);
    m.windowId = kIndoorSurface;
    if (p.use==InteriorUse::Barn || p.use==InteriorUse::Shed) {
        if (render) storageRoom(m,p);
        return out;
    }
    const auto whole = [&](glm::vec3 lo, glm::vec3 hi, Surface surface, bool solid, bool draw) {
        if (!solid && (!draw || !render)) return;
        if (glm::any(glm::lessThanEqual(hi - lo, glm::vec3(.01f)))) return;
        const glm::vec3 centre = (lo + hi) * .5f, half = (hi - lo) * .5f;
        m.surface = surface;
        // The foundation cap is at y=0. Keep the floor finish a few
        // millimetres above it without moving collision or door thresholds.
        if (render && draw) {
            const glm::vec3 finish(0,hi.y==0.f ? blast::capLift*.5f : 0.f,0);
            m.box(centre+finish, half+finish);
        }
        if (!solid) return;
        const glm::dvec3 at = p.world(centre);
        out.collision.boxes.push_back({{float(at.x - begin.x), float(at.y), float(at.z - begin.y)}, half, p.front});
    };
    const auto block = [&](glm::vec3 lo, glm::vec3 hi, Surface surface, bool solid = true, bool draw = true) {
        roof::block(p,lo,hi,[&](auto a,auto b){whole(a,b,surface,solid,draw);});
    };
    constexpr Surface wall{Material::TrimPaint, {.64f, .58f, .49f}};
    const Surface floor = floorFinish(p);
    constexpr Surface slab{Material::TrimPaint, {.68f, .68f, .65f}};
    constexpr Surface light{Material::TrimPaint, {2.1f, 1.9f, 1.45f}};
    const auto holesAt = [&](int floor) { return slabOpenings(p,floor); };
    const auto slabWithVoids = [&](Footprint bounds, int floorIndex, float low, float high, const Surface* finish = nullptr) {
        const auto pieces=parcel::floorSections(bounds,holesAt(floorIndex));
        const auto start=m.size();
        if (p.outline.angular()) {
            m.surface=slab;
            parcel::slab(m,p,pieces,low,high,out.collision,begin);
        } else for (const auto& a:pieces)
            block({a.min.x, low, a.min.y}, {a.max.x, high, a.max.y}, slab);
        if (render) finishSlab(p,floorIndex,out.mesh,start,finish);
    };
    const parcel::Lining lining{m,p,out.collision,begin};
    constexpr Surface guard{Material::TrimPaint, {.24f, .29f, .33f}};
    if (p.hall) {
        buildHall(p,m,detail,block);
        if (!p.hall->workshop) {
            const auto bounds = p.hall->bounds;
            const auto s = hallStairs(bounds);
            const float h = p.hall->height;
            InteriorPlan service{};
            service.use = InteriorUse::Industrial;
            service.door = glm::vec3(0);
            service.floors.push_back({bounds, 0, h, {}, 0});
            service.stairs = s;
            service.enclosed = service.switchback = true;
            service.roofParapet = .7f;
            if (p.hall->officeFace>=0 || p.breaches.empty()) buildVerticalCore(m,service,0,0,h-.16f,true,block,render);
            const auto a = bounds.min, b = bounds.max;
            const auto deck = [&](float x0, float x1, float z0, float z1) {
                block({x0, h - .16f, z0}, {x1, h - .02f, z1}, slab);
            };
            deck(a.x, s.min.x, a.y, b.y);
            deck(s.max.x, b.x, a.y, b.y);
            deck(s.min.x, s.max.x, a.y, s.min.y);
            deck(s.min.x, s.max.x, s.max.y, b.y);
            for (float x : {a.x, b.x - .3f}) block({x, h, a.y}, {x + .3f, h + .78f, b.y}, guard, true, false);
            for (float z : {a.y, b.y - .3f}) block({a.x, h, z}, {b.x, h + .78f, z + .3f}, guard, true, false);
            for (const auto& part : roofEntry(s, h, true))
                block(part.bounds.min, part.bounds.max, guard, true, false);
        }
        if (p.hall->officeFace == -1) return out;
    }
    bool below=false;
    for (std::size_t i = 0; i < p.floors.size(); ++i) {
        const auto& f = p.floors[i];
        const bool wrecked=wreckedLevel(p,int(i));
        if (p.use==InteriorUse::Tower && f.storey==0) {
            const auto style=towers::style(p.seed,p.floors.front().bounds);
            const auto solid=[&](const towers::Wing& wing) { towers::solidWing(wing,p,i,block); };
            if (i) towers::wings(style,{f.bounds,f.facade,f.base},p.floors[i-1].bounds,solid);
            else towers::rear(style,{f.bounds,f.facade,f.base},0,solid);
        }
        const bool vented=std::any_of(p.breaches.begin(),p.breaches.end(),[&](const auto& cut) {
            return cut.glassOnly && cut.bottom==f.base;
        });
        const bool exposed=vented || wrecked || fire::slabGone(p.breaches,f.top) || std::any_of(p.broken.begin(),p.broken.end(),[&](const auto& pane) {
            return pane.floor==int(i);
        });
        if (detail<0 && !exposed && i>=std::size_t(std::max(1,p.atriumStoreys))) {
            below=false;
            continue;
        }
        const bool furnished = !wrecked && (exposed || std::abs(int(i)-detail)<=1);
        const float x0 = f.bounds.min.x + .05f, x1 = f.bounds.max.x - .05f;
        const float z0 = f.bounds.min.y + .05f, z1 = f.bounds.max.y - .05f;
        const float y0 = i == 0 ? p.door.y : f.base, y1 = f.top - blast::slabDepth;
        const Footprint area{{x0, z0}, {x1, z1}};
        const auto sameBounds = [&](std::size_t j) {
            return p.floors[j].bounds.min == f.bounds.min && p.floors[j].bounds.max == f.bounds.max;
        };
        const bool grand = !i && (p.use == InteriorUse::Office || p.use == InteriorUse::Tower) &&
                           y1 - y0 > 5.25f && std::min(x1 - x0, z1 - z0) > 16.52f;
        constexpr Surface polished{Material::Paving, {.84f, .81f, .75f}};
        if (!below || !sameBounds(i - 1)) slabWithVoids(area, int(i), y0 - .12f, y0, grand ? &polished : &floor);
        below=true;
        const bool shared = i + 1 < p.floors.size() && sameBounds(i + 1);
        slabWithVoids(area, int(i) + 1, y1, shared ? f.top : f.top - .02f, shared ? &floor : nullptr);
        const bool toRoof = p.roofParapet > 0 && i+1 == p.floors.size();
        if (toRoof) {
            const float h = f.top, top = h+p.roofParapet+.08f;
            for (const auto& part : roofEntry(*p.stairs, h, p.switchback))
                block(part.bounds.min,part.bounds.max,guard,true,false);
            if (p.use == InteriorUse::Tower) {
                const auto plant = towerPlant(f.bounds, *p.stairs, h, p.crown);
                block(plant.min, plant.max, guard, true, false);
            } else if (p.facility==Facility::Headquarters) {
                for (auto part:station::roofFixtures(f.bounds,h,p.seed)) block(part.min,part.max,guard,true,false);
            } else if (!p.hall) {
                const auto core=parcel::core(f.bounds,p.outline);
                if (!p.outline.angular() || core.size().x>=8.5f)
                    rooftop::layout(core,*p.stairs,h,p.seed,p.waterTank,f.facade.frenchBalconies,
                                    [&](rooftop::Fixture,LocalBox b) { block(b.min,b.max,guard,true,false); });
            } else if (p.hall && p.hall->workshop) {
                const glm::vec3 c(f.bounds.centre().x + f.bounds.size().x * .2f, h + .7f, f.bounds.centre().y);
                const glm::vec3 half(1, .7f, .7f);
                block(c - half, c + half, guard, true, false);
            }
            lining.parapet(f.bounds,h,top,guard);
        }
        if (wrecked && p.outline.angular()) {
            blast::supportColumns(p,int(i),[&](const blast::Opening& edge,float x) {
                lining.wall({edge.frame,edge.wallWidth},x-.14f,x+.14f,f.base,f.top-.18f,-.48f,-.11f,guard,true,false);
            });
        }
        if (wrecked) wreckFloor(p,int(i),y0,y1,block);
        else buildVerticalCore(m,p,int(i),y0,y1,furnished,block,render);
        if (!wrecked && p.atrium && i > 0 && int(i) < p.atriumStoreys) {
            const auto& a = *p.atrium;
            for (const float x : {a.min.x, a.max.x}) {
                block({x - .045f, y0, a.min.y}, {x + .045f, y0 + 1.07f, a.max.y}, guard, true, false);
                block({x - .048f, y0 + 1.02f, a.min.y}, {x + .048f, y0 + 1.08f, a.max.y}, guard, false);
                for (int k = 0; k <= 6; ++k) {
                    const float z = glm::mix(a.min.y, a.max.y, float(k) / 6.0f);
                    block({x - .025f, y0, z - .025f}, {x + .025f, y0 + 1.05f, z + .025f}, guard, false);
                }
            }
            for (const float z : {a.min.y, a.max.y}) {
                block({a.min.x, y0, z - .05f}, {a.max.x, y0 + 1.07f, z + .05f}, guard, true, false);
                block({a.min.x, y0 + 1.02f, z - .05f}, {a.max.x, y0 + 1.08f, z + .05f}, guard, false);
                for (int k = 1; k < 6; ++k) {
                    const float x = glm::mix(a.min.x, a.max.x, float(k) / 6.0f);
                    block({x - .025f, y0, z - .025f}, {x + .025f, y0 + 1.05f, z + .025f}, guard, false);
                }
            }
        }
        if (furnished) {
            const auto layout = interiorLayout(p, int(i));
            if (grand) out.reception = layout.reception;
            if (render && p.residentialBlock) apartments::numbers(m,p,layout,int(i));
            if (render && policeFacility(p.facility)) station::interiorSigns(m,p,int(i));
            for (const auto& part : layout.parts) block(part.lo, part.hi, part.surface, part.solid);
            if (render && p.facility!=Facility::None && !policeFacility(p.facility) && detail>=0) facility::furnished(m,p,int(i),y0);
            if (render) for (std::size_t k = 0; k < layout.trees.size(); ++k)
                lobbyTree(m, layout.trees[k], rng::hash(p.seed, k, 0xD12));
        }
        // Seen through another breach, the opposite wall is the same
        // scorched lining as in the streamed shell, without indoor lights.
        if (wrecked) m.windowId=0;
        const auto walls=parcel::walls(f.bounds,p.outline,f.base);
        for (int face=0;face<walls.count;++face) {
            const Wall& side = walls[std::size_t(face)];
            if (p.hall && p.hall->officeFace == face) {
                hallWall(p,side, y0, y1, i == 0 ? &p.hall->opening : nullptr, .91f, 2.45f, block);
                continue;
            }
            const auto part = [&](float a, float b, float bottom, float top, bool collision) {
                if (b <= a || top <= bottom) return;
                const float inset = !collision && !i ? .18f : .05f;
                intactWall(p,side,(y0+y1)*.5f,a,b,[&](float start,float end) {
                    lining.wall(side,start,end,bottom,top,-kInteriorWallDepth,-inset,
                                wrecked ? blast::charred : wall,collision,!collision);
                });
            };
            if (f.facade.alleyWalls & (1u << face)) {
                part(0.f,side.width,y0,y1,true);
                if (render) part(0.f,side.width,y0,y1,false);
                continue;
            }
            const float edge = std::min(f.facade.corner, side.width * .25f);
            const Repeat bays = repeatAlong(side.width - 2.0f * edge, f.facade.bay);
            std::vector<Rect> exits;
            if (i == 0 && face == 0) {
                p.entrances([&](auto door,auto aperture) {
                    const float x=door.x-side.frame.origin.x;
                    exits.push_back({{x-aperture.x,y0},{x+aperture.x,y0+aperture.y}});
                });
            }
            for (const auto& pane : p.broken) {
                if (pane.floor != int(i) || pane.face != face) continue;
                const glm::vec2 offset(0,f.base);
                exits.push_back({pane.opening.min+offset,pane.opening.max+offset});
            }
            if (vented) for (int bay=0;bay<bays.count;++bay) {
                if (!i && !face && (bay==bays.count/2 || shopDoor(f.facade.street,bay,bays.count))) continue;
                const auto pane=paneRect(f,edge,bays,face,bay,p.outline);
                const auto mid=(pane.min+pane.max)*.5f;
                const auto at=side.frame.at(mid.x,mid.y);
                if (std::any_of(p.breaches.begin(),p.breaches.end(),[&](const auto& cut) {
                        return cut.glassOnly && cut.covers(at);
                    })) exits.push_back({pane.min+glm::vec2(0,f.base),pane.max+glm::vec2(0,f.base)});
            }
            std::sort(exits.begin(),exits.end(),[](Rect a, Rect b) { return a.min.x < b.min.x; });
            float solid = 0;
            for (const auto& hole : exits) {
                if (hole.max.x<=solid) continue;
                part(solid,hole.min.x,y0,y1,true);
                part(hole.min.x,hole.max.x,y0,hole.min.y,true);
                part(hole.min.x,hole.max.x,hole.max.y,y1,true);
                solid = hole.max.x;
            }
            part(solid,side.width,y0,y1,true);
            if (!render) continue;
            if (p.partyWalls & (1u << face)) {
                part(0.f, side.width, y0, y1, false);
                continue;
            }
            float cursor = 0.0f;
            for (int bay = 0; bay < bays.count; ++bay) {
                const bool main=!i && !face && bay==bays.count/2;
                const bool door=main || (!i && !face && shopDoor(f.facade.street,bay,bays.count));
                const Rect opening = paneRect(f,edge,bays,face,bay,p.outline);
                // The walkable door occupies one pane. Keep its sidelights and
                // transom clear in the render mesh, leaving the collision opening above intact.
                const bool solidDoor = main && f.facade.doorSpec.kind != WindowKind::Storefront;
                const float lo = solidDoor ? p.door.x - side.frame.origin.x - p.aperture.x : opening.min.x;
                const float hi = solidDoor ? lo + 2.0f * p.aperture.x : opening.max.x;
                const float bottom = door ? y0 : f.base + opening.min.y;
                const float top = solidDoor ? y0 + p.aperture.y : f.base + opening.max.y;
                if (hi - lo < .45f || top - bottom < .42f || lo < cursor) continue;
                part(cursor, lo, y0, y1, false);
                part(lo, hi, y0, bottom, false);
                if (!door && furnished) {
                    lining.wall(side,lo-.04f,hi+.04f,bottom-.06f,bottom,-.31f,-.21f,slab,false,true);
                    const float gap = (bays.step - (hi-lo))*.5f;
                    if (p.use == InteriorUse::House && gap > .26f && top+.13f < y1) {
                        const auto cloth = rng::hash(p.seed, i, face) % 3;
                        constexpr glm::vec3 colours[] = {{.21f,.36f,.34f},{.58f,.33f,.21f},{.44f,.42f,.34f}};
                        const auto panel = [&](float x, float width, float low, float high, float depth, Surface finish) {
                            lining.wall(side,x-width,x+width,low,high,-depth,-.24f,finish,false,true);
                        };
                        panel((lo+hi)*.5f,(hi-lo)*.5f+.25f,top+.07f,top+.11f,.312f,guard);
                        for (float end : {-1.f,1.f}) {
                            const float x = end < 0.f ? lo : hi;
                            for (int j = 0; j < 3; ++j) {
                                const float shade = j == 1 ? .75f : 1.f;
                                panel(x+end*(.041f+j*.066f),.034f,bottom-.13f,top+.08f,
                                      j == 1 ? .283f : .308f,{Material::Cloth,colours[cloth]*shade});
                            }
                        }
                    }
                }
                part(lo, hi, top, y1, false);
                if (!door && furnished &&
                    std::none_of(exits.begin(),exits.end(),[&](Rect r) { return r.min.x == lo; })) {
                    const float x = (lo+hi)*.5f;
                    lining.wall(side,x-.018f,x+.018f,bottom,top,-.23f,-.20f,guard,false,true);
                }
                cursor = hi;
            }
            part(cursor, side.width, y0, y1, false);
            if (furnished) {
                const auto trim = [&](float a, float b) {
                    if (b-a < .05f) return;
                    lining.wall(side,a,b,y0,y0+.125f,-.265f,-.225f,slab,false,true);
                };
                if (!i && !face) {
                    float start=0;
                    for (const auto& cut:exits) if (cut.min.y<=y0+.02f) {
                        trim(start,cut.min.x);
                        start=std::max(start,cut.max.x);
                    }
                    trim(start,side.width);
                } else trim(0,side.width);
            }
        }
        if (wrecked) {
            m.windowId=kIndoorSurface;
            continue;
        }
        if (i == 0) {
            const float a = p.door.x - p.aperture.x;
            constexpr Surface door{Material::TrimPaint, {.24f, .16f, .11f}};
            block({a - .055f, y0 + .02f, z1 - 1.65f * p.aperture.x},
                  {a + .015f, y0 + p.aperture.y - .035f, z1 - .07f}, door);
        }
        if (grand || !render) continue;
        const auto holes = holesAt(int(i) + 1);
        const int nx = std::clamp(int(std::ceil((x1 - x0) / 7.0f)), 1, 8);
        const int nz = std::clamp(int(std::ceil((z1 - z0) / 7.0f)), 1, 8);
        for (int ix = 0; ix < nx; ++ix)
            for (int iz = 0; iz < nz; ++iz) {
                const float x = glm::mix(x0, x1, (float(ix) + .5f) / float(nx));
                const float z = glm::mix(z0, z1, (float(iz) + .5f) / float(nz));
                if (p.outline.angular() && !parcel::inside(f.bounds,p.outline,{x,z},.91f)) continue;
                if (std::any_of(holes.begin(), holes.end(), [&](const Footprint& h) {
                    return x > h.min.x - .32f && x < h.max.x + .32f && z > h.min.y - .62f && z < h.max.y + .62f;
                })) continue;
                block({x - .32f, y1 - .09f, z - .62f}, {x + .32f, y1 - .01f, z + .62f}, light, false);
            }
    }
    return out;
}
InteriorGeometry interiorShell(const InteriorPlan& p,int detail) {
    return assemble(p,detail,true);
}

CellColliders interiorCollision(const InteriorPlan& p,int detail) {
    return assemble(p,detail,false).collision;
}

}
