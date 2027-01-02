# HD movies

The source of the remastered movies of the port (`OPN_HD.mp4`, `TYK_HD.mp4`, `END_HD.mp4`, `LOGO_HD.mp4`).

There are no `.blend` scene files. Python code builds every scene in Blender: this folder is the whole source.

License: AGPL-3.0-or-later, as the repository. The scans and sky photographs that `assets/get.py` downloads are CC0 (Poly Haven).

## Not in this folder

Nothing of the game is here. Take these from your own disc:

- `orig/OPN.mp4`, `orig/TYK.mp4`, `orig/END.mp4`: the original movies. `grade.py` matches the brightness to them.
- `snd/OPN.wav`, `snd/TYK.wav`, `snd/END.wav`: their sound. `edit.py` adds it.

Not published at all:

- `konami/shapes.json`: the outlines of the Konami logo, traced from the intro. Without this file the Konami intro does not build.

## What you need

- Blender 5.3 (Cycles). `r.sh` expects it in `C:\Program Files\Blender Foundation\Blender 5.3`.
- Python 3 with `numpy`, `opencv-python`, `scipy`, `warp-lang`. Some comparison and logo tools also use `pillow` and `torch`.
- `ffmpeg`, Git Bash, an NVIDIA graphics card for the simulations.

## Build

```bash
python assets/get.py            # downloads the CC0 scans, about 2.7 GB
python skyphoto.py              # makes the skies in cache/
```

The storm of the TYK movie (1280x720):

```bash
python skysim.py tmp/skyclouds 0 212
python eyewp.py tmp/vclouds 168 288
bash r.sh vortex 20 tmp/unused.png --mods castledump   # the castle as points: tmp/castle2_points.npy
python eyesim.py tmp/vclouds tmp/iclouds
bash storm_final.sh             # frames/tyk720; it can be stopped and started again
python assemble.py frames/tyk720 tyk_720.mp4
```

The other shots (1920x1080):

```bash
python mapdraw.py                               # the sea chart of the shot "map"
bash final.sh "map lakeA orbit towers end under"   # frames/final
python edit.py OPN frames/final out/OPN_new.mp4
python grade.py OPN                             # game_hd/OPN_HD.mp4
```

The Konami intro (1280x720, second take). It needs `konami/shapes.json` (not published, see above) and `snd/LOGO.wav` from your own disc:

```bash
export BURSTSET=2
python burst_sim.py                             # cache/burst2: the soil and the stones
bash py.sh burst_dust.py                        # the dust
T=$(python -c 'print(",".join(f"{n / 24:.5f}" for n in range(136)))' | tr -d '\r')
FINAL=1 bash r.sh burst "$T" "frames/burst2_720/{n}.png" --skip --res 1280x720 --spp 96 --noise .05 --blur
python burst2_card.py frames/burst2_720 konami2_720.mp4
ffmpeg -i konami2_720.mp4 -an -c:v copy game_hd/LOGO_HD.mp4      # the game keeps the sound of its own movie
```

`SOTN_VDB` puts the volume files on a faster drive. The file `tmp/hold` stops the render scripts.

## Files

| Files | What they do |
|---|---|
| `shots.py`, `castle.json`, `cams.json`, `solve/` | the shot table and the cameras, measured on the movies |
| `castle.py`, `scene.py`, `env.py`, `shore.py`, `land.py`, `scan.py`, `overgrow.py` | the castle and the land |
| `storm.py`, `vsky.py`, `cloudsky.py`, `vortex.py`, `bats.py` | the storm modules of `scene.py` |
| `skysim.py`, `eyesim.py`, `eyewp.py`, `cloudwp.py` | the fluid simulations (NVIDIA Warp) |
| `edit.py`, `grade.py`, `assemble.py`, `film.py` | cut, colour and the old-film version |
| `logo*.py`, `burst*.py`, `konami/camera.json` | the Konami intro |

`.gitignore` keeps the files that you make or take from the disc out of git.
