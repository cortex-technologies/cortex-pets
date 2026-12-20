#pragma once
#include <string>

namespace pets::cli {

int run_daemon();
int run_notify(const std::string& tool);
int run_service_verb(const std::string& verb);
int run_status(bool json);
int run_hide(const std::string& pet);
int run_show(const std::string& pet);
int run_size(const std::string& pet, int size);
int run_demo();
int run_setup(const std::string& tool, bool remove, bool all);

}
