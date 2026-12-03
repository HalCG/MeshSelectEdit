#pragma once
#include "math/Types.hpp"
#include "render/IdPicker.hpp"
#include <chrono>
#include <string>
#include <unordered_set>
#include <vector>

enum class ToolType { Rect = 0, Polyline = 1, FacePick = 2, Measure = 3 };
// A 整 cell | B 中点细分（近似） | C 沿选区边求交剖分
enum class EditMode { WholeCell = 0, ClipSubdiv = 1, ClipExact = 2 };

struct ToolCommitResult {
    bool committed = false;
    std::unordered_set<uint32_t> cellIds; // 模式 A / 点选面
    std::vector<Vec2> screenLoop;         // 部分裁：屏幕闭合折线
    std::string message;
};

class SelectTools {
public:
    ToolType tool = ToolType::Rect;
    EditMode mode = EditMode::WholeCell;

    void setFramebufferSize(int w, int h) { fbW_ = w; fbH_ = h; }

    void onMouseButton(int button, bool pressed, float x, float y, bool shift);
    void onMouseMove(float x, float y);
    void onDoubleClick(float x, float y); // 备用；主路径已在 onMouseButton 内自判定双击
    void onKeyEnter();
    void onKeyEscape();

    ToolCommitResult finalize(IdPicker& picker);

    bool hasPendingCommit() const { return pendingCommit_; }
    void clearPending() { pendingCommit_ = false; }

    bool dragging() const { return dragging_; }
    bool polylineActive() const { return polylineActive_; }
    Vec2 rectA() const { return rectA_; }
    Vec2 rectB() const { return rectB_; }
    const std::vector<Vec2>& path() const { return path_; }
    int fbW() const { return fbW_; }
    int fbH() const { return fbH_; }

    void clearSelectionVisual();

private:
    int fbW_ = 1, fbH_ = 1;
    bool dragging_ = false;
    bool polylineActive_ = false;
    bool pendingCommit_ = false;
    Vec2 rectA_, rectB_;
    Vec2 lastSample_{};
    std::vector<Vec2> path_;

    // 多段线双击：自计时距（不依赖 ImGui 当帧状态）
    std::chrono::steady_clock::time_point lastPolyClickTime_{};
    Vec2 lastPolyClickPos_{};
    bool hasPolyClick_ = false;

    void closePathIfNeeded();
    void commitPolylineClosed();
};
