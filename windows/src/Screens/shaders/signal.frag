#version 440
// Turns the picture of a screen into the form NDI takes without converting it itself: brightness for every pixel, colour for every second one, and the see-through part behind it, all in one piece of memory.
// Every point written here is four bytes of it. Always by BT.709: the documentation names other standards for small and very large pictures, but the library reads every size this way.
layout(location = 0) out vec4 bytes;
layout(std140, binding = 0) uniform buf {
    vec2 size;           // of the picture
    float straightens;   // colours get back the strength they had before they were darkened by their see-through part
    float flips;         // pictures lie upside down
};
layout(binding = 1) uniform sampler2D picture;
vec4 pick(float x, float y)
{
    vec4 p = texture(picture, (vec2(x, flips > 0.5 ? size.y - 1.0 - y : y) + 0.5) / size);
    if (straightens > 0.5 && p.a > 0.0) p.rgb = min(p.rgb / p.a, 1.0);
    return p;
}
float see(float column, float row)
{
    // Two rows of the picture lie in one row here.
    bool isSecond = column >= size.x;
    return pick(isSecond ? column - size.x : column, isSecond ? row + 1.0 : row).a;
}
void main()
{
    vec2 g = floor(gl_FragCoord.xy);
    if (g.y >= size.y) {
        float row = (g.y - size.y) * 2.0, at = g.x * 4.0;
        bytes = vec4(see(at, row), see(at + 1.0, row), see(at + 2.0, row), see(at + 3.0, row));
        return;
    }
    vec3 a = pick(g.x * 2.0, g.y).rgb, b = pick(g.x * 2.0 + 1.0, g.y).rgb;
    const vec3 k = vec3(0.2126, 0.7152, 0.0722);
    // Two pixels share the mean of their colours, which comes out sharpest at the receivers.
    vec3 c = (a + b) / 2.0;
    float cy = dot(c, k);
    float u = (c.b - cy) / (2.0 * (1.0 - k.z)), v = (c.r - cy) / (2.0 * (1.0 - k.x));
    bytes = vec4(128.0 + 224.0 * u, 16.0 + 219.0 * dot(a, k), 128.0 + 224.0 * v, 16.0 + 219.0 * dot(b, k)) / 255.0;
}
