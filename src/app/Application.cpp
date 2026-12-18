#include "app/Application.hpp"
#include "mesh/MeshSmooth.hpp"
#include "mesh/MeshSimplify.hpp"

#include <glad/glad.h>
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cstdio>
#include <sstream>
#include <iomanip>

bool Application::init(GLFWwindow* window, const std::string& objPath, std::string& err) {
    window_ = window;
    objPath_ = objPath;
    glfwGetFramebufferSize(window_, &fbW_, &fbH_);

    if (!renderer_.init(err)) return false;
    if (!measureRenderer_.init(err)) return false;
    if (!picker_.init(err)) return false;
    picker_.resize(fbW_, fbH_);
    tools_.setFramebufferSize(fbW_, fbH_);

    reloadMesh(objPath_);
    return true;
}

void Application::shutdown() {
    picker_.shutdown();
    measureRenderer_.shutdown();
    renderer_.shutdown();
}

void Application::tryLoadTextureBesideObj(const std::string& objPath) {
    renderer_.clearTexture();
    if (objPath.empty()) return;
    std::string base = objPath;
    auto slash = base.find_last_of("/\\");
    std::string dir = (slash == std::string::npos) ? std::string() : base.substr(0, slash + 1);
    auto dot = base.find_last_of('.');
    std::string stem = (dot == std::string::npos || (slash != std::string::npos && dot < slash))
                           ? base
                           : base.substr(0, dot);
    auto tryPath = [&](const std::string& p) {
        std::string e;
        if (renderer_.loadTexture(p, e)) {
            status_ += " | tex=" + p;
            return true;
        }
        return false;
    };
    if (tryPath(stem + ".png")) return;
    if (tryPath(stem + ".jpg")) return;
    if (tryPath(dir + "spot.png")) return;
}

void Application::reloadMesh(const std::string& path) {
    std::string err;
    TriMesh m;
    bool ok = false;
    if (!path.empty()) ok = loadObjFile(path, m, err);
    if (!ok) {
        makeUvSphere(m);
        status_ = path.empty() ? "已加载默认 UV 球" : ("OBJ 失败，改用球: " + err);
    } else {
        status_ = "已加载 " + path + " | tris=" + std::to_string(m.triangleCount());
    }
    Vec3 bmin, bmax, c;
    m.computeBounds(bmin, bmax, c);
    camera_.target = c;
    Vec3 ext = bmax - bmin;
    float R = std::max({ext.x, ext.y, ext.z, 0.1f});
    camera_.distance = R * 2.5f;
    mesh_ = std::move(m);
    selected_.clear();
    tools_.clearSelectionVisual();
    measure_.clearAll();
    measure_.invalidateGraph();
    syncGpu();
    tryLoadTextureBesideObj(path);
}

void Application::syncGpu() {
    renderer_.syncMesh(mesh_);
    mesh_.gpuDirty = false;
}

void Application::onFramebufferResize(int w, int h) {
    fbW_ = std::max(w, 1);
    fbH_ = std::max(h, 1);
    tools_.setFramebufferSize(fbW_, fbH_);
    picker_.resize(fbW_, fbH_);
}

void Application::onMouseButton(int button, int action, int mods) {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) return;

    double xd, yd;
    glfwGetCursorPos(window_, &xd, &yd);
    int winW, winH;
    glfwGetWindowSize(window_, &winW, &winH);
    float sx = float(xd) * float(fbW_) / float(std::max(winW, 1));
    float sy = float(yd) * float(fbH_) / float(std::max(winH, 1));
    mouseX_ = sx;
    mouseY_ = sy;

    if (button == GLFW_MOUSE_BUTTON_RIGHT) {
        rmbDown_ = (action == GLFW_PRESS);
        lastX_ = xd;
        lastY_ = yd;
        return;
    }
    if (button == GLFW_MOUSE_BUTTON_MIDDLE) {
        mmbDown_ = (action == GLFW_PRESS);
        lastX_ = xd;
        lastY_ = yd;
        return;
    }
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        bool pressed = action == GLFW_PRESS;
        if (tools_.tool == ToolType::Measure) {
            if (pressed) {
                status_ = measure_.onClick(mesh_, camera_, sx, sy, fbW_, fbH_);
            }
            return;
        }
        // 多段线双击闭合在 SelectTools 内自判定（不依赖当帧 ImGui）
        tools_.onMouseButton(0, pressed, sx, sy, (mods & GLFW_MOD_SHIFT) != 0);
        if (tools_.hasPendingCommit()) doCommit();
    }
}

