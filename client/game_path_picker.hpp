#pragma once
#include <filesystem>
#include <memory>
#include <portable-file-dialogs.h>

class game_path_picker {
    std::unique_ptr<pfd::open_file> file;
    std::unique_ptr<pfd::select_folder> folder;
public:
    void start_cover () {
        if (!active()) {
            file = std::make_unique<pfd::open_file>("Choose game cover", ".",
                std::vector<std::string>{"PNG or JPEG images", "*.png *.jpg *.jpeg"});
        }
    }

    void start_pack () {
        if (!active()) {
            file = std::make_unique<pfd::open_file>("Import game pack", ".", std::vector<std::string>{"Game packs", "*.pack"});
        }
    }

    ~game_path_picker () {
        cancel();
    }

    bool active () const {
        return file || folder;
    }

    void start (bool single_file) {
        if (active()) {
            return;
        }
        if (single_file) {
            file = std::make_unique<pfd::open_file>("Pick a game executable", ".");
        } else {
            folder = std::make_unique<pfd::select_folder>("Pick a game folder", ".");
        }
    }

    std::filesystem::path poll () {
        if (file && file->ready(0)) {
            auto selection = file->result();
            file.reset();
            if (!selection.empty()) {
                return selection[0];
            }
        }
        if (folder && folder->ready(0)) {
            auto selection = folder->result();
            folder.reset();
            return selection;
        }
        return {};
    }

    void cancel () {
        if (file && !file->ready(0)) {
            file->kill();
        }
        if (folder && !folder->ready(0)) {
            folder->kill();
        }
        file.reset();
        folder.reset();
    }
};
