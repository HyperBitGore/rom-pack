#include "database.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <lzma.h>
#include <memory>
#include <stdexcept>
#include <thread>
#include <type_traits>

const std::string packId = "ROMPACK";

namespace {
template <typename T>
void appendValue (std::vector<uint8_t>& output, const T& value) {
    static_assert(std::is_trivially_copyable_v<T>);
    const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
    output.insert(output.end(), bytes, bytes + sizeof(value));
}

void appendString (std::vector<uint8_t>& output, const std::string& value) {
    const size_t size = value.size();
    appendValue(output, size);
    output.insert(output.end(), value.begin(), value.end());
}
}
enum class block_type { GAME = 0, BLOB = 1, GAME_COVER = 2, BLOB_COVER = 3, COMPRESSED_BLOB = 4, COMPRESSED_BLOB_COVER = 5};
void game_db::loadPack (std::filesystem::path path, const file_progress_callback& on_file) {
     std::ifstream file;
    file.open(path, std::ios::binary);
    load_percent.store(0.0f);
    if (!file) {
        throw std::runtime_error("Can't open rom.pack file!");
    }
    std::string tag(packId.size(), '\0');
    file.read(tag.data(), tag.size());
    if (!file || tag != packId) {
        throw std::runtime_error("Not a rom.pack file!");
    }
    auto ensureAvailable = [&](size_t size) {
        const auto current = file.tellg();
        file.seekg(0, std::ios::end);
        const auto end = file.tellg();
        file.seekg(current);
        if (current < 0 || end < current ||
            size > static_cast<size_t>(end - current) ||
            size > static_cast<size_t>(std::numeric_limits<std::streamsize>::max())) {
            throw std::runtime_error("Invalid rom.pack file!");
        }
    };
    auto readValue = [&]<typename T>() {
        T value{};
        file.read(reinterpret_cast<char*>(&value), sizeof(value));
        if (!file) {
            throw std::runtime_error("Invalid rom.pack file!");
        }
        return value;
    };
    auto readBytes = [&](size_t size) {
        ensureAvailable(size);
        std::vector<uint8_t> value(size);
        file.read(reinterpret_cast<char*>(value.data()), static_cast<std::streamsize>(size));
        if (!file) {
            throw std::runtime_error("Invalid rom.pack file!");
        }
        return value;
    };
    auto readLengthEncodedString = [&]() {
        const size_t size = readValue.operator()<size_t>();
        const auto bytes = readBytes(size);
        return std::string(bytes.begin(), bytes.end());
    };
    const size_t game_count = readValue.operator()<size_t>();
    ensureAvailable(game_count);
    games.clear();
    game_map.clear();
    games.reserve(game_count);
    for (size_t i = 0; i < game_count; i++) {
        const uint32_t raw_type = readValue.operator()<uint32_t>();
        const block_type type = static_cast<block_type>(raw_type);
        const auto single_file = readValue.operator()<uint8_t>();
        if (single_file > 1) {
            throw std::runtime_error("Invalid game file mode!");
        }
        std::string executable = readLengthEncodedString();
        std::string name = readLengthEncodedString();
        if (on_file) on_file(name);
        std::string post_executable_command = readLengthEncodedString();
        std::string pre_executable_command = readLengthEncodedString();
        std::vector<uint8_t> cover;
        if (type == block_type::GAME_COVER ||
            type == block_type::BLOB_COVER ||
            type == block_type::COMPRESSED_BLOB_COVER) {
            const auto size = readValue.operator()<size_t>();
            if (size > game::max_cover_bytes) throw std::runtime_error("Game cover is too large!");
            cover = readBytes(size);
        }
        if (type == block_type::GAME || type == block_type::GAME_COVER) {
            games.emplace_back(std::make_unique<game>(
                single_file,
                std::move(executable),
                std::move(name),
                std::move(post_executable_command),
                std::move(pre_executable_command)
            ));
        } else if (type == block_type::BLOB ||
                   type == block_type::BLOB_COVER ||
                   type == block_type::COMPRESSED_BLOB ||
                   type == block_type::COMPRESSED_BLOB_COVER) {
            auto blob = std::make_unique<game_blob>(
                single_file,
                std::move(executable),
                std::move(name),
                std::move(post_executable_command),
                std::move(pre_executable_command)
            );
            const size_t file_count = readValue.operator()<size_t>();
            ensureAvailable(file_count);
            blob->files.reserve(file_count);
            for (size_t j = 0; j < file_count; j++) {
                auto name = readLengthEncodedString();
                blob->files.push_back({
                 std::move(name),
                 {},
                 readValue.operator()<size_t>()
                });
            }
            const bool compressed =
                type == block_type::COMPRESSED_BLOB ||
                type == block_type::COMPRESSED_BLOB_COVER;
            if (!compressed) {
                blob->data = readBytes(readValue.operator()<size_t>());
                blob->size = blob->data.size();
            } else {
                const size_t uncompressed_size = readValue.operator()<size_t>();
                const auto compressed_data = readBytes(readValue.operator()<size_t>());
                blob->data.resize(uncompressed_size);
                blob->size = uncompressed_size;
                lzma_mt options{};
                options.threads = std::max(1u, std::thread::hardware_concurrency());
                options.memlimit_threading = lzma_physmem() / 4;
                options.memlimit_stop = UINT64_MAX;
                lzma_stream stream = LZMA_STREAM_INIT;
                auto result = lzma_stream_decoder_mt(&stream, &options);
                stream.next_in = compressed_data.data();
                stream.avail_in = compressed_data.size();
                stream.next_out = blob->data.data();
                stream.avail_out = blob->data.size();
                while (result == LZMA_OK) {
                    result = lzma_code(&stream, LZMA_FINISH);
                }
                const bool valid = result == LZMA_STREAM_END &&
                                   stream.avail_in == 0 && stream.avail_out == 0;
                lzma_end(&stream);
                if (!valid) {
                    throw std::runtime_error("Invalid compressed game blob!");
                }
            }
            games.emplace_back(std::move(blob));
        } else {
            throw std::runtime_error("Invalid game type in rom.pack file!");
        }
        games.back()->cover = std::move(cover);
        game_map.emplace(games.back()->name, games.back().get());
        // Reserve one work unit for categories; only successful loads reach 100%.
        load_percent.store(100.0 * (i + 1) / (static_cast<double>(game_count) + 1.0));
    }
    const size_t category_count = readValue.operator()<size_t>();
    ensureAvailable(category_count);
    categories.clear();
    categories.reserve(category_count);
    for (size_t i = 0; i < category_count; i++) {
        category& current = categories.emplace_back(readLengthEncodedString());
        const size_t category_game_count = readValue.operator()<size_t>();
        for (size_t j = 0; j < category_game_count; j++) {
            std::string game_name = readLengthEncodedString();
            bool found = false;
            for (const auto& current_game : games) {
                if (current_game->name == game_name) {
                    current.addGame(current_game.get());
                    found = true;
                    break;
                }
            }
            if (!found) {
                throw std::runtime_error("Invalid rom.pack file!");
            }
        }
    }
    file.close();
    load_percent.store(100.0f);
}

