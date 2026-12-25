// SPDX-License-Identifier: MIT
#include "render/gpu_context.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

#include "render/gpu_choice.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "include/core/SkColorSpace.h"
#include "include/core/SkSurface.h"
#include "include/gpu/ganesh/GrBackendSemaphore.h"
#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrContextOptions.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"
#include "include/gpu/ganesh/vk/GrVkBackendSemaphore.h"
#include "include/gpu/ganesh/vk/GrVkBackendSurface.h"
#include "include/gpu/ganesh/vk/GrVkDirectContext.h"
#include "include/gpu/ganesh/vk/GrVkTypes.h"
#include "include/gpu/GpuTypes.h"
#include "include/gpu/vk/VulkanBackendContext.h"
#include "include/gpu/vk/VulkanMutableTextureState.h"

namespace vellum::render {

namespace {

// Bridge between the PFN_vkGetInstanceProcAddr loaded by SDL and
// skgpu::VulkanGetProc (a std::function with the signature Skia expects: name +
// optional instance + optional device). Anonymous namespace, no external
// linkage, like g_window_count in platform/window.cpp.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
VkInstance g_proc_instance =
    VK_NULL_HANDLE;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

PFN_vkVoidFunction skia_get_proc(const char* name, VkInstance instance, VkDevice device) {
    if (device != VK_NULL_HANDLE) {
        return vkGetDeviceProcAddr(device, name);
    }
    return vkGetInstanceProcAddr(instance != VK_NULL_HANDLE ? instance : g_proc_instance, name);
}

void log_vk_error(const char* what, VkResult result) {
    std::fprintf(stderr, "[vellum::render::GpuContext] %s falló (VkResult=%d)\n", what,
                 static_cast<int>(result));
}

// Name of the graphics adapter that drives the primary screen; "" where it does not
// matter. On laptops with two GPUs, drawing on the other one means copying every
// frame across: measured as dropped frames and a scroll that lags.
std::string screen_adapter() {
#ifdef _WIN32
    DISPLAY_DEVICEA device{};
    device.cb = sizeof(device);
    for (DWORD i = 0; EnumDisplayDevicesA(nullptr, i, &device, 0) != 0; ++i) {
        if ((device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0) {
            return device.DeviceString;
        }
    }
#endif
    return {};
}

// While it lives, the Vulkan loader leaves NVIDIA's driver and layers alone,
// when the screen belongs to someone else. The variables are removed afterwards
// so that the programs vellum opens do not inherit them; what the user had set
// is respected.
class SkipUnusedDriver {
   public:
    SkipUnusedDriver() {
#ifdef _WIN32
        if (can_skip_nvidia(screen_adapter())) {
            set("VK_LOADER_DRIVERS_DISABLE", "*nv*", drivers_);
            set("VK_LOADER_LAYERS_DISABLE", "VK_LAYER_NV_*", layers_);
        }
#endif
    }
    ~SkipUnusedDriver() { restore(); }
    SkipUnusedDriver(const SkipUnusedDriver&) = delete;
    SkipUnusedDriver& operator=(const SkipUnusedDriver&) = delete;
    SkipUnusedDriver(SkipUnusedDriver&&) = delete;
    SkipUnusedDriver& operator=(SkipUnusedDriver&&) = delete;

    [[nodiscard]] bool active() const noexcept { return drivers_ || layers_; }

    void restore() noexcept {
#ifdef _WIN32
        if (drivers_) {
            ::_putenv_s("VK_LOADER_DRIVERS_DISABLE", "");
        }
        if (layers_) {
            ::_putenv_s("VK_LOADER_LAYERS_DISABLE", "");
        }
#endif
        drivers_ = false;
        layers_ = false;
    }

   private:
#ifdef _WIN32
    static void set(const char* name, const char* value, bool& done) {
        done = std::getenv(name) == nullptr && ::_putenv_s(name, value) == 0;
    }
#endif
    bool drivers_ = false;
    bool layers_ = false;
};

#ifndef NDEBUG
VkBool32 VKAPI_PTR debug_messenger_callback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                            VkDebugUtilsMessageTypeFlagsEXT /*type*/,
                                            const VkDebugUtilsMessengerCallbackDataEXT* data,
                                            void* /*user_data*/) {
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        std::fprintf(stderr, "[vulkan-validation] %s\n", data->pMessage);
    }
    return VK_FALSE;
}
#endif

}  // namespace

