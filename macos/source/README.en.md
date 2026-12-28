# macOS Source Guide (Apple Silicon ARM64)

**[中文](README.md) · English**

This directory contains the complete macOS source code for FM24Pro (`phase.dylib` and skin patch generators). See [docs/build-and-test.md](../../docs/build-and-test.md) for build and test instructions.

## Directory Layout

| Directory | Responsibility |
| --- | --- |
| `host/fm24/` | C & ARM64 assembly core modules compiled into `phase.dylib` |
| `tests/` | 15 C unit test suites matching `host/fm24/` modules |
| `scripts/` | Python UI skin patch generators (split by game screen) |
| `fmpro/` | FM27 role catalog source of truth (`fm27_role_catalog.json`) & archive reader |
| `tools/` | C header generators, role visual index scripts, save utilities |
| `skins/fmpro-native/` | Base patch skin configuration (`skin_config.xml`) |

## Where to Start Reading (`host/fm24/`)

The main entry point is **[`host/fm24/fm24_phase_drag.c`](host/fm24/fm24_phase_drag.c)** (dylib initialization and hook wiring). The remaining headers are grouped into 6 areas:

1. **Dual-Phase Match Engine (Solver & State Machine)**
   - `fm24_phase_engine.h`: IP / OOP phase transitions, dual player + AI match slots
   - `fm24_phase_attack.h` / `fm24_phase_defence.h` / `fm24_phase_lanes.h` / `fm24_phase_coordination.h` / `fm24_phase_allocation.h` / `fm24_phase_expressive.h` / `fm24_phase_calibration.h`: phase positioning, pressing, lane spacing, and role calibration
   - `fm24_phase_role_map.h`: FM27 role → FM24 underlying role mapping
   - `fm24_phase_save.h` / `fm24_phase_archive.h`: companion record persistence
2. **In-Match Interaction & Lineup Sync**
   - `fm24_phase_inmatch.h` / `fm24_phase_inmatch_native.h`: live OOP dragging, sub/red-card sync, and halftime/dressing-room state retention
   - `fm24_phase_lineup.h` / `fm24_single_tactic_native.h`: XI sync & single primary tactic slot management
3. **Tactics Board, Role Menus & Instructions**
   - `fm24_tactics_roles.h` / `fm24_tactics_roles_native.h`: 79 FM27 role menus, trait icons, and demo animations
   - `fm24_team_instructions.h` / `fm24_team_instructions_modal.h` / `fm24_team_instructions_native.h`: phase-split team instructions
   - `fm24_player_instructions_controls.h` / `fm24_player_instructions_native.h` / `fm24_player_instructions_visibility.h`: player instruction controls
4. **AI Manager Dual Shapes & Pre-Match Briefing**
   - `fm24_staff_formations.h` / `fm24_staff_profile_native.h` / `fm24_prematch_briefing_native.h` / `fm24_ai_tactics.h`: native FM27 manager IP/OOP preferences with formation-family fallback
5. **Player Profile, Scouting, Comparison, Training & Progression**
   - `fm24_overview_roles.h` / `fm24_role_views_native.h` / `fm24_phase_compare.h`: IP/OOP role views on profiles, scouting lists/popups, and player comparisons
   - `fm24_training_roles.h` / `fm24_training_roles_native.h` / `fm24_planner_native.h` / `fm24_promises_native.h`: individual training, promises, and squad planner
   - `fm24_progression*.h` & `fm24_progression_arm64.s`: progression hooks & ARM64 assembly trampolines
6. **Generated Static Data Tables**
   - `fm27_role_catalog_data.h`: 79 FM27 role definitions
   - `fm27_formation_data.h`: 64 FM27 formation templates
   - `fm27_staff_formations_data.h`: 11,363 FM27 manager native IP/OOP preferences
   - `fm27_training_catalog_data.h` / `fm24_phase_calibration_data.h`: training & calibration constants
