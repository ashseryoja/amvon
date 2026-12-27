#version 440
layout(location = 0) in vec2 at;
layout(location = 1) in vec2 place;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform buf {
    mat4 matrix;
    vec4 card;
    float opacity;
};
layout(binding = 1) uniform sampler2D picture;
void main()
{
    // Distance to the edge of a card with round corners, below zero inside.
    vec2 q = abs(place - card.xy * 0.5) - card.xy * 0.5 + card.z;
    float d = length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - card.z;
    color = texture(picture, at) * (clamp(0.5 - d * card.w, 0.0, 1.0) * opacity);
}
