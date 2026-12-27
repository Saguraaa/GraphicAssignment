#pragma once
#include "Angel.h"
#include <cstdint>

// 只对索引排序，保留原始浮点深度的精度。多个实例顺序绘制，共用排序工作区。
class GaussianOrder {
    struct Item { std::uint32_t key; GLuint id; };
    std::vector<Item> values,scratch;
    std::vector<GLuint> ids;
public:
    const std::vector<GLuint>& sort(const std::vector<glm::vec3>& centers,glm::vec3 viewZ);
};
