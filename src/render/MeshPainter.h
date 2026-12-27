#pragma once
#include "scene/Scene.h"
#include <array>

class MeshPainter {
    const GpuAssets* gpu=nullptr;
    GLuint vao=0,program=0;
    GLuint instanceBuffer=0;
    GLint tuftLoc=-1,timeLoc=-1;
    std::vector<glm::vec4> visibleGrass;
    GLint vpLoc=-1,modelLoc=-1,normalLoc=-1,signLoc=-1;
    GLint colorLoc=-1,factorsLoc=-1,maskLoc=-1;
    GLint heightLoc=-1,viewLoc=-1,cutoffLoc=-1;
    GLint shadowCutoff=-1,shadowRed=-1;
    LightingLocations lighting;
public:
    void init(const GpuAssets& assets);
    void renderPass(const Scene& scene,const Frame& frame,const Lighting& light,const RenderSettings& settings);
    void drawDepth(const Scene& scene,GLint clipLocation,const glm::mat4& lightClip,bool playerOnly) const;
    void cleanData();
};
