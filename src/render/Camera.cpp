#include "render/Camera.hpp"

void Camera::screenToRay(float px, float py, int fbW, int fbH, Vec3& outOrigin, Vec3& outDir) const {
    float aspect = float(fbW) / float(std::max(fbH, 1));
    // NDC：x/y ∈ [-1,1]，y 向上
    float ndcX = (px / float(fbW)) * 2.0f - 1.0f;
    float ndcY = 1.0f - (py / float(fbH)) * 2.0f;
    Mat4 P = proj(aspect);
    Mat4 V = view();
    // 近平面点：对 proj*view 求逆
    // 手动：视空间射线再变到世界
    float tanHalf = std::tan(fovY * 0.5f);
    Vec3 viewDir{ndcX * tanHalf * aspect, ndcY * tanHalf, -1.0f};
    viewDir = viewDir.normalized();
    // view 是世界→视空间；从 eye 取相机基
    Vec3 e = eye();
    Vec3 f = (target - e).normalized();
    Vec3 s = cross(f, {0, 1, 0}).normalized();
    Vec3 u = cross(s, f);
    outOrigin = e;
    outDir = (s * viewDir.x + u * viewDir.y + f * (-viewDir.z)).normalized();
    (void)P;
    (void)V;
}

bool Camera::unprojectToPlane(float px, float py, int fbW, int fbH, Vec3 planePoint, Vec3 planeNormal,
                              Vec3& outWorld) const {
    Vec3 o, d;
    screenToRay(px, py, fbW, fbH, o, d);
    float denom = dot(planeNormal, d);
    if (std::fabs(denom) < 1e-8f) return false;
    float t = dot(planeNormal, planePoint - o) / denom;
    if (t < 0.0f) return false;
    outWorld = o + d * t;
    return true;
}

bool Camera::worldToScreen(Vec3 world, int fbW, int fbH, Vec2& outPx) const {
    float aspect = float(fbW) / float(std::max(fbH, 1));
    Mat4 MVP = proj(aspect) * view();
    Vec4 clip = MVP.mul(Vec4{world.x, world.y, world.z, 1.0f});
    if (std::fabs(clip.w) < 1e-8f) return false;
    if (clip.w <= 0.0f) return false; // 相机后方
    float ndcX = clip.x / clip.w;
    float ndcY = clip.y / clip.w;
    outPx.x = (ndcX * 0.5f + 0.5f) * float(fbW);
    outPx.y = (1.0f - (ndcY * 0.5f + 0.5f)) * float(fbH); // 左上原点
    return true;
}
