# Auth & Middleware

Use `Auth()` on routes that require a valid session cookie or Bearer token. The middleware checks credentials before calling the handler.

## Require roles

```cpp
runtime.routes<"/api">()
    .get<"/me">(Auth(), current_user)
    .get<"/admin">(Auth<Role::admin>(), admin_page)
    .build();
```

Use `Auth<Role::member, Role::admin>()` to allow either role. Missing or invalid credentials return `401`. A valid caller without the required role gets `403`. Protected responses receive `Cache-Control: no-store`.

Inside a protected route, use `get_current_username(*request)` to read the verified identity.

## Change account roles

New and existing accounts default to `member`. Trusted code can replace a
user's roles with `co_await user_dao.set_roles(user_id, {Role::member, Role::admin})`.
Login signs the current roles into the JWT. Issued tokens retain their signed
roles until they expire.

## Add callable middleware

```cpp
runtime.routes<"/api">()
    .get<"/example">(
        Auth(),
        [](const drogon::HttpRequestPtr& request) -> drogon::HttpResponsePtr {
            if (request->getHeader("X-Request-Id").empty())
                return api_error(*request, drogon::k400BadRequest,
                                 "VALIDATION_FAILED", "Send X-Request-Id.");
            return nullptr;
        },
        example)
    .build();
```

Place native middleware first. Callable middleware runs in declaration order after path arguments are bound. It can return an immediate response or a `Task<HttpResponsePtr>`. A null response continues the request.

## Scope ownership

The todo groups combine `Auth()` with an ownership lambda that looks up the caller and verifies access to the record in the URL. The service scopes collection queries and assigns ownership on creation. This keeps the record checks and domain rules in the layers that know how to apply them.
