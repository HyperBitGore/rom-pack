#include "database.hpp"
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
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

void game_db::loadPack (std::filesystem::path path) {
     std::ifstream file;
    file.open(path, std::ios::binary);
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
    games.clear();
    games.reserve(game_count);
    for (size_t i = 0; i < game_count; i++) {
        const uint32_t type = readValue.operator()<uint32_t>();
        const bool single_file = readValue.operator()<bool>();
        std::string executable = readLengthEncodedString();
        std::string name = readLengthEncodedString();
        std::string post_executable_command = readLengthEncodedString();
        std::string pre_executable_command = readLengthEncodedString();
        if (type == 0) {
            games.emplace_back(std::make_unique<game>(
                single_file,
                std::move(executable),
                std::move(name),
                std::move(post_executable_command),
                std::move(pre_executable_command)
            ));
        } else if (type == 1) {
            auto blob = std::make_unique<game_blob>(
                single_file,
                std::move(executable),
                std::move(name),
                std::move(post_executable_command),
                std::move(pre_executable_command)
            );
            const size_t file_count = readValue.operator()<size_t>();
            blob->files.reserve(file_count);
            for (size_t j = 0; j < file_count; j++) {
                blob->files.emplace_back(
                    readLengthEncodedString(),
                    readValue.operator()<size_t>()
                );
            }
            blob->data = readBytes(readValue.operator()<size_t>());
            games.emplace_back(std::move(blob));
        } else {
            throw std::runtime_error("Invalid game type in rom.pack file!");
        }
    }
    const size_t category_count = readValue.operator()<size_t>();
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
}

void game_db::load () {
   loadPack("rom.pack");
}
void game_db::save(std::string file_name) {
     std::ofstream file;
    file.open(file_name, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Can't open rom.pack file!");
    }
    file.write(packId.c_str(), packId.size());
    size_t s = games.size();
    file.write(reinterpret_cast<const char*>(&s), sizeof(s));
    for (const auto& i : games) {
        const std::vector<uint8_t> serialized = i->serialize();
        file.write(
            reinterpret_cast<const char*>(serialized.data()),
            serialized.size()
        );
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
    const std::vector<bool>& selected
) {
    auto g = std::make_unique<game>(
        single_file,
        std::move(executable),
        std::move(name),
        std::move(post_executable_command),
        std::move(pre_executable_command)
    );
    game_map.insert({g->name, g.get()});
    games.emplace_back(std::move(g));
    assignCategories(games.back().get(), selected);
    save();
}

void game_db::addCategory (std::string name) {
    categories.emplace_back(std::move(name));
    save();
}

void game_db::removeCategory (std::string name) {
    for (size_t i = 0; i < categories.size(); i++) {
        if (categories[i].getName() == name) {
            categories.erase(categories.begin() + i);
            save();
            return;
        }
    }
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

std::vector<uint8_t> game::serialize () {
    std::vector<uint8_t> out;
    appendValue(out, (uint32_t)0);
    appendValue(out, single_file);
    appendString(out, executable.string());
    appendString(out, name);
    appendString(out, post_executable_command);
    appendString(out, pre_executable_command);
    return out;
}

std::vector<uint8_t> game_blob::serialize () {
    std::vector<uint8_t> out;
    appendValue(out, (uint32_t)1);
    appendValue(out, single_file);
    appendString(out, executable.string());
    appendString(out, name);
    appendString(out, post_executable_command);
    appendString(out, pre_executable_command);
    const size_t file_count = files.size();
    appendValue(out, file_count);
    for (const auto& [path, offset] : files) {
        appendString(out, path);
        appendValue(out, offset);
    }
    const size_t data_size = data.size();
    appendValue(out, data_size);
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

void game_db::addGameBlob (
    bool single_file,
    std::filesystem::path executable,
    std::string name,
    std::string post_executable_command,
    std::string pre_executable_command,
    std::vector<std::string> categories) 
{
    std::unique_ptr<game_blob> blob = std::make_unique<game_blob>(single_file, executable, name, post_executable_command, pre_executable_command);
    auto addFile = [&](const std::filesystem::path& source, std::string stored_path) {
        std::ifstream input(source, std::ios::binary);
        if (!input) {
            throw std::runtime_error("Can't open game file: " + source.string());
        }
        std::vector<char> contents(
            (std::istreambuf_iterator<char>(input)),
            std::istreambuf_iterator<char>()
        );
        if (input.bad()) {
            throw std::runtime_error("Can't read game file: " + source.string());
        }
        blob->files.emplace_back(std::move(stored_path), blob->data.size());
        blob->data.insert(blob->data.end(), contents.begin(), contents.end());
    };

    std::error_code error;
    if (single_file) {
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

void game_db::exportPack (const std::vector<game*>& games,  std::vector<category> categories, const std::string pack_name) {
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
        db.addGameBlob(i->single_file, i->executable, i->name, i->post_executable_command, i->pre_executable_command, std::move(selected_categories));
    }
    db.save(pack_name);
}