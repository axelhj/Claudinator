#include "campaign.hpp"
#include "plan.hpp"

namespace battle {

CampaignState Campaign::checkpoint() const {
    CampaignState result;
    // A speculative relocation is not committed until its field is swapped in.
    result.nextSeed=nextSeed_-unsigned(next_.valid());
    for (const auto& ptr:fields_) {
        const auto& f=*ptr;
        auto& s=result.fronts.emplace_back();
        s.site=*f.site_;
        s.turn=f.view_.turn() ? f.view_.turn() : f.resumeTurn_;
        s.fraction=f.view_.turn() ? f.view_.fraction() : f.resumeFraction_;
        s.clock=f.clock_;
        s.delay=f.delay_;
        s.remaining=f.remaining_;
        s.retired=f.retired_ || f.view_.ended();
        s.losses=f.losses_;
        s.surveyed.assign(f.surveyed_.begin(),f.surveyed_.end());
        for (const auto& [id,d]:f.dugouts_) s.dugouts.push_back(d);
    }
    return result;
}

bool Campaign::restore(const town::Plan& plan,CampaignState state) {
    // Restore during world construction, before the first map or simulation request.
    if (state.fronts.size()!=fields_.size() || next_.valid()) return false;
    for (const auto& s:state.fronts) {
        const auto& o=s.site.opening;
        if (o.seed<1 || o.seed>=16384 || o.warmup<0 || o.warmup>100000 ||
            s.turn<0 || s.turn>100000 || s.fraction<0. || s.fraction>1. ||
            s.site.fields[0]==s.site.fields[1]) return false;
        for (auto i:s.site.fields)
            if (i<0 || std::size_t(i)>=plan.airfields().size() || !plan.airfields()[i].military) return false;
        for (auto loss:s.losses)
            if ((loss.key>>16)!=unsigned(o.seed) || loss.turn<1 || loss.turn>s.turn+1 ||
                sideOf(loss.key)<1 || sideOf(loss.key)>2 || groupOf(loss.key)==0) return false;
    }
    nextSeed_=state.nextSeed;
    sites_.clear();
    mapAt_.reset();
    miniAge_=1.f;
    for (std::size_t i=0;i<fields_.size();++i) {
        auto& s=state.fronts[i];
        fields_[i]=std::make_unique<Field>(plan,s.site,worker_.get(),s.delay);
        auto& f=*fields_[i];
        f.resumeTurn_=s.turn;
        f.resumeFraction_=s.fraction;
        f.clock_=s.clock;
        f.remaining_=s.remaining;
        f.losses_=std::move(s.losses);
        for (const auto& l:f.losses_) if (l.turn>s.turn) f.deferred_.push_back(l.key);
        f.surveyed_.insert(s.surveyed.begin(),s.surveyed.end());
        for (auto& d:s.dugouts) f.dugouts_[int(d.key&65535u)]=d;
        f.retired_=s.retired;
        if (!s.retired) sites_.push_back(s.site);
    }
    return true;
}

}
