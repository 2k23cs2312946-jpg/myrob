# PATCH

A minimal puzzle prototype where you edit the level's own **execution loop**.
Built on `mugfx` (Vulkan 1.3 + `fg.h` + `platform.h` + reusable SDF `text.h`).

## Run

```sh
make run              # X11
make WAYLAND=1 run    # Wayland
make test             # verify all 8 levels + par stars (ASan + UBSan)
make shot             # headless screenshot -> build/shot.png
```

## How to Play

Every move runs the chips in **TICK LOOP** from top to bottom. Reorder them at any time to exploit execution order, tunneling, dead code, and stale state.

| Chip | Effect |
| --- | --- |
| `MOVE` | Move player 1 tile (pushes boxes) |
| `SPIKE` | Hazard check on player tile |
| `GOAL` | Win check on player tile |
| `DOOR` | Sets door open if any pressure plate is pressed |
| `BELT` | Moves player/boxes 1 tile along conveyor arrows |
| `SKIP` | Omits the rule directly below it |
| `CACHE` | Latches the `DOOR` rule below it open once triggered |
| `TWICE` | Runs the rule directly below it twice in one turn |

## Controls

- `WASD` / Arrow keys — Move
- Drag or click two rules in **TICK LOOP** — Reorder / swap (`Tab` + `Q`/`E` also work)
- `Z` / `Backspace` — Undo (reverts both grid moves and rule edits)
- `R` — Reset level
- `H` — Toggle hint
- `1`–`9`, `0` — Jump to level 1–10
- `M` — Toggle procedural SFX audio
- `Enter` / `Space` — Next level after clearing
- `Esc` — Quit

## Levels

1. **ORDER** (Par 2) — Put `GOAL` above `SPIKE`
2. **TWICE** (Par 2) — Vault across alternating spikes
3. **SKIP** (Par 4) — Disable hazard checks
4. **CACHE** (Par 4) — Latch a door open
5. **COURIER** (Par 9) — Deliver a box via conveyor to unlock the exit
6. **LEAP** (Par 4) — Latch the door, then hot-patch `TWICE` mid-level
7. **BRIDGE** (Par 3) — Combine `TWICE`, `BELT`, and `GOAL > SPIKE`
8. **KERNEL** (Par 6) — Surf the conveyor over a spike, latch the door, win before death
9. **CORNER** (Par 9) — Turn a box around two perpendicular belts, skip the spike
10. **REBOOT** (Par 6) — Combine `CACHE`, `BELT > MOVE`, hot-patched `TWICE`, and `GOAL > SPIKE`
# myrob
# myrob
