#pragma once
#include "assets/GltfLoader.h"

// 建模尺寸和场景碰撞共用同一套参数。
namespace CampusAssets {
struct BuildingSpec {
    const char* name;
    Building kind;
    int bays,floors;
    glm::vec3 position;
    float yaw;
};
inline const BuildingSpec buildings[]={
    {"Zhiyi",Building::Zhiyi,12,3,{21,0,5},-90},
    {"Zhili_C",Building::Zhili,12,10,{-1,0,-17},0},
    {"Canteen",Building::Canteen,10,3,{-23,0,6},90}
};
inline constexpr float bridgeWidth=4.2f,bridgeLength=20.9f;
inline constexpr int stairCount=25;
inline constexpr float stairRun=9.f,stairRise=4.5f;
struct Tree {
    std::string name;
    float x,z,size;
};
const std::vector<Tree>& trees();
std::string towerName(int opening,int phase);
}
