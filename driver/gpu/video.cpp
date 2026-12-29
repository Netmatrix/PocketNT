#include "video.hpp"

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace gpu {

namespace {

struct BitWriter {
    std::vector<uint8_t> bytes;
    uint8_t cur = 0;
    int bits = 0;

    void put_bit(int b) {
        cur = static_cast<uint8_t>((cur << 1) | (b & 1));
        if (++bits == 8) {
            bytes.push_back(cur);
            cur = 0;
            bits = 0;
        }
    }
    void put_bits(uint32_t val, int n) {
        for (int i = n - 1; i >= 0; --i) put_bit((val >> i) & 1);
    }
    void put_ue(uint32_t v) {
        uint32_t x = v + 1;
        int len = 0;
        for (uint32_t t = x; t; t >>= 1) ++len;
        for (int i = 0; i < len - 1; ++i) put_bit(0);
        put_bits(x, len);
    }
    void put_se(int32_t v) {
        uint32_t u = (v <= 0) ? static_cast<uint32_t>(-v) * 2u : static_cast<uint32_t>(v) * 2u - 1u;
        put_ue(u);
    }
    void finish_rbsp() {
        put_bit(1);
        while (bits != 0) put_bit(0);
    }
};

static void append_ebsp(std::vector<uint8_t>& out, uint8_t nal_header, const std::vector<uint8_t>& rbsp) {
    out.push_back(0);
    out.push_back(0);
    out.push_back(0);
    out.push_back(1);
    out.push_back(nal_header);
    int zeros = 0;
    for (uint8_t b : rbsp) {
        if (zeros >= 2 && b <= 3) {
            out.push_back(3);
            zeros = 0;
        }
        out.push_back(b);
        zeros = (b == 0) ? (zeros + 1) : 0;
    }
}

// Offsets matching Windows DXVA_PicParams_H264 (dxva.h)
struct PicParamsView {
    uint16_t width_mbs_minus1;
    uint16_t height_mbs_minus1;
    uint8_t num_ref_frames;
    uint16_t bit_fields;
    uint8_t bit_depth_luma_minus8;
    uint8_t bit_depth_chroma_minus8;
    int8_t chroma_qp_index_offset;
    int8_t second_chroma_qp_index_offset;
    int8_t pic_init_qp_minus26;
    uint8_t num_ref_idx_l0_active_minus1;
    uint8_t num_ref_idx_l1_active_minus1;
    uint8_t log2_max_frame_num_minus4;
    uint8_t pic_order_cnt_type;
    uint8_t log2_max_pic_order_cnt_lsb_minus4;
    uint8_t delta_pic_order_always_zero_flag;
    uint8_t direct_8x8_inference_flag;
    uint8_t entropy_coding_mode_flag;
    uint8_t deblocking_filter_control_present_flag;
    uint8_t redundant_pic_cnt_present_flag;
    uint8_t pic_order_present_flag;
    uint8_t constrained_intra_pred_flag;
    uint8_t weighted_pred_flag;
    uint8_t weighted_bipred_idc;
    uint8_t frame_mbs_only_flag;
    uint8_t mbaff_flag;
    uint8_t transform_8x8_mode_flag;
    uint8_t chroma_format_idc;
};

static bool parse_pic_params(const void* p, uint32_t sz, PicParamsView& v) {
    if (!p || sz < 132) return false;
    const auto* b = static_cast<const uint8_t*>(p);
    auto u16 = [&](size_t off) { uint16_t x; std::memcpy(&x, b + off, 2); return x; };
    v.width_mbs_minus1 = u16(0);
    v.height_mbs_minus1 = u16(2);
    v.num_ref_frames = b[6];
    v.bit_fields = u16(8);
    v.mbaff_flag = (v.bit_fields >> 1) & 1;
    v.chroma_format_idc = (v.bit_fields >> 4) & 3;
    v.constrained_intra_pred_flag = (v.bit_fields >> 7) & 1;
    v.weighted_pred_flag = (v.bit_fields >> 8) & 1;
    v.weighted_bipred_idc = (v.bit_fields >> 9) & 3;
    v.frame_mbs_only_flag = (v.bit_fields >> 12) & 1;
    v.transform_8x8_mode_flag = (v.bit_fields >> 13) & 1;
    v.bit_depth_luma_minus8 = b[10];
    v.bit_depth_chroma_minus8 = b[11];
    // After RefFrameList[16] (32 bytes @18..50), CurrFieldOrderCnt[2] (8 @50..58), FieldOrderCntList[16][2] (128 @58..186)?
    // Wait: let's check exact byte offsets:
    // 0: wFrameWidthInMbsMinus1 (2)
    // 2: wFrameHeightInMbsMinus1 (2)
    // 4: CurrPic (2)
    // 6: num_ref_frames (1)
    // 7: pad? No, alignment of union USHORT is 2 -> offset 8!
    // 8: wBitFields (2)
    // 10: bit_depth_luma_minus8 (1), 11: bit_depth_chroma_minus8 (1), 12: Reserved16Bits (2), 14: pad(2)? UINT StatusReportFeedbackNumber at 16 (4) -> 20
    // 20: RefFrameList[16] (16 * 2 = 32) -> 52
    // 52: CurrFieldOrderCnt[2] (8) -> 60
    // 60: FieldOrderCntList[16][2] (128) -> 188
    // 188: pic_init_qs_minus26 (1), 189: chroma_qp_index_offset (1), 190: second_chroma_qp_index_offset (1), 191: ContinuationFlag (1)
    // 192: pic_init_qp_minus26 (1), 193: num_ref_idx_l0_active_minus1 (1), 194: num_ref_idx_l1_active_minus1 (1), 195: Reserved8BitsA (1)
    // 196: FrameNumList[16] (32) -> 228
    // 228: UsedForReferenceFlags (4) -> 232
    // 232: NonExistingFrameFlags (2), 234: frame_num (2)
    // 236: log2_max_frame_num_minus4 (1), 237: pic_order_cnt_type (1), 238: log2_max_pic_order_cnt_lsb_minus4 (1), 239: delta_pic_order_always_zero_flag (1)
    // 240: direct_8x8_inference_flag (1), 241: entropy_coding_mode_flag (1), 242: pic_order_present_flag (1), 243: num_slice_groups_minus1 (1)
    // 244: slice_group_map_type (1), 245: deblocking_filter_control_present_flag (1), 246: redundant_pic_cnt_present_flag (1), 247: Reserved8BitsB (1)
    if (sz >= 248) {
        v.chroma_qp_index_offset = static_cast<int8_t>(b[189]);
        v.second_chroma_qp_index_offset = static_cast<int8_t>(b[190]);
        v.pic_init_qp_minus26 = static_cast<int8_t>(b[192]);
        v.num_ref_idx_l0_active_minus1 = b[193];
        v.num_ref_idx_l1_active_minus1 = b[194];
        v.log2_max_frame_num_minus4 = b[236] & 0x0F;
        v.pic_order_cnt_type = b[237] & 0x03;
        v.log2_max_pic_order_cnt_lsb_minus4 = b[238] & 0x0F;
        v.delta_pic_order_always_zero_flag = b[239] & 1;
        v.direct_8x8_inference_flag = b[240] & 1;
        v.entropy_coding_mode_flag = b[241] & 1;
        v.pic_order_present_flag = b[242] & 1;
        v.deblocking_filter_control_present_flag = b[245] & 1;
        v.redundant_pic_cnt_present_flag = b[246] & 1;
    } else {
        v.chroma_qp_index_offset = 0;
        v.second_chroma_qp_index_offset = 0;
        v.pic_init_qp_minus26 = 0;
        v.num_ref_idx_l0_active_minus1 = 0;
        v.num_ref_idx_l1_active_minus1 = 0;
        v.log2_max_frame_num_minus4 = 0;
        v.pic_order_cnt_type = 0;
        v.log2_max_pic_order_cnt_lsb_minus4 = 0;
        v.delta_pic_order_always_zero_flag = 0;
        v.direct_8x8_inference_flag = 1;
        v.entropy_coding_mode_flag = 1;
        v.pic_order_present_flag = 0;
        v.deblocking_filter_control_present_flag = 1;
        v.redundant_pic_cnt_present_flag = 0;
    }
    return true;
}

static void build_h264_sps_pps(const PicParamsView& p, std::vector<uint8_t>& sps, std::vector<uint8_t>& pps) {
    sps.clear();
    pps.clear();
    {
        BitWriter w;
        const uint8_t profile_idc = p.transform_8x8_mode_flag ? 100 : 77;
        w.put_bits(profile_idc, 8);
        w.put_bits(0, 8);  // constraint flags
        w.put_bits(41, 8); // level 4.1
        w.put_ue(0);       // seq_parameter_set_id
        if (profile_idc == 100) {
            w.put_ue(p.chroma_format_idc ? p.chroma_format_idc : 1);
            w.put_ue(p.bit_depth_luma_minus8);
            w.put_ue(p.bit_depth_chroma_minus8);
            w.put_bit(0);  // qpprime_y_zero_transform_bypass_flag
            w.put_bit(0);  // seq_scaling_matrix_present_flag
        }
        w.put_ue(p.log2_max_frame_num_minus4);
        w.put_ue(p.pic_order_cnt_type);
        if (p.pic_order_cnt_type == 0) {
            w.put_ue(p.log2_max_pic_order_cnt_lsb_minus4);
        } else if (p.pic_order_cnt_type == 1) {
            w.put_bit(p.delta_pic_order_always_zero_flag);
            w.put_se(0);
            w.put_se(0);
            w.put_ue(0);
        }
        w.put_ue(std::max<uint32_t>(1, p.num_ref_frames));
        w.put_bit(0);  // gaps_in_frame_num_value_allowed_flag
        w.put_ue(p.width_mbs_minus1);
        const uint32_t h_mbs = p.frame_mbs_only_flag ? p.height_mbs_minus1 : ((p.height_mbs_minus1 + 1) / 2 - 1);
        w.put_ue(h_mbs);
        w.put_bit(p.frame_mbs_only_flag ? 1 : 0);
        if (!p.frame_mbs_only_flag) w.put_bit(p.mbaff_flag);
        w.put_bit(p.direct_8x8_inference_flag);
        w.put_bit(0);  // frame_cropping_flag
        w.put_bit(0);  // vui_parameters_present_flag
        w.finish_rbsp();
        append_ebsp(sps, 0x67, w.bytes);
    }
    {
        BitWriter w;
        w.put_ue(0);  // pic_parameter_set_id
        w.put_ue(0);  // seq_parameter_set_id
        w.put_bit(p.entropy_coding_mode_flag);
        w.put_bit(p.pic_order_present_flag);
        w.put_ue(0);  // num_slice_groups_minus1
        w.put_ue(p.num_ref_idx_l0_active_minus1);
        w.put_ue(p.num_ref_idx_l1_active_minus1);
        w.put_bit(p.weighted_pred_flag);
        w.put_bits(p.weighted_bipred_idc, 2);
        w.put_se(p.pic_init_qp_minus26);
        w.put_se(0);  // pic_init_qs_minus26
        w.put_se(p.chroma_qp_index_offset);
        w.put_bit(p.deblocking_filter_control_present_flag);
        w.put_bit(p.constrained_intra_pred_flag);
        w.put_bit(p.redundant_pic_cnt_present_flag);
        if (p.transform_8x8_mode_flag || p.second_chroma_qp_index_offset != p.chroma_qp_index_offset) {
            w.put_bit(p.transform_8x8_mode_flag);
            w.put_bit(0);  // pic_scaling_matrix_present_flag
            w.put_se(p.second_chroma_qp_index_offset);
        }
        w.finish_rbsp();
        append_ebsp(pps, 0x68, w.bytes);
    }
}

static bool has_nal_type(const uint8_t* data, uint32_t size, uint8_t want) {
    for (uint32_t i = 0; i + 4 < size; ++i) {
        if (data[i] == 0 && data[i + 1] == 0) {
            if (data[i + 2] == 1 && (data[i + 3] & 0x1F) == want) return true;
            if (data[i + 2] == 0 && i + 4 < size && data[i + 3] == 1 && (data[i + 4] & 0x1F) == want) return true;
        }
    }
    return false;
}

static inline uint8_t clamp_u8(int v) {
    return static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
}

static void yuv420_to_rgba(const uint8_t* src, int color_fmt, int stride, int slice_h,
                           uint32_t w, uint32_t h, std::vector<uint8_t>& out) {
    out.resize(size_t(w) * h * 4);
    const bool planar = (color_fmt == 19);  // COLOR_FormatYUV420Planar (I420)
    const uint8_t* y_plane = src;
    const uint8_t* u_plane = src + size_t(stride) * slice_h;
    const uint8_t* v_plane = planar ? (u_plane + size_t(stride / 2) * (slice_h / 2)) : (u_plane + 1);
    const int uv_stride = planar ? (stride / 2) : stride;
    const int uv_step = planar ? 1 : 2;
    const bool swap_uv = (color_fmt == 2130706433 /*NV21?*/);

    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* yp = y_plane + size_t(y) * stride;
        const uint8_t* up = u_plane + size_t(y >> 1) * uv_stride;
        const uint8_t* vp = v_plane + size_t(y >> 1) * uv_stride;
        uint8_t* dst = out.data() + size_t(y) * w * 4;
        for (uint32_t x = 0; x < w; ++x) {
            int Y = static_cast<int>(yp[x]) - 16;
            size_t uvi = size_t(x >> 1) * uv_step;
            int U = static_cast<int>(swap_uv ? vp[uvi] : up[uvi]) - 128;
            int V = static_cast<int>(swap_uv ? up[uvi] : vp[uvi]) - 128;
            int c = 298 * Y + 128;
            dst[x * 4 + 0] = clamp_u8((c + 409 * V) >> 8);
            dst[x * 4 + 1] = clamp_u8((c - 100 * U - 208 * V) >> 8);
            dst[x * 4 + 2] = clamp_u8((c + 516 * U) >> 8);
            dst[x * 4 + 3] = 255;
        }
    }
}

struct Decoder {
    AMediaCodec* codec = nullptr;
    uint32_t profile = 1;  // 1 = H.264, 2 = HEVC
    uint32_t width = 0, height = 0;
    int stride = 0, slice_height = 0, color_format = 21;
    bool configured = false;
    uint64_t pts = 0;
};

std::unordered_map<uint32_t, Decoder> g_decoders;

}  // namespace

