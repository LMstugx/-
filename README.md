# stugx game

`stugx game` 是一个全 C++ 制作的 2D 学习 RPG。玩家在 HD-2D 风格大厅中移动，与知识库、技能树、闯关入口三个 NPC 交互，通过阅读知识页解锁 Boss，再用代码补全题进行回合制战斗。

## 内容

- 语言：C、C++、Go、Java、C#
- Boss：每门语言 73 个，共 365 个
- 题目：每个 Boss 5 道代码补全题，共 1825 道
- 数据：题库和知识库从 `assets/data/learning.tsv` 加载
- 流程：先阅读知识页，再挑战对应 Boss
- 战斗：答对造成伤害并叠加 combo，答错受到反击
- 场景：像素材质、前后景分层、光源、阴影和景深风格的 2D 大厅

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
.\build\Release\stugx_game.exe
```

### macOS

```bash
brew install cmake
cmake -S . -B build
cmake --build build
./build/stugx_game
```

### Linux

```bash
cmake -S . -B build
cmake --build build
./build/stugx_game
```

Linux 需要本机已安装 OpenGL/X11 相关开发包。

## 目录

```text
include/stugx_game/    公共头文件和共享数据结构
src/main.cpp           程序入口
src/Game.cpp           游戏主循环、渲染、数据加载、战斗和大厅逻辑
assets/                游戏贴图、角色帧、Boss、日文 UI、知识页贴图
assets/data/learning.tsv 外部题库和知识库数据
```

## 发布

源码仓库不要提交 `build/`、`.zip` 或 Windows 便携包目录。给普通玩家发布时，把编译出的 `stugx_game.exe` 和完整 `assets/` 放在同一个目录，再压缩上传到 GitHub Releases。

公开发布前，请确认角色、Boss 图片和其他素材拥有可公开分发授权。
