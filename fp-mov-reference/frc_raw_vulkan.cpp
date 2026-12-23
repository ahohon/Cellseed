#include <vulkan/vulkan.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
namespace {
constexpr unsigned n=1026;
constexpr VkDeviceSize bytes=VkDeviceSize(n)*4*sizeof(std::uint32_t);
template<class T>T init(VkStructureType type){T t{};t.sType=type;return t;}
void ck(VkResult r,const char* op){if(r!=VK_SUCCESS)throw std::runtime_error(std::string(op)+": "+std::to_string(r));}
struct Gpu{
    VkInstance instance{};VkPhysicalDevice physical{};VkDevice device{};VkQueue queue{};unsigned family{};
    VkBuffer result{},input{};VkDeviceMemory memory{},input_memory{};VkDescriptorSetLayout desc{};VkDescriptorPool pool{};
    VkPipelineLayout layout{};VkShaderModule module{};VkPipeline pipeline{};VkCommandPool cmdpool{};VkFence fence{};
    std::string name;
    ~Gpu(){
        if(device){
            (void)vkDeviceWaitIdle(device);
            if(fence)vkDestroyFence(device,fence,nullptr);
            if(cmdpool)vkDestroyCommandPool(device,cmdpool,nullptr);
            if(pipeline)vkDestroyPipeline(device,pipeline,nullptr);
            if(module)vkDestroyShaderModule(device,module,nullptr);
            if(layout)vkDestroyPipelineLayout(device,layout,nullptr);
            if(pool)vkDestroyDescriptorPool(device,pool,nullptr);
            if(desc)vkDestroyDescriptorSetLayout(device,desc,nullptr);
            if(result)vkDestroyBuffer(device,result,nullptr);
            if(input)vkDestroyBuffer(device,input,nullptr);
            if(memory)vkFreeMemory(device,memory,nullptr);
            if(input_memory)vkFreeMemory(device,input_memory,nullptr);
            vkDestroyDevice(device,nullptr);
        }
        if(instance)vkDestroyInstance(instance,nullptr);
    }
    void select(){
        auto app=init<VkApplicationInfo>(VK_STRUCTURE_TYPE_APPLICATION_INFO);app.apiVersion=VK_API_VERSION_1_0;
        auto ci=init<VkInstanceCreateInfo>(VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO);ci.pApplicationInfo=&app;ck(vkCreateInstance(&ci,nullptr,&instance),"instance");
        std::uint32_t count=0;ck(vkEnumeratePhysicalDevices(instance,&count,nullptr),"devices");
        std::vector<VkPhysicalDevice> list(count);if(count)ck(vkEnumeratePhysicalDevices(instance,&count,list.data()),"devices");
        for(auto p:list){
            VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(p,&props);
            if(props.deviceType!=VK_PHYSICAL_DEVICE_TYPE_CPU)continue;
            std::uint32_t qn=0;vkGetPhysicalDeviceQueueFamilyProperties(p,&qn,nullptr);std::vector<VkQueueFamilyProperties> q(qn);vkGetPhysicalDeviceQueueFamilyProperties(p,&qn,q.data());
            for(unsigned k=0;k<qn;++k)if(q[k].queueCount&&(q[k].queueFlags&VK_QUEUE_COMPUTE_BIT)){physical=p;family=k;name=props.deviceName;break;}
            if(physical)break;
        }
        if(!physical)throw std::runtime_error("CPU Vulkan compute unavailable");
        float priority=1;auto q=init<VkDeviceQueueCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO);q.queueFamilyIndex=family;q.queueCount=1;q.pQueuePriorities=&priority;
        auto dc=init<VkDeviceCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO);dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&q;ck(vkCreateDevice(physical,&dc,nullptr,&device),"device");
        vkGetDeviceQueue(device,family,0,&queue);
    }
    void storage(VkDeviceSize size,VkBuffer& buffer,VkDeviceMemory& mem){
        auto bi=init<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);bi.size=size;bi.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;ck(vkCreateBuffer(device,&bi,nullptr,&buffer),"storage");
        VkMemoryRequirements req{};vkGetBufferMemoryRequirements(device,buffer,&req);
        VkPhysicalDeviceMemoryProperties memories{};vkGetPhysicalDeviceMemoryProperties(physical,&memories);unsigned idx=memories.memoryTypeCount;
        const auto flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for(unsigned i=0;i<memories.memoryTypeCount;++i)if((req.memoryTypeBits&(1u<<i))&&(memories.memoryTypes[i].propertyFlags&flags)==flags){idx=i;break;}
        if(idx==memories.memoryTypeCount)throw std::runtime_error("host coherent memory unavailable");
        auto a=init<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);a.allocationSize=req.size;a.memoryTypeIndex=idx;ck(vkAllocateMemory(device,&a,nullptr,&mem),"allocate");
        ck(vkBindBufferMemory(device,buffer,mem,0),"bind storage");
    }
    VkDescriptorSet setup(const char* shader,const std::vector<std::uint32_t>& operands){
        if(!operands.empty()&&operands.size()!=n*16)throw std::invalid_argument("exact four-register input bank per invocation required");
        storage(bytes,result,memory);
        void* ptr=nullptr;ck(vkMapMemory(device,memory,0,bytes,0,&ptr),"map initial");std::memset(ptr,0xcd,bytes);vkUnmapMemory(device,memory);
        const auto input_bytes=VkDeviceSize(operands.size()*4);
        if(input_bytes){
            storage(input_bytes,input,input_memory);
            ck(vkMapMemory(device,input_memory,0,input_bytes,0,&ptr),"map operands");
            std::memcpy(ptr,operands.data(),input_bytes);vkUnmapMemory(device,input_memory);
        }
        const unsigned count=input_bytes?2:1;
        const std::array<VkDescriptorSetLayoutBinding,2> bindings{{
            {0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
            {1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}}};
        auto di=init<VkDescriptorSetLayoutCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);di.bindingCount=count;di.pBindings=bindings.data();ck(vkCreateDescriptorSetLayout(device,&di,nullptr,&desc),"descriptor layout");
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,count};auto pi=init<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);pi.poolSizeCount=1;pi.pPoolSizes=&size;pi.maxSets=1;
        ck(vkCreateDescriptorPool(device,&pi,nullptr,&pool),"pool");auto ai=init<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&desc;
        VkDescriptorSet set{};ck(vkAllocateDescriptorSets(device,&ai,&set),"set");
        const std::array<VkDescriptorBufferInfo,2> bufs{{{result,0,bytes},{input,0,input_bytes}}};
        std::array<VkWriteDescriptorSet,2> writes{};
        for(unsigned i=0;i<count;++i){auto& d=writes[i];d.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;d.dstSet=set;d.dstBinding=i;d.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;d.descriptorCount=1;d.pBufferInfo=&bufs[i];}
        vkUpdateDescriptorSets(device,count,writes.data(),0,nullptr);
        auto li=init<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);li.setLayoutCount=1;li.pSetLayouts=&desc;ck(vkCreatePipelineLayout(device,&li,nullptr,&layout),"layout");
        std::ifstream f(shader,std::ios::binary|std::ios::ate);const auto length=f.tellg();if(!f||length<20||length>(1<<20)||length%4)throw std::runtime_error("invalid SPIR-V size");
        std::vector<std::uint32_t> words(static_cast<std::size_t>(length)/4);f.seekg(0);if(!f.read(reinterpret_cast<char*>(words.data()),length)||words[0]!=0x07230203)throw std::runtime_error("invalid SPIR-V");
        auto mi=init<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);mi.codeSize=words.size()*4;mi.pCode=words.data();ck(vkCreateShaderModule(device,&mi,nullptr,&module),"module");
        auto cp=init<VkComputePipelineCreateInfo>(VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO);cp.stage=init<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO);cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=module;cp.stage.pName="main";cp.layout=layout;ck(vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&cp,nullptr,&pipeline),"pipeline");
        return set;
    }
    std::vector<std::uint32_t> execute(VkDescriptorSet set){
        auto pi=init<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);pi.queueFamilyIndex=family;ck(vkCreateCommandPool(device,&pi,nullptr,&cmdpool),"command pool");
        auto ai=init<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);ai.commandPool=cmdpool;ai.commandBufferCount=1;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;VkCommandBuffer cmd{};ck(vkAllocateCommandBuffers(device,&ai,&cmd),"command");
        auto b=init<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);ck(vkBeginCommandBuffer(cmd,&b),"begin");
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);vkCmdDispatch(cmd,(n+63)/64,1,1);
        auto bar=init<VkBufferMemoryBarrier>(VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER);bar.buffer=result;bar.size=VK_WHOLE_SIZE;bar.srcQueueFamilyIndex=bar.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;bar.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;bar.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&bar,0,nullptr);ck(vkEndCommandBuffer(cmd),"end");
        auto fi=init<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);ck(vkCreateFence(device,&fi,nullptr,&fence),"fence");auto si=init<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);si.commandBufferCount=1;si.pCommandBuffers=&cmd;ck(vkQueueSubmit(queue,1,&si,fence),"submit");ck(vkWaitForFences(device,1,&fence,VK_TRUE,10000000000ull),"wait");
        std::vector<std::uint32_t> words(n*4);void* ptr=nullptr;ck(vkMapMemory(device,memory,0,bytes,0,&ptr),"map readback");std::memcpy(words.data(),ptr,bytes);vkUnmapMemory(device,memory);return words;
    }
};
}
int main(int argc,char** argv){
    try{
        if(argc!=3&&argc!=4)throw std::invalid_argument("usage: frc-raw-vulkan compute.spv output.be32 [operands.be32]");
        std::vector<std::uint32_t> operands;
        if(argc==4){
            std::ifstream f(argv[3],std::ios::binary|std::ios::ate);
            if(!f||f.tellg()!=static_cast<std::streamoff>(n*16*4))throw std::invalid_argument("invalid exact operand input size");
            f.seekg(0);operands.resize(n*16);
            for(auto& v:operands){std::array<unsigned char,4> b{};if(!f.read(reinterpret_cast<char*>(b.data()),4))throw std::runtime_error("short operand read");
                v=(std::uint32_t(b[0])<<24)|(std::uint32_t(b[1])<<16)|(std::uint32_t(b[2])<<8)|b[3];}
        }
        Gpu gpu;gpu.select();auto data=gpu.execute(gpu.setup(argv[1],operands));std::ofstream f(argv[2],std::ios::binary);
        for(auto v:data){const std::array<char,4> b{char(v>>24),char(v>>16),char(v>>8),char(v)};if(!f.write(b.data(),4))throw std::runtime_error("write raw words");}
        std::cout<<"Vulkan CPU device: "<<gpu.name<<"\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
