#include <QFile>
#include "engine/overlay_window.hpp"

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/extensions/shape.h>
#include <vulkan/vulkan_xlib.h>

#include <algorithm>
#include <chrono>
#include <cstring>

namespace ls {

namespace {

std::vector<uint8_t> loadQrc(const char* path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QByteArray ba = f.readAll();
    return std::vector<uint8_t>(ba.begin(), ba.end());
}

} // namespace

OverlayWindow::~OverlayWindow() {
    shutdown();
}

bool OverlayWindow::createX11Overlay(int x, int y, uint32_t w, uint32_t h, std::string* errOut) {
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) {
        if (errOut) *errOut = "Cannot open X11 display for overlay";
        return false;
    }

    int screen = DefaultScreen(dpy);
    Window root = RootWindow(dpy, screen);

    XVisualInfo vinfo{};
    const bool hasArgb = XMatchVisualInfo(dpy, screen, 32, TrueColor, &vinfo) != 0;

    XSetWindowAttributes swa{};
    swa.override_redirect = True;
    swa.background_pixel = 0;
    swa.border_pixel = 0;
    swa.event_mask = ExposureMask | StructureNotifyMask;

    unsigned long valueMask = CWOverrideRedirect | CWBackPixel | CWBorderPixel | CWEventMask;
    Colormap cmap = 0;
    if (hasArgb) {
        cmap = XCreateColormap(dpy, root, vinfo.visual, AllocNone);
        swa.colormap = cmap;
        valueMask |= CWColormap;
    }

    Window win = XCreateWindow(
        dpy, root, x, y, w, h, 0,
        hasArgb ? vinfo.depth : CopyFromParent,
        InputOutput,
        hasArgb ? vinfo.visual : CopyFromParent,
        valueMask, &swa
    );

    if (!win) {
        if (cmap) XFreeColormap(dpy, cmap);
        XCloseDisplay(dpy);
        if (errOut) *errOut = "XCreateWindow failed";
        return false;
    }

    XStoreName(dpy, win, "Lossless Scaling Overlay");

    // Non-opaque window opacity hint so Mutter never throttles wl_surface::frame on windows beneath
    Atom opacityAtom = XInternAtom(dpy, "_NET_WM_WINDOW_OPACITY", False);
    unsigned long opacityVal = 0xFEFFFFFFul;
    XChangeProperty(dpy, win, opacityAtom, XA_CARDINAL, 32, PropModeReplace,
                    reinterpret_cast<unsigned char*>(&opacityVal), 1);

    // Mark window as always-on-top dock/splash/above so compositor keeps it above games without stealing focus
    Atom wmState = XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom stateAbove = XInternAtom(dpy, "_NET_WM_STATE_ABOVE", False);
    Atom stateFs = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
    Atom states[2] = {stateAbove, stateFs};
    XChangeProperty(dpy, win, wmState, XA_ATOM, 32, PropModeReplace, reinterpret_cast<unsigned char*>(states), 2);

    // Click-through input shape: empty region so mouse and keyboard events pass straight through!
    int shapeEv = 0, shapeErr = 0;
    if (XShapeQueryExtension(dpy, &shapeEv, &shapeErr)) {
        XRectangle emptyRect{0, 0, 0, 0};
        XShapeCombineRectangles(dpy, win, ShapeInput, 0, 0, &emptyRect, 0, ShapeSet, Unsorted);
    }

    // Do not accept keyboard focus via WM_HINTS
    XWMHints* hints = XAllocWMHints();
    if (hints) {
        hints->flags = InputHint;
        hints->input = False;
        XSetWMHints(dpy, win, hints);
        XFree(hints);
    }

    XMapRaised(dpy, win);
    XMoveResizeWindow(dpy, win, x, y, w, h);
    XSync(dpy, False);

    m_xDisplay = dpy;
    m_xWindow = static_cast<unsigned long>(win);
    m_xColormap = static_cast<unsigned long>(cmap);
    return true;
}

