# Windows noBox campaign checks

These MinGW replays cover levels 8 through 14. They were checked with the Polish
CLAW.REZ. Each starts at spawn with health recovery and timed invulnerability.
Level 14 grants fire and ice swords during the ring phase. No route teleports Claw.

Build a dedicated test executable from the repository root in an environment
with MinGW, Ninja and the desktop port dependencies.

```sh
cmake -S platform/linux -B build-campaign -G Ninja -DCMAKE_BUILD_TYPE=Release -DRECLAW_NO_BOX2D=ON -DRECLAW_ROUTE_RNG=ON
cmake --build build-campaign
```

Stage ReClaw.exe in a separate game directory with the matching ASSETS.ZIP,
runtime libraries and game data. From a writable directory run
`python tests/windows/campaign/replay.py GAME_DIRECTORY 10` with the appropriate
path to the script. Choose a level from 8 to 14. The runner writes a log in the
current directory and the game writes screenshots in its own directory.

The optional linker wrappers reproduce the Linux random sequence during autoplay.
Leave the option off for normal builds. Keep the recorded order of commands,
especially on level 12. Level 10 uses adjusted parrot strikes and platform jumps.
The runner checks for map pickup, the tally screen and positive sampled health.
It deliberately disables saves and sound loading. Sound warnings are expected.
