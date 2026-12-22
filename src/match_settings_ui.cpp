// The in-match MATCH SETTINGS modal (tabs: BOTS / MATCH / TEAMS / GAMEPLAY). Immediate mode: matchModalControls() builds the control list
// for the current frame; matchModalFrame() routes mouse / keyboard to it and matchModalDraw() paints the very same list, so what you
// see is always what you can click. Every control calls a Game::ms* function from match_settings_game.cpp.
#include "game.h"
#include "mapdef.h"
#include "host_config.h"
#include <algorithm>
#include <cmath>

using namespace matchset;

namespace {
enum Kind { K_BUTTON, K_CHOICE, K_TOGGLE, K_HEADER, K_INFO, K_TAB, K_TEAMROW };
enum Id {
    C_NONE = 0,
    C_TAB0 = 10,                                             // 10..13
    B_TEAM = 100, B_SKILL, B_ADD, B_ADD_A, B_ADD_B, B_REMOVE, B_COUNT, B_CLEAR, B_BALANCE,
    M_MAXP = 200, M_ROUND, M_FREEZE, M_FF, M_AMMO, M_WARM, M_BAL, M_SWITCH, M_CHEATS, M_GOD, M_EVO_CHAOS, M_EVO_GUNS, M_EVO_RECON, M_STAMINA, M_INFECTION_PRESET, M_CHRISTMAS_STAGES, M_INFECTION_RESCUE, M_DROPKICK,
    G_RESTART_MATCH = 300, G_RESTART_ROUND, G_END, G_MAP, G_MAP_GO, G_MODE, G_MODE_GO, G_DELAY, G_SCHEDULE,
    T_SWITCH = 400,                                          // + row index
    T_KICK = 500,                                            // + row index
    M_HOSTCFG0 = 700,                                        // + host-config registry index (host_config.h)
    M_MUT0 = 760,                                            // + mutators::Bit (docs/MUTATORS.md)
    F_APPLY = 900, F_RESET, F_CLOSE, F_YES, F_NO
};
enum Confirm { CF_NONE = 0, CF_RESTART_MATCH, CF_RESTART_ROUND, CF_END, CF_MAP, CF_MODE, CF_CLEAR, CF_SCHEDULE };

struct Ctl {
    int id = C_NONE, kind = K_INFO;
    float x = 0, y = 0, w = 0, h = 0;
    std::string label, value, reason;
    bool enabled = true, changed = false, danger = false, on = false;
    Vec4 tint = Vec4(1, 1, 1, 1);
    bool hit(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    bool focusable() const { return kind != K_HEADER && kind != K_INFO; }
};
struct Layout { float ui, x, y, w, h, oy, alpha; float bodyX, bodyY, bodyW, bodyH, footY; };

const Vec4 INK(.95f, .94f, .89f, 1), DIM(.62f, .69f, .65f, 1), ACCENT(.95f, .62f, .24f, 1), GOOD(.55f, .9f, .6f, 1), BAD(1.f, .42f, .36f, 1);
const Vec4 PANEL(.030f, .040f, .045f, .975f), PANEL2(.050f, .066f, .070f, 1), LINE(.20f, .26f, .28f, 1);

float ease(float t) { t = std::max(0.f, std::min(1.f, t)); return 1 - (1 - t) * (1 - t) * (1 - t); }

struct MapPick { int map; };
struct ModePick { int pvp, pve; std::string name; };
}

struct MatchModalAccess {
// candidate lists shared by the Gameplay tab and the actions
static std::vector<int> msMapCandidates(const Game& g) {
    std::vector<int> out;
    const bool pvp = g.pvpOn();
    for (int m = 0; m < mapDefCount(); m++) {
        const bool current = m == (int)g.mapIndex;
        if(g.net.active()&&pvp) {
            for(int mode=0;mode<PVP_COUNT;++mode)if(g.canScheduleMatchChange(m,mode)) {
                out.push_back(m);
                break;
            }
            continue;
        }
        if (mapDef(m).hidden && !current) continue;
        const PvpRules* r = pvpRulesForMap(m);
        if (pvp) { if (!r || !r->supports(g.pvpm.mode)) continue; }
        else if (r && (r->trainAuthored || r->castleAuthored) && !current) continue;
        out.push_back(m);
    }
    return out;
}
static std::vector<std::pair<std::pair<int, int>, std::string>> msModeCandidates(const Game& g) {
    std::vector<std::pair<std::pair<int, int>, std::string>> out;   // ((pvp mode or -1, pve mode or -1), name)
    if(g.net.active()&&g.pvpOn()) {
        const auto maps=msMapCandidates(g);
        if(g.msUi.mapSel<0||g.msUi.mapSel>=int(maps.size()))return out;
        const int map=maps[g.msUi.mapSel];
        for(int mode=0;mode<PVP_COUNT;++mode)
            if(g.canScheduleMatchChange(map,mode))out.push_back({{mode,-1},PVP_MODE_NAMES[mode]});
        return out;
    }
    const PvpRules* r = pvpRulesForMap((int)g.mapIndex);
    if (r) for (int m = 0; m < PVP_COUNT; m++)
        if (m != PVP_HUNT && m != PVP_INFECTION && r->supports(m))   // supports() also gates removed modes out.push_back({ { m, -1 }, PVP_MODE_NAMES[m] });
    if(!g.net.active()) {
        out.push_back({ { -1, MODE_SURVIVAL }, "SURVIVAL" });
        out.push_back({ { -1, MODE_ZOMBIE }, "ZOMBIE" });
        out.push_back({ { -1, MODE_PRACTICE }, "PRACTICE" });
    }
    return out;
}

static bool msModeSwitchable(const Game& g, std::string* why) {
    if (g.net.active()&&(!g.net.isHost()||!g.pvpOn())) { *why = "HOST CONTROLS REQUIRE A RUNNING PVP MATCH"; return false; }
    if (g.gameMode == MODE_EXTRACTION) { *why = "EXTRACTION IS A FIXED CAMPAIGN"; return false; }
    if (g.pvpOn() && g.pvpm.mode == PVP_HUNT) { *why = "THIS MODE IS BOUND TO ITS OWN MAP"; return false; }
    return true;
}

static void msBuild(Game& g, std::vector<Ctl>& cs, Layout& L) {
    cs.clear();
    const float W = (float)g.width, H = (float)g.height;
    L.ui = std::max(.4f, std::min(W / 1280.f, H / 720.f));
    const float ui = L.ui, e = ease(g.msUi.openT / .18f);
    L.w = std::min(W - 24 * ui, 960 * ui); L.h = std::min(H - 24 * ui, 640 * ui);
    L.x = (W - L.w) * .5f; L.y = (H - L.h) * .5f; L.oy = (1 - e) * 16 * ui; L.alpha = e;
    const float headH = 62 * ui, tabH = 36 * ui, footH = 58 * ui, pad = 22 * ui;
    L.bodyX = L.x + pad; L.bodyW = L.w - 2 * pad;
    L.bodyY = L.y + headH + tabH + 14 * ui + L.oy; L.footY = L.y + L.h - footH + L.oy;
    L.bodyH = L.footY - L.bodyY - 8 * ui;
    auto add = [&](Ctl c) { cs.push_back(c); return (int)cs.size() - 1; };
    // tabs
    static const char* TABS[4] = { "BOTS", "MATCH", "TEAMS", "GAMEPLAY" };
    const float tw = (L.w - 2 * pad) / 4.f;
    for (int i = 0; i < 4; i++) {
        Ctl c; c.id = C_TAB0 + i; c.kind = K_TAB; c.label = TABS[i]; c.on = g.msUi.tab == i;
        c.x = L.x + pad + i * tw; c.y = L.y + headH + L.oy; c.w = tw - 4 * ui; c.h = tabH; add(c);
    }
    const bool editable = g.msSettingsEditable();
    std::string botsWhy; const bool bots = g.msBotsAvailable(&botsWhy);
    const float rowH = 34 * ui, gap = 3 * ui;
    float y = L.bodyY;
    auto header = [&](const std::string& t) { Ctl c; c.kind = K_HEADER; c.label = t; c.x = L.bodyX; c.y = y; c.w = L.bodyW; c.h = 24 * ui; add(c); y += 26 * ui; };
    auto info = [&](const std::string& t, Vec4 tint = DIM) { Ctl c; c.kind = K_INFO; c.label = t; c.tint = tint; c.x = L.bodyX; c.y = y; c.w = L.bodyW; c.h = 22 * ui; add(c); y += 24 * ui; };
    auto row = [&](int id, int kind, const std::string& label, const std::string& value, bool en, const std::string& why, bool changed = false, bool danger = false, bool on = false) {
        Ctl c; c.id = id; c.kind = kind; c.label = label; c.value = value; c.enabled = en; c.reason = why; c.changed = changed; c.danger = danger; c.on = on;
        c.x = L.bodyX; c.y = y; c.w = L.bodyW; c.h = rowH; add(c); y += rowH + gap;
    };
    const Config& d = g.matchDraft; const Config& a = g.matchApplied;
    auto onoff = [](bool b) { return std::string(b ? "ON" : "OFF"); };
    const std::string lockWhy = "LAN MATCH - THE HOST OWNS THE MATCH RULES";

    if (g.msUi.tab == 0) {   // ------------------------------------------------------------ BOTS
        if (!bots) { header("BOT MANAGEMENT"); info(botsWhy, ACCENT); info("Bots exist in the PvP modes (TDM, FFA, Domination, Kill Confirmed, Hardpoint, Evolution, WW2 and the party modes).", DIM); }
        else {
            int n[2] = { 0, 0 }, bn = g.msBotCount();
            for (const auto& p : g.pvpm.pl) if (p.present) n[p.team ? 1 : 0]++;
            const bool team = g.gameMode!=MODE_ZOMBIE&&g.pvpm.teamMode();
            header("ROSTER");
            std::string s = std::to_string(bn) + " / " + std::to_string(botCap(a.maxPlayers, g.msHumanCount())) + " BOTS";
            if (team) s += "     " + std::string(pvpTeamName(0, g.pvpm.mode)) + " " + std::to_string(n[0]) + "  -  " + pvpTeamName(1, g.pvpm.mode) + " " + std::to_string(n[1]);
            info(s, INK);
            header("NEW BOT");
            if(g.gameMode==MODE_ZOMBIE)info("Friendly squadmates fight the horde and return next round if downed.", DIM);
            const bool autoB = d.autoBalance;
            std::string teamTxt = !team ? "FREE FOR ALL" : autoB ? "AUTO (SMALLER TEAM)" :
                g.msUi.botTeamPick == PICK_A ? pvpTeamName(0, g.pvpm.mode) : g.msUi.botTeamPick == PICK_B ? pvpTeamName(1, g.pvpm.mode) : "RANDOM";
            if(g.gameMode==MODE_ZOMBIE)teamTxt="YOUR SQUAD";
            row(B_TEAM, K_CHOICE, "BOT TEAM", teamTxt, team && !autoB, !team ? "NO TEAMS IN THIS MODE" : "AUTO BALANCE PICKS THE TEAM");
            row(B_SKILL, K_CHOICE, "BOT DIFFICULTY", skillName(g.msUi.botSkill), true, "");
            row(B_ADD, K_BUTTON, "ADD BOT", "", true, "");
            if (team) {
                Ctl c1, c2; const float hw = (L.bodyW - 6 * ui) * .5f;
                c1.id = B_ADD_A; c1.kind = K_BUTTON; c1.label = std::string("ADD TO ") + pvpTeamName(0, g.pvpm.mode); c1.tint = pvpTeamColor(0);
                c2.id = B_ADD_B; c2.kind = K_BUTTON; c2.label = std::string("ADD TO ") + pvpTeamName(1, g.pvpm.mode); c2.tint = pvpTeamColor(1);
                c1.x = L.bodyX; c2.x = L.bodyX + hw + 6 * ui; c1.w = c2.w = hw; c1.y = c2.y = y; c1.h = c2.h = rowH;
                add(c1); add(c2); y += rowH + gap;
            }
            header("MANAGE");
            row(B_COUNT, K_CHOICE, "BOT COUNT", std::to_string(bn), true, "");
            row(B_REMOVE, K_BUTTON, "REMOVE BOT (NEWEST)", "", bn > 0, "NO BOTS TO REMOVE");
            row(B_CLEAR, K_BUTTON, "REMOVE ALL BOTS", "", bn > 0, "NO BOTS TO REMOVE", false, true);
            row(B_BALANCE, K_TOGGLE, "AUTOMATIC BOT BALANCING", onoff(d.autoBalance), editable && team, !team ? "NO TEAMS IN THIS MODE" : lockWhy, d.autoBalance != a.autoBalance, false, d.autoBalance);
        }
    } else if (g.msUi.tab == 1) {   // ------------------------------------------------------- MATCH
        header("MATCH RULES" + std::string(editable ? "   (APPLY TO CONFIRM)" : ""));
        const bool pvp = g.pvpOn()||g.gameMode==MODE_DEATHMATCH||g.gameMode==MODE_ZOMBIE;
        const std::string n = "NOT USED BY THIS MODE";
        row(M_MAXP, K_CHOICE, "MAXIMUM PLAYERS", std::to_string(d.maxPlayers), editable && pvp, editable ? "BOTS FILL PVP MATCHES ONLY" : lockWhy, d.maxPlayers != a.maxPlayers);
        const bool timed = g.msHasTimeLimit();
        const std::string rd = d.roundSeconds <= 0 ? "MAP DEFAULT" : std::to_string(d.roundSeconds / 60) + ":" + (d.roundSeconds % 60 < 10 ? "0" : "") + std::to_string(d.roundSeconds % 60);
        row(M_ROUND, K_CHOICE, g.msRoundBased() ? "ROUND DURATION" : "MATCH DURATION", rd, editable && timed, editable ? "THIS MODE HAS NO TIME LIMIT" : lockWhy, d.roundSeconds != a.roundSeconds);
        row(M_FF, K_TOGGLE, "FRIENDLY FIRE", onoff(d.friendlyFire), editable && pvp && (g.pvpOn()?g.pvpm.teamMode():!pvpIndividualMode(g.pvpSel)), editable ? "TEAM MODES ONLY" : lockWhy, d.friendlyFire != a.friendlyFire, false, d.friendlyFire);
        const bool infection=(g.pvpOn()?g.pvpm.mode:g.pvpSel)==PVP_INFECTION;
        row(M_AMMO, K_TOGGLE, infection?"UNLIMITED RESERVES":"INFINITE AMMO", infection?"ALWAYS ON / RELOAD REQUIRED":onoff(d.infiniteAmmo), editable&&!infection, infection?"FIXED IN INFECTION":lockWhy, !infection&&d.infiniteAmmo != a.infiniteAmmo, false, infection||d.infiniteAmmo);
        if (infection)
            row(M_INFECTION_PRESET,K_CHOICE,"ZOMBIE RESPAWNS",std::to_string(d.infectionRespawns),editable,
                "PER ZOMBIE / APPLIES NEXT ROUND",d.infectionRespawns != a.infectionRespawns);
        if ((g.pvpOn()?g.pvpm.mode:g.pvpSel) == PVP_CHRISTMAS)
            row(M_CHRISTMAS_STAGES,K_CHOICE,"CHRISTMAS STAGES",christmasStageSelectionName(d.christmasStageSelection),editable,
                "APPLIES ON RESTART",d.christmasStageSelection != a.christmasStageSelection);
        {
            const std::string st = d.stamina <= STAMINA_NONE ? "NONE (NO SPRINT)" : d.stamina >= STAMINA_INFINITE ? "INFINITE" : std::to_string(d.stamina) + "%";
            row(M_STAMINA, K_CHOICE, "STAMINA", st, editable, lockWhy, d.stamina != a.stamina);
        }
        header("HOST FEATURES (DEFAULT ON)");
        for (int i = 0; i < hostcfg::toggleCount(); i++) {
            const auto& def = hostcfg::toggles()[i];
            if (!std::strncmp(def.key, "inf_", 4) && (g.pvpOn() ? g.pvpm.mode : g.pvpSel) != PVP_INFECTION) continue;
            const bool teamOk = !def.teamModesOnly || (pvp && (g.pvpOn() ? g.pvpm.teamMode() : !pvpIndividualMode(g.pvpSel)));
            row(M_HOSTCFG0 + i, K_CHOICE, def.label, hostcfg::valueName(def, hostcfg::get(def, d)),
                editable && teamOk, editable ? "TEAM MODES ONLY" : lockWhy,
                hostcfg::get(def, d) != hostcfg::get(def, a), false, hostcfg::get(def, d) != 0);
        }
        header("MUTATORS (HOST-SELECTED, LOCKED AFTER DEPLOY)");
        for (int b = 0; b < mutators::COUNT; b++) {
            const int mode = g.pvpOn() ? g.pvpm.mode : g.pvpSel;
            const bool on = (d.mutatorMask & (1 << b)) != 0;
            const char* why = mutators::blockedReason(mode, b, d.mutatorMask);
            row(M_MUT0 + b, K_TOGGLE, mutators::label(b),
                !d.mutatorsEnabled ? "MUTATORS OFF" : why[0] ? why : onoff(on),
                editable && g.state == ST_MENU && d.mutatorsEnabled && !why[0],
                editable ? (g.state == ST_MENU ? why : "LOCKED AFTER DEPLOY - CHOOSE IN THE LOBBY") : lockWhy,
                on != ((a.mutatorMask & (1 << b)) != 0), false, on);
        }
        if((g.pvpOn()?g.pvpm.mode:g.pvpSel)==PVP_EVOLUTION)
            row(M_EVO_GUNS,K_CHOICE,"GUNS PER ROTATION",std::to_string(d.evolutionGunsPerRotation)+(d.evolutionGunsPerRotation==10?" / SHORT - 2 ROTATIONS + FINAL KATANA":" / 2 ROTATIONS + FINAL KATANA"),editable&&g.state==ST_MENU,
                editable?"CHOOSE BEFORE DEPLOYING / 10 IS THE SHORT SMALL-GROUP RACE":lockWhy,d.evolutionGunsPerRotation!=a.evolutionGunsPerRotation);
        if((g.pvpOn()?g.pvpm.mode:g.pvpSel)==PVP_EVOLUTION)
            row(M_EVO_RECON,K_CHOICE,"EVOLUTION RECON",d.evolutionDogs?"DOGS / 3 PER LIFE":"DRONES / CLASSIC",editable&&g.state==ST_MENU,
                editable?"DOGS MUST REACH A TARGET / SHOOT THEM TO STOP THE REVEAL":lockWhy,d.evolutionDogs!=a.evolutionDogs);
        if((g.pvpOn()?g.pvpm.mode:g.pvpSel)==PVP_EVOLUTION)
            row(M_EVO_CHAOS,K_TOGGLE,"EVOLUTION ARENA CHAOS",onoff(d.evolutionChaos),editable&&g.state==ST_MENU,
                editable?"CHOOSE IN THE LOBBY BEFORE DEPLOYING":lockWhy,d.evolutionChaos!=a.evolutionChaos,false,d.evolutionChaos);
        row(M_WARM, K_TOGGLE, "INFINITE WARMUP (NO MATCH END)", onoff(d.infiniteWarmup), editable && pvp, editable ? "PVP MATCHES ONLY" : lockWhy, d.infiniteWarmup != a.infiniteWarmup, false, d.infiniteWarmup);
        row(M_BAL, K_TOGGLE, "AUTO TEAM BALANCE", onoff(d.autoBalance), editable && pvp && (g.pvpOn()?g.pvpm.teamMode():!pvpIndividualMode(g.pvpSel)), editable ? "TEAM MODES ONLY" : lockWhy, d.autoBalance != a.autoBalance, false, d.autoBalance);
        row(M_CHEATS, K_TOGGLE, "CHEATS (PRIVATE OFFLINE MATCH)", onoff(d.cheats), editable&&!g.net.active(), g.net.active()?"OFFLINE ONLY":lockWhy, d.cheats != a.cheats, true, d.cheats);
        if (d.cheats) row(M_GOD, K_TOGGLE, "   GOD MODE", onoff(d.godMode), editable, lockWhy, d.godMode != a.godMode, true, d.godMode);
    } else if (g.msUi.tab == 2) {   // ------------------------------------------------------- TEAMS
        header("PLAYERS");
        std::vector<const PvpPlayer*> list;
        for (const auto& p : g.pvpm.pl) if (p.present) list.push_back(&p);
        std::stable_sort(list.begin(), list.end(), [&](const PvpPlayer* x, const PvpPlayer* y2) { return x->team != y2->team ? x->team < y2->team : x->id < y2->id; });
        if (!g.pvpOn()) info(g.net.active() ? "NO PVP MATCH RUNNING" : "THIS MODE HAS NO TEAMS - YOU ARE THE ONLY PLAYER", DIM);
        const int perPage = std::max(3, (int)((L.bodyH - 54 * ui) / (30 * ui)));
        g.msUi.scroll = std::max(0, std::min(g.msUi.scroll, std::max(0, (int)list.size() - perPage)));
        const bool team = g.pvpm.teamMode();
        const bool botsOk = g.msBotsAvailable();
        for (int i = g.msUi.scroll; i < (int)list.size() && i < g.msUi.scroll + perPage; i++) {
            const PvpPlayer& p = *list[i];
            const bool me = p.id == g.pvpLocalId();
            const bool bot = p.id >= BOT_ID_BASE && !g.net.findById(p.id) && !me;
            Ctl c; c.id = T_SWITCH + i; c.kind = K_TEAMROW; c.x = L.bodyX; c.y = y; c.w = L.bodyW; c.h = 28 * ui;
            c.label = p.name; c.tint = team ? pvpTeamColor(p.team) : INK;
            c.value = std::string(me ? "YOU" : bot ? "BOT " : "HUMAN") + (bot ? std::string(" ") + skillName(g.pvpBotSkill(p.id)) : "") + "   " + std::to_string(p.kills) + " / " + std::to_string(p.deaths) + (p.alive ? "" : "   DEAD");
            c.on = me; c.danger = bot; c.reason = std::to_string(p.id);
            const bool switchable=g.matchApplied.allowTeamSwitch&&!g.huntOn()&&!(g.pvpm.mode==PVP_SND&&g.pvpm.ms.roundLive)&&!g.pvpm.over;
            c.enabled = team && ((me && switchable) || (bot && botsOk));
            if (team && !c.enabled) c.reason = me ? "TEAM SWITCHING IS LOCKED OR THE ROUND IS LIVE" : "";
            add(c); y += 30 * ui;
        }
        if ((int)list.size() > perPage) info("SCROLL FOR MORE PLAYERS (" + std::to_string(list.size()) + " TOTAL)", DIM);
        info(team ? "CLICK A ROW: MOVE THAT PLAYER TO THE OTHER TEAM.   RIGHT-CLICK A BOT: KICK IT." : "FREE FOR ALL - EVERYONE FIGHTS ALONE.", DIM);
        info("SPECTATING IS NOT AVAILABLE IN OFFLINE MATCHES.", DIM);
    } else {   // ------------------------------------------------------------------------------ GAMEPLAY
        const bool lanPvp=g.net.active()&&g.pvpOn();
        const bool online = g.net.active()&&(!g.net.isHost()||!g.pvpOn());
        const bool pending=g.matchChange.active();
        header("MATCH CONTROL");
        row(G_RESTART_MATCH, K_BUTTON, "RESTART MATCH", "", !online&&!pending, pending?"MATCH CHANGE SCHEDULED":"LAN MATCH - THE HOST RESTARTS IT", false, true);
        row(G_RESTART_ROUND, K_BUTTON, "RESTART ROUND", "", !online && g.msRoundBased() && !g.pvpm.over, online ? "LAN MATCH" : "ROUND-BASED MODES ONLY", false, true);
        row(G_END, K_BUTTON, "END MATCH (LEADER WINS)", "", !online && g.pvpOn() && !g.huntOn() && !g.pvpm.over, online ? "LAN MATCH" : "PVP MATCHES ONLY - USE RETURN TO MAIN MENU TO LEAVE", false, true);
        header("MAP AND MODE");
        std::string why;
        const bool sw = lanPvp ? !online&&!pending&&!g.pvpm.over : msModeSwitchable(g, &why);
        if(lanPvp&&!sw)why=pending?"MATCH CHANGE SCHEDULED":"ONLY THE HOST CAN CHANGE THE MATCH";
        const auto maps = msMapCandidates(g);
        auto& u = g.msUi;
        if (u.mapSel < 0 || u.mapSel >= (int)maps.size()) { u.mapSel = 0; for (int i = 0; i < (int)maps.size(); i++) if (maps[i] == (int)g.mapIndex) u.mapSel = i; }
        const auto modes = msModeCandidates(g);
        if (u.modeSel < 0 || u.modeSel >= (int)modes.size()) {
            u.modeSel=0;
            if(lanPvp)for(int i=0;i<int(modes.size());++i)if(modes[i].first.first==g.pvpm.mode)u.modeSel=i;
        }
        const bool sameMap=maps.empty()||maps[u.mapSel]==g.mapIndex;
        row(G_MAP, K_CHOICE, "MAP", maps.empty() ? "-" : mapDisplayName(maps[u.mapSel]), sw && maps.size() > 1, sw ? "NO OTHER MAP AVAILABLE" : why);
        if(!lanPvp)row(G_MAP_GO, K_BUTTON, "CHANGE MAP AND RESTART", "", sw && !sameMap, sw ? "PICK A DIFFERENT MAP FIRST" : why, false, true);
        row(G_MODE, K_CHOICE, "GAME MODE", modes.empty() ? "-" : modes[u.modeSel].second, sw && modes.size()>1, sw ? "ONE MODE AVAILABLE ON THIS MAP" : why);
        bool sameMode = false;
        if (!modes.empty()) { const auto& m = modes[u.modeSel].first; sameMode = m.first >= 0 ? (g.pvpOn() && g.pvpm.mode == m.first) : (!g.pvpOn() && (int)g.gameMode == m.second); }
        if(lanPvp) {
            row(G_DELAY,K_CHOICE,"SWITCH COUNTDOWN",std::to_string(u.changeDelay)+"S",sw,why);
            row(G_SCHEDULE,K_BUTTON,"SCHEDULE MATCH CHANGE","",sw&&!maps.empty()&&!modes.empty()&&(!sameMap||!sameMode),
                sw?"PICK A DIFFERENT MAP OR MODE FIRST":why,false,true);
        } else row(G_MODE_GO, K_BUTTON, "CHANGE MODE AND RESTART", "", sw && !modes.empty() && !sameMode, sw ? "PICK A DIFFERENT MODE FIRST" : why, false, true);
    }
    // footer
    {
        const float fw = 150 * ui, fy = L.footY + 8 * ui, fh = 38 * ui;
        const bool dirty = g.matchDraft != g.matchApplied;
        Ctl ap; ap.id = F_APPLY; ap.kind = K_BUTTON; ap.label = "APPLY"; ap.x = L.x + L.w - pad - fw; ap.y = fy; ap.w = fw; ap.h = fh; ap.on = dirty; ap.enabled = editable; ap.reason = lockWhy; add(ap);
        Ctl rs; rs.id = F_RESET; rs.kind = K_BUTTON; rs.label = "RESET"; rs.x = ap.x - fw - 8 * ui; rs.y = fy; rs.w = fw; rs.h = fh; rs.enabled = editable; rs.reason = lockWhy; add(rs);
        Ctl cl; cl.id = F_CLOSE; cl.kind = K_BUTTON; cl.label = "CLOSE"; cl.x = L.x + pad; cl.y = fy; cl.w = 110 * ui; cl.h = fh; add(cl);
    }
}

};
static std::vector<int> msMapCandidates(const Game& g) { return MatchModalAccess::msMapCandidates(g); }
static std::vector<std::pair<std::pair<int, int>, std::string>> msModeCandidates(const Game& g) { return MatchModalAccess::msModeCandidates(g); }
static void msBuild(Game& g, std::vector<Ctl>& cs, Layout& L) { MatchModalAccess::msBuild(g, cs, L); }

static const char* confirmText(int c) {
    switch (c) {
        case CF_RESTART_MATCH: return "RESTART THE MATCH? SCORES AND PROGRESS ARE LOST.";
        case CF_RESTART_ROUND: return "RESTART THE ROUND? EVERYONE IS RE-DEALT.";
        case CF_END: return "END THE MATCH NOW? THE CURRENT LEADER WINS.";
        case CF_MAP: return "CHANGE MAP? THE MATCH RESTARTS ON THE NEW MAP.";
        case CF_MODE: return "CHANGE GAME MODE? THE MATCH RESTARTS.";
        case CF_SCHEDULE: return "START COUNTDOWN? A NEW MATCH BEGINS AT ZERO.";
        case CF_CLEAR: return "REMOVE ALL BOTS FROM THE MATCH?";
    }
    return "";
}

void Game::matchModalOpen(bool direct) {
    const int tab = msUi.tab;
    msUi = MatchUi(); msUi.tab = tab; msUi.open = true; msUi.direct = direct;
    msUi.botTeamPick = PICK_RANDOM; msUi.botSkill = clampInt(difficulty, 0, SKILL_COUNT - 1);
    msUi.mapSel = -1; msUi.modeSel = -1; msUi.confirmFocus = 1;
    matchDraft = matchApplied;
    if (direct && state == ST_PLAY) { state = ST_PAUSE; mu.pausePage = 0; mu.confirm = 0; captureMouse(false); clearGameplayInput(); if (!mute) audio.play(SND_UI, .5f); }
}
void Game::matchModalClose() {
    const bool direct = msUi.direct;
    msUi.open = false;
    if (direct) { resumeFromPause(); }
    else { mu.pausePage = 0; mu.row = 1; mu.selY = -1; mu.pageT = 0; }
    if (!mute) audio.play(SND_UI, .5f);
}

void Game::matchModalFrame(float dt) {
    auto& u = msUi;
    u.openT += dt; u.flash = std::max(0.f, u.flash - dt);
    if (u.noticeT > 0) u.noticeT -= dt;
    POINT pt;
    if (hwnd && GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) { u.mx = (float)pt.x; u.my = (float)pt.y; }
    std::vector<Ctl> cs; Layout L;
    msBuild(*this, cs, L);
    auto click = [&](float vol = .4f) { if (!mute) audio.play(SND_UI_CLICK, vol); };
    // ---- confirm dialog owns input
    if (u.pendingConfirm) {
        if (pressed[VK_ESCAPE] || pressed['N']) { u.pendingConfirm = 0; click(); return; }
        if (pressed[VK_LEFT] || pressed[VK_RIGHT] || pressed[VK_TAB]) u.confirmFocus ^= 1;
        const float ui = L.ui, bw = 150 * ui, bh = 38 * ui, cx = L.x + L.w * .5f, by = L.y + L.h * .5f + 14 * ui;
        const bool overYes = u.mx >= cx - bw - 8 * ui && u.mx < cx - 8 * ui && u.my >= by && u.my < by + bh;
        const bool overNo = u.mx >= cx + 8 * ui && u.mx < cx + 8 * ui + bw && u.my >= by && u.my < by + bh;
        // Hover must not change the action Enter will confirm.
        bool yes = false, no = false;
        if (pressed[VK_RETURN]) { yes = u.confirmFocus == 0; no = !yes; }
        if (pressed[VK_LBUTTON]) { yes = overYes; no = overNo; }
        if (pressed['Y']) yes = true;
        if (yes || no) {
            const int c = u.pendingConfirm; u.pendingConfirm = 0; click();
            if (yes) {
                switch (c) {
                    case CF_RESTART_MATCH: msRestartMatch(); return;
                    case CF_RESTART_ROUND: msRestartRound(); msNotice("ROUND RESTARTING", true); matchModalClose(); return;
                    case CF_END: msEndMatch(); return;
                    case CF_MAP: { auto maps = msMapCandidates(*this); if (u.mapSel >= 0 && u.mapSel < (int)maps.size()) msChangeMap(maps[u.mapSel]); return; }
                    case CF_MODE: { auto m = msModeCandidates(*this); if (u.modeSel >= 0 && u.modeSel < (int)m.size()) msChangeMode(m[u.modeSel].first.first, m[u.modeSel].first.second); return; }
                    case CF_SCHEDULE: {
                        const auto maps=msMapCandidates(*this);
                        const auto modes=msModeCandidates(*this);
                        if(u.mapSel>=0&&u.mapSel<int(maps.size())&&u.modeSel>=0&&u.modeSel<int(modes.size())&&
                           scheduleMatchChange(maps[u.mapSel],modes[u.modeSel].first.first,u.changeDelay)) {
                            u.open=false;
                            resumeFromPause();
                        } else msNotice("UNABLE TO SCHEDULE MATCH CHANGE",false);
                        return;
                    }
                    case CF_CLEAR: { int n = msRemoveAllBots(); msNotice(std::to_string(n) + " BOT" + (n == 1 ? "" : "S") + " REMOVED", true); break; }
                }
            }
        }
        return;
    }
    if (pressed[VK_ESCAPE]) { matchModalClose(); return; }
    // click outside the panel closes it
    if (pressed[VK_LBUTTON] && (u.mx < L.x || u.mx > L.x + L.w || u.my < L.y + L.oy || u.my > L.y + L.h + L.oy)) { matchModalClose(); return; }
    for (int i = 0; i < 4; i++) if (pressed['1' + i]) { u.tab = i; u.scroll = 0; u.hover = -1; click(); return; }
    if (pressed['Q'] || pressed['E']) { u.tab = (u.tab + (pressed['E'] ? 1 : 3)) % 4; u.scroll = 0; u.hover = -1; click(); return; }
    if (mu.wheel) { u.scroll -= mu.wheel; mu.wheel = 0; }
    // hover / keyboard focus
    const bool moved = std::fabs(u.mx - mu.pmx) > .5f || std::fabs(u.my - mu.pmy) > .5f;
    mu.pmx = u.mx; mu.pmy = u.my;
    // Keep keyboard focus independent from the pointer. Click sets it below.
    auto step = [&](int dir) {
        int n = (int)cs.size(), i = u.hover;
        for (int k = 0; k < n; k++) { i = ((i < 0 ? (dir > 0 ? -1 : 0) : i) + dir + n) % n; if (cs[i].focusable() && cs[i].kind != K_TAB) { u.hover = i; return; } }
    };
    if (pressed[VK_DOWN]) step(1);
    if (pressed[VK_UP]) step(-1);
    int adjust = pressed[VK_RIGHT] ? 1 : pressed[VK_LEFT] ? -1 : 0;
    int act = pressed[VK_RETURN] ? 1 : 0;
    int target = -1; bool right = false;
    if (pressed[VK_LBUTTON]) for (int i = 0; i < (int)cs.size(); i++) if (cs[i].focusable() && cs[i].hit(u.mx, u.my)) { target = i; adjust = 0; act = 1; right = u.mx > cs[i].x + cs[i].w * .5f; u.hover = i; }
    if (pressed[VK_RBUTTON]) for (int i = 0; i < (int)cs.size(); i++) if (cs[i].focusable() && cs[i].hit(u.mx, u.my)) { target = i; adjust = -1; act = 0; u.hover = i; }
    if (target < 0 && (adjust || act) && u.hover >= 0 && u.hover < (int)cs.size()) { target = u.hover; right = adjust > 0; }
    if (target < 0 || (!adjust && !act)) return;
    Ctl c = cs[target];
    if (c.kind == K_TAB) { u.tab = c.id - C_TAB0; u.scroll = 0; u.hover = -1; click(); return; }
    if (!c.enabled) { if (!c.reason.empty() && (act || adjust)) msNotice(c.reason, false); return; }
    // mouse click on a choice: left half = previous, right half = next. Enter / right arrow = next.
    int dir = adjust ? adjust : (c.kind == K_CHOICE ? (pressed[VK_LBUTTON] ? (right ? 1 : -1) : 1) : 1);
    click();
    Config& d = matchDraft;
    auto cycle = [&](int v, int n) { return ((v + dir) % n + n) % n; };
    if (c.id >= M_MUT0 && c.id < M_MUT0 + mutators::COUNT) {
        if (state == ST_MENU) {   // locked after deploy, like Evolution Chaos
            const int bit = c.id - M_MUT0;
            d.mutatorMask ^= (1 << bit);
            d.mutatorMask = mutators::sanitizeMask(pvpSel, d.mutatorMask);
        }
        return;
    }
    if (c.id >= M_HOSTCFG0 && c.id < M_HOSTCFG0 + hostcfg::toggleCount()) {
        hostcfg::cycle(hostcfg::toggles()[c.id - M_HOSTCFG0], d, dir);   // draft only; APPLY persists + syncs
        return;
    }
    switch (c.id) {
        case B_TEAM: u.botTeamPick = cycle(u.botTeamPick, 3); break;
        case B_SKILL: u.botSkill = cycle(u.botSkill, SKILL_COUNT); break;
        case B_ADD: case B_ADD_A: case B_ADD_B: {
            std::string why;
            const int pick = c.id == B_ADD_A ? PICK_A : c.id == B_ADD_B ? PICK_B : u.botTeamPick;
            const bool savedBalance = matchApplied.autoBalance;
            if (c.id != B_ADD) matchApplied.autoBalance = false;       // an explicit team choice beats the balancer for this bot
            const int id = msAddBot(pick, u.botSkill, &why);
            matchApplied.autoBalance = savedBalance;
            if (id < 0) msNotice(why, false);
            else { const auto* p = pvpm.find(id); msNotice((gameMode==MODE_ZOMBIE?"ALLY "+std::to_string(id-19):p->name) + " ADDED" + (gameMode!=MODE_ZOMBIE&&pvpm.teamMode() ? std::string(" TO ") + pvpTeamName(p->team, pvpm.mode) : "") + " (" + skillName(u.botSkill) + ")", true); }
            break;
        }
        case B_REMOVE: {
            int newest = -1; for (const auto& b : botRoster) if (gameMode==MODE_ZOMBIE||pvpm.find(b.id)) newest = std::max(newest, b.id);
            if (newest >= 0) { std::string n = gameMode==MODE_ZOMBIE?"ALLY "+std::to_string(newest-19):pvpm.find(newest)->name; msRemoveBot(newest); msNotice(n + " REMOVED", true); }
            break;
        }
        case B_COUNT: {
            std::string why;
            if (dir > 0) { int id = msAddBot(u.botTeamPick, u.botSkill, &why); if (id < 0) msNotice(why, false); else msNotice("BOT COUNT " + std::to_string(msBotCount()), true); }
            else { int newest = -1; for (const auto& b : botRoster) if (gameMode==MODE_ZOMBIE||pvpm.find(b.id)) newest = std::max(newest, b.id); if (newest >= 0 && msRemoveBot(newest)) msNotice("BOT COUNT " + std::to_string(msBotCount()), true); }
            break;
        }
        case B_CLEAR: u.pendingConfirm = CF_CLEAR; u.confirmFocus = 1; break;
        case B_BALANCE: case M_BAL: d.autoBalance = !d.autoBalance; msNotice(std::string("AUTO BALANCE ") + (d.autoBalance ? "ON" : "OFF") + " - APPLY TO USE", true); break;
        case M_MAXP: d.maxPlayers = clampInt(d.maxPlayers + dir, PLAYERS_MIN, PLAYERS_MAX); break;
        case M_ROUND: d.roundSeconds = roundPresetValue(cycle(roundPresetIndex(d.roundSeconds), roundPresetCount())); break;
        case M_FREEZE: d.freezeSeconds = freezePresetValue(cycle(freezePresetIndex(d.freezeSeconds), freezePresetCount())); break;
        case M_FF: d.friendlyFire = !d.friendlyFire; break;
        case M_AMMO: d.infiniteAmmo = !d.infiniteAmmo; break;
        case M_STAMINA: {
            // arrow keys step by 1, mouse clicks by 5; NONE (0) .. 1..100 .. INFINITE (101) wraps around
            const int step = adjust ? 1 : 5, v = d.stamina;
            if (v >= STAMINA_INFINITE) d.stamina = dir > 0 ? STAMINA_NONE : STAMINA_DEFAULT;
            else if (v <= STAMINA_NONE && dir < 0) d.stamina = STAMINA_INFINITE;
            else d.stamina = clampInt(v + dir * step, STAMINA_NONE, STAMINA_INFINITE);
            break;
        }
        case M_EVO_GUNS: if(state==ST_MENU)d.evolutionGunsPerRotation=10*(1+(((d.evolutionGunsPerRotation/10-1+dir)%4+4)%4)); break;
        case M_INFECTION_PRESET: d.infectionRespawns = cycle(d.infectionRespawns,INFECTION_MAX_RESPAWNS+1); break;
        case M_INFECTION_RESCUE: d.infectionRescue = !d.infectionRescue; break;
        case M_CHRISTMAS_STAGES: d.christmasStageSelection = cycle(d.christmasStageSelection+1,4)-1; break;
        case M_EVO_RECON: if(state==ST_MENU)d.evolutionDogs=!d.evolutionDogs; break;
        case M_EVO_CHAOS: if(state==ST_MENU)d.evolutionChaos=!d.evolutionChaos; break;
        case M_WARM: d.infiniteWarmup = !d.infiniteWarmup; break;
        case M_CHEATS: d.cheats = !d.cheats; if (!d.cheats) d.godMode = false; break;
        case M_GOD: d.godMode = !d.godMode; break;
        case G_RESTART_MATCH: u.pendingConfirm = CF_RESTART_MATCH; u.confirmFocus = 1; break;
        case G_RESTART_ROUND: u.pendingConfirm = CF_RESTART_ROUND; u.confirmFocus = 1; break;
        case G_END: u.pendingConfirm = CF_END; u.confirmFocus = 1; break;
        case G_MAP: {
            int n = (int)msMapCandidates(*this).size();
            if(n)u.mapSel=cycle(u.mapSel,n);
            if(net.active())u.modeSel=-1;
            break;
        }
        case G_MODE: { int n = (int)msModeCandidates(*this).size(); if (n) u.modeSel = cycle(u.modeSel, n); break; }
        case G_MAP_GO: u.pendingConfirm = CF_MAP; u.confirmFocus = 1; break;
        case G_MODE_GO: u.pendingConfirm = CF_MODE; u.confirmFocus = 1; break;
        case G_DELAY: u.changeDelay=5*(1+cycle(u.changeDelay/5-1,6)); break;
        case G_SCHEDULE: u.pendingConfirm=CF_SCHEDULE; u.confirmFocus=1; break;
        case F_APPLY: msApplyDraft(); break;
        case F_RESET: msResetDraft(); break;
        case F_CLOSE: matchModalClose(); return;
        default:
            if (c.kind == K_TEAMROW) {
                const int pid = atoi(c.reason.c_str());
                const bool bot = c.danger;
                if (adjust < 0 && bot && pressed[VK_RBUTTON]) { std::string n = c.label; msRemoveBot(pid); msNotice(n + " KICKED", true); }
                else if (pid == pvpLocalId()) { if (msSwitchLocalTeam()) msNotice(net.active()&&!net.isHost()?"TEAM CHANGE REQUESTED FROM HOST":"TEAM CHANGED", true); }
                else { const auto* p = pvpm.find(pid); if (p && msSetBotTeam(pid, p->team ? 0 : 1)) msNotice(c.label + " MOVED TO " + pvpTeamName(pvpm.find(pid)->team, pvpm.mode), true); }
            }
            break;
    }
}

void Game::matchModalDraw() {
    auto& u = msUi;
    std::vector<Ctl> cs; Layout L;
    msBuild(*this, cs, L);
    const float W = (float)width, H = (float)height, ui = L.ui, a = L.alpha;
    auto mul = [&](Vec4 c, float k = 1) { c.w *= a * k; return c; };
    // dimmed, vignetted backdrop (the frozen game shows through)
    hud.rect(0, 0, W, H, Vec4(.004f, .008f, .008f, .62f * a));
    hud.rect(0, 0, W, H * .12f, Vec4(0, 0, 0, .25f * a)); hud.rect(0, H * .88f, W, H * .12f, Vec4(0, 0, 0, .25f * a));
    const float x = L.x, y = L.y + L.oy;
    hud.rect(x - 3 * ui, y - 3 * ui, L.w + 6 * ui, L.h + 6 * ui, Vec4(0, 0, 0, .45f * a));
    hud.rect(x - ui, y - ui, L.w + 2 * ui, L.h + 2 * ui, mul(LINE));
    hud.rect(x, y, L.w, L.h, mul(PANEL));
    // header
    hud.rect(x, y, L.w, 62 * ui, mul(PANEL2));
    hud.rect(x, y, 5 * ui, 62 * ui, mul(ACCENT));
    hud.rect(x, y + 62 * ui - ui, L.w, ui, mul(LINE));
    hud.text(fontBig, x + 24 * ui, y + 10 * ui, .46f * ui, mul(INK), net.active()&&!net.isHost()?"MATCH SETTINGS / VIEW ONLY":"HOST MATCH SETTINGS");
    std::string sub = pvpOn() ? std::string(PVP_MODE_NAMES[pvpm.mode]) : std::string(MODE_NAMES[(int)gameMode]);
    sub += "  /  " + std::string(mapDisplayName((int)mapIndex));
    if (pvpOn() && !net.active()) sub += "  /  " + std::to_string(msBotCount() + 1) + " PLAYERS";
    hud.text(fontSmall, x + 24 * ui, y + 40 * ui, .36f * ui, mul(DIM), sub);
    const std::string hint = "F8 / ESC CLOSE";
    hud.text(fontSmall, x + L.w - 20 * ui - fontSmall.measure(hint, .34f * ui), y + 22 * ui, .34f * ui, mul(DIM), hint);
    auto textMid = [&](const Ctl& c, float scale, float tx, const Vec4& col, const std::string& s) {
        float gh = fontSmall.glyphs['H' - 32].h * scale;
        hud.text(fontSmall, tx, c.y + (c.h - gh) * .5f, scale, col, s);
    };
    for (int i = 0; i < (int)cs.size(); i++) {
        const Ctl& c = cs[i];
        const bool hov = c.focusable()&&(i==u.hover||c.hit(u.mx,u.my));
        const float s = .40f * ui;
        switch (c.kind) {
            case K_TAB: {
                Vec4 f = c.on ? Vec4(.11f, .095f, .06f, 1) : hov ? PANEL2 : Vec4(.04f, .052f, .047f, 1);
                hud.rect(c.x, c.y, c.w, c.h, mul(f));
                hud.rect(c.x, c.y + c.h - 3 * ui, c.w, 3 * ui, mul(c.on ? ACCENT : LINE));
                float tw = fontSmall.measure(c.label, s);
                textMid(c, s, c.x + (c.w - tw) * .5f, mul(c.on ? ACCENT : hov ? INK : DIM), c.label);
                break;
            }
            case K_HEADER:
                textMid(c, .34f * ui, c.x, mul(ACCENT, .9f), c.label);
                hud.rect(c.x + fontSmall.measure(c.label, .34f * ui) + 10 * ui, c.y + c.h * .5f, c.w - fontSmall.measure(c.label, .34f * ui) - 10 * ui, ui, mul(LINE));
                break;
            case K_INFO: textMid(c, .36f * ui, c.x, mul(c.tint), c.label); break;
            case K_TEAMROW: {
                hud.rect(c.x, c.y, c.w, c.h, mul(hov ? Vec4(.085f, .10f, .09f, 1) : PANEL2, c.enabled ? 1.f : .7f));
                hud.rect(c.x, c.y, 4 * ui, c.h, mul(c.tint));
                textMid(c, s, c.x + 14 * ui, mul(c.on ? ACCENT : INK), c.label);
                const std::string tag = c.value;
                textMid(c, .36f * ui, c.x + c.w * .36f, mul(c.danger ? Vec4(.7f, .8f, .95f, 1) : c.on ? ACCENT : DIM), tag);
                if (c.enabled) { const std::string act = c.danger ? "CLICK: SWAP TEAM   RMB: KICK" : "CLICK: SWITCH TEAM"; textMid(c, .32f * ui, c.x + c.w - fontSmall.measure(act, .32f * ui) - 10 * ui, mul(hov ? INK : DIM, .85f), act); }
                break;
            }
            default: {   // button / choice / toggle rows
                const bool isBtn = c.kind == K_BUTTON;
                Vec4 fill = hov && c.enabled ? Vec4(.105f, .125f, .11f, 1) : PANEL2;
                if (isBtn && c.on) fill = Vec4(.19f, .12f, .05f, 1);
                hud.rect(c.x, c.y, c.w, c.h, mul(fill, c.enabled ? 1.f : .55f));
                Vec4 edge = hov && c.enabled ? ACCENT : c.changed ? Vec4(.95f, .62f, .24f, .65f) : LINE;
                hud.rect(c.x, c.y, c.w, ui, mul(edge)); hud.rect(c.x, c.y + c.h - ui, c.w, ui, mul(edge));
                hud.rect(c.x, c.y, ui, c.h, mul(edge)); hud.rect(c.x + c.w - ui, c.y, ui, c.h, mul(edge));
                if (c.changed) hud.rect(c.x, c.y, 4 * ui, c.h, mul(ACCENT));
                Vec4 txt = !c.enabled ? mul(DIM, .55f) : c.danger && isBtn ? mul(BAD) : c.tint.x < .99f || c.tint.z < .99f ? mul(c.tint) : mul(INK);
                if (isBtn && c.value.empty()) {
                    float tw = fontSmall.measure(c.label, s);
                    textMid(c, s, c.x + (c.w - tw) * .5f, txt, c.label);
                } else {
                    textMid(c, s, c.x + 14 * ui, txt, c.label);
                    if (c.kind == K_TOGGLE) {
                        const float bw = 64 * ui, bx = c.x + c.w - bw - 12 * ui, by = c.y + 7 * ui, bh = c.h - 14 * ui;
                        hud.rect(bx, by, bw, bh, mul(c.on ? Vec4(.30f, .20f, .07f, 1) : Vec4(.06f, .075f, .07f, 1), c.enabled ? 1.f : .5f));
                        hud.rect(bx + (c.on ? bw * .5f : 0), by, bw * .5f, bh, mul(c.on ? ACCENT : Vec4(.28f, .33f, .30f, 1), c.enabled ? 1.f : .5f));
                        float tw = fontSmall.measure(c.value, .32f * ui);
                        hud.text(fontSmall, bx + (c.on ? bw * .25f : bw * .75f) - tw * .5f, by + (bh - fontSmall.glyphs['H' - 32].h * .32f * ui) * .5f, .32f * ui, mul(Vec4(.04f, .05f, .05f, 1)), c.value);
                    } else if (c.kind == K_CHOICE) {
                        const float vw = fontSmall.measure(c.value, s), cx = c.x + c.w - 220 * ui;
                        textMid(c, s, cx + (200 * ui - vw) * .5f, c.enabled ? mul(c.changed ? ACCENT : INK) : mul(DIM, .55f), c.value);
                        if (c.enabled) { textMid(c, s, cx - 6 * ui, mul(hov ? ACCENT : DIM), "<"); textMid(c, s, cx + 200 * ui + 4 * ui, mul(hov ? ACCENT : DIM), ">"); }
                    }
                }
                if (hov && !c.enabled && !c.reason.empty()) {
                    float tw = fontSmall.measure(c.reason, .32f * ui);
                    hud.rect(c.x + c.w - tw - 22 * ui, c.y + 2 * ui, tw + 16 * ui, c.h - 4 * ui, mul(Vec4(.12f, .04f, .03f, 1)));
                    textMid(c, .32f * ui, c.x + c.w - tw - 14 * ui, mul(BAD), c.reason);
                }
                break;
            }
        }
    }
    // footer status
    {
        const float fy = L.footY;
        hud.rect(x, fy, L.w, ui, mul(LINE));
        const bool dirty = matchDraft != matchApplied;
        std::string status = u.noticeT > 0 ? u.notice : dirty ? "UNSAVED CHANGES - PRESS APPLY" : (matchApplied == Config() ? "DEFAULT MATCH SETTINGS" : "CUSTOM SETTINGS ACTIVE");
        Vec4 col = u.noticeT > 0 ? (u.noticeGood ? GOOD : BAD) : dirty ? ACCENT : DIM;
        if (u.noticeT > 0 && u.flash > 0) col = INK;
        hud.text(fontSmall, x + 150 * ui, fy + 20 * ui, .36f * ui, mul(col), status);
    }
    // confirmation dialog
    if (u.pendingConfirm) {
        hud.rect(0, 0, W, H, Vec4(0, 0, 0, .5f));
        const float dw = 520 * ui, dh = 150 * ui, dx = (W - dw) * .5f, dy = L.y + L.h * .5f - 40 * ui;
        hud.rect(dx - ui, dy - ui, dw + 2 * ui, dh + 2 * ui, ACCENT);
        hud.rect(dx, dy, dw, dh, PANEL);
        hud.centered(fontBig, W * .5f, dy + 12 * ui, .34f * ui, BAD, "CONFIRM");
        hud.centered(fontSmall, W * .5f, dy + 52 * ui, .38f * ui, INK, confirmText(u.pendingConfirm));
        const float bw = 150 * ui, bh = 38 * ui, by = L.y + L.h * .5f + 14 * ui, cx = W * .5f;
        for (int k = 0; k < 2; k++) {
            const float bx = k == 0 ? cx - bw - 8 * ui : cx + 8 * ui;
            const bool foc = u.confirmFocus == k;
            hud.rect(bx, by, bw, bh, foc ? (k == 0 ? Vec4(.30f, .10f, .08f, 1) : Vec4(.12f, .15f, .13f, 1)) : PANEL2);
            hud.rect(bx, by, bw, ui, foc ? ACCENT : LINE); hud.rect(bx, by + bh - ui, bw, ui, foc ? ACCENT : LINE);
            hud.centered(fontSmall, bx + bw * .5f, by + (bh - fontSmall.glyphs['H' - 32].h * .4f * ui) * .5f, .4f * ui, k == 0 ? BAD : INK, k == 0 ? "YES" : "NO");
        }
    }
}
