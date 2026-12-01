#include "game.h"

bool Game::thermalCanUse() const {
    // Prop Hunt has one hunter tracking tool: the limited approximate-area scan.
    // A portable heat overlay would reveal the disguises and bypass that limit.
    if(huntOn()||infectionOn())return false;
    if(state!=ST_PLAY||player.health<=0||freecam||prt.camOn||prt.kc.active||gunshipActive())return false;
    if(pvpOn()) {
        if(pvpm.over)return false;
        const auto* me=pvpm.find(pvpLocalId());
        if(me&&!me->alive)return false;
    }
    if(gameMode==MODE_EXTRACTION) {
        if(ex.result)return false;
        const int id=extractionLocalId();
        if(id>0&&id<(int)exLife.slots.size()) {
            const auto& life=exLife.slots[id];
            if(life.present&&life.status!=XL_ACTIVE)return false;
        }
    }
    return true;
}

bool Game::thermalActive() const {
    if(!thermalEnabled||!thermalCanUse())return false;
    return true;
}

bool Game::sceneThermalActive() const { return !infectionOn()&&(gunshipActive()||thermalActive()); }

void Game::thermalInput() {
    if(!actPressed(ACT_THERMAL)||!thermalCanUse()||upg.open||wpnMenuOpen||wpnMenuSticky)return;
    thermalEnabled=!thermalEnabled;
    // Consume this fresh edge before mode-specific controls. Holding the key
    // never retriggers the toggle, including a binding shared with an old hotkey.
    const int key=g_set.key[ACT_THERMAL];
    if(key>=0&&key<256)pressed[key]=false;
    if(key==VK_LBUTTON)mousePressed[0]=false;
    if(key==VK_RBUTTON)mousePressed[1]=false;
    if(key==VK_MBUTTON)mousePressed[2]=false;
    audio.play(SND_UI,.27f,0,thermalEnabled?1.35f:.75f);
}
