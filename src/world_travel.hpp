#pragma once

#include "ocean_travel.hpp"
#include "game_stream.hpp"
#include "ticket_menu.hpp"

#include <chrono>
#include <future>
#include <memory>
#include <variant>

// A manual jump can be replaced or cancelled while geography is being
// prepared. At sea keep sampling the real crossing position and velocity.
// Turning back before the handoff simply leaves the current world active.
class WorldTravel {
    using Point=glm::dvec2;
    using Clock=std::chrono::steady_clock;
    struct Request {
        std::variant<town::Passage,TicketDestination> target;
        bool ocean;
        std::uint64_t revision;
        Clock::time_point started;
        std::optional<town::RegionFrame> destination{};
        Clock::time_point layout{},actors{};
        unsigned region() const { return std::visit([](const auto& t){return t.region;},target); }
        const TicketDestination* ticket() const { return std::get_if<TicketDestination>(&target); }
        std::optional<Point> point() const {
            if (const auto* p=std::get_if<town::Passage>(&target)) return p->local;
            return {};
        }
    };
    std::optional<Request> request_;
    std::future<std::unique_ptr<Game>> incoming_;
    std::uint64_t revision_=0,working_=0;
    double skipped_=0.;
    std::optional<double> pausedAt_;
    std::shared_ptr<town::Survey> survey_;
    std::unique_ptr<Game> landing_;
    std::vector<World::Changes> batches_;

    // A crossing stays live. During a manual trip, the last frame remains
    // on screen until destination geometry is ready to upload.
    bool prepareArrival(const Request& r,float scale) {
        if (r.ocean && !landing_->world.plan().frame().streaming) return true;
        auto& world=landing_->world;
        Point focus;
        if (const auto point=r.point()) focus=*point;
        else {
            const auto& ticket=*r.ticket();
            const auto target=town::travel::arrival(world.plan(),ticket.airport ? ticket.station :
                                                      landing_->mainStation(),ticket.airport);
            if (!target) return true;
            focus={target->at.x,target->at.z};
        }
        auto changes=world.update(focus,16u<<20,true,0.,{},scale);
        if (!changes.uploads.empty() || !changes.evictions.empty() ||
            !changes.farUploads.empty() || !changes.farEvictions.empty())
            batches_.push_back(std::move(changes));
        // At a very dense target leave the rest to the ordinary GPU
        // upload budget instead of holding a second neighbourhood in RAM.
        return world.startupReady() || world.stats().bytes>=(96u<<20);
    }

    // Unpublished games own only CPU resources. Their worker joins can
    // outlast an entire frame. Finish cleanup before loading another save.
    std::future<void> retiring_;
    void retire(std::unique_ptr<Game> game) {
        retiring_=std::async(std::launch::async,
            [game=std::move(game),batches=std::move(batches_)]() mutable {
                batches.clear();
                game.reset();
            });
    }
    void collectCancelled() {
        if (incoming_.valid() && (!request_ || request_->revision!=working_) &&
            incoming_.wait_for(std::chrono::seconds(0))==std::future_status::ready) retire(incoming_.get());
    }

public:
    bool waiting() const { return request_.has_value(); }
    bool manual() const { return request_ && !request_->ocean; }
    void cancel() {
        if (survey_) survey_->cancel();
        survey_.reset();
        if (landing_) retire(std::move(landing_));
        batches_.clear();
        request_.reset();
    }

    void switchLandscape(Renderer& renderer,const town::Plan& plan) {
        renderer.switchLandscape(plan);
        for (auto& batch:batches_) queueWorldChanges(renderer,batch,true);
        cancel();
    }
    void select(TicketDestination ticket) {
        cancel();
        request_=Request{ticket,false,++revision_,Clock::now()};
    }
    void select(town::Passage destination,bool ocean) {
        if (ocean && request_ && request_->ocean && request_->region()==destination.region &&
            town::province::cell(*request_->point())==town::province::cell(destination.local) &&
            (!request_->destination || town::province::covers(*request_->destination,destination.local,8500.)))
            request_->target=destination;
        else {
            cancel();
            request_=Request{destination,ocean,++revision_,Clock::now()};
        }
    }
    bool consume(const SDL_Event& event,bool arriving) {
        if ((!manual() && !arriving) || event.type==SDL_EVENT_QUIT ||
            event.type==SDL_EVENT_WINDOW_FOCUS_LOST) return false;
        if (event.type==SDL_EVENT_KEY_DOWN && event.key.key==SDLK_ESCAPE) cancel();
        return true;
    }
    double sceneTime(double now,bool arriving) {
        if (manual() || arriving) {
            if (!pausedAt_) pausedAt_=now;
            return *pausedAt_-skipped_;
        }
        if (pausedAt_) {
            skipped_+=now-*pausedAt_;
            std::printf("Travel paused simulation for %.3f s\n",now-*pausedAt_);
        }
        pausedAt_.reset();
        return now-skipped_;
    }
    void present(SDL_Window* window) const {
        draw();
        ImGui::Render();
        presentHeldScene(window);
        SDL_Delay(8);
    }
    void draw() const {
        if (!manual() || Clock::now()-request_->started<std::chrono::milliseconds(400)) return;
        auto* dl=ImGui::GetForegroundDrawList();
        const auto size=ImGui::GetIO().DisplaySize;
        const auto phase=survey_ ? survey_->phase() : town::Survey::Phase::Coast;
        const char* message=WorldSave::advancing() ? "Advancing time...    Esc cancel" :
            landing_ || incoming_.valid() || phase==town::Survey::Phase::Ready ? "Arriving    Esc cancel" :
            phase<town::Survey::Phase::Villages ? "Surveying coastline and roads    Esc cancel" :
            phase<town::Survey::Phase::Tracks ? "Connecting towns    Esc cancel" :
            phase<town::Survey::Phase::Parks ? "Mapping country lanes    Esc cancel" :
            phase<town::Survey::Phase::Services ? "Mapping parks and water    Esc cancel" :
                                                "Locating services and stations    Esc cancel";
        const auto width=ImGui::CalcTextSize(message);
        const float left=(size.x-width.x)*.5f,y=size.y*.074f;
        dl->AddRectFilled({left-13,y-8},{left+width.x+13,y+width.y+8},IM_COL32(13,25,33,203),6.f);
        dl->AddText({left,y},IM_COL32(245,248,255,255),message);
    }

