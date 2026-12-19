# Input Buffer

A Geometry Dash mod (Geode 6.1.0+, GD 2.2091). If you miss a click or release,
the mod puts it in for you so you stay alive.

## How it works

When your icon is about to die, the mod goes back up to **Buffer Frames** frames,
finds the latest frame where one click or release would have saved you, and plays
on from there as if you had done it. If nothing works, you die as normal.

- One frame is one physics step: 240 frames = 1 second.
- If you click late, after the mod already clicked for you, that click is not
  counted twice (up to 60 frames late).
- It never goes back past a portal, pad or used orb.

## Settings

| Setting | Default | What it does |
|---|---|---|
| Enabled | on | Turns the mod on or off |
| Buffer Frames | 30 | How far back it may go (1-120) |
| Force Clicks | on | Put in missed clicks |
| Force Releases | on | Put in missed releases |
| Safe Mode | on | Attempts where you were saved don't count |

Buffer Frames counts back from the death, not from the end of the click window.
Hitting a single spike takes about 10 frames after the last good click, so very
low values do little.

## Building with GitHub (nothing to install)

1. Make a new GitHub repository and upload everything in this folder, including
   the `.github` folder (it is hidden on Mac and Linux).
2. Open the **Actions** tab. The build starts by itself; if not, pick
   **Build mod** and press **Run workflow**.
3. When it is done, open the run and download **input-buffer** under Artifacts.
4. Unzip it, then add the `.geode` file in game: Geode button, then the
   install-from-file button. Or put it in the game's `geode/mods` folder.

## Building yourself

With the Geode CLI and SDK set up, run `geode build` in this folder.
