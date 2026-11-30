#include "support/app_http.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("A signed-in user can create and retrieve a todo list",
          "[e2e][todo]") {
    const auto& token = e2e_account().token;

    const auto created =
        e2e_response_item(e2e_request(drogon::Post, "/api/todo-lists", token,
                                      R"({"title":"Groceries"})"),
                          drogon::k201Created);
    REQUIRE(created["id"].asInt64() > 0);

    const auto saved = e2e_response_item(
        e2e_request(drogon::Get, "/api/todo-lists/" + created["id"].asString(),
                    token),
        drogon::k200OK);

    CHECK(saved["id"] == created["id"]);
    CHECK(saved["title"].asString() == "Groceries");
}
