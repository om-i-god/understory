# Understory

Living, generative, nature-inspired visuals for OBS that listen to your music.

![All seventeen scenes, alternating Ink in colour and Pixel looks across the six palettes (Aurora shown in both)](docs/scenes.png)

Understory adds a video source to OBS. Point it at any audio (Desktop Audio, a mic, a media source)
and it grows a small world on screen that plays along with your music. It hears the kick, the snare and
the hi-hats separately and feeds them into the world the way wind moves grass or a current moves
water: the kick sends gusts and surges rolling across the scene, the snare a flutter, the hats a
glint, and the motion builds, carries and eases off rather than jumping on each hit. Loud passages
fill the world with light and life, quiet ones let it settle. Nothing ever freezes: in silence the
world keeps breathing.

## Scenes

| Scene | Kick | Snare | Hats | Loudness |
|---|---|---|---|---|
| Meadow | a gust front rolls across the slope and the grass, flowers and hedgerow lean in a travelling wave; seed heads let go | a flutter runs through the sward, a puff of pollen drifts off | dew and leaf edges glint | opens the flowers, brightens the meadow, the sway grows |
| Wind | a gust wave rolls across the field, the tree shudders | seeds and petals tear off, birds startle out of the grass | sparkle on the grass tips | sets the wind and burns off the cloud shadows |
| River | a current front rolls down the reach and the willows, reeds and ferns lean with it; a trout may leap | the leaves flutter and drops ring the margins, a trout rises, the ducks startle | sun glitter on the ripples | brightens the water; quiet leaves it dark and glassy |
| Rain | the rain slants harder and the grass, reeds and willow bow in a rolling gust; heavy drops ring the puddles | the grass and reeds shiver, spray crowns rise off the meadow, the frog leaps | the drizzle and wet stones glint, a bead drips off the willow | lightens and weighs down the sky, heavier rain; the swell opens a break in the clouds |
| Storm Front | the cloud decks drop and heave, the rain gusts | lightning inside the clouds; built-up storms fork to the ground | rain glints and splashes | gathers and lowers the clouds; quiet breaks them up |
| Pond | a ring and a sweep of light cross the pond, the willow curtains and reeds lean with the gust | the frog leaps with a splash, drops patter off the willows, a dragonfly darts | sun glints, a water strider strokes | light on the water; quiet leaves it glassy |
| Fireflies | a swell of glow rolls across the swarm, a gathering lifts, the reeds and willow lean | the swarm flutters, new fireflies rise out of the grass | far fireflies twinkle on the treeline, leaf rims glint | how many glow and how brightly |
| Mycelium | the nutrient current swells along the cords and packets ride it out from the spores; ferns and caps lean in the gust | a shiver spreads through the web from a fruiting body, ripe caps puff spores | glints travel through the growing tips and moss capsules, springtails hop | the whole network glows and grows, the current runs faster |
| Murmuration | the flock surges downwind and draws in on its heart, a gust front rolls through the reeds and trees | the sheet twists faster, a tear eases open in the ribbon, the reed plumes flutter | wing glints twinkle along the edges | the flock grows broader, brighter and wheels faster |
| Tide | a swell rolls along the shore and runs up the beach, the dune grass and kelp bow | spray bursts off the rocks and the sea stack, a moonlit cat's-paw drifts over the swells | the moon path glitters, foam fizzes | swell height and moonlight |
| Pollen & Seeds | a gust front rolls across the meadow and lifts the pollen clouds; a puff strips a ring of seeds from a clock | the meadow flutters and another clock scatters downwind | glints travel through the seeds, clocks and hedgerow blossom | how many seeds are in the air, and the light |
| Coral | a surge rolls through the kelp, seagrass and reef, the fish wheel | the fronds ripple and the reef spawns, bubbles rise, the clownfish dart | glints dance across the caustic light | sunlight reaching down through the water |
| Aurora | the curtains billow in a wave that runs along them, light swells out along the folds, the shore's spruces lean | the pink fringe blazes, the curtains stretch and a slow fold sways in | a drifting scatter of rays flares, stars and rime glint | curtain height and brightness |
| Snowfall | a gust front bends the forest and drives the snow, a laden bough sheds its snow and springs back up | a shiver runs through the boughs, a flurry whirls across the clearing; a strong crack sends the owl off | flakes, snow crystals and bough snow catch the light | heavier, swirling snowfall; moonlight breaks through onto the clearing |
| Dunes | a gust front rolls across the dunes: spindrift streams off the crests, the grass and palms bow, an avalanche slides | the ripples crawl and the sand lifts; now and then a dust devil spins up | sand grains glitter on the lit faces, stars swell | more sand streams off the crests, the light and the bloom brighten |
| Deep Sea | a surge rolls through the water: the bells pulse deeper and their glow travels from jelly to jelly, the sea pens and anemones lean | a soft ring of bioluminescence spreads, the lanternfish school flinches |  comb-jelly rainbows ripple, marine snow sparkles | how much of the abyss lights up |
| Misty Valley | a gust front rolls through the forest crowns, bamboo and reeds, the waterfall swells and mist rolls out along the valley floor | leaves and needles flutter, the old pine sheds needles, a crane lifts off the shallows | spray and dew twinkle, glitter runs down the river | the mist lifts to reveal the far peaks, the light warms, fireflies glow over the shallows |

