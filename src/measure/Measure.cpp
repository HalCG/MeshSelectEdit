#include "measure/Measure.hpp"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <iomanip>
#include <limits>
#include <queue>
#include <sstream>
#include <unordered_map>

namespace {

bool rayTriangle(Vec3 orig, Vec3 dir, Vec3 v0, Vec3 v1, Vec3 v2, float& tOut, float& uOut,
                 float& vOut) {
    const float eps = 1e-7f;
    Vec3 e1 = v1 - v0;
    Vec3 e2 = v2 - v0;
    Vec3 p = cross(dir, e2);
    float det = dot(e1, p);
    if (std::fabs(det) < eps) return false;
    float inv = 1.0f / det;
    Vec3 tvec = orig - v0;
    float u = dot(tvec, p) * inv;
    if (u < 0.0f || u > 1.0f) return false;
    Vec3 q = cross(tvec, e1);
    float v = dot(dir, q) * inv;
    if (v < 0.0f || u + v > 1.0f) return false;
    float t = dot(e2, q) * inv;
    if (t < eps) return false;
    tOut = t;
    uOut = u;
    vOut = v;
    return true;
}

float polylineLength(const std::vector<Vec3>& pts) {
    float L = 0;
    for (size_t i = 1; i < pts.size(); ++i) L += (pts[i] - pts[i - 1]).length();
    return L;
}

std::string formatLen(float L, MeasureKind kind) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(4) << L;
    switch (kind) {
    case MeasureKind::EdgePath: os << " (沿边)"; break;
    case MeasureKind::SurfaceProject: os << " (投面)"; break;
    case MeasureKind::SurfaceGeodesic: os << " (测地)"; break;
    default: os << " (直线)"; break;
    }
    return os.str();
}

const char* kindHint(MeasureKind k) {
    switch (k) {
    case MeasureKind::EdgePath: return "沿边";
    case MeasureKind::SurfaceProject: return "投面";
    case MeasureKind::SurfaceGeodesic: return "测地";
    default: return "直线";
    }
}

struct EdgeKey {
    uint32_t a, b;
    bool operator==(EdgeKey o) const { return a == o.a && b == o.b; }
};

struct EdgeKeyHash {
    size_t operator()(EdgeKey e) const {
        return (size_t(e.a) * 1315423911u) ^ (size_t(e.b) * 2654435761u);
    }
};

EdgeKey makeEdge(uint32_t u, uint32_t v) {
    return u < v ? EdgeKey{u, v} : EdgeKey{v, u};
}

void addUndirected(std::vector<std::vector<std::pair<uint32_t, float>>>& adj, uint32_t a,
                   uint32_t b, float L) {
    if (a == b) return;
    adj[a].push_back({b, L});
    adj[b].push_back({a, L});
}

void dedupeAdj(std::vector<std::vector<std::pair<uint32_t, float>>>& adj) {
    for (auto& nbrs : adj) {
        std::sort(nbrs.begin(), nbrs.end(), [](const auto& x, const auto& y) {
            if (x.first != y.first) return x.first < y.first;
            return x.second < y.second;
        });
        size_t w = 0;
        for (size_t i = 0; i < nbrs.size(); ++i) {
            if (w == 0 || nbrs[i].first != nbrs[w - 1].first) nbrs[w++] = nbrs[i];
        }
        nbrs.resize(w);
    }
}

} // namespace

bool rayHitMesh(const TriMesh& mesh, Vec3 origin, Vec3 dir, MeshHit& out) {
    out = {};
    if (mesh.empty()) return false;
    dir = dir.normalized();
    float bestT = std::numeric_limits<float>::max();
    uint32_t bestTri = 0;
    Vec3 bestP{};
    const uint32_t n = static_cast<uint32_t>(mesh.triangleCount());
    for (uint32_t ti = 0; ti < n; ++ti) {
        uint32_t i0 = mesh.indices[size_t(ti) * 3 + 0];
        uint32_t i1 = mesh.indices[size_t(ti) * 3 + 1];
        uint32_t i2 = mesh.indices[size_t(ti) * 3 + 2];
        float t, u, v;
        if (!rayTriangle(origin, dir, mesh.positions[i0], mesh.positions[i1], mesh.positions[i2], t,
                         u, v))
            continue;
        if (t >= bestT) continue;
        bestT = t;
        bestTri = ti;
        bestP = origin + dir * t;
    }
    if (bestT == std::numeric_limits<float>::max()) return false;
    out.ok = true;
    out.tri = bestTri;
    out.world = bestP;
    out.t = bestT;
    out.nearestVert = snapHitToVertex(mesh, out);
    return true;
}

