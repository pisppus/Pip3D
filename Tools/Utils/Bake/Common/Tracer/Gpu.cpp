#include "Common/Tracer/Gpu.hpp"
#include <cstring>
#include <stdexcept>

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#define GLOBAL_FUNCTIONS(F) F(vkCreateInstance)
#define INSTANCE_FUNCTIONS(F)                   \
    F(vkEnumeratePhysicalDevices)               \
    F(vkGetPhysicalDeviceProperties)            \
    F(vkGetPhysicalDeviceQueueFamilyProperties) \
    F(vkGetPhysicalDeviceMemoryProperties)      \
    F(vkCreateDevice)                           \
    F(vkGetDeviceProcAddr)                      \
    F(vkDestroyInstance)
#define DEVICE_FUNCTIONS(F)          \
    F(vkGetDeviceQueue)              \
    F(vkCreateBuffer)                \
    F(vkGetBufferMemoryRequirements) \
    F(vkAllocateMemory)              \
    F(vkBindBufferMemory)            \
    F(vkMapMemory)                   \
    F(vkCreateShaderModule)          \
    F(vkCreateDescriptorSetLayout)   \
    F(vkCreatePipelineLayout)        \
    F(vkCreateComputePipelines)      \
    F(vkCreateDescriptorPool)        \
    F(vkAllocateDescriptorSets)      \
    F(vkUpdateDescriptorSets)        \
    F(vkCreateCommandPool)           \
    F(vkAllocateCommandBuffers)      \
    F(vkBeginCommandBuffer)          \
    F(vkEndCommandBuffer)            \
    F(vkResetCommandBuffer)          \
    F(vkCmdBindPipeline)             \
    F(vkCmdBindDescriptorSets)       \
    F(vkCmdPushConstants)            \
    F(vkCmdDispatch)                 \
    F(vkCmdCopyBuffer)               \
    F(vkCmdFillBuffer)               \
    F(vkCmdPipelineBarrier)          \
    F(vkCreateFence)                 \
    F(vkResetFences)                 \
    F(vkWaitForFences)               \
    F(vkQueueSubmit)                 \
    F(vkDestroyBuffer)               \
    F(vkFreeMemory)                  \
    F(vkDestroyPipeline)             \
    F(vkDestroyPipelineLayout)       \
    F(vkDestroyDescriptorPool)       \
    F(vkDestroyDescriptorSetLayout)  \
    F(vkDestroyShaderModule)         \
    F(vkDestroyFence)                \
    F(vkDestroyCommandPool)          \
    F(vkDestroyDevice)

#define DECLARE(n) static PFN_##n n;
GLOBAL_FUNCTIONS(DECLARE)
INSTANCE_FUNCTIONS(DECLARE)
DEVICE_FUNCTIONS(DECLARE)
#undef DECLARE

namespace pip3D
{
    namespace Bake
    {
        namespace Gpu
        {
            namespace
            {
                constexpr uint64_t kStage = 64u << 20;

                struct Buffer
                {
                    VkBuffer handle = VK_NULL_HANDLE;
                    VkDeviceMemory memory = VK_NULL_HANDLE;
                    uint64_t size = 0;
                };

                [[noreturn]] void die(const char *what) { throw std::runtime_error(what); }

                void check(VkResult r, const char *what)
                {
                    if (r != VK_SUCCESS)
                        die(what);
                }

                void *library()
                {
#ifdef _WIN32
                    HMODULE h = LoadLibraryA("vulkan-1.dll");
                    return h ? reinterpret_cast<void *>(GetProcAddress(h, "vkGetInstanceProcAddr")) : nullptr;
#else
                    for (const char *name : {"libvulkan.so.1", "libvulkan.so", "libvulkan.dylib", "libMoltenVK.dylib"})
                        if (void *h = dlopen(name, RTLD_NOW | RTLD_LOCAL))
                            return dlsym(h, "vkGetInstanceProcAddr");
                    return nullptr;
#endif
                }
            }

