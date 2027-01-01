#include "sounds.hpp"

#include "audio/ambience.hpp"
#include "audio/babble.hpp"
#include "audio/effects.hpp"
#include "audio/jet_mix.hpp"
#include "audio/flight_warning.hpp"
#include "game.hpp"

#include <algorithm>

namespace {

audio::Engine::Layout engineLayout(const gen::CarSpec& spec) {
    const auto model=spec.model;
    using Layout = audio::Engine::Layout;
    if (model == gen::Model::GolfCart) return Layout::ElectricCart;
    if (model == gen::Model::GoKart) return Layout::KartSingle;
    if (model == gen::Model::SuperBike) return Layout::SportFour;
    if (model == gen::Model::CafeBike) return spec.maxRpm>=12000.f ? Layout::CafeSportTwin : Layout::CafeTwin;
    if (model == gen::Model::CruiserBike) return Layout::CruiserTwin;
    return gen::isSaetta(model) || gen::isFormula(model) ? Layout::V8 : Layout::Four;
}

template <class T>
T* as(audio::Mixer& m, int id) {
    return static_cast<T*>(m.source(id));
}

}              

void Sounds::update(Game& game, bool playing, const Camera& camera, float dt, bool night, float rain, bool active, audio::Mixer& m) {
    motion_={};
    stepWeight_=-1.f;
    if (&game != game_) {
        m.stopAll();
        *this = Sounds();
        game_ = &game;
        shots_ = game.play.shotsFired();
        arrivals_.reset(m,game.play.detonations().size(),game.seed);
    }
    m.setListener({camera.precisePosition(), camera.right()});
    arrivals_.update(m,game.play.detonations(),dt,active);
    std::vector<glm::vec3> knocks = game.play.takeKnocks();
    const auto hostileShots = game.play.takeHostileShots();
    const auto glass=game.play.takeGlassBreaks();

    std::uint64_t voiceSeed = 0;
    float pitch = 0.0f;
    const int who = playing && game.givers.voice(voiceSeed, pitch) ? game.givers.talking() : -1;
    if (who != talker_) {
        m.stop(babble_);
        babble_ = who >= 0 ? m.play(std::make_unique<audio::Babble>(voiceSeed, pitch), 1.0f) : 0;
        talker_ = who;
    }
    const Play& play = game.play;
    if (!playing || !play.spawned()) {
        quiet(m);
        return;
    }
    play.shots().read(shots_,[&](const auto& shot) {
        const auto& [id,at,hatch]=shot;
        if (hatch)
            m.play(std::make_unique<audio::BombHatch>(seed()),audio::BombHatch::kPlaybackGain);
        else if (weapons::spec(id).melee()) m.play(std::make_unique<audio::Knock>(seed()), at, .5f, 12.0f);
        else if (id == weapons::Id::Flame) m.play(std::make_unique<audio::FlameJet>(seed()), at, .8f, 85.0f);
        else m.play(std::make_unique<audio::Gunshot>(seed(), weapons::spec(id).soundPitch), at, 1.0f, 600.0f);
    });
    for (auto at:game.battle.gunfire())
        if (glm::distance(at,camera.precisePosition())<600.)
            m.play(std::make_unique<audio::Gunshot>(seed(),.82f),at,1.f,600.f);
    for (const auto& shot : hostileShots)
        m.play(std::make_unique<audio::Gunshot>(seed(), weapons::spec(shot.id).soundPitch), shot.at, .9f, 600.0f);
    for (const auto at : glass)
        m.play(std::make_unique<audio::GlassBreak>(seed()),at,1.24f,155.f,7.f);
    for (const glm::vec3 at : knocks) m.play(std::make_unique<audio::Knock>(seed()), at, 1.0f, 120.0f);

    car(play, m);
    pilotEngine(play, m);
    flightInstruments(play,game.world.island(),active ? dt : 0.f,m);
    nearbyJet(game, m);
    std::vector<traffic::Obstacle> cars;
    play.traffic().obstacles(cars);
    traffic(play, cars, camera.pos, m);
    if (const phys::Vehicle* v = play.car()) {
        const glm::vec3 vel = v->velocity(), p = v->position();
        cars.push_back({{p.x, p.z}, {0.0f, 1.0f}, {vel.x, vel.z}, 2.0f, 1.0f, p.y});
    }
    crashes(cars, dt, m);
    steps(play, m);
    trains(play, camera.pos, m);
    motion_.signals=play.pursuitSounds();
    patrol_.update(m,motion_.signals);
    ambience(game, camera.pos, night, rain, m);
}

