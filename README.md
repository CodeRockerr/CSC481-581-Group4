# CSC 481/581 Game Engine — Group 4

Game Engine Construction project at NC State. A shared C++17/SDL3 engine supports
the individual games and the graphics, timing, object-model, and networking
features developed across Milestones 1–4. Milestone 4 adds queued gameplay events,
networked interactions, and offline recording/playback through the shared engine.
Milestone 5 adds a typed pool allocator, opt-in pooled GameObject storage, and
event-based input chords and sequences. The three original platformers and five
new games compile against the same engine. See [Homework 5 verification](#verify-homework-5)
for manual demonstrations, automated tests, and submission materials.

| Team member | Original platformer | Milestone 5 games |
| --- | --- | --- |
| Adit Jigneshbhai Shah (CSC 581) | [Lost Under the Sea: Abyss Run](Games/ashah/Game-1/README.md) | [Midnight City](Games/ashah/Game-2/README.md), [Cape Clash](Games/ashah/Game-3/README.md) |
| Sai Sumedh Kaveti (CSC 581) | [Cave Ninja](Games/skaveti/README.md) | [Space Invaders and Brick Breaker](#space-invaders-and-brick-breaker-sai) |
| Yeva Mheryan (CSC 481) | [Hello Kitty Adventure](Games/ymherya/README.md) | [Space Invaders](#space-invaders-yeva) |

## Build and run

### Requirements

- A C++17 compiler: Xcode Command Line Tools on macOS, GCC/Clang on Linux, or MSVC on Windows.
- CMake 3.20 or newer for the commands below, and Git.
- Internet access for the first configuration, which fetches ZeroMQ 4.3.5.
- Python 3 for performance analysis, with `matplotlib` for graphs. The experiment runner requires Bash.

SDL3 is included in `vendored/SDL`; a separate SDL installation is unnecessary.

From the **repository root**, configure and build all games, servers, and tests:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --parallel 4
```

The examples below use macOS/Linux shell syntax and Release binaries in
`build/Release/`. On Windows, executable names end in `.exe`; a Visual Studio
build uses the configuration selected by `--config`.

### Windows runtime DLLs

With Visual Studio, build and run the same configuration. From PowerShell at the
repository root, after a successful Release build, copy the ZeroMQ runtime DLL:

```powershell
Copy-Item .\build\_deps\libzmq-build\bin\Release\libzmq*.dll .\build\Release\ -Force
ctest --test-dir build -C Release -j 1 --output-on-failure
```

For Debug, build with `--config Debug`, use `bin\Debug` and `build\Debug` in the
copy command, and run CTest with `-C Debug`. Use the actual build directory if it
has another name, such as `build-netcheck`. Executables run as
`.\build\Release\ashah_game.exe`, for example.

If CTest reports **Not Run / executable not found**, build the targets first.
If Windows reports a missing `libzmq*.dll` or exit code `0xc0000135`, repeat the
DLL copy after building. Close running tests or stop debugging before rebuilding
an executable that Windows has locked. These steps address build/runtime setup;
a test that starts and reports failed checks needs separate investigation.

Keep the game assets in the repository and launch from its root. The shared window
class fits requested window dimensions to smaller displays.

## Individual games

### Lost Under the Sea: Abyss Run

```sh
./build/Release/ashah_game
```

Press **Enter or Space** to begin. Jump from the dock, explore the Coral Gardens,
Shipwreck, and Abyss, collect all **nine pearls**, and reach the bottom recovery bed.
One pearl follows the rotating kelp shelf. Then return to the surface and swim
**up through the buoy opening** to win.

The diver walks when its feet touch platforms and swims between them. After landing,
release and press the jump control again to leave the platform. Fish, anglerfish,
and bright sea-urchin clusters are hazards. Damage consumes one of three lives and
returns the diver to the current checkpoint while preserving collected pearls.
Checkpoints do not replenish lives; zero lives ends the run.

Golden cores grant **three seconds of Overdrive**: a yellow suit, increased speed,
and immunity to fish and sea urchins. The abyss death zone still costs a life.

| Control | Action |
| --- | --- |
| Enter or Space | Start from the title screen |
| A / D or Left / Right | Walk or steer |
| Space, W, or Up | Jump; hold to swim upward |
| A + Space or D + Space | Current Dash left or right while swimming |
| S or Down | Descend faster or drop through an underwater shelf |
| P | Pause/resume the entire local scene and gameplay timers |
| F | Toggle fixed pixel sizes and proportional scaling |
| 1 / 2 / 3 | Half / normal / double player speed and client loop/send rate |
| R | Restart the dive with lives, pearls, and power pickups reset |
| E | Send a Sonar pulse; client-server teammates nearby receive brief protection |
| F5 / F6 / F7 | Start recording / stop / play the recording, offline only |
| H | Show/hide the six most recent gameplay outcomes |
| Escape | Quit |

Proportional scaling is the default; resize the window after pressing F to compare
modes. The HUD fits the window in both modes. In multiplayer, pausing freezes the
local view while other endpoints continue. Resuming reconciles the shared scene.
Pearls, lives, checkpoints, and victory are individual progress. Yellow suits are
earned through Overdrive, rather than assigned by client ID or peer port.

Milestone 4 routes input, pickups, damage, and respawning through shared events.
Sonar has a four-second cooldown and a 380-unit range; a receiving teammate gains
up to 1.2 seconds of player-time protection. The sender receives no protection
from its own pulse. H shows outcomes such as pearl collection, death, spawn, and
received Sonar; the INPUT counter also counts neutral input updates each frame.
On some keyboards, use Fn with the replay function keys.

Current Dash uses a separate 32-slot pool for its bubble trail. Press **H** to
see the dash event and pool usage. The [game guide](Games/ashah/Game-1/README.md)
covers the full mission, replay, and Sonar setup.

### Midnight City

```sh
./build/Release/midnight_city
```

Press **Enter** to start the countdown. Follow the checkpoints in order and
finish three clockwise laps within 55 seconds at normal speed to qualify. Use
**W / Up** to accelerate, **A / D** or **Left / Right** to steer, and **S / Down**
to slow or reverse. Press **Space** to brake with the accelerator released. Use
**W + Space** or **Up + Space** for nitro.

A serious collision with a hazard or guardrail adds 2.5 seconds and returns the
car to the last cleared checkpoint. The HUD names the cause, and **H** opens the
event history. The results show lap splits, the recovery count, and the session
best. Press **R** to race again.

Midnight City supports offline replay, a client-server time trial with ghost cars
and checkpoint messages, and a direct peer time trial. See the [Midnight City guide](Games/ashah/Game-2/README.md)
for controls, multiplayer commands, and Milestones 1–5 verification.

### Cape Clash

```sh
./build/Release/cape_clash --solo
```

Press **Tab** to choose Volt or Frost and **Enter** to start. On your turn, use
**A / D** to move and **Up / Down** to aim. Press **Enter** or **Up + Down** to
lock your aim. Hold **Space** to charge a shot and release it to fire. Aim around
the moving drone and fixed barricade.

Each fighter can raise a shield twice and use one Super Shot per match. Press
**Shift** during the other fighter's turn to shield, or **S** on your turn to fire
the Super Shot. The first fighter to win three rounds wins the match. **H** toggles
match history. The [Cape Clash guide](Games/ashah/Game-3/README.md) covers replay,
multiplayer setup, and milestone checks.

### Cave Ninja

```sh
./build/Release/skaveti_game
```

Explore platforms with horizontal, vertical, and circular movement, avoid the
shadow wisp, and reach checkpoints. Hidden death zones return the ninja to the
latest checkpoint; scroll boundaries move the camera through the world.

| Control | Action |
| --- | --- |
| A / D or Left / Right | Move |
| Space, W, or Up | Jump |
| P | Pause/resume player time |
| 1 / 2 / 3 | Half / normal / double player-time scale |
| Tab | Toggle pixel/proportional scaling |
| H | Show/hide spawn points, death zones, and scroll boundaries |
| R / T / Y | Start recording / stop / play the recording, offline only |

Milestone 4 routes input, hazard/checkpoint collisions, death, and spawn through
the shared EventManager. In client-server mode, a death event makes that player's
replica flash red on other clients and increments their `remote deaths` count.
The title shows `REC`, `REPLAY`, or `live` for offline recording and playback.

See the [Cave Ninja guide](Games/skaveti/README.md) for further details.

### Space Invaders and Brick Breaker (Sai)

```sh
./build/Release/skaveti_invaders
./build/Release/skaveti_breaker
```

Two non-platformer arcade games on the pooled GameObjectManager (pools of 320 and 340).
A / D (or Left / Right) move, Space fires or serves, and holding A + D together is an
input chord: a five-bolt spread shot in Space Invaders, a three-way multiball split in
Brick Breaker. Space Invaders has five rows of enemies that move sideways and
step down at the edges. In Brick Breaker, clear the board before you lose all
three lives. **P** pauses either game, and **Enter** restarts after a win or loss.

See the [game guide](Games/skaveti/README.md).

### Hello Kitty Adventure

```sh
./build/Release/ymherya_game
```

Move and jump between cloud platforms, avoid Kuromi, and use the game's checkpoints
and scrolling environment. A/D or Left/Right move; Space, W, or Up jump. The shared
P and 1/2/3 controls pause and scale player time.

Milestone 4 uses the shared Input, Collision, Death, and Spawn handlers. In
client-server mode, a player's death starts a six-second rescue prompt on the
other clients. Press **R** in another window before its pink bar expires. The
fallen player moves to the rescuer, gains one heart up to the three-heart maximum,
and flashes yellow. A fall identifier allows only one accepted rescue per fall;
all clients clear the prompt after acceptance. Replay is not implemented in this
CSC481 game, where the assignment makes it optional.

See the [Hello Kitty guide](Games/ymherya/README.md) for rescue rules and tests.

### Space Invaders (Yeva)

```sh
./build/Release/ymherya_invaders
```

Clear four rows of invaders before they reach your ship or you lose all three
lives. Move with **A / D** or **Left / Right** and fire with **Space**, **W**, or
**Up**. Press **A + Space** or **Left + Space** together for a three-shot spread.
Press **P** to pause or **R** to restart. The window title shows the score, lives,
and current and peak usage in the 64-slot GameObject pool.

## Multiplayer

Run a matching game server and its clients. Each command below starts a separate
process and should run in its **own terminal**. Start the server first. A server has
no SDL window; each client has its own window and locally controlled player.

### Client-server

For Lost Under the Sea, start:

```sh
./build/Release/ashah_server
```

Then start clients, choosing binary or text encoding independently:

```sh
./build/Release/ashah_game --client 127.0.0.1 5555 binary
```

```sh
./build/Release/ashah_game --client 127.0.0.1 5555 text
```

For different computers, replace `127.0.0.1` with the server's local network
address. If you pass a custom join port to `ashah_server`, use that same port in
each client command. Lost Under the Sea clients also accept `--speed 0.5` or
`--speed 2` to select their initial time scale.

Use these matching pairs for the other games:

| Game | Server command | Client command |
| --- | --- | --- |
| Cave Ninja | `./build/Release/skaveti_server` | `./build/Release/skaveti_game --client 127.0.0.1 5555 binary` |
| Hello Kitty Adventure | `./build/Release/ymherya_server` | `./build/Release/ymherya_game --client 127.0.0.1 5555 binary` |
| Midnight City | `./build/Release/midnight_city_server` | `./build/Release/midnight_city --client 127.0.0.1 5556 binary` |
| Cape Clash | `./build/Release/cape_clash_server` | `./build/Release/cape_clash --client 127.0.0.1 5557 binary` |

Use the matching client command in a separate terminal for each player. Each
client can choose `binary` or `text` independently. In Cape Clash, pick a different
fighter in each client and press **Enter** in both windows to start. Close other
game servers on the same host first. They assign dedicated client connections
from the same port range starting at TCP `6001`, even with different join ports.

### Peer-to-peer

The three original platformers accept direct peer sessions without a game server.
For two local Ashah players, run these in separate terminals:

```sh
./build/Release/ashah_game --p2p 6001 127.0.0.1:6002
```

```sh
./build/Release/ashah_game --p2p 6002 127.0.0.1:6001
```

Replace `ashah_game` with `skaveti_game` or `ymherya_game` for the other games.
Each peer binds its own port
and lists the other endpoints. Player state is exchanged directly, while shared
moving objects derive their phase from a negotiated clock anchor. The lower port
initiates each connection.

Use **client-server mode** for the Milestone 4 network-event demonstrations.
The current PeerSession path replicates object state. Sonar, remote-death events,
rescue messages, and racing checkpoint notices use NetworkClient and NetEventBridge.
The [Midnight City guide](Games/ashah/Game-2/README.md#multiplayer-time-trial) lists its
server on port 5556 and the direct peer commands.

## Shared engine architecture

The component model represents objects as combinations of `Transform`, `Sprite`,
`Collider`, `PhysicsBody`, `PlayerInput`, and optional gameplay/network components.
Objects without a Sprite remain hidden. Game-specific components and rules live
under `Games/`; their headers extend the shared model rather than defining another
engine. The legacy Entity and NetMessage interfaces remain for compatibility.

The engine uses separate player/world timelines and frame workers. Timelines
support anchoring, adjustable tic sizes, pause, and scaling. Rendering uses completed
snapshots; game code coordinates live-object updates with worker completion.

Client-server networking uses ZeroMQ REQ/REP sockets, dedicated client workers,
and a server simulation thread. Server-owned objects provide common obstacle
movement; clients publish their owned player state. Network identity is the pair
`(ownerId, netId)`, mapped to local object IDs at each endpoint. Full snapshots drive
replica creation, updates, and removal. Graceful leaves and silent-client timeouts
remove departed owners. The default server timeout is three seconds.

Binary and text packets carry the same object fields. Binary uses a packed 22-byte
header and 36-byte object records; text uses readable lines with decimal values.
The first byte identifies the encoding, allowing mixed-format clients on one server.
PeerSession provides direct replication and shared clock-anchor negotiation.

Milestone 4 adds an EventManager and ReplayController per Engine. Producers enqueue
value records; main-thread dispatch runs before the game callback, after it, and
after both frame workers finish. Events are ordered by due timestamp, priority,
then insertion order. Frame timing is cached so callbacks and physics can use the
recorded deltas during replay.

InputSystem converts polled actions into Input events and PlayerIntent.
GameplayEvents provides enter-only Collision events, Death rules, named Spawn
handling, and replay capture/restore for contact history. Games supply their own
lives, inventory, checkpoints, and camera rules.

Network events use server-centric routing alongside the existing snapshots.
NetEventBridge forwards Local, shareable events and enqueues received events for
main-thread handling. Per-link sequence numbers, acknowledgments, and retries
suppress retransmitted deliveries. Recipients stamp events with their local event
clock. Movement remains client-simulated; games provide authority checks through
server filters and handlers. Offline references and replay events stay local.

Replay stores a game-provided starting state, pending gameplay events, input, and
frame timing/dispatch phases. Playback regenerates consequences through the same
handlers and blocks live input/network gameplay events. It is local and in memory;
it requires complete state hooks and does not provide disk saves or network-session
replay.

## Milestone implementation map

### Milestone 1 — Engine foundations

| Requirement | Shared implementation |
| --- | --- |
| SDL initialization, window, renderer, and loop | [Engine.cpp](Engine/src/Engine.cpp), [Window.cpp](Engine/src/Window.cpp), [Renderer.cpp](Engine/src/Renderer.cpp) |
| Generic objects and rendering | [EntityManager](Engine/include/EntityManager.h); component-based [GameObjectManager](Engine/include/GameObjectManager.h) added in Milestone 3 |
| Configurable gravity | [Physics](Engine/include/Physics.h), with gravity-enabled PhysicsBody components |
| Keyboard-state input | [Input](Engine/src/Input.cpp), using `SDL_GetKeyboardState` |
| Collision detection | [Collision](Engine/src/Collision.cpp), with component collider bounds |
| Pixel/proportional scaling (581) | [ScaleMode](Engine/include/ScaleMode.h), supported by both object managers |

### Milestone 2 — Time and networking

| Requirement | Shared implementation |
| --- | --- |
| Anchored timelines, tic sizes, pause, and scale | [Timeline](Engine/include/Timeline.h) and [Engine time controls](Engine/src/Engine.cpp) |
| Multithreaded frame loop | [FrameWorker](Engine/src/FrameWorker.cpp) and Engine |
| Headless, asynchronous client-server model | [Server](Engine/src/Server.cpp) and [NetworkClient](Engine/src/NetworkClient.cpp) |
| Independent client speeds and server-owned movement | Separate timelines, server simulation, and configurable client send intervals; Ashah connects speed controls to its send interval |
| Peer-to-peer networking (581) | [PeerSession](Engine/src/PeerSession.cpp) and [PeerClock](Engine/include/PeerClock.h) |

The engine's P key toggles player time; each game decides whether additional world
updates also pause. Keys 1/2/3 select .5/1/2 player-time scales and target loop rates
of approximately 30/60/120 Hz. Actual frame rate depends on workload. Background
network send frequency is separately configurable.

### Milestone 3 — Object model and networked scenes

| Requirement | Implementation and evidence |
| --- | --- |
| Extensible component-based object model | [GameObject](Engine/include/GameObject.h), [Components](Engine/include/Components.h), and GameObjectManager |
| Patterned movement, hidden spawns, death zones, and scroll triggers | [GameplaySystems](Engine/src/GamePlaySystems.cpp), MovementPath, SpawnPoint, DeathZone, and SideScrollTrigger |
| Camera alternative for scrolling | [Camera](Engine/src/Camera.cpp), with bounds, following, and world/screen conversion |
| Runtime model on network endpoints | [NetworkIdentity](Engine/include/NetworkIdentity.h) and [NetReplicator](Engine/src/NetReplicator.cpp) |
| Four-client scene, player propagation, and disconnect handling | Server/NetworkClient; [NetSyncTest](Tests/NetSyncTest.cpp) covers four clients, both formats, latency, leaves, timeouts, and peers |
| Distinct data formats (581) | Binary/text encoders and decoders in [NetProtocol](Engine/src/NetProtocol.cpp) |
| Three performance experiments and repeated measurements (581) | [Experiment runner](Tools/net_experiments.sh), [benchmark client](Tests/NetBenchClient.cpp), and [analysis script](Tools/net_analyze.py) |

The individual-game checklist requires a player, at least three distinct static
platforms, at least two movement patterns, multiple hidden spawn points, a hidden
death zone, and scrolling through a boundary or camera. The shared systems support
these features; individual integration and evidence must be checked per game.

### Milestone 4 — Events, networked gameplay, and replay

| Requirement | Shared implementation |
| --- | --- |
| Event representation | [Event.h](Engine/include/Event.h): typed value payloads, IDs, object references, timestamps, priorities, origins, and custom EventFields |
| Event registration | [EventManager](Engine/include/EventManager.h): type-specific/all-event subscriptions and explicit unsubscribe tokens |
| Event raising | [EventManager.cpp](Engine/src/EventManager.cpp): thread-safe enqueueing; raising does not invoke handlers |
| Event handling | Timestamp/priority/FIFO queue, one non-recursive consumer, and a default 1,024-event budget per drain |
| Timeline timestamps and engine integration | [Engine.cpp](Engine/src/Engine.cpp): frame-stable simulation time and Input/Update/Workers dispatch phases |
| Input, Collision, Death, and Spawn | [InputSystem](Engine/src/InputSystem.cpp), [PlayerIntent](Engine/include/PlayerIntent.h), and [GameplayEvents](Engine/src/GamePlayEvents.cpp) |
| Network event sharing | [NetEventBridge](Engine/src/NetEventBridge.cpp), [EventCodec](Engine/src/EventCodec.cpp), NetworkClient, Server, and the event trailer in NetProtocol |
| Object identity and lifecycle ownership | [EventObjects](Engine/include/EventObjects.h) resolves offline/network references; snapshots create replicas and actor owners decide Death-to-Spawn consequences |
| Recording and playback (required for CSC581) | [ReplayController](Engine/src/ReplayController.cpp): ReplayStart/ReplayStop/ReplayPlayback events, state hooks, recorded timing/input phases, and playback isolation |

The four event decisions favor explicit ownership and safe update boundaries.
Value records avoid queued object pointers; subscription tokens require lifetime
management; enqueue-only raising delays effects until dispatch; main-thread
handling simplifies object access but slow handlers can delay a frame. The server
centralizes event routing at the cost of a server hop and a single routing point.
Delivery acknowledgments cover transport receipt, not durable completion of a game
action. Replay hooks keep the engine general but each game must save all state
that can affect playback.

| Individual game | Four required events | Networked interaction | Replay |
| --- | --- | --- | --- |
| Lost Under the Sea (CSC581) | Movement intent, pickups/hazards, life loss, checkpoint respawn | Sonar pulse protects a nearby teammate | F5 / F6 / F7, offline |
| Midnight City (CSC581) | Driving intent, traffic/rail collisions, wrecks, checkpoint respawn | Checkpoint and lap announcements in the other client | F5 / F6 / F7, offline |
| Cape Clash (CSC581) | Fighter input, projectile hits, knockouts, round respawns | Both clients receive hit effects and round results | F5 / F6 / F7, offline |
| Cave Ninja (CSC581) | Movement intent, hazard/checkpoint contacts, death, checkpoint respawn | Death notification flashes the remote ninja and updates the count | R / T / Y, offline |
| Hello Kitty Adventure (CSC481) | Movement intent, Kuromi/pit contacts, heart loss, named respawn | FriendFell, Rescue, and RescueAccepted coordinate a single rescue per fall | Not implemented; optional for CSC481 in the assignment |

### Milestone 5 — Custom memory allocator (Adit)

The shared [PoolAllocator](Engine/include/PoolAllocator.h) and its
[automated tests](Tests/PoolAllocatorTest.cpp) are implemented. GameObjectManager
supports optional pooled storage. The new Milestone 5 games enable it explicitly.

#### Design decisions

| Decision | Reason and tradeoff |
| --- | --- |
| Generic `PoolAllocator<T>` with a positive, fixed capacity | Games choose the type and object limit; the pool does not grow automatically. |
| Reserve aligned storage before constructing objects | Supports different object types without constructing every reserved object at startup. |
| Track free slots and live objects | Released storage can be reused without moving other live objects. Bookkeeping needs additional memory. |
| Return `nullptr` when full | Games must handle exhaustion; there is no hidden heap fallback. |
| Construct on `create()` and destroy on `destroy()` | Reused slots contain freshly constructed objects rather than leftover gameplay state. |
| Restore a slot if construction throws | Failed construction does not consume capacity or change usage counts. |
| Disable pool copying and moving | Keeps memory ownership and the pool's lifetime explicit. |
| Expose capacity, size, available slots, and peak usage | Makes pool behavior observable. `clear()` preserves peak usage since construction. |

`std::allocator<T>` obtains the backing storage; the custom allocator manages the
slots and object lifetimes. Components, strings, textures, and other allocations
inside an object can still use the heap. Reserving object storage is not a claim
that the entire game performs no dynamic allocation or runs faster.

#### Usage and ownership

This example demonstrates the allocator directly; it does not enable pooled
storage in the current GameObjectManager:

```cpp
#include "PoolAllocator.h"
#include "GameObject.h"

int main()
{
    PoolAllocator<GameObject> pool(128);
    GameObject *player = pool.create(1, "Player");
    if (!player)
        return 1;

    pool.destroy(player);
    player = nullptr;
    return 0;
}
```

Use `destroy()` instead of `delete`, and discard pointers after release. An old
pointer cannot distinguish a released object from a new object at the same address.
The pool must outlive its users. Its destructor destroys remaining live objects and
releases storage. `clear()` destroys live objects but keeps the reserved storage.
Object destructors must not throw; constructors/destructors must not reenter the
same pool. Allocation and release need external synchronization and must happen
at safe points outside concurrent worker access.

#### Test the allocator

From the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --target pool_allocator_test --parallel 4
ctest --test-dir build -C Release -R "^pool_allocator_test$" --output-on-failure -V
```

One CTest target runs nine checks: configuration, exhaustion, reuse, invalid
release, object lifetime, constructor failure, alignment, repeated use, and
compatibility with GameObject and move-only types. Success prints
`All 9 pool allocator checks passed`. Runtime checks remain active in Release.
The test does not link SDL or ZeroMQ and needs no game assets or server.

These checks verify the allocator itself. Manager integration has its own tests below.

Background reading: [Kalevski's object-pooling example](https://dev.to/kalevski/tutorial-optimizing-memory-consumption-in-html5-games-lkb).

### Milestone 5 — Pooled GameObjectManager (Sai)

Games opt in to pooled storage before creating any objects. Heap allocation stays
the default for the original platformers' main scenes. Lost Under the Sea also
uses a separate 32-slot pool for its Current Dash bubble trail.

```cpp
GameObjectManager &objects = engine.getObjects();
objects.usePool(192);                      // capacity chosen by the game designer

GameObject &wall  = objects.create("wall");      // throws std::bad_alloc when full
GameObject *shot  = objects.tryCreate("bullet"); // nullptr when full; game skips it

objects.poolInUse(); objects.poolCapacity(); objects.poolPeakUsage(); objects.poolAvailable();
```

| Decision | Reason and tradeoff |
| --- | --- |
| Opt-in `usePool(capacity)`, only while the manager is empty | Old games keep heap behaviour; live objects can't move between storages, so a late call throws `std::logic_error`. |
| Objects built with `pool.create(id, name)` | Same constructor as the heap path, so components and ids work the same. |
| `create()` keeps returning a reference and throws `std::bad_alloc` when full; new `tryCreate()` returns `nullptr` | Level objects must exist (fail loudly); bullets/particles are optional (skip quietly). A failed create uses no id and no slot. |
| Owning pointer `std::unique_ptr<GameObject, GameObjectDeleter>`; the deleter calls `pool.destroy()` or `delete` | Every release path (deferred destroy, `clear()`, manager shutdown) returns memory to the right place exactly once. `getAll()` now returns `std::vector<GameObjectPtr>`; all 11 callers only use `->` and compile unchanged. |
| Copy and move disabled; default constructor kept | A defaulted move assignment would replace `pool` (freeing the old block) before the old objects are released, so their deleters would use freed memory. Nothing moves a manager, so moving is forbidden and guarded by `static_assert`s. |
| `pool` member declared before `objects` | Members are destroyed in reverse order, so objects go back to the pool before it frees its block. |
| Deferred destruction kept (`destroy(id)` then `flushDestroyed()` after the workers finish) | Slots are never reused while worker threads read the frame. |
| `clear()` keeps the reserved block | Restarting a level reuses the same memory. |

Pooling covers the GameObject itself; its components, name and textures still use
the heap. Hold object ids across frames, not pointers: ids are never reused within a
level, slots are. Full design notes: [Design_PooledObjects.md](Docs/Design/Design_PooledObjects.md).

Test the integration (10 checks: heap mode unchanged, pool chosen while empty,
exhaustion, deferred destruction and slot reuse, clear, duplicate ids, engine systems,
churn, shutdown, no copy/move):

```sh
cmake --build build --config Release --target pooled_object_manager_test --parallel 4
ctest --test-dir build -C Release -R "pool" --output-on-failure
```


### Milestone 5 — Input chords and sequences (Yeva)

[InputChord](Engine/include/InputChord.h) detects combinations and sequences;
[InputSystem](Engine/src/InputSystem.cpp) raises their named actions through the
shared EventManager. Games register bindings before the engine loop and implement
the resulting gameplay behavior in their own Input event handlers.

For example, A moves left, Space jumps, and A + Space can trigger a distinct dash:

```cpp
InputSystem::registerChord(InputActions::Dash,
                           {SDL_SCANCODE_A, SDL_SCANCODE_SPACE});
```

Subscribe to `EventTypes::Input`, read the `InputEvent` payload, and handle its
`action` when it equals `InputActions::Dash`. Registration alone does not implement
a dash. Each component key must already perform its own gameplay action.

| Decision | Behavior and tradeoff |
| --- | --- |
| Preserve individual actions | Movement and jump events still occur; the game decides how they interact with the chord action. |
| One event per activation | Holding the combination does not repeat it; release at least one component key before activating again. |
| Stable registration order | Several activated bindings emit actions in registration order, after ordinary input actions. |
| First enabled player receives chord events | One activation produces one event rather than one per player. |
| Track held state during disabled input and playback | A held chord does not fire immediately when live input resumes. |
| Reuse Input events for replay | Recorded chord actions replay through the same handlers while live input is suppressed. Call `InputSystem::resetChords()` in the game's replay restore callback. |

Optional ordered sequences use `InputSystem::registerSequence(action, keys)`.
Their timeout is 60 idle polling frames, so its real duration depends on frame
rate. `removeChord()` removes a named binding, `clearChords()` removes all
bindings, and `resetChords()` resets detector state while retaining bindings.
Bindings and detector state are shared by InputSystem; games must manage them
when changing scenes or restarting.

From the repository root, build and run both chord tests:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --target input_chord_test input_chord_integration_test --parallel 4
ctest --test-dir build -C Release -R "^input_chord(_integration)?_test$" --output-on-failure
```

The tests cover individual actions, activation/retrigger, disabled input,
registration, optional sequences, event delivery, and replay without duplicate
chord actions. On Windows, follow the runtime DLL instructions above before
running the integration test.

See the [input chord usage guide](Docs/Design/InputChord.md) for handlers, replay
setup, design details, and troubleshooting.

Team design documents:

- [Object model](Docs/Design/Design_ObjectModel.md)
- [Gameplay systems](Docs/Design/Design_GamePlaySystems.md) and [usage guide](Docs/Design/GamePlaySystemsUsage.md)
- [Milestone 3 networking](Docs/Design/Design_Networking_M3.md)
- [Timeline](Docs/Design/Design_Timeline.md), [client threads](Docs/Design/Design_ClientThreads.md), and [peer networking](Docs/Design/Design_P2P.md)
- [Milestone 4 events and replay](Docs/Design/Design_Events.md), [gameplay events](Docs/Design/GamePlayEvents.md), and [networked events](Docs/Design/Design_NetEvents.md)

## Verify Homework 5

Homework 5 requires a shared engine submission with a custom allocator and
event-based chords or sequences. Each student builds a playable non-platformer
on that engine. CSC 581 students build a second non-platformer, for three games
total including the original platformer. CSC 481 students may submit that third
game optionally. The original platformers can keep their existing object storage.

### Check the new games

Try each listed key on its own before pressing the combination. The combination
should produce the listed action. Repeat an action that creates short-lived
objects to see the game reuse the pool slots.

| Game | Pool | Chord to try |
| --- | ---: | --- |
| Adit's Midnight City | 72 | **W + Space** or **Up + Space** activates nitro. Acceleration and braking work individually. |
| Adit's Cape Clash | 128 | **Up + Down** locks the shot angle. Either arrow alone adjusts the aim. |
| Sai's Space Invaders | 320 | **A + D** or **Left + Right** fires a five-bolt spread. Both keys move the ship individually. |
| Sai's Brick Breaker | 340 | **A + D** or **Left + Right** splits active balls into three. Both keys move the paddle individually. |
| Yeva's Space Invaders | 64 | **A + Space** or **Left + Space** fires a three-shot spread. The keys separately move and fire. |

To check the mechanics in play:

- **Lost Under the Sea:** Press **H** and dash in open water. Check the history
  entry and watch the pool count fall as the bubbles expire.
- **Midnight City:** Trigger nitro, then hit the barricade. Check that the car
  returns to the last checkpoint and the HUD shows the 2.5-second penalty.
- **Cape Clash:** With two clients, hold **Space** to charge a shot as one fighter
  and press **Shift** in the other window to shield. After the shot, compare the
  hit result, health, and shield count in both windows.

Build in Release, then run these commands from the repository root. The first
command checks the allocator and input system. The second checks the individual
projects, including Lost Under the Sea's optional Current Dash upgrade.

```sh
ctest --test-dir build -C Release -R '^(pool_allocator|pooled_object_manager|input_chord|input_chord_integration)_test$' --output-on-failure
ctest --test-dir build -C Release -j 1 -R '^(ashah_m5|midnight_city(_network)?|cape_clash_(solo|network)|skaveti_(invaders|breaker)|ymherya_invaders)_test$' --output-on-failure
```

### Verified build

All 30 registered Release tests passed in a clean macOS build of `a551ccb`,
including loopback multiplayer checks. All eight game executables launched in a
headless startup check. The [test commands below](#tests) reproduce the full
suite and list the additional Debug checks. [Source revision](https://github.com/CodeRockerr/CSC481-581-Group4/tree/a551ccb95f1be80625a167b9c02dee70473f71e4)

### Submit and document

- Submit the shared engine once for the team. Submit each student's games and
  individual reflection through the corresponding assignment entries.
- The reflection is 3–5 pages, with at least two single-spaced pages. Explain the
  engine and game design, the tradeoffs, the changes needed to reuse the engine,
  what worked, and what you would change. Include line counts and percentages from
  a source diff between the original platformer and each new game. For three games,
  also report the lines that stayed the same across all three.
- Cite sources and assets. Reference the screenshots in the text and put them in
  an appendix outside the page count.

Sai's [individual reflection](Docs/Team/Sai%20Sumedh/Milestone-5_%20Sai%20Sumedh%20Kaveti%20%28Individual%20Game%20Submission%29.pdf)
includes screenshots and a code comparison. From the repository root, run
`python3 Tools/reuse_diff.py --baseline b87a7a9` to reproduce the counts for his
games and compare the shared engine to its pre-Milestone-5 baseline.

## Manual Milestone 4 verification

1. **Local events:** In an original platformer, move/jump, touch a hazard, and observe death and
   checkpoint respawn. Ashah's H panel shows outcomes and its final life ends the
   dive. Kitty loses a heart, then refills and restarts after its last heart.
2. **Ashah network event:** Start `ashah_server` and two matching clients. Keep the
   divers within 380 world units and press E in one window. The other shows a
   received Sonar event/SONAR RX increase and brief protection against fish/urchins.
3. **Cave Ninja network event:** Start `skaveti_server` and two matching clients.
   Let one ninja die. In the other window, check `remote deaths` in the title and
   the red flash on the replica when it is visible.
4. **Kitty network event:** Start `ymherya_server` and two matching clients. Let A
   lose a heart, then press R on B while its rescue bar is visible. A should spawn
   beside B and gain one heart. With a third client, simultaneous rescues must
   still restore only one heart. Old/expired falls must not accept a rescue.
5. **CSC581 replay:** Run Ashah offline, start a dive, press F5, play, press F6,
   wait for LIVE, then press F7. For Cave Ninja offline, use R, T, and Y. Replay
   should reproduce recorded movement/consequences and ignore live movement keys.
   Repeat playback to check consistency. Neither game enables recording in a
   network session.

Close one multiplayer session before starting another game server. Each process
needs its own terminal. The default dedicated client ports are shared between
servers, so changing only the join port does not isolate simultaneous sessions.

## Tests

Use the in-repository build folders shown here. The asset-based CTest checks
assume that layout; an external build needs those tests' working directory set to
the repository root. After the Release build above:

```sh
ctest --test-dir build -C Release -j 1 --output-on-failure
```

To run the five shared Milestone 4 checks:

```sh
ctest --test-dir build -C Release -j 1 -R '^(event_manager|event_chain|engine_events|replay|net_events)_test$' --output-on-failure
```

To run the individual-game event/replay/network regressions:

```sh
ctest --test-dir build -C Release -j 1 -R '^(ashah_(m4|sonar_binary|sonar_text)|ymherya_rescue)_test$' --output-on-failure
```

To run the Lost Under the Sea checks for gameplay, the full route, pause,
foundations, events, replay, both Sonar formats, and Current Dash:

```sh
ctest --test-dir build -C Release -j 1 -R '^ashah_.*_test$' --output-on-failure
```

Run Midnight City gameplay and loopback network checks with:

```sh
ctest --test-dir build -C Release -j 1 -R "^midnight_city(_network)?_test$" --output-on-failure
```

Run Cape Clash combat, replay, pool, input, and two-client checks with:

```sh
ctest --test-dir build -C Release -j 1 -R '^cape_clash_(solo|network)_test$' --output-on-failure
```

List registered tests with `ctest --test-dir build -C Release -N`.
`pool_allocator_test` checks the allocator,
`pooled_object_manager_test` checks manager integration, and `input_chord_test`
and `input_chord_integration_test` check chord detection and event/replay behavior.
`event_manager_test`, `event_chain_test`,
`engine_events_test`, `replay_test`, and `net_events_test` cover the shared M4
implementation. `ymherya_rescue_test` checks first-rescue-wins, old/expired falls,
and winner feedback; it is a rule test, not an end-to-end multiplayer test.
Cave Ninja currently has no dedicated game regression target, so use its manual
event/network/replay checks in addition to the shared tests.

The shared object-model, object-system, camera, and gameplay-system tests use C++
`assert`. Release builds disable these assertions, so also run them in Debug:

```sh
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build-debug --config Debug --parallel 4
ctest --test-dir build-debug -C Debug -R "^(object_model|object_systems|camera|gameplay_systems)_test$" --output-on-failure
```

On Windows, copy the Debug ZeroMQ DLL into the selected Debug binary directory
before running these tests, as described above. Run network tests serially and
close existing game servers first; the tests start their own loopback servers.
If a test fails, rerun it with `ctest --test-dir build -C Release -R "test_name" -V`.

## Current limitations

- Cave Ninja's animation reads `playerTime.getLastDelta()` in
  [main.cpp](Games/skaveti/main.cpp). During playback at a different frame rate,
  its animation timing can differ even when position and death count reproduce.
  It should use `engine.getFrameDelta(Engine::PlayerTime)` for recorded timing.
- Replay is offline, in memory, and intended for the same build/process. Live
  network-session replay, persistent replay files, and cross-version determinism
  are outside the current implementation.
- Windows builds currently need the ZeroMQ runtime DLL copy described above.
- Use Release for the complete gameplay suite. The full Ashah route can exceed
  its 90-second CTest limit with an unoptimized Debug/software-rendering build;
  the Debug command above checks the older assertion-based shared tests.
- Hello Kitty does not implement replay; it is optional for CSC481 in the assignment.

## CSC581 performance analysis

The supplied benchmark compares binary and text object snapshots with the same
client-server architecture. It measures headless network-loop elapsed time and
snapshot sizes. Results describe networking throughput rather than graphical FPS.

| Experiment | Variable | Fixed conditions |
| --- | --- | --- |
| E1 | 10 / 100 / 500 server-owned moving objects | One client |
| E2 | 1 / 2 / 4 connected clients | 100 server-owned moving objects |
| E3 | 1 / 100 / 500 owned objects per client | Two clients and ten server objects |

Each format/condition has five repetitions, 200 warm-up iterations, and 5,000
measured iterations per client. The runner starts a fresh server for each case and
alternates format order between repetitions: 18 conditions and 90 runs in total.

### Collect new measurements

Close running game servers first; the runner manages its own server and clients.
The Release build above includes the required binaries. To build only those targets:

```sh
cmake --build build --config Release --target engine_server net_bench_client --parallel 4
```

Write a separate run folder to preserve the existing measurements:

```sh
bash Tools/net_experiments.sh build/Release Docs/Results/new_run/net_results.csv 5000 5
python3 Tools/net_analyze.py Docs/Results/new_run/net_results.csv
```

Arguments are binary directory, output CSV, measured iteration count, and repetitions.
The default port is 5555; `PORT=5566 bash Tools/net_experiments.sh ...` selects another
join port. The runner still uses the shared server's dedicated per-client ports.
The full experiment takes several minutes.

### Interpret the output

| Output | Purpose |
| --- | --- |
| `net_results.csv` | One raw measurement row per client per run |
| `summary.csv` / `summary.md` | Mean elapsed time, sample variance, standard deviation, and average bytes per snapshot |
| `figure1_E1.png` | Moving-object comparison |
| `figure2_E2.png` | Connected-client comparison |
| `figure3_E3.png` | Client-owned-object comparison |

For multi-client cases, client times are averaged within each run before calculating
statistics across five runs. Graph error bars show one sample standard deviation.
A lower mean time indicates faster completion of the same iteration count; variance
describes repeat-to-repeat variation. Text mean divided by binary mean gives the
text/binary time ratio.

Existing [results and methodology](Docs/Results/README.md), [summary tables](Docs/Results/summary.md),
and [raw measurements](Docs/Results/net_results.csv) are included. Binary had lower
mean elapsed time in all recorded conditions, though it did not always have lower
variance. Measurements used a local Apple Silicon MacBook Air, macOS, Release
binaries, and loopback TCP. They do not establish WAN or rendering performance.

For the individual writeup, explain the methodology, compare the measured means and
variances, discuss limitations, and reference the three performance figures by number
in the appendix. Individual papers, screenshot appendices, asset/source credits,
and actual submissions remain separate deliverables.

## Repository layout

```text
Engine/include/   Shared engine interfaces and components
Engine/src/       Graphics, physics, timing, objects, events, replay, and networking
Games/ashah/Game-1/  Lost Under the Sea: Abyss Run
Games/ashah/Game-2/  Midnight City
Games/ashah/Game-3/  Cape Clash
Games/skaveti/    Cave Ninja, Space Invaders, Brick Breaker
Games/ymherya/    Hello Kitty Adventure, Space Invaders (ymherya_invaders/)
Tests/            Shared tests and the headless networking benchmark client
Tools/            Performance experiments and code-reuse analysis
Docs/Design/      Architecture and gameplay design documents
Docs/Results/     Benchmark data, summaries, and figures
Docs/Milestones/  Existing team engine documents
Docs/Team/        Existing individual submission documents
ServerMain.cpp    Generic engine_server entry point
vendored/SDL/     Included SDL3 source
```

The generic server runs the legacy single-platform scene without options. For a
benchmark scene, specify its moving-object count:

```sh
./build/Release/engine_server --port 5555 --objects 100
```
