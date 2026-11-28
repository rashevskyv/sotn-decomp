# SOTN Redux — Extensible Castlevania Engine Roadmap

> Architecture plan and backlog for `rashevskyv/sotn-decomp` and `rashevskyv/cvhd-recomp`  
> Document version: 0.5 · 2026-11-28 · Status: accepted direction (owner, 2026-11-28)  
> Repository: `rashevskyv/sotn-decomp`, branch `switch`  
> Ukrainian edition: [ROADMAP.uk.md](ROADMAP.uk.md)

## 1. Goals and principles

Build SOTN Redux on the existing sotn-decomp repository (`rashevskyv/sotn-decomp`) as a native, extensible implementation of Castlevania: Symphony of the Night that preserves the accuracy of the original while enabling systematic content imports from Saturn, PSP, Aria of Sorrow (AoS), Dawn of Sorrow (DoS), Portrait of Ruin (PoR), Order of Ecclesia (OoE), and Harmony of Despair (CVHD).

The primary goal is **full control over engine execution and the ability to modify behavior at any required stage**, from input, physics, and AI to rendering, room transitions, and saves. Decompilation is not a standalone goal, campaign, or project completion requirement. Recover code only when needed for a feature, bug fix, behavioral investigation, or reuse.

**Upstream-first, without blocking development.** Reuse existing sotn-decomp implementations whenever available. When an original function must be recovered, make it suitable for contribution to sotn-decomp whenever practical: unchanged original semantics, upstream coding style, correct game version, and matching verification according to upstream requirements. Separate clean recovery from new mechanics, optimizations, and native-specific changes. Contribute useful changes through independent upstream PRs; waiting for acceptance must not block SOTN Redux. Where matching requires disproportionate effort, a verified local non-matching implementation with a documented rationale is acceptable. Do not rewrite working code merely for statistics or modernization.

**SOTN Redux** is the umbrella project. **SOTN Classic** is the original game and the shared Native Engine, not a separate executable or temporary milestone. The GitHub repository is `rashevskyv/sotn-decomp` (default branch `switch`); renaming it needs owner approval. The port itself is released as "sotn-native".

- **Classic / original preset:** PS1 campaign and original presentation with optional gameplay/content modifications disabled. Native platform necessities remain active.
- **Classic / enhanced presets:** independent Saturn, PSP and quality-of-life modules, individually configurable. A convenient Saturn or PSP preset selects a compatible set; it is not another runtime.
- **Expanded:** optional content and rulesets (Soma, Shanoa, new worlds, etc.) built on Classic's Native Engine through the same extension system. Not a separate engine.

Primary platforms are Windows x86-64 and Nintendo Switch (ARM64): the owner plays and tests the Windows exe and the Switch NRO. Linux x86-64 is used for headless tests and CI. Do not inherit CVHD Recomp's performance limitations. Mod support is a core product requirement, not an optional future experiment; arbitrary third-party executable plugins and hot reload are separate decisions.

## 2. Confirmed current state

