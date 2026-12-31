#include "fx/particles.hpp"
#include "fx/rubble_dust.hpp"
#include "fire.hpp"
#include "audio/effects.hpp"

#include <doctest.h>

using namespace fx;

TEST_CASE("particles: smoke rises, drifts and grows; fire is short; both end once the source stops") {
    Particles p(3);
    Source s;
    s.at = {10.0, 2.0, 10.0};
    s.smoke = 1.0f;
    for (int i = 0; i < 120; ++i) p.update({s}, {2.0f, 0.0f}, 1.0f / 60.0f);        
    const std::size_t smoke = p.all().size();
    CHECK(smoke == doctest::Approx(2.0 * Particles::kSmokeRate).epsilon(0.1));                       
    double y = 0.0, x = 0.0;
    float size = 0.0f;
    for (const Particle& q : p.all()) y += q.pos.y, x += q.pos.x, size = std::max(size, q.size);
    CHECK(y / double(smoke) > 3.0);           
    CHECK(x / double(smoke) > 10.3);                      
    CHECK(size > 1.2f);                       
    for (const Particle& q : p.all()) CHECK(q.kind == Kind::Smoke);

    s.fire = 1.0f;
    for (int i = 0; i < 60; ++i) p.update({s}, {2.0f, 0.0f}, 1.0f / 60.0f);
    int fire = 0;
    for (const Particle& q : p.all())
        if (q.kind == Kind::Fire) {
            ++fire;
            CHECK(q.life < 1.0f);
        }
    CHECK(fire > 20);
    CHECK(p.all().size() <= Particles::kMax);

    for (int i = 0; i < 7 * 60; ++i) p.update({}, {2.0f, 0.0f}, 1.0f / 60.0f);                    
    CHECK(p.all().empty());
}

TEST_CASE("particles: a vehicle still flashes when the particle pool is full") {
    Particles p(5);
    for (int i=0;i<32;++i) p.burst({0.,0.,0.});
    REQUIRE(p.all().size()==Particles::kMax);
    p.burst({100.,0.,0.});
    CHECK(p.all().size()==Particles::kMax);
    CHECK(std::count_if(p.all().begin(),p.all().end(),[](const auto& q){
        return q.pos.x>99. && q.kind==Kind::Fire;
    })>=45);
}

TEST_CASE("particles: an explosion is a flash, a fireball flung out and black smoke") {
    Particles p(5);
    p.burst({0.0, 1.0, 0.0});
    int fire = 0, smoke = 0;
    float big = 0.0f;
    for (const Particle& q : p.all()) {
        (q.kind == Kind::Fire ? fire : smoke)++;
        big = std::max(big, q.size);
        CHECK(q.vel.y > -0.1f);                                    
    }
    CHECK(fire >= 45);
    CHECK(smoke >= 30);
    CHECK(big > 5.0f);              
    for (int i = 0; i < 30; ++i) p.update({}, {}, 1.0f / 60.0f);
    double spread = 0.0;
    for (const Particle& q : p.all())
        if (q.kind == Kind::Fire) spread = std::max(spread, glm::length(q.pos - glm::dvec3(0.0, 1.0, 0.0)));
    CHECK(spread > 2.0);              
    for (int i = 0; i < 12 * 60; ++i) p.update({}, {}, 1.0f / 60.0f);
    CHECK(p.all().empty());
}

TEST_CASE("particles: the same seed and steps give the same particles; frame rate does not change the rate") {
    Source s;
    s.smoke = 0.5f, s.fire = 0.5f;
    Particles a(7), b(7), c(7);
    for (int i = 0; i < 60; ++i) a.update({s}, {}, 1.0f / 60.0f), b.update({s}, {}, 1.0f / 60.0f);
    for (int i = 0; i < 20; ++i) c.update({s}, {}, 1.0f / 20.0f);
    REQUIRE(a.all().size() == b.all().size());
    for (std::size_t i = 0; i < a.all().size(); ++i) CHECK(a.all()[i].pos == b.all()[i].pos);
    CHECK(std::abs(int(a.all().size()) - int(c.all().size())) <= 2);
}

TEST_CASE("flamethrower volumes overlap from muzzle to target and cool after release") {
    Particles p(13);
    p.flameJet({0.,0.,0.},{0,0,1},17.f);
    REQUIRE(p.all().size()>8);
    double end=0.;
    for (const auto& q : p.all()) {
        CHECK(q.kind==Kind::Jet);
        CHECK(q.pos.z-.5*q.size<end);
        end=q.pos.z+.5*q.size;
    }
    CHECK(end>16.);
    p.update({}, {},.12f);
    CHECK(p.all().back().vel.y>0);
    p.update({}, {},.4f);
    CHECK(p.all().empty());
}

