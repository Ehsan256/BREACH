# 50-Weapon 3D Art & Modeling Specification

## Production brief for the game's weapon-inventory and first-person/third-person assets

**Purpose:** A handoff document for an AI coding/3D-art agent to create
50 distinct, game-ready firearm models. This is a visual-art
specification, not a real-world manufacturing guide. All names and
designs below are fictional. The models should communicate familiar
weapon roles while avoiding one-to-one copies of any specific real
firearm.

------------------------------------------------------------------------

## 1. Global art direction

Create a coherent modern/tactical shooter arsenal with believable
industrial design, readable silhouettes, strong material separation, and
enough visual detail to reward close inspection. Every weapon must be
recognizable from its outline alone.

### Modeling scale and coordinate conventions

-   Use a consistent real-world-like scale: **1 Blender unit = 1
    meter**.
-   Model each weapon with its muzzle pointing toward local **+X**, top
    toward **+Z**, and the character-facing side toward **+Y**. If the
    engine uses another convention, convert at export rather than
    modeling each asset differently.
-   Set the origin at the approximate center of the weapon's
    receiver/grip area, and document the final pivot for animation.
-   Keep the weapon's primary silhouette within a sensible handheld
    scale. Do not stretch models to fill the inventory preview.
-   Use separate named mesh objects for major assemblies: `Body_Main`,
    `Barrel_Outer`, `Muzzle_Device`, `Top_Rail`, `Optic`, `Stock`,
    `Grip`, `Magazine`, `Trigger_Group`, and decorative parts as
    applicable.
-   Build left/right sides with intentional asymmetry where it improves
    visual authenticity. Do not simply mirror every detail.

### Shape language

-   **Rifles:** long, layered upper/lower receiver, clear handguard,
    distinct stock, magazine, pistol grip, and muzzle.
-   **SMGs:** compact receiver, short front assembly, prominent magazine
    and compact stock or brace.
-   **Shotguns:** thick front tube/barrel profile, substantial receiver,
    clear pump or box-magazine silhouette.
-   **Pistols:** compact slide over a grip frame, visible trigger guard,
    magazine base, and readable muzzle end.
-   **Precision weapons:** long barrel, prominent optic, adjustable
    stock, and restrained surface detail.
-   **Heavy weapons:** larger body mass, reinforced carrying structures,
    large feed/magazine silhouette, and a strong visual center of
    gravity.

### Geometry and detail rules

1.  **Primary forms first.** Block out the weapon using simple volumes;
    check the silhouette at thumbnail size before adding detail.
2.  **Use bevels deliberately.** Most hard edges should have small
    bevels that catch light. Avoid razor-sharp CAD edges and excessively
    rounded toy-like edges.
3.  **Keep functional-looking gaps readable.** Separate the magazine
    from the receiver, the stock from the rear body, and the handguard
    from the barrel visually.
4.  **Avoid noisy micro-detail.** Large planes, panel breaks, fastener
    heads, vents, and grip textures should do most of the work. Tiny
    markings are secondary.
5.  **No floating geometry.** Screws, pins, rails, sights, and accessory
    mounts must visibly attach to a parent surface.
6.  **Use weighted normals or equivalent smoothing** on hard-surface
    parts. Keep cylindrical parts properly round at close range.
7.  **Use non-destructive bevels during authoring** where practical,
    then apply/convert modifiers for export.
8.  **Do not model internal mechanisms.** Internal parts are unnecessary
    for gameplay and should not be visible through solid surfaces.

### Materials

Use a shared material library so the arsenal feels like one game:

-   `M_Metal_Black`: dark graphite/black coated metal, subtle roughness
    variation.
-   `M_Metal_Blued`: deep charcoal with a slightly cooler tint.
-   `M_Aluminum`: muted grey, lightly brushed.
-   `M_Polymer_Black`: matte black polymer, softer highlights than
    metal.
-   `M_Polymer_Tan`: sand/tan polymer.
-   `M_Rubber`: very dark, high-roughness grip material.
-   `M_Wood`: restrained walnut or dark laminated wood for selected
    classic designs.
-   `M_Glass`: optic lenses with subtle tint; keep reflections
    controlled.
-   `M_Painted_Color`: configurable team/skin base color.
-   `M_Worn_Edges`: optional edge-wear mask, used sparingly.

Avoid mirror-like chrome unless a cosmetic skin explicitly calls for it.
A weapon should read as manufactured equipment, not a polished
collectible toy.

### Textures and UVs

-   Use a consistent texel density across the collection.
-   Put high-visibility logos, serial-like fictional markings, and
    warning labels on dedicated UV islands or decals. Do not clutter
    every surface with text.
-   Add roughness variation around grip zones and frequently handled
    edges.
-   Use normal maps for shallow stippling, molded polymer texture, and
    small panel details; do not use geometry for every tiny groove.
-   Keep material IDs stable across LODs and export variants.

### Attachment and customization system

Where the design supports it, create clearly defined attachment zones: -
`Socket_Optic` - `Socket_Muzzle` - `Socket_Underbarrel` -
`Socket_Side` - `Socket_Stock` - `Socket_Magazine`

Sockets are visual/gameplay attachment anchors, not instructions for
real-world compatibility. Keep them aligned and named consistently. The
base model should look complete even when all optional accessories are
removed.

### Deliverables per weapon

For every entry below, create: 1. **Base model** with all core parts. 2.
**Inventory preview variant** with a clean presentation pose. 3.
**First-person view model** with a camera-friendly silhouette and no
hidden geometry that can clip into the camera. 4. **Third-person/world
model** with slightly simplified details. 5. **LOD set:** LOD0 close
view, LOD1 mid-distance, LOD2 distant silhouette. Preserve the outline
and major attachments. 6. **Texture set:** base color, normal,
roughness, metallic, and optional packed mask. 7. **Naming and pivot
notes** in the asset metadata. 8. **One neutral material variant** plus
one optional cosmetic variant.

Suggested budgets are project-dependent; prioritize stable frame rate
and silhouette fidelity over arbitrary polygon counts. Use
instanced/shared details where practical, and do not let tiny screws
dominate the mesh budget.

------------------------------------------------------------------------

# 2. The 50 weapons

## Assault rifles

### 01 --- AR-01 "Vanguard"

**Role / silhouette:** General-purpose assault rifle. Medium-long,
balanced profile with a straight top line and a slightly tapered front
end.

**3D shape brief:** - Build a two-piece receiver: a broad, angular upper
shell and a deeper lower shell with a subtle seam between them. - Use a
long rectangular handguard with softened octagonal cross-section. Add
shallow recessed vent panels along both sides and a continuous top
rail. - The barrel should be visually slimmer than the handguard and end
in a compact faceted muzzle device. - Add a gently curved detachable
magazine with a broad lower half and a clearly visible floorplate. - Use
a slim adjustable stock with a triangular side profile, a cheek rest,
and a rubberized butt pad. - The pistol grip should angle backward and
have shallow diagonal texturing. Add a distinct trigger guard and a
small trigger shape. - Keep the optic low and compact; use a simple
enclosed housing with one tinted lens.

