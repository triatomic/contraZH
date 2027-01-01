// Terrain and roads in the pass that adds the light grid's lights, since ps_3_0 takes no fixed-function vertices.
//
// It hands on what the fixed-function pipeline does for the ground shaders: the vertex colour, the mesh's UVs,
// and for each later stage the position through that stage's texture transform. SECOND_UV=1 is the terrain,
// whose stage 1 reads its second UV set. Roads have one set and generate every stage from 1 on.

float4 ClipColumns[4]   : register(c0);   // object space to clip space, one column each
float4 StageColumns[18] : register(c4);   // object space to stages 1 to 6, three columns each

struct VsIn
{
    float4 Position : POSITION;
    float4 Diffuse  : COLOR0;
    float2 UV0      : TEXCOORD0;
#if SECOND_UV
    float2 UV1      : TEXCOORD1;
#endif
};

struct VsOut
{
    float4 Position  : POSITION;
    float4 Diffuse   : COLOR0;
    float4 TexCoord0 : TEXCOORD0;
    float4 TexCoord1 : TEXCOORD1;
    float4 TexCoord2 : TEXCOORD2;
    float4 TexCoord3 : TEXCOORD3;
    float4 TexCoord4 : TEXCOORD4;
    float4 TexCoord5 : TEXCOORD5;
    float4 TexCoord6 : TEXCOORD6;
};

float4 StageCoord(int stage, float4 position)
{
    return float4(dot(position, StageColumns[stage * 3 - 3]), dot(position, StageColumns[stage * 3 - 2]),
        dot(position, StageColumns[stage * 3 - 1]), 1.0f);
}

VsOut main(VsIn input)
{
    float4 position = float4(input.Position.xyz, 1.0f);

    VsOut output;
    output.Position = float4(dot(position, ClipColumns[0]), dot(position, ClipColumns[1]),
        dot(position, ClipColumns[2]), dot(position, ClipColumns[3]));
    output.Diffuse = input.Diffuse;
    output.TexCoord0 = float4(input.UV0, 0.0f, 1.0f);
#if SECOND_UV
    output.TexCoord1 = float4(input.UV1, 0.0f, 1.0f);
#else
    output.TexCoord1 = StageCoord(1, position);
#endif
    output.TexCoord2 = StageCoord(2, position);
    output.TexCoord3 = StageCoord(3, position);
    output.TexCoord4 = StageCoord(4, position);
    output.TexCoord5 = StageCoord(5, position);
    output.TexCoord6 = StageCoord(6, position);
    return output;
}
