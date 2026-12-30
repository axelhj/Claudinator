#pragma once

#include <cstdint>

namespace gen {
// An emissive fixture can also light a short stretch of the entry walk.
// Only this tag on lamp material opts in, so signs and vehicle lights
// remain independent of the static street lighting budget.
inline constexpr std::uint32_t kEntryLight=0x454E5452u;
}
