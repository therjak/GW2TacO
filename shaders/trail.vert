#version 450

layout(set = 0, binding = 32, std140) uniform ResData {
  mat4 camera;
  mat4 persp;
  vec4 charpos;
  vec4 data;
  vec4 color;
  vec2 nearFarFades;
  float fadeOutBubble;
  float width;
  float uvScale;
  float width2d;
};

layout(location = 0) in vec4 inPosition;
layout(location = 1) in vec2 inUV;
layout(location = 2) in vec4 inPos2;
layout(location = 3) in vec4 inColor;

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec4 outColor;
layout(location = 2) out vec4 outP;

void main() {
  vec4 pos = camera * ((inPosition - inPos2) * width + inPos2);
  outP = pos / pos.w;
  vec4 p2 = camera * inPos2;
  p2 /= p2.w;
  gl_Position = persp * ((pos - p2) * width2d + p2);
  gl_Position.y = -gl_Position.y;
  outUV = vec2(inUV.x, inUV.y * uvScale);
  outColor = inColor;
}
