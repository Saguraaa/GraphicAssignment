#include "Camera.h"
#include <cmath>
#include <algorithm>

namespace { constexpr float followRadius=3.85f; }

void Camera::setOrbit(glm::vec3 eye,glm::vec3 focus) {
    const auto d=eye-focus;
    target=focus;
    distance=glm::length(d);
    yaw=std::atan2(d.x,d.z);
    pitch=std::atan2(d.y,std::hypot(d.x,d.z));
    walking=false;
}

glm::vec3 Camera::back() const {
    float a = walking ? walkYaw : yaw;
    float b = walking ? walkPitch : pitch;
    return {std::sin(a)*std::cos(b), std::sin(b), std::cos(a)*std::cos(b)};
}

// 镜头位于角色上坡一侧时，先让视线越过连接各级前缘的斜面。
// 这样下蹲或抬头看时不会反复被每级竖板截短。桥下仍按真实净空避障。
glm::vec3 Camera::clearTreads(glm::vec3 pivot,glm::vec3 arm) const {
    for(const auto& f:stairs) {
        const auto q=f.localFromWorld*glm::vec4(pivot,1);
        const auto d=f.localFromWorld*glm::vec4(arm,0);
        if(std::abs(q.x)>f.halfWidth || q.z<=f.tread || q.z>f.run+followRadius || d.z>=0) continue;
        auto envelope=[&](float z) {
            return f.top-f.rise*std::clamp((z-f.tread)/f.run,0.f,1.f);
        };
        if(pivot.y<envelope(q.z)) continue;
        // 斜面在顶级前缘结束，取镜头与这个折点中较近的一处检查净空。
        float t=std::min(1.f,(q.z-f.tread)/-d.z);
        if(std::abs(d.x)>1e-5f) t=std::min(t,(std::copysign(f.halfWidth,d.x)-q.x)/d.x);
        if(t>1e-5f && q.z+d.z*t<=f.run)
            arm.y=std::max(arm.y,(envelope(q.z+d.z*t)+.17f-pivot.y)/t);
    }
    return glm::normalize(arm);
}

// 将跟随相机的视线线段变换到各障碍物局部空间，求最近交点。
// 碰撞盒的高度使用世界坐标。保留近裁面余量，允许相机从桥下经过。
float Camera::followDistance(glm::vec3 pivot,glm::vec3 direction) const {
    constexpr float margin=.105f;
    float length=followRadius;
    if(direction.y<0) length=std::min(length,(margin-pivot.y)/direction.y);
    for(const auto& box:blockers) {
        auto p=glm::vec3(box.localFromWorld*glm::vec4(pivot,1));
        auto d=glm::vec3(box.localFromWorld*glm::vec4(direction,0));
        p.y=pivot.y;
        d.y=direction.y;
        const glm::vec3 lo(-box.halfSize.x,box.bottom,-box.halfSize.y);
        const glm::vec3 hi(box.halfSize.x,box.top,box.halfSize.y);
        float nearT=0,farT=length;
        for(int axis=0;axis<3 && nearT<=farT;++axis) {
            if(std::abs(d[axis])<1e-6f) {
                if(p[axis]<lo[axis] || p[axis]>hi[axis]) farT=-1;
                continue;
            }
            const float a=(lo[axis]-p[axis])/d[axis],b=(hi[axis]-p[axis])/d[axis];
            nearT=std::max(nearT,std::min(a,b));
            farT=std::min(farT,std::max(a,b));
        }
        if(nearT<=farT) length=std::max(0.f,nearT-margin);
    }
    return length;
}

Frame Camera::makeFrame(int width, int height,bool thirdPerson) const {
    glm::vec3 eye = walking ? walker : target + back()*distance;
    if (!walking) eye.y = std::max(.10f, eye.y);
    glm::vec3 focus = walking ? walker-back() : target;
    if(walking && thirdPerson) {
        const float angle=std::clamp(walkPitch+.17f,-1.18f,1.42f);
        const glm::vec3 direction(std::sin(walkYaw)*std::cos(angle),std::sin(angle),std::cos(walkYaw)*std::cos(angle));
        const auto pivot=walker-glm::vec3(0,.30f,0);
        const auto arm=clearTreads(pivot,direction*followRadius);
        const float radius=followDistance(pivot,arm);
        eye=pivot+radius*arm;
        focus=eye-arm;
    }
    return {glm::lookAt(eye, focus, {0,1,0}),
            glm::perspective(glm::radians(walking ? 60.f : 36.f), float(width)/height, .05f, 220.f),
            eye, width, height};
}

void Camera::toggle() {
    walking = !walking;
}

void Camera::drag(float dx, float dy, bool pan) {
    if (walking) {
        walkYaw -= dx * .0025f;
        walkPitch = std::clamp(walkPitch + dy*.0025f, -1.45f, 1.45f);
    } else if (pan) {
        glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0,1,0),back()));
        target += (glm::cross(back(),right)*dy - right*dx) * (.001f*distance);
        target.y = std::clamp(target.y, .18f, 4.f);
    } else {
        yaw -= dx * .005f;
        pitch = std::clamp(pitch + dy*.005f, -.42f, 1.50f);
    }
}