const char* mime_for_profile(uint32_t profile) {
    switch (profile) {
    case 2: case 3: return "video/hevc";
    case 4: case 5: return "video/x-vnd.on2.vp9";
    case 6: return "video/av01";
    case 7: return "video/x-vnd.on2.vp8";
    default: return "video/avc";
    }
}

bool video_create_decoder(uint32_t id, uint32_t profile, uint32_t width, uint32_t height) {
    video_destroy_decoder(id);
    const char* mime = mime_for_profile(profile);
    AMediaCodec* c = AMediaCodec_createDecoderByType(mime);
    if (!c) {
        std::fprintf(stderr, "[video] AMediaCodec_createDecoderByType(%s) failed\n", mime);
        return false;
    }
    std::fprintf(stderr, "[video] created AMediaCodec(%s) id=%u %ux%u\n", mime, id, width, height);
    Decoder d;
    d.codec = c;
    d.profile = profile;
    d.width = width;
    d.height = height;
    d.stride = static_cast<int>(width);
    d.slice_height = static_cast<int>(height);
    g_decoders[id] = d;
    return true;
}

void video_destroy_decoder(uint32_t id) {
    auto it = g_decoders.find(id);
    if (it == g_decoders.end()) return;
    if (it->second.codec) {
        if (it->second.configured) AMediaCodec_stop(it->second.codec);
        AMediaCodec_delete(it->second.codec);
    }
    g_decoders.erase(it);
}

