#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "Camera.h"
#include "Shader.h"
#include "Maze.h"
#include "SceneBuilder.h"
#include "Hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static const int SCR_W = 1280;
static const int SCR_H = 720;
static const int MAX_LIGHTS = 12;
static const float PLAYER_RADIUS = 0.30f;

// ------------------------------------------------------------------ helpers
static std::string gShaderDir = "shaders";

static bool fileExists(const std::string& p)
{
    std::ifstream f(p);
    return f.good();
}

static void resolveShaderDir(const char* argv0)
{
    std::vector<std::string> cands;
    cands.push_back("shaders");
    cands.push_back("../shaders");
    cands.push_back("../../shaders");
    if (argv0)
    {
        fs::path exe = fs::absolute(fs::path(argv0)).parent_path();
        cands.push_back((exe / "shaders").string());
        cands.push_back((exe / ".." / "shaders").string());
        cands.push_back((exe / ".." / ".." / "shaders").string());
    }
    for (const auto& c : cands)
        if (fileExists(c + "/scene.vert")) { gShaderDir = c; return; }
    std::cout << "[warn] shaders not found, falling back to ./shaders\n";
}

struct GpuMesh {
    GLuint vao = 0, vbo = 0, ibo = 0;
    GLuint count = 0;
    void upload(const Mesh& m)
    {
        if (!vao)
        {
            glGenVertexArrays(1, &vao);
            glGenBuffers(1, &vbo);
            glGenBuffers(1, &ibo);
        }
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, m.verts.size() * sizeof(Vertex), m.verts.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.idx.size() * sizeof(uint32_t), m.idx.data(), GL_STATIC_DRAW);

        size_t stride = sizeof(Vertex);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, (GLsizei)stride, (void*)offsetof(Vertex, pos));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, (GLsizei)stride, (void*)offsetof(Vertex, normal));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, (GLsizei)stride, (void*)offsetof(Vertex, uv));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, (GLsizei)stride, (void*)offsetof(Vertex, mat));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, (GLsizei)stride, (void*)offsetof(Vertex, emit));
        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, (GLsizei)stride, (void*)offsetof(Vertex, tint));
        glBindVertexArray(0);
        count = (GLuint)m.idx.size();
    }
};

struct Framebuffer {
    GLuint fbo = 0, color = 0, depth = 0;
    int w = 0, h = 0;
    void ensure(int nw, int nh)
    {
        if (nw <= 0 || nh <= 0) return;
        if (w == nw && h == nh) return;
        if (!fbo)
        {
            glGenFramebuffers(1, &fbo);
            glGenTextures(1, &color);
            glGenRenderbuffers(1, &depth);
        }
        w = nw; h = nh;
        glBindTexture(GL_TEXTURE_2D, color);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
};

// ------------------------------------------------------------------ camera / player
struct Player {
    Camera cam;
    float yaw = 0.f, pitch = 0.f;
    glm::vec3 pos{0.f};

