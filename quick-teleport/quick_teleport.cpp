// Quick Teleport: a Kerosene addon. Save a point (and the way you face), then teleport back to it with one button: car
// and all, stopped, facing the same way, repaired, and in 1st if you drive with ManualTransmission in manual.
//
// Controls (Settings > Hotkeys > Addon Hotkeys to change): hold L1 + d-pad up = Save Point Here,
// hold R1 + d-pad up = Teleport to Point; keyboard keys can be added there too. Also on its page: Addons > Quick Teleport.
// The point is kept in run_start.ini.
#include "kerosene_addon.h"
#include "natives.h"
#include "main.h"  // scriptWait

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

#define ADDON_ID "io.github.shapowed.quick-teleport"
#define ADDON_NAME "Quick Teleport"
#define ADDON_VERSION "1.0.0"
KEROSENE_ADDON_MANIFEST(ADDON_ID, ADDON_NAME, ADDON_VERSION, 1);

namespace {
const KeroseneApiV1* g_api = nullptr;
HMODULE g_self = nullptr;
char g_file[MAX_PATH] = "";
struct RunStart { bool set = false; Vector3 pos; float heading = 0.f; } g_start;
bool g_repair = true;
int g_runs = 0;
volatile bool g_busy = false;

void log(const char* fmt, ...) {
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_api->log(g_api->context, KEROSENE_LOG_INFO, b);
}
void notify(const char* t) { if (KEROSENE_API_HAS(g_api, notify)) g_api->notify(g_api->context, t); }
bool exists(const Entity& e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e); }

// the car the player is driving (driver's seat), or none
Vehicle drivenCar() {
    const Ped me = PLAYER::PLAYER_PED_ID();
    if (!me.valid()) return Vehicle{};
    const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    if (!exists(v) || VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) != me) return Vehicle{};
    return v;
}

// ManualTransmission's state (this build only): +1 manual flag, +0x28 the held gear. Used to put you in 1st.
volatile uint8_t* mtState() {
    static bool checked = false;
    static volatile uint8_t* st = nullptr;
    if (checked) return st;
    HMODULE mt = GetModuleHandleA("ManualTransmission.asi");
    if (!mt) return nullptr;
    checked = true;
    static const uint8_t sig[] = {0x48, 0x8D, 0x05, 0xD1, 0x88, 0x04, 0x00, 0xC3};
    if (memcmp(reinterpret_cast<uint8_t*>(mt) + 0xE8C0, sig, sizeof sig) == 0)
        st = reinterpret_cast<volatile uint8_t*>(mt) + 0x57198;
    return st;
}

bool readStart(const char* file) {
    char b[32];
    if (!GetPrivateProfileIntA("start", "set", 0, file)) return false;
    GetPrivateProfileStringA("start", "x", "0", b, sizeof b, file); g_start.pos.x = float(atof(b));
    GetPrivateProfileStringA("start", "y", "0", b, sizeof b, file); g_start.pos.y = float(atof(b));
    GetPrivateProfileStringA("start", "z", "0", b, sizeof b, file); g_start.pos.z = float(atof(b));
    GetPrivateProfileStringA("start", "heading", "0", b, sizeof b, file); g_start.heading = float(atof(b));
    g_start.set = true;
    return true;
}
void writeStart() {
    char b[32];
    WritePrivateProfileStringA("start", "set", "1", g_file);
    snprintf(b, sizeof b, "%.3f", g_start.pos.x); WritePrivateProfileStringA("start", "x", b, g_file);
    snprintf(b, sizeof b, "%.3f", g_start.pos.y); WritePrivateProfileStringA("start", "y", b, g_file);
    snprintf(b, sizeof b, "%.3f", g_start.pos.z); WritePrivateProfileStringA("start", "z", b, g_file);
    snprintf(b, sizeof b, "%.2f", g_start.heading); WritePrivateProfileStringA("start", "heading", b, g_file);
}

void setStartHere() {
    const Ped me = PLAYER::PLAYER_PED_ID();
    if (!me.valid()) return;
    const Vehicle v = drivenCar();
    const Entity e = v.valid() ? Entity(v) : Entity(me);
    g_start.pos = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    g_start.heading = ENTITY::GET_ENTITY_HEADING(e);
    g_start.set = true;
    writeStart();
    log("point saved at %.1f, %.1f, %.1f facing %.0f", g_start.pos.x, g_start.pos.y, g_start.pos.z, g_start.heading);
    notify("Teleport point saved here");
}

void stopEntity(const Entity& e) {
    Vector3 zero;
    ENTITY::SET_ENTITY_VELOCITY(e, zero);
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(e, zero);
}

