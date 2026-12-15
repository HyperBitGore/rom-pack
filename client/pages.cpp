#include "pages.hpp"
#include "current_page.hpp"
#include "database.hpp"
#include "elements/same_line.hpp"
#include "elements/text_input.hpp"
#include "elements/game_form.hpp"
#include "elements/category_dropdown.hpp"
#include "elements/button.hpp"
#include "elements/checkbox.hpp"
#include "elements/elements.hpp"
#include "elements/text.hpp"
#include "elements/checkbox_list.hpp"
#include "elements/popup.hpp"
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <imgui.h>
#include <iostream>
#include <memory>

using click_handler = std::function<bool()>;
static constexpr char category_manager_title[] = "Manage Categories";

std::unique_ptr<popup> pages::constructGamePopup (game* original) {
    auto modal = std::make_unique<popup>(original ? "Edit Game" : "Add Game");
    auto form = std::make_unique<game_form>();
    auto add_input = [&](const char* label, const std::string& value, size_t capacity) {
        auto input = std::make_unique<text_input>(value, 0, 0, 200, 0, nullptr, label, capacity);
        auto* field = input.get();
        form->addItem(std::move(input));
        return field;
    };
    auto* name = add_input("Name", original ? original->name : "", 256);
    auto* post = add_input("Post-executable command", original ? original->post_executable_command : "", 1024);
    auto* pre = add_input("Pre-executable command", original ? original->pre_executable_command : "", 1024);

    using form_button = button<click_handler>;
    using form_checkbox = checkbox<click_handler>;
    const bool single = !original || original->single_file;
    auto toggle = std::make_unique<form_checkbox>("Single file", [f = form.get()] {
        auto* check = static_cast<form_checkbox*>(f->getItem("single"));
        static_cast<form_button*>(f->getItem("choose"))->setText(check->getEnabled() ? "Choose file" : "Choose folder");
        return true;
    }, single);
    auto* check = toggle.get();
    form->addItem(std::move(toggle), "single");
    auto dropdown = std::make_unique<category_dropdown>(original);
    auto* categories = dropdown.get();
    form->addItem(std::move(dropdown));
    if (original) form->cover = original->cover;
    form->addItem(std::make_unique<form_button>("Choose cover (optional)", 0, 0, [f = form.get()] {
        f->cover_picker.start_cover();
        return true;
    }));
    form->addItem(std::make_unique<form_button>(single ? "Choose file" : "Choose folder", 0, 0,
        [f = form.get(), check, original, name] {
            if (original || !name->input_text().empty()) {
                f->picker.start(check->getEnabled());
            }
            return true;
        }), "choose");

    if (original) {
        form->executable = original->executable;
        form->addItem(std::make_unique<same_line>());
        form->addItem(std::make_unique<form_button>("Save", 0, 0, [=, f = form.get()] {
            if (name->input_text().empty()) {
                return false;
            }
            game updated{check->getEnabled(), f->executable, name->input_text(), post->input_text(), pre->input_text()};
            updated.cover = f->cover;
            game_db::instance().editGame(original->name, updated, categories->selected);
            ImGui::CloseCurrentPopup();
            current_page::instance().set_page(constructGameDetailsPage(original));
            return true;
        }));
    } else {
        form->on_path_chosen = [=, f = form.get()] {
            game_db::instance().addGame(check->getEnabled(), f->executable, name->input_text(),
                post->input_text(), pre->input_text(), categories->selected, f->cover);
            ImGui::CloseCurrentPopup();
            current_page::instance().set_page(constructGameListPage());
            return true;
        };
    }
    auto cancel = [f = form.get(), original] {
        f->picker.cancel();
        f->cover_picker.cancel();
        f->cover = original ? original->cover : std::vector<uint8_t>{};
        f->cover_status.clear();
        ImGui::CloseCurrentPopup();
        return true;
    };
    modal->addItem(std::move(form));
    modal->addItem(std::make_unique<same_line>());
    modal->addItem(std::make_unique<form_button>("Cancel", 0, 0, cancel));
    return modal;
}

