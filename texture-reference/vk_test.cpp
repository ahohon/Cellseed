#include "fixtures.hpp"
#include "../depth-reference/fixtures.hpp"
#include <vulkan/vulkan.h>
#include <array>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace texture_fixture;
template<class T> T init(VkStructureType type) {T t{}; t.sType=type; return t;}
void ok(VkResult r,const char* op) {
    if(r!=VK_SUCCESS) throw std::runtime_error(std::string(op)+": "+std::to_string(r));
}
struct Buf {VkBuffer handle{};VkDeviceMemory mem{};};
struct Gpu {
    VkInstance instance{}; VkDevice device{}; VkPhysicalDevice physical{};
    VkPhysicalDeviceMemoryProperties memories{}; std::uint32_t family{}; VkQueue queue{};
    VkImage image{}; VkDeviceMemory imem{}; VkImageView view{}; VkSampler sampler{};
    Buf upload{},result{}; VkDescriptorSetLayout desc{}; VkDescriptorPool pool{};
    VkPipelineLayout layout{}; VkShaderModule module{}; VkPipeline pipeline{};
    VkCommandPool cmdpool{}; VkFence fence{};
    std::string name;
    VkExtent3D extent{2,2,1};
    VkFormat format=VK_FORMAT_R8G8B8A8_UNORM;
    VkDeviceSize upload_size=16,result_size=3*16*4;
    VkDeviceSize source_offset=0;
    unsigned source_row_length=0;
    std::array<unsigned,3> groups{1,1,3};
    Gpu()=default; Gpu(const Gpu&)=delete; Gpu& operator=(const Gpu&)=delete;
    ~Gpu(){
        if(device){
            (void)vkDeviceWaitIdle(device);
            if(fence) vkDestroyFence(device,fence,nullptr);
            if(cmdpool)vkDestroyCommandPool(device,cmdpool,nullptr);
            if(pipeline)vkDestroyPipeline(device,pipeline,nullptr);
            if(module)vkDestroyShaderModule(device,module,nullptr);
            if(layout)vkDestroyPipelineLayout(device,layout,nullptr);
            if(pool)vkDestroyDescriptorPool(device,pool,nullptr);
            if(desc)vkDestroyDescriptorSetLayout(device,desc,nullptr);
            if(sampler)vkDestroySampler(device,sampler,nullptr);
            if(view)vkDestroyImageView(device,view,nullptr);
            if(image)vkDestroyImage(device,image,nullptr);
            if(imem)vkFreeMemory(device,imem,nullptr);
            for (auto b:{upload,result}) {
                if(b.handle)vkDestroyBuffer(device,b.handle,nullptr);
                if(b.mem)vkFreeMemory(device,b.mem,nullptr);
            }
            vkDestroyDevice(device,nullptr);
        }
        if(instance)vkDestroyInstance(instance,nullptr);
    }
    void select(bool cpu) {
        auto app=init<VkApplicationInfo>(VK_STRUCTURE_TYPE_APPLICATION_INFO); app.apiVersion=VK_API_VERSION_1_0;
        auto ci=init<VkInstanceCreateInfo>(VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO); ci.pApplicationInfo=&app;
        ok(vkCreateInstance(&ci,nullptr,&instance),"instance");
        std::uint32_t n=0;ok(vkEnumeratePhysicalDevices(instance,&n,nullptr),"devices");
        std::vector<VkPhysicalDevice> list(n);
        if(n)ok(vkEnumeratePhysicalDevices(instance,&n,list.data()),"devices");
        for (auto p:list) {
            VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(p,&props);
            if(cpu && props.deviceType!=VK_PHYSICAL_DEVICE_TYPE_CPU)continue;
            VkImageFormatProperties ip{};
            if(vkGetPhysicalDeviceImageFormatProperties(p,format,VK_IMAGE_TYPE_2D,
                VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,0,&ip)!=VK_SUCCESS ||
                ip.maxExtent.width<extent.width || ip.maxExtent.height<extent.height)continue;
            std::uint32_t count=0;vkGetPhysicalDeviceQueueFamilyProperties(p,&count,nullptr);
            std::vector<VkQueueFamilyProperties> families(count);
            vkGetPhysicalDeviceQueueFamilyProperties(p,&count,families.data());
            for (std::uint32_t i=0;i<count;++i) if(families[i].queueCount && (families[i].queueFlags&VK_QUEUE_COMPUTE_BIT)){
                family=i;physical=p;name=props.deviceName;break;
            }
            if(physical)break;
        }
        if(!physical)throw std::runtime_error("no matching Vulkan sampled-image compute device");
        float priority=1;auto q=init<VkDeviceQueueCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO);
        q.queueFamilyIndex=family;q.queueCount=1;q.pQueuePriorities=&priority;
        auto dc=init<VkDeviceCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO);
        dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&q;
        ok(vkCreateDevice(physical,&dc,nullptr,&device),"device");
        vkGetDeviceQueue(device,family,0,&queue);vkGetPhysicalDeviceMemoryProperties(physical,&memories);
    }
    void allocate(const VkMemoryRequirements& req,VkMemoryPropertyFlags flags,VkDeviceMemory& out) {
        for(std::uint32_t i=0;i<memories.memoryTypeCount;++i)
            if ((req.memoryTypeBits&(1u<<i)) && (memories.memoryTypes[i].propertyFlags&flags)==flags) {
                auto a=init<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);
                a.allocationSize=req.size;a.memoryTypeIndex=i;
                ok(vkAllocateMemory(device,&a,nullptr,&out),"allocate");return;
            }
        throw std::runtime_error("no compatible memory type (buffers require host-visible/coherent)");
    }
    void buffer(VkDeviceSize size,VkBufferUsageFlags usage,Buf& b) {
        auto bi=init<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);bi.size=size;bi.usage=usage;
        ok(vkCreateBuffer(device,&bi,nullptr,&b.handle),"buffer");
        VkMemoryRequirements req{};vkGetBufferMemoryRequirements(device,b.handle,&req);
        allocate(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,b.mem);
        ok(vkBindBufferMemory(device,b.handle,b.mem,0),"bind buffer");
    }
    void resources(std::span<const std::uint8_t> bytes) {
        if(bytes.size()!=upload_size)throw std::invalid_argument("Vulkan fixture upload size mismatch");
        buffer(upload_size,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,upload);
        buffer(result_size,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,result);
        void* map=nullptr;ok(vkMapMemory(device,upload.mem,0,upload_size,0,&map),"map upload");
        std::memcpy(map,bytes.data(),bytes.size());vkUnmapMemory(device,upload.mem);
        auto ii=init<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);ii.imageType=VK_IMAGE_TYPE_2D;
        ii.format=format;ii.extent=extent;ii.mipLevels=ii.arrayLayers=1;
        ii.samples=VK_SAMPLE_COUNT_1_BIT;ii.tiling=VK_IMAGE_TILING_OPTIMAL;
        ii.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
        ok(vkCreateImage(device,&ii,nullptr,&image),"sampled image");
        VkMemoryRequirements req{};vkGetImageMemoryRequirements(device,image,&req);allocate(req,0,imem);
        ok(vkBindImageMemory(device,image,imem,0),"bind sampled image");
        auto vi=init<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
        vi.image=image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=ii.format;
        vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        ok(vkCreateImageView(device,&vi,nullptr,&view),"image view");
        auto si=init<VkSamplerCreateInfo>(VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO);
        si.minFilter=si.magFilter=VK_FILTER_NEAREST;si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.minLod=si.maxLod=0;si.maxAnisotropy=1;
        ok(vkCreateSampler(device,&si,nullptr,&sampler),"nearest sampler");
    }
    VkDescriptorSet setup(const char* shader) {
        const std::array<VkDescriptorSetLayoutBinding,2> bindings{{
            {0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
            {1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}}};
        auto di=init<VkDescriptorSetLayoutCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);
        di.bindingCount=2;di.pBindings=bindings.data();
        ok(vkCreateDescriptorSetLayout(device,&di,nullptr,&desc),"descriptor layout");
        const std::array<VkDescriptorPoolSize,2> sizes{{{bindings[0].descriptorType,1},{bindings[1].descriptorType,1}}};
        auto pi=init<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);
        pi.poolSizeCount=2;pi.pPoolSizes=sizes.data();pi.maxSets=1;
        ok(vkCreateDescriptorPool(device,&pi,nullptr,&pool),"descriptor pool");
        auto ai=init<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);
        ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&desc;
        VkDescriptorSet set{};ok(vkAllocateDescriptorSets(device,&ai,&set),"descriptor set");
        const VkDescriptorImageInfo im{sampler,view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorBufferInfo buf{result.handle,0,result_size};
        std::array<VkWriteDescriptorSet,2> writes{};
        for (unsigned i=0;i<2;++i){
            auto& d=writes[i];d.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;d.dstSet=set;
            d.dstBinding=i;d.descriptorType=bindings[i].descriptorType;d.descriptorCount=1;
        }
        writes[0].pImageInfo=&im;writes[1].pBufferInfo=&buf;vkUpdateDescriptorSets(device,2,writes.data(),0,nullptr);
        auto li=init<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);
        li.setLayoutCount=1;li.pSetLayouts=&desc;ok(vkCreatePipelineLayout(device,&li,nullptr,&layout),"pipeline layout");
        std::ifstream f(shader,std::ios::binary|std::ios::ate);const auto length=f.tellg();
        if(!f || length<20 || length>(1<<20) || length%4)throw std::runtime_error("missing or malformed SPIR-V");
        std::vector<std::uint32_t> words(static_cast<std::size_t>(length)/4);
        f.seekg(0);if(!f.read(reinterpret_cast<char*>(words.data()),length)||words[0]!=0x07230203)
            throw std::runtime_error("invalid SPIR-V");
        auto mi=init<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);
        mi.codeSize=words.size()*4;mi.pCode=words.data();ok(vkCreateShaderModule(device,&mi,nullptr,&module),"shader module");
        auto cp=init<VkComputePipelineCreateInfo>(VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO);
        cp.stage=init<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO);
        cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=module;cp.stage.pName="main";cp.layout=layout;
        ok(vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&cp,nullptr,&pipeline),"compute pipeline");
        return set;
    }
    std::vector<std::uint32_t> execute(VkDescriptorSet set) {
        auto pi=init<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);pi.queueFamilyIndex=family;
        ok(vkCreateCommandPool(device,&pi,nullptr,&cmdpool),"command pool");
        auto ai=init<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);
        ai.commandPool=cmdpool;ai.commandBufferCount=1;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        VkCommandBuffer cmd{};ok(vkAllocateCommandBuffers(device,&ai,&cmd),"command buffer");
        auto ci=init<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
        ok(vkBeginCommandBuffer(cmd,&ci),"begin command");
        auto bar=init<VkImageMemoryBarrier>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER);
        bar.image=image;bar.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        bar.srcQueueFamilyIndex=bar.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        bar.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;bar.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        bar.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&bar);
        VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent=extent;
        copy.bufferOffset=source_offset;copy.bufferRowLength=source_row_length;
        vkCmdCopyBufferToImage(cmd,upload.handle,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
        bar.oldLayout=bar.newLayout;bar.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        bar.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;bar.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&bar);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
        vkCmdDispatch(cmd,groups[0],groups[1],groups[2]);
        auto host=init<VkBufferMemoryBarrier>(VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER);
        host.buffer=result.handle;host.size=VK_WHOLE_SIZE;
        host.srcQueueFamilyIndex=host.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        host.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&host,0,nullptr);
        ok(vkEndCommandBuffer(cmd),"end command");
        auto fi=init<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);
        ok(vkCreateFence(device,&fi,nullptr,&fence),"fence");
        auto si=init<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);si.commandBufferCount=1;si.pCommandBuffers=&cmd;
        ok(vkQueueSubmit(queue,1,&si,fence),"submit");ok(vkWaitForFences(device,1,&fence,VK_TRUE,10'000'000'000ull),"wait");
        std::vector<std::uint32_t> output(result_size/4);void* map=nullptr;
        ok(vkMapMemory(device,result.mem,0,result_size,0,&map),"map readback");std::memcpy(output.data(),map,result_size);
        vkUnmapMemory(device,result.mem);return output;
    }
};
}

