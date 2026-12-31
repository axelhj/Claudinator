#pragma once

#include "app_window.hpp"
#include "game_session.hpp"
#include "replay_camera.hpp"
#include "replay_sight.hpp"
#include "replay_clearance.hpp"
#include "replay_subject.hpp"
#include "speaker.hpp"
#include "sounds.hpp"

#include <imgui.h>

namespace replay {

class Playback {
    Tape tape_;
    Follow follow_;
    Clearance clearance_;
    Mode mode_=Mode::Walk;
    bool tracking_=true;
    Director director_;
    Camera camera_;
    Controls input_;
    Frame draw_;
    std::optional<grid::CellCoord> cell_;
    std::vector<gen::ColliderBox> roofs_;
    std::size_t blasts_=0;
    int shots_=0;
    bool active_=false, leaving_=false, warming_=false, chooseView_=false;
    double frozen_=0., waiting_=0.;
    glm::vec3 heading_{};
    Subject frozenSubject_{};
    std::string capture_;
    bool captured_=false;
    double strike_=0.;

    double surface(const town::Plan& plan,glm::dvec2 p,double ground) {
        const auto cell=grid::cellAt(p.x,p.y);
        if (cell_!=cell) {
            roofs_.clear();
            for (const auto& building:gen::planCell(plan,cell)) {
                const auto boxes=gen::buildingBoxes(building);
                roofs_.insert(roofs_.end(),boxes.begin(),boxes.end());
            }
            cell_=cell;
        }
        const glm::vec2 local(p-grid::cellOrigin(cell));
        for (const auto& box:roofs_) {
            const auto v=local-glm::vec2(box.centre.x,box.centre.z);
            if (std::abs(glm::dot(v,box.forward))<box.half.z+.6f &&
                std::abs(glm::dot(v,glm::vec2(box.forward.y,-box.forward.x)))<box.half.x+.6f)
                ground=std::max(ground,double(box.centre.y+box.half.y));
        }
        return ground;
    }

    void hud() const {
        auto* list=ImGui::GetForegroundDrawList();
        const auto screen=ImGui::GetIO().DisplaySize;
        const char* controls="WASD / arrows move   E up   Q down   Mouse aim   Wheel zoom   Space pause   [ ] seek   R exit";
        const float full=ImGui::CalcTextSize(controls).x+32;
        const float w=std::min(screen.x-24.f,full), x=(screen.x-w)*.5f;
        const float h=ImGui::GetFontSize(), bottom=screen.y-19.f, top=bottom-2*h-36;
        const auto white=IM_COL32(241,246,250,255), amber=IM_COL32(255,195,102,255);
        list->AddRectFilled({x,top},{x+w,bottom},IM_COL32(8,15,23,206),8);
        char line[128];
        const char* status=warming_ ? "Loading" : director_.paused() ? "Paused" : "Playing";
        std::snprintf(line,sizeof line,"%s REPLAY     %s    %.2fx      -%.1f s     %.1f m",label(mode_),status,
                      director_.speed(),tape_.last()-director_.time(),tracking_ ? follow_.height() : director_.height());
        list->AddText({x+14,top+8},white,line);
        const auto mark=[&](double time) {
            return x+14+(w-28)*float((time-tape_.first())/(tape_.last()-tape_.first()));
        };
        const float y=top+17+h;
        list->AddLine({x+14,y},{x+w-14,y},IM_COL32(122,140,159,165),3);
        list->AddLine({x+14,y},{mark(director_.time()),y},white,3);
        for (double t:tape_.slowTimes()) list->AddCircleFilled({mark(t),y},3.5f,amber);
        list->AddCircleFilled({mark(director_.time()),y},4.5f,white);
        list->AddText({x+14,y+9},white,w<full ? "WASD / arrows   E up   Q down   Space pause   R exit" : controls);
    }

    void presentFrame(Renderer& r,const Sample& s) {
        const auto eye=camera_.precisePosition();
        s.interpolate(draw_);
        r.setCharacters(draw_.variants,draw_.feet,draw_.joints,eye);
        r.setVehicles(draw_.cars,draw_.planes,draw_.trains,draw_.boats,draw_.weapons,draw_.tables,eye);
        r.setMilitary(draw_.military,eye);
        r.setHiddenCars(draw_.hidden);
        r.setFences(draw_.panels,draw_.holes);
        r.setBoatWake(draw_.wake);
        r.setMarkers({});
        r.setInterior(draw_.room.plan.get(),draw_.room.floor,draw_.room.visibility);
        r.setHealthGrade(1.f,0.f);
        r.setBends(draw_.bends);
        smoke::append(draw_.particles,draw_.smoke,eye,draw_.smokeTime);
        r.setParticles(draw_.particles, draw_.smokeTime);
        draw_.light.precipitationNear=.85f;
        if (!draw_.subject.inside) draw_.light.precipitationDensity=1.f;
        r.setFacades(draw_.facades);
        r.setDaylight(draw_.light);
    }

public:
    bool active() const { return active_; }
    double sceneTime(double now) const { return now-frozen_; }
    void reset(World& world) {
        world.clearDamageHistory();
        tape_=Tape{};
        cell_.reset();
        draw_=Frame{};
        clearance_={};
        shots_=0;
        blasts_=0;
    }

