#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstring>

import math;

// Helper to compare Vector elements
#define EXPECT_VEC2_EQ(v, ex, ey) \
  EXPECT_FLOAT_EQ((v).x, (ex));   \
  EXPECT_FLOAT_EQ((v).y, (ey));

#define EXPECT_VEC2I_EQ(v, ex, ey) \
  EXPECT_EQ((v).x, (ex));          \
  EXPECT_EQ((v).y, (ey));

#define EXPECT_VEC3_EQ(v, ex, ey, ez) \
  EXPECT_FLOAT_EQ((v).x, (ex));       \
  EXPECT_FLOAT_EQ((v).y, (ey));       \
  EXPECT_FLOAT_EQ((v).z, (ez));

#define EXPECT_VEC4_EQ(v, ex, ey, ez, ew) \
  EXPECT_FLOAT_EQ((v).x, (ex));           \
  EXPECT_FLOAT_EQ((v).y, (ey));           \
  EXPECT_FLOAT_EQ((v).z, (ez));           \
  EXPECT_FLOAT_EQ((v).w, (ew));

#define EXPECT_VEC3_NEAR(v, ex, ey, ez, eps) \
  EXPECT_NEAR((v).x, (ex), (eps));           \
  EXPECT_NEAR((v).y, (ey), (eps));           \
  EXPECT_NEAR((v).z, (ez), (eps));

#define EXPECT_VEC4_NEAR(v, ex, ey, ez, ew, eps) \
  EXPECT_NEAR((v).x, (ex), (eps));               \
  EXPECT_NEAR((v).y, (ey), (eps));               \
  EXPECT_NEAR((v).z, (ez), (eps));               \
  EXPECT_NEAR((v).w, (ew), (eps));

namespace {

math::Vector4 Homogenize(const math::Vector4& v) { return v / v.w; }

void ExpectMatrixNear(const glm::mat4& actual, const glm::mat4& expected,
                      float eps = 1e-4f) {
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      EXPECT_NEAR(actual[col][row], expected[col][row], eps)
          << "at col " << col << ", row " << row;
    }
  }
}

// Reference column-major 4x4 matrix matching GLSL/HLSL constant buffer layout
// (trail.vert / trail.frag). Element at (row, col) is at buf[col * 4 + row].
struct ColMajorMat4 {
  std::array<float, 16> buf{};

  static ColMajorMat4 FromUploadBuffer(const glm::mat4& m) {
    ColMajorMat4 out;
    std::memcpy(out.buf.data(), glm::value_ptr(m), sizeof(out.buf));
    return out;
  }

  float At(int row, int col) const { return buf[col * 4 + row]; }

  math::Vector4 operator*(const math::Vector4& v) const {
    return {
        At(0, 0) * v.x + At(0, 1) * v.y + At(0, 2) * v.z + At(0, 3) * v.w,
        At(1, 0) * v.x + At(1, 1) * v.y + At(1, 2) * v.z + At(1, 3) * v.w,
        At(2, 0) * v.x + At(2, 1) * v.y + At(2, 2) * v.z + At(2, 3) * v.w,
        At(3, 0) * v.x + At(3, 1) * v.y + At(3, 2) * v.z + At(3, 3) * v.w,
    };
  }

  ColMajorMat4 operator*(const ColMajorMat4& rhs) const {
    ColMajorMat4 out;
    for (int col = 0; col < 4; ++col) {
      for (int row = 0; row < 4; ++row) {
        float sum = 0.0f;
        for (int k = 0; k < 4; ++k) {
          sum += At(row, k) * rhs.At(k, col);
        }
        out.buf[col * 4 + row] = sum;
      }
    }
    return out;
  }
};

void ExpectColMajorNear(const ColMajorMat4& actual,
                        const ColMajorMat4& expected, float eps = 1e-4f) {
  for (int i = 0; i < 16; ++i) {
    EXPECT_NEAR(actual.buf[i], expected.buf[i], eps) << "at flat index " << i;
  }
}

}  // namespace

TEST(MathTest, Vector2Ops) {
  math::Vector2 v1(1.0f, 2.0f);
  math::Vector2 v2(3.0f, 4.0f);

  EXPECT_VEC2_EQ(v1 + v2, 4.0f, 6.0f);
  EXPECT_VEC2_EQ(v1 - v2, -2.0f, -2.0f);
  EXPECT_VEC2_EQ(v1 * 2.0f, 2.0f, 4.0f);
  EXPECT_VEC2_EQ(v1 / 2.0f, 0.5f, 1.0f);

  EXPECT_FLOAT_EQ(glm::dot(v1, v2), 11.0f);
  EXPECT_FLOAT_EQ(glm::dot(v1, v1), 5.0f);
  EXPECT_NEAR(glm::length(v1), sqrtf(5.0f), 0.0001f);

  math::Vector2 v3 = glm::normalize(v1);
  EXPECT_NEAR(glm::length(v3), 1.0f, 0.0001f);

  math::Vector2 rot = math::Rotate2D({1.0f, 0.0f}, {0.0f, 0.0f}, math::PI / 2.0f);
  EXPECT_NEAR(rot.x, 0.0f, 1e-5f);
  EXPECT_NEAR(rot.y, 1.0f, 1e-5f);
}

