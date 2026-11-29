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

## Configure the app

App settings live in `src/app/config.h`. At startup, settings resolve from the process environment, then `.env`, then `config.json`. Use `APP_` followed by the uppercase top-level key.

```sh
APP_SERVER='{"bind_address":"127.0.0.1","port":8081}' xmake run app_server
```

`APP_SERVER` replaces the whole server settings object. Omitted fields take their framework defaults. Supply secrets such as `APP_JWT_SECRET` through the environment or your local `.env`.

## Build without documentation

```sh
xmake f --docs=n
xmake
```

Use `xmake f --docs=y` to enable it again. Continue with [Application Structure](/docs/2) to see how the app starts.
