#include "render/GlUtils.hpp"

#include <glad/glad.h>
#include <cstdio>

void checkGl(const char* where) {
    for (;;) {
        GLenum e = glGetError();
        if (e == GL_NO_ERROR) break;
        std::fprintf(stderr, "GL error 0x%X at %s\n", e, where);
    }
}

static unsigned compileShader(GLenum type, const char* src, std::string& err) {
    unsigned s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, 2048, nullptr, log);
        err = log;
        glDeleteShader(s);
        return 0;
    }
    return s;
}

unsigned createShaderProgram(const char* vsSrc, const char* fsSrc, std::string& err) {
    unsigned vs = compileShader(GL_VERTEX_SHADER, vsSrc, err);
    if (!vs) return 0;
    unsigned fs = compileShader(GL_FRAGMENT_SHADER, fsSrc, err);
    if (!fs) {
        glDeleteShader(vs);
        return 0;
    }
    unsigned p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, 2048, nullptr, log);
        err = log;
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

unsigned createTextureRGBA(int w, int h) {
    unsigned tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}
