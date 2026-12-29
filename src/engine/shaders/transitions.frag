#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float progress;
    float transitionType;
    float softness;
    float direction;
    float param1;
    float param2;
    float param3;
} ubuf;

layout(binding = 1) uniform sampler2D source;
layout(binding = 2) uniform sampler2D tex2;

void main() {
    vec4 a = texture(source, qt_TexCoord0);
    vec4 b = texture(tex2, qt_TexCoord0);
    float t = clamp(ubuf.progress, 0.0, 1.0);
    int kind = int(ubuf.transitionType + 0.5);

    float m = t;
    if (kind == 0) { // fade
        m = t;
    } else if (kind == 1) { // wipe left
        m = step(qt_TexCoord0.x, t);
    } else if (kind == 2) { // wipe right
        m = step(1.0 - qt_TexCoord0.x, t);
    } else if (kind == 3) { // circle
        float d = distance(qt_TexCoord0, vec2(0.5));
        m = step(d, t * 0.8);
    } else {
        m = t;
    }

    fragColor = mix(a, b, m) * ubuf.qt_Opacity;
}
