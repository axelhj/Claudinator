#include "vulkan_draw_bindings.hpp"
#include "daylight.hpp"

#include "vulkan_buffer.hpp"
#include "vulkan_context.hpp"
#include "vulkan_draw.hpp"

#include <array>
#include <limits>
#include <span>
#include <stdexcept>

namespace vk {

struct DrawBindings::Page {
    explicit Page(VkDevice device) : device(device) {}
    ~Page() { if (pool) vkDestroyDescriptorPool(device, pool, nullptr); }

    VkDevice device;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet draws = VK_NULL_HANDLE;
    std::unique_ptr<UploadBuffer> buffer;
};

DrawBindings::DrawBindings(const Context& context) : context_(context), device_(context.device()) {}

std::unique_ptr<DrawBindings> DrawBindings::create(const Context& context, std::uint32_t maxDraws,
                                                   VkDescriptorSetLayout textures) {
    std::unique_ptr<DrawBindings> bindings(new DrawBindings(context));
    bindings->initialize(context, maxDraws, textures);
    return bindings;
}

DrawBindings::~DrawBindings() {
    pages_.clear();
    if (pipelineLayout_) vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
    if (drawsLayout_) vkDestroyDescriptorSetLayout(device_, drawsLayout_, nullptr);
    if (emptyTextures_) vkDestroyDescriptorSetLayout(device_, emptyTextures_, nullptr);
}

void DrawBindings::initialize(const Context& context, std::uint32_t maxDraws,
                              VkDescriptorSetLayout textures) {
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(context.physicalDevice(), &properties);
    const auto alignment = properties.limits.minUniformBufferOffsetAlignment;
    const auto stride = (sizeof(DrawUniforms) + alignment - 1) & ~(alignment - 1);
    if (maxDraws == 0 || sizeof(DrawUniforms) > properties.limits.maxUniformBufferRange
        || stride > std::numeric_limits<std::uint32_t>::max() / maxDraws)
        throw std::invalid_argument("Vulkan draw uniform buffer exceeds device limits");

    stride_ = static_cast<std::uint32_t>(stride);
    maxDraws_ = maxDraws;

    daylight_ = UploadBuffer::create(context, sizeof(Daylight)+sizeof(fire::FacadeBlock), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    setDaylight(dayclock::Light{}.uniforms());
    emptyStorage_ = UploadBuffer::create(context, 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    constexpr std::array<std::byte, 16> empty{};
    emptyStorage_->write(empty);

    VkDescriptorSetLayoutCreateInfo setInfo{};
    setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    if (!textures) {
        require(vkCreateDescriptorSetLayout(device_, &setInfo, nullptr, &emptyTextures_),
                "vkCreateDescriptorSetLayout");
        textures = emptyTextures_;
    }

    constexpr auto stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    constexpr std::array<VkDescriptorSetLayoutBinding, 4> bindings{{
        {kDrawBinding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, stages, nullptr},
        {7, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, stages, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, stages, nullptr},
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr}
    }};
    setInfo.bindingCount = static_cast<std::uint32_t>(bindings.size());
    setInfo.pBindings = bindings.data();
    require(vkCreateDescriptorSetLayout(device_, &setInfo, nullptr, &drawsLayout_),
            "vkCreateDescriptorSetLayout");

    const std::array setLayouts{textures, drawsLayout_};
    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = static_cast<std::uint32_t>(setLayouts.size());
    layoutInfo.pSetLayouts = setLayouts.data();
    require(vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &pipelineLayout_), "vkCreatePipelineLayout");

    addPage();
}

void DrawBindings::addPage() {
    auto page = std::make_unique<Page>(device_);
    page->buffer = UploadBuffer::create(context_, VkDeviceSize(stride_) * maxDraws_,
                                       VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);

    constexpr std::array<VkDescriptorPoolSize, 3> poolSizes{{
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2}
    }};
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = static_cast<std::uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();
    require(vkCreateDescriptorPool(device_, &poolInfo, nullptr, &page->pool), "vkCreateDescriptorPool");

    VkDescriptorSetAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocation.descriptorPool = page->pool;
    allocation.descriptorSetCount = 1;
    allocation.pSetLayouts = &drawsLayout_;
    require(vkAllocateDescriptorSets(device_, &allocation, &page->draws), "vkAllocateDescriptorSets");

    const VkDescriptorBufferInfo bufferInfo{page->buffer->handle(), 0, sizeof(DrawUniforms)};
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = page->draws;
    write.dstBinding = kDrawBinding;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    write.pBufferInfo = &bufferInfo;
    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    const VkDescriptorBufferInfo daylightInfo{daylight_->handle(), 0, sizeof(Daylight)+sizeof(fire::FacadeBlock)};
    write.dstBinding = 7;
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    write.pBufferInfo = &daylightInfo;
    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    writeStorage(page->draws, 2, parkBounds_);
    writeStorage(page->draws, 0, skinJoints_);
    pages_.push_back(std::move(page));
}

void DrawBindings::setParkBounds(const UploadBuffer* buffer) {
    parkBounds_ = buffer;
    for (const auto& page : pages_) writeStorage(page->draws, 2, parkBounds_);
}

void DrawBindings::setSkinJoints(const UploadBuffer* buffer) {
    skinJoints_ = buffer;
    for (const auto& page : pages_) writeStorage(page->draws, 0, skinJoints_);
}

void DrawBindings::writeStorage(VkDescriptorSet set, std::uint32_t binding, const UploadBuffer* buffer) {
    const auto& data = buffer ? *buffer : *emptyStorage_;
    const VkDescriptorBufferInfo info{data.handle(), 0, data.view().size()};
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set;
    write.dstBinding = binding;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    write.pBufferInfo = &info;
    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
}

void DrawBindings::setDaylight(const Daylight& values,const fire::FacadeBlock& facades) {
    struct Lighting { Daylight sky; fire::FacadeBlock fires; };
    const Lighting block{values,facades};
    daylight_->write(std::as_bytes(std::span(&block,1)));
}

void DrawBindings::bind(VkCommandBuffer commands, const DrawUniforms& draw) {
    bindBytes(commands, draw, sizeof(draw));
}

void DrawBindings::bindScene(VkCommandBuffer commands, const DrawUniforms& draw) {
    bindBytes(commands, draw, sceneDrawBytes(draw));
}

void DrawBindings::bindBytes(VkCommandBuffer commands, const DrawUniforms& draw, std::size_t bytes) {
    const auto index = nextDraw_ / maxDraws_;
    if (index == pages_.size()) addPage();
    const auto& page = *pages_[index];
    const auto offset = static_cast<std::uint32_t>(nextDraw_++ % maxDraws_) * stride_;
    page.buffer->write(std::as_bytes(std::span(&draw, 1)).first(bytes), offset);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_,
                            kDrawSet, 1, &page.draws, 1, &offset);
}

}
