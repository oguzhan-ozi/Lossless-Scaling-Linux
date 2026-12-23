#include "engine/scaler_pipeline.hpp"

#include <QFile>
#include <algorithm>
#include <cmath>

namespace ls {

ScalerPipeline::~ScalerPipeline() {
    shutdown();
}

std::vector<uint8_t> ScalerPipeline::loadQrcSpv(const char* path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QByteArray ba = f.readAll();
    return std::vector<uint8_t>(ba.begin(), ba.end());
}

int ScalerPipeline::scalingTypeToId(const QString& type) {
    if (type == "LS1") return 1;
    if (type == "FSR") return 2;
    if (type == "NIS") return 3;
    if (type == "SGSR") return 4;
    if (type == "BCAS") return 5;
    if (type == "Anime4K") return 6;
    if (type == "xBR") return 7;
    if (type == "Sharp Bilinear") return 8;
    if (type == "Integer") return 9;
    if (type == "Nearest Neighbor") return 10;
    return 0; // Off
}

int ScalerPipeline::anime4kSizeToId(const QString& sz) {
    if (sz == "Small") return 0;
    if (sz == "Medium") return 1;
    if (sz == "Large") return 2;
    if (sz == "Very Large") return 3;
    if (sz == "Ultra Large") return 4;
    return 1;
}

bool ScalerPipeline::init(VulkanContext& ctx, uint32_t outW, uint32_t outH, const Profile& profile, std::string* errOut) {
    shutdown();
    m_ctx = &ctx;
    m_outW = std::max(1u, outW);
    m_outH = std::max(1u, outH);
    m_profile = profile;

    auto scaleSpv = loadQrcSpv(":/shaders/scaler.comp.spv");
    auto sharpenSpv = loadQrcSpv(":/shaders/sharpen.comp.spv");
    if (scaleSpv.empty() || sharpenSpv.empty()) {
        if (errOut) *errOut = "Missing embedded scaler SPIR-V shaders";
        return false;
    }

    m_sampler = ctx.createSampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);

    // Both passes read one image and write one
    {
        VkDescriptorSetLayoutBinding b[2]{};
        b[0] = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        b[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo dslci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, 2, b};
        if (vkCreateDescriptorSetLayout(ctx.device(), &dslci, nullptr, &m_scaleDsl) != VK_SUCCESS) {
            shutdown();
            return false;
        }
        VkPushConstantRange pcr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ScalerPush)};
        VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &m_scaleDsl, 1, &pcr};
        if (vkCreatePipelineLayout(ctx.device(), &plci, nullptr, &m_scalePipeLayout) != VK_SUCCESS) {
            shutdown();
            return false;
        }
        auto createPipeline = [&](const std::vector<uint8_t>& spv, VkPipeline& out) {
            VkShaderModule mod = ctx.createShaderModule(spv);
            VkComputePipelineCreateInfo cpci{};
            cpci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            cpci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, mod, "main", nullptr};
            cpci.layout = m_scalePipeLayout;
            VkResult r = vkCreateComputePipelines(ctx.device(), ctx.pipelineCache(), 1, &cpci, nullptr, &out);
            vkDestroyShaderModule(ctx.device(), mod, nullptr);
            return r == VK_SUCCESS;
        };
        if (!createPipeline(scaleSpv, m_scalePipeline) || !createPipeline(sharpenSpv, m_sharpenPipeline)) {
            shutdown();
            return false;
        }
    }

    // Output images (ring-buffered across kDescRing so fragment blits overlap next compute frame)
    VkCommandBuffer cmd = ctx.beginSingleTimeCommands();
    auto createOutput = [&](VulkanImage& img) {
        if (!ctx.createImage(m_outW, m_outH, VK_FORMAT_R8G8B8A8_UNORM,
                             VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, img)) {
            return false;
        }
        VulkanContext::cmdTransitionImage(cmd, img, VK_IMAGE_LAYOUT_GENERAL);
        return true;
    };
    bool created = createOutput(m_scaledImg);
    for (VulkanImage& img : m_outputImgs) created = created && createOutput(img);
    ctx.endSingleTimeCommands(cmd);
    if (!created) {
        if (errOut) *errOut = "Failed to create scaler output image";
        shutdown();
        return false;
    }

    // Descriptor pool & sets
    VkDescriptorPoolSize sizes[2] = {
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kDescRing * 2},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, kDescRing * 2}
    };
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, kDescRing * 2, 2, sizes};
    if (vkCreateDescriptorPool(ctx.device(), &dpci, nullptr, &m_descPool) != VK_SUCCESS) {
        shutdown();
        return false;
    }

    for (uint32_t i = 0; i < kDescRing; ++i) {
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, m_descPool, 1, &m_scaleDsl};
        vkAllocateDescriptorSets(ctx.device(), &ai, &m_scaleSets[i]);

        vkAllocateDescriptorSets(ctx.device(), &ai, &m_sharpenSets[i]);
        writeSet(m_sharpenSets[i], m_scaledImg, m_outputImgs[i]);
    }

    m_initialized = true;
    return true;
}