GpuContext::GpuContext(const platform::Window& window) : window_(&window) {
    SkipUnusedDriver skip;
    bool ready = init_instance_and_device(window);
    if (!ready && skip.active()) {  // the screen's own driver was not enough
        destroy_all();
        skip.restore();
        ready = init_instance_and_device(window);
    }
    skip.restore();
    if (!ready) {
        destroy_all();
        return;
    }
    if (!create_swapchain()) {
        destroy_all();
    }
}

GpuContext::~GpuContext() { destroy_all(); }

void GpuContext::resize(int new_width, int new_height) {
    if (!valid() ||
        (swapchain_ != VK_NULL_HANDLE && width_ == new_width && height_ == new_height)) {
        return;
    }
    destroy_swapchain();
    create_swapchain();
}

bool GpuContext::init_instance_and_device(const platform::Window& window) {
    // 1. Instance extensions SDL needs to create the VkSurfaceKHR of this platform
    //    (VK_KHR_surface plus the Wayland/X11/win32 one).
    uint32_t sdl_ext_count = 0;
    char const* const* sdl_exts = SDL_Vulkan_GetInstanceExtensions(&sdl_ext_count);
    if (sdl_exts == nullptr) {
        std::fprintf(stderr, "[vellum::render::GpuContext] SDL_Vulkan_GetInstanceExtensions: %s\n",
                     SDL_GetError());
        return false;
    }

    VkApplicationInfo app_info{};
    app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app_info.pApplicationName = "vellum";
    app_info.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    app_info.pEngineName = "vellum";
    app_info.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    app_info.apiVersion = VK_API_VERSION_1_1;  // the minimum Skia requires

    std::vector<const char*> instance_extensions(sdl_exts, sdl_exts + sdl_ext_count);

#ifndef NDEBUG
    // Validation layer + VK_EXT_debug_utils: development builds only (NDEBUG not
    // defined, see the `dev` preset in CMakePresets.json). Gives real validator
    // messages for Vulkan API misuse instead of an opaque VkResult.
    uint32_t layer_count = 0;
    vkEnumerateInstanceLayerProperties(&layer_count, nullptr);
    std::vector<VkLayerProperties> layers(layer_count);
    vkEnumerateInstanceLayerProperties(&layer_count, layers.data());

    const bool has_validation =
        std::any_of(layers.begin(), layers.end(), [](const VkLayerProperties& layer) {
            return std::strcmp(layer.layerName, "VK_LAYER_KHRONOS_validation") == 0;
        });

    std::vector<const char*> enabled_layers;
    if (has_validation) {
        enabled_layers.push_back("VK_LAYER_KHRONOS_validation");
        instance_extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }
#endif

    VkInstanceCreateInfo instance_info{};
    instance_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instance_info.pApplicationInfo = &app_info;
    instance_info.enabledExtensionCount = static_cast<uint32_t>(instance_extensions.size());
    instance_info.ppEnabledExtensionNames = instance_extensions.data();
#ifndef NDEBUG
    instance_info.enabledLayerCount = static_cast<uint32_t>(enabled_layers.size());
    instance_info.ppEnabledLayerNames = enabled_layers.data();
#endif

    VkResult result = vkCreateInstance(&instance_info, nullptr, &instance_);
    if (result != VK_SUCCESS) {
        log_vk_error("vkCreateInstance", result);
        return false;
    }
    g_proc_instance = instance_;

#ifndef NDEBUG
    if (has_validation) {
        auto create_messenger = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT"));
        if (create_messenger != nullptr) {
            VkDebugUtilsMessengerCreateInfoEXT messenger_info{};
            messenger_info.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
            messenger_info.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                             VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
            messenger_info.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                                         VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                         VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
            messenger_info.pfnUserCallback = debug_messenger_callback;
            create_messenger(instance_, &messenger_info, nullptr, &debug_messenger_);
        }
    }
#endif

    // 2. Presentation surface on the SDL window.
    if (!SDL_Vulkan_CreateSurface(window.native_handle(), instance_, nullptr, &surface_khr_)) {
        std::fprintf(stderr, "[vellum::render::GpuContext] SDL_Vulkan_CreateSurface: %s\n",
                     SDL_GetError());
        return false;
    }

    // 3. Pick the first physical device with a queue family that supports graphics
    //    AND presentation on our surface (on the usual AMD/NVIDIA/Intel hardware
    //    one family covers both, so no pair of queues is looked for).
    uint32_t device_count = 0;
    vkEnumeratePhysicalDevices(instance_, &device_count, nullptr);
    if (device_count == 0) {
        std::fprintf(stderr, "[vellum::render::GpuContext] Ningún VkPhysicalDevice disponible\n");
        return false;
    }
    std::vector<VkPhysicalDevice> devices(device_count);
    vkEnumeratePhysicalDevices(instance_, &device_count, devices.data());

    // Among them: the one that drives the screen, else a discrete one, else any.
    const std::string screen = screen_adapter();
    int best = 0;
    for (VkPhysicalDevice candidate : devices) {
        uint32_t family_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(candidate, &family_count, nullptr);
        std::vector<VkQueueFamilyProperties> families(family_count);
        vkGetPhysicalDeviceQueueFamilyProperties(candidate, &family_count, families.data());

        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(candidate, &props);
        const int score = gpu_score(screen, props.deviceName,
                                    props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU);
        for (uint32_t i = 0; i < family_count && score > best; ++i) {
            const bool has_graphics = (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
            VkBool32 present_supported = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(candidate, i, surface_khr_, &present_supported);
            if (has_graphics && present_supported == VK_TRUE) {
                physical_device_ = candidate;
                queue_family_index_ = i;
                best = score;
            }
        }
    }

    if (physical_device_ == VK_NULL_HANDLE) {
        std::fprintf(stderr,
                     "[vellum::render::GpuContext] Ningún dispositivo con cola "
                     "gráfica+presentación combinada\n");
        return false;
    }

    // 4. Logical device + queue, with VK_KHR_swapchain enabled.
    const float queue_priority = 1.0F;
    VkDeviceQueueCreateInfo queue_info{};
    queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue_info.queueFamilyIndex = queue_family_index_;
    queue_info.queueCount = 1;
    queue_info.pQueuePriorities = &queue_priority;

    const char* device_extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};

    VkDeviceCreateInfo device_info{};
    device_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    device_info.queueCreateInfoCount = 1;
    device_info.pQueueCreateInfos = &queue_info;
    device_info.enabledExtensionCount = 1;
    device_info.ppEnabledExtensionNames = device_extensions;

    result = vkCreateDevice(physical_device_, &device_info, nullptr, &device_);
    if (result != VK_SUCCESS) {
        log_vk_error("vkCreateDevice", result);
        return false;
    }
    vkGetDeviceQueue(device_, queue_family_index_, 0, &queue_);

    // 5. Ganesh GrDirectContext on this instance/device/queue. fMemoryAllocator is
    //    left null on purpose: Skia creates an internal VulkanMemoryAllocator (VMA)
    //    when SK_USE_VMA is compiled (the default with skia_use_vulkan=true, see
    //    third_party/skia/gn/skia.gni). fVkExtensions is null too: Skia falls back
    //    to an empty VulkanExtensions object, and this application needs no
    //    extension gated by it (YCbCr, protected content, etc.).
    skgpu::VulkanBackendContext backend_context{};
    backend_context.fInstance = instance_;
    backend_context.fPhysicalDevice = physical_device_;
    backend_context.fDevice = device_;
    backend_context.fQueue = queue_;
    backend_context.fGraphicsQueueIndex = queue_family_index_;
    backend_context.fMaxAPIVersion = app_info.apiVersion;
    backend_context.fGetProc = skia_get_proc;

    context_ = GrDirectContexts::MakeVulkan(backend_context, GrContextOptions());
    if (context_ == nullptr) {
        std::fprintf(stderr, "[vellum::render::GpuContext] GrDirectContexts::MakeVulkan falló\n");
        return false;
    }

    return true;
}