**Surface details:** Three receiver panel breaks, a few recessed
fastener circles, molded grip texture, and restrained fictional
identification marks.\
**Materials:** Graphite metal receiver, black polymer furniture, dark
grey barrel.\
**Customization zones:** Optic, muzzle, underbarrel, stock, magazine.

### 02 --- AR-02 "Morrow"

**Role / silhouette:** Lightweight, clean-lined rifle with a narrow
front end and a skeletal rear profile.

**3D shape brief:** - Make the receiver compact and slightly faceted,
with a pronounced upper ridge and a narrow lower receiver. - Use a slim
handguard with a rounded-rectangular cross-section and sparse elongated
slots. Leave a visible gap between handguard and receiver. - The barrel
is long and narrow, with a small cylindrical muzzle cap. - Create a
lightweight skeleton stock: two outer rails, a central open window, and
a compact butt plate. Ensure the open spaces remain readable from the
side. - Give the magazine a modest curve and a smooth front face with a
subtle recessed center panel. - The grip should be narrow with a flared
base and fine stippled texture. - Use small flip-style sights rather
than a large optic in the base model.

**Surface details:** Thin engraved panel lines, two contrasting receiver
plates, and a small polymer cheek surface.\
**Materials:** Dark titanium-like metal, charcoal polymer, optional tan
stock inserts.\
**Customization zones:** Optic, muzzle, underbarrel, stock, magazine.

### 03 --- AR-03 "Bastion"

**Role / silhouette:** Heavy-duty rifle with a thick front assembly and
a robust, squared-off body.

**3D shape brief:** - Make the upper receiver tall and rectangular, with
a reinforced front collar and broad side plates. - Use a thick handguard
with a hexagonal feel, deep side recesses, and a heavy top rail. - The
barrel should be moderately long and visually stout, ending in a wide
multi-faceted muzzle shroud. - Create a solid adjustable stock with a
broad cheek rest and a thick rubber butt pad. - Use a large, slightly
curved magazine with a ribbed lower section and a prominent base. - The
grip is chunky with a pronounced palm swell and deep molded grooves. -
Add a compact, rugged optic housing with a protective hood.

**Surface details:** Reinforcement ribs, large recessed screws, raised
selector-like cosmetic controls, and a few scuffed edges.\
**Materials:** Blackened steel, dark polymer, muted grey reinforcement
plates.\
**Customization zones:** Optic, muzzle, underbarrel, stock, magazine.

### 04 --- AR-04 "Kestrel"

**Role / silhouette:** Bullpup-inspired compact rifle; the magazine and
rear body create a dense silhouette behind the grip.

**3D shape brief:** - Form a long, continuous upper shell with a forward
handguard and a deep rear housing. - Place the grip forward of the rear
magazine silhouette; keep the magazine clearly visible as a separate
object. - Use a compact butt section integrated into the rear shell,
with a broad rubber end pad. - Shape the handguard as a tapered
polygonal tube with angled vent cuts and a slim top rail. - Add a short
exposed barrel section ending in a small angular muzzle piece. - Make
the lower body broad and sculpted, with a prominent trigger guard and a
comfortable curved grip. - Use a compact optic that sits close to the
top shell.

**Surface details:** Large molded panel contours, a recessed side access
panel, small warning decal, and a few grip ridges.\
**Materials:** Matte dark polymer shell, grey metal barrel, black metal
upper rail.\
**Customization zones:** Optic, muzzle, underbarrel, side accessory.

### 05 --- AR-05 "Sable"

**Role / silhouette:** Sleek, modern rifle with a smooth receiver and a
distinctive vented handguard.

**3D shape brief:** - Build a low-profile receiver with broad curved
chamfers and a clean uninterrupted top plane. - Use a long handguard
with repeated diagonal vent windows and a slightly flattened
underside. - The barrel should be slim, with a short faceted muzzle
cap. - Create a telescoping stock with a narrow central spine, two side
supports, and a broad curved butt pad. - Give the magazine a pronounced
front curve and two shallow reinforcing ribs. - Use a slim grip with a
rounded front edge and a fine diamond texture. - Fit a small tubular
optic with a protective bridge around the front lens.

**Surface details:** Subtle serial panel, shallow receiver grooves, and
a few exposed fasteners near the handguard ends.\
**Materials:** Satin graphite metal, black polymer, optional olive-green
furniture.\
**Customization zones:** Optic, muzzle, underbarrel, stock, magazine.

### 06 --- AR-06 "Redwood"

**Role / silhouette:** Classic-inspired rifle with restrained wood
furniture and a more traditional outline.

**3D shape brief:** - Use a rounded receiver with a slightly raised top
cover and visible separation between metal body and furniture. - Create
a smooth wooden handguard with a gently tapered oval cross-section and
two narrow retaining bands. - Use a long, narrow barrel with a simple
rounded muzzle end. - Make the stock a solid wooden form: broad shoulder
end, curved underside, and a subtle cheek contour. - The magazine should
be curved and metal, with a shallow center crease. - Add a simple curved
grip and a rounded trigger guard. - Keep sights open and minimal; avoid
modern rails on the base version.

**Surface details:** Fine wood grain direction, small metal bands,
restrained stamped markings, and softened wear on corners.\
**Materials:** Dark walnut wood, blued steel, aged metal accents.\
**Customization zones:** Optic adapter, muzzle, magazine, stock
cosmetic.

### 07 --- AR-07 "Nomad"

**Role / silhouette:** Modular rifle with a long, almost monolithic
handguard and a compact rear stock.

**3D shape brief:** - Make the receiver angular and low, with a
distinctive beveled top shoulder. - Extend a broad handguard nearly to
the muzzle; use a rounded hexagonal cross-section and shallow inset side
panels. - Keep the exposed barrel segment short and visually centered. -
Create a compact folding-style stock with a visible hinge-like outer
shell and a thick butt pad. - Use a medium-curved magazine with a flat
side panel and a flared base. - The grip should be sharply angled with a
broad beavertail-like top. - Add a low-profile rectangular optic with a
slightly raised protective frame.

**Surface details:** Modular panel seams, shallow cooling slots, and a
small contrasting side plate.\
**Materials:** Dark grey metal, black polymer, optional sand-colored
panels.\
**Customization zones:** Optic, muzzle, underbarrel, stock, side
accessory.

### 08 --- AR-08 "Halcyon"

**Role / silhouette:** Precision-leaning assault rifle with a long,
slender front half and a clean stock line.

