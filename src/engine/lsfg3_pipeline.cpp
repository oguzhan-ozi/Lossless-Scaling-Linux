#include "engine/lsfg3_pipeline.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ls {

namespace {

inline uint32_t divCeil(uint32_t a, uint32_t b) {
    return (a + b - 1) / b;
}

inline uint32_t ceilHalf(uint32_t v) {
    return (v + 1u) / 2u;
}

inline uint32_t ceilQuarter(uint32_t v) {
    return ceilHalf(ceilHalf(v));
}

} // namespace

Lsfg3Pipeline::~Lsfg3Pipeline() {
    shutdown();
}

Lsfg3Pipeline::ConstantBufferData* Lsfg3Pipeline::cbPtr(uint32_t ringSlot, uint32_t lvl) const {
    const size_t offset = (static_cast<size_t>(ringSlot) * m_numMipLevels + lvl) * m_cbStride;
    return reinterpret_cast<ConstantBufferData*>(static_cast<uint8_t*>(m_cbRing.mapped) + offset);
}

uint32_t Lsfg3Pipeline::cbDynOffset(uint32_t ringSlot, uint32_t lvl) const {
    return (ringSlot * m_numMipLevels + lvl) * m_cbStride;
}

bool Lsfg3Pipeline::createPass(
    PassSlot slot,
    uint32_t spvId,
    uint32_t numSamplers,
    uint32_t numInputs,
    uint32_t numOutputs,
    bool hasCb,
    const DllShaders& dll,
    std::string* errOut
) {
    if (!dll.hasSpirv(spvId)) {
        if (errOut) *errOut = "Missing SPIR-V shader ID " + std::to_string(spvId);
        return false;
    }

    PassSpec& p = m_passes[slot];
    p.spvId = spvId;
    p.numSamplers = numSamplers;
    p.numInputs = numInputs;
    p.numOutputs = numOutputs;
    p.hasCb = hasCb;

    std::vector<VkDescriptorSetLayoutBinding> bindings;
    if (hasCb) {
        VkDescriptorSetLayoutBinding b{};
        b.binding = 0;
        b.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        b.descriptorCount = 1;
        b.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings.push_back(b);
    }
    for (uint32_t i = 0; i < numSamplers; ++i) {
        VkDescriptorSetLayoutBinding b{};
        b.binding = 16 + i;
        b.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        b.descriptorCount = 1;
        b.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings.push_back(b);
    }
    for (uint32_t i = 0; i < numInputs; ++i) {
        VkDescriptorSetLayoutBinding b{};
        b.binding = 32 + i;
        b.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        b.descriptorCount = 1;
        b.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings.push_back(b);
    }
    for (uint32_t i = 0; i < numOutputs; ++i) {
        VkDescriptorSetLayoutBinding b{};
        b.binding = 48 + i;
        b.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        b.descriptorCount = 1;
        b.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings.push_back(b);
    }

    VkDescriptorSetLayoutCreateInfo dslci{};
    dslci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslci.bindingCount = static_cast<uint32_t>(bindings.size());
    dslci.pBindings = bindings.data();
    if (vkCreateDescriptorSetLayout(m_ctx->device(), &dslci, nullptr, &p.dsl) != VK_SUCCESS) {
        if (errOut) *errOut = "vkCreateDescriptorSetLayout failed for shader " + std::to_string(spvId);
        return false;
    }

    VkPipelineLayoutCreateInfo plci{};
    plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plci.setLayoutCount = 1;
    plci.pSetLayouts = &p.dsl;
    if (vkCreatePipelineLayout(m_ctx->device(), &plci, nullptr, &p.pipeLayout) != VK_SUCCESS) {
        if (errOut) *errOut = "vkCreatePipelineLayout failed for shader " + std::to_string(spvId);
        return false;
    }

    VkShaderModule mod = m_ctx->createShaderModule(dll.getSpirv(spvId));
    if (mod == VK_NULL_HANDLE) {
        if (errOut) *errOut = "vkCreateShaderModule failed for shader " + std::to_string(spvId);
        return false;
    }

    VkComputePipelineCreateInfo cpci{};
    cpci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cpci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cpci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cpci.stage.module = mod;
    cpci.stage.pName = "main";
    cpci.layout = p.pipeLayout;

    VkResult res = vkCreateComputePipelines(m_ctx->device(), m_ctx->pipelineCache(), 1, &cpci, nullptr, &p.pipeline);
    vkDestroyShaderModule(m_ctx->device(), mod, nullptr);
    if (res != VK_SUCCESS) {
        if (errOut) *errOut = "vkCreateComputePipelines failed for shader " + std::to_string(spvId);
        return false;
    }
    return true;
}

void Lsfg3Pipeline::destroyPasses() {
    if (!m_ctx || m_ctx->device() == VK_NULL_HANDLE) return;
    VkDevice dev = m_ctx->device();
    for (auto& p : m_passes) {
        if (p.pipeline != VK_NULL_HANDLE) vkDestroyPipeline(dev, p.pipeline, nullptr);
        if (p.pipeLayout != VK_NULL_HANDLE) vkDestroyPipelineLayout(dev, p.pipeLayout, nullptr);
        if (p.dsl != VK_NULL_HANDLE) vkDestroyDescriptorSetLayout(dev, p.dsl, nullptr);
        p = {};
    }
}

