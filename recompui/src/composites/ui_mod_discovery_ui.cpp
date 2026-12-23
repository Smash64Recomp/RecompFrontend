#include "../../../lib/N64ModernRuntime/N64Recomp/lib/tomlplusplus/vendor/json.hpp"
#include "./ui_mod_discovery.h"
#include "librecomp/game.hpp"
#include "librecomp/mods.hpp"
#include "elements/ui_icon_button.h"
#include "elements/ui_svg.h"
#include "recompui/recompui.h"
#include "ui_utils.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <thread>

extern std::vector<recomp::GameEntry> supported_games;

namespace recompui
{
    // Gets the URL for the discovery so we can determine if we have to render the
    // button for the UI
    std::string get_discovery_url()
    {
        return supported_games.empty() ? "" : supported_games[0].discovery_url;
    }

    // Each Mod Entry on the UI
    ModDiscoveryEntry::ModDiscoveryEntry(ResourceId rid, Element *parent,
                                             const DiscoveryMod &mod_data)
                : Element(rid, parent, Events(EventType::Click)),
                    mod_data(mod_data)
    {
        ContextId context = get_current_context();

        set_width(100.0f, Unit::Percent);
        set_flex(0.0f, 0.0f);
        entry_container = context.create_element<Container>(
            this, FlexDirection::Row, JustifyContent::FlexStart);
        entry_container->set_width(100.0f, Unit::Percent);
        entry_container->set_padding(16.0f);
        entry_container->set_margin_bottom(12.0f);
        entry_container->set_background_color(Color{26, 24, 32, 255});
        entry_container->set_border_radius(8.0f);
        entry_container->set_border_width(1.0f);
        entry_container->set_border_color(Color{242, 242, 242, 64});

        thumbnail_image = context.create_element<Image>(entry_container, "");
        thumbnail_image->set_width(80.0f, Unit::Px);
        thumbnail_image->set_height(80.0f, Unit::Px);
        thumbnail_image->set_min_width(80.0f);
        thumbnail_image->set_min_height(80.0f);
        thumbnail_image->set_max_width(80.0f);
        thumbnail_image->set_max_height(80.0f);
        thumbnail_image->set_background_color(Color{190, 184, 219, 100});
        thumbnail_image->set_border_radius(4.0f);
        thumbnail_image->set_margin_right(16.0f);

        init_thumbnail_image();

        Container *content_container = context.create_element<Container>(
            entry_container, FlexDirection::Column, JustifyContent::FlexStart);
        content_container->set_flex(1.0f, 1.0f);
        content_container->set_gap(8.0f);

        name_label = context.create_element<Label>(content_container, mod_data.name,
                                                   LabelStyle::Normal);
        name_label->set_color(Color{242, 242, 242, 255});
        name_label->set_font_weight(600);

        description_label = context.create_element<Label>(
            content_container, mod_data.short_description, LabelStyle::Small);
        description_label->set_color(Color{204, 204, 204, 255});

        // If we have dependencies list all of them
        if (!mod_data.dependencies.empty())
        {
            std::string dep_text = "Requires: ";
            for (size_t i = 0; i < mod_data.dependencies.size(); i++)
            {
                auto [dep_id, dep_ver] = parse_dep_string(mod_data.dependencies[i]);
                if (i > 0)
                    dep_text += ", ";
                dep_text += dep_id;
                if (!dep_ver.empty())
                    dep_text += " v" + dep_ver;
            }
            Label *deps_label = context.create_element<Label>(
                content_container, dep_text, LabelStyle::Small);
            deps_label->set_color(Color{180, 150, 100, 255});
        }

        Container *button_container = context.create_element<Container>(
            entry_container, FlexDirection::Column, JustifyContent::Center);
        download_button = context.create_element<Button>(button_container, "Download",
                                                         ButtonStyle::Primary);
        download_button->add_pressed_callback([this]()
                                              {
    if (download_callback)
      download_callback(this->mod_data); });
    }

