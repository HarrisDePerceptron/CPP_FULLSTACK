#pragma once

#include "app/dao/records/user_records.h"
#include "framework/auth/tokens.h"

#include <drogon/HttpClient.h>

drogon::HttpResponsePtr e2e_request(const drogon::HttpRequestPtr& request);
drogon::HttpResponsePtr e2e_get(std::string path);

drogon::HttpResponsePtr e2e_request(drogon::HttpMethod method, std::string path,
                                    const std::string& token = {},
                                    std::string body = {});
Json::Value e2e_response_data(const drogon::HttpResponsePtr& response,
                              drogon::HttpStatusCode status);
Json::Value e2e_response_item(const drogon::HttpResponsePtr& response,
                              drogon::HttpStatusCode status);
struct E2eAccount {
    std::string username;
    std::string token;
};

const E2eAccount& e2e_account();

struct E2eFixtureAccount {
    APP_NAMESPACE::UserRecord::Id id;
    std::string token;
};

APP_NAMESPACE::Tokens e2e_tokens();
E2eFixtureAccount e2e_seed_account(std::string username);
void e2e_set_roles(APP_NAMESPACE::UserRecord::Id id,
                   std::vector<APP_NAMESPACE::Role> roles);
