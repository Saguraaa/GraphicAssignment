#include "Scene.h"
#include <algorithm>
#include <cmath>

namespace {
using V=glm::vec3;
constexpr float pi=3.14159265f,leg=.42f,hipWidth=.103f;
const V jacket(.53f,.042f,.04f),rib(.245f,.017f,.021f),ivory(.90f,.846f,.738f);
const V jeans(.032f,.055f,.102f),bag(.023f,.044f,.067f),pocket(.053f,.098f,.14f);
const V skin(.74f,.399f,.238f),hair(.026f,.016f,.016f),rubber(.036f,.035f,.031f);
const V amber(.95f,.37f,.052f);

// 倒角截面的低多边形部件。颜色随顶点上传，不使用额外贴图。
void piece(TriMesh& mesh,V center,V size,V color,float radius) {
    const V half=size*.5f;
    const float r=std::min({radius,half.x*.98f,half.z*.98f});
    const float bevel=std::min(r*.46f,half.y*.62f);
    auto triangle=[&](V a,V b,V c) {
        const V normal=glm::normalize(glm::cross(b-a,c-a));
        for(auto p:{a,b,c}) mesh.vertices.push_back({p+center,normal,color,.72f,0});
    };
    constexpr int count=16;
    V ring[4][count];
    for(int i=0;i<count;++i) {
        const int corner=i/4;
        const float a=(corner+(i%4)/3.f)*pi*.5f;
        const V base((corner==0 || corner==3 ? 1.f : -1.f)*(half.x-r),0,
                     (corner<2 ? 1.f : -1.f)*(half.z-r));
        const V dir(std::cos(a),0,std::sin(a));
        ring[0][i]=base+dir*(r-bevel)+V(0,-half.y,0);
        ring[1][i]=base+dir*r+V(0,-half.y+bevel,0);
        ring[2][i]=base+dir*r+V(0, half.y-bevel,0);
        ring[3][i]=base+dir*(r-bevel)+V(0, half.y,0);
    }
    for(int i=0;i<count;++i) {
        const int j=(i+1)%count;
        triangle({0,-half.y,0},ring[0][i],ring[0][j]);
        triangle({0, half.y,0},ring[3][j],ring[3][i]);
        for(int k=0;k<3;++k) {
            triangle(ring[k][i],ring[k+1][i],ring[k+1][j]);
            triangle(ring[k][i],ring[k+1][j],ring[k][j]);
        }
    }
}

TriMesh jacketMesh() {
    TriMesh m;
    piece(m,{0,.225f,0},{.404f,.484f,.238f},jacket,.105f);
    piece(m,{0,.007f,0},{.394f,.068f,.235f},rib,.065f);
    piece(m,{0,.017f,0},{.396f,.012f,.237f},ivory,.065f);
    piece(m,{0,.463f,0},{.266f,.068f,.22f},rib,.084f);
    piece(m,{0,.493f,0},{.14f,.125f,.135f},skin,.055f);
    piece(m,{0,.226f,-.12f},{.014f,.412f,.006f},rib,.003f);
    for(int i=0;i<5;++i) piece(m,{0,.07f+.082f*i,-.125f},{.015f,.015f,.007f},ivory,.005f);
    for(float s:{-1.f,1.f}) {
        piece(m,{s*.129f,.268f,-.108f},{.053f,.362f,.031f},bag,.014f);
        piece(m,{s*.129f,.44f,0},{.054f,.06f,.232f},bag,.022f);
        piece(m,{s*.129f,.192f,-.128f},{.046f,.019f,.014f},pocket,.006f);
    }
    return m;
}

TriMesh headMesh() {
    TriMesh m;
    piece(m,{0,.132f,-.012f},{.26f,.284f,.255f},skin,.117f);
    piece(m,{0,.235f,.001f},{.30f,.172f,.304f},hair,.135f);
    piece(m,{0,.148f,.074f},{.282f,.178f,.143f},hair,.070f);
    piece(m,{-.052f,.177f,-.118f},{.139f,.063f,.065f},hair,.029f);
    for(float s:{-1.f,1.f}) {
        piece(m,{s*.133f,.112f,.008f},{.035f,.068f,.047f},skin,.016f);
        piece(m,{s*.052f,.115f,-.139f},{.016f,.031f,.012f},hair,.006f);
    }
    piece(m,{0,.06f,-.14f},{.039f,.007f,.006f},rib,.002f);
    return m;
}

TriMesh backpack() {
    TriMesh m;
    piece(m,{0,0,0},{.347f,.421f,.166f},bag,.075f);
    piece(m,{0,-.09f,.086f},{.282f,.157f,.081f},pocket,.04f);
    piece(m,{0,-.053f,.128f},{.232f,.008f,.008f},bag,.003f);
    piece(m,{.084f,-.07f,.135f},{.012f,.037f,.008f},amber,.004f);
    piece(m,{0,.093f,.084f},{.075f,.045f,.012f},amber,.005f);
    piece(m,{0,.093f,.091f},{.043f,.008f,.006f},bag,.002f);
    return m;
}
}

