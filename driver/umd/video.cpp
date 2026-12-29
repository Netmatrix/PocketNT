#include "video.hpp"

#include <cstring>

namespace {

// D3D11_DECODER_PROFILE_H264_VLD_NOFGT: {1b81be68-a0c7-11d3-b984-00c04f2e73c5}
constexpr GUID kH264VldNoFgt = {0x1b81be68, 0xa0c7, 0x11d3, {0xb9, 0x84, 0x00, 0xc0, 0x4f, 0x2e, 0x73, 0xc5}};
// D3D11_DECODER_PROFILE_HEVC_VLD_MAIN: {5b11d51b-2f4c-4452-bcc3-09f2a1160cc0}
constexpr GUID kHevcVldMain = {0x5b11d51b, 0x2f4c, 0x4452, {0xbc, 0xc3, 0x09, 0xf2, 0xa1, 0x16, 0x0c, 0xc0}};
// D3D11_DECODER_PROFILE_HEVC_VLD_MAIN10: {107af0e0-ef1a-4d19-aba8-67a163073d13}
constexpr GUID kHevcVldMain10 = {0x107af0e0, 0xef1a, 0x4d19, {0xab, 0xa8, 0x67, 0xa1, 0x63, 0x07, 0x3d, 0x13}};
// D3D11_DECODER_PROFILE_VP9_VLD_PROFILE0: {463707f8-a1d0-4585-876d-83aa6d60b89e}
constexpr GUID kVp9VldProfile0 = {0x463707f8, 0xa1d0, 0x4585, {0x87, 0x6d, 0x83, 0xaa, 0x6d, 0x60, 0xb8, 0x9e}};
// D3D11_DECODER_PROFILE_VP9_VLD_10BIT_PROFILE2: {a4c749ef-6ecf-48aa-8448-50a7a1165ff7}
constexpr GUID kVp9VldProfile2 = {0xa4c749ef, 0x6ecf, 0x48aa, {0x84, 0x48, 0x50, 0xa7, 0xa1, 0x16, 0x5f, 0xf7}};
// D3D11_DECODER_PROFILE_AV1_VLD_PROFILE0: {b8be4ccb-cf53-46ba-8d59-d6b8a6da5d2a}
constexpr GUID kAv1VldProfile0 = {0xb8be4ccb, 0xcf53, 0x46ba, {0x8d, 0x59, 0xd6, 0xb8, 0xa6, 0xda, 0x5d, 0x2a}};
// D3D11_DECODER_PROFILE_VP8_VLD: {90b899ea-3a62-4705-88b3-8df04b2744e7}
constexpr GUID kVp8Vld = {0x90b899ea, 0x3a62, 0x4705, {0x88, 0xb3, 0x8d, 0xf0, 0x4b, 0x27, 0x44, 0xe7}};
// DXVA_NoEncrypt: {1b81beD0-a0c7-11d3-b984-00c04f2e73c5}
constexpr GUID kNoEncrypt = {0x1b81bed0, 0xa0c7, 0x11d3, {0xb9, 0x84, 0x00, 0xc0, 0x4f, 0x2e, 0x73, 0xc5}};

constexpr GUID kProfiles[] = {
    kH264VldNoFgt,
    kHevcVldMain,
    kHevcVldMain10,
    kVp9VldProfile0,
    kVp9VldProfile2,
    kAv1VldProfile0,
    kVp8Vld,
};
constexpr UINT kProfileCount = sizeof(kProfiles) / sizeof(kProfiles[0]);

inline u32 profile_id(const GUID* g) {
    if (!g) return 0;
    for (UINT i = 0; i < kProfileCount; ++i) {
        if (std::memcmp(g, &kProfiles[i], sizeof(GUID)) == 0) return i + 1;
    }
    return 0;
}

constexpr u32 kNv12 = 103;
constexpr u32 kP010 = 104;
constexpr u32 kBgra8 = 87;
constexpr u32 kRgba8 = 28;

struct VideoDecoderDesc {
    GUID Guid;
    UINT SampleWidth;
    UINT SampleHeight;
    UINT OutputFormat;
};

struct VideoDecoderConfig {
    GUID guidConfigBitstreamEncryption;
    GUID guidConfigMBcontrolEncryption;
    GUID guidConfigResidDiffEncryption;
    UINT ConfigBitstreamRaw;
    UINT ConfigMBcontrolRasterOrder;
    UINT ConfigResidDiffHost;
    UINT ConfigSpatialResid8;
    UINT ConfigResid8Subtraction;
    UINT ConfigSpatialHost8or9Clipping;
    UINT ConfigSpatialResidInterleaved;
    UINT ConfigIntraResidUnsigned;
    UINT ConfigResidDiffAccelerator;
    UINT ConfigHostInverseScan;
    UINT ConfigSpecificIDCT;
    UINT Config4GroupedCoefs;
    USHORT ConfigMinRenderTargetBuffCount;
    USHORT ConfigDecoderSpecific;
};

struct VideoDecoderBufferInfo {
    UINT Type;
    UINT Size;
    UINT Usage;
};

struct CreateVideoDecoderArgs {
    VideoDecoderDesc Desc;
    VideoDecoderConfig Config;
};

struct VideoDecoderBufferDesc {
    Handle hResource;
    UINT BufferType;
    UINT BufferIndex;
    UINT DataOffset;
    UINT DataSize;
    UINT FirstMBaddress;
    UINT NumMBsInBuffer;
    UINT Width;
    UINT Height;
    UINT Stride;
    UINT ReservedBits;
    void* pIV;
    UINT IVSize;
    BOOL PartialEncryption;
};

struct CreateVideoDecoderOutputViewArgs {
    Handle hDrvResource;
    GUID DecodeProfile;
    UINT MipSlice;
    UINT FirstArraySlice;
    UINT ArraySize;
};

struct CreateVideoProcessorViewArgs {
    Handle hDrvResource;
    UINT FourCC;
    UINT MipSlice;
    UINT FirstArraySlice;
    UINT ArraySize;
};

struct VideoProcessorStream {
    BOOL Enable;
    UINT OutputIndex;
    UINT InputFrameOrField;
    UINT PastFrames;
    UINT FutureFrames;
    Handle* ppPastSurfaces;
    Handle hInputSurface;
    Handle* ppFutureSurfaces;
};

struct VideoProcessorBltArgs {
    Handle hOutputView;
    UINT OutputFrame;
    UINT StreamCount;
    VideoProcessorStream* pStreams;
};

struct VideoProcessorCaps {
    UINT DeviceCaps;
    UINT FeatureCaps;
    UINT FilterCaps;
    UINT InputFormatCaps;
    UINT AutoStreamCaps;
    UINT StereoCaps;
    UINT RateConversionCapsCount;
    UINT MaxInputStreams;
    UINT MaxStreamStates;
};

struct VideoDecoderObj {
    u32 id;
    u32 width, height;
    Handle cur_view;
    gpu::Place pic, qm, bit;
    u32 pic_size, qm_size, bit_size;
};

struct VideoViewObj {
    u32 image_id;
    u32 layer;
    u32 width, height;
    u32 format;
};

struct VideoProcessorObj {
    RECT src_rect;
    RECT dst_rect;
    bool has_src;
    bool has_dst;
};

bool is_supported_vp_format(u32 fmt) {
    return fmt == kNv12 || fmt == kBgra8 || fmt == kRgba8;
}

void WINAPI get_profile_count(Handle, UINT* n) {
    if (n) *n = kProfileCount;
    say("[video] get_profile_count -> %u", kProfileCount);
}

HRESULT WINAPI get_profile(Handle, UINT idx, GUID* g) {
    if (!g || idx >= kProfileCount) return E_INVALIDARG;
    *g = kProfiles[idx];
    return S_OK;
}

void WINAPI check_decoder_format(Handle, const GUID* profile, UINT format, BOOL* yes) {
    u32 pid = profile_id(profile);
    bool is_10bit = (pid == 3 || pid == 5 || pid == 6);
    bool ok = (pid != 0) && (format == kNv12 || (is_10bit && format == kP010));
    if (yes) *yes = ok ? TRUE : FALSE;
    say("[video] check_decoder_format pid=%u fmt=%u -> %d", pid, format, ok ? 1 : 0);
}

void WINAPI get_config_count(Handle, const VideoDecoderDesc* desc, UINT* n) {
    u32 pid = desc ? profile_id(&desc->Guid) : 0;
    UINT r = (pid != 0) ? 1 : 0;
    if (n) *n = r;
    say("[video] get_config_count pid=%u fmt=%u -> %u", pid, desc ? desc->OutputFormat : 0, r);
}

HRESULT WINAPI get_config(Handle, const VideoDecoderDesc* desc, UINT idx, VideoDecoderConfig* cfg) {
    if (!cfg || !desc || idx != 0) return E_INVALIDARG;
    std::memset(cfg, 0, sizeof(*cfg));
    cfg->guidConfigBitstreamEncryption = kNoEncrypt;
    cfg->guidConfigMBcontrolEncryption = kNoEncrypt;
    cfg->guidConfigResidDiffEncryption = kNoEncrypt;
    cfg->ConfigBitstreamRaw = 2;  // DXVA_BitStream_Short / raw NAL
    cfg->ConfigMinRenderTargetBuffCount = 2;
    say("[video] get_config idx=%u -> S_OK", idx);
    return S_OK;
}

void WINAPI get_buf_type_count(Handle, const VideoDecoderDesc* desc, UINT* n) {
    u32 pid = desc ? profile_id(&desc->Guid) : 0;
    UINT r = (pid != 0) ? 4 : 0;
    if (n) *n = r;
    say("[video] get_buf_type_count pid=%u -> %u", pid, r);
}

HRESULT WINAPI get_buf_info(Handle, const VideoDecoderDesc* desc, UINT idx, VideoDecoderBufferInfo* info) {
    if (!info || !desc || idx >= 4) return E_INVALIDARG;
    static constexpr UINT kTypes[4] = {0, 1, 2, 3};  // PicParams, QMatrix, SliceControl, Bitstream
    static constexpr UINT kSizes[4] = {1024, 1024, 65536, 4 * 1024 * 1024};
    info->Type = kTypes[idx];
    info->Size = kSizes[idx];
    info->Usage = 0;
    return S_OK;
}

SIZE_T WINAPI calc_decoder_size(Handle, const void*) { return sizeof(VideoDecoderObj); }

HRESULT WINAPI create_decoder(Handle dev, const CreateVideoDecoderArgs* args, Handle h, Handle) {
    Client* c = umd_client(dev);
    if (!c || !args || !h.p) return E_FAIL;
    u32 pid = profile_id(&args->Desc.Guid);
    if (!pid) return E_INVALIDARG;
    auto* d = static_cast<VideoDecoderObj*>(h.p);
    std::memset(d, 0, sizeof(*d));
    Locked lk(*c);
    c->context = umd_context(dev);
    d->id = c->new_id(14);
    d->width = args->Desc.SampleWidth;
    d->height = args->Desc.SampleHeight;
    say("[video] create_decoder id=%u pid=%u %ux%u fmt=%u", d->id, pid, d->width, d->height, args->Desc.OutputFormat);
    auto* cmd = c->command<gpu::VideoDecoderCmd>(gpu::Op::CreateVideoDecoder);
    cmd->id = d->id;
    cmd->profile = pid;
    cmd->width = d->width;
    cmd->height = d->height;
    cmd->format = args->Desc.OutputFormat;
    c->push();
    return S_OK;
}

void WINAPI destroy_decoder(Handle dev, Handle h) {
    Client* c = umd_client(dev);
    auto* d = static_cast<VideoDecoderObj*>(h.p);
    if (!c || !d || !d->id) return;
    Locked lk(*c);
    c->context = umd_context(dev);
    auto* cmd = c->command<gpu::ObjectCmd>(gpu::Op::DestroyVideoDecoder);
    cmd->id = d->id;
    c->push();
    c->free_id(14, d->id);
    d->id = 0;
}

HRESULT WINAPI begin_frame(Handle, Handle h, Handle view, UINT, const void*) {
    auto* d = static_cast<VideoDecoderObj*>(h.p);
    if (!d) return E_INVALIDARG;
    d->cur_view = view;
    d->pic = {};
    d->qm = {};
    d->bit = {};
    d->pic_size = d->qm_size = d->bit_size = 0;
    return S_OK;
}

HRESULT WINAPI submit_buffers(Handle, Handle h, UINT count, const VideoDecoderBufferDesc* bufs) {
    auto* d = static_cast<VideoDecoderObj*>(h.p);
    if (!d || !bufs) return E_INVALIDARG;
    for (UINT i = 0; i < count; ++i) {
        u32 rid = 0, rw = 0, rh = 0, rf = 0;
        Slice mem{};
        umd_resource_info(bufs[i].hResource, rid, rw, rh, rf, mem);
        if (!mem) continue;
        gpu::Place p = mem.place(bufs[i].DataOffset);
        if (bufs[i].BufferType == 0) {
            d->pic = p;
            d->pic_size = bufs[i].DataSize;
        } else if (bufs[i].BufferType == 1) {
            d->qm = p;
            d->qm_size = bufs[i].DataSize;
        } else if (bufs[i].BufferType == 3) {
            d->bit = p;
            d->bit_size = bufs[i].DataSize;
        }
    }
    return S_OK;
}

HRESULT WINAPI end_frame(Handle dev, Handle h) {
    Client* c = umd_client(dev);
    auto* d = static_cast<VideoDecoderObj*>(h.p);
    auto* v = d ? static_cast<VideoViewObj*>(d->cur_view.p) : nullptr;
    if (!c || !d || !v || !v->image_id || !d->bit_size) return S_OK;
    Locked lk(*c);
    c->context = umd_context(dev);
    auto* cmd = c->command<gpu::DecodeVideoCmd>(gpu::Op::DecodeVideo);
    cmd->decoder = d->id;
    cmd->image = v->image_id;
    cmd->layer = v->layer;
    cmd->pic = d->pic;
    cmd->qm = d->qm;
    cmd->bit = d->bit;
    cmd->pic_size = d->pic_size;
    cmd->qm_size = d->qm_size;
    cmd->bit_size = d->bit_size;
    c->push();
    return S_OK;
}

SIZE_T WINAPI calc_small(Handle, const void*) { return 64; }
HRESULT WINAPI create_enum(Handle, const void*, Handle, Handle) { return S_OK; }
void WINAPI destroy_enum(Handle, Handle) {}

void WINAPI check_vp_format(Handle, Handle, UINT format, UINT* supported) {
    UINT r = is_supported_vp_format(format) ? 3 : 0;
    if (supported) *supported = r;  // INPUT | OUTPUT
    say("[video] check_vp_format fmt=%u -> %u", format, r);
}

void WINAPI get_vp_caps(Handle, Handle, VideoProcessorCaps* caps) {
    if (!caps) return;
    std::memset(caps, 0, sizeof(*caps));
    caps->DeviceCaps = 1;           // LINEAR_SPACE
    caps->FeatureCaps = 0x10;       // CONSTRICTION / basic
    caps->InputFormatCaps = 0;
    caps->RateConversionCapsCount = 1;
    caps->MaxInputStreams = 1;
    caps->MaxStreamStates = 1;
}

HRESULT WINAPI get_vp_rate_caps(Handle, Handle, UINT idx, void* caps) {
    if (idx != 0 || !caps) return E_INVALIDARG;
    std::memset(caps, 0, 20);
    return S_OK;
}

HRESULT WINAPI get_vp_custom_rate(Handle, Handle, UINT, UINT, void*) { return E_INVALIDARG; }

HRESULT WINAPI get_vp_filter_range(Handle, Handle, UINT, void* range) {
    if (range) std::memset(range, 0, 16);
    return S_OK;
}

SIZE_T WINAPI calc_vp_size(Handle, const void*) { return sizeof(VideoProcessorObj); }

HRESULT WINAPI create_vp(Handle, const void*, Handle h, Handle) {
    if (h.p) std::memset(h.p, 0, sizeof(VideoProcessorObj));
    say("[video] create_vp -> S_OK");
    return S_OK;
}

void WINAPI destroy_vp(Handle, Handle) {}

HRESULT WINAPI vp_blt(Handle dev, Handle h, const VideoProcessorBltArgs* args) {
    Client* c = umd_client(dev);
    auto* vp = static_cast<VideoProcessorObj*>(h.p);
    if (!c || !vp || !args || !args->hOutputView.p || args->StreamCount == 0 || !args->pStreams) return S_OK;
    auto* dst = static_cast<VideoViewObj*>(args->hOutputView.p);
    const VideoProcessorStream* st = nullptr;
    for (UINT i = 0; i < args->StreamCount; ++i) {
        if (args->pStreams[i].Enable && args->pStreams[i].hInputSurface.p) {
            st = &args->pStreams[i];
            break;
        }
    }
    if (!st) return S_OK;
    auto* src = static_cast<VideoViewObj*>(st->hInputSurface.p);
    Locked lk(*c);
    c->context = umd_context(dev);
    auto* cmd = c->command<gpu::VideoBltCmd>(gpu::Op::VideoBlt);
    cmd->dst_image = dst->image_id;
    cmd->dst_layer = dst->layer;
    cmd->src_image = src->image_id;
    cmd->src_layer = src->layer;
    cmd->src_x = vp->has_src ? static_cast<u32>(vp->src_rect.left) : 0;
    cmd->src_y = vp->has_src ? static_cast<u32>(vp->src_rect.top) : 0;
    cmd->src_w = vp->has_src ? static_cast<u32>(vp->src_rect.right - vp->src_rect.left) : src->width;
    cmd->src_h = vp->has_src ? static_cast<u32>(vp->src_rect.bottom - vp->src_rect.top) : src->height;
    cmd->dst_x = vp->has_dst ? static_cast<u32>(vp->dst_rect.left) : 0;
    cmd->dst_y = vp->has_dst ? static_cast<u32>(vp->dst_rect.top) : 0;
    cmd->dst_w = vp->has_dst ? static_cast<u32>(vp->dst_rect.right - vp->dst_rect.left) : dst->width;
    cmd->dst_h = vp->has_dst ? static_cast<u32>(vp->dst_rect.bottom - vp->dst_rect.top) : dst->height;
    c->push();
    return S_OK;
}

void WINAPI vp_set_src_rect(Handle, Handle h, UINT, BOOL enable, const RECT* r) {
    auto* vp = static_cast<VideoProcessorObj*>(h.p);
    if (!vp) return;
    vp->has_src = enable && r;
    if (vp->has_src) vp->src_rect = *r;
}

void WINAPI vp_set_dst_rect(Handle, Handle h, UINT, BOOL enable, const RECT* r) {
    auto* vp = static_cast<VideoProcessorObj*>(h.p);
    if (!vp) return;
    vp->has_dst = enable && r;
    if (vp->has_dst) vp->dst_rect = *r;
}

void WINAPI vp_noop() {}

SIZE_T WINAPI calc_view_size(Handle, const void*) { return sizeof(VideoViewObj); }

HRESULT WINAPI create_dec_view(Handle, const CreateVideoDecoderOutputViewArgs* args, Handle h, Handle) {
    if (!args || !h.p) return E_INVALIDARG;
    auto* v = static_cast<VideoViewObj*>(h.p);
    Slice mem{};
    umd_resource_info(args->hDrvResource, v->image_id, v->width, v->height, v->format, mem);
    v->layer = args->FirstArraySlice;
    return S_OK;
}

HRESULT WINAPI create_vp_in_view(Handle, const CreateVideoProcessorViewArgs* args, Handle h, Handle) {
    if (!args || !h.p) return E_INVALIDARG;
    auto* v = static_cast<VideoViewObj*>(h.p);
    Slice mem{};
    umd_resource_info(args->hDrvResource, v->image_id, v->width, v->height, v->format, mem);
    v->layer = args->FirstArraySlice;
    return S_OK;
}

HRESULT WINAPI create_vp_out_view(Handle, const CreateVideoProcessorViewArgs* args, Handle h, Handle) {
    if (!args || !h.p) return E_INVALIDARG;
    auto* v = static_cast<VideoViewObj*>(h.p);
    Slice mem{};
    umd_resource_info(args->hDrvResource, v->image_id, v->width, v->height, v->format, mem);
    v->layer = args->FirstArraySlice;
    return S_OK;
}

void WINAPI destroy_view(Handle, Handle) {}

struct ConversionArgs { UINT from, from_colors, to, to_colors; BOOL supported; };
void WINAPI check_vp_conversion(Handle, Handle, ConversionArgs* a) {
    if (a) a->supported = (is_supported_vp_format(a->from) && is_supported_vp_format(a->to)) ? TRUE : FALSE;
}

}  // namespace

