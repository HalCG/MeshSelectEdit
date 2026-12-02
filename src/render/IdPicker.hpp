#pragma once
#include "mesh/TriMesh.hpp"
#include "render/Camera.hpp"
#include "render/MeshRenderer.hpp"
#include <cstdint>
#include <unordered_set>
#include <vector>

// 离屏 ID 缓冲：把 (gl_PrimitiveID+1) 编进 RGBA8
class IdPicker {
public:
    bool init(std::string& err);
    void shutdown();
    void resize(int w, int h);

    // 用 ID shader 把网格画进 FBO（须先 sync 渲染网格）
    void prepareSelect(const Camera& cam, const MeshRenderer& renderer, int fbW, int fbH);

    // 从打包 RGBA (A<<24|B<<16|G<<8|R) 解码 cellId-1；0 表示空
    static uint32_t decodeId(uint8_t r, uint8_t g, uint8_t b, uint8_t a);

    // 读取矩形 [x0,x1)×[y0,y1)；FBO 读回为 OpenGL 左下原点
    // 输入 y 为屏幕左上原点，内部转换
    void collectRect(int x0, int y0, int x1, int y1, int fbW, int fbH,
                     std::unordered_set<uint32_t>& out) const;

    // 对列表中每个屏幕像素（左上坐标）解码 id
    void collectPixels(const std::vector<std::pair<int, int>>& pixels, int fbW, int fbH,
                       std::unordered_set<uint32_t>& out) const;

private:
    unsigned fbo_ = 0, color_ = 0, depth_ = 0;
    unsigned prog_ = 0;
    int w_ = 0, h_ = 0;
    mutable std::vector<uint8_t> readback_;
};
