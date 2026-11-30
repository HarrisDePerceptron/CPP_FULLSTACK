#include "support/app_http.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("GET /status reports that the app is ready", "[e2e]") {
    CHECK(e2e_response_item(e2e_get("/status"), drogon::k200OK)["ok"].asBool());
}
