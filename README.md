# Dungeons of Infinity — Nintendo 3DS port

A from-scratch C engine (devkitARM, libctru, citro2d) that reuses the original's data and art. It is not a GameMaker runtime.

## Current 3DS build

**v61 — Dungeon movement, persistent large rooms and safer saves.** Doorway
assistance now walks Link into place in small, collision-checked steps, while
chest approaches keep him facing the usable side. Generated routes are checked
before entry. Large rooms share one live enemy and projectile state across
their storage cells, including Pikit-held items. Inventory rewards update real
cells and their stock counters together. Saves, profiles and options keep two
verified generations; SD errors are shown and pending writes can be retried.
Character texture replacement waits for the GPU, failed audio loads back off,
and the native build and package checks now run in CI.
[Detailed changes and validation](3ds/docs/FIDELITY-V61.md),
[reproducible build](3ds/docs/NATIVE-BUILD.md).
[CIA](doi3ds.cia), [3DSX](doi3ds.3dsx), [FBI QR code](QR-FBI-Zelda-DOI-v61.png).

**v60 — Optional 800px 2D and stronger stereoscopic depth.** In the start
settings or **Pause → Options**, enable **800px 2D** for an 800 × 240 top
framebuffer. The field of view and proportions stay the same. In gameplay,
raising the 3D slider switches to 400 × 240 per eye; lowering it restores
the selected 2D mode. **3D depth → Strong** increases depth; **Normal** keeps
the previous effect. Both preferences are saved. Old 2DS uses 400px.
[Validation and hardware limits](3ds/docs/FIDELITY-V60.md).
[CIA](doi3ds.cia), [3DSX](doi3ds.3dsx), [FBI QR code](QR-FBI-Zelda-DOI-v60.png).

**v59 — Triforce HOME Menu icon.** The original game's golden Triforce replaces
the generic compilation icon in the CIA and Homebrew Launcher. Gameplay is
unchanged from v58. [CIA](doi3ds.cia), [3DSX](doi3ds.3dsx),
[FBI QR code](QR-FBI-Zelda-DOI-v59.png).

**v58 — Selectable camera.** Choose **Camera → Fixed screens** in the start
settings or **Pause → Options** to compare the moving camera with a single
fixed cell. The full room height stays visible with natural proportions and
black borders. **Follow** restores continuous tracking. This is a comparison
option; remaining lines on physical hardware have not all been explained.
[Validation and limits](3ds/docs/FIDELITY-V58.md). [CIA](doi3ds.cia), [3DSX](doi3ds.3dsx), [FBI QR code](QR-FBI-Zelda-DOI-v58.png).

**v57 — One-pixel room seams and chest interaction.** Adjacent cell masks
now project each shared edge identically. A chest already in front of Link
is opened before held movement can turn him away, matching GameMaker input
order. [Validation and limits](3ds/docs/FIDELITY-V57.md).

**v56 — Scrolling-room performance and pixel boundaries.** Hidden lighting
vertices are no longer calculated, uniform light regions are merged, and
room-edge sprites share the GPU masks’ screen-pixel boundaries. The continuous
GameMaker camera is retained. [Measurements and validation](3ds/docs/FIDELITY-V56.md).
[Download CIA](doi3ds.cia), [3DSX](doi3ds.3dsx), [FBI QR code](QR-FBI-Zelda-DOI-v56.png).

**v55 — Horizontal lines and room-lighting seams.** Artificial scanlines are
removed; the optional **Retro frame** keeps only the soft border. Large rooms
share one lighting field so torches and Link’s lamp no longer stop at 256-pixel
cell boundaries. [Validation](3ds/docs/FIDELITY-V55.md), [CIA](doi3ds.cia),
[3DSX](doi3ds.3dsx), [FBI QR code](QR-FBI-Zelda-DOI-v55.png).

**v54 — Rendering performance and moving-camera seams.** Lighting calculations
are shared between eyes, offscreen geometry is rejected sooner, and redundant
GPU scissor changes are avoided. World atlas pieces retain the same fractional
origin as their clipping masks. See [measurements and validation](3ds/docs/FIDELITY-V54.md).

