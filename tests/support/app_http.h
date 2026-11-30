#pragma once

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
