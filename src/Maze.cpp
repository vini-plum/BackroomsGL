#include "Maze.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <random>
#include <stack>

static std::mt19937 rng;

void Maze::generate(uint32_t seedValue)
{
    seed = seedValue;
    rng.seed(seedValue);

    cells.assign(nx * nz, 0);
    lamps.clear();
    crates.clear();
    signs.clear();
    loops = 0;

    auto idx = [&](int i, int j) { return j * nx + i; };

    // ---- 1. perfect maze on the odd sub-grid (DFS "recursive backtracker") ----
    std::vector<int> visited(nx * nz, 0);
    int si = 1 + 2 * (int)(rng() % ((nx - 1) / 2));
    int sj = 1 + 2 * (int)(rng() % ((nz - 1) / 2));
    cells[idx(si, sj)] = 1;
    visited[idx(si, sj)] = 1;

    std::vector<std::pair<int, int>> stackv;
    stackv.push_back({si, sj});
    const int dirs[4][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}};

    while (!stackv.empty())
    {
        int ci = stackv.back().first, cj = stackv.back().second;
        std::vector<int> cand;
        for (int d = 0; d < 4; ++d)
        {
            int ni = ci + dirs[d][0], nj = cj + dirs[d][1];
            if (ni > 0 && nj > 0 && ni < nx - 1 && nj < nz - 1 && !visited[idx(ni, nj)])
                cand.push_back(d);
        }
        if (cand.empty())
        {
            stackv.pop_back();
            continue;
        }
        int d = cand[rng() % cand.size()];
        int ni = ci + dirs[d][0], nj = cj + dirs[d][1];
        cells[idx(ci + dirs[d][0] / 2, cj + dirs[d][1] / 2)] = 1;
        cells[idx(ni, nj)] = 1;
        visited[idx(ni, nj)] = 1;
        stackv.push_back({ni, nj});
    }

    // ---- 2. knock out a few walls -> loops, side branches, rooms ----
    for (int j = 1; j < nz - 1; ++j)
    {
        for (int i = 1; i < nx - 1; ++i)
        {
            if (cells[idx(i, j)]) continue;
            bool h = (i % 2 == 0 && j % 2 == 1) && isOpen(i - 1, j) && isOpen(i + 1, j);
            bool v = (i % 2 == 1 && j % 2 == 0) && isOpen(i, j - 1) && isOpen(i, j + 1);
            if ((h || v) && (rng() % 100) < 16)
            {
                cells[idx(i, j)] = 1;
                ++loops;
            }
        }
    }
    // a handful of small 2x2 pockets so not every space is a 1-cell corridor
    for (int k = 0; k < 6; ++k)
    {
        int i = 1 + 2 * (int)(rng() % ((nx - 3) / 2));
        int j = 1 + 2 * (int)(rng() % ((nz - 3) / 2));
        if (i + 1 < nx - 1 && j + 1 < nz - 1 && isOpen(i, j))
        {
            bool ok = !isOpen(i + 1, j + 1) || true;
            if (ok)
            {
                cells[idx(i + 1, j)] = 1;
                cells[idx(i, j + 1)] = 1;
                cells[idx(i + 1, j + 1)] = 1;
            }
        }
    }

    openCells = 0;
    for (auto c : cells) openCells += (c ? 1 : 0);

    // ---- 3. floor height field: random walk + smoothing -> ramps & slopes ----
    level.assign(nx * nz, 0.f);
    std::vector<int> seen(nx * nz, 0);

    // spawn: an open cell with at least two exits, as close to the centre as possible
    int bestIdx = -1;
    float bestKey = 1e9f;
    std::vector<int> spawnPool;
    for (int j = 1; j < nz - 1; ++j)
        for (int i = 1; i < nx - 1; ++i)
        {
            if (!isOpen(i, j) || degree(i, j) < 2) continue;
            float k = std::abs(i - nx * 0.5f) + std::abs(j - nz * 0.5f);
            if (k < bestKey - 1.5f) { bestKey = k; spawnPool.clear(); }
            if (k <= bestKey) spawnPool.push_back(idx(i, j));
        }
    if (spawnPool.empty()) spawnPool.push_back(idx(si, sj));
    bestIdx = spawnPool[rng() % spawnPool.size()];

    std::queue<int> q;
    level[bestIdx] = 0.f;
    seen[bestIdx] = 1;
    q.push(bestIdx);
    while (!q.empty())
    {
        int c = q.front();
        q.pop();
        int i = c % nx, j = c / nx;
        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (int d = 0; d < 4; ++d)
        {
            int ni = i + d4[d][0], nj = j + d4[d][1];
            if (!isOpen(ni, nj)) continue;
            int nidx = idx(ni, nj);
            if (seen[nidx]) continue;
            seen[nidx] = 1;
            int step = (int)(rng() % 3) - 1;              // -1, 0, +1
            float lv = level[c] + step * 1.45f;
            lv = std::max(-2.2f, std::min(2.2f, lv));
            level[nidx] = lv;
            q.push(nidx);
        }
    }

    // soften: a few averaging passes so ramps are walkable and not knife-edged
    for (int pass = 0; pass < 2; ++pass)
    {
        std::vector<float> smoothed = level;
        for (int j = 1; j < nz - 1; ++j)
            for (int i = 1; i < nx - 1; ++i)
            {
                if (!isOpen(i, j)) continue;
                float sum = level[idx(i, j)];
                int cnt = 1;
                const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (int d = 0; d < 4; ++d)
                {
                    int ni = i + d4[d][0], nj = j + d4[d][1];
                    if (isOpen(ni, nj)) { sum += level[idx(ni, nj)]; ++cnt; }
                }
                smoothed[idx(i, j)] = 0.45f * level[idx(i, j)] + 0.55f * (sum / cnt);
            }
        level.swap(smoothed);
    }

    minFloor = 1e9f;
    maxFloor = -1e9f;
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i)
            if (isOpen(i, j))
            {
                minFloor = std::min(minFloor, level[idx(i, j)]);
                maxFloor = std::max(maxFloor, level[idx(i, j)]);
            }

    // height field at grid vertices = mean of the walkable cells touching the vertex
    vh.assign((nx + 1) * (nz + 1), 0.f);
    for (int vj = 0; vj <= nz; ++vj)
        for (int vi = 0; vi <= nx; ++vi)
        {
            float sum = 0.f;
            int cnt = 0;
            for (int dj = -1; dj <= 0; ++dj)
                for (int di = -1; di <= 0; ++di)
                {
                    int ci = vi + di, cj = vj + dj;
                    if (isOpen(ci, cj)) { sum += level[idx(ci, cj)]; ++cnt; }
                }
            vh[vj * (nx + 1) + vi] = (cnt > 0) ? sum / cnt : level[bestIdx];
        }

    spawn = cellCenter(bestIdx % nx, bestIdx / nx);
    spawn.y = floorAt(spawn.x, spawn.z) + eyeHeight;

    // ---- 4. ceiling fixtures (each one is a real point light) ----
    for (int j = 1; j < nz - 1; ++j)
    {
        for (int i = 1; i < nx - 1; ++i)
        {
            if (!isOpen(i, j) || degree(i, j) < 2) continue;
            if ((rng() % 100) >= 48) continue;

            bool tooClose = false;
            for (const auto& L : lamps)
                if (std::abs(L.ci - i) + std::abs(L.cj - j) < 3 && L.mode != 2) { tooClose = true; break; }
            if (tooClose) continue;

            LampInfo L;
            L.ci = i; L.cj = j;
            L.pos = cellCenter(i, j);
            L.pos.y = ceilingY - 0.42f;
            L.axis = (isOpen(i - 1, j) || isOpen(i + 1, j)) ? 0 : 1;
            int roll = rng() % 100;
            L.mode = (roll < 12) ? 2 : ((roll < 34) ? 1 : 0);      // 12% dead, 22% flicker
            L.baseIntensity = 0.85f + (rng() % 1000) / 1000.f * 0.75f;
            // slight colour temperature spread: sickly fluorescent, some greener / colder
            float g = 0.88f + (rng() % 100) / 100.f * 0.09f;
            L.color = glm::vec3(1.0f, g, 0.66f + (rng() % 100) / 100.f * 0.10f);
            L.phase = (rng() % 1000) / 1000.f * 6.283f;
            if (L.mode == 2) L.baseIntensity = 0.02f;
            lamps.push_back(L);
        }
    }

    // ---- 5. clutter: cardboard boxes pushed against walls ----
    int crateCount = std::max(6, openCells / 16);
    for (int attempt = 0; attempt < crateCount * 8 && (int)crates.size() < crateCount; ++attempt)
    {
        int i = 1 + (int)(rng() % (nx - 2));
        int j = 1 + (int)(rng() % (nz - 2));
        if (!isOpen(i, j) || degree(i, j) > 2) continue;
        glm::vec3 c = cellCenter(i, j);
        if (glm::length(glm::vec2(c.x - spawn.x, c.z - spawn.z)) < 6.f) continue;

        // push the box against one of the closed neighbours
        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        int dir = -1;
        for (int k = 0; k < 4; ++k)
        {
            int d = (int)(rng() % 4);
            if (!isOpen(i + d4[d][0], j + d4[d][1])) { dir = d; break; }
        }
        if (dir < 0) continue;
        float off = 1.15f + (rng() % 100) / 100.f * 0.55f;
        c += glm::vec3(d4[dir][0], 0, d4[dir][1]) * (cellSize * 0.5f - off);
        float s = 0.45f + (rng() % 100) / 100.f * 0.5f;
        BoxProp b;
        b.center = glm::vec3(c.x, floorAt(c.x, c.z) + s * 0.5f, c.z);
        b.size = glm::vec3(s, s * 1.05f, s * (0.8f + (rng() % 100) / 100.f * 0.3f));
        b.yaw = (rng() % 100) / 100.f * 1.57f;
        crates.push_back(b);
    }

    // ---- 6. one dead end gets a lit EXIT plate (green, the only cool light) ----
    int signCell = -1;
    for (int j = 1; j < nz - 1 && signCell < 0; ++j)
        for (int i = 1; i < nx - 1; ++i)
            if (isOpen(i, j) && degree(i, j) == 1) { signCell = idx(i, j); break; }
    if (signCell >= 0)
    {
        int i = signCell % nx, j = signCell / nx;
        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (int d = 0; d < 4; ++d)
            if (!isOpen(i + d4[d][0], j + d4[d][1]))
            {
                SignProp s;
                s.pos = cellCenter(i, j) + glm::vec3(d4[d][0], 0, d4[d][1]) * (cellSize * 0.5f - 0.06f);
                s.pos.y = floorAt(s.pos.x, s.pos.z) + 2.15f;
                s.normal = glm::vec3(-d4[d][0], 0, -d4[d][1]);
                s.w = 0.62f; s.h = 0.26f;
                signs.push_back(s);
                break;
            }
    }

    // ---- 7. statistical report helpers ----
    junctions = deadEnds = 0;
    for (int j = 1; j < nz - 1; ++j)
        for (int i = 1; i < nx - 1; ++i)
        {
            if (!isOpen(i, j)) continue;
            int dg = degree(i, j);
            if (dg >= 3) ++junctions;
            if (dg == 1) ++deadEnds;
        }
    corridors = countCorridorRuns();

    entityPos = cellCenter(farthestDeadEnd(spawn) % nx, farthestDeadEnd(spawn) / nx);
    entityPos.y = floorAt(entityPos.x, entityPos.z);
}