MeshHit pickMesh(const TriMesh& mesh, const Camera& cam, float px, float py, int fbW, int fbH) {
    MeshHit hit;
    Vec3 o, d;
    cam.screenToRay(px, py, fbW, fbH, o, d);
    rayHitMesh(mesh, o, d, hit);
    return hit;
}

uint32_t snapHitToVertex(const TriMesh& mesh, const MeshHit& hit) {
    if (!hit.ok || mesh.positions.empty()) return 0;
    auto nearestOf = [&](std::initializer_list<uint32_t> ids) -> uint32_t {
        uint32_t best = *ids.begin();
        float bestD = (mesh.positions[best] - hit.world).lengthSq();
        for (uint32_t id : ids) {
            float d = (mesh.positions[id] - hit.world).lengthSq();
            if (d < bestD) {
                bestD = d;
                best = id;
            }
        }
        return best;
    };

    if (size_t(hit.tri) * 3 + 2 < mesh.indices.size()) {
        uint32_t i0 = mesh.indices[size_t(hit.tri) * 3 + 0];
        uint32_t i1 = mesh.indices[size_t(hit.tri) * 3 + 1];
        uint32_t i2 = mesh.indices[size_t(hit.tri) * 3 + 2];
        uint32_t local = nearestOf({i0, i1, i2});
        float localD = (mesh.positions[local] - hit.world).lengthSq();
        Vec3 bmin, bmax, c;
        mesh.computeBounds(bmin, bmax, c);
        Vec3 ext = bmax - bmin;
        float thresh = std::max({ext.x, ext.y, ext.z, 1.0f}) * 0.02f;
        thresh *= thresh;
        if (localD <= thresh) return local;
    }

    uint32_t best = 0;
    float bestD = (mesh.positions[0] - hit.world).lengthSq();
    for (uint32_t i = 1; i < mesh.positions.size(); ++i) {
        float d = (mesh.positions[i] - hit.world).lengthSq();
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return best;
}

void MeasureSession::clearPending() {
    pendingCount_ = 0;
    hasHover_ = false;
    pendingA_ = {};
    pendingB_ = {};
}

void MeasureSession::clearAll() {
    clearPending();
    polylines_.clear();
}

void MeasureSession::popLast() {
    if (!polylines_.empty()) polylines_.pop_back();
}

void MeasureSession::setHover(const TriMesh& mesh, const Camera& cam, float px, float py, int fbW,
                              int fbH) {
    if (pendingCount_ != 1) {
        hasHover_ = false;
        return;
    }
    pendingB_ = pickMesh(mesh, cam, px, py, fbW, fbH);
    hasHover_ = pendingB_.ok;
}

void MeasureSession::ensureGraph(const TriMesh& mesh) const {
    // 沿边权图：节点=顶点，边=cell 边，权=边长
    if (!graphDirty_ && adj_.size() == mesh.vertexCount()) return;
    adj_.assign(mesh.vertexCount(), {});
    const uint32_t n = static_cast<uint32_t>(mesh.triangleCount());
    for (uint32_t t = 0; t < n; ++t) {
        uint32_t i0 = mesh.indices[size_t(t) * 3 + 0];
        uint32_t i1 = mesh.indices[size_t(t) * 3 + 1];
        uint32_t i2 = mesh.indices[size_t(t) * 3 + 2];
        addUndirected(adj_, i0, i1, (mesh.positions[i0] - mesh.positions[i1]).length());
        addUndirected(adj_, i1, i2, (mesh.positions[i1] - mesh.positions[i2]).length());
        addUndirected(adj_, i2, i0, (mesh.positions[i2] - mesh.positions[i0]).length());
    }
    dedupeAdj(adj_);
    graphDirty_ = false;
}

void MeasureSession::ensureSurfGraph(const TriMesh& mesh) const {
    // 测地常驻图（不写回 mesh）：
    // 1) 边上按 geodesicSubdiv 插内分点
    // 2) 每个三角边界采样点两两相连（平面弦 = 面内最短段）→ 路径可斜穿三角
    const int subdiv = std::max(2, geodesicSubdiv);
    if (!surfDirty_ && surfBuiltSubdiv_ == subdiv && surfPos_.size() >= mesh.vertexCount() &&
        surfTriNodes_.size() == mesh.triangleCount())
        return;

    surfPos_ = mesh.positions;
    surfAdj_.assign(surfPos_.size(), {});
    surfTriNodes_.assign(mesh.triangleCount(), {});

    std::unordered_map<EdgeKey, std::vector<uint32_t>, EdgeKeyHash> edgeInterior;
    const uint32_t triN = static_cast<uint32_t>(mesh.triangleCount());

    // 唯一无向边 → 内分点 id（参数沿 key.a→key.b）
    auto ensureEdgeSamples = [&](uint32_t u, uint32_t v) -> const std::vector<uint32_t>& {
        EdgeKey key = makeEdge(u, v);
        auto it = edgeInterior.find(key);
        if (it != edgeInterior.end()) return it->second;
        std::vector<uint32_t> ids;
        ids.reserve(size_t(subdiv - 1));
        for (int i = 1; i < subdiv; ++i) {
            float t = float(i) / float(subdiv);
            Vec3 p = lerp(mesh.positions[key.a], mesh.positions[key.b], t);
            uint32_t id = static_cast<uint32_t>(surfPos_.size());
            surfPos_.push_back(p);
            surfAdj_.emplace_back();
            ids.push_back(id);
        }
        auto [ins, _] = edgeInterior.emplace(key, std::move(ids));
        return ins->second;
    };

    auto appendEdgeNodes = [&](std::vector<uint32_t>& nodes, uint32_t u, uint32_t v) {
        EdgeKey key = makeEdge(u, v);
        const auto& ids = ensureEdgeSamples(u, v);
        if (u == key.a) {
            for (uint32_t id : ids) nodes.push_back(id);
        } else {
            for (auto rit = ids.rbegin(); rit != ids.rend(); ++rit) nodes.push_back(*rit);
        }
    };

    for (uint32_t ti = 0; ti < triN; ++ti) {
        uint32_t i0 = mesh.indices[size_t(ti) * 3 + 0];
        uint32_t i1 = mesh.indices[size_t(ti) * 3 + 1];
        uint32_t i2 = mesh.indices[size_t(ti) * 3 + 2];
        auto& nodes = surfTriNodes_[ti];
        nodes.clear();
        nodes.push_back(i0);
        appendEdgeNodes(nodes, i0, i1);
        nodes.push_back(i1);
        appendEdgeNodes(nodes, i1, i2);
        nodes.push_back(i2);
        appendEdgeNodes(nodes, i2, i0);

        // 同一三角边界采样点两两相连：弦落在平面三角内 = 面内测地段
        for (size_t ia = 0; ia < nodes.size(); ++ia) {
            for (size_t ib = ia + 1; ib < nodes.size(); ++ib) {
                uint32_t ua = nodes[ia], ub = nodes[ib];
                addUndirected(surfAdj_, ua, ub, (surfPos_[ua] - surfPos_[ub]).length());
            }
        }
    }

    dedupeAdj(surfAdj_);
    surfBuiltSubdiv_ = subdiv;
    surfDirty_ = false;
}

bool MeasureSession::dijkstraPath(const std::vector<std::vector<std::pair<uint32_t, float>>>& adj,
                                  const std::vector<Vec3>& pos, uint32_t src, uint32_t dst,
                                  std::vector<Vec3>& outPts, float& outLen) {
    outPts.clear();
    outLen = 0;
    const size_t N = adj.size();
    if (src >= N || dst >= N) return false;
    if (src == dst) {
        outPts = {pos[src]};
        return true;
    }

    const float inf = std::numeric_limits<float>::infinity();
    std::vector<float> dist(N, inf);
    std::vector<uint32_t> prev(N, uint32_t(-1));
    using Node = std::pair<float, uint32_t>;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> pq;
    dist[src] = 0;
    pq.push({0.0f, src});
    while (!pq.empty()) {
        auto [du, u] = pq.top();
        pq.pop();
        if (du > dist[u]) continue;
        if (u == dst) break;
        for (auto [v, w] : adj[u]) {
            float nd = du + w;
            if (nd + 1e-12f < dist[v]) {
                dist[v] = nd;
                prev[v] = u;
                pq.push({nd, v});
            }
        }
    }
    if (!std::isfinite(dist[dst])) return false;

    std::vector<uint32_t> ids;
    for (uint32_t cur = dst; cur != uint32_t(-1); cur = prev[cur]) ids.push_back(cur);
    std::reverse(ids.begin(), ids.end());
    outPts.reserve(ids.size());
    for (uint32_t id : ids) outPts.push_back(pos[id]);
    outLen = dist[dst];
    return true;
}

bool MeasureSession::shortestEdgePath(const TriMesh& mesh, uint32_t a, uint32_t b,
                                      std::vector<Vec3>& outPts, float& outLen) const {
    ensureGraph(mesh);
    return dijkstraPath(adj_, mesh.positions, a, b, outPts, outLen);
}

bool MeasureSession::surfaceProjectPath(const TriMesh& mesh, const Camera& cam, int fbW, int fbH,
                                        const MeshHit& a, const MeshHit& b,
                                        std::vector<Vec3>& outPts, float& outLen) const {
    // 屏幕段密采样 → 每点射线 ∩ 网格 → 折线累加（路径随相机变化）
    outPts.clear();
    outLen = 0;
    if (!a.ok || !b.ok) return false;

    Vec2 sa, sb;
    if (!cam.worldToScreen(a.world, fbW, fbH, sa) || !cam.worldToScreen(b.world, fbW, fbH, sb)) {
        outPts = {a.world, b.world};
        outLen = (b.world - a.world).length();
        return true;
    }

    const int segs = std::max(2, projectSamples);
    outPts.push_back(a.world);
    for (int i = 1; i < segs; ++i) {
        float t = float(i) / float(segs);
        Vec2 sp = lerp(sa, sb, t);
        MeshHit hit = pickMesh(mesh, cam, sp.x, sp.y, fbW, fbH);
        if (!hit.ok) continue;
        if ((hit.world - outPts.back()).lengthSq() < 1e-12f) continue;
        outPts.push_back(hit.world);
    }
    if ((b.world - outPts.back()).lengthSq() > 1e-12f)
        outPts.push_back(b.world);
    else
        outPts.back() = b.world;

    if (outPts.size() < 2) outPts = {a.world, b.world};
    outLen = polylineLength(outPts);
    return true;
}

bool MeasureSession::shortestSurfaceGeodesic(const TriMesh& mesh, const MeshHit& a,
                                             const MeshHit& b, std::vector<Vec3>& outPts,
                                             float& outLen) const {
    outPts.clear();
    outLen = 0;
    if (!a.ok || !b.ok) return false;
    ensureSurfGraph(mesh);

    // 真实命中点临时挂到所在三角的采样子图上，再跑与「沿边」同一套 Dijkstra
    auto adj = surfAdj_;
    auto pos = surfPos_;
    const uint32_t src = static_cast<uint32_t>(pos.size());
    pos.push_back(a.world);
    adj.emplace_back();
    const uint32_t dst = static_cast<uint32_t>(pos.size());
    pos.push_back(b.world);
    adj.emplace_back();

    auto linkHit = [&](uint32_t hitNode, uint32_t tri) {
        if (tri >= surfTriNodes_.size()) return;
        for (uint32_t id : surfTriNodes_[tri])
            addUndirected(adj, hitNode, id, (pos[hitNode] - pos[id]).length());
    };
    linkHit(src, a.tri);
    linkHit(dst, b.tri);
    if (a.tri == b.tri)
        addUndirected(adj, src, dst, (a.world - b.world).length());

    return dijkstraPath(adj, pos, src, dst, outPts, outLen);
}

std::string MeasureSession::onClick(const TriMesh& mesh, const Camera& cam, float px, float py,
                                    int fbW, int fbH) {
    MeshHit hit = pickMesh(mesh, cam, px, py, fbW, fbH);
    if (!hit.ok) return "未命中网格";

    if (pendingCount_ == 0) {
        pendingA_ = hit;
        pendingA_.nearestVert = snapHitToVertex(mesh, pendingA_);
        pendingCount_ = 1;
        hasHover_ = false;
        return std::string("已定点 A（") + kindHint(kind) + "），再点 B";
    }

    pendingB_ = hit;
    pendingB_.nearestVert = snapHitToVertex(mesh, pendingB_);

    MeasurePolyline line;
    line.kind = kind;
    bool ok = false;
    if (kind == MeasureKind::Euclidean) {
        line.points = {pendingA_.world, pendingB_.world};
        line.length = (pendingB_.world - pendingA_.world).length();
        ok = true;
    } else if (kind == MeasureKind::SurfaceProject) {
        ok = surfaceProjectPath(mesh, cam, fbW, fbH, pendingA_, pendingB_, line.points,
                                line.length);
    } else if (kind == MeasureKind::SurfaceGeodesic) {
        ok = shortestSurfaceGeodesic(mesh, pendingA_, pendingB_, line.points, line.length);
    } else {
        ok = shortestEdgePath(mesh, pendingA_.nearestVert, pendingB_.nearestVert, line.points,
                              line.length);
        if (ok && line.points.size() >= 2) {
            line.points.front() = pendingA_.world;
            line.points.back() = pendingB_.world;
            line.length = polylineLength(line.points);
        }
    }

    pendingCount_ = 0;
    hasHover_ = false;
    if (!ok) return "路径不可达（网格可能不连通）";

    polylines_.push_back(std::move(line));
    const auto& last = polylines_.back();
    return "测量 " + formatLen(last.length, last.kind) + " | 共 " +
           std::to_string(polylines_.size()) + " 条";
}
