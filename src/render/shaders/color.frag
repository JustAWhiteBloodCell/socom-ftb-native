#version 450
layout(location = 0) in vec4 color;
layout(location = 1) in vec2 uv;
layout(location = 2) in float seen;
layout(set = 0, binding = 0) uniform sampler2D image;
layout(push_constant) uniform Push {
	layout(offset = 96) vec3 fogColor;
};
layout(constant_id = 0) const float kLeastAlpha = 0;
layout(constant_id = 1) const bool kSixteenBit = false;
layout(location = 0) out vec4 outColor;
void main() {
	outColor = color * texture(image, uv);
	if (kLeastAlpha > 0.0 && outColor.a < kLeastAlpha) {
		discard;
	}
	outColor.rgb = mix(fogColor, outColor.rgb, seen);
	// The PSP's dither, by where the pixel is, then 5, 6 and 5 bits; docs/re/ui-drawing.md.
	if (kSixteenBit) {
		const float kDither[16] = float[16](-4.0, 0.0, -3.0, 1.0, 2.0, -2.0, 3.0, -1.0, -3.0, 1.0, -4.0, 0.0, 3.0, -1.0, 2.0, -2.0);
		const ivec2 at = ivec2(gl_FragCoord.xy) & 3;
		const vec3 steps = vec3(8.0, 4.0, 8.0);
		const vec3 shade = clamp(floor(outColor.rgb * 255.0 + 0.5) + kDither[at.y * 4 + at.x], 0.0, 255.0);
		// Back to 8 bits as the PSP shows them: the top bits again below.
	const vec3 kept = floor(shade / steps);
	outColor.rgb = (kept * steps + floor(kept / vec3(4.0, 16.0, 4.0))) / 255.0;
	}
}