**v53 — In-game 16:9, stereoscopic 3D and Old 3DS stack fix.** The exterior
and narrow castle rooms fill a 400 × 225 viewport with a uniform zoom and
vertical camera follow. Large rooms retain the wider field of view. Select
**Display: 16:9** before play or in **Pause → Options**; use the console's
3D slider for depth. The Luma crash in room generation was traced to a 32 KiB
application-stack overflow and corrected. See [the v53 report](3ds/docs/FIDELITY-V53.md)
for validation and limits. [CIA for FBI](doi3ds.cia), [3DSX](doi3ds.3dsx).

**v51 — Natural 16:9 and continuous camera.** Sprites retain their proportions.
Large rooms reveal more terrain and follow Link continuously with the recovered
GameMaker room bounds and vertical bias. Full 256-pixel room geometry replaces
the old 224-pixel storage projection. Includes the Castle Prison model fixes
from v50. Game saves now use format 38 and require a new run. All 53 automated
tests passed; the mine bridge camera was exercised in both directions in
Azahar. See [the v51 report](docs/FIDELITY-V51.md), including remaining limits.
The complete build keeps its name: [doi3ds.3dsx](doi3ds.3dsx).

**v49 — Dungeon traversal.** Fix disconnected pit routes, offset doorway approaches, floor-specific walls and railings, stair travel and progression-object placement. Kinstone sites and their reward chests keep doorways clear and respect their floor. All 50 automated tests passed, including 73,124 dungeon screens, 6,216 stair traversals and 6,145 doorway approaches. Physical-console visual verification remains outstanding. See [the v49 report](docs/FIDELITY-V49.md). The complete build remains [doi3ds.3dsx](doi3ds.3dsx).

**v48 — Castle Prison.** Individual cells now support occupied, open and key-block variants, original bar artwork, prisoner movement and animation, and separate dialogue/save state. Jail selection follows the recovered section, orientation and door-mask rules. The 48 automated tests passed, including a 240-seed prison sweep; Pezo's movement and dialogue were observed in Azahar. Large-room camera behavior, screen seams and exact GameMaker random sequences still differ or remain unverified: this is not complete fidelity. See [the detailed audit](docs/FIDELITY-V48.md).

The current game uses **save format 38**, unchanged by v61. Saves already using
that format remain readable; older save formats require a new adventure and
are backed up before replacement. Player profiles are retained. Download
[doi3ds.3dsx](doi3ds.3dsx). Rebuildable native sources and assets are under
[3ds/](3ds/README.md); use the [native build instructions](3ds/docs/NATIVE-BUILD.md).
The entries and build notes below describe earlier development stages.

v45 improves locked-door detection for offset approaches on all four sides and both floors, and explains shutter and Treasure Key requirements. Rooms with two heights retain both wall layers during stair travel; Link draws on the upper layer while using the steps. The 47 automated tests passed; visual verification of the stair rendering on emulator or hardware remains outstanding.

v44 keeps pots out of doorway arrivals on the matching floor. Face Zora's pond and press Interact to trade; Zora shows the prize and keeps your gems untouched if it won't fit. Link can lift and throw placed bombs, bombs made by the Bomb Rod, and red bombs from Hinox and Agahnim. Zirro's bombs remain projectiles that explode on impact. The 47 automated tests passed.

Use [`doi3ds.3dsx`](doi3ds.3dsx). In rooms with two floors, pots, torches, crystal switches, pressure plates and warp pads now respond only on the correct floor. A locked door or closed shutter still blocks Link if he reaches the edge of the screen outside the normal walking transition. The bottom screen shows health, supplies and the mini-map separately, with touch shortcuts for equipment, inventory, map and pause.

Open doorways now assist slightly off-centre approaches earlier, including near wall corners and pits. The repeatable host simulation crossed all 28,804 eligible approaches, covering open doors on levels 1–12.

Guards now treat pits as blocked terrain on their own floor. Link can align with a narrow gap between a wall and a railing even when his position is between whole pixels.

This build uses **save format 35**. Saves from earlier formats do not load; an older save is backed up with the suffix `.pre-v35.bak` before being replaced. The host suite checks the stair sequence through level 13, including the village at level 6, along with both floors of stacked doors, bridges and the final gate. This revision has not been tested through a full playthrough on physical hardware.

