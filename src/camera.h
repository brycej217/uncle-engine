#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <GLFW/glfw3.h>

enum class CameraMovement
{
	FORWARD,
	BACKWARD,
	LEFT,
	RIGHT,
	UP,
	DOWN
};

class Camera
{
public:
	// setup functions
	Camera(glm::vec3 position = glm::vec3(0.0f, 0.0f, 0.0f),
		glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f),
		float yaw = 0.0f,
		float pitch = 0.0f);

	void Init(GLFWwindow* window);

	glm::mat4x4 GetViewMatrix() const;
	glm::mat4x4 GetProjectionMatrix(float aspectRatio, float nearPlane = 0.1f, float farPlane = 100.0f) const;

	// input methods
	void processInput(GLFWwindow* window, float deltaTime);
	void processKeyboard(CameraMovement direction, float deltaTime);
	void proccessMouse(float xOffset, float yOffset);
	void processScroll(float yOffset);

	// callback methods
	// NOTE: must be made static (callbacks can access camera later from glfw user pointer stash)
	static void mouseCallback(GLFWwindow* window, double xpos, double ypos);
	static void scrollCallback(GLFWwindow* window, double xoffset, double yoffset);

private:
	glm::vec3 position; // camera's position in world coordinates
	glm::vec3 forward; // -z direction of orthonormal basis (by convention we say camera is facing this way)
	glm::vec3 up; // up direction (y column)
	glm::vec3 right; // right direction (x column)
	glm::vec3 globalUp = glm::vec3(0.0f, 1.0f, 0.0f); // global convention up for orthogonality updates

	float yaw; // horizontal rotation around y-axis (left-right looking)
	float pitch; // vertical rotation around x-axis (up-down looking)
	float zoom = 75.0f; // fov control for perspective projection
	
	// speed parameters
	float movementSpeed = 5.0f;
	float mouseSensitivity = 0.1f;
	float zoomSpeed;

	void updateCamera();
};