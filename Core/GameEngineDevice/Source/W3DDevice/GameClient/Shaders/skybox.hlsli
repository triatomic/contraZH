// The skybox's five faces, bound by WaterRenderObjClass::bindSkyboxFaces.

sampler2D SkyNorth : register(s8);
sampler2D SkyEast  : register(s9);
sampler2D SkySouth : register(s10);
sampler2D SkyWest  : register(s11);
sampler2D SkyTop   : register(s12);

// A shader that defines SKY_BLUR before the include reads the sky averaged over that share of a face.
// The average comes from the faces' mipmaps, so its samplers need a mip filter.
#ifdef SKY_BLUR
#define SkyFace(face, uv) tex2Dgrad(face, uv, float2(SKY_BLUR, 0.0f), float2(0.0f, SKY_BLUR)).rgb
#else
#define SkyFace(face, uv) tex2D(face, uv).rgb
#endif

// The skybox is a box around the camera with five faces, no bottom, laid out as new_skybox.w3d
// maps them.
float3 SkyboxColor(float3 dir)
{
    dir.z = max(dir.z, 0.02f);
    float3 a = abs(dir);
    float2 pX = dir.yz / a.x;
    float2 pY = dir.xz / a.y;
    float2 pZ = dir.xy / a.z;

#ifdef SKY_BLUR
    // Blurred faces no longer match along their joins, so they blend there over a strip as wide as the blur.
    // Away from the joins one face has the whole share, and only that one is read.
    float3 share = saturate(1.0f + (a / max(a.x, max(a.y, a.z)) - 1.0f) / max(2.0f * SKY_BLUR, 0.001f));
    float3 sum = 0.0f;
    [branch] if (share.x > 0.0f)
    {
        [branch] if (dir.x < 0.0f)
        {
            sum += share.x * SkyFace(SkyNorth, float2(1.0f - pX.x, 1.0f - pX.y) * 0.5f);
        }
        else
        {
            sum += share.x * SkyFace(SkySouth, float2(1.0f + pX.x, 1.0f - pX.y) * 0.5f);
        }
    }
    [branch] if (share.y > 0.0f)
    {
        [branch] if (dir.y < 0.0f)
        {
            sum += share.y * SkyFace(SkyEast, float2(1.0f + pY.x, 1.0f - pY.y) * 0.5f);
        }
        else
        {
            sum += share.y * SkyFace(SkyWest, float2(1.0f - pY.x, 1.0f - pY.y) * 0.5f);
        }
    }
    [branch] if (share.z > 0.0f)
    {
        sum += share.z * SkyFace(SkyTop, float2(1.0f - pZ.x, 1.0f + pZ.y) * 0.5f);
    }
    return sum / dot(share, 1.0f);
#else
    float3 north = SkyFace(SkyNorth, float2(1.0f - pX.x, 1.0f - pX.y) * 0.5f);
    float3 south = SkyFace(SkySouth, float2(1.0f + pX.x, 1.0f - pX.y) * 0.5f);
    float3 east  = SkyFace(SkyEast,  float2(1.0f + pY.x, 1.0f - pY.y) * 0.5f);
    float3 west  = SkyFace(SkyWest,  float2(1.0f - pY.x, 1.0f - pY.y) * 0.5f);
    float3 top   = SkyFace(SkyTop,   float2(1.0f - pZ.x, 1.0f + pZ.y) * 0.5f);

    float3 side =(a.x >= a.y) ? ((dir.x < 0.0f) ? north : south) : ((dir.y < 0.0f) ? east : west);
    return (a.z >= max(a.x, a.y)) ? top : side;
#endif
}
