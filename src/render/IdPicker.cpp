#include "render/IdPicker.hpp"
#include "render/GlUtils.hpp"
#include <glad/glad.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>

static const char* kIdVS = R"(#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uMVP;
void main(){ gl_Position = uMVP * vec4(aPos,1.0); }
)";

static const char* kIdFS = R"(#version 330 core
out vec4 frag;
void main(){
  uint id = uint(gl_PrimitiveID) + 1u;
  frag = vec4(
    float((id >> 0) & 255u) / 255.0,
    float((id >> 8) & 255u) / 255.0,
    float((id >> 16) & 255u) / 255.0,
    float((id >> 24) & 255u) / 255.0);
}
)";

bool IdPicker::init(std::string& err) {
    prog_ = createShaderProgram(kIdVS, kIdFS, err);
    return prog_ != 0;
}

void IdPicker::shutdown() {
    if (prog_) glDeleteProgram(prog_);
    if (color_) glDeleteTextures(1, &color_);
    if (depth_) glDeleteRenderbuffers(1, &depth_);
    if (fbo_) glDeleteFramebuffers(1, &fbo_);
    prog_ = color_ = depth_ = fbo_ = 0;
}

void IdPicker::resize(int w, int h) {
    if (w == w_ && h == h_ && fbo_) return;
    w_ = w; h_ = h;
    if (!fbo_) glGenFramebuffers(1, &fbo_);
    if (color_) glDeleteTextures(1, &color_);
    if (depth_) glDeleteRenderbuffers(1, &depth_);
    color_ = createTextureRGBA(w, h);
    glGenRenderbuffers(1, &depth_);
    glBindRenderbuffer(GL_RENDERBUFFER, depth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_);
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "IdPicker FBO incomplete: 0x%X\n", status);
    }
}

uint32_t IdPicker::decodeId(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    uint32_t packed = (uint32_t(a) << 24) | (uint32_t(b) << 16) | (uint32_t(g) << 8) | uint32_t(r);
    if (packed == 0) return UINT32_MAX;
    return packed - 1u;
}

void IdPicker::prepareSelect(const Camera& cam, const MeshRenderer& renderer, int fbW, int fbH) {
    resize(fbW, fbH);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, fbW, fbH);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    float aspect = float(fbW) / float(std::max(fbH, 1));
    Mat4 MVP = cam.proj(aspect) * cam.view();
    glUseProgram(prog_);
    glUniformMatrix4fv(glGetUniformLocation(prog_, "uMVP"), 1, GL_FALSE, MVP.m);
    glBindVertexArray(renderer.vao());
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(renderer.indexCount()), GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void IdPicker::collectRect(int x0, int y0, int x1, int y1, int fbW, int fbH,
                           std::unordered_set<uint32_t>& out) const {
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    x0 = std::clamp(x0, 0, fbW - 1);
    x1 = std::clamp(x1, 0, fbW);
    y0 = std::clamp(y0, 0, fbH - 1);
    y1 = std::clamp(y1, 0, fbH);
    int w = x1 - x0;
    int h = y1 - y0;
    if (w <= 0 || h <= 0) return;
    // GL 读回原点在左下
    int glY = fbH - y1;
    readback_.resize(size_t(w) * size_t(h) * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glReadPixels(x0, glY, w, h, GL_RGBA, GL_UNSIGNED_BYTE, readback_.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    for (int i = 0; i < w * h; ++i) {
        uint8_t* p = &readback_[size_t(i) * 4];
        uint32_t id = decodeId(p[0], p[1], p[2], p[3]);
        if (id != UINT32_MAX) out.insert(id);
    }
}

void IdPicker::collectPixels(const std::vector<std::pair<int, int>>& pixels, int fbW, int fbH,
                             std::unordered_set<uint32_t>& out) const {
    if (pixels.empty()) return;
    // 整帧读回一次（简单正确）；大分辨率 Demo 仍可接受
    readback_.resize(size_t(fbW) * size_t(fbH) * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glReadPixels(0, 0, fbW, fbH, GL_RGBA, GL_UNSIGNED_BYTE, readback_.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    for (auto [sx, sy] : pixels) {
        if (sx < 0 || sy < 0 || sx >= fbW || sy >= fbH) continue;
        int glY = fbH - 1 - sy;
        size_t off = (size_t(glY) * size_t(fbW) + size_t(sx)) * 4;
        uint32_t id = decodeId(readback_[off], readback_[off + 1], readback_[off + 2], readback_[off + 3]);
        if (id != UINT32_MAX) out.insert(id);
    }
}
