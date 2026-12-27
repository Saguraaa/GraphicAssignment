#pragma once
#include "render/Angel.h"

enum class CloudKind { SH3, PBR };
enum class DisplayMode { SH3=1, PBR, Normal, BaseColor, Roughness };

struct GaussianCloud {
    CloudKind kind{};
    std::vector<glm::vec3> centers;  // 原始训练坐标，用于排序
    // 共同前三项为 (xyz,alpha)、(sigma,0)、(qw,qx,qy,qz)，均已解码。
    // SH3 追加 16 个 (RGB,0)，PBR 追加 (normal,0) 和 (linear RGB,roughness)。
    std::vector<glm::vec4> texels;
    static GaussianCloud load(const fs::path& path);
    void discardInvisible();
};

struct ShadowProxy {
    std::vector<float> xyz;
    std::vector<GLuint> indices;
};

// 同一个资产的两种外观共用配准，节点的 TRS 不写回点云。
struct GaussianModel {
    std::string name;
    size_t index=0;
    glm::mat4 localFromPly{1};
    GaussianCloud pbr,sh3;
    void refineMecha();
    ShadowProxy proxy;
    glm::vec3 lower{0},upper{0}; // 局部包围盒，含高斯的 3σ 范围
};
