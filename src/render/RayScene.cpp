#include "RayScene.h"
#include "scene/Scene.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <limits>

namespace {
using V=glm::vec3;
using U=std::uint32_t;
struct Triangle {
    glm::vec4 originU,edge1V,edge2Layer,uvEdges,diffuseEmission;
};
struct Ellipsoid {
    glm::vec4 centerOpacity,invX,invY,invZ,base; // inverse rows, normal in w
};
static_assert(sizeof(RayNode)==32 && sizeof(Triangle)==80 && sizeof(Ellipsoid)==80);

struct Box {
    V lo{std::numeric_limits<float>::max()},hi{-std::numeric_limits<float>::max()};
    void add(V a,V b) { lo=glm::min(lo,a); hi=glm::max(hi,b); }
    void add(const Box& b) { add(b.lo,b.hi); }
    float area() const {
        const auto d=hi-lo;
        return d.x*d.y+d.y*d.z+d.z*d.x;
    }
};

struct Reference {
    Box box;
    U index;
    V center() const { return .5f*(box.lo+box.hi); }
};

// Binned surface-area heuristic. Leaves contain up to four adjacent primitives.
// A single extremely long needle should not inflate a whole cluster of tiny splats.
struct Builder {
    std::vector<RayNode>& nodes;
    std::vector<Reference> refs;
    static constexpr int bins=12;
    struct Bin { Box box; int count=0; };

    U split(U first,U last,const Box& centroids) {
        int axis=-1,boundary=0;
        float best=std::numeric_limits<float>::max();
        const auto span=centroids.hi-centroids.lo;
        auto bucket=[&](const Reference& r,int dim) {
            return std::clamp(int((r.center()[dim]-centroids.lo[dim])*(bins/span[dim])),0,bins-1);
        };
        for(int d=0;d<3;++d) {
            if(span[d]<=1.e-10f) continue;
            Bin grid[bins]{};
            for(U j=first;j<last;++j) {
                auto& bin=grid[bucket(refs[j],d)];
                bin.box.add(refs[j].box);
                ++bin.count;
            }
            Box left,right;
            int count=0;
            float cost[bins]{};
            for(int i=0;i<bins-1;++i) {
                if(grid[i].count) left.add(grid[i].box);
                count+=grid[i].count;
                cost[i]=count ? count*left.area() : best;
            }
            count=0;
            for(int i=bins-1;i>0;--i) {
                if(grid[i].count) right.add(grid[i].box);
                count+=grid[i].count;
                if(!count) continue;
                float c=cost[i-1]+count*right.area();
                if(c<best) { best=c; axis=d; boundary=i; }
            }
        }
        if(axis>=0) {
            auto it=std::partition(refs.begin()+first,refs.begin()+last,
                                   [&](const Reference& r){return bucket(r,axis)<boundary;});
            U mid=U(it-refs.begin());
            if(mid>first && mid<last) return mid;
        }
        return (first+last)/2;
    }

    U build(U first,U last,U base,bool top,int depth=0) {
        const auto slot=U(nodes.size());
        nodes.emplace_back();
        Box bounds,centers;
        for(U i=first;i<last;++i) {
            bounds.add(refs[i].box);
            auto c=refs[i].center();
            centers.add(c,c);
        }
        U leaf=0;
        if(last-first<=(top ? 1u : 4u)) {
            leaf=top ? refs[first].index+1 : ((first+base)<<3)|(last-first);
        } else {
            const U mid=depth<48 ? split(first,last,centers) : (first+last)/2;
            build(first,mid,base,top,depth+1);
            build(mid,last,base,top,depth+1);
        }
        nodes[slot]={bounds.lo,leaf,bounds.hi,U(nodes.size())};
        return slot;
    }

    template<class T> RayTree append(const std::vector<T>& data,std::vector<T>& dst) {
        if(refs.empty()) return {};
        const U root=build(0,U(refs.size()),U(dst.size()),false);
        const auto& n=nodes[root];
        for(const auto& ref:refs) dst.push_back(data[ref.index]);
        refs.clear();
        return {n.lo,n.hi,root,n.end};
    }
};

template<class T> void buffer(GLuint& id,const std::vector<T>& data,GLenum usage) {
    if(!id) glGenBuffers(1,&id);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER,id);
    GLint64 capacity=0;
    glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE,&capacity);
    if(data.size()*sizeof(T)>size_t(capacity)) throw std::runtime_error("GI geometry exceeds GL_MAX_SHADER_STORAGE_BLOCK_SIZE");
    glBufferData(GL_SHADER_STORAGE_BUFFER,std::max(size_t(1),data.size())*sizeof(T),
                 data.empty() ? nullptr : data.data(),usage);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER,0);
}

