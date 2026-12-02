#include "mesh/TriMesh.hpp"

#define TINYOBJLOADER_IMPLEMENTATION
#include "tiny_obj_loader.h"

#include <algorithm>
#include <cstdio>
#include <unordered_map>

void TriMesh::clear() {
    positions.clear();
    normals.clear();
    uvs.clear();
    indices.clear();
    gpuDirty = true;
}

void TriMesh::computeNormals() {
    normals.assign(positions.size(), Vec3{0, 0, 0});
    for (size_t t = 0; t + 2 < indices.size(); t += 3) {
        uint32_t i0 = indices[t], i1 = indices[t + 1], i2 = indices[t + 2];
        Vec3 e1 = positions[i1] - positions[i0];
        Vec3 e2 = positions[i2] - positions[i0];
        Vec3 n = cross(e1, e2);
        normals[i0] = normals[i0] + n;
        normals[i1] = normals[i1] + n;
        normals[i2] = normals[i2] + n;
    }
    for (auto& n : normals) n = n.normalized();
}

void TriMesh::computeBounds(Vec3& outMin, Vec3& outMax, Vec3& outCenter) const {
    if (positions.empty()) {
        outMin = outMax = outCenter = {};
        return;
    }
    outMin = outMax = positions[0];
    for (const auto& p : positions) {
        outMin.x = std::min(outMin.x, p.x); outMin.y = std::min(outMin.y, p.y); outMin.z = std::min(outMin.z, p.z);
        outMax.x = std::max(outMax.x, p.x); outMax.y = std::max(outMax.y, p.y); outMax.z = std::max(outMax.z, p.z);
    }
    outCenter = (outMin + outMax) * 0.5f;
}

void TriMesh::replaceFrom(std::vector<Vec3> pos, std::vector<Vec3> nrm, std::vector<Vec2> uv,
                          std::vector<uint32_t> idx) {
    positions = std::move(pos);
    normals = std::move(nrm);
    uvs = std::move(uv);
    indices = std::move(idx);
    if (normals.size() != positions.size()) computeNormals();
    if (uvs.size() != positions.size()) uvs.assign(positions.size(), Vec2{0, 0});
    gpuDirty = true;
}

void TriMesh::deleteCells(const std::unordered_set<uint32_t>& cellIds) {
    if (cellIds.empty()) return;
    std::vector<uint32_t> newIdx;
    newIdx.reserve(indices.size());
    const uint32_t triCount = static_cast<uint32_t>(triangleCount());
    for (uint32_t t = 0; t < triCount; ++t) {
        if (cellIds.count(t)) continue;
        newIdx.push_back(indices[t * 3 + 0]);
        newIdx.push_back(indices[t * 3 + 1]);
        newIdx.push_back(indices[t * 3 + 2]);
    }
    // 压缩顶点
    std::vector<int> oldToNew(positions.size(), -1);
    std::vector<Vec3> np, nn;
    std::vector<Vec2> nu;
    np.reserve(positions.size());
    for (uint32_t id : newIdx) {
        if (oldToNew[id] < 0) {
            oldToNew[id] = static_cast<int>(np.size());
            np.push_back(positions[id]);
            nn.push_back(id < normals.size() ? normals[id] : Vec3{0, 1, 0});
            nu.push_back(id < uvs.size() ? uvs[id] : Vec2{0, 0});
        }
    }
    for (auto& id : newIdx) id = static_cast<uint32_t>(oldToNew[id]);
    replaceFrom(std::move(np), std::move(nn), std::move(nu), std::move(newIdx));
}

bool loadObjFile(const std::string& path, TriMesh& out, std::string& err) {
    tinyobj::ObjReaderConfig cfg;
    cfg.triangulate = true;
    tinyobj::ObjReader reader;
    if (!reader.ParseFromFile(path, cfg)) {
        err = reader.Error().empty() ? "failed to parse obj" : reader.Error();
        return false;
    }
    if (!reader.Warning().empty()) {
        // 继续
    }
    const auto& attrib = reader.GetAttrib();
    const auto& shapes = reader.GetShapes();

    // 按 (posIdx, uvIdx) 焊接，保持 UV 缝合理
    struct Key {
        int p, t;
        bool operator==(const Key& o) const { return p == o.p && t == o.t; }
    };
    struct Hash {
        size_t operator()(const Key& k) const {
            return (static_cast<size_t>(k.p) * 1315423911u) ^ static_cast<size_t>(k.t);
        }
    };
    std::unordered_map<Key, uint32_t, Hash> weld;
    out.clear();

    auto addVertex = [&](int pi, int ti) -> uint32_t {
        Key k{pi, ti};
        auto it = weld.find(k);
        if (it != weld.end()) return it->second;
        Vec3 p{
            attrib.vertices[3 * pi + 0],
            attrib.vertices[3 * pi + 1],
            attrib.vertices[3 * pi + 2]};
        Vec2 uv{0, 0};
        if (ti >= 0 && 2 * ti + 1 < static_cast<int>(attrib.texcoords.size())) {
            uv = {attrib.texcoords[2 * ti + 0], attrib.texcoords[2 * ti + 1]};
        }
        uint32_t id = static_cast<uint32_t>(out.positions.size());
        out.positions.push_back(p);
        out.uvs.push_back(uv);
        weld.emplace(k, id);
        return id;
    };

    for (const auto& shape : shapes) {
        size_t indexOffset = 0;
        for (size_t f = 0; f < shape.mesh.num_face_vertices.size(); ++f) {
            int fv = shape.mesh.num_face_vertices[f];
            if (fv != 3) {
                indexOffset += fv;
                continue;
            }
            for (int v = 0; v < 3; ++v) {
                tinyobj::index_t idx = shape.mesh.indices[indexOffset + v];
                out.indices.push_back(addVertex(idx.vertex_index, idx.texcoord_index));
            }
            indexOffset += fv;
        }
    }
    if (out.indices.empty()) {
        err = "obj has no triangles";
        return false;
    }
    out.computeNormals();
    out.gpuDirty = true;
    return true;
}

void makeUvSphere(TriMesh& out, int slices, int stacks, float radius) {
    out.clear();
    slices = std::max(slices, 8);
    stacks = std::max(stacks, 4);
    for (int i = 0; i <= stacks; ++i) {
        float v = float(i) / float(stacks);
        float phi = v * 3.14159265f;
        float y = std::cos(phi);
        float r = std::sin(phi);
        for (int j = 0; j <= slices; ++j) {
            float u = float(j) / float(slices);
            float theta = u * 6.2831853f;
            float x = r * std::cos(theta);
            float z = r * std::sin(theta);
            Vec3 n{x, y, z};
            out.positions.push_back(n * radius);
            out.normals.push_back(n.normalized());
            out.uvs.push_back({u, v});
        }
    }
    int stride = slices + 1;
    for (int i = 0; i < stacks; ++i) {
        for (int j = 0; j < slices; ++j) {
            uint32_t a = i * stride + j;
            uint32_t b = a + stride;
            out.indices.push_back(a);
            out.indices.push_back(b);
            out.indices.push_back(a + 1);
            out.indices.push_back(a + 1);
            out.indices.push_back(b);
            out.indices.push_back(b + 1);
        }
    }
    out.gpuDirty = true;
}
