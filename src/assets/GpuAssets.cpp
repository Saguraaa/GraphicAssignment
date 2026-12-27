#include "ResourceManager.h"
#include "Texture.h"
#include <cstddef>
#include <climits>
#include <tuple>

namespace {
void uploadMeshes(GpuAssets& gpu,const std::deque<Model>& models) {
    auto& materials=gpu.materials;
    auto& parts=gpu.parts;
    auto& textures=gpu.textures;
    glActiveTexture(GL_TEXTURE0);
    // 同一文件或内嵌图片在相同颜色空间下只上传一次。0 号材质保留程序网格的顶点参数。
    using Key=std::tuple<fs::path,decltype(TextureSource::bytes),GLint>;
    std::map<Key,GLuint> cache;
    materials.emplace_back();
    size_t total=0;
    for(const auto& model:models) {
        int first=int(materials.size());
        for(const auto& m:model.materials) {
            auto& out=materials.emplace_back();
            out.color=m.baseColor;
            out.factors={m.roughness,m.metallic,m.normalScale,m.occlusionStrength};
            out.doubleSided=m.doubleSided;
            out.heightTexels=m.heightTexels;
            out.alphaCutoff=m.alphaCutoff;
            if(!m.smoothnessMap.empty() && !m.roughnessMap.empty())
                throw std::runtime_error("Choose roughness or smoothness for "+m.name);
            const bool smooth=!m.smoothnessMap.empty();
            if(smooth) out.mask|=256;
            const TextureSource* maps[]={&m.baseColorMap,&m.normalMap,&m.metallicRoughnessMap,
                                         &m.aoMap,smooth ? &m.smoothnessMap : &m.roughnessMap,
                                         &m.metallicMap,&m.heightMap,&m.edgeMap,&m.opacityMap};
            for(int i=0;i<9;++i) {
                const auto& src=*maps[i];
                if(src.empty()) continue;
                // glTF 的合并图可能同时用于 AO，保留 RGB 以复用同一张纹理。
                const GLint format=i==0 ? GL_SRGB8_ALPHA8 : (i<3 || (i==3 && (src.bytes || src.file==m.metallicRoughnessMap.file)) ? GL_RGBA8 : GL_R8);
                auto& id=cache[{src.file,src.bytes,format}];
                if(!id) {
                    id=uploadTexture(src,format);
                    textures.push_back(id);
                }
                out.maps[i]=id;
                out.mask|=i==8 ? 512 : (1<<i);
            }
        }
        for(const auto& part:model.parts) {
            const int mat=part.material<0 ? 0 : first+part.material;
            if(materials.at(mat).mask && !part.mesh.hasUV)
                throw std::runtime_error("Missing UVs for "+model.materials.at(part.material).name);
            const auto n=part.mesh.vertices.size();
            if(n>INT_MAX-total) throw std::runtime_error("Mesh vertex limit exceeded");
            glm::vec3 lower(0),upper(0);
            if(n) lower=upper=part.mesh.vertices[0].position;
            for(const auto& v:part.mesh.vertices) {
                lower=glm::min(lower,v.position);
                upper=glm::max(upper,v.position);
            }
            parts.push_back({GLint(total),GLsizei(n),mat,(lower+upper)*.5f,(upper-lower)*.5f});
            total+=n;
        }
    }
    glGenVertexArrays(1,&gpu.meshVAO);
    glBindVertexArray(gpu.meshVAO);
    glGenBuffers(1,&gpu.meshVBO);
    glBindBuffer(GL_ARRAY_BUFFER,gpu.meshVBO);
    glBufferData(GL_ARRAY_BUFFER,total*sizeof(MeshVertex),nullptr,GL_STATIC_DRAW);
    size_t offset=0;
    for(const auto& model:models) for(const auto& part:model.parts) {
        const auto bytes=part.mesh.vertices.size()*sizeof(MeshVertex);
        glBufferSubData(GL_ARRAY_BUFFER,offset,bytes,part.mesh.vertices.data());
        offset+=bytes;
    }
    auto attribute=[](GLuint slot, GLint size, size_t offset) {
        glEnableVertexAttribArray(slot);
        glVertexAttribPointer(slot,size,GL_FLOAT,GL_FALSE,sizeof(MeshVertex),reinterpret_cast<void*>(offset));
    };
    attribute(0,3,offsetof(MeshVertex,position));
    attribute(1,3,offsetof(MeshVertex,normal));
    attribute(2,3,offsetof(MeshVertex,color));
    attribute(3,2,offsetof(MeshVertex,roughness));
    attribute(4,1,offsetof(MeshVertex,finish));
    attribute(5,2,offsetof(MeshVertex,uv));
    attribute(6,4,offsetof(MeshVertex,tangent));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER,0);
}

