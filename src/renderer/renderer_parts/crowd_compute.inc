
// ---- S156 CROWDGPU: the crowd pose + cull compute passes (api.h CrowdDispatchOp) ----------------------------------------------------------------------
// The mechanism follows upstream's crowd-to-GPU (pose once per class and palette, one cull dispatch a frame), adapted to this tree's
// record: the gather and the density rank stay on the CPU, the skinning and the row compaction move to the GPU. Unlike upstream there
// is a full CPU fallback: the pipelines are made on the first CrowdGpuReady call, and a refusal there (or a buffer that cannot be made)
// leaves LiveCrowd on its CPU pose and CPU instance rows, never an empty stand.

bool Renderer::CrowdGpuReady(std::string& why) {
  Impl& im = *impl_;
  if (im.cg_state.load(std::memory_order_acquire) == 0) {
    std::lock_guard<std::mutex> lock(im.cg_mutex);
    if (im.cg_state.load(std::memory_order_relaxed) == 0) {
      std::string reason;
      const bool ok = im.CrowdGpuInit(reason);
      im.cg_why = reason;
      im.cg_state.store(ok ? 1 : 2, std::memory_order_release);
    }
  }
  why = im.cg_why;
  return im.cg_state.load(std::memory_order_acquire) == 1;
}

bool Renderer::Impl::CrowdGpuInit(std::string& why) {
  if (!device.caps().compute) return why = "the graphics queue has no compute bit", false;
  if (g_force_no_compute.load(std::memory_order_relaxed)) return why = "compute is forced off for this run", false;
  // S172: the crowd guard (crowd_gpu_guard.h), decided on the device as it
  // actually started - its name and the Vulkan version its driver reports,
  // custom driver or not. The weak Mali class lost the device on its first
  // crowd frame with either driver, so it never dispatches here; the
  // refusal lands in the same census line as every other fallback and
  // LiveCrowd carries the crowd on the CPU. The launcher also passes
  // --wwe2k14_crowd_gpu=false for that class, but this check does not
  // depend on the launcher having read the GPU name. A diagnostic run can
  // force the dispatch back on with --wwe2k14_crowd_gpu_force_weak.
  {
    const VkPhysicalDeviceProperties& props = device.properties();
    const wwe2k14::crowd_guard::Verdict guard = wwe2k14::crowd_guard::Decide(
        props.deviceName, int(VK_API_VERSION_MAJOR(props.apiVersion)),
        int(VK_API_VERSION_MINOR(props.apiVersion)), 0);
    if (!guard.crowd_gpu_allowed && !wwe2k14::crowd_guard::g_force_weak.load(std::memory_order_relaxed)) {
      why = std::string(guard.reason) + " (" + props.deviceName + ")";
      Log("[rdr][crowd_gpu] guarded off: %s", why.c_str());
      return false;
    }
  }
  const auto t0 = std::chrono::steady_clock::now();
  VkDevice dev = device.device();
  const auto make_layout = [&](uint32_t storage_count, VkDescriptorSetLayout& set_layout, VkPipelineLayout& layout) {
    VkDescriptorSetLayoutBinding bindings[5] = {};
    bindings[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    for (uint32_t b = 1; b <= storage_count; ++b) bindings[b] = {b, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout_info.bindingCount = storage_count + 1;
    layout_info.pBindings = bindings;
    if (vkCreateDescriptorSetLayout(dev, &layout_info, nullptr, &set_layout) != VK_SUCCESS) return false;
    VkPipelineLayoutCreateInfo pl_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl_info.setLayoutCount = 1;
    pl_info.pSetLayouts = &set_layout;
    return vkCreatePipelineLayout(dev, &pl_info, nullptr, &layout) == VK_SUCCESS;
  };
  if (!make_layout(2, cg_pose_set_layout, cg_pose_layout)) return why = "the pose descriptor layout was refused", false;
  if (!make_layout(4, cg_cull_set_layout, cg_cull_layout)) return why = "the cull descriptor layout was refused", false;
  const auto make_pipeline = [&](const uint32_t* words, size_t bytes, VkPipelineLayout layout, VkShaderModule& module, VkPipeline& pipeline) {
    VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    mi.codeSize = bytes, mi.pCode = words;
    if (vkCreateShaderModule(dev, &mi, nullptr, &module) != VK_SUCCESS) return false;
    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, module, "main", nullptr};
    ci.layout = layout;
    return vkCreateComputePipelines(dev, pipeline_cache, 1, &ci, nullptr, &pipeline) == VK_SUCCESS;
  };
  if (!make_pipeline(kSpv_rdr_crowd_pose_comp, sizeof(kSpv_rdr_crowd_pose_comp), cg_pose_layout, cg_pose_module, cg_pose_pipeline))
    return why = "the driver refused the crowd pose pipeline", false;
  if (!make_pipeline(kSpv_rdr_crowd_cull_comp, sizeof(kSpv_rdr_crowd_cull_comp), cg_cull_layout, cg_cull_module, cg_cull_pipeline))
    return why = "the driver refused the crowd cull pipeline", false;
  const uint32_t n = uint32_t(slots.size());
  VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 2 * n}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 6 * n}};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.maxSets = 2 * n, pool_info.poolSizeCount = 2, pool_info.pPoolSizes = sizes;
  if (vkCreateDescriptorPool(dev, &pool_info, nullptr, &cg_pool) != VK_SUCCESS) return why = "the crowd descriptor pool was refused", false;
  const auto make_sets = [&](VkDescriptorSetLayout set_layout, std::vector<VkDescriptorSet>& sets) {
    std::vector<VkDescriptorSetLayout> layouts(n, set_layout);
    sets.assign(n, VK_NULL_HANDLE);
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = cg_pool, alloc.descriptorSetCount = n, alloc.pSetLayouts = layouts.data();
    if (vkAllocateDescriptorSets(dev, &alloc, sets.data()) != VK_SUCCESS) return false;
    for (uint32_t s = 0; s < n; ++s) {  // the constants binding never changes: the ring, a dynamic offset per dispatch
      VkDescriptorBufferInfo info{ring, 0, kCrowdConstantBytes};
      VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      write.dstSet = sets[s], write.dstBinding = 0, write.descriptorCount = 1, write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, write.pBufferInfo = &info;
      vkUpdateDescriptorSets(dev, 1, &write, 0, nullptr);
    }
    return true;
  };
  if (!make_sets(cg_pose_set_layout, cg_pose_sets) || !make_sets(cg_cull_set_layout, cg_cull_sets))
    return why = "the crowd descriptor sets were refused", false;
  Log("[rdr][crowd_gpu] pose + cull compute pipelines made in %.2f ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
  return true;
}

