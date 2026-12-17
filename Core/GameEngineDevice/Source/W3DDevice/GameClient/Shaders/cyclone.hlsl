// A cyclone model's mesh, drawn as a ball of concentrated wind. A bright ball turns in the eye of a tilted
// disc of spiral wind, both made from the mesh's cloud texture as the tornado is.
//
// The mesh itself is only a ball that bounds the cyclone. The pixel shader marches through it, and every
// length below is a share of the ball's radius. The march stops at the scene's INTZ depth, so posts
// and frames that stand inside the ball cut through it.

float4 ViewProjectionColumns[4] : register(c0);
float4 ModelToWorld[3]          : register(c4);   // world rows
float4 Camera                   : register(c7);   // xyz = camera; w = 1 / ball radius
float4 Center                   : register(c8);   // xyz = middle of the ball; w = the depth the whole ball tests at

float4 Eye                      : register(c0);   // xyz = camera from the middle of the ball; w = mip level of the cloud
float4 AxisX                    : register(c1);   // xyz = across the disc; w = angle the arms have turned
float4 AxisY                    : register(c2);   // xyz = across the disc; w = first layer's offset
float4 AxisZ                    : register(c3);   // xyz = the disc's axis; w = second layer's offset
float4 Core                     : register(c4);   // x = ball's surface offset, y = ball's size, z = arms, w = glow now
float4 Tint                     : register(c5);   // rgb = colour; a = opacity
float4 DepthMap                 : register(c6);   // clip space to depth texcoords: xy scale, zw offset
float4 Linearize                : register(c7);
float4 Params                   : register(c8);   // x = sign of depth along the view, y = 1 with scene depth bound, z = brightness

sampler2D Cloud                 : register(s0);
sampler2D DepthTexture          : register(s1);

static const float Pi = 3.14159265f;
static const int Steps = 48;
static const float CloudTexels = 512.0f;

// Share of the steps spread evenly over the ray. The rest crowd around the disc, whose wind is thin.
static const float EvenSteps = 0.3f;

// Reaches past the flat faces of the mesh, so they never cut the ball's outline.
static const float MeshMargin = 1.1f;

// The shader editor shows each constant below as a slider under its group's heading, with the comment as its help.

// Disc
static const float DiscThickness = 0.035f;  // Half thickness of the wind at the eye, as a share of the ball's radius [percent]
static const float DiscFlare = 0.05f;  // How much thicker the wind gets toward the rim [percent]
static const float DiscDensity = 18.0f;  // How thick the wind is. Lower lets the scene show through
static const float EyeStart = 0.18f;  // Distance from the middle where the wind begins [percent]
static const float EyeEnd = 0.275f;  // Distance from the middle where the wind is whole [percent]
static const float RimStart = 0.58f;  // Distance from the middle where the wind begins to thin out [percent]
static const float RimErosion = 0.27f;  // How far empty cloud eats into the rim. Higher gives more ragged arms [percent]

// Arms
static const float ArmWind = 5.2f;  // How far the arms wind around on their way out. 0 gives straight spokes
static const float ArmContrast = 0.85f;  // How clearly the arms stand out from the wind between them
static const float ArmFill = 0.45f;  // Wind left between the arms [percent]
static const float StreakWind = 1.65f;  // How far the first layer's streaks wind around
static const float FineStreakWind = 2.4f;  // How far the second layer's streaks wind around
static const float FirstLayerShare = 0.55f;  // Share of the first layer in the wind. The second takes the rest [percent]

// Light
static const float RimLight = 0.35f;  // Brightness of the wind at the rim
static const float EyeLight = 1.5f;  // Brightness the wind gains toward the eye
static const float EyeLightFall = 3.1f;  // How fast that brightness falls off from the eye
static const float WindShade = 0.45f;  // Brightness of the colour where the wind is thin [percent]
static const float3 WindWhite = float3(0.9f, 0.98f, 1.0f);  // Colour of the thickest wind
static const float ColorKnee = 0.45f;  // How strongly the brightest parts are held back from plain white

