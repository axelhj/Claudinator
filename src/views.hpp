#pragma once
#include "camera.hpp"
#include "gen/cell.hpp"
#include "gen/field_mesh.hpp"
#include "lakes.hpp"
#include "plan.hpp"
#include "terrain.hpp"
#include "weapons.hpp"
#include <glm/glm.hpp>
#include <algorithm>
#include <string_view>
#include <vector>
namespace views {
struct View { const char* name; glm::vec3 pos, target; float fov = 60.0f; };
inline constexpr View kWarehouseSeam{"warehouse-seam", {2000.0f, 58.0f, 1700.0f}, {2150.0f, 6.0f, 1850.0f}, 60.0f};
constexpr View kViews[] = {{"waterfront-survey",{},{}},{"boardwalk",{},{}},{"boardwalk-overview",{},{}},{"boardwalk-pier",{},{}},{"boardwalk-canal",{},{}},{"boardwalk-dam",{},{}},{"desert-survey",{},{}},{"travel-survey",{},{}},{"terminal",{},{}},{"terminal-hall",{},{}},{"air-tickets",{},{}},{"desert-village",{},{}},{"desert-fort",{},{}},{"desert-door",{},{}},{"dunes",{},{}},{"oasis",{},{}},{"cactus",{},{}},{"local-station",{},{}},{"local-platform",{},{}},{"local-interchange",{},{}},{"local-crossing",{},{}},
    {"housing-survey",{},{}}, {"motoring-survey",{},{}}, {"port-survey",{},{}}, {"nature-survey",{},{}}, {"district-survey",{},{}}, {"transit-survey",{},{}}, {"evening-survey",{},{}}, {"dune-survey",{},{}},
    {"apartments",{},{},68.f}, {"apartment-roofs",{},{},54.f}, {"apartment-entry",{},{},69.f},
    {"market-street",{},{},68.f}, {"market-roofs",{},{},59.f}, {"market-cross",{},{},65.f}, {"square-overview",{},{},66.f}, {"square-walk",{},{},67.f}, {"battle-transport",{},{}}, {"battle-cover",{},{}}, {"battle-ladder",{},{}}, {"battle-dugout",{},{}}, {"battle-losses",{},{}},
    {"battle-horizon",{},{}}, {"battle-front",{},{}}, {"battle-after",{},{}}, {"battle-troops",{},{}}, {"battle-motor",{},{}},
    {"fire-dust-bay",{},{}}, {"fire-dust-floor",{},{}}, {"fire-dust-block",{},{}},
    {"fire-dust",{},{}}, {"fire-street",{},{}}, {"fire-wall",{},{}}, {"fire-deck",{},{}}, {"fire-highrise",{},{}}, {"fire-highrise-after",{},{}}, {"fire-napalm",{},{}}, {"fire-inside",{},{}},
    {"fire-glass",{},{}}, {"fire-bank",{},{}}, {"fire-steel",{},{}}, {"fire-shell",{},{}}, {"fire-crater",{},{}}, {"fire-bomb",{},{}}, {"fire-bomb-after",{},{}}, {"fire-before",{},{}}, {"fire-room",{},{}}, {"fire-rooms",{},{}}, {"fire-vent",{},{}}, {"fire-collapse",{},{}}, {"fire-rubble",{},{}}, {"fire-char",{},{}}, {"fire-office",{},{}},
    {"town-hall", {}, {}, 74.f}, {"warehouse-inside", {}, {}, 74.f}, {"workshop", {}, {}, 74.f}, {"remote-barracks", {}, {}, 58.f}, {"bunks", {}, {}, 76.f}, {"news-studio", {}, {}, 74.f},
    {"auto-front",{}, {},42.f}, {"auto-tail",{}, {},42.f}, {"auto-classic",{}, {},42.f},
    {"office-shared", {}, {}, 78.f}, {"office-open", {}, {}, 78.f}, {"lift-lobby", {}, {}, 78.f}, {"house-stairs",{-1612.f,1.7f,-823.f},{},70.f},
    {"corporate", {}, {}, 71.f}, {"lift-steel", {}, {}, 68.f}, {"tower-deck", {}, {}, 71.f}, {"port-city",{}, {},56.f}, {"port-marina",{}, {},60.f}, {"port-yard",{}, {},58.f}, {"port-cargo",{}, {},57.f}, {"port-cranes",{}, {},55.f}, {"port-terminal",{}, {},58.f},
    {"desert-banks",{}, {},60.f}, {"ocean-crossing",{}, {},65.f}, {"hub-crossing",{}, {},69.f}, {"hub-apron",{}, {},61.f}, {"far-peaks",{}, {},62.f}, {"mountain-lake",{}, {},62.f}, {"lake-island",{}, {},48.f}, {"woodland-stream",{}, {},60.f}, {"stream-bank",{}, {},54.f}, {"remote-field",{}, {},55.f}, {"lake-meadow",{}, {},59.f}, {"coastal-range",{}, {},60.f}, {"high-traverse",{}, {},55.f}, {"hill-pass",{}, {},53.f}, {"upland-pass",{}, {},48.f}, {"airport-gate",{}, {},63.f}, {"base-gate",{}, {},63.f}, {"runway-approach",{}, {},42.f}, {"distant-town",{}, {},55.f}, {"distant-airport",{}, {},55.f},
    {"hillside",{}, {},54.f}, {"hillside-road",{}, {},62.f}, {"hillside-far",{}, {},47.f},
    {"waterfront",{}, {},54.f}, {"fuel",{}, {},63.f}, {"sandwiches",{}, {},56.f}, {"airport-counter",{}, {},58.f}, {"airport-carts",{}, {},57.f}, {"showroom",{}, {},68.f}, {"showroom-inside",{}, {},79.f}, {"showroom-classic",{}, {},66.f}, {"showroom-fire",{}, {},79.f},
    {"villa-lawn",{}, {},65.f}, {"pool",{}, {},60.f}, {"patio",{}, {},62.f}, {"terrace",{}, {},60.f},
    {"costa-arena",{}, {},62.f}, {"costa-mall",{}, {},66.f}, {"costa-plaza",{}, {},65.f},
    {"costa-garden",{}, {},68.f}, {"costa-paseo",{}, {},66.f}, {"costa-avenue",{}, {},68.f},
    {"costa",{}, {},65.f}, {"costa-street",{}, {},70.f}, {"costa-wide",{}, {},64.f},
    {"costa-business",{}, {},56.f}, {"costa-capital",{}, {},56.f}, {"costa-village",{}, {},58.f}, {"costa-shore",{}, {},63.f},
    {"landmark-range",{}, {},27.f}, {"estate",{}, {},58.f}, {"grand-estate",{}, {},58.f}, {"grand-hall",{}, {},72.f}, {"landmark",{}, {},65.f},
    {"driveways",{-2547.f,9.f,-712.f},{-2562.f,.4f,-710.f},59.f}, {"farm-entrance",{-462.f,21.f,8591.f},{-471.9f,0.f,8578.8f},65.f},
    {"driveway-pavers",{-2026.f,5.6f,2595.f},{-2037.f,.7f,2589.f},57.f},
    {"front-walk",{}, {},63.f}, {"loading-yard",{}, {},63.f}, {"outer-suburb",{}, {},61.f},
    {"airport-city",{}, {},62.f}, {"inland-city",{}, {},62.f}, {"inland-suburb",{}, {},62.f},
    {"showcase-highways", {-1800.0f, 310.0f, 2150.0f}, {850.0f, 60.0f, -1600.0f}, 68.0f},
    {"showcase-farms", {-800.0f, 105.0f, 850.0f}, {290.0f, 44.0f, -560.0f}, 63.0f},
    {"showcase-industry", {-435.0f, 115.0f, 710.0f}, {130.0f, 48.0f, -470.0f}, 63.0f},
    {"showcase-shops", {0.0f, 1.7f, 0.0f}, {0.0f, 3.2f, -14.0f}},
    {"showcase-airports", {-200.0f, 175.0f, 530.0f}, {440.0f, 65.0f, -2650.0f}, 65.0f},
    {"dirt-ruts",{-62.16f,1.31f,737.29f},{-57.45f,.42f,739.48f},66.f}, {"dirt-clay",{-62.02f,1.31f,-635.46f},{-57.03f,.42f,-634.f},64.f}, {"crosstown",{}, {},58.f}, {"showcase-dirt", {-570.0f, 175.0f, 810.0f}, {240.0f, 45.0f, -560.0f}, 65.0f},
    {"mall", {1.8f, 2.7f, 12.f}, {-2.f, 3.2f, -4.f}, 83.f}, {"garage", {33.0f, 20.0f, 39.0f}, {0.0f, 5.0f, 0.0f}},
    {"garage-deck", {0.0f, 5.15f, 11.5f}, {2.5f, 4.4f, -10.0f}},
    {"parking", {20.0f, 19.0f, 25.0f}, {0.0f, 0.4f, -2.0f}},
    {"station-parking", {23.0f, 22.0f, 32.0f}, {0.0f, 0.4f, -2.0f}},
    {"docks", {178.0f, 104.0f, 205.0f}, {0.0f, 8.0f, -23.0f}},
    {"ships", {185.0f, 35.0f, 270.0f}, {-46.0f, 5.0f, 115.0f}},
    {"motorboat", {-19.0f, 2.4f, 80.0f}, {-22.1f, 0.9f, 92.0f}},
    {"sailboat", {17.0f, 2.4f, 80.0f}, {13.9f, 1.5f, 92.0f}},
    {"marina", {77.0f, 34.0f, 112.0f}, {0.0f, 2.0f, 16.0f}},
    {"continent", {0.0f, 74000.0f, 0.0f}, {0.0f, 0.0f, -100000.0f}},
    {"outer-coast", {38000.0f, 3500.0f, 4000.0f}, {0.0f, 800.0f, 0.0f}},
    {"megacity-wide", {7000.0f, 1050.0f, -11000.0f}, {0.0f, 30.0f, 0.0f}},
    {"megacity-parks-1km", {}, {}, 62.0f},
    {"megacity-parks-10km", {}, {}, 42.0f},
    {"megacity-parks-100km", {}, {}, 19.0f},
    {"megacity-parks-300km", {}, {}, 7.0f},
    {"megacity-parks-1000km", {}, {}, 2.5f},
    {"megacity-boundary", {0.0f, 1.65f, 0.0f}, {0.0f, 1.65f, -1.0f}},
    {"regional-city-street", {}, {}},
    {"megacity-street", {0.0f, 1.65f, 0.0f}, {0.0f, 1.65f, -1.0f}},
    {"megacity-skyline", {7200.0f, 550.0f, -6600.0f}, {4800.0f, 40.0f, -4400.0f}},                               
    {"megacity", {500.0f, 260.0f, -580.0f}, {0.0f, 30.0f, 0.0f}},                                   
    {"default", {-22.0f, 14.0f, 28.0f}, {0.0f, 4.0f, 0.0f}},
    {"closeup", {-8.0f, 3.0f, 16.0f}, {-4.0f, 0.5f, 6.0f}},                       
    {"materials", {0.0f, 2.5f, 30.0f}, {0.0f, 1.0f, 14.0f}},                                
    {"windows-close", {-17.0f, 2.5f, -27.0f}, {-17.0f, 3.0f, -34.0f}},                   
    {"windows-right", {17.0f, 3.5f, -24.0f}, {17.0f, 3.5f, -34.0f}},                      
    {"house-doorway", {-1612.0f, 1.7f, -823.0f}, {-1610.0f, 1.6f, -804.0f}},
    {"doorway", {0.0f, 1.6f, 0.0f}, {0.0f, 1.6f, -1.0f}},                            
    {"interior", {-28.0f, 7.0f, 9.0f}, {-37.0f, 7.5f, -1.0f}},                                  
    {"plants", {0.0f, 16.0f, -4.0f}, {0.0f, 3.0f, 44.0f}},                               
    {"plants-back", {-7.0f, 2.5f, 36.0f}, {-7.0f, 7.0f, 54.0f}},                    
    {"bushes", {0.0f, 1.5f, 18.0f}, {0.0f, 0.7f, 24.0f}},                 
    {"cars", {4.0f, 2.2f, -5.5f}, {-1.0f, 0.6f, -14.0f}},                              
    {"vans", {20.0f, 2.4f, -4.5f}, {13.0f, 0.8f, -14.0f}},                            
    {"car-rear", {-15.2f, 1.0f, -12.6f}, {-12.9f, 0.62f, -14.0f}},                                   
    {"sign", {-158.0f, 1.9f, -213.3f}, {-162.3f, 2.4f, -211.0f}},                               
    {"business-jet", {0.0f, 1.65f, 0.0f}, {0.0f, 1.9f, 0.0f}},                                   
    {"base-barracks", {32.0f, 15.0f, -55.0f}, {-16.0f, 3.5f, -9.0f}},                           
    {"base-equipment", {}, {}, 55.0f},
    {"airstrip", {-10207.0f, 70.0f, 5852.0f}, {-9989.0f, 8.0f, 6077.0f}},                                                
    {"airbase", {-19595.0f, 90.0f, 34848.0f}, {-19880.0f, 10.0f, 34337.0f}},                             
    {"hangar", {-9998.2f, 4.0f, 5972.2f}, {-10055.6f, 2.0f, 5939.2f}},                                                
    {"attack-heli", {}, {}}, {"pilot", {-21613.53f, 13.30f, 1826.41f}, {-21614.55f, 13.6f, 1822.51f}},
    {"news", {-218.0f, 9.0f, 287.0f}, {-240.0f, 14.0f, 251.7f}},                                                       
    {"newsroof", {-238.2f, 10.1f, 251.0f}, {-240.3f, 10.0f, 251.2f}},                                         
    {"railway", {-2040.0f, 25.0f, 1990.0f}, {-1979.0f, 2.0f, 1933.0f}},                                             
    {"railbridge", {-1790.0f, 12.0f, 2270.0f}, {-1676.0f, 40.0f, 2189.0f}},                            
    {"station", {-1993.0f, 4.0f, 1946.0f}, {-1950.0f, 1.0f, 1946.0f}},                                            
    {"people", {0.0f, 1.6f, 40.0f}, {0.0f, 1.2f, 46.0f}},                                   
    {"people-close", {-1.2f, 1.5f, 43.8f}, {-1.2f, 1.25f, 46.0f}},                               
    {"player-face", {0.0f, 1.66f, 45.0f}, {0.0f, 1.66f, 46.0f}},
    {"player-face-left", {-0.9f, 1.66f, 45.6f}, {0.0f, 1.66f, 46.0f}},
    {"player-face-right", {0.9f, 1.66f, 45.6f}, {0.0f, 1.66f, 46.0f}},
    {"people-face", {-1.2f, 1.66f, 45.0f}, {-1.2f, 1.6f, 46.0f}},                                   
    {"plants-close", {-4.0f, 2.0f, 20.0f}, {-14.0f, 4.5f, 34.0f}},
    {"facade", {14.0f, 7.0f, -1.0f}, {40.0f, 6.5f, -1.0f}},                              
    {"downtown", {10.0f, 3.0f, -66.0f}, {-60.0f, 45.0f, -400.0f}},
    {"suburb", {-1690.0f, 40.0f, -890.0f}, {-1600.0f, 0.0f, -790.0f}},
    {"garden", {-1612.0f, 1.8f, -823.0f}, {-1610.0f, 1.5f, -804.0f}},                                      
    {"industry", {2000.0f, 60.0f, 1700.0f}, {2150.0f, 0.0f, 1850.0f}},
    kWarehouseSeam,
    {"parcels", {-1750.f,435.f,-1400.f},{},65.f},
    {"farms", {-950.0f, 120.0f, 0.0f}, {-650.0f, 0.0f, 320.0f}},
    {"beach", {590.0f, 1.8f, -60.0f}, {660.0f, 0.5f, 120.0f}},                                
    {"cliffs", {-3900.0f, 60.0f, -500.0f}, {-3900.0f, 120.0f, 700.0f}},                            
    {"hillside-west", {-1830.0f, 20.0f, 520.0f}, {-1960.0f, 4.0f, 640.0f}},
    {"field", {-1862.0f, 5.9f, -1507.0f}, {-1811.0f, 3.0f, -1462.0f}},                            
    {"wheat", {-327.0f, 13.6f, 456.0f}, {-299.0f, 11.0f, 519.0f}},                  
    {"rock", {-3870.0f, 30.0f, 420.0f}, {-3900.0f, 75.0f, 600.0f}},                                 
    {"streets", {-150.0f, 70.0f, -230.0f}, {-150.0f, 0.0f, -170.0f}},                         
    {"lane", {-29697.0f, 240.0f, 3916.0f}, {-29697.0f, 11.0f, 4136.0f}},                                      
    {"twin-cities", {-27000.0f, 900.0f, 26900.0f}, {-27900.0f, 30.0f, 28400.0f}},                                   
    {"trunk-detail", {-14160.0f, 1.7f, -8665.0f}, {-14156.0f, 2.4f, -8661.0f}},
    {"ancient", {-14200.0f, 20.0f, -8700.0f}, {-14156.0f, 26.0f, -8661.0f}},                              
    {"bench", {-216.2f, 1.7f, -420.6f}, {-213.7f, 0.5f, -425.4f}},                                    
    {"sidewalk", {-234.0f, 3.0f, -150.6f}, {-300.0f, 1.2f, -113.8f}},                                   
    {"junction-city", {-24443.7f, 3.65f, 9536.2f}, {-24420.f, 3.2f, 9568.f}, 62.f},
    {"civic-garden", {-24956.5f, 3.5f, 9385.f}, {-24959.f, 9.0f, 9450.f}, 65.f},
    {"bank-garden", {-28177.f, 85.f, -2601.f}, {-28260.f, 3.f, -2662.f}, 68.f},
    {"kerb-check", {-816.8f, 35.f, 803.f}, {-816.8f, 0.f, 802.7f}, 65.f},
    {"junction-yards", {-12260.f, 127.f, 15270.f}, {-12283.f, 0.f, 15234.f}, 69.f},
    {"junction-plan", {-24444.f, 115.f, 9550.f}, {-24454.f, 0.f, 9525.f}, 65.f},
    {"crossing", {-220.0f, 9.0f, -131.0f}, {-238.0f, 0.0f, -158.0f}},                                    
    {"town", {-7180.0f, 190.0f, 3600.0f}, {-7516.0f, 30.0f, 3899.0f}},                                            
    {"graded", {-760.0f, 75.0f, 1400.0f}, {-830.0f, 42.0f, 1500.0f}},                                              
    {"hillside-coast", {-6200.0f, 60.0f, 2040.0f}, {-6160.0f, 45.0f, 2075.0f}},
    {"skyline", {6000.0f, 500.0f, 3000.0f}, {0.0f, 40.0f, 0.0f}},                                                    
    {"junctions", {-1638.0f, 18.0f, -826.0f}, {-1672.0f, 0.0f, -836.0f}},                                              
    {"mouth", {-125.0f, 14.0f, -83.0f}, {-106.0f, 0.0f, -86.0f}},                                                    
    {"bend", {-2203.0f, 16.0f, -622.0f}, {-2220.0f, 0.0f, -638.0f}},                                   
    {"ring", {-540.0f, 170.0f, 10.0f}, {-610.0f, 0.0f, -90.0f}},                                  
    {"bulb", {-804.0f, 6.0f, 2390.0f}, {-822.7f, 0.0f, 2399.6f}},                            
    {"pasture", {-1400.f, 21.f, -426.f}, {-1340.f, 0.f, -395.f}},
    {"pasture-drive", {-1400.f, 3.2f, -426.f}, {-1376.f, 0.f, -413.6f}},
    {"farm-track", {-1470.0f, 1.8f, -450.0f}, {-1380.0f, 0.4f, -310.0f}},
    {"crop-rows", {-1470.0f, 1.7f, -450.0f}, {-1380.0f, 0.7f, -310.0f}, 62.0f},
    {"farm", {-1470.0f, 45.0f, -450.0f}, {-1380.0f, 0.0f, -310.0f}},                              
    {"canopy-under",{},{}}, {"canopy-sun",{},{}}, {"fire-grove",{},{}}, {"fire-snag",{},{}}, {"forest", {-1250.0f, 420.0f, -350.0f}, {-1600.0f, 0.0f, -820.0f}},
    {"sports-pitch",{}, {},65.f}, {"grass-park",{}, {},65.f}, {"grass-dense", {-700.0f, 1.72f, -560.0f}, {-680.0f, 0.4f, -580.0f}},
    {"heath", {-39296.f,5.5f,-4224.f}, {-39254.f,1.f,-4213.f}, 60.f},
    {"scrub", {-39214.f,2.1f,-4204.f}, {-39195.f,.9f,-4190.f}, 52.f},
    {"meadow", {-700.0f, 15.5f, -560.0f}, {-560.0f, 9.0f, -700.0f}},                                         
    {"inland", {-3200.0f, 500.0f, 2600.0f}, {-14000.0f, 200.0f, 9000.0f}},                                           
    {"ridge-country", {}, {}, 62.0f}, {"country-lane", {}, {}, 64.0f}, {"county-drive", {}, {}, 60.f}, {"forest-flight", {}, {}, 22.f}, {"county-village", {}, {}, 60.f},
    {"intercity-road", {}, {}, 63.f}, {"intercity-air", {}, {}, 50.f},
    {"mountain-valley", {}, {}, 54.0f}, {"mountain-face", {}, {}, 65.0f}, {"mountain-approach", {}, {}, 54.0f},
    {"river-bank", {}, {}, 61.f}, {"river-source", {}, {}, 61.0f}, {"river-lowland", {}, {}, 61.0f},
    {"river-outlet", {}, {}, 61.0f}, {"river-crossing", {}, {}, 62.0f}, {"river-confluence", {}, {}, 61.0f},
    {"interchange",{}, {},58.f}, {"underpass",{}, {},72.f}, {"motorway-plan", {-3418.f, 141.f, 4519.f}, {-3418.f, 0.f, 4518.f}, 55.f},
    {"motorway-bend", {-3353.f, 20.f, 4523.f}, {-3403.f, 5.f, 4545.f}, 65.f},
    {"motorway-grade", {-3391.f, 24.f, 4530.f}, {-3431.f, 4.f, 4484.f}, 60.f},
    {"lake-country", {}, {}, 58.0f}, {"beach-village", {}, {}, 55.0f}, {"archipelago", {}, {}, 57.f}, {"island-quay", {}, {}, 53.f}, {"island-marina", {}, {}, 56.f},
    {"island-cliffs", {}, {}, 61.f}, {"island-boathouse", {}, {}, 53.f}, {"island-concrete", {}, {}, 51.f},
    {"pine-floor",{-48127.1f,2.1f,-5244.f},{-48124.4f,.12f,-5242.4f},61.f}, {"leaf-floor",{-2305.f,1.29f,-1148.f},{-2304.f,.04f,-1149.f},55.f},
    {"island-chain", {}, {}, 57.f}, {"island-pier", {}, {}, 54.f}, {"island-homestead", {}, {}, 53.f},
    {"roof-entry", {}, {}, 72.f}, {"foundation", {}, {}, 68.f}, {"stone-quarter", {}, {}, 61.f}, {"stone-door", {}, {}, 66.f}, {"stone-corner", {}, {}, 66.f}, {"stone-roofs", {}, {}, 61.f}, {"stone-limestone", {}, {}, 63.f}, {"stone-survey", {}, {}, 61.f}, {"city-pond", {}, {}, 61.f},
    {"lake-cottage", {}, {}, 49.0f}, {"lake-cottage-high", {}, {}, 55.0f},
    {"canopy-50m",{-1360.f,50.f,-1030.f},{-1346.f,0.f,-1002.f},67.f},
    {"woods", {-1360.0f, 12.6f, -1030.0f}, {-1345.0f, 11.5f, -985.0f}},                              
    {"square", {-800.0f, 40.0f, -530.0f}, {-828.0f, 10.0f, -625.0f}},                                                  
    {"lofts", {-250.0f, 40.0f, -70.0f}, {-370.0f, 8.0f, -185.0f}},                                             
    {"centre", {-520.0f, 160.0f, 2760.0f}, {-691.0f, 20.0f, 2555.0f}},                                                  
    {"city", {-17256.0f, 290.0f, 14366.0f}, {-17616.0f, 58.0f, 14743.0f}},                                      
    {"bridge", {-35000.0f, 140.0f, -12620.0f}, {-35310.0f, 150.0f, -12330.0f}},                                               
    {"dense", {-1570.0f, 35.0f, -770.0f}, {-1640.0f, 2.0f, -840.0f}},                                                                  
    {"village", {-16071.0f, 125.0f, -226.0f}, {-16184.0f, 65.0f, -105.0f}},                                                    
    {"villas", {-700.0f, 150.0f, 60.0f}, {-805.0f, 10.0f, -40.0f}},                                     
    {"links", {-380.0f, 160.0f, 0.0f}, {-640.0f, 0.0f, -230.0f}},                                               
    {"viaduct", {-717.0f, 12.0f, 241.0f}, {-805.0f, 6.0f, 215.0f}},                              
    {"viaduct-under", {-786.0f, 1.7f, 244.0f}, {-812.0f, 5.0f, 196.0f}},                          
    {"giver", {-316.8f, 1.8f, -121.5f}, {-317.8f, 1.3f, -123.2f}},                                                   
    {"aerial", {-700.0f, 450.0f, 900.0f}, {0.0f, 0.0f, 0.0f}},                               
    {"sky", {0.0f, 2.0f, 60.0f}, {300.0f, 900.0f, -900.0f}},                                  
    {"clouds-in", {0.0f, 1500.0f, 0.0f}, {2000.0f, 1400.0f, -1000.0f}},                     
    {"clouds-above", {0.0f, 3200.0f, 1500.0f}, {0.0f, 0.0f, -1500.0f}},                              
    {"top", {0.0f, 2600.0f, 1.0f}, {0.0f, 0.0f, 0.0f}},
    {"clouds", {590.0f, 1.8f, -60.0f}, {1400.0f, 700.0f, 500.0f}},                                                                         
};
inline bool isMegacity(std::string_view name) { return name == "megacity" || name.starts_with("megacity-"); }
inline std::optional<View> metroParkView(View view, const town::Plan& plan) {
    const std::string_view name(view.name);
    if (!name.starts_with("megacity-parks-")) return std::nullopt;
    const auto& metros = plan.metro().metros();
    const glm::dvec2 centre = metros.empty() ? grid::kTownCentre : metros.front().centre;
    const auto closest = std::min_element(plan.parks().begin(), plan.parks().end(),
        [&](const auto& a, const auto& b) { return glm::distance(a.centre, centre) < glm::distance(b.centre, centre); });
    const glm::dvec2 target = closest == plan.parks().end() ? centre : closest->centre;
    const double distance = name == "megacity-parks-1000km" ? 1000000.0 :
                            name == "megacity-parks-300km" ? 300000.0 :
                            name == "megacity-parks-100km" ? 100000.0 : name == "megacity-parks-10km" ? 10000.0 : 1000.0;
    constexpr double angle = 0.29;
    const auto eye = target + plan.island().beachDir() * (distance * std::cos(angle));
    const double y = plan.island().ground(target) + distance * std::sin(angle) - plan.island().ground(eye);
    view.pos = {float(eye.x), float(y), float(eye.y)};
    view.target = {float(target.x), 0.0f, float(target.y)};
    return view;
}
inline View ridgeCountryView(View view, const terrain::Island& land) {
    glm::dvec2 summit = land.mainCentre();
    double summitHeight = 0.0;
    for (int z = -11; z <= 11; ++z)
        for (int x = -11; x <= 11; ++x) {
            const auto p = land.mainCentre() + glm::dvec2(x, z) * 2300.0;
            if (land.mainShore(p) < 2800.0) continue;
            const double h = land.ground(p);
            if (h > summitHeight) summit = p, summitHeight = h;
        }
    double best = -1e9;
    for (int i = 0; i < 16; ++i) {
        const double angle = 0.392699081698724 * i;
        const auto across = glm::dvec2(std::cos(angle), std::sin(angle)) * 5500.0;
        const auto eye = summit + across;
        if (land.mainShore(eye) < 500.0) continue;
        const double h = land.ground(eye);
        const double middle = land.ground(summit + across * 0.55);
        const double score = -std::abs(h - summitHeight * 0.31) + std::max(h - middle, 0.0) * 0.65;
        if (score <= best) continue;
        best = score;
        const auto target = glm::mix(eye, summit, 0.88);
        view.pos = {float(eye.x), 95.0f, float(eye.y)};
        view.target = {float(target.x), float((h - land.ground(target)) * 0.45), float(target.y)};
    }
    return view;
}
inline View cropRowsView(View view, const town::Plan& plan) {
    const glm::dvec2 origin(view.pos.x, view.pos.z);
    const auto home = grid::cellAt(origin.x, origin.y);
    double best = 1e9;
    for (int z = -2; z <= 2; ++z)
        for (int x = -2; x <= 2; ++x)
            gen::forEachField(plan, {home.x + x, home.z + z}, [&](const gen::CropField& field) {
                if (field.crop == town::Crop::Ploughed || field.poly.empty()) return;
                glm::dvec2 centre(0.0);
                for (const auto p : field.poly) centre += p / double(field.poly.size());
                const double distance = glm::distance(centre, origin);
                if (distance >= best) return;
                best = distance;
                const auto eye = centre - field.along * 14.0, aim = centre + field.along * 24.0;
                view.pos = {float(eye.x), 1.72f, float(eye.y)};
                view.target = {float(aim.x), 0.75f, float(aim.y)};
            });
    return view;
}
inline View warehouseView(View view, const town::Plan& plan) {
    const glm::dvec2 anchor(view.target.x, view.target.z);
    std::vector<glm::dvec2> sites;
    for (const auto& hood : plan.hoods())
        if (hood.zone == grid::Zone::Industrial) sites.push_back(hood.centre);
    std::stable_sort(sites.begin(), sites.end(), [anchor](const auto a, const auto b) {
        return glm::distance(a, anchor) < glm::distance(b, anchor);
    });
    if (sites.size() > 4) sites.resize(4);
    double best = 1e9;
    for (const auto site : sites) {
        const auto sample = grid::cellAt(site.x, site.y);
        for (int z = -2; z <= 2; ++z)
            for (int x = -2; x <= 2; ++x) {
                const grid::CellCoord cell{sample.x + x, sample.z + z};
                for (const auto& building : gen::planCell(plan, cell)) {
                    if (building.type != gen::BuildingType::Warehouse) continue;
                    const glm::dvec2 at = grid::cellOrigin(cell) + glm::dvec2(building.centre);
                    const glm::dvec2 front(building.forward), side(front.y, -front.x);
                    const glm::dvec2 lo(building.footprint.min), hi(building.footprint.max);
                    bool crosses = false;
                    for (double width : {lo.x, hi.x})
                        for (double depth : {lo.y, hi.y}) {
                            const auto corner = at + side * width + front * depth;
                            crosses = crosses || grid::cellAt(corner.x, corner.y) != cell;
                        }
                    const double score = glm::distance(at, anchor) + (crosses ? 0.0 : 4000.0);
                    if (score >= best) continue;
                    best = score;
                    const auto eye = at + front * 96.0 + side * 58.0;
                    view.pos = {float(eye.x), 58.0f, float(eye.y)};
                    view.target = {float(at.x), 6.0f, float(at.y)};
                }
            }
    }
    return view;
}
inline View mountainView(View view, const terrain::Island& land) {
    const auto& mountain = land.massif();
    if (!mountain.placed) return ridgeCountryView(view, land);
    const std::string_view name = view.name;
    const glm::dvec2 side(-mountain.axis.y, mountain.axis.x);
    glm::dvec2 eye = mountain.valley;
    float clearance = 3.0f;
    if (name == "mountain-face") {
        eye = mountain.summit + mountain.axis * 2400.0 + side * 2450.0;
        clearance = 430.0f;
    } else if (name == "mountain-approach") {
        eye = mountain.summit + mountain.axis * 18000.0 + side * 4200.0;
        clearance = 2850.0f;
    }
    const auto target = glm::mix(mountain.summit, mountain.valley, 0.12);
    view.pos = {float(eye.x), clearance, float(eye.y)};
    view.target = {float(target.x), 0.0f, float(target.y)};
    return view;
}
inline View riverView(View view, const town::Plan& plan) {
    const auto& land = plan.island();
    if (std::string_view(view.name) == "river-crossing") {
        for (const auto& bridge : plan.roads().viaducts) {
            if (!bridge.river || bridge.pylons.empty()) continue;
            const auto& road = plan.roads().roads[bridge.road];
            double arc = 0.0;
            const double centre = (bridge.a0 + bridge.a1) * 0.5;
            for (std::size_t i = 1; i < road.pts.size(); ++i) {
                const auto a = road.pts[i - 1], b = road.pts[i];
                const double length = glm::distance(a, b);
                if (arc + length < centre || length <= 0.0) {
                    arc += length;
                    continue;
                }
                const auto course = (b - a) / length;
                const auto at = a + course * (centre - arc);
                const auto eye = at - course * 127.0 + glm::dvec2(-course.y, course.x) * 215.0;
                view.pos = {float(eye.x), 76.0f, float(eye.y)};
                view.target = {float(at.x), 4.0f, float(at.y)};
                return view;
            }
        }
    }
    const auto& water = land.watershed();
    const auto reaches = water.reaches();
    if (reaches.empty() || reaches.front().kind != terrain::Watercourse::River) return ridgeCountryView(view, land);
    const auto mouth = std::find_if(reaches.begin(), reaches.end(), [](const auto& reach) { return reach.to.surface == 0.0; });
    const auto river = reaches.first(mouth == reaches.end() ? reaches.size() : std::size_t(mouth + 1 - reaches.begin()));
    const std::string_view name = view.name;
    std::size_t reach = name == "river-source" ? 0 : name == "river-lowland" ? river.size() * 3 / 4 : river.size() - 1;
    if (name == "river-bank") {
        double best = -1.;
        for (std::size_t i = 0; i < reaches.size(); ++i) {
            const auto& r = reaches[i];
            if (r.from.halfWidth < 25. || r.from.surface < 8.) continue;
            const double cut = land.height(r.from.position) - r.from.surface;
            if (cut > best) { best = cut; reach = i; }
        }
    }
    if (name == "river-confluence") {
        for (std::size_t i = 1; i < reaches.size(); ++i) {
            const auto p = reaches[i].from.position;
            const auto nearby = water.reachesNear(p);
            const auto count = std::count_if(nearby.begin(), nearby.end(), [&](std::size_t j) {
                return reaches[j].kind == terrain::Watercourse::River && reaches[j].to.position == p;
            });
            if (count < 2) continue;
            reach = i;
            break;
        }
    }
    const auto& r = reaches[reach];
    const auto course = glm::normalize(r.to.position - r.from.position);
    const glm::dvec2 across(-course.y, course.x);
    const auto focus = glm::mix(r.from.position, r.to.position, name == "river-confluence" ? 0.0 : 0.6);
    const auto eye = focus - 165.0 * course + 110.0 * across;
    view.pos = {float(eye.x), 96.0f, float(eye.y)};
    view.target = {float(focus.x), 0.0f, float(focus.y)};
    return view;
}
inline View lakeCountryView(View view, const terrain::Island& land, const std::optional<town::Lake>& lake) {
    if (!lake) return ridgeCountryView(view, land);
    const auto centre = (lake->lo + lake->hi) * 0.5;
    const double radius = glm::length(lake->hi - lake->lo) * 0.45;
    double best = -1e9;
    for (int i = 0; i < 16; ++i) {
        const double angle = 0.392699081698724 * i;
        const auto eye = centre + glm::dvec2(std::cos(angle), std::sin(angle)) * (radius + 360.0);
        const double h = land.ground(eye);
        const double nearBank = land.ground(glm::mix(eye, centre, 0.6));
        const double score = -std::abs(h - lake->surface - 62.0) - std::max(nearBank - h, 0.0) * 2.0;
        if (score <= best) continue;
        best = score;
        view.pos = {float(eye.x), 76.0f, float(eye.y)};
        view.target = {float(centre.x), lake->surface - float(land.ground(centre)) + 18.0f, float(centre.y)};
    }
    return view;
}
inline View equipmentView(View view, const weapons::Table& table, const terrain::Island& island) {
    const glm::dvec2 front(std::sin(table.yaw), std::cos(table.yaw));
    const glm::dvec2 centre(table.base.x, table.base.z);
    const glm::dvec2 eye = centre + 3.8 * front + 1.0 * glm::dvec2(front.y, -front.x);
    view.pos = {float(eye.x), float(table.base.y + 2.25 - island.ground(eye)), float(eye.y)};
    view.target = {float(centre.x), float(table.base.y + .87 - island.ground(centre)), float(centre.y)};
    return view;
}
inline void placeView(Camera& cam, const View& v, const terrain::Island& island) {
    const auto lift = [&](glm::vec3 p) { return p+glm::vec3(0.f,float(island.ground({p.x,p.z})),0.f); };
    cam.fovY = glm::radians(v.fov);
    cam.pos = lift(v.pos); cam.lookAt(lift(v.target));
}
}                    