            struct Device::Impl
            {
                VkInstance instance = VK_NULL_HANDLE;
                VkDevice device = VK_NULL_HANDLE;
                VkCommandPool commandPool = VK_NULL_HANDLE;
                VkQueue queue = VK_NULL_HANDLE;
                VkPhysicalDeviceMemoryProperties memory{};
                VkCommandBuffer command = VK_NULL_HANDLE;
                VkFence fence = VK_NULL_HANDLE;
                Buffer stage;
                void *mapped = nullptr;
                std::vector<Buffer> storage;
                VkPipeline pipeline = VK_NULL_HANDLE;
                VkPipelineLayout layout = VK_NULL_HANDLE;
                VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
                VkDescriptorPool pool = VK_NULL_HANDLE;
                VkDescriptorSet set = VK_NULL_HANDLE;
                VkShaderModule module = VK_NULL_HANDLE;
                uint32_t pushSize = 0;
                std::string name;

                uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags want) const
                {
                    for (uint32_t i = 0; i < memory.memoryTypeCount; ++i)
                        if ((bits >> i & 1u) && (memory.memoryTypes[i].propertyFlags & want) == want)
                            return i;
                    die("no suitable GPU memory");
                }

                Buffer make(uint64_t size, VkBufferUsageFlags usage, VkMemoryPropertyFlags want) const
                {
                    Buffer b;
                    b.size = ((size ? size : 16u) + 15u) & ~15ull;
                    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
                    info.size = b.size;
                    info.usage = usage;
                    check(vkCreateBuffer(device, &info, nullptr, &b.handle), "cannot create a GPU buffer");
                    VkMemoryRequirements need;
                    vkGetBufferMemoryRequirements(device, b.handle, &need);
                    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                    alloc.allocationSize = need.size;
                    alloc.memoryTypeIndex = memoryType(need.memoryTypeBits, want);
                    check(vkAllocateMemory(device, &alloc, nullptr, &b.memory), "out of GPU memory");
                    check(vkBindBufferMemory(device, b.handle, b.memory, 0), "cannot bind a GPU buffer");
                    return b;
                }

                void destroy(Buffer &b) const
                {
                    if (b.handle)
                        vkDestroyBuffer(device, b.handle, nullptr);
                    if (b.memory)
                        vkFreeMemory(device, b.memory, nullptr);
                    b = Buffer();
                }

                void begin() const
                {
                    vkResetCommandBuffer(command, 0);
                    VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
                    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
                    check(vkBeginCommandBuffer(command, &info), "cannot record GPU commands");
                }

                void submit() const
                {
                    check(vkEndCommandBuffer(command), "cannot record GPU commands");
                    VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
                    info.commandBufferCount = 1;
                    info.pCommandBuffers = &command;
                    check(vkQueueSubmit(queue, 1, &info, fence), "the GPU refused the work");
                    check(vkWaitForFences(device, 1, &fence, VK_TRUE, ~0ull), "the GPU stopped answering");
                    vkResetFences(device, 1, &fence);
                }
            };