void Renderer::Impl::RecordCrowdDispatch(VkCommandBuffer cmd, const CrowdDispatchOp& op, uint32_t slot_index, VkDeviceSize ring_base, VkDeviceSize geometry_base) {
  if (cg_state.load(std::memory_order_acquire) != 1 || slot_index >= cg_pose_sets.size()) {
    Problem("crowd_gpu_unavailable", "a crowd dispatch was recorded but the pipelines are not made");
    return;
  }
  const auto entry_of = [&](BufferId id, VkBufferUsageFlags need) -> BufferEntry* {
    if (id == kNoBuffer || id >= buffers.high_water() || !buffers[id].live || (buffers[id].vk_usage & need) != need) return nullptr;
    return &buffers[id];
  };
  BufferEntry* source = op.pose_blocks ? entry_of(op.source, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT) : nullptr;
  BufferEntry* posed = op.pose_blocks ? entry_of(op.posed, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) : nullptr;
  BufferEntry* rows = op.cull_groups ? entry_of(op.rows, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) : nullptr;
  BufferEntry* args = op.cull_groups ? entry_of(op.args, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT) : nullptr;
  if ((op.pose_blocks && (!source || !posed || !op.pose_groups_x || !op.pose_groups_y)) || (op.cull_groups && (!rows || !args || !op.set_bytes || !op.rank_bytes))) {
    Problem("crowd_gpu_bad", "pose blocks %u groups %ux%u, cull groups %u: a buffer is missing or has the wrong usage", op.pose_blocks, op.pose_groups_x, op.pose_groups_y, op.cull_groups);
    return;
  }
  // The descriptors of this frame slot (its fence was waited at the top of Render, as for the light cubes).
  const auto write_storage = [&](VkDescriptorSet set, uint32_t binding, VkBuffer buffer, VkDeviceSize offset, VkDeviceSize range, VkDescriptorBufferInfo& info, VkWriteDescriptorSet& write) {
    info = {buffer, offset, range};
    write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = set, write.dstBinding = binding, write.descriptorCount = 1, write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, write.pBufferInfo = &info;
  };
  VkDescriptorBufferInfo infos[4];
  VkWriteDescriptorSet writes[4];
  if (op.pose_blocks) {
    write_storage(cg_pose_sets[slot_index], 1, source->buffer, 0, VK_WHOLE_SIZE, infos[0], writes[0]);
    write_storage(cg_pose_sets[slot_index], 2, posed->buffer, 0, VK_WHOLE_SIZE, infos[1], writes[1]);
    vkUpdateDescriptorSets(device.device(), 2, writes, 0, nullptr);
  }
  if (op.cull_groups) {
    write_storage(cg_cull_sets[slot_index], 1, ring, ring_base + geometry_base + op.set_offset, op.set_bytes, infos[0], writes[0]);
    write_storage(cg_cull_sets[slot_index], 2, ring, ring_base + geometry_base + op.rank_offset, op.rank_bytes, infos[1], writes[1]);
    write_storage(cg_cull_sets[slot_index], 3, rows->buffer, 0, VK_WHOLE_SIZE, infos[2], writes[2]);
    write_storage(cg_cull_sets[slot_index], 4, args->buffer, 0, VK_WHOLE_SIZE, infos[3], writes[3]);
    vkUpdateDescriptorSets(device.device(), 4, writes, 0, nullptr);
  }
  // One barrier before the dispatches: the previous frame's vertex / indirect reads of the output buffers and its compute writes are
  // done, and a source upload (a class built this frame) is visible to the pose shader. One barrier after: the writes are visible to
  // the vertex input and the indirect command read of the draws that follow.
  VkBufferMemoryBarrier before[4] = {};
  uint32_t nb = 0;
  const auto add_barrier = [&](VkBufferMemoryBarrier* list, uint32_t& count, BufferEntry* e, VkAccessFlags src, VkAccessFlags dst) {
    if (!e) return;
    VkBufferMemoryBarrier& b = list[count++];
    b = {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    b.srcAccessMask = src, b.dstAccessMask = dst;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.buffer = e->buffer, b.offset = 0, b.size = VK_WHOLE_SIZE;
  };
  add_barrier(before, nb, source, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
  add_barrier(before, nb, posed, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_WRITE_BIT);
  add_barrier(before, nb, rows, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_WRITE_BIT);
  add_barrier(before, nb, args, VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_WRITE_BIT);
  vkCmdPipelineBarrier(cmd,
                       VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, nb, before, 0, nullptr);
  CountBarrier(0);
  if (op.pose_blocks) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cg_pose_pipeline);
    for (uint32_t block = 0; block < op.pose_blocks; ++block) {
      const uint32_t offset = uint32_t(ring_base + op.pose_constants + block * kCrowdConstantBytes);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cg_pose_layout, 0, 1, &cg_pose_sets[slot_index], 1, &offset);
      vkCmdDispatch(cmd, op.pose_groups_x, op.pose_groups_y, 1);
    }
    if (options.counts) counts_cur.total.dispatches += op.pose_blocks, ++counts_cur.total.pipeline_binds, counts_cur.total.descriptor_binds += op.pose_blocks;
  }
  if (op.cull_groups) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cg_cull_pipeline);
    const uint32_t offset = uint32_t(ring_base + op.cull_constants);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cg_cull_layout, 0, 1, &cg_cull_sets[slot_index], 1, &offset);
    vkCmdDispatch(cmd, op.cull_groups, 1, 1);
    if (options.counts) ++counts_cur.total.dispatches, ++counts_cur.total.pipeline_binds, ++counts_cur.total.descriptor_binds;
  }
  VkBufferMemoryBarrier after[3] = {};
  uint32_t na = 0;
  add_barrier(after, na, posed, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT);
  add_barrier(after, na, rows, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT);
  add_barrier(after, na, args, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_INDIRECT_COMMAND_READ_BIT);
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, 0, 0, nullptr, na, after, 0, nullptr);
  CountBarrier(0);
}
