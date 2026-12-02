#pragma once
#include "math/Types.hpp"

struct Camera {
    Vec3 target{0, 0, 0};
    float distance = 3.0f;
    float yaw = 0.6f;   // 弧度
    float pitch = 0.4f;
    float fovY = 45.0f * 3.14159265f / 180.0f;
    float znear = 0.05f;
    float zfar = 100.0f;

    Vec3 eye() const {
        float cp = std::cos(pitch), sp = std::sin(pitch);
        float cy = std::cos(yaw), sy = std::sin(yaw);
        Vec3 dir{cp * cy, sp, cp * sy};
        return target + dir * distance;
    }
    Mat4 view() const { return Mat4::lookAt(eye(), target, {0, 1, 0}); }
    Mat4 proj(float aspect) const { return Mat4::perspective(fovY, aspect, znear, zfar); }

    void orbit(float dx, float dy) {
        yaw += dx;
        pitch = std::clamp(pitch + dy, -1.5f, 1.5f);
    }
    void zoom(float delta) {
        distance = std::clamp(distance * (1.0f - delta * 0.1f), 0.2f, 80.0f);
    }
    // 屏幕拖拽平移：沿相机右/上方向移动 target（dx/dy 为像素增量，y 向下为正）
    void pan(float dxPx, float dyPx, int fbH) {
        const float h = std::max(float(fbH), 1.0f);
        const float worldPerPx = 2.0f * distance * std::tan(fovY * 0.5f) / h;
        float cp = std::cos(pitch), sp = std::sin(pitch);
        float cy = std::cos(yaw), sy = std::sin(yaw);
        Vec3 forward{cp * cy, sp, cp * sy};
        Vec3 right = cross(Vec3{0, 1, 0}, forward);
        if (right.lengthSq() < 1e-10f) right = Vec3{1, 0, 0};
        else right = right.normalized();
        Vec3 up = cross(forward, right).normalized();
        // 鼠标右移 → 场景右移（跟手）；鼠标下移 → 场景下移
        target = target + right * (-dxPx * worldPerPx) + up * (dyPx * worldPerPx);
    }

    // 屏幕像素（左上原点、y 向下）→ 世界射线原点/方向
    void screenToRay(float px, float py, int fbW, int fbH, Vec3& outOrigin, Vec3& outDir) const;
    // 屏幕像素反投到平面 (planePoint, planeNormal)
    bool unprojectToPlane(float px, float py, int fbW, int fbH, Vec3 planePoint, Vec3 planeNormal,
                          Vec3& outWorld) const;
    // 世界 → 屏幕像素（左上原点）；相机后方返回 false
    bool worldToScreen(Vec3 world, int fbW, int fbH, Vec2& outPx) const;
};
