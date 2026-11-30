#include "app/server/dto/account_dtos.h"
#include "app/server/routes.h"
#include "app/server/services.h"
#include "framework/auth/auth.h"
#include "framework/db/base_dao.h"
#include "framework/crud/crud_router.h"
#include "framework/http/server_hooks.h"
#include "framework/http/server_runtime.h"
#include "framework/support/workers.h"
#include "support/password_hasher.h"

#include <catch2/catch_test_macros.hpp>
#include <drogon/HttpClient.h>
#include <drogon/drogon.h>
#include <algorithm>
#include <future>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sodium.h>
#include <unistd.h>

using namespace APP_NAMESPACE;

namespace crud_test {

struct WidgetFields {
    static constexpr std::string_view table_name = "crud_widgets";
    Unique<std::string> name;
    std::string group;
    std::optional<std::string> note;
    std::optional<std::string> private_value;
    Default<bool, false> active;
};

constexpr auto fixture_signing_key = "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx";

using WidgetRecord = DaoRecord<WidgetFields>;

using WidgetDao = BaseDao<WidgetRecord>;

struct Widgets {
    struct Response {
        std::int64_t id;
        std::string name;
        std::string group;
        std::optional<std::string> note;
    };
    struct Create {
        std::string name, group;
        std::optional<std::string> note;
    };
    struct Patch {
        std::optional<std::string> name;
        std::optional<std::optional<std::string>> note;
    };

    static Response to_response(const WidgetRecord& row) {
        return {*row.id, row.name.value, row.group, row.note};
    }

    static std::string required_text(const Json::Value& value) {
        if (!value.isString() || value.asString().empty())
            throw CrudValidationError("Expected nonempty text.");
        return value.asString();
    }

    static std::optional<std::string> nullable_text(const Json::Value& value) {
        if (value.isNull())
            return std::nullopt;
        return required_text(value);
    }

    static Create parse_create(const Json::Value& body) {
        for (const auto& name : body.getMemberNames()) {
            if (name != "name" && name != "group" && name != "note") {
                throw CrudValidationError("Unknown create field.");
            }
        }
        return {required_text(body["name"]), required_text(body["group"]),
                nullable_text(body["note"])};
    }

    static Patch parse_patch(const Json::Value& body) {
        Patch patch;
        for (const auto& name : body.getMemberNames()) {
            if (name == "name")
                patch.name = required_text(body[name]);
            else if (name == "note")
                patch.note.emplace(nullable_text(body[name]));
            else
                throw CrudValidationError("Unknown patch field.");
        }
        return patch;
    }

    static WidgetRecord make_record(Create input) {
        return {{std::move(input.name), std::move(input.group),
                 std::move(input.note), "private"}};
    }

    static void apply_patch(WidgetRecord& row, Patch input) {
        if (input.name)
            row.name.value = std::move(*input.name);
        if (input.note)
            row.note = std::move(*input.note);
    }

    static void add_filter(WidgetDao::EqualityFilters& filters,
                           std::string_view name, std::string value) {
        if (name == "name")
            filters.equal<&WidgetFields::name>(std::move(value));
        else if (name == "group")
            filters.equal<&WidgetFields::group>(std::move(value));
        else
            throw CrudValidationError("Unknown filter.");
    }
};

class WidgetService final : public CrudService<WidgetDao, Widgets> {
  public:
    using CrudService::CrudService;

    drogon::Task<std::optional<Response>> get(Id id) const override {
        auto item = co_await CrudService::get(id);
        if (item)
            item->group += "-service";
        co_return item;
    }
};

class WidgetRouter final : public CrudRouter<WidgetService> {
  public:
    using CrudRouter::CrudRouter;

  protected:
    drogon::Task<std::optional<Response>> get(const Request& request,
                                              Id id) const override {
        auto item = co_await CrudRouter::get(request, id);
        if (item)
            item->group += "-router";
        co_return item;
    }
};

unsigned short free_port() {
    const auto socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_fd < 0)
        throw std::runtime_error("Could not allocate fixture socket");
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof(address);
    const auto status =
        bind(socket_fd, reinterpret_cast<sockaddr*>(&address), size) == 0
            ? getsockname(socket_fd, reinterpret_cast<sockaddr*>(&address),
                          &size)
            : -1;
    close(socket_fd);
    if (status != 0)
        throw std::runtime_error("Could not reserve fixture port");
    return ntohs(address.sin_port);
}

drogon::Task<drogon::HttpResponsePtr>
inspect_username(drogon::HttpRequestPtr request) {
    co_return api_ok(*request, Identity{get_current_username(*request)});
}

drogon::Task<drogon::HttpResponsePtr>
bound_label(const std::string& prefix, drogon::HttpRequestPtr request, int id,
            std::string name) {
    co_return api_ok(*request, prefix + std::to_string(id) + "-" + name);
}

drogon::Task<drogon::HttpResponsePtr>
bound_history(drogon::HttpRequestPtr request, int id) {
    co_return api_ok(*request, id);
}

using StaticGroup =
    decltype(std::declval<ServerRuntime&>().routes<"/widgets/">());
using UnprefixedGroup = decltype(std::declval<ServerRuntime&>().routes());
using StaticItem =
    decltype(std::declval<StaticGroup>().get<"/{1}">(bound_history));
using UppercaseItem =
    decltype(std::declval<UnprefixedGroup>().get<"/WIDGETS/{1}">(
        bound_history));
using StaticPost =
    decltype(std::declval<UnprefixedGroup>().post<"/widgets/{1}">(
        bound_history));
using StaticLiteral =
    decltype(std::declval<UnprefixedGroup>().get<"/widgets/search">(
        inspect_username));
using StaticCrud = decltype(CrudRouter<WidgetService>::route<"/widgets/">(
    std::declval<ServerRuntime&>(),
    std::declval<std::shared_ptr<const WidgetService>>(), Auth()));

