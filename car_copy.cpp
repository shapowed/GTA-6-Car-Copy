// Car Copy: a Kerosene addon. Look at a car (the middle of the screen) and press the button: a copy of it, same model,
// paint, rims and every other part the game lists, appears next to you. In a car with nothing in view, it copies yours.
//
// Controls (Settings > Hotkeys > Addon Hotkeys to change): hold B (or L1 + d-pad right) to aim, let go to copy.
// Also on its page: Addons > Car Copy.
//
// The parts: every mod slot in Kerosene's data\vehicle_parts.txt ("S|slot hash|group|name") is read on the car with the
// game's slot native, then on the copy what's there comes off and the same part goes on (as Kerosene's mod shop does).
#include "kerosene_addon.h"
#include "natives.h"
#include "main.h"  // scriptWait

#include <windows.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <vector>
#include <utility>
#include <string>

#define ADDON_ID "io.github.shapowed.car-copy"
#define ADDON_NAME "Car Copy"
#define ADDON_VERSION "1.0.0"
KEROSENE_ADDON_MANIFEST(ADDON_ID, ADDON_NAME, ADDON_VERSION, 3);

namespace {
const KeroseneApiV1* g_api = nullptr;
HMODULE g_self = nullptr;
char g_partsFile[MAX_PATH] = "";
std::vector<uint32_t> g_slots;
bool g_getIn = false;
volatile bool g_busy = false;
int g_copies = 0;
char g_last[128] = "none yet";

constexpr uint64_t kGetSlot = 0x5F92584040AFFA8Bull;  // the part in a mod slot (the slot hash back: unknown)
constexpr uint64_t kFit = 0xF8D9720AB9633C40ull;      // fit a part
constexpr uint64_t kRemove = 0xBAF45734DD937C4Eull;   // take a part off
constexpr uint64_t kEntityModel = 0x6DEF2C9A2589560Cull;
constexpr uint64_t kShapeResult = 0xAEF704E212175383ull;

void log(const char* fmt, ...) {
    char b[300];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_api->log(g_api->context, KEROSENE_LOG_INFO, b);
}
void notify(const char* fmt, ...) {
    char b[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    if (KEROSENE_API_HAS(g_api, notify)) g_api->notify(g_api->context, b);
}
bool exists(const Entity& e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e); }

void loadSlots() {
    if (!g_slots.empty()) return;
    FILE* f = fopen(g_partsFile, "r");
    if (!f) { log("can't read %s: only the model will be copied", g_partsFile); return; }
    char line[512];
    while (fgets(line, sizeof line, f))
        if (line[0] == 'S' && line[1] == '|') {
            const uint32_t h = uint32_t(strtoul(line + 2, nullptr, 16));
            if (h) g_slots.push_back(h);
        }
    fclose(f);
    log("%u part slots known", unsigned(g_slots.size()));
}

// The model's name, from Kerosene's vehicles.txt ("category|model name"), keys made by Kerosene.
const char* modelName(uint64_t key) {
    static std::vector<std::pair<uint64_t, std::string>> names;
    static bool loaded = false;
    if (!loaded && KEROSENE_API_HAS(g_api, model_key)) {
        loaded = true;
        char path[MAX_PATH];
        snprintf(path, sizeof path, "%s", g_partsFile);
        char* slash = strrchr(path, '\\');
        if (slash) snprintf(slash + 1, size_t(path + sizeof path - slash - 1), "vehicles.txt");
        if (FILE* f = fopen(path, "r")) {
            char line[256];
            while (fgets(line, sizeof line, f)) {
                if (line[0] == '#') continue;
                char* bar = strchr(line, '|');
                if (!bar) continue;
                std::string n = bar + 1;
                while (!n.empty() && (n.back() == '\n' || n.back() == '\r' || n.back() == ' ')) n.pop_back();
                if (!n.empty()) names.emplace_back(g_api->model_key(g_api->context, n.c_str()), n);
            }
            fclose(f);
        }
    }
    for (const auto& n : names) if (n.first == key) return n.second.c_str();
    return "the car";
}

int64_t readSlot(const Vehicle& v, uint32_t slot) {
    const uint32_t r = vh::invoke<uint32_t>(kGetSlot, v, uint64_t(slot));
    return r == slot ? -1 : int64_t(r);
}

Vehicle vehicleOf(const Ped& me, const Entity& e) {
    if (!exists(e) || e == Entity(me)) return Vehicle{};
    if (ENTITY::IS_ENTITY_A_VEHICLE(e)) return e;
    if (ENTITY::IS_ENTITY_A_PED(e)) {
        const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(e, FALSE);
        if (exists(v)) return v;
    }
    return Vehicle{};
}

// One probe (a line, or a 1.2 m thick capsule): the entity hit, if any.
Entity probe(const Vector3& from, const Vector3& to, const Entity& ignore, bool thick) {
    const int h = thick ? SHAPETEST::START_SHAPE_TEST_CAPSULE(from, to, 1.2f, -1, ignore, 7)
                        : SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, ignore, 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    uint32_t st = 0;
    for (int i = 0; i < 5; ++i) {  // the capsule isn't synchronous: give it a frame or two
        st = vh::invoke<uint32_t>(kShapeResult, h, hit, end, normal, ent, FALSE);
        if (st != 1) break;
        WAIT(0);
    }
    if (st != 2 || !(hit[0] & 0xFF)) return Entity{};
    Entity e;
    e.a = ent[0];
    e.b = ent[1];
    return e;
}

// What's in the middle of the screen, up to 150 m: a vehicle, or the vehicle a hit ped sits in. Camera rotations are
// radians in this build (Kerosene's own check says so: "camera rotations are radians").
Vehicle lookedAt(const Ped& me, const Vehicle& mine) {
    const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD();
    const Vector3 rot = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
    const bool degrees = fabsf(rot.z) > 6.4f || fabsf(rot.x) > 1.7f;
    const float k = degrees ? 3.14159265f / 180.f : 1.f;
    const float yaw = rot.z * k, pitch = rot.x * k;
    const float dx = -sinf(yaw) * cosf(pitch), dy = cosf(yaw) * cosf(pitch), dz = sinf(pitch);
    Vector3 from = cam, to = cam;
    from.x += dx * 1.5f; from.y += dy * 1.5f; from.z += dz * 1.5f;
    to.x += dx * 150.f; to.y += dy * 150.f; to.z += dz * 150.f;
    const Entity ignore = mine.valid() ? Entity(mine) : Entity(me);
    Vehicle v = vehicleOf(me, probe(from, to, ignore, false));
    if (!v.valid()) v = vehicleOf(me, probe(from, to, ignore, true));
    if (!v.valid()) log("nothing hit: camera rot %.2f %.2f %.2f (%s)", rot.x, rot.y, rot.z, degrees ? "degrees" : "radians");
    return v;
}


// ---- the target, while you hold L1: a crosshair, and a box round the car it would copy ----
constexpr uint64_t kModelDims = 0x2FAB58182347222Aull;
bool g_showAlways = false;
bool g_l1Shows = false;          // L1 alone shows the target (off: only the Car Copy button does)
volatile bool g_keyHeld = false; // the Car Copy button (key or combo) is held: aiming
Vehicle g_target;               // what a press copies now
float g_corners[8][3];          // its box, world
bool g_haveBox = false;
char g_targetName[64] = "";
float g_targetDist = 0.f;
bool g_aiming = false;          // L1 held (or Always Show): the crosshair is on
int g_capsule = 0;              // the async thick probe in flight
Vehicle g_capsuleHit;

void aimRay(const Ped& me, const Vehicle& mine, Vector3* from, Vector3* to) {
    const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD();
    const Vector3 rot = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
    const bool degrees = fabsf(rot.z) > 6.4f || fabsf(rot.x) > 1.7f;
    const float k = degrees ? 3.14159265f / 180.f : 1.f;
    const float yaw = rot.z * k, pitch = rot.x * k;
    const float dx = -sinf(yaw) * cosf(pitch), dy = cosf(yaw) * cosf(pitch), dz = sinf(pitch);
    *from = cam; *to = cam;
    from->x += dx * 1.5f; from->y += dy * 1.5f; from->z += dz * 1.5f;
    to->x += dx * 150.f; to->y += dy * 150.f; to->z += dz * 150.f;
    (void)me; (void)mine;
}

Vehicle syncProbe(const Ped& me, const Vector3& from, const Vector3& to, const Entity& ignore) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, ignore, 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    const uint32_t st = vh::invoke<uint32_t>(kShapeResult, h, hit, end, normal, ent, FALSE);
    if (st != 2 || !(hit[0] & 0xFF)) return Vehicle{};
    Entity e; e.a = ent[0]; e.b = ent[1];
    return vehicleOf(me, e);
}

