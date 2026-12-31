#pragma once

#include "people.hpp"
#include "play_state.hpp"
#include "seat_frame.hpp"

namespace boarding { struct Person; }

namespace driver {
void place(const SeatFrame& frame,const boarding::Person& person,const std::vector<glm::mat4>& pose,
           glm::dvec3& feet,std::vector<glm::mat4>& joints);
void gripWheel(std::vector<glm::mat4>& nodes,const glm::mat4& wheel,float radius);
const play_state::SittingPose& sitting(const People& people,int variant,
                                     std::vector<play_state::SittingPose>& cache);
void draw(const People& people,int variant,const play_state::SittingPose& pose,
          gen::Model model,float steer,const SeatFrame& frame,
          glm::dvec3& feet,std::vector<glm::mat4>& joints);
}
