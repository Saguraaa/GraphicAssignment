#pragma once
#include "render/Angel.h"
#include <memory>

// 外部文件与 GLB 内嵌图片在上传阶段共用同一套纹理缓存。
struct TextureSource {
    fs::path file;
    std::shared_ptr<const std::vector<unsigned char>> bytes;
    bool empty() const { return file.empty() && !bytes; }
};

struct PBRMaterial {
    glm::vec3 baseColor{1};
    float roughness=1, metallic=0, normalScale=1, occlusionStrength=1;
    TextureSource baseColorMap, normalMap, metallicRoughnessMap, aoMap, roughnessMap, metallicMap;
    TextureSource smoothnessMap, heightMap, edgeMap, opacityMap;
    float alphaCutoff=0; // 叶片使用原作者的独立遮罩，0 表示整个表面不透明
    float heightTexels=0; // 高度从 0 到 1 对应多少纹素的落差
};

struct MeshMaterial : PBRMaterial {
    // 将一套 PBR 赋给材质槽时，只替换表面参数，保留 Blender 槽名和双面设置。
    using PBRMaterial::operator=;
    std::string name;
    bool doubleSided=false;
};