int Maze::degree(int i, int j) const
{
    int d = 0;
    if (isOpen(i + 1, j)) ++d;
    if (isOpen(i - 1, j)) ++d;
    if (isOpen(i, j + 1)) ++d;
    if (isOpen(i, j - 1)) ++d;
    return d;
}

glm::vec3 Maze::cellCenter(int i, int j) const
{
    return glm::vec3((i + 0.5f) * cellSize, 0.f, (j + 0.5f) * cellSize);
}

int Maze::indexAt(float x, float z) const
{
    int i = (int)std::floor(x / cellSize);
    int j = (int)std::floor(z / cellSize);
    if (i < 0 || j < 0 || i >= nx || j >= nz) return -1;
    return j * nx + i;
}

float Maze::floorAt(float x, float z) const
{
    float gx = x / cellSize;
    float gz = z / cellSize;
    int i = (int)std::floor(gx);
    int j = (int)std::floor(gz);
    i = std::max(0, std::min(nx - 1, i));
    j = std::max(0, std::min(nz - 1, j));
    float u = std::max(0.f, std::min(1.f, gx - i));
    float v = std::max(0.f, std::min(1.f, gz - j));

    auto V = [&](int vi, int vj) { return vh[vj * (nx + 1) + vi]; };
    float h00 = V(i, j), h10 = V(i + 1, j), h01 = V(i, j + 1), h11 = V(i + 1, j + 1);
    // the floor quads are split along the 00-11 diagonal, sample the same planes
    if (u + v <= 1.f)
        return h00 + u * (h10 - h00) + v * (h01 - h00);
    return h11 + (1.f - u) * (h01 - h11) + (1.f - v) * (h10 - h11);
}

