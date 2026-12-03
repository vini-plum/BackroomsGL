# BackroomsGL — 第一人称「后室」漫游 Demo

计算机图形图像处理课程上机作业。纯 C++17 + OpenGL 3.3 Core（GLAD + GLFW + GLM）实现，
不使用任何游戏引擎、模型加载库（assimp）、图片/贴图/音频资源。所有几何、纹理、字体、
小地图均在运行时由代码生成。

![出生点走廊](docs/shots/01_spawn.png)

## 1. 环境要求

| 项 | 版本 / 说明 |
| --- | --- |
| 编译器 | MSVC 2022（x64，Release） |
| 图形 API | OpenGL 3.3 Core Profile |
| 依赖 | GLAD（随仓库提供）、GLFW 3.5.1（随仓库提供 Release 静态库）、GLM（随仓库提供头文件） |
| 运行库 | `/MD`（Release CRT），因此链接的 `glfw3.lib` 必须同为 Release 版 |

`third_party/` 内已内置全部依赖，无需另行下载：

```
third_party/glad/        glad.c + glad.h + khrplatform.h
third_party/include/GLFW glfw3.h / glfw3native.h（3.5.1）
third_party/include/glm  完整 GLM 头文件
third_party/lib/glfw3.lib GLFW 3.5.1 x64 Release 静态库（718 KB）
```

## 2. 编译

在工程根目录执行：

```bat
build.bat
```

产物为 `build\Backrooms.exe`。

`build.bat` 内部做了三件事：调用 `vcvars64.bat` 初始化 MSVC 环境；显式补齐 Windows SDK 的
`Include` / `Lib` 路径（部分机器上 vcvars 不会自动加入 `ucrt`）；用 `cl` 编译
`src/*.cpp` + `third_party/glad/src/glad.c`，链接 `glfw3.lib opengl32.lib user32.lib gdi32.lib shell32.lib`。

PowerShell 里 `cmd` 可能不在 PATH，可用绝对路径调用：

```powershell
cd <工程根>
& 'C:\Windows\System32\cmd.exe' /c 'build.bat'
```

## 3. 运行

```bat
build\Backrooms.exe
```

| 操作 | 说明 |
| --- | --- |
| `W / A / S / D` | 前后左右移动 |
| 鼠标移动 | 转头（左右偏航、上下俯仰，俯仰限制 ±89°） |
| `Shift` | 加速 |
| `F` | 开关头灯 |
| `Esc` | 退出 |

- 每次启动按系统时间取种子，重新生成一套迷宫、坡地、灯具与杂物布局。
- 窗口标题栏每 0.25 s 刷新一次：`Backrooms | FPS: 60.0 | Pos: (x.xx, y.yy, z.zz)`。
- 右上角为俯视小地图，随玩家位置实时更新。

命令行参数：

```bat
build\Backrooms.exe --seed 20261129      :: 固定布局，便于复现
build\Backrooms.exe --selftest           :: 结构自检（连通性/穿墙/出界），打印 SELFTEST 结果
build\Backrooms.exe --shots docs\shots --seed 20261129 --frames 4
                                         :: 无人值守批量截图（隐藏窗口，自动选取 9 个机位）
```

`--shots` 会先把画面写成 BMP，再转成 PNG 放到目标目录（工程内已提供转换好的 PNG）。

## 4. 目录结构

```
BackroomsGL/
├─ build.bat                 编译脚本（MSVC + Windows SDK 路径修正）
├─ include/
│  ├─ Shader.h               着色器编译封装（从磁盘读取 .vert/.frag）
│  └─ Camera.h               第一人称相机（Yaw/Pitch，单位：度）
├─ src/
│  ├─ Maze.h / Maze.cpp      迷宫/高度场/灯具/碰撞/可见性/统计
│  ├─ SceneBuilder.h/.cpp    静态几何生成（墙、地、天花、灯、纸箱、EXIT 牌、人形剪影）
│  ├─ Hud.h / Hud.cpp        程序化 5×7 字体图集 + 小地图 + 立即模式四边形批处理
│  └─ main.cpp               窗口/输入/双 FBO 渲染/光源收集/实体逻辑/自检/截图
├─ shaders/
│  ├─ scene.vert / scene.frag   场景绘制（程序化材质、12 路点光源、exp2 雾）
│  ├─ post.vert / post.frag     后处理（轻微模糊、暗角、胶片颗粒、色调曲线）
│  ├─ overlay.vert / overlay.frag  HUD / 小地图
│  └─ dust.vert / dust.frag     尘埃点精灵
├─ docs/
│  ├─ 项目说明文档.md         设计意图与逐项验收对照（配 9 张截图）
│  ├─ 项目说明文档.docx       同上，提交用 Word 版本
│  └─ shots/                  01_spawn … 09_clutter 九张场景截图
└─ third_party/               GLAD / GLFW / GLM
```

