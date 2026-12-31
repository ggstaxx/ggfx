/* zzfx_driver.h — C ABI contract for the ggfx Zig graphics driver (ABI v3).
 *
 * 64-bit little-endian only (amd64 / arm64).
 * All exported functions use pointer and scalar arguments only (purego compatible).
 * The driver never retains Go/caller pointers after an API call returns.
 *
 * =============================================================================
 * Threading Contract
 * =============================================================================
 * Every exported entry point belongs to exactly one of three thread-affinity
 * categories. Violating these rules is undefined behavior.
 *
 * 1. Main / host thread (platform UI / windowing thread):
 *    - zzfx_device_create
 *    - zzfx_device_destroy          (must be called only after render execution
 *                                    has drained all pending work and stopped;
 *                                    no other API calls may be in flight)
 *    - zzfx_surface_create
 *    - zzfx_present_on_main_thread  (runs on the main/host UI thread when
 *                                    deferred presentation is requested; when
 *                                    no main-thread runner is installed, e.g.
 *                                    runOnMainThread == nil, an inline fallback
 *                                    on the serialized caller thread is allowed
 *                                    provided it does not run concurrently with
 *                                    [render-serialized] calls)
 *
 * 2. Any-thread safe (internally synchronized via atomics or mutexes):
 *    - zzfx_abi_version             (pure constant query; lock-free)
 *    - zzfx_device_set_main_thread_mode
 *    - zzfx_device_is_occluded
 *    - zzfx_surface_set_window_state
 *    - zzfx_surface_kept
 *    - zzfx_surface_reset_kept
 *    - zzfx_memory_stats            (optional export; counts the render thread
 *                                    publishes through atomics)
 *    - zzfx_surface_supports_loops  (optional export)
 *    - zzfx_surface_set_loops       (optional export; applied at the surface's
 *                                    next present)
 *    - zzfx_surface_motion_caps     (optional export)
 *    - zzfx_surface_set_motion_layers (optional export; applied at the surface's
 *                                    next present, or at once)
 *    - zzfx_surface_has_motion_sprite (optional export)
 *    - zzfx_surface_motion_frames_count (optional export)
 *
 * 3. Render-serialized ([render-serialized] — externally serialized, never
 *    concurrent with another [render-serialized] call):
 *    - zzfx_submit
 *    - zzfx_acquire_upload_arena
 *    - zzfx_create_shader
 *    - zzfx_read_pixels
 *    - zzfx_finish_forced_frame
 *    - zzfx_device_trim
 *    - zzfx_debug_stats             (reads non-atomic render-serialized backend
 *                                    counters such as images.live,
 *                                    pipelines.liveCount(), submits, and draws;
 *                                    must not be called concurrently with
 *                                    render execution)
 *
 *    [render-serialized] does not pin calls to one OS thread for the entire
 *    device lifetime, provided all calls are strictly serialized (happens-before
 *    ordered) against each other. Normally these run on the dedicated render
 *    thread, while lifecycle handoffs may invoke them on the main/host thread
 *    before the render thread starts (e.g. NewGraphics calling
 *    zzfx_acquire_upload_arena) or after the render thread has drained and
 *    exited (e.g. Close submitting pending disposals before zzfx_device_destroy).
 *
 *    Surface resize (ZZFX_OP_NEW_SCREEN_IMAGE) and surface disposal
 *    (ZZFX_OP_DISPOSE_SURFACE) are NEVER executed via direct host-thread calls;
 *    they execute exclusively in FIFO order inside the [render-serialized]
 *    zzfx_submit command stream.
 *
 * =============================================================================
 * Failure Taxonomy & State Invariants
 * =============================================================================
 * Driver errors fall into two classes:
 *
 * 1. Terminal (Device-Lost — latches internal device_lost state):
 *    - Triggered by physical GPU removal (e.g. DXGI_ERROR_DEVICE_REMOVED /
 *      VK_ERROR_DEVICE_LOST), post-submission GPU fence/idle wait failure, or
 *      any submit/commit error where partial GPU execution is uncertain.
 *    - While ZZFX_ERR_DEVICE_LOST is the canonical terminal status code, an
 *      uncertain submit or post-submit wait failure may also latch internal
 *      device_lost while returning a non-DEVICE_LOST status code (such as
 *      ZZFX_ERR_OUT_OF_MEMORY or ZZFX_ERR_INTERNAL).
 *    - The driver permanently latches the device into an atomic lost state.
 *    - Once latched, every subsequent status-returning entry point (except
 *      zzfx_device_destroy and zzfx_debug_stats) immediately returns
 *      ZZFX_ERR_DEVICE_LOST with no side effects and without mutating output
 *      structs; void/query functions become no-ops or return 0.
 *    - Only zzfx_device_destroy (and serialized zzfx_debug_stats snapshots)
 *      remain valid after device-lost.
 *
 * 2. Recoverable (Non-Terminal — unless device_lost was latched on uncertain submit):
 *    - Includes ZZFX_ERR_OUT_OF_MEMORY, ZZFX_ERR_SURFACE_LOST,
 *      ZZFX_ERR_MALFORMED_BATCH, ZZFX_ERR_INVALID_ARGUMENT,
 *      ZZFX_ERR_UNKNOWN_HANDLE, ZZFX_ERR_DUPLICATE_HANDLE,
 *      ZZFX_ERR_SHADER_COMPILE, ZZFX_ERR_UNSUPPORTED, and ZZFX_ERR_INTERNAL.
 *    - When raised prior to uncertain GPU submission (e.g. validation,
 *      allocation, shader compilation, or transient swapchain loss), these
 *      errors do NOT latch device_lost and the device remains usable for
 *      subsequent calls and frames. If raised during an uncertain submit or
 *      post-submit wait (notably ZZFX_ERR_OUT_OF_MEMORY or ZZFX_ERR_INTERNAL),
 *      internal device_lost may be latched and subsequent calls will report
 *      ZZFX_ERR_DEVICE_LOST.
 *    - On mid-batch failure, the ABI v3 two-phase transactional replayer
 *      enforces the atomic non-creation invariant ("a failed batch creates no
 *      persistent handles"):
 *        * Pass 1 (zero-mutation preflight) validates the entire batch before
 *          calling beginBatch; any structural, alignment, overflow, enum, or
 *          handle-transition error fails with zero backend mutations.
 *        * Pass 2 (execute + HandleUndo rollback) pre-reserves undo capacity
 *          for OP_NEW_IMAGE / OP_NEW_SCREEN_IMAGE before beginBatch; if a
 *          recoverable backend error occurs mid-batch (e.g. OutOfMemory or
 *          SurfaceLost), abortBatch discards uncommitted GPU command buffers
 *          and active vertex bindings, and newly registered image handles from
 *          the failing batch are rolled back in reverse order via disposeImage.
 *      Pending disposals remain idempotent (disposing an unknown handle is a
 *      no-op) so callers may safely re-queue unexecuted disposals.
 *    - ZZFX_ERR_SURFACE_LOST indicates a transient swapchain/drawable loss
 *      recoverable by recreating/resizing the screen image on a later frame.
 *    - ZZFX_ERR_LEAK_DETECTED is returned exclusively by zzfx_device_destroy
 *      (in Debug/ReleaseSafe builds) when driver-owned heap allocations remain
 *      unfreed at device teardown.
 */
#ifndef ZZFX_DRIVER_H
#define ZZFX_DRIVER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZZFX_DRIVER_ABI_VERSION 3u

/* Status codes
 *
 * Terminal:
 *   ZZFX_ERR_DEVICE_LOST         — Permanently latches internal device_lost
 *                                  state; only zzfx_device_destroy (and
 *                                  [render-serialized] zzfx_debug_stats)
 *                                  remain valid afterward.
 *
 * Recoverable (device stays alive unless internal device_lost was latched on
 * uncertain submit/post-submit wait; Pass 1 rejects invalid batches with zero
 * backend mutation, and Pass 2 aborts uncommitted GPU batch state and rolls
 * back newly created image handles via HandleUndo so failed batches leave no
 * persistent handles):
 *   ZZFX_ERR_INVALID_ARGUMENT    — Null/bad arguments or out-of-range parameters.
 *   ZZFX_ERR_ABI_MISMATCH        — Caller ABI version != ZZFX_DRIVER_ABI_VERSION.
 *   ZZFX_ERR_BACKEND_UNAVAILABLE — Requested backend could not be initialized.
 *   ZZFX_ERR_OUT_OF_MEMORY       — Host or GPU allocation failure (may latch
 *                                  internal device_lost on uncertain submit or
 *                                  post-submit wait failure).
 *   ZZFX_ERR_UNKNOWN_HANDLE      — Referenced image/shader/surface ID not live.
 *   ZZFX_ERR_DUPLICATE_HANDLE    — Created image/shader/surface ID already live.
 *   ZZFX_ERR_SHADER_COMPILE      — Backend shader compilation / pipeline error.
 *   ZZFX_ERR_UNSUPPORTED         — Operation unsupported by active backend/target.
 *   ZZFX_ERR_MALFORMED_BATCH     — Invalid batch header, alignment, size, or bounds.
 *   ZZFX_ERR_SURFACE_LOST        — Swapchain/drawable lost; recreate on next frame.
 *   ZZFX_ERR_INTERNAL            — Unexpected internal driver error (may latch
 *                                  internal device_lost on uncertain submit or
 *                                  post-submit wait failure).
 *
 * Teardown diagnostic:
 *   ZZFX_ERR_LEAK_DETECTED       — Returned only by zzfx_device_destroy in
 *                                  Debug/ReleaseSafe builds if allocations leaked.
 */
