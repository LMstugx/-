#pragma once

#include <GLFW/glfw3.h>

#include <array>
#include <map>
#include <string>
#include <vector>

namespace stugx_game {

inline constexpr int WindowW = 1280;
inline constexpr int WindowH = 800;

struct Color { float r, g, b, a; };
struct Rect { float x, y, w, h; };

struct Texture {
    GLuint id = 0;
    int w = 0;
    int h = 0;
};

struct Question {
    std::string title;
    std::vector<std::string> code;
    std::array<std::string, 4> choices;
    int correct = 0;
    std::string explain;
};

struct KnowledgeTopic {
    std::string language;
    std::string id;
    std::string title;
    std::string subtitle;
    std::vector<std::vector<std::string>> pages;
    std::vector<Question> questions;
    int required = -1;
    float treeX = 0;
    float treeY = 0;
    int bossHp = 120;
    bool mastered = false;
    bool studied = false;
};

enum class Screen { Hall, KnowledgeList, KnowledgeRead, SkillTree, StageSelect, Battle, Result };
enum class NpcKind { Knowledge, SkillTree, Gate };
enum class Facing { Down, Up, Left, Right };

struct Npc {
    NpcKind kind;
    std::string name;
    std::string hint;
    float x;
    float y;
    std::array<std::string, 2> frames;
};

struct BattleState {
    int topic = 0;
    int question = 0;
    int lastQuestion = -1;
    int playerHp = 100;
    int bossHp = 120;
    int combo = 0;
    bool won = false;
    bool lastCorrect = false;
    std::string log = "Complete the code to attack.";
};

struct App {
    GLFWwindow* window = nullptr;
    Screen screen = Screen::Hall;
    std::map<std::string, Texture> tex;
    std::vector<Npc> npcs;
    std::vector<KnowledgeTopic> topics;
    BattleState battle;
    double mouseX = 0;
    double mouseY = 0;
    bool mouseWasDown = false;
    bool eWasDown = false;
    bool tabWasDown = false;
    float playerX = 960;
    float playerY = 760;
    float cameraX = 320;
    float cameraY = 400;
    float animClock = 0;
    bool playerMoving = false;
    Facing facing = Facing::Down;
    std::string currentLanguage = "CPP";
    int topicPage = 0;
    int selectedTopic = 0;
    int knowledgePage = 0;
};

} // namespace stugx_game
