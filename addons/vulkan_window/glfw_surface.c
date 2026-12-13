#include "surface.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <stdio.h>

static GLFWwindow *window;
static bool glfw_running;

static void report_glfw(int code, const char *message) {
    fprintf(stderr, "Vulkan window: GLFW %d: %s\n", code, message);
}

bool rn_vk_platform_open(int width, int height, const char *title) {
    glfwSetErrorCallback(report_glfw);
    if (!glfwInit()) return false;
    glfw_running = true;
    if (!glfwVulkanSupported()) return false;
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    window = glfwCreateWindow(width, height, title, NULL, NULL);
    return window != NULL;
}

void rn_vk_platform_close(void) {
    if (window) glfwDestroyWindow(window);
    if (glfw_running) glfwTerminate();
    window = NULL;
    glfw_running = false;
}

const char *const *rn_vk_platform_extensions(uint32_t *count) {
    return glfwGetRequiredInstanceExtensions(count);
}

VkResult rn_vk_platform_surface(VkInstance instance, VkSurfaceKHR *surface) {
    return glfwCreateWindowSurface(instance, window, NULL, surface);
}

VkExtent2D rn_vk_platform_extent(void) {
    int width, height;
    glfwGetFramebufferSize(window, &width, &height);
    return (VkExtent2D){width > 0 ? (uint32_t)width : 0, height > 0 ? (uint32_t)height : 0};
}

bool rn_vk_platform_poll(void) {
    glfwPollEvents();
    const VkExtent2D extent = rn_vk_platform_extent();
    if ((!extent.width || !extent.height) && !glfwWindowShouldClose(window)) glfwWaitEventsTimeout(0.016);
    return !glfwWindowShouldClose(window);
}

bool rn_vk_platform_key(int64_t key) {
    if (key < GLFW_KEY_SPACE || key > GLFW_KEY_LAST) return false;
    return glfwGetKey(window, (int)key) == GLFW_PRESS;
}

void rn_vk_platform_resize(int width, int height) {
    glfwSetWindowSize(window, width, height);
}