typedef int32_t ZzfxStatus;
enum {
    ZZFX_OK                      = 0,
    ZZFX_ERR_INVALID_ARGUMENT    = 1,
    ZZFX_ERR_ABI_MISMATCH        = 2,
    ZZFX_ERR_BACKEND_UNAVAILABLE = 3,
    ZZFX_ERR_OUT_OF_MEMORY       = 4,
    ZZFX_ERR_DEVICE_LOST         = 5,
    ZZFX_ERR_UNKNOWN_HANDLE      = 6,
    ZZFX_ERR_DUPLICATE_HANDLE    = 7,
    ZZFX_ERR_SHADER_COMPILE      = 8,
    ZZFX_ERR_UNSUPPORTED         = 9,
    ZZFX_ERR_MALFORMED_BATCH     = 10,
    ZZFX_ERR_SURFACE_LOST        = 11,
    ZZFX_ERR_INTERNAL            = 12,
    ZZFX_ERR_LEAK_DETECTED       = 13
};

/* Backend identifiers */
enum {
    ZZFX_BACKEND_AUTO   = 0,
    ZZFX_BACKEND_METAL  = 1,
    ZZFX_BACKEND_DX12   = 2,
    ZZFX_BACKEND_VULKAN = 3,
    ZZFX_BACKEND_NULL   = 255
};

/* Flush modes (matches graphicsdriver.FlushMode) */
enum {
    ZZFX_FLUSH_INTERMEDIATE = 0,
    ZZFX_FLUSH_END_FRAME    = 1,
    ZZFX_FLUSH_PRESENT      = 2
};

/* Pixel formats (matches graphicsdriver.PixelFormat) */
enum {
    ZZFX_PIXEL_FORMAT_RGBA8 = 0,
    ZZFX_PIXEL_FORMAT_A8    = 1
};

/* Shader formats */
enum {
    ZZFX_SHADER_MSL   = 1,
    ZZFX_SHADER_HLSL  = 2,
    ZZFX_SHADER_DXBC  = 3,
    ZZFX_SHADER_DXIL  = 4,
    ZZFX_SHADER_SPIRV = 5
};

/* Surface kinds */
enum {
    ZZFX_SURFACE_NSVIEW  = 1,
    ZZFX_SURFACE_HWND    = 2,
    ZZFX_SURFACE_X11     = 3,
    ZZFX_SURFACE_WAYLAND = 4
};

/* Main-thread presentation modes */
enum {
    ZZFX_MAIN_THREAD_INLINE   = 0,
    ZZFX_MAIN_THREAD_DEFERRED = 1,
    ZZFX_MAIN_THREAD_DISPATCH = 2
};

/* Native surface pixel formats */
enum {
    ZZFX_NATIVE_FORMAT_BGRA8 = 1,
    ZZFX_NATIVE_FORMAT_RGBA8 = 2
};

/* Command opcodes */
enum {
    ZZFX_OP_SET_VERTICES     = 1,
    ZZFX_OP_NEW_IMAGE        = 2,
    ZZFX_OP_NEW_SCREEN_IMAGE = 3,
    ZZFX_OP_DISPOSE_IMAGE    = 4,
    ZZFX_OP_DISPOSE_SHADER   = 5,
    ZZFX_OP_DISPOSE_SURFACE  = 6,
    ZZFX_OP_WRITE_PIXELS     = 7,
    ZZFX_OP_DRAW_TRIANGLES   = 8,
    ZZFX_OP_SET_DAMAGE       = 9,
    ZZFX_OP_CLEAR_DEPTH      = 10,
    ZZFX_OP_SET_QUADS        = 11,
    ZZFX_OP_DRAW_QUADS       = 12
};

/* Depth comparison functions (ZzfxRenderState.depth_func) */
enum {
    ZZFX_DEPTH_FUNC_NONE          = 0,
    ZZFX_DEPTH_FUNC_LESS          = 1,
    ZZFX_DEPTH_FUNC_LESS_EQUAL    = 2,
    ZZFX_DEPTH_FUNC_GREATER       = 3,
    ZZFX_DEPTH_FUNC_GREATER_EQUAL = 4,
    ZZFX_DEPTH_FUNC_EQUAL         = 5,
    ZZFX_DEPTH_FUNC_ALWAYS        = 6
};

/* Face culling modes (ZzfxRenderState.cull_mode) */
enum {
    ZZFX_CULL_NONE  = 0,
    ZZFX_CULL_BACK  = 1,
    ZZFX_CULL_FRONT = 2
};

/* ZzfxDeviceOptions.flags */
#define ZZFX_DEVICE_DEBUG              (1u << 0)
#define ZZFX_DEVICE_WARP               (1u << 1)
#define ZZFX_DEVICE_DRED               (1u << 2)
#define ZZFX_DEVICE_METAL_NO_IOSURFACE (1u << 3)
#define ZZFX_DEVICE_LOW_POWER          (1u << 4)
#define ZZFX_DEVICE_ALLOW_DXIL         (1u << 5)

/* ZzfxDriverCaps.flags */
#define ZZFX_CAP_FLIPS_Y               (1u << 0)
#define ZZFX_CAP_SUPPORTS_A8           (1u << 1)
#define ZZFX_CAP_NEEDS_CLEARING_SCREEN (1u << 2)
#define ZZFX_CAP_DIRECT_COMPOSITION    (1u << 3)
#define ZZFX_CAP_UNIFIED_MEMORY        (1u << 4)
#define ZZFX_CAP_KEPT_SURFACES         (1u << 5)
#define ZZFX_CAP_DAMAGE_SURFACES       (1u << 6)
#define ZZFX_CAP_SHARED_UPLOAD_ARENA   (1u << 7)
#define ZZFX_CAP_SUPPORTS_3D           (1u << 8)
#define ZZFX_CAP_INSTANCED_QUADS       (1u << 9)

/* ZzfxUploadArena.flags */
#define ZZFX_ARENA_FLAG_GPU_MAPPED (1u << 0)
#define ZZFX_ARENA_FLAG_COHERENT   (1u << 1)

/* ZzfxSubmitResult.flags */
#define ZZFX_RESULT_OCCLUDED                  (1u << 0)
#define ZZFX_RESULT_NEEDS_MAIN_THREAD_PRESENT (1u << 1)
/* On DirectX 12, a surface's DirectComposition commit failed for the third time in a row or more. The
 * batch was submitted all the same, zzfx_submit returns ZZFX_OK, and err holds the failure's message.
 * The window keeps showing what it did, and the next present tries again. The first two failures in a
 * row are not told. A library without this flag does not tell any. */
#define ZZFX_RESULT_COMPOSITION_FAILED        (1u << 2)

/* ZzfxShaderDesc.flags */
#define ZZFX_SHADER_FRAGMENT_READS_INTERNAL (1u << 0)
#define ZZFX_SHADER_IS_3D                   (1u << 1)
#define ZZFX_SHADER_VERTEX_READS_USER       (1u << 2)

/* ZzfxCmdNewImage.hdr.flags */
#define ZZFX_IMAGE_FLAG_DEPTH (1u << 0)

/* ZzfxCmdSetVertices.hdr.flags / ZzfxCmdSetQuads.hdr.flags */
#define ZZFX_VERTICES_SHARED_ARENA (1u << 0)
#define ZZFX_QUADS_SHARED_ARENA    (1u << 0)

/* ZzfxSurfaceDesc.flags */
#define ZZFX_SURFACE_TRANSPARENT (1u << 0)

/* ZzfxSurfaceCaps.flags */
#define ZZFX_SURFACE_CAP_FLIPS_Y      (1u << 0)
#define ZZFX_SURFACE_CAP_READABLE     (1u << 1)
#define ZZFX_SURFACE_CAP_KEPT         (1u << 2)
#define ZZFX_SURFACE_CAP_DAMAGE       (1u << 3)
#define ZZFX_SURFACE_CAP_WINDOW_STATE (1u << 4)

/* Window state flags */
#define ZZFX_WINDOW_LIVE_RESIZING (1u << 0)
#define ZZFX_WINDOW_FULLSCREEN    (1u << 1)
#define ZZFX_WINDOW_HIDDEN        (1u << 2)

/* Miscellaneous constants */
#define ZZFX_DAMAGE_FULL             0xFFFFFFFFu
#define ZZFX_INTERNAL_UNIFORM_DWORDS 72u
#define ZZFX_MAX_USER_UNIFORM_DWORDS 16384u
#define ZZFX_MAX_SRC_IMAGES          4u
/* Floats per vertex in ZZFX_OP_SET_VERTICES (48-byte stride: dst xy, src uv,
 * color rgba, custom xyzw). */
#define ZZFX_VERTEX_FLOAT_COUNT      12u

/* Linux DRM/DMA-BUF constants. The DirectComposition and DMA-BUF exports below are optional
 * additions to ABI version ZZFX_DRIVER_ABI_VERSION: they do not change it, so discover them by
 * symbol (a driver without them still reports the same version). */