void updateTarget() {
    const Ped me = PLAYER::PLAYER_PED_ID();
    Vehicle mine = me.valid() ? PED::GET_VEHICLE_PED_IS_USING(me, FALSE) : Vehicle{};
    if (!exists(mine)) mine = Vehicle{};
    Vector3 from, to;
    aimRay(me, mine, &from, &to);
    const Entity ignore = mine.valid() ? Entity(mine) : Entity(me);
    // the thick probe: last frame's answer, then a new one
    if (g_capsule) {
        alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
        const uint32_t st = vh::invoke<uint32_t>(kShapeResult, g_capsule, hit, end, normal, ent, FALSE);
        if (st != 1) {
            g_capsuleHit = Vehicle{};
            if (st == 2 && (hit[0] & 0xFF)) { Entity e; e.a = ent[0]; e.b = ent[1]; g_capsuleHit = vehicleOf(me, e); }
            g_capsule = 0;
        }
    }
    if (!g_capsule) g_capsule = SHAPETEST::START_SHAPE_TEST_CAPSULE(from, to, 1.0f, -1, ignore, 7);
    Vehicle t = syncProbe(me, from, to, ignore);
    if (!t.valid() && exists(g_capsuleHit)) t = g_capsuleHit;
    if (!t.valid() && mine.valid()) t = mine;  // nothing in view in a car: yours
    g_target = t;
    g_haveBox = false;
    if (!t.valid()) return;
    const uint64_t model = vh::invoke<uint64_t>(kEntityModel, t);
    snprintf(g_targetName, sizeof g_targetName, "%s%s", modelName(model), t == mine ? " (yours)" : "");
    alignas(16) float mn[8] = {}, mx[8] = {};
    vh::invoke<void>(kModelDims, model, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));
    if (!(mx[0] > mn[0] && mx[1] > mn[1] && mx[2] > mn[2] && mx[1] - mn[1] < 60.f)) {
        mn[0] = -1.f; mn[1] = -2.5f; mn[2] = -0.6f; mx[0] = 1.f; mx[1] = 2.5f; mx[2] = 1.f;
    }
    for (int i = 0; i < 8; ++i) {
        Vector3 o;
        o.x = (i & 1) ? mx[0] : mn[0];
        o.y = (i & 2) ? mx[1] : mn[1];
        o.z = (i & 4) ? mx[2] : mn[2];
        const Vector3 w = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(t, o);
        g_corners[i][0] = w.x; g_corners[i][1] = w.y; g_corners[i][2] = w.z;
    }
    const Vector3 c = ENTITY::GET_ENTITY_COORDS(t, FALSE), p = ENTITY::GET_ENTITY_COORDS(me, FALSE);
    g_targetDist = sqrtf((c.x - p.x) * (c.x - p.x) + (c.y - p.y) * (c.y - p.y) + (c.z - p.z) * (c.z - p.z));
    g_haveBox = true;
}

