# MeshSelectEdit

OpenGL 网格框选 / 多段线裁切 / 贴面测距。选区语义：擦除内部、保留外部；部分裁只处理前层候选。

| 模式 | 行为 |
|------|------|
| **A** | 离屏 PrimitiveID → 整 cell 删除 |
| **B** | 中点细分后按屏幕重心删除内部 |
| **C** | 选区有限边屏幕直线剖三角 → 重心取舍（主路径） |

- 方案与数据流：[DESIGN.md](DESIGN.md)
- 工程约束与失败模式：[ENGINEERING_NOTES.md](ENGINEERING_NOTES.md)
- 核心实现：`src/edit/ClipByLoop.cpp`（C）、`Application::doCommit`（候选扩环）

## 依赖

- C++17、CMake
- 首次配置需联网：FetchContent 拉取 GLFW 3.4、Dear ImGui v1.91.0
- 已 vendored：`third_party/tiny_obj_loader.h`、`glad`、`stb_image.h`

## 构建

```bat
build_mingw.bat
build_mingw\MeshSelectEdit.exe
```

默认加载 `assets/spot.obj`（可传其它 OBJ 路径）。

## 操作

| 输入 | 作用 |
|------|------|
| 1 / 2 / 3 / 4 | 框选 / 多段线 / 点选面 / 测量 |
| Tab | A → B → C（非测量） |
| M | 测量：沿边 ↔ 直线 ↔ 投面 ↔ 测地 |
| LMB | 当前工具（测量：两点贴面） |
| 双击 / Enter | 多段线闭合提交 |
| Esc | 取消当前折线 / 测点；测量再按清空全部 |
| RMB / MMB / Wheel | 旋转 / 平移 / 缩放 |
| W | 着色显示切换 |
| Delete | 删点选面 / 删末条测量 |

## 目录

```text
src/
  app/       交互、提交、UI
  select/    框选 / 多段线 / 点选
  measure/   测距：沿边 / 直线 / 投面累加 / 细分图测地
  edit/      ClipByLoop（B / C）
  render/    Camera / MeshRenderer / MeasureRenderer / IdPicker
  mesh/      TriMesh、OBJ
  math/      向量 / 矩阵 / PIP
```
