#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#else
#include <limits.h>
#include <unistd.h>
#endif

#include <GLFW/glfw3.h>

#include <stugx_game/Game.h>
#include <stugx_game/Types.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <cstdint>

namespace stugx_game {
namespace {

// 外部资源都按“不可信输入”处理：坏贴图或坏 TSV 不能让程序申请超大内存。
constexpr std::uintmax_t MaxSqtexBytes = 64ull * 1024ull * 1024ull;
constexpr int MaxTextureDimension = 4096;
constexpr std::size_t MaxTsvLineBytes = 64ull * 1024ull;
constexpr std::size_t MaxTopics = 500;
constexpr std::size_t MaxQuestionsPerTopic = 8;
constexpr float HallWorldW = 1920.0f;
constexpr float HallWorldH = 1200.0f;
constexpr float HallCameraFocusY = 510.0f;

Color bg{0.055f, 0.062f, 0.080f, 1};
Color panel{0.105f, 0.125f, 0.165f, 0.96f};
Color panel2{0.155f, 0.185f, 0.245f, 0.98f};
Color panel3{0.070f, 0.082f, 0.110f, 0.98f};
Color white{0.92f, 0.95f, 0.98f, 1};
Color muted{0.52f, 0.56f, 0.64f, 1};
Color gold{0.95f, 0.73f, 0.30f, 1};
Color blue{0.24f, 0.54f, 0.93f, 1};
Color cyan{0.28f, 0.78f, 0.88f, 1};
Color green{0.27f, 0.74f, 0.45f, 1};
Color red{0.88f, 0.25f, 0.22f, 1};
Color purple{0.58f, 0.42f, 0.86f, 1};
Color black{0.02f, 0.02f, 0.025f, 1};

// 获取当前可执行文件所在目录。打包后 exe 会优先从同目录寻找 assets。
std::filesystem::path executableDir() {
#if defined(_WIN32)
    std::array<char, MAX_PATH> buffer{};
    const DWORD len = GetModuleFileNameA(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (len > 0 && len < buffer.size()) return std::filesystem::path(buffer.data()).parent_path();
#elif defined(__APPLE__)
    std::array<char, 4096> buffer{};
    uint32_t size = static_cast<uint32_t>(buffer.size());
    if (_NSGetExecutablePath(buffer.data(), &size) == 0) return std::filesystem::weakly_canonical(buffer.data()).parent_path();
#else
    std::array<char, PATH_MAX> buffer{};
    const ssize_t len = readlink("/proc/self/exe", buffer.data(), buffer.size() - 1);
    if (len > 0) {
        buffer[static_cast<std::size_t>(len)] = '\0';
        return std::filesystem::path(buffer.data()).parent_path();
    }
#endif
    return std::filesystem::current_path();
}

// 判断一个目录是否真的是资源目录：必须存在题库 TSV。
bool validAssetDir(const std::filesystem::path& p) {
    return std::filesystem::exists(p / "data" / "learning.tsv");
}

// 按“便携包目录 -> build 目录 -> 当前工作目录 -> CMake 源码目录”的顺序查找资源。
std::string discoverAssetDir() {
    const auto exe = executableDir();
    const std::array<std::filesystem::path, 5> candidates = {
        exe / "assets",
        exe.parent_path() / "assets",
        exe.parent_path().parent_path() / "assets",
        std::filesystem::current_path() / "assets",
        std::filesystem::path(SKILL_QUEST_ASSET_DIR)
    };
    for (const auto& p : candidates) {
        if (validAssetDir(p)) return p.generic_string();
    }
    return std::filesystem::path(SKILL_QUEST_ASSET_DIR).generic_string();
}

// 资源目录只解析一次，避免每帧重复访问文件系统。
const std::string& assetDir() {
    static const std::string dir = discoverAssetDir();
    return dir;
}

bool contains(Rect r, double x, double y) {
    return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
}

float distance(float ax, float ay, float bx, float by) {
    const float dx = ax - bx;
    const float dy = ay - by;
    return std::sqrt(dx * dx + dy * dy);
}

float clampf(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

float screenX(const App& app, float worldX) {
    return worldX - app.cameraX;
}

float screenY(const App& app, float worldY) {
    return worldY - app.cameraY;
}

Rect screenRect(const App& app, Rect worldRect) {
    return {worldRect.x - app.cameraX, worldRect.y - app.cameraY, worldRect.w, worldRect.h};
}

float hallDepthScale(float y) {
    const float t = clampf((y - 310.0f) / 760.0f, 0.0f, 1.0f);
    return 0.74f + t * 0.58f;
}

std::string upper(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

void setColor(Color c) { glColor4f(c.r, c.g, c.b, c.a); }

void rect(Rect r, Color c) {
    setColor(c);
    glBegin(GL_QUADS);
    glVertex2f(r.x, r.y);
    glVertex2f(r.x + r.w, r.y);
    glVertex2f(r.x + r.w, r.y + r.h);
    glVertex2f(r.x, r.y + r.h);
    glEnd();
}

void frame(Rect r, Color c, float t = 2) {
    rect({r.x, r.y, r.w, t}, c);
    rect({r.x, r.y + r.h - t, r.w, t}, c);
    rect({r.x, r.y, t, r.h}, c);
    rect({r.x + r.w - t, r.y, t, r.h}, c);
}

void line(float x1, float y1, float x2, float y2, Color c, float width = 3) {
    setColor(c);
    glLineWidth(width);
    glBegin(GL_LINES);
    glVertex2f(x1, y1);
    glVertex2f(x2, y2);
    glEnd();
    glLineWidth(1);
}

void quad(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, Color c) {
    setColor(c);
    glBegin(GL_QUADS);
    glVertex2f(x1, y1);
    glVertex2f(x2, y2);
    glVertex2f(x3, y3);
    glVertex2f(x4, y4);
    glEnd();
}

void circle(float cx, float cy, float radius, Color c, int segments = 48) {
    setColor(c);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(cx, cy);
    for (int i = 0; i <= segments; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(segments) * 6.2831853f;
        glVertex2f(cx + std::cos(a) * radius, cy + std::sin(a) * radius);
    }
    glEnd();
}

const std::array<unsigned char, 7>& glyph(char c) {
    static const std::array<unsigned char, 7> blank{0,0,0,0,0,0,0};
    static const std::map<char, std::array<unsigned char, 7>> font = {
        {'A',{14,17,17,31,17,17,17}}, {'B',{30,17,17,30,17,17,30}},
        {'C',{14,17,16,16,16,17,14}}, {'D',{30,17,17,17,17,17,30}},
        {'E',{31,16,16,30,16,16,31}}, {'F',{31,16,16,30,16,16,16}},
        {'G',{14,17,16,23,17,17,15}}, {'H',{17,17,17,31,17,17,17}},
        {'I',{14,4,4,4,4,4,14}}, {'J',{7,2,2,2,18,18,12}},
        {'K',{17,18,20,24,20,18,17}}, {'L',{16,16,16,16,16,16,31}},
        {'M',{17,27,21,21,17,17,17}}, {'N',{17,25,21,19,17,17,17}},
        {'O',{14,17,17,17,17,17,14}}, {'P',{30,17,17,30,16,16,16}},
        {'Q',{14,17,17,17,21,18,13}}, {'R',{30,17,17,30,20,18,17}},
        {'S',{15,16,16,14,1,1,30}}, {'T',{31,4,4,4,4,4,4}},
        {'U',{17,17,17,17,17,17,14}}, {'V',{17,17,17,17,17,10,4}},
        {'W',{17,17,17,21,21,21,10}}, {'X',{17,17,10,4,10,17,17}},
        {'Y',{17,17,10,4,4,4,4}}, {'Z',{31,1,2,4,8,16,31}},
        {'0',{14,17,19,21,25,17,14}}, {'1',{4,12,4,4,4,4,14}},
        {'2',{14,17,1,2,4,8,31}}, {'3',{30,1,1,14,1,1,30}},
        {'4',{2,6,10,18,31,2,2}}, {'5',{31,16,30,1,1,17,14}},
        {'6',{6,8,16,30,17,17,14}}, {'7',{31,1,2,4,8,8,8}},
        {'8',{14,17,17,14,17,17,14}}, {'9',{14,17,17,15,1,2,12}},
        {' ',{0,0,0,0,0,0,0}}, {'.',{0,0,0,0,0,12,12}},
        {',',{0,0,0,0,0,12,8}}, {'?',{14,17,1,2,4,0,4}},
        {'!',{4,4,4,4,4,0,4}}, {':',{0,12,12,0,12,12,0}},
        {';',{0,0,0,31,0,0,0}}, {'-',{0,0,0,31,0,0,0}},
        {'+',{0,4,4,31,4,4,0}}, {'/',{1,2,2,4,8,8,16}},
        {'(',{2,4,8,8,8,4,2}}, {')',{8,4,2,2,2,4,8}},
        {'[',{14,8,8,8,8,8,14}}, {']',{14,2,2,2,2,2,14}},
        {'<',{2,4,8,16,8,4,2}}, {'>',{8,4,2,1,2,4,8}},
        {'=',{0,0,31,0,31,0,0}}, {'*',{0,21,14,31,14,21,0}},
        {'_',{0,0,0,0,0,0,31}}, {'&',{0,4,10,4,21,18,13}},
        {'#',{10,31,10,10,31,10,0}}, {'\'',{4,4,8,0,0,0,0}},
        {'"',{10,10,20,0,0,0,0}}, {'{',{2,4,4,8,4,4,2}},
        {'}',{8,4,4,2,4,4,8}}, {'|',{4,4,4,4,4,4,4}}
    };
    auto it = font.find(c);
    return it == font.end() ? blank : it->second;
}

void text(float x, float y, const std::string& raw, float scale, Color c) {
    const std::string s = upper(raw);
    for (std::size_t i = 0; i < s.size(); ++i) {
        const auto& g = glyph(s[i]);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if ((g[row] >> (4 - col)) & 1U) {
                    rect({x + static_cast<float>(i) * 6 * scale + col * scale, y + row * scale, scale, scale}, c);
                }
            }
        }
    }
}

void centeredText(float cx, float y, const std::string& s, float scale, Color c) {
    text(cx - static_cast<float>(s.size()) * 6 * scale * 0.5f, y, s, scale, c);
}

std::vector<std::string> wrap(const std::string& raw, std::size_t maxChars) {
    std::stringstream ss(raw);
    std::vector<std::string> out;
    std::string word;
    std::string cur;
    while (ss >> word) {
        if (!cur.empty() && cur.size() + 1 + word.size() > maxChars) {
            out.push_back(cur);
            cur.clear();
        }
        if (!cur.empty()) cur += " ";
        cur += word;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

// 将 TSV 的一行按制表符拆分。外部题库使用 TSV，避免题目代码里的逗号、分号干扰解析。
std::vector<std::string> splitTab(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : line) {
        if (c == '\t') {
            out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    out.push_back(cur);
    return out;
}

std::vector<std::string> splitChar(const std::string& line, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : line) {
        if (c == sep) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    out.push_back(cur);
    return out;
}

int languageOrder(const std::string& lang) {
    if (lang == "C") return 0;
    if (lang == "CPP") return 1;
    if (lang == "GO") return 2;
    if (lang == "JAVA") return 3;
    if (lang == "CS") return 4;
    return 99;
}

std::vector<int> topicIndices(const App& app, const std::string& lang) {
    std::vector<int> ids;
    for (int i = 0; i < static_cast<int>(app.topics.size()); ++i) {
        if (app.topics[static_cast<std::size_t>(i)].language == lang) ids.push_back(i);
    }
    return ids;
}

// 玩家脚下用一个小矩形做碰撞盒。低机位大厅里只让“脚底”参与碰撞，
// 避免角色头发或立绘上半身碰到桌面就被卡住。
bool footBoxHits(Rect a, Rect b) {
    return a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;
}

std::vector<Rect> hallObstacles() {
    return {
        {0, 0, HallWorldW, 360},         // 后墙和上方书架
        {0, 1095, HallWorldW, 105},      // 前景栏杆
        {0, 0, 130, HallWorldH},         // 左侧墙体
        {1790, 0, 130, HallWorldH},      // 右侧墙体
        {146, 390, 86, 260},             // 左前柱
        {1688, 390, 86, 260},            // 右前柱
        {555, 365, 90, 235},             // 左内柱
        {1275, 365, 90, 235},            // 右内柱
        {260, 505, 390, 205},            // 左上桌
        {1270, 505, 390, 205},           // 右上桌
        {280, 820, 275, 170},            // 左下桌
        {1365, 820, 275, 170},           // 右下桌
        {760, 890, 400, 170}             // 前方中央桌
    };
}

bool hallBlocked(const App& app, float x, float y) {
    const Rect foot{x - 16.0f, y - 12.0f, 32.0f, 20.0f};

    // 可走区域按透视做成梯形：越靠后越窄，越靠近镜头越宽。
    if (y < 365.0f || y > 1092.0f) return true;
    const float t = clampf((y - 365.0f) / 727.0f, 0.0f, 1.0f);
    const float left = 360.0f + (86.0f - 360.0f) * t;
    const float right = HallWorldW - left;
    if (x < left || x > right) return true;

    for (const Rect& o : hallObstacles()) {
        if (footBoxHits(foot, o)) return true;
    }
    for (const auto& npc : app.npcs) {
        if (distance(x, y, npc.x, npc.y) < 48.0f) return true;
    }
    return false;
}

bool button(App& app, Rect r, const std::string& label, bool clicked, Color base = panel2) {
    const bool hot = contains(r, app.mouseX, app.mouseY);
    const Color c = hot ? Color{std::min(base.r + 0.06f, 1.0f), std::min(base.g + 0.06f, 1.0f), std::min(base.b + 0.06f, 1.0f), base.a} : base;
    rect(r, c);
    frame(r, hot ? gold : muted, 2);
    centeredText(r.x + r.w * 0.5f, r.y + r.h * 0.5f - 9, label, 2.2f, white);
    return clicked && hot;
}

Texture loadSqtex(const std::string& path) {
    std::error_code ec;
    const auto fileSize = std::filesystem::file_size(path, ec);
    if (!ec && fileSize > MaxSqtexBytes) {
        std::cerr << "Texture too large, skipped: " << path << '\n';
        return {};
    }

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::cerr << "Missing texture: " << path << '\n';
        return {};
    }
    std::string magic;
    int w = 0;
    int h = 0;
    in >> magic >> w >> h;
    in.get();
    if (magic != "SQTEX" || w <= 0 || h <= 0 || w > MaxTextureDimension || h > MaxTextureDimension) {
        std::cerr << "Invalid texture header, skipped: " << path << '\n';
        return {};
    }

    const auto pixelBytes = static_cast<std::uint64_t>(w) * static_cast<std::uint64_t>(h) * 4ull;
    if (pixelBytes > MaxSqtexBytes) {
        std::cerr << "Texture allocation too large, skipped: " << path << '\n';
        return {};
    }

    std::vector<unsigned char> pixels(static_cast<std::size_t>(pixelBytes));
    in.read(reinterpret_cast<char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
    if (!in) {
        std::cerr << "Texture data truncated, skipped: " << path << '\n';
        return {};
    }

    Texture t;
    t.w = w;
    t.h = h;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}

void image(const Texture& t, Rect r, bool flipX = false) {
    if (!t.id) return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glColor4f(1, 1, 1, 1);
    const float u0 = flipX ? 1.0f : 0.0f;
    const float u1 = flipX ? 0.0f : 1.0f;
    glBegin(GL_QUADS);
    glTexCoord2f(u0, 0); glVertex2f(r.x, r.y);
    glTexCoord2f(u1, 0); glVertex2f(r.x + r.w, r.y);
    glTexCoord2f(u1, 1); glVertex2f(r.x + r.w, r.y + r.h);
    glTexCoord2f(u0, 1); glVertex2f(r.x, r.y + r.h);
    glEnd();
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
}

Texture& texture(App& app, const std::string& name) {
    auto it = app.tex.find(name);
    if (it == app.tex.end() || it->second.id == 0) {
        app.tex[name] = loadSqtex(assetDir() + "/" + name);
    }
    return app.tex[name];
}

void tex(App& app, const std::string& name, Rect r, bool flipX = false) {
    image(texture(app, name), r, flipX);
}

void texAt(App& app, const std::string& name, float x, float y, float scale = 1.0f) {
    Texture& t = texture(app, name);
    image(t, {x, y, static_cast<float>(t.w) * scale, static_cast<float>(t.h) * scale});
}

void texCentered(App& app, const std::string& name, float cx, float y, float scale = 1.0f) {
    Texture& t = texture(app, name);
    image(t, {cx - static_cast<float>(t.w) * scale * 0.5f, y, static_cast<float>(t.w) * scale, static_cast<float>(t.h) * scale});
}

bool jpButton(App& app, Rect r, const std::string& labelTex, bool clicked, Color base = panel2) {
    const bool hot = contains(r, app.mouseX, app.mouseY);
    const Color c = hot ? Color{std::min(base.r + 0.06f, 1.0f), std::min(base.g + 0.06f, 1.0f), std::min(base.b + 0.06f, 1.0f), base.a} : base;
    rect(r, c);
    frame(r, hot ? gold : muted, 2);
    Texture& t = texture(app, labelTex);
    const float scale = std::min((r.w - 24.0f) / static_cast<float>(std::max(1, t.w)), (r.h - 18.0f) / static_cast<float>(std::max(1, t.h)));
    texCentered(app, labelTex, r.x + r.w * 0.5f, r.y + (r.h - t.h * scale) * 0.5f, std::min(scale, 1.0f));
    return clicked && hot;
}

void spriteAtFeet(const Texture& t, float footX, float footY, float height, bool flipX = false) {
    if (!t.id || t.h == 0) return;
    const float w = static_cast<float>(t.w) * height / static_cast<float>(t.h);
    image(t, {footX - w * 0.5f, footY - height, w, height}, flipX);
}

void actorShadow(float screenFootX, float screenFootY, float scale) {
    circle(screenFootX + 7.0f * scale, screenFootY + 5.0f * scale, 24.0f * scale, Color{0.0f, 0.0f, 0.0f, 0.22f}, 32);
    circle(screenFootX, screenFootY + 3.0f * scale, 14.0f * scale, Color{0.0f, 0.0f, 0.0f, 0.20f}, 28);
}

void worldSpriteAtFeet(const App& app, const Texture& t, float worldX, float worldY, float baseHeight, bool flipX = false) {
    const float scale = hallDepthScale(worldY);
    const float sx = screenX(app, worldX);
    const float sy = screenY(app, worldY);
    actorShadow(sx, sy, scale);
    spriteAtFeet(t, sx, sy, baseHeight * scale, flipX);
}

void hpBar(Rect r, int hp, int maxHp, Color fill) {
    rect(r, Color{0.05f, 0.05f, 0.06f, 1});
    const float pct = std::max(0.0f, std::min(1.0f, static_cast<float>(hp) / static_cast<float>(maxHp)));
    rect({r.x, r.y, r.w * pct, r.h}, fill);
    frame(r, white, 2);
}

std::vector<KnowledgeTopic> makeTopics() {
    std::vector<KnowledgeTopic> t;
    t.push_back({
        "CPP", "MAIN", "PROGRAM ENTRY", "main, include, compile, link",
        {
            {
                "C++ starts from main. The operating system enters your program there.",
                "A minimal program is int main() { return 0; }.",
                "return 0 usually means the program ended successfully.",
                "#include brings declarations from headers before compilation."
            },
            {
                "A cpp file is not run directly. It is compiled into an object file first.",
                "The compiler checks syntax, types, and whether names are declared.",
                "The linker joins object files and searches for real definitions.",
                "This is why a declaration can compile but still fail at link time."
            },
            {
                "For a multi-file project, put declarations in header files.",
                "#pragma once prevents the same header from being included twice.",
                "Use quotes for your own headers and angle brackets for standard headers.",
                "Example: #include \"Player.h\" and #include <iostream>."
            }
        },
        {
            {"MAIN FUNCTION", {"INT ____()", "{", "    RETURN 0;", "}"}, {"MAIN", "START", "UPDATE", "RUN"}, 0, "main is the entry function."},
            {"HEADER INCLUDE", {"____ <IOSTREAM>", "INT MAIN()", "{", "    RETURN 0;", "}"}, {"USING", "#INCLUDE", "CLASS", "RETURN"}, 1, "#include brings declarations into the file."},
            {"HEADER GUARD", {"____ ONCE", "VOID LOG(CONST CHAR* MESSAGE);"}, {"#PRAGMA", "#INCLUDE", "STD::", "DELETE"}, 0, "#pragma once avoids duplicate header inclusion."},
            {"LINKER ROLE", {"MAIN.OBJ + LOG.OBJ", "____", "APP.EXE"}, {"COMPILE", "LINK", "DELETE", "ALLOCATE"}, 1, "The linker joins object files into an app."}
        },
        -1, 145, 185, 110, false
    });

    t.push_back({
        "CPP", "VAR", "VARIABLES", "types, memory, numeric updates",
        {
            {
                "A variable is named memory with a type and a value.",
                "int stores whole numbers such as hp, score, and count.",
                "float stores decimal values such as x, speed, and deltaTime.",
                "bool stores true or false. char stores one character."
            },
            {
                "Assignment is not a math equation. hp = hp - 10 reads, subtracts, then writes back.",
                "Compound assignment is shorter: hp -= damage and speed *= 2.0f.",
                "Use 5.0f for float literals. Without f, C++ treats it as double first."
            },
            {
                "signed int can represent negative and positive values.",
                "unsigned int only represents zero and positive values.",
                "Unsigned is useful for sizes and flags, but it can wrap around if it goes below zero.",
                "For game hp or damage, signed int is usually safer."
            }
        },
        {
            {"INTEGER HP", {"____ HP = 100;", "HP -= 20;"}, {"FLOAT", "BOOL", "INT", "CHAR"}, 2, "HP is a whole number, so int fits."},
            {"FLOAT LITERAL", {"FLOAT SPEED = ____;", "X += SPEED * DELTATIME;"}, {"5.0F", "TRUE", "'A'", "NULLPTR"}, 0, "The f suffix keeps the literal as float."},
            {"BOOLEAN FLAG", {"____ ISALIVE = TRUE;"}, {"CHAR", "BOOL", "DOUBLE", "LONG"}, 1, "bool stores true or false."},
            {"COMPOUND DAMAGE", {"PLAYERHP ____ ENEMYDAMAGE;"}, {"+=", "-=", "*=", "/="}, 1, "hp -= damage subtracts and stores back."}
        },
        0, 340, 130, 130, false
    });

    t.push_back({
        "CPP", "FUNC", "FUNCTIONS", "parameters, return, decomposition",
        {
            {
                "A function packages repeated behavior under a name.",
                "The basic shape is return type, function name, parameter list, and body.",
                "Parameters are input variables defined by the function.",
                "Arguments are the real values passed when calling it."
            },
            {
                "return sends a value back and ends the current function.",
                "void means the function performs an action and returns no value.",
                "Only split code into functions when it improves naming, reuse, or clarity.",
                "Do not turn every single line into a separate function."
            },
            {
                "Functions help gameplay code read like behavior.",
                "TakeDamage(), Move(), SpawnEnemy(), and UpdateBattle() are good examples.",
                "Small named functions also make question and battle logic easier to test."
            }
        },
        {
            {"RETURN VALUE", {"INT MULTIPLY(INT A, INT B)", "{", "    ____ A * B;", "}"}, {"VOID", "BREAK", "RETURN", "INCLUDE"}, 2, "return sends the value back."},
            {"VOID ACTION", {"____ LOG(CONST CHAR* MESSAGE)", "{", "    STD::COUT << MESSAGE;", "}"}, {"INT", "FLOAT", "VOID", "BOOL"}, 2, "void is used when no value is returned."},
            {"CALL ARGUMENTS", {"INT RESULT = MULTIPLY(3, ____);"}, {"2", "INT", "RETURN", "VOID"}, 0, "3 and 2 are arguments."},
            {"EARLY EXIT", {"IF (!HASWEAPON)", "{", "    ____;", "}"}, {"RETURN", "CLASS", "INCLUDE", "ELSE"}, 0, "return can end the current function early."}
        },
        1, 540, 225, 145, false
    });

    t.push_back({
        "CPP", "FLOW", "BRANCH AND LOOP", "if, switch, for, while, break",
        {
            {
                "if chooses a route when a condition is true.",
                "else runs when the if condition is false.",
                "else if is just an else containing another if, written in a compact form.",
                "Useful operators include ==, !=, >, <, >=, <=, &&, ||, and !."
            },
            {
                "switch is useful for fixed integer-like states.",
                "Good examples are character state, menu choice, item type, and command type.",
                "break prevents execution from falling through into the next case.",
                "default handles values that no case matched."
            },
            {
                "Loops repeat code while a condition remains true.",
                "Use for when you know the count. Use while when you only know the ending condition.",
                "continue skips the rest of this loop round. break exits the loop.",
                "Range-for reads well when iterating a container."
            }
        },
        {
            {"IF ELSE", {"IF (HP <= 0)", "{", "    STATE = DEAD;", "}", "____", "{", "    STATE = ALIVE;", "}"}, {"FOR", "ELSE", "WHILE", "CLASS"}, 1, "else handles the false path."},
            {"EQUAL TEST", {"IF (STATE ____ 1)", "{", "    MOVE();", "}"}, {"=", "==", "!=", ">="}, 1, "== compares equality. = assigns."},
            {"FOR COUNTER", {"FOR (INT I = 0; I < 5; ____)", "{", "    UPDATE();", "}"}, {"I++", "RETURN", "NEW", "DELETE"}, 0, "i++ advances the counter."},
            {"SWITCH CASE", {"SWITCH (STATE)", "{", "CASE 1:", "    MOVE();", "    ____;", "}"}, {"BREAK", "ELSE", "CONST", "PTR"}, 0, "break exits a switch case."}
        },
        2, 750, 140, 160, false
    });

    t.push_back({
        "CPP", "PTR", "POINTERS", "address, nullptr, new, delete",
        {
            {
                "A pointer stores an address, not an ordinary value.",
                "&hp gets the address of hp. *ptr accesses the value at that address.",
                "The pointer type tells C++ how to interpret memory and how far pointer arithmetic moves.",
                "int* moves by int-sized steps. char* moves by one byte."
            },
            {
                "nullptr means the pointer points to no valid object.",
                "Check a pointer before using it if it may be empty.",
                "new creates an object on the heap. delete releases it.",
                "new[] must be matched with delete[]."
            },
            {
                "Raw owning pointers are risky because returns and errors can skip delete.",
                "Do not return the address of a local stack object.",
                "Prefer returning objects by value or using smart pointers for ownership."
            }
        },
        {
            {"ADDRESS OF", {"INT HP = 100;", "INT* PTR = ____HP;"}, {"&", "*", "NEW ", "DELETE "}, 0, "&hp gets the address."},
            {"DEREFERENCE", {"INT HP = 100;", "INT* PTR = &HP;", "____PTR = 50;"}, {"&", "*", "NULL", "CLASS"}, 1, "*ptr accesses the pointed value."},
            {"NULL POINTER", {"PLAYER* TARGET = ____;"}, {"0.0F", "TRUE", "NULLPTR", "DELETE"}, 2, "nullptr means no valid target."},
            {"ARRAY DELETE", {"CHAR* BUFFER = NEW CHAR[8];", "____ BUFFER;"}, {"DELETE", "DELETE[]", "RETURN", "BREAK"}, 1, "new[] must use delete[]."}
        },
        1, 345, 420, 170, false
    });

    t.push_back({
        "CPP", "CLASS", "CLASSES", "data, behavior, this",
        {
            {
                "A class groups data and behavior together.",
                "This is close to how a Unity script class groups fields and Update-like behavior.",
                "C++ does not create objects or call lifecycle methods for you automatically.",
                "You decide when objects are created, updated, and destroyed."
            },
            {
                "public members are usable from outside the class.",
                "private members are hidden behind functions and class logic.",
                "A constructor creates initial state.",
                "A destructor runs when the object is destroyed."
            },
            {
                "this points to the current object inside non-static member functions.",
                "this->hp means the hp member of the current object.",
                "*this means the current object itself and is useful for returning references from operators."
            }
        },
        {
            {"CLASS KEYWORD", {"____ PLAYER", "{", "PUBLIC:", "    INT HP = 100;", "};"}, {"VOID", "CLASS", "RETURN", "SWITCH"}, 1, "class defines a new type."},
            {"MEMBER FUNCTION", {"CLASS PLAYER", "{", "PUBLIC:", "    VOID MOVE()", "    {", "        X += 1.0F;", "    }", "};"}, {"MOVE IS DATA", "MOVE IS A MEMBER FUNCTION", "MOVE IS A HEADER", "MOVE IS A POINTER"}, 1, "Move is behavior stored in the class."},
            {"THIS POINTER", {"VOID SETHP(INT HP)", "{", "    ____->HP = HP;", "}"}, {"THIS", "NULLPTR", "DELETE", "MAIN"}, 0, "this points to the current object."},
            {"CONSTRUCTOR ROLE", {"PLAYER()", "{", "    HP = 100;", "}"}, {"DRAWS SPRITES", "SETS INITIAL STATE", "LINKS OBJECT FILES", "DELETES HEADER"}, 1, "Constructors initialize objects."}
        },
        4, 575, 485, 185, false
    });

    t.push_back({
        "CPP", "RAII", "RAII AND SMART PTR", "lifetime, ownership, copy",
        {
            {
                "Stack object lifetime is controlled by scope.",
                "When a stack object leaves scope, its destructor runs automatically.",
                "RAII puts resource acquisition in the constructor and cleanup in the destructor.",
                "This prevents cleanup logic from being scattered across many return paths."
            },
            {
                "std::unique_ptr means one owner. It cannot be copied, but it can be moved.",
                "std::shared_ptr means shared ownership with a reference count.",
                "std::weak_ptr observes a shared object without keeping it alive.",
                "Default to unique_ptr when dynamic ownership is needed."
            },
            {
                "Copy constructor controls how a new object is made from an existing object.",
                "If a class owns raw heap memory, the default shallow copy can double-delete.",
                "The rule of three says destructor, copy constructor, and copy assignment should be considered together.",
                "Prefer standard containers and smart pointers to avoid manual ownership bugs."
            }
        },
        {
            {"UNIQUE PTR", {"#INCLUDE <MEMORY>", "AUTO PLAYER = STD::____<PLAYER>();"}, {"MAKE_UNIQUE", "DELETE", "NEW_ARRAY", "WEAK_LOCK"}, 0, "make_unique creates a unique_ptr safely."},
            {"SCOPE CLEANUP", {"{", "    FILE FILE;", "}", "// DESTRUCTOR RUNS AT ____"}, {"COMPILE", "LINK", "SCOPE EXIT", "INCLUDE"}, 2, "Stack objects clean up at scope exit."},
            {"NO COPY", {"AUTO A = STD::MAKE_UNIQUE<ENTITY>();", "AUTO B = ____;"}, {"A", "STD::MOVE(A)", "A + B", "COPY(A)"}, 1, "unique_ptr ownership must be moved."},
            {"COPY CONSTRUCTOR", {"STRING(CONST STRING& ____)", "{", "    // COPY FROM OTHER", "}"}, {"OTHER", "THIS", "DELETE", "MAIN"}, 0, "Copy constructors take const T& other."}
        },
        5, 815, 430, 210, false
    });
    return t;
}

// 从外部 TSV 题库加载知识点和 Boss。没有数据文件时才回退到内置小样，方便调试。
bool loadTopicsFromTsv(App& app, const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;

    std::vector<KnowledgeTopic> loaded;
    std::map<std::string, int> previousByLanguage;
    std::string line;
    bool firstLine = true;
    while (std::getline(in, line)) {
        if (line.size() > MaxTsvLineBytes) {
            std::cerr << "TSV line too long, skipped.\n";
            continue;
        }
        if (line.empty()) continue;
        if (firstLine) {
            firstLine = false;
            if (line.find("language\t") == 0) continue;
        }

        const auto cols = splitTab(line);
        if (cols.size() < 13) continue;

        KnowledgeTopic topic;
        topic.language = cols[0];
        topic.id = cols[1];
        topic.title = cols[2];
        topic.subtitle = cols[3];
        topic.pages.clear();
        for (const auto& pageName : splitChar(cols[4], '|')) {
            if (!pageName.empty()) topic.pages.push_back({pageName});
        }
        if (topic.pages.empty()) topic.pages.push_back({cols[4]});
        topic.bossHp = std::max(80, std::min(999, std::atoi(cols[12].c_str())));

        // 第一题使用旧格式列；后续题目每 8 列一组。
        // 这样 TSV 一行就是一个 Boss，但每个 Boss 可以携带多道题。
        Question first;
        first.title = cols[5];
        first.code = splitChar(cols[6], '|');
        first.choices = {cols[7], cols[8], cols[9], cols[10]};
        first.correct = std::max(0, std::min(3, std::atoi(cols[11].c_str())));
        first.explain = cols.size() > 13 ? cols[13] : "";
        topic.questions.push_back(first);

        for (std::size_t base = 14; base + 7 < cols.size() && topic.questions.size() < MaxQuestionsPerTopic; base += 8) {
            Question extra;
            extra.title = cols[base];
            extra.code = splitChar(cols[base + 1], '|');
            extra.choices = {cols[base + 2], cols[base + 3], cols[base + 4], cols[base + 5]};
            extra.correct = std::max(0, std::min(3, std::atoi(cols[base + 6].c_str())));
            extra.explain = cols[base + 7];
            topic.questions.push_back(extra);
        }

        auto prev = previousByLanguage.find(topic.language);
        topic.required = prev == previousByLanguage.end() ? -1 : prev->second;
        previousByLanguage[topic.language] = static_cast<int>(loaded.size());

        const int localIndex = static_cast<int>(loaded.size());
        topic.treeX = 90.0f + static_cast<float>((localIndex % 10) * 118);
        topic.treeY = 150.0f + static_cast<float>(((localIndex / 10) % 5) * 108);
        loaded.push_back(topic);
        if (loaded.size() >= MaxTopics) break;
    }

    if (loaded.empty()) return false;
    std::sort(loaded.begin(), loaded.end(), [](const KnowledgeTopic& a, const KnowledgeTopic& b) {
        if (languageOrder(a.language) != languageOrder(b.language)) return languageOrder(a.language) < languageOrder(b.language);
        return a.id < b.id;
    });

    // 排序后重新计算每门语言的前置 Boss，确保技能树解锁顺序稳定。
    previousByLanguage.clear();
    std::map<std::string, int> localOrderByLanguage;
    for (int i = 0; i < static_cast<int>(loaded.size()); ++i) {
        auto& topic = loaded[static_cast<std::size_t>(i)];
        auto prev = previousByLanguage.find(topic.language);
        topic.required = prev == previousByLanguage.end() ? -1 : prev->second;
        previousByLanguage[topic.language] = i;

        const int local = localOrderByLanguage[topic.language]++;
        topic.treeX = 92.0f + static_cast<float>((local % 10) * 118);
        topic.treeY = 150.0f + static_cast<float>((local / 10) * 70);
    }

    app.topics = loaded;
    return true;
}

void unlockTopics(App& app) {
    for (std::size_t i = 0; i < app.topics.size(); ++i) {
        auto& topic = app.topics[i];
        if (topic.required < 0) continue;
        if (app.topics[static_cast<std::size_t>(topic.required)].mastered) continue;
        topic.mastered = false;
    }
}

bool topicUnlocked(const App& app, int index) {
    const auto& t = app.topics[static_cast<std::size_t>(index)];
    return t.required < 0 || app.topics[static_cast<std::size_t>(t.required)].mastered;
}

bool topicReadyForBattle(const App& app, int index) {
    const auto& t = app.topics[static_cast<std::size_t>(index)];
    return topicUnlocked(app, index) && t.studied;
}

void startBattle(App& app, int topic) {
    topic = std::max(0, std::min(topic, static_cast<int>(app.topics.size()) - 1));
    if (!topicReadyForBattle(app, topic)) {
        app.selectedTopic = topic;
        app.knowledgePage = 0;
        app.screen = Screen::KnowledgeRead;
        return;
    }
    app.selectedTopic = topic;
    app.battle = {};
    app.battle.topic = topic;
    app.battle.bossHp = app.topics[static_cast<std::size_t>(topic)].bossHp;
    app.battle.log = "Trial selected: " + app.topics[static_cast<std::size_t>(topic)].title + ".";
    app.screen = Screen::Battle;
}

void loadTextures(App& app) {
    const std::string base = assetDir() + "/";
    std::vector<std::string> names = {
        "library_hall.sqtex", "boss.sqtex",
        "npc_2b_0.sqtex", "npc_2b_1.sqtex",
        "npc_9s_0.sqtex", "npc_9s_1.sqtex",
        "npc_a2_0.sqtex", "npc_a2_1.sqtex",
        "player_idle_left_0.sqtex", "player_idle_left_1.sqtex",
        "player_idle_down_0.sqtex", "player_idle_down_1.sqtex",
        "player_idle_up_0.sqtex", "player_idle_up_1.sqtex"
    };
    for (int i = 0; i < 6; ++i) {
        names.push_back("player_run_left_" + std::to_string(i) + ".sqtex");
        names.push_back("player_run_down_" + std::to_string(i) + ".sqtex");
        names.push_back("player_run_up_" + std::to_string(i) + ".sqtex");
    }
    for (const auto& n : names) app.tex[n] = loadSqtex(base + n);
}

void initData(App& app) {
    app.npcs = {
        {NpcKind::Knowledge, "KNOWLEDGE", "READ NOTES", 455, 470, {"npc_2b_0.sqtex", "npc_2b_1.sqtex"}},
        {NpcKind::SkillTree, "SKILL TREE", "VIEW ROUTE", 960, 430, {"npc_9s_0.sqtex", "npc_9s_1.sqtex"}},
        {NpcKind::Gate, "BATTLE GATE", "CHOOSE TRIAL", 1465, 470, {"npc_a2_0.sqtex", "npc_a2_1.sqtex"}}
    };
    app.playerX = 960;
    app.playerY = 760;
    app.cameraX = clampf(app.playerX - WindowW * 0.5f, 0.0f, HallWorldW - WindowW);
    app.cameraY = clampf(app.playerY - HallCameraFocusY, 0.0f, HallWorldH - WindowH);
    if (!loadTopicsFromTsv(app, assetDir() + "/data/learning.tsv")) {
        app.topics = makeTopics();
    }
}

std::string playerFrameName(const App& app, bool& flip) {
    flip = false;
    if (app.playerMoving) {
        const int f = static_cast<int>(app.animClock * 9.0f) % 6;
        if (app.facing == Facing::Up) return "player_run_up_" + std::to_string(f) + ".sqtex";
        if (app.facing == Facing::Down) return "player_run_down_" + std::to_string(f) + ".sqtex";
        flip = app.facing == Facing::Right;
        return "player_run_left_" + std::to_string(f) + ".sqtex";
    }
    const int f = static_cast<int>(app.animClock * 2.0f) % 2;
    if (app.facing == Facing::Up) return "player_idle_up_" + std::to_string(f) + ".sqtex";
    if (app.facing == Facing::Down) return "player_idle_down_" + std::to_string(f) + ".sqtex";
    flip = app.facing == Facing::Right;
    return "player_idle_left_" + std::to_string(f) + ".sqtex";
}

void updateHallCamera(App& app, float dt) {
    const float targetX = clampf(app.playerX - WindowW * 0.5f, 0.0f, HallWorldW - WindowW);
    const float targetY = clampf(app.playerY - HallCameraFocusY, 0.0f, HallWorldH - WindowH);
    const float follow = std::min(1.0f, dt * 7.5f);
    app.cameraX += (targetX - app.cameraX) * follow;
    app.cameraY += (targetY - app.cameraY) * follow;
}

void updateHall(App& app, float dt) {
    // 读取输入并记录朝向。横向和纵向同时按下时使用归一化速度，避免斜向更快。
    float dx = 0;
    float dy = 0;
    if (glfwGetKey(app.window, GLFW_KEY_A) == GLFW_PRESS || glfwGetKey(app.window, GLFW_KEY_LEFT) == GLFW_PRESS) dx -= 1;
    if (glfwGetKey(app.window, GLFW_KEY_D) == GLFW_PRESS || glfwGetKey(app.window, GLFW_KEY_RIGHT) == GLFW_PRESS) dx += 1;
    if (glfwGetKey(app.window, GLFW_KEY_W) == GLFW_PRESS || glfwGetKey(app.window, GLFW_KEY_UP) == GLFW_PRESS) dy -= 1;
    if (glfwGetKey(app.window, GLFW_KEY_S) == GLFW_PRESS || glfwGetKey(app.window, GLFW_KEY_DOWN) == GLFW_PRESS) dy += 1;

    app.playerMoving = dx != 0 || dy != 0;
    if (app.playerMoving) {
        if (std::fabs(dx) > std::fabs(dy)) app.facing = dx > 0 ? Facing::Right : Facing::Left;
        else app.facing = dy > 0 ? Facing::Down : Facing::Up;
        const float len = std::sqrt(dx * dx + dy * dy);
        const float vx = dx / len * 178.0f * dt;
        const float vy = dy / len * 178.0f * dt;

        // 轴向分离碰撞：先移动 X，再移动 Y，让角色沿障碍物边缘自然滑动。
        if (!hallBlocked(app, app.playerX + vx, app.playerY)) app.playerX += vx;
        if (!hallBlocked(app, app.playerX, app.playerY + vy)) app.playerY += vy;
    }

    app.animClock += dt;
    app.playerX = clampf(app.playerX, 80.0f, HallWorldW - 80.0f);
    app.playerY = clampf(app.playerY, 365.0f, 1092.0f);
    updateHallCamera(app, dt);
}

void drawHelpTex(App& app, const std::string& texName) {
    rect({40, 724, 1200, 50}, Color{0.025f, 0.030f, 0.040f, 0.86f});
    frame({40, 724, 1200, 50}, muted, 2);
    texCentered(app, texName, 640, 736, 1.0f);
}

void drawNpc(App& app, const Npc& npc, int idleFrame) {
    const float sx = screenX(app, npc.x);
    const float sy = screenY(app, npc.y);
    const float scale = hallDepthScale(npc.y);
    worldSpriteAtFeet(app, app.tex.at(npc.frames[static_cast<std::size_t>(idleFrame)]), npc.x, npc.y, 70.0f);
    rect({sx - 70.0f, sy + 10.0f * scale, 140.0f, 25.0f}, Color{0.03f, 0.04f, 0.05f, 0.72f});
    if (npc.kind == NpcKind::Knowledge) texCentered(app, "jp_npc_knowledge.sqtex", sx, sy + 10.0f * scale, 0.72f);
    if (npc.kind == NpcKind::SkillTree) texCentered(app, "jp_npc_tree.sqtex", sx, sy + 10.0f * scale, 0.72f);
    if (npc.kind == NpcKind::Gate) texCentered(app, "jp_npc_gate.sqtex", sx, sy + 10.0f * scale, 0.72f);
}

void drawHallLighting(const App& app) {
    const float pulse = 0.5f + 0.5f * std::sin(app.animClock * 2.4f);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);

    // 顶部窗光。用半透明四边形模拟体积光，低机位下会压到角色身上。
    quad(screenX(app, 390), screenY(app, 0), screenX(app, 535), screenY(app, 0), screenX(app, 960), screenY(app, 1120), screenX(app, 610), screenY(app, 1120), Color{0.28f, 0.54f, 0.88f, 0.065f + pulse * 0.020f});
    quad(screenX(app, 1385), screenY(app, 0), screenX(app, 1530), screenY(app, 0), screenX(app, 1310), screenY(app, 1120), screenX(app, 985), screenY(app, 1120), Color{0.28f, 0.54f, 0.88f, 0.055f + pulse * 0.018f});
    quad(screenX(app, 820), screenY(app, 0), screenX(app, 1100), screenY(app, 0), screenX(app, 1130), screenY(app, 1160), screenX(app, 760), screenY(app, 1160), Color{0.95f, 0.68f, 0.31f, 0.040f + pulse * 0.014f});

    // 中央法阵冷光和火把暖光，增加“预渲染 3D 场景”的灯光层次。
    circle(screenX(app, 960), screenY(app, 630), 265.0f + pulse * 12.0f, Color{0.08f, 0.42f, 0.95f, 0.075f}, 96);
    circle(screenX(app, 960), screenY(app, 630), 125.0f + pulse * 8.0f, Color{0.35f, 0.85f, 1.00f, 0.085f}, 80);
    circle(screenX(app, 250), screenY(app, 455), 140.0f, Color{1.00f, 0.43f, 0.12f, 0.045f + pulse * 0.012f}, 64);
    circle(screenX(app, 1670), screenY(app, 455), 140.0f, Color{1.00f, 0.43f, 0.12f, 0.045f + pulse * 0.012f}, 64);

    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    rect({0, 0, WindowW, 82}, Color{0.0f, 0.0f, 0.0f, 0.14f});
    rect({0, 700, WindowW, 100}, Color{0.0f, 0.0f, 0.0f, 0.18f});
}

void hall(App& app, bool ePressed) {
    const Texture& hallTex = app.tex["library_hall.sqtex"];
    image(hallTex, {-app.cameraX, -app.cameraY, static_cast<float>(hallTex.w), static_cast<float>(hallTex.h)});
    text(36, 58, "stugx game", 3.1f, white);
    texAt(app, "jp_hall_controls.sqtex", 36, 96, 1.0f);

    int near = -1;
    for (int i = 0; i < static_cast<int>(app.npcs.size()); ++i) {
        if (distance(app.playerX, app.playerY, app.npcs[static_cast<std::size_t>(i)].x, app.npcs[static_cast<std::size_t>(i)].y) < 88) {
            near = i;
        }
    }

    const int idleFrame = static_cast<int>(glfwGetTime() * 2.2) % 2;
    for (const auto& npc : app.npcs) {
        if (npc.y <= app.playerY) drawNpc(app, npc, idleFrame);
    }

    bool flip = false;
    const std::string playerName = playerFrameName(app, flip);
    worldSpriteAtFeet(app, app.tex[playerName], app.playerX, app.playerY, 78.0f, flip);

    for (const auto& npc : app.npcs) {
        if (npc.y > app.playerY) drawNpc(app, npc, idleFrame);
    }

    drawHallLighting(app);

    if (near >= 0) {
        const Npc& npc = app.npcs[static_cast<std::size_t>(near)];
        if (npc.kind == NpcKind::Knowledge) drawHelpTex(app, "jp_help_knowledge.sqtex");
        if (npc.kind == NpcKind::SkillTree) drawHelpTex(app, "jp_help_tree.sqtex");
        if (npc.kind == NpcKind::Gate) drawHelpTex(app, "jp_help_gate.sqtex");
        if (ePressed) {
            if (npc.kind == NpcKind::Knowledge) app.screen = Screen::KnowledgeList;
            if (npc.kind == NpcKind::SkillTree) app.screen = Screen::SkillTree;
            if (npc.kind == NpcKind::Gate) app.screen = Screen::StageSelect;
        }
    } else {
        drawHelpTex(app, "jp_help_default.sqtex");
    }
}

void languageTabs(App& app, bool clicked) {
    const std::array<std::string, 5> langs = {"C", "CPP", "GO", "JAVA", "CS"};
    const std::array<std::string, 5> labels = {"C", "C++", "GO", "JAVA", "C#"};
    for (int i = 0; i < 5; ++i) {
        Rect r{42.0f + i * 118.0f, 102.0f, 104.0f, 40.0f};
        const bool active = app.currentLanguage == langs[static_cast<std::size_t>(i)];
        if (button(app, r, labels[static_cast<std::size_t>(i)], clicked, active ? Color{0.22f, 0.24f, 0.34f, 1} : Color{0.13f, 0.15f, 0.20f, 1})) {
            app.currentLanguage = langs[static_cast<std::size_t>(i)];
            app.topicPage = 0;
        }
    }
}

int pageCountFor(const std::vector<int>& ids, int perPage) {
    return std::max(1, static_cast<int>((ids.size() + static_cast<std::size_t>(perPage) - 1) / static_cast<std::size_t>(perPage)));
}

std::string bossTextureForLanguage(const std::string& lang) {
    // 不同语言使用不同 Boss 立绘。题库里的 language 字段决定这里的贴图。
    if (lang == "C") return "boss_c.sqtex";
    if (lang == "GO") return "boss_go.sqtex";
    if (lang == "JAVA") return "boss_java.sqtex";
    if (lang == "CS") return "boss_cs.sqtex";
    return "boss_cpp.sqtex";
}

void knowledgeList(App& app, bool clicked) {
    rect({0, 0, WindowW, WindowH}, bg);
    texAt(app, "jp_screen_knowledge.sqtex", 42, 30, 1.0f);
    texAt(app, "jp_knowledge_sub.sqtex", 44, 84, 1.0f);
    languageTabs(app, clicked);

    const auto ids = topicIndices(app, app.currentLanguage);
    const int perPage = 10;
    const int pages = pageCountFor(ids, perPage);
    app.topicPage = std::max(0, std::min(app.topicPage, pages - 1));
    const int begin = app.topicPage * perPage;
    const int end = std::min(static_cast<int>(ids.size()), begin + perPage);

    for (int slot = begin; slot < end; ++slot) {
        const int i = ids[static_cast<std::size_t>(slot)];
        const auto& t = app.topics[static_cast<std::size_t>(i)];
        const int local = slot - begin;
        const int col = local % 2;
        const int row = local / 2;
        Rect card{58.0f + col * 590.0f, 160.0f + row * 96.0f, 550.0f, 78.0f};
        const bool hot = contains(card, app.mouseX, app.mouseY);
        rect(card, hot ? Color{0.18f, 0.22f, 0.30f, 0.98f} : panel);
        frame(card, t.mastered ? green : (topicUnlocked(app, i) ? cyan : muted), 2);
        text(card.x + 18, card.y + 18, t.id, 1.85f, t.mastered ? green : gold);
        texAt(app, "jp_topic_" + t.id + "_title.sqtex", card.x + 142, card.y + 12, 0.82f);
        texAt(app, "jp_topic_" + t.id + "_sub.sqtex", card.x + 22, card.y + 54, 0.92f);
        if (clicked && hot) {
            app.selectedTopic = i;
            app.knowledgePage = 0;
            app.screen = Screen::KnowledgeRead;
        }
    }
    text(520, 706, "PAGE " + std::to_string(app.topicPage + 1) + " / " + std::to_string(pages), 2.0f, gold);
    if (jpButton(app, {60, 724, 150, 48}, "jp_back.sqtex", clicked)) app.screen = Screen::Hall;
    if (jpButton(app, {885, 724, 130, 48}, "jp_prev.sqtex", clicked)) app.topicPage = std::max(0, app.topicPage - 1);
    if (jpButton(app, {1035, 724, 130, 48}, "jp_next.sqtex", clicked)) app.topicPage = std::min(pages - 1, app.topicPage + 1);
}

void knowledgeRead(App& app, bool clicked) {
    KnowledgeTopic& t = app.topics[static_cast<std::size_t>(app.selectedTopic)];
    app.knowledgePage = std::max(0, std::min(app.knowledgePage, static_cast<int>(t.pages.size()) - 1));
    if (app.knowledgePage == static_cast<int>(t.pages.size()) - 1) t.studied = true;
    rect({0, 0, WindowW, WindowH}, bg);
    text(42, 34, t.id, 2.6f, gold);
    texAt(app, "jp_topic_" + t.id + "_title.sqtex", 180, 30, 1.0f);
    texAt(app, "jp_topic_" + t.id + "_sub.sqtex", 44, 82, 1.0f);
    rect({48, 118, 1128, 548}, panel);
    frame({48, 118, 1128, 548}, muted, 2);
    const std::string pageTex = !t.pages[static_cast<std::size_t>(app.knowledgePage)].empty()
        ? t.pages[static_cast<std::size_t>(app.knowledgePage)][0]
        : "jp_page_" + t.id + "_" + std::to_string(app.knowledgePage) + ".sqtex";
    texAt(app, pageTex, 76, 142, 1.0f);
    text(76, 676, "PAGE " + std::to_string(app.knowledgePage + 1) + " / " + std::to_string(t.pages.size()), 2.1f, gold);
    if (app.knowledgePage < static_cast<int>(t.pages.size()) - 1) {
        texAt(app, "jp_read_required.sqtex", 430, 676, 1.0f);
    } else {
        texAt(app, "jp_study_done.sqtex", 430, 676, 1.0f);
    }
    if (jpButton(app, {60, 724, 150, 48}, "jp_back.sqtex", clicked)) app.screen = Screen::KnowledgeList;
    if (jpButton(app, {870, 724, 130, 48}, "jp_prev.sqtex", clicked)) app.knowledgePage = std::max(0, app.knowledgePage - 1);
    if (jpButton(app, {1020, 724, 130, 48}, "jp_next.sqtex", clicked)) app.knowledgePage = std::min(static_cast<int>(t.pages.size()) - 1, app.knowledgePage + 1);
    if (t.studied && jpButton(app, {500, 724, 220, 48}, "jp_try_boss.sqtex", clicked, Color{0.18f, 0.15f, 0.25f, 1})) startBattle(app, app.selectedTopic);
}

void skillTree(App& app, bool clicked) {
    rect({0, 0, WindowW, WindowH}, bg);
    texAt(app, "jp_screen_tree.sqtex", 42, 28, 1.0f);
    texAt(app, "jp_tree_sub.sqtex", 44, 84, 1.0f);
    languageTabs(app, clicked);
    const auto ids = topicIndices(app, app.currentLanguage);

    for (int idx : ids) {
        const auto& t = app.topics[static_cast<std::size_t>(idx)];
        if (t.required >= 0) {
            const auto& p = app.topics[static_cast<std::size_t>(t.required)];
            line(p.treeX, p.treeY, t.treeX, t.treeY, topicUnlocked(app, idx) ? blue : muted, 3);
        }
    }
    for (int i : ids) {
        auto& t = app.topics[static_cast<std::size_t>(i)];
        const bool unlocked = topicUnlocked(app, i);
        const bool hot = distance(static_cast<float>(app.mouseX), static_cast<float>(app.mouseY), t.treeX, t.treeY) < 27;
        Color c = t.mastered ? green : (unlocked ? blue : muted);
        circle(t.treeX, t.treeY, hot ? 27.0f : 24.0f, hot ? gold : Color{0.08f, 0.09f, 0.12f, 1});
        circle(t.treeX, t.treeY, 20, c);
        centeredText(t.treeX, t.treeY - 5, t.id.substr(std::max(0, static_cast<int>(t.id.size()) - 2)), 1.6f, white);
        texCentered(app, "jp_topic_" + t.id + "_title.sqtex", t.treeX, t.treeY + 26, 0.22f);
        if (!unlocked) centeredText(t.treeX, t.treeY + 43, "LOCK", 1.0f, muted);
        if (t.mastered) centeredText(t.treeX, t.treeY + 43, "CLEAR", 1.0f, green);
        if (clicked && hot && unlocked) {
            app.selectedTopic = i;
            app.knowledgePage = 0;
            app.screen = Screen::KnowledgeRead;
        }
    }
    rect({42, 700, 1188, 64}, panel);
    frame({42, 700, 1188, 64}, muted, 2);
    text(68, 722, "UNLOCKED NODE: NOTES AND BOSS TRIAL ARE LINKED.", 2.15f, white);
    if (jpButton(app, {1070, 40, 150, 50}, "jp_back.sqtex", clicked)) app.screen = Screen::Hall;
}

void stageSelect(App& app, bool clicked) {
    rect({0, 0, WindowW, WindowH}, bg);
    texAt(app, "jp_screen_gate.sqtex", 42, 30, 1.0f);
    texAt(app, "jp_gate_sub.sqtex", 44, 84, 1.0f);
    languageTabs(app, clicked);

    const auto ids = topicIndices(app, app.currentLanguage);
    const int perPage = 10;
    const int pages = pageCountFor(ids, perPage);
    app.topicPage = std::max(0, std::min(app.topicPage, pages - 1));
    const int begin = app.topicPage * perPage;
    const int end = std::min(static_cast<int>(ids.size()), begin + perPage);

    for (int slot = begin; slot < end; ++slot) {
        const int i = ids[static_cast<std::size_t>(slot)];
        const auto& t = app.topics[static_cast<std::size_t>(i)];
        const bool unlocked = topicUnlocked(app, i);
        const bool ready = topicReadyForBattle(app, i);
        const int local = slot - begin;
        const int col = local % 2;
        const int row = local / 2;
        Rect card{58.0f + col * 590.0f, 160.0f + row * 96.0f, 550.0f, 78.0f};
        const bool hot = contains(card, app.mouseX, app.mouseY);
        rect(card, hot && unlocked ? Color{0.20f, 0.18f, 0.27f, 0.98f} : panel);
        frame(card, t.mastered ? green : (ready ? gold : (unlocked ? cyan : muted)), 2);
        text(card.x + 20, card.y + 16, "BOSS " + std::to_string(slot + 1), 2.35f, unlocked ? gold : muted);
        texAt(app, "jp_topic_" + t.id + "_title.sqtex", card.x + 150, card.y + 12, 0.82f);
        if (ready) {
            text(card.x + 20, card.y + 52, "HP " + std::to_string(t.bossHp), 1.75f, white);
            texAt(app, "jp_topic_" + t.id + "_sub.sqtex", card.x + 150, card.y + 52, 0.82f);
        } else if (unlocked) {
            texAt(app, "jp_need_note.sqtex", card.x + 20, card.y + 52, 0.82f);
        } else {
            text(card.x + 20, card.y + 52, "LOCKED", 1.75f, muted);
        }
        if (clicked && hot && unlocked) {
            if (ready) startBattle(app, i);
            else {
                app.selectedTopic = i;
                app.knowledgePage = 0;
                app.screen = Screen::KnowledgeRead;
            }
        }
    }
    text(520, 706, "PAGE " + std::to_string(app.topicPage + 1) + " / " + std::to_string(pages), 2.0f, gold);
    if (jpButton(app, {60, 724, 150, 48}, "jp_back.sqtex", clicked)) app.screen = Screen::Hall;
    if (jpButton(app, {885, 724, 130, 48}, "jp_prev.sqtex", clicked)) app.topicPage = std::max(0, app.topicPage - 1);
    if (jpButton(app, {1035, 724, 130, 48}, "jp_next.sqtex", clicked)) app.topicPage = std::min(pages - 1, app.topicPage + 1);
}

void answerBattle(App& app, int choice) {
    if (app.topics.empty()) return;
    auto& topic = app.topics[static_cast<std::size_t>(app.battle.topic)];
    if (topic.questions.empty()) {
        app.battle.won = false;
        app.screen = Screen::Result;
        return;
    }
    app.battle.question = std::max(0, std::min(app.battle.question, static_cast<int>(topic.questions.size()) - 1));
    auto& q = topic.questions[static_cast<std::size_t>(app.battle.question)];
    app.battle.lastQuestion = app.battle.question;
    if (choice == q.correct) {
        app.battle.lastCorrect = true;
        app.battle.combo += 1;
        const int damage = 22 + app.battle.combo * 4;
        app.battle.bossHp -= damage;
        app.battle.log = "Correct. " + q.explain + " Combo damage " + std::to_string(damage) + ".";
    } else {
        app.battle.lastCorrect = false;
        app.battle.combo = 0;
        app.battle.playerHp -= 16;
        app.battle.log = "Wrong. " + q.explain + " Boss countered.";
    }
    if (app.battle.bossHp <= 0) {
        topic.mastered = true;
        app.battle.won = true;
        app.screen = Screen::Result;
        return;
    }
    if (app.battle.playerHp <= 0) {
        app.battle.won = false;
        app.screen = Screen::Result;
        return;
    }
    app.battle.question = (app.battle.question + 1) % static_cast<int>(topic.questions.size());
}

void battle(App& app, bool clicked) {
    rect({0, 0, WindowW, WindowH}, Color{0.035f, 0.039f, 0.052f, 1});
    KnowledgeTopic& topic = app.topics[static_cast<std::size_t>(app.battle.topic)];
    if (topic.questions.empty()) {
        app.battle.won = false;
        app.screen = Screen::Result;
        return;
    }
    app.battle.question = std::max(0, std::min(app.battle.question, static_cast<int>(topic.questions.size()) - 1));
    Question& q = topic.questions[static_cast<std::size_t>(app.battle.question)];

    texAt(app, "jp_screen_gate.sqtex", 38, 22, 0.82f);
    texAt(app, "jp_topic_" + topic.id + "_title.sqtex", 225, 26, 0.82f);
    hpBar({40, 82, 310, 24}, app.battle.playerHp, 100, green);
    text(44, 116, "PLAYER HP " + std::to_string(std::max(0, app.battle.playerHp)) + "  COMBO " + std::to_string(app.battle.combo), 2.0f, white);
    hpBar({40, 154, 360, 24}, app.battle.bossHp, topic.bossHp, red);
    text(44, 188, "BOSS HP " + std::to_string(std::max(0, app.battle.bossHp)) + " / " + std::to_string(topic.bossHp), 2.0f, white);
    circle(252, 420, 205, Color{0.11f, 0.15f, 0.20f, 0.88f}, 80);
    circle(252, 420, 145, Color{0.34f, 0.27f, 0.18f, 0.38f}, 80);
    rect({70, 592, 365, 28}, Color{0.0f, 0.0f, 0.0f, 0.26f});
    image(texture(app, bossTextureForLanguage(topic.language)), {40, 214, 420, 372});

    rect({500, 76, 730, 604}, panel);
    frame({500, 76, 730, 604}, white, 3);
    texAt(app, "jp_q_" + topic.id + "_" + std::to_string(app.battle.question) + ".sqtex", 532, 104, 1.0f);
    if (app.battle.lastQuestion >= 0) {
        texAt(app, app.battle.lastCorrect ? "jp_correct.sqtex" : "jp_wrong.sqtex", 532, 146, 1.0f);
        texAt(app, "jp_exp_" + topic.id + "_" + std::to_string(app.battle.lastQuestion) + ".sqtex", 532, 182, 1.0f);
    } else {
        texAt(app, "jp_battle_prompt.sqtex", 532, 146, 1.0f);
    }
    rect({532, 238, 650, 184}, panel3);
    frame({532, 238, 650, 184}, Color{0.36f, 0.44f, 0.54f, 1}, 2);
    float cy = 262;
    for (const auto& l : q.code) {
        text(558, cy, l, 1.85f, white);
        cy += 25;
    }
    for (int i = 0; i < 4; ++i) {
        Rect r{532.0f + (i % 2) * 334.0f, 458.0f + (i / 2) * 66.0f, 302.0f, 50.0f};
        if (button(app, r, std::to_string(i + 1) + ". " + q.choices[static_cast<std::size_t>(i)], clicked, Color{0.18f,0.20f,0.27f,1})) {
            answerBattle(app, i);
        }
    }
    text(532, 604, "QUESTION " + std::to_string(app.battle.question + 1) + " / " + std::to_string(topic.questions.size()), 1.9f, gold);
    if (jpButton(app, {1080, 22, 140, 48}, "jp_retreat.sqtex", clicked, Color{0.23f,0.14f,0.16f,1})) app.screen = Screen::StageSelect;
}

void result(App& app, bool clicked) {
    rect({0, 0, WindowW, WindowH}, bg);
    const auto& topic = app.topics[static_cast<std::size_t>(app.battle.topic)];
    texCentered(app, app.battle.won ? "jp_victory.sqtex" : "jp_defeat.sqtex", 550, 142, 1.0f);
    if (app.battle.won) {
        texCentered(app, "jp_topic_" + topic.id + "_title.sqtex", 550, 238, 1.0f);
        texCentered(app, "jp_clear_update.sqtex", 550, 292, 1.0f);
    } else {
        texCentered(app, "jp_review_retry.sqtex", 550, 260, 1.0f);
    }
    if (jpButton(app, {310, 410, 220, 66}, "jp_hall.sqtex", clicked)) app.screen = Screen::Hall;
    if (jpButton(app, {570, 410, 250, 66}, "jp_next_trial.sqtex", clicked, Color{0.18f,0.15f,0.25f,1})) app.screen = Screen::StageSelect;
}

void render(App& app, float dt, bool clicked, bool ePressed) {
    if (app.screen == Screen::Hall) updateHall(app, dt);
    switch (app.screen) {
        case Screen::Hall: hall(app, ePressed); break;
        case Screen::KnowledgeList: knowledgeList(app, clicked); break;
        case Screen::KnowledgeRead: knowledgeRead(app, clicked); break;
        case Screen::SkillTree: skillTree(app, clicked); break;
        case Screen::StageSelect: stageSelect(app, clicked); break;
        case Screen::Battle: battle(app, clicked); break;
        case Screen::Result: result(app, clicked); break;
    }
}

void initGl() {
    glViewport(0, 0, WindowW, WindowH);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, WindowW, WindowH, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

} // namespace

int run() {
    App app;
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW.\n";
        return 1;
    }
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    app.window = glfwCreateWindow(WindowW, WindowH, "stugx game", nullptr, nullptr);
    if (!app.window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(app.window);
    glfwSwapInterval(1);
    initGl();
    loadTextures(app);
    initData(app);

    double last = glfwGetTime();
    while (!glfwWindowShouldClose(app.window)) {
        const double now = glfwGetTime();
        const float dt = std::min(0.05f, static_cast<float>(now - last));
        last = now;
        glfwPollEvents();
        if (glfwGetKey(app.window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(app.window, GLFW_TRUE);

        glfwGetCursorPos(app.window, &app.mouseX, &app.mouseY);
        const bool mouseDown = glfwGetMouseButton(app.window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
        const bool clicked = mouseDown && !app.mouseWasDown;
        app.mouseWasDown = mouseDown;
        const bool eDown = glfwGetKey(app.window, GLFW_KEY_E) == GLFW_PRESS;
        const bool ePressed = eDown && !app.eWasDown;
        app.eWasDown = eDown;

        glClear(GL_COLOR_BUFFER_BIT);
        glLoadIdentity();
        render(app, dt, clicked, ePressed);
        glfwSwapBuffers(app.window);
    }

    for (auto& kv : app.tex) {
        if (kv.second.id) glDeleteTextures(1, &kv.second.id);
    }
    glfwDestroyWindow(app.window);
    glfwTerminate();
    return 0;
}

} // namespace stugx_game

