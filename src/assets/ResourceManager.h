#pragma once
#include "GltfLoader.h"
#include "GaussianCloud.h"
#include "GpuAssets.h"
#include <deque>
#include <map>

// 一个运行场景持有一个资源库，先预加载，再上传，最后以 const 引用装配场景。
// deque 和 map 保证注册其他资产时，已返回的引用仍然有效。
class ResourceManager {
    fs::path root;
    std::deque<Model> models;
    std::map<std::string,size_t> names;
    std::map<fs::path,size_t> loaded;
    using MaterialKey=std::pair<fs::path,std::string>;
    std::map<MaterialKey,PBRMaterial> materialSets;
    std::map<std::string,GaussianModel> clouds;
    TextureSource menuTexture;
    int nextPart=0;
    bool ready=false;
    std::unique_ptr<GpuAssets> graphics;

    MaterialKey materialKey(const fs::path& folder,const std::string& prefix) const;
    void requireLoading() const;
    Model& add(const std::string& name,Model model);
    Model& mesh(const std::string& name,TriMesh geometry);
    void loadGaussian(const std::string& name,const fs::path& directory,bool withProxy=false);
    void preloadPlayer();
public:
    explicit ResourceManager(const fs::path& assets):root(assets) {}
    ResourceManager(const ResourceManager&)=delete;
    ResourceManager& operator=(const ResourceManager&)=delete;

    void preloadCampus();
    void upload(bool allowGI=true); // 需要当前 OpenGL 上下文。

    // 导入阶段专用。所有文件读取在场景装配前完成。
    Model& glb(const fs::path& relative,const std::string& name={});
    const PBRMaterial& loadPBR(const fs::path& folder,const std::string& prefix={});
    const PBRMaterial& loadPBR(const char* folder,const std::string& prefix={}) {
        return loadPBR(fs::u8path(folder),prefix);
    }
    TextureSource texture(const fs::path& relative) const;

    // 只查已注册的资源，缺失时报错，不会隐式读取文件。
    const Model& model(const std::string& name) const;
    const GaussianModel& gaussian(const std::string& name) const;
    const PBRMaterial& material(const fs::path& folder,const std::string& prefix={}) const;
    const PBRMaterial& material(const char* folder,const std::string& prefix={}) const {
        return material(fs::u8path(folder),prefix);
    }
    const std::deque<Model>& allModels() const { return models; }
    const GpuAssets& gpu() const;
};