template <typename Left, typename Right>
concept CanMergeRoutes =
    requires(const Left& left, const Right& right) { left.merge(right); };

template <typename Group>
concept CanAddItem =
    requires(const Group& group) { group.template get<"/{1}">(bound_history); };

template <typename Runtime>
concept CanRegisterRoutes = requires(Runtime& runtime) { runtime.routes(); };

template <typename Runtime>
concept AcceptsRuntimePrefix = requires(
    Runtime& runtime, std::string_view prefix) { runtime.routes(prefix); };

template <typename Group>
concept AcceptsRuntimePath =
    requires(const Group& group, std::string_view path) {
        group.get(path, bound_history);
    };

static_assert(CanRegisterRoutes<ServerRuntime>);
static_assert(!CanRegisterRoutes<const ServerRuntime>);
static_assert(!AcceptsRuntimePrefix<ServerRuntime>);
static_assert(!AcceptsRuntimePath<StaticGroup>);
static_assert(!CanAddItem<StaticItem>);
static_assert(!CanMergeRoutes<StaticItem, UppercaseItem>);
static_assert(CanMergeRoutes<StaticItem, StaticPost>);
static_assert(CanMergeRoutes<StaticItem, StaticLiteral>);
static_assert(!CanMergeRoutes<StaticCrud, StaticPost>);
static_assert(!CanAddItem<StaticCrud>);
static_assert(CanMergeRoutes<StaticLiteral, StaticCrud>);
static_assert(CanMergeRoutes<StaticCrud, StaticLiteral>);
using ParameterizedA =
    decltype(std::declval<StaticGroup>().get<"/{1}/history">(bound_history));
using ParameterizedB =
    decltype(std::declval<StaticGroup>().get<"/active/{1}">(bound_history));
static_assert(!CanMergeRoutes<ParameterizedA, ParameterizedB>);
using StaticPrefixRoot =
    decltype(std::declval<StaticGroup>().get<"">(inspect_username));
using StaticFullRoot =
    decltype(std::declval<UnprefixedGroup>().get<"/widgets">(inspect_username));
static_assert(!CanMergeRoutes<StaticPrefixRoot, StaticFullRoot>);

Json::Value check_reply(const drogon::HttpResponsePtr& response, int status,
                        ApiPagination pagination = {}) {
    REQUIRE(response->statusCode() == status);
    const auto parsed = response->getJsonObject();
    REQUIRE(parsed);
    const auto& json = *parsed;
    REQUIRE(json.getMemberNames().size() == 3);
    CHECK(json["success"].asBool() == (status < 400));
    const auto& meta = json["meta"];
    const auto timestamp = meta["timestamp"].asString();
    REQUIRE(timestamp.size() == 20);
    CHECK(timestamp.ends_with("Z"));
    CHECK(meta["request_id"].asString().starts_with("req_"));
    CHECK(response->getHeader("X-Request-ID") == meta["request_id"].asString());
    if (status >= 400) {
        CHECK_FALSE(json.isMember("data"));
        CHECK_FALSE(meta.isMember("pagination"));
        CHECK_FALSE(json["error"]["code"].asString().empty());
        CHECK_FALSE(json["error"]["message"].asString().empty());
    } else {
        CHECK_FALSE(json.isMember("error"));
        REQUIRE(json["data"].isArray());
        const auto& page = meta["pagination"];
        REQUIRE(page.getMemberNames().size() == 3);
        CHECK(page["page"].asInt64() == pagination.page);
        CHECK(page["per_page"].asInt64() == pagination.per_page);
        CHECK(page["has_more"].asBool() == pagination.has_more);
    }
    return json["data"];
}

std::shared_ptr<WidgetService> make_widget_service() {
    auto database = drogon::sync_wait(open_sqlite_database(":memory:"));
    return std::make_shared<WidgetService>(
        drogon::sync_wait(WidgetDao::init(database)));
}

class CrudServer {
  public:
    CrudServer() : port_(free_port()) {
        auto ready = std::make_shared<std::promise<void>>();
        auto startup = ready->get_future();
        server_ = std::async(std::launch::async, [this, ready] {
            try {
                auto& server = drogon::app();
                server.addListener("127.0.0.1", port_).setThreadNum(1);
                register_exception_handler(server, Logger(LogLevel::error));
                server.registerHandler(
                    "/exceptions/busy",
                    [](drogon::HttpRequestPtr)
                        -> drogon::Task<drogon::HttpResponsePtr> {
                        throw WorkersBusy{};
                        co_return nullptr;
                    },
                    {drogon::Get});
                server.registerHandler(
                    "/exceptions/unexpected",
                    [](drogon::HttpRequestPtr)
                        -> drogon::Task<drogon::HttpResponsePtr> {
                        throw std::runtime_error("private fixture failure");
                        co_return nullptr;
                    },
                    {drogon::Get});
                this->mount_social(server);
                this->mount_widgets<"/success/widgets", "/success/readonly">();
                this->mount_widgets<"/errors/widgets", "/errors/readonly">();
                this->mount_widgets<"/edges/widgets", "/edges/readonly">();
                const detail::AuthVerifierScope auth_verifier(
                    {runtime_, &runtime_->tokens()});
                server.registerBeginningAdvice([ready] { ready->set_value(); });
                server.run();
            } catch (...) {
                ready->set_exception(std::current_exception());
            }
        });
        startup.get();
    }

    ~CrudServer() {
        drogon::app().quit();
        server_.wait();
    }

    std::string base_url() const {
        return "http://127.0.0.1:" + std::to_string(port_);
    }

    const std::string& social_token() const { return social_token_; }
    std::string todo_token() const {
        return runtime_->tokens().issue("todo-fixture");
    }
    std::string missing_account_token() const {
        return runtime_->tokens().issue("missing-fixture");
    }

