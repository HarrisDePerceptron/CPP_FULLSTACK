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

The compiler checks for clashes within a group or a merge. Startup checks for clashes across groups built separately. See [CRUD](/docs/crud) for combining generated and custom endpoints.

## Path matching

Use an empty suffix to match the prefix itself, or `"/"` to match the
trailing-slash form. Compile-time route paths accept letters, digits, hyphens,
underscores, and tildes in literal segments. Use numbered placeholders such as
`{1}` for whole path segments.

Clash checks compare literal segments case-insensitively and apply per HTTP
method. Drogon gives literal routes precedence over parameterized routes, so a
literal match can return `405` even when an overlapping parameterized route
handles that method.

## Borrow dependencies

Registered handlers retain copies of bound values and shared service handles.
Use `std::ref` or `std::cref` to borrow objects that live through request
handling. For example, bind the runtime with `routes.with(std::cref(runtime))`
when a handler needs to [run blocking work](/docs/services#section-run-blocking-work).
