#pragma once
#include "render/Angel.h"

struct MeshVertex {
    glm::vec3 position, normal, color;
    float roughness, metallic;
    float finish=0;
    glm::vec2 uv{0};
    glm::vec4 tangent{0};
};

struct TriMesh {
    std::vector<MeshVertex> vertices;
    bool hasUV=false;
};
