# Car Copy

A [Kerosene](https://kerosene.gg) addon for GTA VI. Look at any car and get an exact copy of it: same model, paint,
rims and parts. It spawns where you're standing, with you in the driver's seat.

The copy gets the **exact paint**: primary, secondary, pearl, wheel colour, interior colour and livery. After each
copy Car Copy compares every paint slot on both cars and tells you "exact paint" (or which slot didn't match, in
`ViceHook.log`). The page also shows **Last Copy's Paint**, the colour codes of the last car copied.

## Controls

- **Keyboard:** hold **B**, aim at a car, let go
- **Controller:** hold **L1 + D-pad right**, aim at a car, let go

While you hold it, a green box shows which car you'll get. Change the button in Kerosene's **Settings > Hotkeys**.

## Install

Needs GTA VI through VODKA, with Kerosene 0.13.5 or newer.

1. Download **CarCopy-1.3.0.zip** from [Releases](../../releases) and unzip it.
2. Put **CarCopy.asi** in your mods folder, next to **Kerosene.asi**. Usually that's
   `%LOCALAPPDATA%\VODKA\mods` (paste it into Windows + R).
3. Restart the game.

It's under **Addons > Car Copy** in the Kerosene menu. To uninstall, delete **CarCopy.asi**.

## What's new in 1.3.0

- **Exact colour.** Paint was often skipped: the game's slot native answers "unknown" for many cars, and 1.0 then left
  that slot alone. 1.3.0 reads the car through the game's own functions, the way Kerosene's Saved Vehicles does, with
  the native as a fallback. The second secondary-paint slot (0x32A87BF6) is copied too.
- **Police and service cars**: the copy gets the same mod kit first, so their parts fit.
- A part the game's fit refuses goes on with the game's own add, and is checked again. Parts outside any slot (light
  bars) are copied too.
- Car names show again (Kerosene 0.13+ changed `vehicles.txt`; every car was "the car").
- Game functions and offsets are for GTA VI 1.0.2.1 (from Kerosene's `src/vehmods.cpp`, MIT, and letilav0/VISE, MIT).
  On other builds Car Copy falls back to the slot native.

---
MIT licensed. Build: `KEROSENE=/path/to/Kerosene ./build.sh`
