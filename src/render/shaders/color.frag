#version 450
layout(location = 0) in vec4 color;
layout(location = 1) in vec2 uv;
layout(location = 2) in float seen;
layout(set = 0, binding = 0) uniform sampler2D image;
layout(push_constant) uniform Push {
	layout(offset = 96) vec3 fogColor;
};
layout(constant_id = 0) const bool kDiscardClear = false;
layout(location = 0) out vec4 outColor;
void main() {
	outColor = color * texture(image, uv);
	// The colors are 8 bits wide: this is the smallest alpha that is not 0.
	if (kDiscardClear && outColor.a < 0.5 / 255.0) {
		discard;
	}
	outColor.rgb = mix(fogColor, outColor.rgb, seen);
}
