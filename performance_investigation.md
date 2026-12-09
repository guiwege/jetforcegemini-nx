# Performance investigation — Jet Force Gemini NX

Handoff de todos os passos do plano FPS. Cada agente lê este ficheiro antes de agir e **acrescenta a sua secção no fim** (`## Passo N — …`). Não reescreve secções fechadas. O chat não substitui este ficheiro. Trabalho **depois** dos passos 1–13 vai para `## Tratativas pós-plano` (também no fim, sem reabrir os passos).

Baseline de hardware: Passo 1. Números de overlay não se re-adivinham.

Captured 2026-12-09. NRO with Passo 1 logs (`config efectiva=`, heartbeat `send_dl/s`, throttled `cmds` / `over` / `interpolating`). Source: `sdmc:/switch/jetforcegemini-nx/jetforcegemini.log` via sys-ftpd (27 KB, same session as nxlink `logs/nxlink-20261209-140606.log`).

## Hardware / settings

| Item | Value |
|---|---|
| Applet | title override, Application, 3185 / 3189 MiB |
| GPU | `nouveau` / `NV120`, GL 4.3 core, Mesa 20.1.0-rc3 |
| Clocks | `nx_options` Clock Profile 1; log `perf: apm docked GPU (0x0)` — **docked**, not handheld |
| Aspect | 16:9 (`nxAR=16:9`, seed AR=1 until gameplay `GLideN64 aspect AR=3`) |
| Internal res | `nativeResFactor=2` (640×480 → 1280×720 blit) |
| Frame Rate | 60 (`interpolating=1`). **Frame Rate 30 not measured.** |
| Overlay | Show FPS on |

## Config efectiva (after RomOpen / Config_LoadConfig)

```
config efectiva=enableClipping=0 EnableClipping=1 copyAuxToRDRAM=1 copyToRDRAM=0
bgMode=1 enableDitheringQuantization=1 rdramImageDitheringMode=3 nativeResFactor=2 threadedVideo=0
```

| Field | Live `config.*` | Meaning |
|---|---|---|
| `enableClipping` | 0 | LoadConfig reads `enableClipping` (absent → 0). SetDefault wrote `EnableClipping=1`. Software clip path is **off**. |
| `copyAuxToRDRAM` | 1 | Keep. 8-bit shadows at `m_scale=1`. |
| `copyToRDRAM` | 0 | `ctDisable`. No `glReadPixels` color dump. |
| `bgMode` | 1 | Desktop default **stripped** 2D BG. |
| `enableDitheringQuantization` | 1 | Desktop default on. |
| `rdramImageDitheringMode` | 3 | Blue noise. |
| `nativeResFactor` | 2 | 2×. |
| `threadedVideo` | 0 | As seeded. |

Passo 6 should seed **both** `EnableClipping` and `enableClipping` to 0, plus the LoadConfig keys for BG/dither (`BackgroundsMode`, `DitheringQuantization`, `RDRAMImageDitheringMode`) after Passo 4 confirms spellings. Do **not** turn `EnableCopyAuxiliaryToRDRAM` off.

## Heartbeat table (Frame Rate 60, 2×, docked)

`ticks/s` = `send_dl` delta over the 2 s heartbeat. `update_screen/s` is VI calls, not overlay presents. `p1`/`p2` are last-DL µs on that heartbeat line. `blits+=` is `interpCopy` count in the window. `over` is the interpolator budget flag (p1 + predicted p2 > 30 ms).

| Scene (level) | ticks/s | update_screen/s | p1 µs | p2 µs | cmds | over | blits / 2s | notes |
|---|---|---|---|---|---|---|---|---|
| Boot | 0 | 0 | 0 | 0 | 0 | 0 | 0 | first heartbeat |
| Title / front-end (0) | 19–30 | 47–60 | 200–3300 | **150–1000** | 88–637 | 0 | 176–305 | pass 2 **runs**; ~4–5 interpCopy/tick |
| Level 349 | 26–29 | 60 | 1200–1700 | 980–1520 | 813–1069 | 0 | 258–288 | still interpolating |
| Title again (0) | 29 | 60 | 1120 | 882 | 799 | 0 | 290 | |
| Load (127) | 29 then **4** | 59 then **8** | 2621 → 3544 → **27221** | 0 | ~2000 | 0 | 115 → 26 | hitch; `GLideN64 aspect AR=3` in the same window |
| Gameplay hub (27) | **35–48** | 60 | **1480–2080** | **0** | 174 | 0 | **0** | interpolating=1 but pass 2 **off** |
| HOME / nxlink exit | 1 | 2 | 1613 | 0 | 174 | 0 | 0 | stall at quit |

Throttled `send_dl` samples (same session):

- Title `#60`–`#360`: p1 239–3318 µs, p2 153–967 µs, cmds 116–637, over=0.
- Level 349 `#420`/`#480`: p1 1374 / 1659, p2 1061 / 1519, cmds 831 / 1069.
- Level 127 `#600`: p1 2621, p2 0, cmds 2041.
- Level 27 `#660`–`#960`: p1 1481–2080, p2 0, cmds 174, over=0.

`hold` / `wait` / `drop` stayed near zero (a few `wait+` / `hold+` on the 127→27 transition). `overs+=` stayed 0 for the whole session — the interpolator never dropped pass 2 for **budget**.

## Classification (plan Passo 0 rules)

- **Not** `p1` 40+ ms in the hub. Gameplay ProcessDList pass 1 is ~2 ms. Do **not** treat this log as “pass 1 is the 20 fps problem”.
- Title: `p1` fits (~1 ms) and `p2` runs. Baseline for Passo 11 (narrow `CHANGED_*` / fewer `interpCopy`) is **title / level 349**, not the hub.
- Hub: `p1` ~2 ms, `p2` 0, `over` 0, `blits+=` 0, `interpolating=1`. Skip is **not** the 15 ms budget. Likely camera-cut / empty `matrices_previous` / leftover `hold_until` after the 27 ms hitch. Passo 8 still applies (save_state / CRC / FNV on every DL even when pass 2 never starts).
- ticks/s in the hub is **above** 30 (35–48) with low p1 → not “CPU recomp can’t feed 30 Hz” in this scene. Extra `send_dl` vs `jfg_debug_frame` is expected (more than one DL per game tick).
- 3× vs 2×: **not measured**. Fill-rate classification still open.
- Frame Rate 30: **not measured**. Cannot isolate pass-2 cost vs 30 Hz ticks from this run.
- Combat / camera-moving vs idle hub: **not measured**. Level 27 here is a short, light DL (`cmds=174`).

The original “~20 presents/s” report is **not reproduced** in this short docked title+hub session. Overlay presents were not logged (only ticks and `update_screen` calls). Re-measure a loaded fight before optimizing pass 1 as GPU-bound.

## Gaps (do not invent)

- Handheld (plan asked handheld first).
- Frame Rate 30.
- 3× native res.
- Combat / shooting in the same hub.
- Aux FBO create/destroy and `copyRdram` memcpy bytes (Passo 1 left those for a GLideN64 patch / Passo 9).
- nxlink on vs off (Passo 13). This run had `nxlink stdout: connected`.

## O que os passos seguintes leem daqui

| Passo | Deste ficheiro |
|---|---|
| 3 DK64 / 4 2ship+Goemon | Só leitura de código alheio. A única escrita no workspace é uma secção nova neste ficheiro. |
| 5 `-O3` | Hub p1 ~1.5–2.1 ms e título p1/p2. Toolchain Switch é `-O2` (Passo 2). Ticks do hub já ≥30. |
| 6 seed | `enableClipping=0` confirmado; `EnableClipping=1` ainda no mapa. `bgMode=1`, dither quantize=1, RDRAM dither=3. Manter `copyAuxToRDRAM=1`. |
| 7 LTO | Passo 2: o CMake público do goldenballoon **não** tem `-flto`. GLideN64 upstream tem `USE_IPO`, o build estático JFG não o usa. Se o link falhar, abortar sem leftovers e escrever isso aqui. |
| 8 skip interp CPU | **Priorizar.** Hub já salta o pass 2 mas ainda paga save_state/CRC/FNV. Título ainda interpola — skip só quando `jfgnx_interp_begin_second_pass` recusaria. |
| 9 aux FullSync | `copyAux=1` e `copyToRDRAM=0` confirmados. Sem contadores create/destroy aux; acrescentar no patch se precisares. |
| 11 pass 2 | Condicional **no título** (p1 ≪ 20 ms e p2 ≠ 0). **Não** como fix do hub (lá p2 já é 0). Blit de present 2× **não** se salta (Passo 2). |
| 12 `std::map` | Sem evidência de CPU do interpolador vs GPU. Só depois do Passo 8 se o heartbeat apontar CPU em `frame_begin`. |
| 13 nx_log I/O | Sem A/B. Não começar por este log. |

## Passo 2 — goldenballoon_nx (só leitura)

Data: 2026-12-09. Nenhum ficheiro de código deste repo foi alterado. Clones fora do workspace.

### O que foi lido

| Origem | Path local | Commit |
|---|---|---|
| `boraeskicioglu/goldenballoon_nx` tag `1.2.1-nx` (idêntica a `1.2.0-nx` e a `main`) | `/tmp/goldenballoon_nx` | `a339893fbd4c58759b8ab609a50eed67a12daaec` (`Add files via upload`) |
| `akratch/goldenballoon` (Fast3D real; o overlay NX **não** traz `platform/`) | `/tmp/goldenballoon` | `c5a169a0b167c6f0673225a830252fe97026de99` (alvo do bootstrap v8, 2026-08-10) |

Compare GitHub `1.2.0-nx...1.2.1-nx`: 0 commits, 0 ficheiros. O tree NX é um kit (CMake desktop + `switch-bootstrap/apply_switch_port.py` + docs). `platform/fast3d/` não está nesse git. NACP em `switch-bootstrap/build-switch.sh` ainda diz `1.2.0-nx1`.

### Marketing vs código na tag

