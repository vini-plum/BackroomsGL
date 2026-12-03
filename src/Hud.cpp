#include "Hud.h"
#include <glad/glad.h>
#include <cmath>
#include <cstring>

// 5x7 bitmap glyphs, in the order "0123456789.-,:FPS"
static const char* kGlyphs[17][7] = {
    {"01110","10001","10001","10001","10001","10001","01110"}, // 0
    {"00100","01100","00100","00100","00100","00100","01110"}, // 1
    {"01110","10001","00001","00010","00100","01000","11111"}, // 2
    {"11111","00010","00100","00010","00001","10001","01110"}, // 3
    {"00010","00110","01010","10010","11111","00010","00010"}, // 4
    {"11111","10000","11110","00001","00001","10001","01110"}, // 5
    {"00110","01000","10000","11110","10001","10001","01110"}, // 6
    {"11111","00001","00010","00100","01000","01000","01000"}, // 7
    {"01110","10001","10001","01110","10001","10001","01110"}, // 8
    {"01110","10001","10001","01111","00001","00010","01100"}, // 9
    {"00000","00000","00000","00000","00000","01100","01100"}, // .
    {"00000","00000","00000","11111","00000","00000","00000"}, // -
    {"00000","00000","00000","00000","00110","00110","01000"}, // ,
    {"00000","01100","01100","00000","01100","01100","00000"}, // :
    {"11111","10000","10000","11110","10000","10000","10000"}, // F
    {"11110","10001","10001","11110","10000","10000","10000"}, // P
    {"01111","10000","10000","01110","00001","00001","11110"}  // S
};

static const int CELLS = 18;          // 17 glyphs + one solid white cell
static const int CELL_W = 6, CELL_H = 8;

