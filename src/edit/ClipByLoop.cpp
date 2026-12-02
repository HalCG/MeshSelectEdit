#include "edit/ClipByLoop.hpp"
#include <algorithm>
#include <cmath>
#include <functional>

namespace {

// 去掉首尾重复闭合点，后面统一用 (i+1)%n 绕环
std::vector<Vec2> normalizeScreenLoop(const std::vector<Vec2>& screenPoly) {
    std::vector<Vec2> poly = screenPoly;
    if (poly.size() >= 2 && (poly.front() - poly.back()).lengthSq() < 1e-4f)
        poly.pop_back();
    return poly;
}

// 点是否在屏幕三角内（同号叉积法；用于「选区顶点落在三角里」等相交检测）
bool pointInScreenTri(Vec2 p, Vec2 a, Vec2 b, Vec2 c) {
    auto sign = [](Vec2 p1, Vec2 p2, Vec2 p3) {
        return (p1.x - p3.x) * (p2.y - p3.y) - (p2.x - p3.x) * (p1.y - p3.y);
    };
    float d1 = sign(p, a, b), d2 = sign(p, b, c), d3 = sign(p, c, a);
    bool hasNeg = (d1 < 0) || (d2 < 0) || (d3 < 0);
    bool hasPos = (d1 > 0) || (d2 > 0) || (d3 > 0);
    return !(hasNeg && hasPos);
}

// 两线段是否相交（含端点落在对方线段上）
bool segmentsIntersect(Vec2 a, Vec2 b, Vec2 c, Vec2 d) {
    auto orient = [](Vec2 p, Vec2 q, Vec2 r) {
        float v = (q.y - p.y) * (r.x - q.x) - (q.x - p.x) * (r.y - q.y);
        if (std::fabs(v) < 1e-8f) return 0;
        return v > 0 ? 1 : 2;
    };
    auto onSeg = [](Vec2 p, Vec2 q, Vec2 r) {
        return q.x <= std::max(p.x, r.x) + 1e-6f && q.x >= std::min(p.x, r.x) - 1e-6f &&
               q.y <= std::max(p.y, r.y) + 1e-6f && q.y >= std::min(p.y, r.y) - 1e-6f;
    };
    int o1 = orient(a, b, c), o2 = orient(a, b, d), o3 = orient(c, d, a), o4 = orient(c, d, b);
    if (o1 != o2 && o3 != o4) return true;
    if (o1 == 0 && onSeg(a, c, b)) return true;
    if (o2 == 0 && onSeg(a, d, b)) return true;
    if (o3 == 0 && onSeg(c, a, d)) return true;
    if (o4 == 0 && onSeg(c, b, d)) return true;
    return false;
}

// 屏幕三角 vs 选区多边形是否相交（任一即可）：
//   · 三角顶点在多边形内
//   · 多边形顶点在三角内（框落在大三角中间也能切到）
//   · 边与边相交
bool screenTriIntersectsPoly(Vec2 a, Vec2 b, Vec2 c, const std::vector<Vec2>& poly) {
    if (pointInPoly(poly, a) || pointInPoly(poly, b) || pointInPoly(poly, c)) return true;
    for (const Vec2& p : poly) {
        if (pointInScreenTri(p, a, b, c)) return true;
    }
    Vec2 te[3][2] = {{a, b}, {b, c}, {c, a}};
    for (size_t i = 0; i < poly.size(); ++i) {
        Vec2 p0 = poly[i], p1 = poly[(i + 1) % poly.size()];
        for (int e = 0; e < 3; ++e)
            if (segmentsIntersect(te[e][0], te[e][1], p0, p1)) return true;
    }
    return false;
}

// 顶点属性：位置 / 法线 / UV，剖分插值时一起带走
struct VertAttr {
    Vec3 p;
    Vec3 n;
    Vec2 uv;
};

VertAttr lerpAttr(const VertAttr& a, const VertAttr& b, float t) {
    VertAttr o;
    o.p = lerp(a.p, b.p, t);
    o.n = lerp(a.n, b.n, t).normalized();
    o.uv = lerp(a.uv, b.uv, t);
    return o;
}

// 屏幕点 + 对应三维属性（剖分环上的顶点）
struct Pt2 {
    Vec2 s;
    VertAttr a;
};

bool barycentric2D(Vec2 p, Vec2 a, Vec2 b, Vec2 c, float& u, float& v, float& w) {
    Vec2 v0 = b - a, v1 = c - a, v2 = p - a;
    float d00 = dot(v0, v0), d01 = dot(v0, v1), d11 = dot(v1, v1);
    float d20 = dot(v2, v0), d21 = dot(v2, v1);
    float den = d00 * d11 - d01 * d01;
    if (std::fabs(den) < 1e-20f) return false;
    v = (d11 * d20 - d01 * d21) / den;
    w = (d00 * d21 - d01 * d20) / den;
    u = 1.0f - v - w;
    return true;
}

VertAttr attrFromBary(const VertAttr& A, const VertAttr& B, const VertAttr& C, float u, float v, float w) {
    VertAttr o;
    o.p = A.p * u + B.p * v + C.p * w;
    o.n = (A.n * u + B.n * v + C.n * w).normalized();
    o.uv = {A.uv.x * u + B.uv.x * v + C.uv.x * w, A.uv.y * u + B.uv.y * v + C.uv.y * w};
    return o;
}

float cross2(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }

} // namespace

