// Execute the shipped controller compute shader in an isolated storage buffer.
// cc personal-navigation.c -lvulkan -o /tmp/nav && /tmp/nav ../../../build/app.comp.spv
#define _POSIX_C_SOURCE 200809L
#include <vulkan/vulkan.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x)                                                                                           \
    do {                                                                                                   \
        if (!(x)) {                                                                                        \
            fprintf(stderr, "Failed at %d: %s\n", __LINE__, #x);                                           \
            exit(1);                                                                                       \
        }                                                                                                  \
    } while (0)
#define VK(x)                                                                                              \
    do {                                                                                                   \
        VkResult r = (x);                                                                                  \
        CHECK(r == VK_SUCCESS);                                                                            \
    } while (0)
static void *file(const char *name, size_t *size) {
    FILE *f = fopen(name, "rb");
    CHECK(f);
    CHECK(!fseek(f, 0, SEEK_END));
    *size = ftell(f);
    rewind(f);
    void *b = malloc(*size);
    CHECK(b && fread(b, 1, *size, f) == *size);
    fclose(f);
    return b;
}
static uint32_t memory_type(VkPhysicalDevice p, uint32_t bits, uint32_t flags) {
    VkPhysicalDeviceMemoryProperties m;
    vkGetPhysicalDeviceMemoryProperties(p, &m);
    for (uint32_t i = 0; i < m.memoryTypeCount; i++)
        if ((bits & (1u << i)) && (m.memoryTypes[i].propertyFlags & flags) == flags)
            return i;
    CHECK(0);
    return 0;
}
static VkDeviceMemory allocate(VkDevice d, VkPhysicalDevice p, VkMemoryRequirements r, uint32_t flags) {
    VkMemoryAllocateInfo a = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                              .allocationSize = r.size,
                              .memoryTypeIndex = memory_type(p, r.memoryTypeBits, flags)};
    VkDeviceMemory m;
    VK(vkAllocateMemory(d, &a, 0, &m));
    return m;
}
static VkBuffer buffer(VkDevice d, VkPhysicalDevice p, size_t size, uint32_t usage, VkDeviceMemory *m,
                       void **mapped) {
    VkBufferCreateInfo b = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                            .size = size,
                            .usage = usage,
                            .sharingMode = VK_SHARING_MODE_EXCLUSIVE};
    VkBuffer out;
    VK(vkCreateBuffer(d, &b, 0, &out));
    VkMemoryRequirements r;
    vkGetBufferMemoryRequirements(d, out, &r);
    *m = allocate(d, p, r, 6);
    VK(vkBindBufferMemory(d, out, *m, 0));
    VK(vkMapMemory(d, *m, 0, size, 0, mapped));
    return out;
}
static VkShaderModule shader(VkDevice d, const char *name) {
    size_t n;
    void *b = file(name, &n);
    VkShaderModuleCreateInfo i = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = n, .pCode = b};
    VkShaderModule m;
    VK(vkCreateShaderModule(d, &i, 0, &m));
    free(b);
    return m;
}

