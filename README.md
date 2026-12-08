# Jet Force Gemini NX

Unofficial Nintendo Switch homebrew port of
[Jet Force Gemini](https://en.wikipedia.org/wiki/Jet_Force_Gemini)
(N64, NTSC-U). This repository is **the Horizon NRO only**. The PC recomp
([VibinToast/JetForceGemini-Recompiled](https://github.com/vibintoast/jetforcegemini-recompiled),
RT64 / RmlUi / launcher) stays in the tree where you already play it.

The game's MIPS is translated to C ahead of time by
[N64Recomp](https://github.com/N64Recomp/N64Recomp). The N64 system it runs on
is reimplemented natively by
[N64ModernRuntime](https://github.com/VibinToast/N64ModernRuntime)
(pinned to the same commit as the PC tree:
`3e612160d99a4833c74213724377feabf9513ac6`, `jfg-studio-phase0`). Graphics
are drawn with [GLideN64](https://github.com/gonetz/GLideN64) on Mesa/EGL
OpenGL (GL 3.3 core). There is no CPU emulation.

This is **Family A** (N64ModernRuntime `recomp::start(const Configuration&)`).
It is not the TK22-26 / `native_boot` tree. Do not mix the two.

**This repository and its releases do not contain a ROM, RecompiledFuncs, or
other game assets.** You supply the original USA cart dump. The generated C
corpus is bind-mounted from the PC recomp at build time
(`CODEGEN_POLICY=host-only`); it is never committed.

## Status (Phase 8)

Phase 8 is **performance**. Phase 7 (NX Options / widescreen) is **not** in
this tree. With a valid NTSC-U dump and title override, the NRO reaches
`recomp::start`, maps ~1024 MiB, boots `jfg-us`, and GLideN64 draws the
game (F3DJFG / CRC `bde9d1fb`, GL 3.3 core). Player 1 uses a fixed NSO map
(Joy-Con / Pro). SDL pushes stereo F32 at **48 kHz**. Cart save is
**128 KiB FlashRAM** at `saves/jfg-us.bin` — the same blob as the PC
VibinToast build, not a Controller Pak. The game ticks at **30 fps**. There
is **no Clock Profile** and no FPS overlay. The NRO tries APM Docked GPU in
handheld; if the log is not `0x0` or measured clocks do not change, **that
path is a no-op** — use [sys-clk](https://github.com/retronx-team/sys-clk)
**1785 / 768 / 1600** ([Performance](#performance)). **HOME** is still the
only way to leave the NRO and flushes the save thread; **Plus** pauses and
does not quit.

| Phase | What you should see |
|---|---|
| 1 | Black screen + `send_dl` / `update_screen` in the log (done) |
| 3 | GLideN64 picture; shader cache on SD (done) |
| 4 | Real pad (NSO map, P1); HOME exits, Plus pauses (done) |
| 5 | SDL audio at 48 kHz; intro / BGM / SFX (done) |
| 6 | FlashRAM 128 KiB `saves/jfg-us.bin`; HOME flushes (done) |
| 7 | NX Options / widescreen |
| **8 — this tree** | pin gfx=2 / game=1 / audio=0; VI vblank; APM may be no-op; 30 fps |

## Controls (printed Switch labels)

Player 1 only. The map matches Nintendo Switch Online N64 and **cannot be
rebound** in this phase. Names below are the letters **printed on the
Joy-Con / Pro Controller**, not Xbox / SDL names. The south face button is
**B**; that is N64 A. The east face button is **A**; that is **not** N64 A.

| Printed on the pad | N64 |
|---|---|
| **B** (south) | A |
| **Y** (west) | B |
| **A** (east) | unused (not N64 A) |
| ZL | Z |
| L | L |
| R or ZR | R |
| Plus | Start (pause) |
| Left stick | Analog stick |
| Right stick | C buttons |
| D-pad | D-pad |
| HOME | Exit the NRO (save thread flushes) |
| Minus + Plus | Not Start (reserved; no menu yet) |

**HOME** leaves the game NRO and flushes the save. **Plus** pauses. The
hello probe is different: **Plus still exits** `jetforcegemini_hello.nro`.

## Performance

The game stays at **30 fps**. There is no FPS overlay and no widescreen.

Threads are pinned on Horizon: **Gfx Thread** on core **2**, game / VI / SP
/ timer on core **1**, main and SDL audio on core **0**. SDL audio stays off
the GLideN64 core — sharing core 2 starved the mixer (~25.6k of 48k). The
VI thread waits on display vblank (`VI pacing: display vsync` once in the
log). If vi refused the Event, pacing falls back to the runtime timer
(`VI pacing: timer`) and Mesa still presents with
`SDL_GL_SetSwapInterval(1)`.

**There is no Clock Profile.** That belongs to NX Options (phase 7), which
is not in this tree. On handheld with focus the NRO tries APM Docked GPU
(`0x00010001`, 768 MHz; fallback `0x92220007`). The log line is
`perf: apm docked GPU (0x…)`. If that result is not `0x0`, or measured
clocks do not change, **the in-process path is a no-op**. Clocks are
released on HOME / focus loss.

The playable profile **today** is
[sys-clk](https://github.com/retronx-team/sys-clk) (or an equivalent clock
tool):

| Clock | Value |
|---|---|
| CPU | 1785 MHz |
| GPU | 768 MHz |
| Memory | 1600 MHz |

Those are the Goemon numbers. JFG may need the same — measure on handheld.

If the game only runs well **standing still**, do not reach for more
overclock first. Confirm `ThreadedVideo` is off, copy-depth is off
(`EnableCopyDepthToRDRAM=0`), and VI pacing is `display vsync` (or `timer`
if vi refused). Camera motion under 10 fps with those already off is a bug,
not the first place to add more OC.

## What you need

- **A Switch running custom firmware** (Atmosphère) with the Homebrew Menu.
- **Your own Jet Force Gemini (USA) dump.** It is the only version accepted
  in this phase.
- **Handheld clocks (playable today):** [sys-clk](https://github.com/retronx-team/sys-clk)
  CPU **1785** / GPU **768** / MEM **1600**. The NRO tries APM Docked GPU
  in-process; that path is often a **no-op**. There is no Clock Profile
  (phase 7). See [Performance](#performance).

| Check | Value |
|---|---|
| Region | USA (NTSC-U) |
| Game id | `jfg-us` |
| Internal name | `JET FORCE GEMINI    ` (20 characters, trailing spaces) |
| Cart dump size | ~32 MiB |
| XXH3 (what the NRO checks) | `0x44830C263C2DE108` |
| SHA-1 (same `.z64`) | `493ced9008dbe932d6e91179b68e8630cf23a023` |
| Save type | Flashram, 128 KiB (`saves/jfg-us.bin`) |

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
Prelink (`jfg_prelink_rom`) runs in RAM on every boot. A dump whose size or
hash fails is rejected.

The NRO itself verifies **XXH3** (and the internal name), not SHA-1. SHA-1 is
documented so you can confirm the dump before copying it to the SD card.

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
    ├── shaders/              # GLideN64 combiner cache (after ~10 s of play)
    ├── saves/
    │   ├── jfg-us.bin        # 128 KiB FlashRAM (created on first save)
    │   └── jfg-us.bin.bak    # previous flush (after a second write)
    ├── jetforcegemini.log
    └── jetforcegemini.prev.log
```

Put the SD card in the computer (or mount it over USB with hekate's
*Tools → USB Tools → SD Card*) and copy the files.

A host build also stages the NRO at
`sdmc-staging/switch/jetforcegemini-nx/` next to this repo.

### Title override (required)

Open the Homebrew Menu **in title / application mode**: from the HOME menu,
**hold R** while launching any installed game, then pick
**Jet Force Gemini NX**.

Launching from the **Album** (applet mode) only gets about 400 MB. This port
uses **512 MiB** of RDRAM inside a **1024 MiB** mapping (`allocation_size`
covers `jfg_on_init` → `map_hardware()` KSEG1 up to `0xB0000000`). Applet
mode will not run.

### First boot

At the first start the dump is validated (internal name + XXH3) and stored as
`jfg-us.z64` in the same folder. Later boots use that copy.

- No ROM: the NRO logs
  `Copy the NTSC-U dump (.z64) to sdmc:/switch/jetforcegemini-nx/`
  and exits without calling `recomp::start`.
- Wrong dump: `wrong version / not NTSC-U` plus the expected XXH3 / SHA-1,
  then a clean `EXIT_FAILURE`.
- Valid dump: log lines for `recomp::start`, mmap ~1024 MiB, RDRAM 512 MiB,
  `jfg-us`, VidExt GL **3.3+ core** (not ES 2), F3DJFG / CRC `bde9d1fb`,
  then `ProcessDList` / `update_screen` **with a picture on screen**. Intro,
  BGM, and SFX should play at the right pitch without cutting out. Shader
  files appear under `sdmc:/switch/jetforcegemini-nx/shaders/` after about
  10 seconds of swap. A black screen is no longer success. After an
  in-game save, `saves/jfg-us.bin` is **131072** bytes. The log should
  also show `thread pin name=Gfx Thread core=2`, `VI Thread core=1`,
  `VI pacing: display vsync` (or `timer` if vi refused), and
  `perf: apm docked GPU (0x…)`. The game stays at **30 fps**.

**HOME** is the only exit from the game NRO and flushes the save thread.
**Plus** pauses and does not quit. The hello probe still exits on Plus.

Each run writes `jetforcegemini.log`; the previous run is kept as
`jetforcegemini.prev.log`.

### Saves

Cart save is **128 KiB FlashRAM** (`sdmc:/switch/jetforcegemini-nx/saves/jfg-us.bin`).
The cart has no EEPROM or SRAM. This is **not** Goemon's Controller Pak
layout (`mnsg.us.bin`) — do not copy that file here.

The file is the same blob the PC [VibinToast](https://github.com/vibintoast/jetforcegemini-recompiled)
build writes next to the executable as `saves/jfg-us.bin` (not `.fla`).
Copy the `saves/` folder either way to move slots between Switch and PC.

In-game: pause, then **ZL** (N64 Z), or wait for the host auto-save.
**HOME** does the final flush. A second write also leaves `jfg-us.bin.bak`.

PC host extras `_tribals.bin`, `_worlds.json`, and `_area.bin` are **not**
the cart save and are unused in this phase.

To update, replace only `jetforcegemini-nx.nro`. Saves and the stored ROM
stay.

### Troubleshooting

- **"Copy the NTSC-U dump…"**: put a `.z64` / `.n64` / `.v64` in
  `sdmc:/switch/jetforcegemini-nx/`.
- **`wrong version / not NTSC-U`**: the file is not the USA cart in the table
  above. Check the SHA-1 of the `.z64`. Do not use a decompressed codegen ROM.
- **Crash or hang at the start / not enough RAM**: Homebrew Menu must be
  opened in title mode (hold **R** while starting a game), **not** from the
  Album. Title override is still required now that GLideN64 is linked.
- **Black screen / no picture**: confirm title override, then the log:
  `VidExt GL` must report **3.3+ core** (not ES 2), and the microcode must
  be F3DJFG (`bde9d1fb`) without a flood of `UNKNOWN GBI`. Shader files
  should appear in `sdmc:/switch/jetforcegemini-nx/shaders/` after ~10 s.
- **Silence, high pitch, or dropouts**: intro, BGM, and SFX should be
  recognizable. The log should show `audio init device=…` at 48000 Hz /
  1024 frames, then `audio set_frequency` and `audio queue_samples` with
  `queued_us` rising and falling. A failed audio init exits the NRO; it
  does not continue muted. SDL audio is pinned off core 2 (`thread pin
  name=Gfx Thread core=2`, game / VI on core 1).
- **Smooth only when standing still**: do not add more OC first. The seed
  keeps `ThreadedVideo=false` and `EnableCopyDepthToRDRAM=0`; the log
  should show `VI pacing: display vsync` (or `timer` if vi refused — SDL
  present still vsyncs). Camera motion under 10 fps with those already off
  is a bug, not a missing overclock.
- **Clocks did not rise / `perf: apm docked GPU` is not `0x0`**: the
  in-process APM path is a no-op on that firmware. There is no Clock
  Profile in this build (phase 7). Use sys-clk **1785 / 768 / 1600**
  ([Performance](#performance)).
- **Save slot missing after a write**: the log should show
  `save init path=…/saves/jfg-us.bin size=131072`, then `save wrote …`
  on an in-game save, `shutdown: join saving thread` on HOME, and
  `save loaded …` on the next boot. The file must be **131072** bytes.
  A failed write logs `save write failed` (not only a message box).
  This is FlashRAM, not Goemon's Pak layout.
- Logs: attach `jetforcegemini.log` and `jetforcegemini.prev.log` when you
  open an issue.

## Building

Requirements on the host: **git**, **Docker** (and Compose). Nothing from
devkitPro is installed on your machine. The first `./scripts/build-nro.sh`
builds image `jetforcegemini-nx-switch-sdk:20260219` from
[`docker/switch-sdk.Dockerfile`](docker/switch-sdk.Dockerfile)
(`devkitpro/devkita64:20260219` + `switch-sdl2`, `switch-mesa`, `switch-glad`,
`switch-cmake`).

```bash
git clone <repository-url>
cd jetforcegemini-nx
git submodule update --init --recursive lib/N64ModernRuntime
git submodule update --init lib/GLideN64
```

### Hello (no corpus, no N64MR)

Validates Docker, libnx, and SDL/GLES2. Teal clear = application / title
override; orange = applet (Album). **Plus still exits the probe** — unlike
the game NRO, where Plus pauses and HOME exits.

```bash
./scripts/build-nro.sh hello
```

Produces `jetforcegemini_hello.nro`. On the Switch the nxlink/SD log
(`jetforcegemini.log`) includes **applet type**. Hello does not apply the
N64MR or GLideN64 patches and does not need `RecompiledFuncs`.

### Game NRO

**`CODEGEN_POLICY=host-only`.** Docker does not run N64Recomp and does not
copy a ROM. It bind-mounts `RecompiledFuncs/` (including `jfg_wrapped.c` and
`recomp_overlays.inl`) and `rsp/aspMain.cpp` from the PC recomp tree. There
is no `RecompiledPatches/` for this game (wrappers live in `jfg_wrapped.c`).

Point `JFG_PC_RECOMP` at that PC tree (the directory that already contains
`RecompiledFuncs/*.c` and `rsp/aspMain.cpp`):

```bash
export JFG_PC_RECOMP=/path/to/JetForceGemini-Recompiled
./scripts/build-nro.sh
```

With no arguments this is the game target (`jetforcegemini-nx.nro`, NACP
“Jet Force Gemini NX”). The script applies
`switch/patches/n64modernruntime.patch` and
`switch/patches/gliden64.patch` on the host (the SDK image has no git),
then configures inside the container. Hello skips both patches. A second
run is a no-op if the patches are already on.

If the corpus is missing, CMake stops with a **FATAL** that names
`CODEGEN_POLICY=host-only` and the missing files — it does not crash opaquely.
`RecompiledFuncs/`, `rsp/aspMain.cpp`, `*.z64`, and `.nro` files are
gitignored on purpose.

The NRO lands at `build/switch/…/jetforcegemini-nx.nro` and is copied to
`sdmc-staging/switch/jetforcegemini-nx/` on the host. From there, follow
[Install on the Switch](#install-on-the-switch).

### Build notes

- Configuring CMake on the host without `Switch.cmake` is rejected; the PC
  RT64 binary is a different tree. Use `./scripts/build-nro.sh`.
- After the first game build, `lib/N64ModernRuntime` and `lib/GLideN64` show
  as modified (the patches were applied in place). That is expected; **do
  not commit those submodule working trees.**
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
same issue and still ships that combination. Building from source for your own
use is unaffected.

## Disclaimer

Independent fan project, not affiliated with or endorsed by Rare, Microsoft,
or Nintendo. Jet Force Gemini, Nintendo 64, and Nintendo Switch are
trademarks of their respective owners. No game assets, ROMs, or recompiled
func corpora are included or distributed. Custom firmware and homebrew are
used at your own risk.
