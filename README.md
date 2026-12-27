# International Rally Championship · Ally Edition

A native Linux x86-64 build kit for the 1997 PC rally game. It extends [Érico's ircrecomp](https://github.com/ericodeoliveira/international-rally-championship-recomp/tree/8bbfd621a634ba23401d6fc5877b11b8b4c3615f) with a wider view, a new lighting pass, smoother camera motion, stage checkpoints and gamepad vibration. Tested on an ASUS ROG Ally Z1 Extreme running Bazzite.

**Bring your own English PC release, Rally 4.81 (9 December 1998).** The download contains source code and build instructions only. The original game, generated C, executable, textures, music, saves and private Steam data stay on your computer.

## Build from your disc

Use Linux x86-64 with Python 3.10–3.13, Git, GNU Make, GCC, pkg-config, SDL3 development files (3.4.16 or newer), Linux input headers, libGL.so.1 and the standard flock utility. Run the commands in a writable directory. On immutable systems you can use an existing development container with those packages.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
python prepare.py --cue "/path/to/IRC.cue"
make -C build -j6
bash build/play.sh
```

Keep the BIN files next to the cue sheet. The script fetches the pinned MIT-licensed upstream source at commit `8bbfd621a634ba23401d6fc5877b11b8b4c3615f`, applies `host.patch`, extracts the disc and checks the executable. It translates the executable to C locally, installs the camera and checkpoint hooks, and embeds the GLSL shader. The cue path keeps CD audio in WAV format. Existing FLAC tracks are supported too.

| File | Digest |
| --- | --- |
| RAL.EXE SHA-256 | `a42c06151a9e8b79a92b04b8cd19c51ed004dd18f946563016111a62df38cab7` |
| RAL.EXE SHA-1 | `b8709642c750712278f9d5f32fce404f5f0c2ef3` |

Use a fresh output directory for every build. For an existing ircrecomp install, replace the preparation command with `python prepare.py --game "/path/to/game"`. This copies the whole directory including saves. Back up `game/VAR` and `game/SAVEDATA` before updating. To update in place, close the game and replace just the compiled `IRC` after testing in the new directory.

### Prepare on a second computer

You can run `python prepare.py --exe "/path/to/RAL.EXE"` on a PC with Python, Git and the Python dependencies. Copy the resulting private build directory to the Linux machine and put a **complete** prepared game folder under `build/game/` before launching. The executable alone only generates code. For local SDL3 instead of pkg-config, place the headers under `build/hdr/SDL3/` and the matching shared library with its linker and soname links in `build/lib/`. Build on the target with `make -C build -j6`. The default architecture is native. Use `ARCH=x86-64` when building for a different CPU. The runtime needs the game folder, IRC, irc_native.ini, play.sh and any local shared libraries.

## Play on Steam

Add `build/play.sh` as a non-Steam game after running `chmod +x build/play.sh`. Use the native Linux launcher. Keep the system display at 1920 × 1080 and the original in-game Direct3D setting at 640 × 480. The host changes the viewport during a race. Choose **Options → Settings → Visual Preferences → Units Display → Metric** for km/h.

The included [Steam Input layout](controller_irc_keyboard.vdf) documents the per-game keyboard bindings. Recreate them in Steam Input for this shortcut or use your own layout. Leave the game's keyboard controls at their defaults.

| Ally | Keyboard | Action |
| --- | --- | --- |
| RT / LT | Apostrophe / slash | Accelerate / brake |
| Left stick | Z / X | Steer left / right |
| D-pad | Arrow keys | Navigate |
| A / B | Enter / Escape | Confirm / back |
| X | C | Camera |
| Y or Menu | P | Pause |
| LB / RB | Semicolon / period | Shift down / up |

The display selector remembers your choice in `display.mode`. Use Up/Down then Enter, or wait four seconds. The default widens the track and extends the menu frame while preserving the proportions of the text and vehicles. The other choices stretch menus only, restore classic 4:3 or stretch the full picture. Videos retain their original detail.

## How the changes work

- **Projection.** A 640 × 360 logical scene with a 480 × 360 focal reference expands horizontal coverage. Triangles rasterize directly at 1920 × 1080. The 2D source art retains its original resolution.
- **3D on the graphics card.** On NVIDIA cards `runtime/ally_gpu.c` draws the queued triangles in a private OpenGL 3.3 context and copies the picture back, so the HUD merge and the lighting pass are unchanged. The shader follows the arithmetic of the CPU raster. Other makers need `IRC_GPU=1` until they have been tested. The CPU raster remains the fallback. The runtime log names the card in the `GPU rasterizer` line.
- **Light and surfaces.** At matching 1080p input and output the OpenGL pass uses depth and material information for clouds, road detail and contact shading. Compatible liveries are enlarged in memory. The runtime log reports `Rally light: GL active` when the pass starts.
- **Motion.** The 60 FPS target uses interpolated camera and vehicle poses before each 3D render. Physics, steering, collision and race timing keep their original 50 Hz tick. This can add up to one 20 ms tick of visual latency. Each image is rendered from geometry without frame generation.
- **Haptics.** Surface, sliding, impacts and landings drive short motor pulses. On Bazzite the runtime can identify the HHD virtual Xbox Elite 2 force-feedback endpoint through Linux input device metadata. It never grabs the controller or reads button events from that endpoint. Device support and permissions vary. Run as a normal user.
- **Progress.** The game retains official records in `game/SAVEDATA/HST`. A separate `QuickRally.csv` tracks personal bests. Alternating `IRC481-A.aut` and `IRC481-B.aut` checkpoints restore an active series once per launch. Interrupted stages restart at the start line. Qualifying results advance to the next stage. Manual save slots remain available.

### Per-launch options

Prefix `bash build/play.sh` with a setting for one session.

| Variable | Effect |
| --- | --- |
| `IRC_GPU=0` | Draw the 3D on the CPU, as before |
| `IRC_GPU=1` | Also accept cards other than NVIDIA for the 3D |
| `IRC_CLASSIC_LOOK=1` | Disable the enhanced visual treatment |
| `IRC_FIXED50=1` | Use the original pose cadence while keeping the presentation limit |
| `IRC_RUMBLE=0` | Disable added vibration |
| `IRC_NO_AUTOLOAD=1` | Skip automatic championship resume |
| `IRC_NO_AUTOSAVE=1` | Disable added result and checkpoint writes |
| `IRC_TEST_MODE=0` | Skip the selector and enter widescreen directly |

## Verification and limits

The 4.81 translator reports four unsupported sites, one POP and three INT3 instructions. These were not reached during the race test. Other executable revisions, multiplayer and a full championship remain unverified. See [release notes](CHANGELOG.md) for the test scope. If reporting a problem, include the course, camera, game mode, GPU and relevant lines from `irc_runtime.log`. Remove personal paths and keep generated code and game files private.

## Credits and license

Érico wrote the upstream x86 translator and host runtime. Cyberbonzo maintains this independent Linux adaptation. See [MIT license](LICENSE) for the source terms. The upstream checkout retains its third-party notices. International Rally Championship and its game assets belong to their respective rights holders. This is an unofficial community project.