TEST_CASE("dropped bomb front reaches 20 metres independently of wind and frame rate") {
    for (int frames:{10,30,60}) {
        Particles p(184);
        const glm::dvec3 origin{43000,50,-15000};
        p.burst(origin,true);
        for (int i=0;i<frames;++i) p.update({},{12.f,-15.f},.5f/frames);
        int count=0;
        for (auto& q:p.all()) if (q.kind==Kind::Blast) {
            ++count;
            const auto d=q.pos-origin;
            const auto reach=glm::length(glm::dvec2(d.x,d.z))+.5*q.size;
            CHECK(reach==doctest::Approx(20.).epsilon(.0001));
        }
        CHECK(count>=24);
        for (int i=0;i<30;++i) p.burst(origin,true);
        CHECK(p.all().size()<=Particles::kMax);
    }
}

TEST_CASE("showroom glass covers the pane, follows the impact and settles on the slab") {
    Particles p(123);
    const glm::dvec3 centre(1336.,8.1,-19115.);
    const glm::dvec3 right(.8,0.,.6), front(-.6,0.,.8);
    const auto hit=centre+right*2.-glm::dvec3(0,1.3,0);
    const auto impact=[&] { p.shatterPane(centre,right,{3.63f,2.1f},hit,glm::vec3(front*14.)); };
    impact();
    REQUIRE(p.all().size()>200);
    const auto sounds=p.takeGlassBreaks();
    REQUIRE(sounds.size()==1);
    CHECK(sounds.front()==hit);
    CHECK(p.takeGlassBreaks().empty());
    int edges=0,fast=0;
    double bottom=1e9,top=-1e9;
    for (const auto& q : p.all()) {
        CHECK(q.kind==Kind::Glass);
        if (std::abs(glm::dot(q.pos-centre,right))>3.) ++edges;
        if (glm::dot(glm::dvec3(q.vel),front)>5.) ++fast;
        bottom=std::min(bottom,q.pos.y);
        top=std::max(top,q.pos.y);
    }
    CHECK(edges>20);
    CHECK(fast>20);
    CHECK(top-bottom>3.9);
    for (int i=0;i<65;++i) p.update({}, {},1.f/60.f);
    REQUIRE_FALSE(p.all().empty());
    int settled=0;
    for (const auto& q : p.all()) {
        CHECK(q.pos.y>=6.);
        if (glm::length(q.vel)<.001f) ++settled;
    }
    CHECK(settled>20);
    for (int i=0;i<150;++i) p.update({}, {},1.f/60.f);
    CHECK(p.all().empty());
    for (int i=0;i<15;++i) impact();
    CHECK(p.all().size()<=Particles::kMax);
    p.clear();
    CHECK(p.takeGlassBreaks().empty());
}

TEST_CASE("showroom glass sound cracks sharply then trails off in smaller impacts") {
    audio::GlassBreak effect(987);
    std::vector<float> samples(audio::kRate*2);
    effect.render(samples.data(),int(samples.size()));
    const auto peak=[&](double start,double end) {
        float value=0.f;
        for (int i=int(start*audio::kRate);i<int(end*audio::kRate);++i)
            value=std::max(value,std::abs(samples[i]));
        return value;
    };
    CHECK(peak(0,2)<=1.f);
    CHECK(peak(0,.05)>.5f);
    CHECK(peak(.4,1.1)>.05f);
    CHECK(peak(1.4,2)==0.f);
    CHECK(effect.done());
}

TEST_CASE("solid impacts shed material fragments without blood or pane audio") {
    for (const auto finish:{Kind::Chip,Kind::Rubber,Kind::Spark,Kind::Splinter}) {
        Particles p(42);
        p.impact({0,1,0},{0,0,1},finish);
        CHECK(p.takeGlassBreaks().empty());
        REQUIRE_FALSE(p.all().empty());
        CHECK(std::any_of(p.all().begin(),p.all().end(),[&](auto& q){return q.kind==finish;}));
        for (const auto& bit:p.all()) {
            CHECK((bit.kind==finish || (finish==Kind::Spark && bit.kind==Kind::Chip)));
            CHECK(bit.vel.z<1.f);
        }
        p.update({},{},.51f);
        CHECK(p.all().empty());
    }
}

