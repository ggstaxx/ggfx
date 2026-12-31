/* abi_check.c — Compile-time verification of every struct size and field offset in zzfx_driver.h. */
#include <stddef.h>
#include "zzfx_driver.h"

#define CHECK_SIZE(T, N) _Static_assert(sizeof(T) == (N), "sizeof(" #T ") != " #N)
#define CHECK_OFF(T, F, K) _Static_assert(offsetof(T, F) == (K), "offsetof(" #T ", " #F ") != " #K)

_Static_assert(sizeof(void*) == 8, "64-bit platform required");
_Static_assert(ZZFX_DRIVER_ABI_VERSION == 3u, "ZZFX_DRIVER_ABI_VERSION must be 3");
_Static_assert(ZZFX_OP_CLEAR_DEPTH == 10, "ZZFX_OP_CLEAR_DEPTH must be 10");
_Static_assert(ZZFX_CAP_SUPPORTS_3D == (1u << 8), "ZZFX_CAP_SUPPORTS_3D must be bit 8");
_Static_assert(ZZFX_SHADER_IS_3D == (1u << 1), "ZZFX_SHADER_IS_3D must be bit 1");
_Static_assert(ZZFX_SHADER_VERTEX_READS_USER == (1u << 2), "ZZFX_SHADER_VERTEX_READS_USER must be bit 2");
_Static_assert(ZZFX_IMAGE_FLAG_DEPTH == (1u << 0), "ZZFX_IMAGE_FLAG_DEPTH must be bit 0");
_Static_assert(ZZFX_VERTICES_SHARED_ARENA == (1u << 0), "ZZFX_VERTICES_SHARED_ARENA must be bit 0");
_Static_assert(ZZFX_QUADS_SHARED_ARENA == (1u << 0), "ZZFX_QUADS_SHARED_ARENA must be bit 0");
_Static_assert(ZZFX_OP_SET_QUADS == 11, "ZZFX_OP_SET_QUADS must be 11");
_Static_assert(ZZFX_OP_DRAW_QUADS == 12, "ZZFX_OP_DRAW_QUADS must be 12");
_Static_assert(ZZFX_CAP_INSTANCED_QUADS == (1u << 9), "ZZFX_CAP_INSTANCED_QUADS must be bit 9");
_Static_assert(ZZFX_VERTEX_FLOAT_COUNT == 12u, "ZZFX_VERTEX_FLOAT_COUNT must be 12");
_Static_assert(ZZFX_EXTERNAL_MAX_FORMATS == 8u, "ZZFX_EXTERNAL_MAX_FORMATS must be 8");
_Static_assert(ZZFX_EXTERNAL_IMAGE_FLAG_OPAQUE == (1u << 0), "ZZFX_EXTERNAL_IMAGE_FLAG_OPAQUE must be bit 0");

/* ZzfxRect: 16 B */
CHECK_SIZE(ZzfxRect, 16);
CHECK_OFF(ZzfxRect, x0, 0);
CHECK_OFF(ZzfxRect, y0, 4);
CHECK_OFF(ZzfxRect, x1, 8);
CHECK_OFF(ZzfxRect, y1, 12);

/* ZzfxBlend: 6 B */
CHECK_SIZE(ZzfxBlend, 6);
CHECK_OFF(ZzfxBlend, src_rgb, 0);
CHECK_OFF(ZzfxBlend, src_a, 1);
CHECK_OFF(ZzfxBlend, dst_rgb, 2);
CHECK_OFF(ZzfxBlend, dst_a, 3);
CHECK_OFF(ZzfxBlend, op_rgb, 4);
CHECK_OFF(ZzfxBlend, op_a, 5);

/* ZzfxRenderState: 4 B */
CHECK_SIZE(ZzfxRenderState, 4);
CHECK_OFF(ZzfxRenderState, depth_func, 0);
CHECK_OFF(ZzfxRenderState, depth_write, 1);
CHECK_OFF(ZzfxRenderState, cull_mode, 2);
CHECK_OFF(ZzfxRenderState, reserved, 3);

/* ZzfxDeviceOptions: 48 B */
CHECK_SIZE(ZzfxDeviceOptions, 48);
CHECK_OFF(ZzfxDeviceOptions, struct_size, 0);
CHECK_OFF(ZzfxDeviceOptions, abi_version, 4);
CHECK_OFF(ZzfxDeviceOptions, backend, 8);
CHECK_OFF(ZzfxDeviceOptions, color_space, 12);
CHECK_OFF(ZzfxDeviceOptions, flags, 16);
CHECK_OFF(ZzfxDeviceOptions, frames_in_flight, 20);
CHECK_OFF(ZzfxDeviceOptions, dx_feature_level, 24);
CHECK_OFF(ZzfxDeviceOptions, main_thread_mode, 28);
CHECK_OFF(ZzfxDeviceOptions, reserved, 32);

