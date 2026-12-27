#pragma once
#include "scene/Scene.h"
#include "GaussianOrder.h"

// 每个实例仅持有排序缓存、光照投影状态和节点编号，PLY 缓冲区归 ResourceManager。
class GaussianPainter {
    struct Instance {
        int node=-1;
        const GaussianModel* asset=nullptr;
        const GpuAssets::Gaussian* gpu=nullptr;
        GLuint vao=0,ids=0;
        GLuint sorted=0,projected=0;
        glm::vec3 sortedAxis{0};
        glm::mat4 projectedModel{0},projectedSun{0};
        glm::mat4 world{1},model{1};
        const GaussianCloud* cloud=nullptr;
        GLuint texture=0;
        float depth=0;
    };
    std::vector<Instance> instances;
    std::vector<size_t> visible;
    GaussianOrder sorter;
    GLuint program=0,shadowProgram=0,sunVAO=0,sunFBO=0,transmittance=0,proxyDepth=0;
    GLint sunPassLoc,projectionSunLoc,proxyClipLoc;
    GLint modelLoc,viewLoc,projectionLoc,viewportLoc,eyePlyLoc,normalLoc,modeLoc;
    LightingLocations lighting;
    void project(Instance& instance,int layer,const glm::mat4& worldToSun,DisplayMode mode);
public:
    void init(const GpuAssets& assets,const Scene& scene);
    void prepare(const Scene& scene,const RenderSettings& settings,const Frame& frame,Lighting& light);
    void renderPass(const Frame& frame,const Lighting& light,DisplayMode mode);
    float floorHeight(int index) const;
    void cleanData();
};
