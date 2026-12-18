#include "mesh/MeshConvert.hpp"

#include <vcg/complex/allocate.h>
#include <vcg/complex/algorithms/update/topology.h>
#include <vcg/complex/algorithms/update/normal.h>
#include <vcg/complex/algorithms/update/bounding.h>
#include <vcg/complex/algorithms/clean.h>

#include <algorithm>

bool triMeshToVcg(const TriMesh& in, VcgMesh& out, std::string& err) {
    out.Clear();
    if (in.empty() || in.positions.empty()) {
        err = "空网格";
        return false;
    }
    const size_t vn = in.positions.size();
    const size_t fn = in.triangleCount();
    if (fn == 0) {
        err = "无三角面";
        return false;
    }

    // ---- 顶点：坐标 / 法线 / UV 一一写入 ----
    // Allocator::AddVertices 返回指向首个新顶点的迭代器，随后 ++ 填满
    auto vi = vcg::tri::Allocator<VcgMesh>::AddVertices(out, static_cast<int>(vn));
    for (size_t i = 0; i < vn; ++i) {
        const Vec3& p = in.positions[i];
        vi->P() = VcgMesh::CoordType(p.x, p.y, p.z);
        if (i < in.normals.size()) {
            const Vec3& n = in.normals[i];
            vi->N() = VcgMesh::CoordType(n.x, n.y, n.z);
        }
        if (i < in.uvs.size()) {
            vi->T().U() = in.uvs[i].x;
            vi->T().V() = in.uvs[i].y;
        } else {
            vi->T().U() = 0.0f;
            vi->T().V() = 0.0f;
        }
        ++vi;
    }

    // ---- 面：存三个「顶点指针」，不是整数索引 ----
    // 因此后面 Clean/Compact 移动向量时必须由 VCG 自己维护指针，或先 Compact 再建拓扑
    auto fi = vcg::tri::Allocator<VcgMesh>::AddFaces(out, static_cast<int>(fn));
    for (size_t t = 0; t < fn; ++t, ++fi) {
        const uint32_t i0 = in.indices[t * 3 + 0];
        const uint32_t i1 = in.indices[t * 3 + 1];
        const uint32_t i2 = in.indices[t * 3 + 2];
        if (i0 >= vn || i1 >= vn || i2 >= vn) {
            err = "索引越界";
            out.Clear();
            return false;
        }
        fi->V(0) = &out.vert[i0];
        fi->V(1) = &out.vert[i1];
        fi->V(2) = &out.vert[i2];
    }

    // 去重/去未引用：OBJ 偶发重复点会让 QEM 堆出现退化边
    vcg::tri::Clean<VcgMesh>::RemoveDuplicateVertex(out);
    vcg::tri::Clean<VcgMesh>::RemoveUnreferencedVertex(out);
    // 压缩后 vert/face 连续，IsD 空洞被挤掉；指针相对位置更新
    vcg::tri::Allocator<VcgMesh>::CompactEveryVector(out);
    // VF 邻接：平滑 AccumulateLaplacian / 简化边环更新的前置条件
    vcg::tri::UpdateTopology<VcgMesh>::VertexFace(out);
    vcg::tri::UpdateNormal<VcgMesh>::PerVertexNormalizedPerFaceNormalized(out);
    // 包围盒：ScaleIndependent 等简化度量会参考 bbox 尺度
    vcg::tri::UpdateBounding<VcgMesh>::Box(out);
    return true;
}

bool vcgToTriMesh(const VcgMesh& in, TriMesh& out, std::string& err) {
    std::vector<Vec3> pos;
    std::vector<Vec3> nrm;
    std::vector<Vec2> uv;
    std::vector<uint32_t> idx;
    pos.reserve(static_cast<size_t>(std::max(0, in.vn)));
    idx.reserve(static_cast<size_t>(std::max(0, in.fn)) * 3);

    // VCG 删除是「懒删除」：元素仍在 vector 里但标 IsD()。
    // 导出时只收活顶点，并用 map[旧下标] → 新紧凑下标。
    std::vector<int> map(in.vert.size(), -1);
    for (size_t i = 0; i < in.vert.size(); ++i) {
        const VcgVertex& v = in.vert[i];
        if (v.IsD()) continue;
        map[i] = static_cast<int>(pos.size());
        pos.push_back(Vec3{v.P().X(), v.P().Y(), v.P().Z()});
        nrm.push_back(Vec3{v.N().X(), v.N().Y(), v.N().Z()});
        uv.push_back(Vec2{v.T().U(), v.T().V()});
    }

    for (const VcgFace& f : in.face) {
        if (f.IsD()) continue;
        // Index(mesh, ptr)：由顶点指针反查在 vert[] 中的下标
        const size_t i0 = vcg::tri::Index(in, f.cV(0));
        const size_t i1 = vcg::tri::Index(in, f.cV(1));
        const size_t i2 = vcg::tri::Index(in, f.cV(2));
        if (i0 >= map.size() || i1 >= map.size() || i2 >= map.size() ||
            map[i0] < 0 || map[i1] < 0 || map[i2] < 0) {
            err = "面顶点映射失败";
            return false;
        }
        idx.push_back(static_cast<uint32_t>(map[i0]));
        idx.push_back(static_cast<uint32_t>(map[i1]));
        idx.push_back(static_cast<uint32_t>(map[i2]));
    }

    if (idx.empty()) {
        err = "导出后面为空";
        return false;
    }
    out.replaceFrom(std::move(pos), std::move(nrm), std::move(uv), std::move(idx));
    // 简化/平滑后法线可能过时；统一按三角面积加权重算
    out.computeNormals();
    return true;
}