int main(int argc,char** argv){
    int i=1;
    const bool cpu=i<argc && std::string_view(argv[i])=="--require-cpu";
    i+=cpu;
    const bool rgb=i<argc && std::string_view(argv[i])=="--rgb565";
    const bool rgb555=i<argc && std::string_view(argv[i])=="--d1rgb555";
    const bool rgb888=i<argc && std::string_view(argv[i])=="--d8rgb888";
    i+=rgb || rgb555 || rgb888;
    if(argc!=i+1)return 2;
    try {
        if(rgb888) {
            // Orthogonal byte-pair matrix over GF(256): all six channel pairs
            // visit every possible combination. Complementing the dummy byte
            // exercises a second 65536-word matrix with identical RGB.
            constexpr unsigned w=256,h=256,pitch=1032,offset=4;
            const auto packet=depth_fixture::via_ppu(words({0x00081a00,offset,0x0001be29,0x00041a10,0xaae4,
                 0x00041a18,0x01000100,0x00041840,0x00100408,0x00041a0c,0x80000000,
                 0x00041a14,0x01012000,0x00041a08,0x00030303}));
            std::vector<std::vector<bool>> pairs(6,std::vector<bool>(65536));
            std::vector<Pixel> first;
            for(unsigned pass=0;pass<2;++pass) {
                Bytes guest(offset+pitch*h,0xcd),raw(guest.size(),0xda);
                for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x) {
                    const unsigned twice=((y*2)&255)^((y&128)?0x1b:0);
                    const std::array<unsigned,4> chan{{(x^twice)^(pass?255:0),x,y,x^y}};
                    const auto p=offset+y*pitch+4*x;
                    unsigned k=0;
                    for(unsigned a=0;a<4;++a)for(unsigned b=a+1;b<4;++b,++k) {
                        if(!pass) {
                            const unsigned pair=chan[a]*256+chan[b];
                            CHECK(!pairs[k][pair]);pairs[k][pair]=true;
                        }
                    }
                    for(unsigned c=0;c<4;++c)guest[p+c]=std::uint8_t(chan[c]);
                    // Only endian-convert the 32-bit raw word, not channels.
                    const std::uint32_t native=(std::uint32_t(guest[p])<<24)|
                        (std::uint32_t(guest[p+1])<<16)|(std::uint32_t(guest[p+2])<<8)|guest[p+3];
                    std::memcpy(raw.data()+p,&native,4);
                }
                const auto tex=Texture::decode(packet,guest);
                if(!pass)first.assign(tex.texels().begin(),tex.texels().end());
                else CHECK(std::equal(first.begin(),first.end(),tex.texels().begin()));
                Gpu vk;vk.extent={w,h,1};vk.format=VK_FORMAT_R32_UINT;vk.upload_size=raw.size();
                vk.result_size=(w*h+48)*4;vk.source_offset=offset;vk.source_row_length=pitch/4;
                vk.groups={32,32,1};vk.select(cpu);vk.resources(raw);
                const auto result=vk.execute(vk.setup(argv[i]));
                for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x) {
                    const auto p=tex.nearest(int(x*256+128),int(y*256+128));
                    CHECK(p==Pixel(std::uint8_t(x),std::uint8_t(y),std::uint8_t(x^y),255));
                    const auto v=result[y*w+x];
                    CHECK(p==Pixel(std::uint8_t(v),std::uint8_t(v>>8),std::uint8_t(v>>16),std::uint8_t(v>>24)));
                }
                for(int plane=0;plane<3;++plane)for(int y=0;y<4;++y)for(int x=0;x<4;++x) {
                    int u=x*16384+8192,v=y*16384+8192;
                    if(plane==1){u=x*32768-16384;v=y*32768-16384;}
                    if(plane==2){const auto orig=u;u=65536-v;v=orig;}
                    const auto p=tex.nearest(u,v);
                    const auto q=result[w*h+plane*16+y*4+x];
                    CHECK(p==Pixel(std::uint8_t(q),std::uint8_t(q>>8),std::uint8_t(q>>16),std::uint8_t(q>>24)));
                }
                std::cout<<"texture-vulkan D8RGB888 "<<(pass?"complemented dummy matrix":"pairwise-complete matrix")
                         <<": 65536/65536 raw words + 48/48 nearest/clamp/rotate samples exact RGBA8; "<<vk.name<<"\n";
            }
            for(const auto& seen:pairs)CHECK(std::all_of(seen.begin(),seen.end(),[](bool v){return v;}));
            return 0;
        }
        if(rgb || rgb555) {
            constexpr unsigned w=256,h=256,pitch=516,offset=4;
            const auto packet=depth_fixture::via_ppu(words({0x00081a00,offset,rgb555?0x0001bd29u:0x0001a429u,0x00041a10,0xaae4,
                 0x00041a18,0x01000100,0x00041840,0x00100204,0x00041a0c,0x80000000,
                 0x00041a14,0x01012000,0x00041a08,0x00030303}));
            Bytes guest(offset+pitch*h,0xcd),raw(guest.size(),0xda);
            for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x) {
                const std::uint16_t q=std::uint16_t(y*w+x); const auto p=offset+y*pitch+2*x;
                guest[p]=std::uint8_t(q/256);guest[p+1]=std::uint8_t(q%256);
                // Only endian-convert the 16-bit guest word. No channel decoding
                // on the CPU upload path; integer image + shader are independent.
                const std::uint16_t native=std::uint16_t(unsigned(guest[p])*256+guest[p+1]);
                std::memcpy(raw.data()+p,&native,2);
            }
            const auto tex=Texture::decode(packet,guest);
            Gpu vk;vk.extent={w,h,1};vk.format=VK_FORMAT_R16_UINT;vk.upload_size=raw.size();
            vk.result_size=(w*h+48)*4;vk.source_offset=offset;vk.source_row_length=pitch/2;
            vk.groups={32,32,1};vk.select(cpu);vk.resources(raw);
            const auto result=vk.execute(vk.setup(argv[i]));
            for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x) {
                const auto p=tex.nearest(int(x*256+128),int(y*256+128));
                const auto v=result[y*w+x];
                CHECK(p==Pixel(std::uint8_t(v),std::uint8_t(v>>8),std::uint8_t(v>>16),std::uint8_t(v>>24)));
            }
            for(int plane=0;plane<3;++plane)for(int y=0;y<4;++y)for(int x=0;x<4;++x) {
                int u=x*16384+8192,v=y*16384+8192;
                if(plane==1){u=x*32768-16384;v=y*32768-16384;}
                if(plane==2){const auto orig=u;u=65536-v;v=orig;}
                const auto p=tex.nearest(u,v);
                const auto q=result[w*h+plane*16+y*4+x];
                CHECK(p==Pixel(std::uint8_t(q),std::uint8_t(q>>8),std::uint8_t(q>>16),std::uint8_t(q>>24)));
            }
            std::cout<<"texture-vulkan "<<(rgb555?"D1RGB555":"RGB565")<<" independent integer image: 65536/65536 raw codes + 48/48 nearest/clamp/rotate samples exact RGBA8; "<<vk.name<<"\n";
            return 0;
        }
        const auto tex=Texture::decode(depth_fixture::via_ppu(parameters()),memory());
        Gpu vk;vk.select(cpu);
        static_assert(sizeof(Pixel)==4);
        vk.resources({reinterpret_cast<const std::uint8_t*>(tex.texels().data()),16});const auto words=vk.execute(vk.setup(argv[i]));
        for(int p=0;p<3;++p)for(int y=0;y<4;++y)for(int x=0;x<4;++x) {
            auto u=x*16384+8192,v=y*16384+8192;
            if(p==1){u=x*32768-16384;v=y*32768-16384;}
            if(p==2){const auto orig=u;u=65536-v;v=orig;}
            const auto idx=(p==2)?(x/2)*2+(3-y)/2:(y/2)*2+x/2;
            const auto sw=tex.nearest(u,v);
            const auto word=words[16*p+4*y+x];
            const Pixel hw{std::uint8_t(word),std::uint8_t(word>>8),std::uint8_t(word>>16),std::uint8_t(word>>24)};
            CHECK(hw==golden[idx] && hw==sw);
        }
        std::cout<<"texture-vulkan sampled-image nearest: interior=16/16 clamp=16/16 rotated=16/16 RGBA8; "<<vk.name<<"\n";
    }catch(const std::exception& e){std::cerr<<"texture-vulkan: "<<e.what()<<'\n';return 1;}
}