/* ZzfxDriverCaps: 112 B */
CHECK_SIZE(ZzfxDriverCaps, 112);
CHECK_OFF(ZzfxDriverCaps, struct_size, 0);
CHECK_OFF(ZzfxDriverCaps, backend, 4);
CHECK_OFF(ZzfxDriverCaps, max_image_size, 8);
CHECK_OFF(ZzfxDriverCaps, flags, 12);
CHECK_OFF(ZzfxDriverCaps, shader_format, 16);
CHECK_OFF(ZzfxDriverCaps, shader_version, 20);
CHECK_OFF(ZzfxDriverCaps, color_space, 24);
CHECK_OFF(ZzfxDriverCaps, frames_in_flight, 28);
CHECK_OFF(ZzfxDriverCaps, device_name, 32);
CHECK_OFF(ZzfxDriverCaps, max_upload_arena_bytes, 96);
CHECK_OFF(ZzfxDriverCaps, vertex_alignment, 104);
CHECK_OFF(ZzfxDriverCaps, reserved0, 108);

/* ZzfxCmdHeader: 8 B */
CHECK_SIZE(ZzfxCmdHeader, 8);
CHECK_OFF(ZzfxCmdHeader, op, 0);
CHECK_OFF(ZzfxCmdHeader, flags, 1);
CHECK_OFF(ZzfxCmdHeader, aux, 2);
CHECK_OFF(ZzfxCmdHeader, size, 4);

/* ZzfxBatch: 48 B */
CHECK_SIZE(ZzfxBatch, 48);
CHECK_OFF(ZzfxBatch, struct_size, 0);
CHECK_OFF(ZzfxBatch, cmd_count, 4);
CHECK_OFF(ZzfxBatch, cmds, 8);
CHECK_OFF(ZzfxBatch, cmds_len, 16);
CHECK_OFF(ZzfxBatch, payload, 24);
CHECK_OFF(ZzfxBatch, payload_len, 32);
CHECK_OFF(ZzfxBatch, sequence, 40);

/* ZzfxSubmitResult: 24 B */
CHECK_SIZE(ZzfxSubmitResult, 24);
CHECK_OFF(ZzfxSubmitResult, flags, 0);
CHECK_OFF(ZzfxSubmitResult, presented_surfaces, 4);
CHECK_OFF(ZzfxSubmitResult, completed_frames, 8);
CHECK_OFF(ZzfxSubmitResult, reserved, 16);

/* ZzfxShaderStage: 32 B */
CHECK_SIZE(ZzfxShaderStage, 32);
CHECK_OFF(ZzfxShaderStage, code, 0);
CHECK_OFF(ZzfxShaderStage, code_len, 8);
CHECK_OFF(ZzfxShaderStage, entry, 16);
CHECK_OFF(ZzfxShaderStage, entry_len, 24);
CHECK_OFF(ZzfxShaderStage, reserved, 28);

/* ZzfxShaderDesc: 88 B */
CHECK_SIZE(ZzfxShaderDesc, 88);
CHECK_OFF(ZzfxShaderDesc, struct_size, 0);
CHECK_OFF(ZzfxShaderDesc, format, 4);
CHECK_OFF(ZzfxShaderDesc, texture_count, 8);
CHECK_OFF(ZzfxShaderDesc, user_uniform_dwords, 12);
CHECK_OFF(ZzfxShaderDesc, flags, 16);
CHECK_OFF(ZzfxShaderDesc, reserved, 20);
CHECK_OFF(ZzfxShaderDesc, vertex, 24);
CHECK_OFF(ZzfxShaderDesc, fragment, 56);

/* ZzfxSurfaceDesc: 40 B */
CHECK_SIZE(ZzfxSurfaceDesc, 40);
CHECK_OFF(ZzfxSurfaceDesc, struct_size, 0);
CHECK_OFF(ZzfxSurfaceDesc, kind, 4);
CHECK_OFF(ZzfxSurfaceDesc, flags, 8);
CHECK_OFF(ZzfxSurfaceDesc, reserved, 12);
CHECK_OFF(ZzfxSurfaceDesc, handle1, 16);
CHECK_OFF(ZzfxSurfaceDesc, handle2, 24);
CHECK_OFF(ZzfxSurfaceDesc, width_hint, 32);
CHECK_OFF(ZzfxSurfaceDesc, height_hint, 36);

/* ZzfxSurfaceCaps: 16 B */
CHECK_SIZE(ZzfxSurfaceCaps, 16);
CHECK_OFF(ZzfxSurfaceCaps, struct_size, 0);
CHECK_OFF(ZzfxSurfaceCaps, flags, 4);
CHECK_OFF(ZzfxSurfaceCaps, native_format, 8);
CHECK_OFF(ZzfxSurfaceCaps, reserved, 12);

/* ZzfxReadRegion: 32 B */
CHECK_SIZE(ZzfxReadRegion, 32);
CHECK_OFF(ZzfxReadRegion, rect, 0);
CHECK_OFF(ZzfxReadRegion, dst, 16);
CHECK_OFF(ZzfxReadRegion, dst_len, 24);