TEST(MathTest, Vector2IOps) {
  math::Vector2I v1(1, 2);
  math::Vector2I v2(3, 4);

  EXPECT_VEC2I_EQ(v1 + v2, 4, 6);
  EXPECT_VEC2I_EQ(v1 - v2, -2, -2);
  EXPECT_VEC2I_EQ(v1 * 2, 2, 4);
  EXPECT_VEC2I_EQ(v1 / 2, 0, 1);
}

TEST(MathTest, Vector3Ops) {
  math::Vector3 v1(1.0f, 0.0f, 0.0f);
  math::Vector3 v2(0.0f, 1.0f, 0.0f);

  math::Vector3 cross = glm::cross(v1, v2);
  EXPECT_VEC3_EQ(cross, 0.0f, 0.0f, 1.0f);

  EXPECT_FLOAT_EQ(glm::dot(v1, v2), 0.0f);
  EXPECT_FLOAT_EQ(glm::length(v1), 1.0f);

  math::Vector3 v3(1.0f, 2.0f, 3.0f);
  math::Vector3 v4(4.0f, 5.0f, 6.0f);
  EXPECT_VEC3_EQ(v3 + v4, 5.0f, 7.0f, 9.0f);
}

TEST(MathTest, Vector4Ops) {
  math::Vector4 v1(1.0f, 2.0f, 3.0f, 4.0f);
  EXPECT_VEC4_EQ(Homogenize(v1), 0.25f, 0.5f, 0.75f, 1.0f);
  EXPECT_FLOAT_EQ(glm::dot(v1, v1), 30.0f);
}

TEST(MathTest, MatrixOps) {
  glm::mat4 m1(1.0f);
  math::Vector4 v(1.0f, 2.0f, 3.0f, 1.0f);
  math::Vector4 r = m1 * v;
  EXPECT_VEC4_EQ(r, 1.0f, 2.0f, 3.0f, 1.0f);

  glm::mat4 trans =
      glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 20.0f, 30.0f));
  r = trans * v;
  EXPECT_VEC4_EQ(r, 11.0f, 22.0f, 33.0f, 1.0f);

  glm::mat4 scale = glm::scale(glm::mat4(1.0f), glm::vec3(2.0f, 2.0f, 2.0f));
  r = scale * v;
  EXPECT_VEC4_EQ(r, 2.0f, 4.0f, 6.0f, 1.0f);

  // Column-vector order: scale * trans applies trans first, then scale.
  glm::mat4 combined = scale * trans;
  r = combined * v;
  EXPECT_VEC4_EQ(r, 22.0f, 44.0f, 66.0f, 1.0f);
}

TEST(MathTest, RectOps) {
  math::Rect r1(0, 0, 10, 10);
  EXPECT_TRUE(r1.Contains(5, 5));
  EXPECT_FALSE(r1.Contains(15, 5));

  math::Rect r2(5, 5, 15, 15);
  EXPECT_TRUE(r1.Intersects(r2));

  math::Rect intersect = r1.GetIntersection(r2);
  EXPECT_EQ(intersect.x1, 5);
  EXPECT_EQ(intersect.y1, 5);
  EXPECT_EQ(intersect.x2, 10);
  EXPECT_EQ(intersect.y2, 10);

  math::Rect r3 = r1 | r2;
  // | is intersection. & is union.
  EXPECT_EQ(r3, intersect);
}

TEST(MathTest, PlaneOps) {
  math::Plane p({0.0f, 1.0f, 0.0f},
                {0.0f, 1.0f, 0.0f});  // Plane at y=1, normal pointing up
  EXPECT_FLOAT_EQ(p.Distance({0.0f, 2.0f, 0.0f}), 1.0f);
  EXPECT_FLOAT_EQ(p.Distance({0.0f, 0.0f, 0.0f}), -1.0f);
  EXPECT_EQ(p.Side({0.0f, 2.0f, 0.0f}), 1);
  EXPECT_EQ(p.Side({0.0f, 0.0f, 0.0f}), -1);
}

TEST(MathTest, SphereOps) {
  math::Sphere s({0.0f, 0.0f, 0.0f}, 1.0f);
  EXPECT_TRUE(s.Contains({0.5f, 0.0f, 0.0f}));
  EXPECT_FALSE(s.Contains({1.5f, 0.0f, 0.0f}));

  math::Plane p({0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f});
  EXPECT_TRUE(s.Intersect(p));
}

TEST(MathTest, SpecMath) {
  EXPECT_NEAR(math::InvSqrt(4.0f), 0.5f, 0.001f);
  EXPECT_NEAR(math::DeGamma(0.04045f), 0.04045f / 12.92f, 0.00001f);
}

TEST(MathTest, Mix) {
  EXPECT_FLOAT_EQ(glm::mix(0.0f, 10.0f, 0.5f), 5.0f);
  math::Vector2 v1(0, 0), v2(10, 20);
  EXPECT_VEC2_EQ(glm::mix(v1, v2, 0.5f), 5.0f, 10.0f);
}

TEST(MathTest, MatrixInversion) {
  glm::mat4 m1 = glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, 0.0f));

  glm::mat4 inv = glm::inverse(m1);
  EXPECT_FLOAT_EQ(inv[3][0], -10.0f);

  glm::mat4 res = m1 * inv;
  ExpectMatrixNear(res, glm::mat4(1.0f));
}

