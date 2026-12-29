#pragma once

#include <vulkan/vulkan.h>
#include "facade_light.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace vk {

class Context;
class UploadBuffer;
struct DrawUniforms;

class DrawBindings {
public:

    static std::unique_ptr<DrawBindings> create(const Context& context, std::uint32_t maxDraws,
                                                VkDescriptorSetLayout textures = VK_NULL_HANDLE);
    ~DrawBindings();

    DrawBindings(const DrawBindings&) = delete;
    DrawBindings& operator=(const DrawBindings&) = delete;

    VkPipelineLayout layout() const { return pipelineLayout_; }

    void reset() { nextDraw_ = 0; }
    void setParkBounds(const UploadBuffer* buffer);
    void setSkinJoints(const UploadBuffer* buffer);
    using Daylight = std::array<float, 24>; // std140 block in daylight.glsl
    void setDaylight(const Daylight& values,const fire::FacadeBlock& facades={});
    void bind(VkCommandBuffer commands, const DrawUniforms& draw);

    void bindScene(VkCommandBuffer commands, const DrawUniforms& draw);

private:
    void bindBytes(VkCommandBuffer commands, const DrawUniforms& draw, std::size_t bytes);
    explicit DrawBindings(const Context& context);
    struct Page;
    void addPage();
    void writeStorage(VkDescriptorSet set, std::uint32_t binding, const UploadBuffer* data);

    const Context& context_;
    void initialize(const Context& context, std::uint32_t maxDraws, VkDescriptorSetLayout textures);

    VkDevice device_;
    VkDescriptorSetLayout emptyTextures_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout drawsLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    std::vector<std::unique_ptr<Page>> pages_;
    std::unique_ptr<UploadBuffer> daylight_, emptyStorage_;
    const UploadBuffer* parkBounds_ = nullptr;
    const UploadBuffer* skinJoints_ = nullptr;
    std::uint32_t stride_ = 0;
    std::uint32_t maxDraws_ = 0;
    std::size_t nextDraw_ = 0;
};

}