bool Lsfg3Pipeline::init(VulkanContext& ctx, const DllShaders& dll, const Lsfg3Config& cfg, std::string* errOut) {
    shutdown();
    m_ctx = &ctx;
    m_cfg = cfg;
    if (!dll.valid) {
        if (errOut) *errOut = "Invalid DLL shaders";
        return false;
    }
    if (cfg.width < 128 || cfg.height < 128) {
        if (errOut) *errOut = "Input resolution too small for LSFG3 (min 128x128)";
        return false;
    }

    m_usingFp16 = ctx.fp16Supported();
    const uint32_t spvOffset = m_usingFp16 ? 0u : 49u;

    float fs = std::clamp(cfg.flowScale, 0.25f, 1.0f);
    m_flowW = static_cast<uint32_t>(std::lround(cfg.width * fs));
    m_flowH = static_cast<uint32_t>(std::lround(cfg.height * fs));
    m_numMipLevels = (m_flowH > 512u) ? 7u : 6u;
    m_numSLevels = 4u;

    const uint32_t coarseDiv = 1u << 5;
    if ((ceilQuarter(m_flowW) / coarseDiv) < 1u || (ceilQuarter(m_flowH) / coarseDiv) < 1u) {
        const double minDim = 128.0;
        double minScale = std::max(minDim / cfg.width, minDim / cfg.height);
        fs = static_cast<float>(std::ceil(minScale * 100.0) / 100.0);
        fs = std::clamp(fs, 0.25f, 1.0f);
        m_flowW = static_cast<uint32_t>(std::lround(cfg.width * fs));
        m_flowH = static_cast<uint32_t>(std::lround(cfg.height * fs));
        m_numMipLevels = (m_flowH > 512u) ? 7u : 6u;
    }
    m_effectiveFlowScale = fs;
    m_featChannels = cfg.performanceMode ? 2u : 4u;

    m_sampBorderBlack = ctx.createSampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK);
    m_sampBorderWhite = ctx.createSampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE);
    m_sampClamp = ctx.createSampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);

    const bool perf = cfg.performanceMode;
    auto ok = true;
    ok &= createPass(PASS_COPY_IN,  303 + spvOffset, 0, 1, 1, true,  dll, errOut);
    ok &= createPass(PASS_MIPMAPS,  304 + spvOffset, 1, 1, 7, true,  dll, errOut);
    ok &= createPass(PASS_GENERATE, 305 + spvOffset, 2, 5, 1, true,  dll, errOut);

    if (!perf) {
        ok &= createPass(PASS_PUSH_P3,  316 + spvOffset, 1,  1, 2, false, dll, errOut);
        ok &= createPass(PASS_PUSH_P4,  317 + spvOffset, 1,  2, 2, false, dll, errOut);
        ok &= createPass(PASS_PUSH_P5,  318 + spvOffset, 1,  2, 4, false, dll, errOut);
        ok &= createPass(PASS_PUSH_P6,  319 + spvOffset, 1,  4, 4, false, dll, errOut);

        ok &= createPass(PASS_COARSE_I, 306 + spvOffset, 2,  9, 3, true,  dll, errOut);
        ok &= createPass(PASS_DELTA0,   308 + spvOffset, 1,  3, 4, false, dll, errOut);
        ok &= createPass(PASS_DELTA1,   309 + spvOffset, 1,  4, 4, false, dll, errOut);
        ok &= createPass(PASS_DELTA2,   310 + spvOffset, 1,  4, 4, false, dll, errOut);
        ok &= createPass(PASS_DELTA3,   311 + spvOffset, 2,  6, 1, true,  dll, errOut);

        ok &= createPass(PASS_MID_I,    307 + spvOffset, 2, 10, 2, true,  dll, errOut);
        ok &= createPass(PASS_EPS0,     312 + spvOffset, 1,  3, 4, false, dll, errOut);
        ok &= createPass(PASS_EPS1,     313 + spvOffset, 1,  4, 4, false, dll, errOut);
        ok &= createPass(PASS_EPS2,     314 + spvOffset, 1,  4, 4, false, dll, errOut);
        ok &= createPass(PASS_EPS3,     315 + spvOffset, 2,  6, 1, true,  dll, errOut);

        ok &= createPass(PASS_FINE0,    320 + spvOffset, 1,  2, 2, false, dll, errOut);
        ok &= createPass(PASS_FINE1,    321 + spvOffset, 1,  2, 2, false, dll, errOut);
        ok &= createPass(PASS_FINE2,    322 + spvOffset, 1,  2, 2, false, dll, errOut);
        ok &= createPass(PASS_FINE3,    323 + spvOffset, 2,  3, 1, true,  dll, errOut);

        ok &= createPass(PASS_UI0,      324 + spvOffset, 1, 12, 2, false, dll, errOut);
        ok &= createPass(PASS_UI1,      325 + spvOffset, 1,  2, 2, false, dll, errOut);
        ok &= createPass(PASS_UI2,      326 + spvOffset, 1,  2, 2, false, dll, errOut);
        ok &= createPass(PASS_UI3,      327 + spvOffset, 1,  2, 2, false, dll, errOut);
        ok &= createPass(PASS_UI4,      328 + spvOffset, 1,  2, 6, true,  dll, errOut);
    } else {
        ok &= createPass(PASS_PUSH_P3,  339 + spvOffset, 1, 1, 1, false, dll, errOut);
        ok &= createPass(PASS_PUSH_P4,  340 + spvOffset, 1, 1, 1, false, dll, errOut);
        ok &= createPass(PASS_PUSH_P5,  341 + spvOffset, 1, 1, 2, false, dll, errOut);
        ok &= createPass(PASS_PUSH_P6,  342 + spvOffset, 1, 2, 2, false, dll, errOut);

        ok &= createPass(PASS_COARSE_I, 329 + spvOffset, 2, 5, 3, true,  dll, errOut);
        ok &= createPass(PASS_DELTA0,   331 + spvOffset, 1, 3, 2, false, dll, errOut);
        ok &= createPass(PASS_DELTA1,   332 + spvOffset, 1, 2, 2, false, dll, errOut);
        ok &= createPass(PASS_DELTA2,   333 + spvOffset, 1, 2, 2, false, dll, errOut);
        ok &= createPass(PASS_DELTA3,   334 + spvOffset, 2, 4, 1, true,  dll, errOut);

        ok &= createPass(PASS_MID_I,    330 + spvOffset, 2, 6, 1, true,  dll, errOut);
        ok &= createPass(PASS_EPS0,     335 + spvOffset, 1, 3, 2, false, dll, errOut);
        ok &= createPass(PASS_EPS1,     336 + spvOffset, 1, 2, 2, false, dll, errOut);
        ok &= createPass(PASS_EPS2,     337 + spvOffset, 1, 2, 2, false, dll, errOut);
        ok &= createPass(PASS_EPS3,     338 + spvOffset, 2, 4, 1, true,  dll, errOut);

        ok &= createPass(PASS_FINE0,    343 + spvOffset, 1, 1, 1, false, dll, errOut);
        ok &= createPass(PASS_FINE1,    344 + spvOffset, 1, 1, 1, false, dll, errOut);
        ok &= createPass(PASS_FINE2,    345 + spvOffset, 1, 1, 1, false, dll, errOut);
        ok &= createPass(PASS_FINE3,    346 + spvOffset, 2, 2, 1, true,  dll, errOut);

        ok &= createPass(PASS_UI0,      347 + spvOffset, 1, 6, 2, false, dll, errOut);
        ok &= createPass(PASS_UI1,      348 + spvOffset, 1, 2, 2, false, dll, errOut);
        ok &= createPass(PASS_UI2,      349 + spvOffset, 1, 2, 2, false, dll, errOut);
        ok &= createPass(PASS_UI3,      350 + spvOffset, 1, 2, 2, false, dll, errOut);
        ok &= createPass(PASS_UI4,      351 + spvOffset, 1, 2, 6, true,  dll, errOut);
    }

    if (!ok) {
        shutdown();
        return false;
    }

    // Dynamic UBO ring sized cleanly for alignment
    VkPhysicalDeviceProperties devProps{};
    vkGetPhysicalDeviceProperties(ctx.physicalDevice(), &devProps);
    const VkDeviceSize align = std::max<VkDeviceSize>(256, devProps.limits.minUniformBufferOffsetAlignment);
    m_cbStride = static_cast<uint32_t>(((sizeof(ConstantBufferData) + align - 1) / align) * align);
    const VkDeviceSize cbTotalBytes = static_cast<VkDeviceSize>(kPoolRing) * m_numMipLevels * m_cbStride;

    // Prefer VRAM-resident ReBAR host-visible memory so all 70+ compute dispatches read CB from GPU L2/VRAM
    const bool cbOk =
        ctx.createBuffer(cbTotalBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                         VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                         m_cbRing, true) ||
        ctx.createBuffer(cbTotalBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                         m_cbRing, true);
    if (!cbOk) {
        if (errOut) *errOut = "Failed to create LSFG3 dynamic UBO ring";
        shutdown();
        return false;
    }

    for (uint32_t slot = 0; slot < kPoolRing; ++slot) {
        for (uint32_t lvl = 0; lvl < m_numMipLevels; ++lvl) {
            ConstantBufferData initCb{};
            initCb.inputOffset[0] = cfg.cropLeft;
            initCb.inputOffset[1] = cfg.cropTop;
            initCb.firstIter = (lvl == m_numMipLevels - 1) ? 1u : 0u;
            initCb.firstIterS = (lvl == m_numSLevels - 1) ? 1u : 0u;
            initCb.advancedColorKind = 0;
            initCb.hdrSupport = cfg.hdrSupport ? 1u : 0u;
            initCb.resolutionInvScale = 1.0f / m_effectiveFlowScale;
            initCb.timestamp = 0.5f;
            initCb.uiThreshold = cfg.uiThreshold;
            *cbPtr(slot, lvl) = initCb;
        }
    }

    const VkImageUsageFlags rwUsage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    ok &= ctx.createImage(1, 1, VK_FORMAT_R8_UNORM, rwUsage, m_dummyR8);
    ok &= ctx.createImage(1, 1, VK_FORMAT_R16G16B16A16_SFLOAT, rwUsage, m_dummyRgba16f);

    // Must stay RGBA32F: shader 303/352 (COPY_IN) declares its storage image as Rgba32f in SPIR-V,
    // and Vulkan requires the bound view format to match a declared storage image format.
    for (int i = 0; i < 2; ++i) {
        ok &= ctx.createImage(cfg.width, cfg.height, VK_FORMAT_R32G32B32A32_SFLOAT, rwUsage, m_preprocessed[i]);
    }
    for (int i = 0; i < 4; ++i) {
        ok &= ctx.createImage(cfg.width, cfg.height, VK_FORMAT_R8G8B8A8_UNORM, rwUsage, m_output[i]);
    }
    for (uint32_t i = 0; i < 7; ++i) {
        uint32_t mw = std::max(1u, m_flowW >> i);
        uint32_t mh = std::max(1u, m_flowH >> i);
        ok &= ctx.createImage(mw, mh, VK_FORMAT_R8_UNORM, rwUsage, m_mipmaps[i]);
    }

    m_featPyramid.resize(3 * 4 * m_numMipLevels);
    m_alpha.resize(4 * m_numMipLevels);
    m_beta.resize(8 * m_numMipLevels);
    m_betaB.resize(8 * m_numSLevels);
    m_flowA.resize(m_numMipLevels);
    m_flowB.resize(m_numSLevels);
    m_flowC.resize(m_numSLevels);

    for (uint32_t lvl = 0; lvl < m_numMipLevels; ++lvl) {
        uint32_t mw = std::max(1u, m_flowW >> lvl);
        uint32_t mh = std::max(1u, m_flowH >> lvl);
        uint32_t hw = std::max(1u, ceilHalf(mw));
        uint32_t hh = std::max(1u, ceilHalf(mh));
        uint32_t qw = std::max(1u, ceilQuarter(mw));
        uint32_t qh = std::max(1u, ceilQuarter(mh));

        for (uint32_t f = 0; f < 3; ++f) {
            for (uint32_t ch = 0; ch < m_featChannels; ++ch) {
                ok &= ctx.createImage(qw, qh, VK_FORMAT_R8G8B8A8_UNORM, rwUsage,
                                      m_featPyramid[(f * 4 + ch) * m_numMipLevels + lvl]);
            }
        }
        const uint32_t alphaCh = perf ? 2u : 4u;
        for (uint32_t ch = 0; ch < alphaCh; ++ch) {
            ok &= ctx.createImage(hw, hh, VK_FORMAT_R8G8B8A8_UNORM, rwUsage, m_alpha[ch * m_numMipLevels + lvl]);
        }
        const uint32_t betaCh = perf ? 5u : 8u;
        for (uint32_t ch = 0; ch < betaCh; ++ch) {
            ok &= ctx.createImage(qw, qh, VK_FORMAT_R8G8B8A8_UNORM, rwUsage, m_beta[ch * m_numMipLevels + lvl]);
        }
        ok &= ctx.createImage(qw, qh, VK_FORMAT_R16G16B16A16_SFLOAT, rwUsage, m_flowA[lvl]);
    }

    for (uint32_t lvl = 0; lvl < m_numSLevels; ++lvl) {
        uint32_t mw = std::max(1u, m_flowW >> lvl);
        uint32_t mh = std::max(1u, m_flowH >> lvl);
        uint32_t qw = std::max(1u, ceilQuarter(mw));
        uint32_t qh = std::max(1u, ceilQuarter(mh));
        const uint32_t betaCh = perf ? 5u : 8u;
        for (uint32_t ch = 0; ch < betaCh; ++ch) {
            ok &= ctx.createImage(qw, qh, VK_FORMAT_R8G8B8A8_UNORM, rwUsage, m_betaB[ch * m_numSLevels + lvl]);
        }
        ok &= ctx.createImage(qw, qh, VK_FORMAT_R16G16B16A16_SFLOAT, rwUsage, m_flowB[lvl]);
        ok &= ctx.createImage(qw, qh, VK_FORMAT_R16G16B16A16_SFLOAT, rwUsage, m_flowC[lvl]);
    }

    for (uint32_t i = 0; i < 6; ++i) {
        uint32_t mw = std::max(1u, m_flowW >> i);
        uint32_t mh = std::max(1u, m_flowH >> i);
        uint32_t qw = std::max(1u, ceilQuarter(mw));
        uint32_t qh = std::max(1u, ceilQuarter(mh));
        ok &= ctx.createImage(qw, qh, VK_FORMAT_R8_UNORM, rwUsage, m_uiMask[i]);
    }

    if (!ok) {
        if (errOut) *errOut = "Failed to allocate LSFG3 intermediate Vulkan images";
        shutdown();
        return false;
    }

    // One static descriptor pool holding all pre-baked descriptor sets (zero per-frame resets/allocs)
    std::array<VkDescriptorPoolSize, 4> poolSizes{{
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1024},
        {VK_DESCRIPTOR_TYPE_SAMPLER, 4096},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 8192},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4096}
    }};
    VkDescriptorPoolCreateInfo dpci{};
    dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpci.maxSets = 2048;
    dpci.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    dpci.pPoolSizes = poolSizes.data();
    if (vkCreateDescriptorPool(ctx.device(), &dpci, nullptr, &m_staticPool) != VK_SUCCESS) {
        if (errOut) *errOut = "vkCreateDescriptorPool failed";
        shutdown();
        return false;
    }

    // Clear all images to zero in GENERAL layout once
    VkCommandBuffer cmd = ctx.beginSingleTimeCommands();
    VkClearColorValue zero{};
    zero.float32[0] = 0.0f; zero.float32[1] = 0.0f; zero.float32[2] = 0.0f; zero.float32[3] = 0.0f;
    VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    auto initImg = [&](VulkanImage& im) {
        if (im.image == VK_NULL_HANDLE) return;
        VulkanContext::cmdTransitionImage(cmd, im, VK_IMAGE_LAYOUT_GENERAL,
                                          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                          0, VK_ACCESS_TRANSFER_WRITE_BIT);
        vkCmdClearColorImage(cmd, im.image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &range);
    };
    initImg(m_dummyR8);
    initImg(m_dummyRgba16f);
    for (auto& im : m_preprocessed) initImg(im);
    for (auto& im : m_mipmaps) initImg(im);
    for (auto& im : m_featPyramid) initImg(im);
    for (auto& im : m_alpha) initImg(im);
    for (auto& im : m_beta) initImg(im);
    for (auto& im : m_betaB) initImg(im);
    for (auto& im : m_uiMask) initImg(im);
    for (auto& im : m_flowA) initImg(im);
    for (auto& im : m_flowB) initImg(im);
    for (auto& im : m_flowC) initImg(im);
    for (auto& im : m_output) initImg(im);

    VkMemoryBarrier mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &mb, 0, nullptr, 0, nullptr);
    ctx.endSingleTimeCommands(cmd);

    if (!buildBakedGraphs()) {
        if (errOut) *errOut = "Failed to bake static LSFG3 descriptor graphs";
        shutdown();
        return false;
    }

    m_bufIdx = 0;
    m_frameIdx = 0;
    m_outIdx = 0;
    m_poolRingIdx = 0;
    m_initialized = true;
    return true;
}

