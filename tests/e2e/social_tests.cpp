#include "support/app_http.h"
#include "support/http_reply.h"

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

TEST_CASE("A published post can be read back and appears in the feed",
          "[e2e][social]") {
    const auto& [username, token] = e2e_account();
    const auto post = create_post(token, "A new social post");
    REQUIRE(post["id"].asInt64() > 0);
    CHECK(post["text"].asString() == "A new social post");
    CHECK(post["author"].asString() == username);

    const auto saved = e2e_response_item(
        e2e_request(drogon::Get, post_path(post), token), drogon::k200OK);
    CHECK(saved["id"] == post["id"]);
    CHECK(saved["text"].asString() == "A new social post");

    const auto feed = e2e_response_data(
        e2e_request(drogon::Get, "/api/posts", token), drogon::k200OK);
    CHECK(std::ranges::any_of(feed, [&](const Json::Value& entry) {
        return entry["id"] == post["id"];
    }));
}

TEST_CASE("An author's post list excludes posts by other authors",
          "[e2e][social]") {
    const auto author = e2e_seed_account("e2e-selected-author");
    const auto& viewer = e2e_account();
    const auto selected =
        create_post(author.token, "Post by the selected author");
    const auto other = create_post(viewer.token, "Post by a different author");
    const auto path = "/api/users/" + std::to_string(author.id) + "/posts";

    const auto posts = http_test::check_reply(
        e2e_request(drogon::Get, path, viewer.token), 200, {.per_page = 20});

    REQUIRE(posts.size() == 1);
    CHECK(posts[0]["id"] == selected["id"]);
    CHECK(posts[0]["id"] != other["id"]);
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

TEST_CASE("A new comment appears in its post's comment list", "[e2e][social]") {
    const auto& [username, token] = e2e_account();
    const auto post = create_post(token, "A post to comment on");
    const auto path = post_path(post) + "/comments";

    const auto comment = e2e_response_item(
        e2e_request(drogon::Post, path, token, text_body("A new comment")),
        drogon::k201Created);
    REQUIRE(comment["id"].asInt64() > 0);
    CHECK(comment["text"].asString() == "A new comment");
    CHECK(comment["author"].asString() == username);

    const auto comments = e2e_response_data(
        e2e_request(drogon::Get, path, token), drogon::k200OK);
    REQUIRE(comments.size() == 1);
    CHECK(comments[0]["id"] == comment["id"]);
}

TEST_CASE("Liking and unliking a social post updates its like count",
          "[e2e][social]") {
    const auto& token = e2e_account().token;
    const auto post = create_post(token, "A post to like");
    const auto path = post_path(post) + "/like";

    const auto liked = e2e_response_item(e2e_request(drogon::Put, path, token),
                                         drogon::k200OK);
    CHECK(liked["liked"].asBool());
    CHECK(liked["like_count"].asInt64() == 1);

    const auto cleared = e2e_response_item(
        e2e_request(drogon::Delete, path, token), drogon::k200OK);
    CHECK(cleared["liked"] == Json::Value(false));
    REQUIRE(cleared["like_count"].isIntegral());
    CHECK(cleared["like_count"].asInt64() == 0);
}

TEST_CASE("The social feed rejects an unauthenticated request",
          "[e2e][social]") {
    check_error(e2e_get("/api/posts"), drogon::k401Unauthorized,
                "UNAUTHORIZED");
}

TEST_CASE("Creating a blank social post fails validation", "[e2e][social]") {
    const auto& token = e2e_account().token;

    const auto response =
        e2e_request(drogon::Post, "/api/posts", token, text_body(" \n\t "));

    check_error(response, drogon::k400BadRequest, "VALIDATION_FAILED");
}

TEST_CASE("Retrieving a missing social post returns not found",
          "[e2e][social]") {
    const auto& token = e2e_account().token;

    const auto response =
        e2e_request(drogon::Get, "/api/posts/9223372036854775807", token);

    check_error(response, drogon::k404NotFound, "NOT_FOUND");
}

TEST_CASE("Social routes trim submitted text and enforce Unicode limits",
          "[e2e][social]") {
    const auto& token = e2e_account().token;
    constexpr auto emoji = "\xf0\x9f\x98\x80";
    std::string text;
    for (int index = 0; index < 280; ++index)
        text += emoji;

    const auto post = create_post(token, "  " + text + "  ");
    CHECK(post["text"].asString() == text);
    check_error(
        e2e_request(drogon::Post, "/api/posts", token, text_body(text + emoji)),
        drogon::k400BadRequest, "VALIDATION_FAILED");

    const auto comments = post_path(post) + "/comments";
    for (int index = 280; index < 500; ++index)
        text += emoji;
    const auto reply =
        e2e_response_item(e2e_request(drogon::Post, comments, token,
                                      text_body("  " + text + "  ")),
                          drogon::k201Created);
    CHECK(reply["text"].asString() == text);
    for (const auto& invalid : {text + emoji, std::string("   ")}) {
        check_error(
            e2e_request(drogon::Post, comments, token, text_body(invalid)),
            drogon::k400BadRequest, "VALIDATION_FAILED");
    }
}

TEST_CASE("Post creation rejects NULs and malformed UTF-8", "[e2e][social]") {
    const auto& token = e2e_account().token;
    for (const auto body :
         {R"({"text":"a\u0000b"})", "{\"text\":\"\xed\xa0\x80\"}"}) {
        check_error(e2e_request(drogon::Post, "/api/posts", token, body),
                    drogon::k400BadRequest, "VALIDATION_FAILED");
    }
}

TEST_CASE("Social search trims text and accepts empty searches",
          "[e2e][social]") {
    const auto& [username, token] = e2e_account();
    const auto blank = e2e_response_item(
        e2e_request(drogon::Get, "/api/search?q=%20%09", token),
        drogon::k200OK);
    CHECK(blank["posts"].empty());
    CHECK(blank["users"].empty());

    const auto matches = e2e_response_item(
        e2e_request(drogon::Get, "/api/search?q=%20" + username + "%20", token),
        drogon::k200OK);
    REQUIRE(matches["users"].size() == 1);
    CHECK(matches["users"][0]["username"].asString() == username);

    std::string query = "/api/search?q=";
    for (int index = 0; index < 128; ++index)
        query += "%F0%9F%98%80";
    REQUIRE(e2e_request(drogon::Get, query, token)->statusCode() ==
            drogon::k200OK);
    for (const auto& invalid :
         {query + "%F0%9F%98%80", std::string("/api/search?q=%C0%AF"),
          std::string("/api/search?q=a%00b")}) {
        check_error(e2e_request(drogon::Get, invalid, token),
                    drogon::k400BadRequest, "VALIDATION_FAILED");
    }
}
