/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NS1_SPLIT_VULKAN_HOST_H
#define NS1_SPLIT_VULKAN_HOST_H

#include <vulkan/vulkan.h>

/* This is the loader's global resolver. A resolver bound to an existing
 * menu instance cannot create the offscreen worker's own instance. */
static inline int ns1_split_vulkan_available(PFN_vkGetInstanceProcAddr resolver)
{
    if (!resolver || !resolver(VK_NULL_HANDLE, "vkCreateInstance") ||
        !resolver(VK_NULL_HANDLE, "vkEnumerateInstanceExtensionProperties") ||
        !resolver(VK_NULL_HANDLE, "vkEnumerateInstanceLayerProperties")) return 0;
    PFN_vkEnumerateInstanceVersion version =
        (PFN_vkEnumerateInstanceVersion)resolver(VK_NULL_HANDLE, "vkEnumerateInstanceVersion");
    uint32_t available = 0;
    return version && version(&available) == VK_SUCCESS && available >= VK_API_VERSION_1_1;
}

#endif
