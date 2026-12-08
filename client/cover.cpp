#include "cover.hpp"
#include "database.hpp"
#include <SDL_image.h>
#include <fstream>
#include <stdexcept>

namespace {
using surface = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;

// Check dimensions before SDL_image allocates a surface, including for covers from imported packs.
bool boundedImage(const std::vector<uint8_t>& b) {
    auto word = [&](size_t i) { return (unsigned(b[i]) << 8) | b[i+1]; };
    auto valid = [](unsigned n) { return n > 0 && n <= 4096; };
    if (b.size() >= 24 && b[0] == 0x89 && b[1] == 'P')
        return !word(16) && valid(word(18)) && !word(20) && valid(word(22));
    if (b.size() < 4 || word(0) != 0xffd8) return false;
    for (size_t i = 2; i + 3 < b.size() && b[i++] == 0xff;) {
        while (i < b.size() && b[i] == 0xff) ++i;
        if (i + 3 > b.size()) return false;
        const auto marker = b[i++];
        const auto length = word(i);
        if (length < 2 || length > b.size() - i || marker == 0xda) return false;
        if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 && marker != 0xcc)
            return length >= 8 && valid(word(i+3)) && valid(word(i+5));
        i += length;
    }
    return false;
}

surface decode(const std::vector<uint8_t>& bytes) {
    surface image(nullptr, SDL_FreeSurface);
    if (bytes.size() > game::max_cover_bytes || !boundedImage(bytes)) return image;
    auto* stream = SDL_RWFromConstMem(bytes.data(), static_cast<int>(bytes.size()));
    if (!stream) return image;
    if (IMG_isPNG(stream)) image.reset(IMG_LoadPNG_RW(stream));
    else if (IMG_isJPG(stream)) image.reset(IMG_LoadJPG_RW(stream));
    SDL_RWclose(stream);
    if (image && (image->w > 4096 || image->h > 4096)) image.reset();
    return image;
}
}

std::vector<uint8_t> readCover(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const auto size = input.tellg();
    if (size <= 0 || size > static_cast<std::streamoff>(game::max_cover_bytes))
        throw std::runtime_error("Choose a nonempty cover no larger than 16 MiB.");
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (!input.seekg(0).read(reinterpret_cast<char*>(bytes.data()), size) || !decode(bytes))
        throw std::runtime_error("Choose a valid PNG or JPEG up to 4096 x 4096.");
    return bytes;
}

cover_texture::cover_texture(const std::vector<uint8_t>& bytes) {
    auto image = decode(bytes);
    if (!image) return;
    surface pixels(SDL_ConvertSurfaceFormat(image.get(), SDL_PIXELFORMAT_RGBA32, 0), SDL_FreeSurface);
    if (!pixels) return;
    width = pixels->w;
    height = pixels->h;
    GLint previous;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels->pixels);
    glBindTexture(GL_TEXTURE_2D, previous);
}

cover_texture::~cover_texture() {
    if (id) glDeleteTextures(1, &id);
}
