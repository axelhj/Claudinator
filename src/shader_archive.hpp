#pragma once

#include "vulkan_shader.hpp"
#include <cstring>
#include <istream>
#include <map>
#include <ostream>
#include <span>
#include <string_view>

namespace vk {

// Cache linked pairs by their expanded source, including generated variants.
// This checksum is for invalidation and accidental damage to local cache files.
inline std::uint64_t shaderChecksum(std::span<const std::byte> bytes) {
    std::uint64_t h=bytes.size()+14695981039346656037ull;
    while (bytes.size()>=8) {
        std::uint64_t word;
        std::memcpy(&word,bytes.data(),8);
        h=(h^word)*1099511628211ull;
        bytes=bytes.subspan(8);
    }
    for (auto b:bytes) h=(h^std::uint64_t(b))*1099511628211ull;
    return h;
}

class ProgramArchive {
public:
    using Key=std::pair<std::uint64_t,std::uint64_t>;
    static Key key(std::string_view vertex,std::string_view fragment) {
        return {shaderChecksum(std::as_bytes(std::span(vertex))),
                shaderChecksum(std::as_bytes(std::span(fragment)))};
    }
    inline static thread_local ProgramArchive* active=nullptr;

    const ShaderProgram* lookup(Key k) const {
        const auto i=entries_.find(k);
        return i==entries_.end() ? nullptr : &i->second;
    }
    void add(Key k,const ShaderProgram& program) {
        entries_.insert_or_assign(k,program);
        changed_=true;
    }
    bool changed() const { return changed_; }
    std::size_t count() const { return entries_.size(); }

    bool read(std::istream& file) {
        std::uint64_t count=0;
        if (!file.read(reinterpret_cast<char*>(&count),8) || count>maxEntries) return false;
        decltype(entries_) entries;
        std::size_t remaining=32u<<20;
        for (std::size_t i=0;i<count;++i) {
            std::uint64_t header[5]{};
            if (!file.read(reinterpret_cast<char*>(header),sizeof header)) return false;
            const auto [v,f,n,m,checksum]=header;
            if (n<5 || m<5 || n>remaining/4 || m>remaining/4-n) return false;
            remaining-=4*(n+m);
            auto& p=entries[{v,f}];
            p.vertex.resize(n);
            p.fragment.resize(m);
            if (!file.read(reinterpret_cast<char*>(p.vertex.data()),std::streamsize(4*n)) ||
                !file.read(reinterpret_cast<char*>(p.fragment.data()),std::streamsize(4*m)) ||
                p.vertex[0]!=0x07230203 || p.fragment[0]!=0x07230203 || check({v,f},p)!=checksum) return false;
        }
        entries_=std::move(entries);
        changed_=false;
        return true;
    }
    bool write(std::ostream& file) const {
        if (entries_.size()>maxEntries) return false;
        const std::uint64_t count=entries_.size();
        file.write(reinterpret_cast<const char*>(&count),8);
        for (const auto& [k,p]:entries_) {
            const std::uint64_t header[]{k.first,k.second,p.vertex.size(),p.fragment.size(),check(k,p)};
            file.write(reinterpret_cast<const char*>(header),sizeof header);
            file.write(reinterpret_cast<const char*>(p.vertex.data()),std::streamsize(4*p.vertex.size()));
            file.write(reinterpret_cast<const char*>(p.fragment.data()),std::streamsize(4*p.fragment.size()));
        }
        return bool(file);
    }

private:
    static constexpr unsigned maxEntries=96;
    std::map<Key,ShaderProgram> entries_;
    bool changed_=false;
    static std::uint64_t check(Key k,const ShaderProgram& program) {
        return ((k.first*31+k.second)*31+shaderChecksum(std::as_bytes(std::span(program.vertex))))*31+
               shaderChecksum(std::as_bytes(std::span(program.fragment)));
    }
};

}