Every place is inhabited, and its creatures answer the music too: a heron strikes on the snare in the marsh, pond and
river; a fox pounces into the snow; caribou lift their heads under the aurora; jerboas hop on the kick in the dunes;
frogs call in turn by the firefly pond; an octopus jets off the reef; a kingfisher dives; red deer shy from the lightning.
Many follow the living world, with butterflies in summer, bats and owls at night, and bare stalks in winter.

Every scene also keeps its finer mappings (bass, melody, individual frequency bands, stereo width,
the slow swell of a phrase). In Ink looks the glow itself breathes with the music.

### Follow the music

Set **Scene changes → Follow the music** and Understory becomes a director: it learns the character
of your set (how loud, how bright, how percussive, relative to the set itself) and the state of the
living world, and moves to a fitting scene at musical turning points — a drop landing might bring the
murmuration or the storm, a breakdown opens onto the tide, the deep sea or aurora. A long storm charge makes
Storm Front more likely, a wet world favours the river or the misty valley, a summer night favours fireflies, winter brings the snowfall and a dry summer the dunes. Scenes
dissolve into each other in organic patches, the new world spreading in like moss, and always stay at least the minutes you set, so each has time to grow.

### One living world

All Understory sources share a hidden ecosystem that remembers your set. A long storm swells the
river. A calm stretch breeds fireflies. Blooming meadows release pollen that feeds the reef and the
flock. Seasons turn with the music you play (about forty minutes of active music is a year): autumn
reddens and sheds leaves, winter turns rain to snow and strengthens the aurora. The world is saved
between OBS sessions; **Reset world** in the source settings starts fresh.

## Looks

- **Ink** — fine single-weight lines at full resolution.
- **Ink in colour** — the same fine lines, each part of nature in its palette hue: green stems and
  ferns, rose blooms, blue water, amber light.
- **Pixel** — low resolution, crisp pixels, six palettes (Moss, Dusk, Riverbed, Ember, Glacier, Lichen).
- **Mono-pixel** — pixel resolution, one colour, sixteen brightness levels.

**Bloom** adds a soft two-scale light, in the colour of whatever is shining, around bright lines in
Ink: fireflies get halos, aurora and lightning glow. **Tint** colours Ink and Mono-pixel; **Palette** colours Pixel and Ink in colour. **Paper** inverts to dark ink on a light ground.
Style, tint and palette can change live without resetting the scene.

## Controls

- **Scene**, **Listen to** (any audio source).
- **Look:** style, tint, palette, pixel size, ink resolution, bloom, faint-line lift, paper, output size.
- **Nature:** density, speed, reactivity, trails, scene crossfade time, scene changes (stay / cycle in
  order / follow the music), minutes per scene, seed.
- **Listening:** sensitivity, bass / mids / highs gain. The analyser auto-levels, so quiet and loud
  mixes both work; bass gain also scales the kick, mids the snare, highs the hats.
