#pragma once
#include "mesh/TriMesh.hpp"
#include "mesh/VcgTypes.hpp"
#include <string>

// TriMesh（本工程并行数组）↔ VcgMesh（vcglib 指针拓扑）双向转换。
// 平滑/简化只在 VcgMesh 上跑，结果再压回 TriMesh 供渲染与选区。

// 导入：建顶点/面、清重复点、建 VF 拓扑、算法线与包围盒
bool triMeshToVcg(const TriMesh& in, VcgMesh& out, std::string& err);

// 导出：跳过已删除元素（IsD），压成紧凑索引缓冲；最后重算法线
bool vcgToTriMesh(const VcgMesh& in, TriMesh& out, std::string& err);