void ScalerPipeline::shutdown() {
    if (!m_ctx || m_ctx->device() == VK_NULL_HANDLE) {
        m_initialized = false;
        return;
    }
    VkDevice dev = m_ctx->device();
    vkDeviceWaitIdle(dev);

    if (m_descPool != VK_NULL_HANDLE) { vkDestroyDescriptorPool(dev, m_descPool, nullptr); m_descPool = VK_NULL_HANDLE; }
    for (uint32_t i = 0; i < kDescRing; ++i) {
        m_ctx->destroyImage(m_outputImgs[i]);
    }
    m_ctx->destroyImage(m_scaledImg);

    if (m_scalePipeline != VK_NULL_HANDLE) { vkDestroyPipeline(dev, m_scalePipeline, nullptr); m_scalePipeline = VK_NULL_HANDLE; }
    if (m_scalePipeLayout != VK_NULL_HANDLE) { vkDestroyPipelineLayout(dev, m_scalePipeLayout, nullptr); m_scalePipeLayout = VK_NULL_HANDLE; }
    if (m_scaleDsl != VK_NULL_HANDLE) { vkDestroyDescriptorSetLayout(dev, m_scaleDsl, nullptr); m_scaleDsl = VK_NULL_HANDLE; }

    if (m_sharpenPipeline != VK_NULL_HANDLE) { vkDestroyPipeline(dev, m_sharpenPipeline, nullptr); m_sharpenPipeline = VK_NULL_HANDLE; }

    if (m_sampler != VK_NULL_HANDLE) { vkDestroySampler(dev, m_sampler, nullptr); m_sampler = VK_NULL_HANDLE; }

    m_initialized = false;
    m_ctx = nullptr;
}

void ScalerPipeline::writeSet(VkDescriptorSet set, const VulkanImage& in, const VulkanImage& out) {
    VkDescriptorImageInfo inInfo{m_sampler, in.view, in.layout};
    VkDescriptorImageInfo outInfo{VK_NULL_HANDLE, out.view, VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet writes[2]{};
    writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &inInfo, nullptr, nullptr};
    writes[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &outInfo, nullptr, nullptr};
    vkUpdateDescriptorSets(m_ctx->device(), 2, writes, 0, nullptr);
}

