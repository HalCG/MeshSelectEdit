#pragma once
#include "math/Types.hpp"
#include <string>
#include <unordered_set>
#include <vector>

struct TriMesh {
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<Vec2> uvs;
    std::vector<uint32_t> indices; // 三角：i0,i1,i2,...

    void clear();
    size_t vertexCount() const { return positions.size(); }
    size_t triangleCount() const { return indices.size() / 3; }
    bool empty() const { return indices.empty(); }

    void computeNormals();
    void computeBounds(Vec3& outMin, Vec3& outMax, Vec3& outCenter) const;
    void uploadHintDirty() { gpuDirty = true; }
    bool gpuDirty = true;

    // 路径 A：整 cell 删除
    void deleteCells(const std::unordered_set<uint32_t>& cellIds);

    // 由并行数组重建（裁剪写回）
    void replaceFrom(std::vector<Vec3> pos, std::vector<Vec3> nrm, std::vector<Vec2> uv,
                     std::vector<uint32_t> idx);
};

bool loadObjFile(const std::string& path, TriMesh& out, std::string& err);
void makeUvSphere(TriMesh& out, int slices = 48, int stacks = 24, float radius = 1.0f);
