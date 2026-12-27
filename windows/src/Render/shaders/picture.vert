#version 440
layout(location = 0) in vec4 vertex;
layout(location = 1) in vec2 coordinate;
layout(location = 0) out vec2 at;
layout(location = 1) out vec2 place;
layout(std140, binding = 0) uniform buf {
    mat4 matrix;
    vec4 ramps[4];   // how much is seen: dot(ramp.xy, place) + ramp.z, cut to 0…1
    float opacity;
};
out gl_PerVertex { vec4 gl_Position; };
void main()
{
    at = coordinate;
    place = vertex.xy;
    gl_Position = matrix * vertex;
}