RayTree buildCloud(Builder& b,const GaussianCloud& cloud,std::vector<Ellipsoid>& output) {
    std::vector<Ellipsoid> data;
    data.reserve(cloud.centers.size());
    b.refs.reserve(cloud.centers.size());
    for(size_t i=0;i<cloud.centers.size();++i) {
        const auto* v=&cloud.texels[5*i];
        const auto& q=v[2];
        const V p(v[0]),normal(v[3]);
        const auto r=glm::mat3_cast(glm::quat(q.x,q.y,q.z,q.w));
        // Inverse principal axes give the Mahalanobis metric directly. A tiny
        // numerical floor keeps near-planar splats stable in 32-bit arithmetic.
        V s=glm::max(V(v[1]),V(2.e-7f)),extent(0);
        for(int k=0;k<3;++k) {
            const auto a=r[k]*s[k];
            extent+=a*a;
        }
        // Same alpha cutoff as the rasterizer. Tighten the bound only where
        // the entire tail is guaranteed to be discarded at every angle.
        const float radius=std::sqrt(std::clamp(2.f*std::log(std::max(v[0].w*255.f,1.f)),0.f,9.f));
        extent=radius*glm::sqrt(extent)+V(2.e-6f);
        b.refs.push_back({{p-extent,p+extent},U(data.size())});
        data.push_back({v[0],{r[0]/s.x,normal.x},{r[1]/s.y,normal.y},{r[2]/s.z,normal.z},v[4]});
    }
    return b.append(data,output);
}

// Reuse mip levels from already uploaded PBR textures for secondary rays.
// RGB is decoded by the sampler. Alpha stores non-metal coverage on opaque
// surfaces or the source mask on cutout foliage (negative diffuseEmission.w).
struct Atlas {
    static constexpr int width=256;
    std::map<std::array<GLuint,5>,int> index;
    std::vector<unsigned char> pixels;

    std::vector<unsigned char> read(GLuint texture) {
        glBindTexture(GL_TEXTURE_2D,texture);
        int level=0,w=0,h=0;
        for(;;) {
            glGetTexLevelParameteriv(GL_TEXTURE_2D,level,GL_TEXTURE_WIDTH,&w);
            glGetTexLevelParameteriv(GL_TEXTURE_2D,level,GL_TEXTURE_HEIGHT,&h);
            if(std::max(w,h)<=width) break;
            ++level;
        }
        if(w<=0 || h<=0) throw std::runtime_error("Missing GI material mip level");
        std::vector<unsigned char> raw(size_t(w)*h*4),resized(width*width*4);
        glGetTexImage(GL_TEXTURE_2D,level,GL_RGBA,GL_UNSIGNED_BYTE,raw.data());
        for(int y=0;y<width;++y) for(int x=0;x<width;++x) {
            int src=((y*h/width)*w+x*w/width)*4;
            std::copy_n(raw.data()+src,4,resized.data()+(y*width+x)*4);
        }
        return resized;
    }
    int add(const GpuAssets::Material& m) {
        std::array<GLuint,5> key{m.maps[0],m.maps[5],m.maps[2],m.maps[8],GLuint(m.alphaCutoff>0)};
        if(!key[0] && !key[1] && !key[2] && !key[3]) return -1;
        auto found=index.find(key);
        if(found!=index.end()) return found->second;
        const int layer=int(index.size());
        index.emplace(key,layer);
        auto color=key[0] ? read(key[0]) : std::vector<unsigned char>(width*width*4,255);
        if(m.alphaCutoff>0) {
            if(key[3]) {
                auto mask=read(key[3]);
                for(size_t i=0;i<color.size();i+=4) color[i+3]=mask[i];
            }
        } else {
            const auto metal=key[1] || key[2] ? read(key[1] ? key[1] : key[2]) : std::vector<unsigned char>{};
            for(size_t i=0;i<color.size();i+=4)
                color[i+3]=metal.empty() ? 255 : 255-metal[i+(key[1] ? 0 : 2)];
        }
        pixels.insert(pixels.end(),color.begin(),color.end());
        return layer;
    }
    void upload(GLuint& tex) {
        glGenTextures(1,&tex);
        glBindTexture(GL_TEXTURE_2D_ARRAY,tex);
        glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_SRGB8_ALPHA8,width,width,std::max(1,int(index.size())),
                     0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.empty() ? nullptr : pixels.data());
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D_ARRAY,0);
    }
};

