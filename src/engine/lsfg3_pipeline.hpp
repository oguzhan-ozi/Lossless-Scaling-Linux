#pragma once

#include "core/dll_loader.hpp"
#include "engine/vulkan_context.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ls {

struct Lsfg3Config {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t cropLeft = 0;
    uint32_t cropTop = 0;
    float flowScale = 1.0f;
    bool performanceMode = false;
    bool uiDetection = true;
    float uiThreshold = 0.5f;
    bool hdrSupport = false;
};

class Lsfg3Pipeline {
public:
    Lsfg3Pipeline() = default;
    ~Lsfg3Pipeline();

    Lsfg3Pipeline(const Lsfg3Pipeline&) = delete;
    Lsfg3Pipeline& operator=(const Lsfg3Pipeline&) = delete;

    bool init(VulkanContext& ctx, const DllShaders& dll, const Lsfg3Config& cfg, std::string* errOut = nullptr);
    void shutdown();

    bool initialized() const { return m_initialized; }
    uint32_t width() const { return m_cfg.width; }
    uint32_t height() const { return m_cfg.height; }
    float effectiveFlowScale() const { return m_effectiveFlowScale; }
    bool usingFp16() const { return m_usingFp16; }

    // Records frame preprocessing + feature pyramid (+ UI detection) for a new input image.
    bool pushFrame(VkCommandBuffer cmd, VkImageView inputView);

    // Records optical flow + frame synthesis at timestamp t in (0, 1).
    // Returns the VulkanImage holding the generated frame (layout = VK_IMAGE_LAYOUT_GENERAL, fragment-readable).
    VulkanImage& generateFrame(VkCommandBuffer cmd, float timestamp);

    // Convenience synchronous wrappers for testing / benchmarking.
    bool pushFrameSync(const VulkanImage& inputImg);
    bool generateFrameSync(float timestamp, VulkanImage*& outImg);

private:
    struct PassSpec {
        uint32_t spvId = 0;
        uint32_t numSamplers = 0; // bindings 16, 17
        uint32_t numInputs = 0;   // bindings 32..32+N-1
        uint32_t numOutputs = 0;  // bindings 48..48+M-1
        bool hasCb = false;       // binding 0 (VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC)
        VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
        VkPipelineLayout pipeLayout = VK_NULL_HANDLE;
        VkPipeline pipeline = VK_NULL_HANDLE;
    };

    struct BakedDispatch {
        VkPipeline pipeline = VK_NULL_HANDLE;
        VkPipelineLayout layout = VK_NULL_HANDLE;
        VkDescriptorSet set = VK_NULL_HANDLE;
        bool hasCb = false;
        bool barrierAfter = true;
        uint32_t cbLevel = 0;
        uint32_t gx = 1;
        uint32_t gy = 1;
    };

    struct alignas(16) ConstantBufferData {
        uint32_t inputOffset[2]{0, 0};
        uint32_t firstIter = 0;
        uint32_t firstIterS = 0;
        uint32_t advancedColorKind = 0;
        uint32_t hdrSupport = 0;
        float resolutionInvScale = 1.0f;
        float timestamp = 0.5f;
        float uiThreshold = 0.5f;
        uint32_t pad[3]{0, 0, 0};
    };

    enum PassSlot {
        PASS_COPY_IN = 0,
        PASS_MIPMAPS,
        PASS_GENERATE,
        PASS_PUSH_P3,
        PASS_PUSH_P4,
        PASS_PUSH_P5,
        PASS_PUSH_P6,
        PASS_COARSE_I,
        PASS_DELTA0,
        PASS_DELTA1,
        PASS_DELTA2,
        PASS_DELTA3,
        PASS_MID_I,
        PASS_EPS0,
        PASS_EPS1,
        PASS_EPS2,
        PASS_EPS3,
        PASS_FINE0,
        PASS_FINE1,
        PASS_FINE2,
        PASS_FINE3,
        PASS_UI0,
        PASS_UI1,
        PASS_UI2,
        PASS_UI3,
        PASS_UI4,
        PASS_COUNT
    };

