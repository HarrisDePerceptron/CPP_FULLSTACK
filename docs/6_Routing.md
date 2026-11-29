# Routing

Register routes during startup with `ServerRuntime::routes()`. The registrar tracks route groups and checks for duplicate method and path combinations.

## Register a handler

```cpp
Task<HttpResponsePtr> status(HttpRequestPtr request) {
    co_return api_ok(*request, std::map<std::string, bool>{{"ok", true}});
}

runtime.routes().get<"/status">(status).build();
```

Put middleware before the handler. Put bound dependencies before the request and then any path arguments in the named handler’s signature.

## Use prefixes and dependencies

```cpp
runtime.routes<"/api">()
    .with(services)
    .get<"/posts/{1}">(Auth(), view_post)
    .build();
```

The handler receives the bound service handle, then the request, then the value matched by `{1}`.

## Combine route groups

`get()`, `post()`, and the other verb methods return a registrar that includes the new route. Chain them to use the same prefix. Use `.merge()` to combine independent groups mounted on the same runtime, then call `.build()`.

The compiler checks for clashes within a group or a merge. Startup checks for clashes across groups built separately. See [CRUD](/docs/7) for combining generated and custom endpoints.
