#include "ResourceManager.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <utility>

namespace {
// 只折叠通道名和扩展名中的 ASCII 大小写，保留实际路径和中文前缀。
std::string lowerAscii(std::string text) {
    for(auto& c:text) if(c>='A' && c<='Z') c=char(c-'A'+'a');
    return text;
}

PBRMaterial scanPBR(const fs::path& dir,const std::string& prefix) {
    if(!fs::is_directory(dir)) throw std::runtime_error("Missing PBR directory: "+dir.u8string());
    PBRMaterial m;
    TextureSource original;
    const std::map<std::string,TextureSource*> channels={
        {"diffuseoriginal",&original},{"diffuse",&m.baseColorMap},
        {"basecolor",&m.baseColorMap},{"albedo",&m.baseColorMap},
        {"normal",&m.normalMap},{"smoothness",&m.smoothnessMap},{"roughness",&m.roughnessMap},
        {"metallic",&m.metallicMap},{"metalness",&m.metallicMap},
        {"ao",&m.aoMap},{"ambientocclusion",&m.aoMap},{"height",&m.heightMap},{"edge",&m.edgeMap},
        {"arm",&m.metallicRoughnessMap},{"opacity",&m.opacityMap}
    };
    std::string selected;
    int count=0;
    for(const auto& entry:fs::directory_iterator(dir)) {
        const auto& file=entry.path();
        const auto ext=lowerAscii(file.extension().u8string());
        if(ext!=".bmp" && ext!=".png" && ext!=".jpg" && ext!=".jpeg") continue;
        if(!entry.is_regular_file()) continue;
        // 例如 Main_Wall_01_normal.bmp 只在最后一个下划线处分割。
        const auto stem=lowerAscii(file.stem().u8string());
        const auto sep=stem.rfind('_');
        const auto group=sep==std::string::npos ? std::string{} : stem.substr(0,sep);
        if(!prefix.empty() && group!=prefix) continue;
        const auto suffix=sep==std::string::npos ? stem : stem.substr(sep+1);
        const auto it=channels.find(suffix);
        if(it==channels.end()) continue;
        if(!group.empty()) {
            if(!selected.empty() && group!=selected)
                throw std::runtime_error("Multiple PBR sets in "+dir.u8string()+" ("+selected+", "+group+
                                         "). Use one folder per material or specify a prefix.");
            selected=group;
        }
        auto& slot=*it->second;
        if(!slot.empty())
            throw std::runtime_error("Duplicate PBR channel: "+slot.file.u8string()+" and "+file.u8string());
        slot.file=file;
        ++count;
    }
    if(!count) throw std::runtime_error("No PBR textures found in "+dir.u8string()+
                                        (prefix.empty() ? "" : " for prefix "+prefix));
    if(!m.smoothnessMap.empty() && !m.roughnessMap.empty())
        throw std::runtime_error("Choose one PBR map: "+m.smoothnessMap.file.u8string()+
                                 " or "+m.roughnessMap.file.u8string());

    // Materialize 可同时导出修正过的 diffuse 和原照片 diffuseOriginal。
    if(m.baseColorMap.empty()) m.baseColorMap=original;
    else if(!original.empty()) --count;
    if(m.roughnessMap.empty() && m.smoothnessMap.empty()) m.roughness=.8f;
    if(!m.metallicRoughnessMap.empty()) {
        // Poly Haven ARM：R=AO、G=粗糙度、B=金属度。同一张图复用同一个纹理对象。
        if(m.aoMap.empty()) m.aoMap=m.metallicRoughnessMap;
        m.roughness=1;
        m.metallic=1;
    }
    if(!m.opacityMap.empty()) m.alphaCutoff=.45f;
    if(!m.metallicMap.empty()) m.metallic=1; // 有图时乘数必须为 1
    if(!m.heightMap.empty()) m.heightTexels=8;
    const char* roughness=!m.metallicRoughnessMap.empty() ? "ARM" :
                          !m.smoothnessMap.empty() ? "smoothness -> roughness" :
                          (!m.roughnessMap.empty() ? "roughness map" : "roughness 0.8");
    std::clog<<"PBR "<<dir.u8string()<<"  "<<count<<" maps  "<<roughness
             <<"  "<<(m.metallicMap.empty() && m.metallicRoughnessMap.empty() ? "non-metal" : "metallic map")<<'\n';
    return m;
}
ShadowProxy loadProxy(const fs::path& path) {
    static_assert(sizeof(float) == 4 && sizeof(GLuint) == 4);
    std::ifstream file(path, std::ios::binary);
    char magic[4];
    std::uint32_t vertices, triangles;
    if (!file.read(magic, 4) || std::string(magic, 4) != "SPX1" ||
        !file.read(reinterpret_cast<char*>(&vertices), 4) ||
        !file.read(reinterpret_cast<char*>(&triangles), 4) ||
        !vertices || !triangles || vertices > 10000000 || triangles > 20000000 ||
        fs::file_size(path) != 12ull * (1ull + vertices + triangles))
        throw std::runtime_error("Invalid shadow proxy: " + path.u8string());
    ShadowProxy p;
    p.xyz.resize(3 * vertices);
    p.indices.resize(3 * triangles);
    if (!file.read(reinterpret_cast<char*>(p.xyz.data()), 12 * vertices) ||
        !file.read(reinterpret_cast<char*>(p.indices.data()), 12 * triangles) ||
        *std::max_element(p.indices.begin(), p.indices.end()) >= vertices)
        throw std::runtime_error("Invalid shadow proxy geometry: " + path.u8string());
    return p;
}

glm::mat4 loadLocalFromPly(const fs::path& path) {
    std::ifstream file(path);
    glm::mat4 transform(1.0f);
    // 文本逐行存储，GLM 的第一个下标是列。
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col)
            if (!(file >> transform[col][row]) || !std::isfinite(transform[col][row]))
                throw std::runtime_error("Invalid model transform: " + path.u8string());
    if(glm::vec4(transform[0].w,transform[1].w,transform[2].w,transform[3].w)!=glm::vec4(0,0,0,1) ||
       std::abs(glm::determinant(glm::mat3(transform)))<1e-15f)
        throw std::runtime_error("Invalid affine transform: "+path.u8string());
    return transform;
}

} // namespace