    template<class Launcher>
    std::unique_ptr<Game> poll(Game& game,Camera& camera,bool playing,const OceanTravel& ocean,
              RegionCache& regions,const Launcher& start,const views::View& view,TicketMenu& tickets,float scale) {
        collectCancelled();
        const auto& plan=game.world.plan();
        if (playing && !manual() && game.play.health()<=0.f && game.play.deathFade()>=1.f &&
            town::travel::needsRemoteRespawn(plan))
            select(TicketDestination{plan.frame().id,0,true,true});
        if (!request_) return {};
        auto& r=*request_;
        if (!r.destination) {
            auto f=town::planet(game.seed)[r.region()];
            if (game.world.plan().frame().streaming)
                f=r.point() ? town::province::around(f,*r.point()) : town::province::startingArea(f);
            r.destination=f;
        }
        const auto frame=*r.destination;
        if (!landing_ && !incoming_.valid()) {
            if (retiring_.valid()) {
                if (retiring_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return {};
                retiring_.get();
            }
            if (!regions.find(frame)) {
                survey_=regions.prefetch(frame,nullptr,true);
                return {};
            }
            if (game.save && frame.id!=plan.frame().id) {
                const auto status=game.save->prepareCrossing();
                if (status==WorldSave::Crossing::Waiting) return {};
                if (status==WorldSave::Crossing::Error) {
                    if (r.ticket()) tickets.unavailable();
                    cancel();
                    return {};
                }
            }
            r.layout=Clock::now();
            working_=r.revision;
            const auto* ticket=r.ticket();
            const auto scope=frame.streaming && plan.frame().id==frame.id && game.save ?
                saves::Read::CampaignOnly : saves::Read::World;
            incoming_=start(frame,view,ticket!=nullptr,ticket && ticket->airport,r.point(),game.characters,scope);
            return {};
        }
        if (!landing_) {
            if (working_!=r.revision || incoming_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return {};
            landing_=incoming_.get();
            r.actors=Clock::now();
        }
        if (!prepareArrival(r,scale)) return {};
        auto next=std::move(landing_);
        auto pose=camera;
        pose.ground=&next->world.island();
        pose.travelHalf=next->world.plan().bounds().half()+50000.;
        next->play.inheritInventory(game.play);
        next->play.inheritCameraModes(game.play);
        if (r.ocean) {
            if (!ocean.trip || ocean.trip->region!=frame.id) {
                retire(std::move(next));
                cancel();
                return {};
            }
            if (playing) next->play.crossOcean(game.play,ocean.shift);
            ocean.arrive(pose);
        } else if (const auto point=r.point()) {
            if (playing && (game.play.flying() || game.play.boating() || game.play.driving())) {
                const auto p=game.play.travelPosition();
                next->play.crossOcean(game.play,{point->x-p.x,0.,point->y-p.z});
            }
            next->teleport(*point,pose,!playing,&game.world.island());
        }
        else if (const auto& ticket=*r.ticket();
                 !next->arrive(ticket.airport ? ticket.station : next->mainStation(),pose,ticket.airport)) {
            tickets.unavailable();
            retire(std::move(next));
            cancel();
            return {};
        }
        if (frame.streaming && game.world.plan().frame().id==frame.id) {
            if (next->save && game.save) next->save->handoff(*game.save);
            else WorldSave::transferDamage(game.play,next->play);
            next->world.applyDamage(next->play.fires().takeUpdates());
        } else if (game.save) game.save->flush();
        next->map.inheritPin(game.map);
        next->missions.inheritProgress(game.missions);
        game.missions.quit();
        camera=pose;
        const auto now=Clock::now();
        const auto seconds=[](auto d){return std::chrono::duration<double>(d).count();};
        const auto size=town::province::last(frame)-town::province::first(frame)+1;
        const int tiles=frame.streaming ? size.x*size.y : 1;
        std::printf("Destination %u prepared in %.2f s (plan %.3f, game %.3f, meshes and transfer %.3f, %d tile%s)\n",
                    frame.id+1,seconds(now-r.started),seconds(r.layout-r.started),seconds(r.actors-r.layout),
                    seconds(now-r.actors),tiles,tiles==1 ? "" : "s");
        return next;
    }
};
