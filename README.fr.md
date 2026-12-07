# Moteur SOUL (`v0.1.0-beta`)

*Lire dans d'autres langues : [English](README.md)*

**SOUL** est un moteur de jeu 2D déterministe et haute performance écrit en **C++20** (« C with classes »), distribué sous licence **GPL-3.0** et bâti directement sur la couche d'abstraction plateforme (PAL) C17 **VOID**. SOUL repose sur une architecture modulaire **Hôte / Shard** : le moteur s'exécute comme un hôte runtime déterministe (`vessel`) qui lie dynamiquement des bibliothèques de gameplay et d'outils (**Shards** : `.so` / `.dll`) avec rechargement à chaud (*hot-reload*), *Data-Oriented Design* (DOD) strict et zéro allocation tas (*heap*) dans la boucle de simulation.

## 1. Philosophie & Architecture Fondamentale

SOUL trace une frontière nette entre la couche plateforme (**VOID**), l'orchestration runtime déterministe (**SOUL**) et la logique de jeu ou d'outillage (**Shards**) :

* **Découplage Hôte / Shard :** Les jeux et outils d'édition se compilent comme des bibliothèques partagées standards (`.so` / `.dll`) liées à l'hôte SOUL (`vessel`). En mode `release` (`SOUL_DEVTOOLS=0`), tout le code du bac à sable intégré et de débogage est entièrement exclu à la compilation : `SOUL` / `SOUL.exe` devient une pure coquille hôte vide.
* **Zéro Allocation Tas & Arènes Hiérarchiques :** Aucun `new`/`delete` dans la boucle de simulation. Une unique réservation de mémoire virtuelle OS via VOID (`ROOT_MASTER`) est découpée en arènes déterministes (`ENGINE`, `WORLD`, `STAGE`, `FRAME`), complétées par des tampons dédiés au rewind et aux save-states RAM, avec réinitialisation en O(1) par frame (`FRAME`) et resets scopés (`reset_stage`, `reset_world`).
* **ECS DOD Pur & Séparation Hot/Cold :** Les entités sont des identifiants 32 bits adossés à des signatures bitmask 64 bits (`MAX_COMPONENTS = 64`, `MAX_CONTEXTS = 32`). Chaque composant et contexte est vérifié à la compilation comme POD trivialement copiable (`std::is_trivially_copyable_v<T>`). Les données chaudes restent denses en cache, les traits rares vivent dans des composants froids, et les drapeaux d'état utilisent des tags de 0 octet.
* **Boucle Déterministe à Pas Fixe :** Physique, collisions, événements, hiérarchie et animations s'exécutent à pas fixe (`fixed_dt = 1/60`, rattrapage borné) découplé du rendu variable, avec `time_scale` et `rewind_speed` indépendants.
* **Façade Publique Opaque (`vessel`) :** Expose l'ensemble des services moteur derrière `SOUL_API` à travers 6 en-têtes publics (`include/`) sans jamais exposer `void.h` ni `SDL2` au code jeu.

## 2. Plongée Architecturale : La Particularité de Chaque Brique

Plutôt qu'un catalogue superficiel de fonctionnalités, chaque sous-système de `src/` incarne des partis pris techniques pensés pour le cache CPU, le déterminisme et le hot-reload :