void Lsfg3Pipeline::shutdown() {
    if (!m_ctx || m_ctx->device() == VK_NULL_HANDLE) {
        m_initialized = false;
        return;
    }
    VkDevice dev = m_ctx->device();
    vkDeviceWaitIdle(dev);

    for (auto& a : m_bakedPush) {
        for (auto& v : a) v.clear();
    }
    for (auto& v : m_bakedFlow) v.clear();
    m_bakedGenerate = {};
    m_copyInSets = {};
    m_lastInputView = {};

    if (m_staticPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(dev, m_staticPool, nullptr);
        m_staticPool = VK_NULL_HANDLE;
    }

    auto destroyVec = [&](std::vector<VulkanImage>& v) {
        for (auto& im : v) m_ctx->destroyImage(im);
        v.clear();
    };
    m_ctx->destroyImage(m_dummyR8);
    m_ctx->destroyImage(m_dummyRgba16f);
    for (auto& im : m_preprocessed) m_ctx->destroyImage(im);
    for (auto& im : m_mipmaps) m_ctx->destroyImage(im);
    destroyVec(m_featPyramid);
    destroyVec(m_alpha);
    destroyVec(m_beta);
    destroyVec(m_betaB);
    for (auto& im : m_uiMask) m_ctx->destroyImage(im);
    destroyVec(m_flowA);
    destroyVec(m_flowB);
    destroyVec(m_flowC);
    for (auto& im : m_output) m_ctx->destroyImage(im);

    m_ctx->destroyBuffer(m_cbRing);
    destroyPasses();

    if (m_sampBorderBlack != VK_NULL_HANDLE) { vkDestroySampler(dev, m_sampBorderBlack, nullptr); m_sampBorderBlack = VK_NULL_HANDLE; }
    if (m_sampBorderWhite != VK_NULL_HANDLE) { vkDestroySampler(dev, m_sampBorderWhite, nullptr); m_sampBorderWhite = VK_NULL_HANDLE; }
    if (m_sampClamp != VK_NULL_HANDLE) { vkDestroySampler(dev, m_sampClamp, nullptr); m_sampClamp = VK_NULL_HANDLE; }

    m_initialized = false;
    m_ctx = nullptr;
}