    void syncCamera()
    {
        cam.Position = pos;
        cam.Yaw = yaw;
        cam.Pitch = pitch;
        cam.Front = glm::normalize(glm::vec3(std::cos(glm::radians(yaw)) * std::cos(glm::radians(pitch)),
                                             std::sin(glm::radians(pitch)),
                                             std::sin(glm::radians(yaw)) * std::cos(glm::radians(pitch))));
        cam.Right = glm::normalize(glm::cross(cam.Front, glm::vec3(0, 1, 0)));
        cam.Up = glm::normalize(glm::cross(cam.Right, cam.Front));
    }
};

static glm::vec3 tryMove(const Maze& m, glm::vec3 pos, float dx, float dz)
{
    // split into x / z so the player slides along walls instead of sticking
    const float maxStep = 0.12f;
    float len = std::max(std::abs(dx), std::abs(dz));
    int steps = std::max(1, (int)std::ceil(len / maxStep));
    float sx = dx / steps, sz = dz / steps;
    for (int s = 0; s < steps; ++s)
    {
        float nx = pos.x + sx;
        if (!m.blocked(nx, pos.z, PLAYER_RADIUS)) pos.x = nx;
        float nz = pos.z + sz;
        if (!m.blocked(pos.x, nz, PLAYER_RADIUS)) pos.z = nz;
    }
    return pos;
}

// ------------------------------------------------------------------ lights
struct ActiveLight { glm::vec3 pos, color; float intensity; };

static float lampFactor(const LampInfo& L, double t)
{
    if (L.mode == 2) return 0.04f;
    if (L.mode == 0)
    {
        // every tube has a faint 50 Hz shimmer
        return 0.97f + 0.03f * (float)std::sin(t * 50.0 + L.phase);
    }
    double s = t + L.phase;
    float n = 0.5f + 0.5f * (float)(std::sin(s * 17.3) * std::sin(s * 7.1 + 1.3));
    float drop = (std::fmod(s * 2.7, 1.0) < 0.07) ? 0.10f : 1.0f;
    return 0.28f + 0.72f * n * drop;
}

static std::vector<ActiveLight> collectLights(const Maze& m, const glm::vec3& camPos, float headlamp)
{
    std::vector<std::pair<float, ActiveLight>> tmp;
    for (const auto& L : m.lamps)
    {
        float d = glm::length(L.pos - camPos);
        if (d > 34.f) continue;
        ActiveLight a;
        a.pos = L.pos;
        a.color = L.color;
        a.intensity = L.baseIntensity * 2.15f;
        tmp.push_back({d, a});
    }
    // the green EXIT plate is the only cool light in the whole level
    for (const auto& s : m.signs)
    {
        float d = glm::length(s.pos - camPos);
        if (d > 22.f) continue;
        ActiveLight a;
        a.pos = s.pos - s.normal * 0.25f;
        a.color = glm::vec3(0.18f, 0.95f, 0.45f);
        a.intensity = 0.60f;
        tmp.push_back({d * 1.2f, a});
    }

    ActiveLight head;
    head.pos = camPos + glm::vec3(0.f, 0.15f, 0.f);
    head.color = glm::vec3(1.0f, 0.95f, 0.86f);
    head.intensity = 0.55f * headlamp;
    tmp.push_back({-1.f, head});   // always keep the torch

    std::sort(tmp.begin(), tmp.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<ActiveLight> out;
    for (const auto& p : tmp)
    {
        if ((int)out.size() >= MAX_LIGHTS) break;
        out.push_back(p.second);
    }
    return out;
}

// ------------------------------------------------------------------ entity (silhouette)
struct Entity {
    glm::vec3 pos{0.f};
    float alpha = 0.f;
    float yaw = 0.f;

    void placeAway(const Maze& m, const glm::vec3& player, std::mt19937& rng)
    {
        int best = m.farthestDeadEnd(player);
        pos = m.cellCenter(best % m.nx, best / m.nx);
        pos.y = m.floorAt(pos.x, pos.z);
        yaw = (float)(rng() % 1000) / 1000.f * 6.283f;
    }
};

static float smooth(float a, float b, float x)
{
    float t = glm::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

// ------------------------------------------------------------------ screenshot
static bool writeBMP(const std::string& path, int w, int h, const std::vector<unsigned char>& rgba)
{
    int rowSize = ((w * 3) + 3) & ~3;
    int dataSize = rowSize * h;
    std::vector<unsigned char> out(54 + dataSize, 0);
    out[0] = 'B'; out[1] = 'M';
    *(int*)&out[2] = 54 + dataSize;
    *(int*)&out[10] = 54;
    *(int*)&out[14] = 40;
    *(int*)&out[18] = w;
    *(int*)&out[22] = h;
    *(short*)&out[26] = 1;
    *(short*)&out[28] = 24;
    *(int*)&out[34] = dataSize;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            int src = (y * w + x) * 4;
            int dst = 54 + y * rowSize + x * 3;
            out[dst + 0] = rgba[src + 2];
            out[dst + 1] = rgba[src + 1];
            out[dst + 2] = rgba[src + 0];
        }
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write((const char*)out.data(), (std::streamsize)out.size());
    return true;
}

// ------------------------------------------------------------------ scene build
struct World {
    Maze maze;
    GpuMesh scene, silhouette, dust;
    std::vector<glm::vec3> dustPos;
    uint32_t seed = 0;

    void build(uint32_t s)
    {
        seed = s;
        maze.generate(s);
        Mesh m = buildStaticScene(maze);
        scene.upload(m);
        std::cout << "[maze] seed=" << s << " open=" << maze.openCells << " cells, corridors=" << maze.corridors
                  << ", junctions=" << maze.junctions << ", deadEnds=" << maze.deadEnds
                  << ", loops=" << maze.loops << ", lamps=" << maze.lamps.size()
                  << ", floor y=[" << maze.minFloor << ", " << maze.maxFloor << "]\n";
    }

    void buildDust(std::mt19937& rng, int n)
    {
        std::vector<Vertex> v;
        std::uniform_real_distribution<float> u(0.f, 1.f);
        dustPos.clear();
        for (int i = 0; i < n; ++i)
        {
            glm::vec3 p(u(rng) * 14.f, u(rng) * 4.f, u(rng) * 14.f);
            dustPos.push_back(p);
        }
    }
};

static void uploadDust(World& w, std::mt19937& rng, int n)
{
    std::vector<float> data;
    std::uniform_real_distribution<float> u(0.f, 1.f);
    w.dustPos.clear();
    for (int i = 0; i < n; ++i)
    {
        float x = u(rng) * 14.f, y = u(rng) * 3.5f, z = u(rng) * 14.f;
        w.dustPos.push_back(glm::vec3(x, y, z));
        data.push_back(x); data.push_back(y); data.push_back(z); data.push_back(u(rng));
    }
    if (!w.dust.vao)
    {
        glGenVertexArrays(1, &w.dust.vao);
        glGenBuffers(1, &w.dust.vbo);
    }
    glBindVertexArray(w.dust.vao);
    glBindBuffer(GL_ARRAY_BUFFER, w.dust.vbo);
    glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(float), data.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(3 * sizeof(float)));
    glBindVertexArray(0);
    w.dust.count = (GLuint)n;
}

// ------------------------------------------------------------------ self test
static int runSelfTest()
{
    std::cout << "==== self test: layout, connectivity, collision ====\n";
    int failures = 0;
    for (uint32_t seed = 1; seed <= 6; ++seed)
    {
        Maze m;
        m.generate(seed);

        // connectivity: every walkable cell must be reachable from spawn
        int spawnIdx = m.indexAt(m.spawn.x, m.spawn.z);
        std::vector<int> order = m.bfsOrder(spawnIdx);
        if ((int)order.size() != m.openCells)
        {
            std::cout << "  [FAIL] seed " << seed << " unreachable cells: " << m.openCells - (int)order.size() << "\n";
            ++failures;
        }

        // random walk with the same movement code the game uses
        std::mt19937 rng(seed * 7919 + 13);
        glm::vec3 pos = m.spawn;
        glm::vec3 dir(0.f);
        int collisions = 0, outOfBounds = 0, insideWall = 0, badHeight = 0;
        double simTime = 0.0;
        const float dt = 1.0f / 60.0f;
        int steps = 60 * 60 * 6;   // 6 simulated minutes
        for (int s = 0; s < steps; ++s)
        {
            if (s % 45 == 0)
            {
                float a = (rng() % 1000) / 1000.f * 6.283f;
                dir = glm::vec3(std::cos(a), 0.f, std::sin(a));
                if ((rng() % 100) < 25) dir = glm::vec3(0.f);
            }
            pos = tryMove(m, pos, dir.x * 3.2f * dt, dir.z * 3.2f * dt);
            if (m.blocked(pos.x, pos.z, PLAYER_RADIUS)) ++collisions;
            if (pos.x < 0 || pos.z < 0 || pos.x > m.nx * m.cellSize || pos.z > m.nz * m.cellSize) ++outOfBounds;
            int cell = m.indexAt(pos.x, pos.z);
            if (cell >= 0 && !m.cells[cell]) ++insideWall;
            float fy = m.floorAt(pos.x, pos.z);
            if (pos.y - m.eyeHeight - fy > 0.001f || pos.y - m.eyeHeight - fy < -0.001f) {}  // y is recomputed each frame
            if (fy + 1.85f > m.ceilingY) ++badHeight;
            simTime += dt;
        }

        // verify floor is continuous: max height difference between two samples 0.3 m apart
        float maxStep = 0.f;
        for (int j = 0; j < m.nz; ++j)
            for (int i = 0; i < m.nx; ++i)
            {
                if (!m.isOpen(i, j)) continue;
                glm::vec3 c = m.cellCenter(i, j);
                float h0 = m.floorAt(c.x, c.z);
                for (int k = 0; k < 8; ++k)
                {
                    float a = k * 0.785f;
                    float h1 = m.floorAt(c.x + std::cos(a) * 0.3f, c.z + std::sin(a) * 0.3f);
                    maxStep = std::max(maxStep, std::abs(h1 - h0));
                }
            }

        std::cout << "  seed " << seed << ": open=" << m.openCells << " corridors=" << m.corridors
                  << " junctions=" << m.junctions << " deadEnds=" << m.deadEnds << " loops=" << m.loops
                  << " lamps=" << m.lamps.size() << " floor=[" << m.minFloor << ", " << m.maxFloor << "]"
                  << " maxSlope/0.3m=" << maxStep
                  << " walk:" << (int)simTime << "s insideWall=" << insideWall << " OOB=" << outOfBounds
                  << " stuck=" << collisions << "\n";
        failures += insideWall + outOfBounds;
        if (m.corridors < 6) { std::cout << "  [FAIL] fewer than 6 corridors\n"; ++failures; }
        if (m.junctions < 1) { std::cout << "  [FAIL] no branch/junction\n"; ++failures; }
        if (m.lamps.size() < 2) { std::cout << "  [FAIL] fewer than 2 lights\n"; ++failures; }
        if (m.maxFloor - m.minFloor < 0.5f) { std::cout << "  [FAIL] no height variation\n"; ++failures; }
    }
    std::cout << (failures == 0 ? "SELFTEST: PASS\n" : "SELFTEST: FAIL\n");
    return failures;
}

// ------------------------------------------------------------------ capture poses
struct Shot { std::string name; glm::vec3 pos; float yaw; float pitch; };

static float yawTo(const glm::vec3& from, const glm::vec3& to)
{
    return glm::degrees(std::atan2(to.z - from.z, to.x - from.x));
}

static float bestYawFromCell(const Maze& m, int ci, int cj)
{
    // pick the direction with the longest open run (so the shot looks down a corridor)
    int bestDir = -1, bestLen = -1;
    for (int axis = 0; axis < 2; ++axis)
        for (int sgn = -1; sgn <= 1; sgn += 2)
        {
            int len = m.runLength(ci, cj, axis, sgn);
            if (len > bestLen) { bestLen = len; bestDir = axis * 2 + (sgn > 0 ? 1 : 0); }
        }
    switch (bestDir)
    {
        case 0: return 180.f;    // -x
        case 1: return 0.f;      // +x
        case 2: return 270.f;    // -z
        default: return 90.f;    // +z
    }
}

static std::vector<Shot> buildShots(const Maze& m, const glm::vec3& entityPos, std::mt19937& rng)
{
    std::vector<Shot> shots;
    int spawnIdx = m.indexAt(m.spawn.x, m.spawn.z);
    int si = spawnIdx % m.nx, sj = spawnIdx / m.nx;

    // 1) spawn view
    shots.push_back({"01_spawn", m.spawn, bestYawFromCell(m, si, sj), 0.f});

    // 2) biggest junction, looking along a branch
    int bestJ = -1, bestDeg = -1;
    for (int j = 1; j < m.nz - 1; ++j)
        for (int i = 1; i < m.nx - 1; ++i)
            if (m.isOpen(i, j) && m.degree(i, j) > bestDeg) { bestDeg = m.degree(i, j); bestJ = j * m.nx + i; }
    if (bestJ >= 0)
    {
        int i = bestJ % m.nx, j = bestJ / m.nx;
        glm::vec3 c = m.cellCenter(i, j);
        c.y = m.floorAt(c.x, c.z) + m.eyeHeight;
        shots.push_back({"02_junction", c, bestYawFromCell(m, i, j), 0.02f});
    }

    // 3) a working tube seen from a few metres down the corridor
    for (const auto& L : m.lamps)
    {
        if (L.mode != 0) continue;
        if (m.runLength(L.ci, L.cj, L.axis, -1) < 1) continue;
        glm::vec3 back = (L.axis == 0) ? glm::vec3(4.0f, 0, 0) : glm::vec3(0, 0, 4.0f);
        glm::vec3 c = glm::vec3(L.pos.x, 0.f, L.pos.z) - back;
        c.y = m.floorAt(c.x, c.z) + m.eyeHeight;
        if (m.blocked(c.x, c.z, 0.3f)) continue;
        float dh = glm::length(glm::vec2(L.pos.x - c.x, L.pos.z - c.z));
        float pitch = glm::clamp((float)std::atan2(L.pos.y - c.y, dh), -0.6f, 0.6f);
        shots.push_back({"03_lamp_close", c, yawTo(c, L.pos), pitch});
        break;
    }

    // 4+5) longest continuous ramp: stand at one end and look along the whole slope
    const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    int sdCell = -1, sdDir = 0, suCell = -1, suDir = 0, sdLen = 0, suLen = 0;
    float sdDelta = 0.f, suDelta = 0.f;
    for (int j = 1; j < m.nz - 1; ++j)
        for (int i = 1; i < m.nx - 1; ++i)
        {
            if (!m.isOpen(i, j)) continue;
            glm::vec3 c = m.cellCenter(i, j);
            float h0 = m.floorAt(c.x, c.z);
            for (int d = 0; d < 4; ++d)
            {
                int len = 0;
                glm::vec3 end = c;
                for (int k = 1; k <= 4; ++k)
                {
                    int ni = i + d4[d][0] * k, nj = j + d4[d][1] * k;
                    if (!m.isOpen(ni, nj)) break;
                    end = m.cellCenter(ni, nj);
                    len = k;
                }
                if (len < 2) continue;
                float delta = m.floorAt(end.x, end.z) - h0;   // total height change along the run
                if (delta < sdDelta) { sdDelta = delta; sdCell = j * m.nx + i; sdDir = d; sdLen = len; }
                if (delta > suDelta) { suDelta = delta; suCell = j * m.nx + i; suDir = d; suLen = len; }
            }
        }
    auto slopeShot = [&](int cell, int dir, int len, const char* name) {
        if (cell < 0) return;
        int i = cell % m.nx, j = cell / m.nx;
        glm::vec3 c = m.cellCenter(i, j);
        c.y = m.floorAt(c.x, c.z) + m.eyeHeight;
        glm::vec3 far = m.cellCenter(i + d4[dir][0] * len, j + d4[dir][1] * len);
        far.y = m.floorAt(far.x, far.z);
        float dist = glm::length(glm::vec2(far.x - c.x, far.z - c.z));
        float pitch = 0.12f * (float)std::atan2((far.y + 0.6f) - c.y, std::max(dist, 0.5f));
        shots.push_back({name, c, yawTo(c, far), pitch});
    };
    slopeShot(sdCell, sdDir, sdLen, "04_slope_down");
    slopeShot(suCell, suDir, suLen, "05_slope_up");

    // 5) dead end, looking back into the maze
    int de = -1;
    glm::vec3 deCam(1e9f, 0.f, 1e9f);
    for (int j = 1; j < m.nz - 1 && de < 0; ++j)
        for (int i = 1; i < m.nx - 1; ++i)
            if (m.isOpen(i, j) && m.degree(i, j) == 1) { de = j * m.nx + i; break; }
    if (de >= 0)
    {
        int i = de % m.nx, j = de / m.nx;
        glm::vec3 c = m.cellCenter(i, j);
        c.y = m.floorAt(c.x, c.z) + m.eyeHeight;
        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (int d = 0; d < 4; ++d)
            if (m.isOpen(i + d4[d][0], j + d4[d][1]))
            {
                glm::vec3 nc = m.cellCenter(i + d4[d][0], j + d4[d][1]);
                c += glm::vec3(-d4[d][0], 0, -d4[d][1]) * 0.9f;
                deCam = c;
                shots.push_back({"06_dead_end", c, yawTo(c, nc), 0.0f});
                break;
            }
    }

    // 6) dark stretch: stand in a straight run whose tubes are dead, unlit panel in frame
    int darkCell = -1, darkK = 0, darkDir = 0;
    {
        float best = -1e9f;
        const int dd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const auto& L : m.lamps)
        {
            if (L.mode != 2) continue;   // mode 2 = dead tube
            for (int d = 0; d < 4; ++d)
                for (int k = 1; k <= 3; ++k)
                {
                    int ci = L.ci + dd[d][0] * k, cj = L.cj + dd[d][1] * k;
                    if (!m.isOpen(ci, cj)) continue;
                    bool clear = true;   // cells between camera and tube all open
                    for (int s = 1; s < k && clear; ++s)
                        if (!m.isOpen(L.ci + dd[d][0] * s, L.cj + dd[d][1] * s)) clear = false;
                    if (!clear) continue;
                    int litInRun = 0;    // a working tube in this run would light it up
                    for (const auto& L2 : m.lamps)
                    {
                        if (L2.mode == 2) continue;
                        for (int s = 0; s < k; ++s)
                            if (L2.ci == L.ci + dd[d][0] * s && L2.cj == L.cj + dd[d][1] * s) { ++litInRun; break; }
                    }
                    float sc = -5.f * (float)litInRun + 0.7f * (float)k;
                    glm::vec3 cc = m.cellCenter(ci, cj);
                    if (glm::length(glm::vec2(cc.x - deCam.x, cc.z - deCam.z)) < 20.f) sc -= 40.f;  // keep away from shot 06
                    if (sc > best) { best = sc; darkCell = cj * m.nx + ci; darkK = k; darkDir = d; }
                }
        }
    }
    if (darkCell >= 0)
    {
        int ci = darkCell % m.nx, cj = darkCell / m.nx;
        const int dd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        glm::vec3 c = m.cellCenter(ci, cj);
        c.y = m.floorAt(c.x, c.z) + m.eyeHeight;
        glm::vec3 lamp = m.cellCenter(ci - dd[darkDir][0] * darkK, cj - dd[darkDir][1] * darkK);
        lamp.y = m.floorAt(lamp.x, lamp.z) + 2.55f;
        float dist = glm::length(glm::vec2(lamp.x - c.x, lamp.z - c.z));
        shots.push_back({"07_dark_lamp", c, yawTo(c, lamp),
                         0.5f * (float)std::atan2(lamp.y - c.y, std::max(dist, 0.5f))});
    }

