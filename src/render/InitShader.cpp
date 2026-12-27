#include "Angel.h"
#include <fstream>
#include <sstream>

// 相对当前着色器展开公共光照代码。还原 #line 后，驱动的报错行号仍对应原文件。
static void expand(const fs::path& path,std::ostringstream& buffer,int depth=0) {
    if(depth>6) throw std::runtime_error("Recursive shader include: "+path.u8string());
    std::ifstream file(path);
    if(!file) throw std::runtime_error("Cannot open "+path.u8string());
    int number=0;
    std::string line;
    while(std::getline(file,line)) {
        ++number;
        if(line.compare(0,10,"#include \"")==0 && line.back()=='"') {
            auto include=path.parent_path()/line.substr(10,line.size()-11);
            buffer<<"#line 1 "<<depth+1<<'\n';
            expand(include,buffer,depth+1);
            buffer<<"\n#line "<<number+1<<" "<<depth<<'\n';
        } else buffer<<line<<'\n';
    }
}

static GLuint compile(GLenum type,const fs::path& path) {
    std::ostringstream buffer;
    expand(path,buffer);
    std::string code = buffer.str();
    if (code.compare(0, 3, "\xef\xbb\xbf") == 0) code.erase(0, 3);
    const char* source = code.c_str();
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096]{};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        glDeleteShader(shader);
        throw std::runtime_error(path.u8string() + "\n" + log);
    }
    return shader;
}

static GLuint linkShaders(std::initializer_list<std::pair<GLenum,fs::path>> stages) {
    GLuint program = glCreateProgram();
    try {
        for (const auto& stage:stages) {
            GLuint shader = compile(stage.first,stage.second);
            glAttachShader(program, shader);
            // 已附着的对象由程序持有，解除附着或销毁程序后由驱动回收。
            glDeleteShader(shader);
        }
        glLinkProgram(program);
        GLint ok;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[4096]{};
            glGetProgramInfoLog(program, sizeof(log), nullptr, log);
            throw std::runtime_error(log);
        }
        return program;
    } catch (...) {
        glDeleteProgram(program);
        throw;
    }
}

GLuint Angel::InitShader(const fs::path& vertex,const fs::path& fragment) {
    return linkShaders({{GL_VERTEX_SHADER,vertex},{GL_FRAGMENT_SHADER,fragment}});
}

GLuint Angel::InitCompute(const fs::path& file) {
    return linkShaders({{GL_COMPUTE_SHADER,file}});
}
