#version 450

layout(set = 0, binding = 0) uniform sampler2D GuiTexture;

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

layout(location = 0) in vec2 inUV;
layout(location = 1) in vec4 inColor;
layout(location = 2) in vec4 inP;

layout(location = 0) out vec4 outColor;

float rayspheredepth(vec3 o, vec3 d) {
  if (fadeOutBubble == 0.0) return 1.0;
  vec4 c = camera * (charpos + vec4(0.0, 1.0, 0.0, 0.0));
  c /= c.w;
  float r = 2.0;
  vec3 oc = o - c.xyz;
  float discriminant = dot(oc, d) * dot(oc, d) - (dot(oc, oc) - r * r);
  if (discriminant < 0.0) return 1.0;
  float t1 = -dot(d, oc) - sqrt(discriminant);
  float t2 = -dot(d, oc) + sqrt(discriminant);
  return clamp(1.0 - abs(t2 - t1) / r / 2.0, 0.0, 1.0);
}

void main() {
  float farFade = clamp(
      1.0 - (inP.z - nearFarFades.x) / (nearFarFades.y - nearFarFades.x),
      0.0, 1.0);
  float a = rayspheredepth(vec3(0.0), normalize(inP.xyz));
  a *= farFade;
  outColor = inColor * texture(GuiTexture, inUV + vec2(0.0, data.x)) * color *
             vec4(1.0, 1.0, 1.0, a);
}
