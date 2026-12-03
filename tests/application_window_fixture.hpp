#pragma once

#include <plainroot/toolkit/toolkit.h>

#include <string>
#include <utility>
#include <vector>

struct FixtureAbout {
  std::string name, version, summary;
  std::string title, version_label, credits_heading, close_label;
  std::string logo_resource;
  std::vector<std::pair<std::string, std::string>> credits;
};

struct FixtureShortcut {
  std::string scope, command, chord;
};

struct FixtureApplication {
  std::string id;
  FixtureAbout about;
  std::vector<FixtureShortcut> shortcuts;
};

bool run_application_window_fixture(plainroot_ui_context* context,
    plainroot_toolkit_navigation_host* navigation, plainroot_ui_widget* dialog, const FixtureApplication& metadata);
