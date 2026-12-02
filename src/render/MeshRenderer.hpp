#pragma once
#include "mesh/TriMesh.hpp"
#include "render/Camera.hpp"
#include <string>
#include <unordered_set>
#include <vector>

enum class DisplayMode {
    Shaded = 0,      // 着色/贴图
    ShadedWire = 1,  // 着色 + 三角边
    WireFaces = 2    // 平面填色 + 边（看裁剪质量）
};

class MeshRenderer {
public:
    bool init(std::string& err);
    void shutdown();
    void syncMesh(const TriMesh& mesh);
    bool loadTexture(const std::string& path, std::string& err);
    void clearTexture();

    void setDisplayMode(DisplayMode m) { displayMode_ = m; }
    DisplayMode displayMode() const { return displayMode_; }

    void draw(const Camera& cam, int fbW, int fbH) const;
    void drawSelected(const Camera& cam, int fbW, int fbH,
                      const std::unordered_set<uint32_t>& selected) const;

    unsigned vao() const { return vao_; }
    size_t indexCount() const { return indexCount_; }
    bool hasTexture() const { return tex_ != 0; }

private:
    unsigned vao_ = 0, vbo_ = 0, ebo_ = 0, eboSel_ = 0;
    unsigned progLit_ = 0, progLine_ = 0;
    unsigned tex_ = 0;
    size_t indexCount_ = 0;
    std::vector<uint32_t> indicesCache_;
    DisplayMode displayMode_ = DisplayMode::ShadedWire;
};
