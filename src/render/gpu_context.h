// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Vulkan device, swapchain and Skia context. */

#include <vulkan/vulkan.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "platform/window.h"

class SkSurface;

namespace vellum::render {

/// @brief Skia GPU context (Ganesh over Vulkan) and the presentation swapchain
/// of a window.
///
/// Creates its own Vulkan instance and device, builds a GrDirectContext with
/// GrDirectContexts::MakeVulkan and handles the acquire → draw → present cycle
/// of the swapchain images frame by frame.
///
/// The Vulkan + Ganesh sequence follows
/// third_party/skia/tools/window/VulkanWindowContext.cpp in reduced form,
/// without separate graphics and presentation queues (one family is assumed to
/// serve both, the usual case on AMD/NVIDIA/Intel).
class GpuContext {
   public:
    /// @brief Initialises Vulkan and Skia for a window.
    explicit GpuContext(const platform::Window& window);
    ~GpuContext();

    GpuContext(const GpuContext&) = delete;
    GpuContext& operator=(const GpuContext&) = delete;
    GpuContext(GpuContext&&) = delete;
    GpuContext& operator=(GpuContext&&) = delete;

    /// @brief Acquires the next swapchain image.
    /// @return The Skia surface to draw on, or nullptr if the frame must be skipped
    /// (for instance right after recreating the swapchain on resize).
    SkSurface* begin_frame();

    /// @brief Submits the pending GPU work of the frame and presents it. Call once
    /// for every begin_frame() that returned a surface.
    void end_frame();

    /// @brief Waits for the GPU to finish everything submitted (measurements only).
    void wait_for_gpu();
    [[nodiscard]] std::string device_name() const;  ///< Name of the graphics device.
    /// @brief GPU memory retained by the Skia cache.
    [[nodiscard]] size_t resource_cache_bytes() const;

    /// @brief Width of the swapchain.
    [[nodiscard]] int width() const noexcept { return width_; }
    /// @brief Height of the swapchain.
    [[nodiscard]] int height() const noexcept { return height_; }

    /// @brief true if Vulkan/Ganesh initialised correctly. begin_frame() and
    /// end_frame() are safe no-ops otherwise.
    [[nodiscard]] bool valid() const noexcept { return context_ != nullptr; }

    /// @brief Recreates the swapchain right away at the new window size (call on
    /// WindowResized, without waiting for VK_ERROR_OUT_OF_DATE_KHR).
    void resize(int new_width, int new_height);

   private:
    struct SwapchainImage {
        VkImage image = VK_NULL_HANDLE;
        VkSemaphore render_complete_semaphore = VK_NULL_HANDLE;
        VkSemaphore acquired_semaphore = VK_NULL_HANDLE;  // of the last acquire
        VkCommandBuffer to_color = VK_NULL_HANDLE;        // pre-recorded transition
        GrBackendRenderTarget backend;                    // shares the layout with `surface`
        sk_sp<SkSurface> surface;
    };

    bool init_instance_and_device(const platform::Window& window);
    bool create_swapchain();
    bool record_transition(SwapchainImage& image);
    void destroy_swapchain();
    void destroy_all();

    const platform::Window* window_;  // not owned: lives as long as the application.

    VkInstance instance_ = VK_NULL_HANDLE;
    [[maybe_unused]] VkDebugUtilsMessengerEXT debug_messenger_ =
        VK_NULL_HANDLE;  // development builds only.
    VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    uint32_t queue_family_index_ = 0;
    VkQueue queue_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_khr_ = VK_NULL_HANDLE;

    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat swapchain_format_ = VK_FORMAT_UNDEFINED;
    std::vector<SwapchainImage> images_;
    uint32_t current_image_index_ = 0;
    VkSemaphore spare_semaphore_ = VK_NULL_HANDLE;  // for the next acquire
    VkCommandPool command_pool_ = VK_NULL_HANDLE;

    sk_sp<GrDirectContext> context_;

    int width_ = 0;
    int height_ = 0;
};

}  // namespace vellum::render