    ModDiscoveryEntry::~ModDiscoveryEntry() {}

    // Sets the callback for the click event
    void ModDiscoveryEntry::set_download_callback(
        std::function<void(const DiscoveryMod &)> callback)
    {
        download_callback = callback;
    }

    // Sets the status for the downlaod button based on the mod state.
    void ModDiscoveryEntry::update_install_status(ModInstallStatus status)
    {
        switch (status)
        {
        case ModInstallStatus::NotInstalled:
            download_button->set_text("Download");
            download_button->set_enabled(true);
            break;

        case ModInstallStatus::Installed:
            download_button->set_text("Installed");
            download_button->set_enabled(false);
            download_button->set_background_color(Color{100, 100, 100, 255});
            break;

        case ModInstallStatus::UpdateAvailable:
            download_button->set_text("Update Available");
            download_button->set_enabled(true);
            download_button->set_background_color(Color{50, 150, 50, 255});
            break;

        case ModInstallStatus::DowngradeAvailable:
            download_button->set_text("Downgrade Available");
            download_button->set_enabled(true);
            download_button->set_background_color(Color{150, 150, 50, 255});
            break;

        case ModInstallStatus::MissingDependencies:
            download_button->set_text("Missing Dependencies");
            download_button->set_enabled(false);
            download_button->set_background_color(Color{120, 60, 60, 255});
            break;
        }

        download_button->queue_update();
        queue_update();
    }

