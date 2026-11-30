# Application Structure

The application defines records, business rules, and HTTP endpoints. The framework provides the server runtime, database primitives, routing, authentication, and response helpers.

## Project layout

| Path | Responsibility |
| --- | --- |
| `src/main.cpp` | Calls the application entry point. |
| `src/app/server/` | Configures startup, wires services, and registers routes. |
| `src/app/server/routes/` | Validates HTTP requests and calls services. |
| `src/app/services/` | Implements business rules and coordinates DAOs. |
| `src/app/dao/` | Defines persisted records and database queries. |
| `src/framework/` | Provides reusable database, CRUD, HTTP, and support code. |
| `views/` and `public/` | Hold server-rendered templates and browser assets. |
| `tests/` | Holds Catch2 unit and integration tests. |

## Startup

`src/main.cpp` calls `serve()` in `src/app/server/server.h`. It loads the configuration and passes one async setup callback to `run_http_server()`.

The framework creates the `ServerRuntime`. In the callback, the app opens the database at the resolved path, initializes services, and registers routes. Drogon then starts serving requests.

## Follow a request

An HTTP handler parses transport inputs and calls a service. The service applies domain rules and calls its DAO. The handler returns a response using `api_ok()` or `api_error()`. Unexpected exceptions reach the shared exception hook.

## Choose the right layer

Add domain-specific features under `src/app/`. Inspect the framework’s routing, CRUD, and DAO extension points before introducing a new API. See [Build a Feature](/docs/build-a-feature) for a complete example.
