#include "app/server/routes.h"
#include "app/server/services.h"
#include "framework/auth/auth.h"
#include "framework/crud/crud_router.h"
#include "framework/http/server_runtime.h"

#include <drogon/drogon.h>

#include <concepts>

namespace APP_NAMESPACE {
namespace {

using namespace drogon;

Task<UserRecord::Id> require_todo_owner(const Services& services,
                                        const HttpRequest& request) {
    const auto owner =
        co_await services.users.find_id(get_current_username(request));
    if (!owner)
        throw AuthenticationRequired("Sign in to use your todo lists.");
    co_return *owner;
}

template <auto service_member>
auto require_record_owner(std::shared_ptr<const Services> services) {
    return [services = std::move(services)](
               const HttpRequestPtr& request) -> Task<HttpResponsePtr> {
        const auto& path = request->getRoutingParameters();
        if (path.empty())
            co_return nullptr;

        const auto id = parse_crud_integer<TodoList::Id>(path.front());
        const auto owner = co_await require_todo_owner(*services, *request);
        if (!co_await (services->todos.*service_member)->owns(owner, id))
            co_return api_error(*request, k404NotFound, "NOT_FOUND",
                                "Resource not found.");

        co_return nullptr;
    };
}

TodoList::Id read_todo_list_id(const HttpRequest& request) {
    for (const auto& [name, value] : request.parameters()) {
        if (name != "page" && name != "per_page" && name != "list_id")
            throw CrudValidationError("Unknown item filter.");
    }
    const auto list_id =
        parse_crud_integer<TodoList::Id>(request.getParameter("list_id"));
    if (list_id <= 0)
        throw CrudValidationError("Use a positive list_id as the item filter.");
    return list_id;
}

template <typename Service>
class TodoRouter final : public CrudRouter<Service> {
    using Base = CrudRouter<Service>;

    using typename Base::Items;
    using typename Base::Policy;
    using typename Base::Request;
    using typename Base::Response;

  public:
    TodoRouter(std::shared_ptr<const Service> service,
               std::shared_ptr<const Services> services)
        : Base(std::move(service)), services_(std::move(services)) {}

  protected:
    Task<Items> list(const Request& request, PageQuery page) const override {
        const auto owner = co_await require_todo_owner(*services_, request);
        if constexpr (std::same_as<Service, TodoListService>) {
            co_return co_await this->service().list_for(
                owner, page, read_crud_filters<Service>(request));
        } else {
            co_return co_await this->service().list_for(
                owner, read_todo_list_id(request), page);
        }
    }

    Task<Response> create(const Request& request) const override {
        const auto owner = co_await require_todo_owner(*services_, request);
        co_return co_await this->service().create_for(
            owner, Policy::parse_create(this->object_body(request)));
    }

  private:
    std::shared_ptr<const Services> services_;
};

Task<HttpResponsePtr> list_user_todos(std::shared_ptr<const Services> services,
                                      HttpRequestPtr request,
                                      std::string user_id) {
    const auto id = parse_crud_integer<UserRecord::Id>(user_id);
    if (id <= 0)
        throw RequestValidationError("Invalid user ID.");

    const auto owner = co_await require_todo_owner(*services, *request);
    if (id != owner)
        co_return api_error(*request, k404NotFound, "NOT_FOUND",
                            "Resource not found.");

    auto lists = co_await services->todos.lists->list_for(
        owner, read_page(*request, 100),
        read_crud_filters<TodoListService>(*request));
    co_return api_ok(*request, std::move(lists));
}

Task<HttpResponsePtr> todo_page(const std::string& asset_prefix,
                                HttpRequestPtr) {
    HttpViewData data;
    data.insert("public_url_prefix", asset_prefix);
    co_return HttpResponse::newHttpViewResponse("AppViews::todos", data);
}

}

void register_todo_routes(ServerRuntime& runtime,
                          const std::shared_ptr<Services>& services) {
    runtime.routes()
        .with(runtime.config().public_url_prefix)
        .get<"/todos">(todo_page)
        .build();

    auto lists = std::make_shared<TodoRouter<TodoListService>>(
        services->todos.lists, services);
    lists
        ->route<"/api/todo-lists">(
            runtime, Auth(),
            require_record_owner<&TodoServices::lists>(services))
        .build();

    auto items = std::make_shared<TodoRouter<TodoItemService>>(
        services->todos.items, services);
    items
        ->route<"/api/todo-items">(
            runtime, Auth(),
            require_record_owner<&TodoServices::items>(services))
        .build();

    runtime.routes<"/api/users">()
        .with(std::shared_ptr<const Services>(services))
        .get<"/{1}/todo-lists">(Auth(), list_user_todos)
        .build();
}

}
