# SOUL Engine (`v0.1.0-beta`)

*Read in other languages: [Français](README.fr.md)*

**SOUL** is a deterministic, high-performance 2D game engine written in **C++20** ("C with classes") and distributed under the **GPL-3.0** license. Built directly on top of the **VOID** C17 Platform Abstraction Layer, SOUL enforces strict **Data-Oriented Design (DOD)**, zero runtime heap allocations inside the simulation loop, and clean hot/cold component layouts for maximum CPU cache efficiency.

## 1. Philosophy & Architecture

SOUL separates high-level deterministic simulation from low-level platform mechanics handled by **VOID**:

* **Pure DOD ECS:** Entities are 32-bit IDs backed by 64-bit component bitmasks (`MAX_COMPONENTS = 64`, `MAX_CONTEXTS = 32`) and contiguous sparse-set pools. Every component and context is verified at compile time to be a trivially copyable POD (`std::is_trivially_copyable_v<T>`) with zero member functions.
* **Hot / Cold Splitting & Zero-Byte Tags:** Hot components (`transform`, `velocity`, `collider`, `sprite`) stay minimal and cache-dense. Rare traits (`region`, `material`, `parallax`, `canvas`, `local`, `relationship`) live in cold components, while state flags (`ui`, `hidden`, `trigger`, `cursor`) use empty 0-byte tag structs for $O(1)$ bitmask filtering.
* **Hierarchical Linear Arenas:** Zero `new`/`delete` in the game loop. Memory is carved from a single VOID root reservation into dedicated arenas (`ENGINE`, `WORLD`, `STAGE`, `FRAME`), with $O(1)$ per-frame scratch resets and scoped stage/world resets (`reset_stage`, `reset_world`).
* **Deterministic Fixed-Timestep Loop:** Physics, collisions, events, hierarchy, and animations run at a fixed simulation step (`set_update`), cleanly decoupled from variable-rate presentation and input polling (`set_frame_update`), supporting independent `time_scale` (pause, slow-motion, fast-forward) and `rewind_speed`.
* **Clean Public Facade (`vessel`):** All engine services are exposed behind `SOUL_API` without leaking `void.h` or third-party headers (`SDL2`) to game code.

## 2. Subsystems Overview

| Module | Source Files | Key Capabilities |
| :--- | :--- | :--- |
| **Core Facade** | `vessel.cpp`, `soul.hpp` | Engine lifecycle, arena partitioning, fixed-timestep + frame loop orchestration, and unified static API (`soul::vessel`). |
| **ECS Registry** | `ecs.cpp` | Sparse-set component pools, 64-bit signature views (`get_view<...>()`), deferred entity destruction (`queue_destroy` / `flush_destroyed`), typed singleton contexts (`snapshottable` opt-in), compact active-only snapshots, and FNV-1a schema hashing. |
| **Scene Graph** | `hierarchy.cpp` | Zero-allocation intrusive tree (`relationship` + `local`), iterative top-down propagation ($T_{\text{world}} = T_{\text{parent}} \times T_{\text{local}}$), selective inheritance (`hierarchy_flags`), world-pose preservation on attach, cycle detection, and `cascade_destroy`. |
| **Physics & Collisions** | `physics.cpp`, `scene.cpp`, `collision.cpp` | Spatial hash grid broadphase, lock-free multithreaded AABB narrowphase (dispatched via `job.cpp` above entity threshold), mass/restitution impulse resolution, world bounds clamping, and non-blocking `trigger` volumes. |
| **Job System** | `job.cpp` | Lock-free multi-threaded worker pool built on VOID atomics to saturate available CPU cores. |
| **2D Rendering & VFX** | `render.cpp`, `animation.cpp`, `asset.cpp` | Z-sorted command queue, spritesheet sub-regions & frame `animator`, blend/filter `material` overrides, `parallax` layers, logical screen-space `ui`, bitmap typography (`text` / `font`), streaming pixel textures, and declarative off-screen FBO render targets (`canvas`). |
| **Spatial Audio** | `audio.cpp` | Event-driven 2D spatialized SFX (`event::sound`) with anti-spam cooldowns, priority-based `listener` (distance attenuation & optional speed-of-sound propagation), persistent `emitter` sources, and music playback/fading. |
| **Time, Rewind & Timeline** | `time.cpp`, `rewind.cpp` | High-resolution `clock` and `frame_timer`, variable-size compact ECS snapshot ring buffer, independent rewind speed accumulator, 64-byte cache-line-aligned tick-stamped `timeline_log` (auto-truncated on rewind), and instant RAM save-state slots. |
| **Event Bus** | `event.cpp` | Type-erased, allocation-free deferred event queue (56-byte max POD payload) with typed publish/subscribe (`event::collision`, `event::sound`, or custom game events). |
| **PRNG & Noise** | `random.hpp` | Snapshottable 16-byte PCG32 deterministic PRNG (`rng`, `soul::random`) seeded from OS entropy or explicit seed, plus stateless, thread-safe 1D/2D Perlin and fBm noise (`soul::noise`). |
| **Input (HID)** | `input.cpp` | Logical & camera-synced world mouse coordinates, software `cursor` tag, up to 4 hot-pluggable gamepads (Steam Deck friendly scaled radial deadzones + haptic rumble), and UTF-8 text input (`hid::text`). |
| **Persistence** | `persistence.cpp`, `storage.hpp` | Versioned binary POD storage with CRC32 integrity verification (`save_data` / `load_data`), human-readable key-value `.cfg` files (`config_store` / `kv::`), and persistent binary save states (`save_state_file` / `load_state_file`). |
| **DevTools Overlay** | `debug.cpp` | Isolated via `SOUL_DEVTOOLS` (zero runtime cost in `release`, available in `debug` and `profile`): embedded 5×7 pixel font, bottom status bar (FPS, `frame_ms`, entity count, tick, time scale, snapshot count), 5 live arena memory gauges, spatial grid, collider/trigger bounds, and cyan hierarchy links. |