void uploadCloud(GpuAssets::Cloud& out,const GaussianCloud& cloud,const std::string& name) {
    GLint capacity=0;
    glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE,&capacity);
    if(cloud.texels.size()>size_t(capacity))
        throw std::runtime_error("GL_MAX_TEXTURE_BUFFER_SIZE too small for "+name);
    glGenBuffers(1,&out.buffer);
    glBindBuffer(GL_TEXTURE_BUFFER,out.buffer);
    glBufferData(GL_TEXTURE_BUFFER,cloud.texels.size()*sizeof(glm::vec4),cloud.texels.data(),GL_STATIC_DRAW);
    glGenTextures(1,&out.texture);
    glBindTexture(GL_TEXTURE_BUFFER,out.texture);
    glTexBuffer(GL_TEXTURE_BUFFER,GL_RGBA32F,out.buffer);
    glBindTexture(GL_TEXTURE_BUFFER,0);
    glBindBuffer(GL_TEXTURE_BUFFER,0);
}

void uploadProxy(GpuAssets::Gaussian& out,const ShadowProxy& proxy) {
    if(proxy.indices.empty()) return;
    out.indexCount = static_cast<GLsizei>(proxy.indices.size());
    glGenVertexArrays(1, &out.proxyVAO);
    glBindVertexArray(out.proxyVAO);
    glGenBuffers(1, &out.positions);
    glBindBuffer(GL_ARRAY_BUFFER, out.positions);
    glBufferData(GL_ARRAY_BUFFER, proxy.xyz.size() * sizeof(float), proxy.xyz.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glGenBuffers(1, &out.elements);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, out.elements);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, proxy.indices.size() * sizeof(GLuint),
                 proxy.indices.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}
} // namespace

void ResourceManager::upload(bool allowGI) {
    if(!ready || graphics) throw std::runtime_error("Upload once, after preloading the assets");
    auto gpu=std::make_unique<GpuAssets>();
    const auto shaders=root.parent_path()/"shaders";
    const auto dir=shaders/"raster";
    gpu->meshProgram=Angel::InitShader(dir/"pbr_vshader.glsl",dir/"pbr_fshader.glsl");
    gpu->shadowProgram=Angel::InitShader(dir/"shadow_vshader.glsl",dir/"shadow_fshader.glsl");
    gpu->outputProgram=Angel::InitShader(dir/"output_vshader.glsl",dir/"output_fshader.glsl");
    if(!menuTexture.empty()) {
        gpu->menuProgram=Angel::InitShader(dir/"menu_vshader.glsl",dir/"menu_fshader.glsl");
        gpu->menuAtlas=uploadTexture(menuTexture,GL_RGBA8);
        gpu->textures.push_back(gpu->menuAtlas);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    }
    if(!clouds.empty())
        gpu->gaussianProgram=Angel::InitShader(dir/"gs_vshader.glsl",dir/"gs_fshader.glsl");
    uploadMeshes(*gpu,models);
    gpu->gaussians.resize(clouds.size());
    for(auto& entry:clouds) {
        auto& model=entry.second;
        if(model.name=="Mecha") model.refineMecha();
        const size_t raw=model.pbr.centers.size();
        model.pbr.discardInvisible();
        model.sh3.discardInvisible();
        std::clog<<model.name<<" active PBR "<<model.pbr.centers.size()<<" of "<<raw<<'\n';
        auto& out=gpu->gaussians.at(model.index);
        uploadCloud(out.pbr,model.pbr,model.name);
        uploadCloud(out.sh3,model.sh3,model.name);
        uploadProxy(out,model.proxy);
    }
    if(allowGI && GLAD_GL_VERSION_4_3 && !clouds.empty()) {
        gpu->transport=std::make_unique<TransportAssets>();
        gpu->transport->upload(*gpu,models,clouds,shaders/"gi");
    }
    if(glGetError()!=GL_NO_ERROR) throw std::runtime_error("GPU asset upload failed");
    graphics=std::move(gpu);
    // 排序只读中心。上传成功后释放大块打包数据，保留模型、材质及稳定引用。
    for(auto& entry:clouds) {
        auto& model=entry.second;
        std::vector<glm::vec4>().swap(model.pbr.texels);
        std::vector<glm::vec4>().swap(model.sh3.texels);
        model.proxy={};
    }
}

GpuAssets::~GpuAssets() {
    for(const auto& asset:gaussians) {
        for(const auto& cloud:{asset.pbr,asset.sh3}) {
            glDeleteTextures(1,&cloud.texture);
            glDeleteBuffers(1,&cloud.buffer);
        }
        glDeleteVertexArrays(1,&asset.proxyVAO);
        glDeleteBuffers(1,&asset.positions);
        glDeleteBuffers(1,&asset.elements);
    }
    glDeleteTextures(GLsizei(textures.size()),textures.data());
    glDeleteVertexArrays(1,&meshVAO);
    glDeleteBuffers(1,&meshVBO);
    for(GLuint p:{meshProgram,gaussianProgram,shadowProgram,outputProgram,menuProgram}) if(p) glDeleteProgram(p);
}