namespace {
void extractGame (game_blob& blob, const std::filesystem::path& root,
                  std::vector<std::filesystem::path>& created,
                  const file_progress_callback& on_file) {
    namespace fs = std::filesystem;
    if ((blob.single_file && blob.files.size() != 1) ||
        (blob.files.empty() ? blob.size != 0 : blob.files.front().offset != 0)) {
        throw std::runtime_error("Invalid game file table!");
    }
    auto source = blob.executable.lexically_normal();
    if (!source.has_filename()) source = source.parent_path();
    fs::path name = blob.single_file ? fs::path(blob.files.front().local) : source.filename();
    if (!blob.single_file && (name.empty() || name == ".")) name = blob.name;
    if (name.empty() || name != name.filename() || name == "." || name == ".." ||
        name.string().find('\0') != std::string::npos || name.string().find_first_of("\\:") != std::string::npos) {
        throw std::runtime_error("Invalid packed game name!");
    }
    blob.executable = root / name;
    auto owned_path = blob.executable;
    if (!blob.single_file) {
        if (!fs::create_directory(blob.executable)) {
            throw std::runtime_error("Game folder already exists: " + blob.executable.string());
        }
        created.push_back(std::move(owned_path));
    }
    for (size_t i = 0; i < blob.files.size(); ++i) {
        const auto& entry = blob.files[i];
        const auto end = i + 1 == blob.files.size() ? blob.size : blob.files[i + 1].offset;
        fs::path relative{entry.local};
        if (relative.has_root_path() || !relative.has_filename() ||
            entry.local.find('\0') != std::string::npos ||
            entry.local.find_first_of("\\:") != std::string::npos ||
            std::ranges::find(relative, "..") != relative.end() ||
            entry.offset > end || end > blob.size) {
            throw std::runtime_error("Invalid packed game file!");
        }
        auto output = blob.single_file ? blob.executable : blob.executable / relative;
        if (on_file) on_file(output.string());
        fs::create_directories(output.parent_path());
        std::ofstream file(output, std::ios::binary | std::ios::noreplace);
        if (!file) {
            throw std::runtime_error("Cannot create game file without overwriting: " + output.string());
        }
        if (blob.single_file) created.push_back(std::move(owned_path));
        file.exceptions(std::ios::badbit | std::ios::failbit);
        if (end != entry.offset) {
            file.write(
                reinterpret_cast<const char*>(blob.data.data() + entry.offset),
                end - entry.offset
            );
        }
        file.close();
        if (blob.single_file) {
            fs::permissions(output, fs::perms::owner_exec, fs::perm_options::add);
        }
    }
}
}

