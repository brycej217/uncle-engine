#pragma once

#include <fstream>
#include <vector>
#include <string>

/*
* Debug print function utilized by debug messenger
*/
#ifndef NDEBUG
#define DBG_PRINT(...)                      \
    do                                      \
    {                                       \
        fprintf(stderr, __VA_ARGS__);       \
    } while (0)
#else
#define DBG_PRINT(...) do { } while (0)
#endif

/*
* Vulkan success check macro that checks if result is success otherwise prints debug message.
* Variadic parameter allows for string formatting/more data to be passed (%d, etc.)
* Note: ## ensures that trailing comma is eaten if no VA_ARGS are passed
*/
#define VK_CHECK(_res, _msg, ...)                                      \
    do {                                                               \
        VkResult vkRes = _res;                                         \
        if (vkRes != VK_SUCCESS) {                                     \
            fprintf(stderr, "[VkResult: %d] " _msg "\n",               \
                    vkRes, ##__VA_ARGS__);                             \
            abort();                                                   \
        }                                                              \
    } while (0)