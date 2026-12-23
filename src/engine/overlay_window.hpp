#pragma once

#include "engine/vulkan_context.hpp"

#include <QString>
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ls {

class OverlayWindow {
public:
    OverlayWindow() = default;
    ~OverlayWindow();

    OverlayWindow(const OverlayWindow&) = delete;
    OverlayWindow& operator=(const OverlayWindow&) = delete;

    bool init(VulkanContext& ctx, int x, int y, uint32_t w, uint32_t h, const QString& syncMode,
              int maxFrameLatency, std::string* errOut = nullptr);
    void shutdown();

    void pumpEvents();
    void setHudStats(int capturedFps, int outputFps, bool drawFps);
    // Shows only shownRect of the image, drawn at imageOffset (fractions of the overlay)
    void setPlacement(const std::array<float, 2>& imageOffset, const std::array<float, 4>& shownRect);
    bool presentImage(const VulkanImage& img);
    // Records compute passes directly into the frame's command buffer (wait only on in-flight fence)
    // and presents the returned image in a single submission without vkQueueWaitIdle.
    bool renderAndPresent(const std::function<const VulkanImage&(VkCommandBuffer, uint32_t frameSlot)>& recordComputeFn);

    double lastCpuRecordUs() const { return m_lastCpuRecordUs; }
    uint32_t maxInFlight() const { return m_frameCount; }
    uint32_t width() const { return m_width; }
    uint32_t height() const { return m_height; }

private:
    bool createX11Overlay(int x, int y, uint32_t w, uint32_t h, std::string* errOut);
    bool createSwapchainAndPipeline(const QString& syncMode, int maxFrameLatency, std::string* errOut);

    VulkanContext* m_ctx = nullptr;
    void* m_xDisplay = nullptr; // Display*
    unsigned long m_xWindow = 0;
    unsigned long m_xColormap = 0;

    uint32_t m_width = 0;
    uint32_t m_height = 0;

    VkSurfaceKHR m_surface = VK_NULL_HANDLE;
    VkSwapchainKHR m_swapchain = VK_NULL_HANDLE;
    VkFormat m_swapFormat = VK_FORMAT_B8G8R8A8_UNORM;
    std::vector<VkImage> m_swapImages;
    std::vector<VkImageView> m_swapViews;
    std::vector<VkFramebuffer> m_framebuffers;

    VkRenderPass m_renderPass = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_dsl = VK_NULL_HANDLE;
    VkPipelineLayout m_pipeLayout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    VkSampler m_sampler = VK_NULL_HANDLE;
    VkDescriptorPool m_descPool = VK_NULL_HANDLE;

    static constexpr uint32_t kMaxFrames = 3;
    uint32_t m_frameCount = 2;
    uint32_t m_curFrame = 0;
    VkCommandBuffer m_cmds[kMaxFrames]{};
    VkSemaphore m_imgAvail[kMaxFrames]{};
    VkSemaphore m_renderDone[kMaxFrames]{};
    VkFence m_inFlight[kMaxFrames]{};
    VkDescriptorSet m_descSets[kMaxFrames]{};
    VkImageView m_boundViews[kMaxFrames]{};

    struct alignas(16) PresentHudPush {
        uint32_t packedChars = 0; // 4-bit glyph index per char (max 8 chars: "XXX/YYY")
        int32_t charCount = 0;
        int32_t hudScale = 2;
        int32_t drawFps = 0;
        float imageOffset[2] = {0.0f, 0.0f}; // where the image starts, as a fraction of the overlay
        float pad[2] = {};
        float shownRect[4] = {0.0f, 0.0f, 1.0f, 1.0f}; // left, top, right, bottom; fully transparent outside
    } m_hudPush{};
    double m_lastCpuRecordUs = 0.0;

    bool m_initialized = false;
};

} // namespace ls
