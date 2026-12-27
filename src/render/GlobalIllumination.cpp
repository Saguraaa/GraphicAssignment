#include "GlobalIllumination.h"
#include <algorithm>

namespace {
constexpr int cacheEntries=1<<18;
constexpr GLenum targets[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1,GL_COLOR_ATTACHMENT2,GL_COLOR_ATTACHMENT3};
const float black[4]={};

void arrayTexture(GLuint id,int w,int h,int layers,GLenum format=GL_RGBA16F) {
    glBindTexture(GL_TEXTURE_2D_ARRAY,id);
    glTexImage3D(GL_TEXTURE_2D_ARRAY,0,format,w,h,layers,0,GL_RGBA,GL_FLOAT,nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}
void bind(int unit,GLuint texture) {
    glActiveTexture(GL_TEXTURE0+unit);
    glBindTexture(GL_TEXTURE_2D_ARRAY,texture);
}
void clearColors() {
    glDrawBuffers(4,targets);
    for(int i=0;i<4;++i) glClearBufferfv(GL_COLOR,i,black);
}
void checkFramebuffer() {
    if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Incomplete GI G-buffer");
}
void dispatch(GLuint dst,int x,int y,int layers=2) {
    glBindImageTexture(0,dst,0,layers>1,0,GL_WRITE_ONLY,GL_RGBA16F);
    glDispatchCompute(x,y,layers);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT|GL_SHADER_STORAGE_BARRIER_BIT|
                    GL_SHADER_IMAGE_ACCESS_BARRIER_BIT|GL_FRAMEBUFFER_BARRIER_BIT);
}
struct Uniforms {
    GLuint program;
    GLint location(const char* key) const {return glGetUniformLocation(program,key);}
    void set(const char* k,int x) const {glUniform1i(location(k),x);}
    void set(const char* k,float x) const {glUniform1f(location(k),x);}
    void set(const char* k,glm::ivec2 v) const {glUniform2i(location(k),v.x,v.y);}
    void set(const char* k,glm::vec3 v) const {glUniform3fv(location(k),1,glm::value_ptr(v));}
    void set(const char* k,glm::vec4 v) const {glUniform4fv(location(k),1,glm::value_ptr(v));}
    void set(const char* k,const glm::mat3& m) const {glUniformMatrix3fv(location(k),1,GL_FALSE,glm::value_ptr(m));}
    void set(const char* k,const glm::mat4& m) const {glUniformMatrix4fv(location(k),1,GL_FALSE,glm::value_ptr(m));}
};

bool sameScene(const RenderSettings& a,const RenderSettings& b) {
    const auto& x=a.gi;
    const auto& y=b.gi;
    return a.shadows==b.shadows && a.gaussianShadow==b.gaussianShadow && a.studio==b.studio &&
           a.grassBlades==b.grassBlades &&
           a.inspected==b.inspected && a.inspectionTransform==b.inspectionTransform &&
           a.player.present==b.player.present && a.player.visible==b.player.visible &&
           x.bounces==y.bounces && x.screenTrace==y.screenTrace &&
           x.meshReturn==y.meshReturn && x.gaussianReturn==y.gaussianReturn && x.splatMaterial==y.splatMaterial &&
           x.panelCenter==y.panelCenter && x.panelU==y.panelU && x.panelV==y.panelV &&
           x.panelRadiance==y.panelRadiance;
}
} // namespace

bool GlobalIllumination::enabled(const RenderSettings& settings) const {
    return assets && settings.gi.view!=GIView::Legacy && settings.mode==DisplayMode::PBR &&
           settings.meshView==MeshView::PBR;
}

void GlobalIllumination::init(const GpuAssets& gpu) {
    assets=gpu.transport.get();
    if(!assets) return;
    glGenFramebuffers(1,&raster);
    glGenFramebuffers(1,&resolved);
    glGenRenderbuffers(4,samples.data());
    glGenRenderbuffers(1,&meshDepth);
    glGenTextures(4,layers.data());
    glGenTextures(2,probes);
    glGenTextures(1,&glossy);
    glGenTextures(1,&depthPyramid);
    glGenTextures(1,&lightGrid);
    arrayTexture(lightGrid,256,24,2,GL_RGBA32F);
    glBindTexture(GL_TEXTURE_2D_ARRAY,0);
    glGenTextures(2,history);
    glGenBuffers(2,cache);
    for(GLuint id:cache) {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER,id);
        glBufferData(GL_SHADER_STORAGE_BUFFER,cacheEntries*5*sizeof(GLuint),nullptr,GL_DYNAMIC_COPY);
    }
    glBindBuffer(GL_SHADER_STORAGE_BUFFER,0);
}

