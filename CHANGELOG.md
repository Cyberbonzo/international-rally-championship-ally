# Release history

## Unreleased

- Optional 3D raster on the graphics card, on by default for NVIDIA. The CPU raster remains as the fallback.

## v0.1.0 — First public Linux kit

- Wider 16:9 racing view and proportional menus with four display options.
- 1080p racing raster, OpenGL lighting, livery filtering and HUD refinements.
- 60 FPS presentation target and camera motion with the original 50 Hz simulation.
- Stage checkpoints, automatic resume, Quick Rally best times and optional rumble.
- Steam Input keyboard profile and a text display selector that runs without artwork.

### Tested on Bazzite

A clean fetch of ircrecomp and a local English 4.81 executable generated the private C sources. GCC compiled them on a ROG Ally Z1 Extreme. An isolated run with a prepared game folder detected 12 audio tracks, bound all 84 imports and reached Great Britain with the lighting shader active at 1920 × 1080. Movement registered on 170 of 170 sampled frames and 180 of 180 in the next window. This virtual X11 test used Mesa software rendering and dummy audio. It verifies execution and resolution only.

An earlier Steam run on the same device with hardware acceleration measured 3,600 presentations in 59.998 seconds in Sweden. The instrument placement was refined afterwards for the fuel gauge. This sample does not establish a minimum frame rate across all stages.

The clean build test used the executable-only preparation path with a separate game directory. Disc extraction uses the upstream installer. A fresh physical disc extraction and every possible device layout have yet to be tested.