class game_list final : public item {
    // Busy pages read only cached sections and game objects that import preserves.
    std::vector<std::pair<std::string, std::vector<game*>>> sections;
    std::unordered_map<game*, cover_texture> covers;
    bool read_only;

public:
    explicit game_list (bool read_only = false) : read_only(read_only) {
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
        ImGui::BeginDisabled(read_only);
        for (const char* action : {"Add Game", "Settings"}) {
            const auto& style = ImGui::GetStyle();
            if (ImGui::GetItemRectMax().x + style.ItemSpacing.x +
                ImGui::CalcTextSize(action).x + 2 * style.FramePadding.x <=
                ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x) {
                ImGui::SameLine();
            }
            if (ImGui::Button(action)) {
                ImGui::OpenPopup(action);
            }
        }
        ImGui::SetNextWindowPos({ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y}, ImGuiCond_Appearing);
        if (!read_only && ImGui::BeginPopup("Settings")) {
            if (ImGui::MenuItem("Export")) {
                current_page::instance().set_page(pages::constructExportGamesPage());
            }
            if (ImGui::MenuItem("Import")) {
                current_page::instance().set_page(pages::constructImportGamePackPage());
            }
            const bool manage_categories = ImGui::MenuItem(category_manager_title);
            ImGui::EndPopup();
            if (manage_categories) {
                ImGui::OpenPopup(category_manager_title);
            }
        }
        ImGui::EndDisabled();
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
                    const auto* cover = entry->cover.empty() ? nullptr :
                        &covers.try_emplace(entry, entry->cover).first->second;
                    const bool has_image = cover && cover->id;
                    bool clicked;
                    ImGui::BeginDisabled(read_only);
                    if (has_image) {
                        const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().FramePadding.x);
                        const float scale = std::min(width / cover->width, 120.0f / cover->height);
                        clicked = ImGui::ImageButton("game", cover->id, {cover->width * scale, cover->height * scale});
                    } else {
                        clicked = ImGui::Button(label.c_str(), {-1.0f, 52.0f});
                    }
                    if (clicked) {
                        current_page::instance().set_page(pages::constructGameDetailsPage(entry));
                    }
                    ImGui::EndDisabled();
                    if ((has_image || ImGui::CalcTextSize(label.c_str(), nullptr, true).x +
                        2 * ImGui::GetStyle().FramePadding.x > ImGui::GetItemRectSize().x) &&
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

std::unique_ptr<popup> pages::constructCategoryManager () {
    auto modal = std::make_unique<popup>(category_manager_title);
    auto message = std::make_unique<text>("", 0, 0, 0, 0);
    auto refresh = [status = message.get()](bool changed) {
        if (changed) {
            current_page::instance().set_page(constructGameListPage());
        } else {
            status->setText("Enter a nonblank category name that isn't already in use.");
        }
        return changed;
    };
    auto add_field = [&](const std::string& value) {
        auto field = std::make_unique<text_input>(value, 0, 0, 200, 0, nullptr, "##name",
            std::max<size_t>(256, value.size() + 1));
        auto* input = field.get();
        modal->addItem(std::move(field));
        modal->addItem(std::make_unique<same_line>());
        return input;
    };
    using action = button<click_handler>;
    auto& db = game_db::instance();
    auto* new_name = add_field("");
    modal->addItem(std::make_unique<action>("Add", 0, 0, [=, &db] {
        return refresh(db.addCategory(new_name->input_text()));
    }));
    const auto& categories = db.getCategories();
    for (size_t i = 0; i < categories.size(); ++i) {
        auto* name = add_field(categories[i].getName());
        auto id = "##" + std::to_string(i);
        modal->addItem(std::make_unique<action>("Rename" + id, 0, 0, [=, &db] {
            return refresh(db.renameCategory(i, name->input_text()));
        }));
        modal->addItem(std::make_unique<same_line>());
        modal->addItem(std::make_unique<action>("Remove" + id, 0, 0, [=, &db] {
            db.removeCategory(i);
            return refresh(true);
        }));
    }
    modal->addItem(std::move(message));
    modal->addItem(std::make_unique<action>("Done", 0, 0, [refresh] {
        ImGui::CloseCurrentPopup();
        return refresh(true);
    }));
    return modal;
}

std::unique_ptr<elements> pages::constructGameListPage (bool read_only) {
    auto page = std::make_unique<elements>();
    page->addItem(std::make_unique<game_list>(read_only));
    if (!read_only) {
        page->addItem(constructGamePopup());
        page->addItem(constructCategoryManager());
    }
    return page;
}

class details_cover final : public item {
    cover_texture texture;
public:
    explicit details_cover(const std::vector<uint8_t>& bytes) : texture(bytes) {}

    void render() override {
        if (!texture.id) return;
        const float width = std::clamp(ImGui::GetContentRegionAvail().x, 1.0f, 240.0f);
        const float scale = std::min(width / texture.width, 240.0f / texture.height);
        ImGui::Image(texture.id, {texture.width * scale, texture.height * scale});
    }
};

void launchGame (std::string launch_command) {
    std::thread worker([command = std::move(launch_command)]() {
        std::system(command.c_str());
    });
    worker.detach();
}

std::unique_ptr<elements> pages::constructGameDetailsPage (game* game) {
    auto page = std::make_unique<elements>();
    if (!game->cover.empty()) page->addItem(std::make_unique<details_cover>(game->cover));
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
        launchGame(combined);
        return true;
    };
    
    const auto finish_delete = [game](bool delete_files) {
        if (delete_files) {
            std::error_code error;
            std::filesystem::remove_all(game->executable, error);
            if (error) {
                std::cerr << "Failed to delete local files for " << game->name
                          << ": " << error.message() << "\n";
                return;
            }
        }
        game_db& instance = game_db::instance();
        instance.removeGame(game->name);
        current_page& current_page = current_page::instance();
        current_page.set_page(constructGameListPage());
        ImGui::CloseCurrentPopup();
    };
    const click_handler delete_click = [] {
        ImGui::OpenPopup("Delete Game");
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
    page->addItem(constructGamePopup(game));
    page->addItem(std::make_unique<button<click_handler>>(
        "Delete", 100.0f, 40.0f, delete_click
    ));
    auto delete_popup = std::make_unique<popup>("Delete Game");
    delete_popup->addItem(std::make_unique<text>("Delete local files too?", 0.0f, 0.0f, 100.0f, 40.0f));
    delete_popup->addItem(std::make_unique<same_line>());
    delete_popup->addItem(std::make_unique<button<click_handler>>(
        "Keep files", 0.0f, 0.0f, [finish_delete] {
            finish_delete(false);
            return true;
        }
    ));
    delete_popup->addItem(std::make_unique<button<click_handler>>(
        "Delete files", 0.0f, 0.0f, [finish_delete] {
            finish_delete(true);
            return true;
        }
    ));
    delete_popup->addItem(std::make_unique<button<click_handler>>(
        "Cancel", 0.0f, 0.0f, [] {
            ImGui::CloseCurrentPopup();
            return true;
        }
    ));
    page->addItem(std::move(delete_popup));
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
    auto filename = std::make_unique<text_input>("fresh.pack", 0, 0, 240, 0, nullptr, "Pack filename");
    auto message = std::make_unique<text>("", 0, 0, 0, 0);
    const click_handler export_click = [p = page.get(), games, in = &instance, field = filename.get(), status = message.get()] {
        const auto name = field->input_text();
        if (name.find_first_not_of(" \t\r\n") == std::string::npos) {
            status->setText("Enter a pack filename.");
            return false;
        }
        std::error_code error;
        if (std::filesystem::equivalent(name, "rom.pack", error) || std::filesystem::path(name).lexically_normal() == "rom.pack") {
            status->setText("Choose a filename other than the local library's rom.pack.");
            return false;
        }
        checkboxlist* list_ptr = reinterpret_cast<checkboxlist*>(p->getItem("list"));
        checkbox<click_handler>* ptr2 = reinterpret_cast<checkbox<click_handler>*>(p->getItem("enable-cats"));
        checkbox<click_handler>* compress_ptr = reinterpret_cast<checkbox<click_handler>*>(p->getItem("compress-games"));
        checkboxlist* category_list_ptr = reinterpret_cast<checkboxlist*>(p->getItem("cat-list"));
        auto checked = list_ptr->getChecked();
        bool get_cats = ptr2->getEnabled();
        bool compress = compress_ptr->getEnabled();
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
        try {
            current_page::instance().start_operation("Exporting pack...",
                [out = std::move(out), categories = std::move(selected_categories), name, compress,
                 current = &current_page::instance()](std::atomic<float>& progress) {
                    game_db::exportPack(
                        out,
                        categories,
                        name,
                        &progress,
                        compress,
                        [current](const std::string& file_name) {
                            current->set_operation_file(file_name);
                        }
                    );
                });
        } catch (const std::exception& e) {
            status->setText("Export failed: " + std::string(e.what()));
            return false;
        }
        return true;
    };
    const click_handler enable_categories = [p = page.get()] {
        checkboxlist* list_ptr = reinterpret_cast<checkboxlist*>(p->getItem("cat-list"));
        checkbox<click_handler>* ptr2 = reinterpret_cast<checkbox<click_handler>*>(p->getItem("enable-cats"));
        list_ptr->setDisplay(ptr2->getEnabled());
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
    page->addItem(std::make_unique<checkbox<click_handler>>(
        "Compress games with LZMA", [] { return true; }, false
    ), "compress-games");
    page->addItem(std::make_unique<checkboxlist>(0, 200, cat_names, "cat-list", false), "cat-list");
    page->addItem(std::move(filename));
    page->addItem(std::move(message));
    const click_handler back_click = [] {
        current_page& current_page = current_page::instance();
        current_page.set_page(constructGameListPage());
        return true;
    };
    page->addItem(std::make_unique<button<click_handler>>(
        "Back", 100.0f, 40.0f, back_click
    ));
    page->addItem(std::make_unique<same_line>());
    page->addItem(std::make_unique<button<click_handler>>(
        "Export", 100.0f, 40.0f, export_click
    ));
    return page;
}

std::unique_ptr<elements> pages::constructImportGamePackPage () {
    auto page = std::make_unique<elements>();
    auto form = std::make_unique<game_form>();
    form->addItem(std::make_unique<text>("Only import packs you trust. Games may include launch commands.", 0, 0, 0, 0));
    form->addItem(std::make_unique<button<click_handler>>("Select pack", 0, 0, [f = form.get()] {
        f->picker.start_pack();
        return true;
    }));
    const click_handler back_click = [] {
        current_page& current_page = current_page::instance();
        current_page.set_page(constructGameListPage());
        return true;
    };
    form->addItem(std::make_unique<same_line>());
    form->addItem(std::make_unique<button<click_handler>>("Cancel", 100.0f, 40.0f, back_click));
    form->on_path_chosen = [f = form.get()] {
        try {
            current_page::instance().start_operation("Importing pack...",
                [path = f->executable, current = &current_page::instance()](std::atomic<float>& progress) {
                    game_db::instance().importPack(
                        path,
                        &progress,
                        [current](const std::string& file_name) {
                            current->set_operation_file(file_name);
                        }
                    );
                });
        } catch (const std::exception& e) {
            pfd::message("Import failed", e.what(), pfd::choice::ok, pfd::icon::error).result();
            return false;
        }
        return true;
    };
    page->addItem(std::move(form));

    return page;
}

class loading_bar final : public item {
public:
    void render() override {
        ImGui::SeparatorText("Loading library");
        ImGui::ProgressBar(game_db::instance().getLoadPercent() / 100.0f, {-1, 0});
    }
};

std::unique_ptr<elements> pages::constructLoadingBarPage () {
    auto page = std::make_unique<elements>();
    page->addItem(std::make_unique<button<click_handler>>("Quit", 0, 0, [] {
        current_page::instance().run = false;
        return true;
    }));
    page->addItem(std::make_unique<loading_bar>());
    return page;
}