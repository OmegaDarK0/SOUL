# SOUL Engine (`v0.1.0-beta`)

*Read in other languages: [Français](README.fr.md)*

**SOUL** is a deterministic, high-performance 2D game engine written in **C++20** ("C with classes"), distributed under the **GPL-3.0** license, and built directly on top of the **VOID** C17 Platform Abstraction Layer (PAL). SOUL operates on a modular **Host / Shard** architecture: the engine runs as a deterministic runtime host (`vessel`) that dynamically binds gameplay and tool libraries (**Shards**: `.so` / `.dll`) with live hot-reloading, strict Data-Oriented Design (DOD), and zero runtime heap allocations inside the simulation loop.

## 1. Philosophy & Core Architecture

SOUL enforces hard architectural boundaries between platform mechanics (**VOID**), deterministic runtime orchestration (**SOUL**), and gameplay or tooling logic (**Shards**):

* **Host / Shard Decoupling:** Games and editor tools compile as standard shared libraries (`.so` / `.dll`) bound to the SOUL host (`vessel`). In `release` (`SOUL_DEVTOOLS=0`), all built-in playground and debug code is compiled out completely, turning `SOUL` / `SOUL.exe` into a pure empty host shell.
* **Zero Runtime Heap Allocations & Hierarchical Arenas:** Zero `new`/`delete` inside the simulation loop. A single VOID OS virtual memory reservation (`ROOT_MASTER`) is partitioned into deterministic arenas (`ENGINE`, `WORLD`, `STAGE`, `FRAME`), alongside dedicated rewind and RAM save-state buffers, with O(1) per-frame scratch resets (`FRAME`) and scoped resets (`reset_stage`, `reset_world`).
* **Pure DOD ECS & Hot/Cold Splitting:** Entities are 32-bit IDs backed by 64-bit component bitmask signatures (`MAX_COMPONENTS = 64`, `MAX_CONTEXTS = 32`). Every component and context is verified at compile time to be a trivially copyable POD (`std::is_trivially_copyable_v<T>`). Hot simulation data stays cache-dense, rare traits live in cold components, and state flags use 0-byte tag structs.
* **Deterministic Fixed-Timestep Loop:** Physics, collisions, events, hierarchy, and animations tick on a fixed step (`fixed_dt = 1/60`, with capped catch-up) decoupled from variable-rate frame updates, supporting independent `time_scale` and `rewind_speed`.
* **Opaque Public Facade (`vessel`):** Exposes all engine services behind `SOUL_API` across 6 public headers (`include/`) without ever leaking `void.h` or `SDL2` to game code.

## 2. Architectural Deep-Dive: What Makes Each Brick Special

Rather than a generic feature checklist, each subsystem in `src/` embodies specific data-oriented and hot-reload-friendly design choices:

### Dynamic Shards & Prime/Echo Hot-Reload (`shard.cpp`, `shard.hpp`, `vessel.cpp`, `main.cpp`)
* **Declarative Contract:** Shards export their descriptor (`shard_api`, `SHARD_API_VERSION = 1`) via the declarative macro `SOUL_SHARD_DEFINE({ ... })`, which emits `extern "C" soul_shard_manifest()`.
* **Lifecycle & Control:** Managed through `vessel::bind_shard()`, `unbind_shard()`, `set_shard_dormant()`, and `is_shard_dormant()`, driven by `shard_flags` (`hot_reload`, `simulation`, `tool`) and hooks (`on_init`, `on_reload`, `on_unload`, `on_fixed_update`, `on_frame_update`, `on_shutdown`).
* **Ping-Pong Staging (`prime` / `echo`):** When `SOUL_DEVTOOLS=1`, SOUL polls `mtime` every 250 ms (waiting one stable tick so the linker finishes writing) and stages live copies as `./<name>.prime.shard` and `./<name>.echo.shard`. Alternating between two slots bypasses Windows DLL file locking and Linux `dlopen` path caching. In `release`, libraries load directly with zero temporary files.
* **Owner-Scoped Auto-Cleanup:** Event listeners and console commands registered during a shard's `on_init` or `on_reload` are tagged with the shard's owner ID and automatically unregistered on unload/reload to eliminate dangling function pointers.
* **Hot-Reload Discipline:** Keep all mutable game state inside ECS components and contexts (avoid non-const `static` variables in shards). Component or context size/alignment changes on reload are automatically detected and logged.

