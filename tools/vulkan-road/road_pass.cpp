#define WIN32_LEAN_AND_MEAN
#define VK_NO_PROTOTYPES
#include "dxvk_interop.h"
#include "vulkan_road_abi.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <d3d9.h>
#include <stdexcept>
#include <vector>
#include <vulkan/vulkan.h>
#include <windows.h>
#include <wrl/client.h>
#define VK_ENTRY(name) static PFN_##name name;
#include "device_functions.inc"
#undef VK_ENTRY
#include "shaders.inc"
using Microsoft::WRL::ComPtr;
static void check(bool valid, const char *msg) {
  if (!valid)
    throw std::runtime_error(msg);
}
static void ok(VkResult r, const char *name) {
  if (r) {
    char tmp[160];
    sprintf_s(tmp, "%s: %d", name, int(r));
    throw std::runtime_error(tmp);
  }
}
#include "base_state.h"
struct Surface {
  ComPtr<ID3D9VkInteropTexture> ref;
  VkImage image{};
  VkImageLayout layout{};
  VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  VkImageView view{};
  VkImageSubresourceRange range{};
  void get(IUnknown *obj, VkImageAspectFlags aspect, VkDevice dev, bool fullMipChain=false) {
    check(obj &&
              SUCCEEDED(obj->QueryInterface(IID_PPV_ARGS(ref.GetAddressOf()))),
          "image interop");
    check(SUCCEEDED(ref->GetVulkanImageInfo(&image, &layout, &info)),
          "image info");
    if (aspect == VK_IMAGE_ASPECT_DEPTH_BIT &&
        (info.format == VK_FORMAT_D24_UNORM_S8_UINT ||
         info.format == VK_FORMAT_D32_SFLOAT_S8_UINT ||
         info.format == VK_FORMAT_D16_UNORM_S8_UINT))
      aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
    range = {aspect, 0, fullMipChain?info.mipLevels:1, 0, 1};
    VkImageViewCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    c.image = image;
    c.viewType = VK_IMAGE_VIEW_TYPE_2D;
    c.format = info.format;
    c.subresourceRange = range;
    ok(vkCreateImageView(dev, &c, nullptr, &view), "image view");
  }
  void barrier(VkCommandBuffer cmd, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = b.dstAccessMask =
        VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = range;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &b);
  }
};
static bool depthMapsRequested() {
  static const bool enabled = [] {
    wchar_t value[2]{};
    return GetEnvironmentVariableW(L"HT2_VK_SHADOW_MAPS", value, 2) == 1 &&
           value[0] == L'1';
  }();
  return enabled;
}
#include "shadow_atlas.h"
struct Device {
  ComPtr<ID3D9VkInteropDevice> interop;
  VkDevice dev{};
  VkQueue queue{};
  VkCommandPool pool{};
  VkCommandBuffer cmd{};
  VkFence fence{};
  VkPhysicalDeviceMemoryProperties mem{};
  VkPhysicalDeviceProperties props{};
  VkPipelineLayout pl{};
  VkDescriptorSetLayout sl{};
  VkDescriptorPool dp{};
  VkDescriptorSet set{};
  VkSampler sampler{}, baseSampler{};
  VkPipeline basePipeline{};
  unsigned baseAnisotropy=0;
  Device* baseCompute=nullptr;
  VkPipeline pipeline{}, shadowPipeline{};
  VkBuffer upload{};
  VkDeviceMemory allocation{};
  unsigned char *mapped{};
  VkDeviceSize capacity{};
  VkShaderModule shader(const uint32_t *code, size_t bytes) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.pCode = code;
    ci.codeSize = bytes;
    VkShaderModule module;
    ok(vkCreateShaderModule(dev, &ci, nullptr, &module), "shader");
    return module;
  }
  void init(IDirect3DDevice9 *d, bool compute = false) {
    check(SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(interop.GetAddressOf()))),
          "device interop");
    VkInstance instance;
    VkPhysicalDevice phys;
    interop->GetVulkanHandles(&instance, &phys, &dev);
    auto proc = (PFN_vkGetInstanceProcAddr)GetProcAddress(
        GetModuleHandleW(L"vulkan-1.dll"), "vkGetInstanceProcAddr");
    check(proc, "Vulkan loader");
    auto gd = (PFN_vkGetDeviceProcAddr)proc(instance, "vkGetDeviceProcAddr");