    bool prepare(Game& g,bool playing,Frame& frame) {
        auto& p=g.play;
        if (!playing || !p.spawned()) {
            if (!tape_.empty()) reset(g.world);
            shots_=p.shotsFired();
            blasts_=p.detonations().size();
            return false;
        }
        if (!tape_.empty()) {
            frame.room=tape_.sample(tape_.last()).a.room;
            if (p.time()<=tape_.last()) return false;
        }
        g.world.recordDamageAt(p.time());
        return true;
    }

    void record(Game& game,Frame&& f,const Camera& camera,dayclock::Light light,double water,const Sounds& sounds) {
        const auto& p=game.play;
        f.time=p.time();
        f.light=light;
        f.water=water;
        f.subject=frozenSubject_=subjectOf(p);
        if (!f.playerShown && !p.flying() && !p.riding()) {
            // Recover only the player data that the live view culled.
            std::vector<glm::mat4> joints;
            glm::dvec3 feet;
            if (p.body(feet,joints,true)) {
                f.playerShown=true;
                f.feet.insert(f.feet.begin(),feet);
                f.variants.insert(f.variants.begin(),p.outfit());
                f.joints.insert(f.joints.begin(),joints.begin(),joints.end());
                if (p.firstPerson() || p.onFoot()) {
                    f.weapons.clear();
                    p.weaponDraws(camera,f.weapons,true,true);
                    game.battle.incoming(f.weapons,camera.precisePosition());
                }
            }
        }
        // Match the exact physics interpolation of the visible pose.
        // On foot this also follows a ragdoll or boarding animation.
        const float alpha=game.play.world().alpha();
        if (p.flying()) f.subject.at=p.plane()->precisePosition(alpha);
        else if (p.driving()) f.subject.at=p.car()->precisePosition(alpha);
        else if (p.boating()) f.subject.at=p.boat()->precisePosition(alpha);
        else if (f.playerShown && !p.swimming()) f.subject.at=f.feet.front();
        f.motion=sounds.motion();
        if (sounds.stepWeight()>=0.f) tape_.sound({f.time,f.subject.at,Kind::Step,sounds.stepWeight()});
        f.military=game.battle.hardware();
        f.tables=p.weaponTables();
        f.hidden=p.hiddenCars();
        for (auto i=blasts_;i<p.detonations().size();++i) {
            const auto& hit=p.detonations()[i];
            tape_.sound({f.time,hit.at,hit.heavy ? Kind::Bomb : Kind::Blast});
        }
        blasts_=p.detonations().size();
        if (p.shotsFired()>shots_) {
            const auto& spec=weapons::spec(p.lastWeapon());
            const auto kind=spec.melee() ? Kind::Knock : p.lastWeapon()==weapons::Id::Flame ? Kind::Flame : Kind::Shot;
            for (int shot=shots_+1;shot<=p.shotsFired();++shot)
                tape_.sound({f.time,f.subject.at,p.bombReleased(shot) ? Kind::Hatch : kind,spec.soundPitch});
        }
        shots_=p.shotsFired();
        for (auto at:game.battle.gunfire()) tape_.sound({f.time,at,Kind::Shot,.82f});
        tape_.push(std::move(f),p.airHits());
    }

    bool start() {
        if (tape_.last()<=tape_.first()) return false;
        const auto* hit=tape_.focus(tape_.last());
        const auto anchor=tape_.sample(hit ? hit->time : tape_.first()).subject();
        director_.start(tape_.first(),tape_.last(),tape_.slowTimes(),anchor.mode==Mode::Helicopter);
        if (hit) director_.anchor(anchor.at,hit->at);
        heading_=anchor.forward;
        follow_={};
        camera_={};
        input_={};
        capture_.clear();
        captured_=false;
        active_=warming_=true;
        chooseView_=hit!=nullptr;
        leaving_=false;
        waiting_=0.;
        return true;
    }

    bool checkCapture(const Options& opt,const Play& play,float acted,float rode) {
        if (opt.shot.empty()) return true;
        if (opt.act=="fly-replay") return checkStrike(play,opt.shot,acted);
        if (!opt.review || tape_.last()-tape_.first()<1.6) return true;
        if (opt.act=="train" ? rode<3.f : acted<3.f) return true;
        if (opt.act=="boat" && !play.boating()) return true;
        if (opt.act=="enter" && !play.insideBuilding()) return true;
        if (opt.act.starts_with("fly") && !play.flying()) return true;
        if (opt.act=="parachute" && play.descent().elapsed<5.f) return true;
        if ((opt.act=="freefall" || opt.act=="tuck") && play.descent().elapsed<2.f) return true;
        if (!start()) return false;
        capture_=opt.shot;
        strike_=tape_.last()-1.05;
        input_.scrub=float(tape_.last()-1.5-tape_.first());
        return true;
    }

