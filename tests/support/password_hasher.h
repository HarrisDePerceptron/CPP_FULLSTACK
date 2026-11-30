#pragma once

#include "app/services/password_hasher.h"

#include <sodium.h>

namespace APP_NAMESPACE {

inline PasswordHasher test_password_hasher(Workers& workers) {
    return PasswordHasher(
        workers, {crypto_pwhash_OPSLIMIT_MIN, crypto_pwhash_MEMLIMIT_MIN});
}

}