// ===========================================================================
// 模式 B：中点细分（旁路，易锯齿）
// ===========================================================================

ClipResult clipMeshByScreenSubdiv(TriMesh& mesh, const ViewLoopClipInput& in, bool keepInside,
                                  int maxDepth) {
    ClipResult bad;
    if (!in.camera) {
        bad.message = "missing camera";
        return bad;
    }
    if (mesh.empty()) {
        bad.message = "empty mesh";
        return bad;
    }
    std::vector<Vec2> poly = normalizeScreenLoop(in.screenLoop);
    if (poly.size() < 3) {
        bad.message = "need >= 3 screen points";
        return bad;
    }

    const Camera& cam = *in.camera;
    const int fbW = in.fbW, fbH = in.fbH;
    const bool filter = in.onlyCells && !in.onlyCells->empty();

    std::vector<Vec3> outP, outN;
    std::vector<Vec2> outUv;
    std::vector<uint32_t> outIdx;

    auto emitTri = [&](const VertAttr& a, const VertAttr& b, const VertAttr& c) {
        uint32_t i0 = (uint32_t)outP.size();
        outP.push_back(a.p);
        outN.push_back(a.n);
        outUv.push_back(a.uv);
        outP.push_back(b.p);
        outN.push_back(b.n);
        outUv.push_back(b.uv);
        outP.push_back(c.p);
        outN.push_back(c.n);
        outUv.push_back(c.uv);
        outIdx.push_back(i0);
        outIdx.push_back(i0 + 1);
        outIdx.push_back(i0 + 2);
    };

    // 叶子：屏幕重心在选区内 → 按 keepInside 决定去留
    auto keepLeaf = [&](Vec2 sa, Vec2 sb, Vec2 sc) {
        Vec2 m{(sa.x + sb.x + sc.x) / 3.f, (sa.y + sb.y + sc.y) / 3.f};
        bool inside = pointInPoly(poly, m);
        return keepInside ? inside : !inside;
    };

    // 与选区相交则中点四分；全内/全外短路；深度或面积过小则重心取舍
    std::function<void(VertAttr, VertAttr, VertAttr, int)> subdiv;
    subdiv = [&](VertAttr A, VertAttr B, VertAttr C, int depth) {
        Vec2 sa, sb, sc;
        if (!cam.worldToScreen(A.p, fbW, fbH, sa) || !cam.worldToScreen(B.p, fbW, fbH, sb) ||
            !cam.worldToScreen(C.p, fbW, fbH, sc)) {
            if (!keepInside) emitTri(A, B, C);
            return;
        }
        int inCount = (pointInPoly(poly, sa) ? 1 : 0) + (pointInPoly(poly, sb) ? 1 : 0) +
                      (pointInPoly(poly, sc) ? 1 : 0);
        bool hit = screenTriIntersectsPoly(sa, sb, sc, poly);
        if (!hit) {
            if (!keepInside) emitTri(A, B, C); // 与选区不相交：擦内部语义下整面保留
            return;
        }
        if (inCount == 3) {
            if (keepInside) emitTri(A, B, C); // 全在内部：擦内部 → 丢弃
            return;
        }
        float area2 = std::fabs((sb.x - sa.x) * (sc.y - sa.y) - (sc.x - sa.x) * (sb.y - sa.y));
        if (depth >= maxDepth || area2 < 4.0f) {
            if (keepLeaf(sa, sb, sc)) emitTri(A, B, C);
            return;
        }
        VertAttr M01 = lerpAttr(A, B, 0.5f);
        VertAttr M12 = lerpAttr(B, C, 0.5f);
        VertAttr M20 = lerpAttr(C, A, 0.5f);
        subdiv(A, M01, M20, depth + 1);
        subdiv(B, M12, M01, depth + 1);
        subdiv(C, M20, M12, depth + 1);
        subdiv(M01, M12, M20, depth + 1);
    };

    std::vector<Vec3> nrm = mesh.normals;
    std::vector<Vec2> uvs = mesh.uvs;
    if (nrm.size() != mesh.positions.size()) nrm.assign(mesh.positions.size(), Vec3{0, 1, 0});
    if (uvs.size() != mesh.positions.size()) uvs.assign(mesh.positions.size(), Vec2{0, 0});

    const uint32_t triN = (uint32_t)mesh.triangleCount();
    for (uint32_t t = 0; t < triN; ++t) {
        uint32_t i0 = mesh.indices[t * 3 + 0];
        uint32_t i1 = mesh.indices[t * 3 + 1];
        uint32_t i2 = mesh.indices[t * 3 + 2];
        VertAttr A{mesh.positions[i0], nrm[i0], uvs[i0]};
        VertAttr B{mesh.positions[i1], nrm[i1], uvs[i1]};
        VertAttr C{mesh.positions[i2], nrm[i2], uvs[i2]};
        if (filter && !in.onlyCells->count(t)) {
            emitTri(A, B, C); // 非候选：整面保留
            continue;
        }
        subdiv(A, B, C, 0);
    }

    if (outIdx.empty()) {
        bad.message = "subdiv clip removed entire mesh";
        return bad;
    }
    mesh.replaceFrom(std::move(outP), std::move(outN), std::move(outUv), std::move(outIdx));
    ClipResult ok;
    ok.ok = true;
    ok.keptFaces = mesh.triangleCount();
    ok.message = "ok subdiv";
    return ok;
}