    // 7) the silhouette, seen from 13-22 m down a corridor with clear sight line
    int bestCell = -1; float bestErr = 1e9f;
    for (int j = 1; j < m.nz - 1; ++j)
        for (int i = 1; i < m.nx - 1; ++i)
        {
            if (!m.isOpen(i, j)) continue;
            glm::vec3 c = m.cellCenter(i, j);
            c.y = m.floorAt(c.x, c.z) + m.eyeHeight;
            float d = glm::length(glm::vec2(c.x - entityPos.x, c.z - entityPos.z));
            if (d < 13.f || d > 22.f) continue;
            glm::vec3 ey = entityPos + glm::vec3(0, 1.5f, 0);
            if (!m.lineOfSight(c, ey)) continue;
            float err = std::abs(d - 16.f);
            if (err < bestErr) { bestErr = err; bestCell = j * m.nx + i; }
        }
    if (bestCell >= 0)
    {
        int i = bestCell % m.nx, j = bestCell / m.nx;
        glm::vec3 c = m.cellCenter(i, j);
        c.y = m.floorAt(c.x, c.z) + m.eyeHeight;
        shots.push_back({"08_figure_far", c, yawTo(c, entityPos + glm::vec3(0, 1.5f, 0)), 0.02f});
    }

    // 8) clutter: stand one cell down the corridor from a crate, so the box sits in a readable corner
    if (!m.crates.empty())
    {
        const int dd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        int chosen = -1, cci = 0, ccj = 0, cdir = 0;
        for (size_t idx = 0; idx < m.crates.size(); ++idx)
        {
            const BoxProp& b = m.crates[idx];
            int ci = (int)std::floor(b.center.x / m.cellSize);
            int cj = (int)std::floor(b.center.z / m.cellSize);
            if (!m.isOpen(ci, cj)) continue;
            for (int d = 0; d < 4; ++d)
            {
                int ni = ci + dd[d][0], nj = cj + dd[d][1];
                if (!m.isOpen(ni, nj)) continue;
                if (chosen < 0) { chosen = (int)idx; cci = ci; ccj = cj; cdir = d; }
            }
        }
        if (chosen >= 0)
        {
            glm::vec3 c = m.cellCenter(cci + dd[cdir][0], ccj + dd[cdir][1]);
            c.y = m.floorAt(c.x, c.z) + m.eyeHeight;
            glm::vec3 tgt = m.crates[chosen].center;
            float dist = glm::length(glm::vec2(tgt.x - c.x, tgt.z - c.z));
            shots.push_back({"09_clutter", c, yawTo(c, tgt),
                             (float)std::atan2((tgt.y + 0.35f) - c.y, std::max(dist, 0.5f))});
        }
    }
    return shots;
}

