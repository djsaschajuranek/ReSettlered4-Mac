<p align="center">
  <img src="assets/logo.png" alt="ReSettlered IV logo: a gold blackletter R with a Roman IV" width="160">
</p>

<h1 align="center">ReSettlered IV for Mac, with new gameplay and graphics</h1>

<p align="center">
  <b><em>The Settlers IV Gold</em> (<em>Die Siedler IV Gold</em>, the GOG version) as a native app for Macs with Apple Silicon.
  Play the Dark Tribe yourself, meet smarter computer players, play for two over the internet.
  With day and night, four seasons, weather and finer pixels.</b>
</p>

<p align="center">
  <b>English</b> · <a href="README.de.md">Deutsch</a>
</p>

> [!IMPORTANT]
> **No game files are included.** You need your own copy of *The Settlers
> IV Gold* from GOG (`S4_Main.exe` 2.50.1516). The game's code is translated
> on your Mac, and the finished app holds the game: never pass it on.

This is a fork of [ReSettlered IV](https://github.com/fthomys/ReSettlered4)
by fthomys, which translates the game's x86 code to C and runs it without
Wine or an emulator. All of that is their work. This version changes how the
game plays, adds the graphics and a simple way to build an app on a Mac. It is made and tested on Macs only. For Windows, Linux and Android use
the original.

## What it looks like

<table>
  <tr>
    <td width="50%"><img src="https://raw.githubusercontent.com/djsaschajuranek/ReSettlered4-Mac/pictures/summer.jpg" alt="A Roman town in summer"><br><sub>A Roman town in summer</sub></td>
    <td width="50%"><img src="https://raw.githubusercontent.com/djsaschajuranek/ReSettlered4-Mac/pictures/winter.jpg" alt="The same town in winter"><br><sub>The same town in winter</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="https://raw.githubusercontent.com/djsaschajuranek/ReSettlered4-Mac/pictures/night.jpg" alt="At night, with torches and fires"><br><sub>At night, with torches and fires</sub></td>
    <td width="50%"><img src="https://raw.githubusercontent.com/djsaschajuranek/ReSettlered4-Mac/pictures/winter-night.jpg" alt="A winter night"><br><sub>A winter night</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="https://raw.githubusercontent.com/djsaschajuranek/ReSettlered4-Mac/pictures/ruin.jpg" alt="One of the old places: a castle ruin by the sea"><br><sub>One of the old places: a castle ruin by the sea</sub></td>
    <td width="50%"><img src="https://raw.githubusercontent.com/djsaschajuranek/ReSettlered4-Mac/pictures/dark-tribe.jpg" alt="The Dark Tribe, which you can play yourself"><br><sub>The Dark Tribe, which you can play yourself</sub></td>
  </tr>
</table>

Everything new is listed under [What is different](#what-is-different-from-the-original-game).

## Get it running

You need a Mac with Apple Silicon (M1 or newer), macOS 14 or newer (tested on
macOS 27), about
3 GB of free disk space and your copy from GOG: its offline installer
`setup_the_settlers_4_gold_2.50.1516_v2_(30536).exe`, or the folder of an
installed game. All commands go into the **Terminal** app.

1. Install Apple's developer tools. A window opens, press **Install** and wait
   until it is done. If Terminal says they are already installed, go on:

   ```
   xcode-select --install
   ```

2. Install [Homebrew](https://brew.sh) if you do not have it, and run the
   commands it shows under "Next steps" at its end. Then:

   ```
   brew install sdl3 pkgconf
   ```

3. Fetch this project. Its folder's path must not contain spaces:

   ```
   git clone https://github.com/djsaschajuranek/ReSettlered4-Mac.git
   cd ReSettlered4-Mac
   ```

4. Build the app. Type `tools/mac-app.sh` and a space, drag the installer (or
   the game's folder) into the Terminal window, and press Return. If you
   type the path yourself, put it in quotes:

   ```
   tools/mac-app.sh "/path/to/setup_the_settlers_4_gold_2.50.1516_v2_(30536).exe"
   ```

   It took 40 seconds on an M4 Pro, other Macs need longer. The last line says
   `Done`.
5. `ReSettlered4.app` is now in the project's folder, `open .` shows it. Move it into
   your Applications folder and open it. The language is in the main menu under
   **Settings**, **General** and changes at the next start.

For a newer version: `cd ReSettlered4-Mac`, then `git pull`, then steps 4 and 5
again, replacing the old app. Only what changed is compiled.

### When it does not work

| What you see | What to do |
|---|---|
| `No Exe/S4_Main.exe in ...` | The folder is not the game's. It must hold `Exe/S4_Main.exe`. |
| `... is not the file ... describes` | The copy is another version. Only GOG's 2.50.1516 works. |
| `make cannot work in a path with spaces` | Move the project's folder, for example to your home folder. |
| `It did not compile` | The reason is at the end of `build-mac/build.log`. |
| The game is slow | In the main menu under **Settings**, **Graphics**, switch off **Finer pixels** first. |

Saved games, settings and the log are in
`~/Library/Application Support/ReSettlered4/`. In the Finder choose **Go**, **Go to
Folder...** and paste that path. A new build leaves them alone.

## What is different from the original game

### Playing
- Play the Dark Tribe yourself, alone or for two, with the game's own menus
  ([how it plays](#playing-the-dark-tribe)). Or have it as a computer opponent,
  also for two players together.
- Two players over the internet without a server: both exchange a code, for
  example by messenger. With voice chat (hold the **-** key).
- A saved game for two can be continued with an invitation.
- War and peace: offer peace, declare war, also with computer players.
- Computer players attack only towers they have found. Before an attack they send
  scouts and judge your army by what their men have seen.
- They prefer towers close by, go home when the next one is too strong, and
  differ in how patient they are.
- Many leaping fish in the water: a good place for a fisher. No fish to be seen:
  little to catch.
- Saves by itself every ten minutes.
- Carriers fetch goods in a more sensible order.

The pages for the code exchange are in German only so far.

### Graphics
- Finer pixels for the map, buildings, figures and menus. A small neural
  network draws them on your Mac from your own copy.
- Day and night, with lit windows, lamps, forges and torches.
- Four seasons. Snow lies on roofs, trees, ground and mountains, and settlers leave
  footprints in it.
- Rain, storms, snow, mist and cloud shadows, with fitting sounds.
- Trees and grass in the wind, waves with foam, birds, butterflies.
- Hens, cats, dogs, children and laundry around the houses, and trodden paths.
- New building animations: scaffold, walls, roof frame, tiles.
- Every people's start looks like its own land, with its trees, flowers and ground.
- Old places, others on each map: a castle ruin on a cliff, lighthouses, a
  colossus, columns, stone circles.
- Life by the sea: a reef, wrecks, crabs, turtles and flotsam.
- Surprises now and then: a whale, dolphins, a fox with her cubs, a sandstorm, a
  mirage, ghosts in the desert, snowmen, a feast in the evening.
- Traces of war: dark ground after fights, and fires where a house was lost.

Nearly every part has its switch in the main menu under **Settings**, **Graphics**.
None of it changes the game's rules, so two players may set it differently.

### Playing the Dark Tribe
1. Select a dark gardener and right-click green land. He makes it dark.
2. Choose the mushroom farm in the house menu and place it on dark land. It costs
   no material, and a farmer comes with it.
3. The farms bring mana. On the specialists page you order gardeners, shamans,
   swordsmen, bowmen and farmers. The temple makes them from mana.
4. Shamans enchant foreign settlers, your warriors destroy the enemy's towers.
5. With mana to spare, build more: a second temple (60 mana), a fortress (100) or a
   manacopter hall (100). They grow bit by bit as long as there is mana. They clear
   trees by themselves, but need a lot of dark land.
6. The hall builds you a manacopter. Left-click it, then right-click where it should
   land, across water too. Soldiers get in when you right-click it with them selected,
   and all get out where it lands.

It has no carriers, no wood and no stone. Without a temple or fortress you have lost.

### Limits
- Two players need this version on both Macs, at the same state.
- The connection is direct. Some networks, mobile ones above all, do not allow
  it.
- With all graphics on, the game takes about 2.5 GB of memory.
- The campaigns have not been played to their end.

## For developers

How it works is in [docs/architecture.md](docs/architecture.md), the graphics
in [docs/graphics.md](docs/graphics.md#the-living-map), building and testing in
[docs/development.md](docs/development.md), the rules for changes in
[CONTRIBUTING.md](CONTRIBUTING.md). All pages: [docs/](docs/README.md).

Most of the graphics is in `patches/s4/world.c`,
`runtime/world.metal` and `runtime/sharp.c`.

## Reporting problems

[Open an issue](https://github.com/djsaschajuranek/ReSettlered4-Mac/issues/new)
with `resettlered4.log` ([where it is](#when-it-does-not-work)). Please do not take problems with this version to the
original project. Never attach game files, `gen/` or the finished app.

## License and thanks

GPL-3.0-or-later, see [LICENSE](LICENSE). Based on
[ReSettlered IV](https://github.com/fthomys/ReSettlered4) by fthomys.
Third-party code and the network's weights keep their own licenses, see
[CREDITS.md](CREDITS.md). The pictures above show the game's artwork,
which belongs to Ubisoft. What else stays under the game's copyright is in
[LEGAL.md](LEGAL.md), what goes over the network in [PRIVACY.md](PRIVACY.md).

This project is not affiliated with Ubisoft, Blue Byte or GOG.

Most of the changes in this version were written by AI: Claude (Anthropic),
working in Claude Code.
