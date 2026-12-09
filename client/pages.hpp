#pragma once
#include "elements/elements.hpp"
#include <memory>
#include "database.hpp"
#include "elements/popup.hpp"

class pages {
    private:
    static std::unique_ptr<popup> constructCategoryManager ();
    static std::unique_ptr<popup> constructGamePopup (game* original = nullptr);
    public:
    static std::unique_ptr<elements> constructGameDetailsPage (game* game);
    static std::unique_ptr<elements> constructGameListPage (bool read_only = false);
    static std::unique_ptr<elements> constructExportGamesPage ();
    static std::unique_ptr<elements> constructImportGamePackPage ();
    static std::unique_ptr<elements> constructLoadingBarPage ();
};