bool Maze::blocked(float x, float z, float radius) const
{
    float maxX = nx * cellSize, maxZ = nz * cellSize;
    if (x - radius < 0.f || z - radius < 0.f || x + radius > maxX || z + radius > maxZ)
        return true;

    int i0 = (int)std::floor((x - radius) / cellSize);
    int i1 = (int)std::floor((x + radius) / cellSize);
    int j0 = (int)std::floor((z - radius) / cellSize);
    int j1 = (int)std::floor((z + radius) / cellSize);
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i)
        {
            if (isOpen(i, j)) continue;
            float rx0 = i * cellSize, rz0 = j * cellSize;
            float cx = std::max(rx0, std::min(rx0 + cellSize, x));
            float cz = std::max(rz0, std::min(rz0 + cellSize, z));
            float dx = x - cx, dz = z - cz;
            if (dx * dx + dz * dz < radius * radius) return true;
        }

    // boxes are solid too
    for (const auto& b : crates)
    {
        float dx = x - b.center.x, dz = z - b.center.z;
        float c = std::cos(-b.yaw), s = std::sin(-b.yaw);
        float lx = dx * c - dz * s;
        float lz = dx * s + dz * c;
        float hx = b.size.x * 0.5f, hz = b.size.z * 0.5f;
        float ox = std::max(std::abs(lx) - hx, 0.f);
        float oz = std::max(std::abs(lz) - hz, 0.f);
        if (ox * ox + oz * oz < radius * radius) return true;
    }
    return false;
}