// Ball
static const float BallSizeInner = 0.175f;  // Radius out to which the ball in the eye is solid [percent]
static const float BallSizeOuter = 0.24f;  // Radius at which the ball in the eye ends [percent]
static const float BallDensity = 21.6f;  // How solid the ball in the eye is
static const float BallRaggedness = 0.067f;  // How far empty cloud eats into the ball [percent]
static const float BallShade = 0.75f;  // Brightness of the colour in the ball's darker streaks [percent]
static const float BallWhite = 1.25f;  // Brightness of the ball's white streaks

// Glow
static const float GlowWide = 0.2f;  // Brightness of the wide glow around the ball
static const float GlowTight = 0.45f;  // Brightness of the tight glow at the ball
static const float GlowInFront = 0.35f;  // Share of the glow that still shows over parts in front of the ball [percent]

struct VsIn
{
    float4 Position : POSITION;
};

struct VsOut
{
    float4 Position : POSITION;
    float3 Ray      : TEXCOORD0;  // from the camera, in ball radii
    float3 Clip     : TEXCOORD1;  // clip-space x, y and w
};

VsOut mainVS(VsIn input)
{
    float4 local = float4(input.Position.xyz, 1.0f);
    float3 world = float3(dot(ModelToWorld[0], local), dot(ModelToWorld[1], local), dot(ModelToWorld[2], local));
    world = Center.xyz + (world - Center.xyz) * MeshMargin;

    VsOut output;
    float4 position = float4(world, 1.0f);
    float3 clip = float3(dot(position, ViewProjectionColumns[0]), dot(position, ViewProjectionColumns[1]), dot(position, ViewProjectionColumns[3]));
    output.Position = float4(clip.xy, Center.w * clip.z, clip.z);
    output.Ray = (world - Camera.xyz) * Camera.w;
    output.Clip = clip;
    return output;
}

struct PsIn
{
    float3 Ray   : TEXCOORD0;
    float3 Clip  : TEXCOORD1;
    float2 Pixel : VPOS;
};

float CloudAt(float u, float v, float mip)
{
    return tex2Dlod(Cloud, float4(u, v, 0.0f, mip)).a;
}

// How far along the ray the scene stands, in ball radii.
float SceneReach(PsIn input)
{
    float2 uv = input.Clip.xy / input.Clip.z * DepthMap.xy + DepthMap.zw;
    float stored = tex2Dlod(DepthTexture, float4(uv, 0.0f, 0.0f)).r;
    float depth = (Linearize.x - stored * Linearize.y) / (stored * Linearize.z - Linearize.w) * Params.x;
    return length(input.Ray) * depth / input.Clip.z;
}

