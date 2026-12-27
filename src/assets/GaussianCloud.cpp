#include "GaussianCloud.h"
#include <cmath>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>

static_assert(sizeof(float) == 4 && sizeof(glm::vec4) == 16);

GaussianCloud GaussianCloud::load(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot read " + path.u8string());
    std::string line;
    if (!std::getline(file, line) || (line != "ply" && line != "ply\r"))
        throw std::runtime_error("Missing PLY header");

    // 两种资产均为小端二进制，首个 element 是仅含 float32 属性的 vertex。
    bool binary = false, vertex = false, ended = false;
    size_t count = 0;
    std::unordered_map<std::string, size_t> fields;
    while (std::getline(file, line)) {
        std::istringstream row(line);
        std::string key, type, name;
        row >> key >> type >> name;
        if (key == "end_header") { ended = true; break; }
        if (key == "format") binary = type == "binary_little_endian" && name == "1.0";
        if (key == "element") {
            vertex = type == "vertex";
            if (!count && !vertex) throw std::runtime_error("Expected vertex first");
            if (vertex) {
                std::istringstream number(name);
                if (count || !(number >> count) || !number.eof() || !count || count > 10000000)
                    throw std::runtime_error("Invalid PLY vertex count");
            }
        }
        if (key == "property" && vertex) {
            if ((type != "float" && type != "float32") || name.empty() || fields.size() >= 512)
                throw std::runtime_error("Expected float32 vertex fields");
            if (!fields.emplace(name, fields.size()).second)
                throw std::runtime_error("Duplicate PLY field " + name);
        }
    }
    if (!binary || !count || !ended)
        throw std::runtime_error("Expected binary_little_endian 1.0 PLY");

    // 一次建立字段映射。紧凑 PBR 的 alpha 和 sigma 已激活，原始 SH3 则需解码。
    const bool pbr = fields.count("alpha") != 0;
    if (pbr == (fields.count("opacity") != 0) || fields.count("base_color_0") || fields.count("f_rest_45"))
        throw std::runtime_error("Expected conventional SH3 or activated R3DG viewer PLY");
    std::vector<size_t> offsets;
    auto add = [&](const std::string& name) {
        auto it = fields.find(name);
        if (it == fields.end()) throw std::runtime_error("Missing PLY field " + name);
        offsets.push_back(it->second);
    };
    for (const char* name : {"x","y","z"}) add(name);
    if (pbr) {
        for (const char* name : {"alpha","sigma_x","sigma_y","sigma_z","qw","qx","qy","qz",
                                 "nx","ny","nz","base_r","base_g","base_b","roughness"}) add(name);
    } else {
        for (const char* name : {"opacity","scale_0","scale_1","scale_2","rot_0","rot_1","rot_2","rot_3",
                                 "f_dc_0","f_dc_1","f_dc_2"}) add(name);
        // PLY 按通道存储 3 组 15 个系数，着色器按基函数逐项读取 RGB。
        for (int k = 0; k < 15; ++k)
            for (int c = 0; c < 3; ++c) add("f_rest_" + std::to_string(c*15 + k));
    }
    auto start = file.tellg();
    file.seekg(0, std::ios::end);
    const size_t bytes = fields.size() * sizeof(float);
    if (start < 0 || file.tellg() - start < std::streamoff(count * bytes))
        throw std::runtime_error("Truncated PLY vertex data");
    file.seekg(start);

    GaussianCloud cloud;
    cloud.kind = pbr ? CloudKind::PBR : CloudKind::SH3;
    cloud.centers.reserve(count);
    cloud.texels.reserve(count * (pbr ? 5 : 19));
    std::vector<float> record(fields.size()), a(offsets.size());
    for (size_t i = 0; i < count; ++i) {
        if (!file.read(reinterpret_cast<char*>(record.data()), bytes))
            throw std::runtime_error("PLY vertex read failed");
        for (size_t k = 0; k < offsets.size(); ++k) {
            a[k] = record[offsets[k]];
            if (!std::isfinite(a[k])) throw std::runtime_error("Non-finite Gaussian parameter");
        }
        glm::vec3 center(a[0], a[1], a[2]), sigma(a[4], a[5], a[6]);
        glm::vec4 q(a[7], a[8], a[9], a[10]);
        float alpha = a[3];
        if (!pbr) {
            alpha = float(1.0 / (1.0 + std::exp(-double(alpha))));
            sigma = glm::exp(sigma);
        }
        if (alpha < 0 || alpha > 1 || glm::length(q) < 1e-12f || !std::isfinite(glm::length(q)))
            throw std::runtime_error("Invalid Gaussian opacity or quaternion");
        for (int j = 0; j < 3; ++j)
            if (sigma[j] <= 0 || !std::isfinite(sigma[j]*sigma[j]) || sigma[j]*sigma[j] == 0)
                throw std::runtime_error("Invalid Gaussian scale");
        cloud.centers.push_back(center);
        cloud.texels.emplace_back(center, alpha);
        cloud.texels.emplace_back(sigma, 0.f);
        cloud.texels.push_back(glm::normalize(q));
        if (pbr) {
            glm::vec3 n(a[11], a[12], a[13]);
            if (glm::length(n) < 1e-6f || !std::isfinite(glm::length(n)))
                throw std::runtime_error("Invalid R3DG normal");
            for (int j = 14; j < 18; ++j)
                if (a[j] < 0 || a[j] > 1) throw std::runtime_error("Invalid R3DG material");
            cloud.texels.emplace_back(glm::normalize(n), 0.f);
            cloud.texels.emplace_back(a[14], a[15], a[16], a[17]);
        } else {
            for (int j = 11; j < 11 + 16*3; j += 3)
                cloud.texels.emplace_back(a[j], a[j+1], a[j+2], 0.f);
        }
    }
    return cloud;
}