bool Maze::lineOfSight(const glm::vec3& a, const glm::vec3& b) const
{
    glm::vec2 pa(a.x, a.z), pb(b.x, b.z);
    glm::vec2 d = pb - pa;
    float len = glm::length(d);
    if (len < 0.01f) return true;
    int steps = (int)(len / 0.35f) + 1;
    for (int k = 1; k < steps; ++k)
    {
        float t = (float)k / steps;
        glm::vec2 p = pa + d * t;
        int idxc = indexAt(p.x, p.y);
        if (idxc < 0) return false;
        if (!cells[idxc]) return false;
    }
    return true;
}

std::vector<int> Maze::bfsOrder(int startIdx) const
{
    std::vector<int> order;
    std::vector<int> seen(nx * nz, 0);
    std::queue<int> q;
    q.push(startIdx);
    seen[startIdx] = 1;
    while (!q.empty())
    {
        int c = q.front();
        q.pop();
        order.push_back(c);
        int i = c % nx, j = c / nx;
        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (int d = 0; d < 4; ++d)
        {
            int ni = i + d4[d][0], nj = j + d4[d][1];
            if (!isOpen(ni, nj)) continue;
            int nidx = nj * nx + ni;
            if (seen[nidx]) continue;
            seen[nidx] = 1;
            q.push(nidx);
        }
    }
    return order;
}

int Maze::farthestDeadEnd(const glm::vec3& from) const
{
    int best = -1;
    float bestD = -1.f;
    for (int j = 1; j < nz - 1; ++j)
        for (int i = 1; i < nx - 1; ++i)
        {
            if (!isOpen(i, j) || degree(i, j) != 1) continue;
            glm::vec3 c = cellCenter(i, j);
            float d = glm::length(glm::vec2(c.x - from.x, c.z - from.z));
            if (d > bestD) { bestD = d; best = j * nx + i; }
        }
    if (best < 0) best = 0;
    return best;
}

int Maze::runLength(int ci, int cj, int axis, int dir) const
{
    int len = 0;
    int i = ci, j = cj;
    while (true)
    {
        i += (axis == 0 ? dir : 0);
        j += (axis == 1 ? dir : 0);
        if (!isOpen(i, j)) break;
        ++len;
        if (len > 60) break;
    }
    return len;
}

int Maze::countCorridorRuns() const
{
    int runs = 0;
    // horizontal straight runs, started where the cell behind is walled
    for (int j = 1; j < nz - 1; ++j)
        for (int i = 1; i < nx - 1; ++i)
        {
            if (!isOpen(i, j)) continue;
            if (isOpen(i - 1, j) || !isOpen(i + 1, j)) continue;
            int len = 1;
            int k = i + 1;
            while (isOpen(k, j)) { ++len; ++k; }
            if (len >= 2) ++runs;
        }
    for (int i = 1; i < nx - 1; ++i)
        for (int j = 1; j < nz - 1; ++j)
        {
            if (!isOpen(i, j)) continue;
            if (isOpen(i, j - 1) || !isOpen(i, j + 1)) continue;
            int len = 1;
            int k = j + 1;
            while (isOpen(i, k)) { ++len; ++k; }
            if (len >= 2) ++runs;
        }
    return runs;
}
