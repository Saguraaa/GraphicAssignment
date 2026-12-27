#include "GaussianOrder.h"
#include <cstring>
#include <limits>

const std::vector<GLuint>& GaussianOrder::sort(const std::vector<glm::vec3>& centers,glm::vec3 viewZ) {
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
    const size_t n=centers.size();
    values.resize(n);
    scratch.resize(n);
    ids.resize(n);
    // 相机看向 -Z，较小的 Z 先画。把 IEEE 754 符号位折叠到无符号升序。
    constexpr unsigned bins=2048,mask=bins-1;
    GLuint offsets[3][bins]{};
    for(size_t i=0;i<n;++i) {
        const float z=glm::dot(viewZ,centers[i]);
        std::uint32_t bits;
        std::memcpy(&bits,&z,sizeof(bits));
        if(z==0) bits=0; // +0 和 -0 等价
        const auto key=bits^((bits>>31) ? 0xffffffffu : 0x80000000u);
        values[i]={key,GLuint(i)};
        ++offsets[0][key&mask];
        ++offsets[1][(key>>11)&mask];
        ++offsets[2][key>>22];
    }
    for(auto& row:offsets) {
        GLuint sum=0;
        for(auto& bucket:row) {
            const auto count=bucket;
            bucket=sum;
            sum+=count;
        }
    }
    // 三次稳定分配，等深时按原始编号排列。
    for(const auto& v:values) scratch[offsets[0][v.key&mask]++]=v;
    for(const auto& v:scratch) values[offsets[1][(v.key>>11)&mask]++]=v;
    for(const auto& v:values) ids[offsets[2][v.key>>22]++]=v.id;
    return ids;
}
