#include "pages.hpp"
#include "current_page.hpp"
#include "database.hpp"
#include "elements/button.hpp"
#include "elements/checkbox.hpp"
#include "elements/elements.hpp"
#include "elements/text.hpp"
#include "elements/checkbox_list.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <imgui.h>
#include <portable-file-dialogs.h>
#include <memory>

static void render_category_dropdown (std::vector<bool>& selected) {
    auto& categories = game_db::instance().getCategories();
    selected.resize(categories.size());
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

class game_add_popup final : public item {
    bool single_file = true;
    char name[256]{};
    char post_executable_command[1024]{};
    char pre_executable_command[1024]{};
    std::vector<bool> selected_categories;
public:
    void render () override {
        if (!ImGui::BeginPopupModal("Add Game", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            return;
        }

        ImGui::InputText("Name", name, sizeof(name));
        ImGui::InputText("Post-executable command", post_executable_command, sizeof(post_executable_command));
        ImGui::InputText("Pre-executable command", pre_executable_command, sizeof(pre_executable_command));
        ImGui::Checkbox("Single file", &single_file);
        if (ImGui::IsWindowAppearing()) {
            selected_categories.clear();
        }
        render_category_dropdown(selected_categories);
        if (ImGui::Button(single_file ? "Choose file" : "Choose folder") && name[0] != '\0') {
            std::filesystem::path selected_path;
            if (single_file) {
                auto selection = pfd::open_file("Pick a game executable", ".").result();
                if (!selection.empty()) {
                    selected_path = selection[0];
                }
            } else {
                auto selection = pfd::select_folder("Pick a game folder", ".").result();
                if (!selection.empty()) {
                    selected_path = selection;
                }
            }
            if (!selected_path.empty()) {
                game_db::instance().addGame(
                    single_file,
                    selected_path,
                    name,
                    post_executable_command,
                    pre_executable_command,
                    selected_categories
                );
                ImGui::CloseCurrentPopup();
                current_page::instance().set_page(pages::constructGameListPage());
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

};

class game_edit_popup final : public item {
    game* original;
    bool single_file;
    std::filesystem::path executable;
    char name[256]{};
    char post_executable_command[1024]{};
    char pre_executable_command[1024]{};
    std::vector<bool> selected_categories;
public:
    explicit game_edit_popup (game* original)
        : original{original},
          single_file{this->original->single_file},
          executable{this->original->executable} {
        std::snprintf(name, sizeof(name), "%s", this->original->name.c_str());
        std::snprintf(
            post_executable_command,
            sizeof(post_executable_command),
            "%s",
            this->original->post_executable_command.c_str()
        );
        std::snprintf(
            pre_executable_command,
            sizeof(pre_executable_command),
            "%s",
            this->original->pre_executable_command.c_str()
        );
    }

    void render () override {
        if (!ImGui::BeginPopupModal("Edit Game", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            return;
        }

        ImGui::InputText("Name", name, sizeof(name));
        ImGui::InputText("Post-executable command", post_executable_command, sizeof(post_executable_command));
        ImGui::InputText("Pre-executable command", pre_executable_command, sizeof(pre_executable_command));
        ImGui::Checkbox("Single file", &single_file);
        if (ImGui::IsWindowAppearing()) {
            selected_categories.clear();
            for (auto& category : game_db::instance().getCategories()) {
                selected_categories.push_back(category.gameExists(original->name));
            }
        }
        render_category_dropdown(selected_categories);
        if (ImGui::Button(single_file ? "Choose file" : "Choose folder")) {
            if (single_file) {
                auto selection = pfd::open_file("Pick a game executable", ".").result();
                if (!selection.empty()) {
                    executable = selection[0];
                }
            } else {
                auto selection = pfd::select_folder("Pick a game folder", ".").result();
                if (!selection.empty()) {
                    executable = selection;
                }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Save") && name[0] != '\0') {
            game updated{
                single_file,
                executable,
                name,
                post_executable_command,
                pre_executable_command
            };
            game_db::instance().editGame(original->name, updated, selected_categories);
            ImGui::CloseCurrentPopup();
            current_page::instance().set_page(pages::constructGameDetailsPage(original));
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

};

class category_add_popup final : public item {
    char name[256]{};
public:
    void render () override {
        if (!ImGui::BeginPopupModal("Add Category", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            return;
        }

        ImGui::InputText("Name", name, sizeof(name));
        if (ImGui::Button("Add") && name[0] != '\0') {
            game_db::instance().addCategory(name);
            name[0] = '\0';
            ImGui::CloseCurrentPopup();
            current_page::instance().set_page(pages::constructGameListPage());
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

};

using click_handler = std::function<bool()>;

class game_list final : public item {
    std::vector<std::pair<std::string, std::vector<game*>>> sections;

public:
    game_list () {
        auto& db = game_db::instance();
        for (auto& category : db.getCategories()) {
            sections.emplace_back(category.getName(), category.getGames());
        }
        std::vector<game*> uncategorized;
        for (const auto& entry : db.get_games()) {
            if (db.getCategories(entry->name).empty()) {
                uncategorized.push_back(entry.get());
            }
        }
        if (!uncategorized.empty()) {
            sections.emplace_back("Uncategorized", std::move(uncategorized));
        }
    }

    void render () override {
        if (ImGui::Button("Quit")) {
            current_page& current_page = current_page::instance();
            current_page.run = false;
        }
        for (const char* action : {"Add Game", "Add Category", "Settings", "Export"}) {
            const auto& style = ImGui::GetStyle();
            if (ImGui::GetItemRectMax().x + style.ItemSpacing.x +
                ImGui::CalcTextSize(action).x + 2 * style.FramePadding.x <=
                ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x) {
                ImGui::SameLine();
            }
            if (ImGui::Button(action)) {
                if (strcmp("Export", action) == 0) {
                    current_page& current_page = current_page::instance();
                    current_page.set_page(pages::constructExportGamesPage());
                } else {
                    ImGui::OpenPopup(action);
                }
            }
        }
        ImGui::Spacing();

        const int columns = std::clamp(
            static_cast<int>(ImGui::GetContentRegionAvail().x / 180.0f), 1, 8
        );
        int section_id = 0;
        for (const auto& [name, games] : sections) {
            ImGui::SeparatorText(name.c_str());
            ImGui::PushID(section_id++);
            if (!games.empty() && ImGui::BeginTable("Games", columns, ImGuiTableFlags_SizingStretchSame)) {
                int game_id = 0;
                for (game* entry : games) {
                    ImGui::TableNextColumn();
                    ImGui::PushID(game_id++);
                    const std::string label = entry->name + "###game";
                    if (ImGui::Button(label.c_str(), {-1.0f, 52.0f})) {
                        current_page::instance().set_page(pages::constructGameDetailsPage(entry));
                    }
                    if (ImGui::CalcTextSize(label.c_str(), nullptr, true).x +
                        2 * ImGui::GetStyle().FramePadding.x > ImGui::GetItemRectSize().x &&
                        ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
                        ImGui::SetTooltip("%s", entry->name.c_str());
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::PopID();
        }
    }
};

std::unique_ptr<elements> pages::constructGameListPage () {
    auto page = std::make_unique<elements>();
    page->addItem(std::make_unique<game_list>());
    page->addItem(std::make_unique<game_add_popup>());
    page->addItem(std::make_unique<category_add_popup>());
    return page;
}

std::unique_ptr<elements> pages::constructGameDetailsPage (game* game) {
    auto page = std::make_unique<elements>();
    const click_handler back_click = [] {
        current_page& current_page = current_page::instance();
        current_page.set_page(constructGameListPage());
        return true;
    };
    const click_handler play_click = [game] {
        std::string combined = game->executable.string();
        if (!game->pre_executable_command.empty()) {
            combined = game->pre_executable_command + " \"" + combined + "\"";
        }
        if (!game->post_executable_command.empty()) {
            combined += " " + game->post_executable_command;
        }
        std::system(combined.c_str());
        return true;
    };
    
    const click_handler delete_click = [game] {
        game_db& instance = game_db::instance();
        instance.removeGame(game->name);
        current_page& current_page = current_page::instance();
        current_page.set_page(constructGameListPage());
        return true;
    };
    const click_handler edit_click = [game] {
        ImGui::OpenPopup("Edit Game");
        return true;
    };
    page->addItem(std::make_unique<text>(game->name, 0.0f, 0.0f, 100.0f, 40.0f));
    page->addItem(std::make_unique<text>(game->pre_executable_command, 0.0f, 0.0f, 100.0f, 40.0f));
    page->addItem(std::make_unique<text>(game->executable, 0.0f, 0.0f, 100.0f, 40.0f));
    page->addItem(std::make_unique<text>(game->post_executable_command, 0.0f, 0.0f, 100.0f, 40.0f));
    game_db& instance = game_db::instance();
    std::vector<std::string> cats = instance.getCategories(game->name);
    page->addItem(std::make_unique<text>("Categories", 0.0f, 0.0f, 100.0f, 40.0f));
    for (auto& i : cats) {
        page->addItem(std::make_unique<text>(i, 0.0f, 0.0f, 100.0f, 40.0f));
    }
    page->addItem(std::make_unique<button<click_handler>>(
        "Play", 100.0f, 40.0f, play_click
    ));
    page->addItem(std::make_unique<button<click_handler>>(
        "Edit", 100.0f, 40.0f, edit_click
    ));
    page->addItem(std::make_unique<game_edit_popup>(game));
    page->addItem(std::make_unique<button<click_handler>>(
        "Delete", 100.0f, 40.0f, delete_click
    ));
    page->addItem(std::make_unique<button<click_handler>>(
        "Back", 100.0f, 40.0f, back_click
    ));
    return page;
}

std::unique_ptr<elements> pages::constructExportGamesPage () {
    auto page = std::make_unique<elements>();
    game_db& instance = game_db::instance();
    std::vector<game*> games;
    for (const auto& game : instance.get_games()) {
        games.push_back(game.get());
    }
    std::vector<std::string> names;
    for (auto& i : games) {
        names.push_back(i->name);
    }
    const click_handler export_click = [p = page.get(), games, in = &instance] {
        checkboxlist* list_ptr = reinterpret_cast<checkboxlist*>(p->getItem("list"));
        checkbox<click_handler>* ptr2 = reinterpret_cast<checkbox<click_handler>*>(p->getItem("enable-cats"));
        checkboxlist* category_list_ptr = reinterpret_cast<checkboxlist*>(p->getItem("cat-list"));
        auto checked = list_ptr->getChecked();
        bool get_cats = ptr2->getEnabled();
        auto checked_categories = category_list_ptr->getChecked();
        std::vector<game*> out;
        for (size_t i = 0; i < checked.size(); i++) {
            if (checked[i]) {
                out.push_back(games[i]);
            }
        }
        std::vector<category> selected_categories;
        if (get_cats) {
            const auto& categories = in->getCategories();
            for (size_t i = 0; i < categories.size() && i < checked_categories.size(); ++i) {
                if (!checked_categories[i]) {
                    continue;
                }
                category selected{categories[i].getName()};
                for (game* game : out) {
                    if (categories[i].gameExists(game->name)) {
                        selected.addGame(game);
                    }
                }
                selected_categories.push_back(std::move(selected));
            }
        }
        game_db::exportPack(out, std::move(selected_categories), "fresh.pack");
        current_page& current_page = current_page::instance();
        current_page.set_page(constructGameListPage());
        return true;
    };
    const click_handler enable_categories = [p = page.get()] {
        static bool display_mode = false;
        display_mode = !display_mode;
        checkboxlist* list_ptr = reinterpret_cast<checkboxlist*>(p->getItem("cat-list"));
        list_ptr->setDisplay(display_mode);
        return true;
    };
    std::vector<category> cats = instance.getCategories();
    std::vector<std::string> cat_names;
    for (auto& i : cats) {
        cat_names.push_back(i.getName());
    }
    page->addItem(std::make_unique<checkboxlist>(0, 200, names, "game-list"), "list");
    page->addItem(std::make_unique<checkbox<click_handler>>(
        "Enable Categories", enable_categories, false
    ), "enable-cats");
    page->addItem(std::make_unique<checkboxlist>(0, 200, cat_names, "cat-list", false), "cat-list");
    page->addItem(std::make_unique<button<click_handler>>(
        "Export", 100.0f, 40.0f, export_click
    ));
    const click_handler back_click = [] {
        current_page& current_page = current_page::instance();
        current_page.set_page(constructGameListPage());
        return true;
    };
    page->addItem(std::make_unique<button<click_handler>>(
        "Back", 100.0f, 40.0f, back_click
    ));
    return page;
}