VkDescriptorSet Lsfg3Pipeline::allocAndWriteStaticSet(
    const PassSpec& p,
    const VkSampler* samplers,
    const VkImageView* inputs,
    const VkImageView* outputs
) {
    VkDescriptorSetAllocateInfo dsai{};
    dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsai.descriptorPool = m_staticPool;
    dsai.descriptorSetCount = 1;
    dsai.pSetLayouts = &p.dsl;

    VkDescriptorSet set = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets(m_ctx->device(), &dsai, &set) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }

    std::vector<VkWriteDescriptorSet> writes;
    std::vector<VkDescriptorBufferInfo> bufInfos;
    std::vector<VkDescriptorImageInfo> imgInfos;
    bufInfos.reserve(1);
    imgInfos.reserve(p.numSamplers + p.numInputs + p.numOutputs);

    if (p.hasCb) {
        VkDescriptorBufferInfo bi{};
        bi.buffer = m_cbRing.buffer;
        bi.offset = 0;
        bi.range = sizeof(ConstantBufferData);
        bufInfos.push_back(bi);

        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = 0;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        w.pBufferInfo = &bufInfos.back();
        writes.push_back(w);
    }

    for (uint32_t i = 0; i < p.numSamplers; ++i) {
        VkDescriptorImageInfo ii{};
        ii.sampler = samplers[i];
        imgInfos.push_back(ii);

        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = 16 + i;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        w.pImageInfo = &imgInfos.back();
        writes.push_back(w);
    }

    for (uint32_t i = 0; i < p.numInputs; ++i) {
        VkDescriptorImageInfo ii{};
        ii.imageView = (inputs && inputs[i] != VK_NULL_HANDLE) ? inputs[i] : m_dummyR8.view;
        ii.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        imgInfos.push_back(ii);

        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = 32 + i;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        w.pImageInfo = &imgInfos.back();
        writes.push_back(w);
    }

    for (uint32_t i = 0; i < p.numOutputs; ++i) {
        VkDescriptorImageInfo ii{};
        ii.imageView = (outputs && outputs[i] != VK_NULL_HANDLE) ? outputs[i] : m_dummyR8.view;
        ii.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        imgInfos.push_back(ii);

        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = 48 + i;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        w.pImageInfo = &imgInfos.back();
        writes.push_back(w);
    }

    vkUpdateDescriptorSets(m_ctx->device(), static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    return set;
}

bool Lsfg3Pipeline::bakePass(
    std::vector<BakedDispatch>& target,
    PassSlot slot,
    uint32_t cbLevel,
    const VkSampler* samplers,
    const VkImageView* inputs,
    const VkImageView* outputs,
    uint32_t gx,
    uint32_t gy,
    bool barrierAfter
) {
    const PassSpec& p = m_passes[slot];
    VkDescriptorSet set = allocAndWriteStaticSet(p, samplers, inputs, outputs);
    if (set == VK_NULL_HANDLE) return false;
    BakedDispatch d{};
    d.pipeline = p.pipeline;
    d.layout = p.pipeLayout;
    d.set = set;
    d.hasCb = p.hasCb;
    d.barrierAfter = barrierAfter;
    d.cbLevel = cbLevel;
    d.gx = std::max(1u, gx);
    d.gy = std::max(1u, gy);
    target.push_back(d);
    return true;
}

