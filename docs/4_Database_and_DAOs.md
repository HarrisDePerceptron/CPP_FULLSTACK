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

Pass an existing transaction as the first argument to a bulk write to run the
batch inside a savepoint. A failed batch rolls back its own changes.

A transaction commits when its callback completes and rolls back if the
callback throws. On SQLite the transaction holds the shared connection, so
pass `tx` to each DAO operation in the callback. Keep custom SQL in the DAO
and bind runtime values through `execute_sql(tx, sql, args...)` inside a
transaction or `execute_sql(sql, args...)` for a standalone query.

## Operation reference

| Operation | Behavior |
| --- | --- |
| `init(database)` | Creates or validates the table and applies supported additive schema upgrades. |
| `create(record)` | Inserts a row and returns its primary key. Leave generated IDs empty on insert. |
| `find().collect()` | Returns `PagedResult<Record>` with `.items`, `.query`, and `.has_more`. Defaults to 100 rows at offset 0. Returns the key and required fields, sorted by newest update when timestamps are enabled and by primary key otherwise. Use `.select<...>()` or `.select_all()` for nullable fields, and `.order_by<Member>(SortDirection::desc)` for descending order. |
| `find_by_id(id).collect()` | Returns an optional full record. Chain `.with_foreign<Member>(target_dao)` to load selected related records. |
| `update(record)` | Updates by primary key and preserves fields that the query omitted. A loaded nullable field set to `std::nullopt` clears the value. |
| `update_by_id(id).set<Member>(value).execute()` | Updates only assigned fields. Use `std::nullopt` to clear a nullable field. Returns false for missing and soft-deleted rows. |
| `create_many(records)` | Inserts the batch atomically and returns keys in input order. |
| `update_many(records)` | Updates the batch atomically. Returns false and rolls back if a row is missing or soft-deleted. |
| `delete_by_id(id)` | Deletes by primary key and reports whether a row was deleted. |
| `delete_many(ids)`, `soft_delete_many(ids)` | Delete by primary key atomically and return the number of rows changed. |
| `insert_if_absent<Key>(record)`, `upsert<Key, Members...>(record)` | Handle conflicts on a declared unique field or explicit primary key. Insert-if-absent returns whether it inserted. Upsert updates only the listed fields on conflict and returns the row's key. |
| `count().where<Member>(value).collect()` | Counts matches across all pages. Omit filters to count all active rows. |
| `execute_sql(sql, args...)` | Runs custom, backend-specific SQL with bound arguments. |

`.where<Member>(value)` means equality. Both `find()` and `count()` support
`.where_gt`, `.where_gte`, `.where_lt`, `.where_lte`, `.where_in`, and
`.where_contains`. For example, use `.where_in<&Project::id>({1, 2})` for
membership. Separate filters combine with `AND`. Contains matches literal,
case-sensitive text. Pass a reusable or negated predicate to `.where(predicate)`.

## Declare a unique pair

Use `CompositeUnique` to keep each pair unique while retaining the generated ID.

```cpp
struct ProjectMemberFields {
    static constexpr std::string_view table_name = "project_members";

    RequiredForeign<Project> project_id;
    RequiredForeign<UserRecord> user_id;

    static constexpr auto constraints = CompositeUnique<
        &ProjectMemberFields::project_id,
        &ProjectMemberFields::user_id>{};
};
using ProjectMember = DaoRecord<ProjectMemberFields>;
```

Initialize the project and user DAOs first. The membership DAO creates or reuses
a unique index on `(project_id, user_id)`. Use a `std::tuple` of descriptors when
a table needs multiple composite constraints.

## Foreign loading and pagination

List queries can load multiple direct foreign fields. Pass each selection alongside
the usual pagination, filters, and ordering:

```cpp
auto page = co_await posts.find()
    .limit(20)
    .with_foreign<&PostRecord::author_id>(users)
    .with_foreign<&PostRecord::reviewer_id>(reviewers)
    .collect();
```

The DAO loads targets in batches for each selected field. Access a loaded
target through `record()` on its foreign field. Null keys and missing targets
leave `record()` empty. Use `find(tx)` to read the page and its targets in
the same transaction. Finish the builder with `.collect()` and await the result.

Use `.page(PageQuery::numbered(2, 20))` to request page 2 of a numbered list.
`.limit()` and `.offset()` also support raw query windows. For an unaligned
offset, `page.query.page_number()` is empty. Use `std::move(page).map(mapper)` to
convert each item while keeping the paging metadata.

## Soft-delete and restore records

Every DAO table has a managed, nullable `deleted_at` column. Existing rows
start active. Use `soft_delete_by_id(id)` to mark a row deleted and
`restore_by_id(id)` to make it active again. Both accept a transaction as their
first argument and return whether the row changed state. Timestamp-enabled
tables refresh `updated_at` for both operations. `delete_by_id(id)` physically
removes either an active or a deleted row.

Normal reads, counts, and foreign loading use active rows. Chain
`.include_deleted()` on a `find()`, `find_by_id(id)`, or `count()` builder to
include deleted rows for that query. Foreign targets still use active rows. Use
`.select<&Record::deleted_at>()` or `.select_all()`
to read the timestamp in a list query. Deleted rows retain their foreign
references and unique values until physically removed.