### Shards Dynamiques & Hot-Reload Prime/Echo (`shard.cpp`, `shard.hpp`, `vessel.cpp`, `main.cpp`)
* **Contrat Déclaratif :** Les shards exportent leur descripteur (`shard_api`, `SHARD_API_VERSION = 1`) via la macro déclarative `SOUL_SHARD_DEFINE({ ... })`, qui génère `extern "C" soul_shard_manifest()`.
* **Cycle de Vie & Contrôle :** Pilotés par `vessel::bind_shard()`, `unbind_shard()`, `set_shard_dormant()` et `is_shard_dormant()`, avec drapeaux `shard_flags` (`hot_reload`, `simulation`, `tool`) et hooks (`on_init`, `on_reload`, `on_unload`, `on_fixed_update`, `on_frame_update`, `on_shutdown`).
* **Staging Ping-Pong (`prime` / `echo`) :** Lorsque `SOUL_DEVTOOLS=1`, SOUL surveille `mtime` toutes les 250 ms (en attendant un cycle stable pour laisser l'éditeur de liens finir d'écrire) et copie le binaire en alternance vers `./<nom>.prime.shard` et `./<nom>.echo.shard`. Cette bascule contourne le verrouillage de DLL sous Windows et le cache de chemins de `dlopen` sous Linux. En `release`, les bibliothèques sont chargées directement sans aucun fichier temporaire.
* **Nettoyage Automatique par Propriétaire :** Les abonnements d'événements et commandes console enregistrés durant `on_init` ou `on_reload` sont marqués avec l'ID du shard et automatiquement désinscrits au déchargement/rechargement, éliminant tout pointeur de fonction pendouillant.
* **Discipline Hot-Reload :** Tout état mutable du jeu doit vivre dans les composants et contextes ECS (évitez les variables `static` non constantes dans les shards). Tout changement de taille ou d'alignement d'un composant/contexte au rechargement est détecté et journalisé.

### Registre ECS DOD & Identité de Type Cross-DLL (`ecs.cpp`, `components.hpp`, `memory.hpp`)
* **Pools Sparse-Set Contigus :** Alloués directement dans l'arène `WORLD` pour une itération dense et une suppression *swap-and-pop* en O(1).
* **Identité de Type Cross-DLL/SO :** Résout des identifiants identiques de composants, contextes, événements et enregistrements entre l'hôte et les shards par hachage FNV-1a 64 bits des signatures de fonctions du compilateur (`__PRETTY_FUNCTION__` / `__FUNCSIG__`).
* **Destruction Différée & Snapshots Compacts :** `queue_destroy` / `flush_destroyed` évitent l'invalidation d'itérateurs ; les contextes singletons typés disposent d'un opt-in `snapshottable` ; les snapshots ne sérialisent que les entités actives et sont protégés par un hash d'intégrité FNV-1a (`get_snapshot_schema()`).

### Time Rewind, Journal Timeline 64 Octets & Save-States RAM (`rewind.cpp`, `time.cpp`)
* **Ring Buffer de Snapshots à Taille Variable :** Stocke des snapshots ECS compacts avec éviction circulaire par chevauchement d'intervalles et vitesse `rewind_speed` indépendante (`0.1x`–`8.0x`).
* **Timeline Log Aligné sur Ligne de Cache (64 octets) :** `timeline_log` enregistre des événements POD horodatés par tick (`48` octets max) dans des entrées `timeline_entry` alignées sur 64 octets, automatiquement tronquées (`truncate_after`) lors d'un retour arrière.
* **Slots Save-State RAM Instantanés :** Slots pré-alloués en RAM partageant exactement le même format binaire (`"SOUL"` + hash de schéma) que les sauvegardes sur disque.

### Architecture de Persistance à Trois Niveaux (`persistence.cpp`, `storage.hpp`)

SOUL distingue trois mécanismes de sauvegarde selon la durée de vie et la lisibilité souhaitées :

