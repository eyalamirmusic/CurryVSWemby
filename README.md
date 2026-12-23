# Curry VS Wemby

A brick-built one-on-one. Wemby, twice Steph's height, blocks everything and
dunks at will; Steph sees stars, remembers he can shoot, and wins it 15-12 from
half court. 66 seconds, the winner in slow motion, looping, with sound.

[Watch it in the browser](https://eyalamirmusic.github.io/CurryVSWemby/), in
one that has WebGPU.

[EACPModels](https://github.com/eyalamirmusic/EACPModels) draws and animates it
and [MakeASound](https://github.com/eyalamirmusic/MakeASound) plays it. Both
come through CPM, with [eacp](https://github.com/eyalamirmusic/eacp) under them.

## Build

CMake 3.31 or newer:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target CurryVSWemby
```

`-DCPM_EACPModels_SOURCE=<path>`, `-DCPM_MakeASound_SOURCE=<path>` and
`-DCPM_eacp_SOURCE=<path>` build against local checkouts.

For the web, with Emscripten 7.0.0 and Ninja:

```sh
emcmake cmake -G Ninja -B build-web -DCMAKE_BUILD_TYPE=Release -DCURRY_VS_WEMBY_TESTS=OFF
cmake --build build-web --target CurryVSWemby
```

`--target CurryVSWemby-run` then serves it and opens it in a browser. Its sound
plays on a thread of its own, so it needs a cross-origin isolated page and does
not open as a file. Where the server cannot send the headers for that,
`App/Web/ServiceWorker.js` adds them, reloading the page once. The story starts
once the shaders it needs are compiled (`App/PipelineWarmUp`), behind the
loading screen of `App/Web/PageHead.html`. Those of the other looks in the
settings are compiled while it plays, once it has kept up for some seconds; on a
touch device, or one that does not keep up, only when a look is picked. The look
on screen stays until the picked one is ready (`App/LookPreparation`).

Each push to `main` publishes it (`.github/workflows/pages.yml`).

## Controls

| Input | Does |
| --- | --- |
| Space | pause |
| Left, Right | the previous or next beat of the story |
| R | start over |
| F | switch between the directed camera and an orbit camera |
| Drag, wheel, pinch | orbit from where the directed camera was |
| Double click | back to the directed camera |
| M | mute |
| = and - | exposure |
| Settings, top left | quality, resolution and reflections, with the size drawn and the frames a second |

## Where things are

- `App/Shots.cpp` is the camera's shot list: when each shot starts, and where
  the camera is and looks as it starts and ends. The `.glb` has no camera.
- `App/CameraDirector` turns the list into a camera for a moment of the clip.
- `App/TimeWarp` maps playback time to clip time: the winning shot's slow motion.
- `App/Story` reads the beats, the score and the sound cues out of the `.glb`'s
  extras, and hands out the cues playback passes.
- `App/SoundBoard` plays them on MakeASound's mixer, over the crowd's loop.
- `Assets/src` makes the scene and the sounds. Edit those, not the `.glb` or
  the WAVs:

```sh
pip install numpy
python Assets/src/build_scene.py Assets
python Assets/src/build_sounds.py Assets/Sounds
```

## Without a window

```sh
CurryVSWemby --film frames --fps 30 --width 1280 --height 720
CurryVSWemby --soundtrack sound.wav
ffmpeg -framerate 30 -i frames/frame_%05d.png -i sound.wav \
    -c:v libx264 -pix_fmt yuv420p -c:a aac film.mp4
```

`--film` writes into a folder that already exists; `--from` and `--to` make a
part of the film or of the soundtrack, in seconds of playback, slow motion
included. Frames keep their numbers, so give ffmpeg `-start_number` for a part.

On Mesa's software Vulkan (lavapipe) every descriptor set is a memory mapping,
so long playback can pass Linux's limit and crash. `sysctl -w
vm.max_map_count=1048576` avoids it, as does filming a second or so at a time.

## The art

The figures, kits, court and scoreboard are original brick-built designs with
no team, league or toy-brand marks. Every sound is synthesised by
`build_sounds.py`; nothing is sampled.
