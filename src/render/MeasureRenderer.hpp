#pragma once
#include "measure/Measure.hpp"
#include "render/Camera.hpp"
#include <string>
#include <vector>

// 测量结果三维线：世界坐标 LINE_STRIP + 端点（与选区 ImGui 2D overlay 分离）
// 颜色约定：绿=沿边，橙=直线，蓝=投面，紫=测地
class MeasureRenderer {
public:
    bool init(std::string& err);
    void shutdown();

    void draw(const Camera& cam, int fbW, int fbH, const std::vector<MeasurePolyline>& lines,
              const MeshHit* pendingA, const MeshHit* hoverB, MeasureKind previewKind) const;

private:
    unsigned prog_ = 0;
    unsigned vao_ = 0;
    unsigned vbo_ = 0;

    void drawStrip(const Mat4& mvp, const std::vector<Vec3>& pts, float r, float g, float b,
                   float width) const;
    void drawPoints(const Mat4& mvp, const std::vector<Vec3>& pts, float r, float g, float b,
                    float size) const;
};
