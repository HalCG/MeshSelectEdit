# MeshSelectEdit · 设计

独立 OpenGL 实现（不依赖 VTK/Qt）。工具：框选、多段线、点选面、测量。选区统一语义：擦内部、留外部；部分裁仅动 GPU 前层候选。

## 1. 模式

| 模式 | 行为 | 边界 |
|------|------|------|
| **A 整 cell** | 离屏 ID → 整三角删除 | 台阶，快 |
| **B 中点细分** | 相交三角递归中点四分 → 叶子重心删内部 | 更细，易锯齿 |
| **C 沿线剖分** | 选区有限段 × 屏幕直线剖三角 → 重心取舍 | 跟笔画（主路径） |

## 2. 决策

| 项 | 决定 |
|----|------|
| 栈 | C++17 · GLFW · OpenGL 3.3 · Dear ImGui · tinyobj / glad |
| 刀空间 | 屏幕投影 + PIP / 边直线；不用贴表环拟合世界平面当刀 |
| 候选 | IdPicker 前层 + 邻接扩环；禁止「投影碰上就切」 |
| 多段线数据 | **屏幕 `Vec2` 点列**；绘制为 ImGui 2D overlay，不是贴面三维 Actor |
| 多段线交互 | 单击加点；双击闭合提交（Enter 备选） |
| 预览 | 绘制中仅 2D overlay；提交后清空 |
| 浏览 | 右键旋转 · 中键平移 · 滚轮缩放 |

### 屏幕折线 vs 贴面折线

本工程选区折线：

```text
屏幕采样 → path_ / screenLoop（Vec2）
  → overlay 预览
  → finalize：AABB+PIP / 离屏 ID → cellIds
  → A 整删 或 C 以 screenLoop 为有限刀
```

测量工具（`ToolType::Measure` / `src/measure`）走贴面三维管线，与选区 overlay 分离。二者不要混用。Mode C 中 `cutPointOnEdge` 的射线打**当前三角平面**，只为交点透视校正，不表示选区折线已贴面。

## 3. 模式 C 数据流

```text
onlyCells（前层种子 + 扩环）
  → 与选区屏幕相交的三角
  → 每条选区边：segHitsFace（有限段）→ splitByLine（直线剖）
  → 小片屏幕重心 PIP → 擦内部
```

约束：有限段才下刀；交点屏幕参数 + 射线打三角平面；不对选区边密采样；不用无限直线剖全网。

## 4. 模式 B 数据流

```text
候选与选区相交 → 边中点四分递归
  → 叶子过小或达深度 → 重心在选区内则丢弃
```

## 5. 测量算法

取点：屏幕点击 → `screenToRay` → 与三角网格求最近前向交点 → `MeshHit`（世界坐标）。结果折线存世界坐标，由 `MeasureRenderer` 画三维 `LINE_STRIP`，长度标签再投回屏幕。

| 子模式 | 原理 | 与视角 |
|--------|------|--------|
| **沿边 EdgePath** | 顶点为节点、cell 边为权（边长）→ Dijkstra | 无关 |
| **直线 Euclidean** | \|B−A\| 空间弦 | 无关 |
| **投面 SurfaceProject** | 屏幕上 A→B 密采样 → 每点再射线 ∩ 网格 → 折线累加 | **有关** |
| **测地 SurfaceGeodesic** | 临时加密图 + 同一 Dijkstra（可斜穿三角） | 无关 |

### 沿边图

节点 = mesh 顶点；无向边 = 三角三条边，权重 = 欧氏边长。端点吸附到最近顶点后 Dijkstra。

### 测地临时图（不改写 mesh）

常驻缓存（网格或 `geodesicSubdiv` 变化时重建）：

1. 节点：全部原顶点 + 每条唯一边上按 `geodesicSubdiv` 均分插入的内分点  
2. 对每个三角：收集其边界上全部采样点（三顶点 + 三边内分点），**两两相连**，权 = 欧氏距离  
3. 三角为平面，边界两点弦落在面内，等价于面内最短段，故路径可斜穿三角

查询时再临时扩展：

1. 复制常驻图，把命中点 A、B 加成新节点  
2. A 连到所在三角全部边界采样点（B 同理）；同三角则直连 A–B  
3. Dijkstra(A→B)；本次扩图用完即弃，常驻图保留  

沿边与测地共用 `dijkstraPath`；差别只在图的疏密与是否允许面内弦。

### 投面累加

将 A、B 投到屏幕，在屏幕线段上按 `projectSamples` 取点，每点再射线打网格得贴面点，相邻距离累加。跟当前相机有关；中间射线未命中则跳过该采样。

## 6. 网格平滑与简化（vcglib）

算法来自 MeshLab 底层 **vcglib**（源码在 `third_party/vcglib`，GPL-3.0），不引入 MeshLab/Qt：

| 功能 | VCG API | UI |
|------|---------|-----|
| Laplacian 平滑 | `tri::Smooth::VertexCoordLaplacian` | 迭代次数、Cotangent、是否平滑边界 |
| Quadric 边坍缩简化 | `TriEdgeCollapseQuadric`（对齐 MeshLab Quadric Decimation） | 目标面数、保边界、最优顶点位置；面板常显当前面数 |

数据流：`TriMesh` → `VcgMesh` → 算法 → 写回 `TriMesh`（`src/mesh/MeshSmooth*` / `MeshSimplify*`）。

**原理（Laplace / QEM、参数含义、与上游文件对照）**：见 [docs/网格平滑与简化原理.md](docs/网格平滑与简化原理.md)。

## 7. 操作摘要

| 输入 | 作用 |
|------|------|
| 1 / 2 / 3 / 4 | 框选 / 多段线 / 点选面 / 测量 |
| Tab | A → B → C（非测量） |
| M | 测量子模式循环 |
| 双击 / Enter | 折线闭合提交 |
| Esc | 取消选区 / 测点；测量再按清空 |
| RMB / MMB / Wheel | 旋转 / 平移 / 缩放 |
| Delete | 删点选面 / 删末条测量 |

失败模式与数值约束见 [ENGINEERING_NOTES.md](ENGINEERING_NOTES.md)。
