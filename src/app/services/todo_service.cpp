#include "todo_service.h"

#include "framework/support/validation.h"

namespace APP_NAMESPACE {
namespace {

void normalize_title(std::string& title) {
    const auto text = trim_ascii_whitespace(title);
    const auto length = utf8_code_point_count(text);
    if (!length || *length == 0 || *length > 120 || text.contains('\0'))
        throw CrudValidationError("Enter a title of 1 to 120 characters.");

    title = std::string(text);
}

}

void TodoListService::validate_create(Create& input) const {
    normalize_title(input.title);
}

void TodoListService::validate_patch(Patch& input) const {
    if (auto& title = Policy::patch_value<&TodoList::title>(input))
        normalize_title(*title);
}

void TodoItemService::validate_create(Create& input) const {
    normalize_title(input.title);
}

void TodoItemService::validate_patch(Patch& input) const {
    if (auto& title = Policy::patch_value<&TodoItem::title>(input))
        normalize_title(*title);
}

drogon::Task<PagedResult<TodoListService::Response>>
TodoListService::list_for(UserRecord::Id owner, PageQuery page,
                          Filters filters) const {
    filters.equal<&TodoList::owner_id>(owner);
    return this->list(page, std::move(filters));
}

drogon::Task<TodoListService::Response>
TodoListService::create_for(UserRecord::Id owner, Create input) const {
    input.owner_id = owner;
    return this->create(std::move(input));
}

drogon::Task<bool> TodoListService::owns(UserRecord::Id owner, Id id) const {
    const auto list = co_await this->dao().find_by_id(id).collect();
    co_return list && list->owner_id.value.key() == owner;
}

drogon::Task<PagedResult<TodoItemService::Response>>
TodoItemService::list_for(UserRecord::Id owner, TodoList::Id list_id,
                          PageQuery page) const {
    if (!co_await lists_->owns(owner, list_id))
        co_return page.finish(std::vector<Response>{});
    Filters filters;
    filters.equal<&TodoItem::list_id>(list_id);
    co_return co_await this->list(page, std::move(filters));
}

drogon::Task<TodoItemService::Response>
TodoItemService::create_for(UserRecord::Id owner, Create input) const {
    if (!co_await lists_->owns(owner, input.list_id.value.key()))
        throw CrudValidationError("Choose an available list.");
    co_return co_await this->create(std::move(input));
}

drogon::Task<bool> TodoItemService::owns(UserRecord::Id owner, Id id) const {
    const auto item = co_await this->dao().find_by_id(id).collect();
    co_return item&& co_await lists_->owns(owner, item->list_id.value.key());
}

}