| Mécanisme | API Publique | Format & Intégrité | Cas d'Usage Idéal |
| :--- | :--- | :--- | :--- |
| **POD Binaire Versionné** | `save_data<T>` / `load_data<T>` | Magic `"SDAT"`, contrôle de version, taille exacte du payload, somme **CRC32** | Progression joueur, statistiques, déblocages, profils |
| **Configuration Lisible** | `save_config` / `load_config` (`config_store`, `kv::`) | Clé-valeur `.ini`/`.cfg` à capacité fixe sans allocation (+ `load_config_boot` sur pile avant l'init des arènes) | Réglages utilisateur, options audio/vidéo, contrôles |
| **Save-State Monde Complet** | `save_state_file` / `load_state_file` | ECS compact + contextes `snapshottable` + `timeline_log` + tick, vérifiés par magic `"SOUL"` & hash FNV-1a | Sauvegardes en cours de partie, quicksaves, captures de bugs |

> **La Règle de l'Arène `FRAME` :** Toute sérialisation et désérialisation disque s'effectue dans un `arena_scope` temporaire sur l'arène `FRAME` (vérifiée au préalable contre l'espace libre). Dimensionnez toujours `frame_memory_size` pour contenir votre plus gros fichier ou état sauvegardé.

### Bus d'Événements Différé Lock-Free (`event.cpp`)
* **Ring Buffer MPSC Aligné sur 64 Octets :** File lock-free de capacité puissance de deux basée sur des `event_slot` alignés sur 64 octets (payload POD de `56` octets max). Les threads workers (ex. collisions) publient en parallèle en toute sécurité tandis que `dispatch()` exécute les callbacks de manière déterministe sur le thread principal, avec désinscription automatique par shard.

### Solveur de Collisions Multithreadé & Grille Spatiale (`physics.cpp`, `scene.cpp`, `collision.cpp`, `job.cpp`)
* **Broadphase + Snapshot de Positions :** Grille de hachage spatial couplée à un instantané des positions alloué sur l'arène `FRAME` à chaque pas fixe.
* **Multithreading Adaptatif :** La narrowphase AABB tourne en monothread pour les petits volumes et bascule automatiquement en blocs distribués sur le pool de workers lock-free `job` à partir de `MULTITHREAD_THRESHOLD = 32` entités dynamiques actives.
* **Composition Orthogonale :** Combinez `collider + body` pour des solides avec impulsions (`imass`, `bounciness` ; `imass == 0` pour les obstacles statiques) ou `collider + trigger` pour des volumes capteurs non bloquants, avec confinement automatique aux bornes du monde.

### Graphe de Scène Intrusif Zéro-Allocation (`hierarchy.cpp`)
* **Arbre Doublement Chaîné Intrusif :** Reposant uniquement sur les composants `relationship` et `local`, sans aucune allocation tas.
* **Propagation Itérative & Sécurité :** Propagation descendante (profondeur max 32, détection de cycles intégrée), héritage sélectif via `hierarchy_flags` (`inherit_pos`, `inherit_rot`, `inherit_scale`, `cascade_destroy`) et préservation exacte de la pose monde (`keep_world_transform`) lors de `vessel::attach()`.

### Rendu 2D Trié en Z, FBO Déclaratifs & Assets Générationnels (`render.cpp`, `asset.cpp`, `animation.cpp`)
* **Pools d'Assets Générationnels :** `asset_pool<T>` gère des handles générationnels à comptage de références et déduplication par nom pour les textures, sons, musiques, textures de streaming et cibles FBO.
* **Passes FBO Déclaratives :** Ajoutez un composant `canvas` pour router n'importe quelle entité vers un FBO hors-écran (`configure_render_target` avec auto-clear), rendu par tri stable en Z (`std::stable_sort`), `region` de spritesheet + `animator`, surcharges `material` (blend/filter), `parallax` et `text` bitmap.

### Console de Commandes Unifiée & Hiérarchie de Boot (`console.cpp`, `vessel.cpp`, `main.cpp`)
* **Priorité Déterministe :** `Défauts < settings.ini < autoexec.cfg < CLI`.
* **Dispatcher Zéro-Alloc :** Gère les arguments entre guillemets, les drapeaux CLI (`--shard`, `--config`, `--exec`, `+cmd`), une invite terminal interactive non-bloquante en `SOUL_DEVTOOLS=1`, les commandes intégrées (`help`, `mem`, `debug`, `time_scale`, `rewind_speed`, `save_state`, `load_state`, `reset_stage`, `reset_world`, `exec`, gestion des shards) et un préfixe `!` réservé à une future VM de scripting (`set_script_handler`).

