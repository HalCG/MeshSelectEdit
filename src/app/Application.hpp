#pragma once
#include "mesh/TriMesh.hpp"
#include "measure/Measure.hpp"
#include "render/Camera.hpp"
#include "render/MeshRenderer.hpp"
#include "render/MeasureRenderer.hpp"
#include "render/IdPicker.hpp"
#include "select/SelectTools.hpp"
#include "edit/ClipByLoop.hpp"

#include <string>
#include <unordered_set>
#include <vector>

struct GLFWwindow;

class Application {
public:
    bool init(GLFWwindow* window, const std::string& objPath, std::string& err);
    void shutdown();
    void frame();

    void onFramebufferResize(int w, int h);
    void onMouseButton(int button, int action, int mods);
    void onCursorPos(double x, double y);
    void onScroll(double xoff, double yoff);
    void onKey(int key, int action, int mods);

private:
    void drawOverlay();
    void syncGpu();
    void doCommit();
    void deleteSelected();
    void reloadMesh(const std::string& path);
    void tryLoadTextureBesideObj(const std::string& objPath);

    GLFWwindow* window_ = nullptr;
    int fbW_ = 1280, fbH_ = 720;

    TriMesh mesh_;
    Camera camera_;
    MeshRenderer renderer_;
    MeasureRenderer measureRenderer_;
    IdPicker picker_;
    SelectTools tools_;
    MeasureSession measure_;

    std::unordered_set<uint32_t> selected_;
    std::string status_ = "就绪";
    std::string objPath_;

    bool rmbDown_ = false; // 右键：旋转
    bool mmbDown_ = false; // 中键：平移
    double lastX_ = 0, lastY_ = 0;
    float mouseX_ = 0, mouseY_ = 0;
};