bool Lsfg3Pipeline::buildBakedGraphs() {
    const bool perf = m_cfg.performanceMode;
    const VkSampler pushSamplers[2] = {m_sampBorderBlack, m_sampClamp};
    const VkSampler runSamplers[2] = {m_sampBorderWhite, m_sampClamp};

    // 1. Pre-allocate PASS_COPY_IN sets [kPoolRing][2]
    for (uint32_t r = 0; r < kPoolRing; ++r) {
        for (uint32_t b = 0; b < 2; ++b) {
            VkImageView ins[1] = {m_dummyR8.view};
            VkImageView outs[1] = {m_preprocessed[b].view};
            m_copyInSets[r][b] = allocAndWriteStaticSet(m_passes[PASS_COPY_IN], nullptr, ins, outs);
            if (m_copyInSets[r][b] == VK_NULL_HANDLE) return false;
            m_lastInputView[r][b] = VK_NULL_HANDLE;
        }
    }

    // 2. Bake m_bakedPush[b][f] transposed by stage so all mip levels execute in parallel with 1 barrier/stage
    for (uint32_t b = 0; b < 2; ++b) {
        for (uint32_t f = 0; f < 3; ++f) {
            auto& list = m_bakedPush[b][f];
            {
                VkImageView ins[1] = {m_preprocessed[b].view};
                VkImageView outs[7]{};
                for (int i = 0; i < 7; ++i) outs[i] = m_mipmaps[i].view;
                if (!bakePass(list, PASS_MIPMAPS, 0, pushSamplers, ins, outs, divCeil(m_flowW, 64), divCeil(m_flowH, 64), true)) return false;
            }
            auto alphaV = [&](uint32_t lvl, uint32_t ch) { return m_alpha[ch * m_numMipLevels + lvl].view; };
            auto betaV  = [&](uint32_t lvl, uint32_t ch) { return m_beta[ch * m_numMipLevels + lvl].view; };
            auto featV  = [&](uint32_t fr, uint32_t lvl, uint32_t ch) {
                return m_featPyramid[(fr * 4 + ch) * m_numMipLevels + lvl].view;
            };
            auto dimsFor = [&](uint32_t uLvl, uint32_t& hw, uint32_t& hh, uint32_t& qw, uint32_t& qh) {
                const uint32_t mw = std::max(1u, m_flowW >> uLvl);
                const uint32_t mh = std::max(1u, m_flowH >> uLvl);
                hw = std::max(1u, ceilHalf(mw));
                hh = std::max(1u, ceilHalf(mh));
                qw = std::max(1u, ceilQuarter(mw));
                qh = std::max(1u, ceilQuarter(mh));
            };

            // Stage P3 across all mip levels concurrently
            for (int lvl = static_cast<int>(m_numMipLevels) - 1; lvl >= 0; --lvl) {
                const uint32_t uLvl = static_cast<uint32_t>(lvl);
                uint32_t hw, hh, qw, qh;
                dimsFor(uLvl, hw, hh, qw, qh);
                VkImageView ins[1] = {m_mipmaps[std::min(uLvl, 6u)].view};
                VkImageView outs[2] = {alphaV(uLvl, 0), perf ? VK_NULL_HANDLE : alphaV(uLvl, 1)};
                if (!bakePass(list, PASS_PUSH_P3, uLvl, pushSamplers, ins, outs, divCeil(hw, 8), divCeil(hh, 8), lvl == 0)) return false;
            }
            // Stage P4 across all mip levels concurrently
            for (int lvl = static_cast<int>(m_numMipLevels) - 1; lvl >= 0; --lvl) {
                const uint32_t uLvl = static_cast<uint32_t>(lvl);
                uint32_t hw, hh, qw, qh;
                dimsFor(uLvl, hw, hh, qw, qh);
                if (!perf) {
                    VkImageView ins[2] = {alphaV(uLvl, 0), alphaV(uLvl, 1)};
                    VkImageView outs[2] = {alphaV(uLvl, 2), alphaV(uLvl, 3)};
                    if (!bakePass(list, PASS_PUSH_P4, uLvl, pushSamplers, ins, outs, divCeil(hw, 8), divCeil(hh, 8), lvl == 0)) return false;
                } else {
                    VkImageView ins[1] = {alphaV(uLvl, 0)};
                    VkImageView outs[1] = {alphaV(uLvl, 1)};
                    if (!bakePass(list, PASS_PUSH_P4, uLvl, pushSamplers, ins, outs, divCeil(hw, 8), divCeil(hh, 8), lvl == 0)) return false;
                }
            }
            // Stage P5 across all mip levels concurrently
            for (int lvl = static_cast<int>(m_numMipLevels) - 1; lvl >= 0; --lvl) {
                const uint32_t uLvl = static_cast<uint32_t>(lvl);
                uint32_t hw, hh, qw, qh;
                dimsFor(uLvl, hw, hh, qw, qh);
                if (!perf) {
                    VkImageView ins5[2] = {alphaV(uLvl, 2), alphaV(uLvl, 3)};
                    VkImageView outs5[4] = {betaV(uLvl, 0), betaV(uLvl, 1), betaV(uLvl, 2), betaV(uLvl, 3)};
                    if (!bakePass(list, PASS_PUSH_P5, uLvl, pushSamplers, ins5, outs5, divCeil(qw, 8), divCeil(qh, 8), lvl == 0)) return false;
                } else {
                    VkImageView ins5[1] = {alphaV(uLvl, 1)};
                    VkImageView outs5[2] = {betaV(uLvl, 0), betaV(uLvl, 1)};
                    if (!bakePass(list, PASS_PUSH_P5, uLvl, pushSamplers, ins5, outs5, divCeil(qw, 8), divCeil(qh, 8), lvl == 0)) return false;
                }
            }
            // Stage P6 across all mip levels concurrently
            for (int lvl = static_cast<int>(m_numMipLevels) - 1; lvl >= 0; --lvl) {
                const uint32_t uLvl = static_cast<uint32_t>(lvl);
                uint32_t hw, hh, qw, qh;
                dimsFor(uLvl, hw, hh, qw, qh);
                if (!perf) {
                    VkImageView ins6[4] = {betaV(uLvl, 0), betaV(uLvl, 1), betaV(uLvl, 2), betaV(uLvl, 3)};
                    VkImageView outs6[4] = {featV(f, uLvl, 0), featV(f, uLvl, 1), featV(f, uLvl, 2), featV(f, uLvl, 3)};
                    if (!bakePass(list, PASS_PUSH_P6, uLvl, pushSamplers, ins6, outs6, divCeil(qw, 8), divCeil(qh, 8), lvl == 0)) return false;
                } else {
                    VkImageView ins6[2] = {betaV(uLvl, 0), betaV(uLvl, 1)};
                    VkImageView outs6[2] = {featV(f, uLvl, 0), featV(f, uLvl, 1)};
                    if (!bakePass(list, PASS_PUSH_P6, uLvl, pushSamplers, ins6, outs6, divCeil(qw, 8), divCeil(qh, 8), lvl == 0)) return false;
                }
            }

            if (m_cfg.uiDetection) {
                const uint32_t currF = f;
                const uint32_t prevF = (f + 2u) % 3u;
                const uint32_t oldF  = (f + 1u) % 3u;
                const uint32_t qw0 = std::max(1u, ceilQuarter(m_flowW));
                const uint32_t qh0 = std::max(1u, ceilQuarter(m_flowH));
                auto feat0 = [&](uint32_t fr, uint32_t ch) {
                    return m_featPyramid[(fr * 4 + ch) * m_numMipLevels + 0].view;
                };
                auto beta0 = [&](uint32_t ch) { return m_beta[ch * m_numMipLevels + 0].view; };

                if (!perf) {
                    VkImageView ins[12] = {
                        feat0(oldF, 0),  feat0(oldF, 1),  feat0(oldF, 2),  feat0(oldF, 3),
                        feat0(prevF, 0), feat0(prevF, 1), feat0(prevF, 2), feat0(prevF, 3),
                        feat0(currF, 0), feat0(currF, 1), feat0(currF, 2), feat0(currF, 3)
                    };
                    VkImageView outs[2] = {beta0(0), beta0(1)};
                    if (!bakePass(list, PASS_UI0, 0, runSamplers, ins, outs, divCeil(qw0, 8), divCeil(qh0, 8))) return false;
                } else {
                    VkImageView ins[6] = {
                        feat0(oldF, 0),  feat0(oldF, 1),
                        feat0(prevF, 0), feat0(prevF, 1),
                        feat0(currF, 0), feat0(currF, 1)
                    };
                    VkImageView outs[2] = {beta0(0), beta0(1)};
                    if (!bakePass(list, PASS_UI0, 0, runSamplers, ins, outs, divCeil(qw0, 8), divCeil(qh0, 8))) return false;
                }
                {
                    VkImageView ins[2] = {beta0(0), beta0(1)};
                    VkImageView outs[2] = {beta0(2), beta0(3)};
                    if (!bakePass(list, PASS_UI1, 0, runSamplers, ins, outs, divCeil(qw0, 8), divCeil(qh0, 8))) return false;
                }
                {
                    VkImageView ins[2] = {beta0(2), beta0(3)};
                    VkImageView outs[2] = {beta0(0), beta0(1)};
                    if (!bakePass(list, PASS_UI2, 0, runSamplers, ins, outs, divCeil(qw0, 8), divCeil(qh0, 8))) return false;
                }
                {
                    VkImageView ins[2] = {beta0(0), beta0(1)};
                    VkImageView outs[2] = {beta0(2), beta0(3)};
                    if (!bakePass(list, PASS_UI3, 0, runSamplers, ins, outs, divCeil(qw0, 8), divCeil(qh0, 8))) return false;
                }
                {
                    VkImageView ins[2] = {beta0(2), beta0(3)};
                    VkImageView outs[6] = {
                        m_uiMask[0].view, m_uiMask[1].view, m_uiMask[2].view,
                        m_uiMask[3].view, m_uiMask[4].view, m_uiMask[5].view
                    };
                    if (!bakePass(list, PASS_UI4, 0, runSamplers, ins, outs, divCeil(qw0, 32), divCeil(qh0, 32))) return false;
                }
            }
        }
    }

    // 3. Bake m_bakedFlow[f]
    for (uint32_t currF = 0; currF < 3; ++currF) {
        const uint32_t prevF = (currF + 2u) % 3u;
        auto& list = m_bakedFlow[currF];

        for (int lvl = static_cast<int>(m_numMipLevels) - 1; lvl >= 0; --lvl) {
            const uint32_t uLvl = static_cast<uint32_t>(lvl);
            const uint32_t mw = std::max(1u, m_flowW >> uLvl);
            const uint32_t mh = std::max(1u, m_flowH >> uLvl);
            const uint32_t qw = std::max(1u, ceilQuarter(mw));
            const uint32_t qh = std::max(1u, ceilQuarter(mh));
            const uint32_t gx = divCeil(qw, 8);
            const uint32_t gy = divCeil(qh, 8);

            auto featV = [&](uint32_t fr, uint32_t ch) {
                return m_featPyramid[(fr * 4 + ch) * m_numMipLevels + uLvl].view;
            };
            auto betaV = [&](uint32_t ch) { return m_beta[ch * m_numMipLevels + uLvl].view; };
            VkImageView uiView = (m_cfg.uiDetection && uLvl < 6u) ? m_uiMask[uLvl].view : m_dummyR8.view;
            VkImageView prevFlowA = (uLvl + 1u < m_numMipLevels) ? m_flowA[uLvl + 1u].view : m_dummyRgba16f.view;

            if (uLvl >= m_numSLevels) {
                // Only Flow A exists at coarsest levels
                if (!perf) {
                    VkImageView i0[9] = {featV(prevF,0), featV(prevF,1), featV(prevF,2), featV(prevF,3),
                                         featV(currF,0), featV(currF,1), featV(currF,2), featV(currF,3), prevFlowA};
                    VkImageView o0[3] = {betaV(0), betaV(1), betaV(2)};
                    if (!bakePass(list, PASS_COARSE_I, uLvl, runSamplers, i0, o0, gx, gy)) return false;

                    VkImageView o1[4] = {betaV(4), betaV(5), betaV(6), betaV(7)};
                    if (!bakePass(list, PASS_DELTA0, uLvl, runSamplers, o0, o1, gx, gy)) return false;

                    VkImageView o2[4] = {betaV(0), betaV(1), betaV(2), betaV(3)};
                    if (!bakePass(list, PASS_DELTA1, uLvl, runSamplers, o1, o2, gx, gy)) return false;

                    VkImageView o3[4] = {betaV(4), betaV(5), betaV(6), betaV(7)};
                    if (!bakePass(list, PASS_DELTA2, uLvl, runSamplers, o2, o3, gx, gy)) return false;

                    VkImageView i4[6] = {betaV(4), betaV(5), betaV(6), betaV(7), prevFlowA, uiView};
                    VkImageView o4[1] = {m_flowA[uLvl].view};
                    if (!bakePass(list, PASS_DELTA3, uLvl, runSamplers, i4, o4, gx, gy)) return false;
                } else {
                    VkImageView i0[5] = {featV(prevF,0), featV(prevF,1), featV(currF,0), featV(currF,1), prevFlowA};
                    VkImageView o0[3] = {betaV(0), betaV(1), betaV(2)};
                    if (!bakePass(list, PASS_COARSE_I, uLvl, runSamplers, i0, o0, gx, gy)) return false;

                    VkImageView o1[2] = {betaV(3), betaV(4)};
                    if (!bakePass(list, PASS_DELTA0, uLvl, runSamplers, o0, o1, gx, gy)) return false;

                    VkImageView o2[2] = {betaV(0), betaV(1)};
                    if (!bakePass(list, PASS_DELTA1, uLvl, runSamplers, o1, o2, gx, gy)) return false;

                    VkImageView o3[2] = {betaV(3), betaV(4)};
                    if (!bakePass(list, PASS_DELTA2, uLvl, runSamplers, o2, o3, gx, gy)) return false;

                    VkImageView i4[4] = {betaV(3), betaV(4), prevFlowA, uiView};
                    VkImageView o4[1] = {m_flowA[uLvl].view};
                    if (!bakePass(list, PASS_DELTA3, uLvl, runSamplers, i4, o4, gx, gy)) return false;
                }
            } else {
                // Parallel Flow A (betaV) + Flow B (betaBV) with merged barriers
                auto betaBV = [&](uint32_t ch) { return m_betaB[ch * m_numSLevels + uLvl].view; };
                VkImageView prevFlowB = (uLvl + 1u < m_numSLevels) ? m_flowB[uLvl + 1u].view : m_dummyRgba16f.view;
                VkImageView prevFlowC = (uLvl + 1u < m_numSLevels) ? m_flowC[uLvl + 1u].view : m_dummyRgba16f.view;

                if (!perf) {
                    // Interleaved COARSE_I (shared pipeline bind, 1 barrier)
                    VkImageView iA0[9] = {featV(prevF,0), featV(prevF,1), featV(prevF,2), featV(prevF,3),
                                          featV(currF,0), featV(currF,1), featV(currF,2), featV(currF,3), prevFlowA};
                    VkImageView oA0[3] = {betaV(0), betaV(1), betaV(2)};
                    VkImageView iB0[9] = {featV(prevF,0), featV(prevF,1), featV(prevF,2), featV(prevF,3),
                                          featV(currF,0), featV(currF,1), featV(currF,2), featV(currF,3), prevFlowB};
                    VkImageView oB0[3] = {betaBV(0), betaBV(1), betaBV(2)};
                    if (!bakePass(list, PASS_COARSE_I, uLvl, runSamplers, iA0, oA0, gx, gy, false)) return false;
                    if (!bakePass(list, PASS_COARSE_I, uLvl, runSamplers, iB0, oB0, gx, gy, true)) return false;

                    VkImageView oA1[4] = {betaV(4), betaV(5), betaV(6), betaV(7)};
                    VkImageView oB1[4] = {betaBV(4), betaBV(5), betaBV(6), betaBV(7)};
                    if (!bakePass(list, PASS_DELTA0, uLvl, runSamplers, oA0, oA1, gx, gy, false)) return false;
                    if (!bakePass(list, PASS_EPS0,   uLvl, runSamplers, oB0, oB1, gx, gy, true)) return false;

                    VkImageView oA2[4] = {betaV(0), betaV(1), betaV(2), betaV(3)};
                    VkImageView oB2[4] = {betaBV(0), betaBV(1), betaBV(2), betaBV(3)};
                    if (!bakePass(list, PASS_DELTA1, uLvl, runSamplers, oA1, oA2, gx, gy, false)) return false;
                    if (!bakePass(list, PASS_EPS1,   uLvl, runSamplers, oB1, oB2, gx, gy, true)) return false;

                    VkImageView oA3[4] = {betaV(4), betaV(5), betaV(6), betaV(7)};
                    VkImageView oB3[4] = {betaBV(4), betaBV(5), betaBV(6), betaBV(7)};
                    if (!bakePass(list, PASS_DELTA2, uLvl, runSamplers, oA2, oA3, gx, gy, false)) return false;
                    if (!bakePass(list, PASS_EPS2,   uLvl, runSamplers, oB2, oB3, gx, gy, true)) return false;

                    VkImageView iA4[6] = {betaV(4), betaV(5), betaV(6), betaV(7), prevFlowA, uiView};
                    VkImageView oA4[1] = {m_flowA[uLvl].view};
                    VkImageView iB4[6] = {betaBV(4), betaBV(5), betaBV(6), betaBV(7), prevFlowB, uiView};
                    VkImageView oB4[1] = {m_flowB[uLvl].view};
                    if (!bakePass(list, PASS_DELTA3, uLvl, runSamplers, iA4, oA4, gx, gy, false)) return false;
                    if (!bakePass(list, PASS_EPS3,   uLvl, runSamplers, iB4, oB4, gx, gy, true)) return false;
                } else {
                    VkImageView iA0[5] = {featV(prevF,0), featV(prevF,1), featV(currF,0), featV(currF,1), prevFlowA};
                    VkImageView oA0[3] = {betaV(0), betaV(1), betaV(2)};
                    VkImageView iB0[5] = {featV(prevF,0), featV(prevF,1), featV(currF,0), featV(currF,1), prevFlowB};
                    VkImageView oB0[3] = {betaBV(0), betaBV(1), betaBV(2)};
                    if (!bakePass(list, PASS_COARSE_I, uLvl, runSamplers, iA0, oA0, gx, gy, false)) return false;
                    if (!bakePass(list, PASS_COARSE_I, uLvl, runSamplers, iB0, oB0, gx, gy, true)) return false;

                    VkImageView oA1[2] = {betaV(3), betaV(4)};
                    VkImageView oB1[2] = {betaBV(3), betaBV(4)};
                    if (!bakePass(list, PASS_DELTA0, uLvl, runSamplers, oA0, oA1, gx, gy, false)) return false;
                    if (!bakePass(list, PASS_EPS0,   uLvl, runSamplers, oB0, oB1, gx, gy, true)) return false;

                    VkImageView oA2[2] = {betaV(0), betaV(1)};
                    VkImageView oB2[2] = {betaBV(0), betaBV(1)};
                    if (!bakePass(list, PASS_DELTA1, uLvl, runSamplers, oA1, oA2, gx, gy, false)) return false;
                    if (!bakePass(list, PASS_EPS1,   uLvl, runSamplers, oB1, oB2, gx, gy, true)) return false;

                    VkImageView oA3[2] = {betaV(3), betaV(4)};
                    VkImageView oB3[2] = {betaBV(3), betaBV(4)};
                    if (!bakePass(list, PASS_DELTA2, uLvl, runSamplers, oA2, oA3, gx, gy, false)) return false;
                    if (!bakePass(list, PASS_EPS2,   uLvl, runSamplers, oB2, oB3, gx, gy, true)) return false;

                    VkImageView iA4[4] = {betaV(3), betaV(4), prevFlowA, uiView};
                    VkImageView oA4[1] = {m_flowA[uLvl].view};
                    VkImageView iB4[4] = {betaBV(3), betaBV(4), prevFlowB, uiView};
                    VkImageView oB4[1] = {m_flowB[uLvl].view};
                    if (!bakePass(list, PASS_DELTA3, uLvl, runSamplers, iA4, oA4, gx, gy, false)) return false;
                    if (!bakePass(list, PASS_EPS3,   uLvl, runSamplers, iB4, oB4, gx, gy, true)) return false;
                }

                // Flow C (reads prevFlowA, prevFlowB, prevFlowC, uses m_beta safely after FlowA+B barrier)
                if (!perf) {
                    VkImageView i0[10] = {featV(prevF,0), featV(prevF,1), featV(prevF,2), featV(prevF,3),
                                          featV(currF,0), featV(currF,1), featV(currF,2), featV(currF,3),
                                          prevFlowA, prevFlowB};
                    VkImageView o0[2] = {betaV(0), betaV(1)};
                    if (!bakePass(list, PASS_MID_I, uLvl, runSamplers, i0, o0, gx, gy)) return false;

                    VkImageView o1[2] = {betaV(2), betaV(3)};
                    if (!bakePass(list, PASS_FINE0, uLvl, runSamplers, o0, o1, gx, gy)) return false;

                    VkImageView o2[2] = {betaV(0), betaV(1)};
                    if (!bakePass(list, PASS_FINE1, uLvl, runSamplers, o1, o2, gx, gy)) return false;

                    VkImageView o3[2] = {betaV(2), betaV(3)};
                    if (!bakePass(list, PASS_FINE2, uLvl, runSamplers, o2, o3, gx, gy)) return false;

                    VkImageView i4[3] = {betaV(2), betaV(3), prevFlowC};
                    VkImageView o4[1] = {m_flowC[uLvl].view};
                    if (!bakePass(list, PASS_FINE3, uLvl, runSamplers, i4, o4, gx, gy)) return false;
                } else {
                    VkImageView i0[6] = {featV(prevF,0), featV(prevF,1), featV(currF,0), featV(currF,1),
                                         prevFlowA, prevFlowB};
                    VkImageView o0[1] = {betaV(0)};
                    if (!bakePass(list, PASS_MID_I, uLvl, runSamplers, i0, o0, gx, gy)) return false;

                    VkImageView o1[1] = {betaV(1)};
                    if (!bakePass(list, PASS_FINE0, uLvl, runSamplers, o0, o1, gx, gy)) return false;

                    VkImageView o2[1] = {betaV(2)};
                    if (!bakePass(list, PASS_FINE1, uLvl, runSamplers, o1, o2, gx, gy)) return false;

                    VkImageView o3[1] = {betaV(3)};
                    if (!bakePass(list, PASS_FINE2, uLvl, runSamplers, o2, o3, gx, gy)) return false;

                    VkImageView i4[2] = {betaV(3), prevFlowC};
                    VkImageView o4[1] = {m_flowC[uLvl].view};
                    if (!bakePass(list, PASS_FINE3, uLvl, runSamplers, i4, o4, gx, gy)) return false;
                }
            }
        }
    }

    // 4. Bake m_bakedGenerate[b][outIdx]
    const uint32_t gxGen = divCeil(m_cfg.width, 16);
    const uint32_t gyGen = divCeil(m_cfg.height, 16);
    for (uint32_t b = 0; b < 2; ++b) {
        for (uint32_t o = 0; o < 4; ++o) {
            VkImageView ins[5] = {
                m_preprocessed[1u - b].view,
                m_preprocessed[b].view,
                m_flowA[0].view,
                m_flowB[0].view,
                m_flowC[0].view
            };
            VkImageView outs[1] = {m_output[o].view};
            std::vector<BakedDispatch> tmp;
            if (!bakePass(tmp, PASS_GENERATE, 0, runSamplers, ins, outs, gxGen, gyGen)) return false;
            m_bakedGenerate[b][o] = tmp[0];
        }
    }

    return true;
}

