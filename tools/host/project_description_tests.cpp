// Checks the native host's launch boundary independently of a particular game.
// Rejected roots never reach the editable source service or module loader.
#include "project_description.hpp"
#include <doctest/doctest.h>
#include <somnium/scene/serialization.hpp>

namespace {
somnium::scene::Json descriptor() {
    auto result = somnium::scene::Json{{"schema", 1},
                                       {"contract", 1},
                                       {"id", "balise"},
                                       {"name", "Projet été"},
                                       {"version", "1.0.0"},
                                       {"scene", "scenes/beacon.json"},
                                       {"input", "input/beacon.json"},
                                       {"source_root", ""},
                                       {"module_root", ""},
                                       {"data_roots", somnium::scene::Json::array()}};
#if defined(SOMNIUM_ENABLE_ITERATION)
#if defined(_WIN32)
    result["source_root"] = "C:/Projets été/assets";
    result["module_root"] = "C:/Projets été/modules";
#else
    result["source_root"] = "/Projets été/assets";
    result["module_root"] = "/Projets été/modules";
#endif
#endif
#if defined(SOMNIUM_PROJECT_DEVELOPMENT)
#if defined(_WIN32)
    result["data_roots"].push_back("C:/Projets été/assets");
#else
    result["data_roots"].push_back("/Projets été/assets");
#endif
#endif
    return result;
}
auto parse(const somnium::scene::Json& data) {
    const auto text = data.dump();
    return somnium::host::parseProject(std::as_bytes(std::span{text.data(), text.size()}));
}
} // namespace
TEST_CASE("Host owns Unicode launch strings with the configured editing policy") {
    auto result = parse(descriptor());
    REQUIRE(result);
    CHECK(result->name == "Projet été");
    CHECK(result->scene == "scenes/beacon.json");
    CHECK(result->input == "input/beacon.json");
#if defined(SOMNIUM_PROJECT_DEVELOPMENT)
    CHECK(result->dataRoots.size() == 1);
#else
    CHECK(result->dataRoots.empty());
#endif
}
TEST_CASE("Host refuses stale contracts, malformed paths and ambient source roots") {
    auto data = descriptor();
    for (const auto& value :
         {somnium::scene::Json(2), somnium::scene::Json(1.0), somnium::scene::Json("1")}) {
        data["schema"] = value;
        CHECK_FALSE(parse(data));
    }
    data = descriptor();
    data["contract"] = 2;
    CHECK_FALSE(parse(data));
    for (auto path : {"../outside.json", "/absolute.json", "scenes//beacon.json"}) {
        data = descriptor();
        data["scene"] = path;
        CHECK_FALSE(parse(data));
    }
    data = descriptor();
    data["data_roots"] = {"relative/assets"};
    CHECK_FALSE(parse(data));
#if !defined(SOMNIUM_PROJECT_DEVELOPMENT)
    data = descriptor();
    data["data_roots"] = {"/external/assets"};
    CHECK_FALSE(parse(data));
#endif
#if !defined(SOMNIUM_ENABLE_ITERATION)
    data = descriptor();
    data["module_root"] = "/external/modules";
    CHECK_FALSE(parse(data));
#endif
    data = descriptor();
    data["source_root"] = "relative/assets";
    CHECK_FALSE(parse(data));
    data = descriptor();
    data["unknown"] = true;
    CHECK_FALSE(parse(data));
}
TEST_CASE("Host rejects empty and oversized launch files before parsing") {
    CHECK_FALSE(somnium::host::parseProject({}));
    const std::string text(1024 * 1024 + 1, ' ');
    CHECK_FALSE(somnium::host::parseProject(std::as_bytes(std::span{text.data(), text.size()})));
}
