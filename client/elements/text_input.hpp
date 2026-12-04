#pragma once
#include "item.hpp"
#include "imgui.h"
#include <vector>
#include <cstring>
#include <string>
#include <utility>

class text_input : public item {
    private:
    float x;
    float y;
    float w;
    float h;
    std::string text;
    std::string* bound_text = nullptr;
    std::string label;
    std::vector<char> input;

    public:
    text_input (
        std::string text,
        float x,
        float y,
        float w,
        float h,
        std::string* bound_text = nullptr,
        std::string label = "##text_input",
        size_t capacity = 256
    )
        : x{x},
          y{y},
          w{w},
          h{h},
          text{std::move(text)},
          bound_text{bound_text},
          label{std::move(label)},
          input(capacity ? capacity : 1) {
        std::strncpy(input.data(), this->text.c_str(), input.size() - 1);
    }

    void render () override {
        ImGui::SetNextItemWidth(this->w);
        ImGui::PushID(this);
        const bool changed = ImGui::InputText(
            label.c_str(), input.data(), input.size()
        );
        ImGui::PopID();
        if (changed) {
            text = input.data();
            if (bound_text != nullptr) {
                *bound_text = text;
            }
        }
    }

    std::string input_text() {
        return std::string(input.data());
    }
};