#pragma once

// =============================================================================
// VcgTypes.hpp — 为本工程定制的最小 VCG 网格类型
//
// 背景：
//   MeshLab 的「Laplacian Smooth / Quadric Edge Collapse」并不在 Qt 插件里实现，
//   真正算法在 vcglib（third_party/vcglib）。vcglib 是「组件拼装」式网格库：
//   顶点/面没有写死全部属性，而是用模板组件（Coord、Normal、VFAdj…）按需组合。
//
// 本文件对齐 vcglib/apps/tridecimator 的最小需求，并额外挂上：
//   - Normal3f / TexCoord2f：方便写回 TriMesh 与贴图
//   - 每顶点 Quadric + VcgQInfoUv：边坍缩代价与 UV 合并
//
// 原理说明见：docs/网格平滑与简化原理.md
// =============================================================================

#include <vcg/complex/complex.h>
#include <vcg/complex/algorithms/local_optimization.h>
#include <vcg/complex/algorithms/local_optimization/tri_edge_collapse_quadric.h>

class VcgVertex;
class VcgEdge;
class VcgFace;

// UsedTypes：把 Vertex/Edge/Face 三类绑在一起，供组件宏解析互相引用的指针类型
struct VcgUsedTypes
    : public vcg::UsedTypes<vcg::Use<VcgVertex>::AsVertexType,
                            vcg::Use<VcgEdge>::AsEdgeType,
                            vcg::Use<VcgFace>::AsFaceType> {};

// -----------------------------------------------------------------------------
// 顶点组件说明（缺一则平滑/简化可能编不过或运行异常）：
//   VFAdj      — 顶点→入射面邻接，Laplacian 累加邻域、边坍缩更新拓扑都靠它
//   Coord3f    — 三维坐标 P()
//   Normal3f   — 顶点法线 N()
//   TexCoord2f — 每顶点 UV：T().U() / T().V()（本工程 TriMesh 也是每顶点 UV）
//   Mark       — 增量标记，局部优化堆里判断「边是否过期」
//   Qualityf   — 标量质量（简化参数里可作权重；默认未启用 QualityWeight）
//   BitFlags   — 删除/边界/可写等标志位（IsD / IsB / IsW …）
// 另：成员 Qd() 返回该顶点的误差二次型，供 QEM 累加
class VcgVertex
    : public vcg::Vertex<VcgUsedTypes,
                         vcg::vertex::VFAdj,
                         vcg::vertex::Coord3f,
                         vcg::vertex::Normal3f,
                         vcg::vertex::TexCoord2f,
                         vcg::vertex::Mark,
                         vcg::vertex::Qualityf,
                         vcg::vertex::BitFlags> {
public:
    // TriEdgeCollapseQuadric / QInfo 约定：顶点必须能取到可写的 Quadric
    vcg::math::Quadric<double>& Qd() { return q_; }

private:
    vcg::math::Quadric<double> q_;
};

class VcgEdge : public vcg::Edge<VcgUsedTypes> {};

// 面组件：
//   VFAdj     — 与顶点侧组成 VF 环
//   VertexRef — 三个顶点指针 V(0..2)
//   Normal3f  — 面法线（质量/法向检查会用到）
//   BitFlags  — 删除与边界边标志等
class VcgFace : public vcg::Face<VcgUsedTypes,
                                 vcg::face::VFAdj,
                                 vcg::face::VertexRef,
                                 vcg::face::Normal3f,
                                 vcg::face::BitFlags> {};

// 三角网格容器：vert / face 向量 + vn/fn 等计数
class VcgMesh : public vcg::tri::TriMesh<std::vector<VcgVertex>, std::vector<VcgFace>> {};

// 一条待坍缩边的两端点对（LocalOptimization 堆元素的操作对象）
using VcgVertexPair = vcg::tri::BasicVertexPair<VcgVertex>;

// -----------------------------------------------------------------------------
// QInfo 助手：把「二次型存哪、权重多少、合并属性怎么做」从算法类里解耦出来。
// 默认 QInfoStandard 的 Merge 是空操作；这里在坍缩时把被删顶点的 UV 与幸存顶点平均，
// 减轻 OptimalPlacement 移动顶点后贴图错位（非 WedgeTexCoord 级保 UV，但是实用折中）。
class VcgQInfoUv {
public:
    static void Init() {}
    static vcg::math::Quadric<double>& Qd(VcgVertex& v) { return v.Qd(); }
    static vcg::math::Quadric<double>& Qd(VcgVertex* v) { return v->Qd(); }
    // 顶点权重：>1 更「贵」、更难被删；此处均匀为 1
    static VcgVertex::ScalarType W(VcgVertex*) { return 1.0; }
    static VcgVertex::ScalarType W(VcgVertex&) { return 1.0; }
    // dest 为坍缩后留下的顶点，del 为被合并掉的顶点
    static void Merge(VcgVertex& dest, const VcgVertex& del) {
        dest.T().U() = (dest.T().U() + del.T().U()) * 0.5f;
        dest.T().V() = (dest.T().V() + del.T().V()) * 0.5f;
    }
};

// 一次「边坍缩」局部修改：继承 Quadric 代价实现，交给 LocalOptimization 调度
class VcgTriEdgeCollapse
    : public vcg::tri::TriEdgeCollapseQuadric<VcgMesh, VcgVertexPair, VcgTriEdgeCollapse, VcgQInfoUv> {
public:
    using TECQ = vcg::tri::TriEdgeCollapseQuadric<VcgMesh, VcgVertexPair, VcgTriEdgeCollapse, VcgQInfoUv>;
    inline VcgTriEdgeCollapse(const VcgVertexPair& p, int i, vcg::BaseParameterClass* pp) : TECQ(p, i, pp) {}
};