void KEROSENE_CALL onTick(void*, double) {
    bool held = g_showAlways || g_keyHeld;
    if (g_l1Shows && KEROSENE_API_HAS(g_api, pad_state)) {
        KeroPadStateV1 ps{};
        ps.size = sizeof ps;
        if (g_api->pad_state(g_api->context, &ps) == KEROSENE_OK && (ps.buttons & KEROSENE_PAD_LB)) held = true;
    }
    g_aiming = held;
    if (held) updateTarget();
    else { g_target = Vehicle{}; g_haveBox = false; }
}

void KEROSENE_CALL drawHud(void*, const KeroHudFrameV1* f) {
    if (!g_aiming && !(f->flags & KEROSENE_FRAME_EDITING)) return;
    void* c = g_api->context;
    const float cx = f->width * 0.5f, cy = f->height * 0.5f;
    const uint32_t col = g_target.valid() ? 0x4CD964FF : 0xFFFFFFCC;
    // crosshair
    g_api->draw_circle(c, cx, cy, 3.f, 0.f, col);
    g_api->draw_line(c, cx - 16.f, cy, cx - 7.f, cy, 2.f, col);
    g_api->draw_line(c, cx + 7.f, cy, cx + 16.f, cy, 2.f, col);
    g_api->draw_line(c, cx, cy - 16.f, cx, cy - 7.f, 2.f, col);
    g_api->draw_line(c, cx, cy + 7.f, cx, cy + 16.f, 2.f, col);
    if (!g_haveBox || !exists(g_target)) {
        g_api->draw_text(c, cx, cy + 28.f, "no car", 20.f, 0xFFFFFFCC, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_OUTLINE);
        return;
    }
    // the box: 12 edges between corners that differ in one bit
    float xy[8][2];
    bool ok[8];
    for (int i = 0; i < 8; ++i) ok[i] = g_api->world_to_screen(c, g_corners[i], xy[i]) == KEROSENE_OK;
    float top = 1e9f, mid = 0.f; int n = 0;
    for (int i = 0; i < 8; ++i)
        for (int b = 1; b < 8; b <<= 1) {
            const int j = i | b;
            if (j == i || !ok[i] || !ok[j]) continue;
            g_api->draw_line(c, xy[i][0], xy[i][1], xy[j][0], xy[j][1], 2.f, 0x4CD964FF);
        }
    for (int i = 0; i < 8; ++i) if (ok[i]) { if (xy[i][1] < top) top = xy[i][1]; mid += xy[i][0]; ++n; }
    char label[128];
    snprintf(label, sizeof label, g_keyHeld ? "%s  %.0f m   let go to copy" : "%s  %.0f m", g_targetName, g_targetDist);
    if (n) g_api->draw_text(c, mid / n, top - 10.f, label, 22.f, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_BOTTOM | KEROSENE_TEXT_OUTLINE);
    else g_api->draw_text(c, cx, cy + 28.f, label, 22.f, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_OUTLINE);
}