The current build also includes the swordless route, the 14 level-3 prisoner variants and their dialogues, profile-wide non-repeating fortune readings, Pezo's letter and Justin's 60/75/80-rupee gift, plus the complete Revival Pendant sequence. Before entering the castle, collect the bombs in the bushes, then open Inventory → Quest and choose “leave sword outside”.

## Build notes (source checkout)

This branch carries the playable binary. The following commands describe the full development checkout with the `3ds/` source tree.

Requires devkitPro with the `3ds-dev` group (`tex3ds`, `3dsxtool`) and Python 3 with Pillow. Run from `3ds/`, after a root `python3 build.py` has produced `../.build`:

```sh
export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM
export PATH=$PATH:$DEVKITPRO/tools/bin:$DEVKITARM/bin
python3 tools/export_dungeons.py ../.build/port/apk/assets/data/data_d
python3 tools/export_roomtpl.py ../.build/port/apk/assets/data/data_r
python3 tools/build_assets.py ../.build/export
python3 tools/export_audio.py ../.build/port/apk/assets romfs/audio.bin
python3 tools/export_front.py ../.build/export ../.build/port/apk/assets/data/data_r
make
```

The result is `doi3ds.3dsx`. Run the tests with `python3 -m unittest discover -s tests`.

## Status

Compiles without warnings and runs in the Azahar emulator; it has never run on hardware. Debug builds (`EXTRA_CFLAGS=-DDOI_AUTOPLAY ...`) must not be shipped.

What was checked, and how:

