# Configuration & Command Line

## Command line switches

| Switch | What it does |
|:--|:--|
| `-d3d9` | Draws through Direct3D 9 instead of Direct3D 11 |
| `-dx11post off` | Direct3D 11 picture without its finishing passes |
| `-win`, `-fullscreen`, `-borderless` | Window mode for this run |
| `-xres <w>` `-yres <h>` | Resolution for this run |
| `-msaa [N]` | Multisampling; bare is 4x, a number asks for N from 2 to 16 |
| `-language english\|turkish\|german\|ukrainian\|russian\|french\|arabic` | Language for this run, overriding Options |
| `-replay <name>` | Opens a replay from the replay folder, extension optional |
| `-loadsave <name>` | Opens a save game the same way |
| `-quickstart` | Skips the intro movie, the shell map and the menu animations |
| `-nologo`, `-novideo` | Skips the EA logo, or every movie |
| `-noaudio` | Starts with every sound off |
| `-root <folder>` | Points the game at a specific Zero Hour install folder (on Windows, for an exe outside it; in quotes when the path has spaces) |

### Unattended computer matches (testing)

| Switch | What it does |
|:--|:--|
| `-autoskirmish <players>` | Starts a skirmish between computer players without the menus, 2 to 8 seats |
| `-aidiff easy\|medium\|hard` | Difficulty those players take |
| `-aipersona <slot> <name>` | Gives one seat a personality by name, written into the replay like a lobby pick |
| `-observer` | Watches the match instead of taking a seat |
| `-headless` | Plays with no window and no sound |

## Settings the options screen does not show

`ShowAllyCursors = no` in `Options.ini`, in your Zero Hour Data folder, stops sending your mouse
position to allies and stops drawing theirs.

`Hotkeys.ini`, beside it, takes a block that brings back the command bar's keys as the game shipped
them: attack move, stop, guard, rally point, evacuate, sell and combat drop on their own labels'
letters, and every button that lost its letter to one of them keeping it.

```ini
FixedOrderKeys
  Enabled = No
End
```

Another block keys the command bar by place. Every button takes the letter of the cell it sits in,
Q W E R T Y U over A S D F G H J down the columns (I O over K L on the nine-column bar), and the bar's
upgrades take X C V B N in order. The fixed keys are off on the bar while it is on.

```ini
CommandBarGrid
  Enabled = Yes
End
```

A button's own letter still beats its cell's. `CommandButtonHotKey Command_TransportExit@3` with
`Key = M` keys that button only while it stands in the third cell, so the passenger buttons of one
transport can each have their own key.

## Install discovery

Saves and replays go to `~/Library/Application Support/Command and Conquer Generals Zero Hour Data`
on macOS and `~/.local/share/Command and Conquer Generals Zero Hour Data` on Linux. On every platform
the game looks for your Zero Hour folder in this order (first match wins, `Main/InstallRoot.cpp`,
`ChooseInstallRoot`):

1. `-root <folder>` on the command line
2. The executable's own folder, when Zero Hour is in it (a launcher's or Steam's install)
3. The remembered `InstallPath`, while it still holds the game: in `Registry.ini` in the data folder above, and on Windows in the registry (yours, then the machine's)
4. The known places: on Windows the folders the registry and Steam name and the EA, Origin and GOG folders under Program Files; on macOS and Linux the table below, for the staged build (`build-linux/ZeroHourReforged/bin/generals`) and the packages. A bare `build-linux/generals` uses its own folder instead
5. A folder chooser, asked until the choice holds Zero Hour. The answer is remembered (`Registry.ini`, or on Windows `HKEY_CURRENT_USER`)

| Where | Linux | macOS |
|:--|:--|:--|
| `~/Games/<name>` | yes | yes |
| `<library>/steamapps/common/<name>` for every Steam library (`~/.local/share/Steam`, `~/.steam/steam`, `~/.steam/root`, Flatpak Steam, and each library in `libraryfolders.vdf`, including SD cards) | yes | |
| `<library>/steamapps/common/<name>` for macOS Steam (`~/Library/Application Support/Steam` and `libraryfolders.vdf`, including external drives) | | yes |
| `/Applications/<name>` | | yes |
| CrossOver and Whisky bottles (`drive_c/GOG Games/<name>`, `drive_c/Program Files*/.../<name>`) | | yes |

`<name>` is any of `Command & Conquer Generals Zero Hour`, `Command and Conquer Generals Zero Hour`,
`Command & Conquer Generals - Zero Hour`, `Command & Conquer(tm) Generals Zero Hour` or `Zero Hour`,
spelled exactly. A folder counts when it holds `INIZH.big` and the original Generals' `Textures.big`
is in it, in `ZH_Generals/`, in `../Command & Conquer Generals`, `../Command & Conquer(tm) Generals` or
`../Command and Conquer Generals` beside it, or in the folder `Generals\InstallPath` in `Registry.ini` names. File names match in any
case. When only Generals is missing, the chooser asks for its folder too.

### Extracting from discs or an `.iso`

`./extract-game.sh [--disc <iso|folder>] <iso|folder> [target]` lays the games out from a disc, an
`.iso` or a copy of a Windows install without installing or Wine: Zero Hour into `target`, Generals
into `target/ZH_Generals`. The default target is `~/Games/Command & Conquer Generals Zero Hour`, after
asking. Run it once per game with the same target. A game on two discs takes the second with `--disc`,
or the script asks for it:

```
./extract-game.sh --disc Generals-CD2.iso Generals-CD1.iso "$HOME/Games/Command & Conquer Generals Zero Hour"
```

An `.iso` needs `7z` or `bsdtar`. The boxed discs are Windows Installer media and need `msiinfo`
(msitools) and `cabextract`; InstallShield media such as The First Decade need `unshield`. Discs carry
1.00 and the engine is 1.04's, so files from a 1.04 install (Steam, the EA app) are safer.