#define ZZFX_DMABUF_MAX_PLANES       4u
#define ZZFX_DRM_FORMAT_MOD_INVALID  0x00ffffffffffffffULL
#define ZZFX_DRM_FORMAT_ARGB8888     0x34325241u /* 'AR24' -> VK_FORMAT_B8G8R8A8_UNORM */
#define ZZFX_DRM_FORMAT_XRGB8888     0x34325258u /* 'XR24' -> VK_FORMAT_B8G8R8A8_UNORM (a=1) */
#define ZZFX_DRM_FORMAT_ABGR8888     0x34324241u /* 'AB24' -> VK_FORMAT_R8G8B8A8_UNORM */
#define ZZFX_DRM_FORMAT_XBGR8888     0x34324258u /* 'XB24' -> VK_FORMAT_R8G8B8A8_UNORM (a=1) */
/* 'NV12': 8-bit Y plane, then an interleaved CbCr plane at half size each way. Only
 * zzfx_image_import_dmabuf_nv12 imports it; zzfx_image_import_dmabuf rejects it. */
#define ZZFX_DRM_FORMAT_NV12         0x3231564eu

/* macOS IOSurface & Windows D3D shared texture external image constants (optional exports;
 * they do not change ZZFX_DRIVER_ABI_VERSION, so discover them by symbol). */
#define ZZFX_EXTERNAL_MAX_FORMATS       8u
#define ZZFX_EXTERNAL_IMAGE_FLAG_OPAQUE (1u << 0)

/* NV12 (two-plane YCbCr 4:2:0) external image constants. The exports that use them are optional
 * as well: they do not change ZZFX_DRIVER_ABI_VERSION, so discover them by symbol.
 *
 * ZzfxExternalNV12Out.yuv_matrix: the YCbCr-to-RGB matrix the surface's own metadata names;
 * ZZFX_YUV_MATRIX_DEFAULT where it names none. */
#define ZZFX_YUV_MATRIX_DEFAULT 0u
#define ZZFX_YUV_MATRIX_BT601   1u
#define ZZFX_YUV_MATRIX_BT709   2u
#define ZZFX_YUV_MATRIX_BT2020  3u

/* ZzfxExternalNV12Out.yuv_range: the sample range the surface's own metadata names;
 * ZZFX_YUV_RANGE_DEFAULT where it names none. */
#define ZZFX_YUV_RANGE_DEFAULT  0u
#define ZZFX_YUV_RANGE_LIMITED  1u /* Y in 16..235, Cb and Cr in 16..240 */
#define ZZFX_YUV_RANGE_FULL     2u /* Y, Cb and Cr in 0..255 */

/* ZzfxMetalExternalInfo.nv12_flags / ZzfxDX12ExternalInfo.nv12_flags. The field is where a
 * uint32_t reserved was, which older drivers leave 0 and older callers do not read. */
#define ZZFX_EXTERNAL_NV12_FLAG_SUPPORTED (1u << 0) /* the device imports NV12 through the _nv12 export */

/* Opaque device handle */
typedef struct ZzfxDevice ZzfxDevice;

/* Primitives */
typedef struct ZzfxRect {
    int32_t x0;
    int32_t y0;
    int32_t x1;
    int32_t y1;
} ZzfxRect;

typedef struct ZzfxBlend {
    uint8_t src_rgb;
    uint8_t src_a;
    uint8_t dst_rgb;
    uint8_t dst_a;
    uint8_t op_rgb;
    uint8_t op_a;
} ZzfxBlend;

typedef struct ZzfxRenderState {
    uint8_t depth_func;
    uint8_t depth_write;
    uint8_t cull_mode;
    uint8_t reserved;
} ZzfxRenderState;

/* API structs */
typedef struct ZzfxDeviceOptions {
    uint32_t struct_size;
    uint32_t abi_version;
    uint32_t backend;
    uint32_t color_space;
    uint32_t flags;
    uint32_t frames_in_flight;
    uint32_t dx_feature_level;
    uint32_t main_thread_mode;
    uint64_t reserved[2];
} ZzfxDeviceOptions;

typedef struct ZzfxDriverCaps {
    uint32_t struct_size;
    uint32_t backend;
    uint32_t max_image_size;
    uint32_t flags;
    uint32_t shader_format;
    uint32_t shader_version;
    uint32_t color_space;
    uint32_t frames_in_flight;
    uint8_t  device_name[64];
    uint64_t max_upload_arena_bytes;
    uint32_t vertex_alignment;
    uint32_t reserved0;
} ZzfxDriverCaps;

typedef struct ZzfxCmdHeader {
    uint8_t  op;
    uint8_t  flags;
    uint16_t aux;
    uint32_t size;
} ZzfxCmdHeader;

typedef struct ZzfxBatch {
    uint32_t       struct_size;
    uint32_t       cmd_count;
    const uint8_t* cmds;
    uint64_t       cmds_len;
    const uint8_t* payload;
    uint64_t       payload_len;
    uint64_t       sequence;
} ZzfxBatch;

typedef struct ZzfxSubmitResult {
    uint32_t flags;
    uint32_t presented_surfaces;
    uint64_t completed_frames;
    uint64_t reserved;
} ZzfxSubmitResult;

typedef struct ZzfxShaderStage {
    const uint8_t* code;
    uint64_t       code_len;
    const char*    entry;
    uint32_t       entry_len;
    uint32_t       reserved;
} ZzfxShaderStage;

typedef struct ZzfxShaderDesc {
    uint32_t        struct_size;
    uint32_t        format;
    uint32_t        texture_count;
    uint32_t        user_uniform_dwords;
    uint32_t        flags;
    uint32_t        reserved;
    ZzfxShaderStage vertex;
    ZzfxShaderStage fragment;
} ZzfxShaderDesc;

typedef struct ZzfxSurfaceDesc {
    uint32_t struct_size;
    uint32_t kind;
    uint32_t flags;
    uint32_t reserved;
    uint64_t handle1;
    uint64_t handle2;
    uint32_t width_hint;
    uint32_t height_hint;
} ZzfxSurfaceDesc;

typedef struct ZzfxSurfaceCaps {
    uint32_t struct_size;
    uint32_t flags;
    uint32_t native_format;
    uint32_t reserved;
} ZzfxSurfaceCaps;

typedef struct ZzfxReadRegion {
    ZzfxRect rect;
    uint8_t* dst;
    uint64_t dst_len;
} ZzfxReadRegion;

typedef struct ZzfxDebugStats {
    uint64_t live_images;
    uint64_t live_shaders;
    uint64_t live_surfaces;
    uint64_t live_pipelines;
    uint64_t submits;
    uint64_t draws;
    uint64_t binds_skipped;
    uint64_t uploaded_bytes;
} ZzfxDebugStats;

/* ZzfxNativeLoop.kind */
#define ZZFX_NATIVE_LOOP_ROTATE 0u /* turns clockwise, once around per period */
#define ZZFX_NATIVE_LOOP_PULSE  1u /* opacity eases from 1 to min_opacity and back per period */
#define ZZFX_NATIVE_LOOP_HOP    2u /* moves down by hop_px and back per period */

/* A looping visual the system's compositor shows and animates over a surface, so that the app
 * submits no GPU work while only loops move. Rectangles are in the surface's pixels from its
 * top left. */
typedef struct ZzfxNativeLoop {
    uint64_t id;             /* names the loop across calls; 0: its place in the list */
    ZzfxRect bounds;
    ZzfxRect clip;           /* empty: all of the loop within the surface */
    double   scale;          /* pixels per point */
    uint64_t sprite_id;      /* names the sprite's pixels for the cache; 0: the pixels themselves */
    const uint8_t* sprite;   /* premultiplied RGBA rows, sprite_stride apart; NULL: a rectangle of color */
    uint32_t sprite_width;
    uint32_t sprite_height;
    uint32_t sprite_stride;
    uint8_t  color[4];       /* R, G, B, A, not premultiplied */
    float    clip_radius;    /* corner radius of clip, in pixels */
    float    corner_radius;
    uint32_t kind;
    float    min_opacity;
    uint64_t period_ns;
    uint64_t phase_ns;       /* how far into its period the loop is now */
    float    hop_px;
    uint32_t reserved;
} ZzfxNativeLoop;

/* ZzfxMotionTrack.property: what of a layer a track moves */
#define ZZFX_MOTION_OPACITY     0u
#define ZZFX_MOTION_TRANSLATE_X 1u /* pixels along the axes of what holds the layer */
#define ZZFX_MOTION_TRANSLATE_Y 2u
#define ZZFX_MOTION_SCALE       3u /* about the anchor, both ways; not with the two below */
#define ZZFX_MOTION_SCALE_X     4u
#define ZZFX_MOTION_SCALE_Y     5u
#define ZZFX_MOTION_ROTATE      6u /* about the anchor, radians, clockwise on the screen */
#define ZZFX_MOTION_FRAME       7u /* which frame of ZZFX_MOTION_CONTENT_FRAMES shows: see below */
#define ZZFX_MOTION_PROPERTY_COUNT 8u

/* ZzfxMotionEase.kind */
#define ZZFX_MOTION_EASE_LINEAR 0u
#define ZZFX_MOTION_EASE_STEP   1u /* the earlier value until the later one's time */
#define ZZFX_MOTION_EASE_BEZIER 2u /* as CSS's cubic-bezier(x1, y1, x2, y2) */

