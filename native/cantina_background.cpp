// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cantina_background.hpp"
namespace rq {
#pragma clang fp contract(off)
CantinaVisitors originalCantinaVisitors(uint32_t unlockedPilots,OriginalRandom &random) {
    if(!(unlockedPilots&0x7ffffe))throw std::runtime_error("No eligible cantina standing pilot");
    CantinaVisitors result;
    do {result.standingPilot=1+unsigned(double(random.next())*0x1p-31*22);}while(!(unlockedPilots&(1u<<result.standingPilot)));
    if(!(unlockedPilots&0x7ffff)) {
        do {result.seatedPilot=int(double(random.next())*0x1p-31*23);}while(unlockedPilots&(1u<<result.seatedPilot));
    }
    return result;
}
CantinaBackgroundLayout originalCantinaBackground(const CantinaBackgroundMetadata &meta,bool visitorIsDroid,OriginalRandom &random) {
    CantinaBackgroundLayout result;result.actors=meta.actors;result.standingPosition=meta.standingPosition;
    result.standingHeading=float(double(random.next())*0x1p-31*meta.headingRange);
    const unsigned visitor=unsigned(double(random.next())*0x1p-31*3);
    unsigned patron;do {patron=unsigned(double(random.next())*0x1p-31*3);}while(patron==visitor);
    result.visitorWaypoint=10+visitor;result.patronWaypoint=10+patron;
    result.visitorState=visitorIsDroid?0:17;result.visitorPosition=meta.seats.at(visitor);
    result.actors[1].position=meta.seats.at(patron);
    result.actors[1].heading=float(double(random.next())*0x1p-31*meta.headingRange);
    return result;
}
}
