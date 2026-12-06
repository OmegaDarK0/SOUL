# SOUL Engine (`v0.1.0-beta`)

*Lire dans d'autres langues : [English](README.md)*

**SOUL** est un moteur de jeu 2D déterministe haute performance développé en **C++20** (« C with classes ») et distribué sous licence **GPL-3.0**. Construit directement au-dessus de la couche d'abstraction matérielle C17 **VOID**, SOUL applique strictement le **Data-Oriented Design (DOD)**, un modèle zéro-allocation sur le tas dans la boucle de simulation, et une séparation chaud/froid des composants pour maximiser l'efficacité du cache CPU.

## 1. Philosophie & Architecture

SOUL sépare la simulation déterministe haut niveau des mécaniques matérielles et OS prises en charge par **VOID** :

* **ECS 100 % DOD :** Les entités sont des identifiants 32 bits associés à des masques binaires 64 bits (`MAX_COMPONENTS = 64`, `MAX_CONTEXTS = 32`) et des pools contigus (*sparse sets*). Chaque composant et contexte est vérifié à la compilation comme un POD trivialement copiable (`std::is_trivially_copyable_v<T>`) sans aucune méthode membre.
* **Séparation Chaud / Froid & Tags 0-octet :** Les composants chauds (`transform`, `velocity`, `collider`, `sprite`) restent minimaux et denses en cache. Les attributs optionnels (`region`, `material`, `parallax`, `canvas`, `local`, `relationship`) vivent dans des composants froids, tandis que les états (`ui`, `hidden`, `trigger`, `cursor`) utilisent des structures tags vides de 0 octet pour un filtrage $O(1)$ par masque binaire.
* **Arènes Linéaires Hiérarchiques :** Zéro `new`/`delete` dans la boucle de jeu. La mémoire provient d'une unique réservation racine VOID découpée en arènes dédiées (`ENGINE`, `WORLD`, `STAGE`, `FRAME`), avec réinitialisation $O(1)$ par frame et resets ciblés (`reset_stage`, `reset_world`).
* **Boucle Déterministe à Pas Fixe :** Physique, collisions, événements, hiérarchie et animations s'exécutent à pas fixe (`set_update`), découplés du rendu et de la lecture des entrées (`set_frame_update`), avec gestion indépendante de `time_scale` (pause, ralenti, avance rapide) et `rewind_speed`.
* **Façade Publique Propre (`vessel`) :** Tous les services du moteur sont exposés derrière `SOUL_API` sans jamais exposer `void.h` ni de headers tiers (`SDL2`) au code jeu.

## 2. Vue d'ensemble des sous-systèmes