- Link's sprite sheets (stand, walk, run, sword, push, carry, lift, throw, hurt) were rendered in Azahar and compared with the originals. That check exposed a citro2d pivot bug in the sprite and rotation helpers, which is fixed.
- Collisions use the original GameMaker masks: Link's wall box and enemy hit box, the sword blades (four frames per sword, pixel-exact), the previously ported enemy types and the five newly added enemy types where checked, the pots, Armos, Aghanim, Lanmola and Moldorm. `tests/game_test.c` covers them.
- Combat follows the decompiled scripts: health in eighths of a heart, 80 invincibility ticks, per-source knockback, damage scaled by DEFENSE, the LinkSwordDamage table, graded bomb damage, the charged spin, the original drop pools and pickup amounts, and the four bosses (`boss_*.c`) with their own scripts. Dungeon template order is shuffled per player in the save, Save Tents follow dungeons 4, 6, 8, 10 and 12, and rooms scroll as Link crosses a door. `tests/game_test.c` covers each of these through the game step.
- The claw machine plays its original music and motor loop (`Music_ClawMachine`, `Sound_ClawMachine_Motor`). A full round ran in Azahar; the audio itself was not listened to.
- The start-up flow follows the original's. The title (sky, castle, logo, triforce, sword, sparkles and the fading text), Select User with five players, the name entry on the 13 by 6 letter grid and the Start Game page with its bonus item were rebuilt from the decompiled `oTitle`, `oMenu` and `LetterGrid_*` code and their sprites. In Azahar the title with its fade, Select User (the inactive window uses the original's grey-outlined font), name entry (typing a name) and the start outside were seen on screen.
- A new adventure starts outside, in the South room of the original's two-room level 0 at (128, 468): the night, the rain with its splashes, the leaves and the lightning of `oIntro`, then Link walks up out of the dark for 40 ticks with the controls taken away and the level name shows. The outside is four screens (the South and North rooms are 256 x 512 each); the port scrolls them one 224-pixel cell at a time, so its camera differs from the original's following camera by 8 pixels. Its 74 walls were compared one by one with the `oWall` grid (231 boxes, 48 x 64 at x, y + 8), and the path tiles are not solid. The 15 bushes are cut by the sword, arrows, the boomerang and the hookshot (they fly on) and by bombs within 32 pixels, four of them hiding bombs. A bomb within 16 pixels of the castle door's box opens the gate; the opening is 16 pixels wide, so only x = 168 fits and Link slides into it from a few pixels off-centre. Walking into the entrance wall shows the original's message two pixels before Link stops. The Frog of the castle cell talks when Link faces it from its left (the original also allows from below). Each player has a save of their own; a save from before the user menus becomes player 1.- The menus after the title were ported from `oMenu`, `oMenuWin`, `oCredits`, `oInputRemap` and the patch's menu files: Start Game, the Character grid (nine characters, each with its own sprite sheet), the Controls page (eight verbs remapped one at a time; a button taken from another verb swaps; Confirm, Back and Start keep their buttons), the rolling credits (seven pages) and the Challenges hub with its three tabs. Their layouts, texts and tables are in `front.c`, `setup.c`, `controls.c` and `credits.c`, covered by `tests/ui_test.c` and `tests/users_title_test.c`.
- Challenges: the patch's twelve graded options (Start hearts, Max hearts, Max defense, Darkness, Start slots, Max rupees, Shop prices, Enemies, Curses, No map, No food, Wall Master) with the Hero's Path, Second Quest and Master Quest presets, plus the base game's seven toggles, are stored per player in the save. All twelve act on a run: Start hearts, Max hearts, Max defense, Max rupees, Shop prices, Enemies, No map and Wall Master as before, and now Start slots (the cap on usable kinds, 5 less the step plus one per bag), Curses (the chest odds, with the original's twelve effects, tasks and announcement), No food (no meals drop or sell) and Darkness. The port had to invent the carriers these need, so they are adaptations: ten usable kinds (boomerang, bow, hookshot, rod, potion, food, antidote, ring, cape, orb), one food slot for all five meal classes with the meal chosen automatically, a bag priced 70 plus 30 for each one bought, a curse that survives a Save Tent, no boss retune mid-fight under Tough, and the claw not counting towards curse tasks. Darkness follows `Lighting_GetRoomStatus` (a natural chance by level, More, All dark, No lights) with one wall light per plain wall, torches that Link lights (they persist per level but are not saved to disk), Link's flickering lamp and an estimated tent light; the outside is lit only by Link under Pitch Black, and All dark and No lights do not apply there. A dark room darkens through a multiply pass on a grid, which cannot brighten above 1; the door fade, the Heat tint, pickup lights and the star light are absent. Host tests cover the values, presets, caps, prices, enemy scale, curse rules, light curve, room rules and the save round trip.
- The Wall Master of the patch (`wallmaster_*.gml`) is ported as `wallmaster.c` with its sprite, chase speed, idle frames, spawn wait and damage by level, and is on when the Wall Master option is. The hand chases, lunges and hurts Link in Azahar. It attacks only under the original's NovaCanAttack rule: Link idle, swinging, charging, spinning or lifting, never hurt, bounced, shocked, walking, running, pushing, using the boomerang, bow or rod (for the length of their animation) or holding the hookshot out. It freezes during room scrolls. Falling into a hole pauses the port's gameplay during the fall; its stairs are instant level changes, which destroy the hand and respawn it after 200 ticks as the original does; the original descent animation is skipped. `InDoor_Full` (Link standing in a doorway), the powder and the star are not modelled; the cape prevents the hand from attacking, and the order of Link's and the hand's steps within a tick is uncertain by one.
- The dialogue box (`oDialogueBox`, 200 x 62, three lines, scrolled with A or B) shows the message the original gives when Link has no bombs; its 9-slice margins (6/7/6/7) are the sprite's real ones, and the other windows use 6/6/6/6 (`sMenuWin`) and 3/3/3/3.
- Audio: the music of each level (the Cave on level 6, the final hallway on level 13), the bosses, the title, the credits theme, the rain, the claw machine and the sound effects are read from the original's audio and played through the DSP. The firmware's DSP is HLE in Azahar, so none of it has been heard.
- The emulator ignores citro2d colour tints, so the title's multiplied fade and the inactive font use pre-baked sprites rather than a tint. The title's water shaders (heat haze and pixelate) cannot run on a 3DS, so `tools/title_water.py` bakes one static image from them (Distort2 amount 6, speed 0.028, pixelate cell 4), assuming a 1600 x 900 application surface, repeating noise and linear pixelation; it was checked only by eye against `docs/screenshots/title.png`. The rain plays at 0.3: in the original `Intro_ShowLink()` runs before the rain starts, so its 0.7 gain never applies.
- `python3 -m unittest discover -s tests` runs the unit, game-logic, audio and review tests. Debug builds also read `DOI_FRONT` (1 Select User, 2 name entry, 3 Character, 4 Controls, 5 Challenges, 6 credits, 7 name grid with Down held), `DOI_CREDITS`, `DOI_WALLMASTER=<level>`, `DOI_BEAM`, `DOI_TUNIC` with `DOI_TCHAR`, `DOI_DARK` (0 to 2) and `DOI_MAP`, `DOI_DIALOGUE` (0 slows the intro, 1 and 2 open the no-bombs box) and the capture helpers `DOI_AUTOPLAY`, `DOI_ARCADE`, `DOI_INVENTORY`, `DOI_SHOWCASE`, `DOI_LINKSHEET` and `DOI_SELECT`; they are for development only.

