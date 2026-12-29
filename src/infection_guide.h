// What the INFECTION GUIDE page in Settings says. Keep in step with the rules.
#pragma once

struct InfectionGuideEntry { const char* group; const char* name; const char* text; };
static const InfectionGuideEntry INFECTION_GUIDE[] = {
    {"THE MATCH", "HOW TO WIN", "One player starts infected, and everyone the infected catch joins them. Survivors win by outlasting the clock. The infected win by catching everyone. Each infected has a limited number of respawns."},
    {"INFECTED FORMS", "RUNNER", "100 health. The fastest form, with endless stamina. Rally Howl calls the other infected."},
    {"INFECTED FORMS", "BILEWEAVER", "125 health. Throws poison that leaves a damaging pool where it lands."},
    {"INFECTED FORMS", "IRONHIDE", "700 health. Slow, three claw hits kill, and headshots on it do half damage. Rally Howl calls the other infected."},
    {"INFECTED FORMS", "SCREAMER", "140 health. Three screams per life, each showing the infected where the humans are for 3 seconds. Locked while the infected outnumber the humans."},
    {"INFECTED FORMS", "HARPY", "125 health. Very high jumps, no fall damage and endless stamina. Four claws kill. Rally Howl calls the other infected."},
    {"INFECTED FORMS", "TELEPORTER", "135 health. Two short teleports per life that land next to a human."},
    {"INFECTED FORMS", "KNIGHTMARE", "160 health. A grappling hook that swings, clings to walls and breaches through windows."},
    {"INFECTED FORMS", "CEILING STALKER", "120 health. Crawls on walls and ceilings, claws from them and pounces. Three hits kill."},
    {"INFECTED FORMS", "MIND CONTROLLER", "140 health. Takes control of a human for 2 seconds, then recharges for 40. Not available when one human is left."},
    {"INFECTED FORMS", "SHAPE SHIFTER", "125 health. Disguises itself as a living human. It cannot attack while disguised. One claw kills."},
    {"INFECTED FORMS", "SWAPPER", "150 health, two claws kill. Once per match, swaps with a random human, even one who is alone."},
    {"INFECTED FORMS", "LISTENER", "150 health, fast, no ability. Four claws kill. Killed, it bursts and poisons the open area around it for 5 seconds, up to 20 m. Walls stop it. The poison deals 5 damage a second."},
    {"SURVIVOR TOOLS", "FLASHLIGHT AND FLARES", "Your flashlight can fail in the dark. Flares light an area for a short time."},
    {"SURVIVOR TOOLS", "LAST LIGHT", "10 seconds of night vision, then a 30 second recharge. Press Y to select it."},
    {"SURVIVOR TOOLS", "THE BELL", "Hold E on the Bell for 4 seconds and no infected has a power for 12 seconds. Twice per match."},
    {"COMEBACK POWERS", "LAST STAND", "For the last survivor. Every third kill heals you fully and stuns the infected around you."},
    {"COMEBACK POWERS", "BLACKOUT", "The infected press B and spend 3 respawns to cut the lights for 10 seconds."},
    {"PRESSURE", "MUSIC BOX", "Each infected may throw one per match with M. Every 8 seconds it blinds humans within 20 m, even through walls, until the round ends. Near it you hear footsteps and growls that are not there. It cannot be broken; a human can carry it away with E."},
    {"PRESSURE", "CAMPING AND PARANOIA", "Staying within 10 metres for too long makes your flashlight fail more often and new flares burn half as long. Later your nerves go too."},
    {"PRESSURE", "LAST SURVIVOR", "The last survivor gets 150 health, endless stamina, flares that recharge and a flashlight nobody can put out."},
};
constexpr int INFECTION_GUIDE_COUNT = sizeof INFECTION_GUIDE / sizeof INFECTION_GUIDE[0];