int main(int argc, char **argv) {
    const unsigned storageBytes = 8388608 + (getenv("IZ_EXTENDED") ? 16 + 1920 * 1080 * 4 : 0);
    CHECK(argc == 2);
    VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_0};
    VkInstanceCreateInfo ii = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    VkInstance instance;
    VK(vkCreateInstance(&ii, 0, &instance));
    uint32_t n = 0;
    VK(vkEnumeratePhysicalDevices(instance, &n, NULL));
    CHECK(n > 0 && n <= 32);
    VkPhysicalDevice devices[32];
    VK(vkEnumeratePhysicalDevices(instance, &n, devices));
    VkPhysicalDevice physical = devices[0];
    VkQueueFamilyProperties families[64];
    n = 64;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &n, families);
    uint32_t family = 0;
    while (family < n && !(families[family].queueFlags & VK_QUEUE_COMPUTE_BIT))
        family++;
    CHECK(family < n);
    float priority = 1;
    VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                                  .queueFamilyIndex = family,
                                  .queueCount = 1,
                                  .pQueuePriorities = &priority};
    VkDeviceCreateInfo di = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi};
    VkDevice device;
    VK(vkCreateDevice(physical, &di, 0, &device));
    VkQueue queue;
    vkGetDeviceQueue(device, family, 0, &queue);
    VkDeviceMemory memory;
    void *mapped;
    VkBuffer storage =
        buffer(device, physical, storageBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &memory, &mapped);
    memset(mapped, 0, storageBytes);
    VkDescriptorSetLayoutBinding binding = {.binding = 0,
                                            .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                            .descriptorCount = 1,
                                            .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo sli = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                                           .bindingCount = 1,
                                           .pBindings = &binding};
    VkDescriptorSetLayout sl;
    VK(vkCreateDescriptorSetLayout(device, &sli, 0, &sl));
    VkPipelineLayoutCreateInfo pli = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &sl};
    VkPipelineLayout layout;
    VK(vkCreatePipelineLayout(device, &pli, 0, &layout));
    VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1};
    VkDescriptorPoolCreateInfo pi = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
                                     .maxSets = 1,
                                     .poolSizeCount = 1,
                                     .pPoolSizes = &ps};
    VkDescriptorPool pool;
    VK(vkCreateDescriptorPool(device, &pi, 0, &pool));
    VkDescriptorSetAllocateInfo si = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
                                      .descriptorPool = pool,
                                      .descriptorSetCount = 1,
                                      .pSetLayouts = &sl};
    VkDescriptorSet set;
    VK(vkAllocateDescriptorSets(device, &si, &set));
    VkDescriptorBufferInfo bi = {storage, 0, storageBytes};
    VkWriteDescriptorSet write = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                                  .dstSet = set,
                                  .dstBinding = 0,
                                  .descriptorCount = 1,
                                  .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                  .pBufferInfo = &bi};
    vkUpdateDescriptorSets(device, 1, &write, 0, NULL);
    VkShaderModule module = shader(device, argv[1]);
    VkComputePipelineCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                  .stage = VK_SHADER_STAGE_COMPUTE_BIT,
                  .module = module,
                  .pName = "main"},
        .layout = layout};
    VkPipeline pipeline;
    VK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &ci, NULL, &pipeline));
    VkCommandPoolCreateInfo cp = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                  .queueFamilyIndex = family};
    VkCommandPool commandPool;
    VK(vkCreateCommandPool(device, &cp, 0, &commandPool));
    VkCommandBufferAllocateInfo ca = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                      .commandPool = commandPool,
                                      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                                      .commandBufferCount = 1};
    VkCommandBuffer cmd;
    VK(vkAllocateCommandBuffers(device, &ca, &cmd));
    VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    VK(vkBeginCommandBuffer(cmd, &begin));
    VkMemoryBarrier barrier = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
                               .srcAccessMask = VK_ACCESS_HOST_WRITE_BIT,
                               .dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT};
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_HOST_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1,
                         &barrier, 0, NULL, 0, NULL);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, NULL);
    vkCmdDispatch(cmd, 1, 1, 1);
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1,
                         &barrier, 0, NULL, 0, NULL);
    VK(vkEndCommandBuffer(cmd));
    VkSubmitInfo submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
    uint32_t *u = mapped;
#define STEP(button)                                                                                       \
    do {                                                                                                   \
        u[2] = (button);                                                                                   \
        VK(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));                                              \
        VK(vkQueueWaitIdle(queue));                                                                        \
    } while (0)
    const unsigned lib = (1024u + 0xf0400) / 4;
