# Midnight City

Race three clockwise laps around the Neon Rainfall Circuit. Your neighborhood garage has one night to qualify, and the target is 55 seconds. Follow the flashing checkpoints, save nitro for a straight, and watch your speed at the hairpin.

## Run

From the repository root on macOS or Linux:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target midnight_city
./build/Release/midnight_city
```

On Windows, run the same CMake commands in PowerShell and launch `./build/Release/midnight_city.exe`.

## Play

| Control | Action |
| --- | --- |
| Enter | Start the countdown |
| W / Up | Accelerate |
| S / Down | Slow down and reverse |
| A / D or Left / Right | Steer |
| Space | Brake |
| W + Space | Fire nitro for 0.85 seconds. Release and press again after the four-second cooldown |
| P | Pause or resume the race, including the countdown and cooldown |
| 1 / 2 / 3 | Practice at half, normal, or double speed |
| F | Switch between percentage and pixel scaling. Resize the window to see the difference |
| R | Restart the race with a fresh countdown |
| F5 / F6 / F7 | Start recording, stop recording or playback, and play back the last recording |
| Esc | Quit |

Pass checkpoints 1, 2, and 3, then cross the finish line in the indicated direction to count a lap. Light rail contact slows the car. A heavy impact returns it to the last legal checkpoint and adds 2.5 seconds. The final screen shows your qualifying result, total time, lap splits, and recoveries.

## Engine features and tests

| Milestone | How to see it in Midnight City |
| --- | --- |
| 1 | Drive, brake, and resize the window. The game uses the shared engine for the SDL window, rendering, keyboard input, and transform integration |
| 2 | Pause mid-race or switch between 1, 2, and 3. The player timeline controls movement, the countdown, the race clock, and nitro. For networking, see the [Lost Under the Sea test steps](../Game-1/README.md) |
| 3 | Follow the circuit, hit a guardrail, or recover at a checkpoint. The shared object manager owns the camera-tracked car, map, colliders, spawn point, and spray effects |
| 4 | Start recording with F5, drive into a guardrail, stop with F6, then play back with F7. Shared input, collision, death, and spawn events drive the race. Replay restores race state and plays recorded inputs with their original timing. Lost Under the Sea demonstrates networked events |
| 5 | Press W + Space and watch the nitro meter. The shared input system recognizes the chord. The shared object pool supplies tire spray and reuses its slots after the effects expire |

The circuit image and its centerline share the same coordinates. Crossing a checkpoint requires moving through its line in the correct direction and order. This keeps lap counting consistent when a car backs across the line or tries to skip a sector. The race reserves 56 object slots before creating the scene, caps spray at 36, and skips spray when no pool slots remain.

Run the game tests from the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --target midnight_city_test
ctest --test-dir build -C Release -R "^midnight_city_test$" --output-on-failure
```

## Artwork

The race uses the supplied Neon Rainfall Circuit map, matching teal car, and 16:9 garage art. The menu button comes from [Kenney UI Pack 2.0](https://kenney-assets.itch.io/ui-pack), released under CC0. [License](assets/kenney-license.txt)
