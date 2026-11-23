// Opt-in native review fixture. The capture tool owns its inactive desktop.
#include "game.h"
#include "gfx_perf.h"
#include "material_loader.h"
#include <array>
#include <cstring>
#include <stdexcept>

namespace {
uint64_t collisionSignature(const std::vector<AABB>& colliders) {
    uint64_t value=1469598103934665603ull;
    auto word=[&](uint32_t bits){value^=bits;value*=1099511628211ull;};
    for(const auto& box:colliders) {
        for(float component:{box.mn.x,box.mn.y,box.mn.z,box.mx.x,box.mx.y,box.mx.z}) {
            uint32_t bits;std::memcpy(&bits,&component,sizeof(bits));word(bits);
        }
        word(uint32_t(box.mat));word(box.flags);
    }
    return value;
}
struct Review {
    Settings original;bool dirty=false,governor=false,fullscreen=false;
    int quality=0,weapon=0,grenades=0;float scale=1,health=0;
    RECT bounds{};uint64_t collision=0;
    std::array<int,WEAPON_COUNT> magazines{},reserves{};
    std::array<bool,MAT_COUNT> physical{};
};
Review saved;
void require(bool ok,const char* label) {
    logLine("[settings-cycle] %s %s",ok?"PASS":"FAIL",label);
    if(!ok)throw std::runtime_error(label);
}
}

void Game::graphicsSettingsReview(int frame) {
    Game& game=*this;
    if(frame==0) {
        if(graphicsVeryLow())throw std::runtime_error("Settings cycle must start from an ordinary tier");
        saved.original=g_set;saved.dirty=g_setDirty;saved.quality=game.gfxQuality;saved.scale=game.renderScale;saved.governor=game.autoScale;
        saved.fullscreen=game.fullscreen;GetWindowRect(game.hwnd,&saved.bounds);
        saved.collision=collisionSignature(game.colliders);saved.weapon=game.curWeapon;saved.grenades=game.grenades;saved.health=game.player.health;
        for(int weapon=0;weapon<WEAPON_COUNT;weapon++){saved.magazines[weapon]=game.weapons[weapon].mag;saved.reserves[weapon]=game.weapons[weapon].reserve;}
        for(int material=0;material<MAT_COUNT;material++)saved.physical[material]=game.matMaps[material].physical;
        logLine("[settings-cycle] begin tier=%d scale=%.2f world=%016llx",saved.quality,saved.scale,static_cast<unsigned long long>(saved.collision));
    }
    if(frame==12) {
        settingsApplyPreset(4);game.applyVideoSettings();game.autoScale=false;
    }
    if(frame==24) {
        bool basic=graphicsVeryLow()&&game.gfxQuality==0&&game.shadow.size<=512&&game.matMaps[MAT_GROUND].albedo.w==256;
        for(int material=MAT_DESERT_SAND;material<MAT_COUNT;material++)if(game.levelMeshes[material].indexCount)
            basic&=!game.matMaps[material].physical&&game.matMaps[material].albedo.w<=128;
        require(basic,"Very Low uses basic 256/128px world textures and at most 512px shadows");
        logLine("[settings-cycle] very-low scanned-resident=%lld bytes",gfxMaterialResidentBytes);
    }
    if(frame==32) {
        g_set=saved.original;g_set.veryLow=false;g_set.quality=saved.quality;g_set.renderScale=saved.scale;g_set.autoScale=saved.governor;
        game.applyVideoSettings();
    }
    if(frame==44) {
        bool restored=!graphicsVeryLow()&&game.gfxQuality==saved.quality&&std::fabs(game.renderScale-saved.scale)<.001f;
        for(int material=0;material<MAT_COUNT;material++)if(game.levelMeshes[material].indexCount)restored&=game.matMaps[material].physical==saved.physical[material];
        require(restored,"ordinary tier restores its material pipeline without a level rebuild");
    }
    if(frame==50)game.handle(WM_KEYDOWN,VK_F11,0);
    if(frame==51) {
        const bool before=game.fullscreen;game.handle(WM_KEYDOWN,VK_F11,LPARAM(0x40000000));
        require(game.fullscreen==before&&before!=saved.fullscreen,"F11 toggles the owned window once and ignores a held-key repeat");
    }
    if(frame==58)game.handle(WM_SYSKEYDOWN,VK_RETURN,LPARAM(0x20000000));
    if(frame==76) {
        RECT bounds{};GetWindowRect(game.hwnd,&bounds);
        require(game.fullscreen==saved.fullscreen&&EqualRect(&bounds,&saved.bounds),"Alt+Enter restores the original native window bounds");
        bool unchanged=collisionSignature(game.colliders)==saved.collision&&game.curWeapon==saved.weapon&&game.grenades==saved.grenades&&game.player.health==saved.health;
        for(int weapon=0;weapon<WEAPON_COUNT;weapon++)unchanged&=game.weapons[weapon].mag==saved.magazines[weapon]&&game.weapons[weapon].reserve==saved.reserves[weapon];
        require(unchanged,"profile/display changes preserve collision surfaces health and all 77 ammunition accounts");
        g_set=saved.original;g_setDirty=saved.dirty;
    }
}