#define AT(off) u[(off) / 4]
#define OPT(i) u[lib + (i)]
#define PRESS(btn)                                                                                         \
    do {                                                                                                   \
        STEP(btn);                                                                                         \
        STEP(0);                                                                                           \
    } while (0)
    enum { A = 1, B = 2, X = 4, Y = 8, R = 128, ZL = 256, DOWN = 32768 };
    AT(112) = 1;
    AT(1020) = 1;
    STEP(0);
    STEP(0);
    if (storageBytes > 8388608) {
        AT(8388608) = 1;
        PRESS(A); PRESS(X); PRESS(Y);
        CHECK(!AT(940) && !AT(1012) && !OPT(12));
        PRESS(16); CHECK(AT(0x7e0020));
        PRESS(B); CHECK(!AT(0x7e0020));
        AT(8388608) = 0;
    }
    PRESS(1024);CHECK(OPT(47)==5);OPT(47)=0;
    AT(136)=1;AT(160)=916;AT(164)=54;STEP(0);AT(136)=0;STEP(0);CHECK(OPT(47)==5);OPT(47)=0;
    PRESS(64);CHECK(OPT(47)==5&&AT(880)==0);OPT(47)=0;
    PRESS(R);CHECK(AT(880)==2);PRESS(R);CHECK(AT(880)==3);PRESS(R);CHECK(OPT(47)==5&&AT(880)==3);OPT(47)=0;
    PRESS(64);CHECK(AT(880)==2);PRESS(64);CHECK(!AT(880));
    // Connection: Y starts USB, A controls FTP. Library row five toggles simple view.
    PRESS(16);
    CHECK(AT(0x7e0020));
    PRESS(X);CHECK(!OPT(47));
    OPT(34)=1;PRESS(Y);PRESS(A);CHECK(!OPT(47));OPT(34)=0;
    // The bottom padding of a card must not activate a transfer.
    AT(136)=1;AT(160)=865;AT(164)=531;STEP(0);AT(136)=0;STEP(0);CHECK(!OPT(47));
    AT(136)=1;AT(160)=415;AT(164)=493;STEP(0);AT(136)=0;STEP(0);CHECK(OPT(47)==1);OPT(47)=0;
    AT(136)=1;AT(160)=865;AT(164)=493;STEP(0);AT(136)=0;STEP(0);CHECK(OPT(47)==2);OPT(47)=0;
    PRESS(Y);
    CHECK(OPT(47)==2);OPT(47)=0;
    OPT(57)=4;PRESS(R);PRESS(A);
    CHECK(!OPT(47)&&OPT(10)==0&&AT(0x7e0020));
    AT(136)=1;AT(160)=270;AT(164)=596;STEP(0);AT(136)=0;STEP(0);CHECK(!OPT(47)&&!AT(0x7e0020));
    PRESS(1024);CHECK(OPT(47)==5);OPT(47)=0;
    PRESS(16);CHECK(AT(0x7e0020));PRESS(B);CHECK(!OPT(47)&&!AT(0x7e0020));
    PRESS(16);PRESS(Y);CHECK(OPT(47)==2);OPT(47)=OPT(57)=0;
    PRESS(A);
    CHECK(OPT(47)==1);OPT(47)=0;
    PRESS(R);PRESS(R);
    CHECK(OPT(10)==2);
    AT(136)=1;AT(160)=740;AT(164)=452;STEP(0);AT(136)=0;STEP(0);
    CHECK(OPT(8)==6);OPT(8)=0;
    AT(136)=1;AT(160)=968;AT(164)=452;STEP(0);AT(136)=0;STEP(0);
    CHECK(OPT(8)==5);OPT(8)=0;OPT(11)=0;
    for(unsigned i=0;i<4;i++)PRESS(DOWN);
    PRESS(A);CHECK(OPT(8)==7);OPT(8)=0;
    PRESS(B);CHECK(!AT(0x7e0020));
    OPT(55)=1;PRESS(X);CHECK(OPT(12)==0);OPT(55)=0;
    PRESS(R);CHECK(AT(880)==2);
    PRESS(X);CHECK(OPT(46)==1);OPT(46)=0;
    AT(880)=0;AT(108)++;STEP(0);
    PRESS(ZL);
    CHECK(OPT(28) == 1);
    OPT(28) = 0;
    OPT(32) = 1;
    PRESS(B);
    CHECK(OPT(28) == 1);
    OPT(28) = OPT(32) = 0;
    PRESS(Y);
    CHECK(AT(940) == 0x80000001u);
    OPT(31) = 3;
    OPT(40) = 1;
    OPT(41) = 2;
    OPT(42) = 3;
    PRESS(DOWN);
    CHECK(AT(940) == 0x80000101u);
    PRESS(A);
    CHECK(AT(944) == 0x80000101u);
    // Acknowledge the submenu transition as the native UI would.
    AT(944) = 0;
    OPT(30) = 1;
    OPT(31) = 3;
    AT(108)++;
    STEP(0);
    PRESS(X);
    CHECK(AT(944) == 0x80000301u);
    AT(944) = 0;
    AT(108)++;
    STEP(0);
    PRESS(B);
    CHECK(AT(944) == 0x80000201u);
    AT(944) = 0;
    OPT(30) = 0;
    AT(108)++;
    STEP(0);
    PRESS(B);
    CHECK(!AT(940) && !AT(944));
    PRESS(R);
    CHECK(AT(880) == 2);PRESS(R);CHECK(AT(880)==3);
    PRESS(X);
    CHECK(OPT(28) == 2);
    OPT(28) = 0;
    OPT(32) = 2;
    PRESS(B);
    CHECK(OPT(28) == 3);
    CHECK(!AT(964) && !AT(1012) && !AT(944));
    // Searching either title must yield a single slot. A pending dialog
    // must not consume the query or start an app while borrowing the keyboard.
    OPT(28) = OPT(32) = AT(880) = 0;
    unsigned tile = (1024 + 0x200000) / 4;
    memcpy(u + tile + 25608, "original", 9);
    memcpy(u + tile + 25643, "Alias", 6);
    AT(888) = 3;
    memcpy(u + 223, "ori", 4);
    AT(108)++;
    STEP(0);
    STEP(0);
    CHECK(AT(920) == 1);
    memcpy(u + 223, "ali", 4);
    AT(108)++;
    STEP(0);
    STEP(0);
    CHECK(AT(920) == 1);
    memcpy(u + 223, "xyz", 4);
    AT(108)++;
    STEP(0);
    STEP(0);
    CHECK(AT(920) == 0);
    memcpy(u + 223, "ali", 4);
    AT(108)++;
    STEP(0);
    STEP(0);
    CHECK(AT(920) == 1);
    PRESS(Y);
    CHECK(AT(940) == 0x80000001u);
    OPT(30) = 2;
    OPT(31) = 4;
    OPT(40) = 14;
    OPT(35) = 1;
    OPT(36) = 0;
    STEP(0);
    CHECK(AT(884) == 1 && AT(888) == 0);
    PRESS(A);
    CHECK(AT(888) == 1);
    PRESS(B);
    CHECK(!AT(884) && !OPT(35) && AT(888) == 3 && !memcmp(u + 223, "ali", 3));
    OPT(35) = 1;
    OPT(36) = 0;
    STEP(0);
    PRESS(A);
    AT(908) = 39;
    AT(108)++;
    STEP(0);
    PRESS(A);
    CHECK(AT(944) == 0x80000501u && OPT(36) == 1 && (OPT(58) & 255u) == 'a');
    CHECK(AT(888) == 3 && !memcmp(u + 223, "ali", 3));
    AT(944) = 0;
    OPT(30) = 0;
    AT(108)++;
    STEP(0);
    PRESS(B);
    CHECK(!AT(940));
    AT(888) = 0;
    AT(108)++;
    STEP(0);
