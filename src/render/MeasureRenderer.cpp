#include "render/MeasureRenderer.hpp"
#include "render/GlUtils.hpp"
#include <glad/glad.h>

static const char* kVS = R"(#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uMVP;
void main(){ gl_Position = uMVP * vec4(aPos,1.0); }
)";

static const char* kFS = R"(#version 330 core
uniform vec3 uColor;
out vec4 frag;
void main(){ frag = vec4(uColor, 1.0); }
)";

bool MeasureRenderer::init(std::string& err) {
    prog_ = createShaderProgram(kVS, kFS, err);
    if (!prog_) return false;
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    return true;
}

void MeasureRenderer::shutdown() {
    if (prog_) glDeleteProgram(prog_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    prog_ = vao_ = vbo_ = 0;
}

void MeasureRenderer::drawStrip(const Mat4& mvp, const std::vector<Vec3>& pts, float r, float g,
                                float b, float width) const {
    if (pts.size() < 2 || !prog_) return;
    glUseProgram(prog_);
    glUniformMatrix4fv(glGetUniformLocation(prog_, "uMVP"), 1, GL_FALSE, mvp.m);
    glUniform3f(glGetUniformLocation(prog_, "uColor"), r, g, b);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(pts.size() * sizeof(Vec3)), pts.data(),
                 GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vec3), nullptr);
    glLineWidth(width);
    glDrawArrays(GL_LINE_STRIP, 0, GLsizei(pts.size()));
    glBindVertexArray(0);
}

void MeasureRenderer::drawPoints(const Mat4& mvp, const std::vector<Vec3>& pts, float r, float g,
                                 float b, float size) const {
    if (pts.empty() || !prog_) return;
    glUseProgram(prog_);
    glUniformMatrix4fv(glGetUniformLocation(prog_, "uMVP"), 1, GL_FALSE, mvp.m);
    glUniform3f(glGetUniformLocation(prog_, "uColor"), r, g, b);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(pts.size() * sizeof(Vec3)), pts.data(),
                 GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vec3), nullptr);
    glPointSize(size);
    glDrawArrays(GL_POINTS, 0, GLsizei(pts.size()));
    glBindVertexArray(0);
}

void MeasureRenderer::draw(const Camera& cam, int fbW, int fbH,
                           const std::vector<MeasurePolyline>& lines, const MeshHit* pendingA,
                           const MeshHit* hoverB, MeasureKind previewKind) const {
    float aspect = float(fbW) / float(std::max(fbH, 1));
    Mat4 mvp = cam.proj(aspect) * cam.view();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    // 略微偏前，减少与表面 z-fight
    glEnable(GL_POLYGON_OFFSET_LINE);
    glPolygonOffset(-1.0f, -1.0f);

    for (const auto& line : lines) {
        if (line.kind == MeasureKind::EdgePath)
            drawStrip(mvp, line.points, 0.15f, 0.95f, 0.45f, 2.5f); // 绿：沿边
        else if (line.kind == MeasureKind::SurfaceProject)
            drawStrip(mvp, line.points, 0.35f, 0.75f, 1.0f, 2.5f); // 蓝：投面
        else if (line.kind == MeasureKind::SurfaceGeodesic)
            drawStrip(mvp, line.points, 0.85f, 0.45f, 1.0f, 2.5f); // 紫：测地
        else
            drawStrip(mvp, line.points, 1.0f, 0.55f, 0.15f, 2.5f); // 橙：直线
        if (!line.points.empty()) {
            std::vector<Vec3> ends{line.points.front()};
            if (line.points.size() > 1) ends.push_back(line.points.back());
            drawPoints(mvp, ends, 1.0f, 0.95f, 0.2f, 8.0f);
        }
    }

    if (pendingA && pendingA->ok) {
        drawPoints(mvp, {pendingA->world}, 0.3f, 0.85f, 1.0f, 10.0f);
        if (hoverB && hoverB->ok) {
            // 悬停仅画空间橡皮筋；正式路径在松手提交时计算
            (void)previewKind;
            drawStrip(mvp, {pendingA->world, hoverB->world}, 0.3f, 0.85f, 1.0f, 1.5f);
            drawPoints(mvp, {hoverB->world}, 0.3f, 0.85f, 1.0f, 8.0f);
        }
    }

    glDisable(GL_POLYGON_OFFSET_LINE);
    glDepthFunc(GL_LESS);
}