/* ZzfxDebugStats: 64 B */
CHECK_SIZE(ZzfxDebugStats, 64);
CHECK_OFF(ZzfxDebugStats, live_images, 0);
CHECK_OFF(ZzfxDebugStats, live_shaders, 8);
CHECK_OFF(ZzfxDebugStats, live_surfaces, 16);
CHECK_OFF(ZzfxDebugStats, live_pipelines, 24);
CHECK_OFF(ZzfxDebugStats, submits, 32);
CHECK_OFF(ZzfxDebugStats, draws, 40);
CHECK_OFF(ZzfxDebugStats, binds_skipped, 48);
CHECK_OFF(ZzfxDebugStats, uploaded_bytes, 56);

/* ZzfxUploadArena: 40 B */
CHECK_SIZE(ZzfxUploadArena, 40);
CHECK_OFF(ZzfxUploadArena, struct_size, 0);
CHECK_OFF(ZzfxUploadArena, arena_id, 4);
CHECK_OFF(ZzfxUploadArena, ptr, 8);
CHECK_OFF(ZzfxUploadArena, capacity, 16);
CHECK_OFF(ZzfxUploadArena, alignment, 24);
CHECK_OFF(ZzfxUploadArena, flags, 28);
CHECK_OFF(ZzfxUploadArena, row_pitch_alignment, 32);
CHECK_OFF(ZzfxUploadArena, reserved, 36);

/* Command records */
CHECK_SIZE(ZzfxVerticesHost, 24);
CHECK_OFF(ZzfxVerticesHost, vertices, 0);
CHECK_OFF(ZzfxVerticesHost, indices, 8);
CHECK_OFF(ZzfxVerticesHost, reserved, 16);

CHECK_SIZE(ZzfxVerticesShared, 24);
CHECK_OFF(ZzfxVerticesShared, arena_id, 0);
CHECK_OFF(ZzfxVerticesShared, v_offset, 4);
CHECK_OFF(ZzfxVerticesShared, v_bytes, 8);
CHECK_OFF(ZzfxVerticesShared, i_offset, 12);
CHECK_OFF(ZzfxVerticesShared, i_bytes, 16);
CHECK_OFF(ZzfxVerticesShared, reserved, 20);

CHECK_SIZE(ZzfxCmdSetVertices, 40);
CHECK_OFF(ZzfxCmdSetVertices, hdr, 0);
CHECK_OFF(ZzfxCmdSetVertices, vertex_float_count, 8);
CHECK_OFF(ZzfxCmdSetVertices, index_count, 12);
CHECK_OFF(ZzfxCmdSetVertices, data, 16);
CHECK_OFF(ZzfxCmdSetVertices, data.host.vertices, 16);
CHECK_OFF(ZzfxCmdSetVertices, data.host.indices, 24);
CHECK_OFF(ZzfxCmdSetVertices, data.host.reserved, 32);
CHECK_OFF(ZzfxCmdSetVertices, data.shared.arena_id, 16);
CHECK_OFF(ZzfxCmdSetVertices, data.shared.v_offset, 20);
CHECK_OFF(ZzfxCmdSetVertices, data.shared.v_bytes, 24);
CHECK_OFF(ZzfxCmdSetVertices, data.shared.i_offset, 28);
CHECK_OFF(ZzfxCmdSetVertices, data.shared.i_bytes, 32);
CHECK_OFF(ZzfxCmdSetVertices, data.shared.reserved, 36);

CHECK_SIZE(ZzfxQuadInstance, 48);
CHECK_OFF(ZzfxQuadInstance, dst_x0, 0);
CHECK_OFF(ZzfxQuadInstance, src_x0, 16);
CHECK_OFF(ZzfxQuadInstance, color_r, 32);

CHECK_SIZE(ZzfxQuadsHost, 16);
CHECK_OFF(ZzfxQuadsHost, quads, 0);
CHECK_OFF(ZzfxQuadsHost, reserved, 8);

CHECK_SIZE(ZzfxQuadsShared, 16);
CHECK_OFF(ZzfxQuadsShared, arena_id, 0);
CHECK_OFF(ZzfxQuadsShared, offset, 4);
CHECK_OFF(ZzfxQuadsShared, bytes, 8);
CHECK_OFF(ZzfxQuadsShared, reserved, 12);

CHECK_SIZE(ZzfxCmdSetQuads, 32);
CHECK_OFF(ZzfxCmdSetQuads, hdr, 0);
CHECK_OFF(ZzfxCmdSetQuads, quad_count, 8);
CHECK_OFF(ZzfxCmdSetQuads, reserved, 12);
CHECK_OFF(ZzfxCmdSetQuads, data, 16);
CHECK_OFF(ZzfxCmdSetQuads, data.host.quads, 16);
CHECK_OFF(ZzfxCmdSetQuads, data.host.reserved, 24);
CHECK_OFF(ZzfxCmdSetQuads, data.shared.arena_id, 16);
CHECK_OFF(ZzfxCmdSetQuads, data.shared.offset, 20);
CHECK_OFF(ZzfxCmdSetQuads, data.shared.bytes, 24);
CHECK_OFF(ZzfxCmdSetQuads, data.shared.reserved, 28);

