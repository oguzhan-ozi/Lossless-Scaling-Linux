#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <string>
#include <vector>

namespace ls {

struct VulkanImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

struct VulkanBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void* mapped = nullptr;
    VkDeviceSize size = 0;
};

class VulkanContext {
public:
    VulkanContext() = default;
    ~VulkanContext();

    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    bool init(const std::string& preferredGpu, bool requestFp16, bool enableSurfaceExtensions, std::string* errOut = nullptr);
    void shutdown();

    VkInstance instance() const { return m_instance; }
    VkPhysicalDevice physicalDevice() const { return m_physDevice; }
    VkDevice device() const { return m_device; }
    VkQueue queue() const { return m_queue; }
    uint32_t queueFamily() const { return m_queueFamily; }
    VkCommandPool commandPool() const { return m_cmdPool; }
    VkPipelineCache pipelineCache() const { return m_pipelineCache; }
    bool fp16Supported() const { return m_fp16Enabled; }
    std::string deviceName() const { return m_deviceName; }

    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props) const;

    bool createImage(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VulkanImage& out);
    void destroyImage(VulkanImage& img);

    bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, VulkanBuffer& out, bool hostMap = false);
    void destroyBuffer(VulkanBuffer& buf);

    VkSampler createSampler(VkFilter filter, VkSamplerAddressMode addrMode, VkBorderColor border = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK);
    VkShaderModule createShaderModule(const std::vector<uint8_t>& spv);

    VkCommandBuffer beginSingleTimeCommands();
    void endSingleTimeCommands(VkCommandBuffer cmd);

    static void cmdTransitionImage(
        VkCommandBuffer cmd,
        VulkanImage& img,
        VkImageLayout newLayout,
        VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
        VkPipelineStageFlags dstStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
        VkAccessFlags srcAccess = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT,
        VkAccessFlags dstAccess = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT
    );

    bool uploadRgba8(VulkanImage& img, const uint8_t* pixels, size_t byteSize);
    bool downloadRgba8(VulkanImage& img, std::vector<uint8_t>& outPixels);

    static std::vector<std::string> enumerateGpuNames();

private:
    VkInstance m_instance = VK_NULL_HANDLE;
    VkPhysicalDevice m_physDevice = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    VkQueue m_queue = VK_NULL_HANDLE;
    uint32_t m_queueFamily = 0;
    VkCommandPool m_cmdPool = VK_NULL_HANDLE;
    VkPipelineCache m_pipelineCache = VK_NULL_HANDLE;
    std::string m_pipelineCachePath;
    bool m_fp16Enabled = false;
    std::string m_deviceName;
};

} // namespace ls