void Sounds::ambience(const Game& game, glm::vec3 at, bool night, float rain, audio::Mixer& m) {
    if (!m.playing(ambience_[0])) {
        ambience_ = {m.play(std::make_unique<audio::Wind>(seed())), m.play(std::make_unique<audio::Surf>(seed())),
                     m.play(std::make_unique<audio::Birds>(seed())), m.play(std::make_unique<audio::Hum>(seed())),
                     m.play(std::make_unique<audio::Rain>(game.seed))};
    }
    if (auto* birds = as<audio::Birds>(m, ambience_[2])) birds->setNight(night);
    const audio::AmbienceLevels l = audio::ambienceLevels(game.world.plan(), at);
    const auto* aircraft = game.play.plane();
    const float speedKph = aircraft ? glm::length(aircraft->velocity()) * 3.6f : 0.0f;
    const float turbulence = glm::smoothstep(1000.0f, 1250.0f, speedKph);
    const float levels[] = {l.wind * (1.0f + 2.5f * turbulence), l.surf,
                            l.birds * (1.f - .92f * rain), l.hum, rain};
    static_assert(std::size(levels) == std::tuple_size_v<decltype(ambience_)>);
    for (std::size_t k = 0; k < ambience_.size(); ++k)
        if (auto* a = static_cast<audio::Ambient*>(m.source(ambience_[k]))) a->set(levels[k]);
}

void Sounds::quiet(audio::Mixer& m) {
    patrol_.update(m,{});
    pilotJet_.stop(m);
    outsideJet_.stop(m);
    for (int* id : {&engine_, &squeal_, &pilotEngine_, &warning_, &heliInlet_, &train_, &traffic_[0].voice, &traffic_[1].voice}) m.stop(*id), *id = 0;
    for (int& id : ambience_) m.stop(id), id = 0;
    last_.clear();
    footfalls_ = -1;
}

void Sounds::car(const Play& play, audio::Mixer& m) {
    const phys::Vehicle* v = play.car();
    if (!v) {
        m.stop(engine_), m.stop(squeal_);
        engine_ = squeal_ = 0;
        return;
    }
    const glm::mat4 b = v->body(1.0f);
    const bool midEngine=gen::isSaetta(v->spec().model) || gen::isFormula(v->spec().model);
    const float offset=(gen::isBike(v->spec().model) || gen::isCart(v->spec().model)) ? 0.f : midEngine ? -1.1f : 1.5f;
    const glm::vec3 motor=v->position()+glm::vec3(b[2])*offset+glm::vec3(0,.6f,0);
    if (!m.playing(engine_)) engine_ = m.play(std::make_unique<audio::Engine>(seed()), motor, 0.9f, 250.0f);
    if (!m.playing(squeal_)) squeal_ = m.play(std::make_unique<audio::Squeal>(seed()), v->position(), 0.9f, 250.0f);
    m.move(engine_, motor);
    m.move(squeal_, v->position());
    const float rpm=v->spec().model==gen::Model::GolfCart ?
        std::abs(v->forwardSpeed())*(v->spec().maxRpm*3.6f/32.f) : v->rpm();
    const float gain=v->pushingBike() ? 0.f : .9f;
    m.setGain(engine_,gain);
    motion_={replay::Motion::Source::Car,motor,gain,250.f,rpm,v->load(),0.f,0.f,engineLayout(v->spec()),v->gear()};
    as<audio::Engine>(m, engine_)->set(rpm,motion_.load,motion_.layout,motion_.gear);
                                                            
    const glm::vec2 vel(v->velocity().x, v->velocity().z), fwd = glm::normalize(glm::vec2(b[2].x, b[2].z) + glm::vec2(0.0f, 1e-6f));
    const float across = glm::length(vel - fwd * glm::dot(vel, fwd));
    motion_.slip=v->wheelsOnGround() >= 2 ? std::clamp((across - 2.5f) / 6.0f, 0.0f, 1.0f) : 0.0f;
    if (v->burningOut()) motion_.slip=std::max(motion_.slip,.78f*glm::smoothstep(2.f,9.f,v->rearWheelspin()));
    as<audio::Squeal>(m, squeal_)->set(motion_.slip);
}

void Sounds::nearbyJet(const Game& game, audio::Mixer& m) {
    const auto listener = m.listener().pos;
    auto at = game.battle.jetPosition();
    if (at && glm::distance(*at,listener) >= audio::JetMix::reach) at.reset();
    bool fighter = true;
    float throttle = .66f; // Battle publishes positions for fixed-speed sorties.
    const double limit = at ? glm::distance(*at,listener) : audio::JetMix::reach;
    if (const auto* aircraft = game.play.runningJet(listener,limit)) {
        at = aircraft->worldPoint(aircraft->spec().hullCentre);
        fighter = aircraft->craft() == gen::Craft::Fighter;
        throttle = aircraft->throttle();
    }
    if (!at) return outsideJet_.stop(m);
    if (!outsideJet_.running(m,fighter))
        outsideJet_.start(m,rng::hash(game.seed,0xF11B),*at,fighter);
    outsideJet_.follow(m,*at,throttle);
}

