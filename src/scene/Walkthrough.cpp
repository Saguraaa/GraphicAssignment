#include "Walkthrough.h"
#include <algorithm>
#include <cmath>

Walkthrough::Walkthrough(const Scene& scene):camera(scene.camera) {
    if(!camera.isWalking()) camera.toggle();
    facing=camera.heading();
}

Interaction Walkthrough::action(const Scene& scene) const {
    return active<0 ? Interaction::None : scene.nodes.at(active).action;
}

int Walkthrough::candidate(const Scene& scene) const {
    if(active>=0) return active;
    return camera.onGround() ? scene.nearby(camera.position()) : -1;
}

void Walkthrough::interact(const Scene& scene) {
    if(active>=0) {
        camera=saved;
        active=-1;
        return;
    }
    active=candidate(scene);
    if(active<0) return;
    saved=camera;
    const auto& node=scene.nodes.at(active);
    if(node.action==Interaction::Sit) camera.sit(node.world);
    else if(node.action==Interaction::Inspect) {
        center=glm::vec3(node.world*glm::vec4(node.actionCenter,1));
        radius=node.worldRadius(node.inspectionRadius);
        // 检视相机位于 +Z。先把模型的正面转向相机，再累积鼠标旋转。
        const auto front=node.world[2];
        rotation=glm::angleAxis(-std::atan2(front.x,front.z),glm::vec3(0,1,0));
    }
}

void Walkthrough::look(const Scene& scene,float dx,float dy) {
    if(action(scene)!=Interaction::Inspect) { camera.drag(dx,dy,false); return; }
    // 在屏幕坐标系累积旋转，允许越过极点。
    auto turn=glm::angleAxis(dx*.006f,glm::vec3(0,1,0))*glm::angleAxis(dy*.006f,glm::vec3(1,0,0));
    rotation=glm::normalize(turn*rotation);
}

void Walkthrough::jump() { if(active<0) camera.jump(); }

void Walkthrough::switchView(const Scene& scene) {
    // 检视有自己的相机。切换第一、第三人称不改变行走位置或已保存的视线。
    if(action(scene)==Interaction::Inspect) return;
    thirdPerson=!thirdPerson;
    if(!thirdPerson && active<0) facing=camera.heading();
}

void Walkthrough::move(float right,float forward,float dt,bool crouch) {
    if(active>=0) return;
    dt=std::clamp(dt,0.f,.05f);
    const auto before=camera.position();
    camera.move(right,forward,dt,crouch);
    const auto delta=camera.position()-before;
    const float distance=std::hypot(delta.x,delta.z);
    if(!thirdPerson) facing=camera.heading();
    else if(distance>1e-5f) {
        const float angle=std::atan2(-delta.x,-delta.z)-facing;
        facing+=std::clamp(std::atan2(std::sin(angle),std::cos(angle)),-dt*12,dt*12);
    }
    // 根据碰撞后的实际位移推进步态，顶住墙时不会原地踏步。
    const float target=distance>1e-5f && camera.onGround() ? 1.f : 0.f;
    stride+=std::clamp(target-stride,-dt*9,dt*9);
    if(camera.onGround()) phase=std::fmod(phase+distance*(crouch ? 5.7f : 3.45f),6.2831853f);
}

Frame Walkthrough::frame(const Scene& scene,int w,int h,RenderSettings& settings) const {
    settings=scene.initial;
    settings.prompt=active<0 && candidate(scene)>=0;
    if(action(scene)!=Interaction::Inspect) {
        const auto frame=camera.makeFrame(w,h,thirdPerson);
        settings.player=action(scene)==Interaction::Sit ?
            PlayerPose::sitting(scene.nodes.at(active).world) :
            PlayerPose::walking(camera,thirdPerson ? facing : camera.heading(),phase,stride);
        // 镜头被墙面推近时隐藏身体，防止近裁面穿进后脑。投影仍然保留。
        settings.player.visible=thirdPerson && glm::distance(frame.eye,camera.position())>.85f;
        return frame;
    }
    settings.studio=true;
    settings.inspected=active;
    settings.inspectionTransform=glm::translate(glm::mat4(1),center)*glm::mat4_cast(rotation)
                                *glm::translate(glm::mat4(1),-center);
    const float aspect=float(w)/h;
    const auto eye=center+glm::vec3(0,.29f,.957f)*(radius*2.95f/std::min(aspect,1.f));
    return {glm::lookAt(eye,center,{0,1,0}),glm::perspective(glm::radians(40.f),aspect,.05f,1000.f),eye,w,h};
}
