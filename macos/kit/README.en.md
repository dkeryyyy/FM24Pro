# FM24Pro 0.1.2 · macOS (Apple Silicon)

Back up the User Data folder from 0.1.1 or 0.1.0. Copy your test save and its matching .fmpro-* files from the old games folder into the new one. Each version has a separate directory. Use the matching old uninstall script to disable that version.

Replay history for eligible new matches is stored separately in `~/Library/Application Support/FM24Pro/0.1.2/User Data/fmpro-replay-history` (up to 32 matches and 4 MiB total). The patch leaves your original saves and REC files unchanged.

**[中文](README.md) · English**

**Set separate In Possession and Out of Possession formations in FM24.** The same player can step into midfield when attacking and drop back into another defensive line when possession is lost.

This is an unofficial single-player feature patch containing matching UI panels and match, tactics, training, and progression logic. It keeps the stock FM24 look and does not bundle the game itself, any other match engine, facepacks, fonts, hidden-attribute viewers, or an Instant Result button. Always test on a copy of your save.

See [Feature Details (CN)](../../docs/features.md) first. Matches remain simulated by FM24's native engine through role mapping and parameter adjustments.

## Download & Compatibility

Download `FM24Pro-0.1.2-macos-epic-arm64.zip` from GitHub **Releases → v0.1.2 → Assets** (do not download `Source code`). Extract the full folder and keep it intact. Everything runs from three double-clickable scripts (named `install.command`, `launch.command`, and `uninstall.command` in source `macos/kit/`, packaged with Chinese filenames in the player ZIP):

| File | Purpose |
| --- | --- |
| **安装补丁.command** | First-time install, reinstall, or switch game directory |
| **启动补丁版.command** | Launch the patched game every time you play |
| **卸载补丁.command** | Disable patch files while keeping saves and tactics |

Target environment: **Apple Silicon Mac, macOS 13+, FM24 Desktop 24.4.2 (2081827)** (tested on macOS 26.6). Windows Epic users should use the separate Windows x64 package. Intel Macs and Rosetta are not supported. No Xcode, Python, or FM27 installation is required.

| Store | Launch Requirement | Current Verification Status |
| --- | --- | --- |
| **Steam · Experimental** | Open Steam and sign in to an account owning FM24. No Epic or Legendary required. | Simulated default library, external library, and launch flags. **Not yet tested on a real Steam FM24 copy.** |
| **Epic** | Sign in to Epic and import Mac FM24 using [Legendary](https://github.com/legendary-gl/legendary). | Verified isolated installation & integrity checks on a clean Epic copy. |

Before installing, the tool verifies game signature, version, arm64 binary UUID, code hash, and stock UI archives. Even matching version numbers can differ across stores. If you see "not yet supported", please share the printed version and UUID in **Issues**.

## First-Time Setup

1. Confirm vanilla FM24 launches normally, then save and exit. Reserve ~1 GB of free space and place the extracted patch folder somewhere permanent (e.g. `Documents`).
2. Double-click **安装补丁.command**. Terminal will scan for FM24 automatically. If multiple copies are found, enter the number; if none is found, drag `fm.app` (or the parent folder containing `fm.app` and `data`) into Terminal and press Enter. Steam users can locate it via **Manage → Browse local files**.
3. Once installation succeeds, prepare your store client and double-click **启动补丁版.command**. Wait for Terminal to confirm the module loaded. If modules fail to load or the store relaunches vanilla FM24, exit immediately before touching saves.
4. On first launch, go to **Preferences → Interface → Skin**, select **FM24Pro 0.1.2**, and reload. Verify both **In Possession** and **Out of Possession** editable pitches appear, open a role menu, and confirm trait icons and demo animations play. Clear skin cache if old panels persist.
5. Start a new test save, or press **⌘⇧G** in Finder to open the folder below and **copy** a test save together with any matching `.fmpro-*` companion files into it. Load the copy explicitly via **Load Game** rather than clicking **Continue Last Game**.

```text
~/Library/Application Support/FM24Pro/0.1.2/User Data/games
```

**macOS "Unverified Developer" prompt**: Test builds are locally ad-hoc signed and not Apple-notarized. Verify the download source and SHA-256 first, then follow [Apple's guide](https://support.apple.com/en-us/guide/mac-help/mh40616/mac). The patch never asks for an admin password or disabling SIP.

<details>
<summary>Epic Users Only · First-Time Legendary Setup</summary>

Skip this section if you already launch Mac FM24 via Legendary. Otherwise install [Legendary](https://github.com/legendary-gl/legendary#installation) and run:

```sh
legendary auth
legendary list-installed
```

If FM24 was installed via Epic Games Launcher and has not been imported yet, replace the last path with your stock FM24 folder (containing `fm.app` and `data`):

```sh
legendary import --platform Mac da2038ef19e94554898056d79168b3f8 "$HOME/Games/FootballManager24"
```

FM24Pro never asks for your credentials. Never share login URLs, auth codes, or launch arguments publicly.

</details>

## What Gets Installed & Rollback

The installer generates 47 UI XML files and 1 graphics config, installs 79 role demo animations and 52 trait icon files, and creates a separate locally re-signed app copy under:

```text
~/Library/Application Support/FM24Pro/0.1.2/
```

Stock game data is read from your original installation directory; the patch library is loaded only when launching via `启动补丁版.command`. Keep your original game intact and do not double-click the copied `fm.app` directly.

- **Switch back temporarily**: Select the default skin in-game, exit, and launch normally from your store.
- **Reinstall or after game update**: Re-run `安装补丁.command`. Incompatible builds are safely rejected.
- **Uninstall**: Exit FM24, double-click `卸载补丁.command`, and enter `Y`. App copy and patch skin move to a disabled backup folder while `User Data` is preserved.

## Feedback via GitHub Issues

Search existing **Issues** first. When opening a new issue, include: **patch version, Steam or Epic, macOS & game build, steps to reproduce, expected vs actual behavior** (plus terminal error / UUID for install issues). Redact usernames and personal paths; do not upload saves, full logs, or launch commands.

---

Not affiliated with Sports Interactive, SEGA, Valve, or Epic Games. Includes Zstandard 1.5.7 decompression components (`licenses/Zstandard-LICENSE.txt`).
