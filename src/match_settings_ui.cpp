// MATCH SETTINGS as a uikit screen: RULES, PLAYERS AND BOTS, HOST ACTIONS. Only what the current mode uses is listed.
// Before a match a change counts at once; during one it waits for APPLY, because it affects everybody. What a control
// does lives in match_settings_game.cpp. Opened from setup, the lobby, the pause menu, the results screen and with F8.
#include "game.h"
#include "menu_internal.h"
#include "menu_layout.h"
#include "mode_catalog.h"
#include "guide.h"
#include "mapdef.h"
#include "ui/ui_widgets.h"
#include <algorithm>
#include <cmath>

using namespace matchset;
using uikit::Control;
using uikit::Event;
using uikit::Rect;
namespace T = uitheme;

namespace {
enum Id {
    R_PLAYERS = 1, R_TIME, R_FREEZE, R_FRIENDLY, R_AMMO, R_STAMINA, R_WARMUP, R_BALANCE, R_SWITCH, R_RESPAWNS, R_STAGES, R_EVO_GUNS, R_EVO_RECON,
    R_EVO_CHAOS, R_EVO_SLAP, R_EVO_GOLD, R_EVO_BOX, R_EVO_BOOST, R_CHEATS, R_GOD, R_POWER0 /* .. +IPW_COUNT */,
    R_MUSIC_BOX = 40, R_PARANOIA, R_CAMP_LIGHTS, R_LAST_BOOST, R_HEART, R_BELL, R_HOUR,
    B_COUNT = 50, B_SKILL, B_TEAM, B_CLEAR, P_ROW, P_TEAM, P_REMOVE,
    H_RESTART = 70, H_ROUND, H_END, H_MODE, H_MAP, H_DELAY, H_START,
    F_APPLY = 90, F_RESET, F_BACK, F_TAB0 = 100
};
enum { ASK_RESTART = 1, ASK_ROUND, ASK_END, ASK_START, ASK_CLEAR, ASK_KICK = 100 };
const char* const TABS[3] = {"RULES", "PLAYERS AND BOTS", "HOST ACTIONS"};
enum { TAB_RULES, TAB_PLAYERS, TAB_HOST };

struct Rule {
    int id = 0;
    std::string label, help;
    std::vector<std::string> options;   // empty: a switch
    int index = 0;                      // chosen option, or 0 / 1
    bool changed = false, pending = false, enabled = true;   // differs from the default / from what is applied
    std::string why;
};
std::string clockText(int s) { return std::to_string(s / 60) + ":" + (s % 60 < 10 ? "0" : "") + std::to_string(s % 60); }

void setRule(Config& d, int id, int v) {
    switch (id) {
        case R_PLAYERS: d.maxPlayers = PLAYERS_MIN + v; break;
        case R_TIME: d.roundSeconds = roundPresetValue(v); break;
        case R_FREEZE: d.freezeSeconds = freezePresetValue(v); break;
        case R_FRIENDLY: d.friendlyFire = v != 0; break;
        case R_AMMO: d.infiniteAmmo = v != 0; break;
        case R_STAMINA: d.stamina = v; break;
        case R_WARMUP: d.infiniteWarmup = v != 0; break;
        case R_BALANCE: d.autoBalance = v != 0; break;
        case R_SWITCH: d.allowTeamSwitch = v != 0; break;
        case R_RESPAWNS: d.infectionRespawns = v; break;
        case R_STAGES: d.christmasStageSelection = v - 1; break;
        case R_EVO_GUNS: d.evolutionGunsPerRotation = 20 + 10 * v; break;
        case R_EVO_RECON: d.evolutionDogs = v != 0; break;
        case R_EVO_CHAOS: d.evolutionChaos = v != 0; break;
        case R_EVO_SLAP: d.evolutionSlap = v != 0; break;
        case R_EVO_GOLD: d.evolutionGold = v != 0; break;
        case R_EVO_BOX: d.evolutionBox = v != 0; break;
        case R_EVO_BOOST: d.evolutionBoost = v != 0; break;
        case R_CHEATS: d.cheats = v != 0; if (!v) d.godMode = false; break;
        case R_GOD: d.godMode = v != 0; break;
        case R_MUSIC_BOX: d.infectionExtras = (d.infectionExtras & ~IXR_MUSIC_BOX) | (v ? IXR_MUSIC_BOX : 0); break;
        case R_CAMP_LIGHTS: d.infectionExtras = (d.infectionExtras & ~IXR_CAMP_LIGHTS) | (v ? IXR_CAMP_LIGHTS : 0); break;
        case R_LAST_BOOST: d.infectionExtras = (d.infectionExtras & ~IXR_LAST_BOOST) | (v ? IXR_LAST_BOOST : 0); break;
        case R_HEART: d.infectionExtras = (d.infectionExtras & ~IXR_HEART) | (v ? IXR_HEART : 0); break;
        case R_BELL: d.infectionExtras = (d.infectionExtras & ~IXR_BELL) | (v ? IXR_BELL : 0); break;
        case R_HOUR: d.infectionExtras = (d.infectionExtras & ~IXR_HOUR) | (v ? IXR_HOUR : 0); break;
        case R_PARANOIA: d.infectionExtras = (d.infectionExtras & ~(3 * IXR_PARANOIA)) | std::clamp(v, 0, 3) * IXR_PARANOIA; break;
        default: if (id >= R_POWER0 && id < R_POWER0 + IPW_COUNT) d.infectionPowers = (d.infectionPowers & ~(1 << (id - R_POWER0))) | ((v ? 1 : 0) << (id - R_POWER0)); break;
    }
}
}