bool OverlayWindow::createSwapchainAndPipeline(const QString& syncMode, int maxFrameLatency, std::string* errOut) {
    VkDevice dev = m_ctx->device();
    VkPhysicalDevice pd = m_ctx->physicalDevice();

    VkXlibSurfaceCreateInfoKHR sci{};
    sci.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
    sci.dpy = static_cast<Display*>(m_xDisplay);
    sci.window = static_cast<Window>(m_xWindow);

    auto pfnCreateXlibSurface = reinterpret_cast<PFN_vkCreateXlibSurfaceKHR>(
        vkGetInstanceProcAddr(m_ctx->instance(), "vkCreateXlibSurfaceKHR"));
    if (!pfnCreateXlibSurface || pfnCreateXlibSurface(m_ctx->instance(), &sci, nullptr, &m_surface) != VK_SUCCESS) {
        if (errOut) *errOut = "vkCreateXlibSurfaceKHR failed";
        return false;
    }

    VkBool32 supported = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(pd, m_ctx->queueFamily(), m_surface, &supported);
    if (!supported) {
        if (errOut) *errOut = "Queue family does not support overlay surface presentation";
        return false;
    }

    VkSurfaceCapabilitiesKHR caps{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pd, m_surface, &caps);

    uint32_t fmtCnt = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(pd, m_surface, &fmtCnt, nullptr);
    std::vector<VkSurfaceFormatKHR> fmts(fmtCnt);
    vkGetPhysicalDeviceSurfaceFormatsKHR(pd, m_surface, &fmtCnt, fmts.data());

    VkSurfaceFormatKHR chosenFmt = fmts[0];
    for (const auto& f : fmts) {
        if (f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) {
            chosenFmt = f;
            break;
        }
    }
    m_swapFormat = chosenFmt.format;

    uint32_t pmCnt = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(pd, m_surface, &pmCnt, nullptr);
    std::vector<VkPresentModeKHR> pms(pmCnt);
    vkGetPhysicalDeviceSurfacePresentModesKHR(pd, m_surface, &pmCnt, pms.data());

    VkPresentModeKHR chosenPm = VK_PRESENT_MODE_FIFO_KHR;
#ifdef VK_KHR_present_mode_fifo_latest_ready
    constexpr VkPresentModeKHR kFifoLatestReady = VK_PRESENT_MODE_FIFO_LATEST_READY_KHR;
#else
    constexpr VkPresentModeKHR kFifoLatestReady = static_cast<VkPresentModeKHR>(1000361000);
#endif
    auto hasPm = [&](VkPresentModeKHR m) {
        return std::find(pms.begin(), pms.end(), m) != pms.end();
    };
    if (syncMode.startsWith("Off")) {
        if (hasPm(VK_PRESENT_MODE_IMMEDIATE_KHR)) chosenPm = VK_PRESENT_MODE_IMMEDIATE_KHR;
        else if (hasPm(VK_PRESENT_MODE_MAILBOX_KHR)) chosenPm = VK_PRESENT_MODE_MAILBOX_KHR;
        else if (hasPm(kFifoLatestReady)) chosenPm = kFifoLatestReady;
    } else if (syncMode == "Default") {
        // NVIDIA Xlib does not expose MAILBOX; IMMEDIATE runs lock-free on the Wayland compositor without tearing
        if (hasPm(VK_PRESENT_MODE_MAILBOX_KHR)) chosenPm = VK_PRESENT_MODE_MAILBOX_KHR;
        else if (hasPm(VK_PRESENT_MODE_IMMEDIATE_KHR)) chosenPm = VK_PRESENT_MODE_IMMEDIATE_KHR;
        else if (hasPm(kFifoLatestReady)) chosenPm = kFifoLatestReady;
    } else if (syncMode == "Vsync") {
        if (hasPm(kFifoLatestReady)) chosenPm = kFifoLatestReady;
    }

    uint32_t imgCnt = std::max(caps.minImageCount, std::max(3u, static_cast<uint32_t>(std::clamp(maxFrameLatency + 2, 3, 4))));
    if (caps.maxImageCount > 0 && imgCnt > caps.maxImageCount) {
        imgCnt = caps.maxImageCount;
    }

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX) {
        extent = {m_width, m_height};
    }
    m_width = extent.width;
    m_height = extent.height;

    VkCompositeAlphaFlagBitsKHR compAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR) {
        compAlpha = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
    } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR) {
        compAlpha = VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
    }

    VkSwapchainCreateInfoKHR swci{};
    swci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swci.surface = m_surface;
    swci.minImageCount = imgCnt;
    swci.imageFormat = chosenFmt.format;
    swci.imageColorSpace = chosenFmt.colorSpace;
    swci.imageExtent = extent;
    swci.imageArrayLayers = 1;
    swci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    swci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    swci.preTransform = caps.currentTransform;
    swci.compositeAlpha = compAlpha;
    swci.presentMode = chosenPm;
    swci.clipped = VK_TRUE;

    if (vkCreateSwapchainKHR(dev, &swci, nullptr, &m_swapchain) != VK_SUCCESS) {
        if (errOut) *errOut = "vkCreateSwapchainKHR failed";
        return false;
    }

    uint32_t swCnt = 0;
    vkGetSwapchainImagesKHR(dev, m_swapchain, &swCnt, nullptr);
    m_swapImages.resize(swCnt);
    vkGetSwapchainImagesKHR(dev, m_swapchain, &swCnt, m_swapImages.data());

    // RenderPass
    VkAttachmentDescription colorAtt{};
    colorAtt.format = m_swapFormat;
    colorAtt.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAtt.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;

    VkRenderPassCreateInfo rpci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, 1, &colorAtt, 1, &subpass, 0, nullptr};
    if (vkCreateRenderPass(dev, &rpci, nullptr, &m_renderPass) != VK_SUCCESS) return false;

    m_swapViews.resize(swCnt);
    m_framebuffers.resize(swCnt);
    for (uint32_t i = 0; i < swCnt; ++i) {
        VkImageViewCreateInfo ivci{};
        ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ivci.image = m_swapImages[i];
        ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        ivci.format = m_swapFormat;
        ivci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vkCreateImageView(dev, &ivci, nullptr, &m_swapViews[i]) != VK_SUCCESS) return false;

        VkFramebufferCreateInfo fbci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, nullptr, 0, m_renderPass, 1, &m_swapViews[i], extent.width, extent.height, 1};
        if (vkCreateFramebuffer(dev, &fbci, nullptr, &m_framebuffers[i]) != VK_SUCCESS) return false;
    }

    // Graphics pipeline for fullscreen blit
    auto vspv = loadQrc(":/shaders/present.vert.spv");
    auto fspv = loadQrc(":/shaders/present.frag.spv");
    if (vspv.empty() || fspv.empty()) {
        if (errOut) *errOut = "Missing present shader SPIR-V";
        return false;
    }

    VkDescriptorSetLayoutBinding b{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dslci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, 1, &b};
    if (vkCreateDescriptorSetLayout(dev, &dslci, nullptr, &m_dsl) != VK_SUCCESS) return false;

    VkPushConstantRange pcr{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PresentHudPush)};
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &m_dsl, 1, &pcr};
    if (vkCreatePipelineLayout(dev, &plci, nullptr, &m_pipeLayout) != VK_SUCCESS) return false;

    VkShaderModule vMod = m_ctx->createShaderModule(vspv);
    VkShaderModule fMod = m_ctx->createShaderModule(fspv);

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vMod, "main", nullptr};
    stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fMod, "main", nullptr};

    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE};
    VkViewport vp{0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f};
    VkRect2D sc{{0, 0}, extent};
    VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, &vp, 1, &sc};
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_FALSE, VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE, VK_FALSE, 0, 0, 0, 1.0f};
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr, 0, VK_SAMPLE_COUNT_1_BIT};
    VkPipelineColorBlendAttachmentState cba{};
    cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr, 0, VK_FALSE, VK_LOGIC_OP_COPY, 1, &cba, {0, 0, 0, 0}};

    VkGraphicsPipelineCreateInfo gpci{};
    gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gpci.stageCount = 2;
    gpci.pStages = stages;
    gpci.pVertexInputState = &vi;
    gpci.pInputAssemblyState = &ia;
    gpci.pViewportState = &vps;
    gpci.pRasterizationState = &rs;
    gpci.pMultisampleState = &ms;
    gpci.pColorBlendState = &cb;
    gpci.layout = m_pipeLayout;
    gpci.renderPass = m_renderPass;

    VkResult pr = vkCreateGraphicsPipelines(dev, m_ctx->pipelineCache(), 1, &gpci, nullptr, &m_pipeline);
    vkDestroyShaderModule(dev, vMod, nullptr);
    vkDestroyShaderModule(dev, fMod, nullptr);
    if (pr != VK_SUCCESS) return false;

    // Nearest avoids double-bilinear blur when ScalerPipeline already outputs exact target resolution
    // (or exact 2x integer blocks on fractional-scaled XWayland outputs like 1920x1080 -> 3840x2160).
    m_sampler = m_ctx->createSampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);

    // Keep 3 in flight: honoring maxFrameLatency=2 raised Vsync frame p99 from ~9 to 10-12 ms on NVIDIA PRIME (measured)
    m_frameCount = std::min(kMaxFrames, std::max(3u, static_cast<uint32_t>(maxFrameLatency)));
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, m_frameCount};
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, m_frameCount, 1, &ps};
    if (vkCreateDescriptorPool(dev, &dpci, nullptr, &m_descPool) != VK_SUCCESS) return false;

    for (uint32_t i = 0; i < m_frameCount; ++i) {
        VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, m_ctx->commandPool(), VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        vkAllocateCommandBuffers(dev, &cbai, &m_cmds[i]);
        VkSemaphoreCreateInfo smci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkCreateSemaphore(dev, &smci, nullptr, &m_imgAvail[i]);
        vkCreateSemaphore(dev, &smci, nullptr, &m_renderDone[i]);
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, VK_FENCE_CREATE_SIGNALED_BIT};
        vkCreateFence(dev, &fci, nullptr, &m_inFlight[i]);
        VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, m_descPool, 1, &m_dsl};
        vkAllocateDescriptorSets(dev, &dsai, &m_descSets[i]);
    }
    return true;
}

