// Car Copy: a Kerosene addon. Look at a car (the middle of the screen) and press the button: a copy of it, same model,
// paint, rims and every other part the game lists, appears next to you. In a car with nothing in view, it copies yours.
//
// Controls (Settings > Hotkeys > Addon Hotkeys to change): hold B (or L1 + d-pad right) to aim, let go to copy.
// Also on its page: Addons > Car Copy.
//
// 1.3.0: copied the way Kerosene's own Saved Vehicles does it, so the paint comes out exactly the same:
//   - the car is read through the game's own functions (its slot list, each slot, its mod kit, every part fitted), with
//     the slot native and Kerosene's data\vehicle_parts.txt as the fallback off build 1.0.2.1;
//   - the copy gets the same mod kit first (a preset of that kit, from vehicle_parts.txt's K| lines), then every slot as
//     the car has it (paint, secondary paint, pearl, wheels, livery, tints...), each checked 0.5 s later; a part the fit
//     native refuses goes on with the game's own add (no kit check), and is checked again;
//   - parts outside any slot go on with the game's add too;
//   - each paint slot's colour (the game's RGB for that paint) is compared on both cars, and the log says each one.
// Game functions and offsets: Kerosene 0.14.0 (src/vehmods.cpp, src/vehpresets.cpp; MIT), from letilav0/VISE (MIT).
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
#include <unordered_map>
#include <algorithm>

#define ADDON_ID "io.github.shapowed.car-copy"
#define ADDON_NAME "Car Copy"
#define ADDON_VERSION "1.3.0"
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

// ---- Kerosene's data files ------------------------------------------------------------------------------------------
struct Kit { std::string model; uint32_t kit = 0; std::vector<uint32_t> presets; };
std::vector<Kit> g_kits;  // vehicle_parts.txt "K|model|kit|name|presets"

std::string readFile(const char* path) {
    std::string s;
    FILE* f = fopen(path, "rb");
    if (!f) return s;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
    fclose(f);
    return s;
}
std::vector<std::string> split(const std::string& s, char c) {
    std::vector<std::string> out;
    size_t a = 0;
    for (size_t b; (b = s.find(c, a)) != std::string::npos; a = b + 1) out.push_back(s.substr(a, b - a));
    out.push_back(s.substr(a));
    return out;
}
std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}
std::string lower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

// The secondary colour's other slot: the game uses it on some cars, and vehicle_parts.txt doesn't list it.
constexpr uint32_t kSlotSecondaryAlt = 0x32A87BF6u;

void loadSlots() {
    if (!g_slots.empty()) return;
    const std::string all = readFile(g_partsFile);
    if (all.empty()) { log("can't read %s: only the model will be copied", g_partsFile); return; }
    for (const std::string& raw : split(all, '\n')) {
        const std::string l = trim(raw);
        if (l.size() < 3 || l[1] != '|') continue;
        const std::vector<std::string> p = split(l, '|');
        if (l[0] == 'S' && p.size() >= 2) {
            const uint32_t h = uint32_t(strtoul(p[1].c_str(), nullptr, 16));
            if (h) g_slots.push_back(h);
        } else if (l[0] == 'K' && p.size() >= 3) {
            Kit k;
            k.model = lower(p[1]);
            k.kit = uint32_t(strtoul(p[2].c_str(), nullptr, 16));
            if (p.size() >= 5)
                for (const std::string& h : split(p[4], ','))
                    if (const uint32_t v = uint32_t(strtoul(trim(h).c_str(), nullptr, 16))) k.presets.push_back(v);
            g_kits.push_back(std::move(k));
        }
    }
    if (std::find(g_slots.begin(), g_slots.end(), kSlotSecondaryAlt) == g_slots.end()) g_slots.push_back(kSlotSecondaryAlt);
    log("%u part slots known, %u kits", unsigned(g_slots.size()), unsigned(g_kits.size()));
}