struct MatchModalAccess : uikit::Screen {
    static int matchMode(const Game& g) { return g.pvpOn() ? g.pvpm.mode : g.gameMode == MODE_DEATHMATCH ? g.pvpSel : -1; }

    // The rules the mode really uses, in the order they are shown.
    static std::vector<Rule> rulesFor(const Game& g, const Config& d) {
        const Config& a = g.matchApplied; const Config def;
        const int mode = matchMode(g);
        const bool pvp = mode >= 0, zombie = !pvp && g.gameMode == MODE_ZOMBIE, infection = mode == PVP_INFECTION, playing = g.state != ST_MENU;
        const ModeUse use = modeUse(pvp ? MODE_DEATHMATCH : g.gameMode, mode);
        const bool sides = pvp && use.teams && mode != PVP_DEATH_RACE;
        std::vector<Rule> out;
        auto add = [&](int id, const char* label, const char* help, auto Config::* field) -> Rule& {
            Rule r; r.id = id; r.label = label; r.help = help;
            r.index = (int)(d.*field); r.changed = d.*field != def.*field; r.pending = d.*field != a.*field;
            out.push_back(r); return out.back();
        };
        if (infection) {
            Rule& r = add(R_RESPAWNS, "ZOMBIE RESPAWNS", "How many times each zombie may come back in one round. During a match this counts from the next round.", &Config::infectionRespawns);
            for (int i = 0; i <= INFECTION_MAX_RESPAWNS; i++) r.options.push_back(std::to_string(i));
            const auto extra = [&](int id, const char* label, const char* help, int now, int applied, int standard) -> Rule& {
                Rule p; p.id = id; p.label = label; p.help = help; p.index = now; p.changed = now != standard; p.pending = now != applied;
                out.push_back(p); return out.back();
            };
            const auto bit = [](const Config& c, int b) { return c.infectionExtras & b ? 1 : 0; };
            const auto wait = [](const Config& c) { return c.infectionExtras / IXR_PARANOIA & 3; };
            extra(R_HEART, "DECOY HEARTBEAT", "Each human can throw two beating hearts per match. For 10 seconds the infected see a human there. Whoever attacks it is stunned and lit up for everyone.", bit(d, IXR_HEART), bit(a, IXR_HEART), 1);
            extra(R_BELL, "THE BELL", "One church bell stands on the map. A human who holds E on it for 4 seconds takes every infected power away for 12 seconds. Everyone hears it. Twice per match.", bit(d, IXR_BELL), bit(a, IXR_BELL), 1);
            extra(R_HOUR, "HUNTER'S HOUR", "If no human is lost for 90 seconds, the infected glow, slow down and lose two lives per death for 15 seconds.", bit(d, IXR_HOUR), bit(a, IXR_HOUR), 1);
            extra(R_MUSIC_BOX, "MUSIC BOX", "Each infected may throw one Music Box per match. It blinds nearby humans every 8 seconds for 24 seconds until somebody carries it away. Never against the last survivor.", bit(d, IXR_MUSIC_BOX), bit(a, IXR_MUSIC_BOX), 1);
            extra(R_PARANOIA, "PARANOIA", "Humans who stay inside one 10 metre area this long see their teammates as infected for 10 seconds, and again after every further period.", wait(d), wait(a), 2).options = {"OFF", "AFTER 30 SECONDS", "AFTER 1 MINUTE", "AFTER 2 MINUTES"};
            extra(R_CAMP_LIGHTS, "CAMPING WEAKENS LIGHTS", "After 30 seconds inside one 10 metre area, flashlights fail more often and new flares burn half as long.", bit(d, IXR_CAMP_LIGHTS), bit(a, IXR_CAMP_LIGHTS), 1);
            extra(R_LAST_BOOST, "LAST SURVIVOR BOOST", "The last survivor gets endless stamina, flares that recharge, and a flashlight nobody can put out. No Mind Controller while two or more infected hunt them.", bit(d, IXR_LAST_BOOST), bit(a, IXR_LAST_BOOST), 1);
            static const char* const names[IPW_COUNT] = {"ANTIDOTE GUN", "LAST STAND", "SIREN", "UV LAMP", "ALPHA", "BLACKOUT", "CORPSE NEST"};
            for (int i = 0; i < IPW_COUNT; i++) {
                Rule p; p.id = R_POWER0 + i; p.label = std::string("POWER: ") + names[i];
                p.help = "Comeback powers appear when one side falls behind. Switch off the ones you do not want in your match.";
                p.index = d.infectionPowers >> i & 1; p.changed = !p.index; p.pending = p.index != (a.infectionPowers >> i & 1);
                out.push_back(p);
            }
        }
        if (mode == PVP_EVOLUTION) {
            Rule& guns = add(R_EVO_GUNS, "GUNS PER ROTATION", "The ladder is two rotations of this many random guns, then the final katana.", &Config::evolutionGunsPerRotation);
            guns.options = {"20", "30", "40"}; guns.index = (d.evolutionGunsPerRotation - 20) / 10;
            add(R_EVO_RECON, "RECON GADGET", "Drones scan from the air. Dogs have three charges per life, must reach a target to reveal it and can be shot.", &Config::evolutionDogs).options = {"DRONES", "TRACKER DOGS"};
            add(R_EVO_CHAOS, "ARENA CHAOS", "Timed arena events: low gravity, launch pads and faster reloads.", &Config::evolutionChaos);
            add(R_EVO_SLAP, "SLAP OF SHAME", "A melee kill sends the victim back one gun. The slapper gets health and a full magazine, not a new gun.", &Config::evolutionSlap);
            add(R_EVO_GOLD, "GOLDEN KATANA", "Whoever reaches the katana turns gold, runs faster and is marked through walls for everybody.", &Config::evolutionGold);
            add(R_EVO_BOX, "MYSTERY BOX", "A box drops from the sky. The first player to touch it opens it: a gift, a joke or a trap.", &Config::evolutionBox);
            add(R_EVO_BOOST, "UNDERDOG BOOSTS", "Players far behind the leader get a random power now and then.", &Config::evolutionBoost);
            for (size_t i = out.size() - 7; i < out.size(); i++) { out[i].enabled = !playing; out[i].why = "CHOSEN BEFORE THE MATCH STARTS"; }
        }
        if (mode == PVP_CHRISTMAS) {
            Rule& r = add(R_STAGES, "CHRISTMAS STAGES", "Play the whole campaign or a single stage. During a match this counts after a restart.", &Config::christmasStageSelection);
            for (int i = -1; i < 3; i++) r.options.push_back(christmasStageSelectionName(i));
            r.index++;
        }
        if (g.msHasTimeLimit()) {
            Rule& r = add(R_TIME, mode == PVP_SND ? "ROUND TIME" : "MATCH TIME", "How long it lasts. The default is the time this map was made for.", &Config::roundSeconds);
            for (int i = 0; i < roundPresetCount(); i++) r.options.push_back(i ? clockText(roundPresetValue(i)) : "MAP DEFAULT");
            r.index = roundPresetIndex(d.roundSeconds);
        }
        if (mode == PVP_SND) {
            Rule& r = add(R_FREEZE, "FREEZE TIME", "Seconds everyone stands still at the start of a round.", &Config::freezeSeconds);
            for (int i = 0; i < freezePresetCount(); i++) r.options.push_back(i ? std::to_string(freezePresetValue(i)) + " S" : "MAP DEFAULT");
            r.index = freezePresetIndex(d.freezeSeconds);
        }
        if (pvp || zombie) {
            Rule& r = add(R_PLAYERS, "MAXIMUM PLAYERS", "People and bots together. Extra bots leave when people need their place.", &Config::maxPlayers);
            for (int i = PLAYERS_MIN; i <= PLAYERS_MAX; i++) r.options.push_back(std::to_string(i));
            r.index -= PLAYERS_MIN;
        }
        if (sides) {
            if (mode != PVP_KNOCKOUT) add(R_FRIENDLY, "FRIENDLY FIRE", "Your shots and explosives hurt your own team.", &Config::friendlyFire);
            add(R_BALANCE, "AUTO TEAM BALANCE", "Moves bots so both teams stay within one player of each other.", &Config::autoBalance);
            add(R_SWITCH, "ALLOW TEAM SWITCHING", "Players may change sides during the match.", &Config::allowTeamSwitch);
        }
        if (!infection) add(R_AMMO, "INFINITE AMMO", "Magazines never run dry.", &Config::infiniteAmmo);
        add(R_STAMINA, "STAMINA", "Sprint, slide and dash energy for everybody. 0 turns sprinting off, all the way right never tires.", &Config::stamina);
        if (pvp && mode != PVP_TRAIN && mode != PVP_CHRISTMAS && mode != PVP_DEATH_RACE && !infection)
            add(R_WARMUP, "INFINITE WARMUP", "No clock and no score limit: the match goes on until the host ends it.", &Config::infiniteWarmup);
        if (!g.net.active()) {
            add(R_CHEATS, "CHEATS", "For private matches without other people.", &Config::cheats);
            if (d.cheats) add(R_GOD, "GOD MODE", "You take no damage.", &Config::godMode);
        }
        std::string why;
        if (!g.msSettingsEditable(&why)) for (Rule& r : out) { r.enabled = false; r.why = why; }
        return out;
    }