    // Initializes the discovery modal panel and child controls.
    ModDownloadsPanel::ModDownloadsPanel(ResourceId rid, Element *parent)
        : Element(rid, parent, Events(EventType::Update))
    {
        ContextId context = get_current_context();

        set_display(Display::Flex);
        set_flex_direction(FlexDirection::Column);
        set_width(100.0f, Unit::Percent);
        set_height(100.0f, Unit::Percent);

        content_panel = context.create_element<Container>(
            this, FlexDirection::Column, JustifyContent::FlexStart);
        content_panel->set_width(100.0f, Unit::Percent);
        content_panel->set_height(100.0f, Unit::Percent);
        content_panel->set_padding(30.0f);
        content_panel->set_gap(20.0f);

        Container *header_container = context.create_element<Container>(
            content_panel, FlexDirection::Row, JustifyContent::SpaceBetween);
        header_container->set_align_items(AlignItems::Center);
        header_container->set_width(100.0f, Unit::Percent);
        header_container->set_margin_bottom(12.0f);

        // Filter row: search label + input on the left, sort button on the right
        Container *filter_container = context.create_element<Container>(
            content_panel, FlexDirection::Row, JustifyContent::SpaceBetween);
        filter_container->set_align_items(AlignItems::Center);
        filter_container->set_width(100.0f, Unit::Percent);

        // Left side: "Search:" label + text input — fixed width, does not grow
        Container *search_group = context.create_element<Container>(
            filter_container, FlexDirection::Row, JustifyContent::FlexStart);
        search_group->set_align_items(AlignItems::Center);
        search_group->set_flex(0.0f, 0.0f);
        search_group->set_width(280.0f, Unit::Px);

        Label *search_label = context.create_element<Label>(
            search_group, "Search:", LabelStyle::Small);
        search_label->set_color(Color{180, 180, 180, 255});
        search_label->set_flex(0.0f, 0.0f);
        search_label->set_white_space(WhiteSpace::Nowrap);
        search_label->set_margin_right(10.0f);

        search_input = context.create_element<TextInput>(search_group);
        search_input->set_cursor(Cursor::Text);
        search_input->set_flex(1.0f, 1.0f);
        search_input->set_min_width(120.0f);
        search_input->set_background_color(Color{40, 38, 50, 255});
        search_input->add_text_changed_callback(
            [this](const std::string &text)
            {
                name_search_query = text;
                refresh_discovery_mods();
            });

        // Refresh and sort buttons.
        Container *actions = context.create_element<Container>(
            filter_container, FlexDirection::Row, JustifyContent::FlexEnd);
        actions->set_align_items(AlignItems::Center);
        actions->set_flex(0.0f, 0.0f);
        auto refresh_button = context.create_element<IconButton>(
            actions, "icons/Reset.svg", ButtonStyle::Secondary, IconButtonSize::XLarge);
        refresh_button->set_margin_right(12.0f);
        refresh_button->add_pressed_callback([this]() {
            if (is_loading)
                return;
            recomp::mods::scan_mods();
            fetch_discovery_data();
        });

        sort_name_button =
            context.create_element<Button>(actions, "Name (A-Z)",
                                           ButtonStyle::Secondary);
        sort_name_button->set_width(210.0f, Unit::Px);
        sort_name_button->set_flex(0.0f, 0.0f);
        sort_name_button->add_pressed_callback([this]()
                                               {
                                                   sort_name_ascending =
                                                       !sort_name_ascending;
                                                   sort_name_button->set_text(
                                                       sort_name_ascending
                                                           ? "Name (A-Z)"
                                                           : "Name (Z-A)");
                                                   refresh_discovery_mods();
                                               });

        status_label = context.create_element<Label>(
            content_panel, "Loading discovery data...", LabelStyle::Normal);
        status_label->set_color(Color{204, 204, 204, 255});
        status_label->set_text_align(TextAlign::Center);

        loading_indicator = context.create_element<Container>(
            content_panel, FlexDirection::Column, JustifyContent::Center);
        loading_indicator->set_align_items(AlignItems::Center);
        loading_indicator->set_flex(1.0f, 1.0f);
        loading_indicator->set_display(Display::None);
        loading_spinner = context.create_element<Svg>(loading_indicator, "icons/RecordSpinner.svg");
        loading_spinner->set_width(64.0f, Unit::Px);
        loading_spinner->set_height(64.0f, Unit::Px);

        mod_list_container = context.create_element<ScrollContainer>(
            content_panel, ScrollDirection::Vertical);
        mod_list_container->set_display(Display::Flex);
        mod_list_container->set_flex_direction(FlexDirection::Column);
        mod_list_container->set_flex(1.0f, 1.0f);
        mod_list_container->set_width(100.0f, Unit::Percent);

        sort_name_button->set_nav(NavDirection::Up, search_input);
        refresh_button->set_nav(NavDirection::Up, search_input);
        refresh_button->set_nav(NavDirection::Right, sort_name_button);
        sort_name_button->set_nav(NavDirection::Left, refresh_button);
        search_input->set_nav(NavDirection::Down, refresh_button);

        if (!fetch_completed || catalog_download.valid())
            fetch_discovery_data();
        else if (!fetch_error.empty())
            status_label->set_text(fetch_error);
        else
            load_discovery_mods(fetched_mods);
        queue_update();
    }

    ModDownloadsPanel::~ModDownloadsPanel() {}

    void ModDownloadsPanel::fetch_discovery_data()
    {
        if (is_loading)
            return;

        is_loading = true;
        loading_indicator->set_display(Display::Flex);
        status_label->set_display(Display::None);
        mod_list_container->set_display(Display::None);
        sort_name_button->set_enabled(false);
        fetch_error.clear();

        if (!catalog_download.valid())
        {
            const std::string url = get_discovery_url();
            catalog_download = std::async(std::launch::async, [url]() {
                if (url.empty())
                    throw std::runtime_error("No discovery URL configured for this game");
                const auto index = nlohmann::json::parse(http_fetch_string(url));
                std::vector<DiscoveryMod> mods;
                for (const auto &chunk_url : index)
                {
                    auto chunk_mods = parse_discovery_json(http_fetch_string(chunk_url.get<std::string>()));
                    mods.insert(mods.end(), chunk_mods.begin(), chunk_mods.end());
                }
                return mods;
            });
        }
        queue_update();
    }