// The model's name, from Kerosene's vehicles.txt ("category|model|key|title=Shown Name"), keys made by Kerosene.
// (1.3.0: Kerosene 0.13+ added the extra columns, which 1.2 took as part of the name: every car was "the car".)
struct ModelName { uint64_t key; std::string model, title; };
const ModelName* modelInfo(uint64_t key) {
    static std::vector<ModelName> names;
    static bool loaded = false;
    if (!loaded && KEROSENE_API_HAS(g_api, model_key)) {
        loaded = true;
        char path[MAX_PATH];
        snprintf(path, sizeof path, "%s", g_partsFile);
        char* slash = strrchr(path, '\\');
        if (slash) snprintf(slash + 1, size_t(path + sizeof path - slash - 1), "vehicles.txt");
        for (const std::string& raw : split(readFile(path), '\n')) {
            const std::string l = trim(raw);
            if (l.empty() || l[0] == '#') continue;
            const std::vector<std::string> p = split(l, '|');
            if (p.size() < 2) continue;
            ModelName n;
            n.model = trim(p[1]);
            if (n.model.empty()) continue;
            n.key = 0;
            if (p.size() >= 3 && trim(p[2]).size() > 2) n.key = strtoull(trim(p[2]).c_str(), nullptr, 16);
            if (!n.key) n.key = g_api->model_key(g_api->context, n.model.c_str());
            for (size_t i = 2; i < p.size(); ++i)
                if (p[i].compare(0, 6, "title=") == 0) n.title = trim(p[i].substr(6));
            if (n.title.empty()) n.title = n.model;
            names.push_back(std::move(n));
        }
    }
    for (const auto& n : names) if (n.key == key) return &n;
    return nullptr;
}
const char* modelName(uint64_t key) {
    const ModelName* n = modelInfo(key);
    return n ? n->title.c_str() : "the car";
}