CHECK_SIZE(ZzfxCmdNewImage, 32);
CHECK_OFF(ZzfxCmdNewImage, hdr, 0);
CHECK_OFF(ZzfxCmdNewImage, id, 8);
CHECK_OFF(ZzfxCmdNewImage, width, 12);
CHECK_OFF(ZzfxCmdNewImage, height, 16);
CHECK_OFF(ZzfxCmdNewImage, internal_width, 20);
CHECK_OFF(ZzfxCmdNewImage, internal_height, 24);
CHECK_OFF(ZzfxCmdNewImage, reserved, 28);

CHECK_SIZE(ZzfxCmdNewScreenImage, 32);
CHECK_OFF(ZzfxCmdNewScreenImage, hdr, 0);
CHECK_OFF(ZzfxCmdNewScreenImage, surface_handle, 8);
CHECK_OFF(ZzfxCmdNewScreenImage, id, 16);
CHECK_OFF(ZzfxCmdNewScreenImage, width, 20);
CHECK_OFF(ZzfxCmdNewScreenImage, height, 24);
CHECK_OFF(ZzfxCmdNewScreenImage, reserved, 28);

CHECK_SIZE(ZzfxCmdDisposeImage, 16);
CHECK_OFF(ZzfxCmdDisposeImage, hdr, 0);
CHECK_OFF(ZzfxCmdDisposeImage, id, 8);
CHECK_OFF(ZzfxCmdDisposeImage, reserved, 12);

CHECK_SIZE(ZzfxCmdDisposeShader, 16);
CHECK_OFF(ZzfxCmdDisposeShader, hdr, 0);
CHECK_OFF(ZzfxCmdDisposeShader, id, 8);
CHECK_OFF(ZzfxCmdDisposeShader, reserved, 12);

CHECK_SIZE(ZzfxCmdDisposeSurface, 16);
CHECK_OFF(ZzfxCmdDisposeSurface, hdr, 0);
CHECK_OFF(ZzfxCmdDisposeSurface, surface_handle, 8);

CHECK_SIZE(ZzfxPixelsRegion, 24);
CHECK_OFF(ZzfxPixelsRegion, rect, 0);
CHECK_OFF(ZzfxPixelsRegion, payload_offset, 16);
CHECK_OFF(ZzfxPixelsRegion, payload_len, 20);

CHECK_SIZE(ZzfxCmdWritePixels, 16);
CHECK_OFF(ZzfxCmdWritePixels, hdr, 0);
CHECK_OFF(ZzfxCmdWritePixels, image_id, 8);
CHECK_OFF(ZzfxCmdWritePixels, count, 12);

CHECK_SIZE(ZzfxDrawRegion, 24);
CHECK_OFF(ZzfxDrawRegion, rect, 0);
CHECK_OFF(ZzfxDrawRegion, index_count, 16);
CHECK_OFF(ZzfxDrawRegion, reserved, 20);

CHECK_SIZE(ZzfxCmdDrawTriangles, 80);
CHECK_OFF(ZzfxCmdDrawTriangles, hdr, 0);
CHECK_OFF(ZzfxCmdDrawTriangles, dst_id, 8);
CHECK_OFF(ZzfxCmdDrawTriangles, shader_id, 12);
CHECK_OFF(ZzfxCmdDrawTriangles, src_ids, 16);
CHECK_OFF(ZzfxCmdDrawTriangles, index_offset, 32);
CHECK_OFF(ZzfxCmdDrawTriangles, region_count, 36);
CHECK_OFF(ZzfxCmdDrawTriangles, blend, 40);
CHECK_OFF(ZzfxCmdDrawTriangles, reserved0, 46);
CHECK_OFF(ZzfxCmdDrawTriangles, internal_version, 48);
CHECK_OFF(ZzfxCmdDrawTriangles, user_version, 56);
CHECK_OFF(ZzfxCmdDrawTriangles, internal_offset, 64);
CHECK_OFF(ZzfxCmdDrawTriangles, user_offset, 68);
CHECK_OFF(ZzfxCmdDrawTriangles, user_dwords, 72);
CHECK_OFF(ZzfxCmdDrawTriangles, render_state, 76);

/* ZZFX_OP_DRAW_QUADS shares the ZZFX_OP_DRAW_TRIANGLES wire layout. */
CHECK_SIZE(ZzfxQuadRegion, 24);
CHECK_OFF(ZzfxQuadRegion, rect, 0);
CHECK_OFF(ZzfxQuadRegion, quad_count, 16);
CHECK_OFF(ZzfxQuadRegion, reserved, 20);
_Static_assert(sizeof(ZzfxQuadRegion) == sizeof(ZzfxDrawRegion), "ZzfxQuadRegion must match ZzfxDrawRegion");

