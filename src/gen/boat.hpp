                                                                      
#pragma once

#include <cstdint>
#include <glm/glm.hpp>

class MeshBuilder;

namespace gen {
enum class BoatKind { Freighter, Motor, Sail, Fishing, Transport, Rowboat };

inline bool powered(BoatKind k) {
    return k == BoatKind::Motor || k == BoatKind::Fishing || k == BoatKind::Transport;
}

inline glm::vec3 helm(BoatKind k) {
    if (k == BoatKind::Fishing) return {0, 1.33f, .32f};
    if (k == BoatKind::Transport) return {0, 1.49f, -3.2f};
    if (k == BoatKind::Rowboat) return {0, .45f, -.34f};
    return k == BoatKind::Motor ? glm::vec3(0, .985f, -.68f) : glm::vec3(0, .87f, -1.68f);
}

inline constexpr glm::vec3 kMotorWheel{0.0f, 1.35f, -0.12f};
inline constexpr float kMotorWheelRadius = 0.13f;

struct BoatSize { float length, beam, draft, deck; };
BoatSize boatSize(BoatKind kind);
void addBoat(MeshBuilder& mesh, BoatKind kind, std::uint64_t seed, int lod, bool detailed = false, bool crew = false);

}                  
