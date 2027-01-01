// Dynamic point lights added per pixel. The vertex lighting's straight falloff is eased at both ends so no rim shows.
//
// From POINT_LIGHT_REGISTER on, each light takes two registers:
// - position, and the falloff's scale per unit of distance
// - diffuse colour, and the falloff's offset
// One more register per four lights follows with each light's ambient colour as a fraction of its diffuse,
// or, below zero, the size of a light that glows from a patch and not a point.
// An unused light has zero colour. Position and surface share one space, world or camera.
//
// CLUSTERED takes the lights of the ground's light grid instead, for one ps_3_0 pass however many there are.

#ifndef POINT_LIGHT_COUNT
#define POINT_LIGHT_COUNT 8
#endif

#ifndef POINT_LIGHT_NO_LITERALS
#define POINT_LIGHT_NO_LITERALS 0
#endif

// The build compiles every lit shader again with LIGHTS_DEBUG, which draws only the lights, on black.
#ifndef LIGHTS_DEBUG
#define LIGHTS_DEBUG 0
#endif

#ifndef CLUSTERED
#define CLUSTERED 0
#endif

#if CLUSTERED

// The stages lit-only ground shaders leave free. W3DShaderManager's GROUND_GRID_STAGES and GROUND_GRID_REGISTER must match.
#define GPU_LIGHTS_LIGHT_SAMPLER s7
#define GPU_LIGHTS_CELL_SAMPLER s11
#define GPU_LIGHTS_INDEX_SAMPLER s12
#define GPU_LIGHTS_REGISTER c28
#include "gpulights.hlsli"

float3 PointLighting(float3 position, float3 normal)
{
    return GpuLighting(position, normal);
}

#else

float4 PointLights[POINT_LIGHT_COUNT * 2 + (POINT_LIGHT_COUNT + 3) / 4] : register(POINT_LIGHT_REGISTER);

// Four lights share each instruction where they can, because the seabed's shader is within a few slots of ps_2_a's limit.
float3 PointLighting(float3 position, float3 normal)
{
    float3 sum = float3(0.0f, 0.0f, 0.0f);
    for (int first = 0; first < POINT_LIGHT_COUNT; first += 4)
    {
        float4 packed = PointLights[POINT_LIGHT_COUNT * 2 + first / 4];
        float4 size = max(-packed, 1e-3f);

        float4 distance = float4(0.0f, 0.0f, 0.0f, 0.0f);
        float4 height = float4(0.0f, 0.0f, 0.0f, 0.0f);
        float4 ramp = float4(0.0f, 0.0f, 0.0f, 0.0f);
        int i;
        for (i = 0; i < min(4, POINT_LIGHT_COUNT - first); i++)
        {
            float4 place = PointLights[(first + i) * 2];
            float3 toLight = place.xyz - position;
            distance[i] = length(toLight);
            height[i] = dot(normal, toLight);
            ramp[i] = saturate(PointLights[(first + i) * 2 + 1].w - distance[i] * place.w);
        }

        float4 square = ramp * ramp;
#if POINT_LIGHT_NO_LITERALS
        // Smoothstep with no literal but 1, for shaders with no register left. It costs one more slot.
        float4 factor = square + (square + square) * (1.0f - ramp);
#else
        float4 factor = square * (3.0f - 2.0f * ramp);
#endif
        float4 light = factor * (saturate((height + size) / (distance + size * 2.0f)) + packed + size);
        for (i = 0; i < min(4, POINT_LIGHT_COUNT - first); i++)
        {
            sum += PointLights[(first + i) * 2 + 1].rgb * light[i];
        }
    }
    return sum;
}

#endif
