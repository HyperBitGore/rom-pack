#pragma once
#include "item.hpp"
#include <string>
#include <imgui.h>

template<typename clickfunction>
class checkbox : public item {
    private:
    std::string text;
    bool enabled;
    clickfunction on_click;
    public:
    // rule of 5
    checkbox (std::string text, clickfunction click, bool enabled = true) {
        this->text = text;
        this->enabled = enabled;
        this->on_click = click;
    }
    checkbox (const checkbox& c) {
        this->text = c.text;
        this->enabled = c.enabled;
        this->on_click = c.on_click;
    }
    checkbox& operator=(const checkbox& c) {
        this->text = c.text;
        this->enabled = c.enabled;
        this->on_click = c.on_click;
        return *this;
    }
    checkbox (checkbox&& c) {
        this->text = std::move(c.text);
        this->enabled = std::move(c.enabled);
        this->on_click = std::move(c.on_click);
    }
    checkbox& operator=(checkbox&& c) {
        this->text = std::move(c.text);
        this->enabled = std::move(c.enabled);
        this->on_click = std::move(c.on_click);
        return *this;
    }
    void render () override {
        if (ImGui::Checkbox(this->text.c_str(), &enabled)) {
            on_click();
        }
    }
    bool getEnabled () {
        return enabled;
    }
};