## Gems, pendants and exchanges

The nine original gem colors can drop from enemies or be won at the claw machine and are kept separately. Open the inventory and use L or R to see the collection and the eight pendants. At Zora's pond, choose two identified gems with the D-pad and A; B cancels. The original's 45 pair rewards are recorded in `source/gem_rewards.c`, and all eight opal-plus-color combinations can give their respective pendants. The arrow quiver, bomb bag, inventory bag, bow and lamp are also available through their original gem pairs, along with the previously supported equipment and supplies. The arrow capacity is 40, or 80 with the quiver; bomb capacity is 8, or 16 with the bomb bag. The 60-arrow and 10-bomb rewards require the matching upgrade and enough free capacity; otherwise both gems are kept. Some original rewards refer to items still missing from the port: those exchanges are refused without consuming either gem. Exact chest and shop availability and some pendant effects are adaptations, and these additions have not been checked on an emulator or physical console.

The five potion types retain their identities: health, magic, combined, antidote and milk. The four rings convert magic into health, rupees, bombs or arrows; when the bomb or arrow capacity is full, the generated ammunition drops onto the floor. The cape consumes magic and blocks hits while equipped and active. Fire, ice and fairy orbs are kept separately; the legacy untyped claw orb total is preserved separately and cannot be used. The six rods have their own original icons and variants; newly exchanged rods hold 16 charges. In the inventory, X changes the selected potion or rod. Face a rod charger with a rod equipped and hold A to add one charge every 13 ticks, using magic. L/R opens the collection and extra-items pages, where X changes the ring or orb variant and A equips it.

These systems remain adaptations: rod chargers appear at the two forced original locations and at a deterministic subset of original Kinstone sites; placement and graphics remain approximations. Fire rods newly obtained through chests or shops now use charges; legacy fire rods can still use their former direct-magic behavior. Rod transformation and frozen/stoned enemies are simplified; orbs are lifted and thrown before breaking, and fairy orbs release two collectible fairies. Fire and ice towers use the original 14 animation frames, ice tint, seven patterns, 16-by-48 collision area and ten-frame active period. Their lighting is adapted to the 3DS renderer, and their attacks stay on the floor where the orb broke. The cape prevents hits and affects enemy sight, pursuit, attacks and awakening for the types checked against their original scripts; other targeting details may still differ. The inventory uses separate cells for different variants. Potion variants have a three-per-type limit. Sodas heal three hearts and stack by flavor. Zora and Kinstone rewards can grant sodas or the six-slot Treasure Bag; the Arcade vending machine sells sodas for 15 rupees. The new items have not been checked on hardware or an emulator.

The wallet challenge limit also applies to arcade winnings, including when a Pikit temporarily holds rupees. Existing saves with a balance above their selected wallet limit can still be loaded; that balance is retained until spent, without adding further rupees while it remains over the limit. No save-format change is required.

See the current build note above for save compatibility.

## Village (work in progress)

Level 6 is no longer skipped. Its six central areas and six fixed outer areas select their original numbered room templates, including water rectangles; wall rectangles and house footprints are imported for the central areas. House roofs use one repeated original roof tile. Fifteen house doors lead to the matching original interior templates, with door positions clamped within the screen and return positions reconstructed from the destination after loading a save. The two-screen pub returns through its lower cell. Thirteen families of interior furniture use their reconstructed full original atlas images, variants and template positions. Their collisions remain simplified to 16-pixel cells, and collision-clearing can differ from the drawn furniture. Three connections are approximations that make the fixed level graph traversable; terrain is reduced to 16-pixel cells and may be cleared to keep entrances connected. This is not yet the original village: most village graphics and interior decorations, character activities, shops and most arcade activities have not been ported. The claw machine is playable inside the arcade; four slot machines and three video-poker machines are playable in the pub. Face a cabinet and press A, then B to return to the room. Their locations follow the original templates and the backport patch. Cabinets use the original 24 by 20 collision rectangle. All 31 character placements represented by village NPC objects have sprites and cycle through their original ordinary dialogue lines in template order; conversation indices are not stored in saves and reset at the start of a level; four walking villagers follow their original waypoints at the original speed with fixed pauses; the old lady’s appearance and speech are simplified, and Zelda changes her reply after the first conversation, and the elder gives a wishing stone once with the claimed state retained in saves. The book-to-treasure-key chain is connected; other conditional responses, quests and special interactions remain incomplete, and the complete route has not been checked in an emulator or on hardware. Automated collision checks cover the approach to the fifteen house doors and the fixed quest targets; the title screen has been checked in Azahar.