bool GpuContext::create_swapchain() {
    VkSurfaceCapabilitiesKHR caps{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_device_, surface_khr_, &caps);

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == 0xFFFFFFFFU) {
        int pixel_width = 0;
        int pixel_height = 0;
        SDL_GetWindowSizeInPixels(window_->native_handle(), &pixel_width, &pixel_height);
        extent.width = static_cast<uint32_t>(pixel_width);
        extent.height = static_cast<uint32_t>(pixel_height);
    }
    extent.width = std::clamp(extent.width, caps.minImageExtent.width, caps.maxImageExtent.width);
    extent.height =
        std::clamp(extent.height, caps.minImageExtent.height, caps.maxImageExtent.height);
    // Minimised window: there is no swapchain until it has a size again.
    if (extent.width == 0 || extent.height == 0) {
        return false;
    }
    width_ = static_cast<int>(extent.width);
    height_ = static_cast<int>(extent.height);

    uint32_t format_count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device_, surface_khr_, &format_count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(format_count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device_, surface_khr_, &format_count,
                                         formats.data());

    // Prefer R8G8B8A8/B8G8R8A8 UNORM: formats Skia maps directly to an SkColorType
    // without conversion.
    VkFormat chosen_format = VK_FORMAT_UNDEFINED;
    VkColorSpaceKHR chosen_color_space = VK_COLORSPACE_SRGB_NONLINEAR_KHR;
    SkColorType color_type = kUnknown_SkColorType;
    for (const VkSurfaceFormatKHR& candidate : formats) {
        if (candidate.format == VK_FORMAT_B8G8R8A8_UNORM) {
            chosen_format = candidate.format;
            chosen_color_space = candidate.colorSpace;
            color_type = kBGRA_8888_SkColorType;
            break;
        }
        if (candidate.format == VK_FORMAT_R8G8B8A8_UNORM) {
            chosen_format = candidate.format;
            chosen_color_space = candidate.colorSpace;
            color_type = kRGBA_8888_SkColorType;
        }
    }
    if (chosen_format == VK_FORMAT_UNDEFINED) {
        std::fprintf(stderr,
                     "[vellum::render::GpuContext] Ningún formato de superficie compatible\n");
        return false;
    }
    swapchain_format_ = chosen_format;

    uint32_t image_count = caps.minImageCount + 1;
    if (caps.maxImageCount > 0) {
        image_count = std::min(image_count, caps.maxImageCount);
    }

    VkSwapchainCreateInfoKHR swapchain_info{};
    swapchain_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swapchain_info.surface = surface_khr_;
    swapchain_info.minImageCount = image_count;
    swapchain_info.imageFormat = chosen_format;
    swapchain_info.imageColorSpace = chosen_color_space;
    swapchain_info.imageExtent = extent;
    swapchain_info.imageArrayLayers = 1;
    // Ganesh requires every VkImage it wraps as a render target to have BOTH
    // transfer bits (see check_image_info in
    // third_party/skia/src/gpu/ganesh/vk/GrVkGpu.cpp), not just TRANSFER_DST.
    // Without TRANSFER_SRC, WrapBackendRenderTarget fails silently: it is an
    // internal Skia check, so validation layers say nothing.
    swapchain_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    swapchain_info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    swapchain_info.preTransform = caps.currentTransform;
    swapchain_info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    swapchain_info.presentMode = VK_PRESENT_MODE_FIFO_KHR;  // always available, with vsync.
    swapchain_info.clipped = VK_TRUE;

    VkResult result = vkCreateSwapchainKHR(device_, &swapchain_info, nullptr, &swapchain_);
    if (result != VK_SUCCESS) {
        log_vk_error("vkCreateSwapchainKHR", result);
        return false;
    }

    uint32_t actual_image_count = 0;
    vkGetSwapchainImagesKHR(device_, swapchain_, &actual_image_count, nullptr);
    std::vector<VkImage> raw_images(actual_image_count);
    vkGetSwapchainImagesKHR(device_, swapchain_, &actual_image_count, raw_images.data());

    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.queueFamilyIndex = queue_family_index_;
    VkSemaphoreCreateInfo spare_info{};
    spare_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    if (vkCreateCommandPool(device_, &pool_info, nullptr, &command_pool_) != VK_SUCCESS ||
        vkCreateSemaphore(device_, &spare_info, nullptr, &spare_semaphore_) != VK_SUCCESS) {
        return false;
    }

    images_.resize(actual_image_count);
    for (uint32_t i = 0; i < actual_image_count; ++i) {
        images_[i].image = raw_images[i];

        VkSemaphoreCreateInfo sem_info{};
        sem_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        vkCreateSemaphore(device_, &sem_info, nullptr, &images_[i].render_complete_semaphore);
        vkCreateSemaphore(device_, &sem_info, nullptr, &images_[i].acquired_semaphore);
        if (!record_transition(images_[i])) {
            return false;
        }

        GrVkImageInfo image_info{};
        image_info.fImage = raw_images[i];
        image_info.fImageTiling = VK_IMAGE_TILING_OPTIMAL;
        image_info.fImageLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        image_info.fFormat = chosen_format;
        image_info.fImageUsageFlags = swapchain_info.imageUsage;
        image_info.fSampleCount = 1;
        image_info.fLevelCount = 1;
        image_info.fCurrentQueueFamily = queue_family_index_;
        image_info.fSharingMode = VK_SHARING_MODE_EXCLUSIVE;

        images_[i].backend = GrBackendRenderTargets::MakeVk(width_, height_, image_info);
        images_[i].surface = SkSurfaces::WrapBackendRenderTarget(
            context_.get(), images_[i].backend, kTopLeft_GrSurfaceOrigin, color_type,
            /*colorSpace=*/nullptr, /*surfaceProps=*/nullptr);
        if (images_[i].surface == nullptr) {
            std::fprintf(stderr,
                         "[vellum::render::GpuContext] WrapBackendRenderTarget falló para la "
                         "imagen %u del swapchain\n",
                         i);
            return false;
        }
    }

    return true;
}

