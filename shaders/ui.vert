#version 450

layout(push_constant) uniform ResData {
  vec4 resolution;
} resdata;

layout(location = 0) in vec4 inPosition;
layout(location = 1) in vec2 inUV;
layout(location = 2) in vec4 inColor;

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec4 outColor;

void main() {
  gl_Position = vec4(
      inPosition.x / resdata.resolution.x * 2.0 - 1.0,
      inPosition.y / resdata.resolution.y * 2.0 - 1.0,
      0.0,
      1.0);
  outUV = inUV;
  outColor = inColor;
}
