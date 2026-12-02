#include "render/MeshRenderer.hpp"
#include "render/GlUtils.hpp"
#include <glad/glad.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <vector>

static const char* kLitVS = R"(#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec2 aUv;
uniform mat4 uMVP;
uniform mat4 uModel;
out vec3 vNrm;
out vec2 vUv;
void main(){
  vNrm = mat3(uModel) * aNrm;
  vUv = aUv;
  gl_Position = uMVP * vec4(aPos,1.0);
}
)";

static const char* kLitFS = R"(#version 330 core
in vec3 vNrm;
in vec2 vUv;
uniform vec3 uLightDir;
uniform vec3 uColor;
uniform sampler2D uTex;
uniform int uUseTex;
uniform int uFlat;
out vec4 frag;
void main(){
  vec3 n = normalize(vNrm);
  float nd = max(dot(n, normalize(uLightDir)), 0.0);
  vec3 base = uColor;
  if (uUseTex == 1) base = texture(uTex, vUv).rgb;
  float amb = uFlat == 1 ? 0.55 : 0.22;
  float dif = uFlat == 1 ? 0.45 : 0.78;
  frag = vec4(base * (amb + dif * nd), 1.0);
}
)";

static const char* kLineVS = R"(#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uMVP;
void main(){ gl_Position = uMVP * vec4(aPos,1.0); }
)";

static const char* kLineFS = R"(#version 330 core
uniform vec3 uColor;
out vec4 frag;
void main(){ frag = vec4(uColor, 1.0); }
)";

bool MeshRenderer::init(std::string& err) {
    progLit_ = createShaderProgram(kLitVS, kLitFS, err);
    if (!progLit_) return false;
    progLine_ = createShaderProgram(kLineVS, kLineFS, err);
    if (!progLine_) return false;
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo_);
    glGenBuffers(1, &eboSel_);
    return true;
}

void MeshRenderer::shutdown() {
    clearTexture();
    if (progLit_) glDeleteProgram(progLit_);
    if (progLine_) glDeleteProgram(progLine_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (ebo_) glDeleteBuffers(1, &ebo_);
    if (eboSel_) glDeleteBuffers(1, &eboSel_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    progLit_ = progLine_ = vao_ = vbo_ = ebo_ = eboSel_ = 0;
}

void MeshRenderer::clearTexture() {
    if (tex_) {
        glDeleteTextures(1, &tex_);
        tex_ = 0;
    }
}

bool MeshRenderer::loadTexture(const std::string& path, std::string& err) {
    clearTexture();
    stbi_set_flip_vertically_on_load(1);
    int w = 0, h = 0, n = 0;
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 4);
    if (!data) {
        err = std::string("stbi_load failed: ") + path;
        return false;
    }
    glGenTextures(1, &tex_);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    stbi_image_free(data);
    return true;
}

void MeshRenderer::syncMesh(const TriMesh& mesh) {
    struct Vtx { float px, py, pz, nx, ny, nz, u, v; };
    std::vector<Vtx> verts(mesh.positions.size());
    for (size_t i = 0; i < mesh.positions.size(); ++i) {
        Vec3 n = i < mesh.normals.size() ? mesh.normals[i] : Vec3{0, 1, 0};
        Vec2 uv = i < mesh.uvs.size() ? mesh.uvs[i] : Vec2{0, 0};
        verts[i] = {mesh.positions[i].x, mesh.positions[i].y, mesh.positions[i].z,
                    n.x, n.y, n.z, uv.x, uv.y};
    }
    indicesCache_ = mesh.indices;
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vtx), verts.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indicesCache_.size() * sizeof(uint32_t), indicesCache_.data(),
                 GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)(6 * sizeof(float)));
    glBindVertexArray(0);
    indexCount_ = indicesCache_.size();
}

