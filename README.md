# Car Copy
![Car Copy](banner.jpg)

**See a car you like in GTA 6? Hold a button, aim at it, and get that exact car.** Same model, same paint, same rims, same parts, with you in the driver's seat.

An addon for the Kerosene mod menu.

## Controls
| | |
|---|---|
| **Keyboard** | Hold **B**, aim at a car, let go |
| **Controller** | Hold **L1 + D-pad right**, aim at a car, let go |

A green box shows which car you'll get. If you're in a car and nothing is in view, it copies the one you're in. Change the buttons in Kerosene under **Settings > Hotkeys**.

## What you need
- GTA VI running through VODKA, story mode
- [Kerosene](https://kerosene.gg) 0.13.5 or newer

## Install
1. Download **CarCopy-1.3.0.zip** from [Releases](../../releases/latest) and unzip it.
2. Put **CarCopy.asi** in your mods folder, next to **Kerosene.asi**. Usually that is `%LOCALAPPDATA%\VODKA\mods` (press Windows + R and paste it in).
3. Restart the game.

You'll find it in the Kerosene menu under **Addons > Car Copy**. To uninstall, close the game and delete **CarCopy.asi**.

## Options
| Option | What it does |
|---|---|
| Get In the Copy | If you're already in a car, moves you into the copy too. On foot you always get in |
| Always Show Target | Keeps the crosshair and box on all the time |
| Show Target While Holding L1 | L1 alone shows the crosshair |
| Last Copy's Paint | Shows the colours of the last car you copied and whether they matched |

## If something goes wrong
| Message | What to do |
|---|---|
| "No car in the box: nothing copied" | Aim at the car until the green box is around it, then let go |
| "Too many spawned already" | Use Clear Area in Kerosene, or raise Max Spawned Entities |
| "This Kerosene can't spawn for addons" | Update Kerosene |

<details>
<summary><b>How it works, and what's new in 1.3.0</b></summary>

- **Exact paint:** it reads primary, secondary, pearl, wheel and interior colour plus livery through the game's own functions, then compares every paint slot on both cars. Anything that doesn't match is named in `ViceHook.log`. Version 1.0 skipped slots the game answered "unknown" for.
- **Police and service cars:** the copy gets the same mod kit first, so their parts fit. Light bars and other parts outside the normal slots are copied too.
- **Refused parts:** if the game won't fit a part the normal way, it is added directly and checked again.
- **Car names** show again (Kerosene 0.13 changed its vehicle list).
- **Game version:** the game functions it uses are for 1.0.2.1. On other versions it falls back to a simpler way of reading the car.

</details>

## Build it yourself
`KEROSENE=/path/to/Kerosene ./build.sh` (uses Zig's compiler: `pip install ziglang`)

## Credits
- [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and contributors, MIT: the menu, and the way its Saved Vehicles reads a car
- [VISE](https://github.com/letilav0/VISE) by letilav0, MIT: game functions and offsets
- [ViceHook](https://github.com/0x000NULL/vicehook) by 0x000NULL, MIT

My other addons: [Quick Teleport](https://github.com/shapowed/GTA-6-quick-teleport) and [Clutch No Gun](https://github.com/shapowed/GTA-6-kerosene-clutch-weapon-fix). Licence: [MIT](LICENSE).

<sub>The picture is a photo from the game, not of the addon itself. It shows my [BMW M2 mod](https://github.com/shapowed/GTA-6-BMW-M2); car model by [Ddiaz Design](https://sketchfab.com/ddiaz-design), CC BY-NC-SA 4.0.</sub>