void game_db::importPack (
    const std::filesystem::path& path,
    std::atomic<float>* progress,
    const file_progress_callback& on_file
) {
    namespace fs = std::filesystem;
    if (progress) progress->store(0.0f);
    game_db incoming;
    incoming.loadPack(path, on_file);
    if (progress) progress->store(25.0f);

    auto merged_categories = categories;
    decltype(game_map) merged_index;
    for (const auto& entry : games) {
        merged_index.emplace(entry->name, entry.get());
    }
    const auto old_count = games.size();
    const auto root = fs::absolute("pack_games");
    fs::create_directory(root);
    if (!fs::is_directory(fs::symlink_status(root))) {
        throw std::runtime_error("pack_games must be a local directory!");
    }
    std::vector<fs::path> created;
    created.reserve(incoming.games.size());
    fs::path directory;
    for (size_t n = 1; ; ++n) {
        directory = fs::absolute(".pack-import-" + std::to_string(n));
        if (fs::create_directory(directory)) break;
    }
    try {
        size_t completed = 0;
        for (auto& entry : incoming.games) {
            if (progress) progress->store(25.0f + 50.0f * completed++ / incoming.games.size());
            if (merged_index.contains(entry->name)) continue;
            if (auto* blob = dynamic_cast<game_blob*>(entry.get())) {
                extractGame(*blob, root, created, on_file);
                games.push_back(std::make_unique<game>(*blob));
            } else {
                games.push_back(std::move(entry));
            }
            merged_index.emplace(games.back()->name, games.back().get());
        }
        for (const auto& cat : incoming.categories) {
            auto it = std::ranges::find(merged_categories, cat.getName(), &category::getName);
            auto& target = it == merged_categories.end() ? merged_categories.emplace_back(cat.getName()) : *it;
            for (auto* member : cat.getGames()) {
                target.addGame(merged_index.at(member->name));
            }
        }
        categories.swap(merged_categories);
        try {
            if (progress) progress->store(75.0f);
            auto staged = directory / "library.tmp";
            save(staged.string(), on_file);
            fs::rename(staged, "rom.pack");
        } catch (...) {
            categories.swap(merged_categories);
            throw;
        }
    } catch (...) {
        games.resize(old_count);
        std::error_code ignored;
        for (const auto& owned : created) fs::remove_all(owned, ignored);
        fs::remove_all(directory, ignored);
        throw;
    }
    game_map.swap(merged_index);
    std::error_code ignored;
    fs::remove(directory, ignored);
    if (progress) progress->store(100.0f);
}