### DOD ECS Registry & Cross-DLL Type Identity (`ecs.cpp`, `components.hpp`, `memory.hpp`)
* **Contiguous Sparse-Set Pools:** Allocated directly inside the `WORLD` arena for dense iteration and O(1) swap-and-pop removal.
* **Cross-DLL/SO Type Identity:** Resolves identical component, context, event, and record IDs across host and shard boundaries by hashing compiler function signatures (`__PRETTY_FUNCTION__` / `__FUNCSIG__`) with 64-bit FNV-1a.
* **Deferred Destruction & Compact Snapshots:** `queue_destroy` / `flush_destroyed` prevent iterator invalidation; typed singleton contexts support an opt-in `snapshottable` flag; snapshots serialize active entities only and are guarded by an FNV-1a `get_snapshot_schema()` integrity hash.

### Time Rewind, 64-Byte Timeline Log & RAM Save States (`rewind.cpp`, `time.cpp`)
* **Variable-Size Snapshot Ring Buffer:** Stores compact active-only ECS snapshots with wrap-around interval eviction and independent `rewind_speed` (`0.1x`–`8.0x`).
* **64-Byte Cache-Line Timeline Log:** `timeline_log` stores tick-stamped POD records (`48`-byte max payload) inside 64-byte aligned `timeline_entry` slots, automatically truncated (`truncate_after`) during rewind to keep history consistent.
* **Instant RAM Save-State Slots:** Pre-allocated RAM slots sharing the exact `"SOUL"` magic and schema-hash binary layout used for disk save states.

### Three-Tier Persistence Architecture (`persistence.cpp`, `storage.hpp`)

SOUL provides three distinct persistence mechanisms depending on data lifetime and readability:

| Mechanism | Public API | Format & Integrity | Best Use Case |
| :--- | :--- | :--- | :--- |
| **Versioned Binary POD** | `save_data<T>` / `load_data<T>` | `"SDAT"` magic, version check, exact payload size check, **CRC32** checksum | Player progression, stats, unlocks, campaign profiles |
| **Human-Readable Config** | `save_config` / `load_config` (`config_store`, `kv::`) | Zero-alloc fixed-capacity key-value `.ini`/`.cfg` (plus stack-only `load_config_boot` before arena init) | User settings, audio/video options, keybindings |
| **Full World Save States** | `save_state_file` / `load_state_file` | Compact ECS + `snapshottable` contexts + `timeline_log` + tick, verified by `"SOUL"` magic & FNV-1a schema hash | Mid-run saves, quicksaves, deterministic bug captures |

> **The `FRAME` Arena Rule:** All disk serialization and deserialization executes inside a temporary `arena_scope` on the `FRAME` arena (checked against free capacity beforehand). Always size `frame_memory_size` to accommodate your largest saved file or world state.

### Lock-Free Deferred Event Bus (`event.cpp`)
* **64-Byte Aligned MPSC Ring Buffer:** Power-of-two lock-free queue using 64-byte cache-line-aligned `event_slot` entries (`56`-byte max POD payload). Worker threads (such as collision jobs) can publish safely in parallel while `dispatch()` executes deterministically on the main thread, with automatic shard-owner unsubscription.

### Multithreaded Collision Solver & Spatial Hash Grid (`physics.cpp`, `scene.cpp`, `collision.cpp`, `job.cpp`)
* **Broadphase + Frame Snapshot:** Spatial hash grid broadphase paired with a per-step position snapshot allocated on the `FRAME` arena.
* **Adaptive Multithreading:** Narrowphase AABB resolution runs single-threaded for small entity counts and automatically dispatches chunks across the lock-free `job` worker pool at `MULTITHREAD_THRESHOLD = 32` active dynamic entities.
* **Orthogonal Composition:** Combine `collider + body` for solid impulse resolution (`imass`, `bounciness`; `imass == 0` for static obstacles) or `collider + trigger` for non-blocking sensor volumes, plus automatic world-bounds clamping.

### Zero-Allocation Intrusive Scene Graph (`hierarchy.cpp`)
* **Intrusive Doubly-Linked Tree:** Built purely from `relationship` and `local` components with zero heap allocations.
* **Iterative Propagation & Safety:** Top-down propagation (max depth 32, built-in cycle detection), selective inheritance via `hierarchy_flags` (`inherit_pos`, `inherit_rot`, `inherit_scale`, `cascade_destroy`), and exact world-pose preservation (`keep_world_transform`) on `vessel::attach()`.