void Application::onCursorPos(double x, double y) {
    ImGuiIO& io = ImGui::GetIO();
    int winW, winH;
    glfwGetWindowSize(window_, &winW, &winH);
    float sx = float(x) * float(fbW_) / float(std::max(winW, 1));
    float sy = float(y) * float(fbH_) / float(std::max(winH, 1));
    mouseX_ = sx;
    mouseY_ = sy;

    if (!io.WantCaptureMouse && (rmbDown_ || mmbDown_)) {
        float dx = float(x - lastX_);
        float dy = float(y - lastY_);
        if (mmbDown_)
            camera_.pan(dx, dy, fbH_);
        else
            camera_.orbit(-dx * 0.005f, -dy * 0.005f);
        lastX_ = x;
        lastY_ = y;
        return;
    }
    if (!io.WantCaptureMouse) {
        if (tools_.tool == ToolType::Measure)
            measure_.setHover(mesh_, camera_, sx, sy, fbW_, fbH_);
        else
            tools_.onMouseMove(sx, sy);
    }
}

void Application::onScroll(double, double yoff) {
    if (ImGui::GetIO().WantCaptureMouse) return;
    camera_.zoom(float(yoff));
}

void Application::onKey(int key, int action, int) {
    if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
    if (key == GLFW_KEY_1) tools_.tool = ToolType::Rect;
    if (key == GLFW_KEY_2) tools_.tool = ToolType::Polyline;
    if (key == GLFW_KEY_3) tools_.tool = ToolType::FacePick;
    if (key == GLFW_KEY_4) {
        tools_.tool = ToolType::Measure;
        status_ = "测量工具（M：沿边 / 直线 / 投面 / 测地）";
    }
    if (key == GLFW_KEY_M && tools_.tool == ToolType::Measure) {
        measure_.kind = MeasureKind((int(measure_.kind) + 1) % kMeasureKindCount);
        measure_.clearPending();
        if (measure_.kind == MeasureKind::EdgePath)
            status_ = "测量子模式：沿边 Dijkstra";
        else if (measure_.kind == MeasureKind::Euclidean)
            status_ = "测量子模式：空间直线";
        else if (measure_.kind == MeasureKind::SurfaceProject)
            status_ = "测量子模式：投面累加（跟视角）";
        else
            status_ = "测量子模式：细分图测地 Dijkstra（无关视角）";
    }
    if (key == GLFW_KEY_TAB && tools_.tool != ToolType::Measure) {
        tools_.mode = EditMode((int(tools_.mode) + 1) % 3);
        if (tools_.mode == EditMode::WholeCell)
            status_ = "模式 A：整 cell 擦内部";
        else if (tools_.mode == EditMode::ClipSubdiv)
            status_ = "模式 B：中点细分部分擦除";
        else
            status_ = "模式 C：沿选区边切开后擦内部（折线双击闭合）";
    }
    if (key == GLFW_KEY_W) {
        int m = (int(renderer_.displayMode()) + 1) % 3;
        renderer_.setDisplayMode(DisplayMode(m));
        const char* names[] = {"Shaded", "Shaded+Wire", "Wire+Faces"};
        status_ = std::string("显示: ") + names[m];
    }
    if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) {
        tools_.onKeyEnter();
        if (tools_.hasPendingCommit()) doCommit();
    }
    if (key == GLFW_KEY_ESCAPE) {
        if (tools_.tool == ToolType::Measure) {
            if (measure_.hasPending()) {
                measure_.clearPending();
                status_ = "已取消当前测点";
            } else {
                measure_.clearAll();
                status_ = "已清空全部测量线";
            }
            return;
        }
        tools_.onKeyEscape();
        selected_.clear();
        status_ = "已取消 / 清空选区";
    }
    if (key == GLFW_KEY_DELETE || key == GLFW_KEY_BACKSPACE) {
        if (tools_.tool == ToolType::Measure) {
            measure_.popLast();
            status_ = "已删最后一条测量 | 剩余=" + std::to_string(measure_.polylines().size());
            return;
        }
        if (tools_.mode == EditMode::WholeCell) deleteSelected();
    }
}

