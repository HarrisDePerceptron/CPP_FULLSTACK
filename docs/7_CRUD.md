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
