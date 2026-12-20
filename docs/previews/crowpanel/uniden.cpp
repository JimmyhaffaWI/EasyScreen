// Host preview snapshots for the native CrowPanel Uniden renderer.
#include "../../../src/boards/crowpanel/uniden_native.h"
#include "native_painter.h"

int main(int argc,char** argv) {
    using namespace crowuniden;
    if (argc != 2) return 1;
    const std::string scene = argv[1];
    Data d;
    std::strcpy(d.info,"64"); std::strcpy(d.unit,"MPH");
    std::strcpy(d.infoTop,"NW"); d.radarConnected=true; d.phoneConnected=true;
    d.accent=0xFF2A1E;
    std::strcpy(d.status,"R8W"); std::strcpy(d.detail,"13.8 V");
    std::strcpy(d.clock,"10:24");
    d.bandColor=d.accent; d.scanning=true;
    std::strcpy(d.band,"Auto"); d.state[0]=0;
    if (scene == "pi-idle" || scene == "pi-alert") {
        d.piAvailable=true; d.scanning=scene=="pi-idle"; d.state[0]=0;
        std::strcpy(d.band,"Auto");
        if(scene=="pi-alert"){
            d.mode=Mode::Pi; d.piPolice=true; d.actions=true;
            d.bandColor=0x448AFF; d.meter=true; d.strength=5;
            std::strcpy(d.band,"POLICE"); std::strcpy(d.state,"Police gear");
            std::strcpy(d.mute,"MUTE"); std::strcpy(d.lock,"NOT POLICE"); std::strcpy(d.piStatus,"POLICE");
        }
    } else if (scene == "scan-off") {
        d.scanning=false;
    } else if (scene == "voltage") {
        std::strcpy(d.info,"13.8"); std::strcpy(d.unit,"VOLTS"); d.infoTop[0]=0;
    } else if (scene == "bogey") {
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
