#version 440
layout(location = 0) in vec2 at;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform buf {
    mat4 matrix;
    vec4 gain;
    vec4 edge;
    vec4 how;
};
layout(binding = 1) uniform sampler2D picture;
vec3 light(vec3 v) { return mix(v / 12.92, pow((v + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), v)); }
vec3 seen(vec3 l) { return mix(l * 12.92, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), l)); }
void main()
{
    vec4 c = texture(picture, at);
    if (edge.w > 0.5) c = vec4(vec3(c.a), 1.0);
    else if (how.y > 0.5) c.rgb = seen(clamp(pow(light(clamp(c.rgb, 0.0, 1.0)), vec3(edge.z)) * gain.rgb + gain.w, 0.0, 1.0));
    // Light adds up, pixel values do not: a projector's light grows with the value to the power of 2.2.
    float ramp = 1.0;
    if (edge.x > 0.0) ramp *= clamp(at.x / edge.x, 0.0, 1.0);
    if (edge.y > 0.0) ramp *= clamp((1.0 - at.x) / edge.y, 0.0, 1.0);
    if (ramp < 1.0) c.rgb *= pow(ramp, 1.0 / 2.2);
    float inside = 1.0;
    if (how.z > 0.5) { vec2 d = min(at, 1.0 - at) / max(fwidth(at), vec2(1e-6)); inside = clamp(min(d.x, d.y), 0.0, 1.0); }
    color = c * (inside * how.x);
}
