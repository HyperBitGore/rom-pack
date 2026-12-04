#pragma once
#include "elements.hpp"
#include "imgui.h"
#include "item.hpp"

class popup : public item, public elements {
    private:
    std::string name;
    public:
    popup (std::string name) {
        this->name = name;
    }
    void render () override {
        if (!ImGui::BeginPopupModal(name.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            return;
        }
        elements::render();
        ImGui::EndPopup();
    }
};