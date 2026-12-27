#include "ShadowMap.h"
#include "MeshPainter.h"
#include <cmath>

namespace {
// 静态阴影覆盖校园。角色单独使用以自身为中心的小范围深度图。
constexpr int mapSize=4096;
constexpr float radius=54.0f;
constexpr int playerSize=1024;
}

static bool createDepthTarget(GLuint& fbo, GLuint& depth, GLsizei size);

void ShadowMap::init(const GpuAssets& assets) {
    program=assets.shadowProgram;
    clipLocation=glGetUniformLocation(program,"lightClipFromLocal");
    if(clipLocation<0 || !createDepthTarget(fbo,depth,mapSize) ||
       !createDepthTarget(playerFbo,playerDepth,playerSize)) {
        cleanData();
        throw std::runtime_error("Shadow render target or shader is incomplete");
    }
}

static bool createDepthTarget(GLuint& fbo, GLuint& depth, GLsizei size) {
    glGenTextures(1, &depth);
    glBindTexture(GL_TEXTURE_2D, depth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0,
                 GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float border[] = {1, 1, 1, 1};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return status == GL_FRAMEBUFFER_COMPLETE;
}

glm::mat4 ShadowMap::sunMatrix(glm::vec3 toSun,glm::vec3 center,float range) {
    const glm::vec3 sun = glm::normalize(toSun);
    // 接近正午时视线与世界上方向可能平行，此时选取另一条正交参考轴。
    const glm::vec3 up = std::abs(sun.y) > 0.99f ? glm::vec3(0,0,-1) : glm::vec3(0,1,0);
    const auto view = glm::lookAt(center + sun * 85.0f, center, up);
    return glm::ortho(-range,range,-range,range,.1f,160.1f)*view;
}

void ShadowMap::renderCampus(glm::vec3 toSun,const Scene& scene,const MeshPainter& mesh) {
    lightClipFromWorld=sunMatrix(toSun,glm::vec3(0),radius);
    draw(fbo,mapSize,lightClipFromWorld,scene,mesh);
}

void ShadowMap::renderPlayer(glm::vec3 toSun,glm::vec3 origin,const Scene& scene,const MeshPainter& mesh) {
    playerClipFromWorld=sunMatrix(toSun,origin+glm::vec3(0,.93f,0),1.45f);
    draw(playerFbo,playerSize,playerClipFromWorld,scene,mesh);
}

void ShadowMap::draw(GLuint target,int size,const glm::mat4& clip,
                     const Scene& scene,const MeshPainter& mesh) {
    GLint previousFramebuffer, viewport[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previousFramebuffer);
    glGetIntegerv(GL_VIEWPORT, viewport);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    if (scissor) glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target);
    glViewport(0, 0, size, size);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    // 沿深度方向略微推远投影面，减少接收面与自身深度比较产生的斑纹。
    glPolygonOffset(target==fbo ? 2.5f : 1.f, 2.f);
    glClearDepth(1.0);
    glClear(GL_DEPTH_BUFFER_BIT);
    glUseProgram(program);
    mesh.drawDepth(scene,clipLocation,clip,target==playerFbo);
    glUseProgram(0);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, previousFramebuffer);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    if (scissor) glEnable(GL_SCISSOR_TEST);
}

void ShadowMap::cleanData() {
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &depth);
    glDeleteFramebuffers(1, &playerFbo);
    glDeleteTextures(1, &playerDepth);
    fbo = depth = program = 0;
    playerFbo = playerDepth = 0;
    clipLocation = -1;
}
