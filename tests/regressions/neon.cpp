#include <arm_neon.h>
#include <cstring>
int main() {
    unsigned char bytes[18]{1, 2, 3, 4}, out[18]{};
    vst1q_u8(out + 1, vld1q_u8(bytes + 1));
    if (std::memcmp(bytes + 1, out + 1, 16))
        return 1;
    int32_t data[4]{1, -2, 3, 4};
    int64_t wide[2]{};
    vst1q_s64(wide, vreinterpretq_s64_s32(vld1q_s32(data)));
    return std::memcmp(data, wide, 16) != 0;
}
