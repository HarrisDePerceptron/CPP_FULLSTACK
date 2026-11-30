# CRUD

`CrudService<Dao>` derives JSON fields and equality filters from the record. `CrudRouter<Service>` registers the standard collection and item endpoints.

## Mount a CRUD resource

```cpp
using ProjectService = CrudService<ProjectDao>;
using ProjectRouter = CrudRouter<ProjectService>;

auto dao = co_await ProjectDao::init(database);
auto service = std::make_shared<ProjectService>(std::move(dao));

ProjectRouter::route<"/api/projects">(runtime, service, Auth()).build();
```

| Route | Operation |
| --- | --- |
| `GET /api/projects` | List records |
| `POST /api/projects` | Create a record |
| `GET /api/projects/{id}` | Fetch a record |
| `PATCH /api/projects/{id}` | Update supplied fields |
| `DELETE /api/projects/{id}` | Delete a record |

## Choose what clients can access

Use field exclusions for private or immutable data. For example, the todo list service sets its owner from the signed-in account:

```cpp
using TodoListCrud = CrudService<
    TodoListDao, CrudExcludeEverywhere<&TodoList::owner_id>>;
```

Separate exclusions exist for responses, create inputs, patches, and filters. Omitted patch fields are preserved. An explicit `null` clears a nullable field.

## Customize an endpoint

Pass `CrudMethods{.remove = false}` when constructing a router instance to disable deletion. Disabled methods return `405` with an `Allow` header. Chain custom subpaths on the registrar returned by `route()`, or merge a separate group before building.

Use service hooks for validation and business rules. A derived router can customize a collection operation when it needs request-specific scope. The todo routes use callable middleware for ownership checks on item paths.

## Pagination and responses

Generated list routes accept one-based `page` and `per_page`. The default page
size is 20 and the maximum is 100. The response reports `has_more` from one
extra matching row.

For a custom list handler, pass `read_page(*request)` to the DAO's `.page()`
builder for fixed-size pages of 20. Use `read_page(*request, 100)` to accept a
client-supplied size up to 100. Pass the resulting `PagedResult<T>` to
`api_ok()` to include its pagination metadata. A raw query window must align
with a numbered page before it can be returned in an API response.

Use `api_error(*request, status, code, message)` for an explicit error or
throw `RequestValidationError(message, fields)` for a `400 VALIDATION_FAILED`
response. The optional field map holds a list of messages per field. The
response's `X-Request-ID` header matches `meta.request_id`.

## Supply a custom resource policy

Use `CrudService<TodoDao, TodoResource>` for custom field mappings.
`TodoResource` supplies the DTOs and static functions below.

| Policy member | Purpose |
| --- | --- |
| `Response` and `to_response(const TodoRecord&)` | Return fields clients may read in a Glaze-serializable DTO. |
| `Create`, `parse_create(const Json::Value&)`, and `make_record(Create)` | Validate a POST object, reject unknown fields, and build the new record. |
| `Patch`, `parse_patch(const Json::Value&)`, and `apply_patch(TodoRecord&, Patch)` | Validate writable fields and apply only supplied changes. |
| `add_filter(TodoDao::EqualityFilters&, std::string_view, std::string)` | Map each allowed query key to a typed equality filter and reject unknown keys. |
| Optional `parse_id(std::string_view)` | Validate resource-specific ID formats. Generated integer IDs use positive decimal values by default. |

For example, after validating that `done` is `true` or `false`, use
`filters.equal<&TodoFields::done>(value == "true")`. Throw
`CrudValidationError` for invalid client input. For a nullable PATCH field, an
outer optional can track whether the client supplied the field and an inner
optional can represent its value or explicit null. Leave IDs and timestamps out
of the writable PATCH mapping. See the `Widgets` policy in `tests/support/http_fixture.cpp`
for an example.

Derive from the service and override `list`, `get`, `create`, `patch`, or
`remove` for business rules. Derive from the router to override the same
operation hooks when behavior needs access to the HTTP request. Keep response
formatting and method restrictions in the shared dispatcher.