void game_db::load () {
   loadPack("rom.pack");
}
void game_db::save(std::string file_name, const file_progress_callback& on_file) {
    std::ofstream file;
    file.open(file_name, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Can't open rom.pack file!");
    }
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file.write(packId.c_str(), packId.size());
    size_t s = games.size();
    file.write(reinterpret_cast<const char*>(&s), sizeof(s));
    for (const auto& i : games) {
        if (on_file) on_file(i->executable.string());
        bool suc = i->serialize(file);
        if (on_file && suc) on_file(file_name);
    }
    s = categories.size();
    file.write(reinterpret_cast<const char*>(&s), sizeof(s));
    for (auto& i : categories) {
        std::vector<game*> cat = i.getGames();
        std::string name = i.getName();
        s = name.size();
        file.write(reinterpret_cast<const char*>(&s), sizeof(s));
        file.write(name.c_str(), name.size());
        s = cat.size();
        file.write(reinterpret_cast<const char*>(&s), sizeof(s));
        for (const game* j : cat) {
            s = j->name.size();
            file.write(reinterpret_cast<const char*>(&s), sizeof(s));
            file.write(j->name.c_str(), j->name.size());
        }
    }
    file.close();
}

void game_db::save () {
   save("rom.pack");
}

void game_db::addGame (
    bool single_file,
    std::filesystem::path executable,
    std::string name,
    std::string post_executable_command,
    std::string pre_executable_command,
    const std::vector<bool>& selected,
    std::vector<uint8_t> cover
) {
    auto g = std::make_unique<game>(
        single_file,
        std::move(executable),
        std::move(name),
        std::move(post_executable_command),
        std::move(pre_executable_command)
    );
    g->cover = std::move(cover);
    game_map.insert({g->name, g.get()});
    games.emplace_back(std::move(g));
    assignCategories(games.back().get(), selected);
    save();
}

bool game_db::categoryNameAvailable (const std::string& name) const {
    return name.find_first_not_of(" \t\r\n") != std::string::npos &&
        std::ranges::find(categories, name, &category::getName) == categories.end();
}

bool game_db::addCategory (std::string name) {
    if (!categoryNameAvailable(name)) return false;
    categories.emplace_back(std::move(name));
    save();
    return true;
}

bool game_db::renameCategory (size_t index, std::string name) {
    auto& cat = categories.at(index);
    if (cat.getName() == name) return true;
    if (!categoryNameAvailable(name)) return false;
    cat.setName(std::move(name));
    save();
    return true;
}

void game_db::removeCategory (size_t index) {
    if (index >= categories.size()) return;
    categories.erase(categories.begin() + index);
    save();
}

void game_db::editGame (
    std::string old_name,
    game updated_game,
    const std::vector<bool>& selected
) {
    auto it = game_map.find(old_name);
    if (it != game_map.end()) {
        auto current = it->second;
        removeFromCategories(*current);
        *current = std::move(updated_game);
        assignCategories(current, selected);
        save();
    }
}

void game_db::removeGame (std::string name) {
    for (size_t i = 0; i < games.size(); i++) {
        if (name == games[i]->name) {
            removeFromCategories(*games[i]);
            games.erase(games.begin() + i);
            save();
            return;
        }
    }
}

void game_db::removeFromCategories (const game& game) {
    for (auto& i : categories) {
        i.removeGame(game.name);
    }
}

