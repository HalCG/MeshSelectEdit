#pragma once
#include "math/Types.hpp"
#include "mesh/TriMesh.hpp"
#include "render/Camera.hpp"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// 测量子模式（详见 DESIGN.md §5）
// - EdgePath：顶点 + cell 边权图 → Dijkstra（只沿边）
// - Euclidean：空间弦 |B−A|
// - SurfaceProject：屏幕密采样 → 射线投面 → 折线累加（跟视角）
// - SurfaceGeodesic：边上插分点 + 三角边界采样全连接 → 同一 Dijkstra（可穿三角，无关视角）
enum class MeasureKind {
    EdgePath = 0,
    Euclidean = 1,
    SurfaceProject = 2,
    SurfaceGeodesic = 3
};

inline constexpr int kMeasureKindCount = 4;

struct MeshHit {
    bool ok = false;
    uint32_t tri = 0;
    Vec3 world{};
    float t = 0; // 射线参数
    uint32_t nearestVert = 0;
};

// 一条已提交的三维测量折线（世界坐标）
struct MeasurePolyline {
    MeasureKind kind = MeasureKind::Euclidean;
    std::vector<Vec3> points;
    float length = 0;
};

bool rayHitMesh(const TriMesh& mesh, Vec3 origin, Vec3 dir, MeshHit& out);
MeshHit pickMesh(const TriMesh& mesh, const Camera& cam, float px, float py, int fbW, int fbH);
uint32_t snapHitToVertex(const TriMesh& mesh, const MeshHit& hit);

class MeasureSession {
public:
    MeasureKind kind = MeasureKind::EdgePath;
    int projectSamples = 32; // SurfaceProject：A–B 屏幕段采样段数
    int geodesicSubdiv = 4;  // SurfaceGeodesic：每条 mesh 边分成几段（≥2）

    void invalidateGraph() {
        graphDirty_ = true;
        surfDirty_ = true;
    }
    void clearPending();
    void clearAll();

    // 左键取点：第一点 pending；第二点按 kind 生成一条 MeasurePolyline
    std::string onClick(const TriMesh& mesh, const Camera& cam, float px, float py, int fbW,
                        int fbH);

    bool hasPending() const { return pendingCount_ > 0; }
    const MeshHit& pendingA() const { return pendingA_; }
    const MeshHit* pendingBPreview() const {
        return (pendingCount_ >= 1 && hasHover_ && pendingB_.ok) ? &pendingB_ : nullptr;
    }
    void setHover(const TriMesh& mesh, const Camera& cam, float px, float py, int fbW, int fbH);

    const std::vector<MeasurePolyline>& polylines() const { return polylines_; }
    void popLast();

private:
    // 沿边：顶点邻接图
    void ensureGraph(const TriMesh& mesh) const;
    // 测地：边上插点 + 每三角边界采样全连接（不写回 mesh）
    void ensureSurfGraph(const TriMesh& mesh) const;

    bool shortestEdgePath(const TriMesh& mesh, uint32_t a, uint32_t b, std::vector<Vec3>& outPts,
                          float& outLen) const;
    bool surfaceProjectPath(const TriMesh& mesh, const Camera& cam, int fbW, int fbH,
                            const MeshHit& a, const MeshHit& b, std::vector<Vec3>& outPts,
                            float& outLen) const;
    // 命中点临时挂到所在三角采样点上，再 Dijkstra
    bool shortestSurfaceGeodesic(const TriMesh& mesh, const MeshHit& a, const MeshHit& b,
                                 std::vector<Vec3>& outPts, float& outLen) const;

    static bool dijkstraPath(const std::vector<std::vector<std::pair<uint32_t, float>>>& adj,
                             const std::vector<Vec3>& pos, uint32_t src, uint32_t dst,
                             std::vector<Vec3>& outPts, float& outLen);

    MeshHit pendingA_{};
    MeshHit pendingB_{};
    int pendingCount_ = 0;
    bool hasHover_ = false;

    std::vector<MeasurePolyline> polylines_;

    // 沿边图
    mutable bool graphDirty_ = true;
    mutable std::vector<std::vector<std::pair<uint32_t, float>>> adj_;

    // 测地常驻图：surfPos_ = 原顶点 + 边内分点；surfAdj_ 邻接；surfTriNodes_[ti] 三角边界采样
    mutable bool surfDirty_ = true;
    mutable int surfBuiltSubdiv_ = 0;
    mutable std::vector<Vec3> surfPos_;
    mutable std::vector<std::vector<std::pair<uint32_t, float>>> surfAdj_;
    mutable std::vector<std::vector<uint32_t>> surfTriNodes_;
};
