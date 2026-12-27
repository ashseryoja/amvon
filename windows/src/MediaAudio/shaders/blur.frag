#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float sigma;
    vec2 way;
};
layout(binding = 1) uniform sampler2D source;

void main()
{
    vec4 sum = vec4(0.0);
    float all = 0.0;
    for (int i = -12; i <= 12; ++i) {
        float w = exp(-float(i * i) / (2.0 * sigma * sigma));
        vec4 c = texture(source, clamp(qt_TexCoord0 + way * float(i), vec2(0.0), vec2(1.0)));
        // Light adds up in linear terms; a square is near enough here.
        sum += vec4(c.rgb * c.rgb, c.a) * w;
        all += w;
    }
    sum /= all;
    fragColor = vec4(sqrt(sum.rgb), sum.a) * qt_Opacity;
}