void Application::doCommit() {
    picker_.prepareSelect(camera_, renderer_, fbW_, fbH_);
    ToolCommitResult r = tools_.finalize(picker_);
    if (!r.committed) {
        status_ = r.message.empty() ? "commit failed" : r.message;
        return;
    }

    // A 整 cell | B 中点细分 | C 沿边切开

    if (tools_.tool == ToolType::FacePick) {
        for (uint32_t id : r.cellIds) selected_.insert(id);
        status_ = r.message + " | 已选=" + std::to_string(selected_.size()) + " | Delete 删除";
        return;
    }

    if (tools_.mode == EditMode::WholeCell) {
        size_t n = r.cellIds.size();
        if (n == 0) {
            status_ = "选区内无前层 cell";
            return;
        }
        mesh_.deleteCells(r.cellIds);
        selected_.clear();
        measure_.clearAll();
        measure_.invalidateGraph();
        syncGpu();
        status_ = "A 整 cell 擦内部 删除=" + std::to_string(n) +
                  " | 剩余三角=" + std::to_string(mesh_.triangleCount());
        return;
    }

    // ----- 模式 B / C：部分擦除（只动前层，防切穿）-----
    // r.cellIds   = 选区内 GPU 可见三角
    // r.screenLoop= 屏幕闭合折线（框=4 点；折线=用户点列）
    // 再扩邻接后交给 ClipByLoop：B 中点细分 / C 有限边沿线剖
    if (r.cellIds.empty()) {
        status_ = "部分裁：选区内无前层 cell";
        return;
    }

    // 全屏前层集合：扩环时不允许把背面三角扩进来
    std::unordered_set<uint32_t> allFront;
    picker_.collectRect(0, 0, fbW_, fbH_, fbW_, fbH_, allFront);

    // 顶点 → 邻接三角，供扩环
    std::vector<std::vector<uint32_t>> vertTris(mesh_.vertexCount());
    const uint32_t triN = static_cast<uint32_t>(mesh_.triangleCount());
    for (uint32_t t = 0; t < triN; ++t) {
        for (int k = 0; k < 3; ++k)
            vertTris[mesh_.indices[size_t(t) * 3 + k]].push_back(t);
    }

    // 候选过窄时，选区边压在三角缝上会漏切 → 台阶。
    // 在「仍属前层」的前提下扩 2 圈邻接，把边界带一并纳入剖分。
    std::unordered_set<uint32_t> candidates = r.cellIds;
    for (int ring = 0; ring < 2; ++ring) {
        std::unordered_set<uint32_t> seedVerts;
        for (uint32_t t : candidates) {
            if (size_t(t) * 3 + 2 >= mesh_.indices.size()) continue;
            for (int k = 0; k < 3; ++k) seedVerts.insert(mesh_.indices[size_t(t) * 3 + k]);
        }
        for (uint32_t v : seedVerts) {
            if (v >= vertTris.size()) continue;
            for (uint32_t t : vertTris[v]) {
                if (allFront.count(t)) candidates.insert(t);
            }
        }
    }

    ViewLoopClipInput in;
    in.camera = &camera_;
    in.screenLoop = r.screenLoop;
    in.fbW = fbW_;
    in.fbH = fbH_;
    in.onlyCells = &candidates; // 非候选整面保留

    ClipResult cr;
    const bool exact = (tools_.mode == EditMode::ClipExact);
    if (exact)
        cr = clipMeshByScreenExact(mesh_, in, /*keepInside=*/false); // C：擦内部
    else
        cr = clipMeshByScreenSubdiv(mesh_, in, /*keepInside=*/false, /*maxDepth=*/6);

    selected_.clear();
    if (!cr.ok) {
        status_ = "裁剪失败: " + cr.message;
    } else {
        measure_.clearAll();
        measure_.invalidateGraph();
        syncGpu();
        tools_.clearSelectionVisual();
        status_ = std::string(exact ? "C 沿线剖" : "B 中点细分") +
                  " 擦内部，保留=" + std::to_string(cr.keptFaces) +
                  " | 候选=" + std::to_string(candidates.size());
    }
}