CHECK_SIZE(ZzfxNativeLoop, 120);
CHECK_OFF(ZzfxNativeLoop, id, 0);
CHECK_OFF(ZzfxNativeLoop, bounds, 8);
CHECK_OFF(ZzfxNativeLoop, clip, 24);
CHECK_OFF(ZzfxNativeLoop, scale, 40);
CHECK_OFF(ZzfxNativeLoop, sprite_id, 48);
CHECK_OFF(ZzfxNativeLoop, sprite, 56);
CHECK_OFF(ZzfxNativeLoop, sprite_width, 64);
CHECK_OFF(ZzfxNativeLoop, sprite_height, 68);
CHECK_OFF(ZzfxNativeLoop, sprite_stride, 72);
CHECK_OFF(ZzfxNativeLoop, color, 76);
CHECK_OFF(ZzfxNativeLoop, clip_radius, 80);
CHECK_OFF(ZzfxNativeLoop, corner_radius, 84);
CHECK_OFF(ZzfxNativeLoop, kind, 88);
CHECK_OFF(ZzfxNativeLoop, min_opacity, 92);
CHECK_OFF(ZzfxNativeLoop, period_ns, 96);
CHECK_OFF(ZzfxNativeLoop, phase_ns, 104);
CHECK_OFF(ZzfxNativeLoop, hop_px, 112);
_Static_assert(ZZFX_NATIVE_LOOP_ROTATE == 0u && ZZFX_NATIVE_LOOP_PULSE == 1u && ZZFX_NATIVE_LOOP_HOP == 2u, "ZZFX_NATIVE_LOOP_* kinds");

CHECK_SIZE(ZzfxMotionEase, 20);
CHECK_OFF(ZzfxMotionEase, kind, 0);
CHECK_OFF(ZzfxMotionEase, x1, 4);
CHECK_OFF(ZzfxMotionEase, y2, 16);

CHECK_SIZE(ZzfxMotionTrack, 56);
CHECK_OFF(ZzfxMotionTrack, values, 0);
CHECK_OFF(ZzfxMotionTrack, times, 8);
CHECK_OFF(ZzfxMotionTrack, eases, 16);
CHECK_OFF(ZzfxMotionTrack, count, 24);
CHECK_OFF(ZzfxMotionTrack, property, 28);
CHECK_OFF(ZzfxMotionTrack, flags, 29);
CHECK_OFF(ZzfxMotionTrack, duration_ns, 32);
CHECK_OFF(ZzfxMotionTrack, repeat, 40);
CHECK_OFF(ZzfxMotionTrack, begin_ns, 48);

CHECK_SIZE(ZzfxMotionLayer, 144);
CHECK_OFF(ZzfxMotionLayer, clip_fade, 128);
CHECK_OFF(ZzfxMotionLayer, id, 0);
CHECK_OFF(ZzfxMotionLayer, parent, 8);
CHECK_OFF(ZzfxMotionLayer, frame, 16);
CHECK_OFF(ZzfxMotionLayer, clip, 32);
CHECK_OFF(ZzfxMotionLayer, scale, 48);
CHECK_OFF(ZzfxMotionLayer, anchor_x, 56);
CHECK_OFF(ZzfxMotionLayer, anchor_y, 60);
CHECK_OFF(ZzfxMotionLayer, clip_radius, 64);
CHECK_OFF(ZzfxMotionLayer, corner_radius, 68);
CHECK_OFF(ZzfxMotionLayer, color, 72);
CHECK_OFF(ZzfxMotionLayer, content, 76);
CHECK_OFF(ZzfxMotionLayer, sprite_id, 80);
CHECK_OFF(ZzfxMotionLayer, sprite_version, 88);
CHECK_OFF(ZzfxMotionLayer, sprite, 96);
CHECK_OFF(ZzfxMotionLayer, sprite_width, 104);
CHECK_OFF(ZzfxMotionLayer, sprite_height, 108);
CHECK_OFF(ZzfxMotionLayer, sprite_stride, 112);
CHECK_OFF(ZzfxMotionLayer, track_count, 116);
CHECK_OFF(ZzfxMotionLayer, tracks, 120);
_Static_assert(ZZFX_MOTION_OPACITY == 0u && ZZFX_MOTION_TRANSLATE_X == 1u && ZZFX_MOTION_TRANSLATE_Y == 2u && ZZFX_MOTION_SCALE == 3u && ZZFX_MOTION_SCALE_X == 4u && ZZFX_MOTION_SCALE_Y == 5u && ZZFX_MOTION_ROTATE == 6u && ZZFX_MOTION_FRAME == 7u && ZZFX_MOTION_PROPERTY_COUNT == 8u, "ZZFX_MOTION_* properties");
CHECK_SIZE(ZzfxMotionFrame, 16);
CHECK_OFF(ZzfxMotionFrame, pixels, 0);
CHECK_OFF(ZzfxMotionFrame, stride, 8);
_Static_assert(ZZFX_MOTION_MAX_FRAMES == 4096u && ZZFX_MOTION_MAX_FRAMES_SIDE == 8192u, "ZZFX_MOTION_MAX_FRAMES*");
_Static_assert(ZZFX_MOTION_EASE_LINEAR == 0u && ZZFX_MOTION_EASE_STEP == 1u && ZZFX_MOTION_EASE_BEZIER == 2u, "ZZFX_MOTION_EASE_* kinds");
_Static_assert(ZZFX_MOTION_TRACK_ALTERNATE == 1u && ZZFX_MOTION_TRACK_HOLD == 2u && ZZFX_MOTION_TRACK_KEEP_PHASE == 4u, "ZZFX_MOTION_TRACK_* flags");
_Static_assert(ZZFX_MOTION_CONTENT_NONE == 0u && ZZFX_MOTION_CONTENT_RECT == 1u && ZZFX_MOTION_CONTENT_SPRITE == 2u && ZZFX_MOTION_CONTENT_IMAGE == 3u && ZZFX_MOTION_CONTENT_FRAMES == 4u, "ZZFX_MOTION_CONTENT_* kinds");
_Static_assert(ZZFX_MOTION_CAPS_TRACKS == 1u && ZZFX_MOTION_CAPS_IMAGES == 2u && ZZFX_MOTION_CAPS_COMMIT_NOW == 4u && ZZFX_MOTION_CAPS_FRAMES == 8u && ZZFX_MOTION_CAPS_CLIP_FADE == 16u && ZZFX_MOTION_CAPS_RESIDENT_SPRITES == 32u && ZZFX_MOTION_COMMIT_NOW == 1u && ZZFX_MOTION_MAX_KEYS == 1024u, "ZZFX_MOTION_* caps and flags");