TEST(MatrixTest, ConstructionAndAccessors) {
  glm::mat4 zero(0.0f);
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      EXPECT_FLOAT_EQ(zero[col][row], 0.0f);
    }
  }

  // GLM constructs column-by-column: m[col][row].
  glm::mat4 m(1, 2, 3, 4,       // col 0
              5, 6, 7, 8,       // col 1
              9, 10, 11, 12,    // col 2
              13, 14, 15, 16);  // col 3
  EXPECT_VEC4_EQ(m[0], 1, 2, 3, 4);
  EXPECT_VEC4_EQ(m[1], 5, 6, 7, 8);
  EXPECT_VEC4_EQ(m[2], 9, 10, 11, 12);
  EXPECT_VEC4_EQ(m[3], 13, 14, 15, 16);

  glm::mat4 copy(m);
  EXPECT_EQ(copy, m);

  glm::mat4 id(1.0f);
  EXPECT_EQ(id, glm::mat4(1, 0, 0, 0,  //
                          0, 1, 0, 0,  //
                          0, 0, 1, 0,  //
                          0, 0, 0, 1));
}

TEST(MatrixTest, ArithmeticOperators) {
  glm::mat4 a(1, 2, 3, 4,      //
              5, 6, 7, 8,      //
              9, 10, 11, 12,   //
              13, 14, 15, 16);
  glm::mat4 b(16, 15, 14, 13,  //
              12, 11, 10, 9,   //
              8, 7, 6, 5,      //
              4, 3, 2, 1);

  glm::mat4 sum = a + b;
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      EXPECT_FLOAT_EQ(sum[col][row], 17.0f);
    }
  }

  glm::mat4 acc = a;
  acc += b;
  EXPECT_EQ(acc, sum);
  acc -= b;
  EXPECT_EQ(acc, a);

  EXPECT_EQ(a - a, glm::mat4(0.0f));
  EXPECT_EQ(+a, a);
  EXPECT_EQ(-a, a * -1.0f);
  EXPECT_EQ(2.0f * a, a * 2.0f);

  glm::mat4 scaled = a;
  scaled *= 2.0f;
  EXPECT_EQ(scaled, a * 2.0f);
  scaled /= 2.0f;
  ExpectMatrixNear(scaled, a);
  ExpectMatrixNear((a * 4.0f) / 4.0f, a);

  // Matrix multiplication is non-commutative.
  glm::mat4 t = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 2.0f, 3.0f));
  glm::mat4 s = glm::scale(glm::mat4(1.0f), glm::vec3(2.0f, 3.0f, 4.0f));
  EXPECT_NE(t * s, s * t);

  glm::mat4 prod = s;
  prod *= t;
  EXPECT_EQ(prod, s * t);
}

TEST(MatrixTest, Transpose) {
  glm::mat4 m(1, 2, 3, 4,      //
              5, 6, 7, 8,      //
              9, 10, 11, 12,   //
              13, 14, 15, 16);
  glm::mat4 mt = glm::transpose(m);
  EXPECT_VEC4_EQ(mt[0], 1, 5, 9, 13);
  EXPECT_VEC4_EQ(mt[1], 2, 6, 10, 14);
  EXPECT_VEC4_EQ(mt[2], 3, 7, 11, 15);
  EXPECT_VEC4_EQ(mt[3], 4, 8, 12, 16);
  EXPECT_EQ(glm::transpose(mt), m);
}

TEST(MatrixTest, VectorMultiplication) {
  glm::mat4 t = glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 20.0f, 30.0f));
  glm::mat4 s = glm::scale(glm::mat4(1.0f), glm::vec3(2.0f, 3.0f, 4.0f));
  glm::mat4 m = s * t;

  math::Vector4 v(1.0f, 2.0f, 3.0f, 1.0f);
  // Column-vector order: s * (t * v) = (2, 3, 4) * (11, 22, 33) = (22, 66, 132).
  EXPECT_VEC4_EQ(m * v, 22.0f, 66.0f, 132.0f, 1.0f);
  EXPECT_EQ(s * (t * v), (s * t) * v);

  // Direction vector (w = 0) ignores translation.
  math::Vector4 dir(1.0f, 2.0f, 3.0f, 0.0f);
  EXPECT_VEC4_EQ(m * dir, 2.0f, 6.0f, 12.0f, 0.0f);

  // Homogeneous vector with w != 1 scales translation by w.
  math::Vector4 v4(1.0f, 2.0f, 3.0f, 2.0f);
  EXPECT_VEC4_EQ(t * v4, 21.0f, 42.0f, 63.0f, 2.0f);
}

