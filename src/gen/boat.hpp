                                                                      
#pragma once

#include <cstdint>

class MeshBuilder;

namespace gen {
enum class BoatKind { Freighter, Motor, Sail };

struct BoatSize { float length, beam, draft, deck; };
BoatSize boatSize(BoatKind kind);
void addBoat(MeshBuilder& mesh, BoatKind kind, std::uint64_t seed, int lod);

}                  
