#include "support/app_http.h"
#include "support/http_reply.h"
#include "framework/auth/auth.h"

#include <catch2/catch_test_macros.hpp>

using namespace APP_NAMESPACE;
using http_test::check_reply;

TEST_CASE("Signup rejects caller-supplied roles", "[e2e][jwt]") {
    const auto response = e2e_request(
        drogon::Post, "/api/signup", {},
        R"({"username":"e2e-role-signup","password":"example-password","roles":["admin"]})");

    check_reply(response, 400);
}

TEST_CASE("A fresh login token reflects the account's current roles",
          "[e2e][jwt]") {
    const auto account = e2e_seed_account("e2e-role-login");
    const auto tokens = e2e_tokens();
    const auto login = [&] {
        return e2e_response_item(
                   e2e_request(
                       drogon::Post, "/api/login", {},
                       R"({"username":"e2e-role-login","password":"example-password"})"),
                   drogon::k200OK)["access_token"]
            .asString();
    };

    const auto member = tokens.verify(login());
    REQUIRE(member);
    CHECK(member->roles<Role>() == std::vector{Role::member});

    e2e_set_roles(account.id, {Role::admin, Role::member, Role::admin});
    const auto admin_token = login();
    const auto admin = tokens.verify(admin_token);
    REQUIRE(admin);
    CHECK(admin->roles<Role>() == std::vector{Role::admin, Role::member});

    e2e_set_roles(account.id, {Role::member});
    const auto refreshed = tokens.verify(login());
    REQUIRE(refreshed);
    CHECK(refreshed->roles<Role>() == std::vector{Role::member});
    const auto previous = tokens.verify(admin_token);
    REQUIRE(previous);
    CHECK(previous->roles<Role>() == std::vector{Role::admin, Role::member});
}

TEST_CASE("The profile recognizes the session cookie issued on login",
          "[e2e][jwt]") {
    e2e_seed_account("e2e-cookie-login");
    const auto login = e2e_request(
        drogon::Post, "/api/login", {},
        R"({"username":"e2e-cookie-login","password":"example-password"})");
    REQUIRE(login->statusCode() == drogon::k200OK);
    const auto cookie = login->getCookie(session_cookie_name).value();
    REQUIRE_FALSE(cookie.empty());

    auto request = drogon::HttpRequest::newHttpRequest();
    request->setPath("/api/me");
    request->addCookie(session_cookie_name, cookie);
    const auto profile =
        e2e_response_item(e2e_request(request), drogon::k200OK);
    CHECK(profile["username"].asString() == "e2e-cookie-login");
}
