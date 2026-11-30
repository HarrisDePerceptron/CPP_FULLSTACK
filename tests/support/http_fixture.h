#pragma once

#include "http_reply.h"

#include <drogon/HttpClient.h>
#include <string>

namespace http_test {

inline constexpr auto fixture_signing_key = "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx";

class FixtureClient {
  public:
    explicit FixtureClient(std::string prefix, std::string bearer = {},
                           std::string session = {});

    static FixtureClient member();

    drogon::HttpResponsePtr get(const std::string& path) const;
    drogon::HttpResponsePtr post(const std::string& path,
                                 const std::string& body,
                                 double timeout_seconds = 2) const;
    drogon::HttpResponsePtr patch(const std::string& path,
                                  const std::string& body) const;
    drogon::HttpResponsePtr remove(const std::string& path) const;

  private:
    drogon::HttpResponsePtr send(drogon::HttpMethod method,
                                 const std::string& path,
                                 const std::string& body = {},
                                 double timeout_seconds = 2) const;

    std::string prefix_;
    std::string bearer_;
    std::string session_;
    drogon::HttpClientPtr client_;
};

}
