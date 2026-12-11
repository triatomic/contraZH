// A tornado model's meshes. The vertex shader widens the model with height into a funnel, leans and
// writhes it off its axis, pulls its outline out of round and scales it with the tornado's strength.
// The pixel shader draws the wall as a soft, lit body of smoke from three layers of the mesh's texture,
// which run around and up the funnel and eat into the wall toward its outline. Fine specks from the
// shared noise texture break the smoke up into grain.
//
// The model stands on its axis: Base is the foot, and every mesh is shaped by its height above it.
// Each mesh draws twice, the inner face of its wall first and the outer face over it. Before both, the
// funnel's mesh draws once laid flat as a swirl of dust on the ground, its height run out from the foot.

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
float4 Sun                      : register(c17);  // xyz = direction to the sun; w = 1 on the wall's outer face, -1 on its inner
float4 Swirl                    : register(c18);  // x = 1 on the ground swirl's pass; y = its facing at the foot; z = how far the ground faces the sun
float4 CameraRight              : register(c19);  // xyz = the camera's right in the world
float4 CameraUp                 : register(c20);  // xyz = the camera's up in the world
float4 GrainDrift               : register(c21);  // xy = first grain layer's uv offset; zw = second layer's

float4 Tint                     : register(c0);   // rgb = colour; a = opacity
float4 Edge                     : register(c1);   // x = 1 / the facing at which a wall is whole; y = curl in uv; z = how far the cloud eats into the wall; w = 1 on a ring mesh
float4 Grain                    : register(c2);   // x = how far the specks break up the smoke

sampler2D Streaks               : register(s0);
sampler2D Specks                : register(s2);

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
static const float FirstLayerTiles = 2.0f;  // Tiles of the first layer around the funnel per tile of the model's mapping. Whole numbers keep the seam closed
static const float FirstLayerShare = 0.45f;  // Share of the first layer in the cloud [percent]
static const float SecondLayerShare = 0.25f;  // Share of the second layer in the cloud [percent]
static const float PatchShare = 0.3f;  // Share of the slow tall patches in the cloud [percent]
static const float ThinnestWall = 0.5f;  // Opacity the wall keeps where the cloud is empty. Lower opens holes in the funnel [percent]
static const float Densest = 0.92f;  // Opacity of the wall where the cloud is full. Lower lets the ground show through the whole funnel [percent]
static const float OutlineErosion = 0.6f;  // How far empty cloud pushes the wall's outline in. Higher gives a more ragged outline
static const float TopFade = 0.15f;  // Share of the funnel's height over which its top fades out [percent]
static const float SecondLayerColor = 0.35f;  // Share of the second layer's colour in the wall [percent]

// Swirl
static const float SwirlLift = 3.0f;  // World units the ground swirl lies above the tornado's foot
static const float SwirlWind = 0.15f;  // How far the swirl's streaks wind around on their way in. 0 gives plain circles
static const float SwirlStretch = 0.8f;  // Tiles of the texture from the swirl's rim to its middle, as a share of those up the funnel. Higher gives thinner arcs [percent]
static const float SwirlDensity = 1.6f;  // How thick the swirl's dust is at the foot. It thins toward the rim

// Grain
static const float GrainSize = 8.0f;  // World units one tile of the specks covers. Lower gives finer grain
static const float2 GrainTurn = float2(1.36f, 1.02f);  // How the second layer of specks lies turned and scaled against the first, which hides the tile's repeat
static const float GrainCut = 1.5f;  // How far a speck thins the smoke or thickens it
static const float GrainShade = 0.6f;  // How far a speck darkens the smoke or brightens it

// Shade
static const float ThinShade = 0.7f;  // Brightness of the wall where the cloud is empty [percent]
static const float ShadowSide = 0.62f;  // Brightness of the side turned from the sun [percent]
static const float InsideShade = 0.8f;  // Brightness of the wall's inner face [percent]
static const float FootShade = 0.8f;  // Brightness of the funnel at its foot [percent]
static const float FootReach = 0.25f;  // Share of the funnel's height the foot's shade climbs [percent]

struct VsIn
{
    float4 Position : POSITION;
    float4 Diffuse  : COLOR0;
    float2 TexCoord : TEXCOORD0;
};

