#include "MeshPainter.h"

namespace {
// 用齐次裁剪平面测试部件 AABB，无需对每个顶点做视锥判断。
bool outside(const glm::mat4& clip,const GpuAssets::Part& part) {
    const auto rows=glm::transpose(clip);
    for(int axis=0;axis<3;++axis) for(float side:{-1.f,1.f}) {
        const auto p=rows[3]+side*rows[axis];
        if(glm::dot(glm::vec3(p),part.center)+p.w+
           glm::dot(glm::abs(glm::vec3(p)),part.extent)<-.002f) return true;
    }
    return false;
}
}

void MeshPainter::init(const GpuAssets& assets) {
    gpu=&assets;
    vao=assets.meshVAO;
    program=assets.meshProgram;
    lighting.locate(program);
    vpLoc=glGetUniformLocation(program,"viewProjection");
    modelLoc=glGetUniformLocation(program,"model");
    normalLoc=glGetUniformLocation(program,"normalMatrix");
    signLoc=glGetUniformLocation(program,"handedness");
    colorLoc=glGetUniformLocation(program,"colorFactor");
    factorsLoc=glGetUniformLocation(program,"factors");
    maskLoc=glGetUniformLocation(program,"mapMask");
    heightLoc=glGetUniformLocation(program,"heightTexels");
    cutoffLoc=glGetUniformLocation(program,"alphaCutoff");
    shadowCutoff=glGetUniformLocation(assets.shadowProgram,"alphaCutoff");
    shadowRed=glGetUniformLocation(assets.shadowProgram,"maskInRed");
    glUseProgram(assets.shadowProgram);
    glUniform1i(glGetUniformLocation(assets.shadowProgram,"opacityMap"),13);
    viewLoc=glGetUniformLocation(program,"meshView");
    tuftLoc=glGetUniformLocation(program,"isTuft");
    timeLoc=glGetUniformLocation(program,"windTime");
    glActiveTexture(GL_TEXTURE0);
    glUseProgram(program);
    const char* names[]={"baseColorMap","normalMap","metallicRoughnessMap","aoMap",
                         "roughnessMap","metallicMap","heightMap","edgeMap","opacityMap"};
    for(int i=0;i<9;++i) glUniform1i(glGetUniformLocation(program,names[i]),5+i);
    glUseProgram(0);

    glGenBuffers(1,&instanceBuffer);
}

void MeshPainter::drawDepth(const Scene& scene,GLint clipLocation,const glm::mat4& lightClip,bool playerOnly) const {
    glBindVertexArray(vao);
    glActiveTexture(GL_TEXTURE13);
    int bound=-1;
    for(int i=0;i<int(scene.nodes.size());++i) {
        if(scene.player.contains(i)!=playerOnly) continue;
        const auto& node=scene.nodes[i];
        if(node.parts.empty()) continue;
        const auto clip=lightClip*node.world;
        glUniformMatrix4fv(clipLocation,1,GL_FALSE,glm::value_ptr(clip));
        for(int id:node.parts) {
            if(id==scene.tuftPart) continue; // 动态草叶只接收静态阴影
            const auto& p=gpu->parts.at(id);
            if(outside(clip,p)) continue;
            if(bound!=p.material) {
                bound=p.material;
                const auto& m=gpu->materials.at(bound);
                glUniform1f(shadowCutoff,m.alphaCutoff);
                if(m.alphaCutoff>0) {
                    glUniform1i(shadowRed,m.maps[8]!=0);
                    glBindTexture(GL_TEXTURE_2D,m.maps[8] ? m.maps[8] : m.maps[0]);
                }
            }
            glDrawArrays(GL_TRIANGLES,p.first,p.count);
        }
    }
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(0);
}

