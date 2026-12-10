// A tornado model's meshes. The vertex shader widens the model with height into a funnel, leans and
// writhes it off its axis, pulls its outline out of round and scales it with the tornado's strength.
// The pixel shader runs three layers of the mesh's texture around and up the funnel, lets two of them
// curl and tear the third, and fades the walls where they turn edge on.
//
// The model stands on its axis: Base is the foot, and every mesh is shaped by its height above it.

float4 ViewProjectionColumns[4] : register(c0);
float4 ModelToWorld[3]          : register(c4);   // world rows
float4 Base                     : register(c7);   // xyz = foot of the axis; w = 1 / model height
float4 Shape                    : register(c8);   // width at the foot, width at the top, flare curve, size
float4 Sway                     : register(c9);   // lean of the top in world units, angle now, angle gained up the model
float4 CameraPosition           : register(c10);
float4 Flow                     : register(c11);  // first layer's uv offset; second layer's uv offset
float4 Detail                   : register(c12);  // xy = second layer's uv scale; zw = cos and sin of the mesh's turn about the axis
float4 Chaos                    : register(c13);  // lobe depth, bulge depth, writhe in world units, waves up the whole model
float4 Lobes                    : register(c14);  // angle of the two lobes, of the three lobes and of the bulges
float4 Writhe                   : register(c15);  // four angles the axis writhes by
float4 Patch                    : register(c16);  // xy = third layer's uv scale; zw = its uv offset

float4 Tint                     : register(c0);   // rgb = colour; a = opacity
float4 Edge                     : register(c1);   // x = 1 / the facing at which a wall is whole; y = curl in uv; z = how far patches tear the wall

sampler2D Streaks               : register(s0);

// The shader editor shows each constant below as a slider under its group's heading, with the comment as its help.

// Outline
static const float2 LobeTwist = float2(4.0f, 7.0f);  // How fast the two-lobed and the three-lobed outline wind up the funnel
static const float BulgeCount = 9.0f;  // How closely the bulges stack up the funnel. Higher packs them tighter
static const float LobeTwoShare = 0.6f;  // Share of the two-lobed outline in the funnel. The three-lobed one takes the rest [rest LobeThreeShare]
static const float LobeThreeShare = 0.4f;  // The rest of 1 after LobeTwoShare

// Writhe
static const float WritheBendsX = 4.2f;  // Slow bends the axis makes side to side up the funnel. Higher packs in more
static const float WritheBendsY = 3.7f;  // Slow bends the axis makes front to back
static const float WritheKinksX = 9.1f;  // Quick kinks on top of the side to side bends
static const float WritheKinksY = 8.3f;  // Quick kinks on top of the front to back bends
static const float WritheKinkSize = 0.5f;  // Size of the kinks as a share of the bends [percent]

// Wall
static const float WallThinnest = 0.45f;  // Thickness the wall keeps where the second layer is empty
static const float WallThickening = 0.9f;  // How much the second layer thickens the wall
static const float PatchThickening = 2.4f;  // How much a dense patch thickens the wall. Lower tears more of it open
static const float SecondLayerColor = 0.35f;  // Share of the second layer's colour in the wall [percent]

// Shade
static const float FootShade = 0.6f;  // Brightness of the funnel at its foot [percent]
static const float FarWallShade = 0.62f;  // Brightness of the far wall showing through the near one [percent]
static const float WallShadeTurn = 0.7f;  // How sharply the shade turns from the far wall to the near one

struct VsIn
{
    float4 Position : POSITION;
    float3 Normal   : NORMAL;
    float4 Diffuse  : COLOR0;
    float2 TexCoord : TEXCOORD0;
};

struct VsOut
{
    float4 Position : POSITION;
    float4 Diffuse  : COLOR0;
    float4 Layers   : TEXCOORD0;  // xy = first layer, zw = second
    float3 Wall     : TEXCOORD1;  // x = facing; y = height; z = how far the wall is on the camera's side of the axis
    float2 Patch    : TEXCOORD2;
};