            Device::Device() : impl_(new Impl)
            {
                const auto loader = reinterpret_cast<PFN_vkGetInstanceProcAddr>(library());
                if (!loader)
                    die("the Vulkan loader is not installed");
#define LOAD(n) n = reinterpret_cast<PFN_##n>(loader(VK_NULL_HANDLE, #n));
                GLOBAL_FUNCTIONS(LOAD)
#undef LOAD
                VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
                app.apiVersion = VK_API_VERSION_1_1;
                VkInstanceCreateInfo instanceInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
                instanceInfo.pApplicationInfo = &app;
                check(vkCreateInstance(&instanceInfo, nullptr, &impl_->instance), "cannot start Vulkan");
#define LOAD(n) n = reinterpret_cast<PFN_##n>(loader(impl_->instance, #n));
                INSTANCE_FUNCTIONS(LOAD)
#undef LOAD

                uint32_t count = 0;
                vkEnumeratePhysicalDevices(impl_->instance, &count, nullptr);
                std::vector<VkPhysicalDevice> devices(count);
                vkEnumeratePhysicalDevices(impl_->instance, &count, devices.data());
                VkPhysicalDevice chosen = VK_NULL_HANDLE;
                uint32_t family = 0;
                int best = -1;
                VkPhysicalDeviceProperties properties{};
                for (VkPhysicalDevice d : devices)
                {
                    VkPhysicalDeviceProperties p;
                    vkGetPhysicalDeviceProperties(d, &p);
                    const int score = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2
                                                                                                                                                        : 1;
                    uint32_t families = 0;
                    vkGetPhysicalDeviceQueueFamilyProperties(d, &families, nullptr);
                    std::vector<VkQueueFamilyProperties> q(families);
                    vkGetPhysicalDeviceQueueFamilyProperties(d, &families, q.data());
                    for (uint32_t i = 0; i < families; ++i)
                        if ((q[i].queueFlags & VK_QUEUE_COMPUTE_BIT) && score > best)
                        {
                            best = score;
                            chosen = d;
                            family = i;
                            properties = p;
                        }
                }
                if (!chosen)
                    die("no GPU with compute");
                vkGetPhysicalDeviceMemoryProperties(chosen, &impl_->memory);
                impl_->name = properties.deviceName;

                const float priority = 1.0f;
                VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
                queueInfo.queueFamilyIndex = family;
                queueInfo.queueCount = 1;
                queueInfo.pQueuePriorities = &priority;
                VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
                deviceInfo.queueCreateInfoCount = 1;
                deviceInfo.pQueueCreateInfos = &queueInfo;
                check(vkCreateDevice(chosen, &deviceInfo, nullptr, &impl_->device), "cannot open the GPU");
#define LOAD(n) n = reinterpret_cast<PFN_##n>(vkGetDeviceProcAddr(impl_->device, #n));
                DEVICE_FUNCTIONS(LOAD)
#undef LOAD
                vkGetDeviceQueue(impl_->device, family, 0, &impl_->queue);

                const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
                impl_->stage = impl_->make(kStage, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, host);
                check(vkMapMemory(impl_->device, impl_->stage.memory, 0, VK_WHOLE_SIZE, 0, &impl_->mapped), "cannot map GPU memory");
                VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
                poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
                poolInfo.queueFamilyIndex = family;
                check(vkCreateCommandPool(impl_->device, &poolInfo, nullptr, &impl_->commandPool), "cannot create a command pool");
                VkCommandBufferAllocateInfo commandInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
                commandInfo.commandPool = impl_->commandPool;
                commandInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
                commandInfo.commandBufferCount = 1;
                check(vkAllocateCommandBuffers(impl_->device, &commandInfo, &impl_->command), "cannot create a command buffer");
                VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
                check(vkCreateFence(impl_->device, &fenceInfo, nullptr, &impl_->fence), "cannot create a fence");
            }

            Device::~Device()
            {
                unload();
                Impl &m = *impl_;
                m.destroy(m.stage);
                if (m.fence)
                    vkDestroyFence(m.device, m.fence, nullptr);
                if (m.commandPool)
                    vkDestroyCommandPool(m.device, m.commandPool, nullptr);
                if (m.device)
                    vkDestroyDevice(m.device, nullptr);
                if (m.instance)
                    vkDestroyInstance(m.instance, nullptr);
            }

            const std::string &Device::name() const { return impl_->name; }

            void Device::write(uint32_t buffer, const void *from, size_t size)
            {
                Impl &m = *impl_;
                for (uint64_t at = 0; at < size; at += kStage)
                {
                    const uint64_t n = size - at < kStage ? size - at : kStage;
                    std::memcpy(m.mapped, static_cast<const uint8_t *>(from) + at, n);
                    m.begin();
                    const VkBufferCopy copy{0, at, n};
                    vkCmdCopyBuffer(m.command, m.stage.handle, m.storage[buffer].handle, 1, &copy);
                    m.submit();
                }
            }

            void Device::clear(uint32_t buffer)
            {
                impl_->begin();
                vkCmdFillBuffer(impl_->command, impl_->storage[buffer].handle, 0, VK_WHOLE_SIZE, 0);
                impl_->submit();
            }

            void Device::read(uint32_t buffer, void *to, size_t size)
            {
                Impl &m = *impl_;
                for (uint64_t at = 0; at < size; at += kStage)
                {
                    const uint64_t n = size - at < kStage ? size - at : kStage;
                    m.begin();
                    const VkBufferCopy copy{at, 0, n};
                    vkCmdCopyBuffer(m.command, m.storage[buffer].handle, m.stage.handle, 1, &copy);
                    m.submit();
                    std::memcpy(static_cast<uint8_t *>(to) + at, m.mapped, n);
                }
            }

            void Device::unload()
            {
                Impl &m = *impl_;
                if (m.pipeline)
                    vkDestroyPipeline(m.device, m.pipeline, nullptr);
                if (m.layout)
                    vkDestroyPipelineLayout(m.device, m.layout, nullptr);
                if (m.pool)
                    vkDestroyDescriptorPool(m.device, m.pool, nullptr);
                if (m.setLayout)
                    vkDestroyDescriptorSetLayout(m.device, m.setLayout, nullptr);
                if (m.module)
                    vkDestroyShaderModule(m.device, m.module, nullptr);
                m.pipeline = VK_NULL_HANDLE;
                m.layout = VK_NULL_HANDLE;
                m.pool = VK_NULL_HANDLE;
                m.setLayout = VK_NULL_HANDLE;
                m.module = VK_NULL_HANDLE;
                for (Buffer &b : m.storage)
                    m.destroy(b);
                m.storage.clear();
            }