    drogon::Task<std::optional<UserRecord::Id>>
    find_user_id(std::string username) const {
        return social_services_->users.find_id(std::move(username));
    }

    drogon::Task<bool> set_roles(std::string username,
                                 std::vector<Role> roles) const {
        const auto id =
            co_await social_services_->users.find_id(std::move(username));
        if (!id)
            co_return false;
        co_return co_await social_services_->users.dao().set_roles(
            *id, std::move(roles));
    }

  private:
    template <RoutePath Widgets, RoutePath Readonly> void mount_widgets() {
        auto service = make_widget_service();
        auto router = std::make_shared<WidgetRouter>(service);
        auto extra = runtime_->routes<Widgets>().template get<"/{1}/history">(
            bound_history);
        router->template route<Widgets>(*runtime_).merge(extra).build();

        auto readonly = std::make_shared<WidgetRouter>(
            service,
            CrudMethods{.create = false, .patch = false, .remove = false});
        readonly->template route<Readonly>(*runtime_).build();
    }

    void mount_social(drogon::HttpAppFramework& server) {
        if (sodium_init() < 0)
            throw std::runtime_error("Could not initialize libsodium");
        auto database = drogon::sync_wait(open_sqlite_database(":memory:"));
        auto users = drogon::sync_wait(UserDao::init(database));
        auto posts = drogon::sync_wait(SocialPostDao::init(database));
        auto comments = drogon::sync_wait(SocialCommentDao::init(database));
        auto likes = drogon::sync_wait(SocialLikeDao::init(database));
        constexpr auto username = "social-fixture";
        drogon::sync_wait(users.create({{username, "unused"}}));
        drogon::sync_wait(users.create({{"todo-fixture", "unused"}}));
        runtime_ = std::make_shared<ServerRuntime>(
            server, ResolvedServerConfig{.public_url_prefix = "/public/"},
            Logger(LogLevel::error),
            Tokens(fixture_signing_key, std::chrono::seconds(1800)));
        social_services_ = std::make_shared<Services>(
            UserService(std::move(users),
                        test_password_hasher(runtime_->workers())),
            SocialService(std::move(posts), std::move(comments),
                          std::move(likes)),
            drogon::sync_wait(initialize_todo_services(database)));
        social_token_ = runtime_->tokens().issue(username);
        register_auth_routes(*runtime_, social_services_);
        register_social_routes(*runtime_, social_services_);
        register_todo_routes(*runtime_, social_services_);
        using ReflectedWidgetService = CrudService<WidgetDao>;
        auto widgets = std::make_shared<ReflectedWidgetService>(
            drogon::sync_wait(WidgetDao::init(database)));
        CrudRouter<ReflectedWidgetService>::route<"/fixture/static-widgets">(
            *runtime_, widgets, Auth())
            .with(std::string("note-"))
            .get<"/{1}/details/{2}">(Auth(), bound_label)
            .post<"/{1}/notes/{2}">(Auth(), bound_label)
            .build();
        server.registerHandler("/fixture/auth/public",
                               [](drogon::HttpRequestPtr request)
                                   -> drogon::Task<drogon::HttpResponsePtr> {
                                   co_return api_ok(*request);
                               },
                               {drogon::Get});
        auto routes = runtime_->routes<"/fixture">();
        routes.get<"/auth/any">(Auth(), inspect_username)
            .get<"/auth/admin">(Auth<Role::admin>(), inspect_username)
            .get<"/auth/either">(Auth<Role::member, Role::admin>(),
                                 inspect_username)
            .with(std::string("item-"))
            .patch<"/bound/{1}/{2}">(bound_label)
            .build();

        const auto require_id = [](std::string expected) {
            return [expected = std::move(expected)](
                       const drogon::HttpRequestPtr& request)
                       -> drogon::HttpResponsePtr {
                if (get_current_username(*request) != "social-fixture" ||
                    request->getRoutingParameters().at(0) != expected)
                    return api_error(*request, drogon::k403Forbidden,
                                     "FORBIDDEN", "Unexpected caller or ID.");
                request->attributes()->insert("fixture.middleware", true);
                return nullptr;
            };
        };
        const auto require_label = [](const drogon::HttpRequestPtr& request)
            -> drogon::Task<drogon::HttpResponsePtr> {
            if (!request->attributes()->get<bool>("fixture.middleware"))
                throw std::logic_error("Callable middleware ran out of order");
            if (request->getRoutingParameters().at(1) == "blocked")
                throw RequestValidationError("Blocked label.");
            co_return nullptr;
        };
        auto callable_routes = runtime_->routes<"/fixture/callable">();
        callable_routes.with(std::string("middleware-"))
            .get<"/first/{1}/{2}">(Auth(), require_id("41"), require_label,
                                   bound_label)
            .get<"/second/{1}/{2}">(Auth(), require_id("42"), require_label,
                                    bound_label)
            .build();
        try {
            auto invalid = callable_routes.get<"/invalid">(
                require_label, Auth(), inspect_username);
            (void)invalid;
            throw std::logic_error("Expected middleware order to be rejected");
        } catch (const std::invalid_argument&) {
        }

        auto precedence = runtime_->routes<"/fixture/precedence">();
        precedence.get<"/search">(Auth(), inspect_username)
            .get<"/{1}">(bound_history)
            .post<"/{1}">(bound_history)
            .build();

        auto separate = runtime_->routes<"/fixture/separate">();
        separate.get<"/{1}">(bound_history).build();
        bool clash_rejected = false;
        try {
            separate.get<"/uninstalled/path">(inspect_username)
                .get<"/{1}">(bound_history)
                .build();
        } catch (const std::invalid_argument&) {
            clash_rejected = true;
        }
        if (!clash_rejected)
            throw std::logic_error(
                "Expected the separate route group clash to be rejected");
    }

    unsigned short port_;
    std::string social_token_;
    std::shared_ptr<Services> social_services_;
    std::shared_ptr<ServerRuntime> runtime_;
    std::future<void> server_;
};

