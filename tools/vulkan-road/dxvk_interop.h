#pragma once
#include <windows.h>
#include <d3d9.h>
#include <vulkan/vulkan.h>
// DXVK 2.7 d3d9_interfaces.h. Only the leading COM methods called by this
// Windows integration are declared. QueryInterface checks both interface IDs.
MIDL_INTERFACE("d56344f5-8d35-46fd-806d-94c351b472c1")
ID3D9VkInteropTexture : IUnknown {
  virtual HRESULT STDMETHODCALLTYPE GetVulkanImageInfo(
      VkImage *, VkImageLayout *, VkImageCreateInfo *) = 0;
};
MIDL_INTERFACE("2eaa4b89-0107-4bdb-87f7-0f541c493ce0")
ID3D9VkInteropDevice : IUnknown {
  virtual void STDMETHODCALLTYPE GetVulkanHandles(
      VkInstance *, VkPhysicalDevice *, VkDevice *) = 0;
  virtual void STDMETHODCALLTYPE GetSubmissionQueue(VkQueue *, uint32_t *,
                                                    uint32_t *) = 0;
  virtual void STDMETHODCALLTYPE TransitionTextureLayout(
      ID3D9VkInteropTexture *, const VkImageSubresourceRange *, VkImageLayout,
      VkImageLayout) = 0;
  virtual void STDMETHODCALLTYPE FlushRenderingCommands() = 0;
  virtual void STDMETHODCALLTYPE LockSubmissionQueue() = 0;
  virtual void STDMETHODCALLTYPE ReleaseSubmissionQueue() = 0;
};
