// Queue-ordered atlas shared by all in-flight road draw slots on the same
// device.
struct ShadowAtlas {
  static constexpr unsigned tileSize = 1024;
  VkDevice owner{};
  Surface depth;
  VkDeviceMemory memory{};
  unsigned generation{};
  unsigned used{};
  RoadLamp keys[2]{};

  void create(VkDevice device,
              const VkPhysicalDeviceMemoryProperties &properties) {
    if (depth.view)
      return;
    owner = device;
    auto &info = depth.info;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = VK_FORMAT_D32_SFLOAT;
    info.extent = {2 * tileSize, tileSize, 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                 VK_IMAGE_USAGE_SAMPLED_BIT;
    ok(vkCreateImage(device, &info, nullptr, &depth.image), "shadow atlas");
    VkMemoryRequirements requirements;
    vkGetImageMemoryRequirements(device, depth.image, &requirements);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = requirements.size;
    while (alloc.memoryTypeIndex < properties.memoryTypeCount &&
           (!(requirements.memoryTypeBits & (1u << alloc.memoryTypeIndex)) ||
            !(properties.memoryTypes[alloc.memoryTypeIndex].propertyFlags &
              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)))
      ++alloc.memoryTypeIndex;
    check(alloc.memoryTypeIndex < properties.memoryTypeCount,
          "shadow atlas memory type");
    ok(vkAllocateMemory(device, &alloc, nullptr, &memory),
       "shadow atlas memory");
    ok(vkBindImageMemory(device, depth.image, memory, 0), "bind shadow atlas");
    depth.range = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = depth.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = info.format;
    view.subresourceRange = depth.range;
    ok(vkCreateImageView(device, &view, nullptr, &depth.view),
       "shadow atlas view");
  }

  // A draw can see only one of the two lamps. Resolve by its mount, since
  // its position in that draw's light list can change.
  unsigned assign(RoadFrame &frame) {
    if (generation != frame.shadowFrame) {
      generation = frame.shadowFrame;
      used = 0;
    }
    unsigned redraw = 0;
    for (unsigned i = 0; i < 2; ++i) {
      auto &lamp = frame.lamps[i];
      if (!lamp.pos[3])
        continue;
      unsigned tile = 0;
      while (tile < used && memcmp(keys[tile].pos, lamp.pos, 3 * sizeof(float)))
        ++tile;
      if (tile < used &&
          (memcmp(keys[tile].right, lamp.right, 3 * sizeof(float)) ||
           memcmp(keys[tile].up, lamp.up, 3 * sizeof(float)) ||
           memcmp(keys[tile].forward, lamp.forward, 3 * sizeof(float))))
        continue; // An alternate camera transform uses exact rays for this
                  // draw.
      if (tile == used) {
        if (used == 2)
          continue; // Unexpected additional view uses exact rays.
        keys[used++] = lamp;
        redraw |= 1u << i;
      }
      lamp.attenuation[3] = float(tile + 1);
    }
    return redraw;
  }

  void close() {
    if (depth.view)
      vkDestroyImageView(owner, depth.view, nullptr);
    if (depth.image)
      vkDestroyImage(owner, depth.image, nullptr);
    if (memory)
      vkFreeMemory(owner, memory, nullptr);
    *this = ShadowAtlas{};
  }
};
static ShadowAtlas shadowAtlas;
