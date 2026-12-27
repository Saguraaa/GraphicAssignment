#pragma once
#include "assets/GpuAssets.h"
class MeshPainter;
struct Scene;

class ShadowMap {
public:
    ShadowMap() = default;
    ShadowMap(const ShadowMap&) = delete;
    ShadowMap& operator=(const ShadowMap&) = delete;

    void init(const GpuAssets& assets);
    void renderCampus(glm::vec3 toSun,const Scene& scene,const MeshPainter& mesh);
    void renderPlayer(glm::vec3 toSun,glm::vec3 origin,const Scene& scene,const MeshPainter& mesh);
    static glm::mat4 sunMatrix(glm::vec3 toSun,glm::vec3 center,float radius);
    GLuint texture() const { return depth; }
    const glm::mat4& matrix() const { return lightClipFromWorld; }
    GLuint playerTexture() const { return playerDepth; }
    const glm::mat4& playerMatrix() const { return playerClipFromWorld; }
    void cleanData();

private:
    GLuint fbo=0,depth=0,program=0;
    GLuint playerFbo=0,playerDepth=0;
    GLint clipLocation=-1;
    glm::mat4 lightClipFromWorld{1.0f};
    glm::mat4 playerClipFromWorld{1.0f};
    void draw(GLuint target,int size,const glm::mat4& clip,const Scene& scene,const MeshPainter& mesh);
};
