#include "engine/vulkan_context.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace ls {

VulkanContext::~VulkanContext() {
    shutdown();
}

std::vector<std::string> VulkanContext::enumerateGpuNames() {
    std::vector<std::string> names;
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "LosslessScalingEnum";
    app.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ci.pApplicationInfo = &app;

    VkInstance inst = VK_NULL_HANDLE;
    if (vkCreateInstance(&ci, nullptr, &inst) != VK_SUCCESS) return names;

    uint32_t cnt = 0;
    vkEnumeratePhysicalDevices(inst, &cnt, nullptr);
    if (cnt > 0) {
        std::vector<VkPhysicalDevice> devs(cnt);
        vkEnumeratePhysicalDevices(inst, &cnt, devs.data());
        for (VkPhysicalDevice d : devs) {
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(d, &props);
            names.emplace_back(props.deviceName);
        }
    }
    vkDestroyInstance(inst, nullptr);
    return names;
}

bool VulkanContext::init(const std::string& preferredGpu, bool requestFp16, bool enableSurfaceExtensions, std::string* errOut) {
    shutdown();

    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "Lossless Scaling Linux";
    app.applicationVersion = VK_MAKE_VERSION(1, 5, 4);
    app.pEngineName = "LSFG3-VK";
    app.engineVersion = VK_MAKE_VERSION(3, 1, 0);
    app.apiVersion = VK_API_VERSION_1_2;

    std::vector<const char*> exts;
    if (enableSurfaceExtensions) {
        exts.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
        // Check available instance extensions before adding xlib/wayland
        uint32_t extCnt = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &extCnt, nullptr);
        std::vector<VkExtensionProperties> avail(extCnt);
        vkEnumerateInstanceExtensionProperties(nullptr, &extCnt, avail.data());
        auto hasExt = [&](const char* name) {
            return std::any_of(avail.begin(), avail.end(), [&](const VkExtensionProperties& p) {
                return std::strcmp(p.extensionName, name) == 0;
            });
        };
        if (hasExt("VK_KHR_xlib_surface")) exts.push_back("VK_KHR_xlib_surface");
        if (hasExt("VK_KHR_wayland_surface")) exts.push_back("VK_KHR_wayland_surface");
    }

    VkInstanceCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = static_cast<uint32_t>(exts.size());
    ici.ppEnabledExtensionNames = exts.data();

    if (vkCreateInstance(&ici, nullptr, &m_instance) != VK_SUCCESS) {
        if (errOut) *errOut = "vkCreateInstance failed";
        return false;
    }

    uint32_t devCnt = 0;
    vkEnumeratePhysicalDevices(m_instance, &devCnt, nullptr);
    if (devCnt == 0) {
        if (errOut) *errOut = "No Vulkan physical devices found";
        return false;
    }
    std::vector<VkPhysicalDevice> devs(devCnt);
    vkEnumeratePhysicalDevices(m_instance, &devCnt, devs.data());

    int bestScore = -1;
    uint32_t chosenVendor = 0;
    uint32_t chosenDevice = 0;
    for (VkPhysicalDevice pd : devs) {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(pd, &props);

        uint32_t qCnt = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qCnt, nullptr);
        std::vector<VkQueueFamilyProperties> qf(qCnt);
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qCnt, qf.data());
        bool hasGfxCompute = false;
        for (const auto& q : qf) {
            if ((q.queueFlags & VK_QUEUE_GRAPHICS_BIT) && (q.queueFlags & VK_QUEUE_COMPUTE_BIT)) {
                hasGfxCompute = true;
                break;
            }
        }
        if (!hasGfxCompute) continue;

        int score = 1;
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) score += 100;
        else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) score += 20;

        if (!preferredGpu.empty() && preferredGpu != "Auto") {
            if (std::string(props.deviceName) == preferredGpu) {
                score += 1000;
            }
        }
        if (score > bestScore) {
            bestScore = score;
            m_physDevice = pd;
            m_deviceName = props.deviceName;
            chosenVendor = props.vendorID;
            chosenDevice = props.deviceID;
        }
    }

    if (m_physDevice == VK_NULL_HANDLE) {
        if (errOut) *errOut = "No suitable Vulkan GPU with graphics+compute queue";
        return false;
    }

    uint32_t qCnt = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(m_physDevice, &qCnt, nullptr);
    std::vector<VkQueueFamilyProperties> qf(qCnt);
    vkGetPhysicalDeviceQueueFamilyProperties(m_physDevice, &qCnt, qf.data());
    for (uint32_t i = 0; i < qCnt; ++i) {
        if ((qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && (qf[i].queueFlags & VK_QUEUE_COMPUTE_BIT)) {
            m_queueFamily = i;
            break;
        }
    }

    // Query features including shaderFloat16, 16BitStorage, and shaderStorageImageWriteWithoutFormat
    VkPhysicalDeviceVulkan12Features avail12{};
    avail12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    VkPhysicalDeviceVulkan11Features avail11{};
    avail11.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
    avail11.pNext = &avail12;
    VkPhysicalDeviceFeatures2 avail2{};
    avail2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    avail2.pNext = &avail11;
    vkGetPhysicalDeviceFeatures2(m_physDevice, &avail2);

    if (!avail2.features.shaderStorageImageWriteWithoutFormat) {
        if (errOut) *errOut = "GPU lacks shaderStorageImageWriteWithoutFormat";
        return false;
    }

    m_fp16Enabled = requestFp16 && avail12.shaderFloat16;

    VkPhysicalDeviceVulkan12Features feat12{};
    feat12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    feat12.shaderFloat16 = m_fp16Enabled ? VK_TRUE : VK_FALSE;

    VkPhysicalDeviceVulkan11Features feat11{};
    feat11.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
    feat11.pNext = &feat12;
    feat11.storageBuffer16BitAccess = (m_fp16Enabled && avail11.storageBuffer16BitAccess) ? VK_TRUE : VK_FALSE;
    feat11.uniformAndStorageBuffer16BitAccess = (m_fp16Enabled && avail11.uniformAndStorageBuffer16BitAccess) ? VK_TRUE : VK_FALSE;

    VkPhysicalDeviceFeatures2 feat2{};
    feat2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    feat2.pNext = &feat11;
    feat2.features.shaderStorageImageWriteWithoutFormat = VK_TRUE;
    feat2.features.shaderStorageImageReadWithoutFormat = avail2.features.shaderStorageImageReadWithoutFormat;

    float qPrio = 1.0f;
    VkDeviceQueueCreateInfo qci{};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = m_queueFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &qPrio;

    std::vector<const char*> devExts;
    if (enableSurfaceExtensions) {
        devExts.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    }

    VkDeviceCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.pNext = &feat2;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = static_cast<uint32_t>(devExts.size());
    dci.ppEnabledExtensionNames = devExts.data();

    if (vkCreateDevice(m_physDevice, &dci, nullptr, &m_device) != VK_SUCCESS) {
        if (errOut) *errOut = "vkCreateDevice failed";
        return false;
    }

    vkGetDeviceQueue(m_device, m_queueFamily, 0, &m_queue);

    VkCommandPoolCreateInfo cpci{};
    cpci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpci.queueFamilyIndex = m_queueFamily;
    if (vkCreateCommandPool(m_device, &cpci, nullptr, &m_cmdPool) != VK_SUCCESS) {
        if (errOut) *errOut = "vkCreateCommandPool failed";
        return false;
    }

    // Load persistent on-disk VkPipelineCache per GPU vendor/device
    {
        std::string cacheBase;
        if (const char* xdg = std::getenv("XDG_CACHE_HOME")) {
            cacheBase = xdg;
        } else if (const char* home = std::getenv("HOME")) {
            cacheBase = std::string(home) + "/.cache";
        }
        std::vector<uint8_t> cacheBlob;
        if (!cacheBase.empty()) {
            std::error_code ec;
            const std::string dir = cacheBase + "/lossless-scaling-linux";
            std::filesystem::create_directories(dir, ec);
            std::ostringstream oss;
            oss << dir << "/pipeline_cache_" << std::hex << chosenVendor << "_" << chosenDevice << ".bin";
            m_pipelineCachePath = oss.str();
            std::ifstream in(m_pipelineCachePath, std::ios::binary | std::ios::ate);
            if (in.is_open()) {
                const auto sz = in.tellg();
                if (sz > 0 && sz < 64 * 1024 * 1024) {
                    cacheBlob.resize(static_cast<size_t>(sz));
                    in.seekg(0);
                    if (!in.read(reinterpret_cast<char*>(cacheBlob.data()), sz)) {
                        cacheBlob.clear();
                    }
                }
            }
        }
        VkPipelineCacheCreateInfo pcci{};
        pcci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
        pcci.initialDataSize = cacheBlob.size();
        pcci.pInitialData = cacheBlob.empty() ? nullptr : cacheBlob.data();
        vkCreatePipelineCache(m_device, &pcci, nullptr, &m_pipelineCache);
    }

    return true;
}

