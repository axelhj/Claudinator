#include "png.hpp"

#include <stb_image_write.h>

bool writeRgbPng(const std::string& path, int width, int height, const unsigned char* rgb) {
    return stbi_write_png(path.c_str(), width, height, 3, rgb, width * 3) != 0;
}