void KEROSENE_CALL copyJob(void*) {
    const Ped me = PLAYER::PLAYER_PED_ID();
    if (!me.valid()) { g_busy = false; return; }
    Vehicle mine = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    if (!exists(mine)) mine = Vehicle{};
    Vehicle src = exists(g_target) ? g_target : Vehicle{};  // what the box showed
    if (!src.valid()) src = lookedAt(me, mine);
    if (!src.valid()) src = mine;
    if (!src.valid()) { notify("Look at a car (middle of the screen), then press it again"); g_busy = false; return; }

    const uint64_t model = vh::invoke<uint64_t>(kEntityModel, src);
    loadSlots();
    std::vector<std::pair<uint32_t, uint32_t>> parts;  // slot, part (0: empty)
    for (uint32_t s : g_slots) {
        const int64_t it = readSlot(src, s);
        if (it >= 0) parts.emplace_back(s, uint32_t(it));
    }
    int filled = 0;
    for (auto& p : parts) filled += p.second ? 1 : 0;

    // next to you: 6 m ahead (on foot) or beside your car, facing your way
    float pos[4] = {};
    if (g_api->get_player_position(g_api->context, pos) != KEROSENE_OK) { g_busy = false; return; }
    const float hd = pos[3];
    float x, y;
    if (mine.valid()) { x = pos[0] + cosf(hd) * 4.5f; y = pos[1] + sinf(hd) * 4.5f; }   // in a car: to your right
    else { x = pos[0]; y = pos[1]; }                                                    // on foot: right where you stand
    uint64_t handle[2] = {};
    const int32_t r = g_api->spawn_vehicle(g_api->context, model, x, y, pos[2] + 0.5f, hd, handle);
    if (r != KEROSENE_OK) {
        notify(r == KEROSENE_LIMIT ? "Too many spawned already (Clear Area, or raise Max Spawned Entities)" : "The game wouldn't make that car");
        log("spawn failed (%d) for model %016llX", r, (unsigned long long)model);
        g_busy = false;
        return;
    }
    Vehicle copy;
    copy.a = handle[0];
    copy.b = handle[1];
    if (!mine.valid() && exists(copy)) PED::SET_PED_INTO_VEHICLE(me, copy, -1);
    for (int i = 0; i < 3; ++i) WAIT(0);

    // the parts: what the new car has off, the same part on
    int changed = 0;
    for (const auto& p : parts) {
        if (!exists(copy)) break;
        const int64_t cur = readSlot(copy, p.first);
        if (cur < 0 || cur == int64_t(p.second)) continue;
        if (cur > 0) vh::invoke<void>(kRemove, copy, uint64_t(cur));
        if (p.second) vh::invoke<void>(kFit, copy, uint64_t(p.second), uint64_t(0));
        ++changed;
    }
    for (int i = 0; i < 10; ++i) WAIT(0);
    int match = 0, miss = 0;
    for (const auto& p : parts) {
        const int64_t cur = readSlot(copy, p.first);
        if (cur < 0) continue;
        if (cur == int64_t(p.second)) ++match;
        else { ++miss; log("part not taken: slot %08X wants %08X, has %08llX", p.first, p.second, (unsigned long long)cur); }
    }
    // on foot the copy is where you stand, so you go in its driver's seat (in a car: only with Get In the Copy)
    if ((g_getIn || !mine.valid()) && exists(copy)) PED::SET_PED_INTO_VEHICLE(me, copy, -1);
    ++g_copies;
    const char* name = modelName(model);
    snprintf(g_last, sizeof g_last, "%s: %d parts, %d changed%s", name && name[0] ? name : "a car", filled, changed,
             miss ? " (some didn't take)" : "");
    log("copied model %016llX: %u slots read, %d filled, %d changed, %d match, %d didn't take", (unsigned long long)model,
        unsigned(parts.size()), filled, changed, match, miss);
    if (miss) notify("Copied %s (%d of %d parts; some didn't take)", name && name[0] ? name : "the car", match, match + miss);
    else notify("Copied %s: %d parts", name && name[0] ? name : "the car", filled);
    g_busy = false;
}

