#include "play.hpp"
#include "anim/mount.hpp"

void Play::walkers(std::vector<int>& variants, std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints,
                   bool indoors) const {
    if (!people_) return;
    if (crowd_) crowd_->draws(variants, feet, joints);
    patrols_.people(variants,feet,joints);
    if (indoors) residents_.draws(variants,feet,joints);
    std::vector<traffic::Traffic::Seat> seats;
    traffic_.seats(world_.alpha(), seats,true);
    for (const auto& seat : seats) {
        if (glm::distance(seat.frame.origin, glm::dvec3(focus_)) > kDriversShown) continue;
        if (gen::isBike(seat.model)) {
            const int variant=People::rider(seat.id);
            variants.push_back(variant);
            feet.push_back(seat.frame.at());
            anim::mount::draw(people_->rig(variant),people_->look(variant).build,seat.model,
                              seat.frame.body,1.f,0.f,seat.steer,joints);
            continue;
        }
        const int variant = seat.variant >= 0 ? seat.variant : driverLook(seat.id);
        variants.push_back(variant);
        atWheel(seat.model, seat.steer, variant, seat.frame, feet.emplace_back(), joints);
    }
    if (jacked_>=0 && board_ && gen::isBike(cars_.drivenModel())) {
        const auto& car=*cars_.driven();
        const SeatFrame frame(car,world_.alpha());
        const auto driver=board_->driver();
        const float shove=driver ? glm::smoothstep(.15f,1.f,1.f-driver->phase) : 0.f;
        variants.push_back(jacked_);
        feet.push_back(frame.at());
        anim::mount::draw(people_->rig(jacked_),people_->look(jacked_).build,car.spec().model,
                          frame.body,1.f,shove,car.steering(),joints);
    } else if (jackedAnim_) {
        const auto driver = board_->driver();
        if (!driver) {
            const auto& car = *cars_.driven();
            variants.push_back(jacked_);
            atWheel(cars_.drivenModel(), car.steering(), jacked_, SeatFrame(car,world_.alpha()), feet.emplace_back(), joints);
            return;
        }
        std::vector<glm::mat4> pose;
        jackedAnim_->skin(0.0f, pose);
        variants.push_back(jacked_);
        inCar(SeatFrame(*cars_.driven(),world_.alpha()), *driver, pose, feet.emplace_back(), joints);
    }
}

void Play::vehicles(std::vector<VehicleDraw>& out) const {
    const std::size_t start = out.size();
    cars_.draws(world_.alpha(), out);
    if (driving() && carCam_.view == CarCamera::View::FirstPerson)
        out[start + std::size_t(cars_.drivingIndex())].cockpit = true;
    if (driving() && gen::isBike(cars_.drivenModel()))
        out[start + std::size_t(cars_.drivingIndex())].rider = true;
    if (board_) out[start + std::size_t(cars_.drivingIndex())].doors[0] = board_->door();
    if (const auto* assault = carAssault()) out[start + std::size_t(cars_.drivingIndex())].doors[0] = assault->door;
    patrols_.vehicles(out);
    const auto first=out.size();
    traffic_.draws(world_.alpha(), out);
    if (people_) for (auto i=first;i<out.size();++i)
        if (out[i].rider && glm::distance(out[i].origin,glm::dvec3(focus_))<=kDriversShown) out[i].rider=false;
}