const MeshMaterial& Model::material(const std::string& name) const {
    const MeshMaterial* match=nullptr;
    for(const auto& m:materials) if(m.name==name) {
        if(match) throw std::runtime_error("Ambiguous GLB material name: "+name);
        match=&m;
    }
    if(!match) throw std::runtime_error("No GLB material named "+name);
    return *match;
}

MeshMaterial& Model::material(const std::string& name) {
    return const_cast<MeshMaterial&>(std::as_const(*this).material(name));
}

void ResourceManager::requireLoading() const {
    if(ready) throw std::runtime_error("Asset preload is complete. Use model(), material() or gaussian().");
}

Model& ResourceManager::add(const std::string& name,Model model) {
    requireLoading();
    if(!names.emplace(name,models.size()).second) throw std::runtime_error("Duplicate model: "+name);
    model.name=name;
    model.firstPart=nextPart;
    nextPart+=int(model.parts.size());
    models.push_back(std::move(model));
    return models.back();
}

Model& ResourceManager::glb(const fs::path& relative,const std::string& name) {
    requireLoading();
    const auto path=(root/"meshes"/relative).lexically_normal();
    auto found=loaded.find(path);
    if(found!=loaded.end()) {
        if(!name.empty() && !names.emplace(name,found->second).second && names.at(name)!=found->second)
            throw std::runtime_error("Duplicate model: "+name);
        return models[found->second];
    }
    auto& model=add(name.empty() ? relative.lexically_normal().generic_u8string() : name,loadGlb(path));
    loaded.emplace(path,models.size()-1);
    return model;
}

Model& ResourceManager::mesh(const std::string& name,TriMesh geometry) {
    Model model;
    model.parts.push_back({std::move(geometry),-1});
    return add(name,std::move(model));
}

