#version 440
// Colours in linear light, measured against what the Mac app shows.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float brightness, contrast, saturation, hue, monochrome, sepia, tintAmount, vignette;
    vec4 tint;
    vec2 shape;
};
layout(binding = 1) uniform sampler2D source;

vec3 toLinear(vec3 c) { return mix(c / 12.92, pow((max(c, vec3(0.0)) + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
vec3 toScreen(vec3 c) { c = clamp(c, 0.0, 1.0); return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c)); }
float light(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
// One colour in all shades: dark parts take the colour, bright ones go to white.
vec3 shades(float l, vec3 c) { return l < 0.5 ? 2.0 * l * c : 1.0 - 2.0 * (1.0 - l) * (1.0 - c); }

void main()
{
    vec4 p = texture(source, qt_TexCoord0);
    vec3 c = p.a > 0.0 ? toLinear(p.rgb / p.a) : vec3(0.0);
    if (contrast != 1.0 || brightness != 0.0 || saturation != 1.0) {
        c = mix(vec3(light(c)), c, saturation);
        c = (c - 0.5) * contrast + 0.5 + brightness;
    }
    if (hue != 0.0) {
        float a = cos(hue), b = sin(hue);
        c = vec3(dot(c, vec3(0.213 + a * 0.787 - b * 0.213, 0.715 - a * 0.715 - b * 0.715, 0.072 - a * 0.072 + b * 0.928)),
                 dot(c, vec3(0.213 - a * 0.213 + b * 0.143, 0.715 + a * 0.285 + b * 0.140, 0.072 - a * 0.072 - b * 0.283)),
                 dot(c, vec3(0.213 - a * 0.213 - b * 0.787, 0.715 - a * 0.715 + b * 0.715, 0.072 + a * 0.928 + b * 0.072)));
    }
    if (monochrome > 0.0) c = mix(c, shades(clamp(light(c), 0.0, 1.0), vec3(1.0)), monochrome);
    if (sepia > 0.0) { float l = clamp(light(c), 0.0, 1.0); c = mix(c, vec3(pow(l, 0.78), pow(l, 1.1), l * l), sepia); }
    if (tintAmount > 0.0) c = mix(c, shades(clamp(light(c), 0.0, 1.0), toLinear(tint.rgb)), tintAmount);
    if (vignette > 0.0) { vec2 d = (qt_TexCoord0 - 0.5) * shape; float x = dot(d, d) * vignette; c *= exp(-x * (1.1 + 0.42 * x)); }
    fragColor = vec4(toScreen(c) * p.a, p.a) * qt_Opacity;
}
