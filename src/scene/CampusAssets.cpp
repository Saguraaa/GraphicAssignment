#include "CampusAssets.h"
#include "assets/ResourceManager.h"

namespace CampusAssets {
std::string towerName(int opening,int phase) {
    return phase ? "Tower."+std::to_string(opening)+"."+std::to_string(phase) : "Tower.Standard";
}

// 近景使用林荫道版本，外围使用同一源模型的精简版本。树池独立于树的缩放。
const std::vector<Tree>& trees() {
    static const auto placements=[] {
        std::vector<Tree> result;
        auto tree=[&](float x,float z,float size) {
            const bool near=std::abs(x)<22 && std::abs(z)<31;
            result.push_back({near ? "Jacaranda.Walk" : "Jacaranda.Grove",x,z,size});
        };
        for(float x:{-10.f,10.f}) {
            tree(x,-10.7f,1.18f);
            if(x<0) tree(x,10.75f,.97f);
            tree(x,21,1.15f);
            tree(x,28,1.23f);
        }
        for(float z:{-12.f,-4.f,12.f,20.f,28.f}) tree(-14.5f,z,1.05f+.013f*z);
        for(int i=0;i<13;++i) tree(-30.f+5*i,36,1.3f+.21f*(i%4));
        for(int i=0;i<6;++i) tree(26+float(i%2)*3,24+float(i)*2,1.28f+.16f*(i%3));

        for(int i=0;i<14;++i) {
            tree(-37,-31+i*5,1.6f+.25f*(i%3));
            tree(35,-31+i*5,1.6f+.22f*(i%4));
            tree(-33+5*i,-32,1.6f+.24f*(i%4));
        }
        for(float z:{-17.f,-22.f,-27.f}) {
            tree(19,z,1.46f);
            tree(-21,z,1.47f);
        }
        return result;
    }();
    return placements;
}
} // namespace CampusAssets