VsOut mainVS(VsIn input)
{
    float4 local = float4(input.Position.xyz, 1.0f);
    float3 world = float3(dot(ModelToWorld[0], local), dot(ModelToWorld[1], local), dot(ModelToWorld[2], local));
    float3 normal = float3(dot(ModelToWorld[0].xyz, input.Normal), dot(ModelToWorld[1].xyz, input.Normal),
        dot(ModelToWorld[2].xyz, input.Normal));

    float3 offset = world - Base.xyz;
    offset.xy = float2(offset.x * Detail.z - offset.y * Detail.w, offset.x * Detail.w + offset.y * Detail.z);
    normal.xy = float2(normal.x * Detail.z - normal.y * Detail.w, normal.x * Detail.w + normal.y * Detail.z);
    float height = saturate(offset.z * Base.w);

    // Two and three lobes wind up the funnel and turn with it, so its outline is never a circle.
    float2 around = normalize(offset.xy + float2(0.0001f, 0.0f));
    float2 twice = float2(around.x * around.x - around.y * around.y, 2.0f * around.x * around.y);
    float2 thrice = float2(around.x * (4.0f * around.x * around.x - 3.0f), around.y * (3.0f - 4.0f * around.y * around.y));
    float waves = height * Chaos.w;
    float2 lobeAngle = Lobes.xy + waves * LobeTwist;
    float lobes = LobeTwoShare * dot(twice, float2(cos(lobeAngle.x), sin(lobeAngle.x))) +
        LobeThreeShare * dot(thrice, float2(cos(lobeAngle.y), sin(lobeAngle.y)));
    float bulge = sin(waves * BulgeCount - Lobes.z);

    float width = lerp(Shape.x, Shape.y, pow(max(height, 0.0001f), Shape.z)) * Shape.w;
    width *= 1.0f + Chaos.x * lobes + Chaos.y * bulge;
    offset.xy *= width;
    offset.z *= Shape.w;

    float angle = Sway.y + height * Sway.z;
    float2 lean = Sway.x * height * height * float2(cos(angle), sin(angle));

    // The axis writhes on top of its lean, least at the foot.
    float2 writhe = float2(sin(waves * WritheBendsX + Writhe.x) + WritheKinkSize * sin(waves * WritheKinksX - Writhe.y),
        cos(waves * WritheBendsY + Writhe.z) + WritheKinkSize * cos(waves * WritheKinksY - Writhe.w));
    lean += Chaos.z * height * (2.0f - height) * writhe;
    offset.xy += lean * Shape.w;
    world = Base.xyz + offset;

    VsOut output;
    float4 position = float4(world, 1.0f);
    output.Position = float4(dot(position, ViewProjectionColumns[0]), dot(position, ViewProjectionColumns[1]),
        dot(position, ViewProjectionColumns[2]), dot(position, ViewProjectionColumns[3]));

    // The vertex colour carries only the model's own fade.
    output.Diffuse = float4(1.0f, 1.0f, 1.0f, input.Diffuse.a);
    output.Layers.xy = input.TexCoord + Flow.xy;
    output.Layers.zw = input.TexCoord * Detail.xy + Flow.zw;
    output.Patch = input.TexCoord * Patch.xy + Patch.zw;

    float3 toCamera = normalize(CameraPosition.xyz - world);
    output.Wall.x = abs(dot(normalize(normal), toCamera));
    output.Wall.y = height;
    output.Wall.z = dot(around, toCamera.xy);
    return output;
}

float4 mainPS(VsOut input) : COLOR0
{
    float4 second = tex2D(Streaks, input.Layers.zw);
    float4 patch = tex2D(Streaks, input.Patch);

    // The other two layers push the first about, so its streaks curl and never slide as one sheet.
    float2 curl = (float2(second.a, patch.a) - 0.45f) * Edge.y;
    float4 first = tex2D(Streaks, input.Layers.xy + curl);

    // The second layer thins and thickens the first, and slow tall patches tear the wall open in places.
    float density = first.a * (WallThinnest + WallThickening * second.a);
    density = saturate(density * lerp(1.0f, PatchThickening * patch.a, Edge.z));

    float wall = saturate(input.Wall.x * Edge.x);
    wall = wall * wall * (3.0f - 2.0f * wall);

    // The foot drags dust and the far wall shows through the near one, so both are darker.
    float shade = lerp(FootShade, 1.0f, input.Wall.y) * lerp(FarWallShade, 1.0f, saturate(0.5f + WallShadeTurn * input.Wall.z));

    float3 color = lerp(first.rgb, second.rgb, SecondLayerColor) * Tint.rgb * shade;
    return float4(color, density * wall * input.Diffuse.a * Tint.a);
}
