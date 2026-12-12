#version 410 core

layout(location=0) in vec3 vPosition;
layout(location=1) in vec3 vNormal;
layout(location=2) in vec2 vTexCoords;

out vec3 fPosition;
out vec3 fNormal;
out vec2 fTexCoords;
layout(location=8) in vec4 instancePaint;   // drawn instanced: the instance's paint (cars, clothes)
flat out vec3 fInstancePaint;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
uniform vec4 clipPlane;

#include "common/wind.glsl"

void main()
{
	vec3 position = windSway(vPosition);
	vec3 normal = vNormal;
	if (flagWave > 0.0f) {
		vec3 n;
		position = flagCloth(vPosition, n);
		normal = vNormal.z < 0.0f ? -n : n;
	}
	fInstancePaint = instancePaint.rgb;
	if (instanced) {   // model is the identity then: the instance's matrix takes its place
		position = (instanceModel * vec4(position, 1.0f)).xyz;
		normal = mat3(instanceModel) * normal;
	}
	gl_Position = projection * view * model * vec4(position, 1.0f);
	fPosition = position;
	fNormal = normal;
	fTexCoords = vTexCoords;
	gl_ClipDistance[0] = dot(model * vec4(position, 1.0f), clipPlane);   // water reflection pass: what is under the water is cut off
}
