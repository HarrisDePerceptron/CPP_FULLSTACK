# Getting Started

Build the App Template, make your first request, and find the code you’ll change when you add a feature.

## Prerequisites

Install [Xmake](https://xmake.io/guide/quick-start.html#installation), a C++26 toolchain and standard library with `std::println` support, and `clang-format`. Xmake can also use Xcode’s formatter on macOS. A first build needs access to the Xmake package repositories or a populated package cache.

The default build includes these docs. Install Node.js and npm to render the Markdown at build time.

## Build and run

From the project root:

```sh
npm ci
xmake f -m debug
xmake
xmake run app_server
```

Open [the social demo](/). The shipped local demo account uses `test_user` and `test_password`.

## Make your first request

```sh
curl -s http://127.0.0.1:8080/status
```

The status endpoint returns a JSON response with `success: true`, an item containing `ok: true`, and request metadata.

## Configuration

Set defaults in `config.json`. Every top-level config field can be set through
the process environment or `.env` using `APP_` followed by the uppercase JSON key.
Values resolve from the process environment, then `.env`, then JSON, then C++
defaults. See `config.json` and `.env.example`.

The optional `server` object configures the framework runner, including the
listener and log level.

| Server field | Default |
| --- | --- |
| `bind_address` | `127.0.0.1` |
| `port` | `8080` |
| `max_connections` | `64` |
| `worker_threads` | `4` concurrent blocking jobs |
| `worker_queue_capacity` | `32` waiting blocking jobs |
| `log_level` | `info` |
| `jwt_lifetime_seconds` | `1800` (valid range 1–86400) |
| `state_directory` | `.local` |
| `database_filename` | `users.sqlite3` inside the state directory |
| `public_directory` | `public` |
| `public_url_prefix` | `/public/` |
| `uploads_subdirectory` | `uploads` inside the public directory |
| `request_cache_subdirectory` | `request-cache` inside the state directory |
| `max_upload_bytes` | `10485760` (10 MiB) |

Relative directories resolve from the app root. Public files and private state
must be in separate directory trees. Use leading and trailing slashes for the
public URL prefix and literal components made of letters, digits, hyphens,
underscores, or tildes.
Place the demo assets in the configured public directory. Drogon allows an
additional 64 KiB per request for multipart framing.

The app reserves `/public/uploads/` for downloads and returns upload links
under that prefix.
`public_url_prefix` controls static asset URLs, and `uploads_subdirectory`
controls where uploaded files are stored. For older links issued with custom
settings, replace the old upload URL prefix with `/public/uploads/` and keep
the filename.

In `.env`, `APP_SERVER='{"port":8081,"log_level":"warn","jwt_lifetime_seconds":3600,"public_url_prefix":"/assets/"}'`
replaces the JSON `server` object. Omitted fields in that override use the defaults.

Keep sensitive values in the process environment or in the ignored `.env` file.
For example, set `APP_TEST_PASSWORD` there and omit `test_password` from the JSON.
Use `APP_JWT_SECRET` to keep sessions valid across restarts. The shipped demo
credentials are for local testing.

Use one `KEY=VALUE` per line in `.env`. Blank lines and lines beginning with
`#` are ignored. Outer single or double quotes preserve whitespace and special
characters. Dollar signs are literal. String fields use the value as text.
Other fields use JSON values such as `true`, `3600`, or `["one","two"]`.

The default C++ namespace is `App`. Set a different one with `xmake f --app_namespace=MyApp`.

Define all settings and defaults as public members of a plain struct in
`src/app/config.h`. Each member name supplies the JSON key and the corresponding
environment variable. For example, `site_name` maps to `APP_SITE_NAME`.

```cpp
#include "app_namespace.h"

#include <string>

namespace APP_NAMESPACE {

struct Config {
    std::string site_name = "My app";
};

}
```

Include `framework/support/base_config.h` to call `load_config<Config>(root)` at
startup. After applying environment values, the loader calls the config type's
optional public `void validate() const`.

## Build without documentation

```sh
xmake f --docs=n
xmake
```

Use `xmake f --docs=y` to enable the built-in guide again. The build renders
the numbered Markdown chapters in `docs/` and embeds them in the server.

Continue with [Application Structure](/docs/2) to see how the app starts, or
see [Development](/docs/9) for Docker, tests, and sanitizers.
