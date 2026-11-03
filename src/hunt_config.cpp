#include "hunt.h"
#include <cmath>
#include <fstream>
#include <sstream>

bool huntValidateRules(const HuntRules& r,std::string& error){
    const float values[]={r.preparation,r.active,r.escalation,r.extraction,r.hunterHealth,r.hunterArmor,r.survivorHealth,r.hunterSpeed,r.survivorSpeed,r.downedHealth,r.bleedSeconds,r.reviveSeconds,r.medicReviveSeconds,r.reviveHealth,r.reviveRange,r.crawlSpeed,r.extractionHold,r.extractionRadius,r.extractionVertical,r.thermalRadius,r.thermalSeconds,r.thermalRecharge,r.scannerRadius,r.scannerCooldown,r.evidenceSeconds,r.empCooldown,r.shockCooldown,r.overdriveCooldown,r.empRadius,r.empSeconds,r.shockRadius,r.shockSeconds,r.overdriveSeconds,r.classCooldown,r.medicHeal,r.trapDamage,r.trapRadius};
    for(float v:values)if(!std::isfinite(v)||v<=0||v>3600){error="Hunt values must be finite, positive and bounded";return false;}
    if(r.minimumPlayers<2||r.maximumPlayers>8||r.minimumPlayers>r.maximumPlayers||r.total()>3600||r.total()<60||r.extractionHold>r.extraction||r.hunterHealth>2000||r.hunterArmor>2000||r.survivorHealth>200||r.hunterSpeed>1.5f||r.survivorSpeed>1.5f||r.crawlSpeed>.4f||r.reviveRange>3||r.reviveHealth>r.survivorHealth){error="Hunt configuration violates gameplay limits";return false;}
    for(int n:{r.engineerTraps,r.medicCharges,r.technicianCharges,r.reconCharges,r.scoutCharges})if(n<0||n>6){error="Hunt class charges must be between zero and six";return false;}
    error.clear();return true;
}
HuntRules huntLoadRules(){
    HuntRules r;std::ifstream file("assets/hunt/rules.cfg");if(!file)file.open("../assets/hunt/rules.cfg");
    struct Value{const char* name;float* value;};
    Value values[]={{"preparation",&r.preparation},{"active",&r.active},{"escalation",&r.escalation},{"extraction",&r.extraction},{"hunter_health",&r.hunterHealth},{"hunter_armor",&r.hunterArmor},{"survivor_health",&r.survivorHealth},{"hunter_speed",&r.hunterSpeed},{"survivor_speed",&r.survivorSpeed},{"downed_health",&r.downedHealth},{"bleed_seconds",&r.bleedSeconds},{"revive_seconds",&r.reviveSeconds},{"medic_revive_seconds",&r.medicReviveSeconds},{"revive_health",&r.reviveHealth},{"revive_range",&r.reviveRange},{"crawl_speed",&r.crawlSpeed},{"extraction_hold",&r.extractionHold},{"extraction_radius",&r.extractionRadius},{"extraction_vertical",&r.extractionVertical},{"thermal_radius",&r.thermalRadius},{"thermal_seconds",&r.thermalSeconds},{"thermal_recharge",&r.thermalRecharge},{"scanner_radius",&r.scannerRadius},{"scanner_cooldown",&r.scannerCooldown},{"evidence_seconds",&r.evidenceSeconds},{"emp_cooldown",&r.empCooldown},{"shock_cooldown",&r.shockCooldown},{"overdrive_cooldown",&r.overdriveCooldown},{"emp_radius",&r.empRadius},{"emp_seconds",&r.empSeconds},{"shock_radius",&r.shockRadius},{"shock_seconds",&r.shockSeconds},{"overdrive_seconds",&r.overdriveSeconds},{"class_cooldown",&r.classCooldown},{"medic_heal",&r.medicHeal},{"trap_damage",&r.trapDamage},{"trap_radius",&r.trapRadius}};
    std::string line;while(std::getline(file,line)){std::istringstream in(line);std::string key,extra;float value;if(!(in>>key>>value)||key[0]=='#'||in>>extra||!std::isfinite(value)||std::fabs(value)>100000)continue;for(auto& v:values)if(key==v.name)*v.value=value;
        if(key=="minimum_players")r.minimumPlayers=(int)value;if(key=="maximum_players")r.maximumPlayers=(int)value;
        if(key=="engineer_traps")r.engineerTraps=(int)value;if(key=="medic_charges")r.medicCharges=(int)value;if(key=="technician_charges")r.technicianCharges=(int)value;if(key=="recon_charges")r.reconCharges=(int)value;if(key=="scout_charges")r.scoutCharges=(int)value;
    }
    std::string error;return huntValidateRules(r,error)?r:HuntRules();
}
