#pragma once

#include "ocean_travel.hpp"
#include "game_stream.hpp"
#include "ticket_menu.hpp"

#include <chrono>
#include <future>
#include <memory>

// A manual jump can be replaced or cancelled while geography is being
// prepared. At sea keep sampling the real crossing position and velocity.
// Turning back before the handoff simply leaves the current world active.
class WorldTravel {
    using Point=glm::dvec2;
    using Clock=std::chrono::steady_clock;
    struct Request {
        TicketDestination target;
        std::optional<Point> point;
        bool ocean;
        std::uint64_t revision;
        Clock::time_point started;
    };
    std::optional<Request> request_;
    std::future<std::unique_ptr<Game>> incoming_;
    std::uint64_t revision_=0,working_=0;
    std::shared_ptr<town::Survey> survey_;
    std::unique_ptr<Game> landing_;
    std::vector<World::Changes> batches_;

    // Keep the previous scene playable until the destination cell has real
    // geometry. Nothing enters the live renderer or physics scene early.
    bool prepareArrival(const Request& r,float scale) {
        if (r.ocean) return true;
        auto& world=landing_->world;
        Point focus;
        if (r.point) focus=*r.point;
        else {
            const auto target=town::travel::arrival(world.plan(),r.target.airport ? r.target.station :
                                                      landing_->mainStation(),r.target.airport);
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

    void collectCancelled() {
        if (incoming_.valid() && (!request_ || request_->revision!=working_) &&
            incoming_.wait_for(std::chrono::seconds(0))==std::future_status::ready) (void)incoming_.get();
    }

public:
    bool waiting() const { return request_.has_value(); }
    bool manual() const { return request_ && !request_->ocean; }
    void cancel() {
        if (survey_) survey_->cancel();
        survey_.reset();
        landing_.reset();
        batches_.clear();
        request_.reset();
    }

    void switchLandscape(Renderer& renderer,const town::Plan& plan) {
        renderer.switchLandscape(plan);
        for (auto& batch:batches_) queueWorldChanges(renderer,batch,true);
        cancel();
    }
    void select(TicketDestination destination,std::optional<Point> point,bool ocean) {
        if (ocean && request_ && request_->ocean && request_->target.region==destination.region)
            request_->point=point;
        else {
            cancel();
            request_=Request{destination,point,ocean,++revision_,Clock::now()};
        }
    }
    void draw() const {
        if (!manual() || Clock::now()-request_->started<std::chrono::milliseconds(400)) return;
        auto* dl=ImGui::GetForegroundDrawList();
        const auto size=ImGui::GetIO().DisplaySize;
        const auto phase=survey_ ? survey_->phase() : town::Survey::Phase::Coast;
        const char* message=landing_ || incoming_.valid() || phase==town::Survey::Phase::Ready ? "Arriving    Esc cancel" :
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

    // Only the immutable layout is prefetched. Starting the independent
    // worker queues and the new save session waits for an actual journey.
    template<class Launcher>
    std::unique_ptr<Game> poll(Game& game,Camera& camera,bool playing,const OceanTravel& ocean,
              RegionCache& regions,const Launcher& start,const views::View& view,TicketMenu& tickets,float scale) {
        collectCancelled();
        if (!request_) return {};
        const auto& r=*request_;
        const auto frame=town::planet(game.seed)[r.target.region];
        if (!landing_ && !incoming_.valid()) {
            if (!regions.find(frame)) {
                survey_=regions.prefetch(frame,nullptr,true);
                return {};
            }
            working_=r.revision;
            incoming_=start(frame,view,true,r.target.airport,r.point);
            return {};
        }
        if (!landing_) {
            if (working_!=r.revision || incoming_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return {};
            landing_=incoming_.get();
        }
        if (!prepareArrival(r,scale)) return {};
        auto next=std::move(landing_);
        auto pose=camera;
        pose.ground=&next->world.island();
        pose.travelHalf=next->world.plan().bounds().half()+50000.;
        next->play.inheritInventory(game.play);
        next->play.inheritCameraModes(game.play);
        if (r.ocean) {
            if (!ocean.trip || ocean.trip->region!=frame.id) return {};
            if (playing) next->play.crossOcean(game.play,ocean.shift);
            ocean.arrive(pose);
        } else if (r.point) {
            if (playing && (game.play.flying() || game.play.boating())) {
                const auto p=game.play.travelPosition();
                next->play.crossOcean(game.play,{r.point->x-p.x,0.,r.point->y-p.z});
            }
            next->teleport(*r.point,pose,!playing);
        }
        else if (!next->arrive(r.target.airport ? r.target.station : next->mainStation(),pose,r.target.airport)) {
            tickets.unavailable();
            cancel();
            return {};
        }
        if (game.save) game.save->flush();
        game.missions.quit();
        camera=pose;
        std::printf("Destination %u prepared while live in %.2f s\n",frame.id+1,
                    std::chrono::duration<double>(Clock::now()-r.started).count());
        return next;
    }
};
