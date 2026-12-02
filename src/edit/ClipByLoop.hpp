#pragma once
#include "mesh/TriMesh.hpp"
#include "render/Camera.hpp"
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

// 裁剪结果：ok=false 时 message 说明原因；成功则 keptFaces=保留三角数
struct ClipResult {
    bool ok = false;
    std::string message;
    size_t keptFaces = 0;
};

// 屏幕选区裁剪输入（模式 B / C 共用）
struct ViewLoopClipInput {
    const Camera* camera = nullptr;
    std::vector<Vec2> screenLoop; // 屏幕闭合折线，原点在左上（与 framebuffer 一致）
    int fbW = 1;
    int fbH = 1;
    // 非空：只剖这些前层候选三角，其余整面保留 → 防止切穿背面
    const std::unordered_set<uint32_t>* onlyCells = nullptr;
};

// ---------------------------------------------------------------------------
// 模式 B（旁路）：中点递归四分 → 叶子屏幕重心判内外
// 更细但易锯齿；边界跟随框/折线用模式 C。
// ---------------------------------------------------------------------------
ClipResult clipMeshByScreenSubdiv(TriMesh& mesh, const ViewLoopClipInput& in, bool keepInside = false,
                                  int maxDepth = 6);

// ---------------------------------------------------------------------------
// 模式 C（定稿主路径）：选区「有限边」在屏幕上当刀，逐条剖三角，再重心取舍
//
// 形象：
//   选区边像一把有限长度的刀，只在与三角屏幕投影相交时切开该三角；
//   交点落在三角边上（插新顶点）；剖完后看每片小三角的屏幕重心在不在选区内。
//   语义默认 keepInside=false → 擦内部、留外部。
//
// 三件套：
//   1) 有限段才下刀（避免无限直线划开整脸）
//   2) 交点 = 屏幕参数 + 射线打三角平面（透视正确）
//   3) 屏幕重心 PIP 取舍
// ---------------------------------------------------------------------------
ClipResult clipMeshByScreenExact(TriMesh& mesh, const ViewLoopClipInput& in, bool keepInside = false);
