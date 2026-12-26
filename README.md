# Jet Force Gemini NX

## What it is

Jet Force Gemini NX is an unofficial Nintendo Switch homebrew port of
[Jet Force Gemini](https://en.wikipedia.org/wiki/Jet_Force_Gemini)
(N64, NTSC-U). The game's MIPS is translated to C ahead of time by
[N64Recomp](https://github.com/N64Recomp/N64Recomp), the N64 system it runs on is
reimplemented natively by [N64ModernRuntime](https://github.com/VibinToast/N64ModernRuntime),
and graphics are drawn with [GLideN64](https://github.com/gonetz/GLideN64)
on Mesa/EGL OpenGL. There is no CPU emulation.

It is a port of the PC project
[Jet Force Gemini: Recompiled](https://github.com/vibintoast/jetforcegemini-recompiled).
The game code is the same; what changes is everything around it: GLideN64 instead of RT64
(Vulkan / D3D12 / Metal), the Horizon OS layer, and the threading model. RmlUi, live recomp,
mods, and the PC launcher are not in this tree.

**This repository and its releases do not contain a ROM, RecompiledFuncs, or
other game assets.** You supply the original USA cart dump.

## Status

The game plays on Switch with a valid NTSC-U dump and title override: GLideN64
picture, Dual Stick pad (**On** by default; **Off** is the remappable 1999 NSO
map), 48 kHz audio, and 128 KiB FlashRAM saves that match the PC VibinToast
build. That is with **Clock Profile** 1 (Docked GPU in handheld, the default:
GPU 768 MHz, CPU still ~1020) or
[sys-clk](https://github.com/retronx-team/sys-clk) **1785 / 768 / 1600** on the
title you Hold R on; see [Performance](#performance).

The game still ticks at its original **30 fps**. **Frame Rate 60** (the default)
adds an interpolated extra picture between ticks so motion looks like 60;
**30** is one picture per tick. Heavy scenes drop the extra picture instead of
hitching. **16:9** is the default picture: after Restart, gameplay fills
1280×720 with extra world (no stretch); title and menus stay 4:3 with black
bars. **4:3** is the original framing.
Clock Profile **2 / 3** are a no-op. Details under [Known issues](#known-issues).

## What you need

- **A Switch running custom firmware** (Atmosphère) with the Homebrew Menu.
- **Your own Jet Force Gemini (USA) dump.** It is the only version accepted.

| Check | Value |
|---|---|
| Region / serial | USA, `NJFE` |
| Game id | `jfg-us` |
| Internal name | `JET FORCE GEMINI    ` (20 characters, trailing spaces) |
| Cart dump size | ~32 MiB |
| SHA-1 (`.z64`, big-endian) | `493ced9008dbe932d6e91179b68e8630cf23a023` |
| XXH3 (what the NRO checks) | `0x44830C263C2DE108` |
| Save type | FlashRAM, 128 KiB (`saves/jfg-us.bin`) |

To check a `.z64` dump:

```bash
# Linux
sha1sum "Jet Force Gemini (USA).z64"

# macOS
shasum -a 1 "Jet Force Gemini (USA).z64"
```

```bat
REM Windows
certutil -hashfile "Jet Force Gemini (USA).z64" SHA1
```

The SHA-1 and XXH3 above are for the **big-endian `.z64`**. Dumps named `.n64`
or `.v64` are the same game with swapped bytes, so their hashes differ; the
first boot converts them. Do **not** use a decompressed image from PC codegen.
Prelink (`jfg_prelink_rom`) runs in RAM on every boot.

The SHA-1 is the dump
[Jet Force Gemini: Recompiled](https://github.com/vibintoast/jetforcegemini-recompiled)
documents. The NRO itself verifies **XXH3** (and the internal name), not SHA-1.

## Install on the Switch

### Copy the files

Create `sdmc:/switch/jetforcegemini-nx/` on the SD card. Copy
`jetforcegemini-nx.nro` and your dump into that folder (the ROM's file name
does not matter). The card should look like this:

```
sdmc:/switch/jetforcegemini-nx/
├── jetforcegemini-nx.nro     # you copy this
├── <any-name>.z64            # original USA dump (not a decompressed codegen file)
└── (created by the game)
    ├── jfg-us.z64            # canonical copy, written on first boot
    ├── nx_options.txt
    ├── shaders/
    ├── saves/
    │   └── jfg-us.bin
    └── jetforcegemini.log
```

Put the SD card in the computer (or mount it over USB with hekate's
*Tools → USB Tools → SD Card*) and copy the files.

A host build also stages the NRO at
`sdmc-staging/switch/jetforcegemini-nx/` next to this repo.

### Start the game

Open the Homebrew Menu **in title / application mode**: from the HOME menu,
**hold R** while launching any installed game, then pick
**Jet Force Gemini NX**.

Launching from the **Album** (applet mode) only gets about 400 MB. This port
allocates **512 MiB** of RDRAM, so applet mode will not run.

### First boot

At the first start the dump is validated (internal name + XXH3) and stored as
`jfg-us.z64` in the same folder. Later boots use that copy. A missing ROM logs
`Copy the NTSC-U dump (.z64) to sdmc:/switch/jetforcegemini-nx/` and exits.
A wrong version logs `wrong version / not NTSC-U` and exits without crashing.
Shader cache, saves, and `nx_options.txt` are created as needed.

### Saves, settings and updates

- Saves: `sdmc:/switch/jetforcegemini-nx/saves/jfg-us.bin` (128 KiB FlashRAM,
  the same `.bin` as the PC port, not `.fla` and not Goemon's Controller Pak).
  Copy the `saves/` folder either way to move slots between Switch and PC.
  A second flush also leaves `jfg-us.bin.bak`. In-game: pause, then N64 **Z**
  (**ZR** on the default Modern map, **ZL** on Original), or wait for the host
  auto-save. **HOME** does the final flush.
- Settings from NX Options: `nx_options.txt`, written when the menu closes,
  and also before Quit or Restart.
- To update, replace only `jetforcegemini-nx.nro`. Saves, settings, and the
  stored ROM stay.
- Each run writes `jetforcegemini.log`; the previous run is kept as
  `jetforcegemini.prev.log`.

### Troubleshooting

- **"Copy the NTSC-U dump…"** / `wrong version / not NTSC-U`: the ROM must be
  in `sdmc:/switch/jetforcegemini-nx/` and be the USA version in the table
  above. Check the SHA-1 of the `.z64`. Do not use a decompressed codegen ROM.
- **Crash or black screen at the start**: make sure the Homebrew Menu was
  opened in title mode (hold **R** while starting a game), not from the Album.
- **16:9 did not fill / still 4:3**: aspect ratio and resolution apply only
  after **Restart** (or HOME and relaunch). 16:9 gameplay fills 1280×720 with
  extra world at the sides; title and menus stay 4:3 with black bars.
- **Clocks did not rise**: Clock Profile 1 only asks for handheld GPU 768 MHz
  (docked is a skip; CPU stays ~1020). 2 / 3 never apply clocks. `rc=0x0` is
  not proof of MHz. Use sys-clk **1785 / 768 / 1600** on the Hold R title
  ([Performance](#performance)).
- Logs: attach `jetforcegemini.log` and `jetforcegemini.prev.log` when you
  open an issue.

## Controls

SDL reports face buttons by position, not by the label printed on the
controller. The tables below use **printed Switch labels** (south = **B**,
west = **Y**). NX Options always uses printed **A** to confirm and **B** to
go back, independent of the game map. Pad 0 always reports connected.

**Dual Stick is On by default** — the PC Modern pad profile, without mouse
or keyboard. The left stick moves relative to the camera; the right stick
orbits, and aims while **ZL** is held. **Dual Stick Off** is the 1999 NSO
map (right stick = C: jump, crouch, sidestep). The switch applies at once
(no Restart). Menus, cutscenes, Floyd, and races (for example Mizar) stay
on the original layout even with Dual Stick On.

There is no mouse or keyboard; nothing is captured from either.

The **Controller bindings** tab remaps the game pad only when Dual Stick is
Off, or Dual Stick is On and Dual Layout is Off. With Dual Layout On (the
default), the built-in Modern table is used and bindings do not apply to
gameplay.

**Minus+Plus** still opens NX Options. While the menu is open the game sees
a neutral pad (movement and dual-stick are released) until every button is
up after close. Plus alone still pauses.

### Dual Stick On (default) — Modern

| Switch (printed) | N64 | In Jet Force Gemini |
|---|---|---|
| ZL | R | **aim** (hold; right stick moves the reticle / view) |
| ZR | Z | **fire** |
| B (south) | C-Up | **jump** |
| A (east) | C-Down | **crouch** |
| L3 | — | **sprint** toggle (default). Press to run faster, press again to stop. If Sprint is Off in Options, L3 crouches instead |
| X (north) **or** R | A | next weapon |
| Y (west) **or** L | B | previous weapon |
| R3 **or** Minus | L | N64 L |
| Plus | Start | **pause — does not exit** |
| Left stick | analog | move relative to the camera |
| Right stick | analog | orbit the camera; aim while ZL is held |
| D-pad | D-pad | zoom while aiming |
| HOME | quit | the only way to leave besides Quit in NX Options; the save thread flushes on exit |
| Minus+Plus together | Start filtered | **NX Options**; the character stops until the menu closes |

**Swap Triggers** in Controls swaps aim and fire (ZR aims, ZL fires).

### Dual Stick Off — Original (NSO 1999)

Right stick is digital C. Remap on the **Controller bindings** tab.

| Switch | N64 | In Jet Force Gemini |
|---|---|---|
| B | A | fire; confirm in the game's menus |
| Y | B | jetpack |
| ZL | Z | sniper zoom / first-person view |
| L | L | unused in vanilla |
| R **or** ZR | R | aim: hold R and tilt the left stick to move the reticle; C then moves the character |
| Plus | Start | **pause — does not exit** |
| Left stick | analog | move; hold R to aim with the stick |
| Right stick ≥ 0.5 | C-Up / C-Down / C-Left / C-Right | **C-Up = jump**, **C-Down = crouch**, **C-Left / C-Right = sidestep**. With R held, C moves the character (sniper zoom on C-Up). |
| D-pad | D-pad | unused in vanilla |
| HOME | quit | the only way to leave besides Quit in NX Options; the save thread flushes on exit |
| Minus+Plus together | Start filtered | **NX Options**; the game sees a neutral pad until every button is up after close |

## Options

Press **Minus and Plus** together while playing to open **NX Options**. Plus
alone still pauses and does not open the menu. The combo does not pause.
Printed **A** confirms and **B** backs out, then closes. **L** / **R** switch
between the **Settings** and **Controller bindings** tabs. Help / Quit /
Restart / Close sit on the top bar. Restart is enabled when the homebrew
loader supports `envSetNextLoad` (title override from the Homebrew Menu
does). The game keeps running (audio included); only the pad is held.

Master volume, rumble, Dual Stick and the other Controls rows, Cheats, Frame Rate,
menu theme / opacity / size, Show FPS, and Clock Profile apply at once.
Aspect ratio, internal resolution, and **Graphics** apply on the next start
(Restart in the menu, or HOME and relaunch).

| Section | What you'll find there |
|---|---|
| **Display** | **16:9** (default: gameplay fills 1280×720 after Restart with extra world, no stretch; title/menus stay 4:3; HUD in the centre) or **4:3** (original framing with black bars); internal resolution **1×** (320×240, native), **2×** (640×480, default) or **3×** (960×720); **Frame Rate** **60** (interpolated extra picture, default) or **30** (original, one picture per tick) |
| **Overlays** | Show FPS (presents per second, not game ticks; CPU/GPU/EMC MHz; at 60 also shows pass 1 / pass 2 times and last-second hold / wait / drop) |
| **Audio** | Master volume only (the NX mixer is one SDL stream). No separate Music / SFX. |
| **Performance** | Clock Profile: **0** Console Default, **1** Docked GPU (default), **2** / **3** no-op. See [Performance](#performance). |
| **Graphics** | GLideN64 seed, after Restart. Defaults: Vertical Sync **Off**; **8-bit Shadows** On (native 8-bit, less fill); **2D Backgrounds** One piece; **Dither** On; **Software Clip** Off; **Legacy Blend** On; **Ignore BG Filter** On. |
| **Controls** | Rumble; **Dual Stick** (On by default); Dual Layout; Swap Triggers; invert camera/aim Y; Sprint (L3 toggle) and speeds; camera and aim. No mouse/keyboard. |
| **Cheats** | **God Mode**, **Infinite Ammo**, and **Super Jump** (all Off by default). God Mode and Infinite Ammo are the game's own retail cheat flags; Super Jump is a port extra. None of them are written into the game's save. |
| **Menu** | Orange or gray theme, opacity, size |

The table is the **Settings** tab. The **Controller bindings** tab remaps
each N64 button to one or two Switch sources (printed labels) and has Reset
to Default; it is not the Settings **Controls** section above. Bindings
apply to gameplay only with Dual Layout Off or Dual Stick Off. An older
`nx_options.txt` without these keys keeps Dual Stick **On**, Frame Rate
**60**, and the Tegra Graphics defaults.

The game still ticks at its original **30 fps**. **Frame Rate 60** (the
default) interpolates an extra picture between ticks so motion looks like
60; **30** is the original rate, one picture per tick (the same as before
this option existed). Heavy scenes drop the extra picture (overlay pass 2
at 0) instead of hitching. The overlay FPS number is **presents** (screen
swaps), not game ticks; with Show FPS on it also shows CPU/GPU/EMC MHz from
a 2 s sample. Soft shadows and the CPU reticle can still step at
30 in this build while the 3D scene interpolates.

**16:9** (the default) after Restart fills the 1280×720 screen in **gameplay**
with extra world at the sides (no stretch). Title, logos, and the front-end
stay **4:3** with black bars. HUD stays in the centre 4:3, not the corners.
**4:3** keeps black bars on the whole screen.

## Performance

NX Options **Performance → Clock Profile** while the game has focus.
**Profile 1 is not 1785/768/1600.** It only asks Horizon for the official
handheld GPU 768 MHz APM profile. CPU stays at Horizon stock (~1020 MHz)
unless [sys-clk](https://github.com/retronx-team/sys-clk) raises it.

| Value | Menu label | What this NRO does |
|---|---|---|
| 0 | Console Default | No APM. Horizon keeps its own clocks. |
| 1 | Docked GPU in Handheld (default) | **Handheld:** SET APM `0x00010001` (GPU 768 MHz). If that SET fails, SET `0x92220007` (GPU 460.8 MHz, RAM 1600) and retry the SET every 2 s until it sticks. **Docked:** skip (GPU is already 768; CPU stays ~1020). |
| 2 | Horizon OC Docked Clocks | **No-op.** Undoes Profile 1's APM. Use sys-clk. |
| 3 | CPU Boost (Horizon OC) | **No-op.** Undoes Profile 1's APM. Use sys-clk. |

`rc=0x0` on the SET is Horizon accepting the APM id, not proof of MHz. The
heartbeat (`cpu=` `gpu=` `emc=` `mhz`) and the Show FPS overlay line are
`clkrstGetClockRate` samples (every 2 s, never `clkrstSetClockRate`). HOME /
the overlay applet restores the APM id from before Profile 1.

CPU **1785** only comes from sys-clk (or an equivalent clock tool), not from
this NRO. Put the profile on the **title ID of the game you Hold R on**, not
on a made-up NRO id and not on Album / hbmenu. Title override inherits that
game's Application id; Album / hbmenu are applets (~400 MB RAM, no core 3)
and are the wrong place for this profile.

`sdmc:/config/sys-clk/config.ini`:

```ini
[TITLEID]
handheld_cpu=1785
handheld_gpu=768
handheld_mem=1600
docked_cpu=1785
docked_gpu=768
docked_mem=1600
```

Replace `TITLEID` with that game's 16-digit hex id (Tesla's sys-clk overlay
shows the current title; [Switchbrew](https://switchbrew.org/wiki/Title_list/Games)
lists retail ids). Those are the same numbers as
[Goemon64Recomp-NX](https://github.com/guiwege/goemon64recomp-nx).
sys-clk caps handheld GPU unless charging (460 MHz, or 614 on Mariko; 768
handheld needs the official charger). Docked 768 is stock GPU. Measure with
Show FPS on (the MHz line) or the log; there may be headroom to run lower later.

If the game only runs well **standing still**, do not add more overclock
first. `ThreadedVideo` and copy-depth are already off. Camera motion under
10 fps with those off is a bug, not a missing OC.

## Known issues

- **Frame Rate 60:** an extra interpolated picture between 30 Hz ticks, not
  a 60 Hz game tick (animations and timers stay at 30). Heavy scenes drop that
  extra picture. Soft shadows and the CPU reticle can still update at 30.
  Show FPS counts presents; at 60 it also shows `p1` / `p2` microseconds and
  last-second hold / wait / drop, and always shows CPU/GPU/EMC MHz.
- **NX Options → Performance → Clock Profile 2 / 3:** stored, but they do not
  change clocks. Profile 1 handheld is APM GPU 768 only (CPU stays ~1020);
  docked Profile 1 does nothing. Use sys-clk **1785 / 768 / 1600** on the
  Hold R title as above.
- **Audio:** one Master volume. Music and SFX cannot be set apart.
- **Controls:** pad only. There is no mouse or keyboard. Dual Stick Off is
  the 1999 NSO map (right stick = C).

## Acknowledgements

This port exists because of other people's work. In particular (a
non-exhaustive list):

- [Jet Force Gemini: Recompiled](https://github.com/vibintoast/jetforcegemini-recompiled) ([VibinToast](https://github.com/vibintoast)) — the PC recompilation this Switch port is built from.
- [N64Recomp](https://github.com/N64Recomp/N64Recomp) — static MIPS-to-C translation; no CPU emulator.
- [Zelda 64: Recompiled](https://github.com/Zelda64Recomp/Zelda64Recomp) — the project that proved N64Recomp + a native runtime as a way to ship N64 games on modern hardware.
- [N64ModernRuntime](https://github.com/VibinToast/N64ModernRuntime) (`jfg-studio-phase0`) — native libultra/runtime used here.
- [GLideN64](https://github.com/gonetz/GLideN64) ([gonetz](https://github.com/gonetz) and contributors) — OpenGL N64 renderer this NRO links.
- [Dear ImGui](https://github.com/ocornut/imgui) ([Omar Cornut](https://github.com/ocornut)) — NX Options UI.
- [Goemon64Recomp-NX](https://github.com/guiwege/goemon64recomp-nx) — Horizon layer, GLideN64 VidExt, and NX Options shell this port follows.
- Harbour Masters ports (e.g. [2ship2harkinian](https://github.com/HarbourMasters/2ship2harkinian)) — layout of the in-game settings / bindings menu this NX Options screen follows.
- [DK64Recomp-NX](https://github.com/Trinalord777/DK64Recomp-NX) — Switch homebrew pattern of a recomp game + static GLideN64 on Mesa/EGL.
- [libnx](https://github.com/switchbrew/libnx) / [switchbrew](https://github.com/switchbrew), [devkitPro](https://devkitpro.org/), [SDL2](https://github.com/libsdl-org/SDL), and [Mesa](https://www.mesa3d.org/) (EGL/OpenGL through the Switch portlibs) — the Horizon toolchain and window/GL stack.
- [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere) — custom firmware this homebrew runs on.
- [sys-clk](https://github.com/retronx-team/sys-clk) — overclock profiles (1785/768/1600 on the Hold R title) when Clock Profile 1 is not enough or does not stick. [Horizon OC](https://github.com/Horizon-OC/Horizon-OC) is the other clock tool the menu text still mentions.

None of the above implies affiliation or endorsement. Rare, Microsoft, and
Nintendo own the game and the hardware; see [Disclaimer](#disclaimer).

## Building

Requirements on the host: **git**, **Docker** (and Compose). Nothing from
devkitPro is installed on your machine. The first `./scripts/build-nro.sh`
builds image `jetforcegemini-nx-switch-sdk:20260219` from
[`docker/switch-sdk.Dockerfile`](docker/switch-sdk.Dockerfile)
(`devkitpro/devkita64:20260219` + `switch-sdl2`, `switch-mesa`, `switch-glad`,
`switch-cmake`).

```bash
git clone https://github.com/guiwege/jetforcegemini-nx.git
cd jetforcegemini-nx
git submodule update --init --recursive lib/N64ModernRuntime
git submodule update --init lib/GLideN64
git submodule update --init lib/imgui
```

**`CODEGEN_POLICY=host-only`.** Unlike Goemon64Recomp-NX, `RecompiledFuncs/`
is not versioned here. Docker does not run N64Recomp and does not copy a ROM.
Point `JFG_PC_RECOMP` at a PC
[Jet Force Gemini: Recompiled](https://github.com/vibintoast/jetforcegemini-recompiled)
tree that already contains `RecompiledFuncs/*.c` and `rsp/aspMain.cpp`:

```bash
export JFG_PC_RECOMP=/path/to/JetForceGemini-Recompiled
./scripts/build-nro.sh
```

The script applies `switch/patches/n64modernruntime.patch` and
`switch/patches/gliden64.patch` on the host (the SDK image has no git) and
produces `jetforcegemini-nx.nro`. The first run takes a while (SDK image);
later runs reuse the cache. There is no `RecompiledPatches/` for this game
(wrappers live in `jfg_wrapped.c`).

The NRO lands at `build/switch/…/jetforcegemini-nx.nro` and is copied
automatically to `sdmc-staging/switch/jetforcegemini-nx/` on the host. From
there, follow [Install on the Switch](#install-on-the-switch).

If the corpus is missing, CMake stops with a **FATAL** that names
`CODEGEN_POLICY=host-only` and the missing files. `RecompiledFuncs/`,
`rsp/aspMain.cpp`, `*.z64`, and `.nro` files are gitignored on purpose.

Optional libnx / SDL / GL probe (not the game):

```bash
./scripts/build-nro.sh hello
```

That produces `jetforcegemini_hello.nro`. **Plus still exits the probe** —
unlike the game NRO, where Plus pauses, Minus+Plus opens NX Options, and HOME
exits. Hello does not need `RecompiledFuncs`, GLideN64, or `lib/imgui`.

### Build notes

- Configuring CMake on the host without `Switch.cmake` is rejected; the PC
  RT64 binary is a different tree. Use `./scripts/build-nro.sh`.
- After the first game build, `lib/N64ModernRuntime` and `lib/GLideN64` show
  as modified (the patches were applied in place). That is expected; **do
  not commit those submodule working trees.**
- Dear ImGui (`lib/imgui`, 1.91.8) and switch-glad are linked into the
  **game** NRO only (`#version 330 core`). Hello does not need them.
- RT64 and RmlUi stay in the PC recomp tree; this NRO links GLideN64 only.
- SDK shell: `./scripts/switch-sh`.

### nxlink (optional)

On the Switch: Homebrew Menu → **Y** (netloader). Title override is still
required after this probe. From the host:

```bash
./scripts/nxlink.sh -s                 # uses SWITCH_IP if set, else nxlink default
./scripts/nxlink.sh -a 192.168.1.50 -s
```

The wrapper enters the SDK container with `--network host` and streams stdout
to the terminal and `logs/nxlink-YYYYMMDD-HHMMSS.log` on the host. The same
lines go to `jetforcegemini.log` on the SD card. The game NRO is written to
`sdmc:/switch/jetforcegemini-nx/jetforcegemini-nx.nro`, replacing the
installed copy, so Sphaira keeps a single entry next to the ROM and saves.

## License

This port is **GPL-3.0**, like
[Jet Force Gemini: Recompiled](https://github.com/vibintoast/jetforcegemini-recompiled)
and [N64ModernRuntime](https://github.com/VibinToast/N64ModernRuntime). See
[`LICENSE`](LICENSE).

[GLideN64](https://github.com/gonetz/GLideN64) is licensed under **GPL version 2
only** (no “or later”) and is linked into the **same `.nro`**. GPL-3 and
GPL-2-only are **not compatible inside one binary**. Combining them is
legally problematic;
[DK64Recomp-NX](https://github.com/Trinalord777/DK64Recomp-NX) documents the
same issue and still ships that combination. This NRO **links** GLideN64.
Building from source for your own use is unaffected.

## Disclaimer

Independent fan project, not affiliated with or endorsed by Rare, Microsoft,
or Nintendo. Jet Force Gemini, Nintendo 64, and Nintendo Switch are
trademarks of their respective owners. No game assets, ROMs, or recompiled
func corpora are included or distributed. Custom firmware and homebrew are
used at your own risk.
