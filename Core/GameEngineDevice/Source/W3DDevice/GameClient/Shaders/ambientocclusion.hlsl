// Screen-space ambient occlusion from the INTZ depth; BLUR smooths it along one axis without crossing depth edges and tints it.

sampler2D SceneDepth : register(s0);

#if BLUR

sampler2D Occlusion : register(s1);

float4 Linearize : register(c0);   // projection terms that turn stored depth back into camera z
float4 Step      : register(c1);   // xy = one texel along the blur axis, z = how sharply depth edges stop it

static const float3 ShadeTint = float3(0.86f, 0.94f, 1.0f);   // how much of the shade each colour takes; less red than blue is warm. Blue stays 1

static const int BLUR_TAPS = 4;
static const float BlurWeight[BLUR_TAPS + 1] = { 1.0f, 0.92f, 0.72f, 0.46f, 0.24f };

float SceneZ(float2 uv)
{
    float stored = tex2D(SceneDepth, uv).r;
    return abs((Linearize.x - stored * Linearize.y) / (stored * Linearize.z - Linearize.w));
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float centerZ = SceneZ(uv);
    float edge = Step.z / centerZ;

    // The surface's own depth step per texel, so tilted ground blurs like flat ground.
    float before = centerZ - SceneZ(uv - Step.xy);
    float after = SceneZ(uv + Step.xy) - centerZ;
    float slope = (abs(before) < abs(after)) ? before : after;

    // Blue carries the untinted occlusion from pass to pass.
    float sum = tex2D(Occlusion, uv).b;
    float weights = 1.0f;
    for (int i = 1; i <= BLUR_TAPS; i++)
    {
        for (int side = -1; side <= 1; side += 2)
        {
            float2 tapUV = uv + Step.xy * (i * side);
            float weight = BlurWeight[i] * saturate(1.0f - abs(SceneZ(tapUV) - centerZ - slope * (i * side)) * edge);
            sum += tex2D(Occlusion, tapUV).b * weight;
            weights += weight;
        }
    }

    float shade = 1.0f - sum / weights;
    return float4(1.0f - shade * ShadeTint, 1.0f);
}

#else

float4 ToView0   : register(c0);   // texel uv and stored depth to homogeneous camera space, one row each
float4 ToView1   : register(c1);
float4 ToView2   : register(c2);
float4 ToView3   : register(c3);
float4 Radius    : register(c4);   // xy = radius in uv at clip w 1, z and w = clip w from camera z
float4 Params    : register(c5);   // x = 1 / radius squared, y = bias, z = strength over sample count, w = largest uv radius
float4 Target    : register(c6);   // xy = target size in pixels
float4 Spiral[6] : register(c7);   // twelve disc offsets, two per register

static const float MaxShade = 0.35f;   // the darkest the shade gets [percent]
static const float LeafRelief = 0.75f;   // how much of the shade ragged surfaces such as leaves lose [percent]
static const float NoiseHeight = 0.03f;   // height above the surface, in world units, that never shades
static const float NoiseGrowth = 0.0000002f;   // how fast that height grows with the square of the distance, as depth gets coarser

float3 ViewPosition(float2 uv)
{
    float stored = tex2D(SceneDepth, uv).r;
    float4 position = uv.x * ToView0 + uv.y * ToView1 + stored * ToView2 + ToView3;
    return position.xyz / position.w;
}

float3 Nearer(float3 a, float3 b)
{
    return (abs(a.z) < abs(b.z)) ? a : b;
}

float Occluded(float2 uv, float3 center, float3 normal, float noise)
{
    float3 v = ViewPosition(saturate(uv)) - center;
    float vv = dot(v, v);
    float facing = (dot(v, normal) - noise) * rsqrt(vv + 0.01f);
    float falloff = saturate(1.0f - vv * Params.x);
    return max(facing - Params.y, 0.0f) * falloff * falloff;
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float stored = tex2D(SceneDepth, uv).r;
    float4 homogeneous = uv.x * ToView0 + uv.y * ToView1 + stored * ToView2 + ToView3;
    float3 center = homogeneous.xyz / homogeneous.w;

    // Each axis takes the neighbour closer in depth, which keeps the normal on this side of an edge.
    float2 texel = 2.0f / Target.xy;
    float3 right = ViewPosition(uv + float2(texel.x, 0.0f)) - center;
    float3 left = center - ViewPosition(uv - float2(texel.x, 0.0f));
    float3 below = ViewPosition(uv + float2(0.0f, texel.y)) - center;
    float3 above = center - ViewPosition(uv - float2(0.0f, texel.y));

    // A neighbour past the picture's edge only repeats the edge's depth, so the one inside stands in for it.
    right = (uv.x + texel.x < 1.0f) ? right : left;
    left = (uv.x > texel.x) ? left : right;
    below = (uv.y + texel.y < 1.0f) ? below : above;
    above = (uv.y > texel.y) ? above : below;

    float3 normal = normalize(cross(Nearer(below, above), Nearer(right, left)));

    // The camera sits at the origin, so a normal facing it points against the pixel's position.
    normal = (dot(normal, center) > 0.0f) ? -normal : normal;

    // Leaves break the depth along both axes at once, a solid edge only along one.
    float ragged = saturate(min(abs(right.z - left.z), abs(below.z - above.z)) * 0.5f - 0.5f);

    float noise = NoiseHeight + center.z * center.z * NoiseGrowth;
    float clipW = center.z * Radius.z + Radius.w;
    float2 radius = Radius.xy / clipW;
    radius *= min(1.0f, Params.w / max(radius.x, radius.y));

    // Interleaved gradient noise turns the disc per pixel; the blur averages the pattern away.
    float2 pixel = floor(uv * Target.xy);
    float angle = 6.2831853f * frac(52.9829189f * frac(dot(pixel, float2(0.06711056f, 0.00583715f))));
    float2 turn;
    sincos(angle, turn.y, turn.x);

    float sum = 0.0f;
    for (int i = 0; i < 6; i++)
    {
        float4 pair = Spiral[i];
        float2 a = float2(pair.x * turn.x - pair.y * turn.y, pair.x * turn.y + pair.y * turn.x);
        float2 b = float2(pair.z * turn.x - pair.w * turn.y, pair.z * turn.y + pair.w * turn.x);
        sum += Occluded(uv + a * radius, center, normal, noise);
        sum += Occluded(uv + b * radius, center, normal, noise);
    }

    // The shade levels off below MaxShade. Cleared depth is empty space, which nothing occludes.
    float shade = MaxShade * (1.0f - exp(-sum * Params.z / max(MaxShade, 0.01f))) * (1.0f - LeafRelief * ragged);
    float ao = (stored < 1.0f) ? 1.0f - shade : 1.0f;
    return float4(ao, ao, ao, 1.0f);
}

#endif
