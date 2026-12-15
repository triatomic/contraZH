// SMAA 1x over the finished 3D scene. The authors' SMAA.hlsl (github.com/iryoku/smaa, commit 71c806a838) is smaalib.hlsli, re-encoded as UTF-8.
// PASS picks the step: 0 finds the edges, 1 turns them into blend weights, 2 blends the scene along them.

#define SMAA_HLSL_3
#define SMAA_PRESET_HIGH

float4 TargetSize : register(c0);   // xy = one texel, zw = the scene's size in texels; set for both shaders
#define SMAA_RT_METRICS TargetSize

#include "smaalib.hlsli"

#if PASS == 0

sampler2D Scene : register(s0);

void mainVS(inout float4 position : POSITION, inout float2 uv : TEXCOORD0, out float4 offset[3] : TEXCOORD1)
{
    SMAAEdgeDetectionVS(uv, offset);
}

// Colour rather than brightness, so a house colour still parts from ground that is just as bright.
float4 mainPS(float2 uv : TEXCOORD0, float4 offset[3] : TEXCOORD1) : COLOR
{
    return float4(SMAAColorEdgeDetectionPS(uv, offset, Scene), 0.0f, 0.0f);
}

#elif PASS == 1

sampler2D Edges  : register(s0);
sampler2D Area   : register(s1);
sampler2D Search : register(s2);

void mainVS(inout float4 position : POSITION, inout float2 uv : TEXCOORD0, out float2 pixel : TEXCOORD1, out float4 offset[3] : TEXCOORD2)
{
    SMAABlendingWeightCalculationVS(uv, pixel, offset);
}

float4 mainPS(float2 uv : TEXCOORD0, float2 pixel : TEXCOORD1, float4 offset[3] : TEXCOORD2) : COLOR
{
    return SMAABlendingWeightCalculationPS(uv, pixel, offset, Edges, Area, Search, 0.0f);
}

#else

sampler2D Scene   : register(s0);   // read and written through sRGB, so the blend happens in linear light
sampler2D Weights : register(s1);

void mainVS(inout float4 position : POSITION, inout float2 uv : TEXCOORD0, out float4 offset : TEXCOORD1)
{
    SMAANeighborhoodBlendingVS(uv, offset);
}

float4 mainPS(float2 uv : TEXCOORD0, float4 offset : TEXCOORD1) : COLOR
{
    return SMAANeighborhoodBlendingPS(uv, offset, Scene, Weights);
}

#endif