void GlobalIllumination::resize(int w,int h,GLuint depth) {
    if(width==w && height==h) return;
    width=w;
    height=h;
    // Roughly constant angular density. The 810p and 1080p windows have
    // the same field of view. Rasterization and final shading are full-size.
    tile=std::max(12,(h+67)/68);
    grid={(w+tile-1)/tile,(h+tile-1)/tile};
    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER,raster);
    for(int i=0;i<4;++i) {
        glBindRenderbuffer(GL_RENDERBUFFER,samples[i]);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER,4,GL_RGBA16F,w,h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,targets[i],GL_RENDERBUFFER,samples[i]);
        arrayTexture(layers[i],w,h,2,i==3 ? GL_RGBA32F : GL_RGBA16F);
    }
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
    checkFramebuffer();
    glBindRenderbuffer(GL_RENDERBUFFER,meshDepth);
    glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,w,h);
    glBindFramebuffer(GL_FRAMEBUFFER,resolved);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,meshDepth);
    for(GLuint id:probes) arrayTexture(id,grid.x,grid.y,14);
    for(GLuint id:{glossy,history[0],history[1]}) arrayTexture(id,(w+1)/2,(h+1)/2,8);
    padded={(w+31)&~31,(h+31)&~31};
    glBindTexture(GL_TEXTURE_2D,depthPyramid);
    for(int level=0;level<=5;++level)
        glTexImage2D(GL_TEXTURE_2D,level,GL_R32F,padded.x>>level,padded.y>>level,0,GL_RED,GL_FLOAT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,5);
    glBindTexture(GL_TEXTURE_2D,0);
    glBindTexture(GL_TEXTURE_2D_ARRAY,0);
    valid=false;
}

void GlobalIllumination::begin(const Frame& frame,GLuint depth) {
    resize(frame.width,frame.height,depth);
    glBindFramebuffer(GL_FRAMEBUFFER,raster);
    clearColors();
    glClear(GL_DEPTH_BUFFER_BIT);
}

void GlobalIllumination::nextLayer() {
    glBindFramebuffer(GL_FRAMEBUFFER,resolved);
    for(int i=0;i<4;++i)
        glFramebufferTextureLayer(GL_FRAMEBUFFER,targets[i],layers[i],0,0);
    checkFramebuffer();
    glBindFramebuffer(GL_READ_FRAMEBUFFER,raster);
    for(GLenum target:targets) {
        glReadBuffer(target);
        glDrawBuffer(target);
        GLbitfield flags=GL_COLOR_BUFFER_BIT;
        if(target==targets[0]) flags|=GL_DEPTH_BUFFER_BIT;
        glBlitFramebuffer(0,0,width,height,0,0,width,height,flags,GL_NEAREST);
    }
    // Gaussian footprints are already low-pass filtered analytically. Blend
    // into the full-resolution layer once, against the mesh depth. The linear
    // depth channel stays 32-bit, with half floats for normal, albedo and HDR.
    glBindFramebuffer(GL_FRAMEBUFFER,resolved);
    for(int i=0;i<4;++i)
        glFramebufferTextureLayer(GL_FRAMEBUFFER,targets[i],layers[i],0,1);
    clearColors();
}

