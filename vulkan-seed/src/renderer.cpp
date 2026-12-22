#include "renderer.hpp"
#include "raster_seed/raster.hpp"
#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
constexpr std::uint32_t width = 4, height = 4;
constexpr VkDeviceSize image_bytes = width * height * 4;
constexpr auto format = VK_FORMAT_R8G8B8A8_UNORM;
using Pixel = raster_seed::Rgba8;
using Bitmap = std::array<Pixel, width*height>;

template<class T>
T info(VkStructureType type) {
    T t{};
    t.sType = type;
    return t;
}
void checked(VkResult r, const char* where) {
    if (r != VK_SUCCESS) throw std::runtime_error(std::string(where) + ": VkResult " + std::to_string(r));
}
std::vector<std::uint32_t> spirv(const char* path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("cannot open SPIR-V module; build the GLSL shaders first");
    const auto n = in.tellg();
    if (n < 20 || n > std::streamoff{1u<<20} || (n % 4) != 0)
        throw std::runtime_error("unexpected SPIR-V size");
    std::vector<std::uint32_t> out(static_cast<std::size_t>(n)/4);
    in.seekg(0);
    for (auto& word : out) {
        char x[4];
        if (!in.read(x, 4)) throw std::runtime_error("short SPIR-V read");
        word = 0;
        for (unsigned i = 0; i < 4; ++i)
            word |= std::uint32_t{static_cast<unsigned char>(x[i])} << (8*i);
    }
    if (out[0] != 0x07230203u) throw std::runtime_error("missing SPIR-V magic");
    return out;
}

struct FixturePush {
    std::array<float,4> positions01, position2, color;
};
static_assert(sizeof(FixturePush) == 48);

