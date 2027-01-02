#pragma once

#include "GameTypes.h"
#include <vector>

namespace fk {

struct WorldBridgeRect {
    float minX, maxX, minZ, maxZ;
};

class WorldData {
public:
    std::vector<WorldZone> zones;
    std::vector<FloorRect> floors;
    std::vector<WallSegment> walls;
    std::vector<WorldDoor> doors;
    std::vector<PropInstance> props;
    std::vector<WorldPickup> pickups;
    std::vector<EnemySpawn> enemySpawns;
    std::vector<LightDef> lights;
    std::vector<PrisonerInfo> prisoners;
    std::vector<glm::vec3> sanctuaryPositions;
    std::vector<WorldBridgeRect> bridges;

    glm::vec3 playerStartPos{-8.5f, 0.0f, 24.5f};
    glm::vec3 towerCenter{20.0f, 0.0f, -11.0f};
    float towerRadius = 5.4f;
    glm::vec3 slabPos{-1.0f, 2.0f, -29.0f};
    glm::vec3 switchPos{-6.5f, 2.0f, -24.5f};

    void build();

    int findZoneAt(float x, float z) const;
    const WorldZone* getZone(int idx) const;
    WorldZone* getZoneMut(int idx);
    bool isIndoors(float x, float z) const;
    bool isOnBridge(float x, float z) const;
    float surfaceHeightAt(float x, float z) const;

private:
    struct DoorOpening {
        float coord;
        DoorState state;
        KeyColor lockColor;
        bool alwaysCutaway = false;
        bool neverCutaway = false;
    };

    void addZone(const char* name, ZoneType zt, RoomShape shape,
                 float minX, float maxX, float minZ, float maxZ,
                 bool outdoor, bool dark);
    void addFloor(float minX, float maxX, float minZ, float maxZ, float y,
                  uint32_t tex, glm::vec3 tint, float rough = 0.95f, float metal = 0.0f,
                  bool isWater = false, bool isMoat = false, bool isAbyss = false, bool walkable = true);
    void addWallLine(bool horiz, float fixedCoord, float startCoord, float endCoord,
                     uint32_t tex, glm::vec3 tint,
                     bool alwaysCut = false, bool neverCut = false,
                     bool fenceSpikes = false, bool ironFence = false,
                     const std::vector<DoorOpening>& openings = {},
                     float baseY = 0.0f, float height = WALL_HEIGHT);
    void addGrave(glm::vec3 pos, bool marked, ItemType loot);
    void addDitch(glm::vec3 pos, float yaw, glm::vec3 sc = {1.0f, 1.0f, 1.0f});
    void addPickup(ItemType item, glm::vec3 pos);
    void addBrazier(glm::vec3 pos, float scale = 1.0f, glm::vec3 col = {1.0f, 0.56f, 0.16f}, float inten = 5.4f);
    void addCandelabra(glm::vec3 pos, float scale = 1.0f);
    void addTorch(glm::vec3 pos, float yaw = 0.0f, glm::vec3 col = {1.0f, 0.54f, 0.16f}, float inten = 4.6f);
    void addSanctuary(glm::vec3 pos);
};

} // namespace fk