// Touch the clock and the separate collection-management target.
#define TAP(x, y)                                                                                          \
    do {                                                                                                   \
        AT(136) = 1;                                                                                       \
        AT(160) = (x);                                                                                     \
        AT(164) = (y);                                                                                     \
        STEP(0);                                                                                           \
        AT(136) = 0;                                                                                       \
        STEP(0);                                                                                           \
    } while (0)
    TAP(300, 53);
    CHECK(OPT(28) == 1);
    OPT(28) = 0;
    PRESS(Y);
    CHECK(AT(940) == 0x80000001u);
    OPT(30) = 1;
    OPT(31) = 4;
    OPT(40) = 10;
    TAP(835, 345);
    CHECK(AT(944) == 0x80000301u);
    AT(944) = 0;
    OPT(30) = 0;
    AT(108)++;
    STEP(0);
    PRESS(B);
    CHECK(!AT(940));
    OPT(20) = 2;
    // Former Next Batch area is blank. Only the visible arrow may change page.
    OPT(16)=0;OPT(39)=0;OPT(38)=21;
    TAP(1036, 676);
    CHECK(!OPT(16) && !OPT(39));
    TAP(1216,676);CHECK(OPT(39)==1);OPT(39)=0;
    TAP(569,53);CHECK(AT(880)==2);
    TAP(729,53);CHECK(AT(880)==3);
    TAP(410,53);CHECK(AT(880)==0);
    TAP(888,53);CHECK(OPT(47)==5);
    CHECK(!AT(964) && !AT(1012) && !AT(944));
    puts("Vulkan navigation, title search, text entry, cancel and touch passed.");
    vkDestroyPipeline(device, pipeline, 0);
    vkDestroyShaderModule(device, module, 0);
    vkDestroyCommandPool(device, commandPool, 0);
    vkDestroyDescriptorPool(device, pool, 0);
    vkDestroyPipelineLayout(device, layout, 0);
    vkDestroyDescriptorSetLayout(device, sl, 0);
    vkUnmapMemory(device, memory);
    vkDestroyBuffer(device, storage, 0);
    vkFreeMemory(device, memory, 0);
    vkDestroyDevice(device, 0);
    vkDestroyInstance(instance, 0);
    return 0;
}