void Sounds::flightInstruments(const Play& play,const terrain::Island& land,float dt,audio::Mixer& m) {
    const auto* a=play.plane();
    if (!a || a->crashed() || gen::propPlane(a->craft())) {
        for (auto* id:{&warning_,&heliInlet_}) if (*id) m.stop(*id),*id=0;
        nextAlert_=0;
        return;
    }
    if (a->heli() && play.cameraInCabin()) {
        if (!m.playing(heliInlet_))
            heliInlet_=m.play(std::make_unique<audio::Turbine>(seed()),1.f);
        auto* turbine=as<audio::Turbine>(m,heliInlet_);
        turbine->set(a->throttle()*(.65f+.35f*a->power()));
        m.setGain(heliInlet_,1.55f*a->throttle());
    } else if (heliInlet_) m.stop(heliInlet_),heliInlet_=0;
    nextAlert_-=dt;
    if (dt<=0.f || (nextAlert_>0.f && !a->onGround())) return;
    nextAlert_=.1f;
    const auto frame=glm::mat3(a->body(1.f));
    const auto v=a->velocity();
    const audio::FlightState state{a->precisePosition(),v,glm::transpose(frame)*v,
        a->spec().vTakeoff,a->throttle(),frame[1].y,a->heli(),a->onGround(),a->gear()>.95f};
    const auto alert=audio::flightAlert(state,[&](glm::dvec2 p){
        return std::max({land.ground(p),0.,land.inlandWaterLevel(p).value_or(0.)});
    });
    if (!m.playing(warning_)) {
        if (alert==audio::Alert::Clear) return;
        warning_=m.playHeadset(std::make_unique<audio::FlightWarning>());
    }
    as<audio::FlightWarning>(m,warning_)->set(alert);
}

void Sounds::pilotEngine(const Play& play, audio::Mixer& m) {
    glm::dvec3 at(0.0);
    float rpm = 0.0f, load = 0.0f, range = 300.0f, gain = 0.76f;
    const auto* aircraft = play.plane();
    if (aircraft && aircraft->crashed()) aircraft = nullptr;
    if (aircraft && gen::jet(aircraft->craft())) {
        if (pilotEngine_) m.stop(pilotEngine_), pilotEngine_ = 0;
        at = aircraft->worldPoint(aircraft->spec().hullCentre);
        const bool fighter=aircraft->craft()==gen::Craft::Fighter;
        motion_.source=fighter ? replay::Motion::Source::Fighter : replay::Motion::Source::Jet;
        motion_.at=at;
        motion_.load=aircraft->throttle();
        if (!pilotJet_.running(m,fighter)) pilotJet_.start(m,seed(),at,fighter);
        pilotJet_.follow(m,at,aircraft->throttle(),glm::length(aircraft->velocity()) * 3.6f,play.cameraInCabin());
        return;
    }
    pilotJet_.stop(m);
    if (aircraft) {
        const float throttle = aircraft->throttle();
        const auto& spec = aircraft->spec();
        const glm::vec3 source = aircraft->heli() ? spec.prop : spec.hullCentre;
        at = aircraft->worldPoint(source);
        rpm = aircraft->heli() ? 780.0f * throttle : 650.0f + 2150.0f * throttle;
        load = std::max(std::abs(aircraft->power()), throttle * 0.65f);
        range = aircraft->heli() ? 440.0f : 650.0f;
        gain = 1.2f + 0.65f * throttle;
    } else if (const auto* boat = play.boat(); boat && gen::powered(boat->kind())) {
        at = boat->precisePosition() - glm::dvec3(boat->forward()) * 2.8;
        load = std::abs(boat->motorThrottle());
        const float speed = std::abs(glm::dot(boat->velocity(), boat->forward()));
        rpm = 700.0f + load * (2800.0f + 1000.0f * std::min(speed / 12.0f, 1.0f));
    }
    if (rpm < 100.0f) {
        m.stop(pilotEngine_);
        pilotEngine_ = 0;
        return;
    }
    motion_={replay::Motion::Source::Motor,at,gain,range,rpm,load};
    if (!m.playing(pilotEngine_)) pilotEngine_ = m.play(std::make_unique<audio::Engine>(seed()), at, gain, range);
    m.move(pilotEngine_, at);
    m.setGain(pilotEngine_, gain);
    if (auto* engine = as<audio::Engine>(m, pilotEngine_)) engine->set(rpm, load);
}