TEST(MatrixTest, Rotation) {
  constexpr float kHalfPi = math::PI / 2.0f;

  // Rotation around +X by +pi/2: +Y -> +Z, +Z -> -Y.
  glm::mat4 rx = glm::rotate(glm::mat4(1.0f), kHalfPi, glm::vec3(1, 0, 0));
  EXPECT_VEC4_NEAR(rx * math::Vector4(0.0f, 1.0f, 0.0f, 1.0f), 0.0f, 0.0f, 1.0f,
                   1.0f, 1e-5f);
  EXPECT_VEC4_NEAR(rx * math::Vector4(0.0f, 0.0f, 1.0f, 1.0f), 0.0f, -1.0f,
                   0.0f, 1.0f, 1e-5f);

  // Rotation around +Y by +pi/2: +X -> -Z, +Z -> +X.
  glm::mat4 ry = glm::rotate(glm::mat4(1.0f), kHalfPi, glm::vec3(0, 1, 0));
  EXPECT_VEC4_NEAR(ry * math::Vector4(1.0f, 0.0f, 0.0f, 1.0f), 0.0f, 0.0f,
                   -1.0f, 1.0f, 1e-5f);
  EXPECT_VEC4_NEAR(ry * math::Vector4(0.0f, 0.0f, 1.0f, 1.0f), 1.0f, 0.0f, 0.0f,
                   1.0f, 1e-5f);

  // Rotation around +Z by +pi/2: +X -> +Y, +Y -> -X.
  glm::mat4 rz = glm::rotate(glm::mat4(1.0f), kHalfPi, glm::vec3(0, 0, 1));
  EXPECT_VEC4_NEAR(rz * math::Vector4(1.0f, 0.0f, 0.0f, 1.0f), 0.0f, 1.0f, 0.0f,
                   1.0f, 1e-5f);
  EXPECT_VEC4_NEAR(rz * math::Vector4(0.0f, 1.0f, 0.0f, 1.0f), -1.0f, 0.0f,
                   0.0f, 1.0f, 1e-5f);

  // Arbitrary unit axis rotation is orthonormal with determinant 1.
  math::Vector3 axis = glm::normalize(math::Vector3(1.0f, 2.0f, 3.0f));
  glm::mat4 r = glm::rotate(glm::mat4(1.0f), 0.7f, axis);
  glm::mat4 r_neg = glm::rotate(glm::mat4(1.0f), -0.7f, axis);
  glm::mat4 identity(1.0f);

  EXPECT_NEAR(glm::determinant(r), 1.0f, 1e-4f);
  ExpectMatrixNear(r * glm::transpose(r), identity, 1e-4f);
  ExpectMatrixNear(r * r_neg, identity, 1e-4f);

  // Rotating a vector along the axis leaves it unchanged.
  math::Vector4 on_axis = r * math::Vector4(axis, 0.0f);
  EXPECT_VEC3_NEAR(on_axis, axis.x, axis.y, axis.z, 1e-4f);
}

TEST(MatrixTest, DeterminantAndInversion) {
  glm::mat4 id(1.0f);
  EXPECT_FLOAT_EQ(glm::determinant(id), 1.0f);

  glm::mat4 s = glm::scale(glm::mat4(1.0f), glm::vec3(2.0f, 3.0f, 4.0f));
  EXPECT_FLOAT_EQ(glm::determinant(s), 24.0f);

  math::Vector3 axis = glm::normalize(math::Vector3(0.0f, 1.0f, 1.0f));
  glm::mat4 r = glm::rotate(glm::mat4(1.0f), 1.1f, axis);
  glm::mat4 t = glm::translate(glm::mat4(1.0f), glm::vec3(-5.0f, 12.0f, 3.5f));

  glm::mat4 trs = t * r * s;
  EXPECT_NEAR(glm::determinant(trs), 24.0f, 1e-3f);

  glm::mat4 inv = glm::inverse(trs);
  ExpectMatrixNear(trs * inv, id, 1e-4f);
  ExpectMatrixNear(inv * trs, id, 1e-4f);

  math::Vector4 p(3.0f, -4.0f, 7.0f, 1.0f);
  math::Vector4 round_trip = inv * (trs * p);
  EXPECT_VEC4_NEAR(round_trip, p.x, p.y, p.z, 1.0f, 1e-4f);
}

TEST(MatrixTest, LookAtLH) {
  math::Vector3 eye(10.0f, 5.0f, -20.0f);
  math::Vector3 target(10.0f, 5.0f, 0.0f);
  math::Vector3 up(0.0f, 1.0f, 0.0f);

  glm::mat4 cam = glm::lookAtLH(eye, target, up);

  // Eye is at view-space origin, target is along +Z.
  EXPECT_VEC4_NEAR(cam * math::Vector4(eye, 1.0f), 0.0f, 0.0f, 0.0f, 1.0f,
                   1e-5f);
  EXPECT_VEC4_NEAR(cam * math::Vector4(target, 1.0f), 0.0f, 0.0f, 20.0f, 1.0f,
                   1e-5f);
  EXPECT_VEC4_NEAR(cam * math::Vector4(11.0f, 5.0f, -20.0f, 1.0f), 1.0f, 0.0f,
                   0.0f, 1.0f, 1e-5f);
  EXPECT_VEC4_NEAR(cam * math::Vector4(10.0f, 6.0f, -20.0f, 1.0f), 0.0f, 1.0f,
                   0.0f, 1.0f, 1e-5f);

  // Verify shader constant-buffer memory layout (translation in column 3).
  EXPECT_NEAR(cam[3][0], -10.0f, 1e-5f);
  EXPECT_NEAR(cam[3][1], -5.0f, 1e-5f);
  EXPECT_NEAR(cam[3][2], 20.0f, 1e-5f);
  EXPECT_FLOAT_EQ(cam[3][3], 1.0f);

  // Round-trip through inverse (used in MumbleLink character smoothing).
  glm::mat4 cam_inv = glm::inverse(cam);
  math::Vector4 world_pt(13.5f, 7.25f, -4.0f, 1.0f);
  math::Vector4 back = cam_inv * (cam * world_pt);
  EXPECT_VEC4_NEAR(back, world_pt.x, world_pt.y, world_pt.z, 1.0f, 1e-4f);
}