void copyNow() {
    if (g_busy) return;
    if (!KEROSENE_API_HAS(g_api, spawn_vehicle)) { notify("This Kerosene can't spawn for addons: update Kerosene"); return; }
    g_busy = true;
    if (g_api->post_job(g_api->context, "Car Copy", copyJob, nullptr) != KEROSENE_OK) g_busy = false;
}

void KEROSENE_CALL onCopy(void*) { copyNow(); }
void KEROSENE_CALL onCopyKey(void*, KeroHotkey, uint32_t ev) {
    if (ev == KEROSENE_HOTKEY_DOWN) g_keyHeld = true;   // hold: the crosshair and the box
    else if (ev == KEROSENE_HOTKEY_UP) {                // let go: copy what the box is on
        const bool had = g_target.valid();
        g_keyHeld = false;
        if (had) copyNow();
        else notify("No car in the box: nothing copied");
    }
}
void KEROSENE_CALL onGetIn(void*, int32_t v) { g_getIn = v != 0; }
void KEROSENE_CALL onShowAlways(void*, int32_t v) { g_showAlways = v != 0; }
void KEROSENE_CALL onL1Shows(void*, int32_t v) { g_l1Shows = v != 0; }
void KEROSENE_CALL lastText(void*, char* buf, uint32_t cap) { snprintf(buf, cap, "%s", g_last); }
}  // namespace

extern "C" KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    memset(out, 0, sizeof *out);
    out->size = sizeof *out;
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 3;
    snprintf(out->id, sizeof out->id, "%s", ADDON_ID);
    snprintf(out->name, sizeof out->name, "%s", ADDON_NAME);
    snprintf(out->version, sizeof out->version, "%s", ADDON_VERSION);
    return KEROSENE_OK;
}

