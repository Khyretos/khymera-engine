// This file is part of the FidelityFX SDK.
//
// Copyright (C) 2024 Advanced Micro Devices, Inc.
// 
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files(the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and /or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions :
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

// kke: written for kke after the SDK's other blob accessors (the SDK's own for this effect is
// not vendored); the permutation headers come from tools/fsr3/gen_permutations.py.

#include <FidelityFX/host/ffx_util.h>
#include "ffx_frameinterpolation_shaderblobs.h"
#include "frameinterpolation/ffx_frameinterpolation_private.h"

#include <ffx_frameinterpolation_reconstruct_and_dilate_pass_permutations.h>
#include <ffx_frameinterpolation_reconstruct_and_dilate_pass_wave64_permutations.h>
#include <ffx_frameinterpolation_reconstruct_and_dilate_pass_16bit_permutations.h>
#include <ffx_frameinterpolation_reconstruct_and_dilate_pass_wave64_16bit_permutations.h>
#include <ffx_frameinterpolation_setup_pass_permutations.h>
#include <ffx_frameinterpolation_setup_pass_wave64_permutations.h>
#include <ffx_frameinterpolation_setup_pass_16bit_permutations.h>
#include <ffx_frameinterpolation_setup_pass_wave64_16bit_permutations.h>
#include <ffx_frameinterpolation_reconstruct_previous_depth_pass_permutations.h>
#include <ffx_frameinterpolation_reconstruct_previous_depth_pass_wave64_permutations.h>
#include <ffx_frameinterpolation_reconstruct_previous_depth_pass_16bit_permutations.h>
#include <ffx_frameinterpolation_reconstruct_previous_depth_pass_wave64_16bit_permutations.h>
#include <ffx_frameinterpolation_game_motion_vector_field_pass_permutations.h>
#include <ffx_frameinterpolation_game_motion_vector_field_pass_wave64_permutations.h>
#include <ffx_frameinterpolation_game_motion_vector_field_pass_16bit_permutations.h>
#include <ffx_frameinterpolation_game_motion_vector_field_pass_wave64_16bit_permutations.h>
#include <ffx_frameinterpolation_optical_flow_vector_field_pass_permutations.h>
#include <ffx_frameinterpolation_optical_flow_vector_field_pass_wave64_permutations.h>
#include <ffx_frameinterpolation_optical_flow_vector_field_pass_16bit_permutations.h>
#include <ffx_frameinterpolation_optical_flow_vector_field_pass_wave64_16bit_permutations.h>
#include <ffx_frameinterpolation_disocclusion_mask_pass_permutations.h>
#include <ffx_frameinterpolation_disocclusion_mask_pass_wave64_permutations.h>
#include <ffx_frameinterpolation_disocclusion_mask_pass_16bit_permutations.h>
#include <ffx_frameinterpolation_disocclusion_mask_pass_wave64_16bit_permutations.h>
#include <ffx_frameinterpolation_pass_permutations.h>
#include <ffx_frameinterpolation_pass_wave64_permutations.h>
#include <ffx_frameinterpolation_pass_16bit_permutations.h>
#include <ffx_frameinterpolation_pass_wave64_16bit_permutations.h>
#include <ffx_frameinterpolation_compute_inpainting_pyramid_pass_permutations.h>
#include <ffx_frameinterpolation_compute_inpainting_pyramid_pass_wave64_permutations.h>
#include <ffx_frameinterpolation_compute_inpainting_pyramid_pass_16bit_permutations.h>
#include <ffx_frameinterpolation_compute_inpainting_pyramid_pass_wave64_16bit_permutations.h>
#include <ffx_frameinterpolation_inpainting_pass_permutations.h>
#include <ffx_frameinterpolation_inpainting_pass_wave64_permutations.h>
#include <ffx_frameinterpolation_inpainting_pass_16bit_permutations.h>
#include <ffx_frameinterpolation_inpainting_pass_wave64_16bit_permutations.h>
#include <ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_permutations.h>
#include <ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_wave64_permutations.h>
#include <ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_16bit_permutations.h>
#include <ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_wave64_16bit_permutations.h>
#include <ffx_frameinterpolation_debug_view_pass_permutations.h>
#include <ffx_frameinterpolation_debug_view_pass_wave64_permutations.h>
#include <ffx_frameinterpolation_debug_view_pass_16bit_permutations.h>
#include <ffx_frameinterpolation_debug_view_pass_wave64_16bit_permutations.h>

#include <string.h> // for memset

static FfxShaderBlob ffx_frameinterpolation_reconstruct_and_dilate_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_frameinterpolation_reconstruct_and_dilate_pass_PermutationKey key;
    key.index = 0;
    key.FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_JITTER_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED);
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_reconstruct_and_dilate_pass_wave64_16bit_PermutationInfo, g_ffx_frameinterpolation_reconstruct_and_dilate_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_reconstruct_and_dilate_pass_wave64_PermutationInfo, g_ffx_frameinterpolation_reconstruct_and_dilate_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_reconstruct_and_dilate_pass_16bit_PermutationInfo, g_ffx_frameinterpolation_reconstruct_and_dilate_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_reconstruct_and_dilate_pass_PermutationInfo, g_ffx_frameinterpolation_reconstruct_and_dilate_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_frameinterpolation_setup_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_frameinterpolation_setup_pass_PermutationKey key;
    key.index = 0;
    key.FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_JITTER_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED);
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_setup_pass_wave64_16bit_PermutationInfo, g_ffx_frameinterpolation_setup_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_setup_pass_wave64_PermutationInfo, g_ffx_frameinterpolation_setup_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_setup_pass_16bit_PermutationInfo, g_ffx_frameinterpolation_setup_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_setup_pass_PermutationInfo, g_ffx_frameinterpolation_setup_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_frameinterpolation_reconstruct_previous_depth_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_frameinterpolation_reconstruct_previous_depth_pass_PermutationKey key;
    key.index = 0;
    key.FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_JITTER_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED);
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_reconstruct_previous_depth_pass_wave64_16bit_PermutationInfo, g_ffx_frameinterpolation_reconstruct_previous_depth_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_reconstruct_previous_depth_pass_wave64_PermutationInfo, g_ffx_frameinterpolation_reconstruct_previous_depth_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_reconstruct_previous_depth_pass_16bit_PermutationInfo, g_ffx_frameinterpolation_reconstruct_previous_depth_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_reconstruct_previous_depth_pass_PermutationInfo, g_ffx_frameinterpolation_reconstruct_previous_depth_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_frameinterpolation_game_motion_vector_field_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_frameinterpolation_game_motion_vector_field_pass_PermutationKey key;
    key.index = 0;
    key.FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_JITTER_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED);
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_game_motion_vector_field_pass_wave64_16bit_PermutationInfo, g_ffx_frameinterpolation_game_motion_vector_field_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_game_motion_vector_field_pass_wave64_PermutationInfo, g_ffx_frameinterpolation_game_motion_vector_field_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_game_motion_vector_field_pass_16bit_PermutationInfo, g_ffx_frameinterpolation_game_motion_vector_field_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_game_motion_vector_field_pass_PermutationInfo, g_ffx_frameinterpolation_game_motion_vector_field_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_frameinterpolation_optical_flow_vector_field_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_frameinterpolation_optical_flow_vector_field_pass_PermutationKey key;
    key.index = 0;
    key.FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_JITTER_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED);
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_optical_flow_vector_field_pass_wave64_16bit_PermutationInfo, g_ffx_frameinterpolation_optical_flow_vector_field_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_optical_flow_vector_field_pass_wave64_PermutationInfo, g_ffx_frameinterpolation_optical_flow_vector_field_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_optical_flow_vector_field_pass_16bit_PermutationInfo, g_ffx_frameinterpolation_optical_flow_vector_field_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_optical_flow_vector_field_pass_PermutationInfo, g_ffx_frameinterpolation_optical_flow_vector_field_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_frameinterpolation_disocclusion_mask_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_frameinterpolation_disocclusion_mask_pass_PermutationKey key;
    key.index = 0;
    key.FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_JITTER_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED);
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_disocclusion_mask_pass_wave64_16bit_PermutationInfo, g_ffx_frameinterpolation_disocclusion_mask_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_disocclusion_mask_pass_wave64_PermutationInfo, g_ffx_frameinterpolation_disocclusion_mask_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_disocclusion_mask_pass_16bit_PermutationInfo, g_ffx_frameinterpolation_disocclusion_mask_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_disocclusion_mask_pass_PermutationInfo, g_ffx_frameinterpolation_disocclusion_mask_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_frameinterpolation_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_frameinterpolation_pass_PermutationKey key;
    key.index = 0;
    key.FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_JITTER_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED);
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_pass_wave64_16bit_PermutationInfo, g_ffx_frameinterpolation_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_pass_wave64_PermutationInfo, g_ffx_frameinterpolation_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_pass_16bit_PermutationInfo, g_ffx_frameinterpolation_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_pass_PermutationInfo, g_ffx_frameinterpolation_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_frameinterpolation_compute_inpainting_pyramid_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_frameinterpolation_compute_inpainting_pyramid_pass_PermutationKey key;
    key.index = 0;
    key.FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_JITTER_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED);
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_compute_inpainting_pyramid_pass_wave64_16bit_PermutationInfo, g_ffx_frameinterpolation_compute_inpainting_pyramid_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_compute_inpainting_pyramid_pass_wave64_PermutationInfo, g_ffx_frameinterpolation_compute_inpainting_pyramid_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_compute_inpainting_pyramid_pass_16bit_PermutationInfo, g_ffx_frameinterpolation_compute_inpainting_pyramid_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_compute_inpainting_pyramid_pass_PermutationInfo, g_ffx_frameinterpolation_compute_inpainting_pyramid_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_frameinterpolation_inpainting_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_frameinterpolation_inpainting_pass_PermutationKey key;
    key.index = 0;
    key.FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_JITTER_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED);
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_inpainting_pass_wave64_16bit_PermutationInfo, g_ffx_frameinterpolation_inpainting_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_inpainting_pass_wave64_PermutationInfo, g_ffx_frameinterpolation_inpainting_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_inpainting_pass_16bit_PermutationInfo, g_ffx_frameinterpolation_inpainting_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_inpainting_pass_PermutationInfo, g_ffx_frameinterpolation_inpainting_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_PermutationKey key;
    key.index = 0;
    key.FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_JITTER_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED);
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_wave64_16bit_PermutationInfo, g_ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_wave64_PermutationInfo, g_ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_16bit_PermutationInfo, g_ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_PermutationInfo, g_ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass_IndirectionTable[key.index]);
}

