#include "game.h"
#include <cmath>

// A carrier owns no client-side capture request. Only the host's ordinary
// match tick reads living player positions and tests the physical flag stands.
bool Game::castelOn() const { return pvpm.active && pvpm.mode==PVP_CASTEL && pvpm.rules && pvpm.rules->castleAuthored; }
void Game::castelUpdate(float) { /* Simulation belongs to PvpMatch::tick on the match authority. */ }

void PvpMatch::castleRelease(int playerId) {
    if(mode!=PVP_CASTEL || over)return;
    for(int flag=0;flag<2;flag++) if(castleCarrier[flag]==playerId) {
        castleCarrier[flag]=-1;
        PvpEvent e;e.type=PvpEvent::FLAG_RETURNED;e.a=flag;e.b=playerId;events.push_back(e);
    }
}
void PvpMatch::tickCastel(const PvpLosFn& los) {
    if(!active || over || mode!=PVP_CASTEL || !rules || !rules->castleAuthored)return;
    for(int flag=0;flag<2;flag++) if(castleCarrier[flag]>=0) {
        const auto* carrier=find(castleCarrier[flag]);
        if(!carrier || !carrier->alive || carrier->health<=0 || carrier->life<=0 || carrier->team!=1-flag)
            castleRelease(castleCarrier[flag]);
    }
    auto touching=[&](const PvpPlayer& p,int flag) {
        const Vec3& stand=rules->castleFlag[flag];
        const Vec3 delta=p.pos-stand;
        if(!std::isfinite(delta.x+delta.y+delta.z) || std::fabs(delta.y)>rules->castleCaptureVertical ||
           delta.x*delta.x+delta.z*delta.z>rules->castleCaptureRadius*rules->castleCaptureRadius)return false;
        // Feet-height + eye-height clearance prevent reaching through a wall,
        // solid parapet, floor or ceiling to steal or bank the objective.
        return los && los(p.pos+Vec3(0,.65f,0),stand+Vec3(0,.65f,0)) &&
                      los(p.pos+Vec3(0,1.5f,0),stand+Vec3(0,1.5f,0));
    };
    for(auto& p:pl) {
        if(!p.present || !p.alive || p.health<=0 || p.life<=0 || p.team<0 || p.team>1)continue;
        const int enemy=1-p.team;
        if(castleCarrier[enemy]==p.id && touching(p,p.team)) {
            // Returning the stolen flag is sufficient, even if our own flag
            // is currently carried: no undocumented stalemate condition.
            teamScore[p.team]=1;winnerPlayer=p.id;p.objective++;p.score+=100;
            castleCarrier[enemy]=-1;
            PvpEvent e;e.type=PvpEvent::CAPTURE;e.a=enemy;e.b=p.team;events.push_back(e);
            checkEnd();return;
        }
        if(castleCarrier[enemy]<0 && touching(p,enemy)) {
            castleCarrier[enemy]=p.id;
            PvpEvent e;e.type=PvpEvent::FLAG_TAKEN;e.a=enemy;e.b=p.id;events.push_back(e);
        }
    }
}