### Overlay DevTools Autonome à Coût Nul (`debug.cpp`)
* **Compilé à Zéro Coût en Release :** Totalement absent du binaire lorsque `SOUL_DEVTOOLS=0`.
* **Police Bitmap 5×7 Embarquée :** 48 glyphes générés directement en RAM — aucun fichier de police externe requis. Affiche la grille spatiale, les boîtes sprites/colliders/triggers, les liens de hiérarchie cyan, la barre de télémétrie inférieure (`FPS`, `frame_ms`, entités, tick, `time_scale`, snapshots, `[REWIND]`/`[PAUSED]`) et 5 jauges mémoire VOID en temps réel (`ROOT_MASTER`, `ENGINE`, `WORLD`, `STAGE`, `FRAME`).

### Audio Spatialisé, HID & PRNG Déterministe (`audio.cpp`, `input.cpp`, `camera.cpp`, `random.hpp`)
* **Audio 2D Piloté par Événements :** Effets sonores spatialisés (`event::sound`) avec cooldowns anti-spam, `listener` prioritaire, sources `emitter` persistantes et fondu musical.
* **HID Unifié :** Coordonnées souris logiques et monde synchronisées caméra, tag `cursor` logiciel, jusqu'à 4 manettes hot-plug (zones mortes radiales + vibrations haptiques) et saisie UTF-8 `hid::text`.
* **Aléatoire Déterministe :** PRNG PCG32 16 octets snapshottable (`rng`) couplé au bruit Perlin/fBm 1D/2D sans état et thread-safe (`soul::noise`).

## 3. Composants, Contextes & Événements ECS (Référence Rapide)

SOUL enregistre **20** composants et tags intégrés au démarrage, laissant **44 emplacements sur 64** disponibles pour les Shards de jeu :

| Domaine | Composants & Tags Intégrés | Rôle |
| :--- | :--- | :--- |
| **Spatial & Hiérarchie** | `viewport`, `transform`, `local`, `relationship`, `velocity` | Projection caméra, pose monde, décalage local, liens d'arbre intrusifs, mouvement linéaire |
| **Physique & Collisions** | `collider`, `body`, `trigger` *(tag)* | Composition orthogonale solide (`collider + body`, `imass == 0` statique) vs capteur (`collider + trigger`) |
| **Rendu 2D** | `sprite`, `region`, `material`, `parallax`, `canvas`, `animator`, `text`, `ui` *(tag)*, `hidden` *(tag)*, `cursor` *(tag)* | Sprites/textes légers étendus par traits froids (spritesheets, blend/filter, parallaxe, FBO, HUD, curseur logiciel) |
| **Audio** | `listener`, `emitter` | Auditeur audio spatial 2D et source sonore persistante liée à une entité |

* **Contextes Intégrés :** `cfg::window`, `cfg::physics`, `time_metrics`, `rng` *(snapshottable)*, `hid::mouse`, `hid::gamepads`, `hid::text`.
* **Événements Intégrés :** `event::collision`, `event::sound`.

## 4. Modes de Build, Workflow Pratique & Packaging (`stage` / `package`)

### Modes de Build & Recommandation Pratique

| Mode | Drapeaux Compilateur | `SOUL_DEVTOOLS` | Rôle Recommandé |
| :--- | :--- | :---: | :--- |
| **`profile`** *(Recommandé)* | `-O2 -g -DNDEBUG` + durcissement | `1` | **Hôte quotidien pour le développement de Shards :** performances `-O2` + overlay DevTools, console terminal, hot-reload `prime`/`echo` et symboles de debug conservés dans `stage`/`package`. |
| **`debug`** *(défaut)* | `-Og -g` | `1` | **Débogage du moteur :** non optimisé avec `SOUL_ASSERT` actif, destiné en priorité à déboguer SOUL lui-même sous GDB. |
| **`release`** | `-O2 -g -DNDEBUG` + durcissement | `0` | **Hôte de distribution :** coquille hôte pure (`-mwindows` sous Windows), playground exclu à la compilation, `assets/` de démo omis, binaires strippés durant `package`. |

