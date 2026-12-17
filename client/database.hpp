#pragma once
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <atomic>
#include <lzma.h>

using file_progress_callback = std::function<void(const std::string&)>;

class game {
    private:
    public:
    bool single_file;
    std::filesystem::path executable;
    std::string name;
    std::string pre_executable_command;
    std::string post_executable_command;
    std::vector<uint8_t> cover;
    static constexpr size_t max_cover_bytes = 16 * 1024 * 1024;
    game (
        bool single_file,
        std::filesystem::path executable,
        std::string name,
        std::string post_executable_command = {},
        std::string pre_executable_command = {}
    ) {
        this->single_file = single_file;
        this->executable = executable;
        this->name = name;
        this->post_executable_command = post_executable_command;
        this->pre_executable_command = pre_executable_command;
    }
    virtual ~game () = default;
    virtual bool serialize (std::ostream& target);
};
struct file_store {
    std::string local;
    std::filesystem::path source;
    size_t offset;
};

class game_blob : public game {
    protected:
    public:
    explicit game_blob(const game& source) : game(source) {}
    using game::game;
    game_blob (
        bool single_file,
        std::filesystem::path executable,
        std::string name,
        std::string post_executable_command = {},
        std::string pre_executable_command = {}
    ) : game(single_file, executable, name, post_executable_command, pre_executable_command) {
    }
    std::vector<file_store> files;
    std::vector<uint8_t> data;
    size_t size = 0;
    bool serialize (std::ostream& target) override;
};

class game_blob_lzma : public game_blob {
    public:
    explicit game_blob_lzma(const game& source) : game_blob(source) {}
    bool serialize (std::ostream& target) override;
};

class category {
    private:
    std::unordered_map<std::string, game*> games;
    std::string name;
    public:
    category (std::string name) {
        this->name = name;
    }
    ~category () = default;
    std::string getName () const {
        return name;
    }
    void setName (std::string value) { name = std::move(value); }
    void addGame (game* game);
    void removeGame (std::string name);
    std::vector<game*> getGames() const;
    bool gameExists (std::string name) const;
};

// singleton
class game_db {
    private:
    game_db () {};
    game_db (const game_db& c) = delete;
    game_db& operator=(const game_db& c) = delete;
    game_db (game_db&& c) = delete;
    game_db& operator=(game_db&& c) = delete;

    std::vector<std::unique_ptr<game>> games;
    std::unordered_map<std::string, game*> game_map;
    std::vector<category> categories;
    std::atomic<float> load_percent{0.0f};
    bool categoryNameAvailable (const std::string& name) const;
    void removeFromCategories (const game& game);
    void assignCategories (game* game, const std::vector<bool>& selected);
    void save(std::string file_name, const file_progress_callback& on_file = {});
    void addGameBlob (
        const game& source,
        std::vector<std::string> categories,
        const std::function<void(size_t)>& on_read,
        bool compress,
        const file_progress_callback& on_file
        );
    void loadPack (std::filesystem::path path, const file_progress_callback& on_file = {});
    public:
    static game_db& instance () {
        static game_db cur_p;
        return cur_p;
    }
    void load ();
    float getLoadPercent () const {
        return load_percent.load();
    }
    void importPack (
        const std::filesystem::path& path,
        std::atomic<float>* progress = nullptr,
        const file_progress_callback& on_file = {}
    );
    void save ();
    const std::vector<std::unique_ptr<game>>& get_games () const {
        return games;
    }
    void addGame (
        bool single_file,
        std::filesystem::path executable,
        std::string name,
        std::string post_executable_command,
        std::string pre_executable_command,
        const std::vector<bool>& selected,
        std::vector<uint8_t> cover = {}
    );
    bool addCategory (std::string name);
    bool renameCategory (size_t index, std::string name);
    void removeCategory (size_t index);
    void editGame (std::string old_name, game updated_game, const std::vector<bool>& selected);
    void removeGame (std::string name);
    std::vector<std::string> getCategories (const std::string game_name) const;
    std::vector<std::string> getCategoryNames () const;
    void addGameToCategory (std::string category_name, game* game);
    void removeGameFromCategory (std::string category_name, const game& game);
    const std::vector<category>& getCategories () const {
        return categories;
    }
    game* getGame (std::string name) {
        auto it = game_map.find(name);
        return (it != game_map.end()) ? it->second : nullptr;
    }
    static void exportPack (const std::vector<game*>& games, std::vector<category> categories, const std::string pack_name,
                            std::atomic<float>* progress = nullptr, bool compress = false,
                            const file_progress_callback& on_file = {});
    static void exportPackStreaming (const std::vector<game*>& games, std::vector<category> categories, const std::string pack_name,
                            std::atomic<float>* progress = nullptr, bool compress = false,
                            const file_progress_callback& on_file = {});
};