TEST_CASE("the golf cart is silent when stationary and the kart fires at idle") {
    using E=audio::Engine;
    const auto energy=[](E::Layout layout,float rpm) {
        E engine(42);
        engine.set(rpm,.5f,layout,1);
        std::vector<float> samples(audio::kRate/2);
        engine.render(samples.data(),int(samples.size()));
        float total=0;
        for (float v:samples) total+=v*v;
        return total/float(samples.size());
    };
    CHECK(energy(E::Layout::ElectricCart,1.f)==0.f);
    CHECK(energy(E::Layout::ElectricCart,3200.f)>.001f);
    CHECK(energy(E::Layout::KartSingle,1450.f)>.01f);
}

TEST_CASE("particles: high-rise wall sections and glass fall from the clipped bay without sampled vents") {
    fire::Building b{};
    b.origin={43000,37.,-31900};
    b.front={.6f,.8f};
    b.view.steel=true;
    b.levels.push_back({{{-23,-16},{23,16}},119,123});
    const fire::Breach hole{{10.f,121,16},119,123,6};
    const glm::dvec3 front(b.front.x,0,b.front.y),right(b.front.y,0,-b.front.x);
    Particles p(123);
    b.fragments(p,hole);
    CHECK(p.takeGlassBreaks().size()==1);
    int panels=0,glass=0;
    double lo=100.,hi=-100.;
    for (const auto& part:p.all()) {
        const auto d=part.pos-b.origin;
        CHECK(d.y>=119.);
        CHECK(d.y<=123.);
        CHECK(glm::dot(d,front)>16.);
        CHECK(glm::dot(glm::dvec3(part.vel),front)>0.);
        if (part.kind==Kind::Glass && part.size>.4f) ++glass;
        if (part.kind!=Kind::Slab) continue;
        ++panels;
        CHECK(part.size>1.3f);
        const double x=glm::dot(d,right);
        CHECK(std::abs(x-hole.hit.x)<hole.radius);
        lo=std::min(lo,x);
        hi=std::max(hi,x);
    }
    CHECK(hi-lo>8.);
    CHECK(panels>=4);
    CHECK(glass>=3);
    for (int i=0;i<180;++i) p.update({},{},1.f/60.f);
    REQUIRE_FALSE(p.all().empty());
    for (const auto& part:p.all()) {
        CHECK(part.pos.y<b.origin.y+90.);
        CHECK(part.pos.y>b.origin.y+50.);
        if (part.kind==Kind::Slab) --panels;
        if (part.kind==Kind::Glass && part.size>.4f) --glass;
    }
    CHECK(panels==0);
    CHECK(glass==0);
    for (int i=0;i<300;++i) {
        p.update({},{},1.f/60.f);
        for (const auto& part:p.all()) CHECK(part.pos.y>=b.origin.y);
    }
    REQUIRE_FALSE(p.all().empty());
    for (const auto& part:p.all()) {
        CHECK(part.kind==Kind::Dust);
        CHECK(part.pos.y<b.origin.y+4.);
    }
    for (int i=0;i<360;++i) p.update({},{},1.f/60.f);
    CHECK(p.all().empty());
}

TEST_CASE("particles: solid wall fragments survive a full fire budget without glass audio") {
    fire::Building b{};
    b.origin={-53,21.,-87};
    b.front={0,1};
    b.view.steel=b.view.industrial=true;
    b.levels.push_back({{{-16,-16},{16,16}},0,8});
    const fire::Breach hole{{16,4,0},0,8,4};
    Particles p(33);
    for (int i=0;i<32;++i) p.burst(b.origin);
    REQUIRE(p.all().size()==Particles::kMax);
    b.fragments(p,hole);
    CHECK(p.all().size()<=Particles::kMax);
    CHECK(p.takeGlassBreaks().empty());
    int pieces=0;
    for (const auto& part:p.all()) if (part.kind==Kind::Slab) {
        ++pieces;
        CHECK(part.vel.x>0.f);
        CHECK(part.pos.x>b.origin.x+16.);
    }
    CHECK(pieces>=2);
}

TEST_CASE("masonry dust travels along the ground in the wind and stays within the particle budget") {
    Particles p(41);
    const glm::dvec3 centre(11,14,12);
    for (int i=0;i<550;++i) p.dust(centre,{1,0,0},1.6f);
    CHECK(p.all().size()==Particles::kMax);
    for (int i=0;i<180;++i) p.update({},{2,0},1.f/60.f);
    double x=0;
    for (const auto& part:p.all()) {
        REQUIRE(part.kind==Kind::Dust);
        CHECK(part.pos.y>centre.y);
        CHECK(part.pos.y<centre.y+3.);
        CHECK(part.size>2.f);
        x+=part.pos.x-centre.x;
    }
    CHECK(x/p.all().size()>2.);
    p.update({},{2,0},6.f);
    CHECK(p.all().empty());
}

