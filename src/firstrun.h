#pragma once
#include <string>
#define BREACH_VER_MAJOR 1
#define BREACH_VER_MINOR 0
#define BREACH_VER_PATCH 0
#define BREACH_VERSION_STR "1.0.0"

int  firewallRuleState();   // 0 present, 1 missing, -1 unknown
// First-run / crash notice, shown in game (class_flow.cpp). Nothing elevated runs unless the player chooses it.
struct FirstRunNotice { bool show = false, firstRun = false, askFirewall = false; std::string title, body, script; };
FirstRunNotice firstRunPrepare(bool firstRun, bool crashed, int width, int height, int quality, const char* gpu);
void firstRunFinish(const FirstRunNotice& notice, bool allowFirewall);   // remembers the answer: asked once

struct UpdateCfg { bool enabled = false; std::string url = "https://example.invalid/breach/version.json"; };   // OFF by default
UpdateCfg updateCfgLoad();
void updateCfgSave(const UpdateCfg& c);
bool updateParseVersion(const char* json, int v[3]);
bool updateIsNewer(const int a[3], const int cur[3]);
int  updateCheckRun();      // network only when breach_update.cfg has enabled=1

// crash.cpp
void crashSetGpuInfo(const char* vendor, const char* renderer, const char* version);
bool crashPreviousRunCrashed(std::string& summary);   // true once after a crash: the report is archived to breach_crash_prev.log
