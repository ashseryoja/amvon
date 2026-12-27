#version 440
// Rounds the corners of a running picture.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float corner;
    vec2 size;
};
layout(binding = 1) uniform sampler2D source;
void main()
{
    vec2 from = abs(qt_TexCoord0 * size - size * 0.5) - size * 0.5 + corner;
    float away = length(max(from, 0.0)) + min(max(from.x, from.y), 0.0) - corner;
    color = texture(source, qt_TexCoord0) * clamp(0.5 - away / max(fwidth(away), 0.0001), 0.0, 1.0) * qt_Opacity;
}