bool OverlayWindow::init(VulkanContext& ctx, int x, int y, uint32_t w, uint32_t h, const QString& syncMode,
                         int maxFrameLatency, std::string* errOut) {
    shutdown();
    m_ctx = &ctx;
    m_width = std::max(1u, w);
    m_height = std::max(1u, h);

    if (!createX11Overlay(x, y, m_width, m_height, errOut)) {
        shutdown();
        return false;
    }
    if (!createSwapchainAndPipeline(syncMode, maxFrameLatency, errOut)) {
        shutdown();
        return false;
    }
    m_hudPush = {};
    m_hudPush.hudScale = (m_height >= 2160) ? 4 : ((m_height >= 1440) ? 3 : 2);
    for (uint32_t i = 0; i < kMaxFrames; ++i) m_boundViews[i] = VK_NULL_HANDLE;
    m_initialized = true;
    return true;
}

void OverlayWindow::setHudStats(int capturedFps, int outputFps, bool drawFps) {
    int a = std::clamp(capturedFps, 0, 999);
    int b = std::clamp(outputFps, 0, 999);
    uint8_t ch[8]{};
    int len = 0;
    if (a >= 100) ch[len++] = static_cast<uint8_t>((a / 100) % 10);
    if (a >= 10)  ch[len++] = static_cast<uint8_t>((a / 10) % 10);
    ch[len++] = static_cast<uint8_t>(a % 10);
    ch[len++] = 10u; // '/'
    if (b >= 100) ch[len++] = static_cast<uint8_t>((b / 100) % 10);
    if (b >= 10)  ch[len++] = static_cast<uint8_t>((b / 10) % 10);
    ch[len++] = static_cast<uint8_t>(b % 10);

    uint32_t packed = 0;
    for (int i = 0; i < len && i < 8; ++i) {
        packed |= static_cast<uint32_t>(ch[i] & 0xFu) << (static_cast<uint32_t>(i) * 4u);
    }
    m_hudPush.packedChars = packed;
    m_hudPush.charCount = len;
    m_hudPush.hudScale = (m_height >= 2160) ? 4 : ((m_height >= 1440) ? 3 : 2);
    m_hudPush.drawFps = drawFps ? 1 : 0;
}