### Z-Sorted 2D Renderer, Declarative FBOs & Generational Assets (`render.cpp`, `asset.cpp`, `animation.cpp`)
* **Generational Ref-Counted Assets:** `asset_pool<T>` provides generational handles with name deduplication for textures, sounds, music, streaming pixel textures, and FBO render targets.
* **Declarative Render Passes:** Attach a `canvas` component to route any entity into an off-screen FBO (`configure_render_target` auto-clear), rendered with `std::stable_sort` Z-ordering, spritesheet `region` + `animator`, `material` blend/filter overrides, `parallax`, and bitmap `text`.

### Unified Command Console & Boot Hierarchy (`console.cpp`, `vessel.cpp`, `main.cpp`)
* **Deterministic Override Order:** `Defaults < settings.ini < autoexec.cfg < CLI`.
* **Zero-Alloc Dispatcher:** Supports quoted arguments, CLI flags (`--shard`, `--config`, `--exec`, `+cmd`), an interactive non-blocking terminal prompt when `SOUL_DEVTOOLS=1`, built-in commands (`help`, `mem`, `debug`, `time_scale`, `rewind_speed`, `save_state`, `load_state`, `reset_stage`, `reset_world`, `exec`, shard management), and a `!` prefix route reserved for a future scripting VM (`set_script_handler`).

### Zero-Cost Self-Contained DevTools Overlay (`debug.cpp`)
* **Compiled Out in Release:** Zero runtime overhead when `SOUL_DEVTOOLS=0`.
* **Embedded 5×7 Bitmap Font:** 48 glyphs generated directly in RAM—zero external font files required. Renders the spatial grid, sprite/collider/trigger bounds, cyan hierarchy links, bottom telemetry bar (`FPS`, `frame_ms`, entities, tick, `time_scale`, snapshots, `[REWIND]`/`[PAUSED]`), and 5 live VOID arena gauges (`ROOT_MASTER`, `ENGINE`, `WORLD`, `STAGE`, `FRAME`).

### Spatial Audio, HID & Deterministic PRNG (`audio.cpp`, `input.cpp`, `camera.cpp`, `random.hpp`)
* **Event-Driven 2D Audio:** Spatialized SFX (`event::sound`) with anti-spam cooldowns, priority-based `listener`, persistent `emitter` sources, and smooth music fading.
* **Unified HID:** Logical and camera-synced world mouse coordinates, software `cursor` tag, up to 4 hot-pluggable gamepads (scaled radial deadzones + haptic rumble), and UTF-8 `hid::text`.
* **Deterministic Randomness:** Snapshottable 16-byte PCG32 PRNG (`rng`) paired with stateless, thread-safe 1D/2D Perlin and fBm noise (`soul::noise`).

## 3. ECS Components, Contexts & Events (Concise Reference)

SOUL registers **20** single-word built-in components and tags at boot, leaving **44 of 64** signature slots available for game Shards:

| Domain | Built-in Components & Tags | Role |
| :--- | :--- | :--- |
| **Spatial & Hierarchy** | `viewport`, `transform`, `local`, `relationship`, `velocity` | Camera projection, world pose, parent-relative offset, intrusive tree links, linear motion |
| **Physics & Collisions** | `collider`, `body`, `trigger` *(tag)* | Orthogonal solid (`collider + body`, `imass == 0` static) vs. sensor (`collider + trigger`) composition |
| **2D Rendering** | `sprite`, `region`, `material`, `parallax`, `canvas`, `animator`, `text`, `ui` *(tag)*, `hidden` *(tag)*, `cursor` *(tag)* | Lean sprites/text extended via cold traits (spritesheets, blend/filter, parallax, FBOs, HUD, software cursor) |
| **Audio** | `listener`, `emitter` | 2D spatial audio listener and persistent entity-bound sound source |

* **Built-in Contexts:** `cfg::window`, `cfg::physics`, `time_metrics`, `rng` *(snapshottable)*, `hid::mouse`, `hid::gamepads`, `hid::text`.
* **Built-in Events:** `event::collision`, `event::sound`.

