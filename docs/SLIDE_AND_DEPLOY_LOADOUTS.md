# Movement and deployment loadouts

This delivery merges main through `5ded993` into `graphics-overhaul`, including
the articulated operator hands and Rocket Riot updates. It keeps the 77-weapon
roster and the host-selected Evolution rotations. The separate main working
folder is not used for builds or changes.

## Controls and behavior

- **Shift + forward, then C:** start a grounded crouch slide after reaching
  running speed. The slide lasts at most 0.72 seconds, costs stamina, has a
  1.25-second retrigger interval and adds no velocity. Ground friction slows it;
  jumping, leaving the ground, roots, water, ladders and blocked movement end
  it. Standing up still requires headroom. Hunt retains its existing movement
  validation and does not enable the slide.
- **Fire while running:** retain movement while the weapon returns from its
  sprint pose. Weapon-specific sprint-to-fire delay, ammunition, recoil and
  fire cadence still apply. Burst fire no longer cancels every sprint frame.
  ADS retains its existing sprint restriction. Both hands follow the shared
  weapon root through sprint, firing and the low slide pose.
- The former default **C throwing knife** moves to **L**. A custom binding
  that already uses L receives another free key; other custom bindings remain
  intact. Slide is rebindable in Controls.
- **X:** open the field weapon browser. Tap X to select with the pointer, or
  hold it for quick selection. **Q/E** changes category; wheel or arrows selects
  a weapon; Enter/click or releasing held X equips it. The
  browser shows the current ammunition and deployed configured weapons. It
  never applies a new saved build or refills ammunition during a life.
- **Armory:** use the category rail and denser weapon cards, or press **/**
  and type a weapon name. Enter finishes searching; Delete clears the query.
  Assign primary/secondary with the existing buttons or **1/2**. The saved
  loadout cards remain available at the bottom; Gunsmith keeps its attachments
  and 3D preview.
- **While dead, L or click the loadout panel:** optionally open the deployment
  Armory. Select or edit a
  saved loadout, return with Esc, then press **Space** to request deployment.
  Opening the editor does not change the corpse, current ammunition or life.
  Space belongs to the editor while it is open, including the rename field.
  Networking, match clocks and spectator rendering continue in the background.
- Dead spectators can continue to use the existing free-camera/follow controls;
  the same camera background is also available offline. The editor temporarily
  owns camera input and returns to the death screen when closed.

Evolution, WWII, Hunt, Rocket Riot, Juggernaut, throwing-knife mode and Extraction
retain their assigned weapons or equipment rules; the deployment Armory is
unavailable there. Evolution still ends on Katana after two host-configured
20/30/40-gun rotations. Round-based waiting and special-mode respawn rules are
preserved.
Rocket Riot and Juggernaut keep their existing two-second automatic respawns;
ordinary editable-loadout PvP waits for the player's deployment request.

## Hand materials

Main supplies five sculpted, articulated glove and sleeve variants with albedo,
normal and roughness atlases. This branch also connects those atlases to the
external weapon PBR shader used by the normal renderer. The operator path
decodes the albedo and samples textile/leather roughness separately from weapon
ORM maps. Gun rendering resets the operator atlas mode before binding its own
materials. The existing fallback shader retains main's hand material path.

## Interface review

| Before | After | Why |
| --- | --- | --- |
| Long field weapon strip | Category browser with ammunition and stats | Limit the visible list while retaining access to carried weapons |
| Large collection cards | Denser cards and weapon-name search | Reduce browsing across the 77-weapon collection |
| Menu-only loadout editing | Optional Armory over the spectator background | Prepare the next deployment without leaving the match |
| Respawn key shared with combat UI | Editor consumes input until closed | Prevent accidental deployment during loadout editing |

The deployment/loadout pattern is informed by EA's
[Battlefield loadout guide](https://help.ea.com/en/articles/battlefield/battlefield-6/how-to-build-loadouts/).
BREACH retains its own native interface, art, gameplay and mode restrictions.

## Validation boundary

The user requested no additional gameplay tests, GPU benchmarks or screenshot
captures. This delivery is compiled and copied into the local runtime with file
integrity verification only. Runtime movement feel, multiplayer behavior and
visual acceptance remain unverified for these changes. Earlier test results
in other documents do not validate this delivery. The linked Claude artifact
remains inaccessible; this is an implementation of the user's described
controls and presentation, not a verified reproduction of that artifact.
