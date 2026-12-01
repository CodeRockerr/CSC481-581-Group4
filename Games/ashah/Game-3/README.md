# Cape Clash

Volt and Frost take turns shooting on a rooftop. Win three rounds by taking away your opponent's health or knocking them off the roof. Volt moves faster and has more range. Frost moves more slowly and hits harder. **Solo** plays against the computer. **Multiplayer** plays against another person.

## Build and run

From the repository root, configure and build the game, server, and tests.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --target cape_clash cape_clash_server cape_clash_test
```

### macOS or Linux

```sh
./build/Release/cape_clash --solo
```

For a two-player match, run these commands in three terminals.

```sh
./build/Release/cape_clash_server
./build/Release/cape_clash --client 127.0.0.1 5557 binary
./build/Release/cape_clash --client 127.0.0.1 5557 text
```

### Windows PowerShell

After compiling with Visual Studio, make the matching ZeroMQ DLL available and start a solo match.

```powershell
Copy-Item .\build\_deps\libzmq-build\bin\Release\libzmq*.dll .\build\Release\ -Force
.\build\Release\cape_clash.exe --solo
```

For multiplayer, use three PowerShell windows from the repository root.

```powershell
.\build\Release\cape_clash_server.exe
.\build\Release\cape_clash.exe --client 127.0.0.1 5557 binary
.\build\Release\cape_clash.exe --client 127.0.0.1 5557 text
```

In either mode, press **Tab** to switch between Volt and Frost and **Enter** to lock in your pick. Online, each player picks a different fighter. The match starts when both players are ready. After the match, you can switch fighters and play again. The first two people to join can play. Everyone else can watch. For LAN play, replace `127.0.0.1` with the server's LAN address. The shared server uses port 5557 to join and ports starting at 6001 for player connections. Stop other engine servers that use the same player ports before starting a match.

## How to play

You have **15 seconds** to move, aim, and charge. You get one shot on your turn. The other fighter goes after your shot lands or misses. If you run out of time, the game releases any shot you were charging or passes your turn.

The dots show a reference path at 60% power. Set your aim and press Enter to lock your position and angle for the turn. Space also locks them when you start charging. Head hits do the most damage, then body hits, then leg hits. Faster impacts take away more health. Press S to fire your one full-power Super Shot per match. A roof barrier and a moving drone can stop shots. The barrier also stops fighters from walking through it.

| Keys | Action |
| --- | --- |
| Tab | Switch fighters before a match |
| Enter | Confirm your fighter or lock your aim during a turn |
| A / D or Left / Right | Move during your turn |
| Up / Down | Aim higher or lower before locking |
| Up + Down | Lock your aim |
| Hold Space, then release | Charge and fire. Tap for a light shot |
| Shift | Block once during the other fighter's shot. For one second, hits deal half damage |
| S | Fire a full-power Super Shot once per match |
| F | Switch display mode |
| P, 1 / 2 / 3 | Pause or pick half, normal, or double speed in solo mode |
| F5 / F6 / F7 | Record, stop, and play the last solo clip |
| Esc | Quit |

## Test Milestones 1–5

1. **Foundations.** Start a solo match, move, and change the aim and power. Watch the shot curve. Resize the window and try **F**.
2. **Time and networking.** Press **P** to pause the turn clock and shot. Resume and try **1**, **2**, and **3**. Connect a binary client and a text client. Check that both agree on the turn, hit location, and damage.
3. **Game objects.** Land shots to knock out a fighter. Check that shots stop on the barrier and drone, and that three round wins end the match.
4. **Events and replay.** Press **F5** before aiming, take a shot, then press **F6** and **F7**. The shot, hit, and turn repeat on playback. Online, both clients see the hit effect and health update.
5. **Pooling and input chords.** Try **Up** and **Down** separately, then press both together to lock aim. Press **S** for a Super Shot. The solo test also checks projectile slot reuse.

```sh
ctest --test-dir build -C Release -j 1 -R '^cape_clash_(solo|network)_test$' --output-on-failure
```

## Design decisions

- The game uses shared Input, Collision, Death, and Spawn events. Fighters and shots use the shared physics system with different gravity values. Small simulation steps keep shot paths and hit detection reliable.
- The same rules run in solo and multiplayer. The server controls turns, health, and fighter positions. Requests include the round and turn number, and both clients get the same shot and result.
- The aim guide uses a fixed charge and the same aiming and gravity rules as the shot. Damage depends on the shot's impact speed, where it hits, and whether the defender blocked.
- Solo replay saves the current turn, charge, remaining Super Shots, and the position and speed of any shot in flight. The game reserves 128 shared object slots and allows one live shot at a time.

## Art credits

- Volt, Frost, their projectile sheets, and the rooftop are original game artwork.
- Static Burst, Ice Shatter, Shield Bubble, Frost Armor, Lightning Bolt Flight, and Ice Shard are from [PVFX Foundry by nerijs](https://nerijs.itch.io/pvfx-foundry). The [included license](assets/PVFX-LICENSE.txt) identifies the CC0 sprite-sheet files.
