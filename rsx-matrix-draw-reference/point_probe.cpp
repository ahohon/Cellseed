#include "bridge.hpp"
#include <vulkan/vulkan.h>
#include <array>
#include <bit>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <string_view>
#include <vector>
namespace {
using matrix_draw_ref::Byte;using matrix_draw_ref::Bytes;
constexpr unsigned W=1280,H=720;
constexpr VkDeviceSize color_bytes=VkDeviceSize(W)*H*4;
constexpr VkFormat cf=VK_FORMAT_R8G8B8A8_UNORM,df=VK_FORMAT_D24_UNORM_S8_UINT;
struct Input {std::array<std::uint32_t,4> p,c;};
struct Push {std::array<std::uint32_t,16> matrix;float point_size;};
static_assert(sizeof(Input)==32&&sizeof(Push)==68);
template<class T>T vi(VkStructureType type){T t{};t.sType=type;return t;}
void ck(VkResult r,const char* msg){if(r!=VK_SUCCESS)throw std::runtime_error(std::string(msg)+": VkResult="+std::to_string(r));}
Bytes read(const char*name,std::size_t limit){std::ifstream in(name,std::ios::binary);if(!in)throw std::runtime_error("cannot open capture/module");Bytes b(limit+1);in.read(reinterpret_cast<char*>(b.data()),b.size());const auto n=in.gcount();if(in.bad()||n<1||static_cast<std::size_t>(n)>limit)throw std::runtime_error("capture/module size");b.resize(static_cast<std::size_t>(n));return b;}
std::string replace(std::string s,std::string_view a,std::string_view b){auto pos=s.find(a);if(pos==s.npos||s.find(a,pos+1)!=s.npos)throw std::runtime_error("unexpected matrix shader ABI");s.replace(pos,a.size(),b);return s;}
std::string shader(const matrix_draw_ref::Draw& d){
    const auto p=vp_mov::Program::microcode(d.vp_code,vp_mov::Profile::direct_dp4_constants);
    // Reuse the validated VP translation; only change the deliberately
    // synthetic old push/attribute ABI into real input locations 0 and 3.
    auto s=p.fixture_matrix_color_glsl(d.matrix.first);
    s=replace(s,"vec4 p01; vec4 p2a0; vec4 a12; vec4 c[4];","vec4 c[4]; float point_size;");
    s=replace(s,"layout(location=0) out vec4 varying0;","layout(location=0) in vec4 in0;\nlayout(location=3) in vec4 in3;\nlayout(location=0) out vec4 varying0;");
    s=replace(s,"    vec2 p=gl_VertexIndex==0?f.p01.xy:(gl_VertexIndex==1?f.p01.zw:f.p2a0.xy);\n    vec2 a=gl_VertexIndex==0?f.p2a0.zw:(gl_VertexIndex==1?f.a12.xy:f.a12.zw);\n    vec4 in0=vec4(p,0,1), in3=vec4(a,0,1), out0,out1;","    vec4 out0,out1;");
    // Observed RSX viewport scales x=640,y=-360,z=.5 and translates
    // x=640,y=360,z=.5; Vulkan positive-height viewport gets equivalent
    // y and z transform in the probe vertex adapter. Do not modify VP.
    return replace(s,"gl_Position=vec4(out0.x,-out0.y,out0.zw); varying0=out1;","gl_Position=vec4(out0.x,-out0.y,(out0.z+out0.w)*0.5,out0.w); gl_PointSize=f.point_size; varying0=out1;");
}
void validate_state(const matrix_draw_ref::Draw& d,unsigned scope){
    const unsigned prim=scope>=9?10:scope==2?4:scope==3?3:scope==7?9:scope==8?8:scope+1;
    const unsigned start=scope>=9?78+6*(scope-9):scope<4?4*scope:16+8*(scope-4),count=scope>=9?6:scope<4?4:8;
    if((scope==10||scope>13)||d.primitive!=prim||d.vertices.size()!=count||d.batches.size()!=1||d.batches[0].start!=start||d.batches[0].count!=count)
        throw std::runtime_error("not a bounded published draw");
    std::map<unsigned,std::uint32_t> state;for(auto w:d.deferred_state)state[w.method]=w.value;
    const std::pair<unsigned,std::uint32_t> required[]={
        {0x0324,0x01010101},{0x0370,0},{0x0a00,0x5000000},{0x0a04,0x2d00000},{0x0394,0},{0x0398,0x3f800000},
        {0x0a20,0x44200000},{0x0a24,0x43b40000},{0x0a28,0x3f000000},{0x0a2c,0},{0x0a30,0x44200000},{0x0a34,0xc3b40000},{0x0a38,0x3f000000},{0x0a3c,0},
        {0x1d90,0x40404040},{0x0a74,1},{0x0a6c,0x201},{0x0208,0x090a0148},{0x020c,0x1400},{0x0210,0},{0x0214,0x708000},{0x0200,0x5000000},{0x0204,0x2d00000},{0x0220,1},{0x1d94,0xf1},{0x1ee0,scope==0?0x40a00000u:0x3f800000u}};
    for(auto [m,v]:required){auto it=state.find(m);if(it==state.end()||it->second!=v)throw std::runtime_error("required state differs from observed whitelist");}
    if(scope!=0){
        if(scope==1){
            if(state.at(0x1db4)!=1||state.at(0x1db8)!=0x12340003||state.contains(0x03b8)||state.contains(0x03bc))
                throw std::runtime_error("unexpected stippled LINES state");
        }else if(scope==2){
            if(state.at(0x1db4)!=0||state.at(0x03b8)!=0x28||state.contains(0x03bc))
                throw std::runtime_error("unexpected wide LINE_STRIP state");
        }else if(scope==3){
            if(state.at(0x1db4)!=0||state.at(0x03b8)!=8||state.at(0x03bc)!=1)
                throw std::runtime_error("unexpected captured smooth LINE_LOOP state");
        }else{
            for(auto m:{0x1db4u,0x03bcu})if(state.at(m)!=0)throw std::runtime_error("stipple or line smoothing enabled");
        }
        if(scope>=9){
            const auto mode=scope==11?0x1b00u:scope==12?0x1b01u:0x1b02u;
            if(state.at(0x182c)!=mode||
               (scope==13?state.at(0x147c)!=1:state.contains(0x147c))||
               (scope==9?state.contains(0x1838):state.at(0x1838)!=0))
                throw std::runtime_error("unexpected captured polygon mode/smooth/stipple");
            if(scope==12&&state.at(0x03b8)!=8)throw std::runtime_error("unexpected polygon line width");
            if(scope==13)for(unsigned row=0;row<32;++row)
                if(state.at(0x1480+4*row)!=(std::uint32_t(1)<<row))throw std::runtime_error("unexpected captured polygon stipple pattern");
            // Guest polygon order is clockwise in clip-space x/y. With
            // reference CCW front-face, this selects guest BACK mode.
            // Verify strictly convex, entirely unclipped six-vertex input.
            for(unsigned i=0;i<6;++i){
                const auto& a=d.vertices[i].clip_position.bits;
                const auto& b=d.vertices[(i+1)%6].clip_position.bits;
                const auto& c=d.vertices[(i+2)%6].clip_position.bits;
                auto x=[](const auto& v){return std::bit_cast<float>(v[0]);};
                auto y=[](const auto& v){return std::bit_cast<float>(v[1]);};
                if(a[3]!=0x3f800000u||a[2]!=0xbf800000u||!(x(a)>-1&&x(a)<1&&y(a)>-1&&y(a)<1)||
                   !((x(b)-x(a))*(y(c)-y(b))-(y(b)-y(a))*(x(c)-x(b))<0))
                    throw std::runtime_error("polygon not captured clockwise convex unclipped profile");
            }
        }else for(auto m:{0x182cu,0x1838u,0x147cu})if(state.contains(m))throw std::runtime_error("polygon state outside default reference assumptions");
    }
}
// Vulkan has no native quads. Expand *indices*, not attributes or shader
// outputs; eight guest vertices stay in their original order.
std::vector<std::uint16_t> draw_indices(const matrix_draw_ref::Draw& d,unsigned scope){
    if(scope==3){
        if(d.primitive!=3||d.vertices.size()!=4)throw std::runtime_error("only captured four-vertex loop");
        return {0,1,1,2,2,3,3,0};
    }
    if(scope==12){
        if(d.primitive!=10||d.vertices.size()!=6)throw std::runtime_error("only captured convex six-vertex perimeter");
        std::vector<std::uint16_t> out;
        for(std::uint16_t i=0;i<6;++i){out.push_back(i);out.push_back(static_cast<std::uint16_t>((i+1)%6));}
        return out;
    }
    if(d.primitive!=8&&d.primitive!=9)return {};
    if(d.vertices.size()!=8)throw std::runtime_error("only captured eight-vertex quad scope");
    std::vector<std::uint16_t> out;
    if(d.primitive==9){
        for(std::uint16_t i=0;i<6;i+=2){
            for(auto j:{0,1,2,1,3,2})out.push_back(static_cast<std::uint16_t>(i+j));
        }
    }else{
        for(std::uint16_t i=0;i<8;i+=4){
            for(auto j:{0,1,2,0,2,3})out.push_back(static_cast<std::uint16_t>(i+j));
        }
    }
    return out;
}
struct Buffer {VkBuffer handle{};VkDeviceMemory mem{};};
struct Image {VkImage handle{};VkDeviceMemory mem{};VkImageView view{};};
struct Context {
    VkInstance instance{};VkPhysicalDevice physical{};VkPhysicalDeviceProperties props{};VkPhysicalDeviceMemoryProperties memories{};VkDevice dev{};VkQueue queue{};unsigned family{};
    Buffer vertices{},indices{},readback{};Image color{},depth{};
    VkRenderPass pass{};VkFramebuffer fb{};VkPipelineLayout layout{};VkPipeline pipeline{};VkShaderModule vs{},fs{};VkCommandPool pool{};VkFence fence{};bool load_previous=false;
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
        free_buffer(vertices);free_buffer(indices);
    }
    ~Context(){if(dev){(void)vkDeviceWaitIdle(dev);release_draw();for(auto p:{&color,&depth}){if(p->view)vkDestroyImageView(dev,p->view,nullptr);if(p->handle)vkDestroyImage(dev,p->handle,nullptr);if(p->mem)vkFreeMemory(dev,p->mem,nullptr);}free_buffer(readback);vkDestroyDevice(dev,nullptr);}if(instance)vkDestroyInstance(instance,nullptr);}
    std::uint32_t mem_index(const VkMemoryRequirements& mr,VkMemoryPropertyFlags req){for(unsigned i=0;i<memories.memoryTypeCount;++i)if((mr.memoryTypeBits&(1u<<i))&&(memories.memoryTypes[i].propertyFlags&req)==req)return i;throw std::runtime_error("memory type missing");}
    void allocate(const VkMemoryRequirements& mr,VkMemoryPropertyFlags req,VkDeviceMemory& out){auto a=vi<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);a.allocationSize=mr.size;a.memoryTypeIndex=mem_index(mr,req);ck(vkAllocateMemory(dev,&a,nullptr,&out),"allocate");}
    void buffer(Buffer& b,VkDeviceSize bytes,VkBufferUsageFlags usage){auto x=vi<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);x.size=bytes;x.usage=usage;x.sharingMode=VK_SHARING_MODE_EXCLUSIVE;ck(vkCreateBuffer(dev,&x,nullptr,&b.handle),"buffer");VkMemoryRequirements mr{};vkGetBufferMemoryRequirements(dev,b.handle,&mr);allocate(mr,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,b.mem);ck(vkBindBufferMemory(dev,b.handle,b.mem,0),"bind buffer");}
    void image(Image& i,VkFormat format,VkImageUsageFlags usage,VkImageAspectFlags aspect){auto x=vi<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);x.imageType=VK_IMAGE_TYPE_2D;x.format=format;x.extent={W,H,1};x.mipLevels=x.arrayLayers=1;x.samples=VK_SAMPLE_COUNT_1_BIT;x.tiling=VK_IMAGE_TILING_OPTIMAL;x.usage=usage;x.sharingMode=VK_SHARING_MODE_EXCLUSIVE;x.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;ck(vkCreateImage(dev,&x,nullptr,&i.handle),"image");VkMemoryRequirements mr{};vkGetImageMemoryRequirements(dev,i.handle,&mr);allocate(mr,0,i.mem);ck(vkBindImageMemory(dev,i.handle,i.mem,0),"bind image");auto v=vi<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);v.image=i.handle;v.viewType=VK_IMAGE_VIEW_TYPE_2D;v.format=format;v.subresourceRange={aspect,0,1,0,1};ck(vkCreateImageView(dev,&v,nullptr,&i.view),"view");}
    void init(unsigned scope){auto app=vi<VkApplicationInfo>(VK_STRUCTURE_TYPE_APPLICATION_INFO);app.pApplicationName="Cellseed first published POINTS probe";app.apiVersion=scope==1||scope==2||scope==3||scope==12||scope==14||scope==15?VK_API_VERSION_1_1:VK_API_VERSION_1_0;
        auto x=vi<VkInstanceCreateInfo>(VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO);x.pApplicationInfo=&app;ck(vkCreateInstance(&x,nullptr,&instance),"instance");std::uint32_t n=0;ck(vkEnumeratePhysicalDevices(instance,&n,nullptr),"devices");std::vector<VkPhysicalDevice> ds(n);ck(vkEnumeratePhysicalDevices(instance,&n,ds.data()),"devices list");
        for(auto d:ds){VkPhysicalDeviceProperties p{};vkGetPhysicalDeviceProperties(d,&p);VkPhysicalDeviceFeatures f{};vkGetPhysicalDeviceFeatures(d,&f);if(p.deviceType!=VK_PHYSICAL_DEVICE_TYPE_CPU||!f.largePoints||p.limits.pointSizeRange[0]>5||p.limits.pointSizeRange[1]<5)continue;std::uint32_t qn=0;vkGetPhysicalDeviceQueueFamilyProperties(d,&qn,nullptr);std::vector<VkQueueFamilyProperties> q(qn);vkGetPhysicalDeviceQueueFamilyProperties(d,&qn,q.data());for(unsigned i=0;i<qn;++i)if(q[i].queueFlags&VK_QUEUE_GRAPHICS_BIT){physical=d;props=p;family=i;break;}if(physical)break;}
        if(!physical)throw std::runtime_error("no suitable largePoints CPU Vulkan reference device");
        const bool lines=scope==1||scope==2||scope==3||scope==12||scope==14||scope==15;
        auto lf=vi<VkPhysicalDeviceLineRasterizationFeaturesEXT>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LINE_RASTERIZATION_FEATURES_EXT);
        const char* extension=VK_EXT_LINE_RASTERIZATION_EXTENSION_NAME;
        if(lines){
            std::uint32_t count=0;ck(vkEnumerateDeviceExtensionProperties(physical,nullptr,&count,nullptr),"extensions");
            std::vector<VkExtensionProperties> extensions(count);ck(vkEnumerateDeviceExtensionProperties(physical,nullptr,&count,extensions.data()),"extensions");
            bool available=false;for(auto& e:extensions)if(std::string_view(e.extensionName)==extension)available=true;
            if(!available)throw std::runtime_error("explicit rectangular line rasterization extension unavailable");
            auto f2=vi<VkPhysicalDeviceFeatures2>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2);f2.pNext=&lf;vkGetPhysicalDeviceFeatures2(physical,&f2);
            if(!lf.rectangularLines||((scope==3||scope==15)&&!lf.smoothLines)||((scope==1||scope==14||scope==15)&&!lf.stippledRectangularLines)||((scope==2||scope==14||scope==15)&&(!f2.features.wideLines||props.limits.lineWidthRange[1]<5)))
                throw std::runtime_error("required rectangular/wide/stipple line features missing");
            lf=vi<VkPhysicalDeviceLineRasterizationFeaturesEXT>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LINE_RASTERIZATION_FEATURES_EXT);
            lf.rectangularLines=VK_TRUE;lf.stippledRectangularLines=scope==1||scope==14||scope==15;lf.smoothLines=scope==3||scope==15;
        }
        VkImageFormatProperties usable{};ck(vkGetPhysicalDeviceImageFormatProperties(physical,cf,VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,0,&usable),"RGBA8 format");ck(vkGetPhysicalDeviceImageFormatProperties(physical,df,VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,0,&usable),"D24S8 format");vkGetPhysicalDeviceMemoryProperties(physical,&memories);float priority=1;auto q=vi<VkDeviceQueueCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO);q.queueFamilyIndex=family;q.queueCount=1;q.pQueuePriorities=&priority;VkPhysicalDeviceFeatures f{};f.largePoints=VK_TRUE;f.wideLines=scope==2||scope==14||scope==15;auto ci=vi<VkDeviceCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO);ci.queueCreateInfoCount=1;ci.pQueueCreateInfos=&q;ci.pEnabledFeatures=&f;if(lines){ci.pNext=&lf;ci.enabledExtensionCount=1;ci.ppEnabledExtensionNames=&extension;}ck(vkCreateDevice(physical,&ci,nullptr,&dev),"device");vkGetDeviceQueue(dev,family,0,&queue);
    }
    void mod(const char*path,VkShaderModule& out){const auto bytes=read(path,1<<20);if(bytes.size()<20||bytes.size()%4)throw std::runtime_error("bad SPIR-V size");std::vector<std::uint32_t> w(bytes.size()/4);std::memcpy(w.data(),bytes.data(),bytes.size());if(w[0]!=0x07230203)throw std::runtime_error("bad SPIR-V magic");auto m=vi<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);m.codeSize=bytes.size();m.pCode=w.data();ck(vkCreateShaderModule(dev,&m,nullptr,&out),"module");}
    void setup(const char*vert,const char*frag,const matrix_draw_ref::Draw& d,unsigned scope,bool preserve=false,bool reload=false,unsigned viewport_w=W,unsigned viewport_h=H){
        if(!viewport_w||!viewport_h||viewport_w>W||viewport_h>H)throw std::runtime_error("invalid reference viewport");
        if(reload&&(!color.handle||!depth.handle||!readback.handle||!preserve))throw std::runtime_error("invalid retained attachment state");
        if(!reload&&color.handle)throw std::runtime_error("unexpected existing attachment");
        load_previous=reload;
        buffer(vertices,d.vertices.size()*sizeof(Input),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);const auto ix=draw_indices(d,scope);if(!ix.empty())buffer(indices,ix.size()*sizeof(ix[0]),VK_BUFFER_USAGE_INDEX_BUFFER_BIT);if(!reload){buffer(readback,color_bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT);image(color,cf,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,VK_IMAGE_ASPECT_COLOR_BIT);image(depth,df,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT);}
        VkAttachmentDescription a{};a.format=cf;a.samples=VK_SAMPLE_COUNT_1_BIT;a.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;a.storeOp=VK_ATTACHMENT_STORE_OP_STORE;a.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;a.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;a.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        auto z=a;z.format=df;z.storeOp=preserve?VK_ATTACHMENT_STORE_OP_STORE:VK_ATTACHMENT_STORE_OP_DONT_CARE;z.finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        if(reload){a.loadOp=z.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;a.initialLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;z.initialLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;}std::array attachments{a,z};VkAttachmentReference cr{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},zr{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sub.colorAttachmentCount=1;sub.pColorAttachments=&cr;sub.pDepthStencilAttachment=&zr;
        std::array<VkSubpassDependency,2> dependencies={{{VK_SUBPASS_EXTERNAL,0,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,0,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,0},{0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,0}}};
        if(reload){
            dependencies[0].srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT;
            dependencies[0].srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT|VK_ACCESS_TRANSFER_READ_BIT;
            dependencies[0].dstAccessMask|=VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        }
        auto pi=vi<VkRenderPassCreateInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO);pi.attachmentCount=2;pi.pAttachments=attachments.data();pi.subpassCount=1;pi.pSubpasses=&sub;pi.dependencyCount=2;pi.pDependencies=dependencies.data();ck(vkCreateRenderPass(dev,&pi,nullptr,&pass),"pass");
        std::array views{color.view,depth.view};auto fi=vi<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);fi.renderPass=pass;fi.attachmentCount=2;fi.pAttachments=views.data();fi.width=W;fi.height=H;fi.layers=1;ck(vkCreateFramebuffer(dev,&fi,nullptr,&fb),"framebuffer");mod(vert,vs);mod(frag,fs);
        VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Push)};auto li=vi<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);li.pushConstantRangeCount=1;li.pPushConstantRanges=&range;ck(vkCreatePipelineLayout(dev,&li,nullptr,&layout),"layout");
        auto v=vi<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO);v.stage=VK_SHADER_STAGE_VERTEX_BIT;v.module=vs;v.pName="main";auto f=v;f.stage=VK_SHADER_STAGE_FRAGMENT_BIT;f.module=fs;const std::array stages{v,f};
        VkVertexInputBindingDescription binding{0,sizeof(Input),VK_VERTEX_INPUT_RATE_VERTEX};std::array<VkVertexInputAttributeDescription,2> attributes={{{0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0},{3,0,VK_FORMAT_R32G32B32A32_SFLOAT,16}}};auto vii=vi<VkPipelineVertexInputStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO);vii.vertexBindingDescriptionCount=1;vii.pVertexBindingDescriptions=&binding;vii.vertexAttributeDescriptionCount=2;vii.pVertexAttributeDescriptions=attributes.data();auto ia=vi<VkPipelineInputAssemblyStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO);switch(d.primitive){
        case 1:ia.topology=VK_PRIMITIVE_TOPOLOGY_POINT_LIST;break;
        case 2:case 3:ia.topology=VK_PRIMITIVE_TOPOLOGY_LINE_LIST;break;
        case 4:ia.topology=VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;break;
        case 5:case 8:case 9:ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;break;
        case 6:ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;break;
        case 7:ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;break;
        case 10: // guest back polygon mode; convex, unclipped six vertices
            if(scope==9||scope==13)ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;
            else if(scope==11)ia.topology=VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
            else if(scope==12)ia.topology=VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
            else throw std::runtime_error("unsupported polygon mode");
            break;
        default:throw std::runtime_error("unsupported probe topology");
        }VkViewport vp{0,0,float(viewport_w),float(viewport_h),0,1};VkRect2D sc{{0,0},{viewport_w,viewport_h}};auto vps=vi<VkPipelineViewportStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO);vps.viewportCount=1;vps.pViewports=&vp;vps.scissorCount=1;vps.pScissors=&sc;auto rs=vi<VkPipelineRasterizationStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO);rs.polygonMode=VK_POLYGON_MODE_FILL;rs.cullMode=VK_CULL_MODE_NONE;rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;rs.lineWidth=d.primitive==4?5.f:1.f;
        auto ls=vi<VkPipelineRasterizationLineStateCreateInfoEXT>(VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_LINE_STATE_CREATE_INFO_EXT);
        if(d.primitive==2||d.primitive==3||d.primitive==4||scope==12){ls.lineRasterizationMode=scope==3?VK_LINE_RASTERIZATION_MODE_RECTANGULAR_SMOOTH_EXT:VK_LINE_RASTERIZATION_MODE_RECTANGULAR_EXT;ls.stippledLineEnable=d.primitive==2;ls.lineStippleFactor=3;ls.lineStipplePattern=0x1234;rs.pNext=&ls;}
        auto ms=vi<VkPipelineMultisampleStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO);ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;auto ds=vi<VkPipelineDepthStencilStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO);ds.depthTestEnable=VK_TRUE;ds.depthWriteEnable=VK_TRUE;ds.depthCompareOp=VK_COMPARE_OP_LESS;VkPipelineColorBlendAttachmentState ba{};ba.colorWriteMask=15;auto blend=vi<VkPipelineColorBlendStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO);blend.attachmentCount=1;blend.pAttachments=&ba;
        auto g=vi<VkGraphicsPipelineCreateInfo>(VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO);g.stageCount=2;g.pStages=stages.data();g.pVertexInputState=&vii;g.pInputAssemblyState=&ia;g.pViewportState=&vps;g.pRasterizationState=&rs;g.pMultisampleState=&ms;g.pDepthStencilState=&ds;g.pColorBlendState=&blend;g.layout=layout;g.renderPass=pass;ck(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&g,nullptr,&pipeline),"point pipeline");
    }
    Bytes draw(const matrix_draw_ref::Draw& d,unsigned scope,float point_size=5.f){std::vector<Input> data(d.vertices.size());for(unsigned i=0;i<data.size();++i)data[i]={d.vertices[i].position_input.bits,d.vertices[i].color_input.bits};void* ptr=nullptr;ck(vkMapMemory(dev,vertices.mem,0,data.size()*sizeof(Input),0,&ptr),"map vertices");std::memcpy(ptr,data.data(),data.size()*sizeof(Input));vkUnmapMemory(dev,vertices.mem);const auto ix=draw_indices(d,scope);if(!ix.empty()){ck(vkMapMemory(dev,indices.mem,0,ix.size()*sizeof(ix[0]),0,&ptr),"map indices");std::memcpy(ptr,ix.data(),ix.size()*sizeof(ix[0]));vkUnmapMemory(dev,indices.mem);}const Push push{d.matrix.words,d.primitive==1?point_size:1.f};
        auto p=vi<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);p.queueFamilyIndex=family;ck(vkCreateCommandPool(dev,&p,nullptr,&pool),"pool");auto a=vi<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);a.commandPool=pool;a.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;a.commandBufferCount=1;VkCommandBuffer cmd{};ck(vkAllocateCommandBuffers(dev,&a,&cmd),"command");auto b=vi<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);ck(vkBeginCommandBuffer(cmd,&b),"begin");
        std::array<VkClearValue,2> clear{};for(float& c:clear[0].color.float32)c=64.f/255.f;
        // Clear-depth and depth-write are explicitly chosen reference reset
        // values; guest did not set those registers in this FIFO capture.
        clear[1].depthStencil={1,0};auto pb=vi<VkRenderPassBeginInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO);pb.renderPass=pass;pb.framebuffer=fb;pb.renderArea={{0,0},{W,H}};pb.clearValueCount=load_previous?0:2;pb.pClearValues=load_previous?nullptr:clear.data();vkCmdBeginRenderPass(cmd,&pb,VK_SUBPASS_CONTENTS_INLINE);vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);const VkDeviceSize offset=0;vkCmdBindVertexBuffers(cmd,0,1,&vertices.handle,&offset);vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);if(ix.empty())vkCmdDraw(cmd,static_cast<std::uint32_t>(d.vertices.size()),1,0,0);else{vkCmdBindIndexBuffer(cmd,indices.handle,0,VK_INDEX_TYPE_UINT16);vkCmdDrawIndexed(cmd,static_cast<std::uint32_t>(ix.size()),1,0,0,0);}vkCmdEndRenderPass(cmd);VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={W,H,1};vkCmdCopyImageToBuffer(cmd,color.handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,readback.handle,1,&copy);auto barrier=vi<VkBufferMemoryBarrier>(VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER);barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;barrier.buffer=readback.handle;barrier.size=VK_WHOLE_SIZE;vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&barrier,0,nullptr);ck(vkEndCommandBuffer(cmd),"end");auto fe=vi<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);ck(vkCreateFence(dev,&fe,nullptr,&fence),"fence");auto sub=vi<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);sub.commandBufferCount=1;sub.pCommandBuffers=&cmd;ck(vkQueueSubmit(queue,1,&sub,fence),"submit");ck(vkWaitForFences(dev,1,&fence,VK_TRUE,10000000000ull),"wait");ck(vkMapMemory(dev,readback.mem,0,color_bytes,0,&ptr),"map readback");Bytes out(static_cast<std::size_t>(color_bytes));std::memcpy(out.data(),ptr,out.size());vkUnmapMemory(dev,readback.mem);return out;
    }
};
}
int main(int argc,char**argv){try{
    unsigned scope=0;
    if(argc>2&&std::string_view(argv[1])=="scope"){if(std::string_view(argv[2])=="1")scope=1;else if(std::string_view(argv[2])=="2")scope=2;else if(std::string_view(argv[2])=="3")scope=3;else if(std::string_view(argv[2])=="4")scope=4;else if(std::string_view(argv[2])=="5")scope=5;else if(std::string_view(argv[2])=="6")scope=6;else if(std::string_view(argv[2])=="7")scope=7;else if(std::string_view(argv[2])=="8")scope=8;else if(std::string_view(argv[2])=="9")scope=9;else if(std::string_view(argv[2])=="11")scope=11;else if(std::string_view(argv[2])=="12")scope=12;else if(std::string_view(argv[2])=="13")scope=13;else throw std::invalid_argument("unsupported scope index");argc-=2;argv+=2;}
    const std::string_view mode=argc>1?argv[1]:"";if(((mode=="vertex"||mode=="stipple")&&argc!=5)||(mode=="render"&&argc!=8)||((mode=="replay"||mode=="replay13")&&argc!=10)||(mode!="vertex"&&mode!="render"&&mode!="stipple"&&mode!="replay"&&mode!="replay13"))throw std::invalid_argument("usage: vertex FIFO FP VERT / render FIFO FP VERT vertex.spv fragment.spv output.rgba");
    const auto fifo=read(argv[2],65536),fp=read(argv[3],4096),v=read(argv[4],1<<20);std::array<matrix_draw_ref::Window,2> windows={{{0xa8c000,fp},{0xa8c400,v}}};
    auto capture=matrix_draw_ref::inspect(fifo,windows);if(!capture.pending_flip||*capture.pending_flip!=0||capture.draws.size()<=scope)throw std::runtime_error("expected published capture with pending flip0");if(mode=="replay"||mode=="replay13"){
        if(scope!=0||capture.draws.size()!=14)throw std::runtime_error("expected fourteen captured scopes");
        const bool smooth=mode=="replay13";
        std::vector<unsigned> supported={0,1,2,4,5,6,7,8,9,11,12,13};
        if(smooth)supported.insert(supported.begin()+3,3);
        for(auto i:supported)validate_state(capture.draws[i],i);
        Context ctx;ctx.init(smooth?15:14);if(ctx.props.limits.subPixelPrecisionBits<8)throw std::runtime_error("replay requires eight subpixel bits");
        Bytes pixels;
        for(auto i:supported){
            const auto& d=capture.draws[i];ctx.setup(argv[5],i==13?argv[7]:argv[6],d,i,true,i!=0);
            pixels=ctx.draw(d,i);ctx.release_draw();
            std::cerr<<"ordered scope="<<i<<" "<<(i==0?"CLEAR_ONCE":"LOAD_COLOR_DEPTH")<<" completed\n";
        }
        // Verify retained depth, not just RGB: test-only fragment mutation
        // of the first real scope should be entirely blocked by depth LESS.
        // This witness is not part of the ordered actual-input result.
        const auto& first=capture.draws[0];
        ctx.setup(argv[5],argv[8],first,0,true,true);
        const auto witness=ctx.draw(first,0);ctx.release_draw();
        if(witness!=pixels)throw std::runtime_error("retained depth witness unexpectedly changed color");
        // Positive control in a separate freshly cleared attachment.
        Context control;control.init(0);control.setup(argv[5],argv[8],first,0);
        const auto mutated=control.draw(first,0);
        unsigned changed=0;for(std::size_t n=0;n<mutated.size();n+=4)
            if(mutated[n]!=64||mutated[n+1]!=64||mutated[n+2]!=64||mutated[n+3]!=64)++changed;
        if(changed!=100)throw std::runtime_error("depth witness positive control did not draw");
        if(smooth){
            // Separate smooth-line depth/alpha witness, after the authentic
            // result has been captured. Original guest alpha was zero;
            // alpha=1 control exposes fractional smooth coverage.
            const auto& loop=capture.draws[3];
            ctx.setup(argv[5],argv[8],loop,3,true,true);
            const auto loop_witness=ctx.draw(loop,3);ctx.release_draw();
            if(loop_witness!=pixels)throw std::runtime_error("retained smooth-loop depth witness unexpectedly changed color");
            Context loop_control;loop_control.init(3);loop_control.setup(argv[5],argv[8],loop,3);
            const auto opaque=loop_control.draw(loop,3);
            unsigned colored=0,partial=0;
            for(std::size_t n=0;n<opaque.size();n+=4){
                if(opaque[n]==64&&opaque[n+1]==64&&opaque[n+2]==64&&opaque[n+3]==64)continue;
                if(opaque[n]!=255||opaque[n+1]!=0||opaque[n+2]!=255)throw std::runtime_error("smooth witness positive control RGB mismatch");
                ++colored;if(opaque[n+3]>0&&opaque[n+3]<255)++partial;
            }
            if(colored!=1174||partial!=1171)throw std::runtime_error("smooth witness positive control coverage mismatch");
            std::cerr<<"smooth-loop retained depth witness blocked; fresh opaque-alpha positive control colored "<<colored<<" fractional "<<partial<<" pixels\n";
        }
        std::ofstream out(argv[9],std::ios::binary);if(!out.write(reinterpret_cast<const char*>(pixels.data()),pixels.size()))throw std::runtime_error("cannot write replay output");
        std::cerr<<"ordered host-only replay "<<supported.size()<<"/14, skipped smooth scopes "<<(smooth?"10":"3,10")<<"; depth witness blocked, positive control colored "<<changed<<" pixels; no guest GET/flip\n";
        return 0;
    }
    const auto& d=capture.draws[scope];validate_state(d,scope);
    if(mode=="vertex"){std::cout<<shader(d);return 0;}
    if(mode=="stipple"){
        if(scope!=13)throw std::runtime_error("stipple output only for captured stippled polygon");
        std::map<unsigned,std::uint32_t> state;for(auto w:d.deferred_state)state[w.method]=w.value;
        for(unsigned row=0;row<32;++row)std::cout<<state.at(0x1480+4*row)<<'\n';
        return 0;
    }
    Context ctx;ctx.init(scope);if(scope!=0&&ctx.props.limits.subPixelPrecisionBits<8)throw std::runtime_error("triangle oracle requires at least 8 subpixel bits");ctx.setup(argv[5],argv[6],d,scope);auto pixels=ctx.draw(d,scope);std::ofstream out(argv[7],std::ios::binary);if(!out.write(reinterpret_cast<const char*>(pixels.data()),pixels.size()))throw std::runtime_error("cannot write offscreen probe output");std::cerr<<"Vulkan device "<<ctx.props.deviceName<<", subpixelBits="<<ctx.props.limits.subPixelPrecisionBits<<", "<<d.vertices.size()<<" actual source vertices, one primitive "<<d.primitive<<" draw 1280x720; diagnostic clear-depth/reset assumptions; no guest GET/flip\n";
    return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