| Module | Fichiers sources | Fonctionnalités clés |
| :--- | :--- | :--- |
| **Façade Cœur** | `vessel.cpp`, `soul.hpp` | Cycle de vie du moteur, découpage des arènes, orchestration de la boucle fixe/frame et API statique unifiée (`soul::vessel`). |
| **Registre ECS** | `ecs.cpp` | Pools *sparse-set*, vues par signature 64 bits (`get_view<...>()`), destruction différée (`queue_destroy` / `flush_destroyed`), contextes singletons typés (`snapshottable` optionnel), snapshots compacts (entrées actives uniquement) et hachage de schéma FNV-1a. |
| **Graphe de Scène** | `hierarchy.cpp` | Arbre intrusif zéro-allocation (`relationship` + `local`), propagation itérative descendante ($T_{\text{monde}} = T_{\text{parent}} \times T_{\text{local}}$), héritage sélectif (`hierarchy_flags`), conservation de pose monde à l'attachement, détection de cycles et `cascade_destroy`. |
| **Physique & Collisions** | `physics.cpp`, `scene.cpp`, `collision.cpp` | Grille spatiale de hachage (*broadphase*), détection AABB multithreadée *lock-free* (dispatchée via `job.cpp`), résolution par impulsions (masse/rebond), bornes du monde et zones `trigger` non bloquantes. |
| **Job System** | `job.cpp` | Pool de workers multithreadé *lock-free* basé sur les primitives atomiques de VOID pour saturer les cœurs CPU disponibles. |
| **Rendu 2D & VFX** | `render.cpp`, `animation.cpp`, `asset.cpp` | File de commandes triée en Z, régions de spritesheets & `animator`, surcharges de blend/filtre (`material`), calques `parallax`, espace écran logique (`ui`), typographie bitmap (`text` / `font`), streaming de pixels et cibles FBO hors écran déclaratives (`canvas`). |
| **Audio Spatial** | `audio.cpp` | Effets sonores 2D spatialisés par événements (`event::sound`) avec cooldown anti-spam, `listener` prioritaire (atténuation par distance et vitesse du son optionnelle), sources persistantes `emitter` et gestion/fondu de musiques. |
| **Temps, Rewind & Timeline** | `time.cpp`, `rewind.cpp` | Horloge haute résolution (`clock`, `frame_timer`), buffer circulaire de snapshots ECS compacts à taille variable, accumulateur de rewind indépendant, `timeline_log` horodaté par tick aligné sur 64 octets (tronqué automatiquement au rewind) et slots de Save State instantanés en RAM. |
| **Bus d'Événements** | `event.cpp` | File d'événements différée *type-erased* zéro-allocation (payload POD max 56 octets) avec publication/abonnement typé (`event::collision`, `event::sound`, ou événements jeu). |
| **PRNG & Bruit** | `random.hpp` | PRNG déterministe PCG32 de 16 octets snapshottable (`rng`, `soul::random`) amorcé par entropie OS ou graine explicite, plus bruit cohérent Perlin 1D/2D et fBm *stateless* et *thread-safe* (`soul::noise`). |
| **Entrées (HID)** | `input.cpp` | Coordonnées souris logiques et monde synchronisées à la caméra, tag `cursor` logiciel, jusqu'à 4 manettes *hot-plug* (deadzone radiale lissée compatible Steam Deck + vibrations) et saisie texte UTF-8 (`hid::text`). |
| **Persistance** | `persistence.cpp`, `storage.hpp` | Stockage binaire POD versionné avec intégrité CRC32 (`save_data` / `load_data`), fichiers `.cfg` clé/valeur lisibles (`config_store` / `kv::`) et Save States binaires sur disque (`save_state_file` / `load_state_file`). |
| **Overlay DevTools** | `debug.cpp` | Isolé via `SOUL_DEVTOOLS` (coût nul en `release`, actif en `debug` et `profile`) : police pixel 5×7 embarquée, barre d'état en bas d'écran (FPS, `frame_ms`, entités, tick, vitesse, snapshots), 5 jauges mémoire d'arènes en direct, grille spatiale, hitboxes et liens hiérarchiques cyan. |

## 3. Composants & Contextes ECS

Tous les composants moteur portent un nom concis en un seul mot et sont enregistrés automatiquement au démarrage (20 emplacements utilisés sur 64, laissant 44 emplacements au jeu).

### Composants & Tags du moteur

| Domaine | Composants / Tags | Rôle |
| :--- | :--- | :--- |
| **Spatial & Hiérarchie** | `viewport`, `transform`, `local`, `relationship`, `velocity` | Projection caméra, pose monde, offset local relatif au parent, liens d'arbre intrusifs et mouvement linéaire. |
| **Physique & Collisions** | `collider`, `body`, `trigger` *(tag)* | Composition orthogonale : `collider + body` (solide), `collider + trigger` (capteur), avec `imass == 0` pour les obstacles statiques. |
| **Rendu 2D** | `sprite`, `region`, `material`, `parallax`, `canvas`, `animator`, `text`, `ui` *(tag)*, `hidden` *(tag)*, `cursor` *(tag)* | Sprites/textes légers étendus par composants froids (spritesheets, blend/filtre, parallaxe, routage FBO, HUD, curseur logiciel). |
| **Audio** | `listener`, `emitter` | Auditeur audio spatial 2D et source sonore persistante liée à une entité. |

### Contextes & Événements intégrés

* **Configuration (`cfg::`) :** `cfg::window`, `cfg::physics`.
* **Simulation :** `time_metrics`, `rng` *(snapshottable)*.
* **HID (`hid::`) :** `hid::mouse`, `hid::gamepads`, `hid::text`.
* **Événements (`event::`) :** `event::collision`, `event::sound`.

