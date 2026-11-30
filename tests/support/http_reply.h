#pragma once

#include "framework/http/json_response.h"

#include <catch2/catch_test_macros.hpp>

namespace http_test {

inline Json::Value check_reply(const drogon::HttpResponsePtr& response,
                               int status,
                               APP_NAMESPACE::ApiPagination pagination = {}) {
    REQUIRE(response->statusCode() == status);
    const auto parsed = response->getJsonObject();
    REQUIRE(parsed);
    const auto& json = *parsed;
    REQUIRE(json.getMemberNames().size() == 3);
    CHECK(json["success"].asBool() == (status < 400));
    const auto& meta = json["meta"];
    const auto timestamp = meta["timestamp"].asString();
    REQUIRE(timestamp.size() == 20);
    CHECK(timestamp.ends_with("Z"));
    CHECK(meta["request_id"].asString().starts_with("req_"));
    CHECK(response->getHeader("X-Request-ID") == meta["request_id"].asString());
    if (status >= 400) {
        CHECK_FALSE(json.isMember("data"));
        CHECK_FALSE(meta.isMember("pagination"));
        CHECK_FALSE(json["error"]["code"].asString().empty());
        CHECK_FALSE(json["error"]["message"].asString().empty());
    } else {
        CHECK_FALSE(json.isMember("error"));
        REQUIRE(json["data"].isArray());
        const auto& page = meta["pagination"];
        REQUIRE(page.getMemberNames().size() == 3);
        CHECK(page["page"].asInt64() == pagination.page);
        CHECK(page["per_page"].asInt64() == pagination.per_page);
        CHECK(page["has_more"].asBool() == pagination.has_more);
    }
    return json["data"];
}

}