    bool createPass(PassSlot slot, uint32_t spvId, uint32_t numSamplers, uint32_t numInputs,
                    uint32_t numOutputs, bool hasCb, const DllShaders& dll, std::string* errOut);
    void destroyPasses();

    VkDescriptorSet allocAndWriteStaticSet(
        const PassSpec& p,
        const VkSampler* samplers,
        const VkImageView* inputs,
        const VkImageView* outputs
    );

    bool bakePass(
        std::vector<BakedDispatch>& target,
        PassSlot slot,
        uint32_t cbLevel,
        const VkSampler* samplers,
        const VkImageView* inputs,
        const VkImageView* outputs,
        uint32_t gx,
        uint32_t gy,
        bool barrierAfter = true
    );

    bool buildBakedGraphs();

    void execBakedList(
        VkCommandBuffer cmd,
        const std::vector<BakedDispatch>& list,
        uint32_t ringSlot,
        VkPipeline& lastPipeline
    ) const;

    ConstantBufferData* cbPtr(uint32_t ringSlot, uint32_t lvl) const;
    uint32_t cbDynOffset(uint32_t ringSlot, uint32_t lvl) const;

    static void cmdComputeBarrier(VkCommandBuffer cmd);

    VulkanContext* m_ctx = nullptr;
    Lsfg3Config m_cfg{};
    bool m_initialized = false;
    bool m_usingFp16 = false;
    float m_effectiveFlowScale = 1.0f;

    uint32_t m_flowW = 0;
    uint32_t m_flowH = 0;
    uint32_t m_numMipLevels = 6;
    uint32_t m_numSLevels = 4;
    uint32_t m_featChannels = 4;

    uint32_t m_bufIdx = 0;   // 0..1 ping-pong for preprocessed_input
    uint32_t m_frameIdx = 0; // 0..2 ring for feat_pyramid
    uint32_t m_outIdx = 0;   // 0..3 ring for output

    std::array<PassSpec, PASS_COUNT> m_passes{};

    VkSampler m_sampBorderBlack = VK_NULL_HANDLE;
    VkSampler m_sampBorderWhite = VK_NULL_HANDLE;
    VkSampler m_sampClamp = VK_NULL_HANDLE;

    static constexpr uint32_t kPoolRing = 8;
    uint32_t m_poolRingIdx = 0;
    uint32_t m_cbStride = 256;
    VulkanBuffer m_cbRing; // kPoolRing * m_numMipLevels * m_cbStride

    VulkanImage m_dummyR8;
    VulkanImage m_dummyRgba16f;

    std::array<VulkanImage, 2> m_preprocessed;
    std::array<VulkanImage, 7> m_mipmaps;
    std::vector<VulkanImage> m_featPyramid; // [3 * 4 * numMipLevels]
    std::vector<VulkanImage> m_alpha;       // [4 * numMipLevels]
    std::vector<VulkanImage> m_beta;        // [8 * numMipLevels]
    std::vector<VulkanImage> m_betaB;       // [8 * numSLevels] for parallel Flow A / Flow B
    std::array<VulkanImage, 6> m_uiMask;
    std::vector<VulkanImage> m_flowA;       // numMipLevels
    std::vector<VulkanImage> m_flowB;       // numSLevels
    std::vector<VulkanImage> m_flowC;       // numSLevels
    std::array<VulkanImage, 4> m_output;    // 4-frame output ring for lock-free sampling

    VkDescriptorPool m_staticPool = VK_NULL_HANDLE;
    std::array<std::array<VkDescriptorSet, 2>, kPoolRing> m_copyInSets{};
    std::array<std::array<VkImageView, 2>, kPoolRing> m_lastInputView{};
    std::array<std::array<std::vector<BakedDispatch>, 3>, 2> m_bakedPush; // [bufIdx][frameIdx]
    std::array<std::vector<BakedDispatch>, 3> m_bakedFlow;                // [frameIdx]
    std::array<std::array<BakedDispatch, 4>, 2> m_bakedGenerate;          // [bufIdx][outIdx]
};

} // namespace ls
