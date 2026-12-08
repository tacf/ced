Texture2D atlas : register(t0, space2);
SamplerState smp : register(s0, space2);

struct In {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
    float2 local : TEXCOORD1;
    float4 color : TEXCOORD2;
    float4 edge : TEXCOORD3;
    float4 shape : TEXCOORD4;
};

float4 main(In i) : SV_Target {
    return float4(i.color.rgb, i.color.a * atlas.Sample(smp, i.uv).a);
}