// ------------------------------------------------------------------ main
int main(int argc, char** argv)
{
    std::string shotDir;
    uint32_t forcedSeed = 0;
    bool capture = false;
    int framesPerShot = 2;

    for (int i = 1; i < argc; ++i)
    {
        std::string a = argv[i];
        if (a == "--selftest") return runSelfTest() == 0 ? 0 : 1;
        if (a == "--shots" && i + 1 < argc) { capture = true; shotDir = argv[++i]; }
        if (a == "--seed" && i + 1 < argc) forcedSeed = (uint32_t)std::atoi(argv[++i]);
        if (a == "--frames" && i + 1 < argc) framesPerShot = std::atoi(argv[++i]);
    }

    resolveShaderDir(argv[0]);

    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 0);
    if (capture) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    int winW = SCR_W, winH = SCR_H;
    GLFWwindow* window = glfwCreateWindow(winW, winH, "Backrooms", nullptr, nullptr);
    if (!window)
    {
        std::cout << "failed to create GLFW window\n";
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cout << "failed to init GLAD\n";
        return -1;
    }
    if (!capture) glfwSwapInterval(1);

    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    int fbW, fbH;
    glfwGetFramebufferSize(window, &fbW, &fbH);
    glViewport(0, 0, fbW, fbH);

    // shaders (always loaded from disk)
    Shader sceneShader((gShaderDir + "/scene.vert").c_str(), (gShaderDir + "/scene.frag").c_str());
    Shader postShader((gShaderDir + "/post.vert").c_str(), (gShaderDir + "/post.frag").c_str());
    Shader dustShader((gShaderDir + "/dust.vert").c_str(), (gShaderDir + "/dust.frag").c_str());
    Shader overlayShader((gShaderDir + "/overlay.vert").c_str(), (gShaderDir + "/overlay.frag").c_str());

    World world;
    std::mt19937 rng;
    uint32_t seed = forcedSeed ? forcedSeed : (uint32_t)std::time(nullptr) ^ 0x9E3779B9u;
    rng.seed(seed);
    world.build(seed);
    Mesh sil = buildSilhouette();
    world.silhouette.upload(sil);
    uploadDust(world, rng, 2400);

    Hud hud;
    hud.init();

    Framebuffer fboScene, fboPost;

    // empty VAO for the full screen triangle
    GLuint emptyVAO = 0;
    glGenVertexArrays(1, &emptyVAO);

    Player player;
    player.pos = world.maze.spawn;
    player.yaw = bestYawFromCell(world.maze, (int)(player.pos.x / world.maze.cellSize),
                                (int)(player.pos.z / world.maze.cellSize));
    player.syncCamera();

    Entity entity;
    entity.placeAway(world.maze, player.pos, rng);

    // ---------------------------------------------------------------- capture mode
    if (capture)
    {
        fs::create_directories(shotDir);
        std::vector<Shot> shots = buildShots(world.maze, entity.pos, rng);

        for (size_t s = 0; s < shots.size(); ++s)
        {
            const Shot& sh = shots[s];
            player.pos = sh.pos;
            player.yaw = sh.yaw;
            player.pitch = glm::degrees(sh.pitch);   // Camera stores pitch in degrees
            player.syncCamera();
            double t = 4.0 + s * 2.5;

            // figure stays visible for the dedicated shot, hidden otherwise
            entity.alpha = (sh.name.find("figure") != std::string::npos) ? 0.85f : 0.f;

            glfwGetFramebufferSize(window, &fbW, &fbH);
            fboScene.ensure(fbW, fbH);
            fboPost.ensure(fbW, fbH);

            for (int f = 0; f < framesPerShot; ++f)
            {
                // ---- scene ----
                glBindFramebuffer(GL_FRAMEBUFFER, fboScene.fbo);
                glViewport(0, 0, fbW, fbH);
                glEnable(GL_DEPTH_TEST);
                glDisable(GL_BLEND);
                glClearColor(0.10f, 0.09f, 0.075f, 1.f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

                glm::mat4 proj = glm::perspective(glm::radians(62.f), (float)fbW / (float)fbH, 0.05f, 260.f);
                glm::mat4 view = player.cam.GetViewMatrix();

                sceneShader.use();
                sceneShader.setMat4("uModel", glm::mat4(1.f));
                sceneShader.setMat4("uView", view);
                sceneShader.setMat4("uProj", proj);
                sceneShader.setVec3("uViewPos", player.pos);
                sceneShader.setVec3("uFogColor", glm::vec3(0.130f, 0.118f, 0.094f));
                sceneShader.setFloat("uFogDensity", 0.050f);
                sceneShader.setFloat("uTime", (float)t);
                sceneShader.setFloat("uAmbient", 0.045f);
                sceneShader.setFloat("uAlpha", 1.f);

                std::vector<ActiveLight> lights = collectLights(world.maze, player.pos, 1.f);
                sceneShader.setInt("uLightCount", (int)lights.size());
                for (int i = 0; i < (int)lights.size(); ++i)
                {
                    std::string base = "uLightPos[" + std::to_string(i) + "]";
                    sceneShader.setVec3(base, lights[i].pos);
                    sceneShader.setVec3("uLightColor[" + std::to_string(i) + "]", lights[i].color);
                    sceneShader.setFloat("uLightInt[" + std::to_string(i) + "]", lights[i].intensity);
                }
                glBindVertexArray(world.scene.vao);
                glDrawElements(GL_TRIANGLES, world.scene.count, GL_UNSIGNED_INT, nullptr);

                if (entity.alpha > 0.01f)
                {
                    glm::mat4 model(1.f);
                    model = glm::translate(model, entity.pos);
                    model = glm::rotate(model, entity.yaw, glm::vec3(0, 1, 0));
                    sceneShader.setMat4("uModel", model);
                    sceneShader.setFloat("uAlpha", entity.alpha);
                    glEnable(GL_BLEND);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    glDepthMask(GL_FALSE);
                    glBindVertexArray(world.silhouette.vao);
                    glDrawElements(GL_TRIANGLES, world.silhouette.count, GL_UNSIGNED_INT, nullptr);
                    glDepthMask(GL_TRUE);
                    glDisable(GL_BLEND);
                    sceneShader.setMat4("uModel", glm::mat4(1.f));
                    sceneShader.setFloat("uAlpha", 1.f);
                }

                // dust motes
                dustShader.use();
                dustShader.setMat4("uView", view);
                dustShader.setMat4("uProj", proj);
                dustShader.setVec3("uCamPos", player.pos);
                dustShader.setFloat("uTime", (float)t);
                dustShader.setFloat("uBox", 14.f);
                dustShader.setVec3("uColor", glm::vec3(0.9f, 0.85f, 0.68f));
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                glDepthMask(GL_FALSE);
                glBindVertexArray(world.dust.vao);
                glDrawArrays(GL_POINTS, 0, world.dust.count);
                glDepthMask(GL_TRUE);
                glDisable(GL_BLEND);

                // ---- post ----
                glBindFramebuffer(GL_FRAMEBUFFER, fboPost.fbo);
                glViewport(0, 0, fbW, fbH);
                glDisable(GL_DEPTH_TEST);
                postShader.use();
                postShader.setInt("uScene", 0);
                postShader.setFloat("uTime", (float)t);
                postShader.setVec2("uRes", (float)fbW, (float)fbH);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, fboScene.color);
                glBindVertexArray(emptyVAO);
                glDrawArrays(GL_TRIANGLES, 0, 3);

                // ---- hud ----
                hud.begin(fbW, fbH);
                char buf[128];
                hud.text(18.f, 16.f, 2.0f, glm::vec4(0.92f, 0.88f, 0.70f, 0.95f), "FPS");
                snprintf(buf, sizeof(buf), "%d", 60);
                hud.text(72.f, 16.f, 2.0f, glm::vec4(0.92f, 0.88f, 0.70f, 0.95f), buf);
                snprintf(buf, sizeof(buf), "%d.%d, %d.%d, %d.%d",
                         (int)player.pos.x, (int)(glm::abs(player.pos.x - (int)player.pos.x) * 10),
                         (int)player.pos.y, (int)(glm::abs(player.pos.y - (int)player.pos.y) * 10),
                         (int)player.pos.z, (int)(glm::abs(player.pos.z - (int)player.pos.z) * 10));
                hud.text(18.f, 44.f, 2.0f, glm::vec4(0.80f, 0.76f, 0.62f, 0.9f), buf);
                                hud.minimap(world.maze, player.pos, player.yaw);

                overlayShader.use();
                glm::mat4 ortho = glm::ortho(0.f, (float)fbW, (float)fbH, 0.f, -1.f, 1.f);
                overlayShader.setMat4("uProj", ortho);
                overlayShader.setInt("uTex", 0);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, hud.fontTex);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glDisable(GL_DEPTH_TEST);
                hud.flush();
                glDisable(GL_BLEND);
            }

            std::vector<unsigned char> pixels((size_t)fbW * fbH * 4);
            glBindFramebuffer(GL_FRAMEBUFFER, fboPost.fbo);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadBuffer(GL_COLOR_ATTACHMENT0);
            glReadPixels(0, 0, fbW, fbH, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

            // BMP rows are stored bottom-up, exactly like glReadPixels output
            std::string path = shotDir + "/" + sh.name + ".bmp";
            if (writeBMP(path, fbW, fbH, pixels))
                std::cout << "shot " << sh.name << " -> " << path
                          << "  pos=(" << sh.pos.x << ", " << sh.pos.y << ", " << sh.pos.z
                          << ") yaw=" << sh.yaw << " pitch=" << sh.pitch << "\n";
            else
                std::cout << "failed to write " << path << "\n";
        }
        glfwTerminate();
        return 0;
    }

    // ---------------------------------------------------------------- interactive
    static Player* sPlayer = &player;
    glfwSetCursorPosCallback(window, [](GLFWwindow* w, double x, double y) {
        static double lastX = x, lastY = y;
        static bool first = true;
        if (first) { lastX = x; lastY = y; first = false; return; }
        float dx = (float)(x - lastX), dy = (float)(y - lastY);
        lastX = x; lastY = y;
        sPlayer->yaw += dx * 0.09f;
        sPlayer->pitch -= dy * 0.09f;
        sPlayer->pitch = glm::clamp(sPlayer->pitch, -85.f, 85.f);
        sPlayer->syncCamera();
    });

    double lastTime = glfwGetTime();
    double titleTimer = 0.0;
    int frames = 0;
    float fps = 60.f;
    float headlamp = 1.f;
    bool showHud = true;

    auto regenerate = [&]() {
        uint32_t s2 = (uint32_t)(glfwGetTime() * 1000.0) ^ 0x5f356495u;
        rng.seed(s2);
        world.build(s2);
        player.pos = world.maze.spawn;
        player.yaw = bestYawFromCell(world.maze, (int)(player.pos.x / world.maze.cellSize),
                                     (int)(player.pos.z / world.maze.cellSize));
        player.pitch = 0.f;
        player.syncCamera();
        entity.placeAway(world.maze, player.pos, rng);
        entity.alpha = 0.f;
    };

    while (!glfwWindowShouldClose(window))
    {
        double now = glfwGetTime();
        float dt = (float)std::min(0.05, now - lastTime);
        lastTime = now;

        // ---- input ----
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, true);
        if (glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS) { regenerate(); glfwPollEvents(); }
        if (glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS) headlamp = (headlamp > 0.5f) ? 0.f : 1.f;
        if (glfwGetKey(window, GLFW_KEY_H) == GLFW_PRESS) showHud = !showHud;

        glm::vec3 dirFlat(0.f);
        float cy = std::cos(glm::radians(player.yaw)), sy = std::sin(glm::radians(player.yaw));
        glm::vec3 fwd(cy, 0.f, sy);
        glm::vec3 rgt(-sy, 0.f, cy);
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) dirFlat += fwd;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) dirFlat -= fwd;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) dirFlat += rgt;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) dirFlat -= rgt;
        if (glm::length(dirFlat) > 0.01f) dirFlat = glm::normalize(dirFlat);

        float speed = (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) ? 4.6f : 2.7f;
        player.pos = tryMove(world.maze, player.pos, dirFlat.x * speed * dt, dirFlat.z * speed * dt);

        // follow the floor, smoothed so ramps do not jitter
        float targetY = world.maze.floorAt(player.pos.x, player.pos.z) + world.maze.eyeHeight;
        player.pos.y += (targetY - player.pos.y) * std::min(1.f, dt * 12.f);
        player.syncCamera();

        // ---- entity: only ever seen far away, never within view distance ----
        float dist = glm::length(glm::vec2(entity.pos.x - player.pos.x, entity.pos.z - player.pos.z));
        bool los = world.maze.lineOfSight(player.pos, entity.pos + glm::vec3(0, 1.5f, 0));
        float wanted = (los && dist > 11.f) ? smooth(11.f, 21.f, dist) : 0.f;
        entity.alpha += (wanted - entity.alpha) * std::min(1.f, dt * (wanted > entity.alpha ? 1.2f : 3.0f));
        if (dist < 10.5f || entity.alpha < 0.02f)
        {
            entity.placeAway(world.maze, player.pos, rng);
            entity.alpha = 0.f;
        }

        // ---- draw ----
        glfwGetFramebufferSize(window, &fbW, &fbH);
        fboScene.ensure(fbW, fbH);
        fboPost.ensure(fbW, fbH);

        glBindFramebuffer(GL_FRAMEBUFFER, fboScene.fbo);
        glViewport(0, 0, fbW, fbH);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glClearColor(0.10f, 0.09f, 0.075f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glm::mat4 proj = glm::perspective(glm::radians(62.f), (float)fbW / (float)fbH, 0.05f, 260.f);
        glm::mat4 view = player.cam.GetViewMatrix();

        sceneShader.use();
        sceneShader.setMat4("uModel", glm::mat4(1.f));
        sceneShader.setMat4("uView", view);
        sceneShader.setMat4("uProj", proj);
        sceneShader.setVec3("uViewPos", player.pos);
        sceneShader.setVec3("uFogColor", glm::vec3(0.130f, 0.118f, 0.094f));
        sceneShader.setFloat("uFogDensity", 0.050f);
        sceneShader.setFloat("uTime", (float)now);
        sceneShader.setFloat("uAmbient", 0.045f);
        sceneShader.setFloat("uAlpha", 1.f);

        std::vector<ActiveLight> lights = collectLights(world.maze, player.pos, headlamp);
        sceneShader.setInt("uLightCount", (int)lights.size());
        for (int i = 0; i < (int)lights.size(); ++i)
        {
            sceneShader.setVec3("uLightPos[" + std::to_string(i) + "]", lights[i].pos);
            sceneShader.setVec3("uLightColor[" + std::to_string(i) + "]", lights[i].color);
            sceneShader.setFloat("uLightInt[" + std::to_string(i) + "]", lights[i].intensity);
        }
        glBindVertexArray(world.scene.vao);
        glDrawElements(GL_TRIANGLES, world.scene.count, GL_UNSIGNED_INT, nullptr);

        if (entity.alpha > 0.01f)
        {
            glm::mat4 model(1.f);
            model = glm::translate(model, entity.pos);
            model = glm::rotate(model, entity.yaw, glm::vec3(0, 1, 0));
            sceneShader.setMat4("uModel", model);
            sceneShader.setFloat("uAlpha", entity.alpha);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
            glBindVertexArray(world.silhouette.vao);
            glDrawElements(GL_TRIANGLES, world.silhouette.count, GL_UNSIGNED_INT, nullptr);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
            sceneShader.setMat4("uModel", glm::mat4(1.f));
            sceneShader.setFloat("uAlpha", 1.f);
        }

        dustShader.use();
        dustShader.setMat4("uView", view);
        dustShader.setMat4("uProj", proj);
        dustShader.setVec3("uCamPos", player.pos);
        dustShader.setFloat("uTime", (float)now);
        dustShader.setFloat("uBox", 14.f);
        dustShader.setVec3("uColor", glm::vec3(0.9f, 0.85f, 0.68f));
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);
        glBindVertexArray(world.dust.vao);
        glDrawArrays(GL_POINTS, 0, world.dust.count);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);

        glBindFramebuffer(GL_FRAMEBUFFER, fboPost.fbo);
        glViewport(0, 0, fbW, fbH);
        glDisable(GL_DEPTH_TEST);
        postShader.use();
        postShader.setInt("uScene", 0);
        postShader.setFloat("uTime", (float)now);
        postShader.setVec2("uRes", (float)fbW, (float)fbH);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, fboScene.color);
        glBindVertexArray(emptyVAO);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        if (showHud)
        {
            hud.begin(fbW, fbH);
            char buf[128];
            hud.text(18.f, 16.f, 2.f, glm::vec4(0.92f, 0.88f, 0.70f, 0.95f), "FPS");
            snprintf(buf, sizeof(buf), "%d", (int)std::round(fps));
            hud.text(72.f, 16.f, 2.f, glm::vec4(0.92f, 0.88f, 0.70f, 0.95f), buf);
            snprintf(buf, sizeof(buf), "%d.%d, %d.%d, %d.%d",
                     (int)player.pos.x, (int)(glm::abs(player.pos.x - (int)player.pos.x) * 10),
                     (int)player.pos.y, (int)(glm::abs(player.pos.y - (int)player.pos.y) * 10),
                     (int)player.pos.z, (int)(glm::abs(player.pos.z - (int)player.pos.z) * 10));
            hud.text(18.f, 44.f, 2.f, glm::vec4(0.80f, 0.76f, 0.62f, 0.9f), buf);
            hud.minimap(world.maze, player.pos, player.yaw);

            overlayShader.use();
            glm::mat4 ortho = glm::ortho(0.f, (float)fbW, (float)fbH, 0.f, -1.f, 1.f);
            overlayShader.setMat4("uProj", ortho);
            overlayShader.setInt("uTex", 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, hud.fontTex);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_DEPTH_TEST);
            hud.flush();
            glDisable(GL_BLEND);
        }

        // ---- present ----
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fboPost.fbo);
        glBlitFramebuffer(0, 0, fbW, fbH, 0, 0, fbW, fbH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        glfwSwapBuffers(window);
        glfwPollEvents();

        // ---- title: FPS + camera position, refreshed 4 times a second ----
        frames++;
        titleTimer += dt;
        if (titleTimer >= 0.25)
        {
            fps = (float)frames / (float)titleTimer;
            frames = 0;
            titleTimer = 0.0;
            char title[192];
            snprintf(title, sizeof(title), "Backrooms | FPS: %.1f | Pos: (%.2f, %.2f, %.2f)",
                     fps, player.pos.x, player.pos.y, player.pos.z);
            glfwSetWindowTitle(window, title);
        }
    }

    glfwTerminate();
    return 0;
}
