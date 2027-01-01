#include "WorldData.h"
#include <algorithm>
#include <cmath>

namespace fk {

void WorldData::addZone(const char* name, ZoneType zt, RoomShape shape,
                        float minX, float maxX, float minZ, float maxZ,
                        bool outdoor, bool dark)
{
    WorldZone z{};
    z.id = static_cast<int>(zones.size());
    z.name = name;
    z.zone = zt;
    z.shape = shape;
    z.minX = minX; z.maxX = maxX;
    z.minZ = minZ; z.maxZ = maxZ;
    z.center = { 0.5f * (minX + maxX), 0.5f * (minZ + maxZ) };
    z.radius = (shape == RoomShape::CircularTower) ? (0.5f * (maxX - minX)) : 0.0f;
    z.outdoor = outdoor;
    z.dark = dark;
    z.visited = false;
    zones.push_back(z);
}

void WorldData::addFloor(float minX, float maxX, float minZ, float maxZ, float y,
                         uint32_t tex, glm::vec3 tint, float rough, float metal,
                         bool isWater, bool isMoat, bool isAbyss, bool walkable)
{
    floors.push_back({ minX, maxX, minZ, maxZ, y, tex, tint, rough, metal, isWater, isMoat, isAbyss, walkable });
}

void WorldData::addWallLine(bool horiz, float fixedCoord, float startCoord, float endCoord,
                            uint32_t tex, glm::vec3 tint,
                            bool alwaysCut, bool neverCut,
                            bool fenceSpikes, bool ironFence,
                            const std::vector<DoorOpening>& openings)
{
    if (endCoord <= startCoord) return;
    std::vector<DoorOpening> sorted = openings;
    std::sort(sorted.begin(), sorted.end(), [](const DoorOpening& a, const DoorOpening& b) {
        return a.coord < b.coord;
    });

    auto pushSpan = [&](float a, float b) {
        float span = b - a;
        if (span < 0.15f) return;
        int chunks = std::max(1, static_cast<int>(std::ceil(span / 3.2f)));
        float step = span / static_cast<float>(chunks);
        for (int i = 0; i < chunks; ++i) {
            float c0 = a + i * step;
            float c1 = c0 + step;
            float mid = 0.5f * (c0 + c1);
            WallSegment ws{};
            ws.pos = horiz ? glm::vec3(mid, 0.0f, fixedCoord) : glm::vec3(fixedCoord, 0.0f, mid);
            ws.length = step;
            ws.thickness = ironFence ? 0.24f : 0.54f;
            ws.yaw = horiz ? 0.0f : glm::half_pi<float>();
            ws.isHorizontal = horiz;
            ws.texLayer = tex;
            ws.tint = tint;
            ws.alwaysCutaway = alwaysCut;
            ws.neverCutaway = neverCut;
            ws.hasFenceSpikes = fenceSpikes;
            ws.isIronFence = ironFence;
            ws.cutFactor = alwaysCut ? 1.0f : 0.0f;
            walls.push_back(ws);
        }
    };

    float cursor = startCoord;
    for (const auto& op : sorted) {
        float gapMin = std::max(startCoord, op.coord - DOOR_HALF_W);
        float gapMax = std::min(endCoord,   op.coord + DOOR_HALF_W);
        if (gapMin > cursor) pushSpan(cursor, gapMin);

        WorldDoor wd{};
        wd.pos = horiz ? glm::vec3(op.coord, 0.0f, fixedCoord) : glm::vec3(fixedCoord, 0.0f, op.coord);
        wd.yaw = horiz ? 0.0f : glm::half_pi<float>();
        wd.isHorizontal = horiz;
        wd.state = op.state;
        wd.lockColor = op.lockColor;
        wd.alwaysCutaway = alwaysCut || op.alwaysCutaway;
        wd.neverCutaway = neverCut || op.neverCutaway;
        wd.cutFactor = wd.alwaysCutaway ? 1.0f : 0.0f;
        doors.push_back(wd);

        cursor = std::max(cursor, gapMax);
    }
    if (cursor < endCoord) pushSpan(cursor, endCoord);
}

void WorldData::addGrave(glm::vec3 pos, bool marked, ItemType loot) {
    PropInstance p{};
    p.type = PropType::GraveMound; p.pos = pos; p.collides = false; p.radius = 0.0f;
    p.isMarkedGrave = marked; p.graveLoot = loot;
    props.push_back(p);
    props.push_back({ PropType::Gravestone, pos + glm::vec3(0.0f, 0.0f, -0.82f), marked ? 0.0f : 0.08f, {1,1,1}, true, 0.42f });
}

void WorldData::addDitch(glm::vec3 pos, float yaw, glm::vec3 sc) {
    props.push_back({ PropType::Ditch, pos, yaw, sc, false, 0.0f });
}

void WorldData::addPickup(ItemType item, glm::vec3 pos) {
    pickups.push_back({ item, pos, false, false });
}

void WorldData::addBrazier(glm::vec3 pos, float scale, glm::vec3 col, float inten) {
    props.push_back({ PropType::Brazier, pos, 0.0f, glm::vec3(scale), true, 0.44f * scale });
    lights.push_back({ pos + glm::vec3(0.0f, 1.45f * scale, 0.0f), col, inten, 11.5f, 2.5f });
}

void WorldData::addCandelabra(glm::vec3 pos, float scale) {
    props.push_back({ PropType::Candelabra, pos, 0.0f, glm::vec3(scale), true, 0.35f * scale });
    lights.push_back({ pos + glm::vec3(0.0f, 2.05f * scale, 0.0f), {1.0f, 0.62f, 0.24f}, 4.3f, 9.8f, 1.8f });
}

void WorldData::addTorch(glm::vec3 pos, float yaw, glm::vec3 col, float inten) {
    PropInstance t{};
    t.type = PropType::Torch; t.pos = pos; t.yaw = yaw; t.scale = {1,1,1};
    t.collides = false; t.radius = 0.0f; t.isWallProp = true;
    props.push_back(t);
    glm::vec3 off(std::sin(yaw) * 0.48f, 0.55f, std::cos(yaw) * 0.48f);
    lights.push_back({ pos + off, col, inten, 10.5f, 2.4f });
}

void WorldData::addSanctuary(glm::vec3 pos) {
    sanctuaryPositions.push_back(pos);
    props.push_back({ PropType::SanctuaryArch, pos, 0.0f, {1.05f, 1.05f, 1.05f}, false, 0.0f });
    lights.push_back({ pos + glm::vec3(0.0f, 2.4f, 0.0f), {0.45f, 0.90f, 1.0f}, 4.4f, 10.0f, 0.3f });
}

int WorldData::findZoneAt(float x, float z) const {
    for (int i = 0; i < static_cast<int>(zones.size()); ++i) {
        const WorldZone& wz = zones[i];
        if (wz.shape == RoomShape::CircularTower) {
            if (glm::distance(glm::vec2(x, z), wz.center) <= wz.radius + 0.3f) return i;
        } else {
            if (x >= wz.minX && x <= wz.maxX && z >= wz.minZ && z <= wz.maxZ) return i;
        }
    }
    return -1;
}

const WorldZone* WorldData::getZone(int idx) const {
    if (idx < 0 || idx >= static_cast<int>(zones.size())) return nullptr;
    return &zones[idx];
}

WorldZone* WorldData::getZoneMut(int idx) {
    if (idx < 0 || idx >= static_cast<int>(zones.size())) return nullptr;
    return &zones[idx];
}

bool WorldData::isIndoors(float x, float z) const {
    int zi = findZoneAt(x, z);
    if (zi < 0) return false;
    return !zones[zi].outdoor;
}

bool WorldData::isOnBridge(float x, float z) const {
    for (const auto& b : bridges) {
        if (x >= b.minX && x <= b.maxX && z >= b.minZ && z <= b.maxZ) return true;
    }
    return false;
}

float WorldData::surfaceHeightAt(float x, float z) const {
    // Wieza Piorunow circular spiral staircase
    glm::vec2 dVec = glm::vec2(x, z) - glm::vec2(towerCenter.x, towerCenter.z);
    float d = glm::length(dVec);
    if (d <= towerRadius + 0.25f) {
        if (d < 0.85f || d > 5.05f) return 0.0f;
        if (dVec.y > 3.6f && std::abs(dVec.x) < 1.35f) return 0.0f;
        float diff = glm::half_pi<float>() - std::atan2(dVec.y, dVec.x);
        while (diff < 0.0f) diff += glm::two_pi<float>();
        while (diff >= glm::two_pi<float>()) diff -= glm::two_pi<float>();
        if (diff > glm::pi<float>() * 1.48f && diff < glm::pi<float>() * 1.72f) return 1.92f;
        if (diff >= glm::pi<float>() * 1.72f) return 0.0f;
        return 0.10f + (diff / (glm::pi<float>() * 1.50f)) * 1.82f;
    }

    // Elevated Lightning Bridge & descending Lab Stairs (x: 15.0 -> 7.2, z: -13.2 -> -8.8)
    if (x >= 7.2f && x <= 15.2f && z >= -13.2f && z <= -8.8f) {
        if (x >= 10.2f) return 1.92f;
        return 1.92f * glm::clamp((x - 7.2f) / 3.0f, 0.0f, 1.0f);
    }

    return 0.0f;
}

void WorldData::build() {
    zones.clear(); floors.clear(); walls.clear(); doors.clear();
    props.clear(); pickups.clear(); enemySpawns.clear(); lights.clear();
    prisoners.clear(); sanctuaryPositions.clear(); bridges.clear();

    towerCenter = { 20.0f, 0.0f, -11.0f };
    towerRadius = 5.4f;
    slabPos = { -1.0f, 0.0f, -29.0f };
    switchPos = { -6.5f, 0.0f, -24.5f };
    playerStartPos = { -8.5f, 0.0f, 24.5f };

    // =========================================================================
    // 1. NAMED ZONES (from mapabride - Plan Zamczyska Frankensteina)
    // =========================================================================
    addZone("Wieza Piorunow",             ZoneType::Castle,    RoomShape::CircularTower, 14.6f, 25.4f, -16.4f, -5.6f, false, false);
    addZone("Laboratorium Glowne",        ZoneType::TowerLab,  RoomShape::Standard, -12.0f, 10.0f, -36.0f, -18.0f, false, false);
    addZone("Dynamo Annex",               ZoneType::TowerLab,  RoomShape::Standard, -12.0f,  7.2f, -18.0f,  -8.0f, false, false);
    addZone("Lightning Bridge",           ZoneType::TowerLab,  RoomShape::TunnelH,   7.2f, 14.8f, -13.2f,  -8.8f, true,  false);
    addZone("Cmentarz Rodu Frankenstein", ZoneType::Graveyard, RoomShape::Standard,  16.0f, 53.0f, -42.0f, -16.0f, true,  false);
    addZone("Forecastle & Gatehouse",     ZoneType::Graveyard, RoomShape::Standard, -18.0f,  4.0f,  14.0f,  32.0f, true,  false);
    addZone("Stajnie (Stables)",          ZoneType::Castle,    RoomShape::Standard, -38.0f,-20.0f,  21.0f,  32.0f, false, false);
    addZone("Dziedziniec (Courtyard)",    ZoneType::Graveyard, RoomShape::Standard,  10.0f, 28.0f,  10.0f,  24.0f, true,  false);
    addZone("South Wing & Watchtowers",   ZoneType::Castle,    RoomShape::Standard,   8.0f, 35.0f,  24.0f,  32.0f, false, false);
    addZone("Wielka Sala (Great Hall)",   ZoneType::Castle,    RoomShape::Standard, -12.0f,  4.0f,  -2.0f,  14.0f, false, false);
    addZone("Portrait Alcove",            ZoneType::Castle,    RoomShape::Standard, -12.0f,  4.0f,  -8.0f,  -2.0f, false, false);
    addZone("Banqueting Hall",            ZoneType::Castle,    RoomShape::Standard,   4.0f, 18.0f,  -2.0f,  10.0f, false, false);
    addZone("Tower Vestibule",            ZoneType::Castle,    RoomShape::Standard,  18.0f, 25.0f,  -5.6f,  10.0f, false, false);
    addZone("Dungeon Guardroom",          ZoneType::Crypt,     RoomShape::Standard, -22.0f,-12.0f,   4.0f,  14.0f, false, true);
    addZone("Torture & Catacombs",        ZoneType::Crypt,     RoomShape::Standard, -36.0f,-22.0f,   4.0f,  14.0f, false, true);
    addZone("Deep Cellblock",             ZoneType::Crypt,     RoomShape::TunnelV,  -36.0f,-22.0f,  -6.0f,   4.0f, false, true);
    addZone("Dungeon Chasm Tunnel",       ZoneType::Crypt,     RoomShape::TunnelV,  -22.0f,-12.0f,  -6.0f,   4.0f, false, true);
    addZone("Krypta Rodzinna",            ZoneType::Crypt,     RoomShape::Standard, -36.0f,-12.0f, -16.0f,  -6.0f, false, true);
    addZone("East Wing - Grand Library",  ZoneType::Castle,    RoomShape::Standard,  25.0f, 37.0f,   0.0f,  10.0f, false, false);
    addZone("East Wing - Apothecary",     ZoneType::Castle,    RoomShape::Standard,  27.0f, 37.0f,  -9.0f,   0.0f, false, false);
    addZone("Prosektorium",               ZoneType::Castle,    RoomShape::Standard,  37.0f, 48.0f,   0.0f,  12.0f, false, false);
    addZone("East Sanctuary Cloister",    ZoneType::Sanctuary, RoomShape::Standard,  28.0f, 48.0f,  12.0f,  24.0f, false, false);
    addZone("West Sanctuary Cloister",    ZoneType::Sanctuary, RoomShape::Standard, -45.5f,-36.0f, -16.0f,  -5.0f, true,  false);
    addZone("North Sanctuary Cloister",   ZoneType::Sanctuary, RoomShape::Standard, -24.0f,-12.0f, -42.0f, -34.0f, true,  false);
    addZone("Obejscie / Sexton's Shed",   ZoneType::Graveyard, RoomShape::Standard, -45.5f,-24.0f, -34.0f, -16.0f, true,  false);
    addZone("Ossuary Belfry",             ZoneType::Castle,    RoomShape::Standard, -24.0f,-12.0f, -34.0f, -18.0f, false, false);
    addZone("Na Tylach Obejscia",         ZoneType::Graveyard, RoomShape::Standard, -36.0f, 16.0f, -42.0f, -36.0f, true,  false);
    addZone("South Gatehouse Bridge",     ZoneType::Graveyard, RoomShape::Standard, -16.0f, -2.0f,  32.0f,  44.0f, true,  false);
    addZone("East Garden Path",           ZoneType::Graveyard, RoomShape::Standard,  48.0f, 54.0f, -16.0f,  24.0f, true,  false);
    addZone("Outer Bailey Path",          ZoneType::Graveyard, RoomShape::Standard, -45.5f,-18.0f,  -5.0f,  21.0f, true,  false);

    // =========================================================================
    // 2. CONTINUOUS WORLD FLOORS, ROADS, MOAT & BRIDGES
    // =========================================================================
    const glm::vec3 grassCol(0.55f, 0.65f, 0.48f);
    const glm::vec3 dirtCol(0.84f, 0.88f, 0.80f);
    const glm::vec3 stoneCol(0.86f, 0.88f, 0.94f);
    const glm::vec3 cryptCol(0.72f, 0.84f, 0.80f);
    const glm::vec3 woodCol(0.64f, 0.46f, 0.32f);
    const glm::vec3 marbleCol(0.86f, 0.90f, 0.96f);
    const glm::vec3 carpetCol(0.50f, 0.08f, 0.11f);
    const glm::vec3 moatBedCol(0.14f, 0.18f, 0.22f);

    // Outer Forest & Cliffs beyond Moat (ensures zero void gaps on screen!)
    addFloor(-68.0f,  68.0f,  39.0f,  58.0f, -0.04f, TEX_GRAVEYARD_DIRT, grassCol, 0.95f); // South shore
    addFloor(-12.5f,  -5.5f,  39.0f,  50.0f,  0.00f, TEX_FLAGSTONE,      stoneCol, 0.90f); // South approach road
    addFloor(-68.0f, -51.5f, -54.0f,  39.0f, -0.04f, TEX_GRAVEYARD_DIRT, grassCol, 0.95f); // West shore
    addFloor(-68.0f,  68.0f, -56.0f, -42.0f, -0.04f, TEX_GRAVEYARD_DIRT, grassCol, 0.95f); // North shore
    addFloor( 54.0f,  68.0f, -42.0f,  39.0f, -0.04f, TEX_GRAVEYARD_DIRT, grassCol, 0.95f); // East shore
    addFloor( 40.5f,  54.0f,  24.0f,  39.0f, -0.04f, TEX_GRAVEYARD_DIRT, grassCol, 0.95f); // SE shore

    // Moat Beds & Water Channels
    // South Moat: x [-51.5, 40.5], z [32.0, 39.0]
    addFloor(-51.5f,  40.5f,  32.0f,  39.0f, -0.60f, TEX_CRYPT_STONE, moatBedCol, 0.95f, 0.0f, false, true, false, false);
    addFloor(-51.5f, -12.0f,  32.5f,  39.0f, -0.015f, TEX_EMISSIVE_GLASS, {0.4f,0.55f,0.8f}, 0.05f, 0.0f, true, true, false, false);
    addFloor( -6.0f,  40.5f,  32.5f,  39.0f, -0.015f, TEX_EMISSIVE_GLASS, {0.4f,0.55f,0.8f}, 0.05f, 0.0f, true, true, false, false);
    // West Moat: x [-51.5, -45.5], z [-42.0, 32.0]
    addFloor(-51.5f, -45.5f, -42.0f,  32.0f, -0.60f, TEX_CRYPT_STONE, moatBedCol, 0.95f, 0.0f, false, true, false, false);
    addFloor(-51.5f, -45.5f, -21.0f,  32.5f, -0.015f, TEX_EMISSIVE_GLASS, {0.4f,0.55f,0.8f}, 0.05f, 0.0f, true, true, false, false);
    addFloor(-51.5f, -45.5f, -42.0f, -27.0f, -0.015f, TEX_EMISSIVE_GLASS, {0.4f,0.55f,0.8f}, 0.05f, 0.0f, true, true, false, false);
    // SE Moat: x [35.0, 40.5], z [24.0, 32.0]
    addFloor( 35.0f,  40.5f,  24.0f,  32.5f, -0.60f, TEX_CRYPT_STONE, moatBedCol, 0.95f, 0.0f, false, true, false, false);
    addFloor( 35.0f,  40.5f,  24.0f,  32.5f, -0.015f, TEX_EMISSIVE_GLASS, {0.4f,0.55f,0.8f}, 0.05f, 0.0f, true, true, false, false);

    // Moat Bridges (walkable + visual mesh!)
    bridges.push_back({ -12.0f, -6.0f, 32.0f, 39.2f });
    bridges.push_back({ -52.0f, -45.3f, -27.0f, -21.0f });
    props.push_back({ PropType::MoatBridge, {-9.0f, 0.0f, 35.6f}, 0.0f, {1.0f, 1.0f, 1.0f}, false, 0.0f });
    props.push_back({ PropType::MoatBridge, {-48.6f, 0.0f, -24.0f}, glm::half_pi<float>(), {1.0f, 1.0f, 0.95f}, false, 0.0f });

    // Exterior Forecastle, Stajnie & SW Bailey
    addFloor(-45.5f,  -20.0f,  21.0f,  32.0f, 0.0f, TEX_WOOD_PLANKS, woodCol, 1.25f); // Stajnie + West Bailey
    addFloor(-45.5f,  -38.0f,  21.0f,  32.0f, 0.0f, TEX_GRAVEYARD_DIRT, dirtCol, 0.95f); // SW lawn
    addFloor(-20.0f,   4.0f,  14.0f,  32.0f, 0.0f, TEX_FLAGSTONE,   stoneCol, 0.92f); // Forecastle
    addFloor(-45.5f, -12.0f,  14.0f,  21.0f, 0.0f, TEX_GRAVEYARD_DIRT, dirtCol, 0.95f); // SW path
    addFloor(-12.0f,   4.0f,  14.0f,  21.0f, 0.0f, TEX_FLAGSTONE,   stoneCol, 0.92f); // Forecastle north apron
    addFloor(  4.0f,  10.0f,  16.0f,  24.0f, 0.0f, TEX_FLAGSTONE,   stoneCol, 0.92f); // Gatehouse corridor
    addFloor(  4.0f,  10.0f,  10.0f,  16.0f, 0.0f, TEX_GRAVEYARD_DIRT, grassCol, 0.95f); // Side courtyard border
    addFloor(  4.0f,   8.0f,  24.0f,  32.0f, 0.0f, TEX_GRAVEYARD_DIRT, grassCol, 0.95f); // South courtyard edge

    // Dziedziniec & South Wing
    addFloor( 10.0f,  28.0f,  10.0f,  24.0f, 0.0f, TEX_FLAGSTONE, stoneCol, 0.92f);
    addFloor(  8.0f,  35.0f,  24.0f,  32.0f, 0.0f, TEX_FLAGSTONE, {0.82f, 0.80f, 0.84f}, 0.92f);

    // Wielka Sala, Portrait Alcove, Banqueting Hall & Tower Vestibule
    addFloor(-12.0f,   4.0f,  -2.0f,  14.0f, 0.0f, TEX_MARBLE,    {0.92f, 0.90f, 0.95f}, 0.72f);
    addFloor( -5.3f,  -2.7f,  -2.0f,  14.0f, 0.008f, TEX_FABRIC,  carpetCol, 1.15f); // Royal N-S carpet
    addFloor(-12.0f,   4.0f,   3.7f,   6.3f, 0.008f, TEX_FABRIC,  carpetCol, 1.15f); // Royal E-W carpet
    addFloor(-12.0f,   4.0f,  -8.0f,  -2.0f, 0.0f, TEX_MARBLE,    {0.85f, 0.84f, 0.88f}, 0.75f);
    addFloor(  4.0f,  18.0f,  -2.0f,  10.0f, 0.0f, TEX_FLAGSTONE, {0.90f, 0.86f, 0.82f}, 0.90f);
    addFloor(  6.0f,  16.0f,   2.8f,   5.2f, 0.008f, TEX_FABRIC,  carpetCol, 1.15f);
    addFloor( 18.0f,  25.0f,  -5.6f,  10.0f, 0.0f, TEX_FLAGSTONE, stoneCol, 0.92f);

    // West Wing / Dungeons & Krypta Rodzinna
    addFloor(-22.0f, -12.0f,   4.0f,  14.0f, 0.0f, TEX_CRYPT_STONE, cryptCol, 0.95f); // Guardroom
    addFloor(-36.0f, -22.0f,   4.0f,  14.0f, 0.0f, TEX_CRYPT_STONE, cryptCol, 0.95f); // Torture Chamber
    // Deep Cellblock with Abyss Chasm
    addFloor(-36.0f, -22.0f,   1.5f,   4.0f, 0.0f, TEX_CRYPT_STONE, cryptCol, 0.95f);
    addFloor(-36.0f, -22.0f,  -2.0f,   1.5f, 0.0f, TEX_CRYPT_STONE, cryptCol, 0.95f, 0.0f, false, false, true, false);
    addFloor(-36.0f, -22.0f,  -6.0f,  -2.0f, 0.0f, TEX_CRYPT_STONE, cryptCol, 0.95f);
    // Chasm Corridor with Abyss Chasm
    addFloor(-22.0f, -12.0f,   1.0f,   4.0f, 0.0f, TEX_CRYPT_STONE, cryptCol, 0.95f);
    addFloor(-22.0f, -12.0f,  -2.5f,   1.0f, 0.0f, TEX_CRYPT_STONE, cryptCol, 0.95f, 0.0f, false, false, true, false);
    addFloor(-22.0f, -12.0f,  -6.0f,  -2.5f, 0.0f, TEX_CRYPT_STONE, cryptCol, 0.95f);
    // Krypta Rodzinna
    addFloor(-36.0f, -12.0f, -16.0f,  -6.0f, 0.0f, TEX_CRYPT_STONE, cryptCol, 0.92f);

    // East Wing, Sanctuary, Prosektorium & East Path
        // Terraces around Wieza Piorunow & Lightning Bridge
    addFloor( 10.0f,  16.0f, -34.0f, -13.2f, -0.02f, TEX_GRAVEYARD_DIRT, grassCol, 0.95f);
    addFloor( 16.0f,  37.0f, -16.0f,  -9.0f, -0.02f, TEX_GRAVEYARD_DIRT, grassCol, 0.95f);
    addFloor(  7.5f,  18.0f,  -8.8f,  -2.0f, -0.02f, TEX_GRAVEYARD_DIRT, grassCol, 0.95f);
    addFloor(  7.5f,  10.2f, -18.0f, -13.2f, -0.02f, TEX_GRAVEYARD_DIRT, grassCol, 0.95f);
    addFloor( 25.0f,  37.0f,   0.0f,  10.0f, 0.0f, TEX_WOOD_PLANKS, woodCol, 1.25f); // Grand Library
    addFloor( 25.0f,  37.0f, -10.0f,   0.0f, 0.0f, TEX_MARBLE, {0.65f, 0.80f, 0.72f}, 0.82f); // Apothecary
    addFloor( 37.0f,  48.0f,   0.0f,  12.0f, 0.0f, TEX_MARBLE, {0.82f, 0.88f, 0.86f}, 0.75f); // Prosektorium
    addFloor( 28.0f,  48.0f,  12.0f,  24.0f, 0.0f, TEX_MARBLE, marbleCol, 0.70f); // East Sanctuary Cloister
    addFloor( 28.0f,  37.0f,  10.0f,  12.0f, 0.0f, TEX_MARBLE, marbleCol, 0.70f);
    addFloor( 37.0f,  48.0f, -16.0f,   0.0f, 0.0f, TEX_GRAVEYARD_DIRT, grassCol, 0.95f); // Side yard
    addFloor( 48.0f,  54.0f, -16.0f,  24.0f, 0.0f, TEX_FLAGSTONE, stoneCol, 0.92f); // East Path

    // West Outer Bailey, Sexton's Shed, Belfry & North Path
    addFloor(-45.5f, -36.0f, -16.0f,  14.0f, 0.0f, TEX_GRAVEYARD_DIRT, dirtCol, 0.95f); // West Outer Bailey + Sanctuary
    addFloor(-45.5f, -24.0f, -34.0f, -16.0f, 0.0f, TEX_GRAVEYARD_DIRT, dirtCol, 0.95f); // NW Bailey
    addFloor(-40.0f, -28.0f, -32.0f, -22.0f, 0.02f, TEX_WOOD_PLANKS, woodCol, 1.25f); // Sexton's Shed floor
    addFloor(-24.0f, -12.0f, -34.0f, -16.0f, 0.0f, TEX_FLAGSTONE, stoneCol, 0.92f); // Ossuary Belfry
    addFloor(-45.5f,  16.0f, -42.0f, -34.0f, 0.0f, TEX_GRAVEYARD_DIRT, dirtCol, 0.95f); // Na Tylach Obejscia

    // Cmentarz (North-East Graveyard)
    addFloor( 16.0f,  53.0f, -42.0f, -16.0f, 0.0f, TEX_GRAVEYARD_DIRT, dirtCol, 0.95f);
    addFloor( 31.0f,  35.0f, -40.0f, -16.0f, 0.01f, TEX_FLAGSTONE, stoneCol, 0.92f); // Central cemetery walk
    addFloor( 16.0f,  51.0f, -30.5f, -27.5f, 0.01f, TEX_FLAGSTONE, stoneCol, 0.92f); // Cross cemetery walk

    // Tower Lab & Dynamo Annex
    addFloor(-12.0f,   7.5f, -18.0f,  -8.0f, 0.0f, TEX_MARBLE, {0.78f, 0.80f, 0.88f}, 0.78f);
    addFloor(-12.0f,  10.0f, -36.0f, -18.0f, 0.0f, TEX_MARBLE, {0.82f, 0.84f, 0.94f}, 0.68f);

    // Elevated Lightning Bridge & Chasm & Stairs
    addFloor( 13.4f,  15.2f, -13.2f,  -8.8f,  1.92f, TEX_FLAGSTONE, stoneCol, 0.90f); // Bridge East lip
    addFloor( 11.5f,  13.4f, -13.2f,  -8.8f, -1.20f, TEX_CRYPT_STONE, {0.03f,0.03f,0.05f}, 1.0f, 0.0f, false, false, true, false); // Abyss below bridge gap
    addFloor( 10.2f,  11.5f, -13.2f,  -8.8f,  1.92f, TEX_FLAGSTONE, stoneCol, 0.90f); // Bridge West lip
    props.push_back({ PropType::Stairs, {10.2f, 0.0f, -11.0f}, 0.0f, {1.0f, 1.0f, 1.0f}, false, 0.0f });

    // =========================================================================
    // 3. WALLS, TOWERS & DOORS
    // =========================================================================
    const glm::vec3 brickTint(0.90f, 0.88f, 0.92f);
    const glm::vec3 cryptWallTint(0.76f, 0.84f, 0.82f);

    // Outer West Perimeter Wall (along West Moat)
    addWallLine(false, -45.5f, -34.0f, 32.0f, TEX_GOTHIC_BRICK, brickTint, false, false, true, false,
        { {-24.0f, DoorState::Open, KeyColor::None} });

    // Outer South Perimeter Curtain Wall (always cutaway along moat so player is always visible)
    addWallLine(true, 32.0f, -45.5f, 35.0f, TEX_GOTHIC_BRICK, brickTint, true, false, false, false,
        { {-9.0f, DoorState::Open, KeyColor::None, true, false} });

    // Stajnie (Stables)
    addWallLine(false, -38.0f, 21.0f, 32.0f, TEX_WOOD_PLANKS, {0.82f, 0.72f, 0.62f});
    addWallLine(true,  21.0f, -38.0f, -20.0f, TEX_WOOD_PLANKS, {0.82f, 0.72f, 0.62f}, false, false, false, false,
        { {-29.0f, DoorState::Open, KeyColor::None} });
    addWallLine(false, -20.0f, 21.0f, 32.0f, TEX_WOOD_PLANKS, {0.82f, 0.72f, 0.62f}, false, false, false, false,
        { {26.5f, DoorState::Open, KeyColor::None} });

    // Gatehouse Corridor (Forecastle <-> Dziedziniec) & South Wing
    addWallLine(false,  4.0f, 14.0f, 32.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {20.0f, DoorState::Open, KeyColor::None} });
    addWallLine(false, 10.0f, 10.0f, 24.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {20.0f, DoorState::Open, KeyColor::None} });
    addWallLine(true,  16.0f,  4.0f, 10.0f, TEX_GOTHIC_BRICK, brickTint);
    addWallLine(true,  24.0f,  8.0f, 35.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {17.0f, DoorState::Open, KeyColor::None} });
    addWallLine(false,  8.0f, 24.0f, 32.0f, TEX_GOTHIC_BRICK, brickTint);
    addWallLine(false, 22.0f, 24.0f, 32.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {28.0f, DoorState::Open, KeyColor::None} });
    addWallLine(false, 35.0f, 24.0f, 32.0f, TEX_GOTHIC_BRICK, brickTint, true, false);

    // Wielka Sala & Portrait Alcove
    addWallLine(true,  14.0f, -12.0f, 4.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {-4.0f, DoorState::Open, KeyColor::None} });
    addWallLine(true,  -2.0f, -12.0f, 4.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {-4.0f, DoorState::Open, KeyColor::None} });
    addWallLine(true,  -8.0f, -12.0f, 4.0f, TEX_GOTHIC_BRICK, brickTint); // Portrait alcove north wall
    addWallLine(false, -12.0f, -8.0f, 14.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {8.5f, DoorState::Locked, KeyColor::Amber} });
    addWallLine(false,  4.0f, -8.0f, 14.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {5.0f, DoorState::Open, KeyColor::None} });

    // Banqueting Hall & Tower Vestibule
    addWallLine(true,  10.0f,  4.0f, 25.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {13.0f, DoorState::Open, KeyColor::None}, {21.5f, DoorState::Open, KeyColor::None} });
    addWallLine(true,  -2.0f,  4.0f, 18.0f, TEX_GOTHIC_BRICK, brickTint);
    addWallLine(false, 18.0f, -5.6f, 10.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {4.0f, DoorState::Open, KeyColor::None} });
    addWallLine(true,  -5.6f, 18.0f, 25.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {20.0f, DoorState::Locked, KeyColor::Amethyst} });
    addWallLine(false, 25.0f, -5.6f, 10.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {4.5f, DoorState::Open, KeyColor::None} });

    // West Wing / Dungeons & Krypta Rodzinna
    addWallLine(true,  14.0f, -36.0f, -12.0f, TEX_CRYPT_STONE, cryptWallTint);
    addWallLine(false, -22.0f, -6.0f,  14.0f, TEX_CRYPT_STONE, cryptWallTint, false, false, false, false,
        { {9.0f, DoorState::Open, KeyColor::None} });
    addWallLine(true,   4.0f, -36.0f, -12.0f, TEX_CRYPT_STONE, cryptWallTint, false, false, false, false,
        { {-29.0f, DoorState::Locked, KeyColor::Sapphire}, {-17.0f, DoorState::Open, KeyColor::None} });
    addWallLine(false, -36.0f, -16.0f, 14.0f, TEX_CRYPT_STONE, cryptWallTint, false, false, false, false,
        { {-11.0f, DoorState::Cracked, KeyColor::None} });
    addWallLine(true,  -6.0f, -36.0f, -12.0f, TEX_CRYPT_STONE, cryptWallTint, false, false, false, false,
        { {-17.0f, DoorState::Locked, KeyColor::Iron} });
    addWallLine(false, -12.0f, -16.0f, -6.0f, TEX_CRYPT_STONE, cryptWallTint);
    addWallLine(true, -16.0f, -36.0f, -12.0f, TEX_CRYPT_STONE, cryptWallTint);

    // East Wing, Apothecary, Prosektorium & East Sanctuary
    addWallLine(true,  10.0f, 25.0f, 37.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {32.0f, DoorState::Open, KeyColor::None} });
    addWallLine(true,   0.0f, 26.0f, 48.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {31.5f, DoorState::Locked, KeyColor::Emerald} });
    addWallLine(false, 26.5f, -9.0f,  0.0f, TEX_GOTHIC_BRICK, brickTint);
    addWallLine(true,  -9.0f, 26.5f, 37.0f, TEX_GOTHIC_BRICK, brickTint);
    addWallLine(false, 37.0f, -9.0f, 10.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {5.0f, DoorState::Cracked, KeyColor::None} });
    addWallLine(true,  12.0f, 37.0f, 48.0f, TEX_GOTHIC_BRICK, brickTint);
    addWallLine(false, 48.0f,  0.0f, 24.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {17.0f, DoorState::Open, KeyColor::None} });
    addWallLine(false, 28.0f, 10.0f, 24.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {17.0f, DoorState::Open, KeyColor::None} });
    addWallLine(true,  24.0f, 28.0f, 48.0f, TEX_GOTHIC_BRICK, brickTint, true, false);
    addWallLine(false, 54.0f, -16.0f, 24.0f, TEX_GOTHIC_BRICK, brickTint, true, false, true, false);

    // Sexton's Shed & Ossuary Belfry
    addWallLine(true, -32.0f, -40.0f, -28.0f, TEX_WOOD_PLANKS, {0.80f, 0.70f, 0.60f});
    addWallLine(false,-40.0f, -32.0f, -22.0f, TEX_WOOD_PLANKS, {0.80f, 0.70f, 0.60f});
    addWallLine(false,-28.0f, -32.0f, -22.0f, TEX_WOOD_PLANKS, {0.80f, 0.70f, 0.60f});
    addWallLine(true, -22.0f, -40.0f, -28.0f, TEX_WOOD_PLANKS, {0.80f, 0.70f, 0.60f}, false, false, false, false,
        { {-34.0f, DoorState::Open, KeyColor::None} });

    addWallLine(true, -34.0f, -24.0f, -12.0f, TEX_GOTHIC_BRICK, brickTint);
    addWallLine(true, -18.0f, -24.0f, -12.0f, TEX_GOTHIC_BRICK, brickTint);
    addWallLine(false,-24.0f, -34.0f, -18.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {-26.0f, DoorState::Open, KeyColor::None} });

    // Dynamo Annex & Laboratorium Glowne
    addWallLine(true,  -8.0f, -12.0f,  7.5f, TEX_GOTHIC_BRICK, brickTint);
    addWallLine(false, -12.0f, -36.0f, -8.0f, TEX_GOTHIC_BRICK, brickTint);
    addWallLine(false,  7.5f, -18.0f, -8.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {-11.0f, DoorState::Open, KeyColor::None} });
    addWallLine(true, -18.0f, -12.0f, 10.0f, TEX_GOTHIC_BRICK, brickTint, false, false, false, false,
        { {-1.0f, DoorState::Locked, KeyColor::Gold} });
    addWallLine(true, -36.0f, -12.0f, 10.0f, TEX_GOTHIC_BRICK, brickTint, false, true);
    addWallLine(false, 10.0f, -36.0f, -18.0f, TEX_GOTHIC_BRICK, brickTint);

    // Graveyard Iron Fence Perimeter (Cmentarz)
    addWallLine(true, -42.0f, 16.0f, 53.0f, TEX_WROUGHT_IRON, {0.6f,0.62f,0.68f}, false, true, false, true);
    addWallLine(false, 53.0f, -42.0f, -16.0f, TEX_WROUGHT_IRON, {0.6f,0.62f,0.68f}, true, false, false, true);
    addWallLine(false, 16.0f, -42.0f, -16.0f, TEX_WROUGHT_IRON, {0.6f,0.62f,0.68f}, false, false, false, true,
        { {-38.5f, DoorState::Open, KeyColor::None} });
    addWallLine(true, -16.0f, 16.0f, 53.0f, TEX_WROUGHT_IRON, {0.6f,0.62f,0.68f}, true, false, false, true,
        { {50.5f, DoorState::Open, KeyColor::None, true, false} });

    // =========================================================================
    // 4. LANDMARK ARCHITECTURAL PROPS, TOWERS, FOUNTAIN, MAUSOLEUMS & COILS
    // =========================================================================
    // Watchtowers (matching mapabride corners & gatehouse!)
    auto addTower = [&](glm::vec3 p, bool alwaysCut) {
        PropInstance wt{};
        wt.type = PropType::Watchtower; wt.pos = p; wt.scale = {1,1,1};
        wt.collides = true; wt.radius = 1.85f; wt.alwaysCutaway = alwaysCut;
        props.push_back(wt);
    };
    addTower({-45.5f, 0,  32.0f}, true);
    addTower({-11.8f, 0,  32.0f}, true);
    addTower({ -6.2f, 0,  32.0f}, true);
    addTower({  8.0f, 0,  32.0f}, true);
    addTower({ 22.0f, 0,  32.0f}, true);
    addTower({ 35.0f, 0,  32.0f}, true);
    addTower({ 35.0f, 0,  24.0f}, true);
    addTower({-12.0f, 0,  14.0f}, true);
    addTower({  4.0f, 0,  14.0f}, true);
    addTower({-24.0f, 0, -34.0f}, false);
    addTower({-12.0f, 0, -36.0f}, false);
    addTower({ 10.0f, 0, -36.0f}, false);
    addTower({ 37.0f, 0, -9.0f}, false);

    // Dziedziniec Central Fountain
    props.push_back({ PropType::Fountain, {19.0f, 0.0f, 17.0f}, 0.0f, {1.15f, 1.15f, 1.15f}, true, 1.95f });
    props.push_back({ PropType::Puddle,   {19.0f, 0.24f, 17.0f}, 0.0f, {3.1f, 1.0f, 3.1f}, false, 0.0f });
    addBrazier({12.5f, 0.0f, 13.0f}, 0.95f);
    addBrazier({25.5f, 0.0f, 21.0f}, 0.95f);

    // Forecastle & Stajnie Details
    addBrazier({ -6.5f, 0.0f, 16.0f}, 1.05f);
    addBrazier({ -1.5f, 0.0f, 16.0f}, 1.05f);
    addBrazier({-14.5f, 0.0f, 28.0f}, 0.95f);
    props.push_back({ PropType::Puddle, {-10.0f, 0.012f, 22.0f}, 0.2f, {3.6f, 1.0f, 2.4f}, false, 0.0f });
    props.push_back({ PropType::Puddle, { -1.5f, 0.012f, 26.0f}, -0.3f, {2.8f, 1.0f, 1.9f}, false, 0.0f });
    props.push_back({ PropType::Crate, {-35.5f, 0.0f, 23.0f}, 0.2f, {1.05f, 1.05f, 1.05f}, true, 0.55f });
    props.push_back({ PropType::Crate, {-34.0f, 0.0f, 23.5f}, -0.1f, {0.95f, 0.95f, 0.95f}, true, 0.52f });
    props.push_back({ PropType::Crate, {-23.0f, 0.0f, 29.0f}, 0.35f, {1.0f, 1.0f, 1.0f}, true, 0.52f });
    addTorch({-33.0f, 2.0f, 21.35f}, 0.0f);
    addTorch({-24.0f, 2.0f, 21.35f}, 0.0f);

    // Wielka Sala Pillars & Candelabras
    for (float pz : { 1.5f, 6.0f, 10.5f }) {
        props.push_back({ PropType::Pillar, {-9.0f, 0.0f, pz}, 0.0f, {1.0f, 1.0f, 1.0f}, true, 0.48f });
        props.push_back({ PropType::Pillar, { 1.0f, 0.0f, pz}, 0.0f, {1.0f, 1.0f, 1.0f}, true, 0.48f });
    }
    addCandelabra({-7.2f, 0.0f,  1.0f});
    addCandelabra({-0.8f, 0.0f,  1.0f});
    addCandelabra({-7.2f, 0.0f, -6.2f});
    addCandelabra({-0.8f, 0.0f, -6.2f});
    addTorch({-8.5f, 2.0f, -1.65f}, 0.0f);
    addTorch({ 0.5f, 2.0f, -1.65f}, 0.0f);

    // Banqueting Hall Tables & Torches
    props.push_back({ PropType::BanquetTable, {11.0f, 0.0f, 2.0f}, 0.0f, {1.1f, 1.0f, 1.0f}, true, 0.95f });
    props.push_back({ PropType::BanquetTable, {11.0f, 0.0f, 6.2f}, 0.0f, {1.1f, 1.0f, 1.0f}, true, 0.95f });
    addCandelabra({ 7.5f, 0.0f, -0.5f});
    addCandelabra({14.5f, 0.0f, -0.5f});
    addTorch({11.0f, 2.0f, -1.65f}, 0.0f);

    // West Dungeons & Krypta Rodzinna
    props.push_back({ PropType::PrisonCell, {-17.0f, 0.0f, 11.4f}, 0.0f, {0.95f, 1.0f, 0.95f}, true, 1.15f });
    prisoners.push_back({ true, {-17.0f, 0.0f, 10.7f}, false, ItemType::Elixir, "Ruby Key lies in Torture Chamber! Sapphire Key is in the East Library!" });
    props.push_back({ PropType::ChainHang, {-27.0f, 0.0f, 5.2f}, 0.0f, {1,1,1}, false, 0.0f });
    props.push_back({ PropType::ChainHang, {-32.0f, 0.0f, 5.2f}, 0.0f, {1,1,1}, false, 0.0f });
    props.push_back({ PropType::SkullPile, {-34.2f, 0.0f, 12.2f}, 0.4f, {1,1,1}, false, 0.0f });
    addDitch({-29.0f, 0.0f, 9.0f}, 0.0f, {1.1f, 1.0f, 1.1f});
    addTorch({-26.0f, 1.9f, 4.35f}, 0.0f, {0.28f, 0.72f, 0.62f}, 2.4f);

    // Crumbling Pillars over Abyss Chasms!
    props.push_back({ PropType::CrumblePillar, {-29.0f, 0.0f, -0.25f}, 0.0f, {1,1,1}, false, 0.92f });
    props.push_back({ PropType::CrumblePillar, {-17.0f, 0.0f,  0.15f}, 0.0f, {1,1,1}, false, 0.92f });
    props.push_back({ PropType::CrumblePillar, {-17.0f, 0.0f, -1.65f}, 0.0f, {1,1,1}, false, 0.92f });
    props.push_back({ PropType::CrumblePillar, { 12.45f, 1.92f, -11.0f}, 0.0f, {1,1,1}, false, 0.92f });

    // Krypta Rodzinna Sarcophagi & Prisoner #2
    props.push_back({ PropType::Sarcophagus, {-28.0f, 0.0f, -13.5f}, glm::half_pi<float>(), {0.88f, 0.85f, 0.95f}, true, 0.88f });
    props.push_back({ PropType::Sarcophagus, {-21.0f, 0.0f, -13.5f}, glm::half_pi<float>(), {0.88f, 0.85f, 0.95f}, true, 0.88f });
    props.push_back({ PropType::PrisonCell, {-14.5f, 0.0f, -13.5f}, 0.0f, {0.95f, 1.0f, 0.95f}, true, 1.15f });
    prisoners.push_back({ true, {-14.5f, 0.0f, -14.2f}, false, ItemType::Elixir, "Amethyst Key unlocks Wieza Piorunow! Smash the west crypt wall for the Belfry!" });
    addTorch({-31.0f, 1.9f, -15.65f}, 0.0f, {0.28f, 0.72f, 0.62f}, 2.4f);
    addTorch({-19.0f, 1.9f, -15.65f}, 0.0f, {0.28f, 0.72f, 0.62f}, 2.4f);

    // East Wing Library, Apothecary & Prosektorium
    props.push_back({ PropType::Bookshelf, {27.5f, 0.0f, 1.2f}, 0.0f, {1.1f, 1.1f, 1.1f}, true, 0.65f });
    props.push_back({ PropType::Bookshelf, {33.5f, 0.0f, 1.2f}, 0.0f, {1.1f, 1.1f, 1.1f}, true, 0.65f });
    props.push_back({ PropType::Bookshelf, {29.5f, 0.0f, -7.8f}, 0.0f, {1.0f, 1.0f, 1.0f}, true, 0.65f });
    props.push_back({ PropType::OperatingSlab, {43.0f, 0.0f, 6.0f}, glm::half_pi<float>(), {0.92f, 0.92f, 0.92f}, true, 1.05f });
    addCandelabra({30.5f, 0.0f, 5.2f});
    addCandelabra({40.5f, 0.0f, 2.2f});
    addCandelabra({32.0f, 0.0f, -3.5f});

    // South Wing Prisoner #3
    props.push_back({ PropType::PrisonCell, {13.5f, 0.0f, 29.8f}, 0.0f, {0.95f, 1.0f, 0.95f}, true, 1.15f });
    prisoners.push_back({ true, {13.5f, 0.0f, 29.1f}, false, ItemType::Elixir, "In Laboratorium Glowne: install 5 organs, insert Fuse, tune Coils to II - III - I!" });
    addTorch({13.5f, 2.0f, 24.35f}, 0.0f);
    addTorch({28.5f, 2.0f, 24.35f}, 0.0f);

    // 3 Sanctuary Cloisters
    addSanctuary({-40.5f, 0.0f, -11.0f});
    addSanctuary({ 34.0f, 0.0f,  17.0f});
    addSanctuary({-18.0f, 0.0f, -38.5f});

    // Cmentarz Mausoleums, Dead Trees, Puddles, Crosses & Diggable Graves!
    props.push_back({ PropType::Mausoleum, {24.0f, 0.0f, -36.5f}, 0.0f, {1.15f, 1.15f, 1.15f}, true, 1.65f });
    props.push_back({ PropType::Mausoleum, {44.0f, 0.0f, -36.5f}, 0.0f, {1.15f, 1.15f, 1.15f}, true, 1.65f });
    props.push_back({ PropType::DeadTree,  {19.5f, 0.0f, -21.0f}, 0.3f, {1.15f, 1.15f, 1.15f}, true, 0.55f });
    props.push_back({ PropType::DeadTree,  {48.0f, 0.0f, -22.0f}, -0.8f, {1.1f, 1.1f, 1.1f}, true, 0.55f });
    props.push_back({ PropType::DeadTree,  {-42.0f, 0.0f, -3.0f}, 0.5f, {1.05f, 1.05f, 1.05f}, true, 0.50f });
    props.push_back({ PropType::DeadTree,  {-20.0f, 0.0f, -39.5f}, -0.3f, {1.0f, 1.0f, 1.0f}, true, 0.50f });
    props.push_back({ PropType::CrossBroken, {39.0f, 0.0f, -20.0f}, 0.25f, {1.1f, 1.1f, 1.1f}, true, 0.38f });
    props.push_back({ PropType::Puddle, {33.0f, 0.014f, -29.0f}, 0.1f, {3.0f, 1.0f, 2.0f}, false, 0.0f });
    addBrazier({30.0f, 0.0f, -20.0f}, 0.95f);
    addBrazier({45.0f, 0.0f, -28.0f}, 0.95f);

    addGrave({22.0f, 0.0f, -24.0f}, true,  ItemType::KeyIron);
    addGrave({38.5f, 0.0f, -25.0f}, true,  ItemType::OrganKidneys);
    addGrave({28.0f, 0.0f, -33.0f}, true,  ItemType::Elixir);
    addGrave({46.5f, 0.0f, -31.0f}, false, ItemType::None);
    addGrave({21.0f, 0.0f, -31.5f}, false, ItemType::None);
    addGrave({39.0f, 0.0f, -33.5f}, false, ItemType::None);
    addGrave({27.5f, 0.0f, -22.5f}, false, ItemType::None);
    addGrave({45.0f, 0.0f, -20.5f}, false, ItemType::None);
    addDitch({33.0f, 0.0f, -22.0f}, glm::half_pi<float>(), {1.1f, 1.0f, 1.0f});

    // Obejście & Old Sexton's Shed
    props.push_back({ PropType::Crate, {-38.0f, 0.0f, -30.0f}, 0.2f, {1.0f, 1.0f, 1.0f}, true, 0.55f });
    props.push_back({ PropType::Crate, {-30.0f, 0.0f, -30.0f}, -0.3f, {1.0f, 1.0f, 1.0f}, true, 0.55f });
    addBrazier({-34.0f, 0.0f, -20.0f}, 0.90f);
    addBrazier({-21.0f, 0.0f, -20.5f}, 0.95f);

    // Wieza Piorunow Torch lights
    addTorch({17.0f, 2.3f, -14.2f}, 0.75f);
    addTorch({23.0f, 2.3f, -14.2f}, -0.75f);

    // Dynamo Annex & Laboratorium Glowne Coils, Slab & Console
    props.push_back({ PropType::TeslaCoil, {-7.5f, 0.0f, -13.0f}, 0.0f, {0.85f,0.85f,0.85f}, true, 0.68f });
    props.push_back({ PropType::TeslaCoil, { 3.5f, 0.0f, -13.0f}, 0.0f, {0.85f,0.85f,0.85f}, true, 0.68f });
    lights.push_back({ {-7.5f, 2.5f, -13.0f}, {0.62f, 0.45f, 1.0f}, 5.2f, 11.0f, 3.8f });
    lights.push_back({ { 3.5f, 2.5f, -13.0f}, {0.50f, 0.72f, 1.0f}, 5.2f, 11.0f, 3.4f });

    props.push_back({ PropType::OperatingSlab, slabPos, 0.0f, {1.0f, 1.0f, 1.0f}, true, 1.15f });
    props.push_back({ PropType::SwitchConsole, switchPos, 0.5f, {1.0f, 1.0f, 1.0f}, true, 0.72f });
    PropInstance c0{ PropType::TeslaCoil, {-7.5f, 0.0f, -32.5f}, 0.0f, {1.12f, 1.12f, 1.12f}, true, 0.72f }; c0.dialIndex = 0;
    PropInstance c1{ PropType::TeslaCoil, { 6.5f, 0.0f, -32.5f}, 0.0f, {1.12f, 1.12f, 1.12f}, true, 0.72f }; c1.dialIndex = 1;
    PropInstance c2{ PropType::TeslaCoil, { 6.5f, 0.0f, -22.0f}, 0.0f, {0.98f, 0.98f, 0.98f}, true, 0.68f }; c2.dialIndex = 2;
    PropInstance cG{ PropType::TeslaCoil, {-7.5f, 0.0f, -20.5f}, 0.0f, {0.95f, 0.95f, 0.95f}, true, 0.68f };
    props.push_back(c0); props.push_back(c1); props.push_back(c2); props.push_back(cG);
    props.push_back({ PropType::Puddle, {-1.0f, 0.012f, -23.0f}, 0.0f, {3.6f, 1.0f, 2.0f}, false, 0.0f });
    props.push_back({ PropType::Moonbeam, {-1.0f, 0.0f, -29.0f}, 0.0f, {1.25f, 1.0f, 1.0f}, false, 0.0f });
    lights.push_back({ {-7.5f, 3.2f, -32.5f}, {0.62f, 0.42f, 1.0f}, 6.2f, 12.0f, 5.0f });
    lights.push_back({ { 6.5f, 3.2f, -32.5f}, {0.45f, 0.72f, 1.0f}, 6.2f, 12.0f, 4.6f });
    lights.push_back({ {-1.0f, 3.0f, -29.0f}, {0.75f, 0.88f, 1.0f}, 4.5f, 10.5f, 0.8f });

    // Ambient Wall/Floor Moss
    props.push_back({ PropType::FloorMoss, {-15.0f, 0.0f, 28.0f}, 0.2f, {1.1f,1,1.1f}, false, 0.0f });
    props.push_back({ PropType::FloorMoss, { 14.0f, 0.0f, 13.0f}, 0.7f, {1.0f,1,1.0f}, false, 0.0f });
    props.push_back({ PropType::FloorMoss, {-28.0f, 0.0f, 11.0f}, -0.4f, {1.1f,1,1.1f}, false, 0.0f });
    props.push_back({ PropType::FloorMoss, {-24.0f, 0.0f, -9.0f}, 0.3f, {1.1f,1,1.1f}, false, 0.0f });

    // =========================================================================
    // 5. TOOLS, KEYS, ORGANS & ELIXIRS
    // =========================================================================
    addPickup(ItemType::Lamp,        { -4.0f, 0.0f,  21.5f }); // Forecastle
    addPickup(ItemType::Spade,       {-27.0f, 0.0f,  26.0f }); // Stajnie
    addPickup(ItemType::Elixir,      {-33.0f, 0.0f,  27.0f }); // Stajnie
    addPickup(ItemType::Pickaxe,     {-34.0f, 0.0f, -27.5f }); // Old Sexton's Shed
    addPickup(ItemType::KeyAmber,    { 11.0f, 0.0f,   4.1f }); // Banqueting Hall
    addPickup(ItemType::KeyEmerald,  { 31.0f, 0.0f,  28.5f }); // South Wing Watchtower
    addPickup(ItemType::KeySapphire, { 33.0f, 0.0f,   6.0f }); // East Wing Library
    addPickup(ItemType::KeyRuby,     {-32.5f, 0.0f,   8.0f }); // Torture Chamber
    addPickup(ItemType::KeyAmethyst, {-28.0f, 0.0f, -10.5f }); // Krypta Rodzinna
    addPickup(ItemType::KeyGold,     {-17.0f, 0.0f, -23.0f }); // Ossuary Belfry
    addPickup(ItemType::Fuse,        { -2.0f, 0.0f, -13.0f }); // Dynamo Annex

    addPickup(ItemType::OrganLiver,  { 32.0f, 0.0f,  -5.0f }); // East Wing Apothecary
    addPickup(ItemType::OrganLungs,  { 44.5f, 0.0f,   8.5f }); // Prosektorium
    addPickup(ItemType::OrganHeart,  {-29.0f, 0.0f,  -4.2f }); // Deep Cellblock (beyond chasm!)
    addPickup(ItemType::OrganBrain,  {-17.0f, 0.0f, -29.5f }); // Ossuary Belfry
    // (OrganKidneys is dug from marked grave in Cmentarz!)

    addPickup(ItemType::Elixir,      { 34.0f, 0.0f,  20.0f }); // East Sanctuary
    addPickup(ItemType::Elixir,      {-40.5f, 0.0f,  -8.0f }); // West Sanctuary
    addPickup(ItemType::Elixir,      { 21.0f, 0.0f, -10.0f }); // Wieza Piorunow base

    // =========================================================================
    // 6. ENEMIES ACROSS THE SEAMLESS WORLD
    // =========================================================================
    auto addGhost = [&](glm::vec3 p, glm::vec3 off) {
        enemySpawns.push_back({ EnemyType::Ghost, p, p - off, p + off });
    };
    auto addSkel = [&](glm::vec3 a, glm::vec3 b) {
        enemySpawns.push_back({ EnemyType::Skeleton, 0.5f * (a + b), a, b });
    };
    auto addGhoul = [&](glm::vec3 p) {
        enemySpawns.push_back({ EnemyType::Ghoul, p, p, p });
    };

    // Graveyard & Outer Bailey
    addGhost({ 24.0f, 0.0f, -28.0f}, {3.5f, 0.0f, 0.0f});
    addGhost({ 42.0f, 0.0f, -28.0f}, {0.0f, 0.0f, 4.0f});
    addSkel( { 22.0f, 0.0f, -20.0f}, { 36.0f, 0.0f, -20.0f});
    addSkel( { 24.0f, 0.0f, -38.0f}, { 44.0f, 0.0f, -38.0f});
    addGhost({-41.0f, 0.0f,   5.0f}, {0.0f, 0.0f, 3.0f});
    addSkel( {-39.0f, 0.0f, -19.0f}, {-29.0f, 0.0f, -19.0f});

    // Main Castle & South Wing
    addSkel( { -8.0f, 0.0f,   4.0f}, {  0.0f, 0.0f,  4.0f}); // Wielka Sala
    addSkel( {  7.0f, 0.0f,   4.0f}, { 15.0f, 0.0f,  4.0f}); // Banqueting Hall
    addSkel( { 12.0f, 0.0f,  26.5f}, { 20.0f, 0.0f, 26.5f}); // South Wing
    addGhoul({ 29.0f, 0.0f,  28.0f});                        // Watchtower

    // East Wing & Prosektorium
    addGhost({ 31.0f, 0.0f,   6.0f}, {2.5f, 0.0f, 0.0f});    // Library
    addGhoul({ 32.0f, 0.0f,  -4.0f});                        // Apothecary
    addGhoul({ 43.0f, 0.0f,   8.0f});                        // Prosektorium

    // West Dungeons & Krypta
    addSkel( {-19.5f, 0.0f,   7.5f}, {-14.5f, 0.0f,  7.5f}); // Guardroom
    addGhoul({-30.0f, 0.0f,   9.5f});                        // Torture Chamber
    addSkel( {-33.0f, 0.0f,  -4.0f}, {-25.0f, 0.0f, -4.0f}); // Deep Cellblock
    addGhost({-25.0f, 0.0f, -10.5f}, {4.0f, 0.0f, 0.0f});    // Krypta Rodzinna

    // Belfry & North Path
    addSkel( {-21.0f, 0.0f, -26.0f}, {-15.0f, 0.0f, -26.0f});
    addGhost({-18.0f, 0.0f, -23.0f}, {0.0f, 0.0f, 2.5f});
    addGhoul({  0.0f, 0.0f, -39.0f});
}

} // namespace fk