## 4. Plateformes supportées & Profils de build

SOUL partage la même chaîne de compilation multi-profils GCC / MinGW-w64 que **VOID**, avec trois modes dissociant optimisations compilateur et outils développeur :

| Mode | Flags | `SOUL_DEVTOOLS` | Usage |
| :--- | :--- | :---: | :--- |
| `debug` *(défaut)* | `-Og -g` | `1` | Développement quotidien avec assertions, symboles GDB et overlay debug. |
| `profile` | `-O2 -g -DNDEBUG` + durcissement | `1` | Profilage performances avec optimisations complètes et barre FPS/arènes active. |
| `release` | `-O2 -g -DNDEBUG` + durcissement | `0` | Build final ; tout le code devtools est éliminé à la compilation (`-mwindows` sous Windows). |

| OS cible | Architectures | Profil `legacy` | Profil `enhanced` | Compilateur |
| :--- | :--- | :--- | :--- | :--- |
| **Linux** | `x86_64`, `x86` | `glibc 2.17` | `glibc 2.31+` | GCC (`g++`, C++20) |
| **Windows** | `x86_64`, `x86` | `msvcrt` | `ucrt` | MinGW-w64 GCC |

Les dépendances (`libVOID`, `SDL2`, `SDL2_image`, `SDL2_mixer`) et le lanceur relocalisable sont résolus automatiquement depuis `vendor/`.

## 5. Compilation, Exécution & Packaging

### Commandes courantes

```bash
# Afficher la toolchain, les répertoires et les flags résolus
make info

# Compiler l'exécutable, la bibliothèque partagée (libSOUL.so / SOUL.dll) et le lanceur
make all

# Compiler en mode profile (optimisé + DevTools actifs) ou release
make profile
make MODE=release all

# Cross-compiler pour Windows x86_64 (UCRT) en release depuis Linux
make OS=windows ARCH=x86_64 RUNTIME=ucrt TAG=enhanced MODE=release all

# Lancer le binaire (utilise Wine automatiquement en cross-compilation Windows)
make run
make run MODE=profile
make run ARGS="--width 1600 --height 900 --memory 16"

# Générer un paquet autonome et les archives .zip / .tar.gz dans dist/
make release

# Nettoyage
make clean      # Supprime les objets/dépendances pour la cible & le mode courants
make fclean     # Supprime tout le dossier de build de la cible courante
make distclean  # Supprime les archives dist/
make purge      # Supprime build/ et dist/
```

### Surcharges CLI au lancement

Le moteur reconnaît nativement les paramètres suivants avant l'allocation des arènes :

```bash
./build/linux-x86_64/bin/SOUL --width 1920 --height 1080 --memory 16
```

### Raccourcis DevTools du Playground (`src/main.cpp`)

Lorsque `SOUL_DEVTOOLS=1` (`debug` ou `profile`), le playground intégré associe :

* `TAB` — Activer/désactiver l'overlay debug (grille spatiale, colliders/triggers, liens hiérarchiques, barre d'état & jauges d'arènes)
* `T` — Activer/désactiver le suivi caméra
* `R` *(maintenir)* — Time Rewind
* `F1` / `F2` — Save / Load State rapide (slot RAM 0)
* `F11` / `F12` — Save / Load State (fichier disque `quicksave.soul`)
* `0` / `1` / `2` — Pause / Diviser / Doubler la vitesse de simulation (`time_scale`)
* `3` / `4` — Diviser / Doubler la vitesse de rembobinage (`rewind_speed`)

## 6. Démarrage rapide (C++20)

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

## 7. Structure du projet

