# Cave Ninja (Sai Sumedh Kaveti)

## Milestone 1 (graded version)
The Milestone 1 game is tagged `milestone-1` (commit `dd877de`).
`main` holds later milestone work (networking), so please use the tag.

Requirements: CMake, Ninja, a C++17 compiler. SDL3 is vendored, no install needed.

    git clone https://github.com/CodeRockerr/CSC481-581-Group4.git
    cd CSC481-581-Group4
    git checkout milestone-1
    cmake -S . -B build -G Ninja
    cmake --build build
    ./build/skaveti_game

Run from the repository root, not from inside `build/`. Image paths are relative to the root.

## Milestone 2 (graded version)
The Milestone 2 game is tagged `milestone-2` (commit `b22da95`, the last commit before the deadline).
`main` holds later milestone work (object model), so please use the tag.

Requirements: CMake, Ninja, a C++17 compiler, and internet access on the first build (CMake downloads libzmq 4.3.5). SDL3 is vendored, no install needed.

    git clone https://github.com/CodeRockerr/CSC481-581-Group4.git
    cd CSC481-581-Group4
    git checkout milestone-2
    cmake -S . -B build -G Ninja
    cmake --build build

From Milestone 2 on, the executables are in `build/Release/`. Run every command from the repository root.

Offline:

    ./build/Release/skaveti_game

Client-server (start the server, then up to three clients, each in its own terminal):

    ./build/Release/skaveti_server
    ./build/Release/skaveti_game --client localhost 5555

The server listens on port 5555 unless you pass another port: `./build/Release/skaveti_server 5566`.

Peer-to-peer (no server, one peer per terminal):

    ./build/Release/skaveti_game --p2p 6001 127.0.0.1:6002 127.0.0.1:6003
    ./build/Release/skaveti_game --p2p 6002 127.0.0.1:6001 127.0.0.1:6003
    ./build/Release/skaveti_game --p2p 6003 127.0.0.1:6001 127.0.0.1:6002

What it shows:
- The ninja runs on `PlayerTime`; the moving platform and the shadow wisp run on `WorldTime`
- Pausing or slowing the ninja does not change the platform or the wisp
- In client mode the server owns the platform; in peer-to-peer mode every peer computes it from a shared start time, with no server
- Every window shows every connected ninja
- Clients at 0.5x, 1x and 2x run their loops at about 30, 60 and 120 Hz and still see the platform in the same place
- The ninja rides the moving platform

## Milestone 3
Milestone 3 moves Cave Ninja onto the component-based object model, the shared gameplay systems and the new object networking. It was merged in PR #16.

Requirements: CMake, a C++17 compiler, and internet access on the first build (CMake downloads libzmq 4.3.5). SDL3 is vendored, no install needed.

    git clone https://github.com/CodeRockerr/CSC481-581-Group4.git
    cd CSC481-581-Group4
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j8

Run every command from the repository root. Executables are in `build/Release/`.

Offline:

    ./build/Release/skaveti_game

Client-server (start the server, then up to four clients, each in its own terminal; the last word picks the wire format, `binary` or `text`):

    ./build/Release/skaveti_server
    ./build/Release/skaveti_game --client 127.0.0.1 5555 binary
    ./build/Release/skaveti_game --client 127.0.0.1 5555 text

Peer-to-peer (no server):

    ./build/Release/skaveti_game --p2p 6001 127.0.0.1:6002
    ./build/Release/skaveti_game --p2p 6002 127.0.0.1:6001

Networking test (should print `ALL PASSED`):

    ./build/Release/net_sync_test

What it shows:
- Every object is a GameObject built from components (no Entity class)
- Four static platforms with different positions, sizes and colours
- Three moving platforms (horizontal, vertical, circular) using `MovementPath`; the server owns them in client mode
- Hidden spawn points (`SpawnPoint`) and death zones (`DeathZone`); any death returns the ninja to the last checkpoint reached (start, mid, late)
- Side scrolling: two hidden boundaries move the camera as the ninja walks; the camera re-centres after a respawn
- Every window shows every connected ninja; a player who quits or crashes is removed from all other windows

Milestone 3 keys (in addition to the controls below):
- H: show / hide hidden objects (green spawn points, red death zones, blue scroll boundaries)

## Milestone 4 (current version on `main`)
Cave Ninja now runs on events: input, collision, death and spawn each have a handler. Death is shared across the network, and replay works offline. Merged in PR #29.

Build and run the same way as Milestone 3, from the repository root.

Offline (replay works here):

    ./build/Release/skaveti_game