/* ZzfxMotionTrack.flags */
#define ZZFX_MOTION_TRACK_ALTERNATE  (1u << 0) /* every other pass runs backwards */
#define ZZFX_MOTION_TRACK_HOLD       (1u << 1) /* the first value before, the last after; else at rest */
#define ZZFX_MOTION_TRACK_KEEP_PHASE (1u << 2) /* given again, goes on whatever begin_ns says */

/* ZzfxMotionLayer.content */
#define ZZFX_MOTION_CONTENT_NONE   0u /* a layer that only holds others */
#define ZZFX_MOTION_CONTENT_RECT   1u /* a rectangle of color with corner_radius */
#define ZZFX_MOTION_CONTENT_SPRITE 2u /* the sprite times color; color all zero: as it is */
#define ZZFX_MOTION_CONTENT_IMAGE  3u /* an image the GPU drew; no driver shows one yet */
#define ZZFX_MOTION_CONTENT_FRAMES 4u /* frames shown one at a time, times color: see ZzfxMotionFrame */

/* zzfx_surface_motion_caps */
#define ZZFX_MOTION_CAPS_TRACKS     (1u << 0) /* none, rect and sprite layers with any tracks */
#define ZZFX_MOTION_CAPS_IMAGES     (1u << 1) /* ZZFX_MOTION_CONTENT_IMAGE */
#define ZZFX_MOTION_CAPS_COMMIT_NOW (1u << 2) /* ZZFX_MOTION_COMMIT_NOW */
#define ZZFX_MOTION_CAPS_FRAMES           (1u << 3) /* ZZFX_MOTION_CONTENT_FRAMES and ZZFX_MOTION_FRAME */
#define ZZFX_MOTION_CAPS_CLIP_FADE        (1u << 4) /* ZzfxMotionLayer.clip_fade */
#define ZZFX_MOTION_CAPS_RESIDENT_SPRITES (1u << 5) /* resident keyed sprite/flipbook refs + residency query */

/* zzfx_surface_set_motion_layers flags: the layers show before the call returns, with no frame
 * and no GPU work. A surface that shows nothing yet shows them with its next present. */
#define ZZFX_MOTION_COMMIT_NOW (1u << 0)

/* The most values a ZzfxMotionTrack has. */
#define ZZFX_MOTION_MAX_KEYS 1024u

/* The most frames of ZZFX_MOTION_CONTENT_FRAMES, and the most pixels, wide or high, of the one
 * image the driver keeps them in: side by side, with a pixel around each. */
#define ZZFX_MOTION_MAX_FRAMES 4096u
#define ZZFX_MOTION_MAX_FRAMES_SIDE 8192u

/* One frame of ZZFX_MOTION_CONTENT_FRAMES: rows of premultiplied RGBA pixels, stride bytes apart.
 * Read only during the call. */
typedef struct ZzfxMotionFrame {
    const uint8_t* pixels;
    uint32_t stride;
    uint32_t reserved;
} ZzfxMotionFrame;

/* How a track gets from one value to the next. */
typedef struct ZzfxMotionEase {
    uint32_t kind;
    float    x1, y1, x2, y2;  /* ZZFX_MOTION_EASE_BEZIER: control points, x1 and x2 within 0 and 1 */
} ZzfxMotionEase;

/* Moves one property of a ZzfxMotionLayer through values over duration_ns. The arrays are read
 * only during the call.
 *
 * A track of ZZFX_MOTION_FRAME is on a layer of ZZFX_MOTION_CONTENT_FRAMES alone. Its values are
 * frames, counted from 0 and held within those there are, each of which shows from its time until
 * the next one's: it jumps, and eases is NULL. The last value, at time 1, is the one before it
 * over again. With no such track the first frame shows. */
typedef struct ZzfxMotionTrack {
    const float* values;          /* count values; one: no motion, the fields after flags ignored */
    const float* times;           /* count times in a pass, 0 first, 1 last, none going back; NULL: even */
    const ZzfxMotionEase* eases;  /* count - 1 easings; NULL: linear */
    uint32_t count;
    uint8_t  property;
    uint8_t  flags;
    uint16_t reserved;
    uint64_t duration_ns;         /* one pass */
    double   repeat;              /* passes; 0: one, infinity: without end */
    int64_t  begin_ns;            /* when the first pass starts, from the call: before 0, it has */
} ZzfxMotionTrack;

/* Something the system's compositor shows over a surface and moves by itself, so that the app
 * submits no GPU work while only such layers move. Lengths are in the surface's pixels. */
typedef struct ZzfxMotionLayer {
    uint64_t id;              /* names the layer across calls; 0: its place in the list. Unique. */
    uint64_t parent;          /* the ID of the layer this one is in, earlier in the list; 0: the surface */
    ZzfxRect frame;           /* at rest, from the top left of the surface or of the parent's frame */
    ZzfxRect clip;            /* what shows, fixed in frame coordinates. Empty with radius or fade uses frame */
    double   scale;           /* pixels per point; 0 or less: the first layer's, or 1 */
    float    anchor_x;        /* the point it scales and turns about, from frame's top left */
    float    anchor_y;
    float    clip_radius;     /* corner radius of clip; clip empty, of frame */
    float    corner_radius;
    uint8_t  color[4];        /* R, G, B, A, not premultiplied */
    uint32_t content;
    uint64_t sprite_id;       /* with sprite_version, names the pixels: not read when given before */
    uint64_t sprite_version;
    const uint8_t* sprite;    /* premultiplied RGBA rows, sprite_stride apart */
    uint32_t sprite_width;
    uint32_t sprite_height;
    uint32_t sprite_stride;
    /* ZZFX_MOTION_CONTENT_FRAMES: sprite points at sprite_stride ZzfxMotionFrames instead, each
     * of sprite_width by sprite_height pixels, at most ZZFX_MOTION_MAX_FRAMES of them. It may be
     * NULL for frames that a layer of the last layers set shows under the same name, size,
     * number and color. */
    uint32_t track_count;
    const ZzfxMotionTrack* tracks;  /* one a property at most */
    /* Top, bottom, left, right in pixels. Smoothstep inward from clear to opaque.
     * Zero leaves an edge hard. Empty clip uses frame. Requires ZZFX_MOTION_CAPS_CLIP_FADE.
     * Drivers also accept the original 128-byte layer without this field. */
    float clip_fade[4];
} ZzfxMotionLayer;

/* ZzfxMemoryStats.flags: device_allocated_bytes is the device's own count. */
#define ZZFX_MEMORY_STATS_DEVICE_ALLOCATED (1u << 0)

/* What a device holds on the GPU; every field is bytes or a count. */
typedef struct ZzfxMemoryStats {
    uint32_t struct_size;            /* in: sizeof(ZzfxMemoryStats) as the caller knows it */
    uint32_t flags;
    uint64_t device_allocated_bytes; /* all the graphics API says the device allocated */
    uint64_t image_bytes;            /* textures of live offscreen images, depth included */
    uint64_t image_count;
    uint64_t released_image_bytes;   /* disposed images' textures a pending submission may still hold (upper bound) */
    uint64_t pooled_buffer_bytes;    /* idle buffers kept for reuse */
    uint64_t pooled_buffer_count;
    uint64_t in_flight_buffer_bytes; /* buffers of submissions not yet reclaimed, as of the last submission */
    uint64_t in_flight_buffer_count;
    uint64_t in_flight_submissions;
    uint64_t upload_arena_bytes;     /* the shared upload arena */
    uint64_t readback_buffer_bytes;  /* the buffer kept for reading pixels back */
    uint64_t committed_command_buffers; /* command buffers committed since the device was created */
} ZzfxMemoryStats;

typedef struct ZzfxUploadArena {
    uint32_t struct_size;
    uint32_t arena_id;
    uint8_t* ptr;
    uint64_t capacity;
    uint32_t alignment;
    uint32_t flags;
    uint32_t row_pitch_alignment;
    uint32_t reserved; /* Optional uniform buffer offset alignment (power of 2, >= 16); 0 falls back to alignment. */
} ZzfxUploadArena;

/* Linux Vulkan DMA-BUF import & DRM query structs (optional exports) */
typedef struct ZzfxDMABufPlane {
    int32_t  fd;
    uint32_t stride;
    uint32_t offset;
    uint32_t reserved;
    uint64_t modifier;
} ZzfxDMABufPlane;

/* The fence of sync_file_fd must signal. The first submission that reads the image waits for it at
 * ALL_COMMANDS on the only graphics queue, so a fence that never signals stalls every later
 * submission too. */
typedef struct ZzfxDMABufDesc {
    uint32_t        struct_size;
    uint32_t        width;
    uint32_t        height;
    uint32_t        fourcc;
    int32_t         sync_file_fd; /* -1 if none: the DMA-BUF's implicit fences are then waited for,
                                   * where the kernel can export them (Linux 6.0) */
    uint32_t        plane_count;  /* 1..ZZFX_DMABUF_MAX_PLANES */
    ZzfxDMABufPlane planes[4];
} ZzfxDMABufDesc;

typedef struct ZzfxVulkanDRMModifier {
    uint32_t fourcc;
    uint32_t reserved;
    uint64_t modifier;
} ZzfxVulkanDRMModifier;

typedef struct ZzfxVulkanDRMInfo {
    uint32_t struct_size;
    uint32_t available;      /* 1 if Vulkan DMA-BUF import extensions are active */
    uint32_t has_render;     /* 1 if render_major/render_minor are valid */
    uint32_t modifier_count; /* total supported (fourcc, modifier) pairs */
    int64_t  render_major;
    int64_t  render_minor;
} ZzfxVulkanDRMInfo;

