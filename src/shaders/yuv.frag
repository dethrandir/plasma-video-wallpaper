#version 440

layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    int isFullRange;
    int isBt709;
};

layout(binding = 1) uniform sampler2D texY;
layout(binding = 2) uniform sampler2D texUV;

void main() {
    float y = texture(texY, vTexCoord).r;
    vec2 uv = texture(texUV, vTexCoord).rg - vec2(0.5);

    if (isFullRange == 0) {
        y = (y - 16.0 / 255.0) * (255.0 / 219.0);
        uv = uv * (255.0 / 224.0);
    }

    vec3 rgb;
    if (isBt709 != 0) {
        rgb = vec3(
            y + 1.5748 * uv.y,
            y - 0.187324 * uv.x - 0.468124 * uv.y,
            y + 1.8556 * uv.x
        );
    } else {
        rgb = vec3(
            y + 1.402 * uv.y,
            y - 0.344136 * uv.x - 0.714136 * uv.y,
            y + 1.772 * uv.x
        );
    }

    fragColor = vec4(clamp(rgb, 0.0, 1.0), 1.0) * qt_Opacity;
}