## Video poker

Three pub cabinets now offer Jacks or Better with the original 52-card artwork, hand rankings and 1–5 rupee stakes. Before dealing, use Left/Right to change the bet and A to deal. Select cards with Left/Right, press A to hold them, then X to draw the others. B returns to the pub; an unfinished dealt hand is drawn and settled before leaving. The presentation and controls are adapted to 3DS, and the activity has not been checked on a console or in an emulator.

## Quest inventory (work in progress)

The book, mirror, mushroom, magic powder, medallion and treasure key now have distinct inventory identities and an inventory page. Magic powder uses one usable-item slot. The trade rules operate on the player inventory, reject duplicates and preserve offered items when refused or when the reward cannot fit. The lost book is under the original purple bush in village area 4. Talk to the librarian, the mirror owner, the potion seller, the transformed tree and the king to carry out the trades; select the powder on the quest-items page and press A near the tree. The special key opens the royal treasure-room door. Yes/no offers default to No. Item handoffs, the tree transformation visual and one-step book pickup are simplified, and the full physical route has not been checked on an emulator or device.

Saves store these quest items, completed trades and the tree transformation.

## Terrain and switches

The room-template export retains water, pits, holes, floor spikes and full-carpet rectangles separately, including obstacle-room templates. Water is walkable; spikes inflict the original 1.5-heart base attack and respect the Protection pendant; holes cause a one-heart fall and return Link to a nearby safe point. Some pots hide a floor switch that reveals a chest when stepped on, and the switch and chest state survive a save. Carpets use the original level tiles; some template-defined monument positions have a simplified solid decoration. Old v2 room-template files remain readable.

The room-template reader now retains all ten original template classes (644 templates); older four- and seven-class files remain readable. In ordinary rooms, unconditional interior walls, rails and fixed blocks from WallsCommon are imported as solid 16-pixel cells; a connectivity check may remove them to preserve a route. Shops, fairy fountains, gem ponds and secret treasure rooms select their corresponding original class-8 model deterministically, checking transformed door-side codes, and use imported water, carpets and one monument where available. Their existing fixed-position interactions and rewards remain in use; these models do not yet reproduce all original object placements, exact door positions or the original special-room probability and reward rules. When no compatible model is available, the existing room layout is retained. Section IDs and wall types are now retained from dungeon templates and transformed with the dungeon; compatible class-7 models are selected using their original built-in section, transformation and door codes. Matching falls back to ordinary rooms when a compatible model is unavailable. The numbered mine areas and fixed boss, save, final hallway, village treasure, Zora and mine wish-room templates are selected where the port has corresponding rooms. Their complete objects and multi-floor rules are not yet implemented; terrain is still reduced to the port’s 16-pixel cells and may be cleared to keep routes open. Existing v1 dungeon files remain readable. Rails currently block projectiles like other walls.

