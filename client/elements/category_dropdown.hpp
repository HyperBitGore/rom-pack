#pragma once
#include "../database.hpp"
#include "item.hpp"
#include <algorithm>
#include <imgui.h>
#include <string>
#include <vector>

class category_dropdown final : public item {
    game* original;
public:
    std::vector<bool> selected;
    explicit category_dropdown (game* original) : original{original} {}

    void render () override {
        auto& categories = game_db::instance().getCategories();
        selected.resize(categories.size());
        if (ImGui::IsWindowAppearing()) {
            for (size_t i = 0; i < categories.size(); ++i) {
                selected[i] = original && categories[i].gameExists(original->name);
            }
        }
        const auto count = std::ranges::count(selected, true);
        const std::string preview = count == 0
            ? "Uncategorized"
            : std::to_string(count) + " selected";
        ImGui::BeginDisabled(categories.empty());
        if (ImGui::BeginCombo("Categories", preview.c_str())) {
            for (size_t i = 0; i < categories.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                bool checked = selected[i];
                if (ImGui::Checkbox(categories[i].getName().c_str(), &checked)) {
                    selected[i] = checked;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
    }
};
