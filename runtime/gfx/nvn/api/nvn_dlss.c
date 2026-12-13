// NVN2's DLSS (nvnDlss*, nvnCommandBufferEvaluateDlss), which Fast Fusion upscales every frame with (main+0x122bd0).
// The builder and parameter objects are the game's, filled by the driver's own accessors (nvn2.c nvn2_use_sdk_proc);
// the layouts below are read from those (sdk+0x5ddcd0..0x5de130 of v0). The console's network is not run: the replay
// hands the same inputs to FSR or DLSS (vk_temporal.c vk_tmp_game_upscale), or scales the input into the output.
#include <string.h>

#include "nvn_api.h"
#include "nvn_cmd_internal.h"
#include "platform/platform.h"

typedef struct {
    NVNdevice *dev; const void *texture_pool; void *memory; uint64_t memory_size;
    uint32_t flags, method, preset, width, height, max_evaluations;
    uint8_t texture_ids[0x80];
} dlss_builder;
_Static_assert(__builtin_offsetof(dlss_builder, width) == 0x2c && sizeof(dlss_builder) == 0xb8, "NVNdlssNetworkBuilder");

typedef struct { const tex_t *tex; const view_t *view; } dlss_tex;
typedef struct {
    dlss_tex color, output, motion, depth, bias;
    float jitter[2], motion_scale[2], pre_exposure, pad;
    dlss_tex exposure;
    uint8_t reset, pad1[3]; int32_t evaluation;
    int32_t input_size[2], color_base[2], depth_base[2], motion_base[2], bias_base[2], output_base[2];
    int32_t overlay[4];
} dlss_params;
_Static_assert(__builtin_offsetof(dlss_params, exposure) == 0x68 && __builtin_offsetof(dlss_params, input_size) == 0x80 &&
                   __builtin_offsetof(dlss_params, output_base) == 0xa8 && sizeof(dlss_params) == 0xc0, "NVNdlssParameters");

// void nvnDlssNetworkBuilderGetOptimalSettings(const builder *, int *x6 out): the game passes zeroed integers and reads
// none of them (main+0x11ee90)
NVN_API(nvnDlssNetworkBuilderGetOptimalSettings) { (void)c; }
// size_t nvnDlssNetworkBuilderGetStorageSize(const builder *): memory the host never touches
NVN_API(nvnDlssNetworkBuilderGetStorageSize) { ret_x(c, 0x10000); }
// NVNboolean nvnDlssNetworkInitialize(NVNdlssNetwork *, const NVNdlssNetworkBuilder *)
NVN_API(nvnDlssNetworkInitialize) {
    const dlss_builder *b = arg_p(c, 1);
    rt_log("nvn: upscaler network: output %ux%u, method %u, preset %u, flags %#x", b->width, b->height, b->method,
           b->preset, b->flags);
    ret_x(c, 1);
}
NVN_API(nvnDlssNetworkFinalize) { (void)c; }
NVN_API(nvnDlssNetworkResize) { ret_x(c, 1); }

static NVNcopyRegion region(const tex_t *t, const int32_t base[2], const int32_t size[2]) {
    int w = size && size[0] > 0 ? size[0] : (int)t->d.width - base[0], h = size && size[1] > 0 ? size[1] : (int)t->d.height - base[1];
    return (NVNcopyRegion){base[0], base[1], 0, w, h, 1};
}

// void nvnCommandBufferEvaluateDlss(NVNcommandBuffer *, NVNdlssNetwork *, const NVNdlssParameters *)
NVN_API(nvnCommandBufferEvaluateDlss) {
    const dlss_params *p = arg_p(c, 2);
    static volatile int32_t logged;
    if (!p->color.tex || !p->output.tex) rt_fatal("nvn: EvaluateDlss without a colour or output texture");
    if (!plat_xchg32(&logged, 1))
        rt_log("nvn: upscale %ux%u fmt %#x -> %ux%u fmt %#x; depth %ux%u fmt %#x, motion %ux%u fmt %#x scale %g %g, "
               "jitter %g %g, input %dx%d", p->color.tex->d.width, p->color.tex->d.height, p->color.tex->d.format,
               p->output.tex->d.width, p->output.tex->d.height, p->output.tex->d.format,
               p->depth.tex ? p->depth.tex->d.width : 0, p->depth.tex ? p->depth.tex->d.height : 0,
               p->depth.tex ? p->depth.tex->d.format : 0, p->motion.tex ? p->motion.tex->d.width : 0,
               p->motion.tex ? p->motion.tex->d.height : 0, p->motion.tex ? p->motion.tex->d.format : 0,
               (double)p->motion_scale[0], (double)p->motion_scale[1], (double)p->jitter[0], (double)p->jitter[1],
               p->input_size[0], p->input_size[1]);
    p_copy_t2t *o = REC(cmd_of(c), OP_COPY_T2T, p_copy_t2t);
    o->src = cmd_tex_pin((const NVNtexture *)p->color.tex);
    o->dst = cmd_tex_pin((const NVNtexture *)p->output.tex);
    cmd_copy_view(&o->sv, &o->has_sv, (const NVNtextureView *)p->color.view);
    cmd_copy_view(&o->dv, &o->has_dv, (const NVNtextureView *)p->output.view);
    o->sr = region(p->color.tex, p->color_base, p->input_size);
    o->dr = region(p->output.tex, p->output_base, NULL);
    o->flags = NVN_COPY_FLAGS_LINEAR_FILTER_BIT;
    // the temporal upscaler's inputs; only whole-texture ones (the game's are), which need no offsets there
    if (p->depth.tex && p->motion.tex && !(p->color_base[0] | p->color_base[1] | p->depth_base[0] | p->depth_base[1] |
                                           p->motion_base[0] | p->motion_base[1])) {
        o->up = 1, o->reset = p->reset != 0;
        o->depth = cmd_tex_pin((const NVNtexture *)p->depth.tex);
        o->motion = cmd_tex_pin((const NVNtexture *)p->motion.tex);
        memcpy(o->jitter, p->jitter, sizeof o->jitter);
        memcpy(o->mscale, p->motion_scale, sizeof o->mscale);
    }
}
