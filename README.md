# Car Copy

Look at a car and get an exact copy of it. Same model, paint, rims, body kit and every other part the game lists.

## How to use

| | Keyboard | Controller |
|---|---|---|
| Aim | hold **B** | hold **L1 + D-pad right** |
| Copy | let go | let go |

While you hold the button, a crosshair appears and a green box shows the car it will copy, with its name and distance.
Let go and the copy appears **where you're standing**, with you in the driver's seat. If you're already driving, it
appears beside your car. Look at someone driving and you get their car; look at nothing while driving and you get yours.

Change the button in **Settings > Hotkeys > Addon Hotkeys**. The page **Addons > Car Copy** has:

- **Copy the Car You're Looking At**: the same, from the menu
- **Get In the Copy**: when driving, puts you in the copy too
- **Show Target While Holding L1** / **Always Show Target**: when the crosshair shows
- **Last Copy**: what was copied, and how many parts

The overlay is **Car Copy Target** in Settings > HUD Widgets.

## Notes

- Parts are read with the game's mod-slot functions, using Kerosene's own parts list (`Kerosene\vehicle_parts.txt`).
  Some cars on a special kit (police cars) may not take every part; the notification says how many did and the log
  (`ViceHook.log`) lists each one that didn't.
- Copies count as Kerosene spawns: World > Clear Area removes them.
- Made and tested on GTA VI 1.0.2.1 with Kerosene 0.13.5 under VODKA.

## Install

From the game: **Main Menu > Workshop > Addons**. By hand: download the zip from
[Releases](../../releases), put the `.asi` next to `Kerosene.asi` (usually `VODKA\mods\`) and reload plugins or restart.
Needs Kerosene 0.13.5 or later (larp family / VODKA).

## Build

```sh
pip install ziglang
git clone https://github.com/ACDevkit/Kerosene ../Kerosene
./build.sh
```

MIT licensed. Uses Kerosene's addon API and the ViceHook SDK (both MIT).
