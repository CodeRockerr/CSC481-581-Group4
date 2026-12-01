# Cape Clash

Cape Clash is a turn-based rooftop duel between **Volt, God of Thunder**, and **Frost, Snow Goddess**. Take turns lining up arcing shots around a rooftop barricade and a moving patrol drone. Win a round by bringing your opponent to zero health or knocking them off the roof. The first fighter to win three rounds wins the match.

Play **Solo** against the computer or **Multiplayer** against another player on the same computer or local network.

## Build and run

You need Git, CMake, and a C++17 compiler. The repository includes SDL3. The first CMake configuration needs an internet connection to download ZeroMQ.

Run these commands from the repository root to build the game, server, and tests.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --target cape_clash cape_clash_server cape_clash_test
```

### Solo

Run this command on macOS or Linux.

```sh
./build/Release/cape_clash --solo
```

After building with Visual Studio on Windows, copy the ZeroMQ runtime DLL into the Release folder and launch the game from PowerShell.

```powershell
Copy-Item .\build\_deps\libzmq-build\bin\Release\libzmq*.dll .\build\Release\ -Force
.\build\Release\cape_clash.exe --solo
```

Press **Tab** to switch fighters and **Enter** to start. The computer plays the other fighter.

### Two players on one computer

Run each line in a separate terminal from the repository root. Start the server first, then launch both players. Keep the server running during the match.

#### macOS or Linux

```sh
./build/Release/cape_clash_server
./build/Release/cape_clash --client 127.0.0.1 5557 binary
./build/Release/cape_clash --client 127.0.0.1 5557 text
```

#### Windows PowerShell

Copy the DLL as shown under Solo before opening the three terminals.

```powershell
.\build\Release\cape_clash_server.exe
.\build\Release\cape_clash.exe --client 127.0.0.1 5557 binary
.\build\Release\cape_clash.exe --client 127.0.0.1 5557 text
```

In each window, press **Tab** to pick a different fighter and **Enter** to confirm. The match starts when both players are ready. Click the window you want to control. If you share one keyboard, switch window focus when you need to aim or defend. Additional clients can watch.

### Two players on a local network

Run the server on one computer. On each player’s computer, run the client command and replace `127.0.0.1` with the server computer’s local IP address. Both clients can use either wire format. The examples use one of each to demonstrate both formats.

The server listens on TCP port `5557` for joining and assigns player connections starting at TCP port `6001`. Those ports need to be reachable from both clients. If another engine server is using the same ports, stop it before launching Cape Clash.

## How to play

1. **Position and aim.** When the game shows **YOUR TURN**, you have **15 seconds** to prepare one shot. Move with **A/D** or **Left/Right** and aim with **Up/Down**. The dotted line shows a reference path at **60% power**. Press **Enter** to lock your position and aim. Starting to charge also locks them.
2. **Charge and shoot.** Hold **Space** to fill the power meter, then release it to fire. Tap for a light shot. More power gives the shot more range. If time runs out while charging, the game releases your shot at its current power. If you haven’t started charging, your turn passes.
3. **Try a Super Shot.** Press **S** on your turn to fire a stronger shot immediately at full power. Each fighter gets **one Super Shot per match**.
4. **Defend.** Press **Shift** during the other fighter’s turn. A shield halves damage if the shot hits you and lowers when the shot is resolved. Each fighter gets **two shields for the whole match**. Raising a shield spends one even if the shot misses. The HUD shows how many you have left.
5. **Watch where shots land.** Faster impacts deal more damage. Head hits do the most, followed by body and leg hits. The patrol drone and barricade stop shots, and the barricade stops fighters from walking through it. A shot that hits an obstacle or misses still passes the turn.
6. **Finish the match.** Each new round restores both fighters to full health and their starting positions. Remaining shields and Super Shots carry across rounds. At three round wins, the scorecard shows rounds won, shots fired, hits, damage dealt, and shields used. Press **H** for the last eight turn results. Close history before using **Tab** and **Enter** to start a rematch.

## Controls

| Key | Action |
| --- | --- |
| Tab | Switch fighters at the selection screen |
| Enter | Confirm your fighter, start a rematch, or lock your aim during your turn |
| A / D or Left / Right | Move during your turn before locking aim |
| W or Up | Aim higher |
| Down | Aim lower |
| Up + Down | Lock your aim |
| Hold Space, then release | Charge and fire one shot |
| Shift | Raise a shield during your opponent’s turn |
| S | Fire your Super Shot |
| H | Open or close match history |
| F | Switch between scaled and fixed-pixel display |
| P | Pause or resume in Solo |
| 1 / 2 / 3 | Set Solo speed to half, normal, or double |
| F5 / F6 / F7 | Start recording, stop recording, or play the latest Solo replay |
| Esc | Quit |

### Record a Solo replay

Press **F5** before aiming, then take a shot. Press **F6** to stop and **F7** to play the clip from where recording began. A replay is kept for the current session. Press **H** during or after playback to inspect the recorded turn results.

## Test Milestones 1–5

1. **Foundations.** Start a solo match, move, and change the aim and power. Watch the shot curve. Resize the window and try **F**.
2. **Time and networking.** Press **P** to pause the turn clock and shot. Resume and try **1**, **2**, and **3**. Connect a binary client and a text client. Check that both agree on the turn, hit location, and damage.
3. **Game objects.** Land shots to knock out a fighter. Check that shots stop on the barrier and drone, and that three round wins end the match.
4. **Events and replay.** Record a Solo turn, then play it back. Check that the shot, hit, and turn result repeat. Online, both clients should see the hit effect and health update.
5. **Pooling and input chords.** Try **Up** and **Down** separately, then press both together to lock aim. Press **S** for a Super Shot. The solo test also checks projectile slot reuse.

Stop any running copies of the server and run this command from the repository root.

```sh
ctest --test-dir build -C Release -j 1 -R '^cape_clash_(solo|network)_test$' --output-on-failure
```

## Design decisions

- The game uses shared Input, Collision, Death, and Spawn events. Fighters and shots use the shared physics system with different gravity values. Small simulation steps keep shot paths and hit detection reliable.
- The same rules run in Solo and Multiplayer. The server controls turns, health, and fighter positions. Requests include the round and turn number, and both clients get the same shot and result.
- The aim guide uses a fixed charge and the same aiming and gravity rules as the shot. Damage depends on the shot’s impact speed, where it hits, and whether the defender blocked.
- Solo replay saves the current turn, charge, shield and Super Shot counts, and the position and speed of any shot in flight. The game reserves 128 shared object slots and allows one live shot at a time.

## Art credits

- Volt, Frost, their projectile sheets, the rooftop, the barricade, and the patrol drone are original game artwork.
- Static Burst, Ice Shatter, Shield Bubble, Frost Armor, Lightning Bolt Flight, and Ice Shard are available as CC0 sprite sheets. [PVFX Foundry by nerijs](https://nerijs.itch.io/pvfx-foundry) · [Included license](assets/PVFX-LICENSE.txt)
