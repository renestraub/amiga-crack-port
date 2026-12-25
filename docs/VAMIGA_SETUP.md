# vAmigaImgui (Linux vAmiga with MCP) in the Claude cloud workspace - setup notes (2026-11-17)

Goal: run the original Crack (amiga/disk/Crack.adf, on `main` only since 2026-12-25; Kickstarts/kick13.rom) next to the HTML port to compare bonuses etc.
Repo: https://github.com/vschwaberow/vAmigaImgui (SDL2 + Dear ImGui front end, vAmiga core as submodule, embedded MCP server over TCP).

## Build (worked, ~25 min on 2 cores)
- `apt-get update && apt-get install -y libsdl2-dev g++-14 xdotool imagemagick` (cmake, gcc 13, Xvfb already present; the GUI needs C++23 `<print>` -> g++-14).
- `git clone https://github.com/vschwaberow/vAmigaImgui.git && git submodule update --init --recursive --depth 1`
- `cmake -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_TESTS=OFF && cmake --build build -j2` -> the core (VACore, VAHeadless) builds with gcc 13, `application.cc` fails on `<print>`. Fix without rebuilding the core: `sed -i 's#/usr/bin/c++#/usr/bin/g++-14#g' build/src/CMakeFiles/vAmigaImgui.dir/build.make build/src/CMakeFiles/vAmigaImgui.dir/link.txt` and `cmake --build build --target vAmigaImgui`.
- The container is not persistent across sessions: expect to repeat the build. Background processes (Xvfb, the emulator) are stopped a few minutes after a reply ends and must be restarted.

## Run (headless display + software GL)
- Config file `~/.config/vamiga/vamiga.config` (key=value): `KickstartPath=`, `DF0Path=`, `Mcp.Enable=1`, `Mcp.Port=8080`, `Mcp.Host=127.0.0.1`.
- `Xvfb :99 -screen 0 1280x800x24 &` then `DISPLAY=:99 LIBGL_ALWAYS_SOFTWARE=1 SDL_AUDIODRIVER=dummy ./build/bin/vAmigaImgui &`.
- The machine starts powered off: click the power icon (about x=362, y=75) with `xdotool`. Kickstart 1.3 + Crack.adf boots in about 10 s. Screenshots: `import -window root file.png` (the Amiga picture is the area 97,226 .. 1277,628 of the 1280x800 screen).
- MCP (JSON-RPC lines over TCP 127.0.0.1:8080, `scripts/mcp_stdio_bridge.py` for stdio clients) works: `tools/call get_status` answered. Tools: get_status, pause, resume, hard_reset, read_memory (args `address`, `size`), write_memory, get_registers, set_register, set/remove_breakpoint, set/remove_watchpoint, list_guards, disassemble; resources `amiga://screen/current` (BMP), `amiga://memory/dump`. There are NO input tools (keys, mouse, joystick) and no disk-insert tool: input goes through `xdotool` on the Xvfb display, disks through the config file + restart.

## Status: the cracktro is not passed yet
Crack.adf (and the since removed Crack2.adf) boots into a cracktro "AXXESS AND D.M.A. - their latest crack" with a long scroller. René (2026-11-17): a left mouse click should end it and continue with intro 1. In the cloud setup the click does not arrive: `input_manager.cc` only forwards mouse buttons while the mouse is captured; the first left click only captures (`SetCaptured(true)`, needs `viewport_hovered_`, SDL relative mouse mode) and is not forwarded. Tried with xdotool (move, wait, click to capture, then click/press-release): the intro did not continue and CIA-A PRA ($BFE001, read over MCP, bit 6 = left button) stayed 1 (`FC`) while the button was held, so under Xvfb the capture or the button event does not work. Space did not help either. Next ideas: run the build on René's own machine (real display, real mouse), or patch `input_manager.cc` (forward buttons without capture / env override) or add MCP input tools; the memory and registers are readable over MCP, so once the game runs the brick grid, ball sprite (sprite1/spr1) and bonus state can be inspected directly instead of watching the screen.