**3D shape brief:** - Use a slim receiver with a long upper plane and a
sculpted lower section. - The handguard should be narrow and elongated,
with shallow longitudinal grooves and a flat top rail. - Create a
relatively long, thin barrel that visually extends beyond the
handguard. - Use a fixed precision stock with a raised cheek rest, a
straight lower edge, and a broad butt pad. - Give the magazine a shallow
curve and a smooth tapered base. - Add a narrow grip with a subtle palm
swell. - Use a medium tubular optic with a clean cylindrical body and
two simple adjustment turrets.

**Surface details:** Fine engraved tick marks, small receiver pins, and
a subtle two-tone finish.\
**Materials:** Dark blued metal, charcoal polymer, satin grey optic.\
**Customization zones:** Optic, muzzle, underbarrel, stock, magazine.

### 09 --- AR-09 "Cinder"

**Role / silhouette:** Short, aggressive rifle with a compact body,
thick front shroud, and a compact stock.

**3D shape brief:** - Use a short receiver with a deep lower shell and
angular side panels. - Add a chunky handguard with broad diagonal
cutouts and a slightly flared front end. - Keep the barrel short and
partly framed by a protective outer shroud. - Create a compact stock
with a triangular side cutout and a thick rubber end. - Use a short,
broad magazine with a pronounced floorplate. - Make the grip chunky,
with a rough molded texture. - Add a compact reflex optic in a
protective rectangular housing.

**Surface details:** Large vent openings, raised front collar, small
recessed fasteners, and a few edge scuffs.\
**Materials:** Black coated metal, dark polymer, optional burnt-bronze
cosmetic accents.\
**Customization zones:** Optic, muzzle, underbarrel, stock, magazine.

### 10 --- AR-10 "Aegis"

**Role / silhouette:** Premium all-purpose rifle with a distinctive
faceted receiver and carefully layered surfaces.

**3D shape brief:** - Create a broad receiver with slanted side faces
and a raised center spine. - The handguard should be long and polygonal,
with alternating smooth panels and short recessed vents. - Use a medium
barrel and a compact, angular muzzle piece. - Add an adjustable stock
with a sculpted cheek rest and two visible side struts. - Make the
magazine gently curved with a smooth central panel and a reinforced
base. - Use a sculpted grip with a deep finger channel and fine
stippling. - Fit a medium enclosed optic with a beveled protective hood.

**Surface details:** Layered receiver plates, subtle engraved branding,
small pin heads, and a restrained accent stripe.\
**Materials:** Graphite metal, black polymer, dark bronze optional
trim.\
**Customization zones:** Optic, muzzle, underbarrel, stock, magazine.

------------------------------------------------------------------------

## Submachine guns

### 11 --- SMG-01 "Piper"

**Role / silhouette:** Very compact SMG with a short upper body and a
straight, boxy magazine.

**3D shape brief:** - Build a compact rectangular receiver with a
rounded top cover and a narrow lower frame. - Use a short front shroud
with a simple circular barrel opening and small side vents. - Add a
straight box magazine that extends visibly below the receiver; keep it a
separate mesh. - Use a short folding stock made from two thin rails and
a small shoulder pad. - Shape the grip as a compact curved polymer piece
with a broad base. - Add a small open sight or low-profile reflex unit.

**Surface details:** Minimal seams, a few molded grip grooves, and a
small side plate.\
**Materials:** Black polymer, dark coated metal, subtle satin
highlights.\
**Customization zones:** Optic, muzzle, stock, magazine.

### 12 --- SMG-02 "Mantis"

**Role / silhouette:** Angular compact SMG with a sloped front shroud
and a distinctive top spine.

**3D shape brief:** - Use a wedge-shaped receiver, taller at the rear
and tapering toward the front. - Create a faceted handguard with
triangular side planes and a raised top spine. - Keep the barrel short
and partially recessed within the front shroud. - Add a curved compact
magazine with a broad lower end and a smooth front face. - Use a
skeletonized stock with a single upper rail and a compact butt pad. -
The grip should be sharply angled and textured with small recessed
dots. - Add a tiny enclosed optic.

**Surface details:** Angular panel breaks, short cooling slots, and two
contrasting side plates.\
**Materials:** Charcoal metal, black polymer, optional muted green
panels.\
**Customization zones:** Optic, muzzle, stock, magazine.

### 13 --- SMG-03 "Switchback"

**Role / silhouette:** Tall, narrow SMG with a prominent vertical
magazine profile.

**3D shape brief:** - Make a slim receiver with a long top cover and a
narrow front body. - Use a tall, straight magazine with a slightly
curved lower end; it should be a major silhouette feature. - Add a short
barrel with a smooth cylindrical outer sleeve. - Use a compact
side-folding stock with a visible hinge cover and a narrow butt plate. -
Create a slim grip with a rounded palm swell and a small trigger
guard. - Fit simple iron sights and an optional compact optic mount.

**Surface details:** Tall magazine ribs, narrow side grooves, and a
small molded serial panel.\
**Materials:** Dark grey metal, matte polymer, rubber butt surface.\
**Customization zones:** Optic, muzzle, stock, magazine.

### 14 --- SMG-04 "Vesper"

**Role / silhouette:** Smooth, futuristic-leaning SMG with a rounded
receiver and integrated-looking front shell.

**3D shape brief:** - Create a smooth receiver with large curved
chamfers and minimal visible fasteners. - Blend the front shroud into
the receiver using overlapping but clearly separate mesh parts. - Use a
short barrel with a recessed dark muzzle opening. - Add a compact curved
magazine with a broad base and a subtle translucent window panel (visual
only). - Use a small retractable-style stock with twin narrow
supports. - Shape the grip as a soft, ergonomic curve with fine
stippling. - Add a low-profile reflex sight with a rounded protective
frame.

**Surface details:** Soft panel lines, narrow cooling slits, and a small
contrasting top insert.\
**Materials:** Satin graphite, dark polymer, smoked translucent accent.\
**Customization zones:** Optic, muzzle, stock, magazine.

### 15 --- SMG-05 "Rook"

**Role / silhouette:** Heavy compact SMG with a broad rectangular body
and a thick front assembly.

**3D shape brief:** - Use a wide, slab-sided receiver with a reinforced
top plate and a deep lower body. - Add a thick rectangular front shroud
with a few large recessed vents. - Keep the barrel short and stout, with
a broad muzzle collar. - Use a straight box magazine with a flared
floorplate. - Add a solid compact stock with a wide shoulder surface and
a slightly raised cheek area. - Make the grip broad and angular with
deep horizontal texture bands. - Use a robust enclosed optic housing.

**Surface details:** Large side screws, raised reinforcement ribs, and a
few worn corners.\
**Materials:** Blackened steel, heavy polymer, muted grey details.\
**Customization zones:** Optic, muzzle, underbarrel, stock, magazine.

### 16 --- SMG-06 "Lumen"