void game_db::assignCategories (game* game, const std::vector<bool>& selected) {
    for (size_t i = 0; i < categories.size() && i < selected.size(); ++i) {
        if (selected[i]) {
            categories[i].addGame(game);
        }
    }
}

std::vector<std::string> game_db::getCategories (const std::string game_name) const {
    std::vector<std::string> r;
    for (auto& i : categories) {
        if (i.gameExists(game_name)) {
            r.push_back(i.getName());
        }
    }
    return r;
}

std::vector<std::string> game_db::getCategoryNames () const {
    std::vector<std::string> r;
    for (auto& i : categories) {
        r.push_back(i.getName());
    }
    return r;
}

void game_db::addGameToCategory (std::string category_name, game* game) {
    for (auto& i : categories) {
        if (i.getName() == category_name) {
            i.addGame(game);
            save();
            return;
        }
    }
}

void game_db::removeGameFromCategory (std::string category_name, const game& game) {
    for (auto& i : categories) {
        if (i.getName() == category_name) {
            i.removeGame(game.name);
            save();
            return;
        }
    }
}

void category::addGame (game* game) {
    games.insert({game->name, game});
}
void category::removeGame (std::string name) {
    games.erase(name);
}
std::vector<game*> category::getGames() const {
    std::vector<game*> ret;
    for (auto& i : games) {
        ret.push_back(i.second);
    }
    return ret;
}
bool category::gameExists (std::string name) const {
    auto it = games.find(name);
    return it != games.end();
}

static std::vector<uint8_t> serializeGame(const game& entry, uint32_t type) {
    std::vector<uint8_t> out;
    appendValue(out, type);
    appendValue(out, entry.single_file);
    appendString(out, entry.executable.string());
    appendString(out, entry.name);
    appendString(out, entry.post_executable_command);
    appendString(out, entry.pre_executable_command);
    if (!entry.cover.empty()) {
        appendValue(out, entry.cover.size());
        out.insert(out.end(), entry.cover.begin(), entry.cover.end());
    }
    return out;
}

bool game::serialize (std::ostream& target) {
    uint32_t type = 0;
    if (!this->cover.empty()) {
        type = 2;
    }
    auto ser = serializeGame(*this, type);
    target.write(reinterpret_cast<const char*>(ser.data()), ser.size());
    return true;
}

bool game_blob::serialize (std::ostream& target) {
    uint32_t type = 1;
    if (!this->cover.empty()) {
        type = 3;
    }
    auto out = serializeGame(*this, type);
    const size_t file_count = files.size();
    appendValue(out, file_count);
    for (auto& i : files) {
        appendString(out, i.local);
        appendValue(out, i.offset);
    }
    appendValue(out, size);
    target.write(reinterpret_cast<const char*>(out.data()), out.size());
    // read files in chunks and output to stream target
    for (auto& i : files) {
        std::ifstream file;
        file.open(i.source, std::ios::binary);
        if (!file) {
            throw std::runtime_error("Failed to open blob file!");
            return false;
        }
        std::array<char, 64 * 1024> buffer;
        while (file) {
            file.read(buffer.data(), buffer.size());
            const auto count = file.gcount();
            target.write(reinterpret_cast<const char*>(buffer.data()), count);
        }
        file.close();
    }
    return true;
}