    Game& g;
    std::vector<Control> shown;
    int pvp = -1, pve = MODE_SURVIVAL, map = 0;   // the match picked on HOST ACTIONS
    explicit MatchModalAccess(Game& game) : g(game) {
        pvp = matchMode(g); pve = pvp >= 0 ? MODE_DEATHMATCH : g.gameMode; map = g.mapIndex;
    }
    bool live() const { return g.state != ST_MENU; }
    bool results() const { return g.pvpOn() && g.pvpm.over; }
    bool host() const { return !g.net.active() || g.net.isHost(); }
    float scale() const { return uiScale((float)g.width, (float)g.height); }
    float top() const { return 134 * scale(); }
    float bottom() const { return g.height - 132 * scale(); }

    bool dirty() const override { return live() && host() && g.matchDraft != g.matchApplied; }
    bool save() override { g.msApplyDraft(); return true; }
    void discard() override { g.matchDraft = g.matchApplied; }

    std::vector<int> tabs() const {
        std::vector<int> out;
        if (!results()) { out.push_back(TAB_RULES); if (g.pvpOn() || (live() && g.gameMode == MODE_ZOMBIE)) out.push_back(TAB_PLAYERS); }
        if (live() && host() && (!g.net.active() || g.pvpOn())) out.push_back(TAB_HOST);
        return out;
    }
    std::string modeText(int p, int e) const { return modeName(p >= 0 ? MODE_DEATHMATCH : e, p); }

