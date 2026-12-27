#pragma once
#include "Material.h"

// 返回的纹理由资源管理器的 GpuAssets 统一释放。
GLuint uploadTexture(const TextureSource& source, GLint format);
