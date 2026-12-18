#include "mesh/MeshSmooth.hpp"
#include "mesh/MeshConvert.hpp"

#include <vcg/complex/algorithms/smooth.h>
#include <vcg/complex/algorithms/update/flag.h>
#include <vcg/complex/algorithms/update/topology.h>
#include <vcg/complex/algorithms/update/normal.h>

#include <algorithm>

bool meshLaplacianSmooth(TriMesh& mesh, const MeshSmoothParams& params, std::string& err) {
    if (mesh.empty()) {
        err = "空网格";
        return false;
    }

    // 1) 转到带 VF 拓扑的 VcgMesh（平滑核只认 VCG 网格）
    VcgMesh vm;
    if (!triMeshToVcg(mesh, vm, err)) return false;

    // 2) 标记边界面/边：FaceBorderFromNone 根据「无对偶邻接」推断边界。
    //    MeshLab 里若关闭「1D Boundary Smoothing」，会 FaceClearB，
    //    使边界相关累加被跳过或削弱，从而减少外轮廓收缩。
    vcg::tri::UpdateFlags<VcgMesh>::FaceBorderFromNone(vm);
    if (!params.smoothBoundary) vcg::tri::UpdateFlags<VcgMesh>::FaceClearB(vm);

    // 3) 经典 Laplacian：
    //    每轮对每个顶点 i：
    //      sum = Σ_j w_ij * p_j ,  cnt = Σ_j w_ij
    //      p_i ← (p_i + sum) / (cnt + 1)     // 等价于朝邻域质心走半步/加权平均
    //    cotangentWeight=true 时 w_ij ∝ cot(对角)，见原理文档。
    //    第 3 参 SmoothSelected=false：整网平滑，不看选区标志。
    const int steps = std::max(1, params.steps);
    vcg::tri::Smooth<VcgMesh>::VertexCoordLaplacian(vm, steps, false, params.cotangentWeight, nullptr);

    // 4) 顶点动了，法线必须重算，否则光照发黑/闪烁
    vcg::tri::UpdateNormal<VcgMesh>::PerVertexNormalizedPerFaceNormalized(vm);

    // 5) 写回本工程 TriMesh（索引缓冲 + GPU dirty）
    TriMesh out;
    if (!vcgToTriMesh(vm, out, err)) return false;
    mesh = std::move(out);
    return true;
}
