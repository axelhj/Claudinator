#pragma once

#include "gen/windows.hpp"
#include "parcel.hpp"

namespace gen::parcel {

inline bool service(town::Outline outline,int face) {
    return outline.paired() && (face==2 || (outline.curved() && face>=3 && face<=5));
}

// Stockroom windows sit over a masonry plinth in the rear lane. The
// lower lintel on the wide street wing keeps the basement sign clear.
// Both the exterior and the indoor hole use the same reveal.
inline WindowSpec servicePane(town::Outline outline) {
    const bool wide=outline.shape==town::Profile::StreetWing && outline.tilt>=16;
    auto pane=defaultWindow(WindowKind::Casement);
    pane.sill=wide ? .935f : 1.06f;
    pane.height=wide ? 1.12f : 1.54f;
    pane.width=outline.tilt%3 ? 1.6f : 1.32f;
    pane.frame=.057f;
    pane.cols=outline.tilt%3 ? 3 : 2;
    pane.sillTrim=!wide && !outline.curved();
    pane.trimSurface={Material::Concrete,{.66f,.64f,.57f}};
    pane.frameSurface={Material::TrimPaint,{.146f,.192f,.171f}};
    if (outline.curved() && outline.shape==town::Profile::StreetWing) {
        pane.frameSurface={Material::TrimPaint,{.818f,.774f,.661f}};
        pane.rows=3;
    }
    pane.glassTint={.72f,.81f,.778f};
    return pane;
}

inline bool returnShop(town::Outline g,int side) {
    using town::Profile;
    if (g.shape==Profile::Triangle) return side==(g.tilt>=16 ? 1 : 2);
    if (g.shape==Profile::Skew) return side==(g.tilt<16 ? 1 : 3);
    return g.frontCut() && side==(g.tilt<16 ? 1 : 4);
}

} // namespace gen::parcel