    void build(uikit::Frame& f, float W, float) override {
        const float s = scale(), m = 48 * s, side = 280 * s, rh = 50 * s, x = m + side + 24 * s, w = std::min(W * 0.70f - x, 900 * s);
        const auto sections = tabs();
        if (std::find(sections.begin(), sections.end(), g.msUi.tab) == sections.end()) g.msUi.tab = sections.front();
        if (!host()) g.matchDraft = g.matchApplied;
        for (int i = 0; i < (int)sections.size(); i++) {
            Control& c = f.add(uikit::TAB, F_TAB0 + sections[i], {m, top() + i * rh, side, rh - 6 * s}, TABS[sections[i]]);
            c.selected = g.msUi.tab == sections[i];
        }
        int first = 0;
        float y = 0;
        std::vector<Control> rows;
        auto row = [&](uikit::Kind kind, int id, const std::string& label, int value = 0) -> Control& {
            Control c; c.kind = kind; c.action = id; c.value = value; c.label = label; c.rect = {0, y, w, rh - 5 * s}; c.region = 0;
            y += rh; rows.push_back(c);
            if (!first && kind != uikit::LABEL) first = id;
            return rows.back();
        };
        if (g.msUi.tab == TAB_RULES) {
            for (const Rule& r : rulesFor(g, g.matchDraft)) {
                Control& c = row(r.id == R_STAMINA ? uikit::SLIDER : r.options.empty() ? uikit::TOGGLE : uikit::DROPDOWN, r.id, r.label + (r.pending && live() ? "  *" : ""));
                c.enabled = r.enabled; c.selected = r.changed; c.options = r.options; c.index = r.index; c.amount = r.index ? 1.f : 0.f;
                if (r.id == R_STAMINA) {
                    c.amount = r.index / (float)STAMINA_INFINITE; c.step = 1.f / STAMINA_INFINITE;
                    c.detail = r.index <= STAMINA_NONE ? "OFF" : r.index >= STAMINA_INFINITE ? "INFINITE" : std::to_string(r.index) + "%";
                }
            }
        } else if (g.msUi.tab == TAB_PLAYERS) buildPlayers(row, rows, s, w);
        else buildHost(row);
        uikit::ScrollRegion& area = state.region(0, {x, top(), w, bottom() - top()}, y);
        for (Control& c : rows) { const Rect r = c.rect; c.rect = area.place(r.x, r.y, r.w, r.h); f.controls.push_back(c); }

        const float ay = g.height - 118 * s, ah = 52 * s;
        float ax = m;
        auto button = [&](int id, const char* label, float bw) -> Control& { Control& c = f.add(uikit::BUTTON, id, {ax, ay, bw * s, ah}, label); ax += (bw + 12) * s; return c; };
        if (g.msUi.tab == TAB_RULES && host()) {
            if (live()) { Control& c = button(F_APPLY, "APPLY CHANGES", 300); c.enabled = dirty(); c.selected = dirty(); c.tooltip = dirty() ? "" : "NOTHING CHANGED YET"; }
            button(F_RESET, "RESET TO DEFAULTS", 300);
        }
        button(F_BACK, "BACK", 180);
        if (!state.focusAction || uikit::findControl(f.controls, state.focusAction, state.focusValue) < 0) state.focus(first ? first : F_BACK);
        shown = f.controls;
    }

