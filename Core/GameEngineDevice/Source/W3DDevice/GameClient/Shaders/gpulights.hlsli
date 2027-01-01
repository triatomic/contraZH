// The frame's light grid, which W3DGpuLights uploads once a frame. A pixel finds its world xy cell, and the
// cell lists the lights reaching it, lowest index first. Each light takes three texels:
// - position, and the falloff's scale per unit of distance
// - diffuse colour, and the falloff's offset
// - ambient colour as a fraction of its diffuse, or below zero a soft light's size as in pointlights.hlsli, and the outer radius
//
// The includer names GPU_LIGHTS_REGISTER and the samplers, so the textures can sit past its own stages.

#define MAX_CELL_LIGHTS 64

sampler2D GpuLightData    : register(GPU_LIGHTS_LIGHT_SAMPLER);   // three texels a light, GpuLightGrid[2].x lights a row
sampler2D GpuLightCells   : register(GPU_LIGHTS_CELL_SAMPLER);    // each cell's first index and count
sampler2D GpuLightIndexes : register(GPU_LIGHTS_INDEX_SAMPLER);   // light slots, cell by cell

// [0] the grid's least x and y, and 1 / cell size
// [1] width and height in cells, and 1 / the cell texture's size
// [2] lights a row and its inverse, then 1 / the light texture's width and height
// [3] indexes a row and its inverse, then 1 / the index texture's height
float4 GpuLightGrid[4] : register(GPU_LIGHTS_REGISTER);

float4 GpuLightFetch(sampler2D data, float2 texel, float2 inverseSize)
{
    return tex2Dlod(data, float4((texel + 0.5f) * inverseSize, 0.0f, 0.0f));
}

// The first index and count of the cell under a world xy, and zero count outside the grid.
float2 GpuLightRange(float2 place)
{
    float2 cell = floor(place);
    if (any(cell < 0.0f) || any(cell >= GpuLightGrid[1].xy))
    {
        return float2(0.0f, 0.0f);
    }
    return GpuLightFetch(GpuLightCells, cell, GpuLightGrid[1].zw).xy;
}

// Where the light the cell lists at this index keeps its first texel.
float2 GpuLightTexel(float index)
{
    float row = floor(index * GpuLightGrid[3].y);
    float slot = GpuLightFetch(GpuLightIndexes, float2(index - row * GpuLightGrid[3].x, row), GpuLightGrid[3].yz).r;
    float lightRow = floor(slot * GpuLightGrid[2].y);
    return float2((slot - lightRow * GpuLightGrid[2].x) * 3.0f, lightRow);
}

// pointlights.hlsli's sum, over the lights of the world position's cell, with position and normal in world space.
float3 GpuLighting(float3 world, float3 normal)
{
    float2 range = GpuLightRange((world.xy - GpuLightGrid[0].xy) * GpuLightGrid[0].z);
    float3 sum = float3(0.0f, 0.0f, 0.0f);
    [loop]
    for (int i = 0; i < MAX_CELL_LIGHTS; i++)
    {
        if (i >= range.y)
        {
            break;
        }
        float2 texel = GpuLightTexel(range.x + i);
        float4 place = GpuLightFetch(GpuLightData, texel, GpuLightGrid[2].zw);
        float4 color = GpuLightFetch(GpuLightData, texel + float2(1.0f, 0.0f), GpuLightGrid[2].zw);
        float ambient = GpuLightFetch(GpuLightData, texel + float2(2.0f, 0.0f), GpuLightGrid[2].zw).x;
        float size = max(-ambient, 1e-3f);

        float3 toLight = place.xyz - world;
        float distance = length(toLight);
        float ramp = saturate(color.w - distance * place.w);
        float factor = ramp * ramp * (3.0f - 2.0f * ramp);
        float shade = saturate((dot(normal, toLight) + size) / (distance + size * 2.0f));
        sum += color.rgb * (factor * (shade + ambient + size));
    }
    return sum;
}
