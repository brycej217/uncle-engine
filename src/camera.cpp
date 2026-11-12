#include "camera.h"
#include <algorithm>

Camera::Camera(glm::vec3 position, glm::vec3 up, float yaw, float pitch)
	: position{position}
	, up(up)
	, yaw(yaw)
	, pitch(pitch)
{}

/*
* View matrix is camera pose matrix C inverted (V = C^-1)
* Note: GLM is stored linearized in column major layout thus index by column and set basis
*/
glm::mat4x4 Camera::GetViewMatrix() const
{
	glm::mat4x4 C(1.0f);
	C[0] = glm::vec4(right, 0.0f);
	C[1] = glm::vec4(up, 0.0f);
	C[2] = glm::vec4(-forward, 0.0f); // by convention orthonormal basis has forward direction in -z (i.e. z direction of basis faces backwards in right handed convention)
	C[3] = glm::vec4(position, 1.0f);
	return glm::inverse(C);
}

glm::mat4x4 Camera::GetProjectionMatrix(float aspectRatio, float nearPlane, float farPlane) const
{
	glm::mat4x4 P = glm::perspective(glm::radians(zoom), aspectRatio, nearPlane, farPlane);
	P[1][1] *= -1;
	return P;
}

/*
* Recalculates orthonormal basis of camera after changing camera orientation
* Note: new forward direction vector can be split into vertical component and horizontal component (on xz plane)
* y value is vertical component directly (a function of pitch, 0 pitch is 0 and 1 pitch is 1)
* the horizontal circle on the xz plane that determines the x and z component's radius is dependent of pitch (with 0 pitch having the largest circle, and 1 having none (thus cosine))
* then we have classic spherical coordinates with 0 yaw signifying 1 in x (cos(yaw)) and 1 yaw signifying 1 in z (sin(yaw))
*/
void Camera::updateCamera()
{
	// calculate new forward direction based on pitch and yaw
	glm::vec3 newForward;
	newForward.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
	newForward.y = sin(glm::radians(pitch));
	newForward.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
	forward = newForward;

	// recalculate bases and reorthonormalize
	right = glm::normalize(glm::cross(forward, globalUp));
	up = glm::normalize(glm::cross(right, forward));
}


// GLFW CALLBACK METHODS

/*
* Sets up user input callback functions
*/
void Camera::Init(GLFWwindow* window)
{
	glfwSetWindowUserPointer(window, this); // store camera pointer for use in callback functions

	glfwSetCursorPosCallback(window, mouseCallback);
	glfwSetScrollCallback(window, scrollCallback);
	glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
	updateCamera();
}


void Camera::mouseCallback(GLFWwindow* window, double xpos, double ypos)
{
	auto* cam = static_cast<Camera*>(glfwGetWindowUserPointer(window)); // recover camera pointer
	if (!cam) return;

	static bool firstMouse = true; // flag to handle intitial mouse position
	static float lastX = 0.0f, lastY = 0.0f; // previous mouse position for delta calculations

	if (firstMouse)
	{
		lastX = xpos;
		lastY = ypos;
		firstMouse = false; // disable for subsequent calls
	}

	float xoffset = xpos - lastX;
	float yoffset = -(ypos - lastY); // negated as screen y increases downwards while p8itch increases upwards

	lastX = xpos;
	lastY = ypos;

	cam->proccessMouse(xoffset, yoffset);
}

void Camera::scrollCallback(GLFWwindow* window, double xoffset, double yoffset)
{
	auto* cam = static_cast<Camera*>(glfwGetWindowUserPointer(window)); // recover camera pointer
	if (!cam) return;

	cam->processScroll(yoffset);
}


// INPUT METHODS
/*
* Keyboard input processing called manually per frame to check state of keyboard
*/
void Camera::processInput(GLFWwindow* window, float deltaTime)
{
	if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
	{
		processKeyboard(CameraMovement::FORWARD, deltaTime);
	}
	if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
	{
		processKeyboard(CameraMovement::BACKWARD, deltaTime);
	}
	if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
	{
		processKeyboard(CameraMovement::LEFT, deltaTime);
	}
	if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
	{
		processKeyboard(CameraMovement::RIGHT, deltaTime);
	}
	if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS)
	{
		processKeyboard(CameraMovement::UP, deltaTime);
	}
	if (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS)
	{
		processKeyboard(CameraMovement::DOWN, deltaTime);
	}
}

void Camera::processKeyboard(CameraMovement direction, float deltaTime)
{
	float velocity = movementSpeed * deltaTime;

	switch (direction)
	{
		case CameraMovement::FORWARD:
			position += forward * velocity;
			break;
		case CameraMovement::BACKWARD:
			position -= forward * velocity;
			break;
		case CameraMovement::LEFT:
			position -= right * velocity;
			break;
		case CameraMovement::RIGHT:
			position += right * velocity;
			break;
		case CameraMovement::UP:
			position += globalUp * velocity;
			break;
		case CameraMovement::DOWN:
			position -= globalUp* velocity;
			break;
	}
}

void Camera::proccessMouse(float xOffset, float yOffset)
{
	xOffset *= mouseSensitivity;
	yOffset *= mouseSensitivity;

	yaw += xOffset;
	pitch += yOffset;

	// constrain pitch to avoid flipping
	pitch = std::clamp(pitch, -89.0f, 89.0f);

	updateCamera(); // update orthonormal camera basis after changing orientation
}

void Camera::processScroll(float yOffset)
{
}