TEST(MatrixTest, LookAtRH) {
  math::Vector3 eye(10.0f, 5.0f, 20.0f);
  math::Vector3 target(10.0f, 5.0f, 0.0f);
  math::Vector3 up(0.0f, 1.0f, 0.0f);

  glm::mat4 cam = glm::lookAtRH(eye, target, up);

  // Eye is at view-space origin, target is along -Z.
  EXPECT_VEC4_NEAR(cam * math::Vector4(eye, 1.0f), 0.0f, 0.0f, 0.0f, 1.0f,
                   1e-5f);
  EXPECT_VEC4_NEAR(cam * math::Vector4(target, 1.0f), 0.0f, 0.0f, -20.0f, 1.0f,
                   1e-5f);
  EXPECT_VEC4_NEAR(cam * math::Vector4(11.0f, 5.0f, 20.0f, 1.0f), 1.0f, 0.0f,
                   0.0f, 1.0f, 1e-5f);
  EXPECT_VEC4_NEAR(cam * math::Vector4(10.0f, 6.0f, 20.0f, 1.0f), 0.0f, 1.0f,
                   0.0f, 1.0f, 1e-5f);
}

TEST(MatrixTest, PerspectiveFovLH) {
  constexpr float kFovY = math::PI / 2.0f;  // 90 degrees -> tan(fovy/2) = 1
  constexpr float kAspect = 16.0f / 9.0f;
  constexpr float kNear = 0.01f;
  constexpr float kFar = 1000.0f;

  glm::mat4 persp = glm::perspectiveLH_ZO(kFovY, kAspect, kNear, kFar);

  // Verify key matrix elements for [0, 1] depth, column-major LH projection.
  EXPECT_NEAR(persp[0][0], 1.0f / kAspect, 1e-5f);
  EXPECT_NEAR(persp[1][1], 1.0f, 1e-5f);
  EXPECT_FLOAT_EQ(persp[2][3], 1.0f);
  EXPECT_FLOAT_EQ(persp[3][3], 0.0f);

  // Center of near plane -> NDC (0, 0, 0).
  math::Vector4 near_ndc =
      Homogenize(persp * math::Vector4(0.0f, 0.0f, kNear, 1.0f));
  EXPECT_VEC4_NEAR(near_ndc, 0.0f, 0.0f, 0.0f, 1.0f, 1e-4f);

  // Center of far plane -> NDC (0, 0, 1).
  math::Vector4 far_ndc =
      Homogenize(persp * math::Vector4(0.0f, 0.0f, kFar, 1.0f));
  EXPECT_VEC4_NEAR(far_ndc, 0.0f, 0.0f, 1.0f, 1.0f, 1e-4f);

  // Top-right corner of frustum at z = 10 -> NDC (1, 1, z_ndc).
  math::Vector4 corner_clip =
      persp * math::Vector4(10.0f * kAspect, 10.0f, 10.0f, 1.0f);
  EXPECT_NEAR(corner_clip.w, 10.0f, 1e-5f);
  math::Vector4 corner_ndc = Homogenize(corner_clip);
  EXPECT_NEAR(corner_ndc.x, 1.0f, 1e-4f);
  EXPECT_NEAR(corner_ndc.y, 1.0f, 1e-4f);
  EXPECT_GT(corner_ndc.z, 0.0f);
  EXPECT_LT(corner_ndc.z, 1.0f);
}

TEST(MatrixTest, PerspectiveFovRH) {
  constexpr float kFovY = math::PI / 2.0f;
  constexpr float kAspect = 2.0f;
  constexpr float kNear = 1.0f;
  constexpr float kFar = 100.0f;

  glm::mat4 persp = glm::perspectiveRH_ZO(kFovY, kAspect, kNear, kFar);

  EXPECT_FLOAT_EQ(persp[2][3], -1.0f);
  EXPECT_FLOAT_EQ(persp[3][3], 0.0f);

  // In RH, camera looks down -Z; near is at z = -kNear, far at z = -kFar.
  math::Vector4 near_ndc =
      Homogenize(persp * math::Vector4(0.0f, 0.0f, -kNear, 1.0f));
  EXPECT_VEC4_NEAR(near_ndc, 0.0f, 0.0f, 0.0f, 1.0f, 1e-4f);

  math::Vector4 far_ndc =
      Homogenize(persp * math::Vector4(0.0f, 0.0f, -kFar, 1.0f));
  EXPECT_VEC4_NEAR(far_ndc, 0.0f, 0.0f, 1.0f, 1.0f, 1e-4f);

  math::Vector4 corner_ndc =
      Homogenize(persp * math::Vector4(10.0f * kAspect, 10.0f, -10.0f, 1.0f));
  EXPECT_NEAR(corner_ndc.x, 1.0f, 1e-4f);
  EXPECT_NEAR(corner_ndc.y, 1.0f, 1e-4f);
}