## 5. 实现要点（速览）

- **布局**：25×25 单元、单元 4 m，即 100×100 m 区域。网格迷宫（DFS 递归回溯）+ 16% 概率破墙
  形成回环与分支 + 6 个 2×2 小空腔，保证连通、≥6 条走廊、多个转角、至少一个分支。
- **地形**：BFS 随机游走给每个单元赋高度（每步 ±1.45 m，截断 ±2.2 m），再做 2 次邻域平滑，
  形成缓坡与台地；地面用与高度场完全一致的对角线三角形插值，避免"视觉地面"与碰撞地面分离。
- **碰撞**：圆形碰撞体（半径 0.30 m）对封闭格 + 纸箱 AABB 分轴判定，可贴墙滑行，不会穿墙、
  不会掉出地面、不会穿出天花板（走廊净高 ≥2.0 m，视点 1.62 m）。
- **光照**：荧光灯按"曼哈顿距离 ≥3"间隔布点（每套布局约 62–75 个），12% 全灭、22% 闪烁；
  每帧取距相机最近的 12 盏上传 GPU，衰减为 `1/(1+0.085d+0.032d²)`，再加一盏跟随相机的头灯。
- **雾**：`1-exp(-(density*dist)^2)`，密度 0.050，雾色偏暗黄绿，远处走廊自然"化开"。
- **后处理**：双 FBO（场景 → 后处理 → HUD 同 FBO 读出），轻微高斯模糊 + 暗角 + 胶片颗粒 +
  `col/(col+0.72)*1.06` 胶片曲线。
- **纹理**：全部在 `scene.frag` 内用 value-noise / fbm 程序化生成（墙纸竖条纹、霉斑、水渍、
  地毯纤维与脏污、天花吸音板缝隙、纸箱瓦楞与胶带、EXIT 牌丝印）。
- **自检**：`--selftest` 对 6 个种子各随机行走 360 s，校验连通性、穿墙、出界、卡死。

## 6. 验收数据（`--selftest`，本机实测）

```
seed 1: open=315 corridors=99 junctions=69 deadEnds=6  loops=17 lamps=71 floor=[-2.20, 2.20] maxSlope/0.3m=0.161
seed 2: open=320 corridors=86 junctions=81 deadEnds=10 loops=20 lamps=68 floor=[-2.20, 2.20] maxSlope/0.3m=0.158
seed 3: open=316 corridors=83 junctions=69 deadEnds=9  loops=21 lamps=71 floor=[-2.20, 2.20] maxSlope/0.3m=0.159
seed 4: open=322 corridors=90 junctions=80 deadEnds=8  loops=23 lamps=71 floor=[-2.20, 2.20] maxSlope/0.3m=0.127
seed 5: open=315 corridors=93 junctions=72 deadEnds=9  loops=18 lamps=75 floor=[-2.20, 2.20] maxSlope/0.3m=0.174
seed 6: open=322 corridors=92 junctions=82 deadEnds=9  loops=23 lamps=69 floor=[-2.20, 2.20] maxSlope/0.3m=0.170
walk: 360s  insideWall=0  OOB=0  stuck=0
SELFTEST: PASS
```

## 7. 说明

- 工程内 `include/Shader.h`、`include/Camera.h` 沿用课程提供的封装（Shader 构造即从磁盘读取并编译
  着色器，Camera 的 Yaw/Pitch 以度为单位），其余代码为本次作业自行实现。
- 场景无音频、无贴图文件、无外部模型，符合"禁止外部资源"的约束。
- 氛围设计逐项说明见 `docs/项目说明文档.md`。