class CrudClient {
  public:
    explicit CrudClient(std::string prefix, std::string bearer = {},
                        std::string session = {})
        : prefix_(std::move(prefix)), bearer_(std::move(bearer)),
          session_(std::move(session)),
          client_(drogon::HttpClient::newHttpClient(server().base_url())) {}

    static CrudClient social() {
        return CrudClient("", server().social_token());
    }

    static CrudClient todo() { return CrudClient("", server().todo_token()); }

    static CrudClient missing_account() {
        return CrudClient("", server().missing_account_token());
    }

    static std::optional<UserRecord::Id> find_user_id(std::string username) {
        return drogon::sync_wait(server().find_user_id(std::move(username)));
    }

    static bool set_roles(std::string username, std::vector<Role> roles) {
        return drogon::sync_wait(
            server().set_roles(std::move(username), std::move(roles)));
    }

    drogon::HttpResponsePtr get(const std::string& path) const {
        return send(drogon::Get, path);
    }

    drogon::HttpResponsePtr post(const std::string& path,
                                 const std::string& body,
                                 double timeout_seconds = 2) const {
        return send(drogon::Post, path, body, timeout_seconds);
    }

    drogon::HttpResponsePtr patch(const std::string& path,
                                  const std::string& body) const {
        return send(drogon::Patch, path, body);
    }

    drogon::HttpResponsePtr remove(const std::string& path) const {
        return send(drogon::Delete, path);
    }

  private:
    drogon::HttpResponsePtr send(drogon::HttpMethod method,
                                 const std::string& path,
                                 const std::string& body = {},
                                 double timeout_seconds = 2) const {
        CAPTURE(path);
        const auto request = drogon::HttpRequest::newHttpRequest();
        request->setMethod(method);
        request->setPath(prefix_ + path);
        request->setPathEncode(false);
        if (!bearer_.empty())
            request->addHeader("Authorization", "Bearer " + bearer_);
        if (!session_.empty())
            request->addCookie(session_cookie_name, session_);
        if (method == drogon::Post || method == drogon::Patch) {
            request->setContentTypeCode(drogon::CT_APPLICATION_JSON);
            request->setBody(body);
        }
        auto [result, response] =
            client_->sendRequest(request, timeout_seconds);
        REQUIRE(result == drogon::ReqResult::Ok);
        return response;
    }

    static const CrudServer& server() {
        static const CrudServer fixture;
        return fixture;
    }

    std::string prefix_;
    std::string bearer_;
    std::string session_;
    drogon::HttpClientPtr client_;
};

std::string create_widget(const CrudClient& client) {
    const auto created = check_reply(
        client.post("/widgets",
                    R"({"name":"alpha","group":"one","note":"keep"})"),
        201);
    REQUIRE(created.size() == 1);
    CHECK_FALSE(created[0].isMember("private_value"));
    return "/widgets/" + std::to_string(created[0]["id"].asInt64());
}

}

TEST_CASE("A bound PATCH route retains its prefix and receives both path "
          "arguments in order",
          "[http]") {
    const crud_test::CrudClient client("");
    const auto data = crud_test::check_reply(
        client.patch("/fixture/bound/42/widget", "{}"), 200);
    CHECK(data[0].asString() == "item-42-widget");
}

TEST_CASE(
    "Separately installed route groups reject clashes before installation",
    "[http]") {
    const crud_test::CrudClient client("");
    const auto item =
        crud_test::check_reply(client.get("/fixture/separate/42"), 200);
    CHECK(item[0].asInt() == 42);
    CHECK(client.get("/fixture/separate/uninstalled/path")->statusCode() ==
          drogon::k404NotFound);
}

TEST_CASE("A literal route takes precedence over a parameterized route",
          "[http]") {
    const auto client = crud_test::CrudClient::social();
    const auto literal =
        crud_test::check_reply(client.get("/fixture/precedence/search"), 200);
    CHECK(literal[0]["username"].asString() == "social-fixture");
    const auto item = crud_test::check_reply(
        client.post("/fixture/precedence/42", "{}"), 200);
    CHECK(item[0].asInt() == 42);
    CHECK(client.post("/fixture/precedence/search", "{}")->statusCode() ==
          drogon::k405MethodNotAllowed);
}

TEST_CASE("CRUD route groups merge with custom item subpaths", "[http]") {
    const crud_test::CrudClient client("/success");
    const auto history =
        crud_test::check_reply(client.get("/widgets/42/history"), 200);
    CHECK(history[0].asInt() == 42);
}

TEST_CASE("CRUD groups chain authenticated custom verbs under their prefix",
          "[http]") {
    const auto details = "/fixture/static-widgets/42/details/first";
    const auto notes = "/fixture/static-widgets/42/notes/second";
    const crud_test::CrudClient anonymous("");
    crud_test::check_reply(anonymous.get("/fixture/static-widgets"), 401);
    crud_test::check_reply(anonymous.get(details), 401);
    crud_test::check_reply(anonymous.post(notes, "{}"), 401);

    const auto client = crud_test::CrudClient::social();
    crud_test::check_reply(client.get("/fixture/static-widgets"), 200,
                           {.per_page = 20});
    CHECK(crud_test::check_reply(client.get(details), 200)[0].asString() ==
          "note-42-first");
    CHECK(crud_test::check_reply(client.post(notes, "{}"), 200)[0].asString() ==
          "note-42-second");
}

TEST_CASE("Callable route middleware sees path arguments and runs after Auth",
          "[http]") {
    using namespace crud_test;
    const auto caller = CrudClient::social();
    const CrudClient anonymous("");
    const std::string path = "/fixture/callable/";
    check_reply(anonymous.get(path + "first/41/ready"), 401);
    CHECK(check_reply(caller.get(path + "first/41/ready"), 200)[0].asString() ==
          "middleware-41-ready");
    CHECK(
        check_reply(caller.get(path + "second/42/ready"), 200)[0].asString() ==
        "middleware-42-ready");
    check_reply(caller.get(path + "first/42/ready"), 403);
    check_reply(caller.get(path + "second/42/blocked"), 400);
}