**Role / silhouette:** Slim, lightweight SMG with a long narrow top line
and minimal rear mass.

**3D shape brief:** - Create a narrow receiver with a clean, straight
top plane and gently curved underside. - Use a slim vented handguard
with long vertical slots. - Add a narrow barrel sleeve and a small flush
muzzle end. - Use a minimal wire-like stock with a padded shoulder
contact. - Make the magazine narrow and slightly tapered, with a visible
base plate. - Shape the grip as a thin ergonomic curve. - Use tiny flip
sights and no optic on the base model.

**Surface details:** Fine grooves, two small side plates, and
understated fictional markings.\
**Materials:** Dark anodized metal, charcoal polymer, optional light
grey accents.\
**Customization zones:** Optic, muzzle, stock, magazine.

### 17 --- SMG-07 "Badger"

**Role / silhouette:** Compact SMG with a chunky front and a distinctive
curved magazine.

**3D shape brief:** - Make the receiver short and tall, with a broad
rear cap. - Add a rounded polygonal front shroud with deep side
scallops. - Use a curved magazine that sweeps forward, with two broad
reinforcing ribs. - Add a compact fixed stock with a thick rubber pad
and a visible cheek contour. - Use a chunky grip with a flared base and
molded finger texture. - Fit a small tubular optic with a protective
bridge.

**Surface details:** Scalloped vents, magazine ribs, and a small raised
receiver badge.\
**Materials:** Dark metal, black polymer, optional tan magazine.\
**Customization zones:** Optic, muzzle, underbarrel, stock, magazine.

### 18 --- SMG-08 "Wisp"

**Role / silhouette:** Very short, rounded personal-defense-style SMG
with a distinctive top-mounted accessory rail.

**3D shape brief:** - Create a compact rounded receiver with a gently
sloping rear shell. - Use a short integrated-looking front shroud with
two narrow side vents. - The barrel should barely project from the
shroud. - Use a compact magazine with a smooth curved face and a broad
base. - Add a small rear brace with a single central support and a
padded end. - Keep the grip narrow, with a pronounced beavertail and
stippled surface. - Add a tiny reflex optic on a raised bridge.

**Surface details:** Rounded panel seams, molded stipple, and a few
recessed screws.\
**Materials:** Matte black polymer, graphite metal, subtle rubber
details.\
**Customization zones:** Optic, muzzle, stock/brace, magazine.

------------------------------------------------------------------------

## Shotguns

### 19 --- SG-01 "Mastiff"

**Role / silhouette:** Traditional pump-action shotgun with a long front
tube and a substantial shoulder stock.

**3D shape brief:** - Build a rounded rectangular receiver with a smooth
top and a slightly deeper lower section. - Use a long cylindrical barrel
above a parallel magazine tube; keep both visually distinct. - Add a
ribbed pump fore-end with a broad oval cross-section and visible slide
rails as exterior cosmetic elements. - Create a solid shoulder stock
with a curved cheek line and a broad rubber butt pad. - Use a rounded
pistol grip integrated into the stock. - Add a simple front bead-like
sight and a minimal top rib.

**Surface details:** Wood or polymer fore-end texture, small metal
bands, subtle receiver markings.\
**Materials:** Blued steel, dark walnut or black polymer, rubber butt
pad.\
**Customization zones:** Optic rail, muzzle cosmetic, stock, fore-end
skin.

### 20 --- SG-02 "Breach"

**Role / silhouette:** Compact tactical shotgun with a boxier receiver
and short, thick front end.

**3D shape brief:** - Use a compact angular receiver with a raised top
plane and a deep lower housing. - Add a short thick barrel shroud with a
clear circular muzzle opening. - The pump fore-end should be short and
broad, with aggressive molded ribs. - Use a compact fixed stock with a
broad butt pad and a simple cheek shelf. - Add a pronounced trigger
guard and chunky grip. - Fit a low-profile open sight on a short top
rail.

**Surface details:** Reinforced side plates, deep fore-end ribs, and a
small contrasting front collar.\
**Materials:** Dark coated metal, black polymer, rubber accents.\
**Customization zones:** Optic, muzzle cosmetic, stock, fore-end.

### 21 --- SG-03 "Riptide"

**Role / silhouette:** Bullpup-style shotgun with a compact overall
length and a deep rear housing.

**3D shape brief:** - Create a long upper shell with a broad rear
section and a tapered front handguard. - Make the rear housing a
separate, softly faceted body with a rounded butt end. - Use a short
front barrel sleeve that sits inside a protective outer shroud. - Add a
vertical, slightly curved fore-end with deep horizontal grip bands. -
Keep the grip forward of the rear housing; use a large trigger guard. -
Use a compact optic bridge and a short top rail.

**Surface details:** Molded shell contours, side access panels, and
subtle warning decals.\
**Materials:** Matte polymer shell, dark steel barrel, rubberized grip
zones.\
**Customization zones:** Optic, muzzle cosmetic, side accessory.

### 22 --- SG-04 "Ironclad"

**Role / silhouette:** Heavy semi-automatic-style shotgun with a thick
receiver and a box magazine.

**3D shape brief:** - Build a deep rectangular receiver with broad side
plates and a pronounced upper cover. - Use a thick barrel with a long
angular shroud and a compact muzzle end. - Add a large detachable box
magazine with a broad rectangular silhouette and a reinforced base. -
Create a sturdy adjustable stock with twin side supports and a thick
butt pad. - Use a broad ergonomic grip and a large trigger guard. - Add
a compact enclosed optic housing.

**Surface details:** Large reinforcement ribs, recessed screw heads, and
a two-tone magazine panel.\
**Materials:** Blackened metal, dark polymer, muted grey accents.\
**Customization zones:** Optic, muzzle cosmetic, stock, magazine.

### 23 --- SG-05 "Undertow"

**Role / silhouette:** Sleek, modern shotgun with a long smooth fore-end
and a slender stock.

**3D shape brief:** - Use a low-profile receiver with rounded edges and
a smooth upper cover. - Create a long fore-end with an oval
cross-section, shallow grooves, and a narrow underside. - Add a slim
barrel with a subtle front collar. - Use a lightweight stock with a
curved cheek rest and a thin rubber butt surface. - Keep the grip slim
and gently curved. - Add a small open sight and a clean top plane.

**Surface details:** Fine longitudinal grooves, small side insert, and
restrained fasteners.\
**Materials:** Satin dark metal, charcoal polymer, optional deep navy
cosmetic panels.\
**Customization zones:** Optic, muzzle cosmetic, stock, fore-end.

### 24 --- SG-06 "Thunderhead"

**Role / silhouette:** Oversized, industrial-looking shotgun with a
broad receiver and pronounced front shroud.