void GpuContext::destroy_swapchain() {
    if (device_ == VK_NULL_HANDLE) {
        return;
    }
    vkDeviceWaitIdle(device_);
    for (SwapchainImage& img : images_) {
        img.surface.reset();
        vkDestroySemaphore(device_, img.render_complete_semaphore, nullptr);
        vkDestroySemaphore(device_, img.acquired_semaphore, nullptr);
    }
    images_.clear();
    vkDestroySemaphore(device_, spare_semaphore_, nullptr);
    spare_semaphore_ = VK_NULL_HANDLE;
    vkDestroyCommandPool(device_, command_pool_, nullptr);  // releases the buffers
    command_pool_ = VK_NULL_HANDLE;
    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
        swapchain_ = VK_NULL_HANDLE;
    }
}

void GpuContext::destroy_all() {
    destroy_swapchain();

    context_.reset();

    if (device_ != VK_NULL_HANDLE) {
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
    }
    if (surface_khr_ != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(instance_, surface_khr_, nullptr);
        surface_khr_ = VK_NULL_HANDLE;
    }
#ifndef NDEBUG
    if (debug_messenger_ != VK_NULL_HANDLE) {
        auto destroy_messenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));
        if (destroy_messenger != nullptr) {
            destroy_messenger(instance_, debug_messenger_, nullptr);
        }
        debug_messenger_ = VK_NULL_HANDLE;
    }
