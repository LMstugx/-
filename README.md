# Skill Quest Demo

`Skill Quest Demo` 是一个全 C++ 制作的 2D 学习 RPG 原型。玩家在古战场大厅自由移动，与 3 个 NPC 交互：知识库、技能树、闯关入口。战斗系统采用 DQ 式回合制表现：选择代码补全答案，答对攻击 Boss，答错受到反击。

## 当前内容

- 语言：C、C++、Go、Java、C#
- Boss：每门语言 73 个，共 365 个
- 题目：每个 Boss 5 道代码补全题，共 1825 道
- 数据：题库和知识库统一从 `assets/data/learning.tsv` 加载
- UI：主要界面文本使用日文贴图
- 大厅：1280x800 HD-2D 风格古战场场景，包含遗迹边界、祭坛、石台、中央法阵等碰撞
- 学习流程：未阅读知识页时，闯关入口会先跳转到对应ノート；阅读后才允许挑战 Boss
- 战斗节奏：每场 Boss 战会轮换 5 道题，连续答对可以累积 combo 和伤害
- 知识页：每个 Boss 对应概念说明、代码例子、常见错误和挑战前确认
- 动画：玩家按方向切换待机/行走动画，右方向由左方向翻转得到
- NPC：知识库、技能树、闯关入口 3 个 NPC，使用待机动画
- Boss 图片：C、C++、Go、Java、C# 分语言显示对应 Boss 图
- 源码：核心 C++ 逻辑中保留中文注释，便于继续扩展

## 操作

- `WASD` / 方向键：移动
- `E`：靠近 NPC 时交互
- 鼠标左键：选择按钮、进入知识页、选择 Boss、回答题目
- `Esc`：退出

## 构建

需要：

- CMake 3.20+
- C++17 编译器
- OpenGL
- 首次配置时需要网络下载 GLFW 3.4

### Windows

```powershell
cmake -S . -B build
cmake --build build --config Release
.\build\Release\skill_quest_demo.exe
```

### macOS

```bash
brew install cmake
cmake -S . -B build
cmake --build build
./build/skill_quest_demo
```

### Linux

```bash
cmake -S . -B build
cmake --build build
./build/skill_quest_demo
```

Linux 需要本机已有 OpenGL/X11 相关开发包。

## 目录

```text
assets/                 游戏贴图、角色帧、Boss、日文 UI、知识页贴图
assets/data/learning.tsv 外部题库/知识库数据
src/main.cpp             游戏主程序、渲染、输入、碰撞、NPC、战斗
```

## GitHub 发布

```bash
git init
git add .
git commit -m "Initial Skill Quest demo"
git branch -M main
git remote add origin <your-github-repo-url>
git push -u origin main
```

公开发布前，请确认你提供的角色和 Boss 图片拥有可公开分发的授权；如果没有，建议替换为自制或可商用素材。
