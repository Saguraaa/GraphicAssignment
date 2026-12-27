#include "Texture.h"
#include <fstream>
#include <climits>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_NO_STDIO
#include "stb_image.h"

GLuint uploadTexture(const TextureSource& source,GLint format) {
    std::vector<unsigned char> file;
    const auto label=source.bytes ? std::string("GLB image") : source.file.u8string();
    if(!source.bytes) {
        std::ifstream in(source.file,std::ios::binary|std::ios::ate);
        const std::streamoff size=in.tellg();
        if(size<=0 || size>INT_MAX) throw std::runtime_error("Invalid texture: "+label);
        file.resize(size_t(size));
        if(!in.seekg(0).read(reinterpret_cast<char*>(file.data()),size))
            throw std::runtime_error("Failed to read texture: "+label);
    }
    const auto& bytes=source.bytes ? *source.bytes : file;
    int w,h,channels;
    GLint maxSize=0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxSize);
    if(bytes.empty() || bytes.size()>INT_MAX ||
       !stbi_info_from_memory(bytes.data(),int(bytes.size()),&w,&h,&channels) ||
       w<=0 || h<=0 || w>maxSize || h>maxSize)
        throw std::runtime_error("Invalid or oversized texture: "+label);

    // glTF 的 (0,0) 对应文件第一行。保持 stb 默认行序，不翻转 UV。
    std::unique_ptr<stbi_uc,decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(bytes.data(),int(bytes.size()),&w,&h,&channels,4),stbi_image_free);
    if(!pixels) throw std::runtime_error("Cannot decode PNG/JPEG/BMP: "+label);
    GLuint id=0;
    glGenTextures(1,&id);
    glBindTexture(GL_TEXTURE_2D,id);
    glTexImage2D(GL_TEXTURE_2D,0,format,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.get());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    // 倾斜视角下保留砖缝的横向细节。没有扩展的 OpenGL 3.3 仍用三线性过滤。
    if(glfwExtensionSupported("GL_EXT_texture_filter_anisotropic") ||
       glfwExtensionSupported("GL_ARB_texture_filter_anisotropic")) {
        GLfloat limit=1;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY,&limit);
        glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_MAX_ANISOTROPY,glm::min(8.f,limit));
    }
    if(glGetError()!=GL_NO_ERROR) {
        glDeleteTextures(1,&id);
        throw std::runtime_error("Texture upload failed: "+label);
    }
    return id;
}
