#include "render/Renderer.h"
#include "app/CampusControls.h"
#include <memory>

namespace {
std::unique_ptr<ResourceManager> resources;
std::unique_ptr<Renderer> renderer;
std::unique_ptr<CampusControls> controls;
GLFWcursor* hand=nullptr;
int menuFrames=0;
constexpr char title[] = "Canghai Campus";

void init(const fs::path& root,bool compatibility) {
    // 先加载资源与着色器，再装配校园，最后绑定交互。
    resources=std::make_unique<ResourceManager>(root/"assets");
    resources->preloadCampus();
    resources->upload(!compatibility);
    renderer=std::make_unique<Renderer>();
    renderer->init(buildCampus(*resources),*resources);
    controls=std::make_unique<CampusControls>(renderer->layout(),resources->gpu(),renderer->hasGI());
}

// 漫游采用 GLFW 的相对位移。菜单绘制在帧缓冲上，指针坐标需按实际像素比换算。
void cursor_callback(GLFWwindow* window,double x,double y) {
    if(!controls->paused()) {
        controls->cursor(x,y);
        return;
    }
    int w,h,fw,fh;
    glfwGetWindowSize(window,&w,&h);
    glfwGetFramebufferSize(window,&fw,&fh);
    if(w<=0 || h<=0 || fw<=0 || fh<=0) return;
    controls->resize(fw,fh);
    controls->cursor(x*fw/w,y*fh/h);
    glfwSetCursor(window,controls->pointing() ? hand : nullptr);
}

void syncPointer(GLFWwindow* window) {
    controls->resetPointer();
    glfwSetCursor(window,nullptr);
    glfwSetInputMode(window,GLFW_CURSOR,controls->paused() ? GLFW_CURSOR_NORMAL : GLFW_CURSOR_DISABLED);
    if(controls->paused()) {
        double x,y;
        glfwGetCursorPos(window,&x,&y);
        cursor_callback(window,x,y);
    }
    // 切回相对模式后丢弃首个位移，避免把菜单内最后的坐标当作视角偏移。
    else controls->resetPointer();
}

void bindControls(GLFWwindow* window) {
    hand=glfwCreateStandardCursor(GLFW_HAND_CURSOR);
    glfwSetWindowSizeLimits(window,640,450,GLFW_DONT_CARE,GLFW_DONT_CARE);
    glfwSetCursorPosCallback(window,cursor_callback);
    glfwSetKeyCallback(window,[](GLFWwindow* w,int key,int,int action,int mods) {
        menuFrames=0;
        const bool paused=controls->paused();
        controls->key(key,action,mods);
        if(paused!=controls->paused()) syncPointer(w);
    });
    glfwSetMouseButtonCallback(window,[](GLFWwindow* w,int button,int action,int) {
        if(button!=GLFW_MOUSE_BUTTON_LEFT || !controls->paused()) return;
        menuFrames=0;
        double x,y;
        glfwGetCursorPos(w,&x,&y);
        cursor_callback(w,x,y);
        controls->click(action==GLFW_PRESS);
        if(!controls->paused()) syncPointer(w);
        else glfwSetCursor(w,controls->pointing() ? hand : nullptr);
    });
    glfwSetWindowFocusCallback(window,[](GLFWwindow*,int){ controls->resetPointer(); });
    glfwSetFramebufferSizeCallback(window,[](GLFWwindow*,int,int){ menuFrames=0; });
    syncPointer(window);
    std::cout<<"WASD walk | Space jump | Hold C crouch | F inspect / sit / return | V first / third person\n"
               "T run / pause time | J/L azimuth | I/K elevation | Esc settings\n";
}

void update(GLFWwindow* window,double dt) {
    auto down=[window](int key) { return glfwGetKey(window,key)==GLFW_PRESS ? 1 : 0; };
    controls->update(dt,float(down(GLFW_KEY_D)-down(GLFW_KEY_A)),float(down(GLFW_KEY_W)-down(GLFW_KEY_S)),
                     down(GLFW_KEY_C)!=0,float(down(GLFW_KEY_L)-down(GLFW_KEY_J)),float(down(GLFW_KEY_I)-down(GLFW_KEY_K)));
}

int run(const fs::path& root,bool compatibility) {
    glfwSetErrorCallback([](int,const char* text){std::cerr<<text<<"\n";});
    if(!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,compatibility ? 3 : 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
    int w=1440,h=810;
    auto* window=glfwCreateWindow(w,h,title,nullptr,nullptr);
    if(!window && !compatibility) {
        compatibility=true;
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);
        window=glfwCreateWindow(w,h,title,nullptr,nullptr);
    }
    if(!window) { glfwTerminate(); return 1; }
    glfwMakeContextCurrent(window);
    int result=0;
    try {
        if(!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) throw std::runtime_error("GLAD failed");
        std::clog<<glGetString(GL_RENDERER)<<" | "<<glGetString(GL_VERSION)<<std::endl;
        glfwSwapInterval(1);
        init(root,compatibility);
        bindControls(window);
        double last=glfwGetTime();
        while(!glfwWindowShouldClose(window)) {
            glfwPollEvents();
            glfwGetFramebufferSize(window,&w,&h);
            if(glfwWindowShouldClose(window)) break;
            if(w<=0 || h<=0 || !glfwGetWindowAttrib(window,GLFW_FOCUSED)) {
                glfwWaitEvents();
                last=glfwGetTime();
                continue;
            }
            const double now=glfwGetTime();
            controls->resize(w,h);
            update(window,now-last);
            RenderSettings settings;
            const Frame frame=controls->frame(w,h,settings);
            last=now;
            renderer->display(frame,settings);
            controls->drawOverlay();
            glfwSwapBuffers(window);
            // 菜单内等待光照历史稳定后按事件重绘，避免闲置时持续占满 GPU。
            if(controls->paused() && ++menuFrames>=24) {
                glfwWaitEvents();
                last=glfwGetTime();
            }
        }
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<"\n";
        result=1;
    }
    if(hand) glfwDestroyCursor(hand);
    controls.reset();
    renderer.reset();
    resources.reset(); // 必须先释放 GPU 资产，再销毁窗口和 GL 上下文
    glfwDestroyWindow(window);
    glfwTerminate();
    return result;
}
}

#ifdef _WIN32
int wmain(int argc,wchar_t** argv) {
#else
int main(int argc,char** argv) {
#endif
    try {
        const bool compatibility=argc==2 && fs::path(argv[1])=="--gl33";
        if(argc!=1 && !compatibility) {
            std::cerr<<"Usage: Campus [--gl33]\n";
            return 1;
        }
        return run(fs::absolute(argv[0]).parent_path(),compatibility);
    } catch(const std::exception& e) { std::cerr<<e.what()<<"\n"; return 1; }
}