**3D shape brief:** - Create a large blocky receiver with stepped side
armor and a deep underside. - Use a thick barrel assembly surrounded by
a polygonal shroud with broad cooling cutouts. - Add a heavy
pump/fore-end with large grip blocks and visible seam lines. - Use a
reinforced stock with a broad cheek surface and thick butt pad. - Make
the grip oversized, with a rounded palm swell and deep molded texture. -
Fit a rugged optic with a protective hood.

**Surface details:** Industrial ribs, large panel bolts, scuffed
corners, and a warning-color accent panel.\
**Materials:** Dark steel, black polymer, restrained safety-orange
cosmetic detail.\
**Customization zones:** Optic, muzzle cosmetic, underbarrel, stock.

------------------------------------------------------------------------

## Sniper and precision rifles

### 25 --- SR-01 "Longview"

**Role / silhouette:** Classic bolt-action-inspired precision rifle with
a long barrel and a traditional stock.

**3D shape brief:** - Build a slim receiver with a rounded top and a
clean side profile. - Use a long, slender barrel with a subtle taper and
a simple muzzle end. - Create a full-length precision stock with a
raised cheek rest, broad fore-end, and adjustable-looking butt
section. - Add a prominent tubular scope with a long central body, two
lens bells, and simple adjustment turrets. - Include a clearly visible
bolt-handle silhouette as an exterior cosmetic part. - Use a broad
trigger guard and a restrained magazine floorplate.

**Surface details:** Fine stock grain or polymer texture, small receiver
screws, and subtle scope markings.\
**Materials:** Blued metal, dark walnut or matte polymer, black optic
glass.\
**Customization zones:** Optic, muzzle cosmetic, stock, bipod visual
accessory.

### 26 --- SR-02 "Glacier"

**Role / silhouette:** Modern precision rifle with a straight chassis
and skeletal adjustable stock.

**3D shape brief:** - Create a long angular chassis with a flat
underside and faceted side panels. - Use a long exposed barrel with a
slim profile and a small front collar. - Add a full-length top rail and
a large tubular optic with a broad objective bell. - Build a skeletal
stock with two side struts, an open center, a cheek pad, and a broad
butt plate. - Use a vertical-ish ergonomic grip with textured panels. -
Add a broad magazine silhouette beneath the receiver.

**Surface details:** Chassis slots, small adjustment knobs as visual
details, and a few contrasting polymer inserts.\
**Materials:** Graphite metal, black polymer, cool grey accents.\
**Customization zones:** Optic, muzzle cosmetic, stock, bipod.

### 27 --- SR-03 "Monarch"

**Role / silhouette:** Elegant long-range rifle with a refined wooden
stock and restrained metalwork.

**3D shape brief:** - Use a slim receiver with a gently curved top and a
polished but non-reflective finish. - Create a long tapered barrel with
a simple front sight detail. - Make the stock a continuous sculpted
wooden form with a high cheek line, narrow wrist, and broad shoulder
end. - Add a medium-length scope with classic cylindrical proportions
and minimal external clutter. - Include a small bolt-handle shape and a
clean trigger guard. - Keep the magazine nearly flush with the
underside.

**Surface details:** Fine wood grain, delicate metal seams, small
engraved crest, and lightly worn stock edges.\
**Materials:** Dark walnut, blued steel, satin scope finish.\
**Customization zones:** Optic, muzzle cosmetic, stock cosmetic.

### 28 --- SR-04 "Nightjar"

**Role / silhouette:** Compact precision rifle with a thick barrel
shroud and folding skeletal stock.

**3D shape brief:** - Build a short, deep receiver with a long top
plane. - Use a thick polygonal barrel shroud that transitions into a
narrower exposed barrel section. - Add a folding-style skeletal stock
with two slim arms and a compact shoulder plate. - Fit a medium optic
with a protective bridge and a slightly oversized front lens. - Use a
broad magazine and a sharply angled grip. - Add a short fore-end with a
flat underside and small accessory slots.

**Surface details:** Angular chassis panels, shallow side vents, and a
few reinforced joints.\
**Materials:** Blackened metal, dark polymer, muted olive accents.\
**Customization zones:** Optic, muzzle cosmetic, stock, bipod.

### 29 --- SR-05 "Peregrine"

**Role / silhouette:** Lightweight marksman rifle with a long narrow
barrel and a clean, modern stock.

**3D shape brief:** - Use a slim receiver with a gently sloped rear and
a clean side plate. - Add a long narrow barrel that projects clearly
beyond the handguard. - Create a narrow handguard with longitudinal ribs
and a flat top rail. - Use an adjustable stock with a raised cheek rest,
slim supports, and a compact butt pad. - Add a medium curved magazine
with a smooth front face. - Fit a long, slender optic with two small
turrets. - Keep the grip narrow with fine stippling.

**Surface details:** Small panel seams, subtle engraved range-like
marks, and a restrained accent stripe.\
**Materials:** Satin graphite, black polymer, grey optic.\
**Customization zones:** Optic, muzzle cosmetic, underbarrel, stock,
magazine.

### 30 --- SR-06 "Colossus"

**Role / silhouette:** Oversized anti-materiel-inspired game rifle;
extremely long and visually heavy, designed as a rare power weapon.

**3D shape brief:** - Create a long, thick central receiver with a broad
upper spine and deep lower body. - Use an oversized barrel shroud with a
clear stepped transition from receiver to barrel. - Add a large muzzle
assembly with a dramatic but purely decorative faceted profile. - Build
a heavy chassis stock with a broad cheek rest, thick shoulder pad, and a
visible lower support foot. - Use a large box magazine with reinforced
corners. - Fit an oversized scope with a long tube and broad protective
lens rings. - Add a large carry handle or top bridge as a defining
silhouette feature.

**Surface details:** Large structural panels, reinforced ribs, fictional
warning labels, and edge wear concentrated on protruding corners.\
**Materials:** Dark steel, graphite chassis, rubber contact surfaces,
muted brass details.\
**Customization zones:** Optic, muzzle cosmetic, stock, bipod visual
accessory.

------------------------------------------------------------------------

## Light machine guns

### 31 --- LMG-01 "Atlas"

**Role / silhouette:** Conventional squad automatic weapon with a long
receiver and a boxy feed housing.

**3D shape brief:** - Make a long rectangular receiver with a deep lower
body and a broad top cover. - Use a long barrel with a visible front
shroud and a slightly heavier profile than a rifle barrel. - Add a large
box magazine or feed container beneath the receiver; make its shape
distinct from rifle magazines. - Use a sturdy fixed stock with a thick
cheek surface and rubber butt pad. - Add a broad handguard with deep
side grooves and a prominent carrying handle-like top feature. - Make
the grip chunky and durable. - Add a compact rugged optic.

**Surface details:** Broad top-cover seam, reinforced side plates, large
fasteners, and a few worn edges.\
**Materials:** Dark coated steel, black polymer, muted grey metal.\
**Customization zones:** Optic, muzzle cosmetic, underbarrel, stock,
feed container skin.