/* macOS Metal IOSurface & Windows Direct3D 12 shared texture external image structs (optional exports) */
typedef struct ZzfxMetalExternalInfo {
    uint32_t struct_size;
    uint32_t available;             /* 0 or 1 */
    uint32_t supports_opaque;       /* 1 if MTLTextureSwizzle is available */
    uint32_t supports_shared_event; /* 0 in v1 (reserved) */
    uint32_t format_count;          /* <= ZZFX_EXTERNAL_MAX_FORMATS */
    uint32_t formats[ZZFX_EXTERNAL_MAX_FORMATS]; /* OSType: 'BGRA', 'RGBA'; never an NV12 one */
    uint32_t nv12_flags;            /* ZZFX_EXTERNAL_NV12_FLAG_*; was reserved (0) */
} ZzfxMetalExternalInfo;

typedef struct ZzfxIOSurfaceDesc {
    uint32_t struct_size;
    uint32_t flags;                 /* ZZFX_EXTERNAL_IMAGE_FLAG_OPAQUE; other bits must be 0 */
    uint64_t surface;               /* IOSurfaceRef as uintptr (non-zero) */
    uint64_t shared_event;          /* reserved (must be 0 in v1) */
    uint64_t shared_event_value;    /* reserved (must be 0 in v1) */
} ZzfxIOSurfaceDesc;

typedef struct ZzfxDX12ExternalInfo {
    uint32_t struct_size;
    uint32_t available;               /* 0 or 1 */
    uint32_t adapter_luid_low;        /* Win32 LUID.LowPart */
    int32_t  adapter_luid_high;       /* Win32 LUID.HighPart */
    uint32_t supports_fence;          /* 0 or 1 */
    uint32_t supports_opaque_swizzle; /* 0 or 1 */
    uint32_t format_count;            /* <= ZZFX_EXTERNAL_MAX_FORMATS */
    uint32_t formats[ZZFX_EXTERNAL_MAX_FORMATS]; /* DXGI_FORMAT: 87, 88, 28; never 103 (NV12) */
    uint32_t nv12_flags;              /* ZZFX_EXTERNAL_NV12_FLAG_*; was reserved (0) */
} ZzfxDX12ExternalInfo;

typedef struct ZzfxD3DTextureDesc {
    uint32_t struct_size;
    uint32_t flags;                   /* ZZFX_EXTERNAL_IMAGE_FLAG_OPAQUE; other bits must be 0 */
    uint64_t handle;                  /* Windows NT HANDLE for shared 2D texture (non-zero) */
    uint64_t fence;                   /* optional Windows NT HANDLE for ID3D12Fence (0 = ready) */
    uint64_t fence_value;             /* ignored when fence == 0 */
} ZzfxD3DTextureDesc;

/* What zzfx_image_import_iosurface_nv12, zzfx_image_import_d3d_texture_nv12 and
 * zzfx_image_import_dmabuf_nv12 imported. 32 bytes, aligned to 4. */
typedef struct ZzfxExternalNV12Out {
    uint32_t struct_size; /* in: sizeof(ZzfxExternalNV12Out), exactly */
    uint32_t width;       /* luma width, > 0 */
    uint32_t height;      /* luma height, > 0 */
    uint32_t uv_width;    /* chroma width, (width + 1) / 2; 0 for a single-plane image */
    uint32_t uv_height;   /* chroma height, (height + 1) / 2; 0 for a single-plane image */
    uint32_t yuv_matrix;  /* ZZFX_YUV_MATRIX_*; 0 for a single-plane image */
    uint32_t yuv_range;   /* ZZFX_YUV_RANGE_*; 0 for a single-plane image */
    uint32_t reserved;    /* 0 */
} ZzfxExternalNV12Out;

/* Command records (8-byte aligned inside ZzfxBatch.cmds) */
typedef struct ZzfxVerticesHost {
    const float*    vertices;
    const uint32_t* indices;
    uint64_t        reserved;
} ZzfxVerticesHost;

typedef struct ZzfxVerticesShared {
    uint32_t arena_id;
    uint32_t v_offset;
    uint32_t v_bytes;
    uint32_t i_offset;
    uint32_t i_bytes;
    uint32_t reserved;
} ZzfxVerticesShared;

/* ZZFX_OP_SET_VERTICES: binds vertices and 32-bit indices for subsequent
 * ZZFX_OP_DRAW_TRIANGLES records, in this batch and in later batches until the
 * next binding, a non-intermediate flush, a failed zzfx_submit or
 * zzfx_read_pixels, or zzfx_device_trim. A record with vertex_float_count == 0 or
 * index_count == 0 binds nothing. Every index must be less than
 * vertex_float_count / ZZFX_VERTEX_FLOAT_COUNT; Pass 1 rejects the batch with
 * ZZFX_ERR_INVALID_ARGUMENT otherwise (for ZZFX_VERTICES_SHARED_ARENA records,
 * on backends whose arena the CPU can read cheaply). */
typedef struct ZzfxCmdSetVertices {
    ZzfxCmdHeader hdr;
    uint32_t      vertex_float_count;
    uint32_t      index_count;
    union {
        ZzfxVerticesHost   host;
        ZzfxVerticesShared shared;
    } data;
} ZzfxCmdSetVertices;

typedef struct ZzfxQuadInstance {
    float dst_x0, dst_y0, dst_x1, dst_y1;
    float src_x0, src_y0, src_x1, src_y1;
    float color_r, color_g, color_b, color_a;
} ZzfxQuadInstance;

typedef struct ZzfxQuadsHost {
    const ZzfxQuadInstance* quads;
    uint64_t                reserved;
} ZzfxQuadsHost;

typedef struct ZzfxQuadsShared {
    uint32_t arena_id;
    uint32_t offset;
    uint32_t bytes;
    uint32_t reserved;
} ZzfxQuadsShared;

/* ZZFX_OP_SET_QUADS (backends advertising ZZFX_CAP_INSTANCED_QUADS): binds
 * quad_count ZzfxQuadInstance records, by host pointer or, with
 * ZZFX_QUADS_SHARED_ARENA, from the shared upload arena (bytes must equal
 * quad_count * sizeof(ZzfxQuadInstance)), for subsequent ZZFX_OP_DRAW_QUADS
 * records. The binding lasts as long as a ZZFX_OP_SET_VERTICES binding does. */
typedef struct ZzfxCmdSetQuads {
    ZzfxCmdHeader hdr;
    uint32_t      quad_count;
    uint32_t      reserved;
    union {
        ZzfxQuadsHost   host;
        ZzfxQuadsShared shared;
    } data;
} ZzfxCmdSetQuads;

typedef struct ZzfxCmdNewImage {
    ZzfxCmdHeader hdr;
    uint32_t      id;
    uint32_t      width;
    uint32_t      height;
    uint32_t      internal_width;
    uint32_t      internal_height;
    uint32_t      reserved;
} ZzfxCmdNewImage;

typedef struct ZzfxCmdNewScreenImage {
    ZzfxCmdHeader hdr;
    uint64_t      surface_handle;
    uint32_t      id;
    uint32_t      width;
    uint32_t      height;
    uint32_t      reserved;
} ZzfxCmdNewScreenImage;

typedef struct ZzfxCmdDisposeImage {
    ZzfxCmdHeader hdr;
    uint32_t      id;
    uint32_t      reserved;
} ZzfxCmdDisposeImage;

typedef struct ZzfxCmdDisposeShader {
    ZzfxCmdHeader hdr;
    uint32_t      id;
    uint32_t      reserved;
} ZzfxCmdDisposeShader;

typedef struct ZzfxCmdDisposeSurface {
    ZzfxCmdHeader hdr;
    uint64_t      surface_handle;
} ZzfxCmdDisposeSurface;

typedef struct ZzfxPixelsRegion {
    ZzfxRect rect;
    uint32_t payload_offset;
    uint32_t payload_len;
} ZzfxPixelsRegion;

typedef struct ZzfxCmdWritePixels {
    ZzfxCmdHeader hdr;
    uint32_t      image_id;
    uint32_t      count;
    /* Followed by ZzfxPixelsRegion[count] */
} ZzfxCmdWritePixels;

typedef struct ZzfxDrawRegion {
    ZzfxRect rect;
    uint32_t index_count;
    uint32_t reserved;
} ZzfxDrawRegion;

typedef struct ZzfxCmdDrawTriangles {
    ZzfxCmdHeader   hdr;
    uint32_t        dst_id;
    uint32_t        shader_id;
    uint32_t        src_ids[4];
    uint32_t        index_offset;
    uint32_t        region_count;
    ZzfxBlend       blend;
    uint16_t        reserved0;
    uint64_t        internal_version;
    uint64_t        user_version;
    uint32_t        internal_offset;
    uint32_t        user_offset;
    uint32_t        user_dwords;
    ZzfxRenderState render_state;
    /* Followed by ZzfxDrawRegion[region_count] */
} ZzfxCmdDrawTriangles;