CHECK_SIZE(ZzfxCmdDrawQuads, 80);
CHECK_OFF(ZzfxCmdDrawQuads, hdr, 0);
CHECK_OFF(ZzfxCmdDrawQuads, dst_id, 8);
CHECK_OFF(ZzfxCmdDrawQuads, shader_id, 12);
CHECK_OFF(ZzfxCmdDrawQuads, src_ids, 16);
CHECK_OFF(ZzfxCmdDrawQuads, quad_offset, 32);
CHECK_OFF(ZzfxCmdDrawQuads, region_count, 36);
CHECK_OFF(ZzfxCmdDrawQuads, blend, 40);
CHECK_OFF(ZzfxCmdDrawQuads, reserved0, 46);
CHECK_OFF(ZzfxCmdDrawQuads, internal_version, 48);
CHECK_OFF(ZzfxCmdDrawQuads, user_version, 56);
CHECK_OFF(ZzfxCmdDrawQuads, internal_offset, 64);
CHECK_OFF(ZzfxCmdDrawQuads, user_offset, 68);
CHECK_OFF(ZzfxCmdDrawQuads, user_dwords, 72);
CHECK_OFF(ZzfxCmdDrawQuads, render_state, 76);
_Static_assert(sizeof(ZzfxCmdDrawQuads) == sizeof(ZzfxCmdDrawTriangles), "ZzfxCmdDrawQuads must match ZzfxCmdDrawTriangles");

CHECK_SIZE(ZzfxCmdSetDamage, 24);
CHECK_OFF(ZzfxCmdSetDamage, hdr, 0);
CHECK_OFF(ZzfxCmdSetDamage, surface_handle, 8);
CHECK_OFF(ZzfxCmdSetDamage, count, 16);
CHECK_OFF(ZzfxCmdSetDamage, reserved, 20);

CHECK_SIZE(ZzfxCmdClearDepth, 32);
CHECK_OFF(ZzfxCmdClearDepth, hdr, 0);
CHECK_OFF(ZzfxCmdClearDepth, image_id, 8);
CHECK_OFF(ZzfxCmdClearDepth, depth, 12);
CHECK_OFF(ZzfxCmdClearDepth, rect, 16);

CHECK_SIZE(ZzfxDMABufPlane, 24);
CHECK_OFF(ZzfxDMABufPlane, fd, 0);
CHECK_OFF(ZzfxDMABufPlane, stride, 4);
CHECK_OFF(ZzfxDMABufPlane, offset, 8);
CHECK_OFF(ZzfxDMABufPlane, reserved, 12);
CHECK_OFF(ZzfxDMABufPlane, modifier, 16);

CHECK_SIZE(ZzfxDMABufDesc, 120);
CHECK_OFF(ZzfxDMABufDesc, struct_size, 0);
CHECK_OFF(ZzfxDMABufDesc, width, 4);
CHECK_OFF(ZzfxDMABufDesc, height, 8);
CHECK_OFF(ZzfxDMABufDesc, fourcc, 12);
CHECK_OFF(ZzfxDMABufDesc, sync_file_fd, 16);
CHECK_OFF(ZzfxDMABufDesc, plane_count, 20);
CHECK_OFF(ZzfxDMABufDesc, planes, 24);