bool game_blob_lzma::serialize (std::ostream& target) {
    uint32_t type = static_cast<uint32_t>(block_type::COMPRESSED_BLOB);
    if (!this->cover.empty()) {
        type = static_cast<uint32_t>(block_type::COMPRESSED_BLOB_COVER);
    }
    auto out = serializeGame(*this, type);
    const size_t file_count = files.size();
    appendValue(out, file_count);
    for (auto& i : files) {
        appendString(out, i.local);
        appendValue(out, i.offset);
    }

    lzma_mt options{};
    options.threads = std::max(1u, std::thread::hardware_concurrency());
    options.block_size = 16 * 1024 * 1024;
    options.timeout = 100;
    options.preset = 6;
    options.check = LZMA_CHECK_CRC64;

    lzma_stream stream = LZMA_STREAM_INIT;
    if (lzma_stream_encoder_mt(&stream, &options) != LZMA_OK) {
        throw std::runtime_error("LZMA compression failed!");
    }
    std::array<uint8_t, 1024 * 1024> output_buffer;
    std::array<uint8_t, 1024 * 1024> read_buffer;
    lzma_ret result = LZMA_OK;
    auto addFile = [&] (std::filesystem::path path) {
        std::ifstream file;
        file.open(path, std::ios::binary);
        if (!file) {
            lzma_end(&stream);
            throw std::runtime_error("Failed to open a lzma blob file!");
        }
        for (;;) {
            file.read(reinterpret_cast<char*>(read_buffer.data()), read_buffer.size());
            const std::streamsize bytes_read = file.gcount();
            if (bytes_read > 0) {
                stream.next_in = read_buffer.data();
                stream.avail_in = static_cast<size_t>(bytes_read);
                while (stream.avail_in != 0) {
                    stream.next_out = output_buffer.data();
                    stream.avail_out = output_buffer.size();
                    result = lzma_code(&stream, LZMA_RUN);
                    if (result != LZMA_OK) {
                        lzma_end(&stream);
                        throw std::runtime_error("LZMA compression failed!");
                    }
                    target.write(
                        reinterpret_cast<const char*>(output_buffer.data()),
                        output_buffer.size() - stream.avail_out
                    );
                }
            }
            if (file.eof()) break;
            if (file.bad() || !file) {
                lzma_end(&stream);
                throw std::runtime_error("Failed to read a lzma blob file!");
            }
        }
        file.close();
    };
    const size_t data_size = this->size;
    appendValue(out, data_size);
    target.write(reinterpret_cast<const char*>(out.data()), out.size());
    std::streampos comp_pos = target.tellp();
    size_t compressed_size = 0;
    target.write(reinterpret_cast<const char*>(&compressed_size), sizeof(compressed_size));
    const auto data_pos = target.tellp();
    for (auto& i : files) {
        addFile(i.source);
    }

    do {
        stream.next_in = nullptr;
        stream.avail_in = 0;
        stream.next_out = output_buffer.data();
        stream.avail_out = output_buffer.size();
        result = lzma_code(&stream, LZMA_FINISH);
        target.write(
            reinterpret_cast<const char*>(output_buffer.data()),
            output_buffer.size() - stream.avail_out
        );
    } while (result == LZMA_OK);

    lzma_end(&stream);
    if (result != LZMA_STREAM_END) {
        throw std::runtime_error("LZMA compression failed!");
    }

    const auto end_pos = target.tellp();
    compressed_size = static_cast<size_t>(end_pos - data_pos);
    target.seekp(comp_pos);
    target.write(reinterpret_cast<const char*>(&compressed_size),
             sizeof(compressed_size));
    target.seekp(end_pos);
    return true;
}

void game_db::addGameBlob (
    const game& source,
    std::vector<std::string> categories,
    const std::function<void(size_t)>& on_read,
    bool compress,
    const file_progress_callback& on_file)
{
    std::unique_ptr<game_blob> blob;
    if (compress) {
        blob = std::make_unique<game_blob_lzma>(source);
    } else {
        blob = std::make_unique<game_blob>(source);
    }
    const auto& executable = source.executable;
    auto addFile = [&](const std::filesystem::path& source, std::string stored_path) {
        if (on_file) on_file(source.string());
        blob->files.push_back({std::move(stored_path), source, blob->size});
        size_t size = std::filesystem::file_size(source);
        blob->size += size;
    };

    std::error_code error;
    if (source.single_file) {
        if (!std::filesystem::is_regular_file(executable, error) || error) {
            throw std::runtime_error("Game executable is not a regular file: " + executable.string());
        }
        addFile(executable, executable.filename().generic_string());
    } else {
        if (!std::filesystem::is_directory(executable, error) || error) {
            throw std::runtime_error("Game path is not a directory: " + executable.string());
        }
        for (const auto& entry : std::filesystem::recursive_directory_iterator(executable)) {
            if (entry.is_regular_file()) {
                addFile(
                    entry.path(),
                    std::filesystem::relative(entry.path(), executable).generic_string()
                );
            }
        }
    }

    game_blob* stored_game = blob.get();
    games.push_back(std::move(blob));
    for (const std::string& category_name : categories) {
        for (category& category : this->categories) {
            if (category.getName() == category_name) {
                category.addGame(stored_game);
                break;
            }
        }
    }
}