void Camera::zoom(float amount) {
    if (!walking) distance = std::clamp(distance*std::exp(-.12f*amount), .65f, 9.f);
}

void Camera::sit(const glm::mat4& seat) {
    walker=glm::vec3(seat*glm::vec4(0,1.21f,.08f,1));
    walkYaw=std::atan2(-seat[2].x,-seat[2].z);
    walkPitch=.03f;
}

void Camera::stairFlight(const glm::mat4& world,float width,float run,float rise,int count) {
    if(count<=0 || run<=0 || rise<=0 || width<=0) throw std::runtime_error("Invalid stair dimensions");
    const float tread=run/count,top=world[3].y;
    stairs.push_back({glm::inverse(world),width/2,top,run,rise,tread});
    for(int i=0;i<count;++i) {
        const float y=top-rise*i/count;
        block(glm::translate(world,{0,0,(i+.5f)*tread}),{width/2,tread*.5f+.001f},y-.51f,y);
    }
}

float Camera::stairOffset(glm::vec2 p) const {
    for(const auto& flight:stairs) {
        const auto q=flight.localFromWorld*glm::vec4(p.x,0,p.y,1);
        if(std::abs(q.x)>flight.halfWidth || q.z<0 || q.z>flight.run+flight.tread*.5f) continue;
        const float t=std::clamp((q.z-flight.tread*.5f)/flight.run,0.f,1.f);
        const float offset=flight.top-flight.rise*t-feet;
        // 不把从梯下穿过的人吸到梯面上。
        if(std::abs(offset)<=flight.rise*flight.tread/flight.run*.5f+.002f) return offset;
    }
    return 0;
}

float Camera::footHeight(glm::vec2 p) const {
    for(const auto& flight:stairs) {
        const auto q=flight.localFromWorld*glm::vec4(p.x,0,p.y,1);
        if(std::abs(q.x)>flight.halfWidth || q.z<-.55f || q.z>flight.run+.55f) continue;
        const float z=std::clamp(std::floor(q.z/flight.tread)*flight.tread,0.f,flight.run);
        const float y=flight.top-flight.rise*z/flight.run;
        if(std::abs(y-feet)<.55f) return y;
    }
    return feet;
}

void Camera::jump() {
    if(walking && grounded) {
        verticalSpeed=4.45f;
        grounded=false;
    }
}

// 水平范围在节点局部空间判定，高度区间用世界米。允许从桥下穿行及逐级登楼。
bool Camera::fits(glm::vec2 p,float height,float& floor,float& ceiling) const {
    floor=0;
    ceiling=100;
    for(const auto& box:blockers) {
        const auto q=box.localFromWorld*glm::vec4(p.x,0,p.y,1);
        if(std::abs(q.x)>box.halfSize.x || std::abs(q.z)>box.halfSize.y) continue;
        if(box.top<=feet+(grounded ? .205f : .001f)) floor=std::max(floor,box.top);
        else ceiling=std::min(ceiling,box.bottom);
    }
    return std::max(floor,feet)+height<=ceiling;
}

void Camera::move(float right,float forward,float dt,bool crouch) {
    if(!walking) return;
    dt=std::clamp(dt,0.f,.05f);
    glm::vec2 p(walker.x,walker.z);
    float floor,ceiling;
    float targetHeight=crouch ? 1.02f : 1.64f;
    float nextHeight=eyeHeight+std::clamp(targetHeight-eyeHeight,-dt*4,dt*4);
    if(fits(p,nextHeight+.14f,floor,ceiling)) eyeHeight=nextHeight;
    if(right!=0 || forward!=0) {
        const glm::vec2 dir(std::sin(walkYaw),std::cos(walkYaw));
        auto delta=glm::normalize(right*glm::vec2(dir.y,-dir.x)-forward*dir)
                  * (crouch ? 1.65f : 3.5f)*dt;
        for(int axis=0;axis<2;++axis) {
            auto q=p;
            q[axis]=glm::clamp(p[axis]+delta[axis],minXZ[axis],maxXZ[axis]);
            if(fits(q,eyeHeight+.14f,floor,ceiling)) p=q;
        }
    }
    fits(p,eyeHeight+.14f,floor,ceiling);
    verticalSpeed-=12.5f*dt;
    feet+=verticalSpeed*dt;
    if(feet+eyeHeight+.14f>ceiling) {
        feet=ceiling-eyeHeight-.14f;
        verticalSpeed=0;
    }
    grounded=feet<=floor || (grounded && feet-floor<=.205f);
    if(grounded) { feet=floor; verticalSpeed=0; }
    // 碰撞、起跳仍使用真实踏面。起跳时逐渐消除不足半级的视差。
    eyeOffset=grounded ? stairOffset(p) : eyeOffset*std::exp(-12.f*dt);
    walker={p.x,feet+eyeHeight+eyeOffset,p.y};
}
