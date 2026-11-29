#pragma once

#include "app/dao/todo_dao.h"
#include "framework/crud/crud_service.h"

namespace APP_NAMESPACE {

class TodoListService final
    : public CrudService<TodoListDao,
                         CrudExcludeEverywhere<&TodoList::owner_id>> {
  public:
    using CrudService::CrudService;

    drogon::Task<PagedResult<Response>>
    list_for(UserRecord::Id owner, PageQuery page, Filters filters) const;
    drogon::Task<Response> create_for(UserRecord::Id owner, Create input) const;
    drogon::Task<bool> owns(UserRecord::Id owner, Id id) const;

  protected:
    void validate_create(Create& input) const override;
    void validate_patch(Patch& input) const override;
};

class TodoItemService final
    : public CrudService<TodoItemDao, CrudExcludeFromPatch<&TodoItem::list_id>,
                         CrudExcludeFromFilters<&TodoItem::id, &TodoItem::title,
                                                &TodoItem::done>> {
  public:
    TodoItemService(TodoItemDao dao,
                    std::shared_ptr<const TodoListService> lists)
        : CrudService(std::move(dao)), lists_(std::move(lists)) {}

    drogon::Task<PagedResult<Response>>
    list_for(UserRecord::Id owner, TodoList::Id list_id, PageQuery page) const;
    drogon::Task<Response> create_for(UserRecord::Id owner, Create input) const;
    drogon::Task<bool> owns(UserRecord::Id owner, Id id) const;

  protected:
    void validate_create(Create& input) const override;
    void validate_patch(Patch& input) const override;

  private:
    std::shared_ptr<const TodoListService> lists_;
};

}
