#pragma once

void Watershed::indexValley(glm::dvec2 a,glm::dvec2 b,double width) {
    constexpr double radius=4400.;
    const auto d=b-a;
    const auto low=bucket(glm::min(a,b)-width-radius),high=bucket(glm::max(a,b)+width+radius);
    const double length2=std::max(1.e-9,glm::dot(d,d));
    for (int z=low.y;z<=high.y;++z) for (int x=low.x;x<=high.x;++x) {
        const auto q=glm::dvec2(x,z)*kLookupPitch-a;
        const double t=std::clamp(glm::dot(q,d)/length2,0.,1.);
        const auto r=q-d*t;
        if (glm::dot(r,r)>=(radius+width)*(radius+width)) continue;
        auto& cell=index_[grid::pack(x,z)];
        const float influence=float(1.-glm::smoothstep(530.,radius,glm::length(r)-width));
        cell.valley=std::max(cell.valley,influence);
    }
}

void Watershed::clearBasins() {
    for (auto& entry:index_) entry.second.valley=0.f;
    std::erase_if(index_,[](const auto& entry){return entry.second.reaches.empty();});
}

void Watershed::protectBasin(glm::dvec2 centre,double radius) {
    indexValley(centre,centre,radius);
}

// Rebuilding the channel lookup with the woodland streams must not
// undo land reservations made when the roads were surveyed.
void Watershed::retainBasins(const Watershed& old) {
    if (&old==this) return;
    // The survey can deliberately have no reservations at all. Taking
    // a maximum here would reinstate the initial river reservations.
    clearBasins();
    for (const auto& [key,cell]:old.index_)
        if (cell.valley>0.f) index_[key].valley=cell.valley;
}

double Watershed::valleyGrade(glm::dvec2 p,double original,double inland) const {
    const double low=std::max(original,kCoastalClearance);
    if (index_.empty() || inland<=low) return inland;
    const auto cell=bucket(p);
    const auto q=p/kLookupPitch-glm::dvec2(cell);
    const auto value=[&](int x,int z) {
        const auto it=index_.find(grid::pack(cell.x+x,cell.y+z));
        return it==index_.end()?0.:double(it->second.valley);
    };
    const double weight=glm::mix(glm::mix(value(0,0),value(1,0),q.x),
                                glm::mix(value(0,1),value(1,1),q.x),q.y);
    return glm::mix(inland,low,.996*weight);
}
