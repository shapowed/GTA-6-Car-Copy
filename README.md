# Car Copy

Look at a car and get an exact copy of it. Same model, paint, rims, body kit and every other part the game lists.

**New to mods? Jump to the [installation guide](#installation-guide-step-by-step).**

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

## Installation guide (step by step)

Takes about 2 minutes. You don't need to know anything about code. Follow the steps in order and don't skip any.

### Before you start: what you need

You need **all three** of these already working. Car Copy is an add-on *for* them; it won't do anything without them.

1. **GTA VI on PC, running through VODKA.**
2. **Kerosene, version 0.13.5 or newer.** It's the mod menu Car Copy plugs into. If you can open the Kerosene menu in
   game (**F4** on the keyboard, or **R1 + D-pad left** on a controller), you have it.
3. **ViceHook.** It comes with Kerosene, so if Kerosene works you already have it.

> Not sure which Kerosene version you have? Open the Kerosene menu, go to **Settings**, and look for the version
> number. If it's older than 0.13.5, update Kerosene first by running `update.bat` in your `mods\Kerosene` folder.

---

### Option A: the easy way (from inside the game)

Use this if Car Copy shows up in Kerosene's Workshop.

1. Start the game and load into your save.
2. Open the Kerosene menu (**F4**, or **R1 + D-pad left** on a controller).
3. Go to **Main Menu > Workshop > Addons**.
4. Find **Car Copy** in the list and open it.
5. Press **Install**.
6. Press **Reload Plugins Now** when it shows up, or just restart the game.

Done. Skip to **[Check that it worked](#check-that-it-worked)**.

If you can't find Car Copy in the Workshop, use Option B.

---

### Option B: by hand (always works)

#### Step 1: Download the file

1. Go to the **[Releases page](../../releases)** of this page (or click **Releases** on the right side of the repo page).
2. Under the newest release, click **Assets** if it's folded up.
3. Click **`CarCopy-1.0.0.zip`** to download it.
   - **Don't** download "Source code (zip)". That's the code, not the mod.

#### Step 2: Unzip it

1. Open your **Downloads** folder.
2. **Right-click** `CarCopy-1.0.0.zip` and choose **Extract All...**, then **Extract**.
3. A new folder opens. Inside is one file: **`CarCopy.asi`**.
   - Windows might show it as just **`CarCopy`** with the type "ASI File". That's the same file, and it's fine.

> **Don't** try to use the file while it's still inside the zip. It has to be extracted first.

#### Step 3: Find your mods folder

This is the folder where **`Kerosene.asi`** is (it's the `mods` folder right next to `vodka.exe`). On most setups that's:

```
C:\Users\YOUR-NAME\AppData\Local\VODKA\mods
```

The fastest way to get there:

1. Press the **Windows key + R** on your keyboard. A small "Run" box opens.
2. Paste this in and press **Enter**:
   ```
   %LOCALAPPDATA%\VODKA\mods
   ```
3. A folder opens. **Look for `Kerosene.asi` in it.** If you see it, you're in the right place.

> **Can't find `Kerosene.asi` there?** Your VODKA is installed somewhere else. Search your PC for `Kerosene.asi`
> (Start menu search, or File Explorer's search box in your C: drive). The folder it's in is your mods folder.

#### Step 4: Put the file in

1. **Copy** `CarCopy.asi` from the unzipped folder (right-click > Copy).
2. **Paste** it into the mods folder from Step 3, **right next to `Kerosene.asi`**.

That's the whole install. Your mods folder should now have both files side by side:

```
mods
├── Kerosene.asi
├── CarCopy.asi     <- the one you just added
└── ... (your other mods)
```

**Common mistakes. Don't do these:**

- Don't put it in the **`plugins`** folder. That one is for VODKA's own plugins, not Kerosene addons.
- Don't put it inside the **`Kerosene`** folder. It goes **next to** `Kerosene.asi`, not inside the folder with the same name.
- Don't put it in a new folder of its own inside `mods`.
- Don't rename it.
- Don't keep two copies (say, an old one and a new one). Delete the old one first.

#### Step 5: Load it

- **If the game is closed:** just start it.
- **If the game is already running:** press **Insert** on your keyboard. That's ViceHook's "reload plugins" key, and
  it loads the new mod without a restart. (If you moved that key in Kerosene's Settings > Hotkeys, press your key.)

---

### Check that it worked

1. Open the Kerosene menu (**F4**, or **R1 + D-pad left**).
2. Go to **Addons**. You should see **Car Copy** there.
3. Try it:
   - On foot, **hold B** on the keyboard (or **L1 + D-pad right** on a controller) and look at a car. A
     crosshair and a green box around the car should show up.
   - **Let go.** A copy of that car appears where you're standing, with you in it.

If that works, you're done. Have fun.

---

### It's not showing up / not working

Go through these in order:

1. **Is the file in the right place?** It has to be right next to `Kerosene.asi` (Step 3 and 4). This is the cause
   90% of the time.
2. **Did you extract it?** The mods folder needs `CarCopy.asi`, not `CarCopy-1.0.0.zip`.
3. **Did you reload or restart?** The game only notices new mods when it starts or when you reload plugins (Step 5).
4. **Is Kerosene new enough?** It needs 0.13.5 or newer.
5. **Is it switched on?** In the Kerosene menu: **Settings > Advanced > Addon Settings**. Find Car Copy and check its
   **Status**. It should say **Active**. If it says **Off**, switch it on. If it says anything else, the line under
   it says why.
6. **Did Windows or your antivirus remove it?** Some antivirus programs don't like `.asi` files because they're mod
   files that load into a game. Check your antivirus's quarantine, and restore the file if it's there.
7. **Still stuck?** Open the file **`ViceHook.log`** in your mods folder (it opens in Notepad) and search for
   **CarCopy.asi**. If it says `plugin CarCopy.asi loaded`, the game sees it. Then open an
   [issue on this page](../../issues) and paste the lines around it.

---

### Updating

- **Workshop:** it tells you when there's an update. Press **Update to ...** on its page.
- **By hand:** download the new zip from [Releases](../../releases), extract it, and paste the new `CarCopy.asi` over
  the old one in your mods folder. Choose **Replace** when Windows asks. Then reload or restart.

Your settings are kept.

### Uninstalling

- **Workshop:** open its page and press **Remove**.
- **By hand:** delete `CarCopy.asi` from your mods folder, then reload or restart.

## Build

```sh
pip install ziglang
git clone https://github.com/ACDevkit/Kerosene ../Kerosene
./build.sh
```

MIT licensed. Uses Kerosene's addon API and the ViceHook SDK (both MIT).
