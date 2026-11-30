#include "support/app_http.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string_view>

namespace {

std::string text_body(std::string_view text) {
    Json::Value body;
    body["text"] = std::string(text);
    return Json::FastWriter().write(body);
}

Json::Value create_post(const std::string& token, std::string_view text) {
    return e2e_response_item(
        e2e_request(drogon::Post, "/api/posts", token, text_body(text)),
        drogon::k201Created);
}

std::string post_path(const Json::Value& post) {
    return "/api/posts/" + post["id"].asString();
}

void check_error(const drogon::HttpResponsePtr& response,
                 drogon::HttpStatusCode status, std::string_view code) {
    REQUIRE(response->statusCode() == status);
    const auto json = response->getJsonObject();
    REQUIRE(json);
    CHECK((*json)["success"] == Json::Value(false));
    CHECK((*json)["error"]["code"].asString() == code);
}

}

TEST_CASE("Creating a social post returns its text and author",
          "[e2e][social]") {
    const auto& [username, token] = e2e_account();

    const auto post = create_post(token, "A new social post");

    CHECK(post["id"].asInt64() > 0);
    CHECK(post["text"].asString() == "A new social post");
    CHECK(post["author"].asString() == username);
}

TEST_CASE("A social post can be retrieved by its ID", "[e2e][social]") {
    const auto& token = e2e_account().token;
    const auto post = create_post(token, "A post to retrieve");

    const auto saved = e2e_response_item(
        e2e_request(drogon::Get, post_path(post), token), drogon::k200OK);

    CHECK(saved["id"] == post["id"]);
    CHECK(saved["text"].asString() == "A post to retrieve");
}

TEST_CASE("The social feed includes a newly published post", "[e2e][social]") {
    const auto& token = e2e_account().token;
    const auto post = create_post(token, "A post for the feed");

    const auto feed = e2e_response_data(
        e2e_request(drogon::Get, "/api/posts", token), drogon::k200OK);

    CHECK(std::ranges::any_of(feed, [&](const Json::Value& entry) {
        return entry["id"] == post["id"];
    }));
}

TEST_CASE("An author's post list includes their newly published post",
          "[e2e][social]") {
    const auto& [username, token] = e2e_account();
    const auto post = create_post(token, "A post for the author's page");
    const auto authors = e2e_response_item(
        e2e_request(drogon::Get, "/api/search?q=" + username, token),
        drogon::k200OK)["users"];
    REQUIRE(authors.size() == 1);
    const auto path = "/api/users/" + authors[0]["id"].asString() + "/posts";

    const auto posts = e2e_response_data(e2e_request(drogon::Get, path, token),
                                         drogon::k200OK);

    CHECK(std::ranges::any_of(posts, [&](const Json::Value& entry) {
        return entry["id"] == post["id"];
    }));
}

TEST_CASE("Social search returns a post containing the query",
          "[e2e][social]") {
    const auto& token = e2e_account().token;
    const auto post = create_post(token, "A post about cobaltorchids");

    const auto results = e2e_response_item(
        e2e_request(drogon::Get, "/api/search?q=cobaltorchids", token),
        drogon::k200OK);

    REQUIRE(results["posts"].size() == 1);
    CHECK(results["posts"][0]["id"] == post["id"]);
}

TEST_CASE("Creating a comment returns its text and author", "[e2e][social]") {
    const auto& [username, token] = e2e_account();
    const auto post = create_post(token, "A post to comment on");

    const auto comment = e2e_response_item(
        e2e_request(drogon::Post, post_path(post) + "/comments", token,
                    text_body("A new comment")),
        drogon::k201Created);

    CHECK(comment["id"].asInt64() > 0);
    CHECK(comment["text"].asString() == "A new comment");
    CHECK(comment["author"].asString() == username);
}

TEST_CASE("A post's comment list contains its saved comment", "[e2e][social]") {
    const auto& token = e2e_account().token;
    const auto post = create_post(token, "A post with a comment thread");
    const auto path = post_path(post) + "/comments";
    const auto comment = e2e_response_item(
        e2e_request(drogon::Post, path, token, text_body("A saved comment")),
        drogon::k201Created);

    const auto comments = e2e_response_data(
        e2e_request(drogon::Get, path, token), drogon::k200OK);

    REQUIRE(comments.size() == 1);
    CHECK(comments[0]["id"] == comment["id"]);
}

TEST_CASE("Liking a social post records one like", "[e2e][social]") {
    const auto& token = e2e_account().token;
    const auto post = create_post(token, "A post to like");

    const auto like = e2e_response_item(
        e2e_request(drogon::Put, post_path(post) + "/like", token),
        drogon::k200OK);

    CHECK(like["liked"].asBool());
    CHECK(like["like_count"].asInt64() == 1);
}

TEST_CASE("Unliking a social post removes the existing like", "[e2e][social]") {
    const auto& token = e2e_account().token;
    const auto post = create_post(token, "A post to unlike");
    const auto path = post_path(post) + "/like";
    REQUIRE(e2e_response_item(e2e_request(drogon::Put, path, token),
                              drogon::k200OK)["liked"]
                .asBool());

    const auto like = e2e_response_item(
        e2e_request(drogon::Delete, path, token), drogon::k200OK);

    CHECK(like["liked"] == Json::Value(false));
    REQUIRE(like["like_count"].isIntegral());
    CHECK(like["like_count"].asInt64() == 0);
}

TEST_CASE("The social feed rejects an unauthenticated request",
          "[e2e][social]") {
    check_error(e2e_get("/api/posts"), drogon::k401Unauthorized,
                "UNAUTHORIZED");
}

TEST_CASE("Creating a blank social post fails validation", "[e2e][social]") {
    const auto& token = e2e_account().token;

    const auto response =
        e2e_request(drogon::Post, "/api/posts", token, text_body("   "));

    check_error(response, drogon::k400BadRequest, "VALIDATION_FAILED");
}

TEST_CASE("Retrieving a missing social post returns not found",
          "[e2e][social]") {
    const auto& token = e2e_account().token;

    const auto response =
        e2e_request(drogon::Get, "/api/posts/9223372036854775807", token);

    check_error(response, drogon::k404NotFound, "NOT_FOUND");
}