// 正式场景资源清单。模型、材质槽和训练坐标配准都在这里确定。
void ResourceManager::preloadCampus() {
    using namespace CampusAssets;
    requireLoading();
    menuTexture=texture("settings.png");
    loadGaussian("Statue","statue",true);
    loadGaussian("Mecha","exhibit");

    auto& plaza=add("CampusGround",Model::ground());
    plaza.material("Square")=loadPBR("Floor_Square");
    plaza.material("Border")=loadPBR("Floor_Slate");
    plaza.material("Walkway")=loadPBR("Floor_Ashlar");

    auto& lawn=glb("environment/lawn.glb","Lawns");
    auto& surface=lawn.material("Lawn");
    surface=loadPBR("Grass_Land","Grass_Land");
    if(surface.roughnessMap.empty() && surface.smoothnessMap.empty()) surface.roughness=.88f;
    surface.occlusionStrength=.58f;
    auto& blades=lawn.material("Blade");
    blades.baseColorMap=surface.baseColorMap;
    blades.baseColor=glm::vec3(1.f);
    for(auto& part:lawn.parts)
        if(&lawn.materials.at(part.material)!=&blades)
            for(auto& vertex:part.mesh.vertices) vertex.finish=2;

    auto& bench=glb("environment/bench.glb","Bench");
    bench.material("Wood")=loadPBR("Floor_Wood");
    auto& legs=bench.material("Metal");
    legs=loadPBR("Frame_Steel");
    legs.baseColor={.26f,.28f,.31f};

    // The project maps use image V down. Derive tangent handedness from
    // the exported UVs, since Blender inverts V on glTF export. Only the
    // architectural assets use these local maps and this conversion.
    auto matchTangentSpace=[](Model& model) {
        for(auto& part:model.parts) {
            auto& v=part.mesh.vertices;
            for(size_t i=0;i+2<v.size();i+=3) {
                auto du=v[i+1].uv-v[i].uv,dv=v[i+2].uv-v[i].uv;
                float det=du.x*dv.y-du.y*dv.x;
                if(std::abs(det)<1.e-14f) continue;
                auto normal=glm::cross(v[i+1].position-v[i].position,v[i+2].position-v[i].position);
                for(int k=0;k<3;++k) {
                    auto& a=v[i+k];
                    if(a.tangent.w!=0) a.tangent.w=det*glm::dot(normal,a.normal)<0 ? -1.f : 1.f;
                }
            }
        }
    };
    auto cover=[&](Model& model) {
        for(auto& slot:model.materials)
            slot=slot.name=="Grass_Land" ? static_cast<const PBRMaterial&>(surface) : loadPBR(slot.name);
        for(auto& part:model.parts) if(part.material>=0) {
            const auto& id=model.materials.at(part.material).name;
            if(id=="Frame_Steel" || id=="Trim_Copper")
                for(auto& vertex:part.mesh.vertices) vertex.finish=8;
        }
    };
    auto architecture=[&](const std::string& name,Model model) {
        cover(model);
        add(name,std::move(model));
    };
    architecture("Plinth",Model::plinth());
    architecture("PathLight",Model::pathLight());
    architecture("Planter",Model::planter());
    // 先装入 Blender 导出的单层主体，再把本地门窗和灯具并入同一资产。
    // 注册前完成合并，使部件编号连续。层型只加载一次，楼层共用同一份数据。
    auto building=[&](const std::string& name,Model details) {
        auto shell=loadGlb(root/"meshes"/"buildings"/(name+".glb"));
        if(shell.nodes.size()!=1 || shell.nodes[0].local!=glm::mat4(1) ||
           shell.nodes[0].parts.size()!=shell.parts.size())
            throw std::runtime_error("Export one local-space shell for "+name);
        matchTangentSpace(shell);
        const int offset=int(details.materials.size());
        for(auto& m:shell.materials) details.materials.push_back(std::move(m));
        for(auto& p:shell.parts) {
            if(p.material<0 || !p.mesh.hasUV) throw std::runtime_error("Missing building UV or material: "+name);
            p.material+=offset;
            details.parts.push_back(std::move(p));
        }
        architecture(name,std::move(details));
    };
    building("Pier",Model::pillarBase());
    for(const auto& b:buildings) {
        const std::string prefix=b.name;
        glb(fs::path("environment")/(prefix+"Sign.glb"),prefix+".Sign");
        building(prefix+".Entrance",Model::storeyDetails(b.kind,b.bays,0));
        building(prefix+".Standard",Model::storeyDetails(b.kind,b.bays,2));
        if(b.kind==Building::Zhiyi)
            building(prefix+".Stone",Model::storeyDetails(b.kind,b.bays,1));
        building(prefix+".Roof",Model::roofDetails(b.kind==Building::Zhiyi ? 15.f : 3.f*b.bays,b.kind));
    }
    building(towerName(-1,0),Model::towerDetails(-1,0));
    for(int opening:{1,3}) for(int phase:{1,2})
        building(towerName(opening,phase),Model::towerDetails(opening,phase));
    architecture("WoodDeck",Model::bridge(bridgeWidth,bridgeLength));
    // Blender 保留踏步阵列与镜像。GLB 烘焙修改器，运行时仍共用建筑 PBR 贴图。
    auto& stairs=glb("environment/outdoor_stairs.glb","OutdoorStairs");
    matchTangentSpace(stairs);
    cover(stairs);
    stairs.material("Frame_Steel").baseColor={.24f,.27f,.30f};
    stairs.material("Trim_Copper").baseColor={.78f,.68f,.60f};
    architecture("ExhibitionPlaza",Model::exhibitionPad());
    // Poly Haven 原始材质分为漫反射、OpenGL 法线、ARM 和叶片遮罩。
    // 两个蓝花楹模型共用纹理，所有实例共用同一份几何和底层加速结构。
    auto vegetation=[&](const char* path,const char* key) {
        auto& model=glb(fs::path("environment")/path,key);
        for(auto& m:model.materials) {
            const float cutoff=m.alphaCutoff;
            m=loadPBR(m.name);
            m.alphaCutoff=cutoff;
            if(cutoff>0 && m.opacityMap.empty())
                throw std::runtime_error("Missing foliage mask for "+m.name);
            if(cutoff<=0) continue;
            const bool blackEdges=m.name=="periwinkle_plant" || m.name=="Jacaranda_leaves";
            if(m.name=="Jacaranda_leaves") m.baseColor={1.35f,1.57f,1.14f};
            for(auto& part:model.parts) if(&model.materials.at(part.material)==&m)
                for(auto& v:part.mesh.vertices) v.finish=blackEdges ? 7.f : 9.f;
        }
    };
    vegetation("jacaranda_walk.glb","Jacaranda.Walk");
    vegetation("jacaranda_grove.glb","Jacaranda.Grove");
    vegetation("shrub_02.glb","Shrub.Border");
    vegetation("shrub_04.glb","Shrub.Ground");
    vegetation("fern_02.glb","Fern");
    vegetation("periwinkle_plant.glb","Periwinkle");
    preloadPlayer();
    ready=true;
}
