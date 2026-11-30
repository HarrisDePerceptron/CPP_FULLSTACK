#pragma once

#include "app_namespace.h"
#include <drogon/utils/coroutine.h>
#include <cstddef>
#include <functional>
#include <string>

namespace APP_NAMESPACE {

class Workers;

class PasswordHasher {
  public:
    struct Cost {
        unsigned long long operations;
        std::size_t memory_bytes;
    };

    explicit PasswordHasher(Workers& workers);
    PasswordHasher(Workers& workers, Cost cost);

    drogon::Task<std::string> hash(std::string password) const;
    drogon::Task<bool> verify(std::string password, std::string encoded) const;

  private:
    std::reference_wrapper<Workers> workers_;
    Cost cost_;
};

}
