# Kerosene addons by shapowed

Two addons for [Kerosene](https://kerosene.gg) (GTA VI, larp family / VODKA, Kerosene 0.13.5+).

| Addon | What it does |
|---|---|
| [Car Copy](car-copy/README.md) | Look at any car and get an exact copy of it: same model, paint, rims and parts |
| [Quick Teleport](quick-teleport/README.md) | Save a spot, then jump back to it with one button, car and all |

## Install

From the game: **Main Menu > Workshop > Addons**. By hand: put the `.asi` from a release next to `Kerosene.asi`
(usually `VODKA\mods\`) and reload plugins or restart.

## Build

```sh
pip install ziglang
git clone https://github.com/ACDevkit/Kerosene ../Kerosene
./build.sh          # dist/CarCopy.asi, dist/QuickTeleport.asi
```

MIT licensed. Uses Kerosene's addon API and the ViceHook SDK (both MIT).
