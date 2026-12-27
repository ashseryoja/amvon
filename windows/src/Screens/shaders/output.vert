#version 440
layout(location = 0) in vec2 vertex;
layout(location = 1) in vec3 coordinate;   // place in the picture, and the depth of the perspective
layout(location = 0) out vec2 at;
layout(std140, binding = 0) uniform buf {
    mat4 matrix;
    vec4 gain;       // and the lift
    vec4 edge;       // left, right, power, 1: a key signal
    vec4 how;        // opacity, 1: colours change, 1: soft edges of a bent picture
};
out gl_PerVertex { vec4 gl_Position; };
void main()
{
    at = coordinate.xy;
    gl_Position = matrix * vec4(vertex, 0.0, 1.0) * coordinate.z;
}