### 32 --- LMG-02 "Goliath"

**Role / silhouette:** Heavy support weapon with an oversized body and a
distinctive top-mounted feed box.

**3D shape brief:** - Create a very broad receiver with a tall upper
housing and deep side armor. - Add a long, thick barrel sleeve and a
large faceted front shroud. - Place a prominent rectangular feed box on
the upper side of the receiver; keep it visually separate and easy to
read. - Use a heavy rear stock with a broad shoulder plate and a thick
cheek rest. - Add a reinforced lower grip and a large trigger guard. -
Include folded support legs as separate cosmetic meshes beneath the
front body. - Fit a compact optic in a raised protective mount.

**Surface details:** Large ribs, broad panel seams, exposed hinge-like
details on support legs, and restrained warning markings.\
**Materials:** Black steel, dark polymer, worn graphite edges.\
**Customization zones:** Optic, muzzle cosmetic, support-leg skin,
stock, feed box skin.

### 33 --- LMG-03 "Drumline"

**Role / silhouette:** Compact LMG distinguished by a large drum-shaped
ammunition container.

**3D shape brief:** - Build a compact but deep receiver with a rounded
top and angular side panels. - Use a medium-long barrel with a thick
front collar. - Add a large circular drum container beneath or beside
the receiver; give it a broad outer rim and a shallow inset center. -
Use a short, solid stock with a thick butt pad. - Create a wide
handguard with horizontal grip ribs. - Add a chunky pistol grip with a
flared base. - Fit a small enclosed optic.

**Surface details:** Circular drum rings, side panel seams, grip ribs,
and a few recessed fasteners.\
**Materials:** Dark metal, matte polymer, optional contrasting drum
finish.\
**Customization zones:** Optic, muzzle cosmetic, stock, drum cosmetic.

### 34 --- LMG-04 "Forge"

**Role / silhouette:** Industrial heavy LMG with a long, squared
receiver and an armored front end.

**3D shape brief:** - Use a long slab-sided receiver with chamfered
corners and thick upper armor. - Build a large polygonal handguard with
deep recessed vents and reinforced front cap. - Add a thick barrel
visible through the front opening. - Use a boxy feed container beneath
the body with a stepped lower edge. - Add a fixed stock with a wide
shoulder pad and a high cheek line. - Make the grip broad and nearly
vertical, with a textured front face. - Include a carry handle
integrated into the upper shell.

**Surface details:** Industrial ribs, inset rectangular panels, large
bolt heads, and controlled edge wear.\
**Materials:** Blackened steel, charcoal polymer, dark bronze accent
plates.\
**Customization zones:** Optic, muzzle cosmetic, underbarrel, stock,
feed container.

### 35 --- LMG-05 "Tempest"

**Role / silhouette:** Modern mobile support weapon with a slim receiver
and an unusually long front assembly.

**3D shape brief:** - Create a narrow receiver with a long top rail and
clean side panels. - Use an elongated handguard with a rounded hexagonal
profile and evenly spaced shallow vents. - Add a long barrel with a
modest outer sleeve and a compact muzzle end. - Use a folding stock with
a thin central spine and two side supports. - Add a medium feed
container with a clean rectangular shape and a slightly angled lower
edge. - Use a slim grip with a rubberized back panel. - Fit a medium
optic with a compact protective hood.

**Surface details:** Longitudinal grooves, subtle panel breaks, and
small polymer inserts.\
**Materials:** Satin graphite metal, black polymer, muted grey details.\
**Customization zones:** Optic, muzzle cosmetic, underbarrel, stock,
feed container.

### 36 --- LMG-06 "Bulwark"

**Role / silhouette:** Extremely robust defensive LMG with a low, wide
body and heavy support furniture.

**3D shape brief:** - Make the receiver broad and low, with a deep lower
shell and thick side plates. - Use a stout barrel sleeve and a large
rectangular front shroud. - Add a broad feed box with reinforced corners
and a prominent lid seam. - Use a heavy stock with a wide shoulder pad
and a large cheek rest. - Add a wide fore-end with large grip panels. -
Create a thick pistol grip with deep molded grooves. - Include a folded
bipod-like support as separate exterior geometry.

**Surface details:** Reinforcement ribs, broad chamfers, large
fasteners, and a few chipped painted edges.\
**Materials:** Dark steel, heavy polymer, optional olive drab panels.\
**Customization zones:** Optic, muzzle cosmetic, support legs, stock,
feed box.

------------------------------------------------------------------------

## Pistols

### 37 --- HG-01 "Viper"

**Role / silhouette:** Modern service pistol with a squared slide and
ergonomic polymer grip.

**3D shape brief:** - Create a compact slide as a long rectangular block
with softened top edges and a slightly tapered front. - Add shallow
angled serration panels near the rear of the slide; keep them evenly
spaced and not too deep. - The frame should have a distinct trigger
guard, a curved grip, and a flared magazine base. - Add a clearly
visible trigger shape inside the guard. - Use a slightly
undercut-looking rear grip contour and a textured side panel. - Add
simple front and rear sights as separate meshes. - Keep the muzzle
opening visible as a dark inset.

**Surface details:** Fine grip stippling, two small frame pins, subtle
slide markings, and a small emblem.\
**Materials:** Black coated metal slide, matte polymer frame, rubberized
grip zones.\
**Customization zones:** Optic plate, muzzle cosmetic, grip skin,
magazine base.

### 38 --- HG-02 "Cobalt"

**Role / silhouette:** Slim compact pistol with a narrow slide and a
slightly longer grip.

**3D shape brief:** - Use a slim slide with long side flats, small
bevels, and a gently rounded top. - Add short rear serrations and a
subtle front sight block. - Make the frame narrow with a smooth curved
grip and a compact trigger guard. - Add a thin magazine base plate that
projects only slightly. - Use a small beavertail-like rear contour and
fine grip texturing. - Keep the barrel end nearly flush with the slide.

**Surface details:** Minimal slide grooves, fine stipple, and a small
contrasting rear plate.\
**Materials:** Satin dark metal, charcoal polymer, optional cool blue
accent.\
**Customization zones:** Optic plate, grip skin, magazine base.

### 39 --- HG-03 "Hammerfall"

**Role / silhouette:** Large heavy pistol with a thick slide and broad
grip.

**3D shape brief:** - Create a tall, heavy slide with broad chamfers and
a raised central top rib. - Use deep but sparse rear serrations and a
prominent front muzzle face. - Build a thick frame with a broad trigger
guard and a large curved grip. - Add a pronounced grip base and a wide
magazine floorplate. - Include a visible hammer-like exterior silhouette
as a decorative design feature. - Use large, simple sights with a bold
rear notch.

