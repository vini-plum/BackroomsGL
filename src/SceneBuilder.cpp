#include "SceneBuilder.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>

void Mesh::quad(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3,
                const glm::vec3& n, const glm::vec2& uv0, const glm::vec2& uv1, float mat,
                const glm::vec3& emit, const glm::vec3& tint)
{
    uint32_t base = (uint32_t)verts.size();
    float u0 = uv0.x, v0 = uv0.y, u1 = uv1.x, v1 = uv1.y;
    Vertex a{p0, n, {u0, v0}, mat, emit, tint};
    Vertex b{p1, n, {u1, v0}, mat, emit, tint};
    Vertex c{p2, n, {u1, v1}, mat, emit, tint};
    Vertex d{p3, n, {u0, v1}, mat, emit, tint};
    verts.push_back(a); verts.push_back(b); verts.push_back(c); verts.push_back(d);
    idx.push_back(base + 0); idx.push_back(base + 1); idx.push_back(base + 2);
    idx.push_back(base + 0); idx.push_back(base + 2); idx.push_back(base + 3);
}

void Mesh::box(const glm::vec3& center, const glm::vec3& size, float yaw, float mat, const glm::vec3& tint)
{
    float c = std::cos(yaw), s = std::sin(yaw);
    auto warp = [&](const glm::vec3& p) {
        glm::vec3 q = p - center;
        return center + glm::vec3(q.x * c - q.z * s, q.y, q.x * s + q.z * c);
    };
    glm::vec3 h = size * 0.5f;
    // 8 corners
    glm::vec3 c000(-h.x, -h.y, -h.z), c100(h.x, -h.y, -h.z), c110(h.x, h.y, -h.z), c010(-h.x, h.y, -h.z);
    glm::vec3 c001(-h.x, -h.y, h.z), c101(h.x, -h.y, h.z), c111(h.x, h.y, h.z), c011(-h.x, h.y, h.z);
    glm::vec3 P000 = warp(center + c000), P100 = warp(center + c100), P110 = warp(center + c110), P010 = warp(center + c010);
    glm::vec3 P001 = warp(center + c001), P101 = warp(center + c101), P111 = warp(center + c111), P011 = warp(center + c011);
    glm::vec3 nf(0, 0, 1), nb(0, 0, -1);
    nf = glm::vec3(nf.x * c - nf.z * s, 0, nf.x * s + nf.z * c);
    nb = -nf;
    glm::vec3 nr(1, 0, 0); nr = glm::vec3(nr.x * c - nr.z * s, 0, nr.x * s + nr.z * c);
    glm::vec3 nl = -nr;
    quad(P001, P101, P111, P011, nf, {0, 0}, {1, 1}, mat, glm::vec3(0.f), tint);   // +z
    quad(P100, P000, P010, P110, nb, {0, 0}, {1, 1}, mat, glm::vec3(0.f), tint);   // -z
    quad(P101, P100, P110, P111, nr, {0, 0}, {1, 1}, mat, glm::vec3(0.f), tint);   // +x
    quad(P000, P001, P011, P010, nl, {0, 0}, {1, 1}, mat, glm::vec3(0.f), tint);   // -x
    quad(P010, P011, P111, P110, glm::vec3(0, 1, 0), {0, 0}, {1, 1}, mat, glm::vec3(0.f), tint); // top
    quad(P000, P100, P101, P001, glm::vec3(0, -1, 0), {0, 0}, {1, 1}, mat, glm::vec3(0.f), tint); // bottom
}

