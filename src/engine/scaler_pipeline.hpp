#pragma once

#include "core/config.hpp"
#include "engine/vulkan_context.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace ls {

class ScalerPipeline {
public:
    ScalerPipeline() = default;
    ~ScalerPipeline();

    bool init(VulkanContext& ctx, uint32_t outW, uint32_t outH, const Profile& profile, std::string* errOut = nullptr);
    void shutdown();

    void updateProfile(const Profile& profile) { m_profile = profile; }

    // Runs the upscaler (and the sharpening pass of types that have one) into m_outputImg, leaving it in VK_IMAGE_LAYOUT_GENERAL.
    VulkanImage& run(VkCommandBuffer cmd, const VulkanImage& inputImg);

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

    static std::vector<uint8_t> loadQrcSpv(const char* path);
    void writeSet(VkDescriptorSet set, const VulkanImage& in, const VulkanImage& out);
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

    VkPipeline m_sharpenPipeline = VK_NULL_HANDLE; // same layout as the scaler

    static constexpr uint32_t kDescRing = 4;
    VkDescriptorPool m_descPool = VK_NULL_HANDLE;
    VkDescriptorSet m_scaleSets[kDescRing]{};
    VkDescriptorSet m_sharpenSets[kDescRing]{};
    uint32_t m_ringIdx = 0;

    VulkanImage m_outputImgs[kDescRing]{};
    VulkanImage m_scaledImg{}; // between the two passes
    bool m_initialized = false;
};

} // namespace ls
