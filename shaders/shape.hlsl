struct In {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
    float2 local : TEXCOORD1;
    float4 color : TEXCOORD2;
    float4 edge : TEXCOORD3;
    float4 shape : TEXCOORD4;
};

float4 main(In i) : SV_Target {
    float r = clamp(i.shape.z, 0, min(i.shape.x, i.shape.y));
    float2 q = abs(i.local) - i.shape.xy + r;
    float d = length(max(q, 0)) + min(max(q.x, q.y), 0) - r;

    // The distance derivative is measured in physical pixels.
    float aa = max(fwidth(d), 0.0001);
    float coverage = 1 - smoothstep(-aa * 0.5, aa * 0.5, d);
    float inside = i.shape.w > 0 ? 1 - smoothstep(-aa * 0.5, aa * 0.5, d + i.shape.w) : 1;
    float4 c = lerp(i.edge, i.color, inside);
    return float4(c.rgb, c.a * coverage);
}
