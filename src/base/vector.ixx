module;

#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

export module math:vector;

export namespace glm {
using ::glm::cross;
using ::glm::dot;
using ::glm::ivec2;
using ::glm::length;
using ::glm::make_vec2;
using ::glm::make_vec3;
using ::glm::make_vec4;
using ::glm::mix;
using ::glm::normalize;
using ::glm::vec2;
using ::glm::vec3;
using ::glm::vec4;
using ::glm::operator+;
using ::glm::operator-;
using ::glm::operator*;
using ::glm::operator/;
using ::glm::operator==;
using ::glm::operator!=;
}  // namespace glm

export namespace math {

using Vector2 = glm::vec2;
using Vector2I = glm::ivec2;
using Point = glm::ivec2;
using Size = glm::ivec2;
using Vector3 = glm::vec3;
using Vector4 = glm::vec4;

inline Vector2 Rotate2D(const Vector2& v, const Vector2& center,
                        float rotation) {
  const Vector2 n = v - center;
  const float c = std::cos(rotation);
  const float s = std::sin(rotation);
  return Vector2(n.x * c - n.y * s, n.y * c + n.x * s) + center;
}

}  // namespace math