**Surface details:** Heavy side plates, large grip panels, a few
recessed screws, and a restrained metal accent.\
**Materials:** Dark blued metal, black polymer or textured metal grip
panels.\
**Customization zones:** Optic plate, grip panels, magazine base.

### 40 --- HG-04 "Specter"

**Role / silhouette:** Futuristic-looking compact pistol with a smooth
shell and enclosed upper profile.

**3D shape brief:** - Make the slide a smooth, faceted shell with a
slightly raised central spine. - Add a small inset muzzle opening and
narrow side vents near the front. - Use a sculpted frame with a curved
grip and an integrated-looking trigger guard. - Add a broad rear tang
and a compact magazine base. - Use minimal sights integrated into the
upper shell. - Add a small removable-looking side panel to break up the
smooth body.

**Surface details:** Smooth shell transitions, shallow panel seams, tiny
indicator-like cosmetic marks.\
**Materials:** Satin graphite, matte black polymer, optional
ceramic-grey shell.\
**Customization zones:** Optic plate, grip skin, side cosmetic panel.

### 41 --- HG-05 "Outrider"

**Role / silhouette:** Full-size classic-inspired pistol with a rounded
slide and traditional grip shape.

**3D shape brief:** - Use a rounded rectangular slide with a smooth
curved top and a modestly tapered front. - Add short rear serrations and
a small front sight. - Make the frame slightly longer than the slide,
with a curved grip and a rounded trigger guard. - Use separate textured
grip panels with visible panel boundaries. - Add a modestly extended
magazine base and a visible hammer-like rear detail. - Keep all
transitions smooth and understated.

**Surface details:** Grip-panel screws, subtle slide engraving, lightly
worn edges.\
**Materials:** Blued steel, dark walnut-style grip panels or black
polymer.\
**Customization zones:** Optic adapter, grip panels, magazine base.

### 42 --- HG-06 "Palisade"

**Role / silhouette:** Heavy competition-style game pistol with a long
slide and distinctive under-frame profile.

**3D shape brief:** - Create a long slide with a squared front, broad
side flats, and deep rear serrations. - Add a prominent top sight
channel and a compact optic mount. - Build a frame with a large trigger
guard, sculpted dust-cover area, and a broad grip. - Add a flared
magazine base and a slightly extended grip. - Use a pronounced
beavertail and a broad rear contour. - Keep the muzzle face visually
substantial.

**Surface details:** Machined-looking shallow grooves, grip stippling,
and two contrasting frame inserts.\
**Materials:** Satin steel, black polymer, optional bronze controls.\
**Customization zones:** Optic, grip skin, magazine base, muzzle
cosmetic.

------------------------------------------------------------------------

## Revolvers and hand cannons

### 43 --- RV-01 "Outlaw"

**Role / silhouette:** Classic six-chamber revolver with a long barrel
and traditional grip.

**3D shape brief:** - Build a rounded top strap and a distinct central
frame with a large circular cylinder. - The cylinder should read clearly
as a separate rotating drum, with evenly spaced chamber circles as
shallow visual recesses only. - Use a long rounded barrel with a simple
front sight. - Add a curved wooden-style grip with a broad palm swell
and a narrow neck. - Shape the trigger guard as a smooth oval loop. -
Add a visible hammer silhouette at the rear.

**Surface details:** Cylinder flutes, small frame screws, subtle
engraved side plate, and fine grip grain.\
**Materials:** Blued steel, dark walnut grip, muted metal accents.\
**Customization zones:** Sight, grip panels, barrel cosmetic.

### 44 --- RV-02 "Sundown"

**Role / silhouette:** Short-barrel revolver with a chunky frame and
compact grip.

**3D shape brief:** - Use a thick compact frame with a broad top strap
and a short barrel. - Make the cylinder large relative to the body, with
deep outer flutes and a clear front face. - Add a compact rounded grip
with a textured backstrap. - Use a simple rounded trigger guard and a
low-profile front sight. - Keep the hammer small and visually integrated
into the rear contour.

**Surface details:** Strong cylinder grooves, broad frame chamfers, and
a small side medallion.\
**Materials:** Dark steel, black rubber grip, optional bronze frame
accent.\
**Customization zones:** Sight, grip, barrel cosmetic.

### 45 --- RV-03 "Kingsnake"

**Role / silhouette:** Oversized hand cannon with an elongated barrel
and an exaggerated heavy frame.

**3D shape brief:** - Create a massive angular frame with a thick top
strap and broad side plates. - Use an oversized cylinder with deep
flutes and a broad central hub. - Add a long polygonal barrel with a
stepped front shroud. - Build a large ergonomic grip with a pronounced
palm swell and a flared base. - Use a large trigger guard and a
prominent rear hammer shape. - Make the front sight bold and easy to
read.

**Surface details:** Deep frame panel breaks, large screws, cylinder
flutes, and restrained decorative engraving.\
**Materials:** Blackened steel, dark polymer or walnut grip, subtle
brass accents.\
**Customization zones:** Sight, grip, barrel cosmetic.

### 46 --- RV-04 "Pilgrim"

**Role / silhouette:** Refined heritage revolver with a medium barrel
and elegant curved grip.

**3D shape brief:** - Use a rounded frame with a smooth top strap and
clean side plates. - Create a medium-length barrel with a gentle
taper. - Add a cylinder with shallow flutes and a polished outer rim. -
Make the grip a continuous curved wooden form with a narrow waist and
rounded base. - Use a slim oval trigger guard and a small hammer
silhouette. - Add a tiny front sight bead and minimal rear notch.

**Surface details:** Fine engraving along the frame, wood grain, and
lightly aged metal edges.\
**Materials:** Satin blued steel, warm walnut, subdued brass details.\
**Customization zones:** Sight, grip cosmetic, barrel finish.

------------------------------------------------------------------------

## Specialty and heavy weapons

### 47 --- SP-01 "Javelin"

**Role / silhouette:** Fictional single-shot launcher-style power
weapon; long tube, large shoulder structure, and unmistakable oversized
profile.

**3D shape brief:** - Create a long outer tube with a broad rear housing
and a stepped front collar. - Keep the front opening dark and visually
deep, but do not model internal components. - Add a large top bridge
with a compact sight unit. - Build a substantial shoulder stock with a
broad pad and a raised cheek surface. - Add a lower forward grip/handle
as a separate ergonomic piece. - Use a large carry handle and two
reinforced side plates to make the weapon readable at a distance.

**Surface details:** Large warning decals, broad panel seams, reinforced
ribs, and worn paint on corners.\
**Materials:** Painted military green or dark graphite, black rubber,
muted metal edges.\
**Customization zones:** Sight, cosmetic shell panels, stock skin.

### 48 --- SP-02 "Cyclone"

**Role / silhouette:** Fictional rotary-barrel sci-fi support weapon
with a broad central housing and dramatic front cluster.