These are adaptations: room selection, terrain probabilities and the 16-pixel approximation of the original 8-pixel shapes are not identical to the original. To avoid trapping the player, the port can remove holes when they disconnect exits. A fall returns Link to his last safe position, without the original animation; water animation and carpets are simplified, and enemy hole interactions remain absent. Enemies marked for water in the original draw animated waterlines when grounded, using the normal, mine or blood palette; sprite widths and offsets are approximate. The floor-switch placement is a deterministic approximation, not the original section puzzle generator. Crystal switches and red/blue blocks are placed in a subset of rooms as a compact adaptation; sword hits and arrows toggle the blocks, and both states are checked for a route through the room. Crystal position, block geometry and their visual animation do not match the original section puzzle generator. Moving-floor rectangles from the original obstacle templates push Link by 0.5 pixel per tick in the transformed direction. Waterfall rectangles from the special templates use the original animated waterfall and foam sprites in separate upper and lower drawing passes, with the original looping sound attenuated by distance. The 16-pixel reconstructed geometry, room selection, shader palettes and transitions are adaptations. Section walls marked for switch blocks now use their original section geometry and color, and a reachable original crystal position; sword hits or arrows toggle them using the saved level-wide state. Their shapes use 16-pixel cells, crystals are chosen deterministically, and a section puzzle is omitted when its crystal cannot be reached safely from each entrance. Original placement probabilities, animation and precise projectile collision differ. The mine’s two original bridge rectangles, horizontal and vertical, are imported with the original atlas art and make holes underneath traversable; the vertical bridge has narrow side rails and the horizontal bridge keeps its lower rail where its full width is visible. Source cells are projected onto the 224-pixel playfield at screen seams, so the cross-screen bridge remains walkable. Bridge geometry is approximated by 16-pixel cells; it is not yet possible to walk on a separate lower floor underneath a bridge, and the horizontal rail is omitted at the seam. Rooms marked with the original door-switch objective now close their switch doors until Link uncovers and steps on a floor switch; they open without using keys and remain open after leaving or saving. The switch uses an accessible original pot position where available, or a central pot as a fallback. Multi-screen rooms keep the switch state at the room origin. Original torch and push-block switch variants, door animations, most monument styles and other set pieces remain missing. The save format for this build does not load older games. These additions have not been tested on an emulator or a physical console.

## Review of the original GML

[docs/REVIEW.md](docs/REVIEW.md) classifies all 588 functions, 322 objects and 33 patch files of the original. It is generated from `tools/review_data.py` and checked by `tests/test_review.py`; `python3 tools/gml_review.py --refresh ../.build/dump` rebuilds the inventory.

It is not a line-by-line comparison of everything: 51 functions were compared in full, 14 in part, and the other 523 were classified by role against what the port contains. The report lists 16 measured deviations (damage, knockback, invincibility length, drops, pickup amounts and more).

The Slarok uses the original energy index 5 for its starting health and weapon damage, including the Tough challenge. The rock speed (2.5) and knockback (1.25 for 12 ticks) were checked against the original projectile Create events. The Rope Step event has no sight-based charge.

## Gaps versus the original

- **Dungeon layout and progression.** Some fixed, section and mixed-height rooms still fall back to simplified outlines or models. The port may clear obstacles to preserve routes. Link can walk above and below the mine bridges, but enemies, dropped items and some attacks do not consistently respect the two heights. More seeds need end-to-end checks through key doors, shutters, secret passages and stairs.
- **Room selection and rewards.** Keys, crystal and switch objectives, altar carriers, and hidden gem rooms are present. Their exact selection odds, placement and loot tables still differ. Dedicated rupee and Kinstone-only secret rooms still fall back to small treasure rooms. Kinstone fusion reveals two separately tracked chests; its animation and some rewards are adapted.
- **Equipment and inventory.** Individual cells, variant selection and colored Kinstone fragments are implemented. Sodas and the treasure bag are still missing, so the corresponding Zora trades are declined without taking the gems. Chest and shop reward rules, rod transformation and some item effects still differ. Some systems still keep legacy counters alongside the inventory cells.
- **Enemies and bosses.** Remaining work includes template-defined spike-block tracks, rolling-spike paths and limits, Kyameron masks and effects, guard and mace behavior, water and pit interactions, and several boss timings and effects. The Pikit can steal a represented inventory slot, with a fallback for items not yet represented by a slot.
- **Village and optional activities.** Level 6, houses, villagers and the book-to-treasure-key chain are playable. Some furniture collision, dialogue conditions, quest handoffs, and shops still differ. The claw machine, slots and video poker are present; chess, Zerberk and Pitfall are not.
- **Presentation and verification.** Room-specific music overrides, some scroll and lighting effects, and the original map silhouette remain incomplete. The original exterior shaders are not reproduced. Test audio, controls and performance on physical hardware, and check complete runs across more seeds. The level 1 emulator run above only covers one route.
