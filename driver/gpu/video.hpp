#pragma once
#include <cstdint>
#include <vector>

namespace gpu {

bool video_create_decoder(uint32_t id, uint32_t profile, uint32_t width, uint32_t height);
void video_destroy_decoder(uint32_t id);
bool video_decode_frame(uint32_t id,
                        const void* pic_params, uint32_t pic_size,
                        const void* qmatrix, uint32_t qm_size,
                        const void* bitstream, uint32_t bit_size,
                        uint32_t out_w, uint32_t out_h,
                        std::vector<uint8_t>& rgba_out);

}  // namespace gpu
