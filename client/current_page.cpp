#include "current_page.hpp"
#include "imgui.h"
#include "pages.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>

void current_page::start_operation (std::string label, std::function<void(std::atomic<float>&)> task) {
    if (operation_active()) {
        throw std::runtime_error("A pack operation is already running.");
    }
    auto page = pages::constructGameListPage(true);
    operation_label = std::move(label);
    operation_progress.store(0.0f);
    set_operation_file({});
    pending_operation = std::move(task);
    set_page(std::move(page));
}

void current_page::set_operation_file (std::string file_name) {
    std::lock_guard lock(operation_file_mutex);
    operation_file = std::move(file_name);
}

void current_page::wait_for_operation () {
    if (!operation.valid()) return;
    try {
        operation.get();
    } catch (const std::exception& e) {
        operation_error = e.what();
        std::cerr << operation_error << "\n";
    }
}

void current_page::render () {
    if (operation.valid() &&
        operation.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        wait_for_operation();
        clear();
        set_page(pages::constructGameListPage());
    }
    if (next_page) {
        page_elements = std::move(next_page);
    }

    const auto display = ImGui::GetIO().DisplaySize;
    const float footer_height = 2 * ImGui::GetFrameHeight() + 3 * ImGui::GetStyle().WindowPadding.y;
    ImGui::SetNextWindowPos({0.0f, 0.0f});
    ImGui::SetNextWindowSize({display.x, display.y - (operation_active() ? footer_height : 0.0f)});
    ImGui::Begin(
        "ROM-Pack",
        nullptr,
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse
    );
    page_elements->render();
    ImGui::End();

    if (next_page) {
        page_elements = std::move(next_page);
    }

    // Finish rendering the old page before a worker can mutate the database.
    if (pending_operation) {
        auto task = std::move(pending_operation);
        pending_operation = {};
        try {
            operation = std::async(std::launch::async, [this, task = std::move(task)] {
                task(operation_progress);
            });
        } catch (const std::exception& e) {
            operation_error = e.what();
            std::cerr << operation_error << "\n";
            set_page(pages::constructGameListPage());
        }
    }
    if (operation_active()) {
        ImGui::SetNextWindowPos({0.0f, display.y - footer_height});
        ImGui::SetNextWindowSize({display.x, footer_height});
        ImGui::Begin("##pack-progress", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
        const float progress = operation_progress.load();
        const auto label = operation_label + " " + std::to_string(static_cast<int>(progress)) + "%";
        std::string file_name;
        {
            std::lock_guard lock(operation_file_mutex);
            file_name = operation_file;
        }
        if (!file_name.empty()) {
            ImGui::Text("File: %s", file_name.c_str());
        }
        ImGui::ProgressBar(progress / 100.0f, {-1, 0}, label.c_str());
        ImGui::End();
    }
    if (!operation_error.empty()) {
        ImGui::OpenPopup("Pack operation failed");
    }
    if (ImGui::BeginPopupModal("Pack operation failed", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(operation_error.c_str());
        if (ImGui::Button("OK")) {
            operation_error.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}