# Front-end and loadout redesign

The front end uses a common Play, Multiplayer, Loadouts, Profile and Settings
navigation bar. Main-menu mode shortcuts have been removed: modes are selected
inside Play or Multiplayer. Match setup, mode/map browsers, settings, profile,
server browser and pause screens retain their underlying gameplay actions and
use a quieter visual hierarchy with an explicit primary action.

## References and direction

EA's [Battlefield loadout guide](https://help.ea.com/en/articles/battlefield/battlefield-6/how-to-build-loadouts/)
separates loadouts, primary/secondary weapons and weapon attachments, and
explains stat effects. Garena's [Delta Force Operations guide](https://deltaforce.garena.com/en/news/system/RMDWVM)
separates a loadout overview from Gunsmith and describes inspecting weapon
performance. These inform the navigation and task flow, rather than importing
their assets, currencies, class restrictions or exact screen layouts. Reference
image downloads were incomplete; the linked written guides are the usable
reference evidence.

The native Bahnschrift fonts, charcoal surfaces and restrained amber accent stay
part of BREACH's presentation. One shared rectangle model defines both drawing
and click targets, including the front-end navigation.

## Main menu

The home page shows Play, Multiplayer, Loadouts, Profile, Settings and Quit,
plus Resume Saved Run when a checkpoint exists. All competitive modes remain
available in the mode browser. The shortcut cleanup does not remove modes.

Settings retain their six sections and contextual explanations. Weapon View is
the label for the former Viewmodel section. Server browser and Profile align
with the same header/navigation band. Profile identity choices have explicit
previous, next and Apply click targets.

## Loadouts and customization

Opening Loadouts shows the selected kit's primary, secondary, tactical, melee
and perk. Click a weapon card to change the weapon; click Customize Weapon to
edit that slot's existing build. Saved kits stay in a separate bottom strip.
Manage Saved Loadouts contains create, rename, duplicate, delete, reset, legacy
start and advanced number-key assignments.

Gun customization has two tabs: Attachments and Appearance. Attachments expose
supported weapon slots; Appearance exposes skins and charms. A central 3D
preview and comparison against the saved build show the selected changes.
Click an item to select it, then click Save Changes to persist the build.
There is no separate candidate-to-draft-to-primary/secondary save sequence.

Hover only draws a highlight. Neither moving the pointer nor moving keyboard
focus changes the chosen weapon, attachment or skin. Enter/Space confirms a
keyboard selection. Locked items can be previewed by an explicit click; the
screen identifies the requirement and disables saving that preview. Back asks
before discarding an unsaved weapon edit. Switching front-end sections cannot
silently discard an in-progress edit.

Editing a saved kit does not silently activate a different kit. Use This
Loadout explicitly chooses it for the next spawn. Already active kits keep
their activation. Previewing and saving never modify live ammunition or a
deployed weapon snapshot. Death-screen editing keeps the existing Space-to-
deploy flow and mode-specific restrictions.

## Interaction review

| Before | After | Why |
| --- | --- | --- |
| Mode shortcuts fill the home page | Modes live inside Play and Multiplayer | Reduce duplicate navigation |
| A collection opens before the current kit | Primary and secondary kit overview opens first | Make the current equipment obvious |
| Hover changes the candidate and model | Hover highlights; click or Enter selects | Separate browsing from changes |
| Candidate, draft and slot-save actions | Select an item, then Save Changes | Remove an unnecessary step |
| Loadout management shares the customization toolbar | Management has its own screen | Keep frequent actions prominent |
| Identity row areas have hidden meanings | Explicit previous, next and Apply buttons | Make pointer actions discoverable |

## Validation boundary

No gameplay tests, benchmarks or runtime screenshots are authorized for this
delivery. Compile and runtime file-copy verification are the delivery checks.
Visual acceptance, physical controller behavior and runtime UI interaction have
not been verified. Historic menu test results describe earlier layouts; they
do not validate this redesign.
