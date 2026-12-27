#version 440
layout(location = 0) in vec2 at;
layout(location = 1) in vec2 place;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform buf {
    mat4 matrix;
    vec4 ramps[4];
    float opacity;
};
layout(binding = 1) uniform sampler2D picture;
void main()
{
    float seen = opacity;
    for (int i = 0; i < 4; ++i) seen *= clamp(dot(ramps[i].xy, place) + ramps[i].z, 0.0, 1.0);
    color = texture(picture, at) * seen;
}