// ---- the game's own functions (build 1.0.2.1 only) ------------------------------------------------------------------
// The same calls Kerosene's Saved Vehicles and Mod Shop make (Kerosene src/vehmods.cpp). Each is used only when the
// game image is the one they were found in (PE timestamp and size) and its code is where they say. Memory is read with
// ViceHook's memRead, which never faults; a call into the game that faulted anyway is caught by Kerosene, which then
// switches Car Copy off (Settings > Advanced > Addon Settings says so) and the game goes on.
namespace game {
constexpr uint32_t kBuild = 1794606036u, kImageSize = 0x0B06D000u;
constexpr uint64_t kEntityResolveRva = 0x007BA630;   // entity* (const guid16*)
constexpr uint64_t kVehicleResolveRva = 0x00D35050;  // CVehicle* (const guid16*)
constexpr uint64_t kModCompRva = 0x04E681D0;         // CVehicleModComponent* (uint32 ecs)
constexpr uint64_t kModCompC1ERva = 0x04E68150;      // the same through the ECS accessor
constexpr uint64_t kPartGetRva = 0x01244DC0;         // void (uint32* out, uint32 ecs, uint32 slot)
constexpr uint64_t kAddPartRva = 0x03D1E560;         // void (comp, const item def*, uint32 flag, bool)
constexpr uint64_t kSlotListRva = 0x03816DB0;        // (uint32 ecs, List* out): the car's slots
constexpr uint64_t kListFreeRva = 0x04D9C130;        // (void* data)
constexpr uint64_t kItemDatabaseBaseRva = 0x0AB83EC0;
constexpr uint64_t kModItemCatalogRva = 0x0AB83EB8;
const uint8_t kAddPartSig[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53,
                               0x48, 0x81, 0xEC, 0x58, 0x04, 0x00, 0x00, 0x48, 0x89, 0xCE};
using ResolveFn = uint64_t (*)(const void*);
using CompFn = uint64_t (*)(uint32_t);
using PartGetFn = void (*)(uint32_t*, uint32_t, uint32_t);
using AddPartFn = void (*)(uint64_t, uint64_t, uint32_t, uint8_t);
struct GameList { uint32_t capacity, count; uint64_t data, spare[2]; };
using SlotListFn = void (*)(uint32_t, GameList*);
using ListFreeFn = void (*)(uint64_t);

uint64_t g_base = 0;
int g_state = 0;    // 0 unchecked, 1 usable, -1 not this build
int g_addSig = 0;   // the add routine's first bytes: 0 unchecked, 1 match, -1 not
int g_listOk = 0;

bool pointerLike(uint64_t p) { return p >= 0x10000ull && (p >> 47) == 0; }
bool peek(uint64_t p, void* out, size_t n) { return pointerLike(p) && memRead(reinterpret_cast<const void*>(p), out, n); }
bool executable(uint64_t rva) {
    MEMORY_BASIC_INFORMATION mi;
    return VirtualQuery(reinterpret_cast<void*>(g_base + rva), &mi, sizeof mi) && mi.State == MEM_COMMIT &&
           (mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}
bool ok() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !peek(g_base + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !peek(g_base + pe + 8, &stamp, 4) ||
        !peek(g_base + pe + 0x18 + 0x38, &size, 4)) {
        log("game functions: the game image can't be read: the slot native only");
        return false;
    }
    if (stamp != kBuild || size != kImageSize) {
        log("game functions: game build %u isn't 1.0.2.1 (%u): the slot native only", stamp, kBuild);
        return false;
    }
    for (uint64_t rva : {kEntityResolveRva, kVehicleResolveRva, kModCompRva, kModCompC1ERva, kPartGetRva})
        if (!executable(rva)) { log("game functions: no code at +%llX: the slot native only", (unsigned long long)rva); return false; }
    g_state = 1;
    log("game functions: build 1.0.2.1, usable");
    return true;
}

struct Info { uint32_t ecs = 0; uint64_t comp = 0, compC1E = 0; };
bool inspect(const Entity& e, Info* out) {
    *out = Info{};
    if (!ok() || !e.valid()) return false;
    alignas(16) uint64_t guid[2] = {e.a, e.b};
    const uint64_t ent = reinterpret_cast<ResolveFn>(g_base + kEntityResolveRva)(guid);
    const uint64_t veh = reinterpret_cast<ResolveFn>(g_base + kVehicleResolveRva)(guid);
    const uint64_t at = veh ? veh : ent;
    uint32_t ecs = 0;
    if (!at || !peek(at + 0x9C, &ecs, 4) || !ecs) return false;
    out->ecs = ecs;
    out->comp = reinterpret_cast<CompFn>(g_base + kModCompRva)(ecs);
    out->compC1E = reinterpret_cast<CompFn>(g_base + kModCompC1ERva)(ecs);
    return out->comp || out->compC1E;
}
bool slot(const Info& in, uint32_t slotHash, uint32_t* out) {
    *out = 0;
    if (!ok() || !in.ecs || !in.comp) return false;
    reinterpret_cast<PartGetFn>(g_base + kPartGetRva)(out, in.ecs, slotHash);
    return true;
}
// The mod kit the car was made with (CVehicleModComponent +0x2E0).
uint32_t kit(const Info& in) {
    const uint64_t c = in.compC1E ? in.compC1E : in.comp;
    uint32_t k = 0;
    return ok() && c && peek(c + 0x2E0, &k, 4) ? k : 0;
}
// Every slot the game lists for the car (empty ones too).
bool slotList(const Info& in, std::vector<uint32_t>* out) {
    out->clear();
    if (!ok() || !in.ecs) return false;
    if (!g_listOk) g_listOk = executable(kSlotListRva) && executable(kListFreeRva) ? 1 : -1;
    if (g_listOk < 0) return false;
    GameList l = {};
    reinterpret_cast<SlotListFn>(g_base + kSlotListRva)(in.ecs, &l);
    if (l.count && l.count <= 4096 && pointerLike(l.data)) {
        out->resize(l.count);
        if (!peek(l.data, out->data(), size_t(l.count) * 4)) out->clear();
    }
    if (l.data) reinterpret_cast<ListFreeFn>(g_base + kListFreeRva)(l.data);
    return !out->empty();
}
// Every part fitted now: CVehicleModComponent +0x304 count, +0x308 array of item defs, each def's hash at +0x20.
bool parts(const Info& in, std::vector<uint32_t>* out) {
    out->clear();
    if (!ok() || !in.compC1E) return false;
    uint32_t n = 0;
    uint64_t arr = 0;
    if (!peek(in.compC1E + 0x304, &n, 4) || !peek(in.compC1E + 0x308, &arr, 8) || n > 1024) return false;
    if (!n) return true;
    std::vector<uint64_t> defs(n);
    if (!peek(arr, defs.data(), size_t(n) * 8)) return false;
    for (uint64_t d : defs) {
        uint32_t h = 0;
        if (peek(d + 0x20, &h, 4) && h) out->push_back(h);
    }
    return true;
}
// Item hash -> its definition in the game's mod item catalog (read once, in one piece).
std::unordered_map<uint32_t, uint64_t> g_defs;
int g_catalog = 0;  // 0 not read, 1 read, -1 can't
uint64_t defOf(uint32_t item) {
    if (!g_catalog) {
        g_catalog = -1;
        uint64_t cat = 0, db = 0, offsetsAt = 0;
        uint32_t count = 0;
        if (ok() && peek(g_base + kModItemCatalogRva, &cat, 8) && peek(g_base + kItemDatabaseBaseRva, &db, 8) &&
            peek(cat + 0x14, &count, 4) && count && count <= 262144 && peek(cat + 0x18, &offsetsAt, 8)) {
            std::vector<uint32_t> offs(count);
            if (peek(offsetsAt, offs.data(), size_t(count) * 4)) {
                uint32_t lo = 0xFFFFFFFFu, hi = 0;
                for (uint32_t o : offs) if (o) { lo = std::min(lo, o); hi = std::max(hi, o); }
                // the entries, read in 1 MB pieces (a piece that can't be read is skipped, not the whole catalog)
                constexpr size_t kPiece = 1u << 20;
                std::vector<uint32_t> sorted;
                for (uint32_t o : offs) if (o) sorted.push_back(o);
                std::sort(sorted.begin(), sorted.end());
                std::vector<uint8_t> blk;
                uint64_t blkAt = 0;
                bool blkOk = false;
                size_t readOk = 0;
                for (uint32_t o : sorted) {
                    const uint64_t at = db + o;
                    if (blk.empty() || at < blkAt || at + 0x24 > blkAt + blk.size()) {
                        blkAt = at;
                        blk.assign(kPiece + 0x24, 0);
                        blkOk = peek(blkAt, blk.data(), blk.size());
                        if (!blkOk) {  // the end of the database: just this entry
                            blk.assign(0x24, 0);
                            blkOk = peek(blkAt, blk.data(), blk.size());
                        }
                    }
                    if (!blkOk) { blk.clear(); continue; }
                    const uint8_t* e = blk.data() + (at - blkAt);
                    ++readOk;
                    if (e[0x19] != 1) continue;
                    uint32_t h;
                    memcpy(&h, e + 0x20, 4);
                    if (h && !g_defs.count(h)) g_defs[h] = at;
                }
                (void)lo; (void)hi;
                if (readOk) g_catalog = 1;
            }
        }
        log("game functions: mod item catalog %s (%u items)", g_catalog > 0 ? "read" : "not readable", unsigned(g_defs.size()));
    }
    const auto it = g_defs.find(item);
    return it == g_defs.end() ? 0 : it->second;
}
// The game's own "add this part" (no kit check: what Kerosene's Mod Shop uses when the fit native refuses a part).
bool addPart(const Info& in, uint32_t item) {
    if (!ok() || !in.compC1E) return false;
    if (!g_addSig) {
        uint8_t got[sizeof kAddPartSig] = {};
        g_addSig = peek(g_base + kAddPartRva, got, sizeof got) && memcmp(got, kAddPartSig, sizeof got) == 0 ? 1 : -1;
        if (g_addSig < 0) log("game functions: the add-part routine isn't where 1.0.2.1 has it");
    }
    if (g_addSig < 0) return false;
    const uint64_t def = defOf(item);
    if (!def) return false;
    reinterpret_cast<AddPartFn>(g_base + kAddPartRva)(in.compC1E, def, 0, 1);
    return true;
}
}  // namespace game