## 4. Build Modes, Practical Workflow & Packaging (`stage` / `package`)

### Build Modes & Practical Recommendation

| Mode | Compiler Flags | `SOUL_DEVTOOLS` | Intended Role |
| :--- | :--- | :---: | :--- |
| **`profile`** *(Recommended)* | `-O2 -g -DNDEBUG` + hardening | `1` | **Daily host for Shard development:** full `-O2` speed + DevTools overlay, terminal console, `prime`/`echo` hot-reload, and debug symbols preserved in `stage`/`package`. |
| **`debug`** *(default)* | `-Og -g` | `1` | **Engine debugging:** unoptimized with `SOUL_ASSERT` active, intended primarily for debugging SOUL itself under GDB. |
| **`release`** | `-O2 -g -DNDEBUG` + hardening | `0` | **Shipping host:** pure empty host shell (`-mwindows` on Windows), playground code compiled out, demo `assets/` excluded, binaries stripped during `package`. |

### Supported Platforms & Profiles

| Target OS | Architectures | `legacy` Profile | `enhanced` Profile | Toolchain |
| :--- | :--- | :--- | :--- | :--- |
| **Linux** | `x86_64`, `x86` | `glibc 2.17` | `glibc 2.31+` | GCC (`g++`, C++20) |
| **Windows** | `x86_64`, `x86` | `msvcrt` | `ucrt` | MinGW-w64 GCC |

### Common `Makefile` Commands

```bash
# Inspect resolved toolchain, directories, and flags
make info

# Build executable, shared library (libSOUL.so / libSOUL.dll), and launcher stub
make all
make profile
make release
make debug

# Cross-compile for Windows x86_64 (UCRT) in release mode from Linux
make OS=windows ARCH=x86_64 RUNTIME=ucrt TAG=enhanced MODE=release all

# Run the built binary (uses Wine automatically when cross-compiling Windows on Linux)
make run
make run MODE=profile
make run ARGS="--shard bin/libmy_game.so --width 1600 --height 900"

# Stage or package into dist/SOUL-0.1.0-beta-<os>-<arch>[-<tag>] (clean folder name without mode suffix)
make stage MODE=profile TAG=enhanced
make package MODE=profile TAG=enhanced   # Keeps debug symbols & demo assets
make package MODE=release TAG=enhanced   # Strips binaries & omits demo assets

# Cleanup targets
make clean      # Remove objects/deps for current target & mode
make fclean     # Remove entire build tree for current target
make distclean  # Remove dist/ packages and archives
make purge      # Remove both build/ and dist/
make re         # Full rebuild (fclean + all)
```

### Runtime CLI & Boot Options

* **Config & Execution:** `--config <file>`, `--shard <path>`, `--exec <script.cfg>`, `+<command> [args...]`
* **Display:** `--title <name>`, `--width <px>`, `--height <px>`, `--fullscreen`, `--windowed`, `--borderless`, `--vsync <0|1>`
* **Simulation & Memory:** `--memory <MiB>`, `--rewind <MiB>`, `--fps <cap>`, `--seed <u64>`, `--volume <0..1>`, `--music-volume <0..1>`, `--deadzone <0..1>`
* **DevTools:** `--debug <0|1>`, `--console`, `--no-console`

### Playground DevTools Controls (`SOUL_DEVTOOLS=1`)

When no external shard is bound in `debug` or `profile`, the built-in playground binds:

* `TAB` — Toggle DevTools overlay (grid, colliders/triggers, hierarchy links, status bar & arena gauges)
* `T` — Toggle camera tracking
* `R` *(hold)* — Time Rewind
* `F1` / `F2` — Quick Save / Load State (RAM slot 0)
* `F11` / `F12` — Save / Load State (disk file `quicksave.soul`)
* `0` / `1` / `2` — Pause / Halve / Double simulation `time_scale`
* `3` / `4` — Halve / Double `rewind_speed`

## 5. Minimal Quickstart: Creating a Game Shard (C++20)

Games never define `int main()`. Compile your gameplay code as a shared library (`libmy_game.so` / `my_game.dll`) exporting a single `SOUL_SHARD_DEFINE` manifest:

```cpp
// my_game.cpp — Compile as a shared library linked against libSOUL
#include <cmath>
#include "soul.hpp"
#include "components.hpp"

using namespace soul;

namespace {
    struct player_tag {};

    void on_collision(registry& world, const event::collision& ev) {
        if (world.has_component<player_tag>(ev.a) || world.has_component<player_tag>(ev.b)) {
            SOUL_LOG_INFO("[GAME] Player collided!");
        }
    }

    void on_init(registry& world) {
        world.register_component<player_tag>();

        const entity player = world.create_entity();
        world.add_component(player, player_tag{});
        world.add_component(player, transform{});
        world.add_component(player, velocity{ .speed = 8.0f });
        world.add_component(player, collider{ .dimension = {.x = 1.0f, .y = 1.0f} });
        world.add_component(player, body{ .imass = 1.0f });
        world.add_component(player, sprite{
            .tint = {.r = 0.25f, .g = 0.85f, .b = 0.55f, .a = 1.0f},
            .dimension = {.x = 1.0f, .y = 1.0f}
        });
    }

    // Called on initial bind AND after every hot-reload (re-register callbacks here)
    void on_reload(registry&) {
        vessel::get_events().subscribe<event::collision>(on_collision);
    }

    void on_fixed_update(registry& world, const float) {
        const auto [mx, my] = world.get_context<hid::mouse>().world_pos;
        for (const entity p : world.get_view<player_tag, transform>()) {
            auto& tr = world.get_component<transform>(p);
            tr.rotation.z = std::atan2(my - tr.position.y, mx - tr.position.x) * 57.2957795f;
        }
    }

    void on_frame_update(registry&, const float) {
        if (vessel::is_key_pressed(key_code::escape)) vessel::exit();
    }

    void on_shutdown(registry&) {
        SOUL_LOG_INFO("[GAME] Shard shutdown complete.");
    }
}

SOUL_SHARD_DEFINE({
    .name = "My Game",
    .flags = shard_flags::hot_reload | shard_flags::simulation,
    .on_init = on_init,
    .on_reload = on_reload,
    .on_fixed_update = on_fixed_update,
    .on_frame_update = on_frame_update,
    .on_shutdown = on_shutdown
})
```

### Running Your Shard Alongside the SOUL Host

Place the compiled `libmy_game.so` (or `my_game.dll`) directly inside `bin/` next to `SOUL` / `SOUL.exe`, then launch using any of three methods:

```bash
# 1. Direct CLI flag
./SOUL_Launcher --shard bin/libmy_game.so
```

```ini
# 2. Automatic boot via settings.ini
shard_0 = bin/libmy_game.so
```

```ini
# 3. Branded VOID launcher: rename SOUL_Launcher -> MyGame, add MyGame.ini
target = SOUL
args = --shard bin/libmy_game.so
```

## 6. Project Structure

```text
SOUL/
├── include/                    # Public C++20 API (6 files)
│   ├── components.hpp          # Pure POD ECS components, tags, contexts & events
│   ├── math.hpp                # Vector & color POD math primitives
│   ├── random.hpp              # Deterministic PCG32 PRNG & stateless Perlin/fBm noise
│   ├── souldef.hpp             # Primitive types, constants, bitmask flags & HID enums
│   ├── soul.hpp                # Public facade (registry, event_bus, timeline_log, vessel, SOUL_SHARD_DEFINE)
│   └── storage.hpp             # Zero-alloc POD config_store & kv:: helpers
├── src/                        # Engine implementation (40 files)
│   ├── animation.cpp / .hpp    # Spritesheet frame animator
│   ├── asset.cpp / .hpp        # Generational ref-counted textures, FBOs & audio pools
│   ├── audio.cpp / .hpp        # Event-driven 2D spatial audio & music fading
│   ├── camera.cpp / .hpp       # Viewport tracking
│   ├── collision.cpp / .hpp    # Multithreaded AABB narrowphase & world-bounds clamping
│   ├── console.cpp / .hpp      # Unified zero-alloc command dispatcher & terminal console
│   ├── debug.cpp / .hpp        # SOUL_DEVTOOLS overlay, 5x7 bitmap font & arena gauges
│   ├── ecs.cpp                 # Sparse-set ECS registry, FNV-1a type IDs & compact snapshots
│   ├── event.cpp               # 64-byte lock-free MPSC deferred event bus
│   ├── hierarchy.cpp / .hpp    # Zero-alloc intrusive scene graph & cascade destroy
│   ├── input.cpp / .hpp        # Mouse, 4 gamepads & UTF-8 text polling
│   ├── job.cpp / .hpp          # Lock-free multi-threaded worker pool
│   ├── main.cpp                # Host entry point, boot hierarchy & SOUL_DEVTOOLS playground
│   ├── memory.hpp              # Arena allocation helpers & RAII arena_scope
│   ├── persistence.cpp / .hpp  # CRC32 binary data, .ini/.cfg configs & disk save states
│   ├── physics.cpp / .hpp      # Motion integration (world & local space)
│   ├── render.cpp / .hpp       # Z-sorted 2D renderer & declarative FBO passes
│   ├── rewind.cpp / .hpp       # Snapshot ring buffer, RAM save slots & timeline_log
│   ├── scene.cpp / .hpp        # Spatial hash grid broadphase
│   ├── shard.cpp / .hpp        # Dynamic shard binding & prime/echo hot-reloading
│   ├── time.cpp / .hpp         # High-resolution clock & fixed-timestep accumulator
│   ├── utils.hpp               # Shared math & color conversion helpers
│   └── vessel.cpp              # Engine facade, arena partitioning & main loop orchestration
├── vendor/                     # Pre-compiled VOID & SDL2 libraries/headers per target triplet
├── assets/                     # Playground assets (excluded in release packaging)
└── Makefile                    # Multi-target / multi-profile build & stage/package pipeline
```