            void Device::load(const uint32_t *code, size_t codeBytes, uint32_t pushBytes, const std::vector<Data> &data)
            {
                unload();
                Impl &m = *impl_;
                m.pushSize = pushBytes;
                const uint32_t buffers = static_cast<uint32_t>(data.size());
                m.storage.resize(buffers);
                for (uint32_t i = 0; i < buffers; ++i)
                {
                    m.storage[i] = m.make(data[i].size, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
                    clear(i);
                    if (data[i].bytes)
                        write(i, data[i].bytes, data[i].size);
                }

                VkShaderModuleCreateInfo moduleInfo{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
                moduleInfo.codeSize = codeBytes;
                moduleInfo.pCode = code;
                check(vkCreateShaderModule(m.device, &moduleInfo, nullptr, &m.module), "the shader is not accepted");

                std::vector<VkDescriptorSetLayoutBinding> bindings(buffers);
                for (uint32_t i = 0; i < buffers; ++i)
                    bindings[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
                VkDescriptorSetLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
                layoutInfo.bindingCount = buffers;
                layoutInfo.pBindings = bindings.data();
                check(vkCreateDescriptorSetLayout(m.device, &layoutInfo, nullptr, &m.setLayout), "cannot describe the buffers");
                const VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, pushBytes};
                VkPipelineLayoutCreateInfo pipelineLayoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
                pipelineLayoutInfo.setLayoutCount = 1;
                pipelineLayoutInfo.pSetLayouts = &m.setLayout;
                pipelineLayoutInfo.pushConstantRangeCount = 1;
                pipelineLayoutInfo.pPushConstantRanges = &range;
                check(vkCreatePipelineLayout(m.device, &pipelineLayoutInfo, nullptr, &m.layout), "cannot describe the program");
                VkComputePipelineCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
                pipelineInfo.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
                pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
                pipelineInfo.stage.module = m.module;
                pipelineInfo.stage.pName = "main";
                pipelineInfo.layout = m.layout;
                check(vkCreateComputePipelines(m.device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &m.pipeline), "the driver cannot build the program");

                const VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, buffers};
                VkDescriptorPoolCreateInfo descriptorPoolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
                descriptorPoolInfo.maxSets = 1;
                descriptorPoolInfo.poolSizeCount = 1;
                descriptorPoolInfo.pPoolSizes = &poolSize;
                check(vkCreateDescriptorPool(m.device, &descriptorPoolInfo, nullptr, &m.pool), "cannot create descriptors");
                VkDescriptorSetAllocateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
                setInfo.descriptorPool = m.pool;
                setInfo.descriptorSetCount = 1;
                setInfo.pSetLayouts = &m.setLayout;
                check(vkAllocateDescriptorSets(m.device, &setInfo, &m.set), "cannot create descriptors");
                for (uint32_t i = 0; i < buffers; ++i)
                {
                    const VkDescriptorBufferInfo info{m.storage[i].handle, 0, VK_WHOLE_SIZE};
                    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                    write.dstSet = m.set;
                    write.dstBinding = i;
                    write.descriptorCount = 1;
                    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                    write.pBufferInfo = &info;
                    vkUpdateDescriptorSets(m.device, 1, &write, 0, nullptr);
                }
            }

            void Device::dispatch(uint32_t groups, const void *push)
            {
                Impl &m = *impl_;
                m.begin();
                vkCmdBindPipeline(m.command, VK_PIPELINE_BIND_POINT_COMPUTE, m.pipeline);
                vkCmdBindDescriptorSets(m.command, VK_PIPELINE_BIND_POINT_COMPUTE, m.layout, 0, 1, &m.set, 0, nullptr);
                vkCmdPushConstants(m.command, m.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, m.pushSize, push);
                vkCmdDispatch(m.command, groups, 1, 1);
                VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
                barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
                barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT;
                vkCmdPipelineBarrier(m.command, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                                     0, 1, &barrier, 0, nullptr, 0, nullptr);
                m.submit();
            }
        }
    }
}
