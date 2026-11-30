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

Set local defaults in `config.json`. For environment overrides, secrets,
and the full list of server settings, see [Configuration](/docs/configuration).

## Build without documentation

```sh
xmake f --docs=n
xmake
```

Use `xmake f --docs=y` to enable the built-in guide again. The build renders
the numbered Markdown chapters in `docs/` and embeds them in the server.

Continue with [Application Structure](/docs/application-structure) to see how the app starts, or
see [Development](/docs/development) for Docker, tests, and sanitizers.
