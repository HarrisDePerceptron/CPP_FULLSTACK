#include "support/app_http.h"
#include "support/http_reply.h"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>

namespace {

using enum drogon::HttpMethod;
using http_test::check_reply;

Json::Value create_list(const std::string& token, std::string title) {
    Json::Value body;
    body["title"] = std::move(title);
    return e2e_response_item(e2e_request(Post, "/api/todo-lists", token,
                                         Json::FastWriter().write(body)),
                             drogon::k201Created);
}

std::string item_body(const Json::Value& list, std::string title) {
    Json::Value body;
    body["list_id"] = list["id"];
    body["title"] = std::move(title);
    return Json::FastWriter().write(body);
}

}

TEST_CASE("A signed-in user can create and retrieve a todo list",
          "[e2e][todo]") {
    const auto& token = e2e_account().token;
    const auto created =
        e2e_response_item(e2e_request(Post, "/api/todo-lists", token,
                                      R"({"title":"  Groceries  "})"),
                          drogon::k201Created);
    REQUIRE(created["id"].asInt64() > 0);
    CHECK(created["title"].asString() == "Groceries");
    CHECK_FALSE(created.isMember("owner_id"));

    const auto id = created["id"].asString();
    const auto path = "/api/todo-lists/" + id;
    const auto saved =
        e2e_response_item(e2e_request(Get, path, token), drogon::k200OK);
    CHECK(saved["id"] == created["id"]);
    CHECK(saved["title"].asString() == "Groceries");

    const auto collection = e2e_request(Get, "/api/todo-lists", token);
    CHECK(collection->getHeader("Cache-Control") == "no-store");
    const auto lists = check_reply(collection, 200, {.per_page = 20});
    CHECK(std::ranges::any_of(
        lists, [&](const Json::Value& list) { return list == created; }));
    for (const auto& filter : {"id=" + id, std::string("title=Groceries")}) {
        const auto filtered =
            check_reply(e2e_request(Get, "/api/todo-lists?" + filter, token),
                        200, {.per_page = 20});
        REQUIRE(filtered.size() == 1);
        CHECK(filtered[0] == created);
    }
    CHECK(check_reply(
              e2e_request(Get, "/api/todo-lists?id=" + id + "&title=Different",
                          token),
              200, {.per_page = 20})
              .empty());
}

TEST_CASE("A todo list can be renamed and deleted", "[e2e][todo]") {
    const auto& token = e2e_account().token;
    const auto list = create_list(token, "List to rename");
    const auto path = "/api/todo-lists/" + list["id"].asString();

    const auto renamed = e2e_response_item(
        e2e_request(Patch, path, token, R"({"title":"Renamed list"})"),
        drogon::k200OK);
    CHECK(renamed["title"].asString() == "Renamed list");
    CHECK(check_reply(e2e_request(Delete, path, token), 200).empty());
    check_reply(e2e_request(Get, path, token), 404);
}

TEST_CASE("A todo item can be completed, reopened, and removed",
          "[e2e][todo]") {
    const auto& token = e2e_account().token;
    const auto list = create_list(token, "List for an item lifecycle");
    const auto list_id = list["id"].asString();
    const auto list_path = "/api/todo-lists/" + list_id;
    const auto filter = "/api/todo-items?list_id=" + list_id;
    CHECK(check_reply(e2e_request(Get, filter, token), 200, {.per_page = 20})
              .empty());

    const auto item =
        e2e_response_item(e2e_request(Post, "/api/todo-items", token,
                                      item_body(list, "Buy milk")),
                          drogon::k201Created);
    CHECK(item["list_id"] == list["id"]);
    CHECK(item["done"] == Json::Value(false));
    const auto items =
        check_reply(e2e_request(Get, filter, token), 200, {.per_page = 20});
    REQUIRE(items.size() == 1);
    CHECK(items[0] == item);
    const auto path = "/api/todo-items/" + item["id"].asString();
    CHECK(e2e_response_item(e2e_request(Get, path, token), drogon::k200OK) ==
          item);

    const auto completed = e2e_response_item(
        e2e_request(Patch, path, token,
                    R"({"title":"Buy oat milk","done":true})"),
        drogon::k200OK);
    CHECK(completed["title"].asString() == "Buy oat milk");
    CHECK(completed["done"].asBool());
    const auto reopened = e2e_response_item(
        e2e_request(Patch, path, token, R"({"done":false})"), drogon::k200OK);
    CHECK(reopened["done"] == Json::Value(false));

    check_reply(e2e_request(Delete, list_path, token), 409);
    CHECK(check_reply(e2e_request(Delete, path, token), 200).empty());
    check_reply(e2e_request(Get, path, token), 404);
    CHECK(check_reply(e2e_request(Delete, list_path, token), 200).empty());
}

