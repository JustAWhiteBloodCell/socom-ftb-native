#version 450
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 color;
layout(location = 2) in vec2 uv;
layout(push_constant) uniform Push { mat4 transform; };
layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outUv;
void main() {
	gl_Position = transform * vec4(position, 1.0);
	outColor = color;
	outUv = uv;
}