TEST(MatrixTest, OrthoLHAndRH) {
  glm::mat4 ortho_lh =
      glm::orthoLH_ZO(-100.0f, 100.0f, -50.0f, 50.0f, 1.0f, 101.0f);
  EXPECT_VEC4_NEAR(ortho_lh * math::Vector4(0.0f, 0.0f, 1.0f, 1.0f), 0.0f, 0.0f,
                   0.0f, 1.0f, 1e-5f);
  EXPECT_VEC4_NEAR(ortho_lh * math::Vector4(0.0f, 0.0f, 101.0f, 1.0f), 0.0f,
                   0.0f, 1.0f, 1.0f, 1e-5f);
  EXPECT_VEC4_NEAR(ortho_lh * math::Vector4(100.0f, 50.0f, 51.0f, 1.0f), 1.0f,
                   1.0f, 0.5f, 1.0f, 1e-5f);

  glm::mat4 ortho_rh =
      glm::orthoRH_ZO(-100.0f, 100.0f, -50.0f, 50.0f, 1.0f, 101.0f);
  EXPECT_VEC4_NEAR(ortho_rh * math::Vector4(0.0f, 0.0f, -1.0f, 1.0f), 0.0f,
                   0.0f, 0.0f, 1.0f, 1e-5f);
  EXPECT_VEC4_NEAR(ortho_rh * math::Vector4(0.0f, 0.0f, -101.0f, 1.0f), 0.0f,
                   0.0f, 1.0f, 1.0f, 1e-5f);
  EXPECT_VEC4_NEAR(ortho_rh * math::Vector4(100.0f, 50.0f, -51.0f, 1.0f), 1.0f,
                   1.0f, 0.5f, 1.0f, 1e-5f);
}

TEST(MatrixTest, CameraViewProjectionPipeline) {
  // Mirrors the 3D overlay projection used in gw2_tactical, range_display,
  // tactical_compass, and trail_logger.
  math::Vector3 eye(5.0f, 10.0f, -15.0f);
  math::Vector3 forward = glm::normalize(math::Vector3(1.0f, -0.2f, 2.0f));
  math::Vector3 up(0.0f, 1.0f, 0.0f);

  glm::mat4 cam = glm::lookAtLH(eye, eye + forward, up);
  glm::mat4 persp = glm::perspectiveLH_ZO(1.0f, 16.0f / 9.0f, 0.01f, 1000.0f);

  // Point directly in front of the camera at distance 25 projects to screen
  // center (NDC x = 0, y = 0).
  math::Vector4 in_front(eye + forward * 25.0f, 1.0f);
  math::Vector4 seq_ndc = Homogenize(persp * (cam * in_front));
  math::Vector4 combined_ndc = Homogenize((persp * cam) * in_front);

  EXPECT_NEAR(seq_ndc.x, 0.0f, 1e-4f);
  EXPECT_NEAR(seq_ndc.y, 0.0f, 1e-4f);
  EXPECT_GT(seq_ndc.z, 0.0f);
  EXPECT_LT(seq_ndc.z, 1.0f);
  EXPECT_VEC4_NEAR(combined_ndc, seq_ndc.x, seq_ndc.y, seq_ndc.z, 1.0f, 1e-4f);

  // Point offset to camera's right projects to positive NDC x.
  math::Vector3 right = glm::normalize(glm::cross(up, forward));
  math::Vector4 to_right(math::Vector3(in_front) + right * 5.0f, 1.0f);
  math::Vector4 right_ndc = Homogenize(persp * (cam * to_right));
  EXPECT_GT(right_ndc.x, 0.0f);
  EXPECT_NEAR(right_ndc.y, 0.0f, 1e-4f);
}

TEST(MatrixTest, ChainedMinimapTransform) {
  // Mirrors CompassData::BuildTransformationMatrix in mumble_link.cpp:
  // maps world (x, y, z) -> 2D minimap screen coordinates.
  constexpr float kMetersToInches = 1.0f / 0.0254f;
  math::Vector3 char_world(10.0f, 50.0f, 20.0f);
  math::Vector2 map_offset(char_world.x * kMetersToInches,
                           char_world.z * kMetersToInches);
  constexpr float kRotation = math::PI / 2.0f;
  constexpr float kScale = 2.0f;
  const math::Vector2 mini_center(800.0f, 600.0f);

  glm::mat4 m(1.0f);
  m = glm::translate(m, glm::vec3(mini_center.x, mini_center.y, 0.0f));
  m = glm::scale(m, glm::vec3(1.0f / kScale));
  m = glm::scale(m, glm::vec3(1.0f / 24.0f));
  m = glm::rotate(m, kRotation, glm::vec3(0.0f, 0.0f, 1.0f));
  m = glm::scale(m, glm::vec3(1.0f, -1.0f, 1.0f));
  m = glm::translate(m, glm::vec3(-map_offset.x, -map_offset.y, 0.0f));
  m *= glm::mat4(kMetersToInches, 0, 0, 0,  //
                 0, 0, 0, 0,                //
                 0, kMetersToInches, 0, 0,  //
                 0, 0, 0, 1);

  // Character world position maps directly to minimap center (ignoring Y).
  math::Vector4 char_screen = m * math::Vector4(char_world, 1.0f);
  EXPECT_NEAR(char_screen.x, mini_center.x, 1e-3f);
  EXPECT_NEAR(char_screen.y, mini_center.y, 1e-3f);

  // A point +24 inches (+24 * 0.0254 m) east (+X) of the character:
  // after centering: (+24, 0) -> flip Y: (+24, 0) -> rotZ(+pi/2): (0, +24)
  // -> /24: (0, +1) -> /kScale: (0, +0.5) -> +center: (800, 600.5).
  math::Vector4 east_world(char_world.x + 24.0f * 0.0254f, 0.0f, char_world.z,
                           1.0f);
  math::Vector4 east_screen = m * east_world;
  EXPECT_NEAR(east_screen.x, mini_center.x, 1e-3f);
  EXPECT_NEAR(east_screen.y, mini_center.y + 0.5f, 1e-3f);
}