/* ZZFX_OP_DRAW_QUADS (backends advertising ZZFX_CAP_INSTANCED_QUADS): draws
 * instanced quads from the ZZFX_OP_SET_QUADS binding with a 2D shader. The
 * record has the ZzfxCmdDrawTriangles layout, counted in quads instead of
 * indices: quads [quad_offset, quad_offset + sum of the regions' quad_count)
 * must lie within the bound quad_count, else ZZFX_ERR_INVALID_ARGUMENT. */
typedef struct ZzfxQuadRegion {
    ZzfxRect rect;
    uint32_t quad_count;
    uint32_t reserved;
} ZzfxQuadRegion;

typedef struct ZzfxCmdDrawQuads {
    ZzfxCmdHeader   hdr;
    uint32_t        dst_id;
    uint32_t        shader_id;
    uint32_t        src_ids[4];
    uint32_t        quad_offset;
    uint32_t        region_count;
    ZzfxBlend       blend;
    uint16_t        reserved0;
    uint64_t        internal_version;
    uint64_t        user_version;
    uint32_t        internal_offset;
    uint32_t        user_offset;
    uint32_t        user_dwords;
    ZzfxRenderState render_state;
    /* Followed by ZzfxQuadRegion[region_count] */
} ZzfxCmdDrawQuads;

typedef struct ZzfxCmdSetDamage {
    ZzfxCmdHeader hdr;
    uint64_t      surface_handle;
    uint32_t      count;
    uint32_t      reserved;
    /* Followed by ZzfxRect[count] (0 if count == ZZFX_DAMAGE_FULL) */
} ZzfxCmdSetDamage;

typedef struct ZzfxCmdClearDepth {
    ZzfxCmdHeader hdr;
    uint32_t      image_id;
    float         depth;
    ZzfxRect      rect;
} ZzfxCmdClearDepth;

/* Exported functions (17)
 *
 * Surface handles are 64-bit generational tokens:
 *   surface_handle = ((uint64_t)generation << 32) | (uint64_t)slot_id
 *   with generation >= 1 and slot_id >= 1 (0 is invalid).
 *
 * Thread affinity tags on each declaration below:
 *   [any-thread]        Safe to call concurrently from any thread.
 *   [main-thread]       Must be called on the main / host UI thread (for
 *                       zzfx_present_on_main_thread, inline fallback on the
 *                       serialized caller thread is permitted when no
 *                       main-thread runner is installed).
 *   [render-serialized] Externally serialized render operations; must never
 *                       run concurrently with other [render-serialized] calls
 *                       (normally called on the render thread, or on the main
 *                       thread before render startup / after render shutdown).
 */

/* [any-thread] Returns ZZFX_DRIVER_ABI_VERSION. Lock-free. */
uint32_t   zzfx_abi_version(void);

/* [main-thread] Creates a driver device; validates ABI version before writing outputs. */
ZzfxStatus zzfx_device_create(const ZzfxDeviceOptions* opts, ZzfxDevice** out_dev, ZzfxDriverCaps* out_caps, char* err, size_t cap);

/* [main-thread] Destroys a device after render execution has drained and stopped.
 * Valid even after ZZFX_ERR_DEVICE_LOST; returns ZZFX_ERR_LEAK_DETECTED on leaks. */
ZzfxStatus zzfx_device_destroy(ZzfxDevice* dev, char* err, size_t cap);

/* [any-thread] Configures main-thread presentation mode (atomic/synchronized). No-op if lost. */
void       zzfx_device_set_main_thread_mode(ZzfxDevice* dev, uint32_t mode);

/* [render-serialized] Waits for GPU idle and reclaims high-water backend memory caches/pools. */
ZzfxStatus zzfx_device_trim(ZzfxDevice* dev, char* err, size_t cap);

/* [render-serialized] Validates (Pass 1) and replays (Pass 2 + HandleUndo) a command batch,
 * then flushes per flush_mode.
 * Surface resize (ZZFX_OP_NEW_SCREEN_IMAGE) and disposal (ZZFX_OP_DISPOSE_SURFACE)
 * execute strictly through this serialized command stream.
 * Pre-submit recoverable errors roll back newly created handles and abort uncommitted batch
 * state without latching device_lost; uncertain submit/wait failures may latch internal
 * device_lost even when returning a non-DEVICE_LOST code. */
ZzfxStatus zzfx_submit(ZzfxDevice* dev, const ZzfxBatch* batch, uint32_t flush_mode, ZzfxSubmitResult* out_res, char* err, size_t cap);

/* [render-serialized] Compiles and registers a shader under shader_id.
 * Recoverable errors (e.g. ZZFX_ERR_SHADER_COMPILE, ZZFX_ERR_OUT_OF_MEMORY) leave device alive. */
ZzfxStatus zzfx_create_shader(ZzfxDevice* dev, uint32_t shader_id, const ZzfxShaderDesc* desc, char* err, size_t cap);

/* [render-serialized] Reads image pixels into regions. Callers must flush any prior pending
 * commands via zzfx_submit(ZZFX_FLUSH_INTERMEDIATE) before calling zzfx_read_pixels. */
ZzfxStatus zzfx_read_pixels(ZzfxDevice* dev, uint32_t image_id,
                            const ZzfxReadRegion* regions, uint32_t region_count, char* err, size_t cap);

/* [render-serialized] Completes a forced/synchronous frame (e.g. live-resize presentation barrier). */
ZzfxStatus zzfx_finish_forced_frame(ZzfxDevice* dev, char* err, size_t cap);

/* [main-thread] Performs deferred presentation on the main/host thread when requested by submit
 * (or inline on the serialized caller thread when no main-thread runner is installed). */
ZzfxStatus zzfx_present_on_main_thread(ZzfxDevice* dev, char* err, size_t cap);

/* [main-thread] Same as zzfx_present_on_main_thread, but skips the trailing CATransaction flush
 * on Metal so the caller can commit sibling native view mutations in the same transaction.
 * An optional export. */
ZzfxStatus zzfx_present_on_main_thread_no_flush(ZzfxDevice* dev, char* err, size_t cap);

/* [main-thread] Presents at most one queued main-thread surface item, writing its surface_handle
 * to out_surface_handle (0 when the queue is empty). When flush_flag is 0 on Metal, skips the
 * trailing CATransaction flush so the caller can run hooks for that specific surface inside the
 * same transaction. An optional export. */
ZzfxStatus zzfx_present_next_on_main_thread(ZzfxDevice* dev, uint32_t flush_flag, uint64_t* out_surface_handle, char* err, size_t cap);

/* [any-thread] Returns 1 if the device/window is currently occluded, 0 otherwise (or if lost). */
uint32_t   zzfx_device_is_occluded(ZzfxDevice* dev);

/* [main-thread] Registers a native window surface and writes its 64-bit generational token to
 * out_surface_handle. Subsequent resize/dispose executes via zzfx_submit ([render-serialized]). */
ZzfxStatus zzfx_surface_create(ZzfxDevice* dev, const ZzfxSurfaceDesc* desc,
                               uint64_t* out_surface_handle, ZzfxSurfaceCaps* out_caps, char* err, size_t cap);

/* [any-thread] Updates host window state flags (ZZFX_WINDOW_*) for surface_handle. No-op if lost or stale. */
void       zzfx_surface_set_window_state(ZzfxDevice* dev, uint64_t surface_handle, uint32_t state_flags);

/* [any-thread] Returns 1 if surface_handle's last presented backbuffer contents were preserved, 0 otherwise. */
uint32_t   zzfx_surface_kept(ZzfxDevice* dev, uint64_t surface_handle);

/* [any-thread] Clears preserved backbuffer state for surface_handle so the next frame redraws fresh.
 * No-op if lost or stale. */
void       zzfx_surface_reset_kept(ZzfxDevice* dev, uint64_t surface_handle);

/* [render-serialized] Snapshots non-atomic backend diagnostic counters into out.
 * Must not run concurrently with render execution; remains safe to call after device_lost. */
ZzfxStatus zzfx_debug_stats(ZzfxDevice* dev, ZzfxDebugStats* out);

/* [any-thread] Reports what the device holds on the GPU into out, whose struct_size the caller
 * sets. ZZFX_ERR_UNSUPPORTED where the backend does not count it. Not part of the required
 * symbol set of ABI v3: a host looks it up and does without it in an older driver. */
ZzfxStatus zzfx_memory_stats(ZzfxDevice* dev, ZzfxMemoryStats* out);

/* [any-thread] Whether surface_handle shows loops: 1 on Metal for a surface on the IOSurface
 * swap chain, 0 otherwise. An optional export, as zzfx_memory_stats is. */
uint32_t   zzfx_surface_supports_loops(ZzfxDevice* dev, uint64_t surface_handle);

/* [any-thread] Sets the loops surface_handle shows from its next present on, replacing those set
 * before; count 0 shows none. The loops and their sprites' pixels are copied before it returns.
 * loop_size is sizeof(ZzfxNativeLoop) as the caller knows it. ZZFX_ERR_UNSUPPORTED when the
 * surface shows no loops, and nothing changes on any error. An optional export. */
ZzfxStatus zzfx_surface_set_loops(ZzfxDevice* dev, uint64_t surface_handle, const ZzfxNativeLoop* loops, uint32_t count, uint32_t loop_size);

/* [any-thread] What of motion layers surface_handle shows, ZZFX_MOTION_CAPS_*: 0 for a surface
 * that shows none. An optional export, as zzfx_memory_stats is. */
uint32_t   zzfx_surface_motion_caps(ZzfxDevice* dev, uint64_t surface_handle);