float4 mainPS(PsIn input) : COLOR0
{
    float3 ray = normalize(input.Ray);
    float middle = -dot(Eye.xyz, ray);
    float3 nearest = Eye.xyz + ray * middle;
    float aside = dot(nearest, nearest);
    if (aside >= 1.0f)
    {
        return 0.0f;
    }

    float reach = (Params.y > 0.0f) ? SceneReach(input) : 1.0e6f;
    float halfChord = sqrt(1.0f - aside);

    // Outside this slab about the disc the ball holds only glow, so the steps stay inside it.
    float slab = max(2.6f * (DiscThickness + DiscFlare), BallSizeOuter * Core.y);
    float height = dot(Eye.xyz, AxisZ.xyz);
    float climb = dot(ray, AxisZ.xyz);
    climb = (climb < 0.0f) ? min(climb, -0.0001f) : max(climb, 0.0001f);
    float2 crossings = (float2(-slab, slab) - height) / climb;
    float enter = max(max(middle - halfChord, min(crossings.x, crossings.y)), 0.0f);
    float leave = min(middle + halfChord, max(crossings.x, crossings.y));

    float crossing = clamp(-height / climb, enter, leave);
    float jitter = frac(52.9829189f * frac(dot(input.Pixel, float2(0.06711056f, 0.00583715f))));
    float3 color = 0.0f;
    float alpha = 0.0f;
    float ballInner = BallSizeInner * Core.y;
    float ballOuter = BallSizeOuter * Core.y;

    [loop] for (int i = 0; i < Steps; i++)
    {
        float march = (i + jitter) * (2.0f / Steps) - 1.0f;
        float side = (march < 0.0f) ? crossing - enter : leave - crossing;

        // A ray that crosses the disc's plane outside the ball has one empty half.
        if (side <= 0.0f)
        {
            continue;
        }

        float along = crossing + side * march * (EvenSteps + (1.0f - EvenSteps) * march * march);
        float stride = side * (EvenSteps + 3.0f * (1.0f - EvenSteps) * march * march) * (2.0f / Steps);
        // A mip finer than the step would let the march skip texels and leave a pattern.
        float mip = max(Eye.w, log2(max(stride * CloudTexels, 1.0f)));

        // The step that meets the scene counts only for its part in front of it.
        stride = clamp(reach - along + jitter * stride, 0.0f, stride);
        if (stride <= 0.0f || alpha > 0.985f)
        {
            break;
        }

        float3 place = Eye.xyz + ray * along;
        float3 local = float3(dot(place, AxisX.xyz), dot(place, AxisY.xyz), dot(place, AxisZ.xyz));
        float spread = length(local.xy);
        float angle = atan2(local.y, local.x);
        float turns = angle / (2.0f * Pi);
        float wind = log(spread + 0.025f);

        float arm = 0.5f + 0.5f * cos(Core.z * angle + ArmWind * wind - AxisX.w);
        float cloud = lerp(CloudAt(turns * 3.0f + wind * FineStreakWind - AxisZ.w, spread * 1.32f + 0.3f, mip),
            CloudAt(turns * 2.0f + wind * StreakWind - AxisY.w, spread * 0.72f, mip), FirstLayerShare);
        float thickness = DiscThickness + DiscFlare * spread;
        float density = exp(-local.z * local.z / (thickness * thickness));
        density *= 1.0f - smoothstep(RimStart, 0.98f, spread + (1.0f - cloud) * RimErosion);
        density *= smoothstep(0.22f, 0.62f, cloud * (ArmFill + ArmContrast * arm)) * smoothstep(EyeStart, EyeEnd, spread / max(Core.y, 0.01f));
        float3 lit = lerp(Tint.rgb * WindShade, WindWhite, smoothstep(0.30f, 0.72f, cloud * (0.5f + 0.6f * arm)));
        lit *= RimLight + EyeLight * exp(-spread * EyeLightFall);
        float cover = (1.0f - exp(-density * DiscDensity * stride)) * (1.0f - alpha);
        color += lit * cover;
        alpha += cover;

        float skin = CloudAt(turns * 2.0f + local.z * 2.16f - Core.x, local.z * 1.92f, mip);
        float ball = 1.0f - smoothstep(ballInner, ballOuter, length(place) + (1.0f - skin) * BallRaggedness);
        cover = (1.0f - exp(-ball * BallDensity * stride)) * (1.0f - alpha);
        color += lerp(Tint.rgb * BallShade, BallWhite, smoothstep(0.34f, 0.64f, skin)) * cover;
        alpha += cover;
    }

    // From inside the ball the middle can lie behind the camera, where its glow must not show.
    nearest = Eye.xyz + ray * max(middle, 0.0f);
    aside = dot(nearest, nearest);

    // The glow fades to nothing at the ball's outline, and parts in front of the ball hide most of it.
    float glow = GlowWide * exp(-2.6f * aside) + GlowTight * exp(-5.0f * sqrt(aside));
    glow *= (1.0f - aside) * Core.w * lerp(GlowInFront, 1.0f, smoothstep(-0.5f, 0.33f, reach - middle));
    color = (color + Tint.rgb * glow) * Params.z;
    color /= 1.0f + max(color - 0.85f, 0.0f) * ColorKnee;
    return float4(color, alpha) * Tint.a;
}
