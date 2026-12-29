# FM24Pro

**[中文](README.md) · English**

**One Starting XI, two formations. Bring FM27-style In Possession / Out of Possession dual-phase tactics to Football Manager 2024.**

> Attack in a structured **4-2-3-1**, drop into a **strikerless 4-4-2 (dual AMs)** out of possession. Ships with **40 In Possession roles**, **39 Out of Possession roles**, **79 role demo animations**, and **26 trait icon pairs** originating from the **FM27** system. All matches are simulated live by **FM24's native match engine**—no stock game files are overwritten, and the patch can be cleanly uninstalled at any time.

**v0.1.2** · Epic 24.4.2 (2081827) · [Windows Install](windows/installer/README.en.md) · [Mac Install](macos/kit/README.en.md) · [Feature Details (CN)](docs/features.md) · [Verify Download (CN)](docs/verify-download.md)

Fixes a v0.1.1 regression on Mac that could disable all tactical projection when opening an uncached match report after advancing the in-game date. Both platforms now use career tactics for a recognized lineup when no matching history is available.

Both platforms now save tactical history in separate `.fmr` files. After restarting FM24, replays can restore both teams’ positions, roles and changes at the selected time. The cache holds up to 32 matches and 4 MiB in total. **Only identifiable matches played after upgrading are eligible.** Earlier matches cannot be reconstructed. Original saves and REC files are unchanged. [Changelog](CHANGELOG.md#v012)

![FM24Pro Dual-Phase Tactics Board: In Possession 4-2-3-1 (left) and Out of Possession 4-4-2 dual AMs (right)](assets/screens/tactics.jpg)

---

## Live Dual-Phase Transitions in the Same Match (2D Capture)

![Arsenal 2D live capture: 4-2-3-1 In Possession shifting to strikerless 4-4-2 Out of Possession](assets/match/phase-compare.gif)

![Same-match keyframe comparison: 07:55 In Possession 4-2-3-1 vs 10:21 Out of Possession 4-4-2 dual AMs](assets/match/formations.jpg)

| Phase | Match Still | Arsenal Shape Shift (Attacking Left) |
| --- | --- | --- |
| **In Possession · 4-2-3-1** | [07:55 Original](assets/screens/phase-ip.jpg) | #9 Jesus leads the line; #11, #7, #10 stretch the attacking band behind him; double pivot (Rice & Partey) dictates centrally; back four pushes up |
| **Out of Possession · 4-4-2 (Dual AMs)** | [10:21 Original](assets/screens/phase-oop.jpg) | #9 drops alongside #7 to form a **dual-AM** first pressing line; #11 & #10 tuck back into a **four-man midfield**; back four compacts |

---

## Core Experience in Four Steps

### 01 · Dual Pre-Match Tactics Boards & Phase-Split Team Instructions

In Possession and Out of Possession are completely separated: drag any player on the right OOP pitch without moving the left IP pitch; substitutions and red cards stay synchronized across both boards.

| In Possession · Build-up & Attack | Out of Possession · Pressing & Shape |
| :---: | :---: |
| ![In Possession Team Instructions](assets/screens/attack.jpg) | ![Out of Possession Team Instructions](assets/screens/defend.jpg) |

<details>
<summary>Pre-match briefing also previews the opponent's expected IP & OOP shapes</summary>

| Opponent Expected IP | Opponent Expected OOP |
| :---: | :---: |
| ![Opponent expected IP](assets/screens/lin-ip.jpg) | ![Opponent expected OOP](assets/screens/lin-oop.jpg) |

</details>

### 02 · 79 FM27 Roles with Built-in Demo Animations

Open the role menu beneath any shirt: the left side filters valid **FM27 roles** for the current phase and position with star ratings and trait icons, while the right side plays the corresponding **FM27 movement demo animation** (bundled inside the installer—no separate graphics pack required; actual on-pitch movement is simulated by FM24's engine).

![Switching Out of Possession roles with demo animations](assets/screens/fullback.gif)

- **OOP Left-Back comparison**: [Pressing Full-Back](assets/screens/press.jpg) (higher press, steps up) vs [Holding Full-Back](assets/screens/hold.jpg) (lower press, protects space behind)
- **IP Midfield example**: [Channel Midfielder](assets/screens/midfield.jpg) → [Advanced Playmaker](assets/screens/playmaker.jpg) · [Watch clip](assets/screens/midfield.mp4)

### 03 · Adjust Out of Possession Shape Live In-Match

Pause any match to move players or change roles on the Out of Possession pitch alone—the In Possession board stays untouched, and changes take effect on the next dead ball.

![Dragging the Out of Possession pitch live in-match](assets/screens/drag.gif)

[Before](assets/screens/before.jpg) · [After](assets/screens/after.jpg) · [Tracking Centre-Forward popup](assets/screens/tracking.jpg) · [Full drag video](assets/screens/drag.mp4)

### 04 · Player Profile, Scouting & Comparison Adapted

Beyond the tactics screen, daily squad management, scouting, and player comparisons all support FM27 dual-phase roles and attribute highlighting:

- **One-click IP / OOP toggle on Player Profiles** (Ben White: shows *Inside Wing-Back / Playmaking Wing-Back* in possession, switches immediately to *Holding Full-Back / Pressing Full-Back* out of possession with matching key-attribute highlights)

![Player profile IP and OOP role toggle](assets/screens/profile-phase.gif)

[Profile · IP Still](assets/screens/profile-ip.jpg) · [Profile · OOP Still](assets/screens/profile-oop.jpg)

| Scouting List Displays FM27 Best Roles | Hover Card Displays Best IP Role |
| :---: | :---: |
| ![Scouting list showing FM27 roles](assets/screens/scouting-list.jpg) | ![Hover card showing Channel Forward best IP role](assets/screens/scouting-card.jpg) |

<details>
<summary>Player Comparison also supports independent IP / OOP switching & FM27 role attribute highlights</summary>

![Ben White vs Takehiro Tomiyasu: OOP Holding Full-Back attribute highlight](assets/screens/comparison-roles.jpg)

</details>

---

## Quick Download & Install (Players)

> **Do NOT click `Code → Download ZIP` or `Source code` (those are developer source archives and cannot be installed directly).**  
> Go to **Releases → v0.1.2 → Assets**, download only the ZIP for your OS, and **extract the entire archive** (keep the `Files` folder intact).

This release officially supports **Epic Desktop FM24 24.4.2 (2081827)** for single-player career testing. Exit the game and back up your saves before installing.

- **About Steam Support**: Because FM24Pro hooks internal functions in the game executable at runtime (rather than only replacing data files under `data/`), binary offsets differ between store builds:
  - **macOS**: The installer already includes **experimental Steam detection & launch support (untested on a real Steam copy)**. If the Steam binary differs from Epic's, the installer safely blocks installation and prints the binary UUID without touching your game files.
  - **Windows**: Because the Steam and Epic `fm.exe` builds have different memory offsets, **Windows Steam is not yet supported**.
  - Steam Mac players are welcome to test and report UUIDs in **Issues**, and developers who own Steam FM24 are very welcome to help add Steam offset tables (see [CONTRIBUTING.md](CONTRIBUTING.md)).

| Platform | Download (under Releases → Assets) | Detailed Guide |
| --- | --- | --- |
| **Windows 11 x64** | `FM24Pro-0.1.2-windows-epic-x64.zip` | [Windows Install & Uninstall](windows/installer/README.en.md) |
| **Apple Silicon Mac** | `FM24Pro-0.1.2-macos-epic-arm64.zip` | [Mac Install & Legendary Guide](macos/kit/README.en.md) |

- **Windows**: Run `FM24Pro.exe` → click **Yes** and select stock `fm.exe` → confirm your FM24 User Data folder → launch FM24 from **Epic** as usual.
- **macOS**: Sign in to Epic and import FM24 via Legendary → double-click `安装补丁.command` → launch via `启动补丁版.command`.
- **Final step on both platforms**: Go to **Preferences → Interface → Skin**, select **FM24Pro 0.1.2**, and reload the skin.
- Checksums: [SHA-256 verification](docs/verify-download.md). Please report bugs in **Issues** (include OS, store, build, and reproduction steps—never upload saves or account credentials).

---

## Developers & Source Layout

To read the code, build from source, or contribute, start with the [macOS Source Guide](macos/source/README.en.md), [Build & Test (CN)](docs/build-and-test.md), [CONTRIBUTING.md](CONTRIBUTING.md), and [Role Assets (CN)](docs/role-assets.md):

```text
FM24Pro/
├── macos/          # Apple Silicon Mac source (source/, cleanly modularized) & installer kit (kit/)
├── windows/        # Windows x64 port source, proxy DLL, GUI installer & build script (build-package.sh)
├── assets/         # README media (match/, screens/) & 131 bundled role animations/icons (roles/)
├── docs/           # Feature details, build/test docs, community test checklist, asset index & checksums
├── tests/          # Role catalog, role visuals, release package & macOS verification tests
└── licenses/       # Third-party upstream license texts (Zstandard, etc.)
```

> **Platform Maintenance Note (Honest Heads-Up)**: The author's primary development and testing machine is **macOS**, so `macos/` is well-structured and thoroughly tested in-game (see [macOS Source Guide](macos/source/README.en.md)). Because of limited local access to a Windows environment, the **Windows** port currently has a rougher directory layout (including legacy porting subdirectories and duplicated shared headers) and lighter live-match testing. **Windows developers are very welcome to help clean up `windows/`, expand live testing, and contribute Steam offset support for both Windows and macOS.**

More docs (Chinese): [Features & Limitations](docs/features.md) · [First-Time Testing Checklist](docs/community-testing.md) · [Changelog](CHANGELOG.md)

<details>
<summary>How It Works, Known Boundaries & Licensing</summary>

1. **Simulation Model**: FM24Pro switches role mappings, formations, and instruction tendencies at runtime based on possession phase. **All movement, duels, and match outcomes are still simulated by FM24's native match engine**—the FM27 engine is not ported, and original game executables are never overwritten.
2. **Asset Attribution**: The 79 role definitions, 79 role demo animations, and 26 trait icon pairs originate from the FM27 system. Demo animations are for UI illustration only; actual on-pitch behavior is executed by FM24's engine.
3. **Known Boundaries**:
   - **Single Primary Tactic Design**: The right Out of Possession pitch reuses FM24's native **2nd tactic slot** UI and data pathway. Keeping multi-tactic slot switching would cause slot conflicts, so multi-tactic storage/switching is intentionally removed; FM24Pro operates around **one primary dual-phase tactic (IP + OOP)**.
   - **Platforms & Signing**: Steam currently has only untested experimental detection/launch on macOS and no Windows support yet (developer contributions welcome); Intel Mac, online saves, and other builds are unsupported; installers are not commercially signed or Apple-notarized (verify [SHA-256](docs/verify-download.md) after download); companion save records are not cross-platform interchangeable.
4. **Licensing**: Original FM24Pro code is licensed under [MIT](LICENSE) (FM24Pro contributors). Game screenshots, club badges, trait icons, and role demo animations belong to their respective rights holders; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

</details>

---

## Special Thanks

Special thanks to the AI models that supported reverse engineering, implementation, cross-platform porting, and documentation throughout this project: **ChatGPT**, **Gemini**, **Qwen4 35B-A3B**, and **Glimmer 30B**.
