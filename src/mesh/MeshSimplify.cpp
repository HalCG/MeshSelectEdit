#include "mesh/MeshSimplify.hpp"
#include "mesh/MeshConvert.hpp"

#include <vcg/complex/algorithms/local_optimization.h>
#include <vcg/complex/algorithms/update/bounding.h>
#include <vcg/complex/algorithms/update/topology.h>
#include <vcg/complex/algorithms/update/normal.h>
#include <vcg/complex/allocate.h>

#include <algorithm>
#include <limits>

bool meshQuadricSimplify(TriMesh& mesh, const MeshSimplifyParams& params, std::string& err) {
    if (mesh.empty()) {
        err = "空网格";
        return false;
    }

    // 1) 导入并建拓扑（QEM 需要 VF，以便枚举可坍缩边与更新邻域）
    VcgMesh vm;
    if (!triMeshToVcg(mesh, vm, err)) return false;

    int target = params.targetFaceNum;
    if (target <= 0) target = std::max(1, vm.fn / 2);
    target = std::min(target, vm.fn);
    if (target >= vm.fn) {
        err = "目标面数不小于当前面数";
        return false;
    }

    // 2) 与 MeshLab ExtraMeshFilterPlugin::FP_QUADRIC_SIMPLIFICATION 对齐的关键参数
    vcg::tri::TriEdgeCollapseQuadricParameter qparams;
    qparams.QualityThr = params.qualityThr;           // 面形状质量阈值
    qparams.PreserveBoundary = params.preserveBoundary;
    qparams.OptimalPlacement = params.optimalPlacement;
    qparams.QualityCheck = true;                      // 坍缩后若产生极差三角则抬高代价/拒绝
    qparams.ScaleIndependent = true;                  // 误差相对包围盒尺度归一，便于不同尺寸模型共用阈值
    qparams.PreserveTopology = false;                 // true 会禁止改变亏格等；人脸扫描一般可关以多删面

    // MeshLab 无选区保边界时的惯用开关：
    //   FastPreserveBoundary：给边界边二次型加大权重，而不是走较慢的严格 PreserveBoundary 路径。
    //   打开 Fast 后会把 PreserveBoundary 置回 false（二者互斥语义）。
    if (qparams.PreserveBoundary) {
        qparams.FastPreserveBoundary = true;
        qparams.PreserveBoundary = false;
    }

    // 3) LocalOptimization：优先队列（堆）反复取出「代价最小」的边坍缩，直到面数达标
    //    Init<VcgTriEdgeCollapse>：为每条候选边计算 QEM 代价并入堆
    //    DoOptimization：执行一批坍缩并刷新受影响边的代价
    //    Finalize：清理临时数据
    vcg::tri::UpdateBounding<VcgMesh>::Box(vm);
    vcg::LocalOptimization<VcgMesh> session(vm, &qparams);
    session.Init<VcgTriEdgeCollapse>();
    session.SetTargetSimplices(target);   // 目标单纯形数 ≈ 目标三角面数
    session.SetTimeBudget(0.5f);          // 每轮最多跑约 0.5s，便于将来接进度回调
    session.SetTargetOperations(100000);  // 单轮操作上限，避免死循环

    const double targetError = std::numeric_limits<double>::max(); // 不设误差上限，只看面数
    while (session.DoOptimization() && vm.fn > target && session.currMetric < targetError) {
        // 同步执行；大网格时 UI 会卡住直到结束（与 MeshLab 插件同一模型）
    }
    session.Finalize<VcgTriEdgeCollapse>();

    // 4) 压缩懒删除元素，重建邻接与法线，再导出
    vcg::tri::Allocator<VcgMesh>::CompactEveryVector(vm);
    vcg::tri::UpdateTopology<VcgMesh>::VertexFace(vm);
    vcg::tri::UpdateNormal<VcgMesh>::PerVertexNormalizedPerFaceNormalized(vm);

    TriMesh out;
    if (!vcgToTriMesh(vm, out, err)) return false;
    mesh = std::move(out);
    return true;
}
