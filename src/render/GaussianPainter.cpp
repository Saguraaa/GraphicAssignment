#include "GaussianPainter.h"
#include "ShadowMap.h"
#include <algorithm>
#include <limits>

namespace {
constexpr int sunSize=2048;

void createLayers(GLuint& texture,int count,bool depth) {
    glGenTextures(1,&texture);
    glBindTexture(GL_TEXTURE_2D_ARRAY,texture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY,0,depth ? GL_DEPTH_COMPONENT24 : GL_R16F,sunSize,sunSize,count,0,
                 depth ? GL_DEPTH_COMPONENT : GL_RED,GL_FLOAT,nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_BORDER);
    const float white[]={1,1,1,1};
    glTexParameterfv(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_BORDER_COLOR,white);
    if(depth) {
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_COMPARE_MODE,GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_COMPARE_FUNC,GL_LEQUAL);
    }
    glBindTexture(GL_TEXTURE_2D_ARRAY,0);
}

// 只在八个角同时位于某个裁剪平面外侧时剔除，不裁掉可见高斯。
bool inView(const glm::mat4& clip,const GaussianModel& asset) {
    const glm::vec3 half=(asset.upper-asset.lower)*.5f;
    const auto center=clip*glm::vec4(asset.lower+half,1);
    for(int axis=0;axis<3;++axis) for(float sign:{-1.f,1.f}) {
        float distance=center.w+sign*center[axis];
        for(int i=0;i<3;++i) distance+=std::abs(clip[i].w+sign*clip[i][axis])*half[i];
        if(distance<0) return false;
    }
    return true;
}
} // namespace

void GaussianPainter::init(const GpuAssets& assets,const Scene& scene) {
    if(scene.gaussianNodes.empty()) return;
    program=assets.gaussianProgram;
    shadowProgram=assets.shadowProgram;
    lighting.locate(program);
    modelLoc=glGetUniformLocation(program,"model");
    viewLoc=glGetUniformLocation(program,"view");
    projectionLoc=glGetUniformLocation(program,"projection");
    viewportLoc=glGetUniformLocation(program,"viewport");
    normalLoc=glGetUniformLocation(program,"normalMatrix");
    eyePlyLoc=glGetUniformLocation(program,"eyePly");
    modeLoc=glGetUniformLocation(program,"mode");
    sunPassLoc=glGetUniformLocation(program,"sunPass");
    projectionSunLoc=glGetUniformLocation(program,"sunProjection");
    proxyClipLoc=glGetUniformLocation(shadowProgram,"lightClipFromLocal");
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program,"dataTex"),0);
    glUseProgram(0);
    instances.resize(scene.gaussianNodes.size());
    for(size_t i=0;i<instances.size();++i) {
        auto& item=instances[i];
        item.node=scene.gaussianNodes[i];
        item.asset=scene.nodes.at(item.node).gaussian;
        item.gpu=&assets.gaussians.at(item.asset->index);
        glGenVertexArrays(1,&item.vao);
        glBindVertexArray(item.vao);
        glGenBuffers(1,&item.ids);
        glBindBuffer(GL_ARRAY_BUFFER,item.ids);
        glEnableVertexAttribArray(0);
        glVertexAttribIPointer(0,1,GL_UNSIGNED_INT,sizeof(GLuint),nullptr);
        glVertexAttribDivisor(0,1);
    }
    glBindVertexArray(0);
    glGenVertexArrays(1,&sunVAO);
    glGenFramebuffers(1,&sunFBO);
    const int layers=std::min(int(instances.size()),GaussianShadows::capacity);
    createLayers(transmittance,layers,false);
    createLayers(proxyDepth,layers,true);
}

void GaussianPainter::project(Instance& item,int layer,const glm::mat4& worldToSun,DisplayMode mode) {
    if(item.projected==item.texture && item.projectedModel==item.model && item.projectedSun==worldToSun)
        return;
    item.projected=item.texture;
    item.projectedModel=item.model;
    item.projectedSun=worldToSun;
    for(GLenum unit:{GL_TEXTURE2,GL_TEXTURE3}) {
        glActiveTexture(unit);
        glBindTexture(GL_TEXTURE_2D_ARRAY,0);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER,sunFBO);
    glFramebufferTextureLayer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,transmittance,0,layer);
    glFramebufferTextureLayer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,proxyDepth,0,layer);
    if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Invalid Gaussian shadow framebuffer");
    glViewport(0,0,sunSize,sunSize);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glClearColor(1,1,1,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    if(item.gpu->indexCount) {
        const auto clip=worldToSun*item.world; // SPX1 已经是模型局部坐标
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.f,2.f);
        glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
        glUseProgram(shadowProgram);
        glUniformMatrix4fv(proxyClipLoc,1,GL_FALSE,glm::value_ptr(clip));
        glBindVertexArray(item.gpu->proxyVAO);
        glDrawElements(GL_TRIANGLES,item.gpu->indexCount,GL_UNSIGNED_INT,nullptr);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
    // 对光线上的高斯累乘 (1-alpha)，无需按光源重新排序。
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ZERO,GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(program);
    glBindTexture(GL_TEXTURE_BUFFER,item.texture);
    glUniform1i(sunPassLoc,1);
    glUniform1i(modeLoc,int(mode));
    glUniform2f(viewportLoc,sunSize,sunSize);
    glUniformMatrix4fv(modelLoc,1,GL_FALSE,glm::value_ptr(item.model));
    glUniformMatrix4fv(projectionSunLoc,1,GL_FALSE,glm::value_ptr(worldToSun));
    glBindVertexArray(sunVAO);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,GLsizei(item.cloud->centers.size()));
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glUseProgram(0);
}