TEST(ColumnMajorMigrationTest, UploadBufferMatchesColumnVectorTransform) {
  const math::Vector4 v(3.0f, -5.0f, 7.0f, 1.0f);

  auto verify = [&](const glm::mat4& m) {
    math::Vector4 glm_res = m * v;
    ColMajorMat4 col_m = ColMajorMat4::FromUploadBuffer(m);
    math::Vector4 col_res = col_m * v;
    EXPECT_VEC4_NEAR(col_res, glm_res.x, glm_res.y, glm_res.z, glm_res.w,
                     1e-4f);
  };

  verify(glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, -20.0f, 30.0f)));
  verify(glm::scale(glm::mat4(1.0f), glm::vec3(2.0f, 3.0f, -4.0f)));
  verify(glm::rotate(glm::mat4(1.0f), 0.6f, glm::vec3(1.0f, 0.0f, 0.0f)));
  verify(glm::rotate(glm::mat4(1.0f), -0.9f, glm::vec3(0.0f, 1.0f, 0.0f)));
  verify(glm::rotate(glm::mat4(1.0f), 1.3f, glm::vec3(0.0f, 0.0f, 1.0f)));
  verify(glm::rotate(glm::mat4(1.0f), 0.75f,
                     glm::normalize(math::Vector3(1.0f, 2.0f, 3.0f))));

  verify(glm::lookAtLH(glm::vec3(4.0f, 8.0f, -12.0f),
                       glm::vec3(1.0f, 2.0f, 5.0f),
                       glm::vec3(0.0f, 1.0f, 0.0f)));
  verify(glm::lookAtRH(glm::vec3(4.0f, 8.0f, 12.0f),
                       glm::vec3(1.0f, 2.0f, -5.0f),
                       glm::vec3(0.0f, 1.0f, 0.0f)));
  verify(glm::perspectiveLH_ZO(1.0f, 16.0f / 9.0f, 0.01f, 1000.0f));
  verify(glm::perspectiveRH_ZO(1.0f, 16.0f / 9.0f, 0.01f, 1000.0f));
  verify(glm::orthoLH_ZO(-100.0f, 100.0f, -50.0f, 50.0f, 1.0f, 101.0f));
  verify(glm::orthoRH_ZO(-100.0f, 100.0f, -50.0f, 50.0f, 1.0f, 101.0f));
}

TEST(ColumnMajorMigrationTest, MultiplicationOrderConsistency) {
  glm::mat4 a = glm::translate(glm::mat4(1.0f), glm::vec3(-3.0f, 4.0f, 5.0f));
  glm::mat4 b =
      glm::rotate(glm::mat4(1.0f), math::PI / 3.0f, glm::vec3(0.0f, 1.0f, 0.0f));
  glm::mat4 c = glm::scale(glm::mat4(1.0f), glm::vec3(2.0f, 0.5f, 3.0f));

  // Applies A, then B, then C: C * (B * (A * v)).
  glm::mat4 glm_chain = c * b * a;
  ColMajorMat4 col_chain = ColMajorMat4::FromUploadBuffer(c) *
                           ColMajorMat4::FromUploadBuffer(b) *
                           ColMajorMat4::FromUploadBuffer(a);

  ExpectColMajorNear(col_chain, ColMajorMat4::FromUploadBuffer(glm_chain));

  math::Vector4 v(2.0f, -1.0f, 4.0f, 1.0f);
  math::Vector4 seq_out = c * (b * (a * v));
  math::Vector4 glm_out = glm_chain * v;
  math::Vector4 col_out = col_chain * v;
  EXPECT_VEC4_NEAR(glm_out, seq_out.x, seq_out.y, seq_out.z, seq_out.w, 1e-4f);
  EXPECT_VEC4_NEAR(col_out, seq_out.x, seq_out.y, seq_out.z, seq_out.w, 1e-4f);
}

TEST(ColumnMajorMigrationTest, NonSymmetricConstructorLayout) {
  // Mirrors the XZ -> XY projection matrix in CompassData::BuildTransformationMatrix:
  // maps (x, y, z, 1) -> (x * k, z * k, 0, 1).
  constexpr float k = 1.0f / 0.0254f;
  glm::mat4 m(k, 0, 0, 0,  // col 0: maps x -> x*k
              0, 0, 0, 0,  // col 1: drops y
              0, k, 0, 0,  // col 2: maps z -> y*k
              0, 0, 0, 1);

  ColMajorMat4 col_m = ColMajorMat4::FromUploadBuffer(m);
  EXPECT_FLOAT_EQ(col_m.At(0, 0), k);
  EXPECT_FLOAT_EQ(col_m.At(1, 2), k);
  EXPECT_FLOAT_EQ(col_m.At(2, 1), 0.0f);
  EXPECT_FLOAT_EQ(col_m.At(3, 3), 1.0f);

  math::Vector4 world(2.0f, 99.0f, 5.0f, 1.0f);
  math::Vector4 glm_out = m * world;
  math::Vector4 col_out = col_m * world;
  EXPECT_VEC4_NEAR(glm_out, 2.0f * k, 5.0f * k, 0.0f, 1.0f, 1e-3f);
  EXPECT_VEC4_NEAR(col_out, glm_out.x, glm_out.y, glm_out.z, glm_out.w, 1e-4f);
}

