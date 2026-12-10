#include "Camera.hpp"

namespace gps {
    Camera::Camera(glm::vec3 cameraPosition, glm::vec3 cameraTarget, glm::vec3 cameraUp) {
        this->cameraPosition = cameraPosition;
        this->cameraTarget = cameraTarget;
        this->cameraUpDirection = cameraUp;

        this->cameraFrontDirection = glm::normalize(cameraTarget - cameraPosition);
        this->cameraRightDirection = glm::normalize(glm::cross(cameraFrontDirection, cameraUpDirection));
    }

    glm::mat4 Camera::getViewMatrix() {
        return glm::lookAt(cameraPosition, cameraTarget, cameraUpDirection);
    }

    void Camera::move(MOVE_DIRECTION direction, float speed) {
        switch (direction) {
        case MOVE_FORWARD:  cameraPosition += cameraFrontDirection * speed; break;
        case MOVE_BACKWARD: cameraPosition -= cameraFrontDirection * speed; break;
        case MOVE_RIGHT:    cameraPosition += cameraRightDirection * speed; break;
        case MOVE_LEFT:     cameraPosition -= cameraRightDirection * speed; break;
        }
        cameraTarget = cameraPosition + cameraFrontDirection;
    }

    // yaw / pitch (degrees) -> viewing direction, in spherical coordinates
    void Camera::rotate(float pitch, float yaw) {
        glm::vec3 front;
        front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
        front.y = sin(glm::radians(pitch));
        front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));

        cameraFrontDirection = glm::normalize(front);
        cameraRightDirection = glm::normalize(glm::cross(cameraFrontDirection, cameraUpDirection));
        cameraTarget = cameraPosition + cameraFrontDirection;
    }

    void Camera::setLookAt(glm::vec3 position, glm::vec3 target) {
        cameraPosition = position;
        cameraTarget = target;
        cameraFrontDirection = glm::normalize(target - position);
        cameraRightDirection = glm::normalize(glm::cross(cameraFrontDirection, cameraUpDirection));
    }

    glm::vec3 Camera::getFrontDirection() {
        return cameraFrontDirection;
    }

    glm::vec3 Camera::getPosition() {
        return cameraPosition;
    }

    void Camera::setPosition(glm::vec3 position) {
        cameraPosition = position;
        cameraTarget = cameraPosition + cameraFrontDirection;
    }
}