## 7. Development Roadmap

### `v0.1.x` — Deterministic 2D Core & Host/Shard Runtime *(Current Beta)*

* [x] Pure DOD ECS with 64-bit signatures, cross-DLL FNV-1a type identity, hot/cold splitting, 0-byte tags, and hierarchical VOID arenas.
* [x] Lock-free job system, spatial hash grid, and multithreaded AABB collision solver with solid/trigger composition.
* [x] Z-sorted 2D renderer, generational asset pools, spritesheets, `animator`, `material` overrides, `parallax`, bitmap `text`, and declarative FBO `canvas` passes.
* [x] Event-driven 2D spatial audio, deterministic PCG32 PRNG & Perlin/fBm noise, fixed-timestep loop, Time Rewind, 64-byte `timeline_log`, and three-tier persistence.
* [x] Unified HID (logical/world mouse, 4 gamepads, UTF-8 text, software cursor), intrusive scene graph, and zero-cost `SOUL_DEVTOOLS` overlay with embedded 5×7 font.
* [x] **Dynamic Shards:** `SOUL_SHARD_DEFINE` manifest macro, `prime`/`echo` ping-pong hot-reloading, and owner-scoped auto-cleanup.
* [x] **Unified Console & Boot Hierarchy:** `Defaults < settings.ini < autoexec.cfg < CLI`, non-blocking terminal prompt, and `!` scripting route.
* [x] **Pure Host `release` Mode & `stage`/`package` Pipeline:** Playground compiled out in `release`, symbols preserved in `profile`, stripped release packages.

### `v0.2.0` — Native OpenGL Rendering, Schema Sealing & Build Evolution *(Next Major)*

* [ ] **VOID `v0.2.0` Backend Migration:** Leverage VOID's native OpenGL/OpenAL/FreeType stack for custom GLSL shaders, instanced sprite batching, post-processing pipelines, and vector typography.
* [ ] **ECS Schema Sealing (`vessel::seal()`):** Optional post-init registry lock to freeze component/context layouts and guarantee snapshot schema immutability.
* [ ] **Scripting VM Integration:** Attach a scripting backend (e.g., Lua) to the console's `!` prefix route via `set_script_handler()`.
* [ ] **CMake, Clang & ARM64 Targets:** First-class CMake + Clang/LLVM support and Linux/Windows `arm64` builds.

### Long-Term Horizon

* [ ] **2D Physics Extensions:** Rotated bounding boxes (OBB), circle colliders, raycasting, and broadphase sleeping.
* [ ] **Deterministic Replay Files:** Compact input-stream recordings built on top of `timeline_log` and `rng`.
* [ ] **Editor & Inspector Shards:** Live entity/component inspection and asset hot-reloading built directly as `shard_flags::tool` shards.

## 8. License

The **SOUL** engine is distributed under the **GNU General Public License v3.0 (GPL-3.0)**.