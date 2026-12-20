// Host preview adapter: the firmware owns all Classic geometry and drawing order.
#include "../../../src/boards/crowpanel/classic_native.h"
#include "native_painter.h"
int main(int argc,char** argv) {
    using namespace crowclassic;
    if (argc != 2) return 1;
    std::string scene = argv[1];
    Data d;
    std::strcpy(d.info,"64"); std::strcpy(d.unit,"MPH");
    std::strcpy(d.status,"R8W"); std::strcpy(d.detail,"13.8 V");
    d.bandColor=d.accent; d.scanning=true;
    std::strcpy(d.band,"CLEAR"); std::strcpy(d.state,"SCANNING");
    if (scene == "compass") {
        d.compass=true; d.heading=headingIndex("NW");
        std::strcpy(d.info,"NW"); std::strcpy(d.unit,"HEADING");
    } else if (scene == "alert" || scene == "multi-alert" || scene == "laser") {
        d.mode=Mode::Detector; d.scanning=false; d.bandColor=amber;
        d.actions=true; std::strcpy(d.mute,"MUTE"); d.state[0]=0;
        if (scene == "laser") {
            std::strcpy(d.band,"LASER"); std::strcpy(d.frequency,laserName(0));
            laserState(d.state,sizeof d.state,false,false,0,false);
        } else {
            d.meter=true; d.strength=6; d.direction='F';
            std::strcpy(d.band,"Ka"); std::strcpy(d.frequency,"34.700");
            std::strcpy(d.units,"GHz");
            if (scene == "multi-alert") {
                d.actions=false;
                std::strcpy(d.state,"2 RADAR"); std::strcpy(d.detail,"K 24.125");
            }
        }
    } else if (scene != "idle") return 2;
    Painter p; Live live; live.render(p,d,560);
}