void Lsfg3Pipeline::cmdComputeBarrier(VkCommandBuffer cmd) {
    VkMemoryBarrier mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &mb, 0, nullptr, 0, nullptr);
}

void Lsfg3Pipeline::execBakedList(
    VkCommandBuffer cmd,
    const std::vector<BakedDispatch>& list,
    uint32_t ringSlot,
    VkPipeline& lastPipeline
) const {
    for (const BakedDispatch& d : list) {
        if (d.pipeline != lastPipeline) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, d.pipeline);
            lastPipeline = d.pipeline;
        }
        const uint32_t dynOff = cbDynOffset(ringSlot, d.cbLevel);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, d.layout, 0, 1, &d.set,
                                d.hasCb ? 1u : 0u, d.hasCb ? &dynOff : nullptr);
        vkCmdDispatch(cmd, d.gx, d.gy, 1);
        if (d.barrierAfter) {
            cmdComputeBarrier(cmd);
        }
    }
}

bool Lsfg3Pipeline::pushFrame(VkCommandBuffer cmd, VkImageView inputView) {
    if (!m_initialized) return false;

    m_poolRingIdx = (m_poolRingIdx + 1) % kPoolRing;
    m_bufIdx = (m_bufIdx - 1u) & 1u;
    m_frameIdx = (m_frameIdx + 1u) % 3u;
    cmdComputeBarrier(cmd);

    // Update binding 32 of m_copyInSets[m_poolRingIdx][m_bufIdx] only when VkImageView changes
    VkDescriptorSet copySet = m_copyInSets[m_poolRingIdx][m_bufIdx];
    if (m_lastInputView[m_poolRingIdx][m_bufIdx] != inputView) {
        VkDescriptorImageInfo ii{VK_NULL_HANDLE, inputView, VK_IMAGE_LAYOUT_GENERAL};
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = copySet;
        w.dstBinding = 32;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        w.pImageInfo = &ii;
        vkUpdateDescriptorSets(m_ctx->device(), 1, &w, 0, nullptr);
        m_lastInputView[m_poolRingIdx][m_bufIdx] = inputView;
    }

    const PassSpec& copyPass = m_passes[PASS_COPY_IN];
    const uint32_t copyOff = cbDynOffset(m_poolRingIdx, 0);
    VkPipeline lastPipe = copyPass.pipeline;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, lastPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, copyPass.pipeLayout, 0, 1, &copySet, 1, &copyOff);
    vkCmdDispatch(cmd, divCeil(m_cfg.width, 8), divCeil(m_cfg.height, 8), 1);
    cmdComputeBarrier(cmd);

    execBakedList(cmd, m_bakedPush[m_bufIdx][m_frameIdx], m_poolRingIdx, lastPipe);
    return true;
}

