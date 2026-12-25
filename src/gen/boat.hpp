                                                                      
#pragma once

#include <cstdint>
#include <glm/glm.hpp>

class MeshBuilder;

namespace gen {
enum class BoatKind { Freighter, Motor, Sail };

inline constexpr glm::vec3 kMotorWheel{0.0f, 1.35f, -0.12f};
inline constexpr float kMotorWheelRadius = 0.13f;

struct BoatSize { float length, beam, draft, deck; };
BoatSize boatSize(BoatKind kind);
void addBoat(MeshBuilder& mesh, BoatKind kind, std::uint64_t seed, int lod, bool detailed = false);

}                  