/* [any-thread] Sets the layers surface_handle shows, the later in the list over the earlier,
 * replacing those and the loops set before, which are such layers; count 0 shows none. They show
 * from the surface's next present on, or with ZZFX_MOTION_COMMIT_NOW in flags before the call
 * returns. A track given again with the same fields, and a begin within 4 ms of the one it has,
 * goes on as it is. What is kept is copied before the call returns. layer_size and track_size are
 * sizeof(ZzfxMotionLayer) and sizeof(ZzfxMotionTrack) as the caller knows them.
 * ZZFX_ERR_UNSUPPORTED when the surface shows no layers such as these, ZZFX_ERR_INVALID_ARGUMENT
 * when they are not well formed; nothing changes on any error. An optional export. */
ZzfxStatus zzfx_surface_set_motion_layers(ZzfxDevice* dev, uint64_t surface_handle, const ZzfxMotionLayer* layers, uint32_t count, uint32_t layer_size, uint32_t track_size, uint32_t flags);

/* [any-thread] Whether surface_handle currently holds a GPU-resident sprite or flip book for
 * (sprite_id, sprite_version) (both non-zero) in its pending layers or GPU caches: 1 if resident,
 * 0 otherwise (or if lost, stale, or unsupported). An optional export. */
uint32_t   zzfx_surface_has_motion_sprite(ZzfxDevice* dev, uint64_t surface_handle, uint64_t sprite_id, uint64_t sprite_version);

/* [any-thread] Frame count (> 0) of a GPU-resident flip book matching (sprite_id, sprite_version,
 * color_rgba) on surface_handle, or 0 if none is resident. color_rgba packs R in bits 0..7, G in
 * 8..15, B in 16..23, A in 24..31 (0 means untinted). An optional export. */
uint32_t   zzfx_surface_motion_frames_count(ZzfxDevice* dev, uint64_t surface_handle, uint64_t sprite_id, uint64_t sprite_version, uint32_t color_rgba);

/* [any-thread] Whether surface_handle supports dynamic layer opacity (zzfx_surface_set_opaque) for
 * hole-punch native child underlays: 1 on Metal and on DirectX 12 DirectComposition surfaces, 0
 * otherwise. Both also support zzfx_surface_request_main_thread_present, but on DirectComposition
 * underlay visuals are positioned with the zzfx_surface_dcomp_* exports, and a library older than
 * zzfx_finish_sync_present ignores the request there. An optional export. */
uint32_t   zzfx_surface_supports_underlay(ZzfxDevice* dev, uint64_t surface_handle);

/* [any-thread] Updates target opacity for surface_handle. On Metal the change lands in the same
 * transaction as the next present. On DirectX 12 DirectComposition it applies from the next frame
 * drawn to the surface after the call (a frame already drawn but not yet presented keeps the old
 * mode): the swapchain is recreated for that frame, and the window keeps showing the old one until
 * the new one's first frame is presented and finished by the GPU.
 * No-op if lost, stale, or unsupported. An optional export. */
void       zzfx_surface_set_opaque(ZzfxDevice* dev, uint64_t surface_handle, uint32_t opaque_flag);

/* [any-thread] Requests that the next present of surface_handle leave its last step to the caller, who
 * can so change native views or visuals together with the frame (one-shot, consumed when a batch is
 * submitted with ZZFX_FLUSH_PRESENT, which then sets ZZFX_RESULT_NEEDS_MAIN_THREAD_PRESENT). On Metal
 * that step is zzfx_present_on_main_thread, on DirectComposition zzfx_finish_sync_present. On
 * DirectComposition, the request should come before the frame's first draw to the surface; the frame
 * and the changes can else, if rarely, show one refresh apart. No-op if lost, stale, or unsupported.
 * An optional export. */
void       zzfx_surface_request_main_thread_present(ZzfxDevice* dev, uint64_t surface_handle);

/* [any-thread] zzfx_surface_request_main_thread_present on a DirectComposition surface, but only if the
 * frame of the next present can wait for the caller's changes. Returns 1 if it can: the frame has not
 * been drawn to yet, or the window does not show the swapchain that it is in. Otherwise returns 0 and
 * requests nothing. Even after 1, the frame and the changes can, if rarely, show one refresh apart: if
 * no other swapchain can be created, or while the compositor makes no frames or only a few per second,
 * such as while the display is off or a remote session is disconnected. Returns 0 if lost, stale, or on other backends. An optional export. */
uint32_t   zzfx_surface_try_sync_present(ZzfxDevice* dev, uint64_t surface_handle);

/* [any-thread] Returns the borrowed IDCompositionDevice* backing surface_handle on Windows DX12
 * DirectComposition surfaces, or NULL otherwise. It is not AddRef'd and is released when the
 * surface is disposed. An optional export. */
void*      zzfx_surface_dcomp_device(ZzfxDevice* dev, uint64_t surface_handle);

/* [any-thread] Allocates a new IDCompositionVisual* inserted into surface_handle's DirectComposition
 * root container visual BELOW the swapchain visual. An optional export. */
ZzfxStatus zzfx_surface_dcomp_create_underlay_visual(ZzfxDevice* dev, uint64_t surface_handle,
                                                     void** out_visual, char* err, size_t cap);

/* [any-thread] Updates the surface-pixel bounds (offset and visual-local clip), the surface-pixel
 * clip (NULL or empty clips to bounds), and the visibility of an underlay visual owned by
 * surface_handle. bounds must not be NULL. Returns ZZFX_ERR_UNSUPPORTED on backends without
 * DirectComposition. An optional export. */
ZzfxStatus zzfx_surface_dcomp_set_underlay_visual_bounds(ZzfxDevice* dev, uint64_t surface_handle,
                                                         void* visual,
                                                         const ZzfxRect* bounds, const ZzfxRect* clip,
                                                         uint32_t visible, char* err, size_t cap);

/* [any-thread] Sets (has_color != 0) or removes (has_color == 0) the opaque solid background that
 * is shown directly behind visual, an underlay visual owned by surface_handle, wherever the visual
 * is visible: it follows the bounds, clip and visibility of
 * zzfx_surface_dcomp_set_underlay_visual_bounds. rgb is 0x00RRGGBB; with has_color != 0 its high
 * byte must be 0, and with has_color == 0 it is ignored. Removing a background that is not there
 * succeeds. As with the other changes to a visual, the change shows with the next commit of the
 * surface's IDCompositionDevice (zzfx_surface_dcomp_commit, or zzfx_finish_sync_present for a
 * surface with a request). The call may wait for the GPU, and may fail with ZZFX_ERR_DEVICE_LOST.
 * surface_handle must not be 0 and visual not NULL. Returns ZZFX_ERR_UNSUPPORTED on backends
 * without DirectComposition. An optional export, found by its symbol apart from the other
 * zzfx_surface_dcomp_* exports: a library older than it has them without it. */
ZzfxStatus zzfx_surface_dcomp_set_underlay_visual_background(ZzfxDevice* dev, uint64_t surface_handle,
                                                             void* visual,
                                                             uint32_t has_color, uint32_t rgb,
                                                             char* err, size_t err_cap);

/* [any-thread] Removes visual from surface_handle's DirectComposition root visual and releases it.
 * Visuals are identified by pointer, so a removed visual's address may be reused by a later
 * zzfx_surface_dcomp_create_underlay_visual: callers must not use a removed visual again.
 * An optional export. */
void       zzfx_surface_dcomp_remove_underlay_visual(ZzfxDevice* dev, uint64_t surface_handle, void* visual);

/* [any-thread] Commits surface_handle's IDCompositionDevice under the surface lock, serialized
 * against the driver's own swapchain updates. The driver also commits the same device when it
 * creates, resizes or recreates the swapchain, which publishes any visual changes the caller has
 * made but not committed yet; callers that need several changes to appear together must make them
 * back to back and commit without drawing in between, or between a submit that returned
 * ZZFX_RESULT_NEEDS_MAIN_THREAD_PRESENT and zzfx_finish_sync_present. There this does nothing and
 * returns ZZFX_OK for a surface with a request, as zzfx_finish_sync_present commits.
 * An optional export. */
ZzfxStatus zzfx_surface_dcomp_commit(ZzfxDevice* dev, uint64_t surface_handle, char* err, size_t cap);

/* [render-serialized] Ends the present of a submit that returned
 * ZZFX_RESULT_NEEDS_MAIN_THREAD_PRESENT on DirectX 12. Each surface with a request
 * (zzfx_surface_request_main_thread_present), drawn or not, shows its frame in one commit with the
 * changes made to its underlay visuals since the submit. Must be called before the next submit. The
 * caller must hold no lock that its main thread needs while it changes the visuals there. After a failed
 * commit, the next present tries again. It is returned from a surface's third one in a row on, or at once
 * if the device is lost. The submission's ZZFX_RESULT_OCCLUDED does not know of the frames presented
 * here; zzfx_device_is_occluded does afterwards. An optional export. */
ZzfxStatus zzfx_finish_sync_present(ZzfxDevice* dev, char* err, size_t cap);

/* [any-thread] Queries the Vulkan physical device's DRM render node and supported DMA-BUF
 * (fourcc, modifier) pairs. Writes up to mod_cap entries into out_mods (if non-NULL) and always
 * stores the total available pair count in out_info->modifier_count. An optional export. */