VulkanImage& Lsfg3Pipeline::generateFrame(VkCommandBuffer cmd, float timestamp) {
    if (!m_initialized || !m_cbRing.mapped) {
        return m_output[0];
    }
    m_poolRingIdx = (m_poolRingIdx + 1) % kPoolRing;
    m_outIdx = (m_outIdx + 1u) & 3u;
    cmdComputeBarrier(cmd);

    for (uint32_t lvl = 0; lvl < m_numMipLevels; ++lvl) {
        cbPtr(m_poolRingIdx, lvl)->timestamp = timestamp;
    }

    VkPipeline lastPipe = VK_NULL_HANDLE;
    execBakedList(cmd, m_bakedFlow[m_frameIdx], m_poolRingIdx, lastPipe);

    const BakedDispatch& genD = m_bakedGenerate[m_bufIdx][m_outIdx];
    if (genD.pipeline != lastPipe) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, genD.pipeline);
    }
    const uint32_t genOff = cbDynOffset(m_poolRingIdx, genD.cbLevel);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, genD.layout, 0, 1, &genD.set, 1, &genOff);
    vkCmdDispatch(cmd, genD.gx, genD.gy, 1);

    // Barrier visible to both compute (if ScalerPipeline runs) and fragment shader (if Scaling == Off 1:1 bypass)
    VkMemoryBarrier outMb{};
    outMb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    outMb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    outMb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &outMb, 0, nullptr, 0, nullptr);

    return m_output[m_outIdx];
}

bool Lsfg3Pipeline::pushFrameSync(const VulkanImage& inputImg) {
    if (!m_initialized) return false;
    VkCommandBuffer cmd = m_ctx->beginSingleTimeCommands();
    pushFrame(cmd, inputImg.view);
    m_ctx->endSingleTimeCommands(cmd);
    return true;
}

bool Lsfg3Pipeline::generateFrameSync(float timestamp, VulkanImage*& outImg) {
    if (!m_initialized) return false;
    VkCommandBuffer cmd = m_ctx->beginSingleTimeCommands();
    outImg = &generateFrame(cmd, timestamp);
    m_ctx->endSingleTimeCommands(cmd);
    return true;
}

} // namespace ls