void GaussianPainter::prepare(const Scene& scene,const RenderSettings& settings,const Frame& frame,Lighting& light) {
    visible.clear();
    auto& shadows=light.splats;
    shadows.depth=proxyDepth;
    shadows.transmission=transmittance;
    if(settings.shadows && settings.sun.intensity>0)
        shadows.count=std::min(int(instances.size()),GaussianShadows::capacity);
    const auto vp=frame.projection*frame.view;
    const bool sh=settings.mode==DisplayMode::SH3;
    const int target=settings.inspected>=0 ? settings.inspected : scene.sculpture;
    for(int i=0;i<int(instances.size());++i) {
        auto& item=instances[i];
        if(settings.studio && item.node!=target) continue;
        if(settings.studio) shadows.isolated=i;
        const auto& node=scene.nodes[item.node];
        const auto& asset=*item.asset;
        item.world=settings.inspectionTransform*node.world;
        item.model=item.world*asset.localFromPly;
        item.cloud=sh ? &asset.sh3 : &asset.pbr;
        item.texture=sh ? item.gpu->sh3.texture : item.gpu->pbr.texture;
        const auto localCenter=node.inspectionRadius>0 ? node.actionCenter : (asset.lower+asset.upper)*.5f;
        const auto center=glm::vec3(item.world*glm::vec4(localCenter,1));
        // 即使物体在视锥外，其投影仍然可能落在屏幕内。
        if(i<shadows.count) {
            float radius=node.inspectionRadius;
            if(radius<=0) radius=glm::length(asset.upper-asset.lower)*.5f;
            shadows.matrices[i]=ShadowMap::sunMatrix(light.sun.direction(),center,1.35f*node.worldRadius(radius));
            shadows.receivers[i]={item.world[3].y,item.gpu->indexCount ? 1.f : 0.f};
            project(item,i,shadows.matrices[i],settings.mode);
        }
        if(!inView(vp*item.world,asset)) continue;
        item.depth=(frame.view*glm::vec4(center,1)).z;
        visible.push_back(i);
    }
    std::sort(visible.begin(),visible.end(),[this](size_t a,size_t b) {
        return instances[a].depth<instances[b].depth;
    });
}

float GaussianPainter::floorHeight(int index) const {
    const auto& item=instances.at(index);
    const auto& m=item.model;
    const glm::vec3 up(m[0].y,m[1].y,m[2].y);
    // 配准约定局部 Y=0 是接触面。只在估算检视台高度时将底座下的离群点投到该面，
    // 再取旋转后的最低高度。真实中心、颜色、排序和阴影透射率均保持不变。
    const auto& local=item.asset->localFromPly;
    const glm::vec3 localUp(local[0].y,local[1].y,local[2].y);
    float y=std::numeric_limits<float>::max();
    for(const auto& p:item.cloud->centers) {
        const float below=std::min(0.f,glm::dot(localUp,p)+local[3].y);
        y=std::min(y,glm::dot(up,p)-below*item.world[1].y);
    }
    return y+m[3].y;
}

void GaussianPainter::renderPass(const Frame& frame,const Lighting& light,DisplayMode mode) {
    if(visible.empty()) return;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(program);
    lighting.bind(frame,light);
    glUniform1i(sunPassLoc,0);
    glUniformMatrix4fv(viewLoc,1,GL_FALSE,glm::value_ptr(frame.view));
    glUniformMatrix4fv(projectionLoc,1,GL_FALSE,glm::value_ptr(frame.projection));
    glUniform2f(viewportLoc,float(frame.width),float(frame.height));
    glUniform1i(modeLoc,int(mode));
    for(auto index:visible) {
        auto& item=instances[index];
        const auto& model=item.model;
        const auto mv=frame.view*model;
        const glm::vec3 axis(mv[0].z,mv[1].z,mv[2].z);
        if(item.sorted!=item.texture || item.sortedAxis!=axis) {
            const auto& order=sorter.sort(item.cloud->centers,axis);
            glBindBuffer(GL_ARRAY_BUFFER,item.ids);
            glBufferData(GL_ARRAY_BUFFER,order.size()*sizeof(GLuint),order.data(),GL_STREAM_DRAW);
            item.sorted=item.texture;
            item.sortedAxis=axis;
        }
        glBindTexture(GL_TEXTURE_BUFFER,item.texture);
        const auto inverseModel=glm::inverse(model);
        const auto normalMatrix=glm::transpose(glm::mat3(inverseModel));
        const glm::vec3 eyePly(inverseModel*glm::vec4(frame.eye,1));
        glUniform3fv(eyePlyLoc,1,glm::value_ptr(eyePly));
        glUniformMatrix3fv(normalLoc,1,GL_FALSE,glm::value_ptr(normalMatrix));
        glUniformMatrix4fv(modelLoc,1,GL_FALSE,glm::value_ptr(model));
        glBindVertexArray(item.vao);
        if(light.transport) glDrawArraysInstanced(GL_TRIANGLE_FAN,0,6,GLsizei(item.cloud->centers.size()));
        else glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,GLsizei(item.cloud->centers.size()));
    }
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glUseProgram(0);
}

void GaussianPainter::cleanData() {
    glDeleteFramebuffers(1,&sunFBO);
    glDeleteTextures(1,&transmittance);
    glDeleteTextures(1,&proxyDepth);
    glDeleteVertexArrays(1,&sunVAO);
    for(const auto& item:instances) {
        glDeleteVertexArrays(1,&item.vao);
        glDeleteBuffers(1,&item.ids);
    }
}
