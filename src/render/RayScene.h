#pragma once
#include "Angel.h"
#include <array>
#include <cstdint>
#include <deque>
#include <map>

struct Scene;
struct RenderSettings;
struct GaussianModel;
struct GpuAssets;
struct Model;

// Two levels of threaded BVHs. Every tree is stored in preorder. A miss jumps
// to 'end', the first node after this subtree, without a GPU traversal stack.
struct RayNode {
    glm::vec3 lo;
    std::uint32_t leaf;
    glm::vec3 hi;
    std::uint32_t end;
};
struct RayTree {
    glm::vec3 lo{0},hi{0};
    unsigned root=0,end=0;
};

struct TransportAssets {
    GLuint nodes=0,triangles=0,ellipsoids=0,atlas=0;
    GLuint probeProgram=0,glossyProgram=0,resolveProgram=0,filterProgram=0,depthProgram=0,lightProgram=0;
    std::vector<RayTree> parts,clouds;
    struct Emitter { glm::vec4 p,e1,e2; };
    std::vector<std::vector<Emitter>> emitters;
    void upload(const GpuAssets&,const std::deque<Model>&,const std::map<std::string,GaussianModel>&,
                const fs::path& shaderDir);
    TransportAssets()=default;
    TransportAssets(const TransportAssets&)=delete;
    TransportAssets& operator=(const TransportAssets&)=delete;
    ~TransportAssets();
};

class RayScene {
    struct Instance {
        glm::mat4 inverse;
        glm::uvec4 range; // first, end, Gaussian, node id
    };
    GLuint tree=0,instances=0,lights=0;
    int lightCount=0,fixtureCount=0;
    std::vector<RayNode> top;
    std::vector<Instance> objects;
    std::vector<glm::mat4> transforms;
    std::vector<RayTree> bounds;
    int isolation=-2;
    bool withPlayer=false;
    int splats=0;
public:
    RayScene()=default;
    RayScene(const RayScene&)=delete;
    RayScene& operator=(const RayScene&)=delete;
    ~RayScene();
    void update(const TransportAssets&,const Scene&,const RenderSettings&);
    void bind(const TransportAssets&) const;
    int lampCount() const { return fixtureCount; }
    int count() const { return int(top.size()); }
    int cloudCount() const { return splats; }
    int emitterCount() const { return lightCount; }
};