struct VsOut
{
    float4 Position : POSITION;
    float4 Diffuse  : COLOR0;
    float4 Layers   : TEXCOORD0;  // xy = first layer, zw = second
    float4 Wall     : TEXCOORD1;  // x = facing; y = height; z = 1 on the outer face, -1 on the inner; w = how far it faces the sun
    float2 Patch    : TEXCOORD2;
    float4 Grain    : TEXCOORD3;  // xy = first layer of specks, zw = second
};

VsOut mainVS(VsIn input)
{
    float4 local = float4(input.Position.xyz, 1.0f);
    float3 world = float3(dot(ModelToWorld[0], local), dot(ModelToWorld[1], local), dot(ModelToWorld[2], local));

    float3 offset = world - Base.xyz;
    offset.xy = float2(offset.x * Detail.z - offset.y * Detail.w, offset.x * Detail.w + offset.y * Detail.z);
    float height = saturate(offset.z * Base.w);
    float radius = length(offset.xy);

    // Two and three lobes wind up the funnel and turn with it, so its outline is never a circle.
    float2 around = normalize(offset.xy + float2(0.0001f, 0.0f));
    float2 across = float2(-around.y, around.x);
    float2 twice = float2(around.x * around.x - around.y * around.y, 2.0f * around.x * around.y);
    float2 thrice = float2(around.x * (4.0f * around.x * around.x - 3.0f), around.y * (3.0f - 4.0f * around.y * around.y));
    float waves = height * Chaos.w;
    float2 lobeAngle = Lobes.xy + waves * LobeTwist;
    float2 lobeSin;
    float2 lobeCos;
    sincos(lobeAngle, lobeSin, lobeCos);

    // x = how far a lobe pushes the wall out; y = how fast that changes around the funnel
    float2 two = float2(twice.x * lobeCos.x + twice.y * lobeSin.x, twice.y * lobeCos.x - twice.x * lobeSin.x);
    float2 three = float2(thrice.x * lobeCos.y + thrice.y * lobeSin.y, thrice.y * lobeCos.y - thrice.x * lobeSin.y);
    float lobes = LobeTwoShare * two.x + LobeThreeShare * three.x;
    float bulgeSin;
    float bulgeCos;
    sincos(waves * BulgeCount - Lobes.z, bulgeSin, bulgeCos);

    float opening = pow(max(height, 0.0001f), Shape.z - 1.0f);
    float plain = lerp(Shape.x, Shape.y, opening * height);
    float swell = 1.0f + Chaos.x * lobes + Chaos.y * bulgeSin;

    float2 leanTurn;
    sincos(Sway.y + height * Sway.z, leanTurn.y, leanTurn.x);
    float2 lean = Sway.x * height * height * leanTurn;

    // The axis writhes on top of its lean, least at the foot.
    float4 bendSin;
    float4 bendCos;
    sincos(waves * float4(WritheBendsX, WritheKinksX, WritheBendsY, WritheKinksY) + Writhe * float4(1.0f, -1.0f, 1.0f, -1.0f), bendSin, bendCos);
    float2 writhe = float2(bendSin.x + WritheKinkSize * bendSin.y, bendCos.z + WritheKinkSize * bendCos.w);
    lean += Chaos.z * height * (2.0f - height) * writhe;

    // The wall's normal comes from how the funnel's surface runs around the axis and up it at this vertex.
    float2 runAround = radius * plain * (swell * across - Chaos.x * (2.0f * LobeTwoShare * two.y + 3.0f * LobeThreeShare * three.y) * around);
    float widthUp = (Shape.y - Shape.x) * Shape.z * opening * swell + plain * Chaos.w *
        (Chaos.x * (LobeTwoShare * LobeTwist.x * two.y + LobeThreeShare * LobeTwist.y * three.y) + Chaos.y * BulgeCount * bulgeCos);
    float2 writheUp = Chaos.w * float2(WritheBendsX * bendCos.x + WritheKinkSize * WritheKinksX * bendCos.y,
        -WritheBendsY * bendSin.z - WritheKinkSize * WritheKinksY * bendSin.w);
    float2 leanUp = Sway.x * height * (2.0f * leanTurn + height * Sway.z * float2(-leanTurn.y, leanTurn.x)) +
        Chaos.z * ((2.0f - 2.0f * height) * writhe + height * (2.0f - height) * writheUp);
    float2 runUp = (radius * widthUp * around + leanUp) * Base.w;
    float3 normal = normalize(float3(runAround.y, -runAround.x, runAround.x * runUp.y - runAround.y * runUp.x));

    offset.xy = (offset.xy * plain * swell + lean) * Shape.w;
    offset.z = lerp(offset.z, SwirlLift, Swirl.x) * Shape.w;
    world = Base.xyz + offset;

    VsOut output;
    float4 position = float4(world, 1.0f);
    output.Position = float4(dot(position, ViewProjectionColumns[0]), dot(position, ViewProjectionColumns[1]),
        dot(position, ViewProjectionColumns[2]), dot(position, ViewProjectionColumns[3]));

    // The vertex colour carries only the model's own fade. A swirl is whole at its middle and thins toward its rim.
    float inward = Swirl.x * (1.0f - height);
    output.Diffuse = float4(1.0f, 1.0f, 1.0f, max(input.Diffuse.a, inward));
    float2 uv = float2(input.TexCoord.x + input.TexCoord.y * SwirlWind * Swirl.x, input.TexCoord.y * (1.0f + (SwirlStretch - 1.0f) * Swirl.x));
    output.Layers.xy = uv * float2(FirstLayerTiles, 1.0f) + Flow.xy;
    output.Layers.zw = uv * Detail.xy + Flow.zw;
    output.Patch = uv * Patch.xy + Patch.zw;

    // The grain hangs in the air on a plane that faces the camera, so its specks stay round and the funnel turns through them.
    float2 plane = float2(dot(world, CameraRight.xyz), dot(world, CameraUp.xyz)) / GrainSize;
    output.Grain.xy = plane + GrainDrift.xy;
    output.Grain.zw = float2(dot(plane, float2(GrainTurn.x, -GrainTurn.y)), dot(plane, GrainTurn.yx)) + GrainDrift.zw;

    float3 toCamera = normalize(CameraPosition.xyz - world);
    output.Wall.x = lerp(dot(normal, toCamera) * Sun.w, Swirl.y * SwirlDensity * inward, Swirl.x);
    output.Wall.y = height;
    output.Wall.z = Sun.w;
    output.Wall.w = lerp(dot(normal, Sun.xyz) * Sun.w, Swirl.z, Swirl.x);
    return output;
}