Sources: [sotn-decomp, switch branch](https://github.com/rashevskyv/sotn-decomp/tree/switch), [README](https://github.com/rashevskyv/sotn-decomp/blob/switch/README.md), [CMakeLists.txt](https://github.com/rashevskyv/sotn-decomp/blob/switch/CMakeLists.txt), [CVHD Recomp README](https://github.com/rashevskyv/cvhd-recomp/blob/HEAD/README.md). Reviewed on 2026-11-28. This is a review of documentation and selected files, not the result of a local build or comprehensive audit.

| Component | Confirmed | Next direction |
|---|---|---|
| SOTN Redux | Port based on sotn-decomp and psyz; C17/C++17, CMake, Windows/Switch (Linux for headless tests and CI) | Do not build a separate parallel engine |
| Saturn/PSP | Experimental Saturn stages, PSP Maria, character selection, familiar cards | Stabilize and use as import references |
| Native modules | `src/pc/`, `src/pc/pl_arc.c`, `pl_ric.c`, `pl_maria.c`, `stages/`, `bosses/` | Investigate existing dispatch and extension points |
| Core logic | `src/dra/`, `src/ric/`, `src/maria/`, `src/st/`, `src/boss/`, `src/weapon/` | Inventory functions and dependencies |
| Entities | `include/entity.h`, `include/stage.h`, `include/game.h`, `include/enemies.h` | ABI, IDs, lifecycle, collisions, slot rules |
| Graphics | psyz, `tools/sotn-assets`, `tools/gfxsotn`, `tools/spritesheet.py`, `tools/gfxstage.py`, `tools/saturn` | Extend the existing pipeline rather than duplicating it |
| Tools | `src/pc/editor_net.c`, `room_teleport.c`, `spawn_point.c`, `replay.c`, `wide_test.c` | Evaluate suitability for automated testing |
| Decompilation | `tools/progress.py`, `tools/decompile.py`, `tools/m2c`, `tools/asm-differ`, `tools/mipsmatch`, `config/` | Add native-readiness metrics |
| Testing | README describes manual testing; `docs/TESTING.md`, CI workflows and individual test files (`replay.c`, `wide_test.c`) exist | Inventory and extend them; do not assume tests are entirely absent |
| CVHD Recomp | ReXGlue; Switch libnx/deko3d; PC Vulkan; STFS/TU/DLC extraction | Asset donor and behavioral reference, not an SOTN runtime dependency |
| CVHD limitations | README reports ~40–45 fps without the 30 fps cap, no multiplayer, limited testing | Do not copy the complete original PPC/SDK architecture |

sotn-decomp has open issues #15–#22 (owner bug reports). The backlog below is derived from the discussion and repository structure review; it is not yet synchronized with those issues. The decompilation percentage and number of assembly stubs in the actual native build have not been measured.

## 3. Architecture: evolve the existing code

```mermaid
flowchart TD
    ROM[Owned PS1 / PSP / Saturn / GBA / DS / XBLA images + TU + DLC]
    ROM --> EX[Host-side asset extraction and normalization]
    EX --> IR[Intermediate format + manifest + provenance]
    IR --> PACK[Validator and asset compiler]
    PACK --> REG[Enemy, ability, room and character registries]
    LEG[Existing sotn-decomp + native adapters] --> CORE[Shared C17 gameplay logic]
    REG --> CORE
    CORE --> CHAR[Alucard / Richter / Maria / Soma / Shanoa / others]
    CORE --> WORLD[Camera, rooms, entities, combat, saves]
    CHAR --> PLAT[psyz and native platform adapters]
    WORLD --> PLAT
    PLAT --> WIN[Windows]
    PLAT --> NX[Switch]
    PLAT --> PC[Linux]
    CV[CVHD Recomp / DS reference runs] -. behavioral reference .-> CORE
```

### 3.1. Logic accessibility and upstream contributions

For functions needed by the current task, record its module, original address/symbol and version, implementation, dependencies, test coverage, and architectural readiness separately. Do not confuse matching status with behavioral verification status.

| Dimension | States |
|---|---|
| Implementation | ASM / RECOMP / C_MATCHING / C_NON_MATCHING / NATIVE_ADAPTER / STUB |
| Verification | UNTESTED / SMOKE / DIFFERENTIAL / REGRESSION |
| Readiness | LEGACY / DOCUMENTED / EXTENSIBLE |

Workflow: identify calls and data → reuse upstream C if available → compare with original code → recover semantics → write a test → replace the implementation → only then refactor. For CVHD PPC code, record inputs/outputs, update order, RNG state, timing, and state-machine transitions; port the algorithm rather than the PPC runtime. Do not pass host pointers or raw structures between engines.

Preserve signedness, overflow semantics, fixed-point arithmetic, RNG order, native gameplay tick frequency, collisions, and entity update rules. Account for undefined behavior, endianness, alignment, and pointer width in C; `include/entity.h` already contains `PLATFORM_64BIT` adjustments. Do not alter structure layouts before investigating dependencies. Deserialize legacy data explicitly.

#### Two independent layers

1. **Original behavior:** recover the original function without changing behavior. Keep the diff minimal, use upstream names and types, and test against the corresponding original binary. If the result meets sotn-decomp requirements, prepare an independent upstream PR documenting the version, symbol, verification, and dependencies.
2. **Native extension:** implement an adapter, new handler, hook, or separate modified function in SOTN Redux. Do not mix behavioral changes, new data structures, soul/glyph mechanics, or platform optimizations into a clean decompilation PR. Preserve function provenance and the ability to synchronize with upstream.

Do not require the decompilation of an entire module before adding a feature. If existing C code or a safe adapter already provides control over the required behavior, that is sufficient. Matching statistics are useful to upstream, not a SOTN Redux KPI.

#### Execution control and extension points

Provide three levels of control: **observe** (read state, traces, debugging), **modify** (adjust parameters or results at a controlled point), and **replace** (substitute function/subsystem behavior). Prioritize access through C source and explicit contracts; a universal hook at every instruction is unnecessary. For each new use case, identify the smallest required extension point: before/after player updates, damage calculation, enemy death, spawn/despawn, room transitions, animation events, rendering, loading or saving state. Do not assume these hooks already exist.

Document call order, whether results can be modified, state ownership, reentrancy, cleanup, and RNG interactions. Disabled extensions must not change Classic behavior. New mechanics can use local statically typed callbacks/dispatch or direct C function replacement; a public executable-plugin ABI, scripting, and hot reload are separate decisions, not first-release requirements.

Success criterion: every area needed for a modification can be located, understood, verified, and changed without patching raw machine code or waiting for full-game decompilation.

### 3.2. Character contract

Start by auditing `src/pc/pl_*.c`, `src/dra/`, `src/ric/`, `src/maria/`, and `include/player_steps.h`. Do not assume all characters already share identical state structures. Separate common operations from character-specific state machines. Example of a **proposed**, not existing, API:

```c
typedef struct CharacterContext CharacterContext;
typedef struct AbilityEvent AbilityEvent;

typedef struct {
    void (*Init)(CharacterContext* ctx);
    void (*Update)(CharacterContext* ctx);
    void (*OnAbility)(CharacterContext* ctx, const AbilityEvent* event);
    void (*OnEnemyDefeated)(CharacterContext* ctx, u32 enemyId);
    void (*OnRoomEnter)(CharacterContext* ctx);
} CharacterOps;
```

Initially, adapters delegate to existing implementations. Do not move Alucard into a new class in one large change. The API must account for HUD, equipment, hitboxes, animation events, collisions, input, cutscenes, progression items, and movement differences. Verify that each character can complete the game, not just fight in a test room.

### 3.3. Shared abilities, distinct acquisition rules

Separate layers: content definition → effect mechanics → acquisition → equipment → progression → UI. Shared primitives: projectile, beam, summon, melee hitbox, aura, healing, stat modifier, status, movement, warp, and time control. Soma uses souls; Shanoa uses glyphs and glyph unions; Charlotte uses spells; Belmonts use subweapons and mastery. Do not force every character into one inventory or identical MP costs.

Example authoring schema (JSON; generate compact C tables or a binary pack at build time):

```json
{
  "id": "sotn.soul.blade_master",
  "owner": "sotn.enemy.blade_master",
  "category": "enchant",
  "effect": "stat_modifier",
  "stat": "STR",
  "values": [4, 8, 12],
  "source": {"kind": "adaptation", "verified": false},
  "localization_key": "ability.blade_master"
}
```

This is a hypothetical ability, not canonical Blade Master parameters. For timed effects, define duration in ticks, stacking rules, resource costs, cleanup on room changes, pause behavior, and save compatibility. Stable IDs must not depend on record order. Validate references to animations, sprites, localizations, enemies, and resources before building.

### 3.4. Map, entities, and saves

Initially work within existing limits and use adapters. Determine the actual limits of the entity pool, primitive pool, VRAM/CLUT, overlay-local IDs, castle flags, room layout, and save layout. Expand one limit at a time while checking compatibility. For example, `LayoutEntity` in `include/stage.h` has a fixed 10-byte layout; do not change it without an import adapter.

Introduce global stable content IDs at the new layer, mappings to legacy local IDs, controlled slot allocation, and separate flags for additional worlds. Do not store raw pointers or C structs in saves. For gameplay-changing modules and Expanded, propose a versioned save format with migration, backups, and atomic writes. Do not overwrite Classic saves with an incompatible format; create a separate slot when importing.

### 3.5. Classic, native Saturn integration and the mod platform

**One authoritative simulation.** PS1, Saturn and PSP assets may have different importers, but room transitions, player state, collision queries, entity lifecycle, combat, rendering submission, map flags, audio and save state must use Classic's shared contracts. Do not maintain a permanent second Saturn simulation/compositor. A Saturn-specific effect or conversion adapter is acceptable when it feeds the same engine; not every source-specific routine needs to be generalized.

The owner reports that Saturn rooms currently work through workarounds and suspects a separate Saturn rendering path composited over the main game. The pinned source audit in §14 confirms an alternate layer renderer, but not a separate Saturn runtime. Audit `src/saturn/`, `src/pc/stages/`, `src/st/`, `tools/saturn/`, stage registration, texture uploads, primitive submission, collision and transitions; record exactly which paths are shared or duplicated. Keep the working implementation as reference until the replacement passes tests. Use the existing partially integrated Underground Garden as the reference; then migrate Cursed Prison and the two inverted zones (see §14). Preserve source-specific palettes, animations, transparency and behavior when enabled. Avoid rescaling pixel art merely to match display resolution.

**Built-in optional modules (proposed stable IDs):**

| ID | Scope / acceptance |
|---|---|
| `saturn.stages` | Underground Garden, Cursed Prison, corresponding inverted areas and connectors; shared simulation, map and saves |
| `saturn.stage_titles` | Saturn-specific animated location-name introductions; compare with original frames and timings |
| `saturn.third_hand` | Saturn third-hand/item-use feature; verify exact source behavior and input before implementation |
| `saturn.visuals` | Individual Saturn graphical effects/variants, with per-feature switches where useful |
| `saturn.maria` | Distinct Saturn character with own state, attacks and assets; experimental until HERO-09 |
| `psp.maria` | PSP playable Maria and associated resources; preserve existing working behavior |
| `ui.menu_modern` | Existing modified menu, extracted behind a reversible option |
| `ui.hud_modern` | Existing modified HUD, independent of menu and aspect ratio |
| `video.widescreen` | Existing 16:9 implementation as an optional module; original 4:3 presentation remains available; audit camera, culling, spawning and UI anchors |

Other existing enhancements (localization, voice packs, familiar cards, controller icons, rumble) should be inventoried and classified as platform settings, content packs or modifications; not every setting needs a plugin. Presets: Original, Saturn-enhanced, PSP-enhanced and Custom are proposed defaults; Expanded is a ruleset/content family, not a second runtime. Allow mixing compatible features, e.g. Saturn stages + PS1 visuals + modern HUD; unavailable donor assets disable affected modules with a clear explanation, never silently replace content.

**Mod architecture:** Start with statically linked C17 modules registered by stable IDs, plus external data-only packs (manifest, assets, localization, room/ability definitions). Built-in and third-party data packs share discovery and validation. Each manifest declares ID, version, supported engine API, dependencies/conflicts, asset requirements, save impact, and permitted extension points. Use deterministic dependency ordering, explicit conflict resolution, namespaced stable IDs and validated paths/sizes; reject cycles, missing references and incompatible versions. No automatic execution of arbitrary downloaded native code. On Switch, built-in code can be compiled into the NRO; do not require dynamic libraries. Add new external content without rebuilding when existing handlers suffice; new executable behavior can initially require a source-level module and rebuild. A public scripting ABI is deferred until justified.

**Activation and persistence:** Provide a Mods screen in the port menu (or main menu) with installed/enabled state, dependencies, missing assets, presets, descriptions and restart/save warnings. Visual-only changes may apply at safe boundaries after testing. Changes to world topology, player rules or saved IDs apply on restart/new game or through an explicit validated migration. Persist enabled module IDs/versions and relevant config in a versioned profile; include gameplay-affecting manifest fingerprint in saves. Never silently load a save with missing required content or overwrite it; offer compatible profile restoration and backup. Classic without mods must remain available from the same build. Do not persist runtime pointers.

**Migration order:** extract current menu, HUD and widescreen into independently switchable modules before adding many new ones; build the minimal registry and UI; port Saturn rooms into shared contracts and stabilize both Maria variants; enable Saturn visual and gameplay variants separately; then consume the same APIs for Soma/Shanoa and donor packs. Maintain the current fallback until its replacement is verified, then remove redundant paths. Engine development should be driven by feature needs, not by rewriting all legacy code.

## 4. Bestiary and ability matrix

### 4.1. Required outcome

A unified catalog of all SOTN records (PS1 US as the initial scope; Saturn/PSP/new enemies in separate namespaces), AoS/DoS/CVHD souls, OoE glyphs, and applicable PoR mechanics. The earlier chat report used 146 SOTN records and proposed potential coverage of 121; this is **not a verified dataset**. Lists of analogues and unassigned souls, categories, and effects must be reverified. Do not treat the previously proposed 100% as a confirmed result.

Record fields: `enemy_id`, `bestiary_index`, `name_en`, `name_jp`, `source_game`, `variant`, `sprite_id/hash`, `behavior_id`, `soul_id`, `glyph_id`, `match_type`, `evidence`, `effect_id`, `source_ability_id`, `status`, `notes`. Document multi-phase bosses, unkillable enemies, body parts, and enemies absent from the bestiary separately. Define soul acquisition rules for them (first victory, destruction of a part, special trigger, etc.).

Match classes: exact (canonical), alias (renaming), variant (related monster), sprite_reuse (shared graphics, not necessarily the same creature), named_ability (obtained without a drop), adapted (deliberate substitution), unmatched. Do not equate similar sprites with identical mechanics. Source and verification level are mandatory.

### 4.2. Target balance

| Category | Guideline for 146 records | Purpose |
|---|---:|---|
| Bullet / active attacks | 60 | Projectiles, strikes, elements, summon attacks |
| Guardian / sustained | 35 | Defense, auras, companions, transformations |
| Enchant / passive | 40 | STR/CON/INT/LCK, MP/HP, resistances, economy, drops |
| Ability / traversal | 11 | Movement and special mechanics |
| Total | 146 | Design guideline, not a quota or canonical count |

Passive +4/+8/+12 stat bonuses are a normal part of an RPG. Balance early and late game, stacking, synergy, maximum levels, DPS/MP ratios, and progression accessibility. Two different souls may use the same effect handler, but each bestiary record must have its own stable ID and meaningful effect/parameters. Do not promise 146 entirely different algorithms. Do not duplicate the same soul without an explicit decision. Track coverage and distinct effects separately.

Initial experiments (original mechanics require verification): Blood Skeleton → regeneration, Owl → bird summon, Spellbook → homing magic projectiles, Shaft → orbiting spheres, Olrox → energy beam. Verify named Ability Souls separately, including Galamoth, Hippogryph, Grave Keeper, and Doppleganger. Do not automatically accept the previous matching list.

Particularly interesting unassigned mechanics to investigate and adapt: Puppet Master teleportation, Zephyr/Chronomage time stop, Peeping Eye secret detection, Headhunter collection bonus, Lubicant low HP → increased strength, Killer Mantle HP/MP exchange, healing or MP recovery. This is a research direction; verify the effect, version, and whether it already has an SOTN counterpart.

## 5. Asset and room imports

Do not scale sprites merely because screen resolutions differ. PS1 SOTN generally uses a 256×240 framebuffer, DS uses 256×192 per screen, and GBA uses 240×160. The native port's visible area and viewport may differ. First compare character height in pixels, anchors, collision bounds, palette/transparency, and animation durations. Use nearest-neighbor filtering; begin with 1:1 scale as an experiment. Do not assume every asset is HD or 4 bpp without an inventory.

Intermediate format: PNG/indices + palette, frame atlas, pivot, offsets, flips, duration, hit/hurtboxes, frame events, tile layers, priority, parallax, collision, room edges, portals, entities; source hashes and format version. Normalize DS BGR555 and PS1 CLUT while accounting for differing transparency and semi-transparency rules; for CVHD, verify endianness and actual formats for each asset group. Support golden images and round-trip tests where possible.

Donors: [DSVEdit](https://github.com/LagoLunatic/DSVEdit), existing `tools/sotn-assets`, `tools/saturn`, `tools/spritesheet.py`, `tools/pcdata`; CVHD: `tools/stfs_extract.py`, `tools/dlc_install.py`, local game/TU/DLC files. Verify the license of every borrowed tool. Do not commit graphics, audio, text, images, or generated proprietary code without appropriate rights; retain tools, manifests, and original adapter code. Each DLC/donor is optional; missing content must produce a clear error or disable the dependent content. Preserve the project's AGPL-3.0 requirements and dependency licenses.

First vertical slice: one DS room, one ordinary enemy, its original frames and one soul, a door to a test room, save/load. Do not start with an entire castle or a complex boss. Scale up afterward.

| Location/boss | Source | Integration concept | Risk |
|---|---|---|---|
| Demon Guest House / Puppet Master | DoS/CVHD | Gothic branch, traps | Medium: complex scripts |
| Subterranean Hell | DoS | Aquatic area near Caverns | Medium: water, layers |
| Gergoth / tower | DoS/CVHD | Vertical arena, destructible floor | High: multiple phases |
| City of Haze / Nation of Fools | PoR | Separate worlds through paintings | Medium/high |
| Skeleton Cave / Mechanical Tower | OoE | Castle branches | Medium |
| Brauner / gallery | PoR/CVHD | Hub for portals and new worlds | High: progression |
| Astarte / pyramid | PoR/CVHD DLC | Bonus world | Medium |
| Menace / Abyss | DoS/CVHD | Late-game secret arena | High: large primitives, camera |
| Legion / Beelzebub | SOTN/CVHD DLC | Variations of existing bosses | Medium: reuse |

Priorities are conceptual. Before approving specific rooms, verify the map, assets, licenses, and exact source ID. Paintings provide a way to expand the world without immediately rebuilding the two existing castles, but require their own map IDs, save points, and routes.

## 6. Characters — integration order

| Character | Source | Main features | Priority |
|---|---|---|---|
| Alucard | SOTN | Reference, regression baseline | P0 |
| Richter | SOTN/CVHD | Expanded subweapons, optional mastery | P0/P1 |
| Maria (PSP) | SOTN PSP | Stabilize existing implementation | P0 |
| Maria (Saturn) | SOTN Saturn | Finish existing C recovery/bridge; distinct playable variant | P0 |
| Soma Cruz | AoS/DoS/CVHD | Tactical Soul, weapons, passive abilities | P1 |
| Shanoa | OoE/CVHD | Glyphs, dual attacks, glyph unions, Magnes | P1 after foundation |
| Julius Belmont | DoS/CVHD | Whip, subweapons, distinct traversal | P2 |
| Jonathan Morris | PoR/CVHD | Subweapon mastery, broad arsenal | P2 |
| Charlotte Aulin | PoR/CVHD | Spells, CVHD absorption, healing | P2 |
| Yoko Belnades | DoS/CVHD | Elemental magic and staff | P2 |
| Maria (young) | Rondo/CVHD | Magical animals, unique physics | P2/P3 |
| Simon Belmont | CVHD / Chronicles | Retro character or separate visual adaptation | P3 |
| Getsu Fuma | CVHD | Bonus retro character | P3 |

PSP Maria, Saturn Maria and young Maria are distinct implementations; the table contains 13 candidates/variants, not a claim about the number of CVHD characters (11 including DLC). Do not automatically port CVHD multiplayer logic or network dependencies. For each character, specify input mapping, state machine, attack list, animations, resources, hitboxes, HUD, equipment, ability acquisition, save/load, and a matrix of accessible locations and critical transitions. Adapt cutscenes and boss triggers separately. New characters need alternatives to Bat/Mist/Wolf to complete the game, not just new sprites.

## 7. Backlog (ready to convert into Issues)

All rows below are **proposed**, not created Issues. P0 — foundation and regression prevention; P1 — Classic enhancement stabilization and first expanded release; P2 — scaling; P3 — optional features. IDs are stable and tied to logical tasks rather than GitHub issue numbers. Each task has a deliverable, dependencies, and acceptance criteria. `P0*`/`P1*` denote conditional tasks: recover C only if existing code/adapters cannot provide the required control; prepare upstream PRs only for suitable clean implementations. Dependencies on DEC-01/02/03 require verified access to the relevant logic, not completed decompilation or upstream PR acceptance.

| ID | P | Task / deliverable | Dependencies | Acceptance criteria |
|---|---|---|---|---|
| BASE-01 | P0 | Pin revision and reproducible Windows/Switch baseline (Linux for headless CI); inventory build flags | — | Reproducible builds, documented commands, logs |
| BASE-02 | P0 | Map areas needed for modifications, native/ASM/recomp/stub code, overlays, and dependencies; reuse existing tools | BASE-01 | Machine-readable map of access points and blockers; no full-matching target |
| BASE-03 | P0 | Audit `replay.c`, `wide_test.c`, `docs/TESTING.md`, CI and manual tests; deterministic input harness | BASE-01 | Repeatable starting-room trace, RNG and states |
| BASE-04 | P0 | Classic and Saturn/PSP smoke suite, Maria/Richter, saves, widescreen | BASE-03 | Regression baseline and separately documented known bugs |
| BASE-05 | P0 | Audit ABI, entity/primitive pools, VRAM, flags, IDs, save layout | BASE-02 | Limit map with files/symbols and boundary tests |
| DEC-01 | P0* | Enable access to player and dispatch logic; recover C only if needed | BASE-02,03 | Behavioral traces match for selected scenarios |
| DEC-02 | P0* | Enable access to entity lifecycle, damage, and status; recover C only if needed | BASE-02,03 | Spawn/despawn, damage, immunity and drop tests; no regressions |
| DEC-03 | P1* | Enable access to room transitions, animation, and item/save logic; recover C only if needed | BASE-02,03,05 | All declared transitions and scenarios pass |
| DEC-04 | P1* | Prepare suitable original-function recoveries for sotn-decomp: separate commits/PRs, matching under upstream rules | Recovered function | Clean semantics, verification evidence, provenance; upstream acceptance is not a blocker |
| CORE-01 | P0 | Character dispatch adapter based on `pl_arc/ric/maria` | DEC-01 | Three existing characters work without behavior changes |
| CORE-02 | P0 | Combat/entity API and kill, damage, room-change events | DEC-02 | No duplicate drops, leaks, or invalid slots |
| CORE-03 | P1 | Stable ID registry, schema, validator and data compiler | BASE-05 | Duplicates and broken references rejected; deterministic build |
| CORE-04 | P1 | Ability effect runtime: stat, projectile, aura, summon, status | CORE-02,03 | Cost, stacking and cleanup tests; Classic unchanged |
| CORE-05 | P1 | Versioned Expanded saves, migration/backup | BASE-05,CORE-03 | Save/load round-trip; Classic files remain intact |
| CORE-06 | P2 | Expand entity/primitive/VRAM/map limits only as needed | BASE-05 | Boundary stress tests; Switch profiling |
| CORE-07 | P0 | Observe/modify/replace extension contracts for required subsystems | BASE-02,BASE-03 | Demonstrate observation, modification and replacement; disabled hooks leave Classic unchanged |
| DATA-01 | P0 | Canonical SOTN PS1 US catalog, Saturn/PSP separately | BASE-01 | Every row verified against original data, stable ID |
| DATA-02 | P0 | AoS/DoS/CVHD soul catalog with type, effect, levels and acquisition | DATA-01 | Provenance, version, no-soul exceptions, verified effects |
| DATA-03 | P1 | Reverse mapping, source uniqueness, uncovered/unassigned lists | DATA-01,02 | Report separating exact/adapted matches and distinct effects |
| DATA-04 | P1 | Reassign all uncovered SOTN entries, balance passive bonuses | DATA-03 | 100% design coverage; every record has a solution, no hidden duplicates |
| DATA-05 | P2 | OoE glyphs, PoR spell/subweapon mapping; catalog new enemies | DATA-03 | Sources, mechanics, graphics, verification statuses |
| DATA-06 | P1 | Generate interactive HTML atlas from the same dataset | DATA-03 | Search, filters, coverage, JSON export; offline and GitHub Pages if approved |
| ASSET-01 | P0 | Shared asset manifest schema, asset IDs, extraction policy | BASE-01 | Input hashes, source versions, no game data in git |
| ASSET-02 | P1 | DS importer proof of concept using DSVEdit/custom parser | ASSET-01 | One sprite, frames, palette, room; golden images |
| ASSET-03 | P1 | CVHD format inventory, STFS/TU/DLC manifest, parser POC | ASSET-01 | One sprite with confirmed format, accurate palette/anchor |
| ASSET-04 | P1 | Build-time packer integrated into the existing SOTN asset pipeline | ASSET-02,CORE-03 | Reproducible pack without manual PNG copying |
| ASSET-05 | P2 | Full animations, hitboxes, multi-layer rooms, editor preview | ASSET-04 | Golden frames and room validation; invalid-input handling |
| CVHD-01 | P1 | Inventory PPC player DLLs, base/TU versions, symbols and trace hooks | ASSET-03 | Function/event map for Soma and Shanoa, pinned version |
| CVHD-02 | P1 | Recover semantics of 3–5 effects (passive, projectile, aura, special) | CVHD-01,CORE-04 | Behavioral comparison; no CVHD runtime dependency |
| HERO-01 | P0 | Stabilize Alucard/Richter/PSP Maria; shared adapter | BASE-04,CORE-01 | Regression suite; character select, movement, room transitions |
| HERO-02 | P1 | Soma vertical slice: movement, attack, three soul categories, Ability unlock | HERO-01,HERO-10,SAT-10,CORE-04,05; Classic gate | Character selection, 10+ test souls, save/load, test arena |
| HERO-03 | P1 | Complete Soma campaign + all verified/adapted souls | HERO-02,DATA-04 | All declared records implemented; softlock-free route |
| HERO-04 | P2 | Shanoa POC: 2 glyph slots, absorption, MP, union, Magnes | HERO-02,DATA-05,ASSET-05 | Absorption, equipment, 5+ test glyphs, traversal |
| HERO-05 | P2 | Shanoa: full campaign and glyph balancing | HERO-04 | Completion route; all declared glyphs |
| HERO-06 | P2 | Julius/Jonathan/Charlotte/Yoko — separate tasks per character | HERO-02,DATA-05 | Each has distinct combat, progression and traversal rules |
| HERO-07 | P3 | Young Maria, Simon, Getsu Fuma | HERO-06 | Separate profile, clear visual design decisions |
| WORLD-01 | P1 | Vertical slice: DS room + enemy + soul + door | ASSET-04,HERO-02,DEC-03 | Windows/Switch, collisions, return transition, save/load |
| WORLD-02 | P2 | Puppet Master/Gergoth boss POC and arena | WORLD-01,ASSET-05 | Phases, cleanup, reward, death/re-entry |
| WORLD-03 | P2 | Portal/gallery hub, map IDs, world flags | WORLD-01,CORE-05 | Round-trip travel, maps, saves, no sequence breaks |
| WORLD-04 | P2 | DS/CVHD location packs; one task per zone | WORLD-02,03 | Complete navigation, boss, testing of all supported characters |
| UI-01 | P1 | Soul menu, levels, categories, HUD, EN/UK localization | HERO-02 | Switch controls, readability, persistence |
| UI-02 | P2 | Glyph/spell/mastery menus and character selection | HERO-04,UI-01 | Distinct mechanics, localization, gamepad navigation |
| QA-01 | P0 | CI: unit/validation/headless regression, ASAN/UBSAN where available | BASE-03 | Synthetic fixtures without game data; real local tests |
| QA-02 | P1 | Native profiles, stress scenes and Switch budgets | WORLD-01 | Recorded frame time, peak memory, baseline comparison |
| QA-03 | P2 | Playthrough matrix, softlock audit, Expanded release checklist | HERO-03,WORLD-03 | Documented playthroughs and known issues |
| REL-01 | P1 | Profiles/feature flags, packaging, migration docs | CORE-05,BASE-04 | Classic available, Expanded optional, no proprietary assets |
| MOD-01 | P0 | Inventory current switches, build flags and hardwired mods; classify platform settings vs modules | BASE-01,02 | Existing settings preserved; list of owners, assets, conflicts and save impact |
| MOD-02 | P0 | Module registry, manifest schema, dependency/conflict resolution, safe activation lifecycle | MOD-01,CORE-07 | Deterministic order, validation tests, disabled modules leave original behavior unchanged |
| MOD-03 | P0 | Extract current menu/HUD/widescreen into independent modules; restore original presentation | MOD-02,BASE-04 | All eight on/off combinations tested; 4:3 available; no gameplay regression |
| MOD-04 | P0 | Mods UI, presets and profile persistence | MOD-02,03 | Gamepad navigation, individual toggles, preset/custom mix, missing assets and restart warnings. Until MOD-07, the mods UI lives in the L3+R3 port menu. |
| MOD-05 | P1 | External data-only packs, namespace validation, build/local extraction integration | MOD-02,CORE-03,ASSET-01 | Install/remove sample pack without recompilation; reject invalid/conflicting manifests |
| MOD-06 | P0 | Save compatibility policy and module-set fingerprint; safe activation boundaries | MOD-02,BASE-05 | Missing required modules detected; backup/restore and original save round-trip |
| MOD-07 | P2 | Main menu after Press Start: Play / Options; modern file screen (Cross play/new, Select delete, top face button rename, left face button copy; PS1 name entry, copy and erase paths reused); Options shows the player settings of the L3+R3 table (one source); later Mods (after MOD-02) and new-game start settings (after MOD-06). Accepted 2026-11-28, scheduled later | MOD-03,MOD-04 | Classic mode keeps the PS1 title and file screen; copy/rename/delete round-trip on Windows and Switch; debug items stay in L3+R3 |
| SAT-01 | P0 | Audit current Saturn rendering/simulation/transition paths against Classic | BASE-02,05 | Document shared/duplicated paths and source evidence; no assumption of a second engine |
| SAT-02 | P0 | Native Saturn room vertical slice through shared Classic contracts | SAT-01,CORE-07,ASSET-01 | Collision, render layers, player state, return transition and save use common paths; baseline comparison |
| SAT-03 | P1 | Migrate remaining Saturn rooms, connectors, enemies/bosses and inverted areas | SAT-02,CORE-02,MOD-06 | All supported routes playable with one simulation; retire verified redundant paths |
| SAT-04 | P1 | Independent stage-title animations and Saturn visual variants | SAT-01,MOD-02 | Golden frames/timings, original PS1 presentation with module disabled |
| SAT-05 | P1 | Research and implement Saturn third-hand feature as optional gameplay module | SAT-01,MOD-02,MOD-06 | Verified source behavior, input/item handling, UI and save compatibility |
| SAT-06 | P1 | Saturn pack/preset and mixed-module regression matrix | SAT-03,04,05,MOD-04 | Original and custom combinations pass; missing Saturn disc handled explicitly |

## 8. Milestones and critical path

```mermaid
flowchart LR
    A[M0: Baseline + audit] --> B[M1: Classic gate + Saturn + both Marias]
    A --> D[Soul and asset catalog]
    D --> C[M2: Soma + 1 DS room]
    B --> C
    C --> E[M3: Complete Soma / 100% coverage]
    C --> F[M4: Shanoa + new bosses]
    F --> G[M5: New worlds + remaining characters]
    E --> G
```

| Milestone | Exit criteria |
|---|---|
| M0 | Baseline, audit, reproducible test, limit map. Known regressions are not hidden. |
| M1 | Classic original preset and independent menu/HUD/widescreen modules work; all four Saturn areas and both Marias meet the Classic gate (§14); character/combat adapter and registry verified. |
| M2 | Soma, 10+ verified souls, one DS enemy and room; saves, Windows/Switch; start only after the Classic gate. |
| M3 | Full coverage of the agreed bestiary, balance, menu, Soma route without known blockers. |
| M4 | Shanoa, glyphs and first complex new boss; initial independent content packs. |
| M5 | Portals, new zones, remaining priority characters; release checklist. |

Do not assign calendar deadlines before inventory and team estimation. DATA/ASSET/CVHD research can run in parallel with P0, but integration depends on CORE contracts. Do not open all shared-structure refactoring tasks simultaneously.

## 9. Branches, Pull Requests, and agent workflow

The default branch is currently `switch`. Keep it stable. Proposed naming: `feature/BASE-03-replay-harness`, `feature/CORE-01-character-dispatch`, `feature/DATA-01-bestiary`, `feature/ASSET-02-ds-import`, `feature/HERO-02-soma-slice`. Avoid a long-lived separate engine branch unless necessary; use small PRs and feature flags. If needed, create an `expanded` integration branch only after agreement. Keep research in `cvhd-recomp` separate, without transferring generated files between repositories.

Work allocation:

- Agent A: BASE/DEC/QA — accessibility map, traces, targeted C recovery, clean upstream contributions, and regression testing.
- Agent B: CORE/HERO — contracts, combat logic, characters.
- Agent C: DATA — catalogs, match verification, balancing, HTML atlas.
- Agent D: ASSET/CVHD/WORLD — converters, rooms, donor mechanics research.
- Agent E or reviewer: UI, localization, Switch testing, integration, and release QA.

One task — one responsible agent, one branch/worktree, limited scope. Before editing shared `include/entity.h`, `include/game.h`, CMake, registry, or save format, agree on the contract and dependencies. Do not modify the same structures in parallel. PRs must include the baseline commit, task ID, files, semantic source, tests, deviations from the original, known limitations, and rollback. Successful compilation does not imply verified behavior. For release version bumps, read the current version and increment it by one step according to project rules; do not hardcode the expected number in agent instructions.

### Agent task template

```markdown
# [ID] Short title
## Context / sources
## Starting commit and dependencies
## Scope and files allowed to change
## Deliverable
## Acceptance criteria
## Build and test commands
## Non-goals / what not to touch
## Summary: verified, unverified, risks
```

## 10. Testing and Definition of Done

For Classic: reference input traces, coordinates, velocity, player state, HP/MP/hearts, frame index, entity state, RNG, damage events, flags, transitions; compare meaningful fields, not raw pointer bytes or padding. For new mechanics: unit fixtures, golden graphics, drop checks, upgrades, stacking, edge cases, pause, room exit, death, save/load. Allow visual deviations only when documented. Where possible, run the original in a local emulator and compare observable behavior; use a separate CVHD reference run of the corresponding TU version. Real disc images and fixtures containing copyrighted data remain local.

In CI: synthetic tests, catalog validators, static checks, builds when resources are available; complete local integration tests with owned images. On Switch, measure CPU/GPU frame time, p95/p99, memory, frame pacing, and pool high-water marks in complex rooms. Set the target FPS using the current baseline and record it before changes; do not promise a figure without measurements. Saves and stability take priority over cosmetic enhancements.

Done: acceptance criteria are met; sources are documented; code follows [docs/STYLE.md](https://github.com/rashevskyv/sotn-decomp/blob/switch/docs/STYLE.md); existing scenarios remain intact; tests and results are reproducible; Windows/Switch are verified or explicitly marked unverified with a release blocker; no game data is committed; documentation is updated; the PR has been reviewed.

## 11. Risks and decisions requiring approval

| Risk | Mitigation |
|---|---|
| Large refactor breaks SOTN accuracy | Small PRs, Classic baseline, differential tests |
| Legacy structure limits and hardcoded entity indices | Audit, adapters, side tables; expand incrementally |
| Incorrect soul mappings | Canonical dataset, separate confidence/status, manual verification |
| Softlock caused by missing Bat/Mist/Wolf | Traversal and progression-item matrix per character |
| Palettes/graphics look out of place | Pixel-perfect import, golden frames, palette review |
| Overestimating CVHD PPC code portability | Semantic adaptation, traces, POC; do not port the runtime |
| Save corruption | Versioning, separate profiles, backups, migration tests |
| Licensing/resource risks | Extract from owned copies, do not commit proprietary assets, check licenses |

Owner decisions (Classic name confirmed): precise original-preset defaults (platform-only exceptions); Saturn feature scope and verified third-hand behavior; mod distribution/API policy; whether new zones expand the existing map or open through paintings; how to obtain souls from unkillable enemies; compatibility level with old saves; whether to retain 8-bit characters; how to publish the HTML atlas. Default proposal: original PS1 presentation with gameplay/content mods off; enhanced presets and Expanded opt-in; do not rename the repository without approval.

## 12. First working sprint (no calendar promises)

Start with `BASE-01/03/04`, `SAT-07`, `QA-04`, `HERO-08`, `MOD-01`: reconcile HEAD and local changes, capture a baseline and isolate actual defects. Then `SAT-08/09/10`, `HERO-09/10`, minimal `CORE-01/07`, `MOD-02/03/06`. After stabilization, independent Saturn toggles and Mods UI. The critical path and Classic gate in §14 take precedence over the general backlog. DATA/ASSET/CVHD research may proceed in parallel, but Soma/Shanoa integration starts only after the Classic gate. Execute `DEC-04` and `UP-01` independently for suitable functions; do not wait for upstream acceptance.

## 13. Entry points and references

- [sotn-decomp](https://github.com/rashevskyv/sotn-decomp/tree/switch), [src/pc](https://github.com/rashevskyv/sotn-decomp/tree/switch/src/pc), [include/entity.h](https://github.com/rashevskyv/sotn-decomp/blob/switch/include/entity.h), [include/stage.h](https://github.com/rashevskyv/sotn-decomp/blob/switch/include/stage.h), [tools/progress.py](https://github.com/rashevskyv/sotn-decomp/blob/switch/tools/progress.py), [workflows](https://github.com/rashevskyv/sotn-decomp/tree/switch/.github/workflows) — structure/selected excerpts reviewed.
- [CVHD Recomp](https://github.com/rashevskyv/cvhd-recomp), [Porting experience](https://github.com/rashevskyv/cvhd-recomp/blob/HEAD/docs/PORTING-EXPERIENCE.md) — README reviewed; internal PPC symbols have not been audited.
- [sotn-decomp](https://github.com/Xeeynamo/sotn-decomp), [psyz](https://github.com/Xeeynamo/psyz), [SOTN Ultimate](https://github.com/renanbianchi/sotn-ultimate), [SymphonyRecomp](https://github.com/BlackLabelHQ/SymphonyRecomp) — upstream/references; verify the use and licenses of individual modules before importing.
- [DSVEdit](https://github.com/LagoLunatic/DSVEdit), [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) — supporting tools.

---

This document is a plan, not a claim of implemented changes. It lives in `docs/` of sotn-decomp; tasks are given to agents from this backlog. Native builds, the exact number of unfinished functions, and DS/CVHD asset imports were not tested as part of preparing this document.

## 14. Pinned source audit and Classic stabilization plan

The audit was a static review of selected files in the old fork snapshot `d8fcccb26` (`rashevskyv/sotn-native`), not a local build, disc extraction, or console test. The current base is `switch` `a63ca41a7` (0.8.153, 2026-11-28); links below point to `switch`, and line numbers were rechecked against `a63ca41a7`. Agents must check the code at HEAD before acting on any claim in this section.

### 14.1. Saturn: what is already implemented

- [cmake/saturn_stages.cmake:98–152](https://github.com/rashevskyv/sotn-decomp/blob/switch/cmake/saturn_stages.cmake): only `stage15` (Underground Garden) receives `SATURN_STAGE_GDN`, `src/st/stage15/` sources and the `gdn_entities.py` converter. `stage16`, `rstage15`, `rstage16` use the generic fallback. Do not repeat completed work. HEAD note: at `a63ca41a7`, `add_saturn_gdn_entities` is also called for `stage16`, `rstage15` and `rstage16`, and `stagewarp` defines `SATURN_STAGE_GDN`; recheck which zones still use the fallback before SAT-09/10.
- [stage_saturn.c:1108–1572](https://github.com/rashevskyv/sotn-decomp/blob/switch/src/pc/stages/stage_saturn.c): Garden uses PS1 `Update`, `UpdateRoomPosition`, `InitRoomEntities`, `UpdateStageEntities`; its adapter sorts layouts by X/Y. The other three zones use `SaturnStageSyncRoomEntities`, `EntitySaturnStageDummy`, `Noop`. `GDN_LAYOUT_MAX=80` (`src/pc/stages/stage_saturn.c`) plus sentinel entries is a potential capacity constraint: check actual layouts and make overflow explicit, not a claim of proven data loss. Verify ID mapping, enemyDefs, save room, boss flags and unmapped objects.
- [stage_saturn.c:315–745](https://github.com/rashevskyv/sotn-decomp/blob/switch/src/pc/stages/stage_saturn.c), [1580–1622](https://github.com/rashevskyv/sotn-decomp/blob/switch/src/pc/stages/stage_saturn.c): all four modules receive `SATURN_STAGE_NATIVE_8X8`, `g_PcStageLayerRenderer = SaturnStageRenderNativeLayers`; 8×8 layers, X conversion from 320 to DISP_STAGE_W, separate CLUT/VRAM pages, layer order and 16 px vertical bands. This is an alternate rendering path, not a separate Saturn runtime: it uses PS1 primitives, `g_Tilemap`, `g_Entities` and psyz. [overlay.c:32–37](https://github.com/rashevskyv/sotn-decomp/blob/switch/src/pc/stages/overlay.c) resets renderer/bands/music when loading an overlay. Preserve source-specific art through a shared renderer contract; do not force every image into 16×16 tiles if fidelity suffers. Investigate 8×8/16×16, wrapping, z-order, transparency, PAL/CLUT, scroll, graphics/collision alignment, primitive budgets, game over, exit/re-entry and music disk path.
- [sim_pc.c:514–529](https://github.com/rashevskyv/sotn-decomp/blob/switch/src/pc/sim_pc.c): four IDs map to overlays; `StageOwnsAssets` identifies asset ownership. Standardize loading and cleanup through these existing contracts. Preserve stitched connectors and PS1 transitions.
- [stage_saturn_test.c:145–225](https://github.com/rashevskyv/sotn-decomp/blob/switch/src/pc/stages/stage_saturn_test.c) already validates structures, passages, collisions and save rooms; [cmake/saturn_stages.cmake:83–96](https://github.com/rashevskyv/sotn-decomp/blob/switch/cmake/saturn_stages.cmake) defines EXCLUDE_FROM_ALL targets and CTest. Explicitly build `stage15_room_test stage16_room_test rstage15_room_test rstage16_room_test`, then `ctest --test-dir build/pc -R '^(stage15|stage16|rstage15|rstage16)_rooms$' --output-on-failure`. Proposed commands, not executed tests. This harness does not execute actual entity callbacks (SATURN_STAGE_ROOM_TEST disables GDN); passing it does not prove enemies or bosses work.

### 14.2. PSP Maria and Saturn Maria — distinct implementations

- [CMakeLists.txt:281–289](https://github.com/rashevskyv/sotn-decomp/blob/switch/CMakeLists.txt), [2909–2955](https://github.com/rashevskyv/sotn-decomp/blob/switch/CMakeLists.txt): `USE_PLAYER_MARIA` and `SOURCE_FILES_MARIA` use the PSP disc, `src/maria/`, `pl_maria.c`, generated headers and a voice bank. Do not rewrite PSP Maria from scratch.
- [pl_maria.c:35–115](https://github.com/rashevskyv/sotn-decomp/blob/switch/src/pc/pl_maria.c): `s_Sub`, `s_C40Stashed`, `Maria_SyncStash`, `Maria_SaveStash`, `MariaMain` protect or normalize shared `g_Status.subWeapon` and `D_80097C40`, which have different meanings for different characters. This is a concrete reason to introduce a character-state contract/sidecar, not blindly enlarge arrays. [sim_pc.c:40–49](https://github.com/rashevskyv/sotn-decomp/blob/switch/src/pc/sim_pc.c) substitutes Maria's voice bank for Richter's; test release, switching, fallback and restoration.
- [src/saturn/maria.c:35–102](https://github.com/rashevskyv/sotn-decomp/blob/switch/src/saturn/maria.c): Saturn Maria C code with remaining `INCLUDE_ASM`. [include/game.h](https://github.com/rashevskyv/sotn-decomp/blob/switch/include/game.h) defines `PLAYER_MARIA 2` and `PLAYER_MARIA_SATURN 3` (set only when `USE_SATURN_MARIA` is built); character-select (`cheat_character`) entries 4 (PSP Maria) and 5 (Saturn Maria) need `USE_PLAYER_MARIA` and `USE_SATURN_MARIA` (~line 1132); entry 3 (Saturn Richter) is reserved.
- **Saturn Maria is partly done.** Since 0.8.153 she is merged in `switch`: CMake option `USE_SATURN_MARIA` (default ON, needs `USE_PLAYER_MARIA`), PC glue [src/pc/pl_maria_saturn.c](https://github.com/rashevskyv/sotn-decomp/blob/switch/src/pc/pl_maria_saturn.c) and [src/pc/maria_saturn_c.c](https://github.com/rashevskyv/sotn-decomp/blob/switch/src/pc/maria_saturn_c.c), runtime data `data/SATURN/MARIA.PRG`, `MARIA.CHR`, `MAR_W.CHR` (copied from local `disks/saturn/`; missing files keep her card locked). A fix branch (crash, invisible sprite, PSP Maria HUD regression) is under review. Open: sprite drawn 6–10 px low; attack unverified; stubs still hit: `CreateSpriteObject`, `func_06008524`, `func_060BABE0`, `func_0600B104`, `func_060AA260`, `func_060AC604`. Build on this code; do not recover these functions again from scratch.
- Recover contracts for coordinates/fixed-point, input, movement states, sensors/collision, animation, attacks, items and special transitions. Do not carry Saturn SH2 structs, hardware calls or globals into the PS1 ABI. Preserve unique attacks using shared gameplay APIs. Both Marias need separate stable IDs, menus, HUD, state and save data; debug character switching must not corrupt the save owner. Preserve PSP Maria, Alucard and Richter behavior when mods are disabled.

### 14.3. First agent tasks (dependencies are gates, not dates)

| ID | Work / boundaries | Acceptance evidence |
|---|---|---|
| SAT-07 | Capture `stage15` runtime baseline: all rooms/exits, ID map, graphics, enemies, boss, save; instrumentation only | Reproducible traces, documented deviations from Saturn and concrete stubs |
| SAT-08 | After SAT-07: shared 8×8/16×16 renderer contract, adapt `SaturnStageRenderNativeLayers`, asset lifetime; no physics changes | 4:3/16:9 frame comparisons, scroll, z-order, CLUT, death/exit/re-entry, GPU budget; keep fallback until verified |
| SAT-09 | After SAT-07: migrate `stage16` through standard PS1 stage lifecycle; leave other zones alone | No dummies for required objects; correct spawn/despawn, doors, boss, flags, save and both directions of PS1 transition |
| SAT-10 | After SAT-08/09: `rstage15` and `rstage16`, one zone per PR; compare with source rather than blindly mirror | Matrix of all transitions, collisions, enemies, bosses; all four zones share Classic lifecycle; remove fallback only after parity |
| HERO-08 | Partly done: Saturn Maria merged in `switch` 0.8.153 (`USE_SATURN_MARIA`), fix branch under review. Remaining: compare sources and dispatch, identify first divergence, close open items (sprite 6–10 px low, attack unverified, stubs `CreateSpriteObject`, `func_06008524`, `func_060BABE0`, `func_0600B104`, `func_060AA260`, `func_060AC604`) | Function/symbol map, version, first incorrect frame/state and reproducer; no 100% decomp requirement |
| HERO-09 | After HERO-08/CORE-01: integrate Saturn Maria into PS1-derived Native Engine with separate ID/state; stabilize PSP Maria in parallel | Select, idle/run/jump/land/crouch/attack/hit/death, doors, water/special transitions, HUD, save/load, Alucard/Richter/PSP regressions; Windows and Switch |
| HERO-10 | After HERO-09 and SAT-10: test supported characters' routes, verify original-version differences | Verified boss/room transitions, save/reload, no softlocks in declared route; explicitly document problematic routes |
| QA-04 | Extend `replay.c` rather than duplicate it; record full fixed-point position, step/substep, input, room, relevant entity IDs/flags, RNG, mod fingerprint; CI fails on drift | Two runs of the same scenario match, injected defect causes nonzero exit; no proprietary fixtures in git |
| UP-01 | Independent upstream lane: compare target/revision of `Xeeynamo/sotn-decomp` for each useful function, separate original recovery from native port | Matching or target upstream rules, diff/trace, attribution, small PR; never submit Saturn-to-PS1 adapters as original Saturn functions |

SAT-07/QA-04/HERO-08/MOD-01 can run in parallel. SAT-08 and SAT-09 coordinate contracts and must not concurrently edit the same shared file; integrator sequences merges. Do not migrate the remaining Saturn zones concurrently until stage16 is stable. Soul/glyph/data research can proceed in parallel, but runtime integration waits for the Classic gate. Extract existing mods/menu/HUD/wide in small PRs after baseline; do not make a universal plugin ABI a blocker for Saturn fixes.

### 14.4. Classic gate — readiness criteria before Expanded

1. Original PS1 (4:3, original HUD/menu, optional mods off), independent modern toggles; platform necessities remain active.
2. All four Saturn zones share the stage lifecycle, no dummies for required objects, no separate simulation; source-specific graphic layers use the shared contract and are compared to the original. Round-trip transitions, both castles, enemies, bosses, map, flags, death, saves and music.
3. PSP and Saturn Maria stable on declared routes; unique mechanics are not reduced to reskins; Alucard/Richter Classic regressions checked.
4. Saturn titles/visuals/third hand are independent optional modules; mark unimplemented features unavailable instead of hiding stubs. Verify exact original third-hand semantics before implementation.
5. Reproducible build/extraction, replay/room tests pass; real Windows/Switch smoke tests documented; no proprietary game data in git. Upstream PR acceptance is not a gate condition.

### 14.5. Contribute without conflating goals

Three layers: **A** — clean original PS1/PSP/Saturn code recovery for the appropriate upstream version; **B** — native bridge (coordinates, asset formats, API, ABI, platform); **C** — Redux mods, new rules and content. Do not require matching for B/C. If B reveals a bug in A, fix A in a separate commit and bring it into Redux; do not submit new gameplay in upstream PRs. Check licenses and provenance for each donor implementation. Never submit asset dumps, generated headers containing copyrighted assets, or ROMs. Do not open PRs or branches without owner approval.

**Recommended first agent deliverable:** a documented map of Garden's real runtime path and the first reproducible Saturn Maria regression, not another large rewrite. This is an audit and plan, not completed fixes.
