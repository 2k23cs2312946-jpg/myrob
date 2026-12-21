# AGENTS.md — Desktop App Starter (`mugfx` + `mu_lib`)

## 1. Read First (Token Discipline)
- Read `.agent-map` first; jump to mapped line ranges (`<=60` lines).
- **C / DOD rules:** `mugfx/mu_lib/AGENTS.md` (short contract) — *never* read `DOD_REFERENCE.md` whole; grep only the needed `§X`.
- **Desktop / Vulkan 1.3 rules:** `mugfx/.agents/skills/mugfx-desktop/SKILL.md` (or `~/.agents/skills/mugfx-desktop/SKILL.md`: `vk.h` + `fg.h` + `platform.h` + `mu_audio`).

## 2. Hard Invariants
- **Pure C99** (`-std=c99 -Wall -Wextra -Werror -fno-strict-aliasing`) in `src/app.*` domain logic; zero Vulkan/GLFW deps so `make test` runs with ASan+UBSan.
- **Vulkan 1.3 + `fg.h`** (`mugfx/desktop`), X11 by default or `WAYLAND=1`. Geometry is pulled (`ARENA_DEVICE` binding 3 + BDA `ARENA_TRANSIENT`), never bound.
- **Resize & teardown:** call `platform_size` + `gpu_resize` every frame (required on Wayland); `gpu_wait_idle` -> `fg_destroy` -> `gpu_destroy` -> `platform_destroy`.
- **Slang shaders:** `shaders/*.slang` auto-compile on edit when `slangc` (`$SLANGC`) is installed; keep matching `.spv` files alongside for compiler-free runs.
- **Audio (optional):** drop `miniaudio.h` into `third_party/miniaudio/` (`MU_AUDIO_IMPLEMENTATION` in one TU only; pre-render PCM at init).

## 3. Commands
```sh
make test                 # host C99 + ASan/UBSan unit tests
make syntax               # -Werror compile-only checks
make                      # build build/app (X11; WAYLAND=1 for Wayland)
make shot                 # headless render to build/shot.png
make run                  # open window
make check                # make test + make shot + mugfx desktop smoke check
bash scripts/bump_mu_lib.sh   # bump mugfx/mu_lib to latest remote
```

## 4. Customizing This Template
1. Rename `"mugfx_desktop_app"` / title in `src/main.c`.
2. Add pure-C99 domain modules in `src/` (tested in `tests/`) and passes/shaders in `src/main.c` + `shaders/`.
3. Keep `.agent-map` updated when adding/renaming files or symbols.