    void ModDownloadsPanel::process_event(const Event &event)
    {
        if (event.type == EventType::Update)
        {
            if (is_loading)
            {
                const double seconds = std::chrono::duration<double>(
                    std::chrono::steady_clock::now().time_since_epoch()).count();
                loading_spinner->set_rotation(static_cast<float>(std::fmod(seconds, 1.0) * 360.0));
                if (catalog_download.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
                {
                    is_loading = false;
                    fetch_completed = true;
                    loading_indicator->set_display(Display::None);
                    status_label->set_display(Display::Block);
                    mod_list_container->set_display(Display::Flex);
                    sort_name_button->set_enabled(true);
                    try
                    {
                        fetched_mods = catalog_download.get();
                        load_discovery_mods(fetched_mods);
                    }
                    catch (const std::exception &)
                    {
                        fetch_error = "No mods available right now. Check later!";
                        status_label->set_text(fetch_error);
                    }
                }
            }
            queue_update();
        }
        Element::process_event(event);
    }

    void ModDownloadsPanel::refresh_discovery_mods()
    {
        if (is_loading)
            return;

        load_discovery_mods(fetched_mods);
    }

    // Parses discovery JSON payload into mod metadata entries.
    std::vector<DiscoveryMod>
    ModDownloadsPanel::parse_discovery_json(const std::string &json_data)
    {
        if (json_data.empty())
            throw std::runtime_error("Empty JSON data received");

        std::vector<DiscoveryMod> mods;

        try
        {
            nlohmann::json j = nlohmann::json::parse(json_data);

            if (j.empty())
                throw std::runtime_error("JSON data is empty object");
            for (const auto &package : j)
            {
                if (package.value("is_deprecated", false) ||
                    !package.contains("versions") || !package["versions"].is_array())
                    continue;
                const auto &versions = package["versions"];
                auto latest = std::find_if(versions.begin(), versions.end(),
                    [](const auto &version) { return version.value("is_active", true); });
                if (latest == versions.end())
                    continue;

                DiscoveryMod mod;
                mod.name = package.at("name").get<std::string>();
                std::replace(mod.name.begin(), mod.name.end(), '_', ' ');
                mod.id = package.at("full_name").get<std::string>();
                mod.authors = package.value("owner", "");
                mod.description = latest->value("description", "");
                mod.short_description = mod.description;
                mod.file_url = latest->at("download_url").get<std::string>();
                mod.thumbnail_url = latest->value("icon", "");
                mod.version = latest->at("version_number").get<std::string>();

                if (latest->contains("dependencies") && (*latest)["dependencies"].is_array())
                {
                    for (const auto &dep : (*latest)["dependencies"])
                    {
                        std::string dependency = dep.get<std::string>();
                        const size_t version_separator = dependency.find_last_of('-');
                        if (version_separator != std::string::npos)
                            dependency[version_separator] = ':';
                        mod.dependencies.push_back(std::move(dependency));
                    }
                }

                if (package.contains("categories") && package["categories"].is_array())
                    mod.tags = package["categories"].get<std::vector<std::string>>();

                mods.push_back(mod);
            }
        }
        catch (const nlohmann::json::exception &e)
        {
            throw std::runtime_error("JSON parsing error: " + std::string(e.what()));
        }

        return mods;
    }

    // Loads filtered discovery mods into the ui
    void ModDownloadsPanel::load_discovery_mods(
        const std::vector<DiscoveryMod> &mods)
    {
        ContextId context = get_current_context();

        mod_list_container->clear_children();
        mod_entries.clear();

        if (mods.empty())
        {
            status_label->set_text("No mods available in discovery");
            return;
        }

        std::string current_game_id =
            supported_games.empty() ? "" : supported_games[0].mod_game_id;

        auto to_lower = [](std::string s) {
            std::transform(s.begin(), s.end(), s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        };

        std::vector<DiscoveryMod> filtered_mods;
        for (const auto &mod : mods)
        {
            if ((mod.game_id.empty() || mod.game_id == current_game_id) &&
                (name_search_query.empty() ||
                 to_lower(mod.name).find(to_lower(name_search_query)) != std::string::npos))
                filtered_mods.push_back(mod);
        }

        std::sort(filtered_mods.begin(), filtered_mods.end(),
                  [this, &to_lower](const DiscoveryMod &a, const DiscoveryMod &b)
                  {
                      const std::string a_lower = to_lower(a.name);
                      const std::string b_lower = to_lower(b.name);
                      if (a_lower == b_lower)
                          return sort_name_ascending ? (a.name < b.name)
                                                     : (a.name > b.name);

                      return sort_name_ascending ? (a_lower < b_lower)
                                                 : (a_lower > b_lower);
                  });

        if (filtered_mods.empty())
        {
            if (name_search_query.empty())
            {
                status_label->set_text(
                    "No mods available for this game in discovery");
            }
            else
            {
                status_label->set_text("No mods match \"" + name_search_query +
                                       "\"");
            }
            return;
        }

        status_label->set_text("Found " + std::to_string(filtered_mods.size()) +
                               " mod(s) in discovery");

        for (const auto &mod : filtered_mods)
        {
            try
            {
                ModDiscoveryEntry *entry =
                    context.create_element<ModDiscoveryEntry>(mod_list_container, mod);
                entry->set_download_callback(
                    [this](const DiscoveryMod &m)
                    { download_mod(m); });
                entry->update_install_status(get_mod_install_status(mod));
                entry->get_download_button()->set_nav_none(NavDirection::Left);
                entry->get_download_button()->set_nav_none(NavDirection::Right);
                mod_entries.push_back(entry);
            }
            catch (const std::exception &e)
            {
                status_label->set_text("Error creating mod entry: " +
                                       std::string(e.what()));
                break;
            }
        }
    }

    // Creates an Rml host element for the discovery modal container
    ElementModDownloads::ElementModDownloads(const Rml::String &tag)
        : Rml::Element(tag)
    {
        SetProperty("width", "100%");
        SetProperty("height", "100%");
        SetProperty("position", "absolute");
        SetProperty("top", "0px");
        SetProperty("left", "0px");
        SetProperty("z-index", "1000");
    }

    ElementModDownloads::~ElementModDownloads() {}

    void ModDiscoveryEntry::init_thumbnail_image()
    {
        // if we actually have a thumbnail, check if its base64 and if we need to
        // decode it or not.
        if (!mod_data.thumbnail_image.empty())
        {
            static constexpr const char *data_image_prefix = "data:image/";
            if (mod_data.thumbnail_image.compare(
                    0, std::char_traits<char>::length(data_image_prefix),
                    data_image_prefix) == 0)
            {
                thumbnail_src = "discovery_thumb_" + std::to_string(std::hash<std::string>{}(
                    !mod_data.id.empty() ? mod_data.id : (!mod_data.thumbnail_url.empty() ? mod_data.thumbnail_url : mod_data.name)));
                std::vector<char> image_data = decode_base64(mod_data.thumbnail_image);
                if (!image_data.empty())
                    recompui::queue_image_from_bytes_file(thumbnail_src, image_data);
                thumbnail_image->set_src(thumbnail_src);
            }
            else
            {
                thumbnail_image->set_src(mod_data.thumbnail_image);
            }
        }
        else if (!mod_data.thumbnail_url.empty())
        {
            // Set the src immediately — the renderer will show a transparent
            // placeholder until the real texture data arrives.
            thumbnail_src = "discovery_thumb_" + std::to_string(std::hash<std::string>{}(
                !mod_data.id.empty() ? mod_data.id : (!mod_data.thumbnail_url.empty() ? mod_data.thumbnail_url : mod_data.name)));
            thumbnail_image->set_src(thumbnail_src);

            std::string url = mod_data.thumbnail_url;
            std::string src = thumbnail_src;
            std::thread([url, src]() {
                try
                {
                    auto data = recompui::http_fetch_bytes(url);
                    if (!data.empty())
                        recompui::queue_image_from_bytes_file(src, data);
                }
                catch (...) {}
            }).detach();
        }
    }

}
