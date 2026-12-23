// Derived from our independently verified offscreen point-probe Vulkan utility.
// Dedicated logical static1 surface; never touches guest memory or GET.
#include <vulkan/vulkan.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace {
using Bytes=std::vector<std::uint8_t>;
constexpr unsigned W=1280,H=720;
constexpr VkDeviceSize color_bytes=VkDeviceSize(W)*H*4;
constexpr VkFormat cf=VK_FORMAT_R8G8B8A8_UNORM,df=VK_FORMAT_D24_UNORM_S8_UINT;
struct Input {std::array<std::uint32_t,4> p,c,t;};
struct Push {std::array<std::uint32_t,16> matrix;};
static_assert(sizeof(Input)==48&&sizeof(Push)==64);
template<class T>T vi(VkStructureType type){T t{};t.sType=type;return t;}
void ck(VkResult r,const char*msg){if(r!=VK_SUCCESS)throw std::runtime_error(std::string(msg)+": VkResult="+std::to_string(r));}
Bytes read(const char*name,std::size_t limit){std::ifstream in(name,std::ios::binary);if(!in)throw std::runtime_error("cannot open input");Bytes b(limit+1);in.read(reinterpret_cast<char*>(b.data()),b.size());const auto n=in.gcount();if(in.bad()||n<1||static_cast<std::size_t>(n)>limit)throw std::runtime_error("input size");b.resize(static_cast<std::size_t>(n));return b;}
std::uint32_t word(const Bytes& b,unsigned p){if(p+4>b.size())throw std::runtime_error("truncated word");return (std::uint32_t(b[p])<<24)|(std::uint32_t(b[p+1])<<16)|(std::uint32_t(b[p+2])<<8)|b[p+3];}
struct Buffer {VkBuffer handle{};VkDeviceMemory mem{};};
struct Image {VkImage handle{};VkDeviceMemory mem{};VkImageView view{};};
struct Context {
    VkInstance instance{};VkPhysicalDevice physical{};VkPhysicalDeviceProperties props{};VkPhysicalDeviceMemoryProperties memories{};VkDevice dev{};VkQueue queue{};unsigned family{};
    Buffer vertices{},readback{};Image color{},depth{};
    VkRenderPass pass{};VkFramebuffer fb{};VkPipelineLayout layout{};VkPipeline pipeline{};VkShaderModule vs{},fs{};VkCommandPool pool{};VkFence fence{};
    void free_buffer(Buffer& b){if(b.handle)vkDestroyBuffer(dev,b.handle,nullptr);if(b.mem)vkFreeMemory(dev,b.mem,nullptr);b={};}
    void release_draw(){
        if(fence)vkDestroyFence(dev,fence,nullptr);
        if(pool)vkDestroyCommandPool(dev,pool,nullptr);
        if(pipeline)vkDestroyPipeline(dev,pipeline,nullptr);
        if(layout)vkDestroyPipelineLayout(dev,layout,nullptr);
        if(vs)vkDestroyShaderModule(dev,vs,nullptr);
        if(fs)vkDestroyShaderModule(dev,fs,nullptr);
        if(fb)vkDestroyFramebuffer(dev,fb,nullptr);
        if(pass)vkDestroyRenderPass(dev,pass,nullptr);
        fence={};pool={};pipeline={};layout={};vs={};fs={};fb={};pass={};
        free_buffer(vertices);
    }
    ~Context(){if(dev){(void)vkDeviceWaitIdle(dev);release_draw();for(auto p:{&color,&depth}){if(p->view)vkDestroyImageView(dev,p->view,nullptr);if(p->handle)vkDestroyImage(dev,p->handle,nullptr);if(p->mem)vkFreeMemory(dev,p->mem,nullptr);}free_buffer(readback);vkDestroyDevice(dev,nullptr);}if(instance)vkDestroyInstance(instance,nullptr);}
    std::uint32_t mem_index(const VkMemoryRequirements& mr,VkMemoryPropertyFlags req){for(unsigned i=0;i<memories.memoryTypeCount;++i)if((mr.memoryTypeBits&(1u<<i))&&(memories.memoryTypes[i].propertyFlags&req)==req)return i;throw std::runtime_error("memory type missing");}
    void allocate(const VkMemoryRequirements& mr,VkMemoryPropertyFlags req,VkDeviceMemory& out){auto a=vi<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);a.allocationSize=mr.size;a.memoryTypeIndex=mem_index(mr,req);ck(vkAllocateMemory(dev,&a,nullptr,&out),"allocate");}
    void buffer(Buffer& b,VkDeviceSize bytes,VkBufferUsageFlags usage){auto x=vi<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);x.size=bytes;x.usage=usage;x.sharingMode=VK_SHARING_MODE_EXCLUSIVE;ck(vkCreateBuffer(dev,&x,nullptr,&b.handle),"buffer");VkMemoryRequirements mr{};vkGetBufferMemoryRequirements(dev,b.handle,&mr);allocate(mr,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,b.mem);ck(vkBindBufferMemory(dev,b.handle,b.mem,0),"bind buffer");}
    void image(Image& i,VkFormat format,VkImageUsageFlags usage,VkImageAspectFlags aspect){auto x=vi<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);x.imageType=VK_IMAGE_TYPE_2D;x.format=format;x.extent={W,H,1};x.mipLevels=x.arrayLayers=1;x.samples=VK_SAMPLE_COUNT_1_BIT;x.tiling=VK_IMAGE_TILING_OPTIMAL;x.usage=usage;x.sharingMode=VK_SHARING_MODE_EXCLUSIVE;x.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;ck(vkCreateImage(dev,&x,nullptr,&i.handle),"image");VkMemoryRequirements mr{};vkGetImageMemoryRequirements(dev,i.handle,&mr);allocate(mr,0,i.mem);ck(vkBindImageMemory(dev,i.handle,i.mem,0),"bind image");auto v=vi<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);v.image=i.handle;v.viewType=VK_IMAGE_VIEW_TYPE_2D;v.format=format;v.subresourceRange={aspect,0,1,0,1};ck(vkCreateImageView(dev,&v,nullptr,&i.view),"view");}
    void init(){
        auto app=vi<VkApplicationInfo>(VK_STRUCTURE_TYPE_APPLICATION_INFO);app.pApplicationName="Cellseed static1 capture logical offscreen";app.apiVersion=VK_API_VERSION_1_0;
        auto x=vi<VkInstanceCreateInfo>(VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO);x.pApplicationInfo=&app;ck(vkCreateInstance(&x,nullptr,&instance),"instance");
        std::uint32_t n=0;ck(vkEnumeratePhysicalDevices(instance,&n,nullptr),"devices");std::vector<VkPhysicalDevice> ds(n);ck(vkEnumeratePhysicalDevices(instance,&n,ds.data()),"devices list");
        for(auto d:ds){VkPhysicalDeviceProperties p{};vkGetPhysicalDeviceProperties(d,&p);if(p.deviceType!=VK_PHYSICAL_DEVICE_TYPE_CPU)continue;
            std::uint32_t qn=0;vkGetPhysicalDeviceQueueFamilyProperties(d,&qn,nullptr);std::vector<VkQueueFamilyProperties> q(qn);vkGetPhysicalDeviceQueueFamilyProperties(d,&qn,q.data());
            for(unsigned k=0;k<qn;++k){if(q[k].queueFlags&VK_QUEUE_GRAPHICS_BIT){physical=d;props=p;family=k;break;}}
            if(physical)break;}
        if(!physical)throw std::runtime_error("no CPU Vulkan graphics implementation");
        VkImageFormatProperties usable{};
        ck(vkGetPhysicalDeviceImageFormatProperties(physical,cf,VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,0,&usable),"RGBA8 format");
        ck(vkGetPhysicalDeviceImageFormatProperties(physical,df,VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,0,&usable),"D24S8 format");
        vkGetPhysicalDeviceMemoryProperties(physical,&memories);float priority=1;
        auto q=vi<VkDeviceQueueCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO);q.queueFamilyIndex=family;q.queueCount=1;q.pQueuePriorities=&priority;
        auto ci=vi<VkDeviceCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO);ci.queueCreateInfoCount=1;ci.pQueueCreateInfos=&q;
        ck(vkCreateDevice(physical,&ci,nullptr,&dev),"device");vkGetDeviceQueue(dev,family,0,&queue);
    }
    void mod(const char*path,VkShaderModule& out){const auto bytes=read(path,1<<20);if(bytes.size()<20||bytes.size()%4)throw std::runtime_error("bad SPIR-V size");std::vector<std::uint32_t> w(bytes.size()/4);std::memcpy(w.data(),bytes.data(),bytes.size());if(w[0]!=0x07230203)throw std::runtime_error("bad SPIR-V magic");auto m=vi<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);m.codeSize=bytes.size();m.pCode=w.data();ck(vkCreateShaderModule(dev,&m,nullptr,&out),"module");}
    void setup(const char*vert,const char*frag){
        buffer(vertices,6*sizeof(Input),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        buffer(readback,2*color_bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        image(color,cf,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
        image(depth,df,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT);
        VkAttachmentDescription a{};a.format=cf;a.samples=VK_SAMPLE_COUNT_1_BIT;a.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;a.storeOp=VK_ATTACHMENT_STORE_OP_STORE;a.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;a.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;a.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        auto z=a;z.format=df;z.storeOp=VK_ATTACHMENT_STORE_OP_STORE;z.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        std::array attachments{a,z};VkAttachmentReference cr{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},zr{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sub.colorAttachmentCount=1;sub.pColorAttachments=&cr;sub.pDepthStencilAttachment=&zr;
        std::array<VkSubpassDependency,2> dependencies={{{VK_SUBPASS_EXTERNAL,0,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,0,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,0},{0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,0}}};
        auto pi=vi<VkRenderPassCreateInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO);pi.attachmentCount=2;pi.pAttachments=attachments.data();pi.subpassCount=1;pi.pSubpasses=&sub;pi.dependencyCount=2;pi.pDependencies=dependencies.data();ck(vkCreateRenderPass(dev,&pi,nullptr,&pass),"pass");
        std::array views{color.view,depth.view};auto fi=vi<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);fi.renderPass=pass;fi.attachmentCount=2;fi.pAttachments=views.data();fi.width=W;fi.height=H;fi.layers=1;ck(vkCreateFramebuffer(dev,&fi,nullptr,&fb),"framebuffer");mod(vert,vs);mod(frag,fs);
        VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Push)};auto li=vi<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);li.pushConstantRangeCount=1;li.pPushConstantRanges=&range;ck(vkCreatePipelineLayout(dev,&li,nullptr,&layout),"layout");
        auto v=vi<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO);v.stage=VK_SHADER_STAGE_VERTEX_BIT;v.module=vs;v.pName="main";auto f=v;f.stage=VK_SHADER_STAGE_FRAGMENT_BIT;f.module=fs;const std::array stages{v,f};
        VkVertexInputBindingDescription binding{0,sizeof(Input),VK_VERTEX_INPUT_RATE_VERTEX};
        std::array<VkVertexInputAttributeDescription,3> attributes={{{0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0},{1,0,VK_FORMAT_R32G32B32A32_SFLOAT,16},{2,0,VK_FORMAT_R32G32B32A32_SFLOAT,32}}};
        auto vii=vi<VkPipelineVertexInputStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO);vii.vertexBindingDescriptionCount=1;vii.pVertexBindingDescriptions=&binding;vii.vertexAttributeDescriptionCount=3;vii.pVertexAttributeDescriptions=attributes.data();
        auto ia=vi<VkPipelineInputAssemblyStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO);ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkViewport vp{0,0,float(W),float(H),0,1};VkRect2D sc{{0,0},{W,H}};
        auto vps=vi<VkPipelineViewportStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO);vps.viewportCount=1;vps.pViewports=&vp;vps.scissorCount=1;vps.pScissors=&sc;
        auto rs=vi<VkPipelineRasterizationStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO);rs.polygonMode=VK_POLYGON_MODE_FILL;rs.cullMode=VK_CULL_MODE_NONE;rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;rs.lineWidth=1.f;
        auto ms=vi<VkPipelineMultisampleStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO);ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;auto ds=vi<VkPipelineDepthStencilStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO);ds.depthTestEnable=VK_TRUE;ds.depthWriteEnable=VK_TRUE;ds.depthCompareOp=VK_COMPARE_OP_LESS;VkPipelineColorBlendAttachmentState ba{};ba.colorWriteMask=15;auto blend=vi<VkPipelineColorBlendStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO);blend.attachmentCount=1;blend.pAttachments=&ba;
        auto g=vi<VkGraphicsPipelineCreateInfo>(VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO);g.stageCount=2;g.pStages=stages.data();g.pVertexInputState=&vii;g.pInputAssemblyState=&ia;g.pViewportState=&vps;g.pRasterizationState=&rs;g.pMultisampleState=&ms;g.pDepthStencilState=&ds;g.pColorBlendState=&blend;g.layout=layout;g.renderPass=pass;ck(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&g,nullptr,&pipeline),"static1 logical pipeline");
    }
    Bytes draw(const std::array<Input,6>& data,const Push& push){
        void* ptr=nullptr;ck(vkMapMemory(dev,vertices.mem,0,sizeof(data),0,&ptr),"map vertices");std::memcpy(ptr,data.data(),sizeof(data));vkUnmapMemory(dev,vertices.mem);
        auto p=vi<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);p.queueFamilyIndex=family;ck(vkCreateCommandPool(dev,&p,nullptr,&pool),"pool");auto a=vi<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);a.commandPool=pool;a.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;a.commandBufferCount=1;VkCommandBuffer cmd{};ck(vkAllocateCommandBuffers(dev,&a,&cmd),"command");auto b=vi<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);ck(vkBeginCommandBuffer(cmd,&b),"begin");
        std::array<VkClearValue,2> clear{};for(float& c:clear[0].color.float32)c=32.f/255.f;
        // Clear-depth and depth-write are explicitly chosen reference reset
        // values; guest did not set those registers in this FIFO capture.
        clear[1].depthStencil={1,0};auto pb=vi<VkRenderPassBeginInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO);pb.renderPass=pass;pb.framebuffer=fb;pb.renderArea={{0,0},{W,H}};pb.clearValueCount=2;pb.pClearValues=clear.data();vkCmdBeginRenderPass(cmd,&pb,VK_SUBPASS_CONTENTS_INLINE);vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);const VkDeviceSize offset=0;vkCmdBindVertexBuffers(cmd,0,1,&vertices.handle,&offset);vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);vkCmdDraw(cmd,6,1,0,0);vkCmdEndRenderPass(cmd);VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={W,H,1};vkCmdCopyImageToBuffer(cmd,color.handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,readback.handle,1,&copy);
        copy.bufferOffset=color_bytes;copy.imageSubresource.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT;vkCmdCopyImageToBuffer(cmd,depth.handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,readback.handle,1,&copy);auto barrier=vi<VkBufferMemoryBarrier>(VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER);barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;barrier.buffer=readback.handle;barrier.size=VK_WHOLE_SIZE;vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&barrier,0,nullptr);ck(vkEndCommandBuffer(cmd),"end");auto fe=vi<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);ck(vkCreateFence(dev,&fe,nullptr,&fence),"fence");auto sub=vi<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);sub.commandBufferCount=1;sub.pCommandBuffers=&cmd;ck(vkQueueSubmit(queue,1,&sub,fence),"submit");ck(vkWaitForFences(dev,1,&fence,VK_TRUE,10000000000ull),"wait");ck(vkMapMemory(dev,readback.mem,0,2*color_bytes,0,&ptr),"map readback");Bytes out(static_cast<std::size_t>(2*color_bytes));std::memcpy(out.data(),ptr,out.size());vkUnmapMemory(dev,readback.mem);return out;
    }
};
}
int main(int argc,char**argv){
    try{
        if(argc!=6)throw std::invalid_argument("usage: vulkan MATRIX_PACKET72 VERTICES144 VERT.spv FRAG.spv OUTPUT.rgba");
        const auto matrix=read(argv[1],72),raw=read(argv[2],144);
        if(matrix.size()!=72||raw.size()!=144||word(matrix,0)!=0x441efc||word(matrix,4)!=256)throw std::runtime_error("bad actual inputs");
        Push push{};for(unsigned i=0;i<16;++i)push.matrix[i]=word(matrix,8+4*i);
        std::array<Input,6> data{};
        for(unsigned i=0;i<6;++i){const auto p=24*i;auto& v=data[i];v.p={word(raw,p),word(raw,p+4),word(raw,p+8),0x3f800000};v.t={word(raw,p+16),word(raw,p+20),0,0x3f800000};for(unsigned j=0;j<4;++j){if(raw[p+12+j]!=255)throw std::runtime_error("white UB4 only");v.c[j]=0x3f800000;}}
        Context ctx;ctx.init();ctx.setup(argv[3],argv[4]);auto out=ctx.draw(data,push);
        std::ofstream file(argv[5],std::ios::binary);if(!file.write(reinterpret_cast<const char*>(out.data()),color_bytes))throw std::runtime_error("write color readback");
        // Vulkan depth-aspect buffer format is X8_D24_UNORM_PACK32.
        // Ignore unused X8; emit canonical BE24 logical depth values only.
        std::ofstream zfile(std::string(argv[5])+".depth",std::ios::binary);
        for(unsigned i=0;i<W*H;++i){std::uint32_t packed=0;std::memcpy(&packed,out.data()+color_bytes+4*i,4);
            const auto v=packed&0x00ffffffu;const std::array<char,3> be{char(v>>16),char(v>>8),char(v)};
            if(!zfile.write(be.data(),3))throw std::runtime_error("write depth readback");}
        std::cout<<"Offscreen logical 1280x720 Vulkan CPU device: "<<ctx.props.deviceName<<"\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
