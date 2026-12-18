// Lays a heat map of the lights reaching each pixel over the opaque scene, walking the light grid as a
// clustered lighting pass would. Blue is one light and red sixteen or more. A dim blue pixel has lights
// in its cell and none reaching it, and magenta marks a cell past the walk's cap, whose last lights it drops.

#if VERTEX

void mainVS(inout float4 position : POSITION, inout float2 uv : TEXCOORD0)
{
}

#else

#define MAX_CELL_LIGHTS 64

sampler2D SceneDepth : register(s0);
sampler2D Lights     : register(s1);   // three texels a light, LightSize.x lights a row
sampler2D Cells      : register(s2);   // each cell's first index and count
sampler2D Indexes    : register(s3);   // light slots, cell by cell

float4 ToWorld[4] : register(c0);   // depth texture uv and stored depth to homogeneous world space, one row each
float4 Grid       : register(c4);   // the grid's least x and y, and 1 / cell size
float4 GridSize   : register(c5);   // width and height in cells, and their inverses
float4 LightSize  : register(c6);   // lights a row and its inverse, then 1 / texture width and height
float4 IndexSize  : register(c7);   // indexes a row and its inverse, then 1 / texture height

float4 Fetch(sampler2D data, float2 texel, float2 inverseSize)
{
    return tex2Dlod(data, float4((texel + 0.5f) * inverseSize, 0.0f, 0.0f));
}

float4 mainPS(float2 uv : TEXCOORD0) : COLOR
{
    float stored = tex2Dlod(SceneDepth, float4(uv, 0.0f, 0.0f)).r;
    float4 homogeneous = uv.x * ToWorld[0] + uv.y * ToWorld[1] + stored * ToWorld[2] + ToWorld[3];
    float3 world = homogeneous.xyz / homogeneous.w;

    float2 place = (world.xy - Grid.xy) * Grid.z;
    float2 cell = floor(place);
    if (any(cell < 0.0f) || any(cell >= GridSize.xy))
    {
        return float4(0.0f, 0.0f, 0.0f, 0.0f);
    }

    float2 range = Fetch(Cells, cell, GridSize.zw).xy;
    float reaching = 0.0f;
    [loop]
    for (int i = 0; i < MAX_CELL_LIGHTS; i++)
    {
        if (i >= range.y)
        {
            break;
        }
        float index = range.x + i;
        float row = floor(index * IndexSize.y);
        float slot = Fetch(Indexes, float2(index - row * IndexSize.x, row), float2(IndexSize.y, IndexSize.z)).r;
        float lightRow = floor(slot * LightSize.y);
        float column = (slot - lightRow * LightSize.x) * 3.0f;
        float3 position = Fetch(Lights, float2(column, lightRow), LightSize.zw).xyz;
        float outerRadius = Fetch(Lights, float2(column + 2.0f, lightRow), LightSize.zw).y;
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