void MeshPainter::renderPass(const Scene& scene,const Frame& frame,const Lighting& light,const RenderSettings& settings) {
    const auto view=settings.meshView;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glDisable(GL_BLEND);
    glUseProgram(program);
    lighting.bind(frame,light);
    glUniform1i(viewLoc,int(view));
    glUniform1i(tuftLoc,0);
    glUniform1f(timeLoc,settings.windTime);
    const glm::mat4 vp=frame.projection*frame.view;
    glUniformMatrix4fv(vpLoc,1,GL_FALSE,glm::value_ptr(vp));
    glBindVertexArray(vao);
    int current=-1;
    for(int i=0;i<int(scene.nodes.size());++i) {
        if(scene.player.contains(i) && !settings.player.visible) continue;
        const auto& node=scene.nodes[i];
        if(node.parts.empty()) continue;
        const auto localClip=vp*node.world;
        const glm::mat3 linear(node.world);
        const auto normal=glm::transpose(glm::inverse(linear));
        const bool flipped=glm::determinant(linear)<0;
        glFrontFace(flipped ? GL_CW : GL_CCW);
        glUniform1f(signLoc,flipped ? -1.f : 1.f);
        glUniformMatrix4fv(modelLoc,1,GL_FALSE,glm::value_ptr(node.world));
        glUniformMatrix3fv(normalLoc,1,GL_FALSE,glm::value_ptr(normal));
        for(int id:node.parts) {
            const auto& p=gpu->parts.at(id);
            const bool tuft=id==scene.tuftPart;
            if(tuft ? !settings.grassBlades : outside(localClip,p)) continue;
            if(p.material!=current) {
                current=p.material;
                const auto& m=gpu->materials.at(current);
                if(m.doubleSided) glDisable(GL_CULL_FACE);
                else glEnable(GL_CULL_FACE);
                glUniform3fv(colorLoc,1,glm::value_ptr(m.color));
                int mask=m.mask;
                auto factors=m.factors;
                if(view==MeshView::Flat || view==MeshView::NoNormal) mask&=~2;
                if(view==MeshView::Flat || view==MeshView::NoAO) mask&=~8;
                if((view==MeshView::Flat || view==MeshView::ConstantRoughness) && (mask&16)) {
                    mask&=~16;
                    factors.x=.83f; // Carpet 的平均粗糙度，保留相同光泽基准
                }
                glUniform4fv(factorsLoc,1,glm::value_ptr(factors));
                glUniform1i(maskLoc,mask);
                glUniform1f(heightLoc,m.heightTexels);
                glUniform1f(cutoffLoc,m.alphaCutoff);
                for(int i=0;i<9;++i) if(m.maps[i]) {
                    glActiveTexture(GL_TEXTURE5+i);
                    glBindTexture(GL_TEXTURE_2D,m.maps[i]);
                }
            }
            if(!tuft) {
                glDrawArrays(GL_TRIANGLES,p.first,p.count);
                continue;
            }
            // 带余量的视锥裁剪。最后一米渐缩，最远 15 米只保留 PBR 底图。
            visibleGrass.clear();
            const auto clip=vp*node.world;
            const auto eye=glm::vec3(glm::inverse(node.world)*glm::vec4(frame.eye,1));
            for(const auto& g:scene.grass) {
                auto a=g.placement;
                glm::vec3 pos(a.x,0,a.y);
                const auto c=clip*glm::vec4(pos,1);
                if(c.w<-.2f || std::abs(c.x)>c.w+.6f || std::abs(c.y)>c.w+.8f) continue;
                float dist=glm::distance(eye,pos);
                if(dist>=g.endDistance) continue;
                a.w*=glm::smoothstep(0.f,1.f,g.endDistance-dist);
                visibleGrass.push_back(a);
            }
            if(visibleGrass.empty()) continue;
            glBindBuffer(GL_ARRAY_BUFFER,instanceBuffer);
            glBufferData(GL_ARRAY_BUFFER,visibleGrass.size()*sizeof(glm::vec4),visibleGrass.data(),GL_STREAM_DRAW);
            glVertexAttribPointer(7,4,GL_FLOAT,GL_FALSE,sizeof(glm::vec4),nullptr);
            glVertexAttribDivisor(7,1);
            glEnableVertexAttribArray(7);
            glUniform1i(tuftLoc,1);
            glDrawArraysInstanced(GL_TRIANGLES,p.first,p.count,GLsizei(visibleGrass.size()));
            glUniform1i(tuftLoc,0);
            glDisableVertexAttribArray(7);
        }
    }
    glFrontFace(GL_CCW);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(0);
    glUseProgram(0);
}
void MeshPainter::cleanData() {
    glDeleteBuffers(1,&instanceBuffer);
}