struct Context {
    VkInstance instance{};
    VkPhysicalDevice physical{};
    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceMemoryProperties memories{};
    std::uint32_t family{};
    VkDevice device{};
    VkQueue queue{};
    std::optional<vulkan_seed::DepthFixture> depth_state;
    const std::array<vulkan_seed::CombinedDraw,2>* pair=nullptr;
    VkPipeline second_pipeline{};
    const vulkan_seed::TextureFixture* texture=nullptr; // live through synchronous readback
    VkImage texture_image{}; VkDeviceMemory texture_memory{}; VkImageView texture_view{};
    VkBuffer upload{}; VkDeviceMemory upload_memory{}; VkSampler sampler{};
    VkDescriptorSetLayout tex_layout{}; VkDescriptorPool tex_pool{}; VkDescriptorSet tex_set{};
    VkImage depth_image{};
    VkImageView depth_view{};
    VkDeviceMemory depth_memory{};
    VkImage image{};
    VkImageView view{};
    VkDeviceMemory image_memory{}, readback_memory{};
    VkBuffer readback{};
    bool coherent{};
    bool mapped{};
    VkRenderPass render_pass{};
    VkFramebuffer framebuffer{};
    VkShaderModule vert{}, frag{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
    VkCommandPool command_pool{};
    VkCommandBuffer command{};
    VkFence fence{};

    Context() = default;
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
    ~Context() {
        if (device) {
            (void)vkDeviceWaitIdle(device);
            if (mapped) vkUnmapMemory(device, readback_memory);
            if (fence) vkDestroyFence(device, fence, nullptr);
            if (command_pool) vkDestroyCommandPool(device, command_pool, nullptr);
            if (second_pipeline) vkDestroyPipeline(device,second_pipeline,nullptr);
            if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
            if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
            if (frag) vkDestroyShaderModule(device, frag, nullptr);
            if (vert) vkDestroyShaderModule(device, vert, nullptr);
            if (framebuffer) vkDestroyFramebuffer(device, framebuffer, nullptr);
            if (render_pass) vkDestroyRenderPass(device, render_pass, nullptr);
            if (tex_pool) vkDestroyDescriptorPool(device,tex_pool,nullptr);
            if (tex_layout) vkDestroyDescriptorSetLayout(device,tex_layout,nullptr);
            if (sampler) vkDestroySampler(device,sampler,nullptr);
            if (texture_view) vkDestroyImageView(device,texture_view,nullptr);
            if (texture_image) vkDestroyImage(device,texture_image,nullptr);
            if (texture_memory) vkFreeMemory(device,texture_memory,nullptr);
            if (upload) vkDestroyBuffer(device,upload,nullptr);
            if (upload_memory) vkFreeMemory(device,upload_memory,nullptr);
            if (depth_view) vkDestroyImageView(device,depth_view,nullptr);
            if (depth_image) vkDestroyImage(device,depth_image,nullptr);
            if (depth_memory) vkFreeMemory(device,depth_memory,nullptr);
            if (view) vkDestroyImageView(device, view, nullptr);
            if (image) vkDestroyImage(device, image, nullptr);
            if (image_memory) vkFreeMemory(device, image_memory, nullptr);
            if (readback) vkDestroyBuffer(device, readback, nullptr);
            if (readback_memory) vkFreeMemory(device, readback_memory, nullptr);
            vkDestroyDevice(device, nullptr);
        }
        if (instance) vkDestroyInstance(instance, nullptr);
    }

    void select(bool require_cpu) {
        auto app = info<VkApplicationInfo>(VK_STRUCTURE_TYPE_APPLICATION_INFO);
        app.pApplicationName = "Cellseed Vulkan offscreen proof-of-concept";
        app.apiVersion = VK_API_VERSION_1_0;
        auto create = info<VkInstanceCreateInfo>(VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO);
        create.pApplicationInfo = &app;
        checked(vkCreateInstance(&create, nullptr, &instance),"vkCreateInstance");

        std::uint32_t count{};
        checked(vkEnumeratePhysicalDevices(instance, &count, nullptr), "count Vulkan devices");
        if (count == 0) throw std::runtime_error("no usable Vulkan ICD/device was found");
        std::vector<VkPhysicalDevice> devices(count);
        checked(vkEnumeratePhysicalDevices(instance, &count, devices.data()), "enumerate Vulkan devices");
        devices.resize(count);
        for (const auto dev : devices) {
            VkPhysicalDeviceProperties p{};
            vkGetPhysicalDeviceProperties(dev,&p);
            if (require_cpu && p.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU) continue;
            VkImageFormatProperties usable{};
            if (vkGetPhysicalDeviceImageFormatProperties(dev, format, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, 0, &usable) != VK_SUCCESS
                || usable.maxExtent.width < width || usable.maxExtent.height < height) continue;
            if (depth_state && (vkGetPhysicalDeviceImageFormatProperties(dev,VK_FORMAT_D32_SFLOAT,
                    VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                    0,&usable)!=VK_SUCCESS || usable.maxExtent.width<width || usable.maxExtent.height<height))
                continue;
            if (texture && (vkGetPhysicalDeviceImageFormatProperties(dev,format,VK_IMAGE_TYPE_2D,
                    VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,0,&usable)!=VK_SUCCESS ||
                    usable.maxExtent.width<texture->width || usable.maxExtent.height<texture->height)) continue;
            std::uint32_t n{};
            vkGetPhysicalDeviceQueueFamilyProperties(dev,&n,nullptr);
            std::vector<VkQueueFamilyProperties> families(n);
            vkGetPhysicalDeviceQueueFamilyProperties(dev,&n,families.data());
            for (std::uint32_t i=0; i<n; ++i) {
                if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && families[i].queueCount > 0) {
                    physical = dev;
                    properties = p;
                    family = i;
                    break;
                }
            }
            if (physical) break;
        }
        if (!physical) throw std::runtime_error(require_cpu ? "no suitable Vulkan CPU graphics device" : "no suitable Vulkan graphics device");
        vkGetPhysicalDeviceMemoryProperties(physical,&memories);
        constexpr float priority = 1.f;
        auto q = info<VkDeviceQueueCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO);
        q.queueFamilyIndex = family;
        q.queueCount = 1;
        q.pQueuePriorities = &priority;
        auto d = info<VkDeviceCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO);
        d.queueCreateInfoCount = 1;
        d.pQueueCreateInfos = &q;
        checked(vkCreateDevice(physical,&d,nullptr,&device), "vkCreateDevice");
        vkGetDeviceQueue(device, family, 0, &queue);
    }

    std::uint32_t allocate(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags need,
                           VkMemoryPropertyFlags prefer, VkDeviceMemory& memory) {
        const auto limit = memories.memoryTypeCount;
        std::uint32_t choice = limit;
        for (std::uint32_t i=0; i<limit; ++i) {
            const auto flags = memories.memoryTypes[i].propertyFlags;
            if (!(requirements.memoryTypeBits & (1u<<i)) || (flags & need) != need) continue;
            if (choice == limit) choice = i;
            if ((flags & prefer) == prefer) { choice = i; break; }
        }
        if (choice == limit) throw std::runtime_error("no compatible Vulkan memory type");
        auto ainfo = info<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);
        ainfo.allocationSize = requirements.size;
        ainfo.memoryTypeIndex = choice;
        checked(vkAllocateMemory(device,&ainfo,nullptr,&memory),"vkAllocateMemory");
        return choice;
    }

    void setup_images() {
        auto image_info = info<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);
        image_info.imageType = VK_IMAGE_TYPE_2D;
        image_info.format = format;
        image_info.extent = {width,height,1};
        image_info.mipLevels = image_info.arrayLayers = 1;
        image_info.samples = VK_SAMPLE_COUNT_1_BIT;
        image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
        image_info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        checked(vkCreateImage(device,&image_info,nullptr,&image),"vkCreateImage");
        VkMemoryRequirements mr{};
        vkGetImageMemoryRequirements(device,image,&mr);
        allocate(mr,0,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,image_memory);
        checked(vkBindImageMemory(device,image,image_memory,0),"vkBindImageMemory");

        auto v = info<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
        v.image = image;
        v.viewType = VK_IMAGE_VIEW_TYPE_2D;
        v.format = format;
        v.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        checked(vkCreateImageView(device,&v,nullptr,&view),"vkCreateImageView");

        if (depth_state) {
            image_info.format=VK_FORMAT_D32_SFLOAT;
            image_info.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
            checked(vkCreateImage(device,&image_info,nullptr,&depth_image),"vkCreateImage(D32)");
            vkGetImageMemoryRequirements(device,depth_image,&mr);
            allocate(mr,0,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,depth_memory);
            checked(vkBindImageMemory(device,depth_image,depth_memory,0),"vkBindImageMemory(D32)");
            v.image=depth_image; v.format=VK_FORMAT_D32_SFLOAT;
            v.subresourceRange.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT;
            checked(vkCreateImageView(device,&v,nullptr,&depth_view),"vkCreateImageView(D32)");
        }

        auto bb = info<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);
        bb.size = image_bytes;
        bb.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        bb.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        checked(vkCreateBuffer(device,&bb,nullptr,&readback),"vkCreateBuffer");
        vkGetBufferMemoryRequirements(device,readback,&mr);
        const auto i = allocate(mr,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,readback_memory);
        coherent = (memories.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0;
        checked(vkBindBufferMemory(device,readback,readback_memory,0),"vkBindBufferMemory");
    }

    void setup_sampled_texture() {
        auto ii=info<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);
        ii.imageType=VK_IMAGE_TYPE_2D;ii.format=format;ii.extent={texture->width,texture->height,1};
        ii.mipLevels=ii.arrayLayers=1;ii.samples=VK_SAMPLE_COUNT_1_BIT;ii.tiling=VK_IMAGE_TILING_OPTIMAL;
        ii.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        checked(vkCreateImage(device,&ii,nullptr,&texture_image),"vkCreateImage(texture)");
        VkMemoryRequirements mr{};vkGetImageMemoryRequirements(device,texture_image,&mr);
        allocate(mr,0,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,texture_memory);
        checked(vkBindImageMemory(device,texture_image,texture_memory,0),"bind texture image");
        auto vi=info<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
        vi.image=texture_image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=format;
        vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        checked(vkCreateImageView(device,&vi,nullptr,&texture_view),"texture view");
        auto bi=info<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);
        static_assert(sizeof(Pixel)==4);bi.size=texture->texels.size_bytes();bi.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        checked(vkCreateBuffer(device,&bi,nullptr,&upload),"texture upload buffer");
        vkGetBufferMemoryRequirements(device,upload,&mr);
        allocate(mr,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,0,upload_memory);
        checked(vkBindBufferMemory(device,upload,upload_memory,0),"bind texture upload buffer");
        void* dst=nullptr;checked(vkMapMemory(device,upload_memory,0,bi.size,0,&dst),"map texture upload");
        std::memcpy(dst,texture->texels.data(),texture->texels.size_bytes());vkUnmapMemory(device,upload_memory);
        auto si=info<VkSamplerCreateInfo>(VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO);
        si.minFilter=si.magFilter=VK_FILTER_NEAREST;si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;si.maxAnisotropy=1;
        checked(vkCreateSampler(device,&si,nullptr,&sampler),"nearest sampler");
        const VkDescriptorSetLayoutBinding binding{0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
        auto di=info<VkDescriptorSetLayoutCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);
        di.bindingCount=1;di.pBindings=&binding;checked(vkCreateDescriptorSetLayout(device,&di,nullptr,&tex_layout),"texture set layout");
        const VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1};
        auto pool=info<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);
        pool.maxSets=1;pool.poolSizeCount=1;pool.pPoolSizes=&ps;
        checked(vkCreateDescriptorPool(device,&pool,nullptr,&tex_pool),"texture pool");
        auto alloc_info=info<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);
        alloc_info.descriptorPool=tex_pool;alloc_info.descriptorSetCount=1;alloc_info.pSetLayouts=&tex_layout;
        checked(vkAllocateDescriptorSets(device,&alloc_info,&tex_set),"texture descriptor set");
        const VkDescriptorImageInfo im{sampler,texture_view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        auto write=info<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
        write.dstSet=tex_set;write.descriptorCount=1;write.descriptorType=binding.descriptorType;
        write.pImageInfo=&im;vkUpdateDescriptorSets(device,1,&write,0,nullptr);
    }

    void upload_sampled_texture() {
        auto transition=info<VkImageMemoryBarrier>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER);
        transition.image=texture_image;transition.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        transition.srcQueueFamilyIndex=transition.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        transition.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;transition.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        transition.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&transition);
        VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        copy.imageExtent={texture->width,texture->height,1};
        vkCmdCopyBufferToImage(command,upload,texture_image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
        transition.oldLayout=transition.newLayout;transition.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        transition.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;transition.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&transition);
    }

    void setup_pass() {
        VkAttachmentDescription color{};
        color.format = format;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        color.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        constexpr VkAttachmentReference ref{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &ref;
        auto depth=color;
        depth.format=VK_FORMAT_D32_SFLOAT;
        depth.storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        const std::array attachments{color,depth};
        constexpr VkAttachmentReference zref{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        if (depth_state) sub.pDepthStencilAttachment=&zref;
        std::array<VkSubpassDependency,2> dependencies{{
            {VK_SUBPASS_EXTERNAL,0,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
             0,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,0},
            {0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
             VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,0}
        }};
        auto p = info<VkRenderPassCreateInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO);
        if (depth_state) {
            dependencies[0].dstStageMask |= VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            dependencies[0].dstAccessMask |= VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        }
        p.attachmentCount = depth_state ? 2 : 1;
        p.subpassCount = 1;
        p.pAttachments = attachments.data();
        p.pSubpasses = &sub;
        p.dependencyCount = 2;
        p.pDependencies = dependencies.data();
        checked(vkCreateRenderPass(device,&p,nullptr,&render_pass),"vkCreateRenderPass");
        auto f = info<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);
        f.renderPass = render_pass;
        const std::array views{view,depth_view};
        f.attachmentCount = p.attachmentCount;
        f.pAttachments = views.data();
        f.width = width;
        f.height = height;
        f.layers = 1;
        checked(vkCreateFramebuffer(device,&f,nullptr,&framebuffer),"vkCreateFramebuffer");
    }

    void shader(const char* path, VkShaderModule& module) const {
        const auto code = spirv(path);
        auto s = info<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);
        s.codeSize = code.size()*4;
        s.pCode = code.data();
        checked(vkCreateShaderModule(device,&s,nullptr,&module),"vkCreateShaderModule");
    }

    void setup_pipeline(const char* vfile, const char* ffile) {
        shader(vfile,vert);
        shader(ffile,frag);
        const auto constant_bytes=texture?texture->vertex_constants.size_bytes()+texture->vertex_color_words.size_bytes():0;
        const VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT,0,
            static_cast<std::uint32_t>(sizeof(FixturePush)+constant_bytes)};
        auto pl = info<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);
        if (texture) {pl.setLayoutCount=1;pl.pSetLayouts=&tex_layout;}
        pl.pushConstantRangeCount = 1;
        pl.pPushConstantRanges = &range;
        checked(vkCreatePipelineLayout(device,&pl,nullptr,&layout),"vkCreatePipelineLayout");

        auto vs = info<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO);
        vs.stage = VK_SHADER_STAGE_VERTEX_BIT;
        vs.module = vert;
        vs.pName = "main";
        auto fs = vs;
        fs.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        fs.module = frag;
        const std::array stages{vs,fs};
        const auto vi = info<VkPipelineVertexInputStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO);
        auto ia = info<VkPipelineInputAssemblyStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO);
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        constexpr VkViewport viewport{0,0,width,height,0,1};
        constexpr std::array<VkDynamicState,2> states{VK_DYNAMIC_STATE_SCISSOR,VK_DYNAMIC_STATE_VIEWPORT};
        auto dyn = info<VkPipelineDynamicStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO);
        dyn.dynamicStateCount = pair ? 2 : 1;
        dyn.pDynamicStates = states.data();
        auto vp = info<VkPipelineViewportStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO);
        vp.viewportCount = vp.scissorCount = 1;
        vp.pViewports = pair ? nullptr : &viewport;
        vp.pScissors = nullptr; // dynamic: set before every vkCmdDraw
        auto rs = info<VkPipelineRasterizationStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO);
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.f;
        auto ms = info<VkPipelineMultisampleStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO);
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState rgba{};
        rgba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                              VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        auto cb = info<VkPipelineColorBlendStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO);
        cb.attachmentCount = 1;
        cb.pAttachments = &rgba;
        auto gp = info<VkGraphicsPipelineCreateInfo>(VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO);
        gp.stageCount = 2;
        gp.pStages = stages.data();
        gp.pVertexInputState = &vi;
        gp.pInputAssemblyState = &ia;
        gp.pViewportState = &vp;
        gp.pDynamicState = &dyn;
        gp.pRasterizationState = &rs;
        auto ds=info<VkPipelineDepthStencilStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO);
        auto set_depth=[&](vulkan_seed::DepthFixture d) {
            constexpr std::array<VkCompareOp,8> ops{VK_COMPARE_OP_NEVER,VK_COMPARE_OP_LESS,
                VK_COMPARE_OP_EQUAL,VK_COMPARE_OP_LESS_OR_EQUAL,VK_COMPARE_OP_GREATER,
                VK_COMPARE_OP_NOT_EQUAL,VK_COMPARE_OP_GREATER_OR_EQUAL,VK_COMPARE_OP_ALWAYS};
            ds.depthCompareOp=ops.at(d.compare);ds.depthTestEnable=d.test;ds.depthWriteEnable=d.write;
            gp.pDepthStencilState=&ds;
        };
        if (depth_state) set_depth(*depth_state);
        gp.pMultisampleState = &ms;
        gp.pColorBlendState = &cb;
        gp.layout = layout;
        gp.renderPass = render_pass;
        checked(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&gp,nullptr,&pipeline),"vkCreateGraphicsPipelines");
        if (pair) {
            const auto first=(*pair)[0].depth,next=(*pair)[1].depth;
            if (first.test!=next.test || first.write!=next.write || first.compare!=next.compare) {
                set_depth(next);
                checked(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&gp,nullptr,&second_pipeline),"second depth state");
            }
        }
    }

    Bitmap execute(std::span<const vulkan_seed::Triangle> draws) {
        auto p = info<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);
        p.queueFamilyIndex = family;
        checked(vkCreateCommandPool(device,&p,nullptr,&command_pool),"vkCreateCommandPool");
        auto alloc = info<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);
        alloc.commandPool = command_pool;
        alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc.commandBufferCount = 1;
        checked(vkAllocateCommandBuffers(device,&alloc,&command),"vkAllocateCommandBuffers");
        auto begin = info<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        checked(vkBeginCommandBuffer(command,&begin),"vkBeginCommandBuffer");
        if (texture) upload_sampled_texture();
        std::array<VkClearValue,2> clears{};
        clears[1].depthStencil={1.f,0};
        auto pb = info<VkRenderPassBeginInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO);
        pb.renderPass = render_pass;
        pb.framebuffer = framebuffer;
        pb.renderArea = {{0,0},{width,height}};
        pb.clearValueCount = depth_state ? 2 : 1;
        pb.pClearValues = clears.data();
        vkCmdBeginRenderPass(command,&pb,VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
        if (texture) vkCmdBindDescriptorSets(command,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&tex_set,0,nullptr);
        std::size_t draw_index=0;
        for (const auto& draw : draws) {
            if (pair) {
                if (draw_index==1 && second_pipeline) vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,second_pipeline);
                // Equal min/max selects this fixture's explicit constant Z; no PS3 Z-layout inference.
                const float z=draw.reference_z/65535.f;
                const VkViewport vp{0,0,width,height,z,z};
                vkCmdSetViewport(command,0,1,&vp);
            }
            const auto& [a,b,c] = draw.vertices;
            const auto ink = a.color;
            const auto r = draw.scissor;
            const VkRect2D scissor{{r.x,r.y},{r.width,r.height}};
            vkCmdSetScissor(command,0,1,&scissor);
            FixturePush fixture{
                {a.x/256.f,a.y/256.f,b.x/256.f,b.y/256.f}, {c.x/256.f,c.y/256.f,depth_state ? draw.reference_z/65535.f : 0.f,0.f},
                {ink.r/255.f,ink.g/255.f,ink.b/255.f,ink.a/255.f}
            };
            if (texture) {
                // In the dedicated texture shader, six unused depth/paint fields
                // carry the original float2 coordinates; old pipeline ABI unchanged.
                const auto& t=pair ? (*pair)[draw_index].uv_q8 : texture->uv_q8;
                fixture.position2[2]=t[0][0]/256.f;fixture.position2[3]=t[0][1]/256.f;
                fixture.color={t[1][0]/256.f,t[1][1]/256.f,t[2][0]/256.f,t[2][1]/256.f};
            }
            vkCmdPushConstants(command,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(fixture),&fixture);
            if(texture&&!texture->vertex_constants.empty())
                vkCmdPushConstants(command,layout,VK_SHADER_STAGE_VERTEX_BIT,sizeof(fixture),
                    static_cast<std::uint32_t>(texture->vertex_constants.size_bytes()),texture->vertex_constants.data());
            if(texture&&!texture->vertex_color_words.empty())
                vkCmdPushConstants(command,layout,VK_SHADER_STAGE_VERTEX_BIT,
                    static_cast<std::uint32_t>(sizeof(fixture)+texture->vertex_constants.size_bytes()),
                    static_cast<std::uint32_t>(texture->vertex_color_words.size_bytes()),texture->vertex_color_words.data());
            vkCmdDraw(command,3,1,0,0);
            ++draw_index;
        }
        vkCmdEndRenderPass(command);

        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        copy.imageExtent = {width,height,1};
        vkCmdCopyImageToBuffer(command,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,readback,1,&copy);
        auto barrier = info<VkBufferMemoryBarrier>(VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER);
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.buffer = readback;
        barrier.size = VK_WHOLE_SIZE;
        vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                             0,0,nullptr,1,&barrier,0,nullptr);
        checked(vkEndCommandBuffer(command),"vkEndCommandBuffer");
        const auto fi = info<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);
        checked(vkCreateFence(device,&fi,nullptr,&fence),"vkCreateFence");
        auto submit = info<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &command;
        checked(vkQueueSubmit(queue,1,&submit,fence),"vkQueueSubmit");
        checked(vkWaitForFences(device,1,&fence,VK_TRUE,10'000'000'000ull),"vkWaitForFences");

        void* map{};
        checked(vkMapMemory(device,readback_memory,0,VK_WHOLE_SIZE,0,&map),"vkMapMemory");
        mapped = true;
        if (!coherent) {
            auto invalidate = info<VkMappedMemoryRange>(VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE);
            invalidate.memory = readback_memory;
            invalidate.size = VK_WHOLE_SIZE;
            checked(vkInvalidateMappedMemoryRanges(device,1,&invalidate),"vkInvalidateMappedMemoryRanges");
        }
        const auto* bytes = static_cast<const std::uint8_t*>(map);
        Bitmap out{};
        for (std::size_t i=0; i<out.size(); ++i)
            out[i] = {bytes[i*4],bytes[i*4+1],bytes[i*4+2],bytes[i*4+3]};
        vkUnmapMemory(device,readback_memory);
        mapped = false;
        return out;
    }
};

 } // namespace