float4 mainPS(VsOut input) : COLOR0
{
    float4 second = tex2D(Streaks, input.Layers.zw);
    float4 patch = tex2D(Streaks, input.Patch);

    // The other two layers push the first about, so its streaks curl and never slide as one sheet.
    float2 curl = (float2(second.a, patch.a) - 0.45f) * Edge.y;
    float4 first = tex2D(Streaks, input.Layers.xy + curl);

    float cloud = saturate(FirstLayerShare * first.a + SecondLayerShare * second.a + PatchShare * patch.a);

    // The wall is whole where it faces the camera, and empty cloud eats into it toward the outline.
    float wall = saturate(input.Wall.x * Edge.x - (1.0f - cloud) * OutlineErosion * Edge.z);
    wall = wall * wall * (3.0f - 2.0f * wall);

    // A ring has no wall behind its cloud.
    float density = wall * lerp(ThinnestWall * (1.0f - Edge.w), 1.0f, cloud) * Densest;
    density *= saturate((1.0f - input.Wall.y) / TopFade);

    // Two layers of specks drift across each other, so the grain shifts without sliding as one sheet.
    float speck = (tex2D(Specks, input.Grain.xy).r + tex2D(Specks, input.Grain.zw).g - 1.0f) * Grain.x;
    density *= max(1.0f + GrainCut * speck, 0.0f);

    float shade = lerp(ThinShade, 1.0f, cloud) * lerp(ShadowSide, 1.0f, saturate(0.5f + 0.5f * input.Wall.w));
    shade *= lerp(InsideShade, 1.0f, saturate(input.Wall.z)) * lerp(FootShade, 1.0f, saturate(input.Wall.y / FootReach));

    float3 color = lerp(first.rgb, second.rgb, SecondLayerColor) * Tint.rgb * shade * (1.0f + GrainShade * speck);
    return float4(color, density * input.Diffuse.a * Tint.a);
}
