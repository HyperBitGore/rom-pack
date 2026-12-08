#pragma once
#include <SDL_opengl.h>
#include <cstdint>
#include <filesystem>
#include <vector>

std::vector<uint8_t> readCover(const std::filesystem::path& path);

class cover_texture {
public:
    GLuint id = 0;
    int width = 0, height = 0;
    explicit cover_texture(const std::vector<uint8_t>& bytes);
    ~cover_texture();
    cover_texture(const cover_texture&) = delete;
    cover_texture& operator=(const cover_texture&) = delete;
};
