#version 450
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 color;
layout(location = 2) in vec2 uv;
layout(location = 3) in vec4 normalLit;
layout(location = 4) in vec4 weightsLow;
layout(location = 5) in vec4 weightsHigh;
layout(location = 6) in uvec4 bonesLow;
layout(location = 7) in uvec4 bonesHigh;
layout(push_constant) uniform Push {
	mat4 transform;
	vec2 fog;  // how much is seen is x minus y times the distance
	vec2 uvShift;
	uint body;
};
layout(std430, set = 1, binding = 0) readonly buffer Rows {
	vec4 rows[];
};
layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outUv;
layout(location = 2) out float outSeen;

// As convert::light: the hardware drops the fraction of every term.
vec3 light(vec3 normal) {
	ivec3 sum = ivec3(rows[body + 1u].xyz);
	float size = length(normal);
	for (uint n = 0u; n < 2u; ++n) {
		vec3 way = rows[body + 2u + 2u * n].xyz;
		float product = size * length(way);
		float facing = product > 0.0 ? max(dot(normal, way) / product, 0.0) : 0.0;
		sum += ivec3(rows[body + 3u + 2u * n].xyz * facing / 1024.0);
	}
	return vec3(min(sum, ivec3(255))) / 255.0;
}

void main() {
	vec3 moved = vec3(0.0), turned = vec3(0.0);
	for (uint i = 0u; i < 8u; ++i) {
		float weight = i < 4u ? weightsLow[i] : weightsHigh[i - 4u];
		if (weight != 0.0) {
			uint at = body + 6u + 3u * (i < 4u ? bonesLow[i] : bonesHigh[i - 4u]);
			vec4 x = rows[at], y = rows[at + 1u], z = rows[at + 2u];
			moved += weight * vec3(dot(x, vec4(position, 1.0)), dot(y, vec4(position, 1.0)), dot(z, vec4(position, 1.0)));
			turned += weight * vec3(dot(x.xyz, normalLit.xyz), dot(y.xyz, normalLit.xyz), dot(z.xyz, normalLit.xyz));
		}
	}
	gl_Position = transform * vec4(moved + rows[body].xyz, 1.0);
	outColor = normalLit.w != 0.0 ? vec4(light(turned), 1.0) : color;
	outUv = uv + uvShift;
	// For each vertex, as the PSP does it.
	outSeen = clamp(fog.x - fog.y * gl_Position.w, 0.0, 1.0);
}
