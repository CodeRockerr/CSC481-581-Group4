# Midnight City

After the storm, your garage has one run to keep its place in the city league. Qualify by finishing three clockwise laps of the Neon Rainfall Circuit in 55 seconds at normal speed.

## Run

From the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --target midnight_city midnight_city_server
./build/Release/midnight_city
```

Windows uses `./build/Release/midnight_city.exe`. Follow the [root guide](../../../README.md#windows-runtime-dlls) for the Windows ZeroMQ DLL.

## Play

| Control | Action |
| --- | --- |
| Enter | Start the countdown. Drive when GO appears |
| W / Up | Accelerate |
| S / Down | Slow down and reverse |
| A / D or Left / Right | Steer |
| Space | Brake with the accelerator released. This also cancels active nitro |
| W + Space or Up + Space | Boost for 0.85 seconds with an exhaust flame. Release and press again after the four-second cooldown |
| P | Pause or resume your car, traffic, countdown, and timers |
| 1 / 2 / 3 | Half, normal, or double speed. A run that uses half or double speed counts as practice |
| F | Toggle proportional or fixed-pixel view. The HUD shows the active mode |
| H | Show or hide recent race events |
| R | Restart from the grid |
| F5 / F6 / F7 | Record, stop, and play back the latest offline recording |
| Esc | Quit |

Follow the glowing checkpoints in order and cross the finish line in the indicated direction. Watch for the sweeper on the open road before the tunnel, the striped barricade on the start straight, and the service van near the hairpin exit. All three leave a lane open. Light rail contact slows you down. Hitting a barricade or vehicle, or striking the rail hard, returns you to the last cleared checkpoint and adds 2.5 seconds. The results show the qualifying decision, total time, lap splits, and recoveries. They also show your personal best for the current session and how much faster or slower you ran than the previous best. Only completed, normal-speed live runs count toward it.

## Multiplayer time trial

Each driver runs their own time trial. Other cars appear as non-colliding ghosts. The server mode also shows their checkpoint and lap messages in **H**. Pausing freezes your own car and traffic while ghost updates continue. Record and play back replays in offline mode.

Run each command in its own terminal. Start the server first:

```sh
./build/Release/midnight_city_server
./build/Release/midnight_city --client 127.0.0.1 5556 binary
./build/Release/midnight_city --client 127.0.0.1 5556 text
```

For direct peer racing, start two clients:

```sh
./build/Release/midnight_city --p2p 6001 127.0.0.1:6002
./build/Release/midnight_city --p2p 6002 127.0.0.1:6001
```

## Verify Milestones 1–5

| Milestone | What to try | Shared engine features |
| --- | --- | --- |
| 1 | Drive, brake, hit traffic, and press F before resizing the window | SDL window and renderer, keyboard input, transform and physics-body integration, overlap collision, and two scaling modes |
| 2 | Pause during a race and try 1/2/3. Run both network examples | Anchored player timeline, multithreaded frame loop, asynchronous ZeroMQ client-server, independent send intervals, and direct peer sessions |
| 3 | Follow the camera through the tunnel and hit a vehicle or the fixed barricade. In a race session, watch the other car cross the screen | Component-based objects, vertical and horizontal movement paths, camera, named spawn points, death zones, network identities, and binary/text snapshots |
| 4 | Press H, record a crash and recovery, and replay it. In server mode, cross a checkpoint and look for the message in the other window | Queued Input, Collision, Death and Spawn events, replay state hooks, and reliable checkpoint events through the network bridge |
| 5 | Try each accelerator and Space on their own, then try each nitro chord | Shared input chords and pooled objects. Spray slots are reused after expiry, and the race continues if the pool fills |

The track image and centerline share coordinates. A foreground mask samples the same tunnel art so the roof and supports draw over cars. Gate direction and order prevent shortcuts and repeated finish crossings. The 72-object pool has room for the scene, up to 36 spray effects, and up to eight visible rival cars. Drivers own their local results and traffic timing.

Run the gameplay and loopback network regressions:

```sh
cmake --build build --config Release --target midnight_city_test midnight_city_network_test
ctest --test-dir build -C Release -j 1 -R "^midnight_city(_network)?_test$" --output-on-failure
```

## Artwork

The race uses the supplied circuit map, garage art, and sprites for the teal car, sweeper, service van, and barricade. The foreground layer samples the tunnel art at runtime. The menu button comes from the [Kenney UI Pack 2.0](https://kenney-assets.itch.io/ui-pack), released under CC0. [License](assets/kenney-license.txt)