TEST_CASE("Reflected CRUD infers JSON fields, filters and nullable updates",
          "[http]") {
    using namespace crud_test;
    const auto client = CrudClient::social();
    const std::string collection = "/fixture/static-widgets";
    check_reply(client.post(collection, R"({"name":"reflected"})"), 400);
    check_reply(
        client.post(collection,
                    R"({"id":42,"name":"reflected","group":"generated"})"),
        400);
    const auto created = check_reply(
        client.post(
            collection,
            R"({"name":"reflected","group":"generated","note":"keep"})"),
        201)[0];
    CHECK(created["name"].asString() == "reflected");
    CHECK(created["group"].asString() == "generated");
    CHECK(created["note"].asString() == "keep");
    CHECK(created["active"].isBool());
    CHECK_FALSE(created["active"].asBool());
    CHECK(created.isMember("private_value"));
    CHECK(created["private_value"].isNull());
    const auto id = std::to_string(created["id"].asInt64());
    const auto path = collection + "/" + id;

    CHECK(check_reply(
              client.get(collection + "?group=generated&active=false&id=" + id),
              200, {.per_page = 20})[0] == created);
    check_reply(client.get(collection + "?id=" + id + "bad"), 400);
    CHECK(
        check_reply(client.patch(path, R"({"name":"updated"})"), 200)[0]["note"]
            .asString() == "keep");
    const auto patched =
        check_reply(client.patch(path, R"({"note":null})"), 200)[0];
    CHECK(patched.isMember("note"));
    CHECK(patched["note"].isNull());
    check_reply(client.patch(path, R"({"group":false})"), 400);
    check_reply(client.remove(path), 200);
}

TEST_CASE("Reflected CRUD exclusions apply per operation") {
    using namespace crud_test;
    using Policy =
        CrudService<WidgetDao,
                    CrudExcludeFromRead<&WidgetRecord::private_value>,
                    CrudExcludeFromCreate<&WidgetRecord::private_value>,
                    CrudExcludeFromPatch<&WidgetRecord::group>,
                    CrudExcludeFromFilters<&WidgetRecord::note>>::Policy;
    Json::Value body(Json::objectValue);
    body["name"] = "example";
    body["group"] = "readonly";
    auto row = Policy::parse_create(body);
    row.id = 1;
    row.private_value = "internal";
    const auto response = glz::write_json(Policy::to_response(row));
    REQUIRE(response);
    CHECK_FALSE(response->contains("private_value"));
    CHECK(response->contains("readonly"));

    body["private_value"] = "client";
    CHECK_THROWS_AS(Policy::parse_create(body), CrudValidationError);
    Json::Value patch(Json::objectValue);
    patch["group"] = "changed";
    CHECK_THROWS_AS(Policy::parse_patch(patch), CrudValidationError);
    WidgetDao::EqualityFilters filters;
    CHECK_THROWS_AS(Policy::add_filter(filters, "note", "private"),
                    CrudValidationError);
    CHECK_NOTHROW(Policy::add_filter(filters, "group", "readonly"));
}

TEST_CASE("The exception hook returns a 503 for a busy worker pool", "[http]") {
    const crud_test::CrudClient client("/exceptions");
    const auto response = client.get("/busy");
    crud_test::check_reply(response, 503);
    const auto json = response->getJsonObject();
    CHECK((*json)["error"]["code"].asString() == "SERVICE_UNAVAILABLE");
}

TEST_CASE("The exception hook returns a generic 500 for unexpected errors",
          "[http]") {
    const crud_test::CrudClient client("/exceptions");
    const auto response = client.get("/unexpected");
    crud_test::check_reply(response, 500);
    const auto json = response->getJsonObject();
    CHECK((*json)["error"]["code"].asString() == "INTERNAL_ERROR");
    CHECK((*json)["error"]["message"].asString() == "Internal server error.");
}

TEST_CASE("The current username helper requires authenticated request context",
          "[http][jwt]") {
    const auto request = drogon::HttpRequest::newHttpRequest();
    CHECK_THROWS_AS(get_current_username(*request), std::logic_error);
}

TEST_CASE("A protected route fails closed without a configured verifier",
          "[http][jwt]") {
    using namespace crud_test;
    const auto client = CrudClient::social();
    {
        const detail::AuthVerifierScope without_verifier(nullptr);
        check_reply(CrudClient("").get("/fixture/auth/public"), 200);
        check_reply(client.get("/fixture/auth/any"), 500);
    }
    check_reply(client.get("/fixture/auth/any"), 200);
}

TEST_CASE("Auth rejects missing credentials and checks roles before invoking "
          "the handler",
          "[http][jwt]") {
    using namespace crud_test;
    const CrudClient public_client("");
    const auto missing = public_client.get("/fixture/auth/any");
    check_reply(missing, 401);
    CHECK(missing->getHeader("WWW-Authenticate") == "Bearer");
    check_reply(CrudClient("", "bad-token").get("/fixture/auth/admin"), 401);

    const auto account = CrudClient::social();
    const auto authenticated = account.get("/fixture/auth/any");
    const auto identity = check_reply(authenticated, 200);
    CHECK(authenticated->getHeader("Cache-Control") == "no-store");
    REQUIRE(identity.size() == 1);
    CHECK(identity[0]["username"].asString() == "social-fixture");
    const auto forbidden = account.get("/fixture/auth/either");
    check_reply(forbidden, 403);
    CHECK((*forbidden->getJsonObject())["error"]["code"].asString() ==
          "FORBIDDEN");
}

