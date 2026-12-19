# Input Buffer

A Geometry Dash mod (Geode 6.1.0+, GD 2.2091). If you click or release too early,
the input is held back and goes in on the first frame that gets you through.

- Your icon is never moved. It looks like you pressed on that frame yourself.
- Late inputs are not fixed. You die as normal.
- Inputs that already work are left alone.

## Settings

| Setting | Default | What it does |
|---|---|---|
| Enabled | on | Turns the mod on or off |
| Buffer Frames | 30 | How many frames too early you can be (1-120, 240 = 1 second) |
| Buffer Clicks | on | Hold back early clicks |
| Buffer Releases | on | Hold back early releases |
| Show Counter | on | Shows how many inputs were held back, and by how many frames |
| Safe Mode | on | Attempts where an input was held back don't count |

## How it works

When you press or let go, the mod tries it out on a hidden copy of your icon. If that
copy dies, it tries the next frame, and so on, up to Buffer Frames. Portals and pads
end the prediction, and moving objects are assumed to stay where they are.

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
