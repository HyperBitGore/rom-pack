#pragma once
#include "imgui.h"
#include "item.hpp"

class same_line : public item {
    public:
    void render() override {
        ImGui::SameLine();
    }
};