    template <class Row> void buildPlayers(Row& row, std::vector<Control>& rows, float s, float w) {
        const Config& a = g.matchApplied;
        const bool zombie = !g.pvpOn(), team = !zombie && g.pvpm.teamMode() && !g.infectionOn();
        if (g.msBotsAvailable() && !results()) {
            const int cap = botCap(g.infectionOn() ? std::min(a.maxPlayers, 8) : a.maxPlayers, g.msHumanCount());
            Control& c = row(uikit::DROPDOWN, B_COUNT, zombie ? "SQUADMATES" : "BOTS");
            for (int i = 0; i <= cap; i++) c.options.push_back(std::to_string(i));
            c.index = std::min(cap, g.msBotCount());
            Control& k = row(uikit::DROPDOWN, B_SKILL, "SKILL OF NEW BOTS");
            for (const char* n : SKILL_NAMES) k.options.push_back(n);
            k.index = g.msUi.botSkill;
            if (team && !a.autoBalance) {
                Control& t = row(uikit::DROPDOWN, B_TEAM, "TEAM OF NEW BOTS");
                t.options = {pvpTeamName(0, g.pvpm.mode), pvpTeamName(1, g.pvpm.mode), "SMALLER TEAM"}; t.index = g.msUi.botTeamPick;
            }
            if (g.msBotCount() > 0) row(uikit::BUTTON, B_CLEAR, zombie ? "REMOVE ALL SQUADMATES" : "REMOVE ALL BOTS");
        }
        auto buttons = [&](int id, bool canSwitch, bool canRemove) {     // on the row just added
            const Rect r = rows.back().rect;
            float x = r.right();
            auto small = [&](int action, const char* label, float bw) {
                Control c; c.action = action; c.value = id; c.label = label; c.region = 0; x -= bw * s; c.rect = {x, r.y, (bw - 6) * s, r.h}; rows.push_back(c);
            };
            Control& line = rows.back();
            line.rect.w = r.w - ((canRemove ? 120 : 0) + (canSwitch ? 170 : 0)) * s;
            if (canRemove) small(P_REMOVE, "REMOVE", 120);
            if (canSwitch) small(P_TEAM, "SWITCH TEAM", 170);
        };
        (void)w;
        if (zombie) {
            for (const auto& b : g.botRoster) {
                row(uikit::LIST_ITEM, P_ROW, "ALLY " + std::to_string(b.id - BOT_ID_BASE + 1), b.id).detail = skillName(b.skill);
                buttons(b.id, false, true);
            }
            return;
        }
        std::vector<const PvpPlayer*> list;
        for (const auto& p : g.pvpm.pl) if (p.present) list.push_back(&p);
        std::stable_sort(list.begin(), list.end(), [&](const PvpPlayer* x, const PvpPlayer* y) { return team && x->team != y->team ? x->team < y->team : x->id < y->id; });
        const bool sides = team && a.allowTeamSwitch && !g.infectionOn() && !g.deathRaceOn() && !(g.pvpm.mode == PVP_SND && g.pvpm.ms.roundLive);
        for (const PvpPlayer* p : list) {
            const bool me = p->id == g.pvpLocalId(), bot = !me && !g.net.findById(p->id) && p->id >= BOT_ID_BASE;
            Control& c = row(uikit::LIST_ITEM, P_ROW, p->name + (me ? " (YOU)" : ""), p->id);
            c.detail = (team ? std::string(pvpTeamName(p->team, g.pvpm.mode)) + "  " : "") + (bot ? skillName(g.pvpBotSkill(p->id)) : "") + "  " + std::to_string(p->kills) + " / " + std::to_string(p->deaths);
            c.selected = me;
            buttons(p->id, (me && sides) || (host() && team && (bot ? g.msBotsAvailable() : g.net.isHost() && sides)), host() && !me);
        }
    }