void OverlayWindow::setPlacement(const std::array<float, 2>& imageOffset, const std::array<float, 4>& shownRect) {
    std::copy(imageOffset.begin(), imageOffset.end(), m_hudPush.imageOffset);
    std::copy(shownRect.begin(), shownRect.end(), m_hudPush.shownRect);
}

void OverlayWindow::shutdown() {
    if (m_ctx && m_ctx->device() != VK_NULL_HANDLE) {
        VkDevice dev = m_ctx->device();
        vkDeviceWaitIdle(dev);

        for (uint32_t i = 0; i < m_frameCount; ++i) {
            if (m_inFlight[i] != VK_NULL_HANDLE) { vkDestroyFence(dev, m_inFlight[i], nullptr); m_inFlight[i] = VK_NULL_HANDLE; }
            if (m_renderDone[i] != VK_NULL_HANDLE) { vkDestroySemaphore(dev, m_renderDone[i], nullptr); m_renderDone[i] = VK_NULL_HANDLE; }
            if (m_imgAvail[i] != VK_NULL_HANDLE) { vkDestroySemaphore(dev, m_imgAvail[i], nullptr); m_imgAvail[i] = VK_NULL_HANDLE; }
            if (m_cmds[i] != VK_NULL_HANDLE) { vkFreeCommandBuffers(dev, m_ctx->commandPool(), 1, &m_cmds[i]); m_cmds[i] = VK_NULL_HANDLE; }
        }
        if (m_descPool != VK_NULL_HANDLE) { vkDestroyDescriptorPool(dev, m_descPool, nullptr); m_descPool = VK_NULL_HANDLE; }
        if (m_sampler != VK_NULL_HANDLE) { vkDestroySampler(dev, m_sampler, nullptr); m_sampler = VK_NULL_HANDLE; }
        if (m_pipeline != VK_NULL_HANDLE) { vkDestroyPipeline(dev, m_pipeline, nullptr); m_pipeline = VK_NULL_HANDLE; }
        if (m_pipeLayout != VK_NULL_HANDLE) { vkDestroyPipelineLayout(dev, m_pipeLayout, nullptr); m_pipeLayout = VK_NULL_HANDLE; }
        if (m_dsl != VK_NULL_HANDLE) { vkDestroyDescriptorSetLayout(dev, m_dsl, nullptr); m_dsl = VK_NULL_HANDLE; }

        for (auto fb : m_framebuffers) if (fb != VK_NULL_HANDLE) vkDestroyFramebuffer(dev, fb, nullptr);
        m_framebuffers.clear();
        for (auto v : m_swapViews) if (v != VK_NULL_HANDLE) vkDestroyImageView(dev, v, nullptr);
        m_swapViews.clear();
        m_swapImages.clear();

        if (m_renderPass != VK_NULL_HANDLE) { vkDestroyRenderPass(dev, m_renderPass, nullptr); m_renderPass = VK_NULL_HANDLE; }
        if (m_swapchain != VK_NULL_HANDLE) { vkDestroySwapchainKHR(dev, m_swapchain, nullptr); m_swapchain = VK_NULL_HANDLE; }
        if (m_surface != VK_NULL_HANDLE) { vkDestroySurfaceKHR(m_ctx->instance(), m_surface, nullptr); m_surface = VK_NULL_HANDLE; }
    }

    if (m_xDisplay) {
        Display* dpy = static_cast<Display*>(m_xDisplay);
        if (m_xWindow) {
            XDestroyWindow(dpy, static_cast<Window>(m_xWindow));
            m_xWindow = 0;
        }
        if (m_xColormap) {
            XFreeColormap(dpy, static_cast<Colormap>(m_xColormap));
            m_xColormap = 0;
        }
        XFlush(dpy);
        XCloseDisplay(dpy);
        m_xDisplay = nullptr;
    }

    m_initialized = false;
    m_ctx = nullptr;
}