PlayerPose PlayerPose::walking(const Camera& camera,float facing,float phase,float stride) {
    PlayerPose pose;
    pose.present=true;
    pose.origin=camera.bodyPosition();
    pose.yaw=facing;
    pose.stride=stride;
    pose.phase=phase;
    pose.crouch=glm::clamp(camera.crouchAmount(),0.f,1.f);
    pose.airborne=!camera.onGround();
    const glm::vec2 right(std::cos(facing),-std::sin(facing)),front(right.y,-right.x);
    for(int i=0;i<2;++i) {
        const float sign=i==0 ? -1.f : 1.f;
        const float reach=stride*sign*(.31f-.15f*pose.crouch)*std::sin(phase);
        const float lift=stride*.147f*std::max(0.f,sign*std::cos(phase));
        const auto p=glm::vec2(pose.origin.x,pose.origin.z)+right*(hipWidth*sign)+front*reach;
        pose.ankles[i]={reach,.092f+lift+camera.footHeight(p)-pose.origin.y};
        if(pose.airborne) pose.ankles[i]={.12f*sign,sign<0 ? .18f : .31f};
    }
    return pose;
}

PlayerPose PlayerPose::sitting(const glm::mat4& seat) {
    PlayerPose pose;
    pose.present=pose.seated=true;
    pose.origin=glm::vec3(seat*glm::vec4(0,0,.04f,1));
    pose.yaw=std::atan2(-seat[2].x,-seat[2].z);
    pose.ankles.fill({.44f,.09f});
    return pose;
}

void ResourceManager::preloadPlayer() {
    TriMesh waist,arm,forearm,hand,thigh,shin,shoe;
    piece(waist,{0,.012f,0},{.361f,.167f,.227f},jeans,.079f);
    piece(arm,{0,-.125f,0},{.148f,.361f,.164f},ivory,.07f);
    piece(arm,{0,-.052f,0},{.153f,.034f,.169f},rib,.073f);
    piece(forearm,{0,-.124f,0},{.134f,.3f,.143f},ivory,.064f);
    piece(forearm,{0,-.255f,0},{.13f,.056f,.132f},rib,.06f);
    piece(hand,{0,-.044f,0},{.092f,.137f,.109f},skin,.044f);
    piece(thigh,{0,-.195f,0},{.178f,.478f,.192f},jeans,.083f);
    piece(shin,{0,-.193f,0},{.151f,.453f,.158f},jeans,.07f);
    piece(shin,{0,-.363f,0},{.155f,.047f,.162f},pocket,.069f);
    piece(shoe,{0,-.016f,-.042f},{.155f,.108f,.272f},ivory,.071f);
    piece(shoe,{0,-.068f,-.042f},{.161f,.044f,.28f},rubber,.07f);
    piece(shoe,{0,-.014f,.082f},{.099f,.044f,.03f},rib,.013f);
    mesh("Pelvis",std::move(waist));
    mesh("Torso",jacketMesh());
    mesh("Head",headMesh());
    mesh("Backpack",backpack());
    mesh("UpperArm",std::move(arm));
    mesh("Forearm",std::move(forearm));
    mesh("Hand",std::move(hand));
    mesh("Thigh",std::move(thigh));
    mesh("Shin",std::move(shin));
    mesh("Foot",std::move(shoe));
}