TEST_CASE("Login signs stored roles and role changes appear in a fresh token",
          "[http][jwt]") {
    using namespace crud_test;
    const CrudClient public_client("");
    constexpr auto credentials =
        R"({"username":"role-fixture","password":"example-password"})";
    constexpr double password_timeout_seconds = 10;
    check_reply(
        public_client.post(
            "/api/signup",
            R"({"username":"role-fixture","password":"example-password","roles":["admin"]})"),
        400);
    check_reply(public_client.post("/api/signup", credentials,
                                   password_timeout_seconds),
                201);
    const auto login = [&] {
        const auto reply =
            check_reply(public_client.post("/api/login", credentials,
                                           password_timeout_seconds),
                        200);
        REQUIRE(reply.size() == 1);
        return reply[0]["access_token"].asString();
    };

    const auto member_token = login();
    const CrudClient member("", member_token);
    const Tokens tokens(fixture_signing_key, std::chrono::seconds(1800));
    const auto member_claims = tokens.verify(member_token);
    REQUIRE(member_claims);
    CHECK(member_claims->roles<Role>() == std::vector{Role::member});
    const auto member_identity =
        check_reply(member.get("/fixture/auth/either"), 200);
    REQUIRE(member_identity.size() == 1);
    CHECK(member_identity[0]["username"].asString() == "role-fixture");
    check_reply(member.get("/fixture/auth/admin"), 403);

    REQUIRE(CrudClient::set_roles("role-fixture",
                                  {Role::admin, Role::member, Role::admin}));
    const auto admin_token = login();
    const CrudClient admin("", "", admin_token);
    const auto admin_claims = tokens.verify(admin_token);
    REQUIRE(admin_claims);
    CHECK(admin_claims->roles<Role>() ==
          std::vector{Role::admin, Role::member});
    const auto admin_identity =
        check_reply(admin.get("/fixture/auth/admin"), 200);
    REQUIRE(admin_identity.size() == 1);
    CHECK(admin_identity[0]["username"].asString() == "role-fixture");
    const auto profile = check_reply(admin.get("/api/me"), 200);
    REQUIRE(profile.size() == 1);
    CHECK(profile[0]["username"].asString() == "role-fixture");
    check_reply(admin.get("/fixture/auth/either"), 200);
    check_reply(
        CrudClient("", "bad-token", admin_token).get("/fixture/auth/admin"),
        401);

    REQUIRE(CrudClient::set_roles("role-fixture", {Role::member}));
    check_reply(admin.get("/fixture/auth/admin"), 200);
    check_reply(CrudClient("", login()).get("/fixture/auth/admin"), 403);
}

TEST_CASE("Social routes trim submitted text and enforce Unicode limits",
          "[http][social]") {
    using namespace crud_test;
    const auto client = CrudClient::social();
    constexpr auto emoji = "\xf0\x9f\x98\x80";
    std::string text;
    for (int index = 0; index < 280; ++index)
        text += emoji;

    const auto post = check_reply(
        client.post("/api/posts", "{\"text\":\"  " + text + "  \"}"), 201);
    REQUIRE(post.size() == 1);
    CHECK(post[0]["text"].asString() == text);
    const auto comments =
        "/api/posts/" + std::to_string(post[0]["id"].asInt64()) + "/comments";
    check_reply(
        client.post("/api/posts", "{\"text\":\"" + text + emoji + "\"}"), 400);

    for (int index = 280; index < 500; ++index)
        text += emoji;
    const auto reply = check_reply(
        client.post(comments, "{\"text\":\"  " + text + "  \"}"), 201);
    REQUIRE(reply.size() == 1);
    CHECK(reply[0]["text"].asString() == text);
    check_reply(client.post(comments, "{\"text\":\"" + text + emoji + "\"}"),
                400);
    check_reply(client.post(comments, R"({"text":"   "})"), 400);
}

TEST_CASE("Post creation rejects blank text, NULs, and malformed UTF-8",
          "[http][social]") {
    using namespace crud_test;
    const auto client = CrudClient::social();
    for (const auto body : {R"({"text":" \n\t "})", R"({"text":"a\u0000b"})",
                            "{\"text\":\"\xed\xa0\x80\"}"}) {
        const auto response = client.post("/api/posts", body);
        check_reply(response, 400);
        CHECK((*response->getJsonObject())["error"]["code"].asString() ==
              "VALIDATION_FAILED");
    }
}

TEST_CASE("Social search trims text and accepts empty searches",
          "[http][social]") {
    using namespace crud_test;
    const auto client = CrudClient::social();
    const auto blank = check_reply(client.get("/api/search?q=%20%09"), 200);
    REQUIRE(blank.size() == 1);
    CHECK(blank[0]["posts"].empty());
    CHECK(blank[0]["users"].empty());
    const auto matches =
        check_reply(client.get("/api/search?q=%20social-fixture%20"), 200);
    REQUIRE(matches.size() == 1);
    REQUIRE(matches[0]["users"].size() == 1);
    CHECK(matches[0]["users"][0]["username"].asString() == "social-fixture");

    std::string query = "/api/search?q=";
    for (int index = 0; index < 128; ++index)
        query += "%F0%9F%98%80";
    check_reply(client.get(query), 200);
    check_reply(client.get(query + "%F0%9F%98%80"), 400);
    check_reply(client.get("/api/search?q=%C0%AF"), 400);
    check_reply(client.get("/api/search?q=a%00b"), 400);
}