CHECK_SIZE(ZzfxVulkanDRMModifier, 16);
CHECK_OFF(ZzfxVulkanDRMModifier, fourcc, 0);
CHECK_OFF(ZzfxVulkanDRMModifier, reserved, 4);
CHECK_OFF(ZzfxVulkanDRMModifier, modifier, 8);

CHECK_SIZE(ZzfxVulkanDRMInfo, 32);
CHECK_OFF(ZzfxVulkanDRMInfo, struct_size, 0);
CHECK_OFF(ZzfxVulkanDRMInfo, available, 4);
CHECK_OFF(ZzfxVulkanDRMInfo, has_render, 8);
CHECK_OFF(ZzfxVulkanDRMInfo, modifier_count, 12);
CHECK_OFF(ZzfxVulkanDRMInfo, render_major, 16);
CHECK_OFF(ZzfxVulkanDRMInfo, render_minor, 24);

/* ZzfxMetalExternalInfo: 56 B, align 4 */
CHECK_SIZE(ZzfxMetalExternalInfo, 56);
_Static_assert(_Alignof(ZzfxMetalExternalInfo) == 4, "alignof(ZzfxMetalExternalInfo) != 4");
CHECK_OFF(ZzfxMetalExternalInfo, struct_size, 0);
CHECK_OFF(ZzfxMetalExternalInfo, available, 4);
CHECK_OFF(ZzfxMetalExternalInfo, supports_opaque, 8);
CHECK_OFF(ZzfxMetalExternalInfo, supports_shared_event, 12);
CHECK_OFF(ZzfxMetalExternalInfo, format_count, 16);
CHECK_OFF(ZzfxMetalExternalInfo, formats, 20);
/* nv12_flags is the trailing word that was reserved: the same offset, the same size. */
CHECK_OFF(ZzfxMetalExternalInfo, nv12_flags, 52);
_Static_assert(sizeof(((ZzfxMetalExternalInfo*)0)->nv12_flags) == 4, "ZzfxMetalExternalInfo.nv12_flags must be 4 bytes");
_Static_assert(offsetof(ZzfxMetalExternalInfo, nv12_flags) + 4 == sizeof(ZzfxMetalExternalInfo), "ZzfxMetalExternalInfo.nv12_flags must be the last field");

/* ZzfxIOSurfaceDesc: 32 B, align 8 */
CHECK_SIZE(ZzfxIOSurfaceDesc, 32);
_Static_assert(_Alignof(ZzfxIOSurfaceDesc) == 8, "alignof(ZzfxIOSurfaceDesc) != 8");
CHECK_OFF(ZzfxIOSurfaceDesc, struct_size, 0);
CHECK_OFF(ZzfxIOSurfaceDesc, flags, 4);
CHECK_OFF(ZzfxIOSurfaceDesc, surface, 8);
CHECK_OFF(ZzfxIOSurfaceDesc, shared_event, 16);
CHECK_OFF(ZzfxIOSurfaceDesc, shared_event_value, 24);

/* ZzfxDX12ExternalInfo: 64 B, align 4 */
CHECK_SIZE(ZzfxDX12ExternalInfo, 64);
_Static_assert(_Alignof(ZzfxDX12ExternalInfo) == 4, "alignof(ZzfxDX12ExternalInfo) != 4");
CHECK_OFF(ZzfxDX12ExternalInfo, struct_size, 0);
CHECK_OFF(ZzfxDX12ExternalInfo, available, 4);
CHECK_OFF(ZzfxDX12ExternalInfo, adapter_luid_low, 8);
CHECK_OFF(ZzfxDX12ExternalInfo, adapter_luid_high, 12);
CHECK_OFF(ZzfxDX12ExternalInfo, supports_fence, 16);
CHECK_OFF(ZzfxDX12ExternalInfo, supports_opaque_swizzle, 20);
CHECK_OFF(ZzfxDX12ExternalInfo, format_count, 24);
CHECK_OFF(ZzfxDX12ExternalInfo, formats, 28);
CHECK_OFF(ZzfxDX12ExternalInfo, nv12_flags, 60);
_Static_assert(sizeof(((ZzfxDX12ExternalInfo*)0)->nv12_flags) == 4, "ZzfxDX12ExternalInfo.nv12_flags must be 4 bytes");
_Static_assert(offsetof(ZzfxDX12ExternalInfo, nv12_flags) + 4 == sizeof(ZzfxDX12ExternalInfo), "ZzfxDX12ExternalInfo.nv12_flags must be the last field");

/* ZzfxD3DTextureDesc: 32 B, align 8 */
CHECK_SIZE(ZzfxD3DTextureDesc, 32);
_Static_assert(_Alignof(ZzfxD3DTextureDesc) == 8, "alignof(ZzfxD3DTextureDesc) != 8");
CHECK_OFF(ZzfxD3DTextureDesc, struct_size, 0);
CHECK_OFF(ZzfxD3DTextureDesc, flags, 4);
CHECK_OFF(ZzfxD3DTextureDesc, handle, 8);
CHECK_OFF(ZzfxD3DTextureDesc, fence, 16);
CHECK_OFF(ZzfxD3DTextureDesc, fence_value, 24);

