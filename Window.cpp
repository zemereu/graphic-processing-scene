#include "Window.hpp"

namespace gps {
	void Window::Create(int width, int height, const char* title) {
		if (!glfwInit()) { throw std::runtime_error("Could not start GLFW3!"); }

		//window hints
		glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
		glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
		glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
		glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

		//window scaling for HiDPI displays
		glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);

		//for sRBG framebuffer
		glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_TRUE);

		//for antialising
		// glfwWindowHint(GLFW_SAMPLES, 4);

		// borderless full screen: a window without a frame, as big as the main monitor (F11: a normal window)
		this->windowed = { width, height };
		glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
		this->window = glfwCreateWindow(width, height, title, NULL, NULL);
		if (!this->window) { throw std::runtime_error("Could not create GLFW3 window!"); }

		fitMonitor();
		glfwMakeContextCurrent(window);

		glfwSwapInterval(1);

#if not defined (__APPLE__)
		// start GLEW extension handler
		glewExperimental = GL_TRUE;
		glewInit();
#endif

		// get version info
		const GLubyte* renderer = glGetString(GL_RENDERER); // get renderer string
		const GLubyte* version = glGetString(GL_VERSION); // version as a string
		std::cout << "Renderer: " << renderer << std::endl;
		std::cout << "OpenGL version: " << version << std::endl;

		//for RETINA display
		glfwGetFramebufferSize(window, &this->dimensions.width, &this->dimensions.height);
	}

	void Window::fitMonitor() {
		// position and size set after the window is made (GLFW_SCALE_TO_MONITOR would scale them at creation)
		GLFWmonitor* monitor = glfwGetPrimaryMonitor();
		const GLFWvidmode* mode = glfwGetVideoMode(monitor);
		int mx, my;
		glfwGetMonitorPos(monitor, &mx, &my);
		glfwSetWindowAttrib(window, GLFW_DECORATED, GLFW_FALSE);
		glfwSetWindowPos(window, mx, my);
		glfwSetWindowSize(window, mode->width, mode->height);
		borderless = true;
	}

	void Window::toggleFullscreen() {
		if (borderless) {
			// to a normal window, in the middle of the monitor
			const GLFWvidmode* mode = glfwGetVideoMode(glfwGetPrimaryMonitor());
			glfwSetWindowAttrib(window, GLFW_DECORATED, GLFW_TRUE);
			glfwSetWindowSize(window, windowed.width, windowed.height);
			glfwSetWindowPos(window, (mode->width - windowed.width) / 2, (mode->height - windowed.height) / 2);
			borderless = false;
		} else {
			glfwGetWindowSize(window, &windowed.width, &windowed.height);
			fitMonitor();
		}
	}

	void Window::Delete() {
		if (window)
			glfwDestroyWindow(window);
		//close GL context and any other GLFW resources
		glfwTerminate();
	}

	GLFWwindow* Window::getWindow() {
		return this->window;
	}

	WindowDimensions Window::getWindowDimensions() {
		return this->dimensions;
	}

	void Window::setWindowDimensions(WindowDimensions dimensions) {
		this->dimensions = dimensions;
	}
}
