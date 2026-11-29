# Database & DAOs

A record describes a table. A DAO initializes the schema and exposes coroutine-based queries and writes.

## Define a record

```cpp
struct ProjectFields {
    static constexpr std::string_view table_name = "projects";
    Unique<std::string> name;
};

using Project = DaoRecord<ProjectFields>;
using ProjectDao = BaseDao<Project>;
```

Use annotations such as `Unique`, `Indexed`, `Default`, and `RequiredForeign` on fields. Without an explicit primary field, the record gets a generated integer ID.

For custom queries, derive from `BaseDao<Record, YourDao>` and privately inherit the base constructor with `using BaseDao::BaseDao`. The inherited `init()` awaits schema setup and returns the concrete DAO.

## Initialize and query

Open the database once during startup and pass it to each DAO. Initialize referenced tables before tables with foreign keys.

```cpp
auto projects = co_await ProjectDao::init(database);
auto result = co_await projects.find()
    .where<&Project::name>("Website")
    .page(PageQuery::numbered(1, 20))
    .collect();
```

`find()` returns a builder. Finish it with `.collect()` to retrieve a `PagedResult<T>`. `find_by_id(id).collect()` returns an optional record. List queries omit soft-deleted records by default.

## Writes and transactions

Use `create(record)` for a new row and `update_by_id(id).set<Member>(value).execute()` for a partial update. Group multiple writes in `transaction()` and pass the transaction to each operation that belongs to it.

```cpp
co_await projects.transaction([&](DaoTransaction& tx) -> drogon::Task<> {
    co_await projects.create(tx, {{std::string("Website")}});
    co_await projects.create(tx, {{std::string("Mobile app")}});
});
```

Keep custom SQL in the DAO and bind runtime values through `execute_sql()`.
