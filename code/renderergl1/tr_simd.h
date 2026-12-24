/*
===========================================================================
Copyright (C) 2024 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenMoHAA source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenMoHAA source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

// tr_simd.h -- the renderer's heaviest per-vertex loops, four floats at a time
//
// Written with the vector types of GCC and Clang, which become SSE on x86 and NEON on ARM.
// The operations and their order are the ones of the plain loops, so the results are the same.
// Other compilers (RB_SIMD not defined) keep the plain loops.

#pragma once

#if (defined(__clang__) || (defined(__GNUC__) && __GNUC__ >= 9)) && (defined(__SSE2__) || defined(__ARM_NEON))
#    define RB_SIMD 1

#    include <string.h>

typedef float simd4f_t __attribute__((vector_size(16)));
typedef int   simd4i_t __attribute__((vector_size(16)));

#    ifdef __clang__
#        define SIMD_SHUFFLE(a, b, i, j, k, l) __builtin_shufflevector(a, b, i, j, k, l)
#    else
#        define SIMD_SHUFFLE(a, b, i, j, k, l) __builtin_shuffle(a, b, (simd4i_t) {i, j, k, l})
#    endif

static inline simd4f_t Simd_Load(const float *p)
{
    simd4f_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static inline void Simd_Store(float *p, simd4f_t v)
{
    memcpy(p, &v, sizeof(v));
}

static inline simd4f_t Simd_Splat(float f)
{
    return (simd4f_t) {f, f, f, f};
}

// value where mask is set, 0 elsewhere
static inline simd4f_t Simd_And(simd4f_t value, simd4i_t mask)
{
    return (simd4f_t)((simd4i_t)value & mask);
}

// The x, y and z of four vec4_t, one vector for each.
static inline void Simd_LoadXyz(const float *p, simd4f_t *x, simd4f_t *y, simd4f_t *z)
{
    const simd4f_t a = Simd_Load(p), b = Simd_Load(p + 4), c = Simd_Load(p + 8), d = Simd_Load(p + 12);
    const simd4f_t abxy = SIMD_SHUFFLE(a, b, 0, 4, 1, 5), cdxy = SIMD_SHUFFLE(c, d, 0, 4, 1, 5);
    const simd4f_t abzw = SIMD_SHUFFLE(a, b, 2, 6, 3, 7), cdzw = SIMD_SHUFFLE(c, d, 2, 6, 3, 7);

    *x = SIMD_SHUFFLE(abxy, cdxy, 0, 1, 4, 5);
    *y = SIMD_SHUFFLE(abxy, cdxy, 2, 3, 6, 7);
    *z = SIMD_SHUFFLE(abzw, cdzw, 0, 1, 4, 5);
}

static inline simd4i_t Simd_ClampByte(simd4i_t v)
{
    const simd4i_t max = {255, 255, 255, 255};
    simd4i_t       over;

    v &= v > 0;
    over = v > max;
    return (over & max) | (~over & v);
}

/*
=============
Simd_LightVertexes

Colors for numVertexes vertexes under numLights lights plus the ambient light.
Works in groups of four: the arrays (tess's) must have room up to the next multiple of 4.
=============
*/
static inline void Simd_LightVertexes(
    const reallightinfo_t *lights,
    int                    numLights,
    const unsigned char   *ambient,
    const float           *xyz,
    const float           *normal,
    unsigned char         *colors,
    int                    numVertexes
)
{
    const simd4f_t one = Simd_Splat(1.0f);
    int            i, j;

    for (i = 0; i < numVertexes; i += 4, xyz += 16, normal += 16, colors += 16) {
        simd4f_t x, y, z, nx, ny, nz;
        simd4f_t r = Simd_Splat(0), g = r, b = r;
        simd4i_t rgba;

        Simd_LoadXyz(xyz, &x, &y, &z);
        Simd_LoadXyz(normal, &nx, &ny, &nz);

        for (j = 0; j < numLights; j++) {
            const reallightinfo_t *light = &lights[j];
            simd4f_t               dot, vx, vy, vz, distSquared;
            simd4i_t               lit;

            if (light->eType != LIGHT_POINT) {
                dot = light->vDirection[0] * nx + light->vDirection[1] * ny + light->vDirection[2] * nz;
                lit = dot > 0;
            }

            if (light->eType != LIGHT_DIRECTIONAL) {
                vx          = light->vOrigin[0] - x;
                vy          = light->vOrigin[1] - y;
                vz          = light->vOrigin[2] - z;
                distSquared = vx * vx + vy * vy + vz * vz;

                if (light->eType == LIGHT_POINT) {
                    dot = vx * nx + vy * ny + vz * nz;
                    lit = dot > 0;
                }

                dot = dot / distSquared;

                if (light->eType == LIGHT_SPOT) {
                    simd4f_t proj, intensity;
                    simd4i_t partial;

                    proj      = vx * light->vDirection[0] + vy * light->vDirection[1] + vz * light->vDirection[2];
                    intensity = (light->fSpotConst - distSquared / (proj * proj)) * light->fSpotScale;
                    lit &= intensity > 0;
                    partial = intensity < one;
                    dot     = dot * (simd4f_t)(((simd4i_t)intensity & partial) | ((simd4i_t)one & ~partial));
                }
            }

            dot = Simd_And(dot, lit);
            r   = r + dot * light->color[0];
            g   = g + dot * light->color[1];
            b   = b + dot * light->color[2];
        }

        // (little endian: red is the lowest byte)
        rgba = Simd_ClampByte(__builtin_convertvector(r, simd4i_t) + (int)ambient[0])
             | (Simd_ClampByte(__builtin_convertvector(g, simd4i_t) + (int)ambient[1]) << 8)
             | (Simd_ClampByte(__builtin_convertvector(b, simd4i_t) + (int)ambient[2]) << 16) | (int)0xff000000;
        memcpy(colors, &rgba, sizeof(rgba));
    }
}

/*
=============
Simd_BoneRotate

A bone's rotation applied to a vector
=============
*/
static inline simd4f_t Simd_BoneRotate(const skelBoneCache_t *bone, const float *v)
{
    return v[0] * Simd_Load(bone->matrix[0]) + v[1] * Simd_Load(bone->matrix[1]) + v[2] * Simd_Load(bone->matrix[2]);
}

// x, y and z only: the arrays' last vec4_t may be read as an overflow mark
static inline void Simd_StoreXyz(float *p, simd4f_t v)
{
    p[0] = v[0];
    p[1] = v[1];
    p[2] = v[2];
}

#endif
