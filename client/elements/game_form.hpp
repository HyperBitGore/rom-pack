#pragma once
#include "../game_path_picker.hpp"
#include "../cover.hpp"
#include "elements.hpp"
#include "item.hpp"
#include <filesystem>
#include <functional>
#include <imgui.h>

class game_form final : public item, public elements {
public:
    game_path_picker picker;
    game_path_picker cover_picker;
    std::vector<uint8_t> cover;
    std::string cover_status;
    std::filesystem::path executable;
    std::function<bool()> on_path_chosen;

    void render () override {
        ImGui::BeginDisabled(picker.active() || cover_picker.active());
        elements::render();
        ImGui::EndDisabled();
        if (auto path = cover_picker.poll(); !path.empty()) {
            try {
                cover = readCover(path);
                cover_status = "Cover: " + path.filename().string();
            } catch (const std::runtime_error& error) {
                cover_status = error.what();
            }
        }
        if (!cover_status.empty()) ImGui::TextUnformatted(cover_status.c_str());
        const auto selected_path = picker.poll();
        if (!selected_path.empty()) {
            executable = selected_path;
            if (on_path_chosen) {
                on_path_chosen();
            }
        }
    }
};
