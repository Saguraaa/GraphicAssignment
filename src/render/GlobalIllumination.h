#pragma once
#include "scene/Scene.h"

// Hybrid GI keeps mesh and Gaussian attributes in separate layers through
// lighting. Only radiance (never unassociated depths) is alpha-composited.
class GlobalIllumination {
    const TransportAssets* assets=nullptr;
    RayScene rays;
    GLuint raster=0,resolved=0,meshDepth=0;
    GLuint depthPyramid=0,lightGrid=0;
    glm::ivec2 padded{0};
    std::array<GLuint,4> samples{},layers{};
    GLuint probes[2]{},cache[2]{},glossy=0,history[2]{};
    int width=0,height=0,tile=12,phase=0,current=0,previousStride=2,previousSpacing=12;
    bool valid=false;
    RenderSettings previous;
    glm::mat4 previousVP{1};
    glm::vec3 previousEye{0};
    glm::vec4 floor{0};
    glm::ivec2 grid{0};
    void resize(int w,int h,GLuint depth);
public:
    GlobalIllumination()=default;
    ~GlobalIllumination();
    GlobalIllumination(const GlobalIllumination&)=delete;
    GlobalIllumination& operator=(const GlobalIllumination&)=delete;
    void init(const GpuAssets& gpu);
    bool enabled(const RenderSettings& settings) const;
    void invalidate() { valid=false; }
    GLuint attributes() const { return layers[1]; }
    void begin(const Frame& frame,GLuint depth);
    void nextLayer();
    void solve(const Scene& scene,const Frame& frame,const RenderSettings& settings,
               const Lighting& light,glm::vec4 studioFloor,const glm::mat4& studioSun,GLuint result);
};
