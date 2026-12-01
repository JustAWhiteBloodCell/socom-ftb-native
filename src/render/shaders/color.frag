#version 450
layout(location = 0) in vec4 color;
layout(location = 1) in vec2 uv;
layout(location = 2) in float seen;
layout(set = 0, binding = 0) uniform sampler2D image;
layout(push_constant) uniform Push {
	layout(offset = 96) vec3 fogColor;
};
layout(constant_id = 0) const float kLeastAlpha = 0;
layout(location = 0) out vec4 outColor;
void main() {
	outColor = color * texture(image, uv);
	if (kLeastAlpha > 0.0 && outColor.a < kLeastAlpha) {
		discard;
	}
	outColor.rgb = mix(fogColor, outColor.rgb, seen);
}