Mesh buildStaticScene(const Maze& m)
{
    Mesh mesh;
    const float S = m.cellSize;
    auto VH = [&](int vi, int vj) { return m.vh[vj * (m.nx + 1) + vi]; };

    for (int j = 0; j < m.nz; ++j)
        for (int i = 0; i < m.nx; ++i)
        {
            if (!m.isOpen(i, j)) continue;

            float x0 = i * S, x1 = (i + 1) * S, z0 = j * S, z1 = (j + 1) * S;
            float h00 = VH(i, j), h10 = VH(i + 1, j), h01 = VH(i, j + 1), h11 = VH(i + 1, j + 1);

            // ---- carpet / floor slab: two triangles taken from the same corners as floorAt() ----
            mesh.quad(glm::vec3(x0, h00, z0), glm::vec3(x1, h10, z0),
                      glm::vec3(x1, h11, z1), glm::vec3(x0, h01, z1),
                      glm::vec3(0, 1, 0), {x0 / 2.4f, z0 / 2.4f}, {x1 / 2.4f, z1 / 2.4f}, 1.f);

            // ---- ceiling tiles ----
            mesh.quad(glm::vec3(x0, m.ceilingY, z0), glm::vec3(x1, m.ceilingY, z0),
                      glm::vec3(x1, m.ceilingY, z1), glm::vec3(x0, m.ceilingY, z1),
                      glm::vec3(0, -1, 0), {x0 / 1.2f, z0 / 1.2f}, {x1 / 1.2f, z1 / 1.2f}, 2.f);

            // ---- walls where the neighbour is solid, bottom follows the height field ----
            if (!m.isOpen(i + 1, j))
                mesh.quad(glm::vec3(x1, VH(i + 1, j), z0), glm::vec3(x1, VH(i + 1, j + 1), z1),
                          glm::vec3(x1, m.ceilingY, z1), glm::vec3(x1, m.ceilingY, z0),
                          glm::vec3(-1, 0, 0), {z0 / 2.4f, 0.f}, {z1 / 2.4f, m.ceilingY / 2.4f}, 0.f);
            if (!m.isOpen(i - 1, j))
                mesh.quad(glm::vec3(x0, VH(i, j + 1), z1), glm::vec3(x0, VH(i, j), z0),
                          glm::vec3(x0, m.ceilingY, z0), glm::vec3(x0, m.ceilingY, z1),
                          glm::vec3(1, 0, 0), {z1 / 2.4f, 0.f}, {z0 / 2.4f, m.ceilingY / 2.4f}, 0.f);
            if (!m.isOpen(i, j + 1))
                mesh.quad(glm::vec3(x1, VH(i + 1, j + 1), z1), glm::vec3(x0, VH(i, j + 1), z1),
                          glm::vec3(x0, m.ceilingY, z1), glm::vec3(x1, m.ceilingY, z1),
                          glm::vec3(0, 0, -1), {x1 / 2.4f, 0.f}, {x0 / 2.4f, m.ceilingY / 2.4f}, 0.f);
            if (!m.isOpen(i, j - 1))
                mesh.quad(glm::vec3(x0, VH(i, j), z0), glm::vec3(x1, VH(i + 1, j), z0),
                          glm::vec3(x1, m.ceilingY, z0), glm::vec3(x0, m.ceilingY, z0),
                          glm::vec3(0, 0, 1), {x0 / 2.4f, 0.f}, {x1 / 2.4f, m.ceilingY / 2.4f}, 0.f);
        }

    // ---- fluorescent fixtures: dark housing + emissive diffuser panel ----
    for (const auto& L : m.lamps)
    {
        float hw = (L.axis == 0) ? 0.92f : 0.24f;
        float hd = (L.axis == 0) ? 0.24f : 0.92f;
        mesh.box(glm::vec3(L.pos.x, m.ceilingY - 0.05f, L.pos.z),
                 glm::vec3(hw * 2.f, 0.10f, hd * 2.f), 0.f, 5.f, glm::vec3(0.55f, 0.55f, 0.52f));

        float pw = (L.axis == 0) ? 0.82f : 0.16f;
        float pd = (L.axis == 0) ? 0.16f : 0.82f;
        glm::vec3 e = L.color * (L.mode == 2 ? 0.03f : 3.2f) * (L.baseIntensity > 0.2f ? 1.f : 1.f);
        mesh.quad(glm::vec3(L.pos.x - pw, m.ceilingY - 0.11f, L.pos.z - pd),
                  glm::vec3(L.pos.x + pw, m.ceilingY - 0.11f, L.pos.z - pd),
                  glm::vec3(L.pos.x + pw, m.ceilingY - 0.11f, L.pos.z + pd),
                  glm::vec3(L.pos.x - pw, m.ceilingY - 0.11f, L.pos.z + pd),
                  glm::vec3(0, -1, 0), {0.f, 0.f}, {1.f, 1.f}, 3.f, e, glm::vec3(1.f));
    }

    // ---- cardboard boxes ----
    for (const auto& b : m.crates)
        mesh.box(b.center, b.size, b.yaw, 4.f, glm::vec3(1.f));

    // ---- green EXIT plate ----
    for (const auto& s : m.signs)
    {
        glm::vec3 up(0, 1, 0);
        glm::vec3 right = glm::normalize(glm::cross(up, s.normal));
        glm::vec3 halfR = right * (s.w * 0.5f);
        glm::vec3 halfU = up * (s.h * 0.5f);
        mesh.quad(s.pos - halfR - halfU, s.pos + halfR - halfU, s.pos + halfR + halfU, s.pos - halfR + halfU,
                  s.normal, {0.f, 0.f}, {1.f, 1.f}, 6.f, glm::vec3(0.10f, 0.75f, 0.34f), glm::vec3(1.f));
    }

    return mesh;
}

Mesh buildSilhouette()
{
    Mesh mesh;
    const glm::vec3 dark(0.f);
    // head
    {
        const int seg = 10, rings = 6;
        float r = 0.118f, cy = 1.66f;
        for (int ri = 0; ri < rings; ++ri)
        {
            float a0 = 3.14159f * ri / rings, a1 = 3.14159f * (ri + 1) / rings;
            for (int si = 0; si < seg; ++si)
            {
                float b0 = 6.28318f * si / seg, b1 = 6.28318f * (si + 1) / seg;
                glm::vec3 p00(r * std::sin(a0) * std::cos(b0), cy + r * std::cos(a0), r * std::sin(a0) * std::sin(b0));
                glm::vec3 p10(r * std::sin(a1) * std::cos(b0), cy + r * std::cos(a1), r * std::sin(a1) * std::sin(b0));
                glm::vec3 p11(r * std::sin(a1) * std::cos(b1), cy + r * std::cos(a1), r * std::sin(a1) * std::sin(b1));
                glm::vec3 p01(r * std::sin(a0) * std::cos(b1), cy + r * std::cos(a0), r * std::sin(a0) * std::sin(b1));
                glm::vec3 n = glm::normalize(((p00 + p10 + p11 + p01) * 0.25f - glm::vec3(0, cy, 0)));
                mesh.quad(p00, p10, p11, p01, n, {0, 0}, {1, 1}, 7.f, dark, glm::vec3(1.f));
            }
        }
    }
    // torso / hips / limbs (thin, unnaturally tall)
    mesh.box(glm::vec3(0, 1.22f, 0), glm::vec3(0.34f, 0.62f, 0.20f), 0.f, 7.f, glm::vec3(1.f));
    mesh.box(glm::vec3(0, 0.86f, 0), glm::vec3(0.30f, 0.26f, 0.18f), 0.f, 7.f, glm::vec3(1.f));
    mesh.box(glm::vec3(-0.085f, 0.42f, 0), glm::vec3(0.13f, 0.86f, 0.14f), 0.f, 7.f, glm::vec3(1.f));
    mesh.box(glm::vec3(0.085f, 0.42f, 0), glm::vec3(0.13f, 0.86f, 0.14f), 0.f, 7.f, glm::vec3(1.f));
    mesh.box(glm::vec3(-0.225f, 1.16f, 0), glm::vec3(0.10f, 0.62f, 0.12f), 0.f, 7.f, glm::vec3(1.f));
    mesh.box(glm::vec3(0.225f, 1.16f, 0), glm::vec3(0.10f, 0.62f, 0.12f), 0.f, 7.f, glm::vec3(1.f));
    // neck
    mesh.box(glm::vec3(0, 1.53f, 0), glm::vec3(0.10f, 0.14f, 0.10f), 0.f, 7.f, glm::vec3(1.f));
    return mesh;
}