```text
SOUL/
├── include/
│   ├── souldef.hpp       # Types primitifs, constantes, bitflags, enums HID
│   ├── math.hpp          # Primitives mathématiques POD (vecteurs & couleurs)
│   ├── random.hpp        # PRNG PCG32 déterministe & bruit Perlin/fBm stateless
│   ├── storage.hpp       # Table config_store POD zéro-allocation & helpers kv::
│   ├── components.hpp    # Composants ECS POD, tags, contextes, événements & règles DOD
│   └── soul.hpp          # API publique C++20 (registry, event_bus, timeline_log, vessel)
├── src/
│   ├── vessel.cpp        # Façade moteur, découpage d'arènes, boucle fixe/frame
│   ├── ecs.cpp           # Registre ECS sparse-set & snapshots compacts
│   ├── event.cpp         # Bus d'événements différé type-erased
│   ├── job.cpp           # Job System multithreadé lock-free
│   ├── time.cpp          # Horloge haute résolution & accumulateur pas fixe
│   ├── rewind.cpp        # Ring buffer de snapshots, slots RAM & timeline_log
│   ├── persistence.cpp   # Données binaires CRC32, fichiers .cfg & Save States disque
│   ├── input.cpp         # Lecture souris, manettes/Steam Deck & saisie UTF-8
│   ├── physics.cpp       # Intégration du mouvement (monde & espace local)
│   ├── hierarchy.cpp     # Graphe de scène intrusif & destruction en cascade
│   ├── scene.cpp         # Grille spatiale (broadphase)
│   ├── collision.cpp     # Détection AABB multithreadée & résolution par impulsions
│   ├── camera.cpp        # Suivi caméra (viewport)
│   ├── asset.cpp         # Textures ref-countées, streaming pixels, FBO & assets audio
│   ├── animation.cpp     # Animateur de spritesheets
│   ├── render.cpp        # Rendu monde/UI trié en Z & passes FBO déclaratives
│   ├── audio.cpp         # Audio spatial 2D & contrôleur de musique
│   ├── debug.cpp         # Overlay monde SOUL_DEVTOOLS & barre d'état d'arènes
│   └── main.cpp          # Playground intégré & vitrine des fonctionnalités
├── vendor/               # Bibliothèques/headers VOID & SDL2 précompilés par triplet
├── assets/               # Assets du playground
└── Makefile              # Pipeline de compilation & packaging multi-cibles / multi-profils
```

## 8. Feuille de route

### `v0.1.x` — Cœur 2D Déterministe & Validation Gameplay *(Bêta actuelle)*

* [x] ECS 100 % DOD (signatures 64 bits, séparation chaud/froid, tags 0-octet) et arènes hiérarchiques VOID.
* [x] Job System *lock-free*, grille spatiale et solveur de collisions AABB multithreadé (`body` / `trigger`).
* [x] Rendu 2D trié en Z, spritesheets, `animator`, états `material`, `parallax`, typographie bitmap, streaming de pixels et cibles FBO `canvas`.
* [x] Audio spatial 2D, PRNG PCG32 déterministe & bruit Perlin/fBm, boucle à pas fixe, Time Rewind, `timeline_log` et Save States RAM/disque.
* [x] Entrées avancées (souris, 4 manettes / Steam Deck, saisie UTF-8, curseur logiciel), graphe de scène (`hierarchy`), overlay `SOUL_DEVTOOLS` et persistance CRC32/`.cfg`.
* [ ] **Hot-Reload Gameplay (`game.dll` / `libgame.so`) :** Chargement/rechargement à chaud de modules de jeu via `void_library_*` en préservant l'état ECS vivant.

### `v0.2.0` — Rendu OpenGL Natif, Shaders & Évolution du Build *(Prochaine majeure)*

* [ ] **Migration backend VOID `v0.2.0` :** Exploitation de la pile OpenGL/OpenAL native de VOID pour les shaders GLSL personnalisés, le batching instancié, le post-processing et la typographie vectorielle FreeType.
* [ ] **Support CMake & Clang :** Intégration CMake et compilation Clang/LLVM aux côtés de GCC.
* [ ] **Cibles ARM64 :** Extension du support desktop et consoles portables vers Linux/Windows `arm64`.

### Horizon long terme

* [ ] **Extensions physique 2D :** Boîtes orientées (OBB), cercles, raycasting et mise en veille (*sleeping*).
* [ ] **Fichiers de Replay Déterministes :** Enregistrement du flux d'entrées au-dessus de `timeline_log` et `rng` pour des replays ultra-compacts.
* [ ] **Outils d'édition & Inspecteur :** Inspection en direct des entités/composants et rechargement à chaud des assets.

## 9. Licence

Le moteur **SOUL** est distribué sous la licence **GNU General Public License v3.0 (GPL-3.0)**.