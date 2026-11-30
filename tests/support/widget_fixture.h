#pragma once

#include "framework/db/base_dao.h"

namespace http_test {

using namespace APP_NAMESPACE;

struct WidgetFields {
    static constexpr std::string_view table_name = "crud_widgets";
    Unique<std::string> name;
    std::string group;
    std::optional<std::string> note;
    std::optional<std::string> private_value;
    Default<bool, false> active;
};

using WidgetRecord = DaoRecord<WidgetFields>;

using WidgetDao = BaseDao<WidgetRecord>;

}