void VulkanContext::shutdown() {
    if (m_device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(m_device);
        if (m_pipelineCache != VK_NULL_HANDLE) {
            if (!m_pipelineCachePath.empty()) {
                size_t dataSize = 0;
                if (vkGetPipelineCacheData(m_device, m_pipelineCache, &dataSize, nullptr) == VK_SUCCESS && dataSize > 0) {
                    std::vector<uint8_t> data(dataSize);
                    if (vkGetPipelineCacheData(m_device, m_pipelineCache, &dataSize, data.data()) == VK_SUCCESS && dataSize > 0) {
                        const std::string tmpPath = m_pipelineCachePath + ".tmp";
                        std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
                        if (out.is_open()) {
                            out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(dataSize));
                            out.close();
                            if (out.good()) {
                                std::error_code ec;
                                std::filesystem::rename(tmpPath, m_pipelineCachePath, ec);
                            }
                        }
                    }
                }
            }
            vkDestroyPipelineCache(m_device, m_pipelineCache, nullptr);
            m_pipelineCache = VK_NULL_HANDLE;
        }
        m_pipelineCachePath.clear();
        if (m_cmdPool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(m_device, m_cmdPool, nullptr);
            m_cmdPool = VK_NULL_HANDLE;
        }
        vkDestroyDevice(m_device, nullptr);
        m_device = VK_NULL_HANDLE;
    }
    if (m_instance != VK_NULL_HANDLE) {
        vkDestroyInstance(m_instance, nullptr);
        m_instance = VK_NULL_HANDLE;
    }
    m_physDevice = VK_NULL_HANDLE;
    m_queue = VK_NULL_HANDLE;
    m_fp16Enabled = false;
    m_deviceName.clear();
}

