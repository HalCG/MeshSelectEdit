#include "select/SelectTools.hpp"
#include <algorithm>
#include <cmath>

void SelectTools::clearSelectionVisual() {
    dragging_ = false;
    polylineActive_ = false;
    pendingCommit_ = false;
    path_.clear();
    hasPolyClick_ = false;
}

void SelectTools::closePathIfNeeded() {
    if (path_.size() < 3) return;
    // 仅首尾闭合，不平滑、不重采样
    if ((path_.front() - path_.back()).lengthSq() > 1e-4f)
        path_.push_back(path_.front());
}

void SelectTools::commitPolylineClosed() {
    if (path_.size() < 3) return;
    closePathIfNeeded();
    polylineActive_ = false;
    pendingCommit_ = true;
    hasPolyClick_ = false;
}

void SelectTools::onMouseButton(int button, bool pressed, float x, float y, bool /*shift*/) {
    if (button != 0) return;
    if (tool == ToolType::Measure) return; // 由 Application / MeasureSession 处理

    if (tool == ToolType::FacePick) {
        if (!pressed) return;
        path_.clear();
        path_.push_back({x, y});
        pendingCommit_ = true;
        return;
    }

    if (tool == ToolType::Polyline) {
        if (!pressed) return;
        const auto now = std::chrono::steady_clock::now();
        Vec2 cur{x, y};

        // 双击：与上一次点击间隔短且位置近 → 首尾相连并提交（无需 Enter）
        if (polylineActive_ && hasPolyClick_ && path_.size() >= 3) {
            const double dt =
                std::chrono::duration<double>(now - lastPolyClickTime_).count();
            const float dist = (cur - lastPolyClickPos_).length();
            if (dt < 0.40 && dist < 14.0f) {
                commitPolylineClosed();
                return;
            }
        }

        if (!polylineActive_) {
            polylineActive_ = true;
            path_.clear();
        }
        path_.push_back(cur);
        lastSample_ = cur;
        lastPolyClickTime_ = now;
        lastPolyClickPos_ = cur;
        hasPolyClick_ = true;
        return;
    }

    if (pressed) {
        dragging_ = true;
        pendingCommit_ = false;
        path_.clear();
        if (tool == ToolType::Rect)
            rectA_ = rectB_ = {x, y};
    } else if (dragging_) {
        dragging_ = false;
        if (tool == ToolType::Rect) {
            rectB_ = {x, y};
            pendingCommit_ = true;
        }
    }
}

void SelectTools::onMouseMove(float x, float y) {
    if (tool == ToolType::Polyline && polylineActive_ && !path_.empty()) {
        lastSample_ = {x, y};
        return;
    }
    if (!dragging_) return;
    if (tool == ToolType::Rect)
        rectB_ = {x, y};
}

void SelectTools::onDoubleClick(float x, float y) {
    // 备用入口；主路径已在 onMouseButton 内判定双击
    if (tool != ToolType::Polyline || !polylineActive_) return;
    if (path_.empty() || (path_.back() - Vec2{x, y}).length() > 2.0f)
        path_.push_back({x, y});
    commitPolylineClosed();
}

void SelectTools::onKeyEnter() {
    if (tool == ToolType::Polyline && polylineActive_ && path_.size() >= 3)
        commitPolylineClosed();
}

void SelectTools::onKeyEscape() {
    dragging_ = false;
    polylineActive_ = false;
    pendingCommit_ = false;
    path_.clear();
    hasPolyClick_ = false;
}

ToolCommitResult SelectTools::finalize(IdPicker& picker) {
    ToolCommitResult r;
    if (!pendingCommit_) return r;
    pendingCommit_ = false;

    if (tool == ToolType::FacePick) {
        if (path_.empty()) {
            r.message = "未点中";
            return r;
        }
        int px = int(std::lround(path_[0].x));
        int py = int(std::lround(path_[0].y));
        std::vector<std::pair<int, int>> one{{px, py}};
        picker.collectPixels(one, fbW_, fbH_, r.cellIds);
        r.committed = true;
        r.message = r.cellIds.empty() ? "未命中" : ("点选 " + std::to_string(r.cellIds.size()) + " 面");
        path_.clear();
        return r;
    }

    if (mode == EditMode::WholeCell) {
        if (tool == ToolType::Rect) {
            int x0 = int(std::floor(std::min(rectA_.x, rectB_.x)));
            int y0 = int(std::floor(std::min(rectA_.y, rectB_.y)));
            int x1 = int(std::ceil(std::max(rectA_.x, rectB_.x)));
            int y1 = int(std::ceil(std::max(rectA_.y, rectB_.y)));
            picker.collectRect(x0, y0, x1, y1, fbW_, fbH_, r.cellIds);
        } else if (tool == ToolType::Polyline) {
            closePathIfNeeded();
            std::vector<Vec2> uniq = path_;
            if (!uniq.empty() && (uniq.front() - uniq.back()).lengthSq() < 1e-4f) uniq.pop_back();
            if (uniq.size() < 3) {
                r.message = "至少需要 3 个点";
                return r;
            }
            Aabb2 box;
            for (auto& p : path_) box.expand(p);
            std::vector<std::pair<int, int>> px;
            int x0 = std::max(0, int(std::floor(box.minX)));
            int y0 = std::max(0, int(std::floor(box.minY)));
            int x1 = std::min(fbW_, int(std::ceil(box.maxX)));
            int y1 = std::min(fbH_, int(std::ceil(box.maxY)));
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x)
                    if (pointInPoly(path_, {float(x) + 0.5f, float(y) + 0.5f}))
                        px.emplace_back(x, y);
            picker.collectPixels(px, fbW_, fbH_, r.cellIds);
        }
        r.committed = true;
        r.message = "已选 " + std::to_string(r.cellIds.size()) + " 个前层 cell";
        return r;
    }

    // 部分裁：屏幕环 + 前层 cell 作候选
    if (tool == ToolType::Rect) {
        float x0 = std::min(rectA_.x, rectB_.x), x1 = std::max(rectA_.x, rectB_.x);
        float y0 = std::min(rectA_.y, rectB_.y), y1 = std::max(rectA_.y, rectB_.y);
        r.screenLoop = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}};
        picker.collectRect(int(std::floor(x0)), int(std::floor(y0)), int(std::ceil(x1)),
                           int(std::ceil(y1)), fbW_, fbH_, r.cellIds);
    } else {
        closePathIfNeeded();
        r.screenLoop = path_;
        std::vector<Vec2> uniq = path_;
        if (!uniq.empty() && (uniq.front() - uniq.back()).lengthSq() < 1e-4f) uniq.pop_back();
        if (uniq.size() < 3) {
            r.message = "至少需要 3 个点";
            return r;
        }
        Aabb2 box;
        for (auto& p : path_) box.expand(p);
        std::vector<std::pair<int, int>> px;
        int x0 = std::max(0, int(std::floor(box.minX)));
        int y0 = std::max(0, int(std::floor(box.minY)));
        int x1 = std::min(fbW_, int(std::ceil(box.maxX)));
        int y1 = std::min(fbH_, int(std::ceil(box.maxY)));
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x)
                if (pointInPoly(path_, {float(x) + 0.5f, float(y) + 0.5f}))
                    px.emplace_back(x, y);
        picker.collectPixels(px, fbW_, fbH_, r.cellIds);
    }
    if (r.screenLoop.size() < 3) {
        r.message = "环太小";
        return r;
    }
    r.committed = true;
    r.message = "环就绪 | 候选=" + std::to_string(r.cellIds.size());
    return r;
}
