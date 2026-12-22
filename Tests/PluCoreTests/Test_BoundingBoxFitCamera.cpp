#include "TestFramework.h"

#include "PluEngine/Core/BoundingBox.h"

#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

static bool IsBoxFullyInView(const Plu::BoundingBox& box, Vec3 origin, Vec3 rotation, Vec2 viewportSize, float fovDegrees)
{
    const Vec3 cameraLocation = box.FitCamera(origin, rotation, viewportSize, fovDegrees);
    const Matrix4 view = glm::inverse(
        glm::translate(Matrix4(1.0f), cameraLocation) * glm::mat4_cast(glm::quat(glm::radians(rotation))));
    const Matrix4 projection = glm::perspective(glm::radians(fovDegrees), viewportSize.x / viewportSize.y, 0.1f, 1000.0f);
    for (const float x : {box.X.x, box.X.y}) {
        for (const float y : {box.Y.x, box.Y.y}) {
            for (const float z : {box.Z.x, box.Z.y}) {
                const Vec4 clip = projection * view * Vec4(origin + Vec3(x, y, z), 1.0f);
                if (clip.w <= 0.0f || std::abs(clip.x) > clip.w || std::abs(clip.y) > clip.w) return false;
            }
        }
    }
    return true;
}

PLU_TEST(BoundingBox_FitCameraKeepsWholeBoxInView)
{
    Plu::BoundingBox box;
    box.X = Vec2(-1.0f, 3.0f);
    box.Y = Vec2(0.0f, 5.0f);
    box.Z = Vec2(-2.0f, 1.0f);
    for (const Vec2 viewportSize : {Vec2(300, 900), Vec2(600, 600), Vec2(600, 300), Vec2(2000, 400)}) {
        for (const Vec3 rotation : {Vec3(0.0f), Vec3(-25.0f, 40.0f, 0.0f), Vec3(10.0f, 180.0f, 0.0f)}) {
            for (const float fovDegrees : {45.0f, 50.0f, 90.0f}) {
                PLU_CHECK(IsBoxFullyInView(box, Vec3(4.0f, -2.0f, 7.0f), rotation, viewportSize, fovDegrees));
            }
        }
    }
}
