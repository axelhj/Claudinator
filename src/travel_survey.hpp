#pragma once

#include "options.hpp"
#include "ticket_menu.hpp"
#include "views.hpp"
#include "play.hpp"

inline std::optional<TicketDestination> scriptedTicket(const Options& opt,const town::Plan& plan,const Play& play,TicketMenu& tickets,bool& travelled) {
    if (play.atAirTicket()) {
        travelled=true;
        tickets.show(plan,true);
        if (opt.act=="travel-home") return tickets.key(SDLK_1+plan.frame().id);
        return tickets.key(plan.frame().desert() ? SDLK_1 : SDLK_8);
    }
    if (!play.atTicketMachine()) return {};
    travelled=true;
    return TicketDestination{(plan.frame().id+1)%town::kRegionCount,-1};
}

inline bool failedAirTrip(const Options& opt,const town::Plan& plan,const Play& play,bool travelled,unsigned origin) {
    if ((opt.act!="travel" && opt.act!="travel-home") || opt.view!="air-tickets") return false;
    const auto target=opt.act=="travel-home" ? origin : origin==town::kDesertRegion ? 0u : town::kDesertRegion;
    const bool success=travelled && TicketDestination{target,0,true,true}.local(plan.frame()) && play.atAirTicket();
    std::printf("Airport transfer %u -> %u, at destination kiosk %s\n",origin+1,plan.frame().id+1,success ? "yes" : "no");
    return !success;
}

namespace views {
class TravelSurvey {
    std::vector<const char*> names;
    std::size_t i=0;
public:
    explicit TravelSurvey(const Options& opt) {
        if (opt.play || opt.shot.empty()) return;
        if (opt.view=="stone-survey") names={"stone-quarter","stone-door","stone-corner","stone-roofs","stone-limestone","stone-shop"};
        if (opt.view=="hedge-survey") names={"hedge-low","hedge-high","hedge-wide"};
        if (opt.view=="iberian-survey") names={"iberian","iberian-court","iberian-hall","stone-quay","port-cranes"};
        if (opt.view=="island-survey") names={"archipelago","island-quay","island-marina","island-chain","island-pier","island-homestead","island-boathouse","island-cliffs"};
        if (opt.view=="apron-survey") names={"apron-fighter","apron-wing","apron-jet","apron-nose","apron-side","apron-wide"};
        if (opt.view=="formula-survey") names={"formula-red","formula-green","formula-blue","formula-seat"};
        if (opt.view=="bearing-survey") names={"bearing-joint","bearing-road"};
        if (opt.view=="greenway-motorway") names={"greenway-motorway","greenway-landing"};
        if (opt.view=="bank-join") names={"bank-join","bank-end"};
        if (opt.view=="greenway-tiles") names={"greenway-path","greenway-angle"};
        if (opt.view=="greenway-survey") names={"greenway-gap","greenway-canopy","greenway-ride","greenway-junction","greenway-parking","greenway-ponds"};
        if (opt.view=="abandoned-survey") names={"abandoned-hangar","abandoned-bay","abandoned-wing","abandoned-strip"};
        if (opt.view=="planted-survey") names={"planted-lobby","planted-office","planted-shop","planted-slope"};
        if (opt.view=="ridge-survey") names={"ridge-summit","ridge-viaduct","ridge-cut"};
        if (opt.view=="wood-shadows") names={"wood-near","wood-fade","wood-disc","wood-outer","wood-beyond"};
        if (opt.view=="wood-survey") names={"wood-floor","wood-detail","wood-crown","wood-flight","wood-range"};
        if (opt.view=="regional-survey") names={"local-regional","local-switch","local-level"};
        if (opt.view=="gun-survey") names={"gun-front","gun-alley","gun-steps","gun-shop"};
        if (opt.view=="parcel-survey") names={"district-triangle","district-skew","district-pentagon","district-alley","district-parcel","district-flatiron"};
        if (opt.view=="district-crossings") names={"district-overpass","district-underpass"};
        if (opt.view=="city-survey") names={"district-grid","district-heritage","district-slope","district-lake","district-corner","district-court"};
        if (opt.view=="express-survey") names={"express-street","express-hall","express-below"};
        if (opt.view=="strait-survey") names={"strait-channel","strait-deck","strait-south","strait-north"};
        if (opt.view=="lane-survey") names={"district-crook","district-wynd","district-pinch","district-seven"};
        if (opt.view=="valley-survey") names={"valley-road","valley-feeder","valley-bridge","valley-overlook"};
        if (opt.view=="join-survey") names={"join-bank","join-slope","join-skew","join-ramps","join-county","join-radial"};
        if (opt.view=="bridge-survey") names={"local-abutment","bridge-bank"};
        if (opt.view=="treeline-survey") names={"treeline-ridge","treeline-belt","treeline-horizon","summit-run","summit-road"};
        if (opt.view=="forest-transition") names={"forest-flight","forest-flight-middle","forest-flight-edge","forest-flight-far"};
        if (opt.view=="wood-panorama") names={"wood-north","wood-west","wood-east","wood-south"};
        if (opt.view=="forest-survey") names={"forest-flight","ridge-country","mountain-approach"};
        if (opt.view=="pool-survey") names={"pool-flight","pool-bank","pool-hollow","high-traverse","regional-city-street"};
        if (opt.view=="housing-survey")
            names={"apartments","apartment-roofs","apartment-entry","market-roofs","market-cross","market-street","square-walk","square-overview"};
        if (opt.view=="motoring-survey")
            names={"showroom","showroom-inside","showroom-classic","fuel","farm-entrance","villa-lawn"};
        if (opt.view=="port-survey")
            names={"port-yard","port-cargo","port-marina","port-cranes","costa-shore","coastal-range"};
        if (opt.view=="nature-survey")
            names={"lake-meadow","stream-bank","mountain-lake","lake-island","hill-pass","far-peaks"};
        if (opt.view=="district-survey")
            names={"costa-street","costa-plaza","costa-garden","costa-paseo","inland-city","megacity-street","regional-city-street"};
        if (opt.view=="transit-survey")
            names={"terminal","terminal-hall","air-tickets","airport-carts","hub-apron","airport-gate","local-station","local-platform","local-interchange"};
        if (opt.view=="evening-survey")
            names={"market-street","apartments","square-walk","terminal","local-platform","port-marina","lake-meadow"};
        if (opt.view=="dune-survey")
            names={"dunes","oasis","desert-village","desert-fort","desert-door","desert-banks","cactus"};
        if (opt.view=="waterfront-survey")
            names={"boardwalk-overview","boardwalk","boardwalk-pier","boardwalk-canal","boardwalk-dam"};
        if (opt.view=="desert-survey")
            names={"dunes","oasis","cactus","desert-village","desert-fort","desert-door","terminal","local-station"};
        if (opt.view=="travel-survey")
            names={"terminal","terminal-hall","air-tickets","local-station","local-crossing","local-interchange"};
    }
    bool active() const { return i<names.size(); }
    const View* current() const { return findView(names[i]); }
    bool next() { return active() && ++i<names.size(); }
    std::string filename(const std::string& path) const {
        return !active() || i==0 ? path : path.substr(0,path.rfind('.'))+"-"+names[i]+".png";
    }
};
}
