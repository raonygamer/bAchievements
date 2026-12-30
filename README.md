# bAchievements

Twenty achievements for [BLACK on bRunner](https://github.com/raonygamer/bRunner), with a separate record for each saved operator. The mod needs [bFoundry](https://github.com/raonygamer/bFoundry) 1.4.38 or later in the 1.x series and a matching mod ABI. It works on its own.

## Play

Put the `.bmod` for your platform in the runner's `mods` folder and enable **bAchievements**. Choose an operator and open **Achievements** from the main menu or pause menu. Move through the list to see each requirement. A filled star marks an earned award. **Operator Profile** also shows the total.

The mod uses BLACK's menu fonts, navigation and animation setting. Unlocks appear one at a time without interrupting play. English, French, German, Italian and Spanish are included.

| Awards | Requirement |
| --- | --- |
| Eight mission awards | Finish each campaign mission on any difficulty. |
| Tour of Duty | Finish all eight missions. The difficulties can vary. |
| Hard Target and Black Operator | Meet the objective target in every mission on Hard and on Black Ops, respectively. |
| Full Clearance | Finish every mission on each of BLACK's four difficulties. |
| First Contact and One-Man Army | Get your first kill and reach 50 kills in a single mission. |
| Dead Centre and Chain Reaction | Get 12 headshot kills in one mission and a four-kill streak. |
| Paper Trail | Collect five pieces of intel in one mission. |
| Loose Ends | Complete eight secondary objectives in one mission. Destruction does not count. |
| Clean Sweep | Complete blackmail, intel, recon and armament objectives in the same mission. |
| Dossier Closed | Earn the other 19 awards on this operator. |

On a fresh campaign, BLACK offers to save your operator after the first mission. Until then, awards stay in memory. Save the operator to keep them. Existing campaign results are credited silently when the profile loads. Combat and secondary objectives use BLACK's live local score. A checkpoint reload or a replay can improve a personal best. Repeating the same count never adds it twice. BLACK records a streak only once it reaches four.

## Saves

Progress lives in `bachievements/` under the selected hard disk, normally `storage/` beside the runner. A custom `--hdd` keeps its own records. Back up this folder together with the matching game saves while the game is closed.

The mod never writes to BLACK's save files. A ledger contains counters, mission masks and fingerprints of the save container and slot image. It contains no player name or game save data. The mod follows saves and renames it observes. Reusing a slot or replacing its contents outside the mod starts a separate record. If you save while the mod is disabled, the changed image may look like a replacement on the next load. Campaign results can still be recovered from that profile.

A damaged ledger moves to a `.damaged` backup before new progress is stored. Inaccessible files and newer formats stay untouched. A warning on the achievements page indicates when storage is unavailable. If a write fails during play, the mod retains the latest progress in memory and retries after 15 seconds or when you leave the profile.

## Build

Use the [bRunner build prerequisites](https://github.com/raonygamer/bRunner#building), including the Python environment for bFoundry's build tools. Put a recursive bRunner checkout beside this repository or pass `-DBRUNNER_SOURCE_DIR=/path/to/bRunner` at configure time. With bRunner and bFoundry on compatible revisions, build the mod and run the tests from this directory.

```sh
cmake --preset linux-release
cmake --build --preset linux-release --target bAchievements brunner-tests --parallel 4
ctest --test-dir out/build/linux-release --output-on-failure -R '^achievements-'
```

The standalone build writes `out/build/linux-release/bachievements@0.1.0.bmod`. Use the `windows-release` preset in a Windows toolchain environment. Each build includes a library for the selected platform.

To reuse an existing runner SDK build, add this checkout to `BRUNNER_MOD_SOURCES` at configuration and build just the mod target. Preserve other entries in that CMake list.

```sh
cmake -S ../bRunner -B /path/to/runner-build -DBRUNNER_MOD_SOURCES="$PWD"
cmake --build /path/to/runner-build --target bAchievements --parallel 4
```

The [ledger](tests/LedgerTest.cpp), [storage](tests/ArchiveTest.cpp) and [package](tests/PackageTest.cpp) tests use synthetic profiles and the built archive. They need no disc or existing save.

## License

[GPLv3](LICENSE). Development is on `dev`. The repository includes no game data.
