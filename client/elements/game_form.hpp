#pragma once
#include "../game_path_picker.hpp"
#include "elements.hpp"
#include "item.hpp"
#include <filesystem>
#include <functional>
#include <imgui.h>

class game_form final : public item, public elements {
public:
    game_path_picker picker;
    std::filesystem::path executable;
    std::function<bool()> on_path_chosen;

    void render () override {
        ImGui::BeginDisabled(picker.active());
        elements::render();
        ImGui::EndDisabled();
        const auto selected_path = picker.poll();
        if (!selected_path.empty()) {
            executable = selected_path;
            if (on_path_chosen) {
                on_path_chosen();
            }
        }
    }
};
