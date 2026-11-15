// Optional headless CPU benchmark: Breach.exe --pvp-perf-test --mute.
// Times the real Game::update, including authored collision, AI, combat and FX.
// No render/demo shortcut, graphics context, audio device, sleeps or FPS claims.
// Optional filters: MW4_PVP_PERF_MAP / MODE / BOTS (numeric registry IDs).
// MW4_PVP_PERF_WALK=1 additionally drives short forward/backward walking cycles.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <windows.h>
#define private public
#include "game.h"
#undef private
#include "mapdef.h"

namespace {
constexpr int WARMUP = 120, SAMPLES = 600;
constexpr float STEP = 1.f / 60.f;

struct RestoreGlobals {
    prog::Profile profile = prog::g_prof;
    Settings settings = g_set;
    bool dirty = prog::g_profDirty, readOnly = prog::g_profReadOnly;
    ~RestoreGlobals() {
        prog::g_prof = profile;
        prog::g_profDirty = dirty;
        prog::g_profReadOnly = readOnly;
        g_set = settings;
    }
};

bool selected(const char* key, int value) {
    const char* filter = std::getenv(key);
    return !filter || !*filter || std::atoi(filter) == value;
}

bool finite(const Vec3& p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

double percentile(const std::vector<double>& sorted, double fraction) {
    const size_t index = std::min(sorted.size() - 1,
        (size_t)std::max(0, (int)std::ceil(sorted.size() * fraction) - 1));
    return sorted[index];
}
}

int runPvpPerfTests(Game&) {
    RestoreGlobals restore;
    prog::g_prof = prog::Profile();
    prog::g_profReadOnly = true;
    prog::g_prof.activeClass = -1;
    prog::g_prof.inventory.active = -1;
    // Saved bindings and loadouts must not alter the benchmark workload.
    settingsDefaultKeys();
    g_set.primary = 0;
    g_set.skin = 0;
    int failures = 0, scenarios = 0;
    auto check = [&](bool ok, const char* name) {
        logLine("[pvpperf] %s %s", ok ? "PASS" : "FAIL", name);
        if (!ok) ++failures;
    };
    LARGE_INTEGER frequency{};
    check(QueryPerformanceFrequency(&frequency) && frequency.QuadPart > 0,
        "high-resolution CPU timing is available");
    if (frequency.QuadPart <= 0) return failures;
    check(wglGetCurrentContext() == nullptr && !glGenVertexArrays,
        "standalone headless benchmark has no graphics context");
    if (wglGetCurrentContext() || glGenVertexArrays) return failures;

    const char* walkEnv = std::getenv("MW4_PVP_PERF_WALK");
    const bool walk = walkEnv && std::atoi(walkEnv) != 0;
    const struct Scenario { int map, mode; } cases[] = {
        {11, PVP_TDM}, {23, PVP_TDM}, {25, PVP_CASTEL},
        {11, PVP_EVOLUTION}, {24, PVP_WW2}
    };
    logLine("[pvpperf] real update CPU only; dt=1/60 warmup=%d samples=%d walk=%d; local observer protected; no render/audio/LAN measurements",
        WARMUP, SAMPLES, walk ? 1 : 0);

    for (const auto& scenario : cases) for (int wantedBots : {0, 7}) {
        if (!selected("MW4_PVP_PERF_MAP", scenario.map) ||
            !selected("MW4_PVP_PERF_MODE", scenario.mode) ||
            !selected("MW4_PVP_PERF_BOTS", wantedBots)) continue;
        ++scenarios;
        auto fixture = std::make_unique<Game>();
        Game& g = *fixture;
        g.mapIndex = scenario.map;
        g.gameMode = MODE_PRACTICE;
        g.pvpSel = scenario.mode;
        g.mute = true;
        g.demo = false;
        g.hostilesEnabled = false;
        g.difficulty = DIFF_REGULAR;
        g.applyDifficulty();
        g.playerName = "PERF_OBSERVER";
        logLine("[pvpperf] setup map=%d (%s) mode=%s bots=%d",
            scenario.map, mapDisplayName(scenario.map), PVP_MODE_NAMES[scenario.mode], wantedBots);
        // Map construction and its collision/nav/ballistic builds are deliberately
        // outside the samples: this measures match stutter rather than load time.
        rnd01Seed(0x4b8219u + (unsigned)scenario.map * 31u + scenario.mode);
        g.buildLevel();
        g.resetGame();
        g.state = ST_PLAY;
        g.clearGameplayInput();
        const bool started = g.pvpStart(scenario.mode);
        check(started && g.pvpOn() && g.pvpm.mode == scenario.mode,
            "authored PvP match starts in the requested mode");
        if (!started) continue;
        g.pvpBotCount = wantedBots;
        g.startPvpBots();
        int actors = 0;
        for (const auto& enemy : g.enemies) if (enemy.pvpBotId) ++actors;
        check(actors == wantedBots && g.msBotCount() == wantedBots,
            "requested real PvP bot roster and bodies exist");
        // Only protect the observer. Other actors retain ordinary attack,
        // damage, death, objective, weapon progression and respawn behavior.
        if (auto* local = g.pvpm.find(g.pvpLocalId())) local->protectUntil = 100000.f;
        g.spawnShield = 100000.f;

        std::vector<double> samples;
        samples.reserve(SAMPLES);
        std::map<int, std::pair<Vec3, int>> previous;
        std::set<int> movedActors;
        double distance = 0, total = 0;
        bool validPositions = true;
        int deadFrames = 0, endedFrames = 0;
        const float beginTime = g.gameTime;
        for (int frame = 0; frame < WARMUP + SAMPLES; ++frame) {
            g.frameTime = STEP;
            ++g.frameNo;
            if (walk) {
                g.keys[g_set.key[ACT_FORWARD]] = frame % 120 < 60;
                g.keys[g_set.key[ACT_BACK]] = frame % 120 >= 60;
            }
            LARGE_INTEGER before{}, after{};
            if (frame >= WARMUP) QueryPerformanceCounter(&before);
            g.update(STEP);
            if (frame >= WARMUP) {
                QueryPerformanceCounter(&after);
                const double ms = 1000.0 * (after.QuadPart - before.QuadPart) / frequency.QuadPart;
                samples.push_back(ms);
                total += ms;
                if (g.state != ST_PLAY) ++deadFrames;
                if (g.pvpm.over) ++endedFrames;
            }
            // Verification stays outside the timed region. Exclude spawn jumps
            // from distance: movement must come from a living bot's same life.
            validPositions &= finite(g.player.pos) && std::isfinite(g.player.health);
            for (const auto& enemy : g.enemies) if (enemy.pvpBotId) {
                validPositions &= finite(enemy.pos) && std::isfinite(enemy.health);
                auto old = previous.find(enemy.pvpBotId);
                if (frame >= WARMUP && enemy.alive && old != previous.end() && old->second.second == enemy.pvpBotLife) {
                    const float travelled = length(enemy.pos - old->second.first);
                    distance += travelled;
                    if (travelled > .0001f) movedActors.insert(enemy.pvpBotId);
                }
                previous[enemy.pvpBotId] = std::make_pair(enemy.pos, enemy.pvpBotLife);
            }
        }
        int plans = 0, shots = 0, deaths = 0, live = 0;
        actors = 0;
        for (const auto& enemy : g.enemies) if (enemy.pvpBotId) {
            ++actors;
            plans += enemy.plans;
            shots += enemy.presentation.shot;
            if (enemy.alive) ++live;
        }
        for (const auto& participant : g.pvpm.pl) deaths += participant.deaths;
        std::sort(samples.begin(), samples.end());
        logLine("[pvpperf] RESULT map=%d mode=%d bots=%d walk=%d n=%d avg_ms=%.4f p95_ms=%.4f p99_ms=%.4f max_ms=%.4f sim_s=%.4f state=%d over=%d actors=%d live=%d moved=%d distance_m=%.2f plans=%d shots=%d deaths=%d inactive_frames=%d ended_frames=%d",
            scenario.map, scenario.mode, wantedBots, walk ? 1 : 0, (int)samples.size(),
            total / samples.size(), percentile(samples, .95), percentile(samples, .99), samples.back(),
            g.gameTime - beginTime, (int)g.state, g.pvpm.over ? 1 : 0, actors, live,
            (int)movedActors.size(), distance, plans, shots, deaths, deadFrames, endedFrames);
        check(samples.size() == SAMPLES && std::fabs(g.gameTime - beginTime - STEP * (WARMUP + SAMPLES)) < .01f,
            "all warmup and measured real updates advance simulation time");
        check(validPositions && deadFrames == 0 && endedFrames == 0 && g.pvpOn() && g.pvpm.mode == scenario.mode,
            "measurement remains a finite, active, living-player match");
        check(actors == wantedBots && (!wantedBots || (!movedActors.empty() && plans > 0)),
            "bot scenario exercises real movement and path planning");
        g.clearGameplayInput();
        g.pvpStop();
    }
    check(scenarios > 0, "at least one benchmark scenario selected");
    logLine("[pvpperf] complete scenarios=%d failures=%d; wall times are reported, never threshold-asserted", scenarios, failures);
    return failures;
}