uint32_t VulkanContext::findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props) const {
    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(m_physDevice, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeFilter & (1u << i)) && ((memProps.memoryTypes[i].propertyFlags & props) == props)) {
            return i;
        }
    }
    return UINT32_MAX;
}

bool VulkanContext::createImage(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VulkanImage& out) {
    out.width = std::max(1u, w);
    out.height = std::max(1u, h);
    out.format = fmt;
    out.layout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = {out.width, out.height, 1};
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = usage;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (vkCreateImage(m_device, &ici, nullptr, &out.image) != VK_SUCCESS) return false;

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(m_device, out.image, &req);
    uint32_t mt = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mt == UINT32_MAX) return false;

    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = mt;
    if (vkAllocateMemory(m_device, &mai, nullptr, &out.memory) != VK_SUCCESS) return false;
    if (vkBindImageMemory(m_device, out.image, out.memory, 0) != VK_SUCCESS) return false;

    VkImageViewCreateInfo ivci{};
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = out.image;
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = fmt;
    ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ivci.subresourceRange.baseMipLevel = 0;
    ivci.subresourceRange.levelCount = 1;
    ivci.subresourceRange.baseArrayLayer = 0;
    ivci.subresourceRange.layerCount = 1;
    if (vkCreateImageView(m_device, &ivci, nullptr, &out.view) != VK_SUCCESS) return false;

    return true;
}

void VulkanContext::destroyImage(VulkanImage& img) {
    if (m_device == VK_NULL_HANDLE) return;
    if (img.view != VK_NULL_HANDLE) vkDestroyImageView(m_device, img.view, nullptr);
    if (img.image != VK_NULL_HANDLE) vkDestroyImage(m_device, img.image, nullptr);
    if (img.memory != VK_NULL_HANDLE) vkFreeMemory(m_device, img.memory, nullptr);
    img = {};
}

bool VulkanContext::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, VulkanBuffer& out, bool hostMap) {
    out.size = size;
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = size;
    bci.usage = usage;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(m_device, &bci, nullptr, &out.buffer) != VK_SUCCESS) return false;

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(m_device, out.buffer, &req);
    uint32_t mt = findMemoryType(req.memoryTypeBits, props);
    if (mt == UINT32_MAX) return false;

    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = mt;
    if (vkAllocateMemory(m_device, &mai, nullptr, &out.memory) != VK_SUCCESS) return false;
    if (vkBindBufferMemory(m_device, out.buffer, out.memory, 0) != VK_SUCCESS) return false;

    if (hostMap) {
        if (vkMapMemory(m_device, out.memory, 0, size, 0, &out.mapped) != VK_SUCCESS) return false;
    }
    return true;
}