O release [v1.2.1-nx1](https://github.com/boraeskicioglu/goldenballoon_nx/releases/tag/1.2.1-nx) afirma: FBO offscreen removido; blit fullscreen removido a 720p nativo; escala 1× em vez de 2× desktop; path de compat de framebuffer-memory desligado; GCC LTO. **Nada disto está no CMake nem no patcher da tag.** Zero `LTO` / `IPO` / `-flto` / `-O3` / `-ffast-math`. `build-switch.sh` só faz `CMAKE_BUILD_TYPE=Release`.

Toolchain devkitPro (`/opt/devkitpro/cmake/dkp-rule-overrides.cmake`): Release = `-g -O2 -DNDEBUG`, não `-O3`. O CMake Switch da tag só acrescenta `MDKR_SWITCH`, avisos relaxados, sem `libdl`, e `elf2nro`.

### Funções Fast3D (commit `c5a169a`, `platform/fast3d/gfx_opengl.c`)

| Claim | Função | Custo |
|---|---|---|
| FBO offscreen | `gfx_opengl_scene_target_enabled` ~2899, `gfx_opengl_ensure_scene_target` ~2911, bind em `gfx_opengl_start_frame` ~4797 | FBO de cena se `RenderScale > 1.001`, RemasterFX, MSAA, SSAO, **ou** `gfx_opengl_room_xlu_cvg_memory_enabled` (**default 1**, ~332) |
| Blit fullscreen | `gfx_opengl_resolve_scene_target` ~4829 | `glBlitFramebuffer(scene → drawable, GL_LINEAR)` **sempre**, mesmo com tamanhos iguais |
| Escala 2× desktop | `platform/video_config.c` preset Restored `Video.RenderScale = 2.0` (L819); default `MDKR_VIDEO_MODE_RESTORED` (L941); `gfx_pc_dkr.c` ~7107 multiplica output × scale | 1280×720 Restored → offscreen 2560×1440 + blit. 1× = desenhar no drawable |
| Compat framebuffer-memory | `gfx_opengl_room_xlu_cvg_memory_enabled` default ON (`GE007_DISABLE_ROOM_XLU_CVG_MEMORY` para desligar); `gfx_opengl_copy_framebuffer_snapshot` ~2237 (`glBlitFramebuffer` MSAA + `glCopyTexSubImage2D` por batch) | Força o FBO mesmo a 1× |
| LTO | Ausente no CMake da tag e no `akratch/goldenballoon` | Só possível no NRO binário do GitHub; receita pública = nenhuma |

Interpolação Fast3D (`gfx_rdp_interpolation.c`) **não** é o interpolador GLideN64 deste port.

### Mapeamento para este repo

| Padrão deles | Aqui | Aplicar? |
|---|---|---|
| `RenderScale` 2→1 | `GLideN64Context::get_resolution_scale()` já devolve `1.0f` (`switch/renderer/gliden64_context.cpp`). Escala real = seed `UseNativeResolutionFactor` (`switch/core_switch.cpp`): 2 = 640×480, 3 = 960×720 | **Não** “mentir 1×”. **Não** baixar o factor para 1 (isso é 320×240, não o SSAA Fast3D) |
| FBO de cena só para SSAA | `FrameBuffer::init` usa `m_scale = nativeResFactor` (`lib/GLideN64/src/FrameBuffer.cpp` ~167). Aux 8-bit já fica a `m_scale=1` com `copyAuxToRDRAM` (~165) | **Não** desligar `EnableFBEmulation` |
| Saltar blit se src==dst 720p | Present: `FrameBufferList::renderBuffer` → `copyTexturedRect` ~1641. Baseline: 640×480 → janela 1280×720. 3× = 960×720 → 1280×720 (largura ainda difere) | **Não** saltar o blit a 2× nem a 3× |
| Memory-blend GE | JFG já tem copy color a 0. `interpCopy` (~446) são 2 FBOs extra **só** no pass 2 | Não copiar XLU GE. `interpCopy` é Passo 11 (título) |
| LTO | `USE_IPO` em `lib/GLideN64/src/CMakeLists.txt` ~591 **não corre** no `add_library(GLideN64 STATIC)` de `switch/CMakeLists.txt`. Sem `-flto` no NRO | Receita do **Passo 7**, não deste passo |

### Não aplicar

Renderer Fast3D, interpolação Fast3D, gEX, menu, True 60, OC. Saltar o present blit a 2×/3×. Tratar `get_resolution_scale()=1` como 720p nativo. `UseNativeResolutionFactor=1` como o “1×” do Golden Balloon. Desligar `EnableFBEmulation` ou `EnableCopyAuxiliaryToRDRAM`. Copiar `room_xlu_cvg_memory` ou VI-filter/RemasterFX. Assumir que o LTO deles está no CMake público.

### Para os passos 5 e 7

- **Passo 5:** o ganho de compilador barato é `-O3` explícito. O toolchain deles (e o nosso) é `-O2`. Eles nem `-O3` têm no CMake público.
- **Passo 7:** ligar `INTERPROCEDURAL_OPTIMIZATION` / `-flto` Release no NRO + `GLideN64`, com `CheckIPOSupported`. Não há patch deles para copiar. Se o link Docker falhar, abortar sem leftovers e registar aqui.
- O ganho blit/FBO deles foi “não ter FBO+blit de SSAA a 2560×1440”. JFG já renderiza a 640×480 e **precisa** do blit para 720p. Custo análogo que ainda existe: `interpCopy` no título (~4–5 blits/tick no Passo 1) e create/destroy de aux (Passo 9).

## Passo 3 — DK64Recomp-NX switch/ (só leitura)

Data: 2026-12-09. Nenhum ficheiro de código deste repo foi alterado. Clone fora do workspace. A secção do Passo 2 foi lida antes das conclusões de LTO/blit.

### O que foi lido

| Origem | Path local | Ref |
|---|---|---|
| `Trinalord777/DK64Recomp-NX` branch `nx` | `/tmp/DK64Recomp-NX` | `c8d12fe20ff1ab2f1136948b36f0a9a197feb3a9` (`docs: how it was made, AI use; Claude in Authors`) |

Ficheiros: `switch/CMakeLists.txt`, `switch/build.sh`, `switch/core_switch.cpp` (seed + `nx_VidExt_GL_SwapBuffers`), `switch/patches/gliden64.patch`, `switch/patches/n64modernruntime.patch` (só `events.cpp` / claim), `switch/gliden64_rt64ex.cpp`, `switch/render_gliden64.cpp`, `switch/gliden64_sources.cmake`. Submodule GLideN64 **não** estava no clone shallow; o pin é o do `.gitmodules` (`gonetz/GLideN64`, sem SHA no tree). JFG continua no pin `41c7ba2`.

### CMake / flags (NRO)

`switch/build.sh`: `CMAKE_BUILD_TYPE=Release` no container `devkitpro/devkita64`. Sem `LTO` / `IPO` / `-flto` / `-O3` / `-ffast-math` em `switch/CMakeLists.txt` nem no script.

| Alvo | DK64 (`switch/CMakeLists.txt`) | JFG (`switch/CMakeLists.txt`) |
|---|---|---|
| Toolchain Release | `-O2` (Passo 2: `dkp-rule-overrides.cmake`) | igual |
| `RecompiledFuncs` | `-fno-strict-aliasing -falign-functions=16` + avisos C | igual (+ `-Wno-unused-function`) |
| `GLideN64` | `CRC32_ARMV8` + NEON (`3DMathNeon`, `gSPNeon`, `RSP_LoadMatrixNeon`), `__NEON_OPT`, `__VEC4_OPT`, `NDEBUG`, `-Wno-narrowing -fpermissive` | igual **e** `-march=armv8-a+crc` em `CRC32_ARMV8.cpp` (eles não põem) |
| Executável | `-fno-strict-aliasing -fms-extensions` | isso + `-Wall -Wextra` |
| Global | `-fno-omit-frame-pointer` (pior para perf; crash traces) | não |
| LTO / `-O3` | **ausente** | **ausente** (Passo 5 / 7) |

Confirma o plano: DK64 **também não** tem LTO/`-O3`/`-ffast-math` no NRO. Alinhado ao Passo 2 (goldenballoon público também não). Receita de LTO = `CheckIPOSupported` no Passo 7, não um patch deles.

### Seed vs `jfgnx_seed_gliden64_config` (`switch/core_switch.cpp` L531)

`dk64nx_seed_gliden64_config` em `/tmp/DK64Recomp-NX/switch/core_switch.cpp` L347–373:

| Chave | DK64 | JFG (seed actual) | Copiar? |
|---|---|---|---|
| `ThreadedVideo=0` | sim (medido pior a 1020 MHz CPU: Isles water, 16 intervalos 25–31 ms / 4 s) | já 0 | já feito |
| `txHiresEnable=0` | sim | já 0 | já feito |
| `EnableCopyDepthToRDRAM=0` | sim (default software depth no CPU) | já 0 | já feito |
| `VerticalSync=1` | sim | já 1 | já feito |
| `UseNativeResolutionFactor` | menu (default **3** no README) | menu (default **2**) | não mudar default; 3× só classificação GPU |
| `AspectRatio` | 3 se widescreen, senão 1 | 1 no boot; AR=3 em runtime | widescreen JFG já existe; não copiar gEX |
| `EnableCopyColorToRDRAM` | **não** no seed; em `nx_VidExt_GL_SwapBuffers` L266–281: se `nx::above_30()` põe `copy=0`, senão `2` (`ctDoubleBuffer`). Stall medido ~12 ms (20 ms → 7.3 ms/pass) | **sempre** `0` (`ctDisable`) | JFG já está sempre off. Não reactivar a 30 |
| `EnableCopyColorFromRDRAM` | não semeia | já `false` | já feito |
| `EnableCopyAuxiliaryToRDRAM` | não semeia (live default; harness `gl aux`) | **1** (sombras 8-bit a `m_scale=1`) | **não** desligar (Passo 1 / plano) |
| `EnableLegacyBlending` / `EnableHybridFilter` / `EnableInaccurateTextureCoordinates` / `EnableFragmentDepthWrite` | **não** semeia | 1 / 0 / 1 / 0 | JFG já mais agressivo |
| `EnableClipping` / `enableClipping` | harness `gl clip` escreve `config.generalEmulation.enableClipping`; seed não | mapa: `EnableClipping=1`, live `enableClipping=0` | Passo 6 (as duas grafias a 0). Não ligar |
| `BackgroundsMode` / dither / `txFilterIgnoreBG` | **não** semeia | desktop default (`bgMode=1`, quantize=1, RDRAM dither=3) | Passo 6 / Goemon (Passo 4), não daqui |
| `EnableLOD` / `bilinearMode` | seed a partir do menu NX | não | **não** (menu; 3-point muda imagem) |
| `ShowFPS` | `false` | overlay nosso | não |

Copy dinâmico a 60 **já está sempre off em JFG**. O único ganho que eles mediram nesse path (12 ms de `glReadPixels`) JFG já não paga, inclusive a Frame Rate 30.

### Patch GLideN64 (`switch/patches/gliden64.patch`)

16 hunks. Nenhum em `gDP.cpp` FullSync / `copyAux` / `removeAux`, nenhum em `ColorBufferToRDRAM.cpp` (`_prepareCopy`). **Passo 9 não tem equivalente DK64.**

| Hunk deles | Corta trabalho? | JFG |
|---|---|---|
| Combiner `saveShadersStorageIfChanged` | I/O no swap (~10 s), não o pass 1 | já (`core_switch.cpp` L424) |
| `FrameBuffer::interpCopy` + 2 FBO | custo **extra** no pass 2 | já; JFG ainda inicializa `m_interpFBO` no ctor |
| `atomicops.h` POSIX sob `__SWITCH__` | correctness | já |
| `GraphicsDrawer::_maxYKnown` | sim: salta `renderTriangles` CPU quando o main FB já tem `m_height >= VI.height` | já (`g_jfgnxSkipKnownMaxY=true`) |
| `RSP.cpp` `RT64EX_OnCommand` | custo extra (FNV) | já |
| `RSP_SegmentToPhysicalEx` | 512 MiB / unmask | já (F3D MoveWord, não F3DEX2) |
| `Textures.cpp` `while` no cap 8000 | drenar cap em runtime (`gl texcap`) | já o `while`; cap 8000 não-const. Sem accessors de mem/misses |
| `GBI.cpp` `RT64EX_Init` em F3DEX2 | gEX | **não copiar** (`JFGNX_InstallGexNoop` 1-Gfx) |
| Combiner uniform / scissor / `drawRect` / texrect / `gDPSetScissor` / `gSPMatrix` / `gSPVertex` | widescreen + interpolação F3DEX2 | **não copiar**. JFG: `gSPDMAMatrix` / `gSPDMAVertex` 10 B / `OnDmaOffsets` |
| `F3DEX2.cpp` segment unmask | RDRAM | JFG equivalente em `F3D.cpp` |

Interpolador (`switch/gliden64_rt64ex.cpp`): `save_state` (gSP/gDP/TMEM 4 KiB) **em todos** os DL (`render_gliden64.cpp` L253–254), mesmo com pass 2 recusado. `std::map` `previous_by_group` / `in_between` / `group_counts`. Restore OR-a o mesmo conjunto largo de `CHANGED_*` (JFG acrescenta `CHANGED_REJECT_BOX`). Constantes já iguais: corte 0.25 / 5000, `pass2_max_us=15000`, histerese 15/8, `predict_pass2`, replay de cull/branch. **Não** saltam save_state/CRC/FNV quando `!interpolating()` ou `hold_until` — Passo 8 continua nosso.

`interpCopy` por tick interpolado (os dois ports): `(0,true)` no begin pass 2; `(1,true)`+`(0,false)` no end; `(1,false)` no present in-between; `(0,false)` em `present_done`. **5 blits**, não ping-pong de 2. Passo 1: título ~4–5 blits/tick. Passo 11 **não** tem receita DK64 para reduzir saves. O present blit 2× (Passo 2) mantém-se.

### Gfx thread / VI (`switch/render_gliden64.cpp`)

Mesmo esqueleto que `switch/renderer/gliden64_context.cpp`: `send_dl` pass 1 sempre; pass 2 só se `interp_begin_second_pass`; `claim_screen_update` + present a meio; hold de front-buffer (`MAX_HELD_PRESENTS=3`); `get_display_framerate()=60`. `n64modernruntime.patch` `events.cpp`: claim + `enqueue(ScreenUpdate)` **depois** de `update_vi` — JFG já preserva isto.

Diferenças **não** copiar:

- `get_resolution_scale()` = `float(resolution_factor())` (2.0 / 3.0). JFG já devolve `1.0f`; a escala real é o seed. Passo 2: não mentir 1× nem tratar o factor como SSAA Fast3D.
- `sample_memory()` cada 1 s (`mallinfo`, `svcGetInfo`, tex counters) e `printf` cada 60 s no gfx thread — custo extra, não um corte.
- ImGui no mesmo contexto GL no swap: os dois já o fazem.
- Interpolação por gEX MATRIXGROUP / Bresenham `in_between_due`: JFG matching é `rt64_jfg_tag_matrix`. Plano: não copiar.

### Eles cortaram X / nós ainda fazemos Y

| Eles | Nós |
|---|---|
| Copy color off **só** acima de 30 (12 ms medidos) | Copy color **sempre** 0. Nada a portar |
| `ThreadedVideo=0`, depth copy 0, `_maxYKnown`, texcache 8000, NEON/CRC32, shader save no swap, hold/claim/enqueue VI | já |
| Seed **sem** LegacyBlend / hybrid off / inaccurate tex / fragment depth off | **já temos** no seed |
| Seed **sem** BG/dither/clipping nas chaves LoadConfig | ainda defaults desktop (`bgMode=1`, dither 1/3, `EnableClipping=1` no mapa) → Passo 6 depois do 4 |
| Sem skip de `save_state`/CRC/FNV quando pass 2 não corre | ainda pagamos no hub (p2=0, `over=0`, Passo 1) → **Passo 8** |
| Sem skip `copyAux`+`removeAux` no FullSync; `ColorBufferToRDRAM` sem early-return antes de `_prepareCopy` | ainda o path aux 1× create/destroy → **Passo 9** (sem hunk deles) |
| Sem `-O3` / LTO / fast-math | iguais → Passos 5 / 7 / 10; sem receita pública (Passo 2+3) |
| `interpCopy` 5 blits / `CHANGED_*` largo | iguais → Passo 11 só no título; **não** reduzir para 2 blits com o patch deles |

### Não aplicar

gEX / `RT64EX_Init` F3DEX2 / MATRIXGROUP / widen 4/3 / `get_resolution_scale=factor`. Menu `EnableLOD` / `bilinearMode` / `ShowFPS`. Reativar copy-to-RDRAM a Frame Rate 30. Desligar `EnableCopyAuxiliaryToRDRAM`. `-fno-omit-frame-pointer`. `sample_memory` 1 s. True 60, OC, Fast3D, saltar blit de present 2× (Passo 2). Assumir LTO no CMake deles.

### Para os passos seguintes

- **Passo 5:** `-O3` explícito. Nem DK64 nem goldenballoon o têm no CMake; toolchain = `-O2`.
- **Passo 6:** nada de chaves novas daqui. Manter `copyAux=1` e copy color 0. Clipping/BG/dither esperam o Passo 4.
- **Passo 7:** sem `-flto` no git DK64. Mesma ordem do Passo 2: `CheckIPOSupported`, abortar sem leftovers.
- **Passo 8:** **priorizar.** DK64 também corre `save_state` em todos os DL.
- **Passo 9:** sem equivalente no `gliden64.patch` deles. Instrumentar create/destroy aux no nosso patch.
- **Passo 11:** mesmo padrão de 5 blits; não copiar um ping-pong de 2. Restaurar `CHANGED_*` é o mesmo risco. Só título (p2 ≠ 0).

## Passo 4 — 2ship flags + chaves Goemon vs Config_LoadConfig (só leitura)

Data: 2026-12-09. Nenhum ficheiro de código deste repo foi alterado. Clones fora do workspace. A secção do Passo 3 foi lida; clipping/BG/dither do Passo 1 (`bgMode=1`, `enableDitheringQuantization=1`, `rdramImageDitheringMode=3`, `enableClipping=0` / `EnableClipping=1`) são o estado live a mapear.

### O que foi lido

| Origem | Path local | Ref |
|---|---|---|
| `YoshiCrystal9/2ship2harkinian-Switch` `develop` | `/tmp/2ship2harkinian-Switch` | `06b5e29f0265975e029942287a0b2a0f03d9b5bf` (`Merge remote-tracking branch 'upstream-og/develop' into develop`) |
| `YoshiCrystal9/libultraship` branch `main-nx` (submodule de 2ship) | `/tmp/libultraship-nx` | `9d2dec411f53a562d2732097133abf907f67b4b5` (`switch sdl3 support untested`) |
| Goemon local | `/home/gui/Programação/goemon64recomp-nx-clone/goemon64recomp-nx/switch/core_switch.cpp` L534–576 | `goemon64nx_seed_gliden64_config` |
| Este repo | `lib/GLideN64/src/mupenplus/Config_mupenplus.cpp` L149–247 (`Config_SetDefault`) e L526–553 (`Config_LoadConfig`); `switch/core_switch.cpp` `nx_ConfigGetParam*` + `jfgnx_seed_gliden64_config` | pin GLideN64 `41c7ba2` |

2ship: `CMakeLists.txt` L115–129 (flags globais por `CMAKE_SYSTEM_NAME`), `mm/CMakeLists.txt` L191–193 (IPO) e L381–407 (avisos Switch, sem `-O3` extra). libultraship: `CMakeLists.txt` L98–116 inclui `cmake/dependencies/switch.cmake` (SDL3/deps, **sem** flags de optimização); `src/CMakeLists.txt` L316–329 só avisos GNU/Clang. Goemon `switch/CMakeLists.txt`: zero `-O3` / `-ffast-math` / LTO (igual a JFG e DK64).

### 2ship — compilador (o que traduzir)

`CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch"` em `/tmp/2ship2harkinian-Switch/CMakeLists.txt` L115–119:

```
CMAKE_C_FLAGS_DEBUG    = -g -ffast-math -DDEBUG
CMAKE_CXX_FLAGS_DEBUG  = -g -ffast-math -DDEBUG
CMAKE_C_FLAGS_RELEASE  = -O3 -ffast-math -DNDEBUG
CMAKE_CXX_FLAGS_RELEASE= -O3 -ffast-math -DNDEBUG
```

Linux/desktop no mesmo ficheiro: Release = `-O2 -DNDEBUG` (L127–129). O toolchain dkp (Passo 2) é `-g -O2 -DNDEBUG`; 2ship **substitui** o Release inteiro no Switch. Isto aplica-se a **todo** o grafo (jogo + libultraship), não a um target isolado. libultraship `main-nx` **não** acrescenta `-O3` / `-ffast-math` / `-flto` — herda estas flags do projecto pai.

LTO: `INTERPROCEDURAL_OPTIMIZATION_RELEASE "TRUE"` só no ramo `Windows` de `mm/CMakeLists.txt` L187–193. Ramo `NintendoSwitch` (L381) não tem IPO/`-flto`. Zero `LTO` / `CheckIPOSupported` / `-flto` em 2ship e em libultraship. **Não há receita LTO Switch neste git.** Passo 7 continua a ser `CheckIPOSupported` neste repo (Passos 2–3), não um copy de 2ship.

| Padrão 2ship | Aqui | Aplicar? |
|---|---|---|
| `-O3` Release no target Switch (substitui `-O2` do toolchain) | `switch/CMakeLists.txt`: RecompiledFuncs / GLideN64 / NRO sem `-O3` | **Passo 5:** `target_compile_options(... PRIVATE $<$<CONFIG:Release>:-O3>)` nos três. Não copiar o `set(CMAKE_*_FLAGS_RELEASE ...)` global (apaga `-g` do dkp e pega em deps) |
| `-ffast-math` **global** (Release **e** Debug, jogo + LUS) | RecompiledFuncs = MIPS recomp (IEEE/overflow) | **Não** no NRO nem em RecompiledFuncs. **Passo 10:** só `GLideN64` |
| LTO Windows IPO | sem LTO no NRO; GLideN64 `USE_IPO` não corre no `add_library` estático | **Não** copiar o `set_target_properties` Windows. Passo 7 = `CheckIPOSupported` |
| Avisos `-Wall -Wextra -Wno-error` no exe Switch | já `-Wall -Wextra` no NRO | irrelevante para FPS |

### 2ship — custo por baixo (não copiar o menu)

Ship/Fast3D, não GLideN64. Traduzir custo, não CVars nem ImGui.

| CVar / código | Custo | JFG |
|---|---|---|
| `gInternalResolution` default 1.0 (`interpreter.cpp` L4821); slider 0.5–2.0 (`BenMenu.cpp` L578–601) | `internal_mul ≠ 1` ⇒ `mRendersToFb` + FBO de cena + blit para a janela (`StartFrame` L4934–4951; `gfx_opengl.cpp` `glBlitFramebuffer`) | Escala real = seed `UseNativeResolutionFactor` 2 = 640×480 → blit 1280×720. Passo 2: **não** saltar esse blit. **Não** tratar o factor como SSAA Fast3D |
| `gMSAAValue` default 1 (`BenMenu.cpp` L602–615, só Switch/Wii U) | MSAA > 1 ⇒ segundo FBO + `ResolveMSAAColorBuffer` (`glBlitFramebuffer`) mesmo a 1× | GLideN64 `MultiSampling` default 0. **Não** ligar MSAA |
| `gSwitchPerfMode` / `SwitchPerformanceProfiles.h` | **só CPU clock** (`ApplyOverclock` → `clkrstSetClockRate`; 1785…714 MHz). Default STOCK 1020 MHz | **Não** copiar. Plano: OC fora de âmbito. JFG já tem Clock Profile 1 no README |
| `gInterpolationFPS` default 20 | interpolação Fast3D | **Não** copiar; interpolador JFG já existe |

Se `internal_mul == 1` e MSAA == 1, Fast3D desenha no drawable (`mRendersToFb = false`) — o “720p nativo sem blit” do marketing goldenballoon. JFG a 2× **não** está nesse caso.

### Goemon — tabela chave seed → `ConfigGetParam`

Ordem neste port: seed em `create_window` **antes** de `PluginStartup` (`switch/main.cpp` L228); `Config_SetDefault` é `only_if_absent` (`set_param(..., true)`); seed **outra vez** depois de `PluginStartup` porque um mismatch de `configVersion` faz `ConfigDeleteSection("Video-GLideN64")` (`MupenPlusAPIImpl.cpp` L104–110). `Config_LoadConfig` corre no `RomOpen`. Chave em falta: `nx_ConfigGetParamInt/Bool` devolve **0** (`switch/core_switch.cpp` L133–150). `GLideN64.custom.ini` está desligado (`nx_ConfigExternalOpen` → `M64ERR_FILES`).

`Config_SetDefault` e `Config_LoadConfig` **não usam o mesmo spelling em todos os campos.** Só o GetParam conta para `config.*` live.

| Seed Goemon (`goemon64nx_seed_gliden64_config`) | `ConfigSetDefault` | `Config_LoadConfig` `ConfigGetParam*` | Coincide? | Live se copiarmos o spelling Goemon | JFG hoje | Passo 6 |
|---|---|---|---|---|---|---|
| `BackgroundsMode=0` | `BackgroundsMode` L191 | `BackgroundsMode` L549 → `bgMode` | **sim** | `bgMode=0` (OnePiece) | default desktop `bgMode=1` (stripped) | **sim, `BackgroundsMode=0`** |
| `RDRAMImageDitheringMode=0` | `RDRAMImageDitheringMode` L156 | `RDRAMImageDitheringMode` L529 | **sim** | dither RDRAM off | default `3` (blue noise) | **sim, `=0`** |
| `txFilterIgnoreBG=true` | `txFilterIgnoreBG` L246 | `txFilterIgnoreBG` L578 | **sim** | ignora BG no texfilter | default `0` | **sim, `true`** |
| **`EnableDitheringQuantization=false`** | **`DitheringQuantization`** L154 | **`DitheringQuantization`** L528 | **não** | **no-op.** SetDefault escreve `DitheringQuantization=1`; GetParam não vê a chave Goemon | `enableDitheringQuantization=1` (Passo 1) | **`DitheringQuantization=0`**, **nunca** `EnableDitheringQuantization` |
| `EnableDitheringPattern=false` | `EnableDitheringPattern` L150 | `EnableDitheringPattern` L526 | sim | 0 | default já 0 (`Config.cpp` L48) | opcional (já 0) |
| `EnableHiresNoiseDithering=false` | `EnableHiresNoiseDithering` L152 | `EnableHiresNoiseDithering` L527 | sim | 0 | default já 0 | opcional (já 0) |
| *(Goemon não semeia clipping)* | `EnableClipping` L164 | **`enableClipping`** L534 | **não** (SetDefault ≠ GetParam) | — | mapa `EnableClipping=1`, live `enableClipping=0` (ausente → 0) | **as duas grafias a 0.** Não ligar. Se um fix upstream passar o GetParam a `EnableClipping`, o seed `EnableClipping=0` impede o path `renderAndDrawTriangles` |
| `EnableCopyAuxiliaryToRDRAM=false` | `EnableCopyAuxiliaryToRDRAM` L199 | `EnableCopyAuxiliaryToRDRAM` L553 | sim | `copyAuxToRDRAM=0` | **já 1** (sombras 8-bit a `m_scale=1`) | **não.** Manter `true` |
| `EnableCopyColorToRDRAM=0` | mesma | L554 | sim | `ctDisable` | já 0 | já feito |
| `EnableCopyDepthToRDRAM=0` | mesma | L555 | sim | off | já 0 | já feito |
| `ThreadedVideo=false` | mesma | L510 | sim | 0 | já 0 | já feito |
| `txHiresEnable=false` | mesma | L580 | sim | 0 | já 0 | já feito |
| `EnableLegacyBlending=true` | mesma | L536 | sim | 1 | já 1 | já feito |
| `EnableHybridFilter=false` | mesma | L537 | sim | 0 | já 0 | já feito |
| `EnableInaccurateTextureCoordinates=true` | mesma | L538 | sim | 1 | já 1 | já feito |
| `EnableFragmentDepthWrite=false` | mesma | L539 | sim | 0 | já 0 | já feito |
| `UseNativeResolutionFactor` / `VerticalSync` / `AspectRatio` | mesmas | L509 / L517 / L519 | sim | — | já | não mudar AR/widescreen Goemon (force 16:9). JFG semeia AR=1 no boot |

Defaults desktop que o Passo 1 mediu (`Config.cpp` `resetToDefaults`): `enableDitheringQuantization=1`, `rdramImageDitheringMode=bdmBlueNoise` (3), `bgMode=bgStripped` (1), `enableClipping=1` no struct — mas o GetParam lê `enableClipping`, chave que SetDefault **nunca cria**, daí live 0.

### Chaves confirmadas para o Passo 6

Só estas (LoadConfig lê-as de facto):

```
BackgroundsMode=0
DitheringQuantization=0
RDRAMImageDitheringMode=0
txFilterIgnoreBG=true
EnableClipping=0
enableClipping=0
```

Não escrever `EnableDitheringQuantization` (chave morta no Goemon). Não `EnableCopyAuxiliaryToRDRAM=false`. Não `bilinearMode` 3-point. Não `EnableDitheringPattern` / `EnableHiresNoiseDithering` a menos que se queira ser explícito — o default já é 0 e as chaves coincidem.

Log `config efectiva` esperado depois do Passo 6 (comparar com o bloco do Passo 1): `bgMode=0`, `enableDitheringQuantization=0`, `rdramImageDitheringMode=0`, `enableClipping=0`, `EnableClipping=0`, `copyAuxToRDRAM=1` inalterado.

### Não aplicar

Menu 2ship (resolução interna, MSAA, `gSwitchPerfMode`, interpolation FPS). Fast3D / blit MSAA / `internal_mul` como SSAA. OC CPU dos perf profiles. `-ffast-math` no NRO ou em RecompiledFuncs. `set(CMAKE_C_FLAGS_RELEASE ...)` global. IPO Windows de `mm/CMakeLists.txt`. gEX / widen 4/3 Goemon. Desligar aux copy. Copiar o spelling morto `EnableDitheringQuantization`. Ligar clipping.

### Para os passos seguintes

- **Passo 5:** `-O3` Release nos três targets. 2ship é a única receita pública `-O3` no Switch deste conjunto (goldenballoon/DK64/Goemon = toolchain `-O2`). Não copiar o override global das `CMAKE_*_FLAGS_RELEASE`.
- **Passo 6:** usar **só** a lista “Chaves confirmadas” acima. Goemon `EnableDitheringQuantization` **não** mexe em `config.generalEmulation.enableDitheringQuantization`.
- **Passo 7:** 2ship **não** tem LTO no target Switch. Sem receita para copiar. `CheckIPOSupported` como nos Passos 2–3; abortar sem leftovers se o link Docker falhar.
- **Passo 10:** `-ffast-math` só em GLideN64. 2ship põe-no no jogo inteiro; RecompiledFuncs não pode seguir isso.

## Passo 5 — CMake `-O3` explícito (sem LTO, sem fast-math)

Data: 2026-12-09. Só [`switch/CMakeLists.txt`](switch/CMakeLists.txt). [`scripts/build-nro.sh`](scripts/build-nro.sh) confirmado Release (`CMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE:-Release}"`); **não** editado. Sem seed, interpolador, patches, `-ffast-math`, IPO/`-flto`.

### O que foi alterado

`target_compile_options(... PRIVATE $<$<CONFIG:Release>:-O3>)` nos três alvos do plano:

| Target | Sítio | Outros alvos |
|---|---|---|
| `RecompiledFuncs` | depois de `${RECOMP_C_FLAGS}` | — |
| `GLideN64` | depois de `-Wno-narrowing` / `-fpermissive` | `CRC32_ARMV8.cpp` mantém `-march=armv8-a+crc` |
| `jetforcegemini-nx` | depois de avisos / `${SDL2_CFLAGS_OTHER}` | — |

Não se substituiu `CMAKE_C_FLAGS_RELEASE` / `CMAKE_CXX_FLAGS_RELEASE` (Passo 4: isso apaga `-g` do dkp e pega em deps). Cache Docker continua:

```
CMAKE_BUILD_TYPE=Release
CMAKE_C_FLAGS_RELEASE=-g -O2 -DNDEBUG
CMAKE_CXX_FLAGS_RELEASE=-g -O2 -DNDEBUG
```

GCC: último `-O` ganha. Comando real = toolchain `-g -O2 -DNDEBUG` **depois** `-O3`.

### Flags confirmadas (Docker `compile_commands.json` + `ninja -t commands`)

| Target | TUs | `-O2` (toolchain) | `-O3` último | `-ffast-math` | `-flto` |
|---|---|---|---|---|---|
| `RecompiledFuncs` | 57 | sim | **sim** | 0 | 0 |
| `GLideN64` | 117 | sim | **sim** | 0 | 0 |
| `jetforcegemini-nx` | 78 | sim | **sim** | 0 | 0 |
| `jetforcegemini_hello` | 1 | sim | **não** (fica `-O2`) | 0 | 0 |
| `imgui` / `librecomp` / `ultramodern` | — | sim | **não** | 0 | 0 |

Amostras (`ninja -t commands`):

- `RecompiledFuncs` `funcs_0.c`: `... -g -O2 -DNDEBUG ... -O3 -c .../funcs_0.c`
- `GLideN64` `Combiner.cpp`: `... -g -O2 -DNDEBUG ... -fpermissive -O3 -c .../Combiner.cpp`
- NRO `main.cpp`: `... -g -O2 -DNDEBUG ... -O3 -c .../main.cpp`
- hello `hello.c`: `... -g -O2 -DNDEBUG ...` (sem `-O3`)

`ninja -t commands RecompiledFuncs GLideN64 jetforcegemini-nx | grep -cE 'ffast-math|-flto'` → **0**.

NRO Release relinkado: `build/switch/switch/jetforcegemini-nx.nro` (15136965 bytes, 2026-12-09 17:25), staged em `sdmc-staging/switch/jetforcegemini-nx/`. Link OK; RecompiledFuncs **não** partiu com `-O3`.

### p1/p2 vs Passo 1

Hardware **não** foi corrido neste passo (sem sessão docked). Não inventar overlay. Baseline a usar até haver log `-O3`:

| Cena (Passo 1, FR60, 2×, docked) | ticks/s | p1 µs | p2 µs |
|---|---|---|---|
| Título (0) | 19–30 | 200–3300 | 150–1000 (pass 2 corre) |
| Hub (27) | 35–48 | **1480–2080** | **0** (`over=0`) |

Comparar o NRO `-O3` à mesma cena 2× / FR60. Overlay e jitter devem ficar iguais. FR30 continua em falta (Passo 1); se se medir, acrescentar linha **nesta** secção, não reescrever a tabela do Passo 1.

### Não aplicar

`-ffast-math` (Passo 10, só `GLideN64`). LTO/IPO (Passo 7, `CheckIPOSupported`). `set(CMAKE_*_FLAGS_RELEASE ...)` global. `-O3` em hello, imgui, N64MR. Menu, True 60, seed, interpolador.

### Para os passos seguintes

- **Passo 6:** CMake inalterado. Seed nas chaves do Passo 4.
- **Passo 7:** `-O3` já está nos três alvos. Ligar IPO Release com `CheckIPOSupported` em `GLideN64` + NRO (+ RecompiledFuncs se o link aguentar). Sem receita pública (Passos 2–4). Se o link Docker falhar, abortar sem leftovers. Comparar p1 ao Passo 1 (e a esta secção se já houver hardware `-O3`).
- **Passo 10:** só depois do 5 **e** do 7 verdes; `-ffast-math` **só** em `GLideN64`.

## Passo 6 — Seed GLideN64 nas chaves que o LoadConfig lê (sem menu)

Data: 2026-12-09. Só [`switch/core_switch.cpp`](switch/core_switch.cpp) `jfgnx_seed_gliden64_config`. Sem menu, `nx_settings`, bilinear 3-point, `EnableCopyAuxiliaryToRDRAM=false`, spelling morto `EnableDitheringQuantization`. CMake / interpolador / patches intocados.

Chaves = lista “Chaves confirmadas” do Passo 4 (`Config_LoadConfig` `ConfigGetParam*`, pin `41c7ba2`).

### O que foi alterado

Depois do bloco LegacyBlend / hybrid / inaccurate tex / fragment depth, o seed passa a escrever (sempre, `only_if_absent=false`, nas duas chamadas: `main.cpp` pré-`PluginStartup` e `gliden64_context.cpp` pós-startup):

| Chave | Valor | LoadConfig → `config.*` |
|---|---|---|
| `BackgroundsMode` | 0 | `graphics2D.bgMode` = OnePiece |
| `DitheringQuantization` | 0 | `generalEmulation.enableDitheringQuantization` |
| `RDRAMImageDitheringMode` | 0 | `generalEmulation.rdramImageDitheringMode` (off, não blue-noise) |
| `txFilterIgnoreBG` | true | `textureFilter.txFilterIgnoreBG` |
| `EnableClipping` | 0 | mapa SetDefault; **não** é o GetParam actual |
| `enableClipping` | 0 | `generalEmulation.enableClipping` (GetParam L534) |

`EnableCopyAuxiliaryToRDRAM` continua `true` (`copyAuxToRDRAM=1`, sombras 8-bit a `m_scale=1`).

A linha `GLideN64 seed [JET FORCE GEMINI]` agora inclui `BG` / `DitherQ` / `RdramDither` / `txIgnoreBG` / as duas grafias de clipping. O formato do log `config efectiva=` (Passo 1, [`switch/gliden64_rt64ex.cpp`](switch/gliden64_rt64ex.cpp)) **não** mudou — o próximo hardware compara o mesmo bloco.

### `config efectiva` esperado (vs Passo 1)

Passo 1 (live, docked 2×):

```
config efectiva=enableClipping=0 EnableClipping=1 copyAuxToRDRAM=1 copyToRDRAM=0
bgMode=1 enableDitheringQuantization=1 rdramImageDitheringMode=3 nativeResFactor=2 threadedVideo=0
```

Depois deste seed (LoadConfig + mapa), o mesmo log tem de ser:

```
config efectiva=enableClipping=0 EnableClipping=0 copyAuxToRDRAM=1 copyToRDRAM=0
bgMode=0 enableDitheringQuantization=0 rdramImageDitheringMode=0 nativeResFactor=2 threadedVideo=0
```

| Campo | Passo 1 | Passo 6 |
|---|---|---|
| `enableClipping` (live GetParam) | 0 (chave ausente → 0) | 0 (chave semeada) |
| `EnableClipping` (mapa) | 1 (SetDefault) | **0** |
| `copyAuxToRDRAM` | 1 | **1** (inalterado) |
| `bgMode` | 1 stripped | **0** OnePiece |
| `enableDitheringQuantization` | 1 | **0** |
| `rdramImageDitheringMode` | 3 blue noise | **0** off |
| `txFilterIgnoreBG` (só no seed log) | default 0 | **1** |

`enableClipping` live já era 0; o seed das **duas** grafias impede um fix upstream de GetParam (`enableClipping` → `EnableClipping`) de reactivar `renderAndDrawTriangles` (~986 `GraphicsDrawer.cpp`).

### p1/p2 vs Passo 1

Hardware **não** foi corrido neste passo (igual ao Passo 5). Não inventar overlay nem screenshots. Baseline a usar até haver log com este seed:

| Cena (Passo 1, FR60, 2×, docked) | ticks/s | p1 µs | p2 µs |
|---|---|---|---|
| Título (0) | 19–30 | 200–3300 | 150–1000 (pass 2 corre) |
| Hub (27) | 35–48 | **1480–2080** | **0** (`over=0`) |

No hardware: conferir o bloco `config efectiva` acima; seed line com `CopyAuxToRDRAM=1`, `BG=0 DitherQ=0 RdramDither=0 txIgnoreBG=1 EnableClipping=0 enableClipping=0`; `p1` na mesma cena; HUD/título (risco visual dither/BG 2D). Sombras 8-bit inalteradas.

### Não aplicar

`EnableDitheringQuantization` (Passo 4: no-op). `EnableCopyAuxiliaryToRDRAM=false`. `bilinearMode` 3-point. `EnableDitheringPattern` / `EnableHiresNoiseDithering` (já 0). Menu / `nx_settings`. Ligar clipping.

### Para os passos seguintes

- **Passo 7:** CMake; seed já fechado. Comparar p1 ao Passo 1 (e a esta secção se já houver hardware com o seed).
- **Passo 8 / 9:** `copyAux=1` mantém-se. Passo 9 continua a ser FullSync aux sem destroy/recreate, **não** desligar o seed.
- **Passo 11:** título ainda é a cena com p2 ≠ 0 no baseline; este seed não muda o interpolador.

## Passo 7 — LTO/IPO no plugin + NRO

Data: 2026-12-09. Só [`switch/CMakeLists.txt`](switch/CMakeLists.txt). [`scripts/build-nro.sh`](scripts/build-nro.sh) **não** editado. Sem `-ffast-math`, seed, interpolador, patches.

`CheckIPOSupported` (C CXX) no Docker `devkitA64` **YES**. Não há receita pública `-flto` Switch (Passos 2–4); GLideN64 upstream `USE_IPO` não corre neste `add_library(GLideN64 STATIC)`.

### O que foi alterado

Depois de `jfgnx_nro(jetforcegemini-nx …)`:

- `include(CheckIPOSupported)` + `check_ipo_supported(LANGUAGES C CXX)`
- Se suportado: `INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE` **e** `INTERPROCEDURAL_OPTIMIZATION TRUE` quando `CMAKE_BUILD_TYPE=Release` em `RecompiledFuncs`, `GLideN64`, `jetforcegemini-nx`
- `target_link_options(jetforcegemini-nx PRIVATE $<$<CONFIG:Release>:-O3>)` — o codegen LTO usa o `-O` da linha de **link** (toolchain Release continua `-g -O2`)

Não se ligou IPO em `imgui`, N64MR (`librecomp` / `ultramodern`), `jetforcegemini_hello`. Não se usou `CMAKE_INTERPROCEDURAL_OPTIMIZATION` global.

### Flags confirmadas (Docker `compile_commands.json` + `ninja -t commands`)

Configure: `-- JetForceGeminiNX: IPO/LTO supported — enabling Release on GLideN64, RecompiledFuncs, jetforcegemini-nx`.

CMake GNU neste SDK põe `-flto=auto -fno-fat-lto-objects` (não só `-flto`). `gcc-ar` / `gcc-ranlib` já estavam no cache.

| Target | TUs | `-O3` último | `-flto=auto` | `-ffast-math` |
|---|---|---|---|---|
| `RecompiledFuncs` | 57 | sim | **57/57** | 0 |
| `GLideN64` | 117 | sim | **117/117** | 0 |
| `jetforcegemini-nx` | 78 | sim | **78/78** | 0 |
| `imgui` / `librecomp` / `ultramodern` / hello | — | não (hello/deps) | **0** | 0 |

Link `jetforcegemini-nx.elf`: `-O2` (toolchain) `-flto=auto -fno-fat-lto-objects` … `-O3` (nosso `target_link_options`). RecompiledFuncs **entrou** no LTO; o link aguentou.

### Tempo de link / artefacto

Rebuild Release Docker (256 passos, os três alvos recompilados com LTO): **56.3 s** wall. Do `.ninja_log`:

| Passo | Tempo |
|---|---|
| `jetforcegemini-nx.elf` (LTO link) | **32.5 s** |
| `libGLideN64.a` (`gcc-ar`) | 4.7 s |
| `libRecompiledFuncs.a` | 0.4 s |
| `elf2nro` | 1.8 s |

NRO: `build/switch/switch/jetforcegemini-nx.nro` (15349957 bytes, 2026-12-09 17:36), staged em `sdmc-staging/switch/jetforcegemini-nx/`. Passo 5 era 15136965 bytes.

Aviso LTO (não era visível sem IPO; **não** patchado neste passo): `InitiateGFX` ODR — `m64p_plugin.h` declara `int`, `CommonPluginAPI.cpp` define `BOOL` (`unsigned int` em `winlnxdefs.h`). Mesmo tamanho no AArch64; não é o path de `ProcessDList`.

### p1/p2 vs Passo 5

Hardware **não** foi corrido neste passo (igual aos Passos 5 e 6). Não inventar overlay. Baseline até haver log LTO:

| Cena (Passo 1, FR60, 2×, docked) | ticks/s | p1 µs | p2 µs |
|---|---|---|---|
| Título (0) | 19–30 | 200–3300 | 150–1000 (pass 2 corre) |
| Hub (27) | 35–48 | **1480–2080** | **0** (`over=0`) |

Comparar este NRO à mesma cena 2× / FR60. Overlay e jitter devem ficar iguais. Se o LTO partir geometria/recomp, revert = o bloco IPO no CMake.

### Não aplicar

`-ffast-math` (Passo 10, só `GLideN64`). IPO em imgui/N64MR/hello. `set(CMAKE_INTERPROCEDURAL_OPTIMIZATION …)` global. Copiar IPO Windows do 2ship. Receita goldenballoon (não está no git). Hunk ODR `InitiateGFX` (fora de âmbito; não sujar o submodule).

### Para os passos seguintes

- **Passo 8:** interpolador; CMake LTO já fechado.
- **Passo 10:** só depois do 5 **e** deste passo verdes; `-ffast-math` **só** em `GLideN64` (o plugin já compila com `-flto=auto`).
- **Passo 11:** título continua a ser a cena com p2 ≠ 0 no baseline.

## Passo 8 — Interpolador: zero trabalho de pass 2 quando o pass 2 não corre

Data: 2026-12-09. Só [`switch/gliden64_rt64ex.cpp`](switch/gliden64_rt64ex.cpp) e [`switch/renderer/gliden64_context.cpp`](switch/renderer/gliden64_context.cpp). Sem patch GBI, gEX, `jfg_frame_rate.cpp`, CMake, seed, menu, True 60. Tags `rt64_jfg_tag_matrix` / `rt64_jfg_tag_bone_buffer` e o no-op 0x64 1-Gfx **intocados**.

### O que foi alterado

`send_dl` passa a snapshot de `nx::interpolating()` **uma vez** por DL e usa-o em `jfgnx_interp_frame_begin(wanted)` e `jfgnx_interp_begin_second_pass(..., wanted)` (o gate de pass 2 não muda).

Dois flags conhecidos **antes** do pass 1, alinhados ao que `jfgnx_interp_begin_second_pass` já recusaria sem esperar por camera-cut / orçamento:

| Flag | Quando | O que salta |
|---|---|---|
| `collect_maps` | `wanted` (Frame Rate 60) | Se falso (FR30): `save_state`, CRC, FNV, `previous_by_id` / `matrices_*` / `id_counts`, `OnDmaMatrix` collect, lookup de ossos em `OnDmaOffsets` |
| `pass2_work` | `wanted` e `!hold_until` e `!matrices_previous.empty()` e MSAA=0 | Se falso: cópia `gSP`/`gDP`/TMEM 4 KiB, `CRC_Calculate` por `gSPDMAVertex`, FNV por Gfx, `first_pass_decisions`. Maps **mantêm-se** (hold / primeiro DL sem twin) |

Camera-cut (`jumped`) e `over` (15 ms) só existem **depois** do pass 1 — nesses DLs o CPU de save/CRC/FNV ainda corre e o pass 2 cai no gate de sempre. Safety net: se o gate aceitasse com `pass2_work==0`, recusa e loga uma vez (`RT64EX skip pass 2: save_state/CRC omitted`) em vez de `restore_state` em estado não gravado.

`g_dlCommandCount` / runaway / `cmds=` do heartbeat **não** saltam. Hold de front-buffer, `jfgnx_claim_screen_update`, enqueue VI: intocados.

### NRO

Incremental Docker Release (LTO já do Passo 7): `gliden64_rt64ex.o` + `gliden64_context.o` + relink. NRO: `build/switch/switch/jetforcegemini-nx.nro` (15349957 bytes, 2026-12-09 14:41), staged em `sdmc-staging/switch/jetforcegemini-nx/`. Aviso ODR `InitiateGFX` igual ao Passo 7; não patchado.

### p1/p2 vs Passo 1

Hardware **não** foi corrido neste passo (igual aos 5–7). Não inventar overlay. Baseline até haver log com este skip:

| Cena (Passo 1, FR60, 2×, docked) | ticks/s | p1 µs | p2 µs | Efeito esperado deste passo |
|---|---|---|---|---|
| Título (0) | 19–30 | 200–3300 | 150–1000 (pass 2 corre) | **Sem skip** no caminho que já interpolava; overlay `p2` / jitter iguais |
| Hub (27) | 35–48 | **1480–2080** | **0** (`over=0`) | save/CRC/FNV só se o gate *ainda pudesse* aceitar (não é budget). Se for camera-cut, o pass 1 ainda paga hashes. Se for `hold_until` / twins vazios, `p1` desce um pouco, `p2` continua 0 |
| Frame Rate 30 | **não medido** no Passo 1 | — | 0 | Skip completo (maps+save+CRC+FNV). `p1` deve descer; ticks ~30 |

No hardware: FR30 (p1 desce, p2=0); FR60 título (imagem/jitter, `p2` não piora); hub 27 (p2=0, `p1` igual ou um pouco melhor).

### Não aplicar

True 60 / `jfg_frame_rate.cpp`. Menu. gEX MATRIXGROUP. Saltar tags host. Saltar hashes no título que já interpola. `std::map` → denso (Passo 12, só se um heartbeat apontar CPU em `frame_begin`). Menos `CHANGED_*` / `interpCopy` (Passo 11, só título). Aux FullSync (Passo 9). Fast-math (Passo 10).

### Para os passos seguintes

- **Passo 9:** interpolador fechado para este corte. `copyAux=1` mantém-se (Passo 6).
- **Passo 11:** título continua a ser a cena com p2 ≠ 0; este skip **não** corre lá quando o gate aceita. Não usar o hub (p2 já 0).
- **Passo 12:** o baseline ainda não aponta CPU do interpolador vs GPU. Depois deste skip, só se o heartbeat FR60 no título mostrar tempo em `frame_begin`/maps. O hub FR30 deixa de reconstruir `previous_by_id`.

## Passo 9 — Patch GLideN64: FullSync aux sem destroy/recreate

Data: 2026-12-09. Hunks novos em [`switch/patches/gliden64.patch`](switch/patches/gliden64.patch) (`gDP.cpp`, `FrameBuffer.cpp`, `ColorBufferToRDRAM.cpp`). Heartbeat/contadores em [`switch/gliden64_rt64ex.cpp`](switch/gliden64_rt64ex.cpp) e [`switch/renderer/gliden64_context.cpp`](switch/renderer/gliden64_context.cpp). **Não** seed `EnableCopyAuxiliaryToRDRAM`. **Não** widescreen / CI-BG Goemon. **Não** CMake, interpolador, menu, True 60.

Passo 3: o `gliden64.patch` DK64 **não** tem equivalente (nem FullSync, nem `_prepareCopy`).

### Hipótese aplicada

Com `copyAuxToRDRAM=1` (sombras 8-bit a `m_scale=1`, Passo 1/6 — manter) e `copyToRDRAM=0` (`ctDisable`):

1. `gDPFullSync` chamava `copyAux()` + `removeAux()`.
2. `ColorBufferToRDRAM::copyToRDRAM` fazia `_prepareCopy` (bind/blit de driver) **antes** do early-return `ctDisable && fbInfoDisabled`.
3. `removeAux` destruía os FBO 1×; o próximo SETCIMG recriava-os.
4. O mesmo destroy existia em `FrameBufferList::saveBuffer` ao sair de um CI auxiliar (`copyToRDRAM` + `removeBuffer`) — sem este skip, FullSync sozinho **não** deixava os aux vivos.

### O que foi alterado

Gate único: `copyToRDRAM == ctDisable && fbInfoDisabled != 0` (`copyToRdramIsNoOp` em `FrameBuffer.cpp`). MUPENPLUSAPI default `fbInfoDisabled=1`; o seed **não** toca `DisableFBInfo`.

| Sítio | Antes | Depois |
|---|---|---|
| `gDPFullSync` | `copyAux`+`removeAux` sempre se `copyAuxToRDRAM` | só se o copy **não** for no-op |
| `FrameBufferList::saveBuffer` | ao deixar um aux: copy + `removeBuffer` | idem, só se o copy não for no-op |
| `ColorBufferToRDRAM::copyToRDRAM` | `_prepareCopy` depois early-return | early-return **antes** de `_prepareCopy` |
| `FrameBuffer::init` / `~FrameBuffer` | — | `jfgnx_aux_creates` / `jfgnx_aux_destroys` (aux; dtor ignora `m_scale==0`) |
| heartbeat 2 s | `blits+=` | `auxc+=` / `auxd+=` (delta da janela) |
| `config efectiva=` | sem FBInfo | `fbInfoDisabled=%u` **no fim** (campos anteriores iguais ao Passo 6) |

`EnableCopyAuxiliaryToRDRAM` continua `true` (escala 1× das sombras).

### NRO

Incremental Docker Release (LTO do Passo 7): `ColorBufferToRDRAM.o` + `gDP.o` + `FrameBuffer.o` + `gliden64_rt64ex.o` + `gliden64_context.o` + relink. NRO: `build/switch/switch/jetforcegemini-nx.nro` (15354053 bytes, 2026-12-09 14:46), staged em `sdmc-staging/switch/jetforcegemini-nx/`. Aviso ODR `InitiateGFX` igual aos Passos 7–8; não patchado. `git apply --reverse --check` do patch **OK** (já aplicado no submodule; **não** commitar o working tree de `lib/GLideN64`).

### p1/p2 / auxc / auxd vs Passo 1

Hardware **não** foi corrido neste passo (igual aos 5–8). Não inventar overlay nem screenshots. Baseline até haver log com `auxc+=`/`auxd+=`:

| Cena (Passo 1, FR60, 2×, docked) | ticks/s | p1 µs | p2 µs | Efeito esperado deste passo |
|---|---|---|---|---|
| Título (0) | 19–30 | 200–3300 | 150–1000 | pouco aux; `auxc+/auxd+` baixos |
| Hub (27) | 35–48 | **1480–2080** | **0** | cena com sombras: `auxc+=`/`auxd+=` ~**0** em steady state; `p1` igual ou um pouco melhor; sombras 8-bit iguais |

`config efectiva` esperado (Passo 6 + campo novo):

```
config efectiva=enableClipping=0 EnableClipping=0 copyAuxToRDRAM=1 copyToRDRAM=0
bgMode=0 enableDitheringQuantization=0 rdramImageDitheringMode=0 nativeResFactor=2 threadedVideo=0 fbInfoDisabled=1
```

Se `fbInfoDisabled=0`, o skip **não** arma (FBInfo ainda precisaria do copy). Não semear `DisableFBInfo` neste passo.

No hardware: zona com sombras suaves (README: sombras a 30); heartbeat `auxc+=0 auxd+=0` após o primeiro CI; `p1` na mesma cena; screenshot vs baseline. Load de nível ainda pode criar/destruir aux (não é steady state).

### Não aplicar

`EnableCopyAuxiliaryToRDRAM=false` (sobe fill das sombras). Widescreen / CI-BG / `WidenMainColorTexture`. Fast-math (Passo 10). Menos `CHANGED_*` / `interpCopy` (Passo 11, só título). True 60, menu, gEX.

### Para os passos seguintes

- **Passo 10:** CMake `-ffast-math` **só** em `GLideN64`; 5 e 7 já verdes. Este patch aux não mexe no CMake.
- **Passo 11:** título continua a ser a cena com p2 ≠ 0; o skip aux não muda o interpolador. Blit de present 2× **não** se salta (Passo 2).
- **Passo 12:** sem evidência nova de CPU no interpolador.

## Passo 10 — CMake `-ffast-math` só em GLideN64

Data: 2026-12-09. Só [`switch/CMakeLists.txt`](switch/CMakeLists.txt) `target_compile_options(GLideN64 …)`. [`scripts/build-nro.sh`](scripts/build-nro.sh) **não** editado. Sem RecompiledFuncs, sem flag no NRO nem na linha de **link** (LTO aplicaria ao programa inteiro). Sem seed, interpolador-fonte, patches, menu, True 60.

Passos 5 e 7 verdes (CMake `-O3` + IPO). `gliden64_rt64ex.cpp` / `gliden64_jfg.cpp` entram no `add_library(GLideN64 STATIC)` — herdam a flag; não são o alvo RecompiledFuncs.

### O que foi alterado

```
$<$<CONFIG:Release>:-ffast-math>
```

só em `GLideN64`, a seguir ao `-O3` já do Passo 5. Comentário no CMake: NEON/3DMath no plugin; recomp MIPS (IEEE/overflow) fica de fora. O bloco IPO (Passo 7) **não** ganhou `-ffast-math` no `target_link_options`.

### Flags confirmadas (Docker `compile_commands.json` + `ninja -t commands`)

Rebuild incremental: **só** os 117 TUs de `GLideN64` + `libGLideN64.a` + relink. RecompiledFuncs / fontes do NRO **não** recompilaram.

| Target | TUs (`compile_commands`) | `-O3` último | `-flto=auto` | `-ffast-math` |
|---|---|---|---|---|
| `GLideN64` | 117 | sim | 117/117 | **117/117** |
| `RecompiledFuncs` | 57 | sim | 57/57 | **0** |
| `jetforcegemini-nx` | 143 | sim | sim | **0** |
| `imgui` / `librecomp` / `ultramodern` / hello | 5 / 26 / 15 / 1 | não (deps/hello) | 0 | **0** |

Amostras:

- `GLideN64` `Combiner.cpp` / `Neon/3DMathNeon.cpp`: `... -g -O2 -DNDEBUG ... -flto=auto -fno-fat-lto-objects ... -O3 -ffast-math -c ...`
- `RecompiledFuncs` `funcs_0.c`: `-O3`, **sem** `-ffast-math`
- NRO `main.cpp`: `-O3`, **sem** `-ffast-math`
- Link `jetforcegemini-nx.elf`: `-O2` (toolchain) `-flto=auto -fno-fat-lto-objects` … `-O3` (Passo 7). **0** `-ffast-math` na linha de link. O LTO usa as flags gravadas nos objectos do plugin.

Aviso ODR `InitiateGFX` igual aos Passos 7–9; não patchado.

### NRO

`build/switch/switch/jetforcegemini-nx.nro` (15349957 bytes, 2026-12-09 17:49 UTC), staged em `sdmc-staging/switch/jetforcegemini-nx/`. Passo 9 era 15354053; este rebuild LTO+fast-math voltou a 15349957 (alinhamento NRO / codegen). Os hunks aux do Passo 9 continuam nos `.o` (`gDP` / `FrameBuffer` / `ColorBufferToRDRAM` recompilados neste passo).

### p1/p2 vs Passo 7

Hardware **corrido** 2026-12-09 14:51–14:54 (docked, 2×, FR60, overlay on, nxlink ligado). NRO 15349957 no cartão. Fontes: `logs/nxlink-20261209-145135.log` e `sdmc:/switch/jetforcegemini-nx/jetforcegemini.log` via sys-ftpd (`logs/passo10-20261209-jetforcegemini.log`). `config efectiva` igual ao Passo 6 + `fbInfoDisabled=1`. Este NRO **empilha** Passos 5–10 (`-O3` + LTO + seed + skip interp + aux FullSync + fast-math); o delta **não** isola `-ffast-math`. Passo 7 não mediu sozinho.

| Cena | ticks/s | p1 µs (heartbeat, DL estável) | p2 µs | vs Passo 1 |
|---|---|---|---|---|
| Título (0) | 19–30 | 172–1031 (p50 **827**; um 3060) | **102–742** (pass 2 corre; `blits+` 181–305) | igual: interpola; p1 típico mais baixo que 200–3300 |
| Level 349 | 30 | 1312 / 1592 | 917 / 1179 (`blits+` 288–300) | igual ao Passo 1 (1374–1659 / 1061–1519) |
| Load (127) | 7–20 | 2520–2808, hitch **27971** (`over=1`) | 0–2274 | hitch ~27 ms como Passo 1 (27221) |
| Hub (27), `cmds=174` | **39–60** (p50 **47**) | **878–1764** (p50 **1296**, mean 1487; 2 spikes 3456 / 4482) | **0** (`blits+=0`, `over=0`) | Passo 1 era ticks 35–48, p1 **1480–2080**. p50 ~0.2 ms mais baixo; ticks um pouco mais altos |

`send_dl` throttled no hub (`cmds=174`): p1 p50 **1368**, mean 1512, min 1029 (n=66). `hold+=21` / `wait+=4` / `drop+=1` na sessão (HOME + transições); `overs+=1` só no hitch 127.

Hub `auxc+=` / `auxd+=` **39–61 / 2 s** (~1 create+destroy por `send_dl`). Passo 9 queria ~0 em steady state — **não** aconteceu. Título `auxc+=0`. Não é o Passo 10; anotar para não tratar o skip FullSync como fechado em medição.

Geometria: sessão completa título → 349 → 127 → hub; sem abort. Impressão do tester: “melhorou um pouco”. Sem screenshot; NaN/UV não reportados. Revert fast-math = a uma linha no CMake.

### Não aplicar

`-ffast-math` em RecompiledFuncs, no executável, ou em `target_link_options` (LTO global). `set(CMAKE_C_FLAGS_RELEASE …)` à 2ship. Fast-math em imgui/N64MR/hello. Menu, True 60, seed, interpolador, patches.

### Para os passos seguintes

- **Passo 11:** título **e** 349 continuam com p2 ≠ 0 (título p2 p50 ~576 µs; 349 ~1.0–1.4 ms). Hub p2 continua 0 — **não** usar o hub. Blit de present 2× **não** se salta (Passo 2). `gliden64_rt64ex.cpp` compilou com fast-math por ser TU do plugin — o restore/lerp **não** foi alterado em fonte.
- **Passo 12:** sem evidência nova de CPU no interpolador (hub p1 ~1.3 ms).
- Aux FullSync (Passo 9): no hub `auxc+/auxd+` ainda ~1 por DL. O skip **não** zerou create/destroy em medição.

## Passo 11 — Pass 2: `CHANGED_*` estreito + menos `interpCopy`

Data: 2026-12-09. Ficheiros: [`switch/gliden64_rt64ex.cpp`](switch/gliden64_rt64ex.cpp); hunks `interpCopy` / `interpSwapColor` em [`switch/patches/gliden64.patch`](switch/patches/gliden64.patch) (`FrameBuffer.cpp` / `FrameBuffer.h`). **Não** hold / `jfgnx_claim_screen_update` / enqueue VI. **Não** True 60, menu, gEX, CMake, seed. **Não** o blit de present 2× (Passo 2). Hub **não** é a cena deste passo (p2 já 0).

Condicional fechada pelos Passos 1 e 10: título e 349 têm p1 ≪ 20 ms **e** p2 ≠ 0. Passos 5–9 feitos.

### Hipótese aplicada

Restore OR-ava um kitchen-sink de `CHANGED_*` ([`gliden64_rt64ex.cpp`](switch/gliden64_rt64ex.cpp) restore). O GL no fim do pass 1 já está sincronizado; o pass 2 `ProcessDList` volta a pôr `CHANGED_MATRIX|LIGHT|LOOKAT|GEOMETRYMODE`; `CombinerInfo::update` / `updateParameters` correm no primeiro draw. Forçar `FOGCOLOR` / `BLENDCOLOR` / `TEXTURESCALE` / `FOGPOSITION` / `ALPHACOMPARE` / `COMBINE` / `GEOMETRYMODE` / `MATRIX` / `LIGHT` / `LOOKAT` no restore não era o conjunto que o pass 1 sujou.

`interpCopy` era **5 blits** por tick interpolado (Passo 3: DK64/Goemon iguais; **não** há ping-pong de 2 blits no patch deles). O primeiro blit (save do real) é obrigatório: `claim_screen_update` pode apresentar o FBO **antes** do pass 2. Os outros 4 copiavam o in-between para o slot 1 e restauravam o real.

### O que foi alterado

**(a) restore.** Compara o estado no fim do pass 1 com o `save_state` (início da DL). Só OR-a bits que `_updateStates` / `isRejected` lêem **e** que diferem:

| Bit | Quando |
|---|---|
| leftover `gSP.changed` / `gDP.changed` | sempre (ex. `CHANGED_COLORBUFFER`) |
| `CHANGED_VIEWPORT` | viewport diferente |
| `CHANGED_TEXTURE` | `gSP.texture` / `textureTile` diferentes |
| `CHANGED_SCISSOR` + `CHANGED_REJECT_BOX` | scissor diferente |
| `CHANGED_RENDERMODE` + `CHANGED_CYCLETYPE` | `otherMode._u64` diferente |
| `CHANGED_TMEM` + `CHANGED_TILE` | TMEM ou `gDP.tiles` diferentes (DLs de continuação podem desenhar com tiles leftover) |

Não se forçam: `CHANGED_MATRIX` / `LIGHT` / `LOOKAT` / `GEOMETRYMODE` (`ProcessDList`), `CHANGED_COMBINE` (sempre no `CombinerInfo::update`), `CHANGED_TEXTURESCALE` / `FOGPOSITION` / `FOGCOLOR` / `BLENDCOLOR` / `ALPHACOMPARE` (não lidos; uniforms vêm de `updateParameters`).

**(b) `interpCopy`.** Não se copiou um ping-pong de 2 blits (Passo 3: não existe no DK64). Depois do save obrigatório, `FrameBuffer::interpSwapColor` troca `m_pTexture` com o slot 0 e só faz `glFramebufferTexture2D` (sem `init2DTexture`, que apagaria pixels). Profundidade fica no `m_FBO` — igual ao blit só de cor.

| Momento | Antes (5 blits) | Depois |
|---|---|---|
| `begin_second_pass` | `interpCopy(0, true)` | igual (1 blit; claim ainda vê o real) |
| `end_second_pass` | `(1,true)` + `(0,false)` | `interpSwapColor(0)` — FBO = real, slot 0 = in-between |
| `present_in_between` | `(1,false)` | `interpSwapColor(0)` |
| `present_done` | `(0,false)` | `interpSwapColor(0)` |

Slot 1 deixa de ser criado. `blits+=` do heartbeat só conta `interpCopy` (esperado ~1/tick interpolado no título, não 4–5). Hold / wait-for-other-buffer continuam a ver o real no FBO depois do pass 2.

### NRO

Incremental Docker Release (LTO + fast-math já dos Passos 7/10): `FrameBuffer.o` + `gliden64_rt64ex.o` + `libGLideN64.a` + relink. NRO: `build/switch/switch/jetforcegemini-nx.nro` (15349957 bytes, 2026-12-09 15:05), staged em `sdmc-staging/switch/jetforcegemini-nx/`. Aviso ODR `InitiateGFX` igual aos Passos 7–10; não patchado. `git apply --reverse --check` do patch **OK**. Working tree de `lib/GLideN64` **não** commitar.

### p1/p2 vs Passo 1 / Passo 10

Hardware **não** foi corrido neste passo. Não inventar overlay. Baseline até haver log com este NRO (cena = título / 349, **não** hub):

| Cena (Passo 10, FR60, 2×, docked) | ticks/s | p1 µs | p2 µs | blits / 2s | Efeito esperado |
|---|---|---|---|---|---|
| Título (0) | 19–30 | 172–1031 (p50 827) | **102–742** (p50 ~576) | 181–305 (~4–5/tick) | `blits+=` ~1/tick; p2 deve descer (os 2 blits do `end_second_pass` saem do intervalo medido); jitter/`drop` iguais |
| Level 349 | 30 | 1312 / 1592 | 917 / 1179 | 288–300 | igual: interpola; p2 um pouco mais baixo |
| Hub (27) | 39–60 | ~1.3 ms | **0** | 0 | **sem mudança** (pass 2 não corre; sem `interpCopy`) |

No hardware: FR60 título (e 349 se couber); overlay `p2` / `blits+=`; `hold`/`wait`/`drop` sem pico; HUD estável; sem frames divergentes extra.

### Não aplicar

Saltar o blit de present 640×480→1280×720 (Passo 2). Ping-pong de 2 blits “à DK64” (não existe). Trocar o FBO inteiro (levaria a depth color-only). `init2DTexture` no swap (apaga o save). True 60, menu, gEX, `std::map` denso (Passo 12). Hub como cena de teste.

### Para os passos seguintes

- **Passo 12:** o baseline ainda não aponta CPU do interpolador vs GPU. Este passo corta GPU do pass 2 (blits + restore), não `previous_by_id`. Só se um heartbeat FR60 no título mostrar tempo em `frame_begin`/maps.
- **Passo 13:** sem A/B nxlink. Não começar daqui.

## Passo 12 — Interpolador: `std::map` → lookup denso (**saltado**)

Data: 2026-12-09. Condicional **não** fechada. Nenhum ficheiro de código alterado (`switch/gliden64_rt64ex.cpp` intocado). Sem CMake, seed, patch GLideN64, menu, True 60, lerp/tags.

### Hipótese vs evidência

`previous_by_id` / `id_counts` / `in_between` em [`switch/gliden64_rt64ex.cpp`](switch/gliden64_rt64ex.cpp) são `std::map` (árvore). O plano só autoriza `unordered_map` ou vector+sort **se** o Passo 1 (ou um heartbeat novo) apontar CPU em `frame_begin`. Nenhuma secção o faz:

| Secção | O que diz sobre CPU do interpolador |
|---|---|
| Passo 1 | p1 hub **1480–2080 µs**, p2=0, `over=0`. Tabela “passos seguintes”: `std::map` **sem evidência** vs GPU. Sem timer de `jfgnx_interp_frame_begin`. |
| Passo 8 | Skip save/CRC/FNV/maps em FR30 e quando o gate já recusaria. Título FR60 **ainda** reconstrói maps. Handoff: só Passo 12 se heartbeat FR60 no **título** mostrar tempo em `frame_begin`/maps. |
| Passo 9 | “sem evidência nova de CPU no interpolador.” |
| Passo 10 (único run de hardware depois do 1) | Hub p1 p50 **1296 µs** / throttled p50 **1368 µs**; título p1 p50 **827 µs**. Sem linha `frame_begin`. “sem evidência nova (hub p1 ~1.3 ms).” |
| Passo 11 | Corta GPU do pass 2 (`CHANGED_*` + `interpSwapColor`), **não** `previous_by_id`. Handoff: só se heartbeat FR60 no título mostrar tempo em maps. Hardware deste passo **não** correu. |

`p1` é `ProcessDList` pass 1 (`gliden64_context.cpp`), **não** o rebuild de `previous_by_id` em `jfgnx_interp_frame_begin` (antes do pass 1). `id_counts[id]++` em `OnDmaMatrix` entra em `p1`; o rebuild do mapa **não**. Sem um contador novo, não há como classificar maps como CPU-bound. Inventar um heartbeat neste passo reabriria o Passo 1.

### Tamanho dos mapas (código, não medição)

| Mapa | Chave | Quando cresce | Ordem típica |
|---|---|---|---|
| `id_counts` | `u32` id | 1 `operator[]` por matriz tagged no pass 1 se `collect_maps` | ≤ matrizes DMA da DL (cmds título 88–637, hub **174**) |
| `previous_by_id` | `u64` (`id<<32 \| id_index`) | `clear` + `emplace` no `frame_begin` FR60 | = `matrices_previous` com `id != 0` |
| `in_between` | `u32` `m_startAddress` | 1 insert no `end_second_pass` se o pass 2 não divergir; erase no present / `begin_second_pass` | 0–poucos FBO pendentes, **não** reconstruído por DL |

Passo 8 já zera os três em FR30 (`drop_interp_maps`). Em FR60 o título (p2 ≠ 0) e o hub (p2=0 mas `collect_maps=1`) ainda pagam `id_counts` + `previous_by_id`. `in_between` no hub do Passo 1/10 é vazio (`blits+=0`).

Custo esperado de `std::map` log₂(n) com n ≪ 10³: **µs**, contra p1 ~0.8–2 ms de GLideN64. Não justifica o diff.

### Não aplicar

`std::unordered_map` / vector+sort em `previous_by_id` / `id_counts` / `in_between`. Mudar lerp, tags `rt64_jfg_tag_*`, matching por endereço, gEX. Instrumentar `frame_begin` (isso seria Passo 1). True 60, menu.

### Para os passos seguintes

- **Passo 13:** continua sem A/B nxlink on vs off (Passo 1 tinha nxlink ligado). Não começar daqui. Este passo **não** gerou evidência nova.
- Se um run futuro logar tempo de `jfgnx_interp_frame_begin` no título FR60 na mesma ordem que `p1`, **aí** vale o lookup denso. Até lá os `std::map` ficam.

## Passo 13 — I/O do gfx thread (**saltado**)

Data: 2026-12-09. Condicional **não** fechada. Nenhum ficheiro de código alterado (`switch/platform/nx_log.cpp`, `switch/renderer/gliden64_context.cpp` intocados). Sem CMake, seed, patch GLideN64, menu, True 60, heartbeat extra.

### Hipótese vs evidência

O plano só autoriza `fflush` por batch / ficheiro a cada N **se** o Passo 0 (ou uma secção posterior) mostrar nxlink ligado vs desligado a mudar `p1`. Nenhuma secção o faz:

| Secção | O que diz sobre I/O de log |
|---|---|
| Passo 1 | Run com `nxlink stdout: connected`. Fonte SD + `logs/nxlink-20261209-140606.log`. Gaps: “nxlink on vs off (Passo 13)”. Tabela “passos seguintes”: “Sem A/B. Não começar por este log.” |
| Passo 10 (único run de hardware depois do 1) | “nxlink ligado”. Mesmas cenas. Sem A/B. Hub p1 p50 **1296 µs**, ticks **39–60**. |
| Passo 11 | Handoff: “sem A/B nxlink. Não começar daqui.” Hardware deste passo **não** correu. |
| Passo 12 | Handoff: “continua sem A/B nxlink on vs off. Não começar daqui. Este passo **não** gerou evidência nova.” |

Inventar um A/B neste passo reabriria o Passo 1. O `p1` medido é `ProcessDList` pass 1; o `fflush` do `send_dl` throttled e do heartbeat **não** entra nesse intervalo (ver abaixo). Sem um run Album/hbmenu (nxlink off) vs nxlink on na mesma cena, não há como classificar I/O como o custo de `p1`.

### Custo actual no código (não medição)

[`switch/platform/nx_log.cpp`](switch/platform/nx_log.cpp) `nx_logv`: `vprintf` + `fputc` + `fflush(stdout)` **sempre**; se `g_log` (só com nxlink) também `vfprintf` + `fflush` no ficheiro SD. `userAppInit` põe stdout/stderr `_IONBF` com nxlink; `try_fopen` do SD também `_IONBF`. Crash-safety: a última linha fica no disco.

Caminho gfx em [`switch/renderer/gliden64_context.cpp`](switch/renderer/gliden64_context.cpp):

| Linha | Quando | Relação com `p1` |
|---|---|---|
| `send_dl` ProcessDList | primeiros 8, cada 60, mudança de level, ou `ms >= 50` | **depois** de gravar `p1`/`p2` |
| heartbeat 2 s | em `update_screen`, não em `ProcessDList` | fora de `p1` |
| `update_screen #n` | `should_log_count` (≤8 ou cada 60) | fora de `p1` |
| RT64EX camera/model / skip pass 2 | `log_once` | 1×, pode cair dentro de `p1` |
| `[GLideN64]` / PARE / ucode | `debug_callback`; unknown GBI/ucode já throttled (8 + cada 1000) | erro, não steady state |

Com nxlink ligado o gfx thread escreve **duas** vezes por linha (socket + SD). Sem nxlink, `open_sd_log` redirecciona stdout para o SD e `g_log` fica null — uma escrita. Isso é o A/B que o plano pedia e que **não** foi medido.

Steady state esperado no hub (ticks ~40–50, `update_screen` ~60): ~1 heartbeat / 2 s + ~1 `send_dl` / 60 DLs + ~1 `update_screen` / 60 VI ≈ **~2 linhas/s** no gfx thread, já com throttle. Não é um `fflush` por DL.

O `p1` do hub (Passo 1 **1480–2080 µs**, Passo 10 p50 **1296 µs**) e `update_screen/s` **60** não mostram o gfx thread parado em I/O. `ticks/s` no hub está **acima** de 30. O relatório original de ~20 presents/s **não** foi reproduzido nestes logs como custo de `nx_log`.

`__scHandleRetrace` (`host/jfg/jfg_frame_rate.cpp`, `nx_log_nth` ou `sp`/`dp` ≥ 8) corre no thread de VI, não no gfx; não entra em `p1`. Não mexer.

### Não aplicar

`fflush` por batch / só ficheiro a cada N em `nx_logv`. Tirar `_IONBF`. Cortar heartbeat 2 s ou o `send_dl` throttled. Remover logs de PARE / ucode / `debug_callback`. Instrumentar um timer de `nx_log` (isso seria Passo 1). True 60, menu.

### Para um run futuro

Mesmo NRO, mesma cena (hub 27 **e** título), Clock Profile 1, FR60 2×: uma sessão com nxlink ligado e outra lançada pelo Album/hbmenu (`nxlink stdout: not connected`). Comparar `p1` **e** `ticks/s` / `update_screen/s` no heartbeat. Só se `p1` (ou ticks, com o gfx thread visivelmente a perder VI) piorar com nxlink é que vale o batch de `fflush`, mantendo throttle e os logs de PARE/ucode. Até lá `nx_log` fica.

## Tratativas pós-plano

Data: 2026-12-09, depois do Passo 13. O plano `jfg_nx_fps` **não** previa menu nem True 60; o utilizador pediu opções no NX Options para A/B em hardware, porque o combate a ~20 presents/s **não** tinha sido medido (hub `cmds=174`, p1 ~1–2 ms). Secções 1–13 **não** se reescrevem.

### Combate ainda a ~20 presents/s

O overlay conta presents. A Frame Rate 60, ~20 significa um picture por tick lento e o pass 2 largado. Interpolação **não** cria tempo de GPU: se `p1` ≥ ~33 ms, `p2` fica 0.

Classificação ainda **sem log de luta** (o gap do Passo 1):

| Overlay na luta | Significado | O que ajuda |
|---|---|---|
| `p1` ≥ ~33 ms, `p2` 0, `over` 1 | GPU/plugin | cortar **pass 1** (fill, FBO) |
| `p1` ~1–5 ms, ticks ~20 | CPU recomp/AI | não mais flags GLideN64 |
| `p1` baixo, ticks ~30, `p2` 0, `over` 0 | gate do interpolador (como o hub) | matching/câmara; 60 presents **só** se p1+p2 couberem |

Leftover já evidenciado no hub (Passo 10): `auxc+/auxd+` ~1 create+destroy por `send_dl` — o skip FullSync do Passo 9 **não** zerou. Combate com mais CIs de sombra 8-bit agrava. `copyRdram` no `saveBuffer` ainda é memcpy ao sair de cada CI.

Fora de âmbito (igual ao plano): True 60, OC como solução, Fast3D, copy-color `glReadPixels`, `ThreadedVideo`, densificar `std::map`, batch `fflush`.

### 1× no menu (Resolution)

Ficheiros: [`switch/frontend/nx_settings.h`](switch/frontend/nx_settings.h), [`switch/frontend/nx_settings.cpp`](switch/frontend/nx_settings.cpp), seed já lia `nx::resolution_factor()` em [`switch/core_switch.cpp`](switch/core_switch.cpp). README Display.

- Escolhas: `1x (320x240)`, `2x (640x480)`, `3x (960x720)`. Default **2×** (índice 1).
- `resolution_factor()` = `at_startup(Resolution) + 1`.
- Chave nova `native_res`. Ficheiros antigos `resolution` 0/1 (2×/3×) migram para índices 1/2.
- Precisa **Restart** (igual 2×/3×). GLideN64 `UseNativeResolutionFactor=1` é 320×240 → blit 1280×720.

Hipótese: maior corte de fill em combate (4× menos píxeis que 2×). **Não medido.**

### Secção Graphics (seed GLideN64)

Pedido: escolher no menu as chaves que o plano investigou. Todas `needs_restart`. Seed em `jfgnx_seed_gliden64_config` lê `nx::at_startup`. Defaults = seed Tegra **depois** do Passo 6.

| Linha | Chave `nx_options.txt` | Default | Seed GLideN64 |
|---|---|---|---|
| Vertical Sync | `vsync` | On | `VerticalSync` |
| 8-bit Shadows | `copy_aux` | On | `EnableCopyAuxiliaryToRDRAM` (On = `m_scale=1`) |
| 2D Backgrounds | `backgrounds` | One piece | `BackgroundsMode` 0/1 |
| Dither | `dither` | Off | `DitheringQuantization` + `RDRAMImageDitheringMode` 0 ou 3 |
| Software Clip | `clipping` | Off | `EnableClipping` e `enableClipping` |
| Legacy Blend | `legacy_blend` | On | `EnableLegacyBlending` |
| Ignore BG Filter | `ignore_bg_filter` | On | `txFilterIgnoreBG` |

Não exposto: copy-color to RDRAM, ThreadedVideo, HybridFilter, InaccurateTex, FragmentDepthWrite, LTO/`-O3`/`-ffast-math`.

Ficheiros: `nx_settings.h` / `.cpp`, `core_switch.cpp`, `nx_menu.cpp` (texto do Restart), README.

### Lado rápido vs lado lento

Os defaults de Graphics **já são** o lado rápido (Passo 6). Ordem se o objectivo é combate:

1. **Resolution 1×** — único ganho grande de fill (por medir).
2. **Frame Rate 30** — não encolhe `ProcessDList`; só salta o pass 2.
3. **Vertical Sync Off** — não baixa `p1`; pode subir presents com tearing.

Não ligar para FPS: Shadows Off, Backgrounds Stripped, Dither On, Clip On, Legacy Blend Off, Ignore BG Filter Off, Resolution 3×.

### Valores **antes** do plano FPS

Comparado com [v1.0.0-alpha.1](https://github.com/guiwege/jetforcegemini-nx/releases/tag/v1.0.0-alpha.1) (`5a3729c`) e o HEAD local pré-plano (`1c3dc37`, seed igual em `jfgnx_seed_gliden64_config`). Essas chaves **não** estavam no seed; o live é o default GLideN64, medido no Passo 1.

| Graphics / Display | Antes (live / seed) | Default do menu agora |
|---|---|---|
| Resolution | **2×** | 2× (1× é opção nova) |
| Frame Rate | **60** no HEAD; alpha.1 era **só 30** | 60 |
| Vertical Sync | On | On |
| 8-bit Shadows | On | On |
| 2D Backgrounds | **Stripped** (`bgMode=1`) | One piece |
| Dither | **On** (quantize=1, blue noise=3) | Off |
| Software Clip | **Off** (`enableClipping=0`) | Off |
| Legacy Blend | On | On |
| Ignore BG Filter | **Off** (`txFilterIgnoreBG=0`) | On |

Só três linhas mudaram com o Passo 6: Backgrounds, Dither, Ignore BG Filter. Para o GLideN64 de **antes do plano**: Stripped, Dither **On**, Ignore BG Filter **Off**, resto igual, Restart. Isso **não** reverte `-O3` / LTO / fast-math / skip interpolador / patch aux / `interpCopy`.

### Travadas de “leitura de shader”

Sintoma depois do NRO do plano: mais hitch de compile/load de combiners.

Causa: `CombinerProgram::getShaderCombinerOptionsBits` ([`lib/GLideN64/src/Graphics/CombinerProgram.cpp`](lib/GLideN64/src/Graphics/CombinerProgram.cpp)) inclui `enableDitheringQuantization`. Passo 6 / default Dither **Off** muda o bitset. `ShaderStorage::loadShadersStorage` recusa o `GLideN64.*.OpenGL.shaders` em `sdmc:/switch/jetforcegemini-nx/shaders/` e recompila a partir das `.keys` / on-demand. Combate encontra muxes novos (partículas, explosões).

Na secção Graphics, **só Dither e Legacy Blend** invalidam o cache binário. 1×, VSync, sombras, backgrounds, clip, ignore BG **não** estão na chave. O save a cada ~10 s no swap (`nx_VidExt_GL_SwapBuffers`) **truncou** o `.shaders` antigo ao correr o NRO novo.

Mitigação: Dither **On**, Legacy Blend **On**, Restart. A primeira sessão ainda pode travar (cache já reescrito); um combate completo aquece o conjunto novo. Não ligar/desligar Dither ou Legacy Blend entre testes de FPS.

Se as travadas persistirem **depois** de um combate completo com Dither On, não é esta chave.
