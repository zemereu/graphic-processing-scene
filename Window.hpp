#ifndef WINDOW_HPP
#define WINDOW_HPP

#if defined (__APPLE__)
    #define GLFW_INCLUDE_GLCOREARB
    #define GL_SILENCE_DEPRECATION
#else
    #define GLEW_STATIC
    #include <GL/glew.h>
#endif

#include <GLFW/glfw3.h>

#include <stdexcept>
#include <iostream>

struct WindowDimensions {
    int width;
    int height;
};

namespace gps {

    class Window {

    public:
        void Create(int width=800, int height=600, const char *title="OpenGL Project");
        void Delete();
        void toggleFullscreen();   // borderless full screen <-> a window (the size it had)

        GLFWwindow* getWindow();
        WindowDimensions getWindowDimensions();
        void setWindowDimensions(WindowDimensions dimensions);

    private:
        WindowDimensions dimensions;
        WindowDimensions windowed;   // the window's size when not full screen
        bool borderless = false;
        GLFWwindow *window;

        void fitMonitor();         // no frame, as big as the main monitor
    };
}

#endif //WINDOW_HPP