    template <class Row> void buildHost(Row& row) {
        const bool pending = g.matchChange.active();
        if (!results()) {
            row(uikit::BUTTON, H_RESTART, "RESTART MATCH").enabled = !pending;
            if (g.msRoundBased()) row(uikit::BUTTON, H_ROUND, "RESTART ROUND");
            if (g.pvpOn() && !g.huntOn()) row(uikit::BUTTON, H_END, "END MATCH NOW");
        }
        const auto modes = g.msModeChoices();
        if (modes.empty()) { row(uikit::LABEL, 0, g.gameMode == MODE_EXTRACTION ? "THE CAMPAIGN HAS ITS OWN MAP AND RULES" : "THE MODE CANNOT CHANGE IN THIS SESSION"); return; }
        row(uikit::LABEL, 0, results() ? "NEXT MATCH" : "PLAY SOMETHING ELSE");
        int at = -1;
        for (int i = 0; i < (int)modes.size(); i++) if (modes[i].first == pvp && (pvp >= 0 || modes[i].second == pve)) at = i;
        if (at < 0) { at = 0; pvp = modes[0].first; pve = modes[0].second; }
        Control& c = row(uikit::DROPDOWN, H_MODE, "GAME MODE");
        for (const auto& m : modes) c.options.push_back(modeText(m.first, m.second));
        c.index = at; c.enabled = !pending;
        const auto maps = g.msMapChoices(pvp, pve);
        if (std::find(maps.begin(), maps.end(), map) == maps.end()) map = maps.empty() ? g.mapIndex : maps.front();
        Control& d = row(uikit::DROPDOWN, H_MAP, "MAP");
        for (int m : maps) { if (m == map) d.index = (int)d.options.size(); d.options.push_back(mapDisplayName(m)); }
        d.enabled = !pending && maps.size() > 1; d.tooltip = pending ? "" : maps.size() < 2 ? "THE ONLY MAP FOR THIS MODE" : "";
        if (g.net.active() && !results()) {
            Control& t = row(uikit::DROPDOWN, H_DELAY, "COUNTDOWN FOR EVERYONE");
            for (int i = 1; i <= 6; i++) t.options.push_back(std::to_string(i * 5) + " SECONDS");
            t.index = g.msUi.changeDelay / 5 - 1; t.enabled = !pending;
        }
        Control& go = row(uikit::BUTTON, H_START, "START " + modeText(pvp, pve) + " ON " + mapDisplayName(map));
        const bool same = pvp == matchMode(g) && (pvp >= 0 || pve == g.gameMode) && map == (int)g.mapIndex;
        go.enabled = !pending && (!same || results()); go.selected = go.enabled;
        go.tooltip = pending ? "A CHANGE IS ALREADY COUNTING DOWN" : same ? "THIS IS WHAT YOU ARE PLAYING - USE RESTART MATCH" : "";
    }

    // ---- events
    void changed() { if (!live()) { g.msApplyDraft(); g.msUi.noticeT = 0; } }     // nobody is playing yet: it counts at once
    void ask(int token, const std::string& title, const std::string& body, const std::string& yes) { state.dialog = uikit::confirmDialog(token, title, body, yes, true); }
    void botCount(int want) {
        std::string why;
        for (int guard = 0; guard < PLAYERS_MAX && g.msBotCount() < want; guard++) if (g.msAddBot(g.msUi.botTeamPick, g.msUi.botSkill, &why) < 0) { g.msNotice(why, false); return; }
        while (g.msBotCount() > want) {
            int newest = -1;
            for (const auto& b : g.botRoster) if (!g.pvpOn() || g.pvpm.find(b.id)) newest = std::max(newest, b.id);
            if (newest < 0 || !g.msRemoveBot(newest)) return;
        }
    }
    void switchTeam(int id) {
        const PvpPlayer* p = g.pvpm.find(id);
        if (!p) return;
        const std::string name = p->name;
        if (id == g.pvpLocalId()) { if (g.msSwitchLocalTeam()) g.msNotice(host() ? "TEAM CHANGED" : "TEAM CHANGE REQUESTED FROM HOST"); return; }
        const bool ok = g.net.findById(id) ? g.msSwitchPlayerTeam(id, p->team ? 0 : 1) : g.msSetBotTeam(id, p->team ? 0 : 1);
        if (ok) g.msNotice(name + " MOVED TO " + pvpTeamName(g.pvpm.find(id)->team, g.pvpm.mode));
    }
    void event(uikit::Stack& stack, const Event& e) override {
        const int a = e.action;
        if (e.type == Event::BACK) { stack.back(); return; }
        if (e.type == Event::DIALOG) {
            if (e.value != uikit::DLG_YES) return;
            if (a == ASK_RESTART) { g.msRestartMatch(); return; }
            if (a == ASK_ROUND) { if (g.msRestartRound()) g.matchModalClose(); return; }
            if (a == ASK_END) { g.msEndMatch(); return; }
            if (a == ASK_START) { if (!g.msChangeMatch(pvp, pve, map)) g.msNotice("THAT MATCH COULD NOT START", false); return; }
            if (a == ASK_CLEAR) { g.msNotice(std::to_string(g.msRemoveAllBots()) + " REMOVED"); return; }
            if (a >= ASK_KICK) g.net.kick(a - ASK_KICK, false, "REMOVED BY HOST");
            return;
        }
        if (e.type == Event::CHANGE) {
            if (a == B_COUNT) botCount(e.index);
            else if (a == B_SKILL) g.msUi.botSkill = e.index;
            else if (a == B_TEAM) g.msUi.botTeamPick = e.index;
            else if (a == H_MODE) { const auto modes = g.msModeChoices(); if (e.index < (int)modes.size()) { pvp = modes[e.index].first; pve = modes[e.index].second; } }
            else if (a == H_MAP) { const auto maps = g.msMapChoices(pvp, pve); if (e.index < (int)maps.size()) map = maps[e.index]; }
            else if (a == H_DELAY) g.msUi.changeDelay = 5 * (e.index + 1);
            else for (const Rule& r : rulesFor(g, g.matchDraft)) if (r.id == a && r.enabled) {
                setRule(g.matchDraft, a, a == R_STAMINA ? (int)std::lround(e.amount * STAMINA_INFINITE) : r.options.empty() ? !r.index : e.index);
                changed(); break;
            }
            return;
        }
        if (e.type != Event::ACTIVATE) return;
        if (a >= F_TAB0 && a < F_TAB0 + 3) { g.msUi.tab = a - F_TAB0; for (auto& r : state.regions) r.offset = 0; return; }
        switch (a) {
            case F_BACK: stack.back(); break;
            case F_APPLY: g.msApplyDraft(); break;
            case F_RESET: g.msResetDraft(); changed(); break;
            case P_TEAM: switchTeam(e.value); break;
            case P_REMOVE:
                if (g.net.findById(e.value)) { ask(ASK_KICK + e.value, "REMOVE PLAYER?", "They will be disconnected.", "REMOVE"); break; }
                if (g.msRemoveBot(e.value)) g.msNotice("BOT REMOVED");
                break;
            case B_CLEAR: ask(ASK_CLEAR, "REMOVE ALL BOTS?", "They leave the match at once.", "REMOVE"); break;
            case H_RESTART: ask(ASK_RESTART, "RESTART THE MATCH?", "Scores and progress are lost.", "RESTART"); break;
            case H_ROUND: ask(ASK_ROUND, "RESTART THE ROUND?", "Everyone starts the round again.", "RESTART"); break;
            case H_END: ask(ASK_END, "END THE MATCH?", "Whoever leads now wins.", "END MATCH"); break;
            case H_START:
                if (results()) { if (!g.msChangeMatch(pvp, pve, map)) g.msNotice("THAT MATCH COULD NOT START", false); }
                else ask(ASK_START, "START " + modeText(pvp, pve) + "?", g.net.active() ? "The running match ends for everyone when the countdown is over." : "The running match ends.", "START");
                break;
        }
    }