int64_t nativeSlot(const Vehicle& v, uint32_t slot) {
    const uint32_t r = vh::invoke<uint32_t>(kGetSlot, v, uint64_t(slot));
    return r == slot ? -1 : int64_t(r);
}
// The part in a slot (0: empty, -1: unknown): the game's own reader, else the slot native.
// The car's mod component is looked up again after 0.25 s at most (a preset can swap it).
struct InfoCache { Vehicle v; game::Info in; bool ok = false; ULONGLONG at = 0; };
InfoCache g_info;
int64_t readSlot(const Vehicle& v, uint32_t slot) {
    const ULONGLONG now = GetTickCount64();
    if (g_info.v != v || now >= g_info.at) {
        g_info.v = v;
        g_info.at = now + 250;
        g_info.ok = game::inspect(v, &g_info.in);
    }
    uint32_t item = 0;
    if (g_info.ok && game::slot(g_info.in, slot, &item)) return item;
    return nativeSlot(v, slot);
}

// A paint item's colour, from the game (0xCC9674C536710C5C, item -> r, g, b): -1 when it isn't a colour.
constexpr uint64_t kPaintRgb = 0xCC9674C536710C5Cull;
int32_t colourOf(uint32_t item) {
    if (!item || !nativeExists(kPaintRgb)) return -1;
    alignas(16) int32_t r[2] = {}, g[2] = {}, b[2] = {};
    const bool got = vh::invoke<bool>(kPaintRgb, uint64_t(item), reinterpret_cast<Any>(r), reinterpret_cast<Any>(g),
                                      reinterpret_cast<Any>(b));
    if (!got) return -1;
    return ((r[0] & 0xFF) << 16) | ((g[0] & 0xFF) << 8) | (b[0] & 0xFF);
}
struct PaintSlot { uint32_t slot; const char* name; };
constexpr PaintSlot kPaints[] = {
    {0xFDB508CBu, "primary"}, {0x96853611u, "secondary"}, {kSlotSecondaryAlt, "secondary (2)"},
    {0x5A3D8325u, "pearl"},   {0xE2A9482Fu, "fourth"},    {0xCA4430C4u, "fifth"},
    {0x45080836u, "factory paint"}, {0x1B060A0Cu, "paint type"}, {0x6111A819u, "primary premix"},
    {0x0EE0D415u, "secondary premix"}, {0xAF7C31ECu, "third premix"}, {0x805D8F10u, "livery"},
    {0xE3BFB1ACu, "rim colorway"}, {0x69916BD7u, "rim paint type"}, {0x7E462AECu, "interior colorway"},
};
const char* paintName(uint32_t slot) {
    for (const PaintSlot& p : kPaints) if (p.slot == slot) return p.name;
    return nullptr;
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

// Waits about MS milliseconds of game frames (a job runs on Kerosene's worker fiber).
void waitMs(const Vehicle& v, DWORD ms) {
    const ULONGLONG until = GetTickCount64() + ms;
    do WAIT(0); while (GetTickCount64() < until && exists(v));
}

// What a car is: its kit, every slot with the part in it (0: empty), every part fitted.
struct Snapshot {
    uint32_t kit = 0;
    bool fromGame = false;  // the slots are the game's own list (else every slot vehicle_parts.txt knows)
    std::vector<std::pair<uint32_t, uint32_t>> slots;
    std::vector<uint32_t> parts;
};
Snapshot capture(const Vehicle& v) {
    Snapshot s;
    loadSlots();
    game::Info in;
    std::vector<uint32_t> list;
    if (game::inspect(v, &in)) {
        s.fromGame = game::slotList(in, &list);
        s.kit = game::kit(in);
        game::parts(in, &s.parts);
    }
    if (!s.fromGame) list = g_slots;
    else
        for (uint32_t k : g_slots)  // the paint slots always, even if the game's list leaves one out
            if (paintName(k) && std::find(list.begin(), list.end(), k) == list.end()) list.push_back(k);
    for (uint32_t sl : list) {
        const int64_t it = readSlot(v, sl);
        if (it < 0) continue;                       // unknown
        if (it == 0 && !s.fromGame && !paintName(sl)) continue;  // off the game's list an empty slot may not be this car's
        s.slots.emplace_back(sl, uint32_t(it));
    }
    return s;
}

// The copy on the same mod kit as the car (a police car is the plain model on its police kit): a preset of that kit.
// Presets that leave the car without its body (Kerosene's vehpresets.cpp) are never used.
constexpr uint64_t kApplyPreset = 0x6641A3E95C5A9BCFull;
bool bodyless(uint32_t p) { return p == 0x526BC3A0u || p == 0x6459677Bu || p == 0x691E2C3Bu; }
uint32_t sameKit(const Vehicle& copy, uint64_t model, uint32_t kit) {
    if (!kit || !nativeExists(kApplyPreset)) return 0;
    game::Info in;
    const uint32_t now = game::inspect(copy, &in) ? game::kit(in) : 0;
    if (!now || now == kit) return 0;
    const ModelName* m = modelInfo(model);
    if (!m) return 0;
    const std::string name = lower(m->model);
    for (const Kit& k : g_kits)
        if (k.model == name && k.kit == kit)
            for (uint32_t p : k.presets)
                if (!bodyless(p)) {
                    vh::invoke<void>(kApplyPreset, copy, uint64_t(p));
                    log("kit %08X -> %08X: preset %08X", now, kit, p);
                    return p;
                }
    log("kit %08X wanted (the copy has %08X): no preset for it", kit, now);
    return 0;
}

// Puts the part in a slot the way the mod shop does: what's there off, the new one on. Returns false if nothing to do.
bool fitSlot(const Vehicle& v, uint32_t slot, uint32_t item) {
    const int64_t cur = readSlot(v, slot);
    if (cur == int64_t(item)) return false;
    if (cur > 0) vh::invoke<void>(kRemove, v, uint64_t(cur));
    if (item) vh::invoke<void>(kFit, v, uint64_t(item), uint64_t(0));
    return true;
}
bool took(const Vehicle& v, uint32_t slot, uint32_t item) {
    const int64_t got = readSlot(v, slot);
    return item ? got == int64_t(item) : got <= 0;
}

char g_lastPaint[96] = "none yet";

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
    const Snapshot snap = capture(src);
    int filled = 0;
    for (const auto& p : snap.slots) filled += p.second ? 1 : 0;
    log("source %s: kit %08X, %u slots (%s), %d filled, %u parts fitted", modelName(model), snap.kit,
        unsigned(snap.slots.size()), snap.fromGame ? "the game's list" : "every known slot", filled, unsigned(snap.parts.size()));

    // next to you: right where you stand (on foot) or beside your car, facing your way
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
    waitMs(copy, 100);

    // 1. the same kit
    if (sameKit(copy, model, snap.kit)) waitMs(copy, 600);

    // 2. every slot as the car has it; 0.5 s later, what didn't take goes on with the game's add, then is checked again
    std::vector<std::pair<uint32_t, uint32_t>> todo;
    for (const auto& p : snap.slots) {
        if (!exists(copy)) break;
        if (fitSlot(copy, p.first, p.second)) todo.push_back(p);
    }
    const int changed = int(todo.size());
    for (int round = 0; round < 3 && !todo.empty() && exists(copy); ++round) {
        waitMs(copy, 500);
        std::vector<std::pair<uint32_t, uint32_t>> left;
        game::Info in;
        const bool canAdd = game::inspect(copy, &in);
        for (const auto& p : todo) {
            if (took(copy, p.first, p.second)) continue;
            if (round == 0 && p.second && canAdd && game::addPart(in, p.second)) {}  // no kit check
            else if (round == 1) fitSlot(copy, p.first, p.second);                    // once more, the mod shop's way
            left.push_back(p);
        }
        todo.swap(left);
    }
    for (const auto& p : todo) {
        const int64_t has = readSlot(copy, p.first);
        log("part not taken: slot %08X%s%s wants %08X, has %08llX", p.first, paintName(p.first) ? " " : "",
            paintName(p.first) ? paintName(p.first) : "", p.second, (unsigned long long)(has < 0 ? 0 : has));
    }

    // 3. parts outside any slot (a police light bar): the game's add
    int loose = 0;
    if (!snap.parts.empty() && exists(copy)) {
        game::Info in;
        std::vector<uint32_t> now;
        if (game::inspect(copy, &in) && game::parts(in, &now)) {
            for (uint32_t p : snap.parts) {
                bool on = std::find(now.begin(), now.end(), p) != now.end();
                for (const auto& kv : snap.slots) on = on || kv.second == p;
                if (!on && game::addPart(in, p)) ++loose;
            }
            if (loose) waitMs(copy, 300);
        }
    }

    // 4. the colours: each paint slot on both cars, by the game's own RGB for it
    int paintSame = 0, paintDiff = 0;
    int32_t primary = -1, secondary = -1;
    for (const PaintSlot& ps : kPaints) {
        const int64_t a = readSlot(src, ps.slot), b = readSlot(copy, ps.slot);
        if (a < 0) continue;  // the car's own can't be read: nothing to compare
        const int32_t ca = a > 0 ? colourOf(uint32_t(a)) : -1, cb = b > 0 ? colourOf(uint32_t(b)) : -1;
        const bool same = a == b;
        same ? ++paintSame : ++paintDiff;
        if (ps.slot == 0xFDB508CBu) primary = ca;
        if (ps.slot == 0x96853611u && ca >= 0) secondary = ca;
        if (ps.slot == kSlotSecondaryAlt && secondary < 0) secondary = ca;
        char ta[16] = "", tb[16] = "";
        if (ca >= 0) snprintf(ta, sizeof ta, " #%06X", unsigned(ca));
        if (cb >= 0) snprintf(tb, sizeof tb, " #%06X", unsigned(cb));
        log("paint %s: car %08llX%s, copy %08llX%s: %s", ps.name, (unsigned long long)(a < 0 ? 0 : a), ta,
            (unsigned long long)(b < 0 ? 0 : b), tb, same ? "same" : "DIFFERENT");
    }
    {
        char p1[16] = "?", p2[16] = "?";
        if (primary >= 0) snprintf(p1, sizeof p1, "#%06X", unsigned(primary));
        if (secondary >= 0) snprintf(p2, sizeof p2, "#%06X", unsigned(secondary));
        snprintf(g_lastPaint, sizeof g_lastPaint, "%s / %s%s", p1, p2,
                 paintDiff ? " (some paint didn't match)" : paintSame ? " (exact)" : " (couldn't read)");
    }

    int match = 0, miss = 0;
    for (const auto& p : snap.slots) {
        if (!exists(copy)) break;
        took(copy, p.first, p.second) ? ++match : ++miss;
    }
    // on foot the copy is where you stand, so you go in its driver's seat (in a car: only with Get In the Copy)
    if ((g_getIn || !mine.valid()) && exists(copy)) PED::SET_PED_INTO_VEHICLE(me, copy, -1);
    ++g_copies;
    const char* name = modelName(model);
    snprintf(g_last, sizeof g_last, "%s: %d parts, %d changed%s", name, filled, changed, miss ? " (some didn't take)" : "");
    log("copied %s (%016llX): %u slots, %d filled, %d changed, %d match, %d didn't take, %d loose parts added, paint %d same %d different",
        name, (unsigned long long)model, unsigned(snap.slots.size()), filled, changed, match, miss, loose, paintSame, paintDiff);
    const char* paintWord = paintDiff ? "paint not exact (see ViceHook.log)" : paintSame ? "exact paint" : "paint couldn't be read";
    if (miss) notify("Copied %s: %d of %d parts, %s", name, match, match + miss, paintWord);
    else notify("Copied %s: %d parts, %s", name, filled, paintWord);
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
void KEROSENE_CALL paintText(void*, char* buf, uint32_t cap) { snprintf(buf, cap, "%s", g_lastPaint); }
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
                    "same model, kit, exact paint and every part. In a car with nothing in view: a copy of yours.", onCopy, nullptr);
    KeroItem it = api->add_toggle(c, m, "Get In the Copy", "In a car: puts you in the copy too (on foot you always get in: it appears where you stand).", g_getIn ? 1 : 0, onGetIn, nullptr);
    if (it && KEROSENE_API_HAS(api, item_set_saved)) api->item_set_saved(c, it, 1);
    api->add_info(c, m, "Last Copy", "The last car copied.", lastText, nullptr);
    api->add_info(c, m, "Last Copy's Paint", "The primary / secondary colour of the last car copied, and whether the copy's "
                  "paint came out the same in every paint slot (ViceHook.log has each one).", paintText, nullptr);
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