### Plateformes & Profils Supportés

| OS Cible | Architectures | Profil `legacy` | Profil `enhanced` | Chaîne de compilation |
| :--- | :--- | :--- | :--- | :--- |
| **Linux** | `x86_64`, `x86` | `glibc 2.17` | `glibc 2.31+` | GCC (`g++`, C++20) |
| **Windows** | `x86_64`, `x86` | `msvcrt` | `ucrt` | MinGW-w64 GCC |

### Commandes `Makefile` Courantes

```bash
# Inspecter la toolchain, les répertoires et les drapeaux résolus
make info

# Compiler l'exécutable, la bibliothèque partagée (libSOUL.so / libSOUL.dll) et le lanceur
make all
make profile
make release
make debug

# Cross-compiler pour Windows x86_64 (UCRT) en mode release depuis Linux
make OS=windows ARCH=x86_64 RUNTIME=ucrt TAG=enhanced MODE=release all

# Exécuter le binaire (utilise Wine automatiquement lors de la cross-compilation Windows sous Linux)
make run
make run MODE=profile
make run ARGS="--shard bin/libmy_game.so --width 1600 --height 900"

# Préparer ou empaqueter dans dist/SOUL-0.1.0-beta-<os>-<arch>[-<tag>] (nom propre sans suffixe de mode)
make stage MODE=profile TAG=enhanced
make package MODE=profile TAG=enhanced   # Conserve les symboles debug & les assets de démo
make package MODE=release TAG=enhanced   # Strippe les binaires & omet les assets de démo

# Cibles de nettoyage
make clean      # Supprime les objets/dépendances de la cible et du mode courants
make fclean     # Supprime tout l'arbre de build de la cible courante
make distclean  # Supprime les paquets et archives dans dist/
make purge      # Supprime build/ et dist/
make re         # Reconstruction complète (fclean + all)
```

### Options CLI & Démarrage

* **Configuration & Exécution :** `--config <fichier>`, `--shard <chemin>`, `--exec <script.cfg>`, `+<commande> [args...]`
* **Affichage :** `--title <nom>`, `--width <px>`, `--height <px>`, `--fullscreen`, `--windowed`, `--borderless`, `--vsync <0|1>`
* **Simulation & Mémoire :** `--memory <MiB>`, `--rewind <MiB>`, `--fps <cap>`, `--seed <u64>`, `--volume <0..1>`, `--music-volume <0..1>`, `--deadzone <0..1>`
* **DevTools :** `--debug <0|1>`, `--console`, `--no-console`

### Contrôles DevTools du Playground (`SOUL_DEVTOOLS=1`)

Lorsqu'aucun shard externe n'est lié en `debug` ou `profile`, le playground intégré expose :

* `TAB` — Activer/désactiver l'overlay DevTools (grille, colliders/triggers, liens hiérarchiques, barre de statut & jauges arènes)
* `T` — Activer/désactiver le suivi caméra
* `R` *(maintenir)* — Time Rewind
* `F1` / `F2` — Sauvegarde / Chargement rapide (slot RAM 0)
* `F11` / `F12` — Sauvegarde / Chargement d'état disque (`quicksave.soul`)
* `0` / `1` / `2` — Pause / Diviser par 2 / Doubler `time_scale`
* `3` / `4` — Diviser par 2 / Doubler `rewind_speed`

## 5. Démarrage Rapide : Créer un Shard de Jeu (C++20)

Les jeux ne définissent jamais `int main()`. Compilez votre gameplay en bibliothèque partagée (`libmy_game.so` / `my_game.dll`) exportant un unique manifeste `SOUL_SHARD_DEFINE` :