    bool checkStrike(const Play& play,const std::string& path,float acted) {
        const auto* hit=tape_.focus(tape_.last());
        if (!hit || !hit->major() || tape_.last()<hit->time+1.) {
            if (acted<45.f) return true;
            std::fprintf(stderr,"no recorded strike in %.1f s, %d shots\n",acted,play.shotsFired());
            return false;
        }
        if (!start()) return false;
        capture_=path;
        strike_=hit->time;
        input_.scrub=float(strike_-.7-tape_.first());
        return true;
    }

    bool verify(const Play& play) const {
        const auto& last=tape_.sample(tape_.last()).a;
        const auto live=subjectOf(play);
        const bool same=play.time()==last.time && live.mode==frozenSubject_.mode &&
            live.at==frozenSubject_.at && play.detonations().size()==blasts_;
        std::printf("Replay %.2fs, %zu frames, %.2f MiB, live state %s\n",last.time-tape_.first(),
                    tape_.size(),double(tape_.bytes())/1048576.,same ? "preserved" : "changed");
        return same && captured_;
    }

    bool event(const SDL_Event& e,bool allow) {
        const bool key=e.type==SDL_EVENT_KEY_DOWN && !e.key.repeat;
        if (!active_) return allow && key && e.key.key==SDLK_R && start();
        if (e.type==SDL_EVENT_QUIT || e.type==SDL_EVENT_WINDOW_FOCUS_LOST) return false;
        if (key) {
            if (e.key.key==SDLK_R || e.key.key==SDLK_ESCAPE) leaving_=true;
            if (e.key.key==SDLK_SPACE) input_.pause=true;
            if (e.key.key==SDLK_LEFTBRACKET) input_.scrub-=1.f;
            if (e.key.key==SDLK_RIGHTBRACKET) input_.scrub+=1.f;
        }
        if (e.type==SDL_EVENT_MOUSE_MOTION)
            input_.mouse+=glm::vec2(e.motion.xrel,e.motion.yrel);
        if (e.type==SDL_EVENT_MOUSE_WHEEL) input_.wheel+=e.wheel.y;
        return true;
    }

    void render(SDL_Window* window,Renderer& r,World& world,Speaker& speaker,
                const Camera& live,float dt,double now,bool tint) {
        frozen_+=dt;
        if (chooseView_) {
            heading_=strikeHeading(world.plan(),tape_,*tape_.focus(tape_.last()),director_.height());
            chooseView_=false;
        }
        const auto* keys=SDL_GetKeyboardState(nullptr);
        input_.forward=(keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W])-(keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S]);
        input_.right=(keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D])-(keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A]);
        input_.up=keys[SDL_SCANCODE_E]-keys[SDL_SCANCODE_Q];
        if (input_.scrub) { warming_=true; waiting_=0.; }
        const auto motion=input_;
        if (!leaving_ && director_.advance(warming_ ? 0.f : dt,input_)) {
            leaving_=true;
            waiting_=0.;
        }
        input_={};
        if (leaving_) {
            world.endDamageReplay();
            r.setTreeViewer(live.precisePosition());
            streamWorld(world,r,live,true);
            ImGui::EndFrame();
            if (world.startupReady() || (waiting_+=dt)>3.) {
                active_=false;
                speaker.live();
            } else SDL_Delay(3);
            return;
        }
        const double t=director_.time();
        world.showDamageAt(t);
        const auto s=tape_.sample(t);
        const auto* hit=tape_.focus(t);
        const auto target=hit ? std::optional(hit->at+glm::dvec3(0,3,0)) : std::nullopt;
        const auto subject=s.subject();
        mode_=subject.mode;
        tracking_=!hit || !aircraft(mode_);
        if (tracking_) follow_.place(camera_,subject,motion,dt,[&](auto focus,auto eye) {
            return clearance_.clip(world,subject,s.a.room,focus,eye);
        });
        else director_.place(camera_,subject.at,heading_,target,world.island(),
            [&](auto p,double y){return surface(world.plan(),p,y);});
        const auto eye=camera_.precisePosition();
        r.setTreeViewer(eye);
        streamWorld(world,r,camera_,warming_);
        if (warming_ && (world.startupReady() || (waiting_+=dt)>4.)) warming_=false;
        presentFrame(r,s);
        speaker.replay(tape_.sounds(),t,{eye,camera_.right()},warming_ || director_.paused(),draw_.motion);
        speaker.pump(dt);
        hud();
        ImGui::Render();
        int w,h;
        SDL_GetWindowSizeInPixels(window,&w,&h);
        r.draw(camera_,w,h,tint,now,s.water());
        const bool capture=!warming_ && !capture_.empty() && !captured_ && t>=strike_+.25;
        if (capture) requestFrameCapture();
        presentWindow(window);
        if (capture) captured_=captureScene(capture_,w,h,long(tape_.size()),world,r,nullptr);
        r.collectGpuTimes();
    }
};

}