extern "C" KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    g_api = api;
    void* c = api->context;
    // Kerosene's folder: the addon data folder is Kerosene\addons\<id>, else next to this .asi is mods\ beside Kerosene\.
    char dir[MAX_PATH] = "";
    if (KEROSENE_API_HAS(api, get_data_dir) && api->get_data_dir(c, dir, sizeof dir) == KEROSENE_OK && dir[0])
        snprintf(g_partsFile, sizeof g_partsFile, "%s\\..\\..\\vehicle_parts.txt", dir);
    else {
        GetModuleFileNameA(g_self, dir, sizeof dir);
        char* slash = strrchr(dir, '\\');
        if (slash) *slash = 0;
        snprintf(g_partsFile, sizeof g_partsFile, "%s\\Kerosene\\vehicle_parts.txt", dir);
    }

    const KeroMenu m = api->menu_create(c, "Car Copy");
    api->add_action(c, m, "Copy the Car You're Looking At", "Puts a copy of the car in the middle of the screen next to you: "
                    "same model, paint and parts. In a car with nothing in view: a copy of yours.", onCopy, nullptr);
    KeroItem it = api->add_toggle(c, m, "Get In the Copy", "In a car: puts you in the copy too (on foot you always get in: it appears where you stand).", g_getIn ? 1 : 0, onGetIn, nullptr);
    if (it && KEROSENE_API_HAS(api, item_set_saved)) api->item_set_saved(c, it, 1);
    api->add_info(c, m, "Last Copy", "The last car copied.", lastText, nullptr);
    KeroItem l1 = api->add_toggle(c, m, "Show Target While Holding L1", "On: L1 alone shows the crosshair too (then L1 + Right copies).",
                                  g_l1Shows ? 1 : 0, onL1Shows, nullptr);
    if (l1 && KEROSENE_API_HAS(api, item_set_saved)) api->item_set_saved(c, l1, 1);
    KeroItem al = api->add_toggle(c, m, "Always Show Target", "Off: the crosshair and the box show while you hold the Car Copy button. On: always.",
                                  g_showAlways ? 1 : 0, onShowAlways, nullptr);
    if (al && KEROSENE_API_HAS(api, item_set_saved)) api->item_set_saved(c, al, 1);
    api->register_tick(c, onTick, nullptr);
    if (KEROSENE_API_HAS(api, hud_create)) {
        KeroHudDescV1 hd{};
        hd.size = sizeof hd;
        hd.id = "target";
        hd.name = "Car Copy Target";
        hd.description = "Crosshair and a box round the car Car Copy would copy (while L1 is held).";
        hd.redraw_hz = 0;
        hd.flags = KEROSENE_HUD_FULLSCREEN | KEROSENE_HUD_HIDE_IN_MENU;
        hd.draw = drawHud;
        if (!api->hud_create(c, &hd)) log("couldn't make the target HUD");
    }
    if (KEROSENE_API_HAS(api, register_hotkey)) {
        KeroHotkeyDescV1 hk{};
        hk.size = sizeof hk;
        hk.id = "copy_car";
        hk.name = "Car Copy: Hold to Aim, Let Go to Copy";
        hk.description = "Hold it: a crosshair and a box round the car. Let go: that car is copied next to you.";
        hk.key = 'B';                                   // keyboard: hold B (the game has nothing on it), let go
        hk.pad = KEROSENE_PAD_LB | KEROSENE_PAD_RIGHT;  // pad: hold L1 + d-pad right, let go
        hk.flags = KEROSENE_HOTKEY_RELEASE;
        hk.callback = onCopyKey;
        const KeroHotkey h = api->register_hotkey(c, &hk);
        if (h && KEROSENE_API_HAS(api, add_hotkey_row)) api->add_hotkey_row(c, m, h);
    }
    log("Car Copy %s ready (parts list %s)", ADDON_VERSION, g_partsFile);
    return KEROSENE_OK;
}

extern "C" KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { g_self = inst; DisableThreadLibraryCalls(inst); }
    return TRUE;
}
