// A six-vertex procedural quad in logical pixels.
cbuffer Draw : register(b0, space1) {
    float4 rect;
    float4 viewport;
    float4 fill;
    float4 stroke;
    float4 style;
};

struct Out {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
    float2 local : TEXCOORD1;
    float4 color : TEXCOORD2;
    float4 edge : TEXCOORD3;
    float4 shape : TEXCOORD4;
};

Out main(uint id : SV_VertexID) {
    float2 uv = float2((id == 1 || id == 2 || id == 4) ? 1 : 0, (id == 2 || id == 4 || id == 5) ? 1 : 0);
    float2 p = uv * rect.zw;
    float2 s = rect.xy + p;

    Out o;
    o.pos = float4(s.x / viewport.x * 2 - 1, 1 - s.y / viewport.y * 2, 0, 1);
    o.uv = uv;
    o.local = p - rect.zw * 0.5;
    o.color = fill;
    o.edge = stroke;
    o.shape = float4(rect.zw * 0.5 - style.z, style.xy);
    return o;
}