ResourceManager::MaterialKey ResourceManager::materialKey(const fs::path& folder,const std::string& prefix) const {
    auto dir=(folder.is_absolute() ? folder : root/"textures"/folder).lexically_normal();
    if(!dir.has_filename() && dir.has_relative_path()) dir=dir.parent_path();
    return {dir,lowerAscii(prefix)};
}

const PBRMaterial& ResourceManager::loadPBR(const fs::path& folder,const std::string& prefix) {
    requireLoading();
    const auto key=materialKey(folder,prefix);
    auto found=materialSets.find(key);
    if(found==materialSets.end())
        found=materialSets.emplace(key,scanPBR(key.first,key.second)).first;
    return found->second;
}

TextureSource ResourceManager::texture(const fs::path& relative) const {
    requireLoading();
    const auto file=(root/"textures"/relative).lexically_normal();
    if(!fs::is_regular_file(file)) throw std::runtime_error("Missing texture: "+file.u8string());
    return {file,{}};
}

void ResourceManager::loadGaussian(const std::string& name,const fs::path& directory,bool withProxy) {
    requireLoading();
    const auto dir=root/"gaussians"/directory;
    GaussianModel asset;
    asset.name=name;
    asset.index=clouds.size();
    asset.localFromPly=loadLocalFromPly(dir/"transform.txt");
    if(withProxy) asset.proxy=loadProxy(dir/"proxy.bin");
    asset.pbr=GaussianCloud::load(dir/"pbr.ply");
    asset.sh3=GaussianCloud::load(dir/"sh3.ply");
    if(asset.pbr.kind!=CloudKind::PBR || asset.sh3.kind!=CloudKind::SH3)
        throw std::runtime_error("Wrong PLY layout in "+dir.u8string());
    // 保守包围椭球，视锥外跳过整组排序。两种模式均计入，避免换外观时裁掉边缘。
    asset.lower=glm::vec3(std::numeric_limits<float>::max());
    asset.upper=-asset.lower;
    const auto& m=asset.localFromPly;
    glm::vec3 stretch;
    for(int i=0;i<3;++i) stretch[i]=glm::length(glm::vec3(m[0][i],m[1][i],m[2][i]));
    for(const auto* cloud:{&asset.pbr,&asset.sh3}) {
        const size_t stride=cloud->kind==CloudKind::PBR ? 5 : 19;
        for(size_t i=0;i<cloud->centers.size();++i) {
            const auto& sigma=cloud->texels[i*stride+1];
            const auto radius=3.f*std::max({sigma.x,sigma.y,sigma.z})*stretch;
            const auto p=glm::vec3(m*glm::vec4(cloud->centers[i],1));
            asset.lower=glm::min(asset.lower,p-radius);
            asset.upper=glm::max(asset.upper,p+radius);
        }
    }
    std::clog<<name<<"  PBR "<<asset.pbr.centers.size()<<" / SH3 "<<asset.sh3.centers.size()<<" Gaussians\n";
    if(!clouds.emplace(name,std::move(asset)).second)
        throw std::runtime_error("Duplicate Gaussian model: "+name);
}

const Model& ResourceManager::model(const std::string& name) const {
    const auto it=names.find(name);
    if(it==names.end()) throw std::runtime_error("Model was not preloaded: "+name);
    return models.at(it->second);
}

const GaussianModel& ResourceManager::gaussian(const std::string& name) const {
    const auto it=clouds.find(name);
    if(it==clouds.end()) throw std::runtime_error("Gaussian model was not preloaded: "+name);
    return it->second;
}

const PBRMaterial& ResourceManager::material(const fs::path& folder,const std::string& prefix) const {
    const auto it=materialSets.find(materialKey(folder,prefix));
    if(it==materialSets.end()) throw std::runtime_error("Material was not preloaded: "+folder.u8string());
    return it->second;
}

const GpuAssets& ResourceManager::gpu() const {
    if(!graphics) throw std::runtime_error("GPU assets were not uploaded");
    return *graphics;
}