void fill_video_funcs(void** t, int count) {
    t[0] = reinterpret_cast<void*>(get_profile_count);
    t[1] = reinterpret_cast<void*>(get_profile);
    t[2] = reinterpret_cast<void*>(check_decoder_format);
    t[3] = reinterpret_cast<void*>(get_config_count);
    t[4] = reinterpret_cast<void*>(get_config);
    t[5] = reinterpret_cast<void*>(get_buf_type_count);
    t[6] = reinterpret_cast<void*>(get_buf_info);
    t[7] = reinterpret_cast<void*>(calc_decoder_size);
    t[8] = reinterpret_cast<void*>(create_decoder);
    t[9] = reinterpret_cast<void*>(destroy_decoder);
    t[10] = reinterpret_cast<void*>(begin_frame);
    t[11] = reinterpret_cast<void*>(end_frame);
    t[12] = reinterpret_cast<void*>(submit_buffers);
    t[14] = reinterpret_cast<void*>(calc_small);
    t[15] = reinterpret_cast<void*>(create_enum);
    t[16] = reinterpret_cast<void*>(destroy_enum);
    t[17] = reinterpret_cast<void*>(check_vp_format);
    t[18] = reinterpret_cast<void*>(get_vp_caps);
    t[19] = reinterpret_cast<void*>(get_vp_rate_caps);
    t[20] = reinterpret_cast<void*>(get_vp_custom_rate);
    t[21] = reinterpret_cast<void*>(get_vp_filter_range);
    t[22] = reinterpret_cast<void*>(calc_vp_size);
    t[23] = reinterpret_cast<void*>(create_vp);
    t[24] = reinterpret_cast<void*>(destroy_vp);
    t[25] = reinterpret_cast<void*>(vp_blt);
    for (int i = 26; i <= 47; ++i) t[i] = reinterpret_cast<void*>(vp_noop);
    t[30] = reinterpret_cast<void*>(vp_set_src_rect);
    t[31] = reinterpret_cast<void*>(vp_set_dst_rect);
    t[48] = reinterpret_cast<void*>(calc_view_size);
    t[49] = reinterpret_cast<void*>(create_dec_view);
    t[50] = reinterpret_cast<void*>(destroy_view);
    t[51] = reinterpret_cast<void*>(calc_view_size);
    t[52] = reinterpret_cast<void*>(create_vp_in_view);
    t[53] = reinterpret_cast<void*>(destroy_view);
    t[54] = reinterpret_cast<void*>(calc_view_size);
    t[55] = reinterpret_cast<void*>(create_vp_out_view);
    t[56] = reinterpret_cast<void*>(destroy_view);
    if (count > 85) t[85] = reinterpret_cast<void*>(check_vp_conversion);
}
