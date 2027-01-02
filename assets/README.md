# The ReSettlered IV logo

ReSettlered II's logo with IV in place of II (owner, 2026-12-06): a gold
blackletter R that fills the picture, with a large IV in Roman capitals
(Cinzel Black) over its lower right leg, in the same gold with a thinner,
darker outline (the blackletter's I reads as J). The project's own work
under its license; only the style of the games' title lettering is
borrowed.

| File | Use |
|---|---|
| `logo.png` | 1024 pixels, wherever the project needs its logo |
| `icon-16.png` to `icon-256.png` | the window and task bar icon, and the logo on the launcher's pages; the build turns them into `build/icon.c` with `tools/pngtoc.c`; the AppImage's icon is `icon-256.png` |
| `icon.ico` | the same sizes for Windows: the program's icon in Explorer (`packaging/windows/resettlered4.rc`) and the installer's |
| `icon.icns` | a macOS app's icon, 16 to 1024 pixels |
| `installer-back-*.png` | the Windows installer's background, the launcher's brown rock |
| `installer-side-*.png` | the installer's first and last page: a moss green panel in a gold frame with the logo and the name |
| `installer-small-*.png` | the logo in the corner of the installer's other pages |

All of them come from `tools/logo.py`, which draws the R in UnifrakturCook
(`third_party/unifrakturcook`, SIL Open Font License 1.1) at four times
each size and scales it down. The installer's pictures come in the sizes
Inno Setup's areas have at 100, 150, 200 and 250 percent display scaling,
and Setup takes the closest; their rock, moss and gold are the noise
textures of `runtime/ui.c`, made the same way. To change the logo, change
the script and run it (it needs Pillow); the build only reads the PNG
files.

# The pictures in `world/`

`ruin.pic`, a castle ruin on a cliff, and `rock.pic`, the lighthouse's rock,
are the project's own work, modelled and rendered in Blender, under its
license. Width and height as two bytes each, 256 colours as RGBA, a byte for
each dot, half a pixel of the game wide.

`finds.pic` comes from Blender too: boats, driftwood, barrels, crates, an
anchor, stones, pebbles, fallen trunks and kelp, each dry and
under snow, with the sand or snow it lies in and its shadow. The number of
pictures as two bytes, 256 colours as RGBA, then for each picture its width,
its height and its dots as above; `place_finds` in `world_beach.h` knows the
order.