```cpp
// my_game.cpp — Compiler en bibliothèque partagée liée à libSOUL
#include <cmath>
#include "soul.hpp"
#include "components.hpp"

using namespace soul;

namespace {
    struct player_tag {};

    void on_collision(registry& world, const event::collision& ev) {
        if (world.has_component<player_tag>(ev.a) || world.has_component<player_tag>(ev.b)) {
            SOUL_LOG_INFO("[GAME] Collision du joueur !");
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

    // Appelé au premier chargement ET après chaque hot-reload (réabonner les callbacks ici)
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
        SOUL_LOG_INFO("[GAME] Arrêt du shard terminé.");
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

### Lancer votre Shard avec l'Hôte SOUL

Placez `libmy_game.so` (ou `my_game.dll`) directement dans `bin/` à côté de `SOUL` / `SOUL.exe`, puis lancez via l'une de ces trois méthodes :

```bash
# 1. Drapeau CLI direct
./SOUL_Launcher --shard bin/libmy_game.so
```

```ini
# 2. Chargement automatique via settings.ini
shard_0 = bin/libmy_game.so
```

```ini
# 3. Lanceur VOID personnalisé : renommer SOUL_Launcher -> MyGame, ajouter MyGame.ini
target = SOUL
args = --shard bin/libmy_game.so
```

## 6. Structure du Projet

```text
SOUL/
├── include/                    # API publique C++20 (6 fichiers)
│   ├── components.hpp          # Composants, tags, contextes & événements POD purs
│   ├── math.hpp                # Primitives mathématiques vecteurs & couleurs POD
│   ├── random.hpp              # PRNG PCG32 déterministe & bruit Perlin/fBm sans état
│   ├── souldef.hpp             # Types primitifs, constantes, bitmasks & énums HID
│   ├── soul.hpp                # Façade publique (registry, event_bus, timeline_log, vessel, SOUL_SHARD_DEFINE)
│   └── storage.hpp             # config_store POD zéro-alloc & helpers kv::
├── src/                        # Implémentation du moteur (40 fichiers)
│   ├── animation.cpp / .hpp    # Animateur de spritesheets par frames
│   ├── asset.cpp / .hpp        # Pools générationnels (textures, FBO, sons, musiques)
│   ├── audio.cpp / .hpp        # Audio spatial 2D événementiel & fondu musical
│   ├── camera.cpp / .hpp       # Suivi de viewport
│   ├── collision.cpp / .hpp    # Narrowphase AABB multithreadée & bornes du monde
│   ├── console.cpp / .hpp      # Dispatcher de commandes zéro-alloc & console terminal
│   ├── debug.cpp / .hpp        # Overlay SOUL_DEVTOOLS, police 5x7 & jauges arènes
│   ├── ecs.cpp                 # Registre ECS sparse-set, IDs FNV-1a & snapshots compacts
│   ├── event.cpp               # Bus d'événements différé MPSC lock-free (64 octets)
│   ├── hierarchy.cpp / .hpp    # Graphe de scène intrusif zéro-alloc & cascade_destroy
│   ├── input.cpp / .hpp        # Souris, 4 manettes & saisie texte UTF-8
│   ├── job.cpp / .hpp          # Pool de workers multithreadé lock-free
│   ├── main.cpp                # Point d'entrée hôte, hiérarchie de boot & playground SOUL_DEVTOOLS
│   ├── memory.hpp              # Helpers d'allocation sur arènes & RAII arena_scope
│   ├── persistence.cpp / .hpp  # Données binaires CRC32, configs .ini/.cfg & save-states disque
│   ├── physics.cpp / .hpp      # Intégration de mouvement (espace monde & local)
│   ├── render.cpp / .hpp       # Rendu 2D trié en Z & passes FBO déclaratives
│   ├── rewind.cpp / .hpp       # Ring buffer de snapshots, slots RAM & timeline_log
│   ├── scene.cpp / .hpp        # Broadphase par grille de hachage spatial
│   ├── shard.cpp / .hpp        # Liaison de shards dynamiques & hot-reload prime/echo
│   ├── time.cpp / .hpp         # Horloge haute résolution & accumulateur à pas fixe
│   ├── utils.hpp               # Utilitaires partagés maths & conversions couleurs
│   └── vessel.cpp              # Façade moteur, partitionnement d'arènes & boucle principale
├── vendor/                     # Bibliothèques/en-têtes précompilés VOID & SDL2 par triplet cible
├── assets/                     # Ressources du playground (exclues du packaging release)
└── Makefile                    # Pipeline multi-cibles / multi-profils & cibles stage/package
```

## 7. Feuille de Route

### `v0.1.x` — Noyau 2D Déterministe & Runtime Hôte/Shard *(Bêta Actuelle)*

* [x] ECS DOD pur avec signatures 64 bits, identité de type cross-DLL FNV-1a, séparation Hot/Cold, tags 0 octet et arènes hiérarchiques VOID.
* [x] Job System lock-free, grille spatiale et solveur de collisions AABB multithreadé avec composition solide/trigger.
* [x] Rendu 2D trié en Z, pools d'assets générationnels, spritesheets, `animator`, `material`, `parallax`, `text` bitmap et passes FBO déclaratives `canvas`.
* [x] Audio spatial 2D événementiel, PRNG PCG32 & bruit Perlin/fBm déterministes, boucle à pas fixe, Time Rewind, `timeline_log` 64 octets et persistance à trois niveaux.
* [x] HID unifié (souris logique/monde, 4 manettes, texte UTF-8, curseur logiciel), graphe de scène intrusif et overlay `SOUL_DEVTOOLS` à coût nul avec police 5×7 embarquée.
* [x] **Shards Dynamiques :** macro manifeste `SOUL_SHARD_DEFINE`, hot-reload ping-pong `prime`/`echo` et nettoyage automatique par propriétaire.
* [x] **Console Unifiée & Hiérarchie de Boot :** `Défauts < settings.ini < autoexec.cfg < CLI`, invite terminal non-bloquante et route de scripting `!`.
* [x] **Mode `release` Coquille Pure & Pipeline `stage`/`package` :** playground exclu en `release`, symboles conservés en `profile`, paquets release strippés.

### `v0.2.0` — Rendu OpenGL Natif, Scellement de Schéma & Évolution du Build *(Prochaine Majeure)*

* [ ] **Migration Backend VOID `v0.2.0` :** Exploitation de la pile native OpenGL/OpenAL/FreeType de VOID pour les shaders GLSL personnalisés, le batching instancié, le post-traitement et la typographie vectorielle.
* [ ] **Scellement de Schéma ECS (`vessel::seal()`) :** Verrouillage optionnel du registre après l'initialisation pour figer les layouts de composants/contextes et garantir l'immutabilité des schémas de snapshots.
* [ ] **Intégration d'une VM de Scripting :** Branchement d'un moteur de script (ex. Lua) sur la route `!` de la console via `set_script_handler()`.
* [ ] **CMake, Clang & Cibles ARM64 :** Support de premier plan CMake + Clang/LLVM et builds Linux/Windows `arm64`.

### Horizon Long Terme

* [ ] **Extensions Physique 2D :** Boîtes orientées (OBB), colliders circulaires, raycasting et mise en veille broadphase.
* [ ] **Fichiers Replay Déterministes :** Enregistrement compact de flux d'entrées au-dessus de `timeline_log` et `rng`.
* [ ] **Shards Éditeur & Inspecteur :** Inspection d'entités/composants en direct et hot-reload d'assets conçus directement comme des shards `shard_flags::tool`.

## 8. Licence

Le moteur **SOUL** est distribué sous licence **GNU General Public License v3.0 (GPL-3.0)**.