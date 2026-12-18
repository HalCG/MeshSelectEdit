#pragma once
#include "mesh/TriMesh.hpp"
#include <string>

// Laplacian 网格平滑（MeshLab filter「Laplacian Smooth」同款内核）。
// 实现：vcg::tri::Smooth::VertexCoordLaplacian
// 原理：docs/网格平滑与简化原理.md §2

struct MeshSmoothParams {
    int steps = 3;              // 全网迭代轮数；越大越光顺，也越易收缩体积
    bool cotangentWeight = true; // true=余切权（更保形状）；false=伞形权（邻点等权）
    bool smoothBoundary = true;  // false 时清边界标志，边界顶点几乎不动，减轻外轮廓内缩
};

// 就地修改 mesh；失败时 mesh 不变语义不保证（当前失败多在转换阶段）
bool meshLaplacianSmooth(TriMesh& mesh, const MeshSmoothParams& params, std::string& err);