- **World:** share the living world (on by default), world speed, reset world.
- **Hotkeys** (Settings → Hotkeys): next scene, previous scene, cycle style.

## Performance

Each Understory source draws on its own worker thread; OBS's video thread only uploads finished
frames, so a busy moment in a scene never stalls your stream. Ink draws at 0.67× the output size by
default (a 1080p source draws at ~720p and upscales smoothly); raise **Ink resolution** for finer lines.

Ready-made downloads for macOS and Windows are on the
[Releases page](https://github.com/om-i-god/understory/releases/latest).

## Install (macOS, Apple Silicon, macOS 13+, OBS 32)

From a release: unzip `understory-macos-arm64.zip` and move `understory.plugin` into
`~/Library/Application Support/obs-studio/plugins/`. The plugin isn't notarized, so clear the download flag once:

```sh
xattr -dr com.apple.quarantine ~/Library/Application\ Support/obs-studio/plugins/understory.plugin
```

Or build it from source:

```sh
sh tools/install.sh        # fetches headers, builds, copies understory.plugin into
                           # ~/Library/Application Support/obs-studio/plugins/
```

Restart OBS, then **Sources → + → Understory (living nature)**.

## Install (Windows x64, OBS 32)

Download `understory-windows-x64.zip` from the [latest release](https://github.com/om-i-god/understory/releases/latest), unzip it,
and run `install.ps1` in an administrator PowerShell. With the GitHub CLI that is:

```powershell
gh release download -R om-i-god/understory -p understory-windows-x64.zip
Expand-Archive understory-windows-x64.zip -DestinationPath understory-windows-x64
cd understory-windows-x64
powershell -ExecutionPolicy Bypass -File install.ps1   # copies understory\ into C:\ProgramData\obs-studio\plugins\
```

Or copy the `understory` folder into `C:\ProgramData\obs-studio\plugins\` by hand. Restart OBS, then
**Sources → + → Understory (living nature)**.

Every push builds the Windows plugin with MSVC on GitHub Actions, runs the core tests, renders every
scene in every look, and loads the DLL into the real OBS for Windows headless (checking frames, lag and
the saved world). To build it yourself: Visual Studio 2022, `sh tools/fetch-deps.sh` (Git Bash), then
in a Developer PowerShell
`tools/make-obs-lib.ps1 -Dll "C:\Program Files\obs-studio\bin\64bit\obs.dll" -Out deps\obs.lib` and
`cmake -S . -B build -A x64 -DOBS_LIB="$PWD\deps\obs.lib"; cmake --build build --config Release` — the
plugin is staged in `build\stage\understory`.

## Develop

```sh
sh tools/fetch-deps.sh                                   # OBS headers + SIMDe into deps/
cmake -S . -B build -DUNDERSTORY_BUILD_PLUGIN=OFF && cmake --build build -j
./build/us_tests                                          # core + every scene × every style
./build/us_render --scene storm --synth --style ink --prewarm 40 --start 40 --seconds 10 --every 3 --out out/storm
./build-obs/obs_host_test build-obs/understory.plugin out/host meadow 4   # loads into OBS.app's libobs headless
US_BIG=1 ./build-obs/obs_host_test build-obs/understory.plugin out/host storm 5  # 1080p: fails if OBS lags
```

`us_render` renders any scene with real audio (`ffmpeg -i song.wav -f f32le -ac 2 -ar 48000 song.f32`
then `--audio song.f32`) or a built-in test track (`--journey 30` runs the follow-the-music director with a 30 s minimum), to frames you can turn into GIFs or video.

To see how visibly a scene answers the music, make the test tracks once and run the reactivity report:

```sh
python3 tools/testaudio/gen_tracks.py out/tracks          # breakbeat, hip-hop, techno, ambient, piano (needs numpy)
python3 tools/reactivity.py storm --tracks out/tracks     # picture change after each kick / snare / hat, brightness vs loudness
```
See `docs/design.md` for the architecture and `docs/scene-guide.md` for writing new scenes.