## 3. ECS Components & Contexts

All engine components use concise single-word names and are registered automatically at world setup (20 of 64 signature slots, leaving 44 slots for game code).

### Core Components & Tags

| Domain | Components / Tags | Role |
| :--- | :--- | :--- |
| **Spatial & Hierarchy** | `viewport`, `transform`, `local`, `relationship`, `velocity` | Camera projection, world pose, local parent-relative offset, intrusive tree links, and linear motion. |
| **Physics & Collisions** | `collider`, `body`, `trigger` *(tag)* | Orthogonal composition: `collider + body` (solid), `collider + trigger` (sensor volume), with `imass == 0` for static obstacles. |
| **2D Rendering** | `sprite`, `region`, `material`, `parallax`, `canvas`, `animator`, `text`, `ui` *(tag)*, `hidden` *(tag)*, `cursor` *(tag)* | Lean visual sprites/text extended via cold traits (spritesheets, blend/filter modes, parallax scroll, FBO routing, HUD space, software cursor). |
| **Audio** | `listener`, `emitter` | 2D spatial audio listener and persistent entity-bound sound source. |

### Built-in Contexts & Events

* **Configuration (`cfg::`):** `cfg::window`, `cfg::physics`.
* **Simulation:** `time_metrics`, `rng` *(snapshottable)*.
* **HID (`hid::`):** `hid::mouse`, `hid::gamepads`, `hid::text`.
* **Events (`event::`):** `event::collision`, `event::sound`.

## 4. Supported Platforms & Build Profiles

SOUL shares the same multi-profile GCC / MinGW-w64 build pipeline as **VOID**, with three distinct build modes decoupling compiler optimizations from developer tooling:

| Mode | Flags | `SOUL_DEVTOOLS` | Use Case |
| :--- | :--- | :---: | :--- |
| `debug` *(default)* | `-Og -g` | `1` | Daily development with assertions, GDB symbols, and debug overlay. |
| `profile` | `-O2 -g -DNDEBUG` + hardening | `1` | Performance profiling with full optimizations and live FPS/arena overlay. |
| `release` | `-O2 -g -DNDEBUG` + hardening | `0` | Shipping build; all devtools code is compiled out completely (`-mwindows` on Windows). |