TEST_CASE("only a fresh collapse throws up house dust, with denser clouds for more storeys") {
    gen::Placement p;
    p.type=gen::BuildingType::Victorian;
    p.seed=42;
    p.lot={{-10,-9},{10,9}};
    p.footprint=gen::footprintOf(p.model());
    p.base=11.f;
    const glm::dvec3 at(0,12,0);
    fire::Scene scene;
    Particles particles;
    std::vector<Source> sources;
    for (int i=0;i<6;++i) scene.light(p,{},at,true);
    const auto dust=[&] {
        return std::count_if(particles.all().begin(),particles.all().end(),
                             [](const auto& q){return q.kind==Kind::Dust || q.kind==Kind::Sawdust;});
    };
    scene.update(.05,at,particles,sources);
    const auto roof=dust();
    CHECK(roof>10);
    particles.update({},{},.05f);
    CHECK(std::none_of(particles.all().begin(),particles.all().end(),rubble::broad));
    particles.clear();
    scene.update(.1,at,particles,sources);
    CHECK(dust()==0);
    scene.update(1.0,at,particles,sources);
    scene.update(.18,at,particles,sources);
    CHECK(dust()>roof);
    particles.clear();
    scene.update(20.,at,particles,sources);
    CHECK(dust()==0);
    auto house=fire::ignite(p,{},at,0.);
    house.view.stage=fire::Stage::Rubble;
    house.timber=false;
    house.view.floors=1;
    house.collapseDust(particles);
    const auto one=dust();
    particles.clear();
    house.view.floors=4;
    house.collapseDust(particles);
    CHECK(dust()>one);
    particles.update({},{},.05f);
    CHECK(std::any_of(particles.all().begin(),particles.all().end(),rubble::broad));
}

TEST_CASE("masonry dust from seven simultaneous floors covers the block and gradually settles") {
    Particles p(391);
    const glm::dvec3 centre(18721.,38.,-6951.);
    for (int i=0;i<7;++i) p.deckDust(centre,10.5f,9.f,7);
    for (int i=0;i<180;++i) p.update({},{},.05f);
    int covered=0;
    for (int z=-40;z<=40;z+=10) for (int x=-40;x<=40;x+=10) {
        const auto spot=centre+glm::dvec3(x,0,z);
        covered+=std::any_of(p.all().begin(),p.all().end(),[&](const Particle& q) {
            return rubble::broad(q) && glm::distance(q.pos,spot)<.425*q.size;
        });
    }
    CHECK(covered>=62);
    int billows=0;
    for (const auto& q:p.all()) if (rubble::broad(q)) {
        ++billows;
        const double top=q.pos.y-centre.y+std::min(.31*q.size,6.6);
        CHECK(top>5.);
        CHECK(top<10.5);
    }
    REQUIRE(billows==rubble::kLobes);
    p.update({},{},5.f);
    CHECK_FALSE(p.all().empty());
    p.update({},{},14.f);
    CHECK(p.all().empty());
}

TEST_CASE("masonry dust from heavy bombing has a fixed budget and consistent wind drift") {
    const auto crater=[](Particles& p,double offset) {
        for (int i=0;i<8;++i) {
            const glm::vec3 out(std::cos(i*.785398f),0,std::sin(i*.785398f));
            p.dust(glm::dvec3(offset,12,0)+glm::dvec3(out*14.f),out,2.f);
        }
    };
    Particles a(45),b(45);
    crater(a,0.);
    crater(b,0.);
    const auto initial=a.all().size();
    for (int i=0;i<120;++i) a.update({},{3,-1},1.f/30.f);
    for (int i=0;i<480;++i) b.update({},{3,-1},1.f/120.f);
    REQUIRE(a.all().size()==initial);
    REQUIRE(b.all().size()==initial);
    for (std::size_t i=0;i<initial;++i) if (rubble::broad(a.all()[i]))
        CHECK(glm::distance(a.all()[i].pos,b.all()[i].pos)<.002);
    for (int i=1;i<=12;++i) {
        crater(a,200.*i);
        a.update({},{},.016f);
    }
    CHECK(std::count_if(a.all().begin(),a.all().end(),rubble::broad)==rubble::kMaxBroad);
    CHECK(a.all().size()<=Particles::kMax);
}