TEST(ColumnMajorMigrationTest, FrustumPlaneNormalRotations) {
  // Mirrors GW2TacticalDisplay::ProjectTacticalPos in gw2_tactical.cpp.
  constexpr float kFovY = 1.0f;
  constexpr float kAsp = 16.0f / 9.0f;
  const float yfov = kFovY / 2.0f;
  const float xfov = std::atan(kAsp * std::tan(yfov));

  glm::mat4 rot_l = glm::rotate(glm::mat4(1.0f), -xfov, glm::vec3(0, 1, 0));
  glm::mat4 rot_r = glm::rotate(glm::mat4(1.0f), xfov, glm::vec3(0, 1, 0));
  glm::mat4 rot_u = glm::rotate(glm::mat4(1.0f), -yfov, glm::vec3(1, 0, 0));
  glm::mat4 rot_d = glm::rotate(glm::mat4(1.0f), yfov, glm::vec3(1, 0, 0));

  math::Vector4 fln = rot_l * math::Vector4(-1, 0, 0, 0);
  math::Vector4 frn = rot_r * math::Vector4(1, 0, 0, 0);
  math::Vector4 fun = rot_u * math::Vector4(0, 1, 0, 0);
  math::Vector4 fdn = rot_d * math::Vector4(0, -1, 0, 0);

  // Expected outward frustum normals in LH view space (+Z forward).
  EXPECT_VEC3_NEAR(fln, -std::cos(xfov), 0.0f, -std::sin(xfov), 1e-5f);
  EXPECT_VEC3_NEAR(frn, std::cos(xfov), 0.0f, -std::sin(xfov), 1e-5f);
  EXPECT_VEC3_NEAR(fun, 0.0f, std::cos(yfov), -std::sin(yfov), 1e-5f);
  EXPECT_VEC3_NEAR(fdn, 0.0f, -std::cos(yfov), -std::sin(yfov), 1e-5f);
}

TEST(ColumnMajorMigrationTest, TrailShaderConstantBufferPipeline) {
  // Simulates shaders/trail.vert and src/trail_logger.cpp HLSL shader:
  //   vec4 pos = camera * inPosition;
  //   gl_Position = persp * pos;
  glm::mat4 cam = glm::lookAtLH(glm::vec3(12.0f, 8.0f, -30.0f),
                                glm::vec3(15.0f, 6.0f, 10.0f),
                                glm::vec3(0.0f, 1.0f, 0.0f));
  glm::mat4 persp = glm::perspectiveLH_ZO(1.0f, 16.0f / 9.0f, 0.01f, 1000.0f);

  ColMajorMat4 gpu_cam = ColMajorMat4::FromUploadBuffer(cam);
  ColMajorMat4 gpu_persp = ColMajorMat4::FromUploadBuffer(persp);

  math::Vector4 world_pt(14.0f, 7.5f, 0.0f, 1.0f);
  math::Vector4 cpu_view = cam * world_pt;
  math::Vector4 cpu_clip = persp * cpu_view;

  math::Vector4 gpu_view = gpu_cam * world_pt;
  math::Vector4 gpu_clip = gpu_persp * gpu_view;

  EXPECT_VEC4_NEAR(gpu_view, cpu_view.x, cpu_view.y, cpu_view.z, cpu_view.w,
                   1e-4f);
  EXPECT_VEC4_NEAR(gpu_clip, cpu_clip.x, cpu_clip.y, cpu_clip.z, cpu_clip.w,
                   1e-4f);

  ExpectColMajorNear(gpu_persp * gpu_cam,
                     ColMajorMat4::FromUploadBuffer(persp * cam));

  // Verify 2D minimap trail pipeline from GW2TrailDisplay::OnDraw (trail_logger.cpp).
  constexpr float kClientW = 1920.0f;
  constexpr float kClientH = 1080.0f;
  glm::mat4 cam_2d(1.0f);
  cam_2d = glm::translate(cam_2d, glm::vec3(-1.0f, 1.0f, 0.5f));
  cam_2d = glm::scale(cam_2d, glm::vec3(2.0f / kClientW, -2.0f / kClientH, 1.0f));
  ColMajorMat4 gpu_2d = ColMajorMat4::FromUploadBuffer(cam_2d);

  // Screen center (960, 540) -> NDC (0, 0, 0.5).
  math::Vector4 center_ndc = gpu_2d * math::Vector4(960.0f, 540.0f, 0.0f, 1.0f);
  EXPECT_VEC4_NEAR(center_ndc, 0.0f, 0.0f, 0.5f, 1.0f, 1e-5f);
  // Top-left (0, 0) -> NDC (-1, 1, 0.5).
  math::Vector4 tl_ndc = gpu_2d * math::Vector4(0.0f, 0.0f, 0.0f, 1.0f);
  EXPECT_VEC4_NEAR(tl_ndc, -1.0f, 1.0f, 0.5f, 1.0f, 1e-5f);
}
