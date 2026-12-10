module;

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

export module math:matrix;

import :vector;

export namespace glm {
using ::glm::determinant;
using ::glm::inverse;
using ::glm::lookAtLH;
using ::glm::lookAtRH;
using ::glm::mat4;
using ::glm::orthoLH_ZO;
using ::glm::orthoRH_ZO;
using ::glm::perspectiveLH_ZO;
using ::glm::perspectiveRH_ZO;
using ::glm::rotate;
using ::glm::scale;
using ::glm::translate;
using ::glm::transpose;
using ::glm::value_ptr;
}  // namespace glm