    void paint(uikit::Painter& p) override {
        const float s = p.s, m = 48 * s, side = 280 * s, x = std::min(p.W * 0.70f, m + side + 24 * s + 900 * s) + 28 * s, w = p.W - x - m;
        p.hud.rect(0, 0, p.W, p.H, T::alpha(T::BACKGROUND, 0.97f));
        p.text(m, 26 * s, T::TYPE_TITLE, T::INK, results() ? "NEXT MATCH" : live() ? "MATCH SETTINGS" : "MATCH RULES", 0, true);
        std::string sub = modeText(matchMode(g), g.gameMode) + "  /  " + mapDisplayName(g.mapIndex);
        if (!host()) sub += "  /  ONLY THE HOST CAN CHANGE THESE";
        else if (dirty()) sub += "  /  CHANGES WAIT FOR APPLY";
        else if (const int n = g.msRulesChanged()) sub += "  /  " + std::to_string(n) + (n == 1 ? " RULE CHANGED" : " RULES CHANGED");
        else sub += "  /  DEFAULT RULES";
        p.text(m, 82 * s, T::TYPE_LABEL, dirty() ? T::AMBER : T::DIM, sub, p.W * 0.6f);
        if (g.msUi.noticeT > 0) p.text(p.W * 0.62f, 42 * s, T::TYPE_LABEL, g.msUi.noticeGood ? T::GREEN : T::RED, g.msUi.notice, p.W * 0.38f - m);
        const Rect panel = {x, top(), w, bottom() - top()};
        p.hud.rect(panel.x, panel.y, panel.w, panel.h, T::alpha(T::PANEL, 0.92f));
        const int at = state.described(shown), id = at >= 0 ? shown[at].action : 0;
        std::string head, body, extra;
        if (id == H_MODE || id == H_MAP || id == H_START) {
            GuideText text = id == H_MAP ? mapGuideText(map) : modeGuideText(pvp >= 0 ? MODE_DEATHMATCH : pve, pvp, map, &g.matchApplied);
            if (id != H_MAP) text.facts = std::string("ON ") + mapDisplayName(map);
            guidePanel(p, panel, id == H_MAP ? RID_MAP0 + map : pvp >= 0 ? 500 + pvp : RID_MODE0 + pve, map, text);
            return;
        }
        for (const Rule& r : rulesFor(g, g.matchDraft)) if (r.id == id) {
            head = r.label; body = r.help;
            for (const Rule& q : rulesFor(g, Config())) if (q.id == id)
                extra = "DEFAULT: " + (id == R_STAMINA ? std::string("100%") : q.options.empty() ? std::string(q.index ? "ON" : "OFF") : q.options[clampInt(q.index, 0, (int)q.options.size() - 1)]);
            if (!r.enabled) body += " " + r.why + ".";
        }
        switch (id) {
            case B_COUNT: head = "BOTS"; body = "How many fight in this match. They join or leave at once."; break;
            case B_SKILL: head = "SKILL OF NEW BOTS"; body = "Bots already in the match keep their skill."; break;
            case B_TEAM: head = "TEAM OF NEW BOTS"; body = "Where the next bot you add goes."; break;
            case P_ROW: case P_TEAM: case P_REMOVE: head = "PLAYERS"; body = "Kills and deaths are shown next to each name."; break;
            case H_RESTART: head = "RESTART MATCH"; body = "Same mode, same map, scores back to zero."; break;
            case H_ROUND: head = "RESTART ROUND"; body = "The round starts again. The score stays."; break;
            case H_END: head = "END MATCH NOW"; body = "Goes to the results. Whoever leads wins."; break;
            case H_DELAY: head = "COUNTDOWN"; body = "Everyone sees this countdown before the new match starts."; break;
            case F_RESET: head = "RESET TO DEFAULTS"; body = "Every rule goes back to normal."; break;
        }
        if (head.empty()) { head = "MATCH RULES"; body = "A green edge marks a rule that differs from the default."; }
        p.text(x + 14 * s, top() + 14 * s, T::TYPE_HEADING, T::INK, head, w - 28 * s);
        const float used = p.wrapped({x + 14 * s, top() + 58 * s, w - 28 * s, panel.h - 120 * s}, T::TYPE_BODY, T::DIM, body);
        if (!extra.empty()) p.text(x + 14 * s, top() + 78 * s + used, T::TYPE_LABEL, T::AMBER, extra, w - 28 * s);
    }
};

