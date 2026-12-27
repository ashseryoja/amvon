#version 440
// Turns a picture into the form encoders take: brightness for every pixel, then colour for every four of them, in the range of video: by BT.709, small pictures by BT.601. Every point written here is four bytes of it.
layout(location = 0) out vec4 bytes;
layout(std140, binding = 0) uniform buf {
    vec2 size;   // of the picture
    float flips; // pictures lie upside down
    float isSmall;
};
layout(binding = 1) uniform sampler2D picture;
vec3 weights() { return isSmall > 0.5 ? vec3(0.299, 0.587, 0.114) : vec3(0.2126, 0.7152, 0.0722); }
vec3 pick(float x, float y)
{
    x = min(x, size.x - 1.0); y = min(y, size.y - 1.0);
    return texture(picture, (vec2(x, flips > 0.5 ? size.y - 1.0 - y : y) + 0.5) / size).rgb;
}
float bright(float x, float y) { return (16.0 + 219.0 * dot(weights(), pick(x, y))) / 255.0; }
vec2 tint(float x, float y)
{
    vec3 c = (pick(x, y) + pick(x + 1.0, y) + pick(x, y + 1.0) + pick(x + 1.0, y + 1.0)) / 4.0;
    vec3 k = weights();
    float l = dot(k, c);
    return (128.0 + 224.0 * vec2((c.b - l) / (2.0 - 2.0 * k.b), (c.r - l) / (2.0 - 2.0 * k.r))) / 255.0;
}
void main()
{
    vec2 g = floor(gl_FragCoord.xy);
    float x = g.x * 4.0;
    if (g.y < size.y) bytes = vec4(bright(x, g.y), bright(x + 1.0, g.y), bright(x + 2.0, g.y), bright(x + 3.0, g.y));
    else { float y = (g.y - size.y) * 2.0; bytes = vec4(tint(x, y), tint(x + 2.0, y)); }
}
