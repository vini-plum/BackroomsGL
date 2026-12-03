#pragma once
// Procedural backrooms layout: grid maze, height field (slopes), collision, lamps.
#include <glm/glm.hpp>
#include <vector>
#include <cstdint>

struct LampInfo {
    glm::vec3 pos;       // position of the light source (just under the fixture)
    glm::vec3 color;
    float baseIntensity;
    int   mode;          // 0 = steady, 1 = flicker, 2 = dead
    float phase;
    int   axis;          // 0 = fixture runs along X, 1 = along Z
    int   ci, cj;
};

struct BoxProp {
    glm::vec3 center;
    glm::vec3 size;
    float yaw;
};

struct SignProp {
    glm::vec3 pos;       // panel center
    glm::vec3 normal;    // outward normal
    float w, h;
};

class Maze {
public:
    int   nx = 25, nz = 25;
    float cellSize = 4.0f;
    float ceilingY = 4.2f;
    float eyeHeight = 1.62f;

    std::vector<uint8_t> cells;   // 1 = walkable
    std::vector<float>   level;   // floor height per cell (absolute Y)
    std::vector<float>   vh;      // (nx+1)*(nz+1) height field of the floor mesh

    std::vector<LampInfo> lamps;
    std::vector<BoxProp>  crates;
    std::vector<SignProp> signs;

    glm::vec3 spawn{0.f};
    glm::vec3 entityPos{0.f};
    uint32_t  seed = 0;

    // statistics (also printed by --selftest, used in the report)
    int corridors = 0, junctions = 0, deadEnds = 0, loops = 0;
    float minFloor = 0.f, maxFloor = 0.f;
    int   openCells = 0;

    void generate(uint32_t seedValue);

    bool isOpen(int i, int j) const {
        if (i < 0 || j < 0 || i >= nx || j >= nz) return false;
        return cells[j * nx + i] != 0;
    }
    int  degree(int i, int j) const;
    int  indexAt(float x, float z) const;

    glm::vec3 cellCenter(int i, int j) const;
    float cellFloor(int i, int j) const { return level[j * nx + i]; }

    float floorAt(float x, float z) const;
    bool  blocked(float x, float z, float radius) const;
    bool  lineOfSight(const glm::vec3& a, const glm::vec3& b) const;

    // BFS over walkable cells, returns visit order (indices), -1 terminated
    std::vector<int> bfsOrder(int startIdx) const;

    // farthest dead end from a point (used to park the silhouette)
    int farthestDeadEnd(const glm::vec3& from) const;

    // longest walkable run from a cell along axis (0=x,1=z), sign gives direction
    int runLength(int ci, int cj, int axis, int dir) const;

    // city-block count of straight corridor segments (>= 2 cells long)
    int countCorridorRuns() const;
};
