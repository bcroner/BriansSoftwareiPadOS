#pragma once
#include "app.hpp"
#include <memory>

namespace brians::ipados {
std::unique_ptr<App> make_files(AppServices& s);
std::unique_ptr<App> make_office(AppServices& s);
std::unique_ptr<App> make_cad(AppServices& s);
std::unique_ptr<App> make_notes(AppServices& s);
std::unique_ptr<App> make_terminal(AppServices& s);
std::unique_ptr<App> make_web(AppServices& s);
std::unique_ptr<App> make_db(AppServices& s);
std::unique_ptr<App> make_games(AppServices& s);
std::unique_ptr<App> make_settings(AppServices& s);
} // namespace brians::ipados
