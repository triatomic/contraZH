// Lays a heat map of the lights reaching each pixel over the opaque scene, walking the light grid as a
// clustered lighting pass would. Blue is one light and red sixteen or more. A dim blue pixel has lights
// in its cell and none reaching it, and magenta marks a cell past the walk's cap, whose last lights it drops.

#if VERTEX

void mainVS(inout float4 position : POSITION, inout float2 uv : TEXCOORD0)
{
}

#else

sampler2D SceneDepth : register(s0);

#define GPU_LIGHTS_LIGHT_SAMPLER s1
#define GPU_LIGHTS_CELL_SAMPLER s2
#define GPU_LIGHTS_INDEX_SAMPLER s3
#define GPU_LIGHTS_REGISTER c4
#include "gpulights.hlsli"

float4 ToWorld[4] : register(c0);   // depth texture uv and stored depth to homogeneous world space, one row each

float4 mainPS(float2 uv : TEXCOORD0) : COLOR
{
    float stored = tex2Dlod(SceneDepth, float4(uv, 0.0f, 0.0f)).r;
    float4 homogeneous = uv.x * ToWorld[0] + uv.y * ToWorld[1] + stored * ToWorld[2] + ToWorld[3];
    float3 world = homogeneous.xyz / homogeneous.w;

    float2 place = (world.xy - GpuLightGrid[0].xy) * GpuLightGrid[0].z;
    if (any(floor(place) < 0.0f) || any(floor(place) >= GpuLightGrid[1].xy))
    {
        return float4(0.0f, 0.0f, 0.0f, 0.0f);
    }

    float2 range = GpuLightRange(place);
    float reaching = 0.0f;
    [loop]
    for (int i = 0; i < MAX_CELL_LIGHTS; i++)
    {
        if (i >= range.y)
        {
            break;
        }
        float2 texel = GpuLightTexel(range.x + i);
        float3 position = GpuLightFetch(GpuLightData, texel, GpuLightGrid[2].zw).xyz;
        float outerRadius = GpuLightFetch(GpuLightData, texel + float2(2.0f, 0.0f), GpuLightGrid[2].zw).y;
        reaching += (distance(position, world) < outerRadius) ? 1.0f : 0.0f;
    }

    float edge = any(frac(place) < 0.02f) ? 1.0f : 0.0f;
    if (range.y > MAX_CELL_LIGHTS)
    {
        return float4(1.0f, 0.0f, 1.0f, 0.8f);
    }
    if (reaching < 0.5f)
    {
        return (range.y > 0.0f) ? float4(0.0f, 0.0f, 0.4f, 0.35f + 0.3f * edge) : float4(1.0f, 1.0f, 1.0f, 0.15f * edge);
    }

    // Jet ramp from one light to sixteen.
    float t = saturate((reaching - 1.0f) / 15.0f);
    float3 heat = saturate(1.5f - abs(4.0f * t - float3(3.0f, 2.0f, 1.0f)));
    return float4(lerp(heat, float3(1.0f, 1.0f, 1.0f), 0.5f * edge), 0.6f);
}

#endif