vulkan_seed::Frame vulkan_seed::render(const std::array<raster_seed::Vertex,3>& positions,
                   bool require_cpu, const char* vert, const char* frag) {
    const Triangle one{positions,{0,0,width,height}};
    return render_draws(std::span<const Triangle>(&one,1),require_cpu,vert,frag);
}

static vulkan_seed::Frame render_impl(std::span<const vulkan_seed::Triangle> draws,
                   std::optional<vulkan_seed::DepthFixture> depth_state, bool require_cpu,
                   const char* vert,const char* frag, const vulkan_seed::TextureFixture* texture=nullptr,
                   const std::array<vulkan_seed::CombinedDraw,2>* pair=nullptr) {
    if (pair && (!depth_state || !texture || draws.size()!=2)) throw std::invalid_argument("invalid combined pass");
    if (texture && ((!pair && (depth_state || draws.size()!=1)) || !texture->width || !texture->height ||
        texture->width>256 || texture->height>256 ||
        texture->texels.size()!=std::size_t{texture->width}*texture->height))
        throw std::invalid_argument("invalid single-draw textured fixture");
    if(texture&&!texture->vertex_constants.empty()&&(texture->vertex_constants.size()!=16||pair))
        throw std::invalid_argument("vertex constant fixture requires exactly four float4 rows and a single draw");
    if(texture&&!texture->vertex_color_words.empty()&&(texture->vertex_color_words.size()!=3||texture->vertex_constants.size()!=16||pair))
        throw std::invalid_argument("vertex color fixture requires three packed Q8 words and four float4 rows");
    if (texture) for (auto uv:texture->uv_q8) for (auto s:uv) if(s< -4096 || s>4096)
        throw std::invalid_argument("texture coordinate outside signed fixture Q8 range");
    if (pair) for(const auto& combined:*pair) {
        if(combined.depth.compare>7) throw std::invalid_argument("invalid combined depth comparison");
        for (const auto uv:combined.uv_q8) for(const auto s:uv) if(s< -4096 || s>4096)
            throw std::invalid_argument("invalid combined UV coordinate");
    }
    if (depth_state && depth_state->compare>7)
        throw std::invalid_argument("unsupported reference depth compare mode");
    // All unsupported requests fail before allocating/recording Vulkan resources.
    if (draws.empty() || draws.size() > 65536/3)
        throw std::invalid_argument("Vulkan fixture needs 1..21845 triangles");
    for (const auto& draw : draws) {
        const auto& [a,b,c] = draw.vertices;
        if (b.color!=a.color || c.color!=a.color)
            throw std::invalid_argument("Vulkan fixture accepts uniform colour per triangle only");
        const auto r=draw.scissor;
        if (r.x<0 || r.y<0 || std::uint64_t(r.x)+r.width>width || std::uint64_t(r.y)+r.height>height)
            throw std::invalid_argument("Vulkan fixture scissor outside 4x4 attachment");
    }
    Context vk;
    vk.depth_state=depth_state;
    vk.texture=texture;
    vk.pair=pair;
    vk.select(require_cpu);
    vk.setup_images();
    if (texture) vk.setup_sampled_texture();
    vk.setup_pass();
    vk.setup_pipeline(vert,frag);
    return {vk.execute(draws), vk.properties.deviceName,
            vk.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU, vk.coherent};
}

vulkan_seed::Frame vulkan_seed::render_draws(std::span<const Triangle> draws, bool cpu,
                                              const char* vert,const char* frag) {
    return render_impl(draws,std::nullopt,cpu,vert,frag);
}
vulkan_seed::Frame vulkan_seed::render_depth_draws(std::span<const Triangle> draws, DepthFixture state,
                                                   bool cpu, const char* vert,const char* frag) {
    return render_impl(draws,state,cpu,vert,frag);
}

vulkan_seed::Frame vulkan_seed::render_textured_triangle(const Triangle& draw,const TextureFixture& texture,
                                                          bool cpu,const char* vs,const char* fs) {
    return render_impl({&draw,1},std::nullopt,cpu,vs,fs,&texture);
}

vulkan_seed::Frame vulkan_seed::render_combined_pair(const std::array<CombinedDraw,2>& pair,
                    unsigned tw,unsigned th,std::span<const raster_seed::Rgba8> texels,
                    bool cpu,const char* vs,const char* fs) {
    const std::array<Triangle,2> draws{pair[0].geometry,pair[1].geometry};
    const TextureFixture tex{tw,th,texels,pair[0].uv_q8};
    return render_impl(draws,pair[0].depth,cpu,vs,fs,&tex,&pair);
}