void KEROSENE_CALL resetJob(void*) {
    const Ped me = PLAYER::PLAYER_PED_ID();
    if (!me.valid() || !g_start.set) { g_busy = false; return; }
    const Vehicle v = drivenCar();
    const Entity e = v.valid() ? Entity(v) : Entity(me);
    STREAMING::REQUEST_COLLISION_AT_COORD(g_start.pos);
    Vector3 p = g_start.pos;
    p.z += 0.3f;  // a hair above, so it settles onto the road instead of into it
    for (int i = 0; i < 3; ++i) {  // the move, then a few frames held still while the ground settles
        ENTITY::SET_ENTITY_COORDS(e, p, FALSE, FALSE, FALSE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_HEADING(e, g_start.heading);
        stopEntity(e);
        WAIT(0);
    }
    stopEntity(e);
    if (v.valid()) {
        if (g_repair) VEHICLE::SET_VEHICLE_FIXED(v);
        volatile uint8_t* mt = mtState();
        if (mt && mt[1] != 0 && *reinterpret_cast<volatile int32_t*>(mt + 0x28) > 1)
            InterlockedExchange(reinterpret_cast<volatile LONG*>(mt + 0x28), 1);  // manual: back to 1st for the launch
    }
    ++g_runs;
    g_busy = false;
}

void backToStart() {
    if (!g_start.set) { notify("No teleport point yet: Save Point Here first"); return; }
    if (g_busy) return;
    g_busy = true;
    if (g_api->post_job(g_api->context, "Quick Teleport", resetJob, nullptr) != KEROSENE_OK) g_busy = false;
}

void KEROSENE_CALL onSetStart(void*) { setStartHere(); }
void KEROSENE_CALL onBack(void*) { backToStart(); }
void KEROSENE_CALL onSetKey(void*, KeroHotkey, uint32_t ev) { if (ev == KEROSENE_HOTKEY_DOWN) setStartHere(); }
void KEROSENE_CALL onBackKey(void*, KeroHotkey, uint32_t ev) { if (ev == KEROSENE_HOTKEY_DOWN) backToStart(); }
void KEROSENE_CALL onRepair(void*, int32_t v) { g_repair = v != 0; }
void KEROSENE_CALL startText(void*, char* buf, uint32_t cap) {
    if (!g_start.set) snprintf(buf, cap, "not set");
    else snprintf(buf, cap, "%.0f, %.0f, %.0f (%d teleports this session)", g_start.pos.x, g_start.pos.y, g_start.pos.z, g_runs);
}
}  // namespace

extern "C" KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    memset(out, 0, sizeof *out);
    out->size = sizeof *out;
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 1;
    snprintf(out->id, sizeof out->id, "%s", ADDON_ID);
    snprintf(out->name, sizeof out->name, "%s", ADDON_NAME);
    snprintf(out->version, sizeof out->version, "%s", ADDON_VERSION);
    return KEROSENE_OK;
}

extern "C" KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    g_api = api;
    void* c = api->context;
    char dir[MAX_PATH] = "";
    if (!(KEROSENE_API_HAS(api, get_data_dir) && api->get_data_dir(c, dir, sizeof dir) == KEROSENE_OK && dir[0])) {
        GetModuleFileNameA(g_self, dir, sizeof dir);
        char* slash = strrchr(dir, '\\');
        if (slash) *slash = 0;
    }
    CreateDirectoryA(dir, nullptr);
    snprintf(g_file, sizeof g_file, "%s\\run_start.ini", dir);
    readStart(g_file);

    const KeroMenu m = api->menu_create(c, "Quick Teleport");
    api->add_action(c, m, "Save Point Here", "Saves where you are now (your car, if you're driving) and the way you face.",
                    onSetStart, nullptr);
    api->add_action(c, m, "Teleport to Point", "Teleports you (and your car) to the saved point: stopped, facing the same way.",
                    onBack, nullptr);
    KeroItem it = api->add_toggle(c, m, "Repair On Teleport", "Fixes the car each time you teleport to the point.", g_repair ? 1 : 0, onRepair,
                                  nullptr);
    if (it && KEROSENE_API_HAS(api, item_set_saved)) api->item_set_saved(c, it, 1);
    api->add_info(c, m, "Saved Point", "Where the point is (kept between sessions).", startText, nullptr);
    if (KEROSENE_API_HAS(api, register_hotkey)) {
        KeroHotkeyDescV1 hk{};
        hk.size = sizeof hk;
        hk.id = "set_start";
        hk.name = "Quick Teleport: Save Point Here";
        hk.description = "Saves where you are as the teleport point.";
        hk.pad = KEROSENE_PAD_LB | KEROSENE_PAD_UP;     // hold L1, press d-pad up
        hk.callback = onSetKey;
        const KeroHotkey h1 = api->register_hotkey(c, &hk);
        hk.id = "back_to_start";
        hk.name = "Quick Teleport: Teleport to Point";
        hk.description = "Teleports you to the saved point.";
        hk.pad = KEROSENE_PAD_RB | KEROSENE_PAD_UP;     // hold R1, press d-pad up
        hk.callback = onBackKey;
        const KeroHotkey h2 = api->register_hotkey(c, &hk);
        if (KEROSENE_API_HAS(api, add_hotkey_row)) {
            if (h1) api->add_hotkey_row(c, m, h1);
            if (h2) api->add_hotkey_row(c, m, h2);
        }
    }
    log("Quick Teleport %s ready (point %s)", ADDON_VERSION, g_start.set ? "loaded" : "not set yet");
    return KEROSENE_OK;
}

extern "C" KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { g_self = inst; DisableThreadLibraryCalls(inst); }
    return TRUE;
}