void OverlayWindow::pumpEvents() {
    if (!m_xDisplay) return;
    Display* dpy = static_cast<Display*>(m_xDisplay);
    while (XPending(dpy) > 0) {
        XEvent ev{};
        XNextEvent(dpy, &ev);
    }
}

bool OverlayWindow::renderAndPresent(const std::function<const VulkanImage&(VkCommandBuffer, uint32_t frameSlot)>& recordComputeFn) {
    if (!m_initialized) return false;
    VkDevice dev = m_ctx->device();
    const uint32_t f = m_curFrame;

    vkWaitForFences(dev, 1, &m_inFlight[f], VK_TRUE, UINT64_MAX);
    uint32_t imgIdx = 0;
    VkResult acq = vkAcquireNextImageKHR(dev, m_swapchain, UINT64_MAX, m_imgAvail[f], VK_NULL_HANDLE, &imgIdx);
    if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) {
        return false;
    }
    vkResetFences(dev, 1, &m_inFlight[f]);

    VkCommandBuffer cmd = m_cmds[f];
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr};
    vkBeginCommandBuffer(cmd, &bi);

    const auto recStart = std::chrono::steady_clock::now();
    const VulkanImage& img = recordComputeFn(cmd, f);

    if (m_boundViews[f] != img.view) {
        VkDescriptorImageInfo ii{m_sampler, img.view, img.layout};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_descSets[f], 0, 0, 1,
                               VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ii, nullptr, nullptr};
        vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
        m_boundViews[f] = img.view;
    }

    VkRenderPassBeginInfo rpbi{};
    rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpbi.renderPass = m_renderPass;
    rpbi.framebuffer = m_framebuffers[imgIdx];
    rpbi.renderArea = {{0, 0}, {m_width, m_height}};
    vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeLayout, 0, 1, &m_descSets[f], 0, nullptr);
    vkCmdPushConstants(cmd, m_pipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PresentHudPush), &m_hudPush);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRenderPass(cmd);
    vkEndCommandBuffer(cmd);
    m_lastCpuRecordUs = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - recStart).count();

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &m_imgAvail[f];
    si.pWaitDstStageMask = &waitStage;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &m_renderDone[f];

    if (vkQueueSubmit(m_ctx->queue(), 1, &si, m_inFlight[f]) != VK_SUCCESS) return false;

    VkPresentInfoKHR pi{};
    pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &m_renderDone[f];
    pi.swapchainCount = 1;
    pi.pSwapchains = &m_swapchain;
    pi.pImageIndices = &imgIdx;
    vkQueuePresentKHR(m_ctx->queue(), &pi);

    m_curFrame = (m_curFrame + 1) % m_frameCount;
    return true;
}

bool OverlayWindow::presentImage(const VulkanImage& img) {
    return renderAndPresent([&img](VkCommandBuffer, uint32_t) -> const VulkanImage& {
        return img;
    });
}

} // namespace ls