// ===========================================================================
// 模式 C：有限选区边 × 屏幕直线剖三角（定稿）
//
// 单三角被一条刀边切开时（屏幕视图）：
//
//        V0 ●─────────────● V1
//            \    +侧     /
//             \    H1    /      刀边 a——b（有限段；直线用于判侧与求交）
//              \  / \  /
//               \/   \/
//               H0    \
//            -侧 \     \
//                 ●─────● V2
//
// 异号边 V0-V2、V1-V2 上插交点 H0、H1 → 一侧三角形、一侧四边形再扇成两三角。
// 多条选区边依次作用：parts 不断被劈细，最后对每片做屏幕重心 PIP。
// ===========================================================================

ClipResult clipMeshByScreenExact(TriMesh& mesh, const ViewLoopClipInput& in, bool keepInside) {
    ClipResult bad;
    if (!in.camera) {
        bad.message = "missing camera";
        return bad;
    }
    if (mesh.empty()) {
        bad.message = "empty mesh";
        return bad;
    }
    std::vector<Vec2> poly = normalizeScreenLoop(in.screenLoop);
    if (poly.size() < 3) {
        bad.message = "need >= 3 screen points";
        return bad;
    }

    const Camera& cam = *in.camera;
    const int fbW = in.fbW, fbH = in.fbH;
    const bool filter = in.onlyCells && !in.onlyCells->empty();

    std::vector<Vec3> nrm = mesh.normals;
    std::vector<Vec2> uvs = mesh.uvs;
    if (nrm.size() != mesh.positions.size()) nrm.assign(mesh.positions.size(), Vec3{0, 1, 0});
    if (uvs.size() != mesh.positions.size()) uvs.assign(mesh.positions.size(), Vec2{0, 0});

    // 输出网格（剖分后整体替换；不做原地改 cellId）
    std::vector<Vec3> outP, outN;
    std::vector<Vec2> outUv;
    std::vector<uint32_t> outIdx;

    // 工作面片：三维顶点 + 屏幕投影 + 原始三角三顶点（用于绕序校正）
    struct Face {
        VertAttr v[3];
        Vec2 s[3];
        VertAttr oA{}, oB{}, oC{}; // 所属「祖先」原三角，emit 时对齐绕序
    };

    // 写出一个三角：退化/过小屏幕面积丢弃；绕序与原面一致
    auto emit3 = [&](VertAttr a, VertAttr b, VertAttr c, const VertAttr& oA, const VertAttr& oB,
                     const VertAttr& oC) {
        Vec3 n0 = cross(oB.p - oA.p, oC.p - oA.p);
        Vec3 n1 = cross(b.p - a.p, c.p - a.p);
        if (dot(n0, n1) < 0.f) std::swap(b, c);
        if (cross(b.p - a.p, c.p - a.p).lengthSq() < 1e-20f) return;
        Vec2 sa, sb, sc;
        if (cam.worldToScreen(a.p, fbW, fbH, sa) && cam.worldToScreen(b.p, fbW, fbH, sb) &&
            cam.worldToScreen(c.p, fbW, fbH, sc)) {
            float area2 = std::fabs((sb.x - sa.x) * (sc.y - sa.y) - (sc.x - sa.x) * (sb.y - sa.y));
            if (area2 < 0.25f) return; // 屏幕上几乎看不见的碎片
        }
        uint32_t base = (uint32_t)outP.size();
        outP.push_back(a.p);
        outN.push_back(a.n);
        outUv.push_back(a.uv);
        outP.push_back(b.p);
        outN.push_back(b.n);
        outUv.push_back(b.uv);
        outP.push_back(c.p);
        outN.push_back(c.n);
        outUv.push_back(c.uv);
        outIdx.push_back(base);
        outIdx.push_back(base + 1);
        outIdx.push_back(base + 2);
    };

    auto projectFace = [&](Face& f) -> bool {
        return cam.worldToScreen(f.v[0].p, fbW, fbH, f.s[0]) &&
               cam.worldToScreen(f.v[1].p, fbW, fbH, f.s[1]) &&
               cam.worldToScreen(f.v[2].p, fbW, fbH, f.s[2]);
    };

    auto orientFace = [](Face& f) {
        Vec3 n0 = cross(f.oB.p - f.oA.p, f.oC.p - f.oA.p);
        Vec3 n1 = cross(f.v[1].p - f.v[0].p, f.v[2].p - f.v[0].p);
        if (dot(n0, n1) < 0.f) {
            std::swap(f.v[1], f.v[2]);
            std::swap(f.s[1], f.s[2]);
        }
    };

    auto faceFromPts = [&](const Pt2& a, const Pt2& b, const Pt2& c, const Face& ref) -> Face {
        Face g;
        g.v[0] = a.a;
        g.v[1] = b.a;
        g.v[2] = c.a;
        g.s[0] = a.s;
        g.s[1] = b.s;
        g.s[2] = c.s;
        g.oA = ref.oA;
        g.oB = ref.oB;
        g.oC = ref.oC;
        orientFace(g);
        return g;
    };

    // 多边形环 → 扇形三角化（交点环通常 3～4 点）
    auto fanFaces = [&](std::vector<Pt2> ring, const Face& ref, std::vector<Face>& out) {
        std::vector<Pt2> r;
        for (auto& p : ring) {
            if (r.empty() || (r.back().s - p.s).lengthSq() > 1e-8f) r.push_back(p);
        }
        if (r.size() >= 2 && (r.front().s - r.back().s).lengthSq() < 1e-8f) r.pop_back();
        if (r.size() < 3) return;
        for (size_t i = 1; i + 1 < r.size(); ++i)
            out.push_back(faceFromPts(r[0], r[i], r[i + 1], ref));
    };

    // 屏幕点相对有向线段 a→b 的侧：>0 左，<0 右（二维叉积）
    auto lineSide = [](Vec2 a, Vec2 b, Vec2 p) { return cross2(b - a, p - a); };

    // 异号边上的交点：
    //   1) 屏幕边参数 t → 粗位置 H
    //   2) H 投影到刀线 a-b（数值更稳）
    //   3) 关键：射线(H) ∩ 三角平面 → 真三维点 P（透视正确；禁止用 t 直接 lerp 三维）
    //   4) UV/法线：屏幕重心坐标插值
    auto cutPointOnEdge = [&](const Face& f, int i0, int i1, float t, Vec2 la, Vec2 lb) -> Pt2 {
        Vec2 H = lerp(f.s[i0], f.s[i1], t);
        Vec2 abd = lb - la;
        float ab2 = abd.lengthSq();
        if (ab2 > 1e-12f) H = la + abd * (dot(H - la, abd) / ab2);

        VertAttr attr = lerpAttr(f.v[i0], f.v[i1], t); // 回退：无平面交时仍可用
        Vec3 n = cross(f.v[1].p - f.v[0].p, f.v[2].p - f.v[0].p);
        if (n.lengthSq() > 1e-20f) {
            Vec3 P;
            if (cam.unprojectToPlane(H.x, H.y, fbW, fbH, f.v[0].p, n.normalized(), P)) {
                float bu, bv, bw;
                if (barycentric2D(H, f.s[0], f.s[1], f.s[2], bu, bv, bw))
                    attr = attrFromBary(f.v[0], f.v[1], f.v[2], bu, bv, bw);
                attr.p = P;
            }
        }
        return Pt2{H, attr};
    };

    // 用过点 a,b 的屏幕直线剖一个三角 → 0～2 侧的若干小三角
    // 注意：判侧用无限直线；是否「下刀」由外层 segHitsFace（有限段）决定
    auto splitByLine = [&](const Face& f, Vec2 a, Vec2 b) -> std::vector<Face> {
        const float leps = 1e-3f;
        float sd[3] = {lineSide(a, b, f.s[0]), lineSide(a, b, f.s[1]), lineSide(a, b, f.s[2])};
        int nPos = 0, nNeg = 0;
        for (int i = 0; i < 3; ++i) {
            if (sd[i] > leps)
                ++nPos;
            else if (sd[i] < -leps)
                ++nNeg;
        }
        // 三顶点同侧（或贴刀）→ 切不开
        if (nPos == 0 || nNeg == 0) return {f};

        // 类似多边形裁剪：沿三角边界走一圈，收一侧顶点+交点
        auto clipSide = [&](bool keepPos) {
            std::vector<Pt2> out;
            for (int k = 0; k < 3; ++k) {
                int i0 = k, i1 = (k + 1) % 3;
                float s0 = sd[i0], s1 = sd[i1];
                bool in0 = keepPos ? (s0 >= -leps) : (s0 < -leps);
                bool in1 = keepPos ? (s1 >= -leps) : (s1 < -leps);
                if (in0) out.push_back(Pt2{f.s[i0], f.v[i0]});
                if (in0 != in1) {
                    // 零点：s(t)=s0+(s1-s0)*t=0 → t=s0/(s0-s1)
                    float denom = s0 - s1;
                    float t = std::fabs(denom) < 1e-20f ? 0.5f : (s0 / denom);
                    out.push_back(cutPointOnEdge(f, i0, i1, std::clamp(t, 0.f, 1.f), a, b));
                }
            }
            return out;
        };

        std::vector<Face> faces;
        fanFaces(clipSide(true), f, faces);  // + 侧
        fanFaces(clipSide(false), f, faces); // - 侧
        return faces.empty() ? std::vector<Face>{f} : faces;
    };

    // 擦内部：重心在多边形内 → 丢；在外 → 留
    auto centroidKeep = [&](const Face& f) {
        Vec2 m{(f.s[0].x + f.s[1].x + f.s[2].x) / 3.f, (f.s[0].y + f.s[1].y + f.s[2].y) / 3.f};
        bool inside = pointInPoly(poly, m);
        return keepInside ? inside : !inside;
    };

    // 有限段 a-b 是否与三角屏幕相交（端点在三角内，或与三角边相交）
    auto segHitsFace = [&](const Face& face, Vec2 a, Vec2 b) {
        if (pointInScreenTri(a, face.s[0], face.s[1], face.s[2])) return true;
        if (pointInScreenTri(b, face.s[0], face.s[1], face.s[2])) return true;
        for (int e = 0; e < 3; ++e)
            if (segmentsIntersect(a, b, face.s[e], face.s[(e + 1) % 3])) return true;
        return false;
    };

    // -------- 主循环：逐原三角 --------
    const uint32_t triN = (uint32_t)mesh.triangleCount();
    for (uint32_t ti = 0; ti < triN; ++ti) {
        Face f;
        uint32_t i0 = mesh.indices[ti * 3 + 0];
        uint32_t i1 = mesh.indices[ti * 3 + 1];
        uint32_t i2 = mesh.indices[ti * 3 + 2];
        f.v[0] = {mesh.positions[i0], nrm[i0], uvs[i0]};
        f.v[1] = {mesh.positions[i1], nrm[i1], uvs[i1]};
        f.v[2] = {mesh.positions[i2], nrm[i2], uvs[i2]};
        f.oA = f.v[0];
        f.oB = f.v[1];
        f.oC = f.v[2];

        if (!projectFace(f)) {
            // 投不到屏幕（背后等）：擦内部语义下整面保留
            if (!keepInside) emit3(f.v[0], f.v[1], f.v[2], f.oA, f.oB, f.oC);
            continue;
        }

        // 非前层候选：绝不剖（防切穿）
        const bool cand = !filter || in.onlyCells->count(ti);
        if (!cand) {
            emit3(f.v[0], f.v[1], f.v[2], f.oA, f.oB, f.oC);
            continue;
        }

        // 与选区多边形不相交：整面按重心去留（通常在外 → 保留）
        if (!screenTriIntersectsPoly(f.s[0], f.s[1], f.s[2], poly)) {
            if (centroidKeep(f)) emit3(f.v[0], f.v[1], f.v[2], f.oA, f.oB, f.oC);
            continue;
        }

        // 逐条选区边劈细：只有「有限段命中」才 splitByLine
        std::vector<Face> parts = {f};
        for (size_t ei = 0; ei < poly.size(); ++ei) {
            Vec2 a = poly[ei], b = poly[(ei + 1) % poly.size()];
            if ((b - a).lengthSq() < 1e-10f) continue;
            std::vector<Face> next;
            for (auto& p : parts) {
                if (!projectFace(p) || !segHitsFace(p, a, b)) {
                    next.push_back(p); // 本边未碰到这片 → 原样进入下一边
                    continue;
                }
                for (auto& s : splitByLine(p, a, b)) next.push_back(s);
            }
            parts.swap(next);
        }

        // 每片小三角：屏幕重心在选区内则擦掉
        for (auto& p : parts) {
            if (!projectFace(p)) {
                if (!keepInside) emit3(p.v[0], p.v[1], p.v[2], p.oA, p.oB, p.oC);
                continue;
            }
            if (centroidKeep(p)) emit3(p.v[0], p.v[1], p.v[2], p.oA, p.oB, p.oC);
        }
    }

    if (outIdx.empty()) {
        bad.message = "exact clip removed entire mesh";
        return bad;
    }
    mesh.replaceFrom(std::move(outP), std::move(outN), std::move(outUv), std::move(outIdx));
    ClipResult ok;
    ok.ok = true;
    ok.keptFaces = mesh.triangleCount();
    ok.message = "ok line-split";
    return ok;
}
