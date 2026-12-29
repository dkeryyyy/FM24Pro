# FM24Pro 0.1.2 · Windows x64

Back up your saves and patch data, switch to the default skin and exit FM24. To upgrade from 0.1.1 or 0.1.0, choose No in that version’s FM24Pro.exe to uninstall it first. Then install from FM24Pro-0.1.2-windows-epic-x64.zip.

Replay history for eligible new matches is stored separately in `%LOCALAPPDATA%\FM24Pro\fmpro-replay-history` (up to 32 matches and 4 MiB total). The patch leaves your original saves and REC files unchanged.

**[中文](README.md) · English**

See [Feature Details (CN)](../../docs/features.md). Built for **Epic FM24 24.4.2 (2081827) x64** on Windows 11 with system root `C:\Windows`. This build passed offline checks. Installation, removal and match replays still need testing on a Windows PC. Requires an existing vanilla FM24 installation—no FM27, Python, compiler, or third-party loader needed. **Steam Windows and online modes are not supported in this build.**

## Install in 5 Steps

1. Launch vanilla FM24 from Epic once to verify it works, then exit completely. Back up your saves and work on a copy. Extract the entire ZIP and double-click **FM24Pro.exe**. Choose **Yes** to install/verify, **No** to uninstall, or **Cancel** to exit.
2. Select your stock **fm.exe** (in the same folder as `data`). Do not pick a desktop shortcut or any executable inside the patch ZIP.
3. Confirm your FM24 User Data directory (defaults to `Documents\Sports Interactive\Football Manager 2024`). If you configured a custom user data path, select the parent folder containing `games` or `skins`—do not pick the game install folder or go inside `games`.
4. Review both paths and confirm. The installer verifies `fm.exe` and two stock `.fmf` archives, generates 47 UI files + 1 graphics config, and installs 79 role demo animations and 52 icon files. Launch FM24 normally from **Epic**, go to **Preferences → Interface → Skin**, choose **FM24Pro 0.1.2**, and reload. Do not stack with other skins that modify tactics panels.
5. Start a new career or load a backup copy. Confirm both pitches appear, dragging on the right OOP pitch leaves the left IP pitch unchanged, and the role menu displays trait icons and demo animations. Seeing the skin name alone is not enough to confirm the match module loaded.

## Installed Files

- Adds `FMProCore.dll` and a local proxy `winmm.dll` next to `fm.exe` (does not modify `fm.exe` or system DLLs; stops if conflicting files from another mod exist). Keep the extracted installer folder for later verification or uninstallation.
- Adds `skins/fm24pro_012` in your User Data folder.
- Companion dual-phase records are stored in **`%LOCALAPPDATA%\FM24Pro`** (keeps OOP formations, roles, instructions, and training separate per save). Back up this folder alongside your `.fm` saves when moving PCs.
- Startup diagnostics are written to `%LOCALAPPDATA%\FM24Pro\logs\live-diag.log`. Do not share full logs publicly.

## Troubleshooting

- **Skin not listed**: Double-check that you picked the active User Data folder, clear the skin cache in Preferences, and reload.
- **Skin visible, tactics board broken**: Confirm you are on Epic 24.4.2 (2081827). Re-run `FM24Pro.exe` → **Yes** to verify installed files, and check `live-diag.log` for gate match, `engine=on`, and `ui1 hook: enabled installed=1`. Exit without overwriting saves if hooks did not load.
- **Version/file mismatch**: The installer only accepts the exact matching Epic build and intact stock archives. Do not bypass checks. The binary is not commercially signed—verify source and SHA-256 before proceeding.
- **Conflicting files or write failure**: Uninstall any conflicting mod first, ensure the folder is writable, and never delete DLLs in `C:\Windows`.

## Uninstall & Updates

Switch back to the default skin in-game, save to your test copy, and exit. Run **FM24Pro.exe** from the original extracted folder, click **No**, select the same paths, and confirm. Saves and companion records are preserved. Always uninstall an older version before updating.

When reporting issues, include patch version, store, reproduction steps, and redacted screenshots—never upload credentials, saves, full logs, or game files.