RayTree buildPart(Builder& b,const TriMesh& mesh,const GpuAssets::Material& m,Atlas& atlas,
                  std::vector<Triangle>& output) {
    std::vector<Triangle> data;
    const int layer=atlas.add(m);
    for(size_t i=0;i+2<mesh.vertices.size();i+=3) {
        const auto& a=mesh.vertices[i];
        const auto& c=mesh.vertices[i+1];
        const auto& d=mesh.vertices[i+2];
        auto e1=c.position-a.position,e2=d.position-a.position;
        if(glm::length(glm::cross(e1,e2))<1.e-12f) continue;
        Box box;
        box.add(a.position,a.position);
        box.add(c.position,c.position);
        box.add(d.position,d.position);
        box.lo-=V(1.e-5f); box.hi+=V(1.e-5f);
        b.refs.push_back({box,U(data.size())});
        auto tint=(a.color+c.color+d.color)*(1.f/3.f)*m.color;
        if(int(a.finish)==2) tint*=V(.8f,.94f,.71f);
        if(!m.maps[5] && !m.maps[2]) tint*=1.f-glm::clamp(a.metallic*m.factors.y,0.f,1.f);
        data.push_back({{a.position,a.uv.x},{e1,a.uv.y},{e2,float(layer)},
                        {c.uv-a.uv,d.uv-a.uv},{tint,int(a.finish)==6 ? 1.f : -m.alphaCutoff}});
    }
    return b.append(data,output);
}

Box transformed(const RayTree& tree,const glm::mat4& m) {
    V center(m*glm::vec4(.5f*(tree.lo+tree.hi),1));
    auto s=.5f*(tree.hi-tree.lo);
    V ext=glm::abs(V(m[0]))*s.x+glm::abs(V(m[1]))*s.y+glm::abs(V(m[2]))*s.z;
    return {center-ext,center+ext};
}
} // namespace

void TransportAssets::upload(const GpuAssets& gpu,const std::deque<Model>& models,
                             const std::map<std::string,GaussianModel>& assets,const fs::path& dir) {
    probeProgram=Angel::InitCompute(dir/"gi_probe.comp");
    glossyProgram=Angel::InitCompute(dir/"gi_glossy.comp");
    resolveProgram=Angel::InitCompute(dir/"gi_resolve.comp");
    filterProgram=Angel::InitCompute(dir/"gi_filter.comp");
    depthProgram=Angel::InitCompute(dir/"gi_depth.comp");
    lightProgram=Angel::InitCompute(dir/"gi_lights.comp");
    std::vector<RayNode> hierarchy;
    Builder b{hierarchy,{}};
    std::vector<Triangle> tris;
    std::vector<Ellipsoid> gs;
    Atlas materials;
    for(const auto& model:models) for(const auto& part:model.parts) {
        const auto& m=gpu.materials.at(gpu.parts.at(parts.size()).material);
        auto begin=tris.size();
        parts.push_back(buildPart(b,part.mesh,m,materials,tris));
        auto& luminous=emitters.emplace_back();
        for(auto i=begin;i<tris.size();++i) {
            const auto& t=tris[i];
            if(t.diffuseEmission.w>0)
                luminous.push_back({{V(t.originU),1.f},{V(t.edge1V),0.f},{V(t.edge2Layer),0.f}});
        }
    }
    materials.upload(atlas);
    clouds.resize(assets.size());
    for(const auto& kv:assets)
        clouds[kv.second.index]=buildCloud(b,kv.second.pbr,gs);
    buffer(nodes,hierarchy,GL_STATIC_DRAW);
    buffer(triangles,tris,GL_STATIC_DRAW);
    buffer(ellipsoids,gs,GL_STATIC_DRAW);
    std::clog<<"GI BLAS: "<<hierarchy.size()<<" nodes, "<<tris.size()<<" unique triangles, "
             <<gs.size()<<" Gaussians, "<<materials.index.size()<<" texture layers\n";
}

TransportAssets::~TransportAssets() {
    for(GLuint p:{probeProgram,glossyProgram,resolveProgram,filterProgram,depthProgram,lightProgram}) if(p) glDeleteProgram(p);
    for(GLuint b:{nodes,triangles,ellipsoids}) glDeleteBuffers(1,&b);
    glDeleteTextures(1,&atlas);
}