#define VK_ENTRY(name)                                                         \
  name = reinterpret_cast<PFN_##name>(gd(dev, #name));                         \
  check(name, #name);
#include "device_functions.inc"
#undef VK_ENTRY
    ((PFN_vkGetPhysicalDeviceMemoryProperties)proc(
        instance, "vkGetPhysicalDeviceMemoryProperties"))(phys, &mem);
    ((PFN_vkGetPhysicalDeviceProperties)proc(
        instance, "vkGetPhysicalDeviceProperties"))(phys, &props);
    uint32_t family;
    interop->GetSubmissionQueue(&queue, nullptr, &family);
    VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pc.queueFamilyIndex = family;
    ok(vkCreateCommandPool(dev, &pc, nullptr, &pool), "pool");
    VkCommandBufferAllocateInfo ac{
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ac.commandPool = pool;
    ac.commandBufferCount = 1;
    ok(vkAllocateCommandBuffers(dev, &ac, &cmd), "command buffer");
    VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    ok(vkCreateFence(dev, &fc, nullptr, &fence), "fence");
    VkDescriptorType types[] = {
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
        VK_DESCRIPTOR_TYPE_SAMPLER,        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_DESCRIPTOR_TYPE_SAMPLER, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE};
    if (compute) std::fill_n(types, 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    VkDescriptorSetLayoutBinding bindings[8]{};
    for (unsigned i = 0; i < 8; i++)
      bindings[i] = {
          i, types[i], 1,
          i == 0 ? (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)
                 : VkShaderStageFlags(VK_SHADER_STAGE_FRAGMENT_BIT),
          nullptr};
    VkDescriptorSetLayoutCreateInfo sc{
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    sc.bindingCount = compute ? 5 : 8;
    if (compute) for (unsigned i=0;i<5;++i) bindings[i].stageFlags=VK_SHADER_STAGE_COMPUTE_BIT;
    sc.pBindings = bindings;
    ok(vkCreateDescriptorSetLayout(dev, &sc, nullptr, &sl), "set layout");
    VkPipelineLayoutCreateInfo lc{
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(unsigned)};
    if (compute) push={VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(ColorParams)};
    lc.pushConstantRangeCount = 1;
    lc.pPushConstantRanges = &push;
    lc.setLayoutCount = 1;
    lc.pSetLayouts = &sl;
    ok(vkCreatePipelineLayout(dev, &lc, nullptr, &pl), "pipeline layout");
    VkDescriptorPoolSize sizes[] = {
        {types[0], 1}, {types[1], 2}, {types[3], 3}, {types[4], 2}};
    VkDescriptorPoolCreateInfo dc{
        VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dc.maxSets = 1;
    dc.poolSizeCount = compute ? 1 : 4;
    if (compute) sizes[0]={VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,5};
    dc.pPoolSizes = sizes;
    ok(vkCreateDescriptorPool(dev, &dc, nullptr, &dp), "desc pool");
    VkDescriptorSetAllocateInfo alloc{
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = dp;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &sl;
    ok(vkAllocateDescriptorSets(dev, &alloc, &set), "desc set");
    if (compute) {
      auto module=shader(colorCode,sizeof(colorCode));
      VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
      ci.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
      ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
      ci.stage.module=module;
      ci.stage.pName="colors";
      ci.layout=pl;
      auto status=vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&pipeline);
      vkDestroyShaderModule(dev,module,nullptr);
      ok(status,"color compute pipeline");
      return;
    }
    VkSamplerCreateInfo sm{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sm.magFilter = sm.minFilter = VK_FILTER_LINEAR;
    sm.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    ok(vkCreateSampler(dev, &sm, nullptr, &sampler), "sampler");
  }
  void ensure(VkDeviceSize n) {
    if (n <= capacity)
      return;
    if (mapped)
      vkUnmapMemory(dev, allocation);
    if (upload)
      vkDestroyBuffer(dev, upload, nullptr);
    if (allocation)
      vkFreeMemory(dev, allocation, nullptr);
    mapped = nullptr;
    upload = VK_NULL_HANDLE;
    allocation = VK_NULL_HANDLE;
    capacity = 0;
    VkBufferCreateInfo bc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bc.size = (n + 65535) & ~VkDeviceSize(65535);
    bc.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
               VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
               VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    ok(vkCreateBuffer(dev, &bc, nullptr, &upload), "buffer");
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(dev, upload, &req);
    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    a.allocationSize = req.size;
    auto flags = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    while (
        a.memoryTypeIndex < mem.memoryTypeCount &&
        (!(req.memoryTypeBits & (1u << a.memoryTypeIndex)) ||
         (mem.memoryTypes[a.memoryTypeIndex].propertyFlags & flags) != flags))
      ++a.memoryTypeIndex;
    check(a.memoryTypeIndex < mem.memoryTypeCount, "host memory");
    ok(vkAllocateMemory(dev, &a, nullptr, &allocation), "allocate");
    ok(vkBindBufferMemory(dev, upload, allocation, 0), "bind");
    ok(vkMapMemory(dev, allocation, 0, VK_WHOLE_SIZE, 0, (void **)&mapped),
       "map");
    capacity = bc.size;
  }
  void close() {
    if (!dev)
      return;
    if (pending)
      retire();
    for (auto &image : held) {
      if (image.view)
        vkDestroyImageView(dev, image.view, nullptr);
      image = Surface{};
    }
    if(baseCompute){baseCompute->close();delete baseCompute;baseCompute=nullptr;}
    if(basePipeline) vkDestroyPipeline(dev,basePipeline,nullptr);
    if(baseSampler) vkDestroySampler(dev,baseSampler,nullptr);
    if (pipeline)
      vkDestroyPipeline(dev, pipeline, nullptr);
    if (shadowPipeline)
      vkDestroyPipeline(dev, shadowPipeline, nullptr);
    if (sampler)
      vkDestroySampler(dev, sampler, nullptr);
    if (dp)
      vkDestroyDescriptorPool(dev, dp, nullptr);
    if (pl)
      vkDestroyPipelineLayout(dev, pl, nullptr);
    if (sl)
      vkDestroyDescriptorSetLayout(dev, sl, nullptr);
    if (mapped)
      vkUnmapMemory(dev, allocation);
    if (upload)
      vkDestroyBuffer(dev, upload, nullptr);
    if (allocation)
      vkFreeMemory(dev, allocation, nullptr);
    if (fence)
      vkDestroyFence(dev, fence, nullptr);
    if (pool)
      vkDestroyCommandPool(dev, pool, nullptr);
    dev = VK_NULL_HANDLE;
    interop.Reset();
  }
  VkFormat colorFormat{}, depthFormat{};
  VkSampleCountFlagBits samples{};
  void createPipeline(const Surface &color, const Surface &depth) {
    if (pipeline && colorFormat == color.info.format &&
        depthFormat == depth.info.format && samples == color.info.samples)
      return;
    if (pipeline)
      vkDestroyPipeline(dev, pipeline, nullptr);
    pipeline = VK_NULL_HANDLE;
    if(basePipeline){vkDestroyPipeline(dev,basePipeline,nullptr);basePipeline=VK_NULL_HANDLE;}
    colorFormat = color.info.format;
    depthFormat = depth.info.format;
    samples = color.info.samples;
    VkPipelineRenderingCreateInfo ri{
        VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = 1;
    ri.pColorAttachmentFormats = &colorFormat;
    ri.depthAttachmentFormat = depthFormat;
    VkShaderModule vs = shader(vertexCode, sizeof(vertexCode));
    VkShaderModule ps;
    try {
      ps = shader(pixelCode, sizeof(pixelCode));
    } catch (...) {
      vkDestroyShaderModule(dev, vs, nullptr);
      throw;
    }
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (int i = 0; i < 2; ++i) {
      auto &st = stages[i];
      st.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
      st.stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
      st.module = i ? ps : vs;
      st.pName = i ? "ps" : "vs";
    }
    VkVertexInputBindingDescription binding{0, sizeof(RoadVertex),
                                            VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription att[] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, 24},
        {3, 0, VK_FORMAT_R32G32B32_SFLOAT, 32}};
    VkPipelineVertexInputStateCreateInfo vi{
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &binding;
    vi.vertexAttributeDescriptionCount = 4;
    vi.pVertexAttributeDescriptions = att;
    VkPipelineInputAssemblyStateCreateInfo ia{
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.lineWidth = 1;
    rs.depthBiasEnable = VK_TRUE;
    rs.depthBiasConstantFactor = -2;
    VkPipelineMultisampleStateCreateInfo ms{
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = samples;
    VkPipelineDepthStencilStateCreateInfo ds{
        VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = VK_TRUE;
    ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkPipelineColorBlendAttachmentState blend{};
#ifndef HT2_VK_AUDIT_SHADOW_MAPS
    blend.blendEnable = VK_TRUE;
#endif
    blend.srcColorBlendFactor = blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.colorWriteMask = 7;
    VkPipelineColorBlendStateCreateInfo bs{
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    bs.attachmentCount = 1;
    bs.pAttachments = &blend;
    VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT,
                               VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{
        VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = states;
    VkGraphicsPipelineCreateInfo pc{
        VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pc.pNext = &ri;
    pc.stageCount = 2;
    pc.pStages = stages;
    pc.pVertexInputState = &vi;
    pc.pInputAssemblyState = &ia;
    pc.pViewportState = &vp;
    pc.pRasterizationState = &rs;
    pc.pMultisampleState = &ms;
    pc.pDepthStencilState = &ds;
    pc.pColorBlendState = &bs;
    pc.pDynamicState = &dyn;
    pc.layout = pl;
    auto r = vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &pc, nullptr,
                                       &pipeline);
    vkDestroyShaderModule(dev, ps, nullptr);
    vkDestroyShaderModule(dev, vs, nullptr);
    ok(r, "pipeline");
    if (baseCompute) {
      auto bv=shader(baseVertexCode,sizeof(baseVertexCode));
      VkShaderModule bp{};
      try {bp=shader(basePixelCode,sizeof(basePixelCode));}
      catch(...){vkDestroyShaderModule(dev,bv,nullptr);throw;}
      stages[0].module=bv;stages[0].pName="baseVs";
      stages[1].module=bp;stages[1].pName="basePs";
      VkVertexInputBindingDescription inputs[]={binding,{1,4,VK_VERTEX_INPUT_RATE_VERTEX},{2,sizeof(ColorVertex),VK_VERTEX_INPUT_RATE_VERTEX}};
      VkVertexInputAttributeDescription attributes[]={{0,0,VK_FORMAT_R32G32B32_SFLOAT,0},{1,0,VK_FORMAT_R32G32_SFLOAT,24},
          {2,0,VK_FORMAT_R32G32B32_SFLOAT,32},{3,1,VK_FORMAT_B8G8R8A8_UNORM,0},{4,2,VK_FORMAT_R32G32B32_SFLOAT,16},{5,2,VK_FORMAT_R32_SFLOAT,12},{6,2,VK_FORMAT_R32_SFLOAT,28}};
      vi.pVertexBindingDescriptions=inputs;vi.vertexBindingDescriptionCount=3;
      vi.pVertexAttributeDescriptions=attributes;vi.vertexAttributeDescriptionCount=7;
      blend.blendEnable=VK_FALSE;blend.colorWriteMask=15;
      ds.depthWriteEnable=VK_TRUE;rs.depthBiasEnable=VK_FALSE;rs.cullMode=VK_CULL_MODE_FRONT_BIT;rs.frontFace=VK_FRONT_FACE_CLOCKWISE;
      r=vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&pc,nullptr,&basePipeline);
      vkDestroyShaderModule(dev,bp,nullptr);vkDestroyShaderModule(dev,bv,nullptr);
      ok(r,"road base pipeline");
      vi.pVertexBindingDescriptions=&binding;vi.vertexBindingDescriptionCount=1;
      vi.pVertexAttributeDescriptions=att;rs.cullMode=VK_CULL_MODE_NONE;
    }
    if (shadowPipeline || !depthMapsRequested())
      return;
    auto shadowModule = shader(shadowVertexCode, sizeof(shadowVertexCode));
    stages[0].module = shadowModule;
    stages[0].pName = "shadowVs";
    pc.stageCount = 1;
    ri.colorAttachmentCount = 0;
    ri.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
    binding.stride = sizeof(RoadPoint);
    vi.vertexAttributeDescriptionCount = 1;
    ds.depthWriteEnable = VK_TRUE;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    rs.depthBiasEnable = VK_FALSE;
    bs.attachmentCount = 0;
    r = vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &pc, nullptr,
                                  &shadowPipeline);
    vkDestroyShaderModule(dev, shadowModule, nullptr);
    ok(r, "shadow depth pipeline");
  }
  // A slot owns every image reference and allocation used by its submission
  // until the fence signals.
  bool pending = false;
  Surface held[4];
  void retire() {
    if (!pending)
      return;
    ok(vkWaitForFences(dev, 1, &fence, VK_TRUE, UINT64_MAX), "wait");
    ok(vkResetFences(dev, 1, &fence), "reset fence");
    for (auto &image : held) {
      vkDestroyImageView(dev, image.view, nullptr);
      image = Surface{};
    }
    pending = false;
  }
  void draw(IDirect3DDevice9 *d, const RoadVertex *verts, unsigned count,
            RoadFrame frame, const RoadShadow *nodes, const RoadPoint *points,
            unsigned np, BaseBatch* base=nullptr, const WORD* indices=nullptr, unsigned indexCount=0, bool overlay=true) {
    ComPtr<IDirect3DSurface9> rt, z;
    ComPtr<IDirect3DBaseTexture9> tex;
    check(SUCCEEDED(d->GetRenderTarget(0, &rt)) &&
              SUCCEEDED(d->GetDepthStencilSurface(&z)) &&
              SUCCEEDED(d->GetTexture(0, &tex)) && tex,
          "bound targets/texture");
    retire();
    auto &c = held[0];
    auto &depth = held[1];
    auto &t = held[2];
    c.get(rt.Get(), VK_IMAGE_ASPECT_COLOR_BIT, dev);
    depth.get(z.Get(), VK_IMAGE_ASPECT_DEPTH_BIT, dev);
    if (base) {
      // This native draw replaces DXVK's PrepareDraw, which normally uploads
      // dirty managed textures. Queue those uploads before the interop flush.
      tex->PreLoad();
      if (base->detail) base->detail->PreLoad();
    }
    t.get(tex.Get(), VK_IMAGE_ASPECT_COLOR_BIT, dev,base!=nullptr);
    auto& detail=held[3];
    if(base && base->detail) detail.get(base->detail.Get(),VK_IMAGE_ASPECT_COLOR_BIT,dev,true);
    if(base && !baseCompute) {
      baseCompute=new Device{};
      baseCompute->init(d,true);
    }
    if(base && (!baseSampler || base->anisotropy!=baseAnisotropy)){
      if(baseSampler) vkDestroySampler(dev,baseSampler,nullptr);
      baseSampler=VK_NULL_HANDLE;
      VkSamplerCreateInfo sm{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
      sm.magFilter=sm.minFilter=VK_FILTER_LINEAR;sm.mipmapMode=VK_SAMPLER_MIPMAP_MODE_LINEAR;
      sm.maxLod=VK_LOD_CLAMP_NONE;baseAnisotropy=base->anisotropy;
      sm.maxAnisotropy=(std::min)(float(baseAnisotropy),props.limits.maxSamplerAnisotropy);
      sm.anisotropyEnable=sm.maxAnisotropy>1;
      ok(vkCreateSampler(dev,&sm,nullptr,&baseSampler),"base sampler");
    }
    createPipeline(c, depth);
    D3DVIEWPORT9 vp;
    d->GetViewport(&vp);
    DWORD alphaBlend = 0;
    d->GetRenderState(D3DRS_ALPHABLENDENABLE, &alphaBlend);
    frame.material[3] = alphaBlend ? 1.f : 0.f;
    DWORD active = 0, start = 0, end = 0;
    d->GetRenderState(D3DRS_FOGENABLE, &active);
    d->GetRenderState(D3DRS_FOGSTART, &start);
    d->GetRenderState(D3DRS_FOGEND, &end);
    memcpy(&frame.fogStart, &start, 4);
    memcpy(&frame.fogEnd, &end, 4);
    // Disabled fog uses a constant transmittance in the shader.
    if (!active || !(frame.fogEnd > frame.fogStart))
      frame.fogEnd = frame.fogStart = 0.f;
    D3DMATRIX view, projection;
    d->GetTransform(D3DTS_VIEW, &view);
    d->GetTransform(D3DTS_PROJECTION, &projection);
    D3DMATRIX world;
    d->GetTransform(D3DTS_WORLD, &world);
    memcpy(frame.projection, &projection, 64);
    for (unsigned i = 0; i < 4; i++)
      for (unsigned j = 0; j < 4; j++) {
        float sum = 0;
        for (int k = 0; k < 4; k++)
          sum += world.m[i][k] * view.m[k][j];
        frame.worldView[4 * i + j] = sum;
      }
    VkDeviceSize alignment = (std::max)(
        VkDeviceSize(16), props.limits.minStorageBufferOffsetAlignment);
    auto align = [&](VkDeviceSize x) {
      return (x + alignment - 1) & ~(alignment - 1);
    };
    VkDeviceSize nbytes = (std::max)(1u, frame.nodeCount) * sizeof(RoadShadow),
                 pbytes = (std::max)(1u, np) * sizeof(RoadPoint);
    VkDeviceSize uniformSize=sizeof(frame)+(base?sizeof(BaseUniform):0);
    VkDeviceSize no = align(uniformSize), po = align(no + nbytes),
                 vo = align(po + pbytes);
    VkDeviceSize vertexEnd=vo+VkDeviceSize(count)*sizeof(RoadVertex);
    const auto bo=align(vertexEnd), so=align(bo+(base?VkDeviceSize(count)*sizeof(ColorVertex):0));
    const auto co=align(so+(base?(std::max)(base->params.lights,1u)*sizeof(ColorLight):0));
    const auto indexOffset=co+VkDeviceSize(count)*4;
    ensure(base?indexOffset+sizeof(WORD)*VkDeviceSize(indexCount):vertexEnd);
    if(indexCount) memcpy(mapped+indexOffset,indices,indexCount*sizeof(WORD));
    if(base){
      memcpy(mapped+sizeof(frame),&base->uniforms,sizeof(BaseUniform));
      memcpy(mapped+bo,base->vertices,count*sizeof(ColorVertex));
      if(base->params.lights) memcpy(mapped+so,base->sources,base->params.lights*sizeof(ColorLight));
    }
    const bool maps = depthMapsRequested() && frame.shadowFrame && np;
    unsigned redraw = 0;
    if (maps) {
      shadowAtlas.create(dev, mem);
      redraw = shadowAtlas.assign(frame);
    }
    memcpy(mapped, &frame, sizeof frame);
    if (frame.nodeCount)
      memcpy(mapped + no, nodes, nbytes);
    if (np)
      memcpy(mapped + po, points, pbytes);
    memcpy(mapped + vo, verts, count * sizeof(RoadVertex));
    VkDescriptorBufferInfo bi[] = {
        {upload, 0, uniformSize}, {upload, no, nbytes}, {upload, po, pbytes}};
    const auto textureLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorImageInfo ii[] = {
        {VK_NULL_HANDLE, t.view, textureLayout},
        {sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED},
        {VK_NULL_HANDLE, maps ? shadowAtlas.depth.view : t.view,
         textureLayout},{base?baseSampler:sampler,VK_NULL_HANDLE,VK_IMAGE_LAYOUT_UNDEFINED},{VK_NULL_HANDLE,detail.view?detail.view:t.view,textureLayout}};
    VkWriteDescriptorSet writes[8]{};
    for (unsigned i = 0; i < 8; i++) {
      auto &w = writes[i];
      w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      w.dstSet = set;
      w.dstBinding = i;
      w.descriptorCount = 1;
      if (i < 3) {
        w.descriptorType = i ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                             : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        w.pBufferInfo = &bi[i];
      } else {
        w.descriptorType = i != 4 && i != 6 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE
                                  : VK_DESCRIPTOR_TYPE_SAMPLER;
        w.pImageInfo = &ii[i - 3];
      }
    }
    vkUpdateDescriptorSets(dev, 8, writes, 0, nullptr);
    interop->FlushRenderingCommands();
    ok(vkResetCommandBuffer(cmd, 0), "reset");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    ok(vkBeginCommandBuffer(cmd, &begin), "begin");
    auto cl = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
         dl = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    if(base){
      auto& cs=*baseCompute;
      VkDescriptorBufferInfo buffers[]={{upload,bo,count*sizeof(ColorVertex)},bi[1],bi[2],
        {upload,so,(std::max)(base->params.lights,1u)*sizeof(ColorLight)},{upload,co,count*4}};
      VkWriteDescriptorSet sets[5]{};
      for(unsigned i=0;i<5;++i){
        auto& w=sets[i];w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;w.dstSet=cs.set;
        w.dstBinding=i;w.descriptorCount=1;w.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;w.pBufferInfo=&buffers[i];
      }
      vkUpdateDescriptorSets(dev,5,sets,0,nullptr);
      vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,cs.pipeline);
      vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,cs.pl,0,1,&cs.set,0,nullptr);
      vkCmdPushConstants(cmd,cs.pl,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(ColorParams),&base->params);
      vkCmdDispatch(cmd,(count+63)/64,1,1);
      VkMemoryBarrier ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
      ready.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;ready.dstAccessMask=VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
      vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,0,1,&ready,0,nullptr,0,nullptr);
    }
    if (redraw) {
      auto &atlas = shadowAtlas.depth;
      atlas.barrier(cmd, atlas.layout, dl);
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeline);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 0, 1,
                              &set, 0, nullptr);
      vkCmdBindVertexBuffers(cmd, 0, 1, &upload, &po);
      for (unsigned i = 0; i < 2; ++i) {
        if (!(redraw & (1u << i)))
          continue;
        constexpr unsigned size = ShadowAtlas::tileSize;
        const int x = (int(frame.lamps[i].attenuation[3]) - 1) * size;
        VkRenderingAttachmentInfo target{
            VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        target.imageView = atlas.view;
        target.imageLayout = dl;
        target.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        target.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        target.clearValue.depthStencil.depth = 1.f;
        VkRenderingInfo render{VK_STRUCTURE_TYPE_RENDERING_INFO};
        render.renderArea = {{x, 0}, {size, size}};
        render.layerCount = 1;
        render.pDepthAttachment = &target;
        vkCmdBeginRendering(cmd, &render);
        VkViewport vpShadow{float(x), 0.f, float(size), float(size), 0.f, 1.f};
        vkCmdSetViewport(cmd, 0, 1, &vpShadow);
        vkCmdSetScissor(cmd, 0, 1, &render.renderArea);
        vkCmdPushConstants(cmd, pl, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(i),
                           &i);
        vkCmdDraw(cmd, np, 1, 0, 0);
        vkCmdEndRendering(cmd);
      }
      atlas.barrier(cmd, dl, textureLayout);
      atlas.layout = textureLayout;
    }
    c.barrier(cmd, c.layout, cl);
    depth.barrier(cmd, depth.layout, dl);
    t.barrier(cmd, t.layout, textureLayout);
    if(detail.view && detail.image!=t.image) detail.barrier(cmd,detail.layout,textureLayout);
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = c.view;
    ca.imageLayout = cl;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    auto da = ca;
    da.imageView = depth.view;
    da.imageLayout = dl;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea.extent = {c.info.extent.width, c.info.extent.height};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &ca;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    VkViewport viewport{float(vp.X) + .5f, float(vp.Y + vp.Height) + .5f,
                        float(vp.Width),   -float(vp.Height),
                        vp.MinZ,           vp.MaxZ};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &ri.renderArea);
    if(base){
      VkBuffer buffers[]={upload,upload,upload};
      VkDeviceSize offsets[]={vo,co,bo};
      vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,basePipeline);
      vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pl,0,1,&set,0,nullptr);
      vkCmdBindVertexBuffers(cmd,0,3,buffers,offsets);
      if(indexCount){
        vkCmdBindIndexBuffer(cmd,upload,indexOffset,VK_INDEX_TYPE_UINT16);
        vkCmdDrawIndexed(cmd,indexCount,1,0,0,0);
      } else vkCmdDraw(cmd,count,1,0,0);
    }
    if (overlay) {
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 0, 1,
                              &set, 0, nullptr);
      vkCmdBindVertexBuffers(cmd, 0, 1, &upload, &vo);
      vkCmdDraw(cmd, count, 1, 0, 0);
    }
    vkCmdEndRendering(cmd);
    if(detail.view && detail.image!=t.image) detail.barrier(cmd,textureLayout,detail.layout);
    t.barrier(cmd, textureLayout, t.layout);
    depth.barrier(cmd, dl, depth.layout);
    c.barrier(cmd, cl, c.layout);
    ok(vkEndCommandBuffer(cmd), "end");
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    interop->LockSubmissionQueue();
    auto status = vkQueueSubmit(queue, 1, &submit, fence);
    interop->ReleaseSubmissionQueue();
    ok(status, "submit");
    pending = true;
    static bool reportedMaps = false;
    if (redraw && !reportedMaps &&
        GetEnvironmentVariableW(L"HT2_VK_DIAGNOSTICS", nullptr, 0)) {
      if (FILE *f = fopen("native-shadow-info.txt", "w")) {
        fprintf(f, "frame=%u tile=%u triangles=%u lamp_mask=%u\n",
                frame.shadowFrame, ShadowAtlas::tileSize, np / 3, redraw);
        fclose(f);
        reportedMaps = true;
      }
    }
    static int draws = 0;
    if (!draws++ &&
        GetEnvironmentVariableW(L"HT2_VK_DIAGNOSTICS", nullptr, 0)) {
      FILE *f = fopen("native-info.txt", "w");
      if (f) {
        fprintf(f, "%s %ux%u formats %d %d %d samples %d\n", props.deviceName,
                c.info.extent.width, c.info.extent.height, colorFormat,
                depthFormat, t.info.format, samples);
        fclose(f);
      }
    }
  }
};
// The road's first pass enables ordinary source-alpha blending even with
// a fully opaque RGB565 texture. Depth writes distinguish it from detail
// overlays.
extern "C" __declspec(dllexport) bool __cdecl RoadReady(void *device) noexcept {
  auto d = static_cast<IDirect3DDevice9 *>(device);
  DWORD blend = 0, z = 0, write = 0, src = 0, dst = 0;
  if (!d || FAILED(d->GetRenderState(D3DRS_ZENABLE, &z)) || z != D3DZB_TRUE ||
      FAILED(d->GetRenderState(D3DRS_ZWRITEENABLE, &write)) || !write ||
      FAILED(d->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend)))
    return false;
  return !blend || (SUCCEEDED(d->GetRenderState(D3DRS_SRCBLEND, &src)) &&
                    src == D3DBLEND_SRCALPHA &&
                    SUCCEEDED(d->GetRenderState(D3DRS_DESTBLEND, &dst)) &&
                    dst == D3DBLEND_INVSRCALPHA);
}
static Device colorDevice;
static bool colorFailed;
extern "C" __declspec(dllexport) bool __cdecl RoadColors(void* borrowed, const ColorParams* params,
    const ColorVertex* vertices, const ColorLight* lights, const RoadShadow* nodes, const RoadPoint* points,
    unsigned pointCount, unsigned* result) noexcept {
  if (!borrowed || colorFailed) return false;
  auto& gpu=colorDevice;
  try {
    if (!gpu.dev) gpu.init(static_cast<IDirect3DDevice9*>(borrowed),true);
    const VkDeviceSize sizes[]={sizeof(ColorVertex)*params->vertices,sizeof(RoadShadow)*params->nodes,
        sizeof(RoadPoint)*pointCount,sizeof(ColorLight)*params->lights,sizeof(unsigned)*params->vertices};
    const void* input[]={vertices,nodes,points,lights};
    VkDescriptorBufferInfo buffers[5]{};
    VkWriteDescriptorSet writes[5]{};
    const auto alignment=(std::max)(VkDeviceSize(16),gpu.props.limits.minStorageBufferOffsetAlignment);
    VkDeviceSize end=0;
    for (unsigned i=0;i<5;++i) {
      auto& b=buffers[i];
      b.offset=(end+alignment-1)&~(alignment-1);
      b.range=(std::max)(VkDeviceSize(16),sizes[i]);
      if (b.range>gpu.props.limits.maxStorageBufferRange) return false;
      end=b.offset+b.range;
    }
    gpu.ensure(end);
    for (unsigned i=0;i<5;++i) {
      buffers[i].buffer=gpu.upload;
      if (i<4 && sizes[i]) memcpy(gpu.mapped+buffers[i].offset,input[i],size_t(sizes[i]));
      auto& w=writes[i];
      w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      w.dstSet=gpu.set;
      w.dstBinding=i;
      w.descriptorCount=1;
      w.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      w.pBufferInfo=&buffers[i];
    }
    vkUpdateDescriptorSets(gpu.dev,5,writes,0,nullptr);
    ok(vkResetCommandBuffer(gpu.cmd,0),"reset colors");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    ok(vkBeginCommandBuffer(gpu.cmd,&begin),"begin colors");
    vkCmdBindPipeline(gpu.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,gpu.pipeline);
    vkCmdBindDescriptorSets(gpu.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,gpu.pl,0,1,&gpu.set,0,nullptr);
    vkCmdPushConstants(gpu.cmd,gpu.pl,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(ColorParams),params);
    vkCmdDispatch(gpu.cmd,(params->vertices+63)/64,1,1);
    VkMemoryBarrier readback{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    readback.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
    readback.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(gpu.cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                         0,1,&readback,0,nullptr,0,nullptr);
    ok(vkEndCommandBuffer(gpu.cmd),"end colors");
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount=1;
    submit.pCommandBuffers=&gpu.cmd;
    gpu.interop->LockSubmissionQueue();
    auto status=vkQueueSubmit(gpu.queue,1,&submit,gpu.fence);
    gpu.interop->ReleaseSubmissionQueue();
    ok(status,"submit colors");
    gpu.pending=true;
    gpu.retire();
    memcpy(result,gpu.mapped+buffers[4].offset,size_t(sizes[4]));
    return true;
  } catch (const std::exception& e) {
    OutputDebugStringA(e.what());
    colorFailed=true;
    return false;
  }
}
static Device *slots, *baseSlots;
static bool baseFailed;
extern "C" __declspec(dllexport) void __cdecl RoadRelease() noexcept {
  try { colorDevice.close(); } catch (const std::exception&) {}
  colorDevice=Device{};
  colorFailed=false;
  baseFailed=false;
  if(baseSlots){
    for(unsigned i=0;i<8;i++){try{baseSlots[i].close();}catch(const std::exception&){}}
    delete[] baseSlots;baseSlots=nullptr;
  }
  if (!slots){shadowAtlas.close();return;}
  for (unsigned i = 0; i < 8; i++) {
    try {
      slots[i].close();
    } catch (const std::exception &) { /* Device loss during teardown. */
    }
  }
  shadowAtlas.close();
  delete[] slots;
  slots = nullptr;
}
extern "C" __declspec(dllexport) int __cdecl RoadDraw(
    void *borrowedDevice, const RoadVertex *verts, unsigned n, RoadFrame *frame,
    const RoadShadow *nodes, const RoadPoint *pts, unsigned np) {
  try {
    auto *d = static_cast<IDirect3DDevice9 *>(borrowedDevice);
    check(d, "wrapper device");
    if (!slots)
      slots = new Device[8];
    static unsigned index = 0;
    static bool serial =
        GetEnvironmentVariableW(L"HT2_VK_IMMEDIATE", nullptr, 0) != 0;
    auto &gpu = slots[serial ? 0 : index++ % 8];
    if (!gpu.dev)
      gpu.init(d);
    gpu.draw(d, verts, n, *frame, nodes, pts, np);
    if (serial)
      gpu.retire();
    return 1;
  } catch (const std::exception &e) {
    OutputDebugStringA(e.what());
    FILE *f = GetEnvironmentVariableW(L"HT2_VK_DIAGNOSTICS", nullptr, 0)
                  ? fopen("native-error.txt", "a")
                  : nullptr;
    if (f) {
      fprintf(f, "%s\n", e.what());
      fclose(f);
    }
    return 0;
  }
}

static bool submitBase(void* device,const RoadVertex* verts,unsigned count,
    RoadFrame* frame,const RoadShadow* nodes,const RoadPoint* points,unsigned np,
    const ColorVertex* corners,const ColorLight* sources,const ColorParams* params,const WORD* indices,unsigned indexCount,bool overlay) {
  try {
    auto* d=static_cast<IDirect3DDevice9*>(device);
    if(baseFailed || !d || !count || !RoadReady(d)) return false;
    BaseBatch base{corners,sources,*params};
    if(!readBaseState(d,base)) return false;
    if(!baseSlots) baseSlots=new Device[8];
    static unsigned next;
    auto& gpu=baseSlots[next++%8];
    if(!gpu.dev) gpu.init(d);
    gpu.draw(d,verts,count,*frame,nodes,points,np,&base,indices,indexCount,overlay);
    return true;
  } catch(const std::exception& e){
    OutputDebugStringA(e.what());
    baseFailed=true;
    return false;
  }
}

extern "C" __declspec(dllexport) bool __cdecl RoadBaseDraw(void* device,const RoadVertex* verts,unsigned count,
    RoadFrame* frame,const RoadShadow* nodes,const RoadPoint* points,unsigned np,
    const ColorVertex* corners,const ColorLight* sources,const ColorParams* params) {
  return submitBase(device,verts,count,frame,nodes,points,np,corners,sources,params,nullptr,0,true);
}

extern "C" __declspec(dllexport) bool __cdecl RoadSurfaceDraw(void* device,const RoadVertex* verts,unsigned count,
    RoadFrame* frame,const RoadShadow* nodes,const RoadPoint* points,unsigned np,
    const ColorVertex* corners,const ColorLight* sources,const ColorParams* params,const WORD* indices,unsigned indexCount) {
  return submitBase(device,verts,count,frame,nodes,points,np,corners,sources,params,indices,indexCount,false);
}
