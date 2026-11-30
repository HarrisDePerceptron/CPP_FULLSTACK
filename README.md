# App Template

A C++26 web application starter built with Drogon and Xmake.

## Getting started

This Books API example shows how a request reaches SQLite through a route,
a service, and a DAO. The excerpts use the app's `APP_NAMESPACE`.

**Record and DAO** · `src/app/dao/records/book_record.h`

```cpp
struct BookFields {
    static constexpr std::string_view table_name = "books";
    Unique<std::string> title;
};

using Book = DaoRecord<BookFields>;
using BookDao = BaseDao<Book>;
```

**Service** · `src/app/services/book_service.h`

The service owns the DAO and returns book titles with paging metadata.

```cpp
class BookService {
  public:
    explicit BookService(BookDao books) : books_(std::move(books)) {}

    drogon::Task<PagedResult<std::string>> list(PageQuery page) const {
        auto rows = co_await books_.find().page(page).collect();
        co_return std::move(rows).map(
            [](const Book& book) { return book.title.value; });
    }

  private:
    BookDao books_;
};
```

**Route** · `src/app/server/routes/books.h`

The handler awaits the service and returns the result as JSON.

```cpp
inline drogon::Task<drogon::HttpResponsePtr>
list_books(std::shared_ptr<const BookService> service,
           drogon::HttpRequestPtr request) {
    auto books = co_await service->list(read_page(*request));
    co_return api_ok(*request, std::move(books));
}

inline void register_book_routes(ServerRuntime& runtime,
                                 std::shared_ptr<const BookService> service) {
    runtime.routes()
        .with(std::move(service))
        .get<"/api/books">(list_books)
        .build();
}
```

**Startup**

The async setup callback opens SQLite, initializes the DAO, seeds one book,
and registers the route before the server accepts requests. [Startup code](src/app/server/server.h)

```cpp
auto database = co_await open_sqlite_database(runtime.config().database_path);
auto books = co_await BookDao::init(database);
Book seed{{"The Hobbit"}};
co_await books.insert_if_absent<&Book::title>(std::move(seed));
register_book_routes(
    runtime, std::make_shared<BookService>(std::move(books)));
```

With the Books route wired up, start the app using the [native commands](#native)
and call the endpoint.

```sh
curl -fsS http://127.0.0.1:8080/api/books
```

The response includes these fields along with paging and request metadata.

```json
{"success": true, "data": ["The Hobbit"]}
```

## Development

### Native

Install Xmake, a C++26 toolchain with `std::println` support, `clang-format`
(or Xcode's formatter on macOS), and Node.js with npm. The first build needs
network access or cached dependencies.

```sh
npm ci
xmake f -m debug
xmake
xmake run app_server
```

Open <http://127.0.0.1:8080>.

### Docker

Install Docker Engine with Buildx and Compose v2, then run the following
commands from the project root.

```sh
export DEV_UID="$(id -u)" DEV_GID="$(id -g)"
mkdir -p build .xmake node_modules public/uploads
docker compose -f compose.dev.yaml up --build
```

Open <http://127.0.0.1:8081>. The server restarts after each successful rebuild.

Both development setups use `test_user` / `test_password` for the local demo.

## Testing

Run the Catch2 suite with `xmake test --output-on-failure`.

To test the Books endpoint, save this as `tests/books_example_tests.cpp`.

```cpp
#include <catch2/catch_test_macros.hpp>
#include <drogon/HttpClient.h>
#include <trantor/net/EventLoopThread.h>

TEST_CASE("GET /api/books returns the seeded book", "[.][books-example]") {
    trantor::EventLoopThread loop;
    loop.run();
    auto client = drogon::HttpClient::newHttpClient(
        "http://127.0.0.1:8080", loop.getLoop());
    auto request = drogon::HttpRequest::newHttpRequest();
    request->setMethod(drogon::Get);
    request->setPath("/api/books");

    const auto [result, response] = client->sendRequest(request, 2.0);
    REQUIRE(result == drogon::ReqResult::Ok);
    REQUIRE(response->statusCode() == drogon::k200OK);

    const auto json = response->getJsonObject();
    REQUIRE(json);
    CHECK((*json)["success"].asBool());
    REQUIRE((*json)["data"].size() == 1);
    CHECK((*json)["data"][0].asString() == "The Hobbit");
}
```

Start the Books app on port `8080`, then run this in a second terminal.

```sh
xmake run app_tests '[books-example]'
```

The `[.]` tag keeps the example out of the default suite. CI also runs a
[Docker Compose smoke test](docs/9_Development.md#container-ci-and-releases).

## Project layout

| Path | Contents |
| --- | --- |
| `src/main.cpp` | App entry point |
| `src/framework/` | Reusable framework code |
| `src/app/server/` | Startup and HTTP routes |
| `src/app/services/` and `src/app/dao/` | Business logic and database access |
| `views/` and `public/` | Templates and browser assets |
| `tests/` | Catch2 tests |
| `docs/` | Sources for the built-in guide at `/docs` |

See the [full guide](docs/1_Getting_Started.md) for configuration and framework examples, and the [development guide](docs/9_Development.md) for Docker and release commands.
