#pragma once
#include "render/Angel.h"
#include <array>
#include "render/RayScene.h"
#include <memory>

// 由 ResourceManager 在当前 GL 上下文中创建和销毁。绘制阶段只借用。
struct GpuAssets {
    struct Part {
        GLint first; GLsizei count; int material;
        glm::vec3 center{},extent{}; // 局部包围盒，剔除完全在视锥外的实例
    };
    struct Material {
        glm::vec3 color{1};
        glm::vec4 factors{1}; // roughness, metallic, normal scale, occlusion strength
        std::array<GLuint,9> maps{};
        float alphaCutoff=0;
        float heightTexels=0;
        int mask=0;
        bool doubleSided=false;
    };
    struct Cloud {
        GLuint texture=0,buffer=0;
    };
    struct Gaussian {
        Cloud sh3,pbr;
        GLuint proxyVAO=0,positions=0,elements=0;
        GLsizei indexCount=0;
    };
    std::vector<Part> parts;
    std::vector<Material> materials;
    std::vector<GLuint> textures;
    std::vector<Gaussian> gaussians;
    GLuint meshVAO=0,meshVBO=0;
    GLuint meshProgram=0,gaussianProgram=0,shadowProgram=0,outputProgram=0;
    GLuint menuProgram=0,menuAtlas=0;

    std::unique_ptr<TransportAssets> transport;

    GpuAssets()=default;
    GpuAssets(const GpuAssets&)=delete;
    GpuAssets& operator=(const GpuAssets&)=delete;
    ~GpuAssets();
};