TEST_CASE("An author's post list excludes posts by other authors",
          "[http][social]") {
    using namespace crud_test;
    const auto author = CrudClient::social();
    const auto viewer = CrudClient::todo();
    const auto author_id = CrudClient::find_user_id("social-fixture");
    REQUIRE(author_id);

    const auto selected =
        check_reply(author.post("/api/posts",
                                R"({"text":"A post by the selected author"})"),
                    201);
    const auto other = check_reply(
        viewer.post("/api/posts", R"({"text":"A post by a different author"})"),
        201);
    REQUIRE(selected.size() == 1);
    REQUIRE(other.size() == 1);

    const auto posts = check_reply(
        viewer.get("/api/users/" + std::to_string(*author_id) + "/posts"), 200,
        {.per_page = 20});

    CHECK(std::ranges::any_of(posts, [&](const Json::Value& entry) {
        return entry["id"] == selected[0]["id"];
    }));
    CHECK(std::ranges::none_of(posts, [&](const Json::Value& entry) {
        return entry["id"] == other[0]["id"];
    }));
}

TEST_CASE("CRUD routes create, read, filter, update and delete resources",
          "[crud]") {
    using namespace crud_test;
    const CrudClient client("/success");
    const auto path = create_widget(client);
    check_reply(client.post("/widgets", R"({"name":"beta","group":"one"})"),
                201);

    const auto item = check_reply(client.get(path), 200);
    REQUIRE(item.size() == 1);
    CHECK(item[0]["group"].asString() == "one-service-router");
    CHECK_FALSE(item[0].isMember("private_value"));
    CHECK(check_reply(client.get("/widgets?name=alpha&group=one"), 200,
                      {1, 20, false})
              .size() == 1);
    CHECK(check_reply(client.get("/widgets?group=one&per_page=1&page=2"), 200,
                      {2, 1, false})
              .size() == 1);
    CHECK(check_reply(client.get("/widgets?group=one&per_page=1"), 200,
                      {1, 1, true})
              .size() == 1);
    CHECK(check_reply(client.get("/widgets?group=one&per_page=1&page=3"), 200,
                      {3, 1, false})
              .empty());

    const auto updated =
        check_reply(client.patch(path, R"({"name":"gamma"})"), 200);
    REQUIRE(updated.size() == 1);
    CHECK(updated[0]["name"].asString() == "gamma");
    CHECK(updated[0]["note"].asString() == "keep");
    CHECK(check_reply(client.remove(path), 200).empty());
    check_reply(client.get(path), 404);
}

TEST_CASE(
    "CRUD routes reject invalid requests and roll back conflicting patches",
    "[crud]") {
    using namespace crud_test;
    const CrudClient client("/errors");
    const auto path = create_widget(client);
    check_reply(client.post("/widgets", R"({"name":"beta","group":"one"})"),
                201);

    check_reply(client.post("/widgets", R"({"name":"alpha","group":"one"})"),
                409);
    check_reply(client.get("/widgets?per_page=101"), 400);
    check_reply(client.get("/widgets?private_value=private"), 400);
    check_reply(client.get("/widgets/not-an-id"), 400);
    check_reply(client.patch(path, R"({"name":null})"), 400);
    check_reply(client.patch(path, R"({"private_value":"leak"})"), 400);
    check_reply(client.patch(path, "{"), 400);
    check_reply(client.patch(path, R"({"name":"beta","note":null})"), 409);

    const auto item = check_reply(client.get(path), 200);
    REQUIRE(item.size() == 1);
    CHECK(item[0]["name"].asString() == "alpha");
    CHECK(item[0]["note"].asString() == "keep");
}

TEST_CASE(
    "CRUD routes handle empty results, explicit null and disabled methods",
    "[crud]") {
    using namespace crud_test;
    const CrudClient client("/edges");
    const auto path = create_widget(client);

    CHECK(check_reply(client.get("/widgets?name=alpha&group=two"), 200,
                      {1, 20, false})
              .empty());
    const auto cleared =
        check_reply(client.patch(path, R"({"note":null})"), 200);
    REQUIRE(cleared.size() == 1);
    CHECK(cleared[0]["note"].isNull());

    const auto disabled_post = client.post("/readonly", "{}");
    check_reply(disabled_post, 405);
    CHECK(disabled_post->getHeader("allow") == "GET");

    const auto disabled_patch =
        client.patch("/readonly" + path.substr(path.rfind('/')), "{}");
    check_reply(disabled_patch, 405);
    CHECK(disabled_patch->getHeader("allow") == "GET");

    check_reply(client.remove(path), 200);
    check_reply(client.patch(path, "{}"), 404);
}

TEST_CASE("Todo lists and items support the full CRUD lifecycle",
          "[http][todo]") {
    using namespace crud_test;
    const auto client = CrudClient::todo();
    const auto list = check_reply(
        client.post("/api/todo-lists", R"({"title":"  Errands  "})"), 201)[0];
    REQUIRE(list["title"].asString() == "Errands");
    CHECK_FALSE(list.isMember("owner_id"));
    const auto list_id = std::to_string(list["id"].asInt64());
    const auto list_path = "/api/todo-lists/" + list_id;
    const auto filter = "/api/todo-items?list_id=" + list_id;
    const auto listed = client.get("/api/todo-lists");
    CHECK(listed->getHeader("Cache-Control") == "no-store");
    REQUIRE(check_reply(listed, 200, {.per_page = 20})[0] == list);
    CHECK(check_reply(client.get("/api/todo-lists?id=" + list_id), 200,
                      {.per_page = 20})[0] == list);
    CHECK(check_reply(client.get("/api/todo-lists?title=Errands"), 200,
                      {.per_page = 20})[0] == list);
    CHECK(check_reply(
              client.get("/api/todo-lists?id=" + list_id + "&title=Different"),
              200, {.per_page = 20})
              .empty());
    CHECK(check_reply(client.get(list_path), 200)[0] == list);
    CHECK(check_reply(client.patch(list_path, R"({"title":"Groceries"})"),
                      200)[0]["title"]
              .asString() == "Groceries");
    CHECK(check_reply(client.get(filter), 200, {.per_page = 20}).empty());

    const auto item = check_reply(
        client.post("/api/todo-items",
                    R"({"title":"Buy milk","list_id":)" + list_id + "}"),
        201)[0];
    CHECK(item["list_id"].asInt64() == list["id"].asInt64());
    CHECK_FALSE(item["done"].asBool());
    CHECK(check_reply(client.get(filter), 200, {.per_page = 20})[0] == item);
    const auto item_path =
        "/api/todo-items/" + std::to_string(item["id"].asInt64());
    CHECK(check_reply(client.get(item_path), 200)[0] == item);

    const auto updated = check_reply(
        client.patch(item_path, R"({"title":"Buy oat milk","done":true})"),
        200)[0];
    CHECK(updated["title"].asString() == "Buy oat milk");
    CHECK(updated["done"].asBool());
    CHECK(check_reply(client.patch(item_path, R"({"done":false})"),
                      200)[0]["done"]
              .asBool() == false);

    check_reply(client.patch(item_path, R"({"list_id":999999})"), 400);
    check_reply(client.patch(list_path, R"({"owner_id":999999})"), 400);
    check_reply(client.remove(list_path), 409);
    CHECK(check_reply(client.remove(item_path), 200).empty());
    CHECK(check_reply(client.remove(list_path), 200).empty());
    check_reply(client.get(item_path), 404);
    check_reply(client.get(list_path), 404);
}