void Hud::init()
{
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, 6 * 1024 * 1024, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(4 * sizeof(float)));
    glBindVertexArray(0);

    // build the bitmap atlas procedurally (no font files anywhere)
    std::vector<unsigned char> px(CELLS * CELL_W * CELL_H * 4, 0);
    auto setPx = [&](int x, int y, unsigned char a) {
        if (x < 0 || y < 0 || x >= CELLS * CELL_W || y >= CELL_H) return;
        int o = (y * CELLS * CELL_W + x) * 4;
        px[o + 0] = 255; px[o + 1] = 255; px[o + 2] = 255; px[o + 3] = a;
    };
    for (int g = 0; g < 17; ++g)
    {
        int baseX = g * CELL_W;
        for (int dr = 0; dr < 7; ++dr)
        {
            int gr = 6 - dr;                    // write bottom row first (GL origin is bottom-left)
            const char* row = kGlyphs[g][gr];
            for (int c = 0; c < 5; ++c)
                if (row[c] == '1') setPx(baseX + c, dr, 255);
        }
    }
    for (int y = 0; y < CELL_H; ++y)
        for (int x = 0; x < CELL_W; ++x)
            setPx(17 * CELL_W + x, y, 255);

    glGenTextures(1, &fontTex);
    glBindTexture(GL_TEXTURE_2D, fontTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, CELLS * CELL_W, CELL_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void Hud::begin(int w, int h) { W = w; H = h; batch.clear(); }

void Hud::rect(float x, float y, float w, float h, const glm::vec4& color)
{
    // solid rect borrows the fully-white atlas cell
    float u0 = (17 * CELL_W + 0.5f) / (float)(CELLS * CELL_W);
    float v0 = 0.02f, v1 = 0.98f;
    float u1 = u0;
    float quad[6][8] = {
        {x,     y,     u0, v0, color.r, color.g, color.b, color.a},
        {x + w, y,     u1, v0, color.r, color.g, color.b, color.a},
        {x + w, y + h, u1, v1, color.r, color.g, color.b, color.a},
        {x,     y,     u0, v0, color.r, color.g, color.b, color.a},
        {x + w, y + h, u1, v1, color.r, color.g, color.b, color.a},
        {x,     y + h, u0, v1, color.r, color.g, color.b, color.a},
    };
    for (auto& v : quad) batch.insert(batch.end(), v, v + 8);
}

void Hud::text(float x, float y, float scale, const glm::vec4& color, const std::string& s)
{
    static const std::string order = "0123456789.-,:FPS";
    float gw = 5.f * scale, gh = 7.f * scale, adv = 6.f * scale;
    float cx = x;
    for (char ch : s)
    {
        size_t g = order.find(ch);
        if (g != std::string::npos)
        {
            float u0 = (g * CELL_W) / (float)(CELLS * CELL_W);
            float u1 = (g * CELL_W + 5.f) / (float)(CELLS * CELL_W);
            float v0 = 7.f / CELL_H, v1 = 0.0f;   // row 0 of the atlas holds the glyph bottom
            float quad[6][8] = {
                {cx,        y,      u0, v0, color.r, color.g, color.b, color.a},
                {cx + gw,   y,      u1, v0, color.r, color.g, color.b, color.a},
                {cx + gw,   y + gh, u1, v1, color.r, color.g, color.b, color.a},
                {cx,        y,      u0, v0, color.r, color.g, color.b, color.a},
                {cx + gw,   y + gh, u1, v1, color.r, color.g, color.b, color.a},
                {cx,        y + gh, u0, v1, color.r, color.g, color.b, color.a},
            };
            for (auto& v : quad) batch.insert(batch.end(), v, v + 8);
        }
        cx += adv;
    }
}

void Hud::minimap(const Maze& m, const glm::vec3& player, float yaw)
{
    float size = std::min(230.0f, (float)W * 0.25f);
    float margin = 18.f;
    float x0 = W - size - margin, y0 = margin;
    float cw = size / (float)m.nx;
    float ch = size / (float)m.nz;

    // frame + dark backing
    rect(x0 - 8, y0 - 8, size + 16, size + 16, glm::vec4(0.02f, 0.02f, 0.018f, 0.80f));
    rect(x0 - 8, y0 - 8, size + 16, 2, glm::vec4(0.62f, 0.56f, 0.32f, 0.85f));
    rect(x0 - 8, y0 + size + 6, size + 16, 2, glm::vec4(0.62f, 0.56f, 0.32f, 0.85f));
    rect(x0 - 8, y0 - 8, 2, size + 16, glm::vec4(0.62f, 0.56f, 0.32f, 0.85f));
    rect(x0 + size + 6, y0 - 8, 2, size + 16, glm::vec4(0.62f, 0.56f, 0.32f, 0.85f));

    for (int j = 0; j < m.nz; ++j)
        for (int i = 0; i < m.nx; ++i)
        {
            if (!m.isOpen(i, j)) continue;
            float shade = 0.42f + 0.10f * ((i + j) % 2 ? 1.f : 0.f);
            rect(x0 + i * cw, y0 + j * ch, cw + 0.4f, ch + 0.4f,
                 glm::vec4(shade * 1.10f, shade * 1.02f, shade * 0.58f, 0.92f));
        }

    for (const auto& L : m.lamps)
    {
        float px = x0 + (L.ci + 0.5f) * cw, py = y0 + (L.cj + 0.5f) * ch;
        if (L.mode == 2)
            rect(px - 1.5f, py - 1.5f, 3.f, 3.f, glm::vec4(0.20f, 0.16f, 0.10f, 0.9f));
        else
            rect(px - 1.5f, py - 1.5f, 3.f, 3.f, glm::vec4(1.0f, 0.86f, 0.48f, 0.95f));
    }

    float px = x0 + (player.x / m.cellSize) * cw;
    float py = y0 + (player.z / m.cellSize) * ch;
    // heading tick
    float dx = std::cos(glm::radians(yaw)), dz = std::sin(glm::radians(yaw));
    for (int k = 1; k <= 5; ++k)
        rect(px + dx * k * 2.4f - 1.2f, py + dz * k * 2.4f - 1.2f, 2.4f, 2.4f,
             glm::vec4(0.95f, 0.35f, 0.25f, 0.95f));
    rect(px - 2.5f, py - 2.5f, 5.f, 5.f, glm::vec4(0.98f, 0.95f, 0.85f, 1.0f));
}

void Hud::flush()
{
    if (batch.empty()) return;
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)batch.size() * sizeof(float), batch.data());
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(batch.size() / 8));
    glBindVertexArray(0);
    batch.clear();
}
