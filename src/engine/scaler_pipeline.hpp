#pragma once

#include "core/config.hpp"
#include "engine/vulkan_context.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace ls {

struct ScalerOutputParams {
    uint32_t outW = 1920;
    uint32_t outH = 1080;
    int capturedFps = 0;
    int outputFps = 0;
};

class ScalerPipeline {
public:
    ScalerPipeline() = default;
    ~ScalerPipeline();

    bool init(VulkanContext& ctx, uint32_t outW, uint32_t outH, const Profile& profile, std::string* errOut = nullptr);
    void shutdown();

    void updateProfile(const Profile& profile) { m_profile = profile; }

    // Runs upscaler (and optional FPS HUD) into m_outputImg, leaving it in VK_IMAGE_LAYOUT_GENERAL.
    VulkanImage& run(VkCommandBuffer cmd, const VulkanImage& inputImg, int capturedFps, int outputFps);

private:
    struct alignas(16) ScalerPush {
        int32_t srcSize[2];
        int32_t cropOffset[2];
        int32_t cropSize[2];
        int32_t dstRectPos[2];
        int32_t dstRectSize[2];
        int32_t outFullSize[2];
        int32_t scalingType;
        float sharpness;
        int32_t flags;
    };

    struct alignas(16) HudPush {
        int32_t capturedFps;
        int32_t outputFps;
        int32_t scale;
        int32_t pad;
    };

    static std::vector<uint8_t> loadQrcSpv(const char* path);
    static int scalingTypeToId(const QString& type);
    static int anime4kSizeToId(const QString& sz);

    VulkanContext* m_ctx = nullptr;
    Profile m_profile{};
    uint32_t m_outW = 0;
    uint32_t m_outH = 0;

    VkSampler m_sampler = VK_NULL_HANDLE;

    VkDescriptorSetLayout m_scaleDsl = VK_NULL_HANDLE;
    VkPipelineLayout m_scalePipeLayout = VK_NULL_HANDLE;
    VkPipeline m_scalePipeline = VK_NULL_HANDLE;

    VkDescriptorSetLayout m_hudDsl = VK_NULL_HANDLE;
    VkPipelineLayout m_hudPipeLayout = VK_NULL_HANDLE;
    VkPipeline m_hudPipeline = VK_NULL_HANDLE;

    static constexpr uint32_t kDescRing = 4;
    VkDescriptorPool m_descPool = VK_NULL_HANDLE;
    VkDescriptorSet m_scaleSets[kDescRing]{};
    VkDescriptorSet m_hudSets[kDescRing]{};
    uint32_t m_ringIdx = 0;

    VulkanImage m_outputImgs[kDescRing]{};
    bool m_initialized = false;
};

} // namespace ls