#endif
    if (instance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }
    physical_device_ = VK_NULL_HANDLE;
}

SkSurface* GpuContext::begin_frame() {
    if (!valid()) {
        return nullptr;
    }
    // No swapchain (minimised, or recreation failed): try again.
    if (swapchain_ == VK_NULL_HANDLE || images_.empty() || !images_.back().surface) {
        destroy_swapchain();
        if (!create_swapchain()) {
            return nullptr;
        }
    }

    VkResult result = vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX, spare_semaphore_,
                                            VK_NULL_HANDLE, &current_image_index_);
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        destroy_swapchain();
        create_swapchain();
        return nullptr;  // the caller retries on the next frame.
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        log_vk_error("vkAcquireNextImageKHR", result);
        return nullptr;
    }

    // If this image has been acquired again, the wait on its previous semaphore is
    // over: it is free to be the spare one.
    SwapchainImage& current = images_.at(current_image_index_);
    std::swap(spare_semaphore_, current.acquired_semaphore);

    // The acquire wait and the layout change are chained at the colour stage. With
    // Skia's surface->wait() the barrier from UNDEFINED starts at TOP_OF_PIPE and
    // is not ordered after the acquire.
    const VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &current.acquired_semaphore;
    submit.pWaitDstStageMask = &wait_stage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &current.to_color;
    result = vkQueueSubmit(queue_, 1, &submit, VK_NULL_HANDLE);
    if (result != VK_SUCCESS) {
        log_vk_error("vkQueueSubmit", result);
        return nullptr;
    }
    GrBackendRenderTargets::SetVkImageLayout(&current.backend,
                                             VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    return current.surface.get();
}