TEST_CASE("Todo routes reject unauthenticated or unavailable accounts",
          "[e2e][todo]") {
    check_reply(e2e_get("/api/todo-lists"), 401);
    check_reply(e2e_request(Post, "/api/todo-items", {}, "{}"), 401);

    const auto missing = e2e_tokens().issue("e2e-missing-todo-user");
    const auto unavailable = e2e_request(Get, "/api/todo-lists", missing);
    check_reply(unavailable, 401);
    CHECK(unavailable->getHeader("Cache-Control") == "no-store");

    const auto malformed = e2e_request(Get, "/api/todo-lists/bad", missing);
    check_reply(malformed, 400);
    CHECK(malformed->getHeader("Cache-Control") == "no-store");
    check_reply(e2e_request(Post, "/api/todo-lists/1", missing, "{}"), 405);
}

TEST_CASE("Todo lists and items stay private to their owner", "[e2e][todo]") {
    const auto& owner = e2e_account().token;
    const auto other = e2e_seed_account("e2e-private-todo-viewer");
    const auto list = create_list(owner, "Private list");
    const auto id = list["id"].asString();
    const auto list_path = "/api/todo-lists/" + id;
    const auto body = item_body(list, "Private item");
    const auto item = e2e_response_item(
        e2e_request(Post, "/api/todo-items", owner, body), drogon::k201Created);
    const auto path = "/api/todo-items/" + item["id"].asString();

    for (const auto& query :
         {std::string("/api/todo-lists"), "/api/todo-lists?id=" + id,
          std::string("/api/todo-lists?title=Private%20list"),
          "/api/todo-items?list_id=" + id}) {
        CHECK(check_reply(e2e_request(Get, query, other.token), 200,
                          {.per_page = 20})
                  .empty());
    }
    check_reply(e2e_request(Post, "/api/todo-items", other.token, body), 400);
    for (const auto& private_path : {list_path, path}) {
        check_reply(e2e_request(Get, private_path, other.token), 404);
        check_reply(e2e_request(Patch, private_path, other.token,
                                R"({"title":"Changed"})"),
                    404);
        check_reply(e2e_request(Delete, private_path, other.token), 404);
    }

    CHECK(e2e_response_item(e2e_request(Get, list_path, owner),
                            drogon::k200OK) == list);
    CHECK(e2e_response_item(e2e_request(Get, path, owner), drogon::k200OK) ==
          item);
}

TEST_CASE("User-scoped todo lists require the caller's own user ID",
          "[e2e][todo]") {
    const auto owner = e2e_seed_account("e2e-scoped-todo-owner");
    const auto path = "/api/users/" + std::to_string(owner.id) + "/todo-lists";
    check_reply(e2e_get(path), 401);
    check_reply(e2e_request(Get, path, e2e_account().token), 404);
    check_reply(
        e2e_request(Get, path, e2e_tokens().issue("e2e-missing-todo-user")),
        401);

    const auto malformed =
        e2e_request(Get, "/api/users/bad/todo-lists", owner.token);
    check_reply(malformed, 400);
    CHECK(malformed->getHeader("Cache-Control") == "no-store");
    check_reply(e2e_request(Get, path + "?owner_id=1", owner.token), 400);

    const auto list = create_list(owner.token, "Scoped");
    const auto query =
        path + "?title=Scoped&id=" + list["id"].asString() + "&per_page=5";
    const auto response = e2e_request(Get, query, owner.token);
    CHECK(response->getHeader("Cache-Control") == "no-store");
    const auto lists = check_reply(response, 200, {.per_page = 5});
    REQUIRE(lists.size() == 1);
    CHECK(lists[0] == list);
    CHECK(check_reply(e2e_request(Get, path + "?title=Different", owner.token),
                      200, {.per_page = 20})
              .empty());
}

TEST_CASE("Todo endpoints reject invalid titles, parents and ownership changes",
          "[e2e][todo]") {
    const auto& token = e2e_account().token;
    for (const auto& body : {std::string(R"({"title":"  "})"),
                             std::string(R"({"title":"Test","owner_id":1})"),
                             R"({"title":")" + std::string(121, 'a') + "\"}"}) {
        check_reply(e2e_request(Post, "/api/todo-lists", token, body), 400);
    }
    for (const auto* path : {"/api/todo-lists?owner_id=1", "/api/todo-items",
                             "/api/todo-items?list_id=-1"}) {
        check_reply(e2e_request(Get, path, token), 400);
    }
    check_reply(e2e_request(Post, "/api/todo-items", token,
                            R"({"title":"Orphan","list_id":999999})"),
                400);

    const auto list = create_list(token, "List for validation");
    const auto item = e2e_response_item(
        e2e_request(Post, "/api/todo-items", token, item_body(list, "Item")),
        drogon::k201Created);
    check_reply(e2e_request(Patch, "/api/todo-items/" + item["id"].asString(),
                            token, R"({"list_id":999999})"),
                400);
    check_reply(e2e_request(Patch, "/api/todo-lists/" + list["id"].asString(),
                            token, R"({"owner_id":999999})"),
                400);
}