**3D shape brief:** - Build a large central receiver as a rounded
hexagonal housing with broad side armor. - At the front, create a
cluster of several evenly spaced cylindrical outer barrels arranged
around a central axis. Keep them as clean exterior tubes with capped
ends; internal geometry is unnecessary. - Add a large rear stock with a
broad shoulder pad and an ergonomic grip. - Use a prominent top carry
handle that follows the central housing. - Add a side-mounted box-like
cosmetic power/ammo module. - Use a wide forward support grip beneath
the body.

**Surface details:** Repeated barrel bands, circular front collars,
large housing panels, and small status-light details.\
**Materials:** Dark steel, graphite polymer, restrained colored
indicator accents.\
**Customization zones:** Cosmetic barrel shroud, optic, side module
skin, stock.

### 49 --- SP-03 "Quake"

**Role / silhouette:** Fictional heavy grenade-launcher-inspired game
weapon with a thick barrel housing and drum-like visual mass.

**3D shape brief:** - Create a broad upper receiver with a large
cylindrical front shroud and a stepped rear body. - Add a prominent
round drum-shaped module beneath the receiver; use a solid exterior
shell with shallow segment lines. - Build a compact stock with a thick
butt pad and a broad cheek surface. - Use a large curved grip and a
separate forward support handle. - Add a compact optic on a raised top
bridge. - Keep the silhouette dense and weighty, with clear separation
between receiver, drum, and stock.

**Surface details:** Drum segment seams, broad reinforcement ribs,
recessed side panels, and a few warning marks.\
**Materials:** Dark coated metal, matte polymer, optional olive or sand
cosmetic panels.\
**Customization zones:** Optic, muzzle cosmetic, stock, drum skin.

### 50 --- SP-04 "Asterion"

**Role / silhouette:** Fictional energy rifle / experimental heavy
weapon. It should feel like a premium endgame item without looking like
a generic plastic sci-fi prop.

**3D shape brief:** - Create a long central body with a faceted upper
shell and a deep lower chassis. - Use a distinctive front emitter
shroud: layered concentric polygonal rings around a dark central
aperture, with no visible internal mechanism. - Add a side-mounted
elongated energy-cell housing as a separate removable-looking module. -
Build a sculpted rear stock with a sharp upper cheek line and a broad
rubberized shoulder pad. - Use a large ergonomic grip and a broad
forward hand support. - Add a raised top optic bridge with a small
angular sight. - Use a few restrained luminous strips recessed into the
shell; they should read as embedded indicators, not glowing tubes glued
onto the surface.

**Surface details:** Layered shell plates, recessed light channels, fine
panel seams, and a small fictional manufacturer emblem.\
**Materials:** Ceramic-like dark graphite shell, satin metal edges,
smoked glass, configurable low-intensity emissive accents.\
**Customization zones:** Optic, emitter shroud cosmetic, energy-cell
skin, stock, side module.

------------------------------------------------------------------------

# 3. Shared implementation requirements for the 3D agent

## Modeling workflow

For each weapon, follow this order:

1.  **Silhouette blockout:** Create only the receiver, front assembly,
    stock/grip, and magazine/feed element. Render a flat black side view
    and verify the weapon is identifiable.
2.  **Proportion pass:** Compare the weapon against a shared
    human-hand/character reference. Keep grip and stock proportions
    consistent across the arsenal.
3.  **Primary hard-surface pass:** Add receiver layers, handguard,
    barrel sleeve, stock structure, magazine body, and muzzle exterior.
4.  **Secondary detail pass:** Add vents, panel seams, bevels, pins,
    screws, sights, rails, and molded grip patterns.
5.  **Material pass:** Apply shared materials. Distinguish metal,
    polymer, rubber, glass, and wood primarily through roughness and
    highlight response.
6.  **UV and texture pass:** Unwrap efficiently; keep texture density
    consistent. Bake high-to-low detail where needed.
7.  **LOD pass:** Preserve silhouette-critical parts. Remove tiny
    screws, shallow grooves, and small labels first.
8.  **Export and validation:** Export to the game engine, verify scale,
    pivot, material slots, normals, and animation alignment.

## Asset organization

Use a predictable folder structure:

``` text
Weapons/
  AR/
    AR01_Vanguard/
      Mesh/
      Textures/
      Materials/
      Exports/
      Previews/
  SMG/
  Shotgun/
  Sniper/
  LMG/
  Pistol/
  Revolver/
  Specialty/
```

Use stable object names and avoid generic names such as `Cube.014`.
Example:

``` text
WPN_AR01_Vanguard
  Body_Main
  Body_Upper
  Body_Lower
  Barrel_Outer
  Muzzle_Device
  Handguard
  Rail_Top
  Sight_Front
  Sight_Rear
  Optic
  Stock
  Grip
  Trigger_Guard
  Magazine
```

## Animation and attachment readiness

-   Keep moving or removable-looking parts as separate meshes only when
    the game needs them for animation, customization, or skin swaps.
-   Define consistent attachment pivots and socket transforms across
    compatible weapon families.
-   Keep the first-person model's sight line and camera framing
    consistent with the game's existing weapon presentation.
-   Make sure the magazine, stock, optic, and muzzle cosmetic can be
    hidden or replaced without leaving visible gaps.
-   Provide a clean default state with no attachments, plus a fully
    dressed preview state.
-   Do not add moving internal mechanisms unless the game has a specific
    animation requirement for them.

## Quality checklist

Before an asset is accepted, verify:

-   [ ] Its silhouette is distinct from the other 49 weapons.
-   [ ] It reads correctly from side, front, rear, and three-quarter
    views.
-   [ ] No major part floats or intersects unintentionally.
-   [ ] Bevels catch light without making the weapon look soft or
    toy-like.
-   [ ] Metal, polymer, rubber, glass, and wood are visually
    distinguishable.
-   [ ] Grip, stock, and magazine are clearly readable at gameplay
    distance.
-   [ ] The muzzle and optic are aligned with the weapon's visual
    centerline.
-   [ ] Attachment sockets are named and positioned consistently.
-   [ ] LODs preserve the weapon's recognizable outline.
-   [ ] First-person and third-person variants use the same design
    language.
-   [ ] The asset imports into the engine with correct scale, pivot,
    normals, and materials.
-   [ ] The model performs within the project's target frame-rate and
    memory budgets.

## Final instruction to the AI agent

Treat the 50 entries as **50 separate designs**, not 50 recolors of one
base mesh. Reuse shared materials, texture functions, and common small
components where appropriate, but create a unique primary silhouette and
distinct receiver/front/stock/magazine shapes for every weapon. Work in
batches of five, render a side-by-side silhouette sheet after each
batch, and do not proceed to the next batch until duplicate-looking
silhouettes have been revised. Prioritize readable geometry, believable
materials, optimization, and consistency with the game's existing art
direction.
