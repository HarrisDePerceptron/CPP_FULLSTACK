# Services

Services implement business rules and own initialized DAOs. Route handlers deal with HTTP input and output while delegating the operation to the service.

## Wire dependencies once

Initialize DAOs in `initialize_services()` and give the completed DAOs to their services. Add the service to the application’s `Services` container. Route registration can then bind a shared handle to that container.

```cpp
auto users = co_await UserDao::init(database);
auto user_service = UserService(std::move(users),
                                PasswordHasher(runtime.workers()));
```

## Put business rules in the service

Keep rules such as title normalization, parent ownership, and transaction coordination close to the operations that rely on them. For generated CRUD services, override `validate_create()` or `validate_patch()` when a request needs additional validation or normalization.

A service may return a `PagedResult<T>` to preserve pagination. To project the result, call `std::move(result).map(mapper)` before passing it to `api_ok()`.

## Run blocking work

Database operations already use coroutine APIs. For synchronous filesystem or CPU work needed inside an HTTP handler, bind the runtime and await its bounded worker pool.

```cpp
auto file = co_await runtime.run_blocking([&runtime, &name] {
    return runtime.uploads().find(name);
});
```

Keep borrowed objects alive until the work completes. The caller resumes on its event loop, and an unavailable worker pool maps to an HTTP `503`.