Client-server (start the server, then two clients, each in its own terminal; the last word picks the wire format, `binary` or `text`):

    ./build/Release/skaveti_server 5555
    ./build/Release/skaveti_game --client 127.0.0.1 5555 binary
    ./build/Release/skaveti_game --client 127.0.0.1 5555 text

Milestone 4 keys:
- R: start recording
- T: stop recording
- Y: play back the recording (offline only)
The title bar shows REC, REPLAY or live.

What it shows:
- Four gameplay events (input, collision, death, spawn), each with its own handler
- A shared Death event: when one client dies, the other client's replica of that ninja flashes red and its "remote deaths" counter rises
- Offline replay through the engine's ReplayController

Tests:

    ctest --test-dir build -C Release --output-on-failure

Design notes: `Docs/Design/Design_NetEvents.md`.

## Controls
- Move: A/D or Left/Right
- Jump: W, Up or Space
- Toggle scaling (pixel vs percentage): Tab
- Touching the shadow wisp or falling into a pit respawns the player (at the last checkpoint from Milestone 3 on)
- R / T / Y: record, stop and play back a replay (offline only)

Milestone 2 time controls (only the local ninja changes):
- P: pause / unpause
- 1: 0.5x speed
- 2: 1x speed
- 3: 2x speed

## Files
- `Games/skaveti/main.cpp`: the game
- `Games/skaveti/server.cpp`: the Cave Ninja server (owns the moving platforms from Milestone 3 on)
- `Games/skaveti/CaveLevel.h`: level layout shared by the game and the server (Milestone 3)
- `Games/skaveti/assets/`: images
- `Engine/`: the shared team engine

## Milestone 5: Space Invaders and Brick Breaker

Two new non-platformer games on the same engine. Both keep every GameObject in a fixed
pool (`GameObjectManager::usePool`), so the POOL gauge in the top-right corner shows real
engine numbers. All art (pixel-art sprites, the font, backgrounds) is generated in code at
startup in `common/ArcadeArt.h`, so there are no image files to ship. Build as above, then from the repository root:

    ./build/Release/skaveti_invaders
    ./build/Release/skaveti_breaker

No server, assets or network are needed.

### Space Invaders (`SpaceInvaders/`)

5 rows x 11 invaders that march sideways, step down at the walls and speed up as they die.
The lowest invader in a random column shoots back. You lose when your 3 lives are gone or
the formation reaches your ship. Every kill bursts into pooled particles. Pool: 320 slots.

| Key | Action |
| --- | --- |
| A / D or Left / Right | Move the ship |
| Space / W / Up | Fire |
| **Left + Right together** (A + D) | **Chord: five-bullet spread shot** (3 s cooldown, HUD gauge) |
| Enter | Restart after a win or loss |
| P, 1 / 2 / 3 | Pause, half / normal / double speed (engine keys) |

### Brick Breaker (`BrickBreaker/`)

6 x 12 bricks; the top two rows take two hits. The ball's bounce angle depends on where it
lands on the paddle. Losing every ball costs a life (it goes through the engine's
Death -> Spawn events). Steel bricks crack on the first hit. Broken bricks throw pooled
shards that fall under the engine's gravity, and every ball leaves a pooled light trail.
Pool: 340 slots; trails and shards may never use the last 30, so multiball always has room.

| Key | Action |
| --- | --- |
| A / D or Left / Right | Move the paddle |
| Space / W / Up | Serve the ball |
| **Left + Right together** (A + D) | **Chord: multiball, every ball splits into three** (6 s cooldown, HUD gauge) |
| Enter | Restart after a win or loss |
| P, 1 / 2 / 3 | Pause, half / normal / double speed (engine keys) |

In both games the chord's keys already move the player on their own. Each game registers the
chord once with the engine's chord system (`InputSystem::registerChord`, via
`Arcade::registerMoveChord` in `common/ArcadeKit.h`): A+D as `chord_spread_shot` /
`chord_multiball`, and Left+Right arrows under the same name plus `_arrows`. The engine raises
one Input event per press (a key must be released before it fires again), and the game's
handler reacts to it. Held together the two keys also cancel each other's movement (axis 0),
so the ship or paddle stands still while the chord fires.

### Automated playthroughs

    ctest --test-dir build -C Release -R "skaveti_(invaders|breaker)_test" --output-on-failure

Each runs the real game with a scripted player at 4x speed: play to the end, restart, lose
on purpose, restart. It fails if the pool and the manager ever disagree, if a restart does
not return to the starting state, or (Brick Breaker) if the multiball chord never fires.
Add `--shots <prefix>` when running an executable with `--verify` to save BMP screenshots.

### Code reuse

    python3 Tools/reuse_diff.py

reports line counts and pairwise diffs between Cave Ninja, Space Invaders and Brick
Breaker, plus how much of the engine changed this milestone.
