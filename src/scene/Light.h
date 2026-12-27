#pragma once
#include "Camera.h"
#include <array>
#include <cmath>

struct DirectionalLight {
    float azimuth = -52.f, elevation = 43.f, intensity = 4.f, twilight=0.f;
    glm::vec3 energy() const {
        return intensity*glm::mix(glm::vec3(1,.922f,.816f),glm::vec3(1,.405f,.16f),twilight);
    }
    glm::vec3 direction() const {
        float a=glm::radians(azimuth), e=glm::radians(elevation);
        return {std::sin(a)*std::cos(e),std::sin(e),std::cos(a)*std::cos(e)};
    }
};

// 每个高斯实例有自己的光源矩阵和纹理层，贴图单元数与展品数量无关。
struct GaussianShadows {
    static constexpr int capacity=16;
    GLuint depth=0,transmission=0;
    int count=0,isolated=-1;
    std::array<glm::mat4,capacity> matrices{};
    std::array<glm::vec2,capacity> receivers{}; // 地面高度、有无深度代理
};

struct Lighting {
    DirectionalLight sun;
    glm::mat4 lightMatrix,playerMatrix;
    GLuint depthTexture,playerTexture;
    bool campusShadow,playerShadow,gaussianShadow;
    GaussianShadows splats;
    bool transport=false;
    float lampPower=1.f,skyPower=1.f;
    glm::vec4 splatMaterial{1,1,1,-1};
};

// 网格、点云共用世界空间光照和阴影参数。
struct LightingLocations {
    GLint eye,toSun,energy,twilight,skyPower,lightMatrix,campusShadow,playerMatrix,playerShadow;
    GLint gaussianShadow,count,isolated,matrices,receivers,transport,lampPower,splatMaterial;
    void locate(GLuint p) {
        eye=glGetUniformLocation(p,"eye");
        transport=glGetUniformLocation(p,"giRaster");
        lampPower=glGetUniformLocation(p,"lampPower");
        splatMaterial=glGetUniformLocation(p,"splatMaterial");
        toSun=glGetUniformLocation(p,"toSun");
        energy=glGetUniformLocation(p,"sunEnergy");
        twilight=glGetUniformLocation(p,"twilight");
        skyPower=glGetUniformLocation(p,"skyPower");
        lightMatrix=glGetUniformLocation(p,"lightMatrix");
        campusShadow=glGetUniformLocation(p,"campusShadow");
        playerShadow=glGetUniformLocation(p,"playerShadow");
        playerMatrix=glGetUniformLocation(p,"playerMatrix");
        gaussianShadow=glGetUniformLocation(p,"gaussianShadow");
        count=glGetUniformLocation(p,"splatCount");
        isolated=glGetUniformLocation(p,"isolatedLayer");
        matrices=glGetUniformLocation(p,"splatMatrices[0]");
        receivers=glGetUniformLocation(p,"splatReceivers[0]");
        glUseProgram(p);
        glUniform1i(glGetUniformLocation(p,"shadowMap"),1);
        glUniform1i(glGetUniformLocation(p,"proxyMap"),2);
        glUniform1i(glGetUniformLocation(p,"transmission"),3);
        glUniform1i(glGetUniformLocation(p,"playerMap"),4);
        glUseProgram(0);
    }
    void bind(const Frame& frame,const Lighting& l) const {
        glUniform1i(transport,l.transport);
        glUniform1f(lampPower,l.lampPower);
        glUniform4fv(splatMaterial,1,glm::value_ptr(l.splatMaterial));
        glUniform3fv(eye,1,glm::value_ptr(frame.eye));
        glUniform3fv(toSun,1,glm::value_ptr(l.sun.direction()));
        glUniform3fv(energy,1,glm::value_ptr(l.sun.energy()));
        glUniform1f(twilight,l.sun.twilight);
        glUniform1f(skyPower,l.skyPower);
        glUniformMatrix4fv(lightMatrix,1,GL_FALSE,glm::value_ptr(l.lightMatrix));
        glUniformMatrix4fv(playerMatrix,1,GL_FALSE,glm::value_ptr(l.playerMatrix));
        glUniform1i(campusShadow,l.campusShadow);
        glUniform1i(playerShadow,l.playerShadow);
        glUniform1i(gaussianShadow,l.gaussianShadow);
        const auto& g=l.splats;
        glUniform1i(count,g.count);
        glUniform1i(isolated,g.isolated);
        if(g.count) {
            glUniformMatrix4fv(matrices,g.count,GL_FALSE,glm::value_ptr(g.matrices[0]));
            glUniform2fv(receivers,g.count,glm::value_ptr(g.receivers[0]));
        }
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D,l.depthTexture);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D_ARRAY,g.depth);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D_ARRAY,g.transmission);
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_2D,l.playerTexture);
        glActiveTexture(GL_TEXTURE0);
    }
};