// Apply exactly the same centre-alpha cut as the fragment shader. Compact the
// matching arrays together, in order. Source PLYs and the CPU import stay intact.
void GaussianCloud::discardInvisible() {
    const size_t stride=kind==CloudKind::PBR ? 5 : 19;
    size_t dst=0;
    for(size_t src=0;src<centers.size();++src) {
        if(texels[stride*src].w<1.f/255) continue;
        if(src!=dst) {
            centers[dst]=centers[src];
            std::copy_n(texels.begin()+stride*src,stride,texels.begin()+stride*dst);
        }
        ++dst;
    }
    centers.resize(dst);
    texels.resize(dst*stride);
}

// The photographed exhibit is displayed at five metres per training unit.
// Gather local support before modifying any samples. A high major/minor ratio
// alone does not identify a spike: a flat armour panel has a tiny third axis.
void GaussianModel::refineMecha() {
    using V=glm::vec3;
    if(pbr.kind!=CloudKind::PBR || sh3.kind!=CloudKind::SH3 ||
       pbr.texels.size()!=5*pbr.centers.size() || sh3.texels.size()!=19*sh3.centers.size() ||
       pbr.centers!=sh3.centers) throw std::runtime_error("Unpaired material and SH geometry");
    struct Cell {
        V color{0},normal{0};
        float evidence=0;
    };
    struct Key {
        int x,y,z;
        bool operator==(const Key& o) const {return x==o.x && y==o.y && z==o.z;}
    };
    struct Hash {
        size_t operator()(Key key) const {
            return (unsigned(key.x)*73856093u)^(unsigned(key.y)*19349663u)^(unsigned(key.z)*83492791u);
        }
    };
    const float unit=glm::length(V(localFromPly[0]));
    std::unordered_map<Key,Cell,Hash> cells;
    cells.reserve(pbr.centers.size()/2);
    auto visitCells=[&](V p,auto&& visit) {
        const auto u=p*(unit/.085f);
        const glm::ivec3 i=glm::ivec3(glm::floor(u));
        const V f=glm::fract(u);
        for(int x=0;x<2;++x) for(int y=0;y<2;++y) for(int z=0;z<2;++z)
            visit(Key{i.x+x,i.y+y,i.z+z},(x?f.x:1-f.x)*(y?f.y:1-f.y)*(z?f.z:1-f.z));
    };
    for(size_t i=0;i<pbr.centers.size();++i) {
        const auto* v=&pbr.texels[5*i];
        if(v[0].w<.04f) continue;
        visitCells(pbr.centers[i],[&](Key key,float weight) {
            auto& c=cells[key];
            const float w=weight*v[0].w;
            c.evidence+=w;
            c.color+=w*V(v[4]);
            c.normal+=w*V(v[3]);
        });
    }
    auto sample=[&](V p) {
        Cell sum;
        visitCells(p,[&](Key key,float w) {
            const auto it=cells.find(key);
            if(it==cells.end()) return;
            sum.evidence+=it->second.evidence*w;
            sum.color+=it->second.color*w;
            sum.normal+=it->second.normal*w;
        });
        return sum;
    };
    size_t needles=0;
    for(size_t i=0;i<pbr.centers.size();++i) {
        auto* v=&pbr.texels[5*i];
        if(v[0].w<1.f/255) continue;
        const V p=pbr.centers[i],sigma=V(v[1])*unit;
        const int k=sigma.x>sigma.y ? (sigma.x>sigma.z ? 0 : 2) : (sigma.y>sigma.z ? 1 : 2);
        const float major=sigma[k],mid=std::max(sigma[(k+1)%3],sigma[(k+2)%3]);
        const float limit=std::max(.035f,9.f*mid);
        if(major>limit) {
            const auto q=v[2];
            const V d=glm::mat3_cast(glm::quat(q.x,q.y,q.z,q.w))[k]*(1.9f*major/unit);
            const float nearEnds=std::min(sample(p+d).evidence,sample(p-d).evidence);
            const float support=glm::smoothstep(.04f,1.45f,nearEnds);
            // Preserve supported antennae, bevels and wing edges. Shorten
            // only the unsupported tail, leaving centres and opacity alone.
            const float reduction=(1.f-limit/major)*.94f*(1.f-support);
            v[1][k]*=1.f-reduction;
            sh3.texels[i*19+1][k]=v[1][k];
            if(reduction>.10f) ++needles;
        }
        const Cell c=sample(p);
        if(c.evidence<.5f) continue;
        const V n=v[3],mean=c.normal/c.evidence;
        float coherence=glm::smoothstep(.45f,.92f,glm::dot(mean,n));
        float trust=coherence*glm::smoothstep(.5f,3.f,c.evidence);
        // Preserve material edges and never bake the original view lighting
        // into the albedo. Only restore bounded local colour contrast.
        V base=v[4];
        V residual=glm::clamp(base-c.color/c.evidence,V(-.12f),V(.12f));
        v[4]=glm::vec4(glm::clamp(base+.34f*trust*residual,V(0.f),V(1.f)),v[4].w);
        v[3]=glm::vec4(glm::normalize(glm::mix(n,mean,.16f*trust)),0.f);
    }
    std::clog<<"Mecha detail: "<<needles<<" unsupported long axes shortened by >10%\n";
}
