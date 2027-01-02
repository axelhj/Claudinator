#pragma once

#include "shader_archive.hpp"
#include "vulkan_context.hpp"

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>

namespace vk {

// One local file per installation. Cache I/O is optional. Vulkan owns the
// opaque driver payload and synchronizes its use by pipeline workers.
class StartupCache {
public:
    StartupCache(const Context& context,const std::filesystem::path& path)
        : device_(context.device()), path_(path) {
        if (path_.empty()) return;
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(context.physicalDevice(),&props);
        identity_={0x544f574e,1,props.vendorID,props.deviceID,props.driverVersion};
        std::memcpy(identity_.data()+5,props.pipelineCacheUUID,VK_UUID_SIZE);

        std::vector<std::byte> data;
        if (!load(data)) data.clear();
        VkPipelineCacheCreateInfo desc{};
        desc.sType=VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
        desc.initialDataSize=data.size();
        desc.pInitialData=data.empty() ? nullptr : data.data();
        if (vkCreatePipelineCache(device_,&desc,nullptr,&cache_)!=VK_SUCCESS) {
            desc.initialDataSize=0;
            desc.pInitialData=nullptr;
            if (vkCreatePipelineCache(device_,&desc,nullptr,&cache_)!=VK_SUCCESS) cache_=VK_NULL_HANDLE;
        } else reused_=!data.empty();
        current_=cache_;
        ProgramArchive::active=&programs_;
    }
    ~StartupCache() {
        ProgramArchive::active=nullptr;
        current_=VK_NULL_HANDLE;
        if (cache_) vkDestroyPipelineCache(device_,cache_,nullptr);
    }
    StartupCache(const StartupCache&)=delete;
    StartupCache& operator=(const StartupCache&)=delete;
    static VkPipelineCache pipelineCache() { return current_; }

    void save() const {
        if (path_.empty() || (reused_ && !programs_.changed())) return;
        std::size_t bytes=0;
        if (cache_ && (vkGetPipelineCacheData(device_,cache_,&bytes,nullptr)!=VK_SUCCESS || bytes>limit)) bytes=0;
        std::vector<std::byte> data(bytes);
        if (bytes && vkGetPipelineCacheData(device_,cache_,&bytes,data.data())!=VK_SUCCESS) return;
        data.resize(bytes);
        const std::uint64_t header[]{bytes,shaderChecksum(data)};
        auto temp=path_;
        temp+="."+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".tmp";
        std::ofstream file(temp,std::ios::binary);
        if (!file) return;
        file.write(reinterpret_cast<const char*>(identity_.data()),sizeof identity_);
        file.write(reinterpret_cast<const char*>(header),sizeof header);
        if (bytes) file.write(reinterpret_cast<const char*>(data.data()),std::streamsize(bytes));
        const bool ok=programs_.write(file);
        file.close();
        std::error_code ec;
        if (ok && file) {
            std::filesystem::rename(temp,path_,ec);
            if (!ec) return;
        }
        std::filesystem::remove(temp,ec);
    }

private:
    static constexpr std::size_t limit=256u<<20;
    inline static thread_local VkPipelineCache current_=VK_NULL_HANDLE;
    VkDevice device_;
    std::filesystem::path path_;
    VkPipelineCache cache_=VK_NULL_HANDLE;
    std::array<std::uint32_t,5+VK_UUID_SIZE/4> identity_{};
    ProgramArchive programs_;
    bool reused_=false;

    bool load(std::vector<std::byte>& data) {
        std::ifstream file(path_,std::ios::binary);
        decltype(identity_) id{};
        std::uint64_t header[2]{};
        if (!file.read(reinterpret_cast<char*>(id.data()),sizeof id) || id!=identity_ ||
            !file.read(reinterpret_cast<char*>(header),sizeof header) || header[0]>limit) return false;
        data.resize(header[0]);
        if (!data.empty() && (!file.read(reinterpret_cast<char*>(data.data()),std::streamsize(data.size())) ||
            shaderChecksum(data)!=header[1])) return false;
        return programs_.read(file);
    }
};

}