void RayScene::update(const TransportAssets& assets,const Scene& scene,const RenderSettings& settings) {
    static_assert(sizeof(Instance)==80);
    int target=settings.studio ? (settings.inspected>=0 ? settings.inspected : scene.sculpture) : -1;
    bool player=settings.player.present && !settings.studio;
    bool rebuild=target!=isolation || withPlayer!=player;
    if(rebuild) {
        objects.clear();
        bounds.clear();
        transforms.clear();
        isolation=target;
        withPlayer=player;
    }
    bool changed=rebuild;
    size_t i=0;
    auto add=[&](int node,const RayTree& blas,bool gs,const glm::mat4& world) {
        if(blas.root==blas.end) return;
        if(rebuild) {
            bounds.push_back(blas);
            transforms.push_back(world);
            objects.push_back({glm::inverse(world),{blas.root,blas.end,gs ? 1u : 0u,U(node)}});
        } else if(transforms.at(i)!=world) {
            transforms[i]=world;
            objects[i].inverse=glm::inverse(world);
            changed=true;
        }
        ++i;
    };
    for(int id:scene.gaussianNodes) {
        if(settings.studio && id!=target) continue;
        const auto& n=scene.nodes.at(id);
        add(id,assets.clouds.at(n.gaussian->index),true,
            settings.inspectionTransform*n.world*n.gaussian->localFromPly);
    }
    splats=int(i);
    for(int id=0;id<int(scene.nodes.size());++id) {
        if((settings.studio && id!=target) || (!player && scene.player.contains(id))) continue;
        const auto& n=scene.nodes[id];
        for(int p:n.parts)
            if(p!=scene.tuftPart) add(id,assets.parts.at(p),false,n.world);
    }
    if(!changed) return;
    if(rebuild) {
        top.clear();
        Builder b{top,{}};
        for(U k=0;k<objects.size();++k)
            b.refs.push_back({transformed(bounds[k],transforms[k]),k});
        if(!objects.empty()) b.build(0,U(objects.size()),0,true);
    } else {
        // Refit from leaves towards the root. Articulation and inspection never
        // reorder the asset BLAS or require a re-upload of the point cloud.
        for(int j=int(top.size())-1;j>=0;--j) {
            auto& n=top[j];
            if(n.leaf) {
                auto box=transformed(bounds[n.leaf-1],transforms[n.leaf-1]);
                n.lo=box.lo;
                n.hi=box.hi;
            } else {
                const auto& a=top[j+1];
                const auto& b=top[a.end];
                n.lo=glm::min(a.lo,b.lo);
                n.hi=glm::max(a.hi,b.hi);
            }
        }
    }
    buffer(tree,top,GL_STREAM_DRAW);
    buffer(instances,objects,GL_STREAM_DRAW);
    // SSBO 7 contains the ordinary emitting triangles (three vec4 each)
    // followed by the analytic lamp boxes (four vec4 each). A fixture's own
    // twelve faces remain in the geometry BVH, but are not sampled twice.
    std::vector<glm::vec4> packed;
    std::vector<int> boxes(scene.nodes.size());
    for(const auto& lamp:scene.fixtures) ++boxes.at(lamp.node);
    if(!settings.studio) for(int id=0;id<int(scene.nodes.size());++id) {
        if(!player && scene.player.contains(id)) continue;
        const auto& node=scene.nodes[id];
        if(boxes[id]) {
            int faces=0;
            for(int p:node.parts) faces+=int(assets.emitters[p].size());
            if(faces!=12*boxes[id]) throw std::runtime_error("Lamp and emitter geometry disagree");
            continue;
        }
        for(int p:node.parts) for(auto& e:assets.emitters[p]) {
            auto a=node.world*e.e1,b=node.world*e.e2;
            auto origin=node.world*e.p;
            origin.w=.5f*glm::length(glm::cross(V(a),V(b)));
            if(glm::determinant(glm::mat3(node.world))<0) std::swap(a,b);
            packed.insert(packed.end(),{origin,a,b});
        }
    }
    lightCount=int(packed.size()/3);
    fixtureCount=settings.studio ? 0 : int(scene.fixtures.size());
    if(!settings.studio) for(const auto& e:scene.fixtures) {
        const auto& world=scene.nodes.at(e.node).world;
        auto center=world*glm::vec4(e.shape.center,1);
        center.w=e.shape.sideOnly ? 1.f : 0.f;
        packed.push_back(center);
        for(int axis=0;axis<3;++axis) {
            V v=V(world[axis])*e.shape.halfSize[axis];
            packed.emplace_back(glm::normalize(v),glm::length(v));
        }
    }
    buffer(lights,packed,GL_STREAM_DRAW);
}

void RayScene::bind(const TransportAssets& assets) const {
    int slot=0;
    for(GLuint id:{assets.nodes,assets.triangles,assets.ellipsoids,tree,instances})
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER,slot++,id);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER,7,lights);
    // 光线求交与光栅化使用同一个叶片遮罩。
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D_ARRAY,assets.atlas);
    glActiveTexture(GL_TEXTURE0);
}

RayScene::~RayScene() {
    glDeleteBuffers(1,&tree);
    glDeleteBuffers(1,&instances);
    glDeleteBuffers(1,&lights);
}
