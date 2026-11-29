# App Template

A C++26 web application starter built with Drogon and Xmake.

## Getting started

Start the app with either [development setup](#development), then try `GET /status`.

```sh
curl http://127.0.0.1:8080/status
```

Use port `8081` for Docker development. The route returns a JSON response
containing `ok: true`. [Source](src/app/server/routes/status.cpp)

```cpp
drogon::Task<drogon::HttpResponsePtr> status(drogon::HttpRequestPtr request) {
    co_return api_ok(*request, std::map<std::string, bool>{{"ok", true}});
}

void register_demo_routes(ServerRuntime& runtime) {
    runtime.routes().get<"/status">(status).build();
}
```

## Development

### Native

Install Xmake, a C++26 toolchain with `std::println` support, `clang-format`
(or Xcode's formatter on macOS), and Node.js with npm. The first build needs
network access or cached dependencies.

```sh
npm ci
xmake f -m debug
xmake
xmake run app_server
```

Open <http://127.0.0.1:8080>. Run tests with `xmake test --output-on-failure`.

### Docker

Install Docker Engine with Buildx and Compose v2, then run the following
commands from the project root.

```sh
export DEV_UID="$(id -u)" DEV_GID="$(id -g)"
mkdir -p build .xmake node_modules public/uploads
docker compose -f compose.dev.yaml up --build
```

Open <http://127.0.0.1:8081>. The server restarts after each successful rebuild.

Both development setups use `test_user` / `test_password` for the local demo.

## Project layout

| Path | Contents |
| --- | --- |
| `src/main.cpp` | App entry point |
| `src/framework/` | Reusable framework code |
| `src/app/server/` | Startup and HTTP routes |
| `src/app/services/` and `src/app/dao/` | Business logic and database access |
| `views/` and `public/` | Templates and browser assets |
| `tests/` | Catch2 tests |
| `docs/` | Sources for the built-in guide at `/docs` |

See the [full guide](docs/1_Getting_Started.md) for configuration and framework examples, and the [development guide](docs/9_Development.md) for Docker and release commands.
