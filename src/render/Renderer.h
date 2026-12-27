#pragma once
#include "GaussianPainter.h"
#include "MeshPainter.h"
#include "ShadowMap.h"
#include "GlobalIllumination.h"

class Renderer {
    Scene campus;
    MeshPainter mesh;
    GaussianPainter splats;
    ShadowMap shadow;
    GlobalIllumination gi;
    glm::vec3 lastCampusLight{0};
    GLuint target=0, multisampleColor=0, resolved=0, color=0, depth=0, screen=0, output=0;
    int width=0,height=0;
    GLint worldLoc, eyeLoc, sunLoc, powerLoc, studioLoc,promptLoc;
    GLint floorLoc,floorMatrixLoc,floorShadowLoc,floorLayerLoc;
    GLint componentLoc,giLoc,skyLoc,twilightLoc,shadowLiftLoc;
    void resize(int w,int h);
public:
    Renderer()=default;
    Renderer(const Renderer&)=delete;
    Renderer& operator=(const Renderer&)=delete;
    ~Renderer();
    void init(Scene scene,const ResourceManager& assets);
    const Scene& layout() const { return campus; }
    bool hasGI() const { return gi.enabled(campus.initial); }
    void display(const Frame& frame,const RenderSettings& settings);
};
