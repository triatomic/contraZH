// Draws 2D interface images with Catmull-Rom filtering, which keeps scaled art sharper than bilinear.
// Nine bilinear taps stand in for the sixteen texel reads of the bicubic kernel. Every tap clamps to
// the image's own rect in its texture, so atlas neighbours and the far edge of a wrapped texture
// never bleed in. GRAY=1 draws the grey of a disabled button, as the fixed-function path does.
//
// The vertices are Render2DClass's, already in clip space. The image's rect rides in the normal and
// the second uv, which the fixed-function path leaves unused.

#ifndef GRAY
#define GRAY 0
#endif

float4 TextureSize : register(c0);   // xy = texels across and down; zw = their inverses, in both shaders

sampler2D Image : register(s0);

struct VertexInput
{
    float3 position : POSITION;
    float3 rectHigh : NORMAL;      // xy = bottom right of the image in uv
    float4 color    : COLOR0;
    float2 uv       : TEXCOORD0;
    float2 rectLow  : TEXCOORD1;   // top left of the image in uv
};

struct VertexOutput
{
    float4 position : POSITION;
    float4 color    : COLOR0;
    float2 uv       : TEXCOORD0;
    float4 rect     : TEXCOORD1;   // xy = lowest uv a tap may take; zw = highest
};

VertexOutput mainVS(VertexInput input)
{
    VertexOutput output;
    output.position = float4(input.position, 1.0f);
    output.color = input.color;
    output.uv = input.uv;

    // Taps stay half a texel inside the rect, so no bilinear read reaches past its edge texels.
    float2 low = input.rectLow + 0.5f * TextureSize.zw;
    float2 high = max(input.rectHigh.xy - 0.5f * TextureSize.zw, low);
    output.rect = float4(low, high);
    return output;
}

float4 Row(float y, float2 x0, float2 x12, float2 x3, float3 weights)
{
    return tex2D(Image, float2(x0.x, y)) * weights.x + tex2D(Image, float2(x12.x, y)) * weights.y + tex2D(Image, float2(x3.x, y)) * weights.z;
}

float4 mainPS(float4 color : COLOR0, float2 uv : TEXCOORD0, float4 rect : TEXCOORD1) : COLOR
{
    // The texel centre at or before the sample, and how far past it the sample lies.
    float2 position = uv * TextureSize.xy;
    float2 centre = floor(position - 0.5f) + 0.5f;
    float2 f = position - centre;

    // The four weights add up to one, so the middle pair's share needs only the outer two.
    float2 w0 = f * (-0.5f + f * (1.0f - 0.5f * f));
    float2 w2 = f * (0.5f + f * (2.0f - 1.5f * f));
    float2 w3 = f * f * (-0.5f + 0.5f * f);
    float2 w12 = 1.0f - w0 - w3;

    // The middle two texels share one bilinear tap placed by their weights.
    float2 at0 = clamp((centre - 1.0f) * TextureSize.zw, rect.xy, rect.zw);
    float2 at12 = clamp((centre + w2 / w12) * TextureSize.zw, rect.xy, rect.zw);
    float2 at3 = clamp((centre + 2.0f) * TextureSize.zw, rect.xy, rect.zw);

    float3 across = float3(w0.x, w12.x, w3.x);
    float4 texel = Row(at0.y, at0, at12, at3, across) * w0.y +
                   Row(at12.y, at0, at12, at3, across) * w12.y +
                   Row(at3.y, at0, at12, at3, across) * w3.y;
    texel = saturate(texel);

#if GRAY
    // The weights the fixed-function grey reaches through its texture factor and dot product.
    float grey = dot(texel.rgb, float3(0.295f, 0.586f, 0.114f));
    return float4(grey, grey, grey, 1.0f);
#else
    return texel * color;
#endif
}