ZzfxStatus zzfx_vulkan_drm_info(ZzfxDevice* dev, ZzfxVulkanDRMInfo* out_info,
                                ZzfxVulkanDRMModifier* out_mods, uint32_t mod_cap,
                                char* err, size_t cap);

/* [render-serialized] Imports a Linux DMA-BUF as an unmanaged read-only sampled texture under
 * image_id. The caller retains ownership of all FDs in desc (the driver duplicates FDs it hands
 * to Vulkan and closes duplicates on error). release_token (optional, 0 for none) is reported by
 * zzfx_image_retire_poll only after image_id has been disposed AND every GPU submission referencing
 * it has completed. Single-plane formats only: ZZFX_DRM_FORMAT_NV12 fails with
 * ZZFX_ERR_UNSUPPORTED (see zzfx_image_import_dmabuf_nv12). An optional export. */
ZzfxStatus zzfx_image_import_dmabuf(ZzfxDevice* dev, uint32_t image_id,
                                    const ZzfxDMABufDesc* desc, uint64_t release_token,
                                    char* err, size_t cap);

/* [any-thread] Queries macOS Metal IOSurface external image import capabilities into out_info.
 * The caller must set out_info->struct_size = sizeof(ZzfxMetalExternalInfo); any other value
 * fails with ZZFX_ERR_INVALID_ARGUMENT without reading or writing past struct_size. Returns
 * ZZFX_ERR_UNSUPPORTED on backends that do not support Metal IOSurface import. An optional export. */
ZzfxStatus zzfx_metal_external_info(ZzfxDevice* dev, ZzfxMetalExternalInfo* out_info,
                                    char* err, size_t cap);

/* [render-serialized] Imports a macOS IOSurface as an unmanaged read-only sampled texture under
 * image_id, writing its authoritative dimensions to *out_width and *out_height on success.
 * The caller must set desc->struct_size = sizeof(ZzfxIOSurfaceDesc); any other value fails with
 * ZZFX_ERR_INVALID_ARGUMENT without reading past struct_size. The caller retains ownership of
 * desc->surface (the driver retains and increments its use count until GPU reads complete).
 * release_token (optional, 0 for none) is reported by zzfx_image_retire_poll only after image_id
 * has been disposed AND every GPU submission referencing it has completed. On failure,
 * release_token is NOT registered and out_width/out_height are unchanged. Single-plane pixel
 * formats only (see zzfx_image_import_iosurface_nv12). An optional export. */
ZzfxStatus zzfx_image_import_iosurface(ZzfxDevice* dev, uint32_t image_id,
                                       const ZzfxIOSurfaceDesc* desc, uint64_t release_token,
                                       uint32_t* out_width, uint32_t* out_height,
                                       char* err, size_t cap);

/* [any-thread] Queries Windows Direct3D 12 shared texture external image import capabilities
 * (adapter LUID, fence/swizzle support, and supported DXGI formats) into out_info.
 * The caller must set out_info->struct_size = sizeof(ZzfxDX12ExternalInfo); any other value
 * fails with ZZFX_ERR_INVALID_ARGUMENT without reading or writing past struct_size. Returns
 * ZZFX_ERR_UNSUPPORTED on backends that do not support D3D12 shared texture import. An optional export. */
ZzfxStatus zzfx_dx12_external_info(ZzfxDevice* dev, ZzfxDX12ExternalInfo* out_info,
                                   char* err, size_t cap);

/* [render-serialized] Imports a Windows Direct3D shared 2D texture NT handle as an unmanaged
 * read-only sampled texture under image_id, writing its authoritative dimensions to *out_width
 * and *out_height on success. The caller must set desc->struct_size = sizeof(ZzfxD3DTextureDesc);
 * any other value fails with ZZFX_ERR_INVALID_ARGUMENT without reading past struct_size. The
 * caller retains ownership of desc->handle and desc->fence (the driver opens its own COM
 * references). release_token (optional, 0 for none) is reported by zzfx_image_retire_poll only
 * after image_id has been disposed AND every GPU submission referencing it has completed. On
 * failure, release_token is NOT registered and out_width/out_height are unchanged.
 * Single-plane formats only (see zzfx_image_import_d3d_texture_nv12). An optional export. */
ZzfxStatus zzfx_image_import_d3d_texture(ZzfxDevice* dev, uint32_t image_id,
                                         const ZzfxD3DTextureDesc* desc, uint64_t release_token,
                                         uint32_t* out_width, uint32_t* out_height,
                                         char* err, size_t cap);

/* The three _nv12 imports below take the same descriptors as the imports above and add NV12.
 * They share one contract:
 *
 * - out must not be NULL, and out->struct_size must equal sizeof(ZzfxExternalNV12Out).
 * - y_image_id and uv_image_id must be non-zero, different, and both unused.
 * - A single-plane surface (a format the import above takes) registers y_image_id alone and leaves
 *   uv_image_id unused; out->uv_width, uv_height, yuv_matrix and yuv_range are 0.
 * - An NV12 surface registers y_image_id as its luma plane (one channel) and uv_image_id as its
 *   chroma plane (two channels). Both are read-only sampled textures over one backing, kept until
 *   both are disposed. out->uv_width and out->uv_height are greater than 0. Neither plane can be
 *   read with zzfx_read_pixels. ZZFX_EXTERNAL_IMAGE_FLAG_OPAQUE is ignored.
 * - release_token (optional, 0 for none) is reported by zzfx_image_retire_poll once, only after
 *   every image registered here has been disposed AND every GPU submission referencing any of
 *   them has completed.
 * - On any error neither ID and no release_token is registered, an image already under either ID
 *   is kept, and *out is unchanged.
 *
 * Each is an optional export, and exists in a driver whether or not its device imports NV12: an
 * NV12 surface then fails with ZZFX_ERR_UNSUPPORTED. Keep them at eight arguments. */

/* [render-serialized] zzfx_image_import_iosurface with NV12: also imports pixel formats '420v'
 * (video range) and '420f' (full range) where zzfx_metal_external_info sets
 * ZZFX_EXTERNAL_NV12_FLAG_SUPPORTED. */
ZzfxStatus zzfx_image_import_iosurface_nv12(ZzfxDevice* dev, uint32_t y_image_id, uint32_t uv_image_id,
                                            const ZzfxIOSurfaceDesc* desc, uint64_t release_token,
                                            ZzfxExternalNV12Out* out, char* err, size_t cap);

/* [render-serialized] zzfx_image_import_d3d_texture with NV12: also imports DXGI_FORMAT_NV12 (103)
 * where zzfx_dx12_external_info sets ZZFX_EXTERNAL_NV12_FLAG_SUPPORTED. */
ZzfxStatus zzfx_image_import_d3d_texture_nv12(ZzfxDevice* dev, uint32_t y_image_id, uint32_t uv_image_id,
                                              const ZzfxD3DTextureDesc* desc, uint64_t release_token,
                                              ZzfxExternalNV12Out* out, char* err, size_t cap);

/* [render-serialized] zzfx_image_import_dmabuf with NV12: also imports ZZFX_DRM_FORMAT_NV12 with
 * the modifiers zzfx_vulkan_drm_nv12_info lists. The caller must set
 * desc->struct_size = sizeof(ZzfxDMABufDesc); any other value fails with
 * ZZFX_ERR_INVALID_ARGUMENT without reading past struct_size. */
ZzfxStatus zzfx_image_import_dmabuf_nv12(ZzfxDevice* dev, uint32_t y_image_id, uint32_t uv_image_id,
                                         const ZzfxDMABufDesc* desc, uint64_t release_token,
                                         ZzfxExternalNV12Out* out, char* err, size_t cap);

/* [any-thread] Lists the DRM format modifiers the Vulkan device imports ZZFX_DRM_FORMAT_NV12
 * with; zzfx_vulkan_drm_info never lists that format. Writes up to mod_cap modifiers into
 * out_mods, which may be NULL when mod_cap is 0, and stores how many there are in all in
 * *out_count: 0 where the device imports no NV12. ZZFX_ERR_UNSUPPORTED on backends without
 * DMA-BUF NV12 import. On any error *out_count is unchanged. An optional export. */
ZzfxStatus zzfx_vulkan_drm_nv12_info(ZzfxDevice* dev, uint64_t* out_mods, uint32_t mod_cap,
                                     uint32_t* out_count, char* err, size_t cap);

/* [render-serialized] Non-blockingly polls GPU submission fences, destroys retired deferred
 * resources, and pops up to token_cap retired external image release tokens into out_tokens,
 * writing the popped count to *out_count. An optional export. */
ZzfxStatus zzfx_image_retire_poll(ZzfxDevice* dev, uint64_t* out_tokens, uint32_t token_cap,
                                  uint32_t* out_count, char* err, size_t cap);

/* [render-serialized] Returns 1 if zzfx_submit would now wait for the GPU to finish an earlier
 * frame before it runs a batch, and 0 otherwise. It does not wait itself. An optional export. */
uint32_t zzfx_submit_would_wait(ZzfxDevice* dev);

/* [render-serialized] Acquires or grows the shared upload arena (called during init before render
 * thread startup or on the render thread during frame encoding). */
ZzfxStatus zzfx_acquire_upload_arena(ZzfxDevice* dev, uint64_t min_bytes, ZzfxUploadArena* out_arena, char* err, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* ZZFX_DRIVER_H */
