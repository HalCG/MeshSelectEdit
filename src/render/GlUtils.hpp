#pragma once
#include <string>
#include <vector>

// OpenGL 经 glad（对应 .cpp 须在 GL 调用前 include <glad/glad.h>）
unsigned createShaderProgram(const char* vsSrc, const char* fsSrc, std::string& err);
unsigned createTextureRGBA(int w, int h);
unsigned createTextureR32UI(int w, int h); // 未用；现打包进 RGBA8
void checkGl(const char* where);