void VulkanContext::destroyBuffer(VulkanBuffer& buf) {
    if (m_device == VK_NULL_HANDLE) return;
    if (buf.mapped != nullptr && buf.memory != VK_NULL_HANDLE) {
        vkUnmapMemory(m_device, buf.memory);
    }
    if (buf.buffer != VK_NULL_HANDLE) vkDestroyBuffer(m_device, buf.buffer, nullptr);
    if (buf.memory != VK_NULL_HANDLE) vkFreeMemory(m_device, buf.memory, nullptr);
    buf = {};
}

VkSampler VulkanContext::createSampler(VkFilter filter, VkSamplerAddressMode addrMode, VkBorderColor border) {
    VkSamplerCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter = filter;
    sci.minFilter = filter;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sci.addressModeU = addrMode;
    sci.addressModeV = addrMode;
    sci.addressModeW = addrMode;
    sci.maxLod = VK_LOD_CLAMP_NONE;
    sci.borderColor = border;
    VkSampler samp = VK_NULL_HANDLE;
    vkCreateSampler(m_device, &sci, nullptr, &samp);
    return samp;
}

VkShaderModule VulkanContext::createShaderModule(const std::vector<uint8_t>& spv) {
    if (spv.size() < 4 || (spv.size() % 4) != 0) return VK_NULL_HANDLE;
    VkShaderModuleCreateInfo smci{};
    smci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smci.codeSize = spv.size();
    smci.pCode = reinterpret_cast<const uint32_t*>(spv.data());
    VkShaderModule mod = VK_NULL_HANDLE;
    vkCreateShaderModule(m_device, &smci, nullptr, &mod);
    return mod;
}

VkCommandBuffer VulkanContext::beginSingleTimeCommands() {
    VkCommandBufferAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandPool = m_cmdPool;
    ai.commandBufferCount = 1;

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(m_device, &ai, &cmd);

    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);
    return cmd;
}

void VulkanContext::endSingleTimeCommands(VkCommandBuffer cmd) {
    vkEndCommandBuffer(cmd);
    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    vkQueueSubmit(m_queue, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(m_queue);
    vkFreeCommandBuffers(m_device, m_cmdPool, 1, &cmd);
}

void VulkanContext::cmdTransitionImage(
    VkCommandBuffer cmd,
    VulkanImage& img,
    VkImageLayout newLayout,
    VkPipelineStageFlags srcStage,
    VkPipelineStageFlags dstStage,
    VkAccessFlags srcAccess,
    VkAccessFlags dstAccess
) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = img.layout;
    b.newLayout = newLayout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img.image;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.baseMipLevel = 0;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.baseArrayLayer = 0;
    b.subresourceRange.layerCount = 1;
    b.srcAccessMask = (img.layout == VK_IMAGE_LAYOUT_UNDEFINED) ? 0 : srcAccess;
    b.dstAccessMask = dstAccess;

    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
    img.layout = newLayout;
}

bool VulkanContext::uploadRgba8(VulkanImage& img, const uint8_t* pixels, size_t byteSize) {
    VulkanBuffer staging;
    if (!createBuffer(byteSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      staging, true)) {
        return false;
    }
    std::memcpy(staging.mapped, pixels, byteSize);

    VkCommandBuffer cmd = beginSingleTimeCommands();
    cmdTransitionImage(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                       0, VK_ACCESS_TRANSFER_WRITE_BIT);

    VkBufferImageCopy region{};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = {img.width, img.height, 1};
    vkCmdCopyBufferToImage(cmd, staging.buffer, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    cmdTransitionImage(cmd, img, VK_IMAGE_LAYOUT_GENERAL,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    endSingleTimeCommands(cmd);
    destroyBuffer(staging);
    return true;
}

bool VulkanContext::downloadRgba8(VulkanImage& img, std::vector<uint8_t>& outPixels) {
    const size_t byteSize = static_cast<size_t>(img.width) * img.height * 4;
    outPixels.resize(byteSize);

    VulkanBuffer staging;
    if (!createBuffer(byteSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      staging, true)) {
        return false;
    }

    VkCommandBuffer cmd = beginSingleTimeCommands();
    const VkImageLayout prevLayout = img.layout;
    cmdTransitionImage(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);

    VkBufferImageCopy region{};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = {img.width, img.height, 1};
    vkCmdCopyImageToBuffer(cmd, img.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging.buffer, 1, &region);

    cmdTransitionImage(cmd, img, prevLayout == VK_IMAGE_LAYOUT_UNDEFINED ? VK_IMAGE_LAYOUT_GENERAL : prevLayout,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                       VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT);
    endSingleTimeCommands(cmd);

    std::memcpy(outPixels.data(), staging.mapped, byteSize);
    destroyBuffer(staging);
    return true;
}

} // namespace ls
