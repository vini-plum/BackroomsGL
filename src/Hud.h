#pragma once
#include "Maze.h"
#include <glm/glm.hpp>
#include <string>
#include <vector>

// Immediate-mode 2D overlay: minimap, HUD text and the procedural 5x7 bitmap font.
class Hud {
public:
    unsigned int vao = 0, vbo = 0, fontTex = 0;
    std::vector<float> batch;
    int W = 0, H = 0;

    void init();
    void begin(int w, int h);
    void rect(float x, float y, float w, float h, const glm::vec4& color);
    void text(float x, float y, float scale, const glm::vec4& color, const std::string& s);
    void minimap(const Maze& m, const glm::vec3& player, float yaw);
    void flush();
};