bool video_decode_frame(uint32_t id,
                        const void* pic_params, uint32_t pic_size,
                        const void* /*qmatrix*/, uint32_t /*qm_size*/,
                        const void* bitstream, uint32_t bit_size,
                        uint32_t out_w, uint32_t out_h,
                        std::vector<uint8_t>& rgba_out) {
    auto it = g_decoders.find(id);
    if (it == g_decoders.end() || !it->second.codec || !bitstream || !bit_size) return false;
    Decoder& d = it->second;

    std::vector<uint8_t> sps, pps;
    const auto* bs = static_cast<const uint8_t*>(bitstream);
    if (!d.configured) {
        const char* mime = mime_for_profile(d.profile);
        if (d.profile == 1) {
            PicParamsView pv{};
            if (parse_pic_params(pic_params, pic_size, pv)) build_h264_sps_pps(pv, sps, pps);
        }
        AMediaFormat* fmt = AMediaFormat_new();
        AMediaFormat_setString(fmt, AMEDIAFORMAT_KEY_MIME, mime);
        AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_WIDTH, static_cast<int32_t>(d.width));
        AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_HEIGHT, static_cast<int32_t>(d.height));
        if (!sps.empty()) AMediaFormat_setBuffer(fmt, "csd-0", sps.data(), sps.size());
        if (!pps.empty()) AMediaFormat_setBuffer(fmt, "csd-1", pps.data(), pps.size());
        media_status_t st = AMediaCodec_configure(d.codec, fmt, nullptr, nullptr, 0);
        AMediaFormat_delete(fmt);
        if (st != AMEDIA_OK) {
            std::fprintf(stderr, "[video] AMediaCodec_configure(%s) failed: %d\n", mime, static_cast<int>(st));
            return false;
        }
        st = AMediaCodec_start(d.codec);
        if (st != AMEDIA_OK) {
            std::fprintf(stderr, "[video] AMediaCodec_start(%s) failed: %d\n", mime, static_cast<int>(st));
            return false;
        }
        std::fprintf(stderr, "[video] AMediaCodec(%s) started id=%u sps=%zu pps=%zu\n", mime, id, sps.size(), pps.size());
        d.configured = true;
    }

    std::vector<uint8_t> packet;
    if (!has_nal_type(bs, bit_size, 7) && !sps.empty()) {
        packet.insert(packet.end(), sps.begin(), sps.end());
        if (!pps.empty()) packet.insert(packet.end(), pps.begin(), pps.end());
    }
    packet.insert(packet.end(), bs, bs + bit_size);

    ssize_t in_idx = AMediaCodec_dequeueInputBuffer(d.codec, 5000);
    if (in_idx >= 0) {
        size_t buf_sz = 0;
        uint8_t* buf = AMediaCodec_getInputBuffer(d.codec, static_cast<size_t>(in_idx), &buf_sz);
        if (buf && buf_sz >= packet.size()) {
            std::memcpy(buf, packet.data(), packet.size());
            AMediaCodec_queueInputBuffer(d.codec, static_cast<size_t>(in_idx), 0, packet.size(), d.pts, 0);
            d.pts += 16667;
        }
    }

    for (int attempt = 0; attempt < 4; ++attempt) {
        AMediaCodecBufferInfo info{};
        ssize_t out_idx = AMediaCodec_dequeueOutputBuffer(d.codec, &info, attempt == 0 ? 4000 : 1000);
        if (out_idx == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            if (AMediaFormat* ofmt = AMediaCodec_getOutputFormat(d.codec)) {
                AMediaFormat_getInt32(ofmt, AMEDIAFORMAT_KEY_STRIDE, &d.stride);
                AMediaFormat_getInt32(ofmt, AMEDIAFORMAT_KEY_SLICE_HEIGHT, &d.slice_height);
                AMediaFormat_getInt32(ofmt, AMEDIAFORMAT_KEY_COLOR_FORMAT, &d.color_format);
                if (d.stride < static_cast<int>(d.width)) d.stride = static_cast<int>(d.width);
                if (d.slice_height < static_cast<int>(d.height)) d.slice_height = static_cast<int>(d.height);
                AMediaFormat_delete(ofmt);
            }
            continue;
        }
        if (out_idx == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) continue;
        if (out_idx >= 0) {
            size_t out_sz = 0;
            uint8_t* obuf = AMediaCodec_getOutputBuffer(d.codec, static_cast<size_t>(out_idx), &out_sz);
            if (obuf && info.size > 0) {
                uint32_t w = std::min(out_w, d.width);
                uint32_t h = std::min(out_h, d.height);
                yuv420_to_rgba(obuf + info.offset, d.color_format, d.stride, d.slice_height, w, h, rgba_out);
            }
            AMediaCodec_releaseOutputBuffer(d.codec, static_cast<size_t>(out_idx), false);
            return !rgba_out.empty();
        }
    }
    return false;
}

}  // namespace gpu
