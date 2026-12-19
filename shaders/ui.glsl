// Rounded rectangle or segment SDF drawn as a six-vertex procedural quad in logical pixels.
@vs vs
layout(binding = 0) uniform vs_params {
    vec4 rect;
    vec4 viewport;
    vec4 fill;
    vec4 stroke;
    vec4 style;
    vec4 seg;
};

out vec2 local;
out vec4 color;
out vec4 edge;
out vec4 shape;
out vec4 segment;
out float mode;

void main() {
    int id = gl_VertexIndex;
    vec2 uv = vec2((id == 1 || id == 2 || id == 4) ? 1.0 : 0.0, (id == 2 || id == 4 || id == 5) ? 1.0 : 0.0);
    vec2 p = uv * rect.zw;
    vec2 s = rect.xy + p;
    gl_Position = vec4(s.x / viewport.x * 2.0 - 1.0, 1.0 - s.y / viewport.y * 2.0, 0.0, 1.0);
    local = p - rect.zw * 0.5;
    color = fill;
    edge = stroke;
    shape = vec4(rect.zw * 0.5 - style.z, style.xy);
    segment = seg;
    mode = style.w;
}
@end

@fs fs
in vec2 local;
in vec4 color;
in vec4 edge;
in vec4 shape;
in vec4 segment;
in float mode;

out vec4 frag_color;

void main() {
    float d;
    if (mode > 0.5) {
        // Segment with round caps, shape.z holds the half width
        vec2 pa = local - segment.xy;
        vec2 ba = segment.zw - segment.xy;
        float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
        d = length(pa - ba * h) - shape.z;
    } else {
        float r = clamp(shape.z, 0.0, min(shape.x, shape.y));
        vec2 q = abs(local) - shape.xy + r;
        d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
    }

    // The distance derivative is measured in physical pixels.
    float aa = max(fwidth(d), 0.0001);
    float coverage = 1.0 - smoothstep(-aa * 0.5, aa * 0.5, d);
    float inside = shape.w > 0.0 ? 1.0 - smoothstep(-aa * 0.5, aa * 0.5, d + shape.w) : 1.0;
    vec4 c = mix(edge, color, inside);
    frag_color = vec4(c.rgb, c.a * coverage);
}
@end

@program shape vs fs