void Application::deleteSelected() {
    if (selected_.empty()) {
        status_ = "无选中";
        return;
    }
    mesh_.deleteCells(selected_);
    afterMeshTopologyEdit("已删选中，三角=" + std::to_string(mesh_.triangleCount()));
}

// 平滑/简化/删面后共用：选区与测地图失效，网格需重传 GPU
void Application::afterMeshTopologyEdit(const std::string& okStatus) {
    selected_.clear();
    tools_.clearSelectionVisual();
    measure_.clearAll();
    measure_.invalidateGraph();
    mesh_.uploadHintDirty();
    syncGpu();
    status_ = okStatus;
}

void Application::drawOverlay() {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImU32 col = IM_COL32(80, 200, 255, 220);
    ImU32 colDim = IM_COL32(80, 200, 255, 100);
    ImU32 colClose = IM_COL32(255, 180, 80, 220);

    auto toWin = [&](Vec2 p) -> ImVec2 {
        int winW, winH;
        glfwGetWindowSize(window_, &winW, &winH);
        return ImVec2(p.x * float(winW) / float(fbW_), p.y * float(winH) / float(fbH_));
    };

    if (tools_.tool == ToolType::Rect && tools_.dragging()) {
        ImVec2 a = toWin(tools_.rectA());
        ImVec2 b = toWin(tools_.rectB());
        dl->AddRect(a, b, col, 0, 0, 2.0f);
    }
    if (tools_.tool == ToolType::Polyline) {
        const auto& path = tools_.path();
        for (size_t i = 1; i < path.size(); ++i)
            dl->AddLine(toWin(path[i - 1]), toWin(path[i]), col, 2.0f);
        if (!path.empty() && tools_.polylineActive()) {
            dl->AddLine(toWin(path.back()), toWin({mouseX_, mouseY_}), colDim, 1.5f);
            if (path.size() >= 2)
                dl->AddLine(toWin(path.back()), toWin(path.front()), colClose, 1.5f);
        } else if (path.size() >= 2) {
            dl->AddLine(toWin(path.back()), toWin(path.front()), colClose, 2.0f);
        }
        for (auto& p : path) dl->AddCircleFilled(toWin(p), 3.0f, col);
    }

    // 测量长度标签（屏幕投影；线本身是三维 Actor）
    for (const auto& line : measure_.polylines()) {
        if (line.points.size() < 2) continue;
        Vec3 mid = line.points[line.points.size() / 2];
        if (line.points.size() == 2) mid = (line.points[0] + line.points[1]) * 0.5f;
        Vec2 sp;
        if (!camera_.worldToScreen(mid, fbW_, fbH_, sp)) continue;
        std::ostringstream os;
        os << std::fixed << std::setprecision(3) << line.length;
        if (line.kind == MeasureKind::EdgePath) os << " edge";
        else if (line.kind == MeasureKind::SurfaceProject) os << " proj";
        else if (line.kind == MeasureKind::SurfaceGeodesic) os << " geo";
        else os << " euc";
        ImVec2 tp = toWin(sp);
        dl->AddText(ImVec2(tp.x + 6.0f, tp.y - 14.0f), IM_COL32(255, 240, 120, 255), os.str().c_str());
    }
}