void MeshRenderer::draw(const Camera& cam, int fbW, int fbH) const {
    if (!indexCount_) return;
    float aspect = float(fbW) / float(std::max(fbH, 1));
    Mat4 MVP = cam.proj(aspect) * cam.view();
    Mat4 model = Mat4::identity();
    glEnable(GL_DEPTH_TEST);
    Vec3 L{0.35f, 0.85f, 0.4f}; L = L.normalized();

    auto bindLit = [&](float cr, float cg, float cb, int flat) {
        glUseProgram(progLit_);
        glUniformMatrix4fv(glGetUniformLocation(progLit_, "uMVP"), 1, GL_FALSE, MVP.m);
        glUniformMatrix4fv(glGetUniformLocation(progLit_, "uModel"), 1, GL_FALSE, model.m);
        glUniform3f(glGetUniformLocation(progLit_, "uLightDir"), L.x, L.y, L.z);
        glUniform3f(glGetUniformLocation(progLit_, "uColor"), cr, cg, cb);
        glUniform1i(glGetUniformLocation(progLit_, "uFlat"), flat);
        glUniform1i(glGetUniformLocation(progLit_, "uUseTex"), tex_ ? 1 : 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex_);
        glUniform1i(glGetUniformLocation(progLit_, "uTex"), 0);
    };

    glBindVertexArray(vao_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);

    if (displayMode_ == DisplayMode::Shaded || displayMode_ == DisplayMode::ShadedWire) {
        bindLit(0.72f, 0.76f, 0.82f, 0);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indexCount_), GL_UNSIGNED_INT, nullptr);
    } else if (displayMode_ == DisplayMode::WireFaces) {
        // 先填平面色再画边
        bindLit(0.55f, 0.58f, 0.62f, 1);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indexCount_), GL_UNSIGNED_INT, nullptr);
    }

    if (displayMode_ == DisplayMode::ShadedWire || displayMode_ == DisplayMode::WireFaces) {
        glEnable(GL_POLYGON_OFFSET_LINE);
        glPolygonOffset(-1.0f, -1.0f);
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glLineWidth(1.0f);
        bindLit(0.05f, 0.05f, 0.08f, 1);
        glUniform1i(glGetUniformLocation(progLit_, "uUseTex"), 0);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indexCount_), GL_UNSIGNED_INT, nullptr);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glDisable(GL_POLYGON_OFFSET_LINE);
    }

    glBindVertexArray(0);
}

void MeshRenderer::drawSelected(const Camera& cam, int fbW, int fbH,
                                const std::unordered_set<uint32_t>& selected) const {
    if (selected.empty() || indicesCache_.empty()) return;
    std::vector<uint32_t> sel;
    sel.reserve(selected.size() * 3);
    for (uint32_t t : selected) {
        if (t * 3 + 2 >= indicesCache_.size()) continue;
        sel.push_back(indicesCache_[t * 3 + 0]);
        sel.push_back(indicesCache_[t * 3 + 1]);
        sel.push_back(indicesCache_[t * 3 + 2]);
    }
    if (sel.empty()) return;
    float aspect = float(fbW) / float(std::max(fbH, 1));
    Mat4 MVP = cam.proj(aspect) * cam.view();
    Mat4 model = Mat4::identity();
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -1.0f);
    glUseProgram(progLit_);
    glUniformMatrix4fv(glGetUniformLocation(progLit_, "uMVP"), 1, GL_FALSE, MVP.m);
    glUniformMatrix4fv(glGetUniformLocation(progLit_, "uModel"), 1, GL_FALSE, model.m);
    Vec3 L{0.35f, 0.85f, 0.4f}; L = L.normalized();
    glUniform3f(glGetUniformLocation(progLit_, "uLightDir"), L.x, L.y, L.z);
    glUniform3f(glGetUniformLocation(progLit_, "uColor"), 0.95f, 0.45f, 0.15f);
    glUniform1i(glGetUniformLocation(progLit_, "uUseTex"), 0);
    glUniform1i(glGetUniformLocation(progLit_, "uFlat"), 0);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, eboSel_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sel.size() * sizeof(uint32_t), sel.data(), GL_DYNAMIC_DRAW);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(sel.size()), GL_UNSIGNED_INT, nullptr);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBindVertexArray(0);
    glDisable(GL_POLYGON_OFFSET_FILL);
}
