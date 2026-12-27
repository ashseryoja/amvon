#version 440
layout(location = 0) in vec2 corner;
out gl_PerVertex { vec4 gl_Position; };
void main() { gl_Position = vec4(corner, 0.0, 1.0); }
