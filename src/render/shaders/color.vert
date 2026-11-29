#version 450
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 color;
layout(location = 2) in vec2 uv;
layout(push_constant) uniform Push {
	mat4 transform;
	vec2 fog;  // how much is seen is x minus y times the distance
	vec2 uvShift;
};
layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outUv;
layout(location = 2) out float outSeen;
void main() {
	gl_Position = transform * vec4(position, 1.0);
	outColor = color;
	outUv = uv + uvShift;
	// For each vertex, as the PSP does it.
	outSeen = clamp(fog.x - fog.y * gl_Position.w, 0.0, 1.0);
}
