#include "app/server/routes.h"
#include "framework/http/server_runtime.h"
#include "docs_content.h"

#include <drogon/drogon.h>

#include <charconv>

namespace APP_NAMESPACE {
namespace {

using namespace drogon;

std::string chapter_url(std::size_t number) {
    return number == 1 ? "/docs" : "/docs/" + std::to_string(number);
}

HttpResponsePtr render_chapter(const std::string& asset_prefix,
                               std::size_t number) {
    const auto& chapters = docs_content::chapters;
    const auto& chapter = chapters[number - 1];
    using Links = std::vector<std::pair<std::string, std::string_view>>;

    Links navigation;
    for (std::size_t index = 0; index < chapters.size(); ++index)
        navigation.emplace_back(chapter_url(index + 1), chapters[index].title);

    Links outline;
    for (const auto& heading : chapter.outline)
        outline.emplace_back("#" + std::string(heading.id), heading.label);

    HttpViewData data;
    data.insert("public_url_prefix", HttpViewData::htmlTranslate(asset_prefix));
    data.insert("chapter_title", HttpViewData::htmlTranslate(chapter.title));
    data.insert("chapter_html", std::string(chapter.html));
    data.insert("chapter_number", number);
    data.insert("chapters", std::move(navigation));
    data.insert("outline", std::move(outline));
    return HttpResponse::newHttpViewResponse("AppViews::docs", data);
}

Task<HttpResponsePtr> docs_home(const std::string& asset_prefix,
                                HttpRequestPtr) {
    co_return render_chapter(asset_prefix, 1);
}

Task<HttpResponsePtr> docs_chapter(const std::string& asset_prefix,
                                   HttpRequestPtr, std::string index) {
    std::size_t number{};
    const auto end = index.data() + index.size();
    const auto result = std::from_chars(index.data(), end, number);
    if (result.ec != std::errc{} || result.ptr != end || number == 0 ||
        number > docs_content::chapters.size() || index.front() == '0')
        co_return HttpResponse::newNotFoundResponse();

    if (number == 1)
        co_return HttpResponse::newRedirectionResponse("/docs",
                                                       k301MovedPermanently);
    co_return render_chapter(asset_prefix, number);
}

}

void register_docs_routes(ServerRuntime& runtime) {
    runtime.routes<"/docs">()
        .with(runtime.config().public_url_prefix)
        .get<"">(docs_home)
        .get<"/{1}">(docs_chapter)
        .build();
}

}
