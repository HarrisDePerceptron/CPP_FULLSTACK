#pragma once

#include "records/todo_records.h"

namespace APP_NAMESPACE {

using TodoListDao = BaseDao<TodoList>;
using TodoItemDao = BaseDao<TodoItem>;

}