/* NV12 external images: constants */
_Static_assert(ZZFX_YUV_MATRIX_DEFAULT == 0u && ZZFX_YUV_MATRIX_BT601 == 1u && ZZFX_YUV_MATRIX_BT709 == 2u && ZZFX_YUV_MATRIX_BT2020 == 3u, "ZZFX_YUV_MATRIX_* values");
_Static_assert(ZZFX_YUV_RANGE_DEFAULT == 0u && ZZFX_YUV_RANGE_LIMITED == 1u && ZZFX_YUV_RANGE_FULL == 2u, "ZZFX_YUV_RANGE_* values");
_Static_assert(ZZFX_DRM_FORMAT_NV12 == 0x3231564eu, "ZZFX_DRM_FORMAT_NV12 must be 'NV12'");
_Static_assert(ZZFX_DRM_FORMAT_NV12 == ((uint32_t)'N' | ((uint32_t)'V' << 8) | ((uint32_t)'1' << 16) | ((uint32_t)'2' << 24)), "ZZFX_DRM_FORMAT_NV12 must be the little-endian fourcc");
_Static_assert(ZZFX_EXTERNAL_NV12_FLAG_SUPPORTED == (1u << 0), "ZZFX_EXTERNAL_NV12_FLAG_SUPPORTED must be bit 0");
/* The NV12 additions change neither the ABI version nor the pixel formats. */
_Static_assert(ZZFX_PIXEL_FORMAT_RGBA8 == 0 && ZZFX_PIXEL_FORMAT_A8 == 1, "ZZFX_PIXEL_FORMAT_* values");

/* ZzfxExternalNV12Out: 32 B, align 4 */
CHECK_SIZE(ZzfxExternalNV12Out, 32);
_Static_assert(_Alignof(ZzfxExternalNV12Out) == 4, "alignof(ZzfxExternalNV12Out) != 4");
CHECK_OFF(ZzfxExternalNV12Out, struct_size, 0);
CHECK_OFF(ZzfxExternalNV12Out, width, 4);
CHECK_OFF(ZzfxExternalNV12Out, height, 8);
CHECK_OFF(ZzfxExternalNV12Out, uv_width, 12);
CHECK_OFF(ZzfxExternalNV12Out, uv_height, 16);
CHECK_OFF(ZzfxExternalNV12Out, yuv_matrix, 20);
CHECK_OFF(ZzfxExternalNV12Out, yuv_range, 24);
CHECK_OFF(ZzfxExternalNV12Out, reserved, 28);

/* The NV12 exports' signatures: eight arguments each for the imports, six for the query. An
 * initializer of another type is an error under -Werror. */
static ZzfxStatus (*const check_import_iosurface_nv12)(
    ZzfxDevice*, uint32_t, uint32_t, const ZzfxIOSurfaceDesc*, uint64_t,
    ZzfxExternalNV12Out*, char*, size_t) = zzfx_image_import_iosurface_nv12;
static ZzfxStatus (*const check_import_d3d_texture_nv12)(
    ZzfxDevice*, uint32_t, uint32_t, const ZzfxD3DTextureDesc*, uint64_t,
    ZzfxExternalNV12Out*, char*, size_t) = zzfx_image_import_d3d_texture_nv12;
static ZzfxStatus (*const check_import_dmabuf_nv12)(
    ZzfxDevice*, uint32_t, uint32_t, const ZzfxDMABufDesc*, uint64_t,
    ZzfxExternalNV12Out*, char*, size_t) = zzfx_image_import_dmabuf_nv12;
static ZzfxStatus (*const check_vulkan_drm_nv12_info)(
    ZzfxDevice*, uint64_t*, uint32_t, uint32_t*, char*, size_t) = zzfx_vulkan_drm_nv12_info;

/* Keeps the checks above from being unused; never called. */
const void* zzfx_abi_check_nv12_exports(int i);
const void* zzfx_abi_check_nv12_exports(int i) {
    switch (i) {
    case 0: return (const void*)&check_import_iosurface_nv12;
    case 1: return (const void*)&check_import_d3d_texture_nv12;
    case 2: return (const void*)&check_import_dmabuf_nv12;
    default: return (const void*)&check_vulkan_drm_nv12_info;
    }
}

/* The DirectComposition underlay background export's signature: seven arguments, none wider than
 * a register. An initializer of another type is an error under -Werror. */
static ZzfxStatus (*const check_dcomp_set_underlay_visual_background)(
    ZzfxDevice*, uint64_t, void*, uint32_t, uint32_t, char*, size_t) =
    zzfx_surface_dcomp_set_underlay_visual_background;

/* Keeps the check above from being unused; never called. */
const void* zzfx_abi_check_dcomp_exports(void);
const void* zzfx_abi_check_dcomp_exports(void) {
    return (const void*)&check_dcomp_set_underlay_visual_background;
}