void Application::frame() {
    if (mesh_.gpuDirty) syncGpu();

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    ImGui::Begin("MeshSelectEdit");
    ImGui::TextUnformatted(status_.c_str());
    ImGui::Separator();
    ImGui::Text("Tool");
    int tool = int(tools_.tool);
    ImGui::RadioButton("1 Rect", &tool, 0); ImGui::SameLine();
    ImGui::RadioButton("2 Polyline", &tool, 1); ImGui::SameLine();
    ImGui::RadioButton("3 FacePick", &tool, 2); ImGui::SameLine();
    ImGui::RadioButton("4 Measure", &tool, 3);
    tools_.tool = ToolType(tool);

    if (tools_.tool == ToolType::Measure) {
        int mk = int(measure_.kind);
        ImGui::Text("测量子模式 (M)");
        ImGui::RadioButton("沿边", &mk, 0); ImGui::SameLine();
        ImGui::RadioButton("直线", &mk, 1); ImGui::SameLine();
        ImGui::RadioButton("投面", &mk, 2); ImGui::SameLine();
        ImGui::RadioButton("测地", &mk, 3);
        if (MeasureKind(mk) != measure_.kind) {
            measure_.kind = MeasureKind(mk);
            measure_.clearPending();
        }
        if (measure_.kind == MeasureKind::SurfaceProject) {
            int n = measure_.projectSamples;
            if (ImGui::SliderInt("投面采样", &n, 8, 128)) measure_.projectSamples = n;
        }
        if (measure_.kind == MeasureKind::SurfaceGeodesic) {
            int n = measure_.geodesicSubdiv;
            if (ImGui::SliderInt("边细分", &n, 2, 8)) {
                measure_.geodesicSubdiv = n;
                measure_.invalidateGraph();
            }
        }
        ImGui::TextWrapped(
            "沿边/测地：同一套 Dijkstra，测地用更密的细分图（可穿三角、无关视角）。"
            "投面：屏幕采样再射线打面（跟视角）。直线：空间弦。");
        if (ImGui::Button("删末条测量")) {
            measure_.popLast();
            status_ = "已删最后一条测量 | 剩余=" + std::to_string(measure_.polylines().size());
        }
        ImGui::SameLine();
        if (ImGui::Button("清空测量")) {
            measure_.clearAll();
            status_ = "已清空全部测量线";
        }
    } else {
        int mode = int(tools_.mode);
        ImGui::Text("擦内部 / 留外部 (Tab)");
        ImGui::RadioButton("A 整cell", &mode, 0); ImGui::SameLine();
        ImGui::RadioButton("B 细分", &mode, 1); ImGui::SameLine();
        ImGui::RadioButton("C 沿线切", &mode, 2);
        tools_.mode = EditMode(mode);
        ImGui::TextWrapped(
            "A：整 cell。B：中点细分（易锯齿）。C：沿矩形/折线边求交切开再删。折线：单击加点，双击首尾闭合提交。");
    }

    int disp = int(renderer_.displayMode());
    ImGui::Text("显示 (W)");
    ImGui::RadioButton("Shaded", &disp, 0); ImGui::SameLine();
    ImGui::RadioButton("Shaded+Wire", &disp, 1); ImGui::SameLine();
    ImGui::RadioButton("Wire+Faces", &disp, 2);
    renderer_.setDisplayMode(DisplayMode(disp));

    if (ImGui::Button("删除点选面")) deleteSelected();
    ImGui::SameLine();
    if (ImGui::Button("清空 / Esc")) {
        if (tools_.tool == ToolType::Measure) {
            measure_.clearAll();
            status_ = "已清空全部测量线";
        } else {
            selected_.clear();
            tools_.onKeyEscape();
        }
    }
    if (ImGui::Button("重载 OBJ / 球")) reloadMesh(objPath_);
    ImGui::Text("Texture: %s", renderer_.hasTexture() ? "yes" : "no");

    // ---- 网格处理：Laplacian 平滑 + QEM 边坍缩简化（vcglib）----
    // 原理与参数含义：docs/网格平滑与简化原理.md
    ImGui::Separator();
    ImGui::Text("网格处理 (vcglib / MeshLab)");
    ImGui::Text("当前面数: %zu   顶点数: %zu", mesh_.triangleCount(), mesh_.vertexCount());

    // 平滑：不改拓扑，只扩散顶点位置；轮数↑ → 更光顺但更易缩体积
    ImGui::SliderInt("平滑迭代", &smoothSteps_, 1, 50);
    ImGui::Checkbox("Cotangent 权重", &smoothCotangent_);
    ImGui::SameLine();
    ImGui::Checkbox("平滑边界", &smoothBoundary_);
    if (ImGui::Button("执行平滑")) {
        status_ = "平滑中…";
        MeshSmoothParams sp;
        sp.steps = smoothSteps_;
        sp.cotangentWeight = smoothCotangent_;
        sp.smoothBoundary = smoothBoundary_;
        std::string e;
        if (meshLaplacianSmooth(mesh_, sp, e)) {
            // 拓扑/几何变了：清选区与测量图，并标记 GPU 重传
            afterMeshTopologyEdit("平滑完成 | tris=" + std::to_string(mesh_.triangleCount()) +
                                  " verts=" + std::to_string(mesh_.vertexCount()));
        } else {
            status_ = "平滑失败: " + e;
        }
    }

    // 简化：反复坍缩代价最小的边，直到面数 ≤ 目标；首次默认目标 = 当前/2
    if (simplifyTargetFaces_ <= 0 && mesh_.triangleCount() > 0)
        simplifyTargetFaces_ = static_cast<int>(std::max<size_t>(1, mesh_.triangleCount() / 2));
    ImGui::InputInt("目标面数", &simplifyTargetFaces_);
    if (simplifyTargetFaces_ < 1) simplifyTargetFaces_ = 1;
    ImGui::Checkbox("保边界", &simplifyPreserveBoundary_);
    ImGui::SameLine();
    ImGui::Checkbox("最优顶点位置", &simplifyOptimalPlacement_);
    if (ImGui::Button("执行简化")) {
        status_ = "简化中…";
        MeshSimplifyParams qp;
        qp.targetFaceNum = simplifyTargetFaces_;
        qp.preserveBoundary = simplifyPreserveBoundary_;
        qp.optimalPlacement = simplifyOptimalPlacement_;
        std::string e;
        if (meshQuadricSimplify(mesh_, qp, e)) {
            // 简化后把「下一刀」默认再设为新面数的一半，方便连续减面
            simplifyTargetFaces_ = static_cast<int>(std::max<size_t>(1, mesh_.triangleCount() / 2));
            afterMeshTopologyEdit("简化完成 | tris=" + std::to_string(mesh_.triangleCount()) +
                                  " verts=" + std::to_string(mesh_.vertexCount()));
        } else {
            status_ = "简化失败: " + e;
        }
    }

    ImGui::Separator();
    ImGui::Text("Tris: %zu  Verts: %zu  Selected: %zu  Measures: %zu", mesh_.triangleCount(),
                mesh_.vertexCount(), selected_.size(), measure_.polylines().size());
    ImGui::BulletText("1 框选 | 2 多段线 | 3 点选面 | 4 测量 | Tab A/B/C");
    ImGui::BulletText("测量：M 沿边/直线/投面/测地；Esc 取消/清空");
    ImGui::BulletText("右键旋转 | 中键平移 | 滚轮缩放");
    ImGui::End();

    glViewport(0, 0, fbW_, fbH_);
    glClearColor(0.12f, 0.13f, 0.15f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    renderer_.draw(camera_, fbW_, fbH_);
    renderer_.drawSelected(camera_, fbW_, fbH_, selected_);

    const MeshHit* pendA = measure_.hasPending() ? &measure_.pendingA() : nullptr;
    const MeshHit* hover = nullptr;
    if (measure_.hasPending() && measure_.pendingBPreview() && measure_.pendingBPreview()->ok)
        hover = measure_.pendingBPreview();
    measureRenderer_.draw(camera_, fbW_, fbH_, measure_.polylines(), pendA, hover, measure_.kind);

    drawOverlay();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
