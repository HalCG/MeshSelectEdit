#pragma once
#include "mesh/TriMesh.hpp"
#include <string>

// Quadric Edge Collapse 网格简化（MeshLab「Simplification: Quadric Edge Collapse Decimation」）。
// 实现：vcg::tri::TriEdgeCollapseQuadric + LocalOptimization
// 论文根基：Garland & Heckbert, SIGGRAPH 97 — Surface Simplification Using Quadric Error Metrics
// 原理：docs/网格平滑与简化原理.md §3

struct MeshSimplifyParams {
    int targetFaceNum = 0;         // 目标三角面数；<=0 时取当前面数的一半
    bool preserveBoundary = true;  // 尽量少动边界（外轮廓、孔洞边）
    bool optimalPlacement = true;  // true：坍缩后顶点放到二次型最小点；false：落到端点之一（更保 UV）
    float qualityThr = 0.3f;       // 差三角形惩罚阈值 [0,1]；越小越宽松
};

bool meshQuadricSimplify(TriMesh& mesh, const MeshSimplifyParams& params, std::string& err);
