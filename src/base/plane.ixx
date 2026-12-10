module;

#include <cstdint>

export module math:plane;

import :vector;

export namespace math {

class Plane {
 public:
  constexpr Plane() = default;
  Plane(const Vector3& Point, const Vector3& n) {
    Normal = n;
    D = -glm::dot(Normal, Point);
    Normalize();
  }
  Plane(const Vector3& a, const Vector3& b, const Vector3& c) {
    Normal = glm::normalize(glm::cross(b - a, c - a));
    D = -glm::dot(Normal, a);
    Normalize();
  }

  [[nodiscard]] Vector3 Project(const Vector3& v) const {
    return v - Normal * (glm::dot(Normal, v) + D);  // optimized for a normalized plane
  }
  [[nodiscard]] float Distance(const Vector3& v) const {
    return glm::dot(Normal, v) + D;  // optimized for a normalized plane
  }
  [[nodiscard]] int32_t Side(const Vector3& v) const {
    const float f = Distance(v);
    if (f > 0) return 1;
    if (f < 0) return -1;
    return 0;
  }

  Vector3 Normal = {0, 0, 0};
  float D = 0;

 private:
  void Normalize() {
    const float l = glm::length(Normal);
    Normal /= l;
    D /= l;
  }
};

}  // namespace math
