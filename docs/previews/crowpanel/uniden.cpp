// Host preview snapshots for the native CrowPanel Uniden renderer.
#include "../../../src/boards/crowpanel/uniden_native.h"
#include "native_painter.h"

int main(int argc,char** argv) {
    using namespace crowuniden;
    if (argc != 2) return 1;
    const std::string scene = argv[1];
    Data d;
    std::strcpy(d.info,"64"); std::strcpy(d.unit,"MPH");
    std::strcpy(d.status,"R8W"); std::strcpy(d.detail,"13.8 V");
    std::strcpy(d.clock,"10:24");
    d.bandColor=d.accent; d.scanning=true;
    std::strcpy(d.band,"CLEAR"); std::strcpy(d.state,"SCANNING");
    if (scene == "bogey") {
        d.v1=true; d.hideInfo=true; d.bogeyVisible=true; d.bogey=0x5b;
        d.accent=v1Red; d.bandColor=v1Red; d.scanning=false;
        std::strcpy(d.status,"V1"); d.state[0]=0;
    } else if (scene == "alert" || scene == "rear" || scene == "multi-alert" || scene == "laser") {
        d.mode=Mode::Detector; d.scanning=false; d.bandColor=amber;
        d.actions=true; std::strcpy(d.mute,"MUTE"); d.state[0]=0;
        if (scene == "laser") {
            std::strcpy(d.band,"LASER"); std::strcpy(d.frequency,crowclassic::laserName(0));
            crowclassic::laserState(d.state,sizeof d.state,false,false,0,false);
        } else {
            d.meter=true; d.strength=6; d.direction=scene == "rear" ? 'R' : 'F';
            std::strcpy(d.band,scene == "rear" ? "K" : "Ka");
            std::strcpy(d.frequency,scene == "rear" ? "24.125" : "34.700");
            std::strcpy(d.units,"GHz");
            if (scene == "rear") std::strcpy(d.lock,"LOCK OUT");
            if (scene == "multi-alert") {
                d.actions=false; d.rows=1;
                std::strcpy(d.state,"2 RADAR");
                auto& other=d.secondary[0];
                other.direction='R'; other.meter=true; other.strength=3;
                std::strcpy(other.band,"K"); std::strcpy(other.frequency,"24.125");
            }
        }
    } else if (scene != "idle") return 2;
    Painter painter; Live live; live.render(painter,d,560);
}