void Sounds::traffic(const Play& play, const std::vector<traffic::Obstacle>& cars, glm::vec3 near, audio::Mixer& m) {
    constexpr float kHear = 70.0f;
    std::vector<bool> taken(cars.size(), false);
    const auto nearestTo = [&](glm::vec2 p, float within) {
        int best = -1;
        for (std::size_t i = 0; i < cars.size(); ++i)
            if (!taken[i] && glm::distance(cars[i].pos, p) < within && glm::distance(cars[i].pos, glm::vec2(near.x, near.z)) < kHear &&
                (best < 0 || glm::distance(cars[i].pos, p) < glm::distance(cars[std::size_t(best)].pos, p)))
                best = int(i);
        return best;
    };
    for (Slot& s : traffic_) {
        int i = nearestTo(s.at, 5.0f);                                                   
        if (i < 0) i = nearestTo({near.x, near.z}, kHear);                              
        if (i < 0) {
            m.stop(s.voice), s = Slot();
            continue;
        }
        taken[std::size_t(i)] = true;
        const traffic::Obstacle& c = cars[std::size_t(i)];
        const glm::vec3 at(c.pos.x, c.y + 0.6f, c.pos.y);
        if (!m.playing(s.voice)) s.voice = m.play(std::make_unique<audio::Engine>(seed()), at, 0.55f, kHear * 1.3f);
        m.move(s.voice, at);
        const auto& vehicle = play.traffic().vehicle(i);
        m.setGain(s.voice,vehicle.pushingBike() ? 0.f : .55f);
        as<audio::Engine>(m, s.voice)->set(vehicle.rpm(), vehicle.load(), engineLayout(vehicle.spec()), vehicle.gear());
        s.at = c.pos;
    }
}

                                                                           
void Sounds::trains(const Play& play, glm::vec3 near, audio::Mixer& m) {
    constexpr float kHear = 300.0f;
    float best = kHear, speed = 0.0f;
    glm::vec3 at(0.0f);
    for (const Trains::Train& t : play.trains().trains()) {
        if (glm::distance(glm::vec3(play.trains().car(t, 0).pos), near) > kHear + float(Trains::kLength)) continue;
        for (int c = 0; c < t.cars(); ++c) {
            const glm::vec3 p = glm::vec3(play.trains().car(t, c).pos) + glm::vec3(0.0f, 1.0f, 0.0f);
            if (const float d = glm::distance(p, near); d < best) best = d, at = p, speed = float(t.speed);
        }
    }
    if (best >= kHear) {
        m.stop(train_), train_ = 0;
        return;
    }
    if (!m.playing(train_)) train_ = m.play(std::make_unique<audio::Rumble>(seed()), at, 0.5f, kHear);
    m.move(train_, at);
    as<audio::Rumble>(m, train_)->set(speed);
    if (play.riding()) motion_={replay::Motion::Source::Rail,at,.5f,kHear,0.f,0.f,speed};
}

void Sounds::crashes(const std::vector<traffic::Obstacle>& cars, float dt, audio::Mixer& m) {
    sinceThump_ += dt;
    for (const traffic::Obstacle& c : cars) {
        const traffic::Obstacle* before = nullptr;
        for (const traffic::Obstacle& o : last_)
            if (glm::distance(o.pos, c.pos) < glm::length(o.vel) * dt + 1.5f && (!before || glm::distance(o.pos, c.pos) < glm::distance(before->pos, c.pos)))
                before = &o;
        if (!before) continue;
        const float jump = glm::length(c.vel - before->vel);
        if (jump > 3.5f && sinceThump_ > 0.15f) {
            m.play(std::make_unique<audio::Thump>(seed(), (jump - 3.5f) / 12.0f), {c.pos.x, c.y + 0.5f, c.pos.y}, 1.0f, 250.0f);
            sinceThump_ = 0.0f;
        }
    }
    last_ = cars;
}

void Sounds::steps(const Play& play, audio::Mixer& m) {
    const anim::Animator* a = play.animator();
    if (!a || play.driving() || play.down()) {
        footfalls_ = -1;
        return;
    }
    const int n = a->footfalls();
    const bool fell = footfalls_ >= 0 && n != footfalls_ && play.onGround();
    footfalls_ = n;
    if (!fell) return;
    const float weight = a->state() == anim::Loco::Land ? 1.5f : a->runWeight();
    stepWeight_=weight;
    m.play(std::make_unique<audio::Step>(seed(), weight), play.focus(), 0.8f, 40.0f);
}