void GlobalIllumination::solve(const Scene& scene,const Frame& frame,const RenderSettings& settings,
                               const Lighting& light,glm::vec4 studioFloor,const glm::mat4& studioSun,GLuint result) {
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    rays.update(*assets,scene,settings);
    rays.bind(*assets);
    const auto& gi=settings.gi;
    const auto sun=settings.sun.direction();
    const auto power=settings.sun.energy();
    // 日轨缓慢移动时保留短历史。手动跳时、灯光突变和模式变化沿用完整失效检查。
    const bool steady=previous.sun.intensity==settings.sun.intensity &&
        (settings.sun.intensity==0.f || previous.sun.direction()==sun) &&
        previous.sun.twilight==settings.sun.twilight &&
        previous.gi.environment==gi.environment && previous.gi.lampPower==gi.lampPower;
    const bool gradual=gi.dayCycle && previous.gi.dayCycle &&
        glm::distance(previous.sun.direction(),sun)<.012f &&
        glm::distance(previous.sun.energy(),power)<.24f &&
        std::abs(previous.sun.twilight-settings.sun.twilight)<.09f &&
        std::abs(previous.gi.environment-gi.environment)<.045f &&
        std::abs(previous.gi.lampPower-gi.lampPower)<.32f;
    const bool reuse=valid && gi.accumulate && (steady || gradual) && sameScene(previous,settings) &&
                     glm::distance(previousEye,frame.eye)<1.5f && floor==studioFloor;
    // Only the secondary-light budget follows the camera. Never rescale the
    // full-resolution mesh/splat buffers. Restore dense sampling on stopping.
    const bool moving=valid && gi.accumulate && (previousVP!=frame.projection*frame.view ||
                      previous.inspectionTransform!=settings.inspectionTransform);
    const int stride=moving ? std::clamp((height+299)/300,2,5) : 2;
    const int spacing=moving ? std::max(tile,(height+51)/52) : tile;
    const glm::ivec2 activeGrid((width+spacing-1)/spacing,(height+spacing-1)/spacing);
    const int directions=moving ? 8 : 16;
    if(!reuse) phase=0;
    const int last=current;
    current=1-current;
    glBindBuffer(GL_SHADER_STORAGE_BUFFER,cache[current]);
    const GLuint zero=0;
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
    glClearBufferData(GL_SHADER_STORAGE_BUFFER,GL_R32UI,GL_RED_INTEGER,GL_UNSIGNED_INT,&zero);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER,5,cache[last]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER,6,cache[current]);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER,0);
    bind(0,layers[1]);
    bind(1,layers[2]);
    bind(2,layers[3]);
    bind(3,layers[0]);
    bind(7,light.splats.transmission);
    int lightCount=gi.lampPower>0.f ? rays.emitterCount() : 0;
    if(lightCount) {
        glUseProgram(assets->lightProgram);
        Uniforms gridProgram{assets->lightProgram};
        gridProgram.set("eye",frame.eye);
        gridProgram.set("phase",phase);
        gridProgram.set("lightCount",lightCount);
        glBindImageTexture(0,lightGrid,0,GL_TRUE,0,GL_WRITE_ONLY,GL_RGBA32F);
        glDispatchCompute(2,6,16);
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
    }
    bind(9,lightGrid);
    bool useScreen=gi.screenTrace && !settings.studio;
    if(useScreen) {
        glActiveTexture(GL_TEXTURE8);
        glBindTexture(GL_TEXTURE_2D,depthPyramid);
        glUseProgram(assets->depthProgram);
        Uniforms depth{assets->depthProgram};
        depth.set("resolution",glm::ivec2(width,height));
        for(int level=0;level<=5;++level) {
            depth.set("level",level);
            glBindImageTexture(0,depthPyramid,level,GL_FALSE,0,GL_WRITE_ONLY,GL_R32F);
            glDispatchCompute(((padded.x>>level)+7)/8,((padded.y>>level)+7)/8,1);
            glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT|GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        }
    }
    glm::mat3 viewRays=glm::mat3(glm::inverse(frame.view));
    viewRays[0]/=frame.projection[0][0];
    viewRays[1]/=frame.projection[1][1];
    viewRays[2]*=-1.f;
    auto setup=[&](GLuint program) {
        glUseProgram(program);
        Uniforms u{program};
        u.set("resolution",glm::ivec2(width,height));
        u.set("probeSize",activeGrid);
        u.set("spacing",spacing);
        u.set("previousSpacing",previousSpacing);
        u.set("sampleStride",stride);
        u.set("previousStride",previousStride);
        u.set("directionCount",directions);
        u.set("phase",phase);
        u.set("canReuse",int(reuse));
        u.set("changingSky",int(!steady));
        u.set("previousVP",previousVP);
        u.set("eye",frame.eye);
        u.set("viewRays",viewRays);
        u.set("studio",int(settings.studio));
        u.set("studioFloor",studioFloor);
        u.set("toSun",sun);
        u.set("sunEnergy",power);
        u.set("environment",gi.environment);
        u.set("twilight",settings.sun.twilight);
        u.set("lampPower",gi.lampPower);
        u.set("lightCount",lightCount);
        u.set("fixtureCount",gi.lampPower>0.f ? rays.lampCount() : 0);
        return u;
    };
    auto trace=[&](GLuint program) {
        auto u=setup(program);
        u.set("screenTrace",int(useScreen));
        u.set("clipFromWorld",frame.projection*frame.view);
        u.set("topSize",rays.count());
        u.set("cloudCount",rays.cloudCount());
        u.set("bounces",std::clamp(gi.bounces,1,4));
        u.set("shadows",int(settings.shadows));
        u.set("gaussianShadow",int(settings.gaussianShadow));
        u.set("meshReturn",gi.meshReturn);
        u.set("gaussianReturn",gi.gaussianReturn);
        u.set("splatMaterial",gi.splatMaterial);
        u.set("panelCenter",gi.panelCenter);
        u.set("panelU",gi.panelU);
        u.set("panelV",gi.panelV);
        u.set("panelRadiance",gi.panelRadiance);
        return u;
    };

    bind(5,probes[last]);
    trace(assets->probeProgram);
    const int perGroup=32/directions;
    dispatch(probes[current],(activeGrid.x+perGroup-1)/perGroup,activeGrid.y);

    auto reflection=trace(assets->glossyProgram);
    float receiverY[GaussianShadows::capacity]{};
    int count=0;
    for(int id:scene.gaussianNodes) {
        if(settings.studio && id!=(settings.inspected>=0 ? settings.inspected : scene.sculpture)) continue;
        if(count==GaussianShadows::capacity) break;
        receiverY[count++]=settings.studio ? studioFloor.y : scene.nodes[id].world[3].y;
    }
    glUniform1fv(reflection.location("receiverY[0]"),count,receiverY);
    const int gx=(width+stride*8-1)/(stride*8),gy=(height+stride*8-1)/(stride*8);
    dispatch(glossy,gx,gy);
    bind(5,glossy);
    bind(6,history[last]);
    setup(assets->filterProgram);
    dispatch(history[current],gx,gy);

    bind(5,probes[current]);
    bind(6,history[current]);
    auto combine=setup(assets->resolveProgram);
    combine.set("giView",int(gi.view));
    combine.set("studioSun",studioSun);
    combine.set("studioLayer",light.splats.isolated);
    combine.set("floorShadow",int(settings.shadows && settings.gaussianShadow &&
                                  light.splats.isolated>=0 && light.splats.isolated<light.splats.count));
    dispatch(result,(width+7)/8,(height+7)/8,1);
    glBindImageTexture(0,0,0,GL_FALSE,0,GL_WRITE_ONLY,GL_RGBA16F);
    glUseProgram(0);
    glActiveTexture(GL_TEXTURE8);
    glBindTexture(GL_TEXTURE_2D,0);
    for(int unit=9;unit>=0;--unit) bind(unit,0);
    previousSpacing=spacing;
    previousStride=stride;
    previous=settings;
    previousVP=frame.projection*frame.view;
    previousEye=frame.eye;
    floor=studioFloor;
    valid=gi.accumulate;
    phase=(phase+1)&4095;
}

GlobalIllumination::~GlobalIllumination() {
    if(!assets) return;
    glDeleteFramebuffers(1,&raster);
    glDeleteFramebuffers(1,&resolved);
    glDeleteRenderbuffers(4,samples.data());
    glDeleteRenderbuffers(1,&meshDepth);
    glDeleteTextures(4,layers.data());
    glDeleteTextures(2,probes);
    glDeleteTextures(2,history);
    glDeleteTextures(1,&glossy);
    glDeleteTextures(1,&depthPyramid);
    glDeleteTextures(1,&lightGrid);
    glDeleteBuffers(2,cache);
}