std::vector<std::pair<int, int>> Game::msModeChoices() const {   // (pvp mode or -1, game mode)
    std::vector<std::pair<int, int>> out;
    if (gameMode == MODE_EXTRACTION || (net.active() && (!net.isHost() || !pvpOn()))) return out;
    for (int m = 0; m < PVP_COUNT; m++)
        if (!pvpModeRetired(m) && !msMapChoices(m, MODE_DEATHMATCH).empty()) out.push_back({m, MODE_DEATHMATCH});
    if (!net.active()) { out.push_back({-1, MODE_SURVIVAL}); out.push_back({-1, MODE_ZOMBIE}); }
    return out;
}
std::vector<int> Game::msMapChoices(int pvpMode, int pveMode) const {
    std::vector<int> out;
    if (pvpMode < 0) return modeMaps(pveMode, -1);
    for (int m : modeMaps(MODE_DEATHMATCH, pvpMode)) if (!net.active() || canScheduleMatchChange(m, pvpMode)) out.push_back(m);
    return out;
}
int Game::msRulesChanged() const {
    int n = 0;
    for (const Rule& r : MatchModalAccess::rulesFor(*this, matchApplied)) n += r.changed;
    return n;
}

void Game::matchModalOpen(bool direct) {
    const int tab = msUi.tab;
    msUi = MatchUi(); msUi.tab = tab; msUi.open = true; msUi.direct = direct;
    msUi.botTeamPick = PICK_RANDOM; msUi.botSkill = clampInt(difficulty, 0, SKILL_COUNT - 1);
    matchDraft = matchApplied;
    msUi.stack = std::make_shared<uikit::Stack>();
    msUi.stack->push(std::unique_ptr<uikit::Screen>(new MatchModalAccess(*this)));
    if (direct && state == ST_PLAY) { state = ST_PAUSE; mu.pausePage = 0; mu.confirm = 0; captureMouse(false); clearGameplayInput(); if (!mute) audio.play(SND_UI, .5f); }
}
void Game::matchModalClose() {
    const bool direct = msUi.direct;
    msUi.open = false;
    matchDraft = matchApplied;
    if (direct) resumeFromPause();
    else if (pauseMenuOpen()) { mu.pausePage = 0; mu.selY = -1; mu.pageT = 0; }
    if (!mute) audio.play(SND_UI, .5f);
}
void Game::matchModalBack() {                // F8: like Back, so unapplied changes are asked about
    if (msUi.stack) msUi.stack->back();
    if (!msUi.stack || msUi.stack->empty()) matchModalClose();
}
void Game::matchModalFrame(float dt) {
    if (!msUi.stack || msUi.stack->empty()) { matchModalClose(); return; }
    if (msUi.noticeT > 0) msUi.noticeT -= dt;
    POINT pt;
    if (hwnd && GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) { mu.mx = (float)pt.x; mu.my = (float)pt.y; }
    uikit::Input in = uikit::gatherInput(keys, pressed, clicked, mu.mx, mu.my, mu.wheel, dt, (float)width, (float)height);
    mu.wheel = 0;
    const int wasd[4][2] = {{'W', VK_UP}, {'S', VK_DOWN}, {'A', VK_LEFT}, {'D', VK_RIGHT}};
    for (auto& k : wasd) in.pressed[k[1]] = in.pressed[k[1]] || pressed[k[0]];
    const auto stack = msUi.stack;           // starting a match resets msUi while the event is still being handled
    const uikit::Event e = stack->update(in);
    uikit::playCue(audio, e.cue, mute);
    if (msUi.open && stack->empty()) matchModalClose();
}
void Game::matchModalDraw() {
    if (!msUi.stack) return;
    uikit::Painter painter(hud, fontSmall, fontBig, (float)width, (float)height);
    uikit::paintStack(painter, *msUi.stack);
}