void PlayerRig::build(Scene& scene,const ResourceManager& assets) {
    root=scene.group("Player",{0,0,0});
    pelvis=scene.attach(scene.draw(assets.model("Pelvis"),{}),root);
    torso=scene.attach(scene.draw(assets.model("Torso"),{}),pelvis);
    head=scene.attach(scene.draw(assets.model("Head"),{}),torso);
    scene.attach(scene.draw(assets.model("Backpack"),{0,.23f,.175f}),torso);
    for(int i=0;i<2;++i) {
        const std::string suffix=i==0 ? ".L" : ".R";
        auto& b=limbs[i];
        // 六层可见变换链 Player → Pelvis → Torso → UpperArm → Forearm → Hand。
        b.arm=scene.attach(scene.draw(assets.model("UpperArm"),{}),torso,"UpperArm"+suffix);
        b.forearm=scene.attach(scene.draw(assets.model("Forearm"),{}),b.arm,"Forearm"+suffix);
        b.hand=scene.attach(scene.draw(assets.model("Hand"),{}),b.forearm,"Hand"+suffix);
        b.thigh=scene.attach(scene.draw(assets.model("Thigh"),{}),pelvis,"Thigh"+suffix);
        b.shin=scene.attach(scene.draw(assets.model("Shin"),{}),b.thigh,"Shin"+suffix);
        b.foot=scene.attach(scene.draw(assets.model("Foot"),{}),b.shin,"Foot"+suffix);
    }
    end=int(scene.nodes.size());
}

void PlayerRig::pose(Scene& scene,const PlayerPose& s) const {
    if(root<0 || !s.present) return;
    auto joint=[&](int node,V position,float pitch,float yaw=0.f,float roll=0.f) {
        auto local=glm::translate(glm::mat4(1),position);
        local=glm::rotate(local,yaw,V(0,1,0));
        local=glm::rotate(local,pitch,V(1,0,0));
        scene.nodes[node].local=glm::rotate(local,roll,V(0,0,1));
    };
    const float walk=s.airborne ? 0.f : s.stride;
    const float swing=walk*std::sin(s.phase);
    const float h=s.seated ? .54f : .929f-.516f*s.crouch-.047f*walk-.022f*swing*swing;
    const float back=s.crouch*.158f;
    const float lean=s.seated ? -.08f : -.58f*s.crouch-.095f*walk;
    joint(root,s.origin,0,s.yaw);
    joint(pelvis,{0,h,back},0);
    joint(torso,{0,.054f,0},lean,.081f*swing);
    joint(head,{0,.519f,0},-.87f*lean,-.075f*swing);
    for(int i=0;i<2;++i) {
        const auto& b=limbs[i];
        const float side=i==0 ? -1.f : 1.f;
        const float arm=s.seated ? .15f : s.airborne ? -.36f : -.50f*side*swing-.12f;
        const float elbow=s.seated ? 1.19f : .29f+.26f*walk+.23f*s.crouch;
        joint(b.arm,{.234f*side,.406f,0},arm,0,side*(s.airborne ? .99f : .074f));
        joint(b.forearm,{0,-.282f,0},elbow);
        joint(b.hand,{0,-.276f,0},-.09f);
        // 用脚踝目标解等长两段腿的关节角，膝盖朝前，鞋底保持水平。
        const float forward=s.ankles[i].x+back,down=h-s.ankles[i].y;
        const float knee=-2.f*std::acos(std::clamp(std::hypot(forward,down)/(2.f*leg),0.f,1.f));
        const float hip=std::atan2(forward,down)-.5f*knee;
        joint(b.thigh,{side*hipWidth,0,0},hip);
        joint(b.shin,{0,-leg,0},knee);
        joint(b.foot,{0,-leg,0},-hip-knee);
    }
    scene.updateWorld(root,end);
}
