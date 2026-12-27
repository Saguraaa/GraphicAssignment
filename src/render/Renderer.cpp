#include "Renderer.h"

void Renderer::init(Scene scene,const ResourceManager& assets) {
    glDisable(GL_DITHER);
    campus=std::move(scene);
    const auto& gpu=assets.gpu();
    mesh.init(gpu);
    splats.init(gpu,campus);
    shadow.init(gpu);
    gi.init(gpu);
    output=gpu.outputProgram;
    glUseProgram(output);
    glUniform1i(glGetUniformLocation(output,"sceneColor"),0);
    worldLoc=glGetUniformLocation(output,"worldFromClip");
    eyeLoc=glGetUniformLocation(output,"eye");
    sunLoc=glGetUniformLocation(output,"toSun");
    powerLoc=glGetUniformLocation(output,"sunPower");
    promptLoc=glGetUniformLocation(output,"prompt");
    studioLoc=glGetUniformLocation(output,"studio");
    floorLoc=glGetUniformLocation(output,"studioFloor");
    floorMatrixLoc=glGetUniformLocation(output,"studioSun");
    floorLayerLoc=glGetUniformLocation(output,"studioLayer");
    floorShadowLoc=glGetUniformLocation(output,"floorShadow");
    componentLoc=glGetUniformLocation(output,"componentOnly");
    giLoc=glGetUniformLocation(output,"withGI");
    skyLoc=glGetUniformLocation(output,"skyPower");
    twilightLoc=glGetUniformLocation(output,"twilight");
    shadowLiftLoc=glGetUniformLocation(output,"shadowLift");
    glUniform1i(glGetUniformLocation(output,"studioTransmission"),3);
    glUniform1i(glGetUniformLocation(output,"attributes"),4);
    glUseProgram(0);
    glGenVertexArrays(1,&screen);
    glGenFramebuffers(1,&target);
    glGenFramebuffers(1,&resolved);
    glGenRenderbuffers(1,&multisampleColor);
    glGenTextures(1,&color);
    glGenRenderbuffers(1,&depth);
    if(glGetError()!=GL_NO_ERROR) throw std::runtime_error("OpenGL initialization failed");
}

void Renderer::resize(int w,int h) {
    if(width==w && height==h) return;
    glBindFramebuffer(GL_FRAMEBUFFER,resolved);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,color);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,w,h,0,GL_RGBA,GL_FLOAT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
    if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Invalid resolve framebuffer");
    glBindFramebuffer(GL_FRAMEBUFFER,target);
    glBindRenderbuffer(GL_RENDERBUFFER,multisampleColor);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER,4,GL_RGBA16F,w,h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,multisampleColor);
    glBindRenderbuffer(GL_RENDERBUFFER,depth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER,4,GL_DEPTH_COMPONENT24,w,h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
    if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Invalid scene framebuffer");
    width=w;
    height=h;
}

void Renderer::display(const Frame& frame,const RenderSettings& scene) {
    const auto dir=scene.sun.direction();
    const bool player=scene.player.present && !scene.studio;
    const bool inspect=scene.studio && scene.inspected>=0;
    // 世界太阳与观察者相互独立。静态建筑仅在光向变化时重画，人物使用独立小图。
    const bool sunShadow=scene.shadows && scene.sun.intensity>0.f;
    if(sunShadow && !scene.studio && dir!=lastCampusLight) {
        shadow.renderCampus(dir,campus,mesh);
        lastCampusLight=dir;
    }
    if(player) {
        campus.player.pose(campus,scene.player);
        if(sunShadow) shadow.renderPlayer(dir,scene.player.origin,campus,mesh);
    }
    Lighting light{scene.sun,shadow.matrix(),shadow.playerMatrix(),shadow.texture(),shadow.playerTexture(),
                   sunShadow && !scene.studio,sunShadow && player,scene.gaussianShadow,{}};
    splats.prepare(campus,scene,frame,light);
    light.transport=gi.enabled(scene);
    light.lampPower=scene.gi.lampPower;
    light.skyPower=scene.gi.environment;
    light.splatMaterial=scene.gi.splatMaterial;

    glm::vec4 floor(0);
    glm::mat4 floorMatrix(1);
    const int layer=light.splats.isolated;
    if(inspect && layer>=0) {
        const auto& node=campus.nodes.at(scene.inspected);
        floor=glm::vec4(glm::vec3(node.world*glm::vec4(node.actionCenter,1)),node.worldRadius(node.inspectionRadius));
        if(layer<light.splats.count) floorMatrix=light.splats.matrices[layer];
        floor.y=splats.floorHeight(layer)-floor.w*.004f;
    }
    glBindFramebuffer(GL_FRAMEBUFFER,target);
    resize(frame.width,frame.height);
    glViewport(0,0,width,height);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glDepthMask(GL_TRUE);
    if(light.transport) gi.begin(frame,depth);
    else {
        gi.invalidate();
        glClearColor(0,0,0,0);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    }
    if(!scene.studio) mesh.renderPass(campus,frame,light,scene);
    if(light.transport) gi.nextLayer();
    splats.renderPass(frame,light,scene.mode);

    if(light.transport) gi.solve(campus,frame,scene,light,floor,floorMatrix,color);
    else {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,resolved);
        glBlitFramebuffer(0,0,width,height,0,0,width,height,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glUseProgram(output);
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D_ARRAY,light.transport ? gi.attributes() : 0);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D_ARRAY,light.splats.transmission);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,color);
    glm::mat4 inv=glm::inverse(frame.projection*frame.view);
    glUniformMatrix4fv(worldLoc,1,GL_FALSE,glm::value_ptr(inv));
    glUniform3fv(eyeLoc,1,glm::value_ptr(frame.eye));
    glUniform3fv(sunLoc,1,glm::value_ptr(dir));
    glUniform1f(powerLoc,scene.sun.intensity);
    glUniform1i(studioLoc,scene.studio);
    glUniform1i(componentLoc,light.transport && int(scene.gi.view)>=int(GIView::Diffuse));
    glUniform1i(giLoc,light.transport);
    glUniform1f(skyLoc,scene.gi.environment);
    glUniform1f(twilightLoc,scene.sun.twilight);
    glUniform1f(shadowLiftLoc,scene.shadowLift);
    glUniform4fv(floorLoc,1,glm::value_ptr(floor));
    glUniformMatrix4fv(floorMatrixLoc,1,GL_FALSE,glm::value_ptr(floorMatrix));
    glUniform1i(floorLayerLoc,layer);
    glUniform1i(floorShadowLoc,inspect && layer>=0 && layer<light.splats.count && scene.gaussianShadow);
    glUniform1i(promptLoc,scene.prompt);
    glBindVertexArray(screen);
    glDrawArrays(GL_TRIANGLES,0,3);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D_ARRAY,0);
    glActiveTexture(GL_TEXTURE0);
    glUseProgram(0);
}

Renderer::~Renderer() {
    splats.cleanData();
    mesh.cleanData();
    shadow.cleanData();
    glDeleteVertexArrays(1,&screen);
    glDeleteFramebuffers(1,&target);
    glDeleteFramebuffers(1,&resolved);
    glDeleteRenderbuffers(1,&multisampleColor);
    glDeleteRenderbuffers(1,&depth);
    glDeleteTextures(1,&color);
}