VulkanImage& ScalerPipeline::run(VkCommandBuffer cmd, const VulkanImage& inputImg) {
    m_ringIdx = (m_ringIdx + 1) % kDescRing;
    VkDescriptorSet set = m_scaleSets[m_ringIdx];
    VulkanImage& outImg = m_outputImgs[m_ringIdx];
    const int typeId = scalingTypeToId(m_profile.scalingType);
    // LS1, FSR, NIS, SGSR, BCAS; sharpness 0 leaves nothing to do. Anime4K has its own strength.
    const bool sharpen = typeId == 6 || (typeId >= 1 && typeId <= 5 && m_profile.sharpness > 0);
    writeSet(set, inputImg, sharpen ? m_scaledImg : outImg);

    // Compute cropped input and output viewport
    int cropL = std::clamp(m_profile.cropLeft, 0, static_cast<int>(inputImg.width) - 2);
    int cropT = std::clamp(m_profile.cropTop, 0, static_cast<int>(inputImg.height) - 2);
    int cropW = std::max(2, static_cast<int>(inputImg.width) - cropL - std::max(0, m_profile.cropRight));
    int cropH = std::max(2, static_cast<int>(inputImg.height) - cropT - std::max(0, m_profile.cropBottom));

    int dstW = static_cast<int>(m_outW);
    int dstH = static_cast<int>(m_outH);

    if (m_profile.scalingType == "Off") {
        // Off + Auto keeps aspect ratio / fills if same size
        if (m_profile.scalingFitMode == "Aspect ratio") {
            double s = std::min(static_cast<double>(m_outW) / cropW, static_cast<double>(m_outH) / cropH);
            dstW = std::max(1, static_cast<int>(std::lround(cropW * s)));
            dstH = std::max(1, static_cast<int>(std::lround(cropH * s)));
        }
    } else if (m_profile.scalingMode == "Custom") {
        // As large as fits, without changing the aspect ratio
        double f = std::min({std::max(1.0, m_profile.scaleFactor), static_cast<double>(m_outW) / cropW,
                             static_cast<double>(m_outH) / cropH});
        dstW = std::max(1, static_cast<int>(std::lround(cropW * f)));
        dstH = std::max(1, static_cast<int>(std::lround(cropH * f)));
    } else if (m_profile.scalingType == "Integer") {
        int mult = std::max(1, std::min(static_cast<int>(m_outW) / cropW, static_cast<int>(m_outH) / cropH));
        dstW = cropW * mult;
        dstH = cropH * mult;
    } else if (m_profile.scalingFitMode == "Aspect ratio") {
        double s = std::min(static_cast<double>(m_outW) / cropW, static_cast<double>(m_outH) / cropH);
        dstW = std::max(1, static_cast<int>(std::lround(cropW * s)));
        dstH = std::max(1, static_cast<int>(std::lround(cropH * s)));
    }

    int dstX = (static_cast<int>(m_outW) - dstW) / 2;
    int dstY = (static_cast<int>(m_outH) - dstH) / 2;

    int flags = 0;
    if ((m_profile.scalingType == "LS1" && m_profile.ls1Performance) ||
        (m_profile.scalingType == "FSR" && m_profile.fsrOptimized)) {
        flags |= 1;
    }
    flags |= (anime4kSizeToId(m_profile.anime4kSize) & 7) << 1;

    ScalerPush sp{};
    sp.srcSize[0] = static_cast<int32_t>(inputImg.width);
    sp.srcSize[1] = static_cast<int32_t>(inputImg.height);
    sp.cropOffset[0] = cropL;
    sp.cropOffset[1] = cropT;
    sp.cropSize[0] = cropW;
    sp.cropSize[1] = cropH;
    sp.dstRectPos[0] = dstX;
    sp.dstRectPos[1] = dstY;
    sp.dstRectSize[0] = dstW;
    sp.dstRectSize[1] = dstH;
    sp.outFullSize[0] = static_cast<int32_t>(m_outW);
    sp.outFullSize[1] = static_cast<int32_t>(m_outH);
    sp.scalingType = typeId;
    sp.sharpness = static_cast<float>(m_profile.sharpness);
    sp.flags = flags;

    VkMemoryBarrier passMb{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT,
                           VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT};
    auto passBarrier = [&]() {
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &passMb, 0, nullptr, 0, nullptr);
    };
    auto dispatch = [&](VkPipeline pipeline, VkDescriptorSet s) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_scalePipeLayout, 0, 1, &s, 0, nullptr);
        vkCmdDispatch(cmd, (m_outW + 15) / 16, (m_outH + 15) / 16, 1);
    };
    vkCmdPushConstants(cmd, m_scalePipeLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(sp), &sp);
    if (sharpen) passBarrier(); // the previous frame may still be reading m_scaledImg
    dispatch(m_scalePipeline, set);
    if (sharpen) {
        passBarrier();
        dispatch(m_sharpenPipeline, m_sharpenSets[m_ringIdx]);
    }

    VkMemoryBarrier outMb{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT,
                          VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT};
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &outMb, 0, nullptr, 0, nullptr);

    return outImg;
}

} // namespace ls