| Target OS | Architectures | `legacy` Profile | `enhanced` Profile | Toolchain |
| :--- | :--- | :--- | :--- | :--- |
| **Linux** | `x86_64`, `x86` | `glibc 2.17` | `glibc 2.31+` | GCC (`g++`, C++20) |
| **Windows** | `x86_64`, `x86` | `msvcrt` | `ucrt` | MinGW-w64 GCC |

Dependencies (`libVOID`, `SDL2`, `SDL2_image`, `SDL2_mixer`) and the relocatable launcher stub are resolved automatically from `vendor/`.

## 5. Building, Running & Packaging

### Common Commands

```bash
# Inspect resolved toolchain, directories, and flags
make info

# Build executable, shared library (libSOUL.so / SOUL.dll), and stub launcher
make all

# Build in profile mode (optimized + DevTools enabled) or release mode
make profile
make MODE=release all

# Cross-compile for Windows x86_64 (UCRT) in release mode from Linux
make OS=windows ARCH=x86_64 RUNTIME=ucrt TAG=enhanced MODE=release all

# Run the built binary (uses Wine automatically when cross-compiling Windows on Linux)
make run
make run MODE=profile
make run ARGS="--width 1600 --height 900 --memory 16"

# Package a self-contained distribution and .zip / .tar.gz archives in dist/
make release

# Cleanup targets
make clean      # Remove objects/deps for current target & mode
make fclean     # Remove entire build tree for current target
make distclean  # Remove dist/ archives
make purge      # Remove both build/ and dist/
```

### Runtime CLI Overrides

The engine binary natively parses optional command-line overrides before arena allocation:

```bash
./build/linux-x86_64/bin/SOUL --width 1920 --height 1080 --memory 16
```

### Playground DevTools Controls (`src/main.cpp`)

When built with `SOUL_DEVTOOLS=1` (`debug` or `profile`), the built-in playground binds:

* `TAB` — Toggle debug overlay (spatial grid, colliders/triggers, hierarchy links, bottom status bar & arena gauges)
* `T` — Toggle camera tracking
* `R` *(hold)* — Time Rewind
* `F1` / `F2` — Quick Save / Load State (RAM slot 0)
* `F11` / `F12` — Save / Load State (disk file `quicksave.soul`)
* `0` / `1` / `2` — Pause / Halve / Double simulation `time_scale`
* `3` / `4` — Halve / Double `rewind_speed`

## 6. Minimal Quickstart (C++20)

```cpp
#include "soul.hpp"
#include "components.hpp"

using namespace soul;

static void on_fixed_update(registry& world, const float) {
    const auto [mx, my] = world.get_context<hid::mouse>().world_pos;
    for (const entity p : world.get_view<controller::player, transform>()) {
        auto& tr = world.get_component<transform>(p);
        tr.rotation.z = std::atan2(my - tr.position.y, mx - tr.position.x) * 57.2957795f;
    }
}

int main(const int argc, char* argv[]) {
    auto app = init(argc, argv, {
        .title = "SOUL Quickstart",
        .window_width = 1280,
        .window_height = 720,
        .memory_size = 8 * MiB,
        .max_entities = 512,
        .rewind_buffer_size = 2 * MiB,
        .save_state_slots = 2
    });

    registry& world = vessel::get_world();
    world.register_component<controller::player>();

    const entity player = world.create_entity();
    world.add_component(player, controller::player{});
    world.add_component(player, transform{});
    world.add_component(player, velocity{ .speed = 8.0f });
    world.add_component(player, collider{ .dimension = {.x = 1.0f, .y = 1.0f} });
    world.add_component(player, body{ .imass = 1.0f });
    world.add_component(player, sprite{
        .tint = {.r = 0.25f, .g = 0.85f, .b = 0.55f, .a = 1.0f},
        .dimension = {.x = 1.0f, .y = 1.0f}
    });

    app.set_update(on_fixed_update);
    app.run();
    return 0;
}
```

## 7. Project Structure

