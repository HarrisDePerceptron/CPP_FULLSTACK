# Testing

## Example

This test sends a real GET request to `/status` and checks for HTTP 200
and `ok: true`. The first request starts the app through `serve()`.

```cpp
#include "support/app_http.h"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("GET /status reports that the app is ready", "[e2e]") {
    CHECK(e2e_response_item(e2e_get("/status"), drogon::k200OK)["ok"].asBool());
}
```

Run the existing case from the project root.

```sh
xmake run app_e2e_tests 'GET /status reports that the app is ready'
```

## Where tests belong

Put each behavior in the smallest test that can catch the failure. Use focused
tests for individual rules, integration tests for component interactions, and
E2E tests for real app workflows. [Software Engineering at Google](https://abseil.io/resources/swe-book/html/ch11.html)

| Location | What to test there |
| --- | --- |
| `tests/*_tests.cpp` | Business rules, database behavior, and framework contracts. The synthetic widget routes exercise generic CRUD independently of app features. |
| `tests/e2e/` | Real endpoints through `serve()`. For example, sign in, create a todo list, and read it back. |
| `tests/support/` | Shared fixtures and helpers, including the widget model, HTTP clients, and test password hasher. |
| `scripts/smoke_container.sh` | The packaged app, its static assets, and persistence after container recreation. |

Name each case after its observable behavior and give it its own data. Keep
closely related steps together and cover distinct failures in separate cases.
The E2E suite starts the app on the first request. Tests share a temporary
database, and most authenticated cases reuse one account and login.

## Run the suites

Run both Catch2 suites or select a focused group.

```sh
xmake test --output-on-failure
xmake run app_tests '[crud]'
xmake run app_e2e_tests '[social]'
xmake run app_e2e_tests '[todo]'
```

Xmake can run the two test executables in parallel. Catch2 runs cases in each
executable one at a time. See [Container CI and releases](/docs/9#section-container-ci-and-releases)
for the Docker smoke test.