TEST_CASE("Todo endpoints keep private records scoped to the account",
          "[http][todo]") {
    using namespace crud_test;
    const CrudClient signed_out("");
    check_reply(signed_out.get("/api/todo-lists"), 401);
    check_reply(signed_out.post("/api/todo-items", "{}"), 401);
    const auto unavailable =
        CrudClient::missing_account().get("/api/todo-lists");
    check_reply(unavailable, 401);
    CHECK(unavailable->getHeader("Cache-Control") == "no-store");
    const auto malformed =
        CrudClient::missing_account().get("/api/todo-lists/bad");
    check_reply(malformed, 400);
    CHECK(malformed->getHeader("Cache-Control") == "no-store");
    check_reply(CrudClient::missing_account().post("/api/todo-lists/1", "{}"),
                405);

    const auto owner = CrudClient::social();
    const auto other = CrudClient::todo();
    const auto list = check_reply(
        owner.post("/api/todo-lists", R"({"title":"Private"})"), 201)[0];
    const auto id = std::to_string(list["id"].asInt64());
    const auto list_path = "/api/todo-lists/" + id;
    const auto item_body = R"({"title":"Private item","list_id":)" + id + "}";
    const auto item =
        check_reply(owner.post("/api/todo-items", item_body), 201)[0];
    const auto item_path =
        "/api/todo-items/" + std::to_string(item["id"].asInt64());
    CHECK(check_reply(other.get("/api/todo-lists"), 200, {.per_page = 20})
              .empty());
    CHECK(check_reply(other.get("/api/todo-lists?id=" + id), 200,
                      {.per_page = 20})
              .empty());
    CHECK(check_reply(other.get("/api/todo-lists?title=Private"), 200,
                      {.per_page = 20})
              .empty());
    CHECK(check_reply(other.get("/api/todo-items?list_id=" + id), 200,
                      {.per_page = 20})
              .empty());
    check_reply(other.post("/api/todo-items", item_body), 400);
    for (const auto& path : {list_path, item_path}) {
        check_reply(other.get(path), 404);
        check_reply(other.patch(path, R"({"title":"Changed"})"), 404);
        check_reply(other.remove(path), 404);
    }
    CHECK(check_reply(owner.get(list_path), 200)[0] == list);
    CHECK(check_reply(owner.get(item_path), 200)[0] == item);
    check_reply(owner.remove(item_path), 200);
    check_reply(owner.remove(list_path), 200);
}

TEST_CASE("User-scoped todo lists require the caller's own user ID",
          "[http][todo]") {
    using namespace crud_test;
    const auto id = CrudClient::find_user_id("social-fixture");
    REQUIRE(id);
    const auto path = "/api/users/" + std::to_string(*id) + "/todo-lists";
    check_reply(CrudClient("").get(path), 401);
    check_reply(CrudClient::todo().get(path), 404);
    check_reply(CrudClient::missing_account().get(path), 401);

    const auto owner = CrudClient::social();
    const auto malformed = owner.get("/api/users/bad/todo-lists");
    check_reply(malformed, 400);
    CHECK(malformed->getHeader("Cache-Control") == "no-store");
    check_reply(owner.get(path + "?owner_id=1"), 400);

    const auto list = check_reply(
        owner.post("/api/todo-lists", R"({"title":"Scoped"})"), 201)[0];
    const auto list_id = std::to_string(list["id"].asInt64());
    const auto reply =
        owner.get(path + "?title=Scoped&id=" + list_id + "&per_page=5");
    CHECK(reply->getHeader("Cache-Control") == "no-store");
    CHECK(check_reply(reply, 200, {.per_page = 5})[0] == list);
    CHECK(
        check_reply(owner.get(path + "?title=Different"), 200, {.per_page = 20})
            .empty());
    check_reply(owner.remove("/api/todo-lists/" + list_id), 200);
}

TEST_CASE("Todo endpoints reject invalid titles, parents and ownership changes",
          "[http][todo]") {
    using namespace crud_test;
    const auto client = CrudClient::todo();
    check_reply(client.post("/api/todo-lists", R"({"title":"  "})"), 400);
    check_reply(
        client.post("/api/todo-lists", R"({"title":"Test","owner_id":1})"),
        400);
    check_reply(client.post("/api/todo-lists",
                            R"({"title":")" + std::string(121, 'a') + "\"}"),
                400);
    check_reply(client.get("/api/todo-lists?owner_id=1"), 400);
    check_reply(client.get("/api/todo-items"), 400);
    check_reply(client.get("/api/todo-items?list_id=-1"), 400);
    check_reply(client.post("/api/todo-items",
                            R"({"title":"Orphan","list_id":999999})"),
                400);
}