```text
SOUL/
├── include/
│   ├── souldef.hpp       # Primitive types, constants, bitmask flags, HID enums
│   ├── math.hpp          # Vector & color POD math primitives
│   ├── random.hpp        # Deterministic PCG32 PRNG & stateless Perlin/fBm noise
│   ├── storage.hpp       # Zero-alloc POD config_store & kv:: helpers
│   ├── components.hpp    # Pure POD ECS components, tags, contexts, events & DOD guidelines
│   └── soul.hpp          # Public C++20 API (registry, event_bus, timeline_log, vessel)
├── src/
│   ├── vessel.cpp        # Engine facade, arena partitioning, fixed/frame loop
│   ├── ecs.cpp           # Sparse-set ECS registry & compact snapshots
│   ├── event.cpp         # Type-erased deferred event bus
│   ├── job.cpp           # Lock-free multi-threaded job system
│   ├── time.cpp          # High-resolution clock & fixed-timestep accumulator
│   ├── rewind.cpp        # Snapshot ring buffer, RAM save-state slots & timeline_log
│   ├── persistence.cpp   # CRC32 binary data, .cfg files & disk save states
│   ├── input.cpp         # Mouse, gamepad/Steam Deck & UTF-8 text polling
│   ├── physics.cpp       # Motion integration (world & local space)
│   ├── hierarchy.cpp     # Intrusive scene graph propagation & cascade destroy
│   ├── scene.cpp         # Spatial hash grid broadphase
│   ├── collision.cpp     # Multithreaded AABB narrowphase & impulse resolution
│   ├── camera.cpp        # Viewport tracking
│   ├── asset.cpp         # Ref-counted textures, streaming pixels, FBOs & audio assets
│   ├── animation.cpp     # Spritesheet frame animator
│   ├── render.cpp        # Z-sorted world/UI & declarative FBO passes
│   ├── audio.cpp         # 2D spatial audio & music controller
│   ├── debug.cpp         # SOUL_DEVTOOLS world overlay & arena status bar
│   └── main.cpp          # Built-in playground & feature showcase
├── vendor/               # Pre-compiled VOID & SDL2 libraries/headers per target triplet
├── assets/               # Playground assets
└── Makefile              # Multi-target / multi-profile build & release pipeline
```

## 8. Development Roadmap

### `v0.1.x` — Deterministic 2D Core & Gameplay Validation *(Current Beta)*

* [x] Pure DOD ECS with 64-bit signatures, hot/cold splitting, zero-byte tags, and hierarchical VOID arenas.
* [x] Lock-free job system, spatial hash grid, and multithreaded AABB collision solver with solid/trigger composition.
* [x] Z-sorted 2D renderer, spritesheets, `animator`, `material` blend/filter states, `parallax`, bitmap typography, pixel streaming, and declarative FBO `canvas` targets.
* [x] 2D spatial audio, deterministic PCG32 PRNG & Perlin/fBm noise, fixed-timestep loop, Time Rewind, `timeline_log`, and RAM/disk Save States.
* [x] Advanced HID (mouse, 4 gamepads / Steam Deck, UTF-8 text, software cursor), intrusive scene graph (`hierarchy`), `SOUL_DEVTOOLS` overlay, and CRC32/`.cfg` persistence.
* [ ] **Live Gameplay Hot-Reloading (`game.dll` / `libgame.so`):** Load/reload gameplay modules via `void_library_*` while preserving live ECS world state across reloads.

### `v0.2.0` — Native OpenGL Rendering, Shaders & Build Evolution *(Next Major)*

* [ ] **VOID `v0.2.0` Backend Migration:** Leverage VOID's native OpenGL/OpenAL stack for custom GLSL shaders, instanced sprite batching, post-processing pipelines, and FreeType vector typography.
* [ ] **CMake & Clang Support:** Add first-class CMake integration and Clang/LLVM builds alongside GCC.
* [ ] **ARM64 Targets:** Extend desktop and handheld support to Linux/Windows `arm64`.

### Long-Term Horizon

* [ ] **2D Physics Extensions:** Rotated bounding boxes (OBB), circle colliders, raycasting, and broadphase sleeping.
* [ ] **Deterministic Replay Files:** Input-stream recording on top of `timeline_log` and `rng` for tiny shareable replays.
* [ ] **Editor & Inspector Tooling:** Live entity/component inspection and asset hot-reloading.

## 9. License

The **SOUL** engine is distributed under the **GNU General Public License v3.0 (GPL-3.0)**.