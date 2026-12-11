#include <cstdio>

#include <SDL.h>
#include <SDL_opengl.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <future>
#include <iostream>
#include <stdexcept>

#include "database.hpp"
#include "imgui.h"
#include "backends/imgui_impl_opengl3.h"
#include "backends/imgui_impl_sdl2.h"
#include "current_page.hpp"
#include "pages.hpp"

// Bridge for gui elements?, elements themselves are decorated hierachy, Bridge is just a blob of them
// Pages just use virtual classes and a unique_ptr in main, factory function that populates it??

// TODO
//  - igdb image download
//  - deslopify the loading screen
//  - fix broken exports, only exports one

static void apply_theme() {
    ImGui::StyleColorsDark();
    auto& style = ImGui::GetStyle();
    style.WindowPadding = {24, 20};
    style.FramePadding = {12, 8};
    style.ItemSpacing = {12, 10};
    style.FrameRounding = 2.0f;
    style.PopupRounding = 5.0f;

    auto& colors = style.Colors;
    colors[ImGuiCol_WindowBg] = {0.06f, 0.08f, 0.11f, 1.0f};
    colors[ImGuiCol_PopupBg] = {0.10f, 0.13f, 0.17f, 1.0f};
    colors[ImGuiCol_FrameBg] = {0.14f, 0.18f, 0.23f, 1.0f};
    colors[ImGuiCol_FrameBgHovered] = {0.18f, 0.30f, 0.34f, 1.0f};
    colors[ImGuiCol_FrameBgActive] = {0.18f, 0.36f, 0.40f, 1.0f};
    colors[ImGuiCol_Button] = {0.14f, 0.24f, 0.28f, 1.0f};
    colors[ImGuiCol_ButtonHovered] = {0.18f, 0.36f, 0.40f, 1.0f};
    colors[ImGuiCol_ButtonActive] = {0.21f, 0.43f, 0.47f, 1.0f};
    colors[ImGuiCol_Header] = colors[ImGuiCol_Button];
    colors[ImGuiCol_HeaderHovered] = colors[ImGuiCol_ButtonHovered];
    colors[ImGuiCol_HeaderActive] = colors[ImGuiCol_ButtonActive];
    colors[ImGuiCol_TitleBg] = colors[ImGuiCol_PopupBg];
    colors[ImGuiCol_TitleBgActive] = colors[ImGuiCol_FrameBg];
    colors[ImGuiCol_CheckMark] = {0.44f, 0.82f, 0.78f, 1.0f};
    colors[ImGuiCol_Separator] = {0.24f, 0.36f, 0.40f, 1.0f};

    auto* fonts = ImGui::GetIO().Fonts;
    for (const char* path : {
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    }) {
        std::error_code error;
        if (std::filesystem::is_regular_file(path, error) &&
            fonts->AddFontFromFileTTF(path, 17.0f)) {
            return;
        }
    }
    ImFontConfig font;
    font.SizePixels = 17.0f;
    fonts->AddFontDefault(&font);
}

std::string cliHelp () {
    return
    "-x -- export games from local rom.pack\ninput game names as list after -x, like this: -x <new_pack_name> <game_name> <game_name> ...\n"
    "-c -- export categories from local rom.pack\ninput category names as list after -c, like this: -c <new_pack_name> <category_name> <category_name> ...\n";
}

void cliExportPackGames (std::string new_pack_name, std::vector<std::string> game_names) {
    game_db& db = game_db::instance();
    std::vector<game*> out_games;
    for (auto& i : game_names) {
        auto d = db.getGame(i);
        if (d != nullptr) {
            out_games.push_back(d);
        } else {
            std::cout << i << ", doesn't exist!\n";
        }
    }
    game_db::exportPack(out_games, {}, new_pack_name);
}

void cliExportPackCategories (std::string new_pack_name, std::vector<std::string> category_names) {
    game_db& db = game_db::instance();
    std::vector<category> out_categories;
    std::vector<game*> out_games;
    for (auto& name : category_names) {
        auto it = std::find_if(db.getCategories().begin(), db.getCategories().end(),
            [&name](const category& category) {
                return category.getName() == name;
            });
        if (it == db.getCategories().end()) {
            std::cout << name << ", doesn't exist!\n";
            continue;
        }
        out_categories.push_back(*it);
        for (auto* game : it->getGames()) {
            if (std::find(out_games.begin(), out_games.end(), game) == out_games.end()) {
                out_games.push_back(game);
            }
        }
    }
    game_db::exportPack(out_games, std::move(out_categories), new_pack_name);
}

int main(int argv, char* argc[]) {
    game_db& db = game_db::instance();
    if (argv > 1) {
        try {
            db.load();
        } catch (const std::runtime_error& e) {
            std::cerr << e.what() << "\n";
        }
        std::vector<std::string> args;
        for (size_t i = 1; i < argv; i++) {
            std::string str(argc[i]);
            std::erase(str, '"');
            args.push_back(str);
        }
        if (args.size() >= 3 && args[0] == "-x") {
            // export
            std::vector<std::string> game_names(args.begin() + 2, args.end());
            cliExportPackGames(args[1], game_names);
        } else if (args.size() >= 3 && args[0] == "-c") {
            std::vector<std::string> category_names(args.begin() + 2, args.end());
            cliExportPackCategories(args[1], category_names);
        } else {
            std::cout << cliHelp();
        }
        return 0;
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    SDL_Window* window = SDL_CreateWindow(
        "ROM-Pack",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        1280,
        720,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
    );
    if (window == nullptr) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    if (gl_context == nullptr) {
        std::fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    SDL_GL_MakeCurrent(window, gl_context);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    apply_theme();

    ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
    ImGui_ImplOpenGL3_Init("#version 330");
    current_page& current_page = current_page::instance();
    std::future<void> loading;
    std::string load_error;
    try {
        loading = std::async(std::launch::async, [&db] { db.load(); });
    } catch (const std::exception& e) {
        load_error = e.what();
        std::cerr << load_error << "\n";
    }
    current_page.set_page(loading.valid()
        ? pages::constructLoadingBarPage()
        : pages::constructGameListPage());
    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event) != 0) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) {
                running = false;
            }
            if (event.type == SDL_WINDOWEVENT &&
                event.window.event == SDL_WINDOWEVENT_CLOSE) {
                running = false;
            }
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        if (loading.valid() &&
            loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            try {
                loading.get();
            } catch (const std::exception& e) {
                load_error = e.what();
                std::cerr << load_error << "\n";
            }
            current_page.clear();
            current_page.set_page(pages::constructGameListPage());
        }
        current_page.render();
        if (!load_error.empty()) {
            ImGui::OpenPopup("Loading failed");
        }
        if (ImGui::BeginPopupModal("Loading failed", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted(load_error.c_str());
            if (ImGui::Button("OK")) {
                load_error.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        
        ImGui::Render();
        int display_width = 0;
        int display_height = 0;
        SDL_GL_GetDrawableSize(window, &display_width, &display_height);
        glViewport(0, 0, display_width, display_height);
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
        if (!current_page.run) {
            break;
        }
    }

    if (loading.valid()) {
        try {
            loading.get();
        } catch (const std::exception& e) {
            std::cerr << e.what() << "\n";
        }
    }
    current_page.wait_for_operation();
    current_page.clear();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
