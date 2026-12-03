#pragma once
#include "Maze.h"
#include <glm/glm.hpp>
#include <vector>
#include <cstdint>

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
    float     mat;     // 0 wall, 1 carpet, 2 ceiling, 3 lamp panel, 4 crate, 5 metal, 6 exit sign, 7 silhouette
    glm::vec3 emit;    // emissive colour (0 for most surfaces)
    glm::vec3 tint;
};

struct Mesh {
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    void quad(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3,
              const glm::vec3& n, const glm::vec2& uv0, const glm::vec2& uv1, float mat,
              const glm::vec3& emit = glm::vec3(0.f), const glm::vec3& tint = glm::vec3(1.f));
    void box(const glm::vec3& center, const glm::vec3& size, float yaw, float mat, const glm::vec3& tint);
};

Mesh buildStaticScene(const Maze& m);
Mesh buildSilhouette();