void game_db::exportPack (const std::vector<game*>& games,  std::vector<category> categories, const std::string pack_name,
                         std::atomic<float>* progress, bool compress,
                         const file_progress_callback& on_file) {
    if (progress) progress->store(0.0f);
    long double total_bytes = 0;
    long double completed_bytes = 0;
    std::function<void(size_t)> on_read;
    if (progress) {
        for (const auto* game : games) {
            if (game->single_file) {
                total_bytes += std::filesystem::file_size(game->executable);
            } else {
                for (const auto& entry : std::filesystem::recursive_directory_iterator(game->executable)) {
                    if (entry.is_regular_file()) total_bytes += entry.file_size();
                }
            }
        }
        on_read = [&](size_t count) {
            completed_bytes += count;
            if (total_bytes > 0) {
                // Only successful saving may report 100%, even if source files grow.
                progress->store(static_cast<float>(std::min(99.0L, 100.0L * completed_bytes / total_bytes)));
            }
        };
    }
    game_db db;
    for (auto& i : categories) {
        db.categories.emplace_back(i.getName());
    }
    for (auto& i : games) {
        std::vector<std::string> selected_categories;
        for (auto& j : categories) {
            if (j.gameExists(i->name)) {
                selected_categories.push_back(j.getName());
            }
        }
        db.addGameBlob(*i, std::move(selected_categories), on_read, compress, on_file);
    }
    db.save(pack_name, on_file);
    if (progress) progress->store(100.0f);
}
/*
void game_db::exportPackStreaming (const std::vector<game*>& games, std::vector<category> categories, const std::string pack_name,
                            std::atomic<float>* progress, bool compress,
                            const file_progress_callback& on_file) {
    if (progress) progress->store(0.0f);
    long double total_bytes = 0;
    long double completed_bytes = 0;
    std::function<void(size_t)> on_read;
    if (progress) {
        for (const auto* game : games) {
            if (game->single_file) {
                total_bytes += std::filesystem::file_size(game->executable);
            } else {
                for (const auto& entry : std::filesystem::recursive_directory_iterator(game->executable)) {
                    if (entry.is_regular_file()) total_bytes += entry.file_size();
                }
            }
        }
        on_read = [&](size_t count) {
            completed_bytes += count;
            if (total_bytes > 0) {
                // Only successful saving may report 100%, even if source files grow.
                progress->store(static_cast<float>(std::min(99.0L, 100.0L * completed_bytes / total_bytes)));
            }
        };
    }
    // do the saving ourselves
    std::ofstream file;
    file.open(pack_name, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Can't open rom.pack file!");
    }
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file.write(packId.c_str(), packId.size());
    size_t s = games.size();
    file.write(reinterpret_cast<const char*>(&s), sizeof(s));
    for (const auto& i : games) {
        if (on_file) on_file(i->executable.string());
        // stream file into pack
        uint32_t type = 1;
        if (!i->cover.empty()) {
            type = 3;
        }
        auto out = serializeGame(*i, type);
        // get file list and append offsets and paths
        std::vector<std::pair<std::string, size_t>> files;


        const size_t file_count = files.size();
        appendValue(out, file_count);
        for (const auto& [path, offset] : files) {
            appendString(out, path);
            appendValue(out, offset);
        }
        if (on_file) on_file(pack_name);
    }


    file.close();
}*/