#pragma once
#include "Material.h"
#include "TriMesh.h"

struct MeshPart {
    TriMesh mesh;
    int material=-1;
};

struct ModelNode {
    std::string name;
    int parent=-1;
    glm::mat4 local{1};
    std::vector<int> parts;
};

enum class Building { Zhili, Zhiyi, Canteen };

struct LampBox { glm::vec3 center,halfSize; bool sideOnly=false; };

struct Model {
    std::vector<LampBox> lamps; // 发光灯罩的局部包围盒，与灯罩网格共用尺寸
    std::vector<MeshPart> parts;
    std::vector<MeshMaterial> materials;
    std::vector<ModelNode> nodes;
    int firstPart=0; // 由资源管理器分配，场景实例只记录部件编号
    std::string name;
    MeshMaterial& material(const std::string& name);
    const MeshMaterial& material(const std::string& name) const;
    static Model ground();
    static Model plinth();
    static Model pathLight();
    static Model planter();
    static Model storeyDetails(Building kind,int bays,int level);
    static Model bridge(float width,float length);
    static Model pillarBase();
    static Model exhibitionPad();
    static Model towerDetails(int opening,int phase);
    static Model roofDetails(float width,Building kind);
};

Model loadGlb(const fs::path& path);
