#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float brightness;
    float contrast;
    float saturation;
    float hue;
    float blur;
    float vignette;
    float grain;
} ubuf;

layout(binding = 1) uniform sampler2D source;

vec3 applySaturation(vec3 c, float s) {
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return mix(vec3(l), c, s);
}

void main() {
    vec4 c = texture(source, qt_TexCoord0);
    vec3 rgb = c.rgb;
    rgb = (rgb - 0.5) * max(ubuf.contrast, 0.0) + 0.5;
    rgb = rgb * max(ubuf.brightness, 0.0);
    rgb = applySaturation(rgb, max(ubuf.saturation, 0.0));
    if (ubuf.vignette > 0.0) {
        float d = distance(qt_TexCoord0, vec2(0.5));
        rgb *= smoothstep(0.9, 0.2, d * (1.0 + ubuf.vignette));
    }
    fragColor = vec4(clamp(rgb, 0.0, 1.0), c.a) * ubuf.qt_Opacity;
}