static FfxShaderBlob ffx_frameinterpolation_debug_view_passBlob(uint32_t permutationOptions, bool isWave64, bool is16bit)
{
    ffx_frameinterpolation_debug_view_pass_PermutationKey key;
    key.index = 0;
    key.FFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_JITTER_MOTION_VECTORS);
    key.FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED);
    if (isWave64 && is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_debug_view_pass_wave64_16bit_PermutationInfo, g_ffx_frameinterpolation_debug_view_pass_wave64_16bit_IndirectionTable[key.index]);
    if (isWave64)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_debug_view_pass_wave64_PermutationInfo, g_ffx_frameinterpolation_debug_view_pass_wave64_IndirectionTable[key.index]);
    if (is16bit)
        return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_debug_view_pass_16bit_PermutationInfo, g_ffx_frameinterpolation_debug_view_pass_16bit_IndirectionTable[key.index]);
    return POPULATE_SHADER_BLOB_FFX(g_ffx_frameinterpolation_debug_view_pass_PermutationInfo, g_ffx_frameinterpolation_debug_view_pass_IndirectionTable[key.index]);
}

FfxErrorCode frameInterpolationGetPermutationBlobByIndex(FfxFrameInterpolationPass passId, FfxBindStage stageId, uint32_t permutationOptions, FfxShaderBlob* outBlob)
{
    (void)stageId;
    const bool isWave64 = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_FORCE_WAVE64);
    const bool is16bit = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_ALLOW_FP16);
    switch (passId)
    {
    case FFX_FRAMEINTERPOLATION_PASS_RECONSTRUCT_AND_DILATE:
    {
        const FfxShaderBlob blob = ffx_frameinterpolation_reconstruct_and_dilate_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_FRAMEINTERPOLATION_PASS_SETUP:
    {
        const FfxShaderBlob blob = ffx_frameinterpolation_setup_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_FRAMEINTERPOLATION_PASS_RECONSTRUCT_PREV_DEPTH:
    {
        const FfxShaderBlob blob = ffx_frameinterpolation_reconstruct_previous_depth_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_FRAMEINTERPOLATION_PASS_GAME_MOTION_VECTOR_FIELD:
    {
        const FfxShaderBlob blob = ffx_frameinterpolation_game_motion_vector_field_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_FRAMEINTERPOLATION_PASS_OPTICAL_FLOW_VECTOR_FIELD:
    {
        const FfxShaderBlob blob = ffx_frameinterpolation_optical_flow_vector_field_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_FRAMEINTERPOLATION_PASS_DISOCCLUSION_MASK:
    {
        const FfxShaderBlob blob = ffx_frameinterpolation_disocclusion_mask_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_FRAMEINTERPOLATION_PASS_INTERPOLATION:
    {
        const FfxShaderBlob blob = ffx_frameinterpolation_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_FRAMEINTERPOLATION_PASS_INPAINTING_PYRAMID:
    {
        const FfxShaderBlob blob = ffx_frameinterpolation_compute_inpainting_pyramid_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_FRAMEINTERPOLATION_PASS_INPAINTING:
    {
        const FfxShaderBlob blob = ffx_frameinterpolation_inpainting_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_FRAMEINTERPOLATION_PASS_GAME_VECTOR_FIELD_INPAINTING_PYRAMID:
    {
        const FfxShaderBlob blob = ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    case FFX_FRAMEINTERPOLATION_PASS_DEBUG_VIEW:
    {
        const FfxShaderBlob blob = ffx_frameinterpolation_debug_view_passBlob(permutationOptions, isWave64, is16bit);
        memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
    default:
        FFX_ASSERT_FAIL("Should never reach here.");
        memset(outBlob, 0, sizeof(FfxShaderBlob));
        return FFX_OK;
    }
}

FfxErrorCode frameInterpolationIsWave64(uint32_t permutationOptions, bool& isWave64)
{
    isWave64 = FFX_CONTAINS_FLAG(permutationOptions, FRAMEINTERPOLATION_SHADER_PERMUTATION_FORCE_WAVE64);
    return FFX_OK;
}