// Records the transition to COLOR_ATTACHMENT once. Starting from UNDEFINED
// discards the previous content: every frame is painted whole.
bool GpuContext::record_transition(SwapchainImage& image) {
    VkCommandBufferAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocate.commandPool = command_pool_;
    allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocate.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(device_, &allocate, &image.to_color) != VK_SUCCESS) {
        return false;
    }
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT;
    vkBeginCommandBuffer(image.to_color, &begin);

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.dstAccessMask =
        VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image.image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(image.to_color, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1,
                         &barrier);
    return vkEndCommandBuffer(image.to_color) == VK_SUCCESS;
}

void GpuContext::wait_for_gpu() {
    if (valid()) {
        context_->flushAndSubmit(GrSyncCpu::kYes);
    }
}

std::string GpuContext::device_name() const {
    if (physical_device_ == VK_NULL_HANDLE) {
        return {};
    }
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical_device_, &properties);
    return properties.deviceName;
}

size_t GpuContext::resource_cache_bytes() const {
    size_t bytes = 0;
    if (valid()) {
        context_->getResourceCacheUsage(nullptr, &bytes);
    }
    return bytes;
}

void GpuContext::end_frame() {
    if (!valid()) {
        return;
    }

    SwapchainImage& current = images_.at(current_image_index_);
    GrBackendSemaphore signal_semaphore =
        GrBackendSemaphores::MakeVk(current.render_complete_semaphore);

    GrFlushInfo flush_info{};
    flush_info.fNumSemaphores = 1;
    flush_info.fSignalSemaphores = &signal_semaphore;
    skgpu::MutableTextureState present_state = skgpu::MutableTextureStates::MakeVulkan(
        VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, queue_family_index_);

    context_->flush(current.surface.get(), flush_info, &present_state);
    context_->submit();

    VkPresentInfoKHR present_info{};
    present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present_info.waitSemaphoreCount = 1;
    present_info.pWaitSemaphores = &current.render_complete_semaphore;
    present_info.swapchainCount = 1;
    present_info.pSwapchains = &swapchain_;
    present_info.pImageIndices = &current_image_index_;

    VkResult result = vkQueuePresentKHR(queue_, &present_info);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        destroy_swapchain();
        create_swapchain();
    } else if (result != VK_SUCCESS) {
        log_vk_error("vkQueuePresentKHR", result);
    }
}

}  // namespace